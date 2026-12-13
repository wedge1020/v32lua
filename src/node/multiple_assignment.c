#include "v32lua.h"

// Special-cased multi-assignment RHS: table.unpack(t, [i], [j]).
// target_count is known at COMPILE TIME (the literal number of LHS
// names), so this unrolls into target_count straight-line fetch blocks
// rather than needing a runtime loop or the generic multi-return
// register/global protocol.
static void store_assignment_target(ASTNode *tgt, int val_reg, bool is_local);

// ---------------------------------------------------------------------------
// Pre-evaluated table targets.
//
// Lua evaluates the table and key expressions of every `t.k` / `t[i]` target
// BEFORE any target is assigned. The stores below used to evaluate them at
// store time, so a statement that also assigns the variable a later-stored
// target indexes saw the NEW value:
//
//     self.vx, self, vy, self.movement = 0, 0     -- (sic) Just One Boss
//
// stored `self = 0` and then indexed it for `self.vx` -- "attempt to index
// a non-table value". Same class: `t[i], i = v, i + 1`, `a.b.c, a.b = x, y`.
//
// With two or more targets, pretarget_begin() evaluates each table target's
// table and key, in order, and parks them on the stack UNDER the values
// (2 words per table target). Every path then parks one value per target
// and pops them in reverse, so when target #i is stored exactly i values
// are still above the parked words: word w is at [SP + i + (words-1-w)].
// pretarget_end() drops the parked words.
// ---------------------------------------------------------------------------
static int g_pre_words       = 0;    // words parked by pretarget_begin()
static int g_pre_slot[64];           // per target: word index of its table, or -1

static void pretarget_begin(ASTNode *targets_head, bool is_local)
{
    int n = 0, n_tbl = 0;

    g_pre_words = 0;
    for (ASTNode *t = targets_head; t != NULL && n < 64; t = t->next, n++) {
        g_pre_slot[n] = -1;
        if (t->type == NODE_TABLE_GET) n_tbl++;
    }
    if (is_local || n < 2 || n_tbl == 0) return;

    int i = 0;
    for (ASTNode *t = targets_head; t != NULL && i < 64; t = t->next, i++) {
        if (t->type != NODE_TABLE_GET) continue;

        int r = allocate_pinned_register();
        mark_register_live(r, 1);
        generate_asm(t->as.table_get.table_expr, r);
        ensure_in_register(r);
        emit_asm("PUSH R%d ; target #%d: table, evaluated before any store", r, i);
        unlock_pinned_register(r);

        r = allocate_pinned_register();
        mark_register_live(r, 1);
        generate_asm(t->as.table_get.key, r);
        ensure_in_register(r);
        emit_asm("PUSH R%d ; target #%d: key", r, i);
        unlock_pinned_register(r);

        g_pre_slot[i] = g_pre_words;
        g_pre_words  += 2;
    }
}

static void pretarget_end(int saved_words, const int *saved_slots)
{
    if (g_pre_words > 0) {
        emit_asm("IADD SP, %d ; drop the pre-evaluated target tables/keys", g_pre_words);
    }
    g_pre_words = saved_words;
    memcpy(g_pre_slot, saved_slots, sizeof(g_pre_slot));
}

// Stores val_reg into target #idx; `above` = values still parked above the
// pre-evaluated words (== idx on every reverse-pop path).
static void store_target_at(ASTNode *tgt, int idx, int val_reg, bool is_local)
{
    if (tgt->type == NODE_TABLE_GET && g_pre_words > 0 && idx < 64 && g_pre_slot[idx] >= 0) {
        int table_reg = allocate_pinned_register();
        int key_reg   = allocate_pinned_register();
        int tbl_off   = idx + (g_pre_words - 1 - g_pre_slot[idx]);

        emit_asm("MOV R%d, [SP+%d] ; target #%d: pre-evaluated table", table_reg, tbl_off, idx);
        emit_asm("MOV R%d, [SP+%d] ; target #%d: pre-evaluated key", key_reg, tbl_off - 1, idx);
        emit_asm("PUSH R%d ; Push Table Pointer", table_reg);
        emit_asm("PUSH R%d ; Push Key", key_reg);
        emit_asm("PUSH R%d ; Push Value", val_reg);
        emit_asm("CALL __builtin_table_set");
        emit_asm("IADD SP, 3 ; Clean up stack");

        unlock_pinned_register(table_reg);
        unlock_pinned_register(key_reg);
        return;
    }
    store_assignment_target(tgt, val_reg, is_local);
}

