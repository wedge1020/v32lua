#include "rtrim.h"
#include "v32lua.h"
#include "intmode.h"

// Allocate storage for the global variables exactly once
int  o_optflag  = 0; // by default, no compiler optimizations take place
bool g_debug_mode = false;
bool g_bios_mode  = false;
const char *g_asm_filename = NULL;
const char *g_lua_filename = NULL;
int g_temp_asm_line        = 0;      // Adjust buffer size to match your project's original size
int g_current_lua_line = 0;
char g_current_label[256];      // Adjust buffer size to match your project's original size
FILE *temp_debug_stream = NULL;

// Private to this module; cannot be accidentally modified by other files
FILE *active_out_stream = NULL;

/* Sets the target stream for compilation output */
void  set_output_stream (FILE* stream)
{
    active_out_stream  = stream;
}

/* Returns the current output stream, safely falling back to stdout if none is set */
FILE *out (void)
{
    if (active_out_stream == NULL)
    {
        // Safe fallback: allows debug runs without -o to still print to the console
        return (stdout);
    }
    return (active_out_stream);
}

/* Closes the stream if open and resets the internal pointer */
void  close_output_stream (void)
{
    if ((active_out_stream != NULL) &&
        (active_out_stream != stdout))
       {
        fclose (active_out_stream);
        active_out_stream   = NULL;
    }
}

// --- Columnar & Peephole Optimizer State ---
char last_emitted_inst[32]   = "";
char last_emitted_dest[128] = "";
char last_emitted_src[128]  = "";

void trim_spaces(char *str) {
    int len = strlen(str);
    while (len > 0 && (str[len-1] == ' ' || str[len-1] == '\t' || str[len-1] == '\r' || str[len-1] == '\n')) {
        str[len-1] = '\0';
        len--;
    }
    int start = 0;
    while (str[start] == ' ' || str[start] == '\t') start++;
    if (start > 0) memmove(str, str + start, strlen(str + start) + 1);
}

// Recursively flattens an AST chain like table_get(table_get("ioports", "gpu"), "clear")
// into a flat C string "ioports.gpu.clear". Returns 1 if successful, 0 if dynamic.
int resolve_static_path(ASTNode* node, char* path_buffer) {
    if (!node)
    {
        fprintf (stderr, "[resolve_static_path] node is NULL\n");
        return 0;
    }

    if (node->type == NODE_IDENTIFIER) {
        strcpy(path_buffer, node->as.id.name);
        return (1);
    }

    if (node->type == NODE_TABLE_GET && node->as.table_get.key->type == NODE_STRING) {
        char base_path[256] = {0};
        if (resolve_static_path(node->as.table_get.table_expr, base_path)) {
            sprintf(path_buffer, "%s.%s", base_path, node->as.table_get.key->as.string_val.value);
            return (1);
        }
    }
    
    return 0;
}

int  get_expected_arity (ASTNode *target)
{
    if (!target) return -1;

    // 1. Direct function call: foo(1, 2)
    if (target->type == NODE_IDENTIFIER) {
        SymbolNode *sym = resolve_function_symbol(target->as.id.name);
        if (sym && sym->is_function) {
            return sym->arity;
        }
    }

    // 2. Method or static table call: player:draw() -> resolves to "player.draw"
    char path_buf[256] = {0};
    if (resolve_static_path(target, path_buf)) {
        // First, try direct lookup
        SymbolNode *sym = resolve_symbol(path_buf);
        if (sym && sym->is_function) {
            return sym->arity;
        }

        // NEW: Try mangled lookup by converting '.' and ':' to '_'
        char mangled_buf[256];
        strncpy(mangled_buf, path_buf, sizeof(mangled_buf) - 1);
        mangled_buf[sizeof(mangled_buf) - 1] = '\0';

        for (int i = 0; mangled_buf[i] != '\0'; i++) {
            if (mangled_buf[i] == '.' || mangled_buf[i] == ':') {
                mangled_buf[i] = '_';
            }
        }

        sym = resolve_symbol(mangled_buf);
        if (sym && sym->is_function) {
            return sym->arity;
        }
    }

    return -1;
}

int  count_function_locals(ASTNode* node)
{
    int count = 0;

    // Traverse sibling statements in the current block
    while (node != NULL) {
        switch (node->type) {
            case NODE_MULTIPLE_ASSIGNMENT:
                // Check if this assignment is a local declaration
                if (node->as.mult_assign.is_local) {
                    // Count how many variables are in the target list
                    ASTNode* target = node->as.mult_assign.targets_head;
                    while (target != NULL) {
                        count++;
                        target = target->next;
                    }
                }
                break;

            case NODE_IF: {
                // Recurse into both branches of an IF statement
                int  max       = 0;
                int  tmpcount  = 0;
                max            = count_function_locals (node -> as.if_stmt.if_body);
                tmpcount       = count_function_locals (node -> as.if_stmt.else_body);
                if (tmpcount  >  max)
                {
                    max        = tmpcount;
                }
                count          = count + max;
                break;
            }

            case NODE_DO_BLOCK:
                count += count_function_locals(node->as.do_block.body);
                break;

            case NODE_WHILE:
                // Recurse into WHILE loop bodies
                count += count_function_locals(node->as.while_loop.body);
                break;

            case NODE_REPEAT:
                // Recurse into REPEAT loop bodies -- no hidden control
                // variables to account for here, unlike numeric-for's +3.
                count += count_function_locals(node->as.repeat_loop.body);
                break;

            case NODE_FOR_NUMERIC:
                // node_for_numeric() registers FOUR synthetic/user locals per
                // loop, not three: limit_var, step_var, control_var, AND the
                // user-visible index_var (control_var is a hidden driver
                // separate from the index the body sees -- see the
                // CLOSURE_NOTE comment on node_for_numeric() itself). The
                // previous "+3" here undercounted by one slot per numeric
                // for loop.
                count += 4 + count_function_locals(node->as.for_numeric.body);
                break;

            case NODE_FOR_GENERIC: {
                // node_for_generic() registers THREE synthetic iterator-state
                // locals (__for_iter_N, __for_state_N, __for_key_N) PLUS one
                // local per user-visible loop variable (e.g. the `j` and `e`
                // in `for j, e in ipairs(t) do`). The old code only ever
                // counted the fixed 3 and completely ignored var_list, so
                // any generic-for loop with loop variables undercounted its
                // own stack requirement.
                //
                // It also recursed using node->as.for_numeric.body instead
                // of node->as.for_generic.body. Because these are different
                // union members (for_numeric has 5 pointer-sized fields,
                // for_generic only 3) and every ASTNode is calloc()'d,
                // .for_numeric.body silently read back zeroed/NULL memory
                // instead of the loop's real body -- meaning the entire
                // contents of every generic-for loop's body (nested ifs,
                // nested loops, local declarations) were INVISIBLE to this
                // pre-pass, undercounting far more severely than the missing
                // var_list alone. This is what let a nested
                // `for j, e in ipairs(...)` loop's own synthetic locals
                // and loop variables collide at runtime with an unrelated
                // register spill slot computed from the too-small total.
                int var_count = 0;
                for (ASTNode *v = node->as.for_generic.var_list; v != NULL; v = v->next) {
                    var_count++;
                }
                count += 3 + var_count + count_function_locals(node->as.for_generic.body);
                break;
            }

            case NODE_FUNCTION_DEF:
                // CRITICAL BOUNDARY: Do NOT recurse into nested function definitions!
                // Any locals inside a closure/nested function belong to THAT function's 
                // stack frame, not our current enclosing function.
                break;

            default:
                break;
        }

        node = node->next; // Move to the next statement in the block
    }

    return count;
}

