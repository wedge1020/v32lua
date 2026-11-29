#include "v32lua.h"

// ============================================================================
// FUNCTION DEFINITION: function name(params) ... end
// ============================================================================
void  node_function_def (ASTNode *node)
{
    const char *func_name = node->as.function_def.name;

    // --skip-fn / --#skip-fn: compile this function with an empty body.
    if (node->as.function_def.body != NULL && skip_fn_matches (func_name)) {
        node->as.function_def.body = NULL;
    }

    // --hook-fn: `if HOOK(params) then return end` goes first in the body.
    {
        const char *hook = (node->as.function_def.body != NULL) ? hook_fn_for (func_name) : NULL;
        ASTNode *b0 = node->as.function_def.body;
        if (hook != NULL && b0 != NULL && b0->type == NODE_IF && b0->as.if_stmt.condition != NULL &&
            b0->as.if_stmt.condition->type == NODE_FUNCTION_CALL &&
            b0->as.if_stmt.condition->as.call.target != NULL &&
            b0->as.if_stmt.condition->as.call.target->type == NODE_IDENTIFIER &&
            strcmp (b0->as.if_stmt.condition->as.call.target->as.id.name, hook) == 0)
            hook = NULL;                        // already inserted (node generated twice)
        if (hook != NULL) {
            ASTNode *args = NULL, *tail = NULL;
            for (ASTNode *pp = node->as.function_def.params; pp != NULL; pp = pp->next) {
                if (pp->type != NODE_IDENTIFIER || strcmp (pp->as.id.name, "...") == 0) continue;
                ASTNode *a = make_node_ident (pp->as.id.name);
                if (tail) tail->next = a; else args = a;
                tail = a;
            }
            ASTNode *call = make_node (NODE_FUNCTION_CALL);
            call->as.call.target         = make_node_ident (hook);
            call->as.call.is_method_call = 0;
            call->as.call.args_head      = args;
            ASTNode *ret = make_node (NODE_RETURN);
            ret->as.return_stmt.expressions_head = NULL;
            ret->as.return_stmt.parent_func_arg_count = 0;
            ASTNode *iff = make_node (NODE_IF);
            iff->as.if_stmt.condition = call;
            iff->as.if_stmt.if_body   = ret;
            iff->as.if_stmt.else_body = NULL;
            iff->next = node->as.function_def.body;
            node->as.function_def.body = iff;
        }
    }

    mark_global_as_function (node);

    // The body is emitted exactly where this node is generated. Only the
    // hoisting pass (generate_functions(), for plain top-level `function f`
    // statements) emits it outside any running code; EVERYWHERE else --
    // inside another function, or inside a file-scope block/expression that
    // runs as part of __global_scope_initialization (`do local x; function
    // f() end end`, `t = { f = function() end }`) -- execution would fall
    // straight into the body, so it must be jumped over. The old test
    // (context stack non-empty) missed the file-scope cases: tomb_of_the_tic
    // ran ui() during global init, celeste ran player.init with this = junk.
    bool is_nested_def = (context_stack_head != NULL) || !g_emitting_hoisted_functions;
    if (is_nested_def) {
        emit_asm("JMP __%s_skip\n", func_name);
    }

    int saved_base_spill_frame_offset = base_spill_frame_offset;
    int saved_spill_slot_for_reg[NUM_GPRS];
    int saved_register_use_distance[NUM_GPRS];
    memcpy(saved_spill_slot_for_reg, spill_slot_for_reg, sizeof(saved_spill_slot_for_reg));
    memcpy(saved_register_use_distance, register_use_distance, sizeof(saved_register_use_distance));

    // The body runs in its own frame, whenever it's called -- not in the
    // middle of whatever expression encloses its definition. So it starts
    // with every register free, whatever that enclosing code holds: a
    // `u = function(m) ... end` inside a nested table constructor used to
    // inherit the constructor's live, PINNED registers (5 of 13 in
    // witchem_up's enemy_def), and under that pressure the allocator's
    // last-resort steal handed out registers still in use -- `m.t - m.smove`
    // came out as FSUB R1, R1. Restored below for the enclosing code.
    int saved_register_inventory[NUM_GPRS];
    int saved_register_pinned[NUM_GPRS];
    memcpy(saved_register_inventory, register_inventory, sizeof(saved_register_inventory));
    memcpy(saved_register_pinned, register_pinned, sizeof(saved_register_pinned));
    for (int i = 1; i < NUM_GPRS; i++) {
        register_inventory[i] = 0;
        register_pinned[i]    = 0;
    }

    push_function_context (func_name, node);

    if (g_debug_mode) {
        snprintf(g_current_label, sizeof(g_current_label), "func_%s", func_name);
    }

    bool hint_outer_escapes = hints_fn_begin();
    src_marker_reset();
    // -g: the prologue belongs to the line of the 'function' keyword. Without this the first instructions of a function that
    // has no earlier statement carry no ';@src' at all, v32opt gives them ';@src -' right after the label, and v32as takes that
    // for the end of the function (its variables end up with no function and no range).
    if (g_debug_mode && node->line_number > 0) g_current_lua_line = node->line_number;
    emit_asm("__function_%s:\n", func_name);

    int num_locals = count_function_locals(node->as.function_def.body);
    emit_asm("PUSH BP\n");
    emit_asm("MOV BP, SP\n");

    reset_spill_slots(-(num_locals + 1));
    int total_stack = num_locals + NUM_GPRS;

    // Variadic ABI: every call that may reach a variadic function loads the
    // number of arguments it pushed (self included, NIL padding excluded)
    // into VARARG_COUNT_REG right before CALL __builtin_exec -- which only
    // touches R0-R5 -- so the callee can save it here, whatever path the
    // call took (named function, local function, table field, parameter,
    // runtime callback). It used to be a stack word pushed only when the
    // call site could statically prove the target variadic, so a call
    // through a local or any other value left the callee reading a fixed
    // parameter as the count (and every parameter one slot off).
    bool fn_is_variadic = false;
    for (ASTNode *pp = node->as.function_def.params; pp != NULL; pp = pp->next) {
        if (pp->type == NODE_IDENTIFIER && strcmp(pp->as.id.name, "...") == 0) {
            fn_is_variadic = true;
            break;
        }
    }
    int vararg_count_slot = -(total_stack + 1);   // just below the spill area
    if (fn_is_variadic) {
        total_stack++;
    }

    if (total_stack > 0) {
        emit_asm("ISUB SP, %d ; Reserve stack for locals + spills\n", total_stack);
    }
    if (fn_is_variadic) {
        emit_asm("MOV [BP %d], R%d ; save caller's argument count (variadic ABI)\n",
                 vararg_count_slot, VARARG_COUNT_REG);
    }

    // --- Default implicit return value(s): nil until overwritten ---
    {
        SymbolNode *self_sym          = resolve_symbol(func_name);
        int         self_return_count = (self_sym != NULL) ? self_sym->return_count : 1;
        if (self_return_count < 1) self_return_count = 1;
        // (No 3-cap here anymore -- self_return_count can legitimately be
        // > 3 now; the R0/R2/R3 defaults below are unchanged, and values
        // 4+ get their own nil default via the shared extra-return-slot
        // globals right after.)

        emit_asm("    ; --- Default implicit return value(s): nil until overwritten ---\n");
        if (self_return_count >= 1) emit_asm("MOV R0, BOXED_NIL\n");
        if (self_return_count >= 2) emit_asm("MOV R2, BOXED_NIL\n");
        if (self_return_count >= 3) emit_asm("MOV R3, BOXED_NIL\n");

        if (self_return_count > 3) {
            int pad_reg = allocate_register();
            emit_asm("MOV R%d, BOXED_NIL ; default value for extra return slots\n", pad_reg);

            for (int idx = 3; idx < self_return_count; idx++) {
                char slot_access[128];
                get_extra_return_slot_access(idx - 3, slot_access);
                emit_asm("MOV %s, R%d\n", slot_access, pad_reg);
            }

            unlock_register(pad_reg);
        }
    }

    push_function_scope();

    // Captured upvalues arrive as hidden leading parameters ([BP+2]...),
    // pushed by __builtin_exec from the closure record.
    int param_offset  = 2;

    for (NameList *up = node->as.function_def.upvalues; up != NULL; up = up->next) {
        register_upvalue(up->name, param_offset++);
    }

    // -------------------------------------------------------------------
    // FIX (variadic parameter offset bug): pre-scan for a trailing "..."
    // marker BEFORE assigning any fixed-parameter offsets. node_function_
    // call() always pushes the caller-supplied TOTAL argument count as
    // the very last word before CALL for any variadic target (see its
    // STEP 3.5) -- since PUSH decrements SP before storing, the LAST
    // word pushed ends up at the LOWEST offset, i.e. exactly
    // [BP + 2 + upvalue_count] -- the slot the old code assigned to the
    // FIRST fixed parameter. Every fixed parameter was therefore read
    // one slot too early in any variadic function -- e.g. reading the
    // caller's pushed arg-count (a raw integer like 4) back as if it
    // were the value of the first real parameter.
    //
    // Reserving this slot up front (without registering a symbol for it)
    // shifts every real fixed parameter's offset out by exactly one,
    // matching where node_function_call() actually put them.
    // -------------------------------------------------------------------
    // (Superseded: the count now arrives in VARARG_COUNT_REG and lives in
    // a frame slot, so fixed parameters sit at their ordinary offsets.)
    int vararg_count_offset = fn_is_variadic ? vararg_count_slot : -1;

    int is_variadic = 0;
    int fixed_param_count = 0;
    ASTNode *p = node->as.function_def.params;
    while (p != NULL) {
        if (p->type == NODE_IDENTIFIER) {
            if (strcmp(p->as.id.name, "...") == 0) {
                is_variadic = 1;
            } else {
                fixed_param_count++;
                SymbolNode *param_sym = register_parameter(p->as.id.name, param_offset++);

                if (param_sym->is_boxed) {
                    int tmp_reg = allocate_register();
                    char raw_access[256];
                    get_variable_access_string(param_sym->name, raw_access);
                    emit_asm("MOV R%d, %s ; load raw incoming value for '%s'\n",
                             tmp_reg, raw_access, param_sym->name);
                    emit_initialize_local(param_sym, tmp_reg);
                    unlock_register(tmp_reg);
                }
            }
        }
        p = p->next;
    }

    // Record variadic-access info for this function so a nested `{...}`
    // table constructor (see node_table_constructor()) can find the
    // runtime arg count and the first actual vararg value on the stack.
    if (context_stack_head != NULL) {
        context_stack_head->vararg_count_offset = vararg_count_offset;
        context_stack_head->vararg_first_offset = param_offset; // right after the last fixed param
        context_stack_head->fixed_param_count   = fixed_param_count;
    }

    int explicit_param_count = fixed_param_count;

    SymbolNode *sym = resolve_symbol(func_name);
    if (sym) {
        sym->is_variadic = is_variadic;
        if (body_returns_mv (node->as.function_def.body)) sym->returns_mv = true;
        // Fixed parameter count for variadic functions too: call sites pad
        // omitted fixed parameters with nil (the count register still says
        // how many were really passed).
        sym->arity = explicit_param_count;
    }

    // NOTE: the old unconditional "ISUB SP, 1 ; Space for argument count
    // at [BP-2]" local-slot reservation has been removed. The runtime
    // arg count already lives on the stack at [BP + vararg_count_offset]
    // -- a slot the CALLER pushed, not something this function needs to
    // allocate or copy into a local of its own. That old slot was never
    // actually populated with the count in the first place; it was dead,
    // uninitialized stack space.

    numlocals_enter(node);      // locals that only ever hold numbers (node/math.c)
    generate_block(node->as.function_def.body);
    numlocals_leave();
    pop_scope();

    // -------------------------------------------------------------------
    // FIX: Re-establish nil return value(s) for the IMPLICIT ("fell off
    // the end of the function body without hitting a `return`")
    // fall-through case.
    //
    // R0/R2/R3 were already set to BOXED_NIL once, at function ENTRY
    // (see "Default implicit return value(s)" above) -- but those same
    // registers are this compiler's general-purpose scratch registers,
    // reused throughout the body for completely unrelated intermediate
    // work (the last operand of a comparison, a table_get result, an
    // eq/relcmp call's raw boolean result, etc). By the time control
    // naturally falls off the end of the body, R0/R2 hold whatever
    // scratch garbage was left behind by the last thing the body
    // happened to compute -- NOT the nil the entry-point reset intended.
    //
    // Every EXPLICIT `return` statement (see node_return(), which emits
    // "JMP __funcname_return") already loads R0/R2/R3 with its own real
    // values and jumps directly to the label below, skipping over this
    // block entirely -- so real return values are completely unaffected
    // by this reset. Only code that falls through normally (no `return`
    // was reached on this path) flows into it.
    //
    // This was silently corrupting generic-for loops driven by a custom
    // Lua iterator: a function like `function iter(t,i) ... if cond then
    // return k,v end end` (no explicit "return nil" on the false path)
    // was hand-back whatever register garbage its own internal condition
    // check left behind -- often a boxed `true`/`false` from the last
    // comparison -- instead of nil. Since that garbage is neither nil
    // nor false, node_for_generic()'s falsy check on the returned key
    // never fires, and the loop runs forever instead of terminating.
    // -------------------------------------------------------------------
    {
        SymbolNode *self_sym          = resolve_symbol(func_name);
        int         self_return_count = (self_sym != NULL) ? self_sym->return_count : 1;
        if (self_return_count < 1) self_return_count = 1;

        emit_asm("    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---\n");
        if (self_return_count >= 1) emit_asm("MOV R0, BOXED_NIL ; implicit return: fell off the end without 'return'\n");
        if (self_return_count >= 2) emit_asm("MOV R2, BOXED_NIL\n");
        if (self_return_count >= 3) emit_asm("MOV R3, BOXED_NIL\n");

        if (self_return_count > 3) {
            int pad_reg = allocate_register();
            emit_asm("MOV R%d, BOXED_NIL ; default value for extra return slots (implicit return)\n", pad_reg);

            for (int idx = 3; idx < self_return_count; idx++) {
                char slot_access[128];
                get_extra_return_slot_access(idx - 3, slot_access);
                emit_asm("MOV %s, R%d\n", slot_access, pad_reg);
            }

            unlock_register(pad_reg);
        }
        emit_asm("MOV R1, 0\n");
        emit_asm("MOV [RET_COUNT], R1 ; no values returned\n");
    }

    emit_asm ("__%s_return:\n", func_name);
    emit_asm ("MOV SP, BP\n");
    emit_asm ("POP BP\n");

    int closure_upvalue_count = name_list_length(node->as.function_def.upvalues);
    if (closure_upvalue_count > 0) {
        emit_asm ("MOV R7, [SP] ; peek return address (don't consume it yet)\n");
        emit_asm ("IADD SP, %d ; discard return address slot + %d upvalue word%s\n",
                  1 + closure_upvalue_count, closure_upvalue_count,
                  closure_upvalue_count == 1 ? "" : "s");
        emit_asm ("JMP R7 ; manual return, stack now balanced\n");
    } else {
        emit_asm ("RET\n");
    }
    emit_asm ("\n");

    {
        char hint_label[300];
        snprintf (hint_label, sizeof (hint_label), "__function_%s", func_name);
        hints_fn_end (hint_outer_escapes, hint_label, static_return_bound (node->as.function_def.body));
        src_marker_reset();
    }
    pop_function_context();

    base_spill_frame_offset = saved_base_spill_frame_offset;
    memcpy(spill_slot_for_reg, saved_spill_slot_for_reg, sizeof(spill_slot_for_reg));
    memcpy(register_use_distance, saved_register_use_distance, sizeof(register_use_distance));
    memcpy(register_inventory, saved_register_inventory, sizeof(register_inventory));
    memcpy(register_pinned, saved_register_pinned, sizeof(register_pinned));

    if (is_nested_def) {
        emit_asm("__%s_skip:\n", func_name);
    }
}

