// ============================================================================
// intmode.c -- integer mode (--int / --#int)
// ============================================================================
// Off by default, and then nothing in here runs: every hook in the code
// generator is `if (g_int_mode) ...` in front of the float-mode code, which
// is left exactly as it was, so float-mode output is byte-for-byte what it
// was before integer mode existed.
//
// In integer mode a number is a 32-bit two's-complement integer and the boxed
// values live in the 2^24 largest integers, 0x7F000000 up (inc/intmode.h has
// the layout). The runtime library brackets its integer-mode lines with
// ";#if INTMODE" (emit.c drops the other branch).
//
// Floats are typed at compile time (expr_is_float()):
//   * a literal with a point or an exponent: 1.5, 2.0, 1e3
//   * float(x), asfloat(i), and the float functions of math (sin, sqrt, ...)
//   * an arithmetic operator with a float operand (the other is converted)
//   * `cond and x or y` with two numbers, one of them a float
//   * a local declared with a float value (`local x = 0.0`), and a numeric
//     for whose start, limit or step is a float
// generate_asm() of any expression gives its INTEGER value (a float is
// truncated, CFI), so a float can never leak into a global, a table, an
// argument or a return value as raw bits. intmode_gen_float() gives the float
// bits; only float-aware code (float operators, float locals, the float math
// functions, comparisons, tostring/print) calls it.
//
// Float arithmetic reuses the float-mode generator: the operands are wrapped
// in __intmode_float(x) nodes, g_int_mode is switched off (g_intmode_floatemu
// on) around node_add() & co., and the wrapper switches integer mode back on
// while its own operand is generated. "AND Rx, NAN_VALUE" is rewritten to
// "AND Rx, BOXED_TESTMASK" everywhere in integer mode (NAN_VALUE names the
// tag 0x7F000000): in reused float code a float from 1.7e38 up, Inf or NaN
// would read as boxed, any other float as a number.
// ============================================================================
#include <limits.h>
#include <ctype.h>
#include "v32lua.h"

bool g_int_mode            = false;
bool g_cli_numbers_set     = false;
bool g_lex_number_is_float = false;
bool g_intmode_floatemu    = false;

#define WRAPPER_NAME "__intmode_float"
#define VALUE_WRAPPER "__intmode_value"   // an argument of a hardware API call
#define RAW_WRAPPER   "__intmode_raw"     // a raw-word argument (a color)

static bool is_wrapper_name (const char *n)
{
    return strcmp (n, WRAPPER_NAME) == 0 || strcmp (n, VALUE_WRAPPER) == 0 ||
           strcmp (n, RAW_WRAPPER) == 0;
}

// ----------------------------------------------------------------------------
// Options, runtime flag, defines
// ----------------------------------------------------------------------------
bool intmode_asm_flag (const char *name, size_t len)
{
    return len == 7 && strncmp (name, "INTMODE", 7) == 0 && g_int_mode;
}

void intmode_settle_options (void)
{
    if (!g_int_mode) return;
    if (runtime_req.needs_pico8 || runtime_req.needs_tic80) {
        compiler_error (ERR_SEMANTIC, -1,
            "--int works with the native vircon32 API only: PICO-8 and TIC-80 programs "
            "need float numbers (PICO-8's are 16.16 fixed point)");
    }
}

// The define block of emit_variable_map(), integer layout. Same names, same
// order, plus BOXED_TESTMASK. Returns the number of lines beyond the float
// block's (for the source map).
int intmode_emit_defines (FILE *f)
{
    fprintf (f, "%%define  NAN_VALUE                0x7F000000 ; --int: the tag of a boxed value (AND BOXED_TESTMASK)\n");
    fprintf (f, "%%define  BOXED_TESTMASK           0xFF000000 ; --int: isolates the tag byte\n");
    fprintf (f, "%%define  BOXED_CATEGORY           0x00800000 ; RAM(1), ROM(0)\n");
    fprintf (f, "%%define  BOXED_TYPE               0x00400000 ; TABLE/FUNCTION (0), STRING (1)\n");
    fprintf (f, "%%define  BOXED_DATA               0xFFC00000 ; common bitmask to indicate boxed data\n");
    fprintf (f, "%%define  BOXED_FUNCTION           0x7F000000 ; boxed lua function (ROM)\n");
    fprintf (f, "%%define  BOXED_ROMSTRING          0x7F400000 ; boxed lua string literal (ROM)\n");
    fprintf (f, "%%define  BOXED_TABLE              0x7F800000 ; boxed lua table (RAM)\n");
    fprintf (f, "%%define  BOXED_RAMSTRING          0x7FC00000 ; starting at offset 4\n");
    fprintf (f, "%%define  BOXED_NIL                0x7FC00000\n");
    fprintf (f, "%%define  BOXED_FALSE              0x7FC00001\n");
    fprintf (f, "%%define  BOXED_BOOLEAN            0x7FC00001\n");
    fprintf (f, "%%define  BOXED_TRUE               0x7FC00002\n");
    fprintf (f, "%%define  BOXED_TOMBSTONE          0x7FC00003 ; future feature\n");
    return 1;
}

// "AND Rx, NAN_VALUE" (the first half of every "is it boxed?" test) becomes
// "AND Rx, BOXED_TESTMASK" in integer mode; inside float code reused by
// integer mode (g_intmode_floatemu) both halves test the float NaN bits.
static bool word_at (const char *p, const char *w)
{
    size_t n = strlen (w);
    return strncmp (p, w, n) == 0 && !(isalnum ((unsigned char) p[n]) || p[n] == '_');
}

void intmode_rewrite_line (char *buf, size_t size)
{
    char *p = buf;
    while (*p == ' ' || *p == '\t') p++;
    bool is_and = word_at (p, "AND");
    if (!is_and) return;
    char *comma = strchr (p, ',');
    char *semi  = strchr (p, ';');
    if (comma == NULL || (semi != NULL && semi < comma)) return;
    char *q = comma + 1;
    while (*q == ' ' || *q == '\t') q++;
    if (!word_at (q, "NAN_VALUE")) return;
    // also in float code reused by integer mode: a float whose top byte is
    // 0x7F (>= 1.7e38, Inf, NaN) then reads as boxed, every other one as a number
    const char *with = "BOXED_TESTMASK";
    char tail[8192];
    snprintf (tail, sizeof tail, "%s", q + strlen ("NAN_VALUE"));
    snprintf (q, size - (size_t) (q - buf), "%s%s", with, tail);
}

bool intmode_line (char *line, size_t size)
{
    char *m = NULL, *p = line;
    while ((p = strstr (p, " ;#i")) != NULL) { m = p; p += 4; }
    if (m == NULL || (m[4] != ' ' && m[4] != '\n' && m[4] != '\r' && m[4] != '\0')) return true;
    if (!g_int_mode) {
        snprintf (m, size - (size_t) (m - line), "\n");
        return true;
    }
    char repl[512];
    const char *r = m + 4;
    while (*r == ' ') r++;
    snprintf (repl, sizeof repl, "%s", r);
    repl[strcspn (repl, "\r\n")] = '\0';
    if (repl[0] == '\0') return false;
    size_t ind = strspn (line, " \t");
    snprintf (line + ind, size - ind, "%s ; --int\n", repl);
    return true;
}