int check_needs_stack (ASTNode *node)
{
    if (node  == NULL)
    {
        return (0);
    }

    switch (node -> type) {
        case NODE_FOR_NUMERIC:
        case NODE_FOR_GENERIC:
        case NODE_CONCAT:
        case NODE_BAND: case NODE_BOR: case NODE_BXOR: case NODE_SHL: case NODE_SHR:
        case NODE_LSHR: case NODE_ROTL: case NODE_ROTR:
        case NODE_TABLE_SET:
        case NODE_TABLE_GET:
        case NODE_ASM:
        case NODE_RAWASM:
            return (1);

        case NODE_FUNCTION_CALL: {
            // If it's a compile-time intrinsic like hex(), it doesn't need stack space!
            if (node -> as.call.target -> type == NODE_IDENTIFIER) {
                const char *name = node -> as.call.target -> as.id.name;
                if (strcmp (name, "hex") == 0) {
                    return 0; // Leaf intrinsic: no stack required
                }
            }
            return (1); // Standard function call: stack required
        }

        case NODE_IDENTIFIER:
            if (node->as.id.name && strcmp(node->as.id.name, "self") == 0) return (1);
            break;

        case NODE_RETURN: {
            int ret_count = 0;
            ASTNode *expr = node->as.return_stmt.expressions_head;
            while (expr) {
                ret_count++;
                if (check_needs_stack(expr)) return (1);
                expr = expr->next;
            }
            if (ret_count > 3) return (1);
            break;
        }

        case NODE_WHILE:
            if (check_needs_stack(node->as.while_loop.condition)) return (1);
            if (check_needs_stack(node->as.while_loop.body)) return (1);
            break;

        case NODE_REPEAT:
            if (check_needs_stack(node->as.repeat_loop.body)) return (1);
            if (check_needs_stack(node->as.repeat_loop.condition)) return (1);
            break;

        case NODE_IF:
            if (check_needs_stack (node -> as.if_stmt.condition)) return (1);
            if (check_needs_stack (node -> as.if_stmt.if_body))   return (1);
            if (check_needs_stack (node -> as.if_stmt.else_body)) return (1);
            //fprintf (stderr, "[IF] stack check: doesn't need one\n");
            break;

        case NODE_DO_BLOCK:
            if (check_needs_stack(node->as.do_block.body)) return (1);
            break;

        case NODE_MULTIPLE_ASSIGNMENT: {
            ASTNode* curr_tgt = node->as.mult_assign.targets_head;
            while (curr_tgt) { if (check_needs_stack(curr_tgt)) return (1); curr_tgt = curr_tgt->next; }
            ASTNode* curr_val = node->as.mult_assign.values_head;
            while (curr_val) { if (check_needs_stack(curr_val)) return (1); curr_val = curr_val->next; }
            break;
        }

        case NODE_ADD:
        case NODE_SUB:
        case NODE_MUL:
        case NODE_DIV:
        case NODE_MOD:
        case NODE_FLOORDIV:
        case NODE_POW:
        case NODE_AND:
        case NODE_OR:
        case NODE_RELATIONAL:
            if (check_needs_stack(node->as.binary.left))  return (1);
            if (check_needs_stack(node->as.binary.right)) return (1);
            break;

        default:
            break;
    }

    return check_needs_stack (node -> next);
}

// ----------------------------------------------------------------------------
// goto / ::label:: support. Labels are visible in their own block and every
// block nested in it, including FORWARD references (`goto continue` before
// `::continue::`), and the same name may be reused in sibling blocks -- the
// usual `::continue::` at the end of several loops in one function. So each
// block pre-registers its own labels (unique asm name each) on a scope stack
// before any of its statements are generated; a goto resolves to the
// innermost visible label of the same function. Frames reserve all locals up
// front, so a statement-level goto is a plain JMP.
// ----------------------------------------------------------------------------
typedef struct {
    const char *name;
    const char *func;
    ASTNode    *node;
    char        asm_label[192];
} LabelEntry;
static LabelEntry label_stack[512];
static int        label_top = 0;

static int push_label_scope (ASTNode *head)
{
    int mark = label_top;
    const char *func = get_current_function_name ();
    for (ASTNode *s = head; s != NULL; s = s->next) {
        if (s->type != NODE_LABEL) continue;
        for (int i = mark; i < label_top; i++) {
            if (strcmp (label_stack[i].name, s->as.id.name) == 0) {
                compiler_error (ERR_SEMANTIC, s->line_number,
                    "label '%s' already defined in this block", s->as.id.name);
            }
        }
        if (label_top >= 512) {
            compiler_error (ERR_INTERNAL, s->line_number, "too many nested labels");
        }
        LabelEntry *e = &label_stack[label_top++];
        e->name = s->as.id.name;
        e->func = func;
        e->node = s;
        snprintf (e->asm_label, sizeof (e->asm_label), "__%s_label_%s_%d",
                  func, s->as.id.name, get_next_label ());
    }
    return mark;
}

static void pop_label_scope (int mark) { label_top = mark; }

static void emit_label_node (ASTNode *node)
{
    for (int i = label_top - 1; i >= 0; i--) {
        if (label_stack[i].node == node) {
            emit_asm ("%s:\n", label_stack[i].asm_label);
            return;
        }
    }
}

static void emit_goto_node (ASTNode *node)
{
    const char *func = get_current_function_name ();
    for (int i = label_top - 1; i >= 0; i--) {
        if (strcmp (label_stack[i].func, func) == 0 &&
            strcmp (label_stack[i].name, node->as.id.name) == 0) {
            emit_asm ("JMP %s ; goto %s\n", label_stack[i].asm_label, node->as.id.name);
            return;
        }
    }
    compiler_error (ERR_SEMANTIC, node->line_number,
        "no visible label '%s' for goto", node->as.id.name);
}