// ============================================================================
// FUNCTION CALL: f(x, y, z) or obj:method(a, b)
//
// Strategy:
//   1. Try hardware/builtin intrinsic first (fast path)
//   2. Resolve target function (direct or method call)
//   3. Evaluate and push arguments right-to-left (C ABI convention)
//   4. Push implicit 'self' for method calls (last, so it's at [BP+2])
//   5. Execute call and handle return value
//
// REGISTER FIX: Changed from allocate_pinned_register() to allocate_register()
// + lock_register(). This prevents target_reg from blocking ALL register
// allocation during argument evaluation, which was causing register exhaustion
// in nested calls (e.g., format_result() inside ipairs loops).
//
// The target register is still protected (locked), but can be spilled if
// absolutely necessary, unlike pinned registers which can NEVER be spilled.
//
// Registers used:
//   - target_reg: Function pointer (LOCKED - won't be reused for args)
//   - table_reg: Table for method calls (spilled after lookup)
//   - arg_reg: Temporary for each argument evaluation
//   - pad_reg: For padding missing arguments
// ============================================================================
// The call node whose CALL __builtin_exec was emitted most recently. Right
// after it, [RET_COUNT] says how many values the callee returned (a compiled
// function stores it on return; __builtin_exec presets 1 for runtime
// routines). A caller checks `g_last_exec_call == its call node` after
// generating the call: an intrinsic emits no exec call for its own node, so
// an argument's call (the last one emitted) never passes for it.
ASTNode *g_last_exec_call = NULL;