// ----------------------------------------------------------------------------
// Static typing
// ----------------------------------------------------------------------------
// The intrinsic a call names, or NULL: a static path that the program doesn't
// define itself (same shadowing rule as try_emit_call_intrinsic()).
static const char *call_name (ASTNode *call, char *buf)
{
    if (call == NULL || call->type != NODE_FUNCTION_CALL || call->as.call.is_method_call) return NULL;
    if (!resolve_static_path (call->as.call.target, buf)) return NULL;
    const char *aliased = resolve_intrinsic_alias (buf);
    if (aliased != NULL) { snprintf (buf, 256, "%s", aliased); return buf; }
    if (strchr (buf, '.') == NULL && !is_wrapper_name (buf)) {
        SymbolNode *own = resolve_function_symbol (buf);
        if (own != NULL && ((own->is_function && own->def_node != NULL && !own->is_c_native) ||
                            own->type != SYM_GLOBAL)) return NULL;
    }
    return buf;
}

static int arg_count (ASTNode *call)
{
    int n = 0;
    for (ASTNode *a = call->as.call.args_head; a != NULL; a = a->next) n++;
    return n;
}

static bool any_arg_float (ASTNode *call)
{
    for (ASTNode *a = call->as.call.args_head; a != NULL; a = a->next)
        if (expr_is_float (a)) return true;
    return false;
}

// math functions that take and give floats
static const char *const k_float_math[] = {
    "math.sin", "math.cos", "math.tan", "math.asin", "math.acos", "math.atan",
    "math.atan2", "math.sqrt", "math.exp", "math.log", "math.log10", "math.pow",
    "math.deg", "math.rad", "math.cosh", "math.sinh", "math.tanh", "math.ldexp", NULL
};

static bool in_list (const char *const *list, const char *s)
{
    for (int i = 0; list[i] != NULL; i++) if (strcmp (list[i], s) == 0) return true;
    return false;
}

// Does the call give a float?
static bool call_is_float (ASTNode *call)
{
    char buf[256] = {0};
    const char *n = call_name (call, buf);
    if (n == NULL) return false;
    if (strcmp (n, "float") == 0 || strcmp (n, "asfloat") == 0 || strcmp (n, WRAPPER_NAME) == 0) return true;
    if (in_list (k_float_math, n)) return true;
    if (strcmp (n, "math.abs") == 0 || strcmp (n, "math.min") == 0 || strcmp (n, "math.max") == 0 ||
        strcmp (n, "math.fmod") == 0)
        return any_arg_float (call);
    if (strcmp (n, "math.random") == 0) return arg_count (call) == 0;
    return false;
}

static bool is_math_const (ASTNode *e, const char *key)
{
    if (e == NULL || e->type != NODE_TABLE_GET) return false;
    ASTNode *t = e->as.table_get.table_expr, *k = e->as.table_get.key;
    if (t == NULL || t->type != NODE_IDENTIFIER || strcmp (t->as.id.name, "math") != 0) return false;
    if (resolve_symbol ("math") != NULL && resolve_symbol ("math")->type != SYM_GLOBAL) return false;
    return k != NULL && k->type == NODE_STRING && strcmp (k->as.string_val.value, key) == 0;
}

// A read of a float hardware port: ioports.gpu.scaleX / scaleY / angle,
// ioports.spu.volume / chanvolume / chanspeed
static bool is_float_port (ASTNode *e)
{
    char buf[256] = {0};
    if (e == NULL || e->type != NODE_TABLE_GET) return false;
    if (!resolve_static_path (e, buf) || strncmp (buf, "ioports.", 8) != 0) return false;
    if (resolve_symbol ("ioports") != NULL) return false;
    for (int i = 0; ioports[i].lua_path != NULL; i++)
        if (strcmp (buf, ioports[i].lua_path) == 0)
            return (ioports[i].type & IOPORT_TYPE_FLOAT) == IOPORT_TYPE_FLOAT;
    return false;
}

// Surely a number, so never nil, false or a string (and so always true in a condition)
static bool surely_number (ASTNode *e)
{
    if (e == NULL) return false;
    switch (e->type) {
        case NODE_NUMBER:
        case NODE_ADD: case NODE_SUB: case NODE_MUL: case NODE_DIV:
        case NODE_MOD: case NODE_FLOORDIV: case NODE_POW:
        case NODE_BAND: case NODE_BOR: case NODE_BXOR:
            return true;
        case NODE_UNARY:
            return e->as.unary.operator == OP_UNM;
        default:
            return expr_is_float (e);
    }
}

// `cond and x or y` with two numbers: Lua's way to write cond ? x : y, and the
// chain `c1 and x or c2 and y or z`, which parses as ((c1 and x) or (c2 and y)) or z.
// A float anywhere in it makes the choice a float, as in any other operator;
// without this the choice was cut to an integer (`big and n * 0.5 or 1.0`).
static bool choice_arms (ASTNode *e, bool *has_float)     // c and x, or several of them joined by or
{
    if (e == NULL) return false;
    if (e->type == NODE_OR)
        return choice_arms (e->as.binary.left, has_float) && choice_arms (e->as.binary.right, has_float);
    if (e->type != NODE_AND || !surely_number (e->as.binary.right)) return false;
    if (expr_is_float (e->as.binary.right)) *has_float = true;
    return true;
}

static bool is_float_choice (ASTNode *e)
{
    bool has_float = false;
    if (e->type != NODE_OR || !choice_arms (e->as.binary.left, &has_float)) return false;
    return surely_number (e->as.binary.right) && (has_float || expr_is_float (e->as.binary.right));
}

static void gen_choice_arms (ASTNode *e, int reg, const char *done)
{
    if (e->type == NODE_OR) {
        gen_choice_arms (e->as.binary.left,  reg, done);
        gen_choice_arms (e->as.binary.right, reg, done);
        return;
    }
    char next[128];
    snprintf (next, sizeof next, "__%s_choice_next_%d", get_current_function_name (), get_next_label ());
    generate_cond_jump (e->as.binary.left, false, next);
    intmode_gen_float (e->as.binary.right, reg);
    ensure_in_register (reg);
    emit_asm ("JMP %s\n", done);
    emit_asm ("%s:\n", next);
}

bool expr_is_float (ASTNode *e)
{
    if (!g_int_mode || e == NULL) return false;
    switch (e->type) {
        case NODE_OR:
            return is_float_choice (e);
        case NODE_NUMBER:
            return e->as.number.is_float;
        case NODE_ADD: case NODE_SUB: case NODE_MUL: case NODE_DIV:
        case NODE_MOD: case NODE_FLOORDIV: case NODE_POW:
            return expr_is_float (e->as.binary.left) || expr_is_float (e->as.binary.right);
        case NODE_UNARY:
            return e->as.unary.operator == OP_UNM && expr_is_float (e->as.unary.operand);
        case NODE_IDENTIFIER: {
            SymbolNode *s = resolve_symbol (e->as.id.name);
            return s != NULL && s->is_float && s->inline_value == NULL;
        }
        case NODE_FUNCTION_CALL:
            return call_is_float (e);
        case NODE_TABLE_GET:
            return is_math_const (e, "pi") || is_math_const (e, "e") || is_float_port (e);
        default:
            return false;
    }
}

bool intmode_compare_is_float (ASTNode *node)
{
    return g_int_mode && node != NULL && node->type == NODE_RELATIONAL &&
           (expr_is_float (node->as.binary.left) || expr_is_float (node->as.binary.right));
}