void generate_block(ASTNode *head) {
    int label_mark = push_label_scope (head);
    ASTNode *current = head;
    while (current != NULL) {
        // -------------------------------------------------------------
        // FIX: previously this allocated a temp_reg for every statement
        // except NODE_BREAK/NODE_RETURN, on the assumption every
        // statement needs somewhere to put a result. But node_if(),
        // node_while(), node_for_numeric(), node_for_generic(), and
        // node_do_block() all take ONLY an ASTNode* -- no dest_reg
        // parameter -- and never write to one. Handing them a temp_reg
        // anyway just leaves it locked, uselessly, for as long as that
        // statement takes to fully generate -- which for a NODE_IF
        // nested inside an elseif chain (your grammar desugars elseif
        // into a NODE_IF sitting alone in the previous branch's
        // else_body) means the WHOLE REST OF THE CHAIN, since
        // generate_block(else_body) allocates one more temp_reg per
        // nesting level and doesn't release it until everything below
        // that level has finished generating. Each elseif branch
        // permanently stacked one more locked-but-useless register on
        // top of the last, which is why register numbers climbed
        // higher (R6, R7, R8, R9...) the deeper into the chain you
        // went, and why corruption only appeared several branches in --
        // eventually there weren't enough real registers left for what
        // each branch's own condition check and function call actually
        // needed.
        //
        // These node types are statement-only control structures: they
        // never produce a value a caller could consume, so there's
        // nothing to protect a register FOR in the first place. Route
        // them through the same 0-dest_reg path as break/return.
        // -------------------------------------------------------------
        bool produces_no_value =
            (current->type == NODE_BREAK)           ||
            (current->type == NODE_RETURN)          ||
            (current->type == NODE_IF)              ||
            (current->type == NODE_WHILE)           ||
            (current->type == NODE_REPEAT)          ||
            (current->type == NODE_FOR_NUMERIC)     ||
            (current->type == NODE_FOR_GENERIC)     ||
            (current->type == NODE_DO_BLOCK)        ||
            (current->type == NODE_FUNCTION_DEF)    ||
            (current->type == NODE_MULTIPLE_ASSIGNMENT);

        if (!produces_no_value) {
            // Only actual value-producing expression-statements (bare
            // function calls used as statements, etc.) still get a
            // temp_reg -- and even for those, this register is released
            // immediately after that ONE statement's own codegen
            // returns, not held across any further nested block.
            int temp_reg = allocate_register();

            // Mark as live for this statement
            mark_register_live (temp_reg, 1);

            generate_asm(current, temp_reg);
            unlock_register(temp_reg);
        } else {
            // Statements that don't produce values, or whose handler
            // takes no dest_reg parameter at all: no register needed.
            generate_asm(current, 0);
        }
        current = current->next;
    }
    pop_label_scope (label_mark);
}

void  generate_asm (ASTNode *node, int  dest_reg)
{
    if (node                    != NULL)
    {
        // Automatically synchronize the tracker with the current AST element's source line
        if (g_debug_mode) {
            // A compound statement's node is made when its parse ends, so it
            // carries its LAST line; its first instructions belong to the
            // header, which the children (condition, bounds) set themselves.
            if (node->type != NODE_WHILE && node->type != NODE_REPEAT &&
                node->type != NODE_FOR_NUMERIC && node->type != NODE_FOR_GENERIC &&
                node->type != NODE_IF && node->type != NODE_DO_BLOCK &&
                node->type != NODE_FUNCTION_DEF)
                g_current_lua_line = node->line_number;
        }

        if (g_verbose_debug && node != NULL) {
            fprintf(stderr, "\n[debug] generate_asm(): Processing node type %d at line %d\n",
                    node->type, node->line_number);
        }

        switch (node -> type)
        {
            case NODE_WHILE:
                node_while (node);
                break;

            case NODE_REPEAT:
                node_repeat (node);
                break;

            case NODE_FOR_NUMERIC:
                node_for_numeric (node);
                break;

            case NODE_FOR_GENERIC:
                node_for_generic (node);
                runtime_req.needs_tables = true;  // pairs/ipairs need tables
                break;

            case NODE_BREAK:
                node_break ();
                break;

            case NODE_GOTO:
                emit_goto_node (node);
                break;

            case NODE_LABEL:
                emit_label_node (node);
                break;

            case NODE_IF:
                node_if (node);
                break;

            case NODE_DO_BLOCK:
                node_do_block (node);
                break;

            case NODE_FUNCTION_DEF:
                node_function_def (node);
                break;

            case NODE_UNARY:
                node_unary (node, dest_reg);
                break;
                             
            case NODE_MULTIPLE_ASSIGNMENT:
                node_multiple_assignment (node);
                break;

            case NODE_IDENTIFIER:
                node_identifier (node, dest_reg);
                break;

            case NODE_FUNCTION_CALL:
                node_function_call (node, dest_reg);
                runtime_req.needs_exec          = true;
                break;

            case NODE_FUNCTION_POINTER:
                node_function_pointer (node, dest_reg);
                break;

            case NODE_RETURN:
                node_return (node);
                break;

            case NODE_ADD:
                node_add (node, dest_reg);
                break;

            case NODE_MUL:
                node_mul (node, dest_reg);
                break;

            case NODE_SUB:
                node_sub (node, dest_reg);
                break;
        
            case NODE_DIV:
                node_div (node, dest_reg);
                break;

            case NODE_MOD:
                node_mod (node, dest_reg);
                break;

            case NODE_POW:
                node_pow (node, dest_reg);
                break;

            case NODE_FLOORDIV:
                node_floordiv (node, dest_reg);
                break;

            case NODE_BAND: case NODE_BOR: case NODE_BXOR: case NODE_SHL:
            case NODE_SHR:  case NODE_LSHR: case NODE_ROTL: case NODE_ROTR:
                node_bitop (node, dest_reg);
                break;

            case NODE_BOOLEAN:
                node_boolean (node, dest_reg);
                break;

            case NODE_NIL:
                node_nil (dest_reg);
                break;

            case NODE_AND:
                node_and (node, dest_reg);
                break;

            case NODE_OR:
                node_or (node, dest_reg);
                break;

            case NODE_RELATIONAL:
                node_relational (node, dest_reg);
                break;

            case NODE_VARIADIC_EXPR:
                // '...' in a single-value context (local a = ..., f(...) as a
                // non-final argument, x + ...): the FIRST vararg, or nil if
                // there are none. This used to be an empty stub that left
                // dest_reg holding garbage -- `local a = ...` read back the
                // raw argument-count word (1.4e-45). The table constructor
                // expands '...' to all values itself (node_table.c).
                if (dest_reg != 0) {
                    emit_asm("MOV R%d, BOXED_NIL ; '...' -> nil unless a vararg exists\n", dest_reg);
                    if (context_stack_head != NULL && context_stack_head->vararg_count_offset != -1) {
                        int cnt  = allocate_register();
                        lock_register(cnt);
                        int addr = allocate_register();
                        char done[128];
                        snprintf(done, sizeof(done), "__%s_vararg1_done_%d",
                                 get_current_function_name(), get_next_label());
                        emit_asm("MOV R%d, BP\n", addr);
                        emit_asm("IADD R%d, %d ; BP offset of runtime arg count\n",
                                 addr, context_stack_head->vararg_count_offset);
                        emit_asm("MOV R%d, [R%d]\n", cnt, addr);
                        emit_asm("ISUB R%d, %d ; -> vararg count\n",
                                 cnt, context_stack_head->fixed_param_count);
                        // vararg #index (0 unless an intrinsic call spread
                        // `...` into explicit arguments, see core.c)
                        int vi = node->as.vararg.index;
                        emit_asm("IGT R%d, %d\n", cnt, vi);
                        emit_asm("JF R%d, %s\n", cnt, done);
                        emit_asm("MOV R%d, BP\n", addr);
                        emit_asm("IADD R%d, %d ; vararg #%d\n",
                                 addr, context_stack_head->vararg_first_offset + vi, vi);
                        emit_asm("MOV R%d, [R%d]\n", dest_reg, addr);
                        emit_asm("%s:\n", done);
                        unlock_register(addr);
                        unlock_register(cnt);
                    }
                }
                break;

            case NODE_STRING:
                node_string (node, dest_reg);
                runtime_req.needs_strings       = true;
                break;

            case NODE_CONCAT:
                node_concat (node, dest_reg);
                runtime_req.needs_strings       = true;
                break;

            case NODE_TABLE_CONSTRUCTOR:
                node_table_constructor(node, dest_reg);
                runtime_req.needs_tables        = true;
                runtime_req.needs_memory_alloc  = true;
                break;

            case NODE_TABLE_SET:
                node_table_set (node);
                runtime_req.needs_tables        = true;
                break;

            case NODE_TABLE_GET:
                node_table_get (node, dest_reg);
                runtime_req.needs_tables        = true;
                break;

            case NODE_NUMBER:
                node_number (node, dest_reg);
                break;

            case NODE_ASM:
                node_asm (node);
                break;

            case NODE_RAWASM:
                node_rawasm (node);
                break;

            case NODE_COMMENT_LINE:
                node_comment_line (node);
                break;

            case NODE_COMMENT_BLOCK:
                node_comment_block (node);
                break;

            case NODE_CART_HINT:
                node_cart_hint (node, dest_reg);
                break;

            default:
                break;
        }
    }
}