static void emit_multiple_assignment_table_unpack(ASTNode *targets_head, ASTNode *call_node, bool is_local)
{
    int target_count = 0;

    for (ASTNode *t = targets_head; t != NULL; t = t->next) target_count++;

    emit_asm("    ;; --- table.unpack(t, [i], [j]) as multi-assignment RHS (%d targets) ---\n", target_count);

    char t_name[48], i_name[48], j_name[48];
    emit_table_unpack_resolve_bounds(call_node, t_name, i_name, j_name, sizeof(t_name));

    ASTNode *curr_tgt = targets_head;
    for (int k = 0; k < target_count && curr_tgt != NULL; k++, curr_tgt = curr_tgt->next) {
        int val_reg = allocate_register();
        emit_table_unpack_fetch_element(t_name, i_name, j_name, k, val_reg);

        store_assignment_target(curr_tgt, val_reg, is_local);
        unlock_register(val_reg);
    }
}

// Stores val_reg into one assignment target: a variable (local declaration
// or plain store) or a table field / index (t.k = v, t[i] = v). Shared by the
// ordinary path and the multi-return path, so both handle the same targets.
// --int: the value being stored is already float bits (the standard path
// generated it for a float local); otherwise an integer stored in an
// existing float local is converted first.
static bool s_value_is_float = false;

static void store_assignment_target(ASTNode *tgt, int val_reg, bool is_local)
{
    if (tgt->type == NODE_IDENTIFIER) {
        if (g_int_mode && !is_local && !s_value_is_float &&
            intmode_store_is_float(tgt, NULL, false)) {
            emit_asm("CIF R%d ; integer -> float local", val_reg);
        }
        if (is_local) {
            SymbolNode *sym = register_local(tgt->as.id.name);
            emit_initialize_local(sym, val_reg);
        } else {
            emit_store_variable(tgt->as.id.name, val_reg);
        }
    }
    else if (tgt->type == NODE_TABLE_GET)
    {
        // The table and key expressions may themselves CALL (f().x = v,
        // t[g()] = v), which clobbers every register -- keep the value on
        // the stack while they are evaluated.
        emit_asm("PUSH R%d ; hold value while the target table/key are evaluated", val_reg);

        int table_reg = allocate_pinned_register();
        int key_reg   = allocate_pinned_register();

        generate_asm(tgt->as.table_get.table_expr, table_reg);
        ensure_in_register(table_reg);
        emit_asm("PUSH R%d ; hold table while the key is evaluated", table_reg);
        generate_asm(tgt->as.table_get.key, key_reg);
        ensure_in_register(key_reg);
        emit_asm("POP R%d", table_reg);
        emit_asm("POP R%d ; value", val_reg);

        emit_asm("PUSH R%d ; Push Table Pointer", table_reg);
        emit_asm("PUSH R%d ; Push Key", key_reg);
        emit_asm("PUSH R%d ; Push Value", val_reg);
        emit_asm("CALL __builtin_table_set");
        emit_asm("IADD SP, 3 ; Clean up stack");

        unlock_pinned_register(table_reg);
        unlock_pinned_register(key_reg);
    }
}

static void node_multiple_assignment_body(ASTNode *node);