// ----------------------------------------------------------------------------
// Wrappers and the float-mode generator
// ----------------------------------------------------------------------------
ASTNode *intmode_wrap (ASTNode *e)
{
    ASTNode *w = make_node (NODE_FUNCTION_CALL);
    w->line_number = e->line_number;
    w->as.call.target = make_node_ident (WRAPPER_NAME);
    w->as.call.args_head = e;
    w->as.call.return_count = 1;
    return w;
}

void intmode_unwrap (ASTNode *w)
{
    if (w == NULL) return;
    free (w->as.call.target);
    free (w);
}

bool intmode_is_wrapper (ASTNode *e)
{
    return e != NULL && e->type == NODE_FUNCTION_CALL && e->as.call.target != NULL &&
           e->as.call.target->type == NODE_IDENTIFIER &&
           strcmp (e->as.call.target->as.id.name, WRAPPER_NAME) == 0;
}

bool intmode_emu_begin (void)
{
    bool saved = g_intmode_floatemu;
    g_int_mode = false;
    g_intmode_floatemu = true;
    return saved;
}

void intmode_emu_end (bool saved)
{
    g_int_mode = true;
    g_intmode_floatemu = saved;
}

// Runs the float-mode code for `node` (a binary operator or a call) with its
// operands / arguments wrapped, into `reg`.
static void emit_via_float_mode (ASTNode *node, int reg)
{
    ASTNode *orig_l = NULL, *orig_r = NULL, *orig_args = NULL;
    ASTNode *wraps[32];
    int nw = 0;
    if (node->type == NODE_FUNCTION_CALL) {
        orig_args = node->as.call.args_head;
        ASTNode *head = NULL, *tail = NULL;
        for (ASTNode *a = orig_args; a != NULL && nw < 32; a = a->next) {
            ASTNode *w = intmode_wrap (a);
            wraps[nw++] = w;
            if (tail) tail->next = w; else head = w;
            tail = w;
        }
        node->as.call.args_head = head;
    } else {
        orig_l = node->as.binary.left;
        orig_r = node->as.binary.right;
        node->as.binary.left  = wraps[nw++] = intmode_wrap (orig_l);
        node->as.binary.right = wraps[nw++] = intmode_wrap (orig_r);
    }

    bool saved = intmode_emu_begin ();
    if (node->type == NODE_FUNCTION_CALL) {
        try_emit_call_intrinsic (node, reg);
    } else {
        generate_asm (node, reg);
    }
    intmode_emu_end (saved);

    if (node->type == NODE_FUNCTION_CALL) node->as.call.args_head = orig_args;
    else { node->as.binary.left = orig_l; node->as.binary.right = orig_r; }
    for (int i = 0; i < nw; i++) intmode_unwrap (wraps[i]);
}

// ----------------------------------------------------------------------------
// Values
// ----------------------------------------------------------------------------
static void emit_float_bits (double v, int reg)
{
    float    f = (float) v;
    uint32_t bits;
    memcpy (&bits, &f, 4);
    emit_asm ("MOV R%d, 0x%08X ; %.9g\n", reg, bits, v);
}

static int32_t int_literal (ASTNode *node)
{
    double v = node->as.number.val;
    int32_t r;
    if (node->as.number.is_float) {
        // a float literal where an integer is wanted: truncated, saturated
        if (v >= (double) INT_MODE_MAX) r = INT_MODE_MAX;
        else if (v <= (double) INT_MODE_MIN) r = INT_MODE_MIN;
        else r = (int32_t) v;
        return r;
    }
    if (v > 4294967295.0 || v < -2147483648.0) {
        compiler_error (ERR_SEMANTIC, node->line_number,
            "--int: the integer %.0f does not fit in 32 bits", v);
    }
    // hex literals wrap like Lua's: 0xFFFFFFFF is -1
    r = (int32_t) (uint32_t) (int64_t) v;
    if (r > INT_MODE_MAX) {
        compiler_warning (ERR_SEMANTIC, node->line_number,
            "--int: %.0f is in the range kept for strings, tables and functions "
            "(0x7F000000..0x7FFFFFFF); it will not read back as a number", v);
    }
    return r;
}

void intmode_number (ASTNode *node, int dest_reg)
{
    int32_t v = int_literal (node);
    // The stock assembler refuses the decimal -2147483648 ("number out of
    // range for a 32-bit integer"), so the most negative integer is
    // written in hexadecimal.
    if (v == INT_MODE_MIN && node->as.number.is_float)
        emit_asm ("MOV R%d, 0x80000000 ; %.9g as an integer\n", dest_reg, node->as.number.val);
    else if (v == INT_MODE_MIN)
        emit_asm ("MOV R%d, 0x80000000\n", dest_reg);
    else if (node->as.number.is_float)
        emit_asm ("MOV R%d, %d ; %.9g as an integer\n", dest_reg, v, node->as.number.val);
    else
        emit_asm ("MOV R%d, %d\n", dest_reg, v);
}

bool intmode_identifier (ASTNode *node, int dest_reg)
{
    SymbolNode *s = resolve_symbol (node->as.id.name);
    if (s == NULL || !s->is_float || s->inline_value != NULL) return false;
    emit_load_variable (node->as.id.name, dest_reg);
    ensure_in_register (dest_reg);
    emit_asm ("CFI R%d ; float local -> integer\n", dest_reg);
    return true;
}

static void emit_float_call (ASTNode *call, int reg);

void intmode_gen_float (ASTNode *e, int reg)
{
    switch (e->type) {
        case NODE_NUMBER:
            emit_float_bits (e->as.number.val, reg);
            return;
        case NODE_ADD: case NODE_SUB: case NODE_MUL: case NODE_DIV:
        case NODE_MOD: case NODE_FLOORDIV: case NODE_POW:
            if (expr_is_float (e)) { emit_via_float_mode (e, reg); return; }
            break;
        case NODE_UNARY:
            if (e->as.unary.operator == OP_UNM && expr_is_float (e->as.unary.operand)) {
                intmode_gen_float (e->as.unary.operand, reg);
                ensure_in_register (reg);
                emit_asm ("FSGN R%d\n", reg);
                return;
            }
            break;
        case NODE_IDENTIFIER: {
            SymbolNode *s = resolve_symbol (e->as.id.name);
            if (s != NULL && s->is_float && s->inline_value == NULL) {
                emit_load_variable (e->as.id.name, reg);
                ensure_in_register (reg);
                return;
            }
            break;
        }
        case NODE_FUNCTION_CALL:
            if (call_is_float (e)) { emit_float_call (e, reg); return; }
            break;
        case NODE_OR: {
            if (!is_float_choice (e)) break;
            char done[128];
            snprintf (done, sizeof done, "__%s_choice_end_%d", get_current_function_name (), get_next_label ());
            ensure_in_register (reg);
            gen_choice_arms (e->as.binary.left, reg, done);
            intmode_gen_float (e->as.binary.right, reg);
            ensure_in_register (reg);
            emit_asm ("%s:\n", done);
            return;
        }
        case NODE_TABLE_GET:
            if (is_math_const (e, "pi") || is_math_const (e, "e")) {
                runtime_req.needs_math = true;
                emit_asm ("MOV R%d, [__const_math_%s]\n", reg, e->as.table_get.key->as.string_val.value);
                return;
            }
            if (is_float_port (e)) {
                // the float-mode read: the port's float bits as they are
                bool saved = intmode_emu_begin ();
                generate_asm (e, reg);
                intmode_emu_end (saved);
                ensure_in_register (reg);
                return;
            }
            break;
        default:
            break;
    }
    // an integer (or a numeric string): converted
    generate_asm (e, reg);
    ensure_in_register (reg);
    emit_arith_coerce (reg, e);
    emit_asm ("CIF R%d ; integer -> float\n", reg);
}