void generate_global_setup (ASTNode *node)
{
    // 1. Emit the section header and entry label
    emit_asm ("\n; --- Global Variable & Runtime Initialization ---\n");
    emit_asm ("__global_scope_initialization:\n");
    emit_asm ("PUSH BP\n");
    emit_asm ("MOV BP, SP\n");

    // Top-level 'local' declarations no longer take [BP-N] slots at all --
    // register_all_globals_prepass() gives every one of them a real RAM word,
    // because this routine's frame is gone the moment it RETs and a chunk
    // local has to outlive that. (See the prepass header comment for the
    // storage-class-by-luck bug that motivated the change.)
    //
    // count_function_locals() still counts them, so this over-reserves by
    // however many top-level locals the chunk declares. That is deliberately
    // left alone: it is slack, not corruption, and the reservation still has
    // to cover the genuine stack locals that nested blocks (if/do/while/for)
    // at the top level DO allocate -- plus the NUM_GPRS spill window that
    // every PUSH/POP in top-level expression codegen relies on.
    int num_locals = count_function_locals (node);
    reset_spill_slots (-(num_locals + 1));
    int total_stack = num_locals + NUM_GPRS;
    if (total_stack > 0) {
        emit_asm ("ISUB SP, %d ; Reserve stack for top-level locals + spills\n", total_stack);
    }

    // HEAP_START is emitted by emit_variable_map(), which runs after ALL
    // codegen -- so it reflects the FINAL next_ram_address. Baking the
    // literal in here instead was wrong the moment any global got
    // registered later in this very routine (a top-level 'local', an
    // __extra_ret_N slot, an implicitly-created global): the heap would
    // then start on top of those words. The clamp to a minimum of 4
    // (reserving nil/false/true) lives in emit_variable_map() now.
    emit_asm ("MOV R0, HEAP_START ; heap start (see variable map)");
    emit_asm ("MOV [HEAP_POINTER], R0");
    // Every global starts as nil. Their RAM words used to be left as they
    // were: 0.0 (a truthy number) in a freshly reset machine, and whatever
    // the BIOS left there on hardware -- so `if pause_player then return
    // end` with pause_player never assigned always returned (evercore's
    // player never moved).
    emit_asm ("CALL __globals_to_nil");

    // NEW: FTOA_SCRATCH_PTR_A/B MUST start at 0 -- their lazy-allocate
    // check in __builtin_ftoa_scratch_a/b treats "nonzero" as "a real
    // buffer already lives here." See the header comment above for what
    // goes wrong if that's not true. This is two words, unconditionally,
    // regardless of whether this program ever actually uses tostring()
    // on a float -- cheap enough that there's no reason to make it
    // conditional.
    emit_asm ("MOV R0, 0\n");
    emit_asm ("MOV [FTOA_SCRATCH_PTR_A], R0 ; must start at 0 -- see generate_global_setup() comment\n");
    emit_asm ("MOV [FTOA_SCRATCH_PTR_B], R0 ; must start at 0 -- see generate_global_setup() comment\n");
    gc_emit_init ();      // --gc arena: no arena open; the scratch buffers now

    // PICO-8: GPU regions, draw state, map + sprite flags -- BEFORE any
    // top-level cart statement below can call mset()/fget()/spr().
    if (runtime_req.needs_pico8)
    {
        emit_asm ("CALL __builtin_pico8_init ; PICO-8 regions, draw state, map/flags RAM\n");
    }

    // Unconditional -- see the allocation comment in main.c.
    {
        emit_asm ("MOV R1, VIRCON32_BTN_PREV_STATE ; zero-init btnp() prev-state     table\n");
        emit_asm ("MOV R2, 44\n");
        emit_asm ("MOV R3, 0\n");
        emit_asm ("__vircon32_btn_prev_state_zero_loop:\n");
        emit_asm ("JF R2, __vircon32_btn_prev_state_zero_done\n");
        emit_asm ("MOV [R1], R3\n");
        emit_asm ("IADD R1, 1\n");
        emit_asm ("ISUB R2, 1\n");
        emit_asm ("JMP __vircon32_btn_prev_state_zero_loop\n");
        emit_asm ("__vircon32_btn_prev_state_zero_done:\n");

        emit_asm ("OUT INP_SelectedGamepad, 0 ; gamepad 0 selected, and known to be\n");
        emit_asm ("MOV R1, 0\n");
        emit_asm ("MOV [V32IO_GAMEPAD], R1 ; (the port can't be read back: v32io.s)\n");
        emit_asm ("MOV R1, 1 ; sfx.play() round-robin starts at channel 1\n");
        emit_asm ("MOV [VIRCON32_SFX_CURSOR], R1\n");
        emit_asm ("MOV R1, 0 ; no channels claimed by either namespace yet\n");
        emit_asm ("MOV [VIRCON32_MUSIC_CHANNEL_MASK], R1\n");
        emit_asm ("MOV [VIRCON32_SFX_CHANNEL_MASK], R1\n");
        emit_asm ("MOV [META_CALL_DEPTH], R1 ; no __call trampolines pending\n");
        emit_asm ("MOV [STRLEN_CACHE], R1 ; no long string measured yet\n");
    }

    // v32kbd keyboard: state and strobe baseline (v32kbd.c)
    v32kbd_emit_setup ();

    // v32mouse: pointer and counter baseline (v32mouse.c)
    v32mouse_emit_setup ();

    // V32SYNTH: wave loops on, voices silent (--#tone, synth.c)
    synth_emit_setup ();

    // NEW: Explicitly nil-initialize every plain (non-function) global.
    // Previously a global's value before its first assignment was
    // whatever raw bits already happened to be sitting in that RAM
    // address -- not guaranteed to decode as BOXED_NIL, or even as a
    // well-formed boxed value at all. Two separate problems, one fix:
    //   (1) Correctness: reading an unassigned Lua global should always
    //       observe `nil`, the same as a real Lua table lookup on a
    //       missing key. Nothing previously guaranteed that here.
    //   (2) Defense in depth: even if some other lazy-init mechanism
    //       someday has the same "assumes zero at boot" bug the scratch
    //       pointers had, every ordinary global at least starts in a
    //       well-defined, easily-recognized (BOXED_NIL) state instead of
    //       silently inheriting stale memory from a previous run.
    // This intentionally EXCLUDES function-slot globals (is_function ==
    // 1): those get their real value (a boxed function pointer) written
    // unconditionally by the existing top-level-statement loop below (or
    // by codegen elsewhere for every declared function), so nil-ing them
    // here first is redundant, not incorrect -- but skipping them keeps
    // this loop's intent ("nil is a global's correct pre-assignment
    // default") honest; a function slot's pre-assignment default was
    // never meant to be nil, it's meant to be its own address.
    if (global_scope != NULL)
    {
        SymbolNode *sym = global_scope->symbols;
        bool wrote_nil_setup = false;
        while (sym != NULL)
        {
            if (sym->type == SYM_GLOBAL && !sym->is_function)
            {
                if (!wrote_nil_setup)
                {
                    emit_asm ("MOV R0, BOXED_NIL\n");
                    wrote_nil_setup = true;
                }
                emit_asm ("MOV [var_%s], R0 ; nil-init global '%s'\n", sym->name, sym->name);
            }
            sym = sym->next;
        }
    }

    tilemap_emit_constants ();   // NAME_WIDTH, ... of the --#tilemap hints

    if (node != NULL)
    {
        ASTNode *current = node;
        int top_label_mark = push_label_scope (node);   // file-scope ::labels::
        g_debug_in_chunk = true;   // -g: ;@var / ;@scope for block locals of the main chunk

        while (current != NULL)
        {
            // 2. Filter out function definitions!
            // We only want top-level statements, assignments, and hints here.
            if (current -> type != NODE_FUNCTION_DEF)
            {
                // Allocate a temporary register from your inventory
                int temp_reg = allocate_register ();

                // Compile the top-level instruction (e.g., binding function pointers,
                // initializing variables, setting up cart hint resource IDs)
                generate_asm (current, temp_reg);

                // Return the register to the pool
                unlock_register (temp_reg);
            }

            // Move to the next statement in the AST chain
            current = current -> next;
        }
        g_debug_in_chunk = false;
        pop_label_scope (top_label_mark);
    }

    // 4. Emit RET to prevent falling through into __malloc or the runtime library
    emit_asm ("MOV SP, BP\n");
    emit_asm ("POP BP\n");
    emit_asm ("RET\n");
}