void node_multiple_assignment(ASTNode *node)
{
    // Assignments nest (a function literal on the RHS has assignments of
    // its own), so the pre-evaluated-target state is saved around each one.
    int saved_words = g_pre_words;
    int saved_slots[64];
    memcpy(saved_slots, g_pre_slot, sizeof(saved_slots));
    g_pre_words = 0;

    node_multiple_assignment_body(node);

    pretarget_end(saved_words, saved_slots);
}

static void node_multiple_assignment_body(ASTNode *node)
{
    ASTNode *curr_tgt             = node -> as.mult_assign.targets_head;
    ASTNode *curr_val             = node -> as.mult_assign.values_head;
    int      val_reg              = -1;

    // "play = music.play" has no runtime value to store.
    if (is_intrinsic_alias_assignment(node)) {
        return;
    }

    // --- Intercept Bare Local Declarations ---
     if (node->as.mult_assign.is_local && node->as.mult_assign.values_head == NULL) {
        while (curr_tgt != NULL) {
            if (curr_tgt->type == NODE_IDENTIFIER) {
                SymbolNode *sym = register_local(curr_tgt->as.id.name);
                int temp_reg = allocate_register();
                emit_asm("MOV R%d, BOXED_NIL", temp_reg);
                emit_initialize_local(sym, temp_reg);
                unlock_register(temp_reg);
            }
            curr_tgt = curr_tgt->next;
        }
        return;
    }

    // --- Special case: table.unpack(t, [i], [j]) as a multi-assignment ---
    // --- RHS -- see emit_multiple_assignment_table_unpack() for why this ---
    // --- can't go through the generic multi-return path below. ---
    if (curr_val != NULL && curr_val->next == NULL &&
        is_table_unpack_call(curr_val))
    {
        emit_multiple_assignment_table_unpack(curr_tgt, curr_val, node->as.mult_assign.is_local);
        return;
    }

    // Table/key expressions of the targets are evaluated first, as in Lua.
    pretarget_begin(curr_tgt, node->as.mult_assign.is_local);

    // A multi-value last expression that must fill two or more targets
    // (`local a, b = ...`, `x, y, z, w = obj:m()`, `a, b = 1, g()` with g
    // returning an unknown count) goes through the multi-value list
    // (node/multivalue.c) in the general path below.
    bool mv_assign = false;
    {
        int nt = 0, nv = 0;
        ASTNode *lastv = NULL;
        for (ASTNode *t = curr_tgt; t != NULL; t = t->next) nt++;
        for (ASTNode *v = curr_val; v != NULL; v = v->next) { nv++; lastv = v; }
        if (lastv != NULL && nt - (nv - 1) >= 2 && mv_is_tail(lastv) && !is_table_unpack_call(lastv)) {
            if (lastv->type == NODE_VARIADIC_EXPR || nv > 1 || nt > 3 || mv_is_strbyte(lastv)) {
                mv_assign = true;
            } else {
                char path[256] = {0};
                SymbolNode *s = NULL;
                if (lastv->as.call.target->type == NODE_IDENTIFIER)
                    s = resolve_function_symbol(lastv->as.call.target->as.id.name);
                else if (!lastv->as.call.is_method_call && resolve_static_path(lastv->as.call.target, path))
                    s = resolve_symbol(path);
                if (s != NULL && s->is_function && s->returns_mv) mv_assign = true;
            }
        }
    }

    // =========================================================================
    // Check if RHS is a single function call that returns multiple values
    // =========================================================================
    if (!mv_assign && curr_val != NULL && curr_val->next == NULL && curr_val->type == NODE_FUNCTION_CALL) {
        // Determine the return count STATICALLY. First check the builtin
        // table (math.modf/frexp/etc.), then -- if that comes back as the
        // default of 1 -- check whether it's a call to a user-defined
        // function we've already tracked a real return_count for (see
        // count_max_return_values() / mark_global_as_function()).
        char callee_path[256] = {0};
        int  return_count     = 1;
        bool callee_is_static = false;

        if (resolve_static_path(curr_val->as.call.target, callee_path)) {
            return_count = get_builtin_return_count(callee_path);
        }

        if (return_count == 1) {
            SymbolNode *callee_sym = NULL;

            if (curr_val->as.call.target->type == NODE_IDENTIFIER) {
                callee_sym = resolve_function_symbol(curr_val->as.call.target->as.id.name);
            } else if (callee_path[0] != '\0') {
                callee_sym = resolve_symbol(callee_path);

                if (callee_sym == NULL) {
                    char mangled_buf[256];
                    strncpy(mangled_buf, callee_path, sizeof(mangled_buf) - 1);
                    mangled_buf[sizeof(mangled_buf) - 1] = '\0';

                    for (int i = 0; mangled_buf[i] != '\0'; i++) {
                        if (mangled_buf[i] == '.' || mangled_buf[i] == ':') {
                            mangled_buf[i] = '_';
                        }
                    }

                    callee_sym = resolve_symbol(mangled_buf);
                }
            }

            if (callee_sym != NULL && callee_sym->is_function && callee_sym->return_count > 1) {
                return_count = callee_sym->return_count;
            }
            callee_is_static = (callee_sym != NULL && callee_sym->is_function);
        }

        if (return_count > 1) {
            // This is a multi-return function call (e.g., math.modf, math.frexp,
            // or a user-defined function -- including a method -- with more
            // than one 'return' expression)
            generate_asm(curr_val, 0);  // dest_reg=0 means don't store to single reg

            // -----------------------------------------------------------------
            // PASS 1: Copy ALL raw return values out of their source location
            // (fixed registers R0/R2/R3 for values 1-3, the shared
            // __extra_ret_N globals for value 4 onward -- see
            // get_extra_return_slot_access()) into freshly allocated,
            // protected temp registers FIRST, as one uninterrupted block,
            // before touching any target's storage.
            //
            // Lock the raw return-value REGISTERS themselves (R0/R2/R3, up
            // to 3 of them) BEFORE allocating any tmp_reg. Without this,
            // allocate_register() could hand back R2 (or R3) as the
            // tmp_reg for return value 0, clobbering it before return
            // value 1 is ever read out of it. Locking R0/R2/R3 up front
            // makes them ineligible for that allocation entirely, so every
            // tmp_reg is guaranteed to land somewhere else until all
            // register-sourced raw values are safely copied out. Values
            // from the extra-return globals don't need this protection --
            // they live in memory, not in the register file, so they can't
            // be clobbered by allocate_register() picking a temp register.
            //
            // extract_count is no longer clamped/rejected at 3 -- values
            // beyond the 3rd just come from a different source. If
            // extract_count somehow exceeds the compiler's supported
            // maximum (3 + MAX_EXTRA_RETURN_SLOTS), get_extra_return_slot_
            // access() below raises a clear compiler_error at the exact
            // offending slot rather than silently truncating results.
            // -----------------------------------------------------------------
            int extract_count = return_count;

            int raw_regs[3] = {0, 2, 3}; // physical registers node_return() places values 1-3 in
            int reg_source_count = (extract_count < 3) ? extract_count : 3;

            for (int i = 0; i < reg_source_count; i++) {
                lock_register(raw_regs[i]);
            }

            int *tmp_regs = (int *) malloc(sizeof(int) * extract_count);
            if (tmp_regs == NULL) {
                compiler_error(ERR_INTERNAL, -1, "Out of memory extracting multi-return values");
            }

            for (int i = 0; i < extract_count; i++) {
                tmp_regs[i] = allocate_register();
                mark_register_live(tmp_regs[i], extract_count + 2); // survive the whole copy+store pass

                if (i < 3) {
                    emit_asm("MOV R%d, R%d ; Read return value %d", tmp_regs[i], raw_regs[i], i);
                } else {
                    char slot_access[128];
                    get_extra_return_slot_access(i - 3, slot_access);
                    emit_asm("MOV R%d, %s ; Read return value %d", tmp_regs[i], slot_access, i);
                }
            }

            // Raw registers are now fully copied out -- safe to release.
            for (int i = 0; i < reg_source_count; i++) {
                unlock_register(raw_regs[i]);
            }

            // -----------------------------------------------------------------
            // PASS 2: every return value is parked in its own register. Push
            // one value per TARGET (nil past the last return value), then pop
            // them back in reverse and store through the same target code as
            // the ordinary path -- identifiers AND table fields. Table-field
            // targets (`o.vx, o.vy = rotate(...)`) used to be skipped here
            // entirely, silently leaving the fields unchanged; parking the
            // values on the stack first also keeps them safe across the
            // __builtin_table_set CALLs.
            // -----------------------------------------------------------------
            ASTNode *mr_targets[64];
            int      mr_n = 0;
            for (ASTNode *t = curr_tgt; t != NULL; t = t->next) {
                if (mr_n >= 64) {
                    compiler_error(ERR_INTERNAL, -1,
                        "Multiple assignment exceeds 64-target internal limit");
                }
                mr_targets[mr_n++] = t;
            }

            for (int i = 0; i < mr_n; i++) {
                if (i < extract_count) {
                    emit_asm("PUSH R%d ; park return value %d for target #%d", tmp_regs[i], i, i);
                } else {
                    int pad = allocate_register();
                    emit_asm("MOV R%d, BOXED_NIL ; Pad missing return value with Nil", pad);
                    emit_asm("PUSH R%d", pad);
                    unlock_register(pad);
                }
            }
            for (int i = 0; i < extract_count; i++) {
                unlock_register(tmp_regs[i]);
            }
            free(tmp_regs);

            for (int i = mr_n - 1; i >= 0; i--) {
                int v = allocate_pinned_register();
                mark_register_live(v, 1);
                emit_asm("POP R%d ; value for target #%d", v, i);
                store_target_at(mr_targets[i], i, v, node->as.mult_assign.is_local);
                unlock_pinned_register(v);
            }

            return;  // Early exit - we handled all assignments
        }

        // -----------------------------------------------------------------
        // A callee that can't be resolved statically -- a method or a
        // function stored in a table (`local x, y = b:pos()`, with
        // `pos = function(m) return m.x, m.y end` in a constructor), a
        // parameter, a local function value -- used to be taken as
        // returning ONE value, so every target after the first got nil.
        // Every compiled function now stores how many values it returned
        // in [RET_COUNT] (node_return()), and __builtin_exec presets 1 for
        // runtime routines, whose R2/R3 are just scratch. So: take values
        // 2 and 3 from R2/R3 when [RET_COUNT] covers them, nil otherwise.
        // An intrinsic emits no exec call for this node (g_last_exec_call),
        // and gives one value.
        // -----------------------------------------------------------------
        int n_targets = 0;
        for (ASTNode *t = curr_tgt; t != NULL; t = t->next) n_targets++;

        if (return_count == 1 && !callee_is_static && n_targets >= 2) {
            // R2/R3 must not be handed out as the registers that receive
            // the values: they ARE values 2 and 3 until copied.
            int pin2 = register_pinned[2], pin3 = register_pinned[3];
            register_pinned[2] = register_pinned[3] = 1;
            int v0 = allocate_register();
            mark_register_live(v0, 10000);
            register_pinned[2] = pin2; register_pinned[3] = pin3;

            generate_asm(curr_val, v0);
            ensure_in_register(v0);
            bool counted = (g_last_exec_call == curr_val);

            register_pinned[2] = register_pinned[3] = 1;
            int v1 = allocate_register();
            mark_register_live(v1, 10000);
            int v2 = allocate_register();
            mark_register_live(v2, 10000);
            register_pinned[2] = pin2; register_pinned[3] = pin3;

            if (counted) {
                int id = get_next_label();
                const char *ctx = get_current_function_name();
                emit_asm("MOV R%d, R2 ; return value 1, if there is one\n", v1);
                emit_asm("MOV R%d, R3 ; return value 2, if there is one\n", v2);
                int c = allocate_register();
                emit_asm("MOV R%d, [RET_COUNT]\n", c);
                emit_asm("ILT R%d, 2\n", c);
                emit_asm("JF  R%d, __%s_mret1_%d\n", c, ctx, id);
                emit_asm("MOV R%d, BOXED_NIL ; fewer than 2 values returned\n", v1);
                emit_asm("__%s_mret1_%d:\n", ctx, id);
                emit_asm("MOV R%d, [RET_COUNT]\n", c);
                emit_asm("ILT R%d, 3\n", c);
                emit_asm("JF  R%d, __%s_mret2_%d\n", c, ctx, id);
                emit_asm("MOV R%d, BOXED_NIL ; fewer than 3 values returned\n", v2);
                emit_asm("__%s_mret2_%d:\n", ctx, id);
                unlock_register(c);
            } else {
                emit_asm("MOV R%d, BOXED_NIL\n", v1);
                emit_asm("MOV R%d, BOXED_NIL\n", v2);
            }

            // Park one value per target, then store in reverse (as above).
            ASTNode *dt[64];
            int      dn = 0;
            for (ASTNode *t = curr_tgt; t != NULL; t = t->next) {
                if (dn >= 64) {
                    compiler_error(ERR_INTERNAL, -1,
                        "Multiple assignment exceeds 64-target internal limit");
                }
                dt[dn++] = t;
            }
            int vals[3] = { v0, v1, v2 };
            for (int i = 0; i < dn; i++) {
                if (i < 3) {
                    emit_asm("PUSH R%d ; park value %d for target #%d\n", vals[i], i, i);
                } else {
                    emit_asm("MOV R%d, BOXED_NIL\n", v2);
                    emit_asm("PUSH R%d ; nil for target #%d\n", v2, i);
                }
            }
            unlock_register(v0);
            unlock_register(v1);
            unlock_register(v2);

            for (int i = dn - 1; i >= 0; i--) {
                int v = allocate_pinned_register();
                mark_register_live(v, 1);
                emit_asm("POP R%d ; value for target #%d\n", v, i);
                store_target_at(dt[i], i, v, node->as.mult_assign.is_local);
                unlock_pinned_register(v);
            }
            return;
        }
    }

    // --- Standard & Multiple Assignment Evaluation ---
    //
    // FIX: values must ALL be evaluated BEFORE any target is written, or a
    // swap idiom like `a, b = b, a` breaks. The old version evaluated and
    // immediately stored one target/value pair at a time -- so by the time
    // the SECOND value expression (reading 'a') was evaluated, the FIRST
    // target ('a') had already been overwritten with 'b's original value.
    // That's exactly the bug: `sa, sb = sb, sa` produced sa=2 (correct)
    // then sb=2 (wrong -- should be 1, sa's ORIGINAL value).
    //
    // This mirrors the same evaluate-everything-first discipline the
    // multi-return-call branch above already uses for the identical class
    // of hazard. PASS 1 evaluates every value and pushes it to the stack;
    // PASS 2 (after every value is safely evaluated, before any target is
    // touched) pops them back off in reverse and performs the actual
    // assignments/table-sets.
    //
    // NOTE: this bypasses the try_emit_table_set_intrinsic() fast path
    // that used to run per-pair for NODE_TABLE_GET targets -- table-set
    // targets now always go through the general __builtin_table_set CALL
    // in Pass 2 instead. That's a correctness-over-micro-optimization
    // trade-off; flagging it in case that intrinsic mattered for perf and
    // you want to fold it back into Pass 2's NODE_TABLE_GET branch later.
    {
        ASTNode *targets_arr[64];
        int      n = 0;
        ASTNode *t = curr_tgt;
        while (t != NULL) {
            if (n >= 64) {
                compiler_error(ERR_INTERNAL, -1,
                    "Multiple assignment exceeds 64-target internal limit");
            }
            targets_arr[n++] = t;
            t = t->next;
        }

        // PASS 1: evaluate every RHS value (nil-padding missing ones) and
        // push it to the stack immediately, in target order, BEFORE any
        // target is written.
        ASTNode *scan_val = curr_val;
        ASTNode *values_arr[64];
        bool     value_float[64] = { false };   // --int: generated as float bits
        for (int i = 0; i < n; i++) {
            values_arr[i] = scan_val;

            if (mv_assign && scan_val != NULL && scan_val->next == NULL && n - i >= 2) {
                // the last expression's values fill every remaining target
                emit_mv_to_buf(scan_val);
                emit_mv_push_values(n - i);
                for (int k = i; k < n; k++) values_arr[k] = NULL;
                break;
            }

            // `local function f` (desugared to `local f; f = function`) and
            // plain re-assignment of an existing local/upvalue: record (or
            // clear) which function the local now names, BEFORE the value
            // is generated -- so a recursive call inside the body already
            // sees it. See resolve_function_symbol().
            if (!node->as.mult_assign.is_local && targets_arr[i]->type == NODE_IDENTIFIER) {
                SymbolNode *ts = resolve_symbol(targets_arr[i]->as.id.name);
                if (ts != NULL && ts->type != SYM_GLOBAL) {
                    ts->fn_alias = (scan_val != NULL && scan_val->type == NODE_FUNCTION_POINTER &&
                                    scan_val->as.func_ptr.func_def != NULL)
                                 ? scan_val->as.func_ptr.mangled_name : NULL;
                }
            }

            int tmp_reg = allocate_pinned_register();
            mark_register_live(tmp_reg, 1);

            if (scan_val != NULL) {
                value_float[i] = intmode_store_is_float(targets_arr[i], scan_val,
                                                        node->as.mult_assign.is_local);
                if (value_float[i]) intmode_gen_float(scan_val, tmp_reg);
                else
                generate_asm(scan_val, tmp_reg);
                scan_val = scan_val->next;
            } else {
                emit_asm("MOV R%d, BOXED_NIL ; Pad missing value with Nil", tmp_reg);
            }

            ensure_in_register(tmp_reg);
            emit_asm("PUSH R%d ; Pass 1: hold evaluated RHS value #%d until all targets are known", tmp_reg, i);
            unlock_pinned_register(tmp_reg);
        }

        // PASS 2: pop values back off in REVERSE (stack is LIFO, so the
        // LAST value pushed -- the last target's -- comes off first) and
        // perform the actual assignments.
        for (int i = n - 1; i >= 0; i--) {
            ASTNode *tgt = targets_arr[i];

            val_reg = allocate_pinned_register();
            mark_register_live(val_reg, 1);
            emit_asm("POP R%d ; Pass 2: retrieve evaluated RHS value for target #%d", val_reg, i);

            if (tgt->type == NODE_IDENTIFIER && node->as.mult_assign.is_local) {
                SymbolNode *sym = register_local(tgt->as.id.name);
                ASTNode    *v   = values_arr[i];
                if (sym->type != SYM_GLOBAL) {   // top-level 'local' is a RAM global
                    sym->fn_alias = (v != NULL && v->type == NODE_FUNCTION_POINTER &&
                                     v->as.func_ptr.func_def != NULL)
                                  ? v->as.func_ptr.mangled_name : NULL;
                }
                if (value_float[i]) sym->is_float = true;   // --int: a float local
                emit_initialize_local(sym, val_reg);
            } else {
                s_value_is_float = value_float[i];
                store_target_at(tgt, i, val_reg, node->as.mult_assign.is_local);
                s_value_is_float = false;
            }

            unlock_pinned_register(val_reg);
        }
    }
}