// ----------------------------------------------------------------------------
// Arithmetic
// ----------------------------------------------------------------------------
static bool int_lit (ASTNode *e, int32_t *v)
{
    if (e == NULL || e->type != NODE_NUMBER || e->as.number.is_float) return false;
    *v = int_literal (e);
    return true;
}

static void labels (char *a, char *b, const char *what)
{
    int id = get_next_label ();
    const char *ctx = get_current_function_name ();
    snprintf (a, 128, "__%s_%s_%d", ctx, what, id);
    if (b) snprintf (b, 128, "__%s_%s_done_%d", ctx, what, id);
}

// left in dest, right in a register (*rr) or an immediate (*imm, *rr = -1)
static void eval_operands (ASTNode *node, int dest, int *rr, int32_t *imm)
{
    ASTNode *l = node->as.binary.left, *r = node->as.binary.right;
    generate_asm (l, dest);
    ensure_in_register (dest);
    if (int_lit (r, imm)) {
        emit_arith_coerce (dest, l);
        *rr = -1;
        return;
    }
    emit_asm ("PUSH R%d ; spill left operand (protect across possible nested CALL in right operand)\n", dest);
    int right = allocate_register ();
    mark_register_live (right, 1);
    generate_asm (r, right);
    ensure_in_register (right);
    emit_asm ("POP R%d ; reload spilled left operand\n", dest);
    emit_arith_coerce (dest, l);
    emit_arith_coerce (right, r);
    *rr = right;
}

static void src_text (char *buf, int rr, int32_t imm)
{
    if (rr < 0) snprintf (buf, 32, "%d", imm);
    else        snprintf (buf, 32, "R%d", rr);
}

// x / 0, x // 0: the largest integer of x's sign (0 counts as positive), as
// float mode saturates to +-math.huge
static void emit_div_zero_guard (int dest, int rr, char *done)
{
    char ok[128];
    labels (ok, done, "idiv");
    emit_asm ("JT R%d, %s ; divisor is not zero\n", rr, ok);
    int t = allocate_register ();
    emit_asm ("MOV R%d, R%d\n", t, dest);
    emit_asm ("ILT R%d, 0 ; negative dividend?\n", t);
    emit_asm ("MOV R%d, %d ; x / 0 = math.maxinteger\n", dest, INT_MODE_MAX);
    emit_asm ("JF R%d, %s\n", t, done);
    emit_asm ("MOV R%d, 0x80000000 ; -x / 0 = math.mininteger\n", dest);
    emit_asm ("JMP %s\n", done);
    emit_asm ("%s:\n", ok);
    unlock_register (t);
}

void intmode_binary (ASTNode *node, int dest_reg)
{
    if (expr_is_float (node)) {
        intmode_gen_float (node, dest_reg);
        ensure_in_register (dest_reg);
        emit_asm ("CFI R%d ; float -> integer\n", dest_reg);
        return;
    }
    int rr = -1; int32_t imm = 0;    // rr < 0: no register to unlock at the end
    char src[32], done[128];
    bool lit = false;
    switch (node->type) {
        case NODE_ADD: case NODE_SUB: case NODE_MUL: {
            eval_operands (node, dest_reg, &rr, &imm);
            src_text (src, rr, imm);
            const char *op = node->type == NODE_ADD ? "IADD" : node->type == NODE_SUB ? "ISUB" : "IMUL";
            emit_asm ("%s R%d, %s\n", op, dest_reg, src);
            break;
        }
        case NODE_DIV: case NODE_FLOORDIV: {
            eval_operands (node, dest_reg, &rr, &imm);
            lit = rr < 0;
            if (lit && imm == 0) {
                // a literal zero divisor: the same saturation, decided now
                int t = allocate_register ();
                char zl[128];
                labels (zl, done, "idiv0");
                emit_asm ("MOV R%d, R%d\n", t, dest_reg);
                emit_asm ("ILT R%d, 0\n", t);
                emit_asm ("MOV R%d, %d\n", dest_reg, INT_MODE_MAX);
                emit_asm ("JF R%d, %s\n", t, done);
                emit_asm ("MOV R%d, 0x80000000 ; math.mininteger\n", dest_reg);
                emit_asm ("%s:\n", done);
                unlock_register (t);
                break;
            }
            done[0] = '\0';
            if (!lit) emit_div_zero_guard (dest_reg, rr, done);
            src_text (src, rr, imm);
            if (node->type == NODE_DIV) {
                // `/` truncates toward zero, like C
                emit_asm ("IDIV R%d, %s\n", dest_reg, src);
            } else if (lit && imm == 1) {
                // x // 1 == x
            } else {
                // `//` floors: q = trunc(a / b), minus 1 when the remainder
                // is not zero and has the opposite sign of b
                int t = allocate_register ();
                char exact[128];
                labels (exact, NULL, "fdiv_exact");
                emit_asm ("MOV R%d, R%d\n", t, dest_reg);
                emit_asm ("IMOD R%d, %s ; remainder\n", t, src);
                emit_asm ("IDIV R%d, %s\n", dest_reg, src);
                emit_asm ("JF R%d, %s ; exact\n", t, exact);
                emit_asm ("XOR R%d, %s\n", t, src);
                emit_asm ("ILT R%d, 0 ; signs differ: 1\n", t);
                emit_asm ("ISUB R%d, R%d ; floor\n", dest_reg, t);
                emit_asm ("%s:\n", exact);
                unlock_register (t);
            }
            if (done[0]) emit_asm ("%s:\n", done);
            break;
        }
        case NODE_MOD: {
            eval_operands (node, dest_reg, &rr, &imm);
            lit = rr < 0;
            if (lit && imm == 0) { emit_asm ("MOV R%d, 0 ; a %% 0 = 0\n", dest_reg); break; }
            if (lit && imm > 0 && (imm & (imm - 1)) == 0) {
                // a positive power of two: floor modulo is the low bits
                emit_asm ("AND R%d, %d ; %% %d\n", dest_reg, imm - 1, imm);
                break;
            }
            char zero[128];
            labels (zero, done, "imod");
            if (!lit) {
                emit_asm ("JT R%d, %s ; divisor is not zero\n", rr, zero);
                emit_asm ("MOV R%d, 0 ; a %% 0 = 0\n", dest_reg);
                emit_asm ("JMP %s\n", done);
                emit_asm ("%s:\n", zero);
            }
            src_text (src, rr, imm);
            // floor modulo: the remainder takes the sign of b
            int t = allocate_register ();
            emit_asm ("IMOD R%d, %s\n", dest_reg, src);
            emit_asm ("JF R%d, %s ; exact\n", dest_reg, done);
            emit_asm ("MOV R%d, R%d\n", t, dest_reg);
            emit_asm ("XOR R%d, %s\n", t, src);
            emit_asm ("ILT R%d, 0 ; signs differ?\n", t);
            emit_asm ("JF R%d, %s\n", t, done);
            emit_asm ("IADD R%d, %s\n", dest_reg, src);
            emit_asm ("%s:\n", done);
            unlock_register (t);
            break;
        }
        case NODE_POW: {
            eval_operands (node, dest_reg, &rr, &imm);
            if (rr < 0 && imm == 2) { emit_asm ("IMUL R%d, R%d ; x ^ 2\n", dest_reg, dest_reg); break; }
            if (rr < 0 && imm == 1) break;
            runtime_req.needs_math = true;
            emit_asm ("PUSH R%d\n", dest_reg);
            if (rr < 0) emit_asm ("MOV R%d, %d\n", dest_reg, imm);
            else        emit_asm ("MOV R%d, R%d\n", dest_reg, rr);
            emit_asm ("PUSH R%d\n", dest_reg);
            emit_asm ("CALL __builtin_ipow ; integer power\n");
            emit_asm ("IADD SP, 2\n");
            emit_asm ("MOV R%d, R0\n", dest_reg);
            break;
        }
        default:
            compiler_error (ERR_INTERNAL, node->line_number, "intmode_binary: unexpected node");
    }
    if (rr >= 0) unlock_register (rr);
}