// Whether the program can have metatables at all (it mentions setmetatable):
// without them, a nil read from an array slot is simply nil, and the inline
// t[i] path skips the check that would ask __index (node/table.c).
bool g_uses_metatables = false;

// --no-direct-calls: every call to a named function goes through
// __builtin_exec as before (a debugging switch).
bool g_no_direct_calls = false;


// ============================================================================
// Inlining of tiny functions.
//
// A call f(a, b) of a named function whose whole body is `return <expr>` is
// expanded in place when the expression is simple (literals, parameters,
// globals, table reads, arithmetic, comparisons, and/or/not -- no calls, no
// upvalues, no varargs, at most INLINE_MAX_NODES nodes) and every argument is
// a literal or a variable (so evaluating it where the parameter is used --
// possibly more than once -- has no side effect). The parameters are bound,
// in a scratch function scope (which hides the caller's locals from the
// expression, as a real call would), to the caller's own variables or literal
// nodes; the expression is generated into the destination register. The
// function itself is still compiled, for any other use of its value.
// ============================================================================
#define INLINE_MAX_NODES 16

bool g_no_inline = false;

static bool inl_is_param (ASTNode *params, const char *name)
{
    for (ASTNode *p = params; p != NULL; p = p->next)
        if (p->type == NODE_IDENTIFIER && strcmp (p->as.id.name, name) == 0) return true;
    return false;
}