bool  g_emitting_hoisted_functions = false;   // see node_function_def()

void  generate_functions (ASTNode *node)
{
    while (node                   != NULL)
    {
        if (node -> type          == NODE_FUNCTION_DEF)
        {
            ASTNode *next_sibling  = node -> next;
            node -> next           = NULL;
            g_emitting_hoisted_functions = true;
            generate_asm (node, 0);
            g_emitting_hoisted_functions = false;
            node -> next           = next_sibling;
        }
        node                       = node -> next;
    }
}

void  show_global_symbol_list (const char *label)
{
    SymbolNode *tmp  = global_scope ? global_scope -> symbols : NULL;
    fprintf (stderr, "[debug] show_global_symbol_list(\"%s\")\n", label);
    while (tmp      != NULL)
    {
        fprintf (stderr, "[debug] %%define %s%s %d\n", (tmp -> is_function == 1) ? "func" : "var", tmp -> name, tmp -> location);
        tmp          = tmp -> next;
    }
}

// Scans the finished assembly for ';@src FILE:LINE' markers (';@src -' ends
// one) and writes FILE.debug.
static void write_source_map (const char *asm_path)
{
    char map_path[1100];
    snprintf (map_path, sizeof (map_path), "%s.debug", asm_path);
    FILE *in = fopen (asm_path, "r"), *map = fopen (map_path, "w");
    if (in == NULL || map == NULL) { if (in) fclose (in); if (map) fclose (map); return; }

    char line[8192], src[1024] = "", last_src[1024] = "", func[256] = "__chunk", last_func[256] = "";   // "__chunk": code outside any function (V32DBG-SPEC)
    int  src_line = 0, last_line = -1, n = 0;
    while (fgets (line, sizeof (line), in) != NULL)
    {
        n++;
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp (p, ";@src ", 6) == 0) {
            p += 6;
            if (p[0] == '-') { src_line = 0; last_line = -1; snprintf (func, sizeof (func), "__chunk"); continue; }
            const char *c = strrchr (p, ':');
            if (c == NULL) continue;
            snprintf (src, sizeof (src), "%.*s", (int) (c - p), p);
            src_line = atoi (c + 1);
        } else if (strncmp (p, "__global_scope_initialization:", 30) == 0) {
            snprintf (func, sizeof (func), "__chunk");   // the main chunk is not a function: its own name
        } else if (strncmp (p, "__function_", 11) == 0 && strchr (p, ':') != NULL) {
            size_t len = strcspn (p + 11, ":\r\n");
            snprintf (func, sizeof (func), "%.*s", (int) len, p + 11);
        } else if (src_line > 0 && p > line && *p >= 'A' && *p <= 'Z') {   // an instruction
            if (src_line != last_line || strcmp (func, last_func) != 0 || strcmp (src, last_src) != 0) {
                fprintf (map, "%s,%d,%s,%d,%s\n", asm_path, n, src, src_line, func);   // function on every row
                last_line = src_line;
                snprintf (last_src, sizeof (last_src), "%s", src);
                snprintf (last_func, sizeof (last_func), "%s", func);
            }
        }
    }
    fclose (in);
    fclose (map);
}