void intmode_unm (ASTNode *node, int dest_reg)
{
    ASTNode *o = node->as.unary.operand;
    if (expr_is_float (o)) {
        intmode_gen_float (o, dest_reg);
        ensure_in_register (dest_reg);
        emit_asm ("FSGN R%d\n", dest_reg);
        emit_asm ("CFI R%d ; float -> integer\n", dest_reg);
        return;
    }
    generate_asm (o, dest_reg);
    ensure_in_register (dest_reg);
    emit_arith_coerce (dest_reg, o);
    emit_asm ("ISGN R%d\n", dest_reg);
}

// ----------------------------------------------------------------------------
// Bitwise operators: on the integer itself
// ----------------------------------------------------------------------------
static ASTNode *fold_int (ASTNode *node, int32_t v)
{
    ASTNode *n = make_node (NODE_NUMBER);
    n->line_number = node->line_number;
    n->as.number.val = v;
    return n;
}

static void emit_shift (int dest, ASTNode *count, bool left, int t, int u)
{
    int32_t n;
    if (int_lit (count, &n)) {
        if (!left) n = -n;
        if (n >= 32 || n <= -32) emit_asm ("MOV R%d, 0 ; shifted out\n", dest);
        else if (n != 0)         emit_asm ("SHL R%d, %d\n", dest, n);
        return;
    }
    // t holds the count
    char zero[128], done[128];
    labels (zero, done, "shift");
    if (!left) emit_asm ("ISGN R%d ; >> n is << -n\n", t);
    emit_asm ("MOV R%d, R%d\n", u, t);
    emit_asm ("IABS R%d\n", u);
    emit_asm ("IGT R%d, 31 ; shifted out?\n", u);
    emit_asm ("JT R%d, %s\n", u, zero);
    emit_asm ("SHL R%d, R%d\n", dest, t);
    emit_asm ("JMP %s\n", done);
    emit_asm ("%s:\n", zero);
    emit_asm ("MOV R%d, 0\n", dest);
    emit_asm ("%s:\n", done);
}

void intmode_bitop (ASTNode *node, int dest_reg)
{
    if (node->type == NODE_UNARY) {           // ~x
        ASTNode *o = node->as.unary.operand;
        int32_t v;
        if (int_lit (o, &v)) { ASTNode *n = fold_int (node, ~v); intmode_number (n, dest_reg); free (n); return; }
        generate_asm (o, dest_reg);
        ensure_in_register (dest_reg);
        emit_arith_coerce (dest_reg, o);
        emit_asm ("XOR R%d, -1 ; ~x\n", dest_reg);
        return;
    }
    ASTNode *l = node->as.binary.left, *r = node->as.binary.right;
    int32_t a, b;
    if (int_lit (l, &a) && int_lit (r, &b)) {
        uint32_t x = (uint32_t) a, y = (uint32_t) b, z = 0;
        switch (node->type) {
            case NODE_BAND: z = x & y; break;
            case NODE_BOR:  z = x | y; break;
            case NODE_BXOR: z = x ^ y; break;
            case NODE_SHL:  z = (b >= 32 || b <= -32) ? 0 : b >= 0 ? x << b : x >> -b; break;
            case NODE_SHR: case NODE_LSHR:
                            z = (b >= 32 || b <= -32) ? 0 : b >= 0 ? x >> b : x << -b; break;
            case NODE_ROTL: b &= 31; z = b ? (x << b) | (x >> (32 - b)) : x; break;
            case NODE_ROTR: b &= 31; z = b ? (x >> b) | (x << (32 - b)) : x; break;
            default: break;
        }
        ASTNode *n = fold_int (node, (int32_t) z);
        n->as.number.val = (double) (int32_t) z;
        intmode_number (n, dest_reg);
        free (n);
        return;
    }
    int rr; int32_t imm = 0;
    char src[32];
    bool shift = node->type == NODE_SHL || node->type == NODE_SHR || node->type == NODE_LSHR;
    if (shift && int_lit (r, &imm)) {
        generate_asm (l, dest_reg);
        ensure_in_register (dest_reg);
        emit_arith_coerce (dest_reg, l);
        emit_shift (dest_reg, r, node->type == NODE_SHL, 0, 0);
        return;
    }
    eval_operands (node, dest_reg, &rr, &imm);
    src_text (src, rr, imm);
    switch (node->type) {
        case NODE_BAND: emit_asm ("AND R%d, %s\n", dest_reg, src); break;
        case NODE_BOR:  emit_asm ("OR R%d, %s\n",  dest_reg, src); break;
        case NODE_BXOR: emit_asm ("XOR R%d, %s\n", dest_reg, src); break;
        case NODE_SHL: case NODE_SHR: case NODE_LSHR: {
            int u = allocate_register ();
            emit_shift (dest_reg, r, node->type == NODE_SHL, rr, u);
            unlock_register (u);
            break;
        }
        case NODE_ROTL: case NODE_ROTR: {
            // (x << n) | (x >> (32 - n)), n & 31
            int t = allocate_register (), u = allocate_register ();
            if (rr < 0) emit_asm ("MOV R%d, %d\n", t, imm); else emit_asm ("MOV R%d, R%d\n", t, rr);
            if (node->type == NODE_ROTR) emit_asm ("ISGN R%d\n", t);
            emit_asm ("AND R%d, 31\n", t);
            emit_asm ("MOV R%d, R%d\n", u, dest_reg);
            emit_asm ("SHL R%d, R%d\n", dest_reg, t);
            emit_asm ("ISUB R%d, 32\n", t);
            emit_asm ("SHL R%d, R%d ; (n - 32 < 0: right)\n", u, t);
            emit_asm ("OR R%d, R%d\n", dest_reg, u);
            unlock_register (u); unlock_register (t);
            break;
        }
        default: break;
    }
    if (rr >= 0) unlock_register (rr);
}