static SymbolNode *inl_global (const char *name)
{
    for (SymbolNode *g = global_scope->symbols; g != NULL; g = g->next)
        if (strcmp (g->name, name) == 0) return g;
    return NULL;
}

static bool inl_name_reserved (const char *name)
{
    return strcmp (name, "self") == 0 || strcmp (name, "_ENV") == 0 || strcmp (name, "_G") == 0 ||
           is_intrinsic_alias (name);
}

static bool inl_expr_ok (ASTNode *e, ASTNode *params, int *budget)
{
    if (e == NULL) return false;
    if (--(*budget) < 0) return false;
    switch (e->type)
    {
        case NODE_NUMBER: case NODE_STRING: case NODE_BOOLEAN: case NODE_NIL:
            return true;
        case NODE_IDENTIFIER: {
            const char *n = e->as.id.name;
            if (n == NULL || inl_name_reserved (n)) return false;
            if (inl_is_param (params, n)) return true;
            SymbolNode *g = inl_global (n);
            return g != NULL && g->type == SYM_GLOBAL && !g->is_function && !g->is_c_native &&
                   !g->is_cart_resource && !g->is_boxed;
        }
        case NODE_ADD: case NODE_SUB: case NODE_MUL: case NODE_DIV: case NODE_FLOORDIV:
        case NODE_MOD: case NODE_POW: case NODE_AND: case NODE_OR: case NODE_RELATIONAL:
            return inl_expr_ok (e->as.binary.left, params, budget) &&
                   inl_expr_ok (e->as.binary.right, params, budget);
        case NODE_UNARY:
            return inl_expr_ok (e->as.unary.operand, params, budget);
        case NODE_TABLE_GET:
            return inl_expr_ok (e->as.table_get.table_expr, params, budget) &&
                   inl_expr_ok (e->as.table_get.key, params, budget);
        default:
            return false;
    }
}

// The single `return <expr>` of an inlinable function body, or NULL.
static ASTNode *inl_body_expr (SymbolNode *fn)
{
    ASTNode *def = fn->def_node;
    if (def == NULL || def->type != NODE_FUNCTION_DEF) return NULL;
    if (def->as.function_def.is_variadic) return NULL;
    if (name_list_length (def->as.function_def.upvalues) != 0) return NULL;
    if (name_list_length (def->as.function_def.boxed_locals) != 0) return NULL;
    for (ASTNode *p = def->as.function_def.params; p != NULL; p = p->next)
        if (p->type != NODE_IDENTIFIER) return NULL;
    ASTNode *st = def->as.function_def.body;
    while (st != NULL && (st->type == NODE_COMMENT_LINE || st->type == NODE_COMMENT_BLOCK)) st = st->next;
    if (st == NULL || st->type != NODE_RETURN) return NULL;
    for (ASTNode *r = st->next; r != NULL; r = r->next)
        if (r->type != NODE_COMMENT_LINE && r->type != NODE_COMMENT_BLOCK) return NULL;
    ASTNode *e = st->as.return_stmt.expressions_head;
    if (e == NULL || e->next != NULL) return NULL;
    int budget = INLINE_MAX_NODES;
    ASTNode *saved_next = e->next;
    bool ok = inl_expr_ok (e, def->as.function_def.params, &budget);
    e->next = saved_next;
    return ok ? e : NULL;
}

static bool inl_arg_ok (ASTNode *a)
{
    if (a == NULL) return false;
    switch (a->type)
    {
        case NODE_NUMBER: case NODE_STRING: case NODE_BOOLEAN: case NODE_NIL:
            return true;
        case NODE_IDENTIFIER: {
            const char *n = a->as.id.name;
            if (n == NULL || inl_name_reserved (n)) return false;
            SymbolNode *s = resolve_symbol (n);
            return s != NULL && !s->is_function && !s->is_c_native && !s->is_cart_resource &&
                   s->inline_value == NULL;
        }
        default:
            return false;
    }
}

static bool try_inline_call (ASTNode *node, SymbolNode *fn, int dest_reg)
{
    if (g_no_inline || dest_reg == 0) return false;
    ASTNode *expr = inl_body_expr (fn);
    if (expr == NULL) return false;
    for (ASTNode *a = node->as.call.args_head; a != NULL; a = a->next)
        if (!inl_arg_ok (a)) return false;
    // a trailing multi-value argument (f(...), f(g())) is not simple: caught above

    ASTNode *def = fn->def_node;
    // Bind: resolve each argument in the caller's scope first
    int np = 0;
    for (ASTNode *p = def->as.function_def.params; p != NULL; p = p->next) np++;
    SymbolNode **binds = (SymbolNode **) calloc ((size_t) np + 1, sizeof (SymbolNode *));
    static ASTNode nil_node;
    nil_node.type = NODE_NIL;
    int i = 0;
    ASTNode *a = node->as.call.args_head;
    for (ASTNode *p = def->as.function_def.params; p != NULL; p = p->next, i++)
    {
        SymbolNode *b = (SymbolNode *) calloc (1, sizeof (SymbolNode));
        b->type = SYM_LOCAL;
        b->inline_value = (a != NULL) ? a : &nil_node;
        b->inline_scope = current_scope;           // the caller's scope: where the argument is read
        b->name = strdup (p->as.id.name);
        binds[i] = b;
        if (a != NULL) a = a->next;
    }

    emit_asm ("    ;; --- inlined call of %s ---\n", def->as.function_def.name ? def->as.function_def.name : "?");
    push_function_scope ();
    for (i = 0; i < np; i++) {
        binds[i]->next = current_scope->symbols;
        current_scope->symbols = binds[i];
        if (current_scope->last == NULL) current_scope->last = binds[i];
    }
    numlocals_enter_blank ();
    generate_asm (expr, dest_reg);
    numlocals_leave ();
    pop_scope ();
    free (binds);
    return true;
}

