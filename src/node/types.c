#include "v32lua.h"

// ---------------------------------------------------------------------------
// Standard-library names v32lua does not have.
//
// `os`, `io`, `coroutine`, `debug`, `utf8` and `package` are not implemented (there is no OS, no files and
// no coroutines on the console). A read of them used to compile into a lookup
// in an undefined global: os.time() called nil, io.write() did nothing, and
// nothing said so. Reading one of these names now stops the compile -- but
// only when the name really is the missing library: if the program declares
// its own `os` (a global assigned anywhere, a local, a parameter, a function)
// resolve_symbol() finds it and nothing is reported. Assigning to the name
// (`os = {...}`) is never a read. The same holds in the PICO-8 and TIC-80
// modes, which have none of these libraries either (PICO-8's own coroutine
// functions are cocreate/coresume/costatus/yield, which are not implemented
// by v32lua either, and are plain undeclared functions).
// ---------------------------------------------------------------------------
static const char *missing_library_hint (const char *name)
{
    if (strcmp (name, "os") == 0)
        return "there is no operating system on the console: for the clock use system.time() / "
               "system.date() or ioports.tim.*, for the frame count system.frames()";
    if (strcmp (name, "io") == 0)
        return "there are no files or standard streams: draw text with print(x, y, text), "
               "persistent data goes through the memory card (memcard.*)";
    if (strcmp (name, "coroutine") == 0)
        return "coroutines are not implemented: use a state variable that is updated every frame "
               "(or a closure that keeps its own state)";
    if (strcmp (name, "debug") == 0)
        return "for tracebacks and breakpoints use the v32sim debugger, for arena escapes build with "
               "--gc-check, to show a value use print(x, y, value)";
    if (strcmp (name, "utf8") == 0)
        return "strings are plain bytes, one per character: use string.byte, string.sub and # instead";
    if (strcmp (name, "package") == 0)
        return "there are no modules: use --#include \"file.lua\" to paste a file in before compiling";
    return NULL;
}

static bool is_unresolved_missing_library (ASTNode *n)
{
    if (n == NULL || n->type != NODE_IDENTIFIER || n->as.id.name == NULL) return false;
    if (missing_library_hint (n->as.id.name) == NULL) return false;
    return resolve_symbol (n->as.id.name) == NULL;
}

// `base` is the expression a field is read from (base.field / base:field()),
// `key` the field key node (may be NULL for a bare read of the name).
void diagnose_missing_library (ASTNode *base, ASTNode *key, int line)
{
    if (!is_unresolved_missing_library (base)) return;
    const char *lib = base->as.id.name;
    if (key != NULL && key->type == NODE_STRING) {
        compiler_error (ERR_SEMANTIC, line,
            "'%s.%s' is not supported: v32lua has no '%s' library (%s). "
            "A program that defines its own '%s' table is not affected",
            lib, key->as.string_val.value, lib, missing_library_hint (lib), lib);
    } else {
        compiler_error (ERR_SEMANTIC, line,
            "'%s' is not supported: v32lua has no '%s' library (%s). "
            "A program that defines its own '%s' table is not affected",
            lib, lib, missing_library_hint (lib), lib);
    }
}

// Method calls on a string literal -- ("%d"):format(x), ("abc"):match(p) --
// resolve the name in the string library at run time; only these exist, and
// anything else used to compile and then call nil.
void diagnose_string_method (ASTNode *receiver, ASTNode *key, int line)
{
    if (receiver == NULL || receiver->type != NODE_STRING) return;
    if (key == NULL || key->type != NODE_STRING) return;
    static const char *const supported[] = { "len", "sub", "upper", "lower", "rep",
                                             "byte", "find", "reverse", "gsub", NULL };
    const char *m = key->as.string_val.value;
    for (int i = 0; supported[i] != NULL; i++) if (strcmp (supported[i], m) == 0) return;
    compiler_error (ERR_SEMANTIC, line,
        "string method ':%s()' is not supported (the string methods are len, sub, upper, lower, rep, "
        "byte, find, reverse and gsub)%s", m,
        strcmp (m, "format") == 0 ? "; use string.format(fmt, ...) instead of (fmt):format(...)" : "");
}