// ----------------------------------------------------------------------------
// Intrinsics
// ----------------------------------------------------------------------------
static ASTNode *only_arg (ASTNode *call, const char *name)
{
    ASTNode *a = call->as.call.args_head;
    if (a == NULL || a->next != NULL)
        compiler_error (ERR_SYNTAX, call->line_number, "%s() expects exactly one argument", name);
    return a;
}

// A float-giving call, as float bits, into reg.
static void emit_float_call (ASTNode *call, int reg)
{
    char buf[256] = {0};
    const char *n = call_name (call, buf);
    if (strcmp (n, WRAPPER_NAME) == 0) {
        // called from float code being reused (g_int_mode is off): the
        // operand is integer-mode code
        bool emu = !g_int_mode;
        if (emu) { g_int_mode = true; g_intmode_floatemu = false; }
        intmode_gen_float (call->as.call.args_head, reg);
        if (emu) { g_int_mode = false; g_intmode_floatemu = true; }
        return;
    }
    if (strcmp (n, "float") == 0) { intmode_gen_float (only_arg (call, "float"), reg); return; }
    if (strcmp (n, "asfloat") == 0) {
        ASTNode *a = only_arg (call, "asfloat");
        if (expr_is_float (a)) intmode_gen_float (a, reg);
        else { generate_asm (a, reg); ensure_in_register (reg); }
        return;
    }
    runtime_req.needs_math = true;
    if (strcmp (n, "math.abs") == 0) {
        intmode_gen_float (only_arg (call, "math.abs"), reg);
        ensure_in_register (reg);
        emit_asm ("FABS R%d\n", reg);
        return;
    }
    if (strcmp (n, "math.random") == 0) {
        // random() with no arguments: a float in [0, 1)
        emit_via_float_mode (call, reg);
        return;
    }
    // math.sin & co., math.min / max / fmod with a float argument
    emit_via_float_mode (call, reg);
}

static void emit_int_minmax (ASTNode *call, int dest, bool is_max)
{
    ASTNode *a = call->as.call.args_head;
    if (a == NULL)
        compiler_error (ERR_SYNTAX, call->line_number, "math.%s() expects at least one argument", is_max ? "max" : "min");
    generate_asm (a, dest);
    ensure_in_register (dest);
    emit_arith_coerce (dest, a);
    for (a = a->next; a != NULL; a = a->next) {
        int32_t v;
        if (int_lit (a, &v)) { emit_asm ("%s R%d, %d\n", is_max ? "IMAX" : "IMIN", dest, v); continue; }
        emit_asm ("PUSH R%d\n", dest);
        int r = allocate_register ();
        mark_register_live (r, 1);
        generate_asm (a, r);
        ensure_in_register (r);
        emit_asm ("POP R%d\n", dest);
        emit_arith_coerce (r, a);
        emit_asm ("%s R%d, R%d\n", is_max ? "IMAX" : "IMIN", dest, r);
        unlock_register (r);
    }
}

// ----------------------------------------------------------------------------
// The hardware API (spr, rect, btn, key, mouse, music, sfx, tilemap, ...)
// ----------------------------------------------------------------------------
// Its code generators and runtime routines (vircon32.s, v32kbd.s, v32mouse.s)
// are float code, used as they are: the call is generated in float mode with
// each argument converted to float (a number by CIF; a string, table,
// boolean or nil passes as it is), and every number it gives back is
// converted to an integer (CFI). Numbers through the API are therefore exact
// up to 2^24. A raw-word argument (a color) passes as the integer itself.
// Hardware ports (ioports.*), memcard.*, system.* and print(x, y, v) are
// integer code instead (core.c, memcard.c, timing.c, print.c).
enum { API_NONE = 0, API_PLAIN, API_RGBA };

static int api_call_kind (ASTNode *node, const char *name)
{
    if (!runtime_req.needs_vircon32 || runtime_req.needs_pico8 || runtime_req.needs_tic80) return API_NONE;
    static const char *const exact[] = {
        "spr", "rect", "rectfill", "btn", "btnp", "key", "keyp", "mouse",
        "ioports.gpu.clear", "ioports.gpu.draw", "ioports.gpu.blending",
        "ioports.spu.cmd", "ioports.spu.command", NULL
    };
    static const char *const prefix[] = { "music.", "sfx.", "tilemap.", "kbd.", "mouse.", NULL };
    (void) node;
    if (strcmp (name, "rgba") == 0) return API_RGBA;
    if (in_list (exact, name)) return API_PLAIN;
    for (int i = 0; prefix[i] != NULL; i++)
        if (strncmp (name, prefix[i], strlen (prefix[i])) == 0) return API_PLAIN;
    return API_NONE;
}

// Is argument `i` (0-based) of the call a raw 32-bit word (a color)?
static bool api_raw_argument (const char *name, int i, int argc)
{
    if (strcmp (name, "spr") == 0) return i == 6;
    if (strcmp (name, "rect") == 0 || strcmp (name, "rectfill") == 0) return i == 4;
    if (strcmp (name, "ioports.gpu.clear") == 0) return argc == 1 && i == 0;
    return false;
}

// Left as it is: a literal (the generators fold literals and read mode names
// such as "add"), and a --#sound / --#texture / --#tilemap name.
static bool api_keep_argument (ASTNode *a)
{
    switch (a->type) {
        case NODE_NUMBER: case NODE_STRING: case NODE_NIL: case NODE_BOOLEAN:
            return true;
        case NODE_UNARY:
            return a->as.unary.operator == OP_UNM && a->as.unary.operand->type == NODE_NUMBER;
        case NODE_IDENTIFIER: {
            if (tilemap_resolve_name (a) != NULL) return true;
            SymbolNode *sym = resolve_symbol (a->as.id.name);
            return sym != NULL && sym->is_cart_resource;
        }
        default:
            return false;
    }
}

static ASTNode *wrap_as (ASTNode *e, const char *wrapper)
{
    ASTNode *w = intmode_wrap (e);
    free (w->as.call.target);
    w->as.call.target = make_node_ident (wrapper);
    return w;
}

// The argument (integer-mode code) as the float code expects it.
static void emit_api_argument (ASTNode *w, int reg, bool raw)
{
    bool emu = !g_int_mode;
    if (emu) { g_int_mode = true; g_intmode_floatemu = false; }
    ASTNode *a = w->as.call.args_head;
    if (raw) {
        generate_asm (a, reg);
        ensure_in_register (reg);
    } else if (expr_is_float (a)) {
        intmode_gen_float (a, reg);
        ensure_in_register (reg);
    } else {
        generate_asm (a, reg);
        ensure_in_register (reg);
        char num[128], done[128];
        labels (num, done, "api_arg");
        emit_asm ("MOV  R0, R%d\n", reg);
        emit_asm ("AND  R0, BOXED_TESTMASK\n");
        emit_asm ("IEQ  R0, NAN_VALUE\n");
        emit_asm ("JT   R0, %s ; a string, table, boolean or nil: as it is\n", done);
        emit_asm ("CIF  R%d ; --int: a number, as the float the API takes\n", reg);
        emit_asm ("%s:\n", done);
        (void) num;
    }
    if (emu) { g_int_mode = false; g_intmode_floatemu = true; }
}