void  node_function_call (ASTNode *node, int  dest_reg)
{
    // -------------------------------------------------------------------------
    // STEP 0: Hardware & Builtin Intrinsic Fast Path
    // -------------------------------------------------------------------------
    if (try_emit_call_intrinsic (node, dest_reg))
    {
        return; // Intrinsic handled - skip standard call generation
    }

    // -------------------------------------------------------------------------
    // STEP 0.5: Resolve Target Symbol
    // -------------------------------------------------------------------------
    SymbolNode *target_sym             = NULL;
    const char *func_name              = NULL;
    bool        is_dynamic_table_call  = (node -> as.call.target -> type == NODE_TABLE_GET);
    bool        is_named_target        = (node -> as.call.target -> type == NODE_IDENTIFIER);

    if (g_verbose_debug)
    {
        fprintf (stderr, "[debug] node_function_call() Function call: ");
        if (node -> as.call.target -> type == NODE_IDENTIFIER)
        {
            fprintf (stderr, "identifier '%s'\n", node -> as.call.target -> as.id.name);
        }
        else
        {
            fprintf (stderr, "complex target (type=%d)\n", node -> as.call.target -> type);
        }
    }

    if (node->as.call.target->type == NODE_TABLE_GET) {
        // os.time(), io.write(...), coroutine.create(...), ("%d"):format(...)
        ASTNode *tg = node->as.call.target;
        diagnose_missing_library (tg->as.table_get.table_expr, tg->as.table_get.key, node->line_number);
        if (node->as.call.is_method_call)
            diagnose_string_method (tg->as.table_get.table_expr, tg->as.table_get.key, node->line_number);
    }

    if (node->as.call.target->type == NODE_IDENTIFIER) {
        func_name = node->as.call.target->as.id.name;
        target_sym = resolve_symbol(func_name);
    } else {
        char path_buf[256] = {0};
        if (resolve_static_path(node->as.call.target, path_buf)) {
            func_name = path_buf;
            target_sym = resolve_symbol(func_name);
            is_named_target = true;  // resolved to a real dotted name, e.g. a.b.c
        }
    }

    // ✅ FALLBACK: Try intrinsics again if symbol not found
    if (!target_sym && !is_dynamic_table_call) {
        if (try_emit_call_intrinsic(node, dest_reg)) {
            return; // Intrinsic caught on fallback
        }

        // Only a hard error if the target was SUPPOSED to have a name (a bare
        // identifier or a resolvable dotted path) and simply isn't declared.
        // If the target is an arbitrary expression instead -- a function
        // literal, an IIFE, the result of another call -- there's no name to
        // look up in the first place. That's a normal dynamic call; fall
        // through to the generic "evaluate target, then CALL __builtin_exec"
        // path further down, which already handles it correctly.
        if (is_named_target) {
            compiler_error(ERR_SEMANTIC, node->line_number,
                "Undeclared function: '%s'", func_name ? func_name : "<unknown>");
            return;
        }
    }

    // -------------------------------------------------------------------------
    // STEP 0.75: Full Symbol Resolution for FFI (REST OF YOUR EXISTING CODE)
    // -------------------------------------------------------------------------
    target_sym = NULL;

    // Resolve the target symbol
    if (node->as.call.target->type == NODE_IDENTIFIER) {
        target_sym = resolve_symbol(node->as.call.target->as.id.name);
    } else {
        // Method or table call: obj:method() or obj.method()
        char path_buf[256] = {0};
        if (resolve_static_path(node->as.call.target, path_buf)) {
            target_sym = resolve_symbol(path_buf);
            if (!target_sym) {
                // Try mangled lookup: convert '.' and ':' to '_'
                for (int i = 0; path_buf[i] != '\0'; i++) {
                    if (path_buf[i] == '.' || path_buf[i] == ':') {
                        path_buf[i] = '_';
                    }
                }
                target_sym = resolve_symbol(path_buf);
            }
        }
    }

    bool is_c_call = (target_sym != NULL && target_sym->is_c_native == 1);

    // -------------------------------------------------------------------------
    // STEP 1: Allocate and Resolve Target Function Pointer
    // -------------------------------------------------------------------------
    // REGISTER FIX: Use allocate_register() + lock_register() instead of
    // allocate_pinned_register(). This allows the allocator to spill this
    // register if absolutely necessary during argument evaluation, while still
    // preventing normal reuse. Pinned registers can NEVER be spilled, which
    // was causing the exhaustion issue.
    // -------------------------------------------------------------------------
    if (!is_c_call && !node->as.call.is_method_call &&
        node->as.call.target->type == NODE_IDENTIFIER &&
        target_sym != NULL && target_sym->is_function &&
        try_inline_call (node, target_sym, dest_reg))
    {
        return;
    }

    int total_arg_count = 0;

    // A call to a named, compiled, non-closure function (`function f()` at
    // any level, no upvalues): its code address is a link-time constant (a
    // function name can't be reassigned: see the "Duplicate name" check in
    // context.c), so the call is a plain CALL of the label -- no function
    // value to load, spill and reload, no __builtin_exec trampoline. The
    // callee stores its own return count (RET_COUNT) on every return.
    bool direct_call = false;
    if (!is_c_call && !node->as.call.is_method_call &&
        node->as.call.target->type == NODE_IDENTIFIER &&
        target_sym != NULL && target_sym->is_function &&
        target_sym->def_node != NULL && target_sym->def_node->type == NODE_FUNCTION_DEF &&
        name_list_length (target_sym->def_node->as.function_def.upvalues) == 0 &&
        !g_no_direct_calls)
    {
        direct_call = true;
    }

    int target_reg = -1;
    if (!direct_call) {
        target_reg = allocate_pinned_register();  // NOT pinned - allows emergency spilling
        lock_register(target_reg);             // Still protected from normal reuse
    }
    int table_reg = -1; // Only used for method calls

    // -------------------------------------------------------------------------
    // STEP 1.5: Resolve Target Function Pointer & Cache 'self'
    // -------------------------------------------------------------------------
    if (node->as.call.is_method_call) {
        emit_asm("    ; --- Method call: resolve target and cache 'self' ---\n");

        ASTNode *table_get_node = node->as.call.target;
        // table_reg must survive the entire argument-evaluation window
        // (STEP 2) so it can be pushed as 'self' at STEP 3 -- exactly the
        // same requirement target_reg has for the function pointer itself.
        // It's pinned + locked here for the same reason target_reg is:
        // pinning is what actually stops allocate_register() from handing
        // this same physical register number to an unrelated value (like
        // an argument) while table_reg is spilled and waiting to be
        // reloaded. A plain allocate_register() + spill_register() here
        // previously let exactly that collision happen.
        table_reg = allocate_pinned_register();
        lock_register(table_reg);
        int key_reg = allocate_register();

        // Short-lived registers for lookup
        mark_register_live(table_reg, 5);
        mark_register_live(key_reg, 2);

        // Evaluate table expression (the object)
        generate_asm(table_get_node->as.table_get.table_expr, table_reg);

        // Evaluate method key
        generate_asm(table_get_node->as.table_get.key, key_reg);

        // Ensure both are in registers (may have been spilled)
        ensure_in_register(table_reg);
        ensure_in_register(key_reg);

        // Try hardware intrinsic for table get first
        if (!try_emit_table_get_intrinsic(
                table_get_node->as.table_get.table_expr,
                table_get_node->as.table_get.key,
                target_reg)) {
            // Fallback: Runtime table lookup
            if (table_get_node->as.table_get.key->type == NODE_STRING) {
                emit_getk_lookup(table_reg, key_reg, table_get_node->as.table_get.key, target_reg);
            } else {
            emit_asm("PUSH R%d ; Arg1: Table pointer for method lookup\n", table_reg);
            emit_asm("PUSH R%d ; Arg2: Method key\n", key_reg);
            emit_asm("CALL __builtin_table_get\n");
            emit_asm("IADD SP, 2 ; Clean up lookup arguments\n");
            emit_asm("MOV R%d, R0 ; Store retrieved method pointer\n", target_reg);
            }
        }

        // Clean up key register
        unlock_register(key_reg);

        // Spill table_reg but NOT target_reg (target is still locked).
        // force_spill_register() is required here (not plain
        // spill_register()) because table_reg is now pinned -- plain
        // spill_register() bails out immediately for pinned registers and
        // would silently emit nothing, leaving stale data in the spill
        // slot. force_spill_register() spills unconditionally without
        // touching the pinned flag, so table_reg's register number
        // remains reserved (allocate_register() skips all pinned
        // registers in every phase) for the whole argument-evaluation
        // window, and the ensure_in_register(table_reg) at STEP 3 below
        // reloads it correctly.
        force_spill_register(table_reg);
    }
    else
    {
        // Direct function call: foo() or module.func()
        if (!is_c_call && !direct_call) {
            // Standard Lua function - resolve target directly into locked register
            generate_asm(node->as.call.target, target_reg);
        }
        // For C calls, target_reg is unused (we call by name)
    }

    // -------------------------------------------------------------------------
    // STEP 1.75: Protect target_reg across argument evaluation
    // -------------------------------------------------------------------------
    // Any argument expression below may itself be (or contain) a nested
    // function call -- e.g. `add_one(add_one(add_one(5)))`. Each nested call
    // emits its own "CALL __builtin_exec", which tail-jumps into a
    // separately-compiled Lua function body free to clobber target_reg's
    // physical register number as its own internal scratch space.
    //
    // target_reg comes from allocate_pinned_register() (STEP 1), so it IS
    // pinned -- plain spill_register() bails out immediately for pinned
    // registers (that's the whole point of pinning) and would silently emit
    // nothing here. force_spill_register() is the existing escape hatch for
    // exactly this situation: it spills unconditionally without touching the
    // pinned flag, and the pre-existing ensure_in_register(target_reg) at
    // STEP 4 reloads it correctly afterward, the same as it already does for
    // ordinary spills.
    // -------------------------------------------------------------------------
    if (!is_c_call && !direct_call) {
        force_spill_register(target_reg);
    }

    // -------------------------------------------------------------------------
    // STEP 2: Evaluate & Push Explicit Arguments (Right-to-Left)
    // -------------------------------------------------------------------------
    int explicit_arg_count = 0;
    ASTNode *curr = node->as.call.args_head;
    while (curr != NULL) {
        explicit_arg_count++;
        curr = curr->next;
    }

    int expected_arity = get_expected_arity(node->as.call.target);

    // s:sub(i) etc. dispatch at run time to a __strmeth_* wrapper (see
    // __builtin_string_method_lookup), which, like any Lua function here,
    // has no argument count -- so NIL-pad calls to those method names up to
    // the wrapper's full arity. Harmless for a user table's own method of
    // the same name: extra trailing NILs are simply ignored.
    if (expected_arity < 0 && node->as.call.is_method_call &&
        node->as.call.target != NULL && node->as.call.target->type == NODE_TABLE_GET) {
        ASTNode *k = node->as.call.target->as.table_get.key;
        if (k != NULL && k->type == NODE_STRING) {
            static const struct { const char *name; int arity; } strmeth[] = {
                { "len", 1 }, { "upper", 1 }, { "lower", 1 }, { "reverse", 1 },
                { "rep", 2 }, { "find", 2 }, { "sub", 3 }, { "byte", 3 }, { "gsub", 3 },
            };
            for (size_t m = 0; m < sizeof (strmeth) / sizeof (strmeth[0]); m++) {
                if (strcmp (k->as.string_val.value, strmeth[m].name) == 0) {
                    expected_arity = strmeth[m].arity;   // includes self
                    break;
                }
            }
        }
    }

    // --- Detect a trailing table.unpack(...) call -- the only expression ---
    // --- form that can expand into more than one argument slot, matching ---
    // --- real Lua's rule that only the LAST expression in an argument ---
    // --- list may expand. unpack_extra_slots counts how many EXTRA slots ---
    // --- the expansion fills beyond the 1 slot the call already occupies ---
    // --- in explicit_arg_count. Stays 0 if there's no trailing unpack ---
    // --- call, or if the callee's arity can't be determined statically ---
    // --- (a call through a function VALUE, where expected_arity is -1) -- ---
    // --- in either case this falls through to ordinary single-value ---
    // --- handling, same as any other expression. ---
    // Unknown target (a call's result, a function stored in a table, a
    // parameter, obj:m():m()): nothing tells the callee how many arguments
    // arrived, so any parameter the call omits would be read from stack
    // garbage instead of being nil -- `obj:inc():inc()` with
    // `function obj.inc(self, by) ... (by or 1)` added a junk `by`. Pad such
    // calls with NIL up to the largest parameter count of any function in the
    // program; callees ignore the extra trailing slots and the caller pops
    // everything it pushed. (Known variadic targets keep their own
    // argument-count convention below.)
    if (expected_arity < 0 && !is_c_call) {
        extern int g_max_param_count;
        expected_arity = g_max_param_count;
    }

    int unpack_extra_slots = 0;
    ASTNode *last_arg = NULL;
    if (explicit_arg_count > 0) {
        last_arg = node->as.call.args_head;
        while (last_arg->next != NULL) last_arg = last_arg->next;
    }
    bool last_arg_is_unpack = (last_arg != NULL && is_table_unpack_call(last_arg));

    // A multi-value last argument (`...`, unpack(t), a call returning an
    // unknown number of values): its values are pushed at run time, as many
    // as there are (node/multivalue.c). The stack pointer from before the
    // arguments and the real argument count are kept in pinned registers
    // (spilled to their frame slots across the other arguments' calls):
    // after the call, SP is restored instead of popping a known count.
    bool mv_args = !is_c_call && last_arg != NULL && mv_is_tail (last_arg);
    int  mv_sp_reg = -1, mv_cnt_reg = -1;
    if (mv_args) {
        int self_slot = node->as.call.is_method_call ? 1 : 0;
        int fixed     = explicit_arg_count - 1;
        int need      = (expected_arity >= 0) ? expected_arity - self_slot - fixed : 0;
        int p2 = register_pinned[2], p3 = register_pinned[3];
        register_pinned[2] = register_pinned[3] = 1;     // R2/R3: return values after the call
        mv_sp_reg  = allocate_pinned_register ();
        mv_cnt_reg = allocate_pinned_register ();
        register_pinned[2] = p2; register_pinned[3] = p3;
        emit_asm ("MOV R%d, SP ; stack before the arguments (multi-value call)\n", mv_sp_reg);
        force_spill_register (mv_sp_reg);

        emit_mv_to_buf (last_arg);

        int rt = allocate_register ();
        int rv = allocate_register ();
        int id = get_next_label ();
        const char *ctx = get_current_function_name ();
        emit_asm ("MOV R%d, [RET_COUNT] ; values in the list\n", mv_cnt_reg);
        if (need > 1) {
            // nil for the parameters the list doesn't reach
            emit_asm ("MOV R%d, %d\n", rt, need);
            emit_asm ("ISUB R%d, R%d ; parameters left without a value\n", rt, mv_cnt_reg);
            emit_asm ("__%s_mvpad_%d:\n", ctx, id);
            emit_asm ("MOV R%d, R%d\n", rv, rt);
            emit_asm ("IGT R%d, 0\n", rv);
            emit_asm ("JF  R%d, __%s_mvpad_end_%d\n", rv, ctx, id);
            emit_asm ("MOV R%d, BOXED_NIL\n", rv);
            emit_asm ("PUSH R%d\n", rv);
            emit_asm ("ISUB R%d, 1\n", rt);
            emit_asm ("JMP __%s_mvpad_%d\n", ctx, id);
            emit_asm ("__%s_mvpad_end_%d:\n", ctx, id);
        }
        emit_asm ("MOV R%d, R%d\n", rt, mv_cnt_reg);
        emit_asm ("__%s_mvarg_%d:\n", ctx, id);
        emit_asm ("JF  R%d, __%s_mvarg_end_%d\n", rt, ctx, id);
        emit_asm ("ISUB R%d, 1\n", rt);
        emit_asm ("MOV R%d, R%d\n", rv, rt);
        emit_asm ("IADD R%d, MV_BUF\n", rv);
        emit_asm ("MOV R%d, [R%d]\n", rv, rv);
        emit_asm ("PUSH R%d ; list value (last first)\n", rv);
        emit_asm ("JMP __%s_mvarg_%d\n", ctx, id);
        emit_asm ("__%s_mvarg_end_%d:\n", ctx, id);
        emit_asm ("IADD R%d, %d ; + the other arguments -> argument count\n",
                  mv_cnt_reg, fixed + self_slot);
        unlock_register (rv);
        unlock_register (rt);
        force_spill_register (mv_cnt_reg);
    }

    if (last_arg_is_unpack && expected_arity >= 0 && !mv_args) {
        int self_slot = node->as.call.is_method_call ? 1 : 0;
        int needed = expected_arity - self_slot - (explicit_arg_count - 1);
        if (needed > 1) {
            unpack_extra_slots = needed - 1;
        }
    }

    // --- Handle Missing Arguments (Arity Padding) ---
    // unpack_extra_slots is already counted in actual_passed_count, so if
    // the expansion covers everything needed, padding is correctly skipped.
    int actual_passed_count = explicit_arg_count +
                            (node->as.call.is_method_call ? 1 : 0) +
                            unpack_extra_slots;

    if (expected_arity > actual_passed_count && !mv_args) {
        int missing_args = expected_arity - actual_passed_count;
        emit_asm("    ; --- Padding %d omitted arguments ---\n",
                 missing_args, is_c_call ? "with 0 (C ABI)" : "with Nil");

        int pad_reg = allocate_register();
        mark_register_live(pad_reg, missing_args + 1);

        if (is_c_call) {
            emit_asm("MOV R%d, 0 ; C ABI default value\n", pad_reg);
        } else {
            emit_asm("MOV R%d, BOXED_NIL ; Lua Nil for missing args\n", pad_reg);
        }

        ensure_in_register(pad_reg);

        for (int i = 0; i < missing_args; i++) {
            emit_asm("PUSH R%d ; Pad omitted argument\n", pad_reg);
            total_arg_count++;
        }

        unlock_register(pad_reg);
    }

    // --- Push Explicit Arguments (Right-to-Left for C ABI) ---
    if (explicit_arg_count > 0) {
        ASTNode **arg_array = (ASTNode **)malloc(sizeof(ASTNode *) * explicit_arg_count);
        if (arg_array == NULL) {
            compiler_error(ERR_INTERNAL, -1, "Out of memory for arg buffer");
        }

        curr = node->as.call.args_head;
        for (int i = 0; i < explicit_arg_count; i++) {
            arg_array[i] = curr;
            curr = curr->next;
        }

        emit_asm("    ; --- Pushing explicit arguments Right-to-Left ---\n");

        for (int i = explicit_arg_count - 1; i >= 0; i--) {
            if (i == explicit_arg_count - 1 && mv_args) {
                continue;       // already pushed, above
            }
            if (i == explicit_arg_count - 1 && unpack_extra_slots > 0) {
                // --- Trailing table.unpack(...) expanding into ---
                // --- (1 + unpack_extra_slots) argument slots. Pushed in ---
                // --- reverse among themselves too, so the FIRST unpacked ---
                // --- value ends up closest to the callee's param-1 slot. ---
                emit_asm("    ; --- Expanding trailing table.unpack() into %d argument slots ---\n",
                         1 + unpack_extra_slots);

                char t_name[48], i_name[48], j_name[48];
                emit_table_unpack_resolve_bounds(arg_array[i], t_name, i_name, j_name, sizeof(t_name));

                for (int k = unpack_extra_slots; k >= 0; k--) {
                    int val_reg = allocate_register();
                    emit_table_unpack_fetch_element(t_name, i_name, j_name, k, val_reg);

                    if (is_c_call) {
                        emit_asm("    ; --- Unbox for C ABI ---\n");
                        emit_asm("AND R%d, BOXED_PAYLOAD ; Strip NaN tag bits\n", val_reg);
                    }

                    ensure_in_register(val_reg);
                    emit_asm("PUSH R%d\n", val_reg);
                    unlock_register(val_reg);
                    total_arg_count++;
                }

                continue;
            }

            int arg_reg = allocate_register();
            mark_register_live(arg_reg, 2);

            generate_asm(arg_array[i], arg_reg);

            if (is_c_call) {
                emit_asm("    ; --- Unbox for C ABI ---\n");
                emit_asm("AND R%d, BOXED_PAYLOAD ; Strip NaN tag bits\n", arg_reg);
            }

            ensure_in_register(arg_reg);
            emit_asm("PUSH R%d\n", arg_reg);
            unlock_register(arg_reg);
            total_arg_count++;
        }

        free(arg_array);
    }

    // -------------------------------------------------------------------------
    // STEP 3: Push Implicit 'self' for Method Calls (LAST)
    // -------------------------------------------------------------------------
    if (node->as.call.is_method_call) {
        emit_asm("    ; --- Pushing implicit 'self' (Top of arg stack) ---\n");

        // Ensure table_reg is loaded from its spill slot
        ensure_in_register(table_reg);

        emit_asm("PUSH R%d ; Arg 1: self\n", table_reg);
        unlock_pinned_register(table_reg); // No longer needed -- also clears the pin
        total_arg_count++;
    }

    // -------------------------------------------------------------------------
    // STEP 3.5: Push Argument Count for Variadic Functions
    // -------------------------------------------------------------------------
    // (Now VARARG_COUNT_REG, loaded just before CALL __builtin_exec below --
    // see node_function_def().) Skipped only when the target is statically
    // known to be a non-variadic Lua function.
    SymbolNode *callee_fn = NULL;
    if (node->as.call.target->type == NODE_IDENTIFIER) {
        callee_fn = resolve_function_symbol(node->as.call.target->as.id.name);
    } else {
        callee_fn = target_sym;
    }
    bool pass_arg_count = !(callee_fn != NULL && callee_fn->is_function && !callee_fn->is_variadic);

    // -------------------------------------------------------------------------
    // STEP 4: Execute Call & Clean Up Stack
    // -------------------------------------------------------------------------
    if (is_c_call) {
        // --- Direct C ABI Call ---
        // Unlock target_reg before cleanup (no longer needed)
        unlock_pinned_register(target_reg);

        emit_asm("    ; --- Direct C ABI Call ---\n");
        emit_asm("CALL _%s ; Call C symbol directly\n", target_sym->name);

        if (total_arg_count > 0) {
            emit_asm("IADD SP, %d ; C ABI caller cleanup\n", total_arg_count);
        }

        if (dest_reg != 0) {
            emit_asm("    ; --- Box C return value ---\n");
            emit_asm("MOV R%d, R0\n", dest_reg);
            emit_asm("OR R%d, 0x7FF00000 ; Apply Lua Number tag\n", dest_reg);
        }
    } else {
        // --- Lua Function Call (via __builtin_exec trampoline) ---
        if (!direct_call) {
        // Argument evaluation above may have needed target_reg's register
        // number for something else, in which case allocate_register()
        // correctly spilled target_reg's value to preserve it. Reload it
        // now if that happened -- a no-op if it's still in-register.
        ensure_in_register (target_reg);

        // Move target to R0 for __builtin_exec (validation & execution)
        emit_asm("MOV R0, R%d ; Prepare boxed target for validation\n", target_reg);

        // Unlock target_reg now that we've moved its value to R0
        unlock_pinned_register(target_reg);
        }

        if (mv_args) {
            ensure_in_register (mv_cnt_reg);
            emit_asm("MOV R%d, R%d ; argument count (variadic ABI)\n", VARARG_COUNT_REG, mv_cnt_reg);
            unlock_pinned_register (mv_cnt_reg);
        } else if (pass_arg_count) {
            emit_asm("MOV R%d, %d ; argument count (variadic ABI)\n",
                     VARARG_COUNT_REG, actual_passed_count);
        }

        if (direct_call) {
            emit_asm("CALL __function_%s ; direct call (known function)\n", func_name);
        } else {
        // Call the Lua function executor (handles tag validation & tail-call)
        emit_asm("CALL __builtin_exec ; Validate and execute\n");
        }
        g_last_exec_call = node;   // RET_COUNT is valid right after this call

        // Clean up arguments from stack
        if (mv_args) {
            ensure_in_register (mv_sp_reg);
            emit_asm("MOV SP, R%d ; drop the arguments (multi-value call)\n", mv_sp_reg);
            unlock_pinned_register (mv_sp_reg);
        } else if (total_arg_count > 0) {
            emit_asm("IADD SP, %d ; Clean up call arguments\n", total_arg_count);
        }

        // Store return value if caller needs it
        if (dest_reg != 0) {
            emit_asm("MOV R%d, R0 ; Store return value\n", dest_reg);
        }
    }
}

void node_function_pointer (ASTNode *node, int dest_reg)
{
    if (node->as.func_ptr.func_def) {
        generate_asm(node->as.func_ptr.func_def, 0);   // jumps over its own body
    }
    emit_load_function_value(node->as.func_ptr.func_def, node->as.func_ptr.mangled_name, dest_reg);
}