void  node_identifier (ASTNode *node, int  dest_reg)
{
    // An alias resolves at compile time and has no boxed value, so it cannot
    // be read as one. Say so instead of emitting a load from a global slot
    // that nothing ever initializes.
    if (is_intrinsic_alias(node->as.id.name)) {
        compiler_error(ERR_SEMANTIC, node->line_number,
            "'%s' is a compile-time alias for %s and has no runtime value; "
            "call it directly", node->as.id.name,
            resolve_intrinsic_alias(node->as.id.name));
        return;
    }

    ////////////////////////////////////////////////////////////////////////
    //
    // Dynamically lookup identifier location
    //
    SymbolNode *sym  = resolve_symbol (node -> as.id.name);

    diagnose_missing_library (node, NULL, node->line_number);

    // Function values are constant code addresses, not data sitting in a
    // RAM slot -- nested/local functions never get their global slot
    // initialized (only top-level functions do, in
    // __global_scope_initialization). Load and box the address directly
    // instead of indirecting through memory that may be uninitialized.
    if ((sym        != NULL) &&
        (sym -> is_function))
    {
        emit_load_function_value (sym -> def_node, node -> as.id.name, dest_reg);
        return;
    }

    if (sym != NULL && sym -> inline_value != NULL)
    {
        // a parameter of an inlined call: the argument, evaluated where the call is
        ScopeNode *saved_scope = current_scope;
        if (sym -> inline_scope != NULL) current_scope = sym -> inline_scope;
        generate_asm (sym -> inline_value, dest_reg);
        current_scope = saved_scope;
        return;
    }

    if (g_int_mode && intmode_identifier (node, dest_reg)) return;   // a float local, as an integer

    emit_load_variable (node -> as.id.name, dest_reg);
}

void  node_number (ASTNode *node, int  dest_reg)
{
    if (g_int_mode) { intmode_number (node, dest_reg); return; }

    // The float's exact bits: "%f" printed 6 decimals, so 1e-7 became 0
    // and 0.70710678 lost precision.
    float    f = (float) node -> as.number.val;
    uint32_t bits;
    memcpy (&bits, &f, 4);
    emit_asm ("MOV R%d, 0x%08X ; %.9g\n", dest_reg, bits, node -> as.number.val);
}

void  node_string (ASTNode *node, int  dest_reg)
{
    // Register the literal and get its ID
    int  string_id  = add_string_literal (node -> as.string_val.value);
    
    // Load the raw pointer into the destination register
    emit_asm ("MOV R%d, __string_%d\n", dest_reg, string_id);
    
    // Apply the NaN-box String Tag (Base NaN + Bit 22)
    emit_asm ("OR R%d, BOXED_ROMSTRING ; Box as ROM String\n", dest_reg);
}

void node_concat (ASTNode *node, int dest_reg)
{
    // Each operand is evaluated into a REAL register and pushed at once.
    // (This used to call generate_asm(operand, 0) and push R0 -- but
    // dest_reg 0 means "discard" throughout the code generator, so any
    // operand whose emitter honours that (math.floor(x), math.abs(x), ...)
    // left R0 holding a stale value: `math.floor(7.9) .. ""` produced the
    // PREVIOUS concatenation's result, `"y" .. math.floor(7.9)` gave "yy".)
    int reg = allocate_register();
    if (!intmode_tostring_arg(node->as.binary.left, reg))     // --int: a float operand
    generate_asm(node->as.binary.left, reg);
    ensure_in_register(reg);
    emit_asm("PUSH R%d             ; Save left operand\n", reg);
    unlock_register(reg);

    reg = allocate_register();
    if (!intmode_tostring_arg(node->as.binary.right, reg))
    generate_asm(node->as.binary.right, reg);
    ensure_in_register(reg);
    emit_asm("PUSH R%d             ; Save right operand\n", reg);
    unlock_register(reg);

    // Call __builtin_strcat (operands safely on stack)
    emit_asm("CALL __builtin_strcat\n");
    emit_asm("IADD SP, 2\n");

    if (dest_reg != 0)
        emit_asm("MOV R%d, R0\n", dest_reg);
}