// rgba() under --int (the float generator reused): when `arg` is the
// wrapper of a component that is an integer-mode expression, its value is
// left in `reg` as the integer-mode code made it (no CIF), and true is
// returned; the caller clamps a number to 0..255 with IMAX/IMIN and sends
// anything else down the float path as before. False: not such a wrapper
// (a float expression, or not --int), nothing is emitted.
bool intmode_rgba_int_component (ASTNode *arg, int reg)
{
    if (!g_intmode_floatemu || arg == NULL || arg->type != NODE_FUNCTION_CALL) return false;
    char buf[256] = {0};
    const char *n = call_name (arg, buf);
    if (n == NULL || strcmp (n, VALUE_WRAPPER) != 0) return false;
    ASTNode *a = arg->as.call.args_head;
    if (a == NULL || expr_is_float (a)) return false;
    bool emu = !g_int_mode;
    if (emu) { g_int_mode = true; g_intmode_floatemu = false; }
    generate_asm (a, reg);
    ensure_in_register (reg);
    if (emu) { g_int_mode = false; g_intmode_floatemu = true; }
    return true;
}

// A value the float code gave back (register r, or the memory slot `slot`
// through r): a number becomes an integer, anything else stays.
static void emit_api_result (int r, int scratch, const char *slot)
{
    char num[128], done[128];
    labels (num, done, "api_ret");
    if (slot != NULL) emit_asm ("MOV  R%d, %s\n", r, slot);
    emit_asm ("MOV  R%d, R%d\n", scratch, r);
    emit_asm ("AND  R%d, BOXED_TESTMASK\n", scratch);
    emit_asm ("IEQ  R%d, NAN_VALUE\n", scratch);
    emit_asm ("JT   R%d, %s\n", scratch, done);
    emit_asm ("CFI  R%d ; --int: the API's float, as an integer\n", r);
    if (slot != NULL) emit_asm ("MOV  %s, R%d\n", slot, r);
    emit_asm ("%s:\n", done);
    (void) num;
}

static int emit_api_bridge (ASTNode *node, int kind, int dest_reg)
{
    char buf[256] = {0};
    const char *name = call_name (node, buf);
    ASTNode *orig = node->as.call.args_head, *head = NULL, *tail = NULL;
    ASTNode *wraps[32];
    int nw = 0, argc = arg_count (node), i = 0;
    for (ASTNode *a = orig, *next; a != NULL; a = next, i++) {
        next = a->next;
        ASTNode *x = a;
        if (nw < 32 && !api_keep_argument (a)) {
            x = wrap_as (a, api_raw_argument (name, i, argc) ? RAW_WRAPPER : VALUE_WRAPPER);
            wraps[nw++] = x;
        }
        if (tail) tail->next = x; else head = x;
        tail = x;
    }
    // the wrappers took each argument's place in the list; the arguments
    // keep their own `next` (intmode_wrap() leaves it alone)
    node->as.call.args_head = head;

    bool saved = intmode_emu_begin ();
    int n = try_emit_call_intrinsic (node, dest_reg);
    intmode_emu_end (saved);

    node->as.call.args_head = orig;
    for (int k = 0; k < nw; k++) intmode_unwrap (wraps[k]);

    if (kind == API_RGBA || n <= 0) return n;   // rgba(): a raw word already
    if (n == 1 && dest_reg != 0) {
        emit_api_result (dest_reg, 0, NULL);
        return n;
    }
    // the values a Lua call leaves: R0, R2, R3, then the extra slots
    int s1 = dest_reg == 1 ? 4 : 1, s2 = dest_reg == 5 ? 6 : 5;
    emit_asm ("PUSH R%d\n", s1);
    if (n > 3) emit_asm ("PUSH R%d\n", s2);
    if (dest_reg != 0) emit_api_result (dest_reg, s1, NULL);
    emit_api_result (0, s1, NULL);
    if (n > 1) emit_api_result (2, s1, NULL);
    if (n > 2) emit_api_result (3, s1, NULL);
    for (int k = 0; k + 3 < n; k++) {
        char slot[128];
        get_extra_return_slot_access (k, slot);
        emit_api_result (s2, s1, slot);
    }
    if (n > 3) emit_asm ("POP  R%d\n", s2);
    emit_asm ("POP  R%d\n", s1);
    return n;
}

// 0: not handled here. Otherwise the call's code is emitted (its value, an
// integer, in dest_reg unless dest_reg is 0) and 1 is returned.
int intmode_call_intrinsic (ASTNode *node, const char *name, int dest_reg)
{
    bool wrapper = strcmp (name, WRAPPER_NAME) == 0;
    if (strcmp (name, VALUE_WRAPPER) == 0 || strcmp (name, RAW_WRAPPER) == 0) {
        int reg = dest_reg != 0 ? dest_reg : allocate_register ();
        emit_api_argument (node, reg, strcmp (name, RAW_WRAPPER) == 0);
        if (dest_reg == 0) unlock_register (reg);
        return 1;
    }
    if (!g_int_mode && !wrapper) return 0;
    if (strcmp (name, "color") == 0 && is_color_intrinsic_call (node)) {
        // color(n): the integer already is the word
        ASTNode *a = only_arg (node, "color");
        if (dest_reg != 0) { generate_asm (a, dest_reg); ensure_in_register (dest_reg); }
        else { int r = allocate_register (); generate_asm (a, r); unlock_register (r); }
        return 1;
    }
    int api = api_call_kind (node, name);
    if (api != API_NONE) return emit_api_bridge (node, api, dest_reg);
    int reg = dest_reg != 0 ? dest_reg : allocate_register ();
    int ret = 1;

    if (wrapper) {
        emit_float_call (node, reg);
    }
    else if (call_is_float (node)) {
        // a float where an integer is wanted
        emit_float_call (node, reg);
        ensure_in_register (reg);
        emit_asm ("CFI R%d ; float -> integer\n", reg);
    }
    else if (strcmp (name, "int") == 0) {
        ASTNode *a = only_arg (node, "int");
        if (expr_is_float (a)) {
            intmode_gen_float (a, reg);
            ensure_in_register (reg);
            emit_asm ("CFI R%d ; int(): truncate\n", reg);
        } else {
            generate_asm (a, reg);
            ensure_in_register (reg);
            emit_arith_coerce (reg, a);
        }
    }
    else if (strcmp (name, "asint") == 0) {
        ASTNode *a = only_arg (node, "asint");
        if (expr_is_float (a)) intmode_gen_float (a, reg);
        else generate_asm (a, reg);
    }
    else if (strcmp (name, "math.floor") == 0 || strcmp (name, "math.ceil") == 0) {
        ASTNode *a = only_arg (node, name);
        runtime_req.needs_math = true;
        if (expr_is_float (a)) {
            intmode_gen_float (a, reg);
            ensure_in_register (reg);
            emit_asm ("%s R%d\n", name[5] == 'f' ? "FLR" : "CEIL", reg);
            emit_asm ("CFI R%d\n", reg);
        } else {
            generate_asm (a, reg);
            ensure_in_register (reg);
            emit_arith_coerce (reg, a);
        }
    }
    else if (strcmp (name, "math.abs") == 0) {
        ASTNode *a = only_arg (node, "math.abs");
        runtime_req.needs_math = true;
        generate_asm (a, reg);
        ensure_in_register (reg);
        emit_arith_coerce (reg, a);
        emit_asm ("IABS R%d\n", reg);
    }
    else if (strcmp (name, "math.max") == 0 || strcmp (name, "math.min") == 0) {
        runtime_req.needs_math = true;
        emit_int_minmax (node, reg, strcmp (name, "math.max") == 0);
    }
    else if (strcmp (name, "math.fmod") == 0) {
        // integers: C's truncating remainder; x fmod 0 = 0
        runtime_req.needs_math = true;
        ASTNode *a = node->as.call.args_head;
        if (a == NULL || a->next == NULL || a->next->next != NULL)
            compiler_error (ERR_SYNTAX, node->line_number, "math.fmod() expects two arguments");
        generate_asm (a, reg);
        ensure_in_register (reg);
        emit_asm ("PUSH R%d\n", reg);
        int r = allocate_register ();
        mark_register_live (r, 1);
        generate_asm (a->next, r);
        ensure_in_register (r);
        emit_asm ("POP R%d\n", reg);
        emit_arith_coerce (reg, a);
        emit_arith_coerce (r, a->next);
        char nz[128], done[128];
        labels (nz, done, "fmod");
        emit_asm ("JT R%d, %s\n", r, nz);
        emit_asm ("MOV R%d, 0\n", reg);
        emit_asm ("JMP %s\n", done);
        emit_asm ("%s:\n", nz);
        emit_asm ("IMOD R%d, R%d\n", reg, r);
        emit_asm ("%s:\n", done);
        unlock_register (r);
    }
    else if (strcmp (name, "math.modf") == 0 || strcmp (name, "math.frexp") == 0) {
        compiler_error (ERR_SEMANTIC, node->line_number,
            "--int: %s() is not available in integer mode", name);
    }
    else {
        ret = 0;
    }
    if (dest_reg == 0) unlock_register (reg);
    return ret;
}