void generate_program (ASTNode *head)
{
    ASTNode *current             = NULL;
    char     buffer[1024];
    char    *check               = NULL;
    int      final_line_offset   = 0;

    // Must run before ANY codegen below touches NODE_FUNCTION_DEF bodies --
    // register_local()/register_parameter() consult the boxed_locals list
    // this populates the first time they see a captured name.
    analyze_closures (head);

    // =========================================================================
    // 1. CONDITIONAL ENTRY POINT CHECKS
    // =========================================================================
    SymbolNode *init_sym     = NULL;
    SymbolNode *main_sym     = NULL;
    SymbolNode *update_sym   = NULL;

    if (runtime_req.needs_tic80)
    {
        init_sym             = resolve_symbol ("BOOT");
        update_sym           = resolve_symbol ("TIC");
    }
    else if (runtime_req.needs_pico8)
    {
        init_sym             = resolve_symbol ("_init");
        main_sym             = resolve_symbol ("_draw");
        // _update60 (60 fps) wins over _update (30 fps) -- PICO-8's rule.
        update_sym           = resolve_symbol ("_update60");
        pico8_frame_step     = 1;
        if (update_sym == NULL || update_sym -> is_function != 1)
        {
            update_sym       = resolve_symbol ("_update");
            pico8_frame_step = 2;
        }
    }
    else
    {
        init_sym             = resolve_symbol ("init");
        main_sym             = resolve_symbol ("main");
        update_sym           = resolve_symbol ("game_loop");
    }

    bool  has_init           = (init_sym   != NULL && init_sym -> is_function   == 1);
    bool  has_main           = (main_sym   != NULL && main_sym -> is_function   == 1);
    bool  has_update         = (update_sym != NULL && update_sym -> is_function == 1);

    // If neither main() nor game_loop() exists, halt compilation immediately
    if (runtime_req.needs_tic80 && !has_update)
    {
        compiler_error(ERR_SEMANTIC, -1, 
            "Compilation failed: Your program must declare a 'TIC()' function.");
    }
    else if (runtime_req.needs_pico8)
    {
        // Nothing to require: a PICO-8 cart may be all top-level code or an
        // _init() running its own `while true do ... flip() end` loop. With
        // no _update/_draw the frame loop below just keeps time (and music)
        // once that code returns, as PICO-8 idles on the last frame.
    }
    else if (!has_update && !has_main)
    {
        compiler_error(ERR_SEMANTIC, -1, 
            "Compilation failed: Your program must declare either a 'main()' or a 'game_loop()' function.");
    }

    if (g_bios_mode)
    {
        SymbolNode *eh = resolve_symbol ("error_handler");
        if (eh == NULL || eh -> is_function != 1)
        {
            compiler_error (ERR_SEMANTIC, -1,
                "Compilation failed: -b (BIOS) requires a 'function error_handler()' "
                "(run by the console on a CPU hardware error)");
        }
        else if (eh -> arity != 0)
        {
            compiler_error (ERR_SEMANTIC, -1,
                "Compilation failed: -b (BIOS) 'error_handler()' cannot have any parameters");
        }
    }

    // =========================================================================
    // 2. CODE GENERATION SETUP
    // =========================================================================
    FILE *temp_asm_stream = tmpfile();
    if (g_debug_mode) {
        temp_debug_stream = tmpfile();
        g_temp_asm_line = 1;
        g_current_label[0] = '\0';
    }

    FILE *final_out_stream = out();
    set_output_stream(temp_asm_stream);
    // num=int tells v32opt that numbers are integers (--int): it must not fold
    // loop constants into float immediates. Float output keeps the old header.
    if (g_int_mode) emit_hint (";@hints 1 abi=caller-save lang=lua num=int");
    else            emit_hint (";@hints 1 abi=caller-save lang=lua");
    src_marker_end ();
    
    // =========================================================================
    // 3. EMIT COMPILED CODE ENTRY VECTOR
    // =========================================================================
    if (g_bios_mode)
    {
        // A BIOS starts with the hardware error vector: the console jumps
        // here when the CPU raises a hardware error (and the normal start
        // follows it). The exact same three instructions the Vircon32 C
        // compiler emits for `compile -b`, so the layout matches.
        emit_asm (";; --- Hardware Error Vector (BIOS) ---\n");
        emit_asm ("CALL __function_error_handler\n");
        emit_asm ("WAIT\n");
        emit_asm ("HLT\n");
        emit_asm ("\n");
    }
    emit_asm (";; --- Compiled Code Entry Vector ---\n");
    // The stack starts at the top of RAM. The console resets SP there, but the
    // BIOS hands a cartridge over with some of its own words still on it; the
    // cart never returns to the BIOS, and this way the first boot and a
    // reset() / run() (exec.s __builtin_cart_restart) start the same.
    emit_asm ("MOV  SP, 0x003FFFFF\n");
    emit_asm ("MOV  BP, SP\n");
    // Cartridge layout check. NaN-boxed values carry 22-bit ROM offsets, and
    // a closure is a function-tagged value with bit 21 (BOXED_CLOSURE_FLAG)
    // set -- so a plain function whose code sits 2M words or more into the
    // ROM would be called as a closure record, and a string literal past
    // 4M words cannot be addressed at all. The assembler is the only one
    // that knows the final addresses, so the check runs once at boot, on
    // the __v32lua_code_end / __v32lua_rom_end labels put after the code and
    // after the string pool (at the end of this function). A few
    // instructions at start-up instead of wrong behaviour at an unrelated
    // call in a huge cart.
    emit_asm ("MOV  R0, __v32lua_code_end\n");
    emit_asm ("ISUB R0, V32_CART_PAGE\n");
    emit_asm ("IGE  R0, 0x00200000 ; past bit 21: functions would read as closures\n");
    emit_asm ("JF   R0, __v32lua_layout_code_ok\n");
    emit_asm ("MOV  R1, __const_str_err_rom_code\n");
    emit_asm ("OR   R1, BOXED_ROMSTRING\n");
    emit_asm ("JMP  __panic_with_message\n");
    emit_asm ("__v32lua_layout_code_ok:\n");
    emit_asm ("MOV  R0, __v32lua_rom_end\n");
    emit_asm ("ISUB R0, V32_CART_PAGE\n");
    emit_asm ("IGT  R0, 0x00400000 ; the 22-bit payload reaches 4M words\n");
    emit_asm ("JF   R0, __v32lua_layout_ok\n");
    emit_asm ("MOV  R1, __const_str_err_rom_data\n");
    emit_asm ("OR   R1, BOXED_ROMSTRING\n");
    emit_asm ("JMP  __panic_with_message\n");
    emit_asm ("__v32lua_layout_ok:\n");
    emit_asm ("CALL __global_scope_initialization  ; Run top-level setups first\n");
    
    // --- API Initialization: Call the appropriate region setup routine ---
    // Only call one based on which API is enabled (mutually exclusive)
    // (PICO-8's __builtin_pico8_init now runs inside
    //  __global_scope_initialization -- see generate_global_setup().)
    if (runtime_req.needs_tic80) {
        emit_asm ("CALL __builtin_tic80_init  ; Initialize TIC-80 assets\n");
        if (g_tic80_commit) emit_asm ("CALL __tic80_dl_init   ; frame commit: empty display list\n");
    }

    // If init() exists, execute it immediately after global variable setup
    if (has_init)
    {
        if (runtime_req.needs_pico8)
            emit_asm ("CALL __function__init  ; Run user-defined _init function\n");
        else if (runtime_req.needs_tic80)
            emit_asm ("CALL __function_BOOT   ; Run user-defined BOOT function\n");
        else
            emit_asm ("CALL __function_init   ; Run user-defined init function\n");
    }

    // Route to main() if available; fall back to game_loop() otherwise
    if (has_main && !runtime_req.needs_pico8)
    {
        w_mainwait  = 1; // look for WAIT, issue warning if not found
        emit_asm ("CALL __function_main ; Execute main execution cycle\n");
    }
    else if (runtime_req.needs_pico8)
    {
        // PICO-8 frame: _update THEN _draw (the old order was reversed),
        // at 30 fps for _update (two Vircon32 frames per tick -- the old
        // loop ran every cart at double speed) or 60 fps for _update60.
        emit_asm ("MOV  R0, 0\n");
        emit_asm ("MOV  [PICO8_DRAW_COST], R0 ; RAM isn't clean after the BIOS\n");
        emit_asm ("__start:\n");
        v32io_emit_frame_start_hooks ();
        emit_asm ("CALL __builtin_pico8_pause_check ; Start pauses, as on the TIC-80 layer\n");
        // time()/t(): PICO-8 counts frames (_update calls), not wall time,
        // so time stands still while paused
        emit_asm ("MOV  R0, [PICO8_TICKS]\n");
        emit_asm ("IADD R0, 1\n");
        emit_asm ("MOV  [PICO8_TICKS], R0 ; one more PICO-8 frame for time()\n");
        emit_asm ("IN   R0, TIM_FrameCounter\n");
        emit_asm ("MOV  [PICO8_TICK_FRAME], R0 ; frame this tick started on\n");
        emit_asm ("MOV  R0, 0\n");
        emit_asm ("MOV  [PICO8_IDLE], R0 ; no idle cycles yet (stat(1))\n");
        if (has_update)
        {
            emit_asm ("CALL %s ; Execute %s()\n",
                      (pico8_frame_step == 1) ? "__function__update60" : "__function__update",
                      (pico8_frame_step == 1) ? "_update60" : "_update");
            // A pattern change is on time if it is issued anywhere within
            // the frame it falls on (the SPU mixes at the frame's end); an
            // _update() that ran into the next frame would otherwise make
            // it one frame late.
            emit_asm ("CALL __builtin_pico8_music_tick\n");
        }
        if (has_main)
        {
            // Don't let _draw() cross a frame boundary: the GPU draws
            // straight into the displayed image, so a frame that ends
            // mid-draw is shown half-drawn (background without sprites --
            // the flicker in celeste's 400m room). Draw now if the rest of
            // this frame can hold it (judged by the last draw's cost plus
            // 1/8), otherwise start it on a fresh frame. A tick whose
            // update + draw fit its frames still costs no extra frame.
            if (has_update)
            {
                emit_asm ("IN   R0, TIM_CycleCounter ; cycles used this frame\n");
                emit_asm ("MOV  R1, [PICO8_DRAW_COST]\n");
                emit_asm ("IADD R0, R1\n");
                emit_asm ("SHL  R1, -3\n");
                emit_asm ("IADD R0, R1 ; + 1/8 margin\n");
                emit_asm ("IGT  R0, 250000 ; would the draw run past the frame?\n");
                emit_asm ("JF   R0, __pico8_draw_now\n");
                v32io_emit_frame_end_hooks ();
                gc_emit_safepoint ();              // end of a frame: nothing half-allocated
                // the rest of this frame is spent waiting, not computing:
                // stat(1) must not count it
                emit_asm ("IN   R0, TIM_CycleCounter\n");
                emit_asm ("MOV  R1, 250000\n");
                emit_asm ("ISUB R1, R0 ; cycles left in this frame\n");
                emit_asm ("MOV  R0, R1\n");
                emit_asm ("ILT  R0, 0\n");
                emit_asm ("JF   R0, __pico8_idle_ok\n");
                emit_asm ("MOV  R1, 0\n");
                emit_asm ("__pico8_idle_ok:\n");
                emit_asm ("MOV  R0, [PICO8_IDLE]\n");
                emit_asm ("IADD R0, R1\n");
                emit_asm ("MOV  [PICO8_IDLE], R0\n");
                emit_asm ("WAIT ; start _draw() on a fresh frame\n");
                emit_asm ("CALL __builtin_pico8_music_tick\n");
                emit_asm ("__pico8_draw_now:\n");
            }
            emit_asm ("IN   R0, TIM_FrameCounter\n");
            emit_asm ("MOV  [PICO8_DRAW_FRAME], R0\n");
            emit_asm ("IN   R0, TIM_CycleCounter\n");
            emit_asm ("MOV  [PICO8_DRAW_CYCLE], R0\n");
            emit_asm ("CALL __function__draw   ; Execute _draw()\n");
            emit_asm ("CALL __builtin_pico8_present ; mask off-canvas drawing (PICO-8 clips to 128x128)\n");
            emit_asm ("CALL __builtin_pico8_music_tick\n");
            // cost = (frames elapsed) * 250000 + cycle now - cycle at start
            emit_asm ("IN   R0, TIM_FrameCounter\n");
            emit_asm ("MOV  R1, [PICO8_DRAW_FRAME]\n");
            emit_asm ("ISUB R0, R1\n");
            emit_asm ("IMUL R0, 250000\n");
            emit_asm ("IN   R1, TIM_CycleCounter\n");
            emit_asm ("IADD R0, R1\n");
            emit_asm ("MOV  R1, [PICO8_DRAW_CYCLE]\n");
            emit_asm ("ISUB R0, R1\n");
            emit_asm ("MOV  [PICO8_DRAW_COST], R0\n");
        }
        // Pace by the frame counter, not a fixed number of WAITs: a tick
        // that runs past one frame then costs no extra frame, so _update
        // keeps its 30 (or 60) calls per second as long as a tick fits in
        // its PICO8_FRAME_STEP frames.
        emit_asm ("__pico8_pace:\n");
        v32io_emit_frame_end_hooks ();         // every frame, 30 fps ticks too
        gc_emit_safepoint ();              // end of a frame: nothing half-allocated
        emit_asm ("WAIT\n");
        emit_asm ("CALL __builtin_pico8_music_tick ; start the next music pattern on time\n");
        emit_asm ("IN   R0, TIM_FrameCounter\n");
        emit_asm ("MOV  R1, [PICO8_TICK_FRAME]\n");
        emit_asm ("ISUB R0, R1\n");
        emit_asm ("ILT  R0, PICO8_FRAME_STEP\n");
        emit_asm ("JT   R0, __pico8_pace\n");
        emit_asm ("JMP __start\n");
    }
    else if (has_update)
    {
        if (runtime_req.needs_tic80)
        {
            emit_asm ("MOV R0, var_TIC80_PAUSE_FLAG\n");
            emit_asm ("MOV R1, 0\n");
            emit_asm ("MOV [R0], R1 ; initialize pause flag to 0\n");
            emit_asm ("MOV R0, var_TIC80_EXIT_FLAG\n");
            emit_asm ("MOV [R0], R1 ; initialize exit flag to 0 (R1 already 0)\n");
        }

        emit_asm ("__start:\n");
        if (runtime_req.needs_tic80)
        {
            // Check START button rising edge
            emit_asm ("IN R0, INP_GamepadButtonStart\n");
            emit_asm ("IEQ R0, 1\n");
            emit_asm ("JF R0, __check_flag ; No edge: check if we need TIC\n");

            // Rising edge detected: toggle pause
            emit_asm ("MOV R1, var_TIC80_PAUSE_FLAG\n");
            emit_asm ("MOV R1, [R1]\n");
            emit_asm ("IEQ R1, 0\n");
            emit_asm ("JT R1, __do_pause\n");
            emit_asm ("JMP __do_unpause\n");

            // Normal frame: call TIC if not paused
            emit_asm ("__check_flag:\n");
            emit_asm ("MOV R1, var_TIC80_PAUSE_FLAG\n");
            emit_asm ("MOV R1, [R1]\n");
            emit_asm ("IEQ R1, 0\n");
            emit_asm ("JF R1, __just_wait ; If paused, skip TIC\n");
            v32io_emit_frame_start_hooks ();
            if (g_tic80_commit) {
                emit_asm ("MOV R0, 1\n");
                emit_asm ("MOV [TIC80_DL_ON], R0 ; queue the drawing calls\n");
            }
            emit_asm ("CALL __function_TIC\n");
            if (g_tic80_commit) {
                emit_asm ("MOV R0, 0\n");
                emit_asm ("MOV [TIC80_DL_ON], R0\n");
                emit_asm ("CALL __tic80_dl_commit ; draw them in one burst\n");
            }
            emit_asm ("CALL __builtin_tic80_sound_tick ; sfx() durations\n");
            emit_asm ("__just_wait:");
            v32io_emit_frame_end_hooks ();     // paused frames too
            gc_emit_safepoint ();              // end of a frame: nothing half-allocated
            emit_asm ("WAIT\n");

            // exit() defers termination to the end of the current frame --
            // TIC() has already run and WAIT has already presented whatever
            // it drew, so it's safe to stop here instead of looping back
            // into another frame.
            emit_asm ("MOV R1, var_TIC80_EXIT_FLAG\n");
            emit_asm ("MOV R1, [R1]\n");
            emit_asm ("IEQ R1, 0\n");
            emit_asm ("JF R1, __exit_requested ; exit() was called this frame\n");
            emit_asm ("JMP __start\n");
            emit_asm ("__exit_requested:\n");
            emit_asm ("HLT ; exit() requested -- Vircon32 has no console to return to, so halt cleanly\n");
            emit_asm ("JMP __exit_requested\n");

            // PAUSE: dim, render one frame, print, set flag
            emit_asm ("__do_pause:\n");
            emit_asm ("OUT SPU_Command, SPUCommand_PauseAllChannels ; music and sfx hold while paused\n");
            emit_asm ("MOV R1, var_TIC80_COLOR_MULTIPLY\n");
            emit_asm ("IN R2, GPU_MultiplyColor\n");
            emit_asm ("MOV [R1], R2 ; Save current multiply\n");
            emit_asm ("MOV R2, 0xFF404040 ; 50%% gray\n");
            emit_asm ("OUT GPU_MultiplyColor, R2\n");
            if (g_tic80_commit) {
                emit_asm ("MOV R0, 1\n");
                emit_asm ("MOV [TIC80_DL_ON], R0\n");
            }
            emit_asm ("CALL __function_TIC ; Render ONE dimmed frame\n");
            if (g_tic80_commit) {
                emit_asm ("MOV R0, 0\n");
                emit_asm ("MOV [TIC80_DL_ON], R0\n");
                emit_asm ("CALL __tic80_dl_flush ; while the dimming is still set\n");
            }
            emit_asm ("MOV R1, 0xFFFFFFFF ; Restore for text\n");
            emit_asm ("OUT GPU_MultiplyColor, R1\n");
            emit_asm ("MOV R1, 275\n");
            emit_asm ("PUSH R1\n");
            emit_asm ("MOV R1, 170\n");
            emit_asm ("PUSH R1\n");
            emit_asm ("MOV R1, __const_str_pause\n");
            emit_asm ("OR R1, BOXED_ROMSTRING\n");
            emit_asm ("PUSH R1\n");
            emit_asm ("CALL __builtin_print\n");
            emit_asm ("IADD SP, 3\n");
            emit_asm ("MOV R1, var_TIC80_PAUSE_FLAG\n");
            emit_asm ("MOV R2, 1\n");
            emit_asm ("MOV [R1], R2 ; Set flag = 1\n");
            emit_asm ("WAIT\n");
            emit_asm ("JMP __start\n");

            // UNPAUSE: restore color, clear flag
            emit_asm ("__do_unpause:\n");
            emit_asm ("OUT SPU_Command, SPUCommand_ResumeAllChannels\n");
            emit_asm ("MOV R1, var_TIC80_COLOR_MULTIPLY\n");
            emit_asm ("MOV R2, [R1]\n");
            emit_asm ("OUT GPU_MultiplyColor, R2 ; Restore\n");
            emit_asm ("MOV R1, var_TIC80_PAUSE_FLAG\n");
            emit_asm ("MOV R2, 0\n");
            emit_asm ("MOV [R1], R2 ; Clear flag = 0\n");
        }
        else
        {
            v32io_emit_frame_start_hooks ();
            emit_asm ("CALL __function_game_loop ; Execute game loop tick\n");
            synth_emit_frame_hook ();      // V32SYNTH voices (--#tone)
        }
        gc_emit_safepoint ();              // end of a TIC()/game_loop() frame
        emit_asm ("WAIT\n");
        emit_asm ("JMP __start\n");
    }

    emit_asm ("HLT ; Safe-guard halt\n");

    // =========================================================================
    // 4. FUNCTION DEFINITIONS & GLOBAL INITIALIZERS
    // =========================================================================
    emit_asm ("\n;; --- Function Definitions ---\n");
    current = head;
    while (current != NULL)
    {
        if (current -> type == NODE_FUNCTION_DEF) {
            generate_asm (current, 0);
        }
        current = current->next;
    }

    src_marker_end ();
    generate_global_setup (head);
    src_marker_end ();

    // Restore output back to the final compilation output file. With runtime
    // trimming (rtrim.c) the rest goes to a buffer first: the runtime region
    // is cut down to what the code above and the data below reach, then the
    // whole is copied to the output.
    FILE *trim_stream = g_runtime_trim ? tmpfile () : NULL;
    set_output_stream (trim_stream != NULL ? trim_stream : final_out_stream);

    fprintf (out(), ";; --- Global Variable RAM Map ---\n");
    final_line_offset           = final_line_offset + 2;
    
    final_line_offset += emit_variable_map();
    fprintf (out(), "\n");
    final_line_offset           = final_line_offset + 1;

    // Flush buffered compiler assembly to our output target
    rewind (temp_asm_stream);
    while ((check = fgets (buffer, sizeof (buffer), temp_asm_stream)) != NULL) {
        fputs (buffer, out());
    }
    fclose (temp_asm_stream);

    src_marker_end ();
    long rt_start = ftell (out());
    emit_runtime_library ();
    long rt_end   = ftell (out());
    emit_globals_to_nil ();
    // Everything callable is above this label (user functions, runtime
    // routines and the runtime's own function values): the boot-time
    // layout check in the entry vector reads it.
    fprintf (out(), "\n__v32lua_code_end:\n");
    emit_string_data_section ();
    fprintf (out(), "\n__v32lua_rom_end:\n");

    if (trim_stream != NULL)
    {
        long   len = ftell (trim_stream);
        char  *buf = (len > 0) ? malloc ((size_t) len) : NULL;
        rewind (trim_stream);
        if (buf != NULL && fread (buf, 1, (size_t) len, trim_stream) == (size_t) len) {
            RuntimeTrimStats st = runtime_trim_write (buf, (size_t) len, (size_t) rt_start,
                                                      (size_t) rt_end, final_out_stream);
            if (g_runtime_trim_stats) {
                if (st.applied)
                    fprintf (stderr, "v32lua: runtime kept %d of %d routines/labels, %ld of %ld lines\n",
                             st.units_kept, st.units_total, st.lines_kept, st.lines_total);
                else
                    fprintf (stderr, "v32lua: runtime kept whole (%s)\n", st.reason ? st.reason : "?");
            }
        } else if (len > 0) {
            compiler_error (ERR_INTERNAL, -1, "could not read back the assembly buffer");
        }
        free (buf);
        fclose (trim_stream);
        set_output_stream (final_out_stream);
    }

    // --- GENERATE DEBUG FILE ---
    // FILE.asm.debug, one "asmfile,asmline,srcfile,srcline[,function]" entry
    // per change of source line, the format v32cc -g writes (v32as -g --map
    // turns it into the address -> source file v32sim reads). It is made from
    // the ';@src' markers in the finished assembly, so the line numbers are
    // those of the file as written, not an estimate.
    if (g_debug_mode && g_asm_filename != NULL)
    {
        fflush (out());
        write_source_map (g_asm_filename);
    }
    if (temp_debug_stream != NULL) { fclose (temp_debug_stream); temp_debug_stream = NULL; }
}