// math.pi / math.e / math.huge / math.maxinteger / math.mininteger
bool intmode_math_constant (const char *key, int dest_reg)
{
    if (!g_int_mode) return false;
    if (strcmp (key, "pi") == 0 || strcmp (key, "e") == 0) {
        runtime_req.needs_math = true;
        if (dest_reg != 0) {
            emit_asm ("    MOV R%d, [__const_math_%s]\n", dest_reg, key);
            emit_asm ("    CFI R%d ; math.%s as an integer\n", dest_reg, key);
        }
        return true;
    }
    if (strcmp (key, "huge") == 0 || strcmp (key, "maxinteger") == 0) {
        if (dest_reg != 0) emit_asm ("    MOV R%d, %d ; math.%s\n", dest_reg, INT_MODE_MAX, key);
        return true;
    }
    if (strcmp (key, "mininteger") == 0) {
        if (dest_reg != 0) emit_asm ("    MOV R%d, 0x80000000 ; math.mininteger\n", dest_reg);
        return true;
    }
    return false;
}

// ----------------------------------------------------------------------------
// Assignment: does the value go to a float local (declared here with a float
// value, or an existing float local)?
// ----------------------------------------------------------------------------
bool intmode_store_is_float (ASTNode *target, ASTNode *value, bool is_local)
{
    if (!g_int_mode || target == NULL || target->type != NODE_IDENTIFIER) return false;
    if (is_local) return value != NULL && expr_is_float (value);
    SymbolNode *s = resolve_symbol (target->as.id.name);
    return s != NULL && s->is_float && s->inline_value == NULL;
}

// ----------------------------------------------------------------------------
// string.format with a float argument. The runtime's %f / %e / %g format
// integers in this mode, so with a literal format string a float argument
// of %f, %F, %e, %E, %g or %G is made text here (rounded to the precision
// the format gives, 6 if none; %g/%G without one: as tostring) and its
// specifier becomes %s, keeping the '-' flag and the width. A float for
// %s becomes text as tostring() gives it. Returns the new format (malloc'd)
// or NULL when nothing changes; prec[i] is the precision for argument i,
// or INT_MIN when argument i is not made text.
// ----------------------------------------------------------------------------
char *intmode_format_rewrite (const char *fmt, ASTNode *args, int *prec, int max_args)
{
    if (!g_int_mode || fmt == NULL) return NULL;
    bool any = false;
    int i = 0;
    for (ASTNode *a = args; a != NULL && i < max_args; a = a->next, i++) {
        prec[i] = INT_MIN;
        if (expr_is_float (a)) any = true;
    }
    if (!any) return NULL;
    size_t n = strlen (fmt);
    char *out = malloc (n + 1);
    size_t o = 0;
    bool changed = false;
    ASTNode *a = args;
    int argi = 0;
    for (size_t k = 0; k < n; ) {
        if (fmt[k] != '%') { out[o++] = fmt[k++]; continue; }
        if (k + 1 < n && fmt[k + 1] == '%') { out[o++] = '%'; out[o++] = '%'; k += 2; continue; }
        size_t start = k++;
        bool minus = false;
        while (k < n && strchr ("-+ #0", fmt[k])) { if (fmt[k] == '-') minus = true; k++; }
        size_t wstart = k;
        while (k < n && isdigit ((unsigned char) fmt[k])) k++;
        size_t wend = k;
        int p = -1;
        if (k < n && fmt[k] == '.') {
            k++; p = 0;
            while (k < n && isdigit ((unsigned char) fmt[k])) p = p * 10 + (fmt[k++] - '0');
        }
        char conv = k < n ? fmt[k++] : 0;
        bool flt = a != NULL && argi < max_args && expr_is_float (a);
        if (flt && conv != 0 && strchr ("fFeEgGs", conv)) {
            if (p < 0 && strchr ("fFeE", conv)) p = 6;   // %f is %.6f
            prec[argi] = p;                               // -1: as tostring
            out[o++] = '%';
            if (minus) out[o++] = '-';
            for (size_t w = wstart; w < wend; w++) out[o++] = fmt[w];
            out[o++] = 's';
            changed = true;
        } else {
            for (size_t c = start; c < k; c++) out[o++] = fmt[c];
        }
        if (a != NULL) a = a->next;
        argi++;
    }
    out[o] = 0;
    if (!changed) { free (out); return NULL; }
    return out;
}

// A float argument of string.format as text (see intmode_format_rewrite):
// prec -1 formats as tostring, 0..17 as %.Nf.
void intmode_float_text (ASTNode *arg, int prec, int reg)
{
    runtime_req.needs_strings = true;
    intmode_gen_float (arg, reg);
    ensure_in_register (reg);
    emit_asm ("PUSH R%d\n", reg);
    emit_asm ("MOV  R0, %d\n", prec);
    emit_asm ("PUSH R0 ; precision\n");
    emit_asm ("CALL __builtin_ftoa_float ; float -> text\n");
    emit_asm ("IADD SP, 2\n");
    emit_asm ("OR   R0, BOXED_RAMSTRING\n");
    emit_asm ("MOV  R%d, R0\n", reg);
}

// ----------------------------------------------------------------------------
// tostring / print / .. of a float: the float routine of the runtime
// ----------------------------------------------------------------------------
bool intmode_tostring_arg (ASTNode *arg, int reg)
{
    if (!g_int_mode || !expr_is_float (arg)) return false;
    runtime_req.needs_strings = true;
    intmode_gen_float (arg, reg);
    ensure_in_register (reg);
    emit_asm ("PUSH R%d\n", reg);
    emit_asm ("CALL __builtin_ftostring ; float -> string\n");
    emit_asm ("IADD SP, 1\n");
    emit_asm ("MOV R%d, R0\n", reg);
    return true;
}
