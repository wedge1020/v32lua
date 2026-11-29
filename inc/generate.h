#ifndef __GENERATE_H
#define __GENERATE_H

extern char  last_emitted_inst[32];
extern char  last_emitted_dest[128];
extern char  last_emitted_src[128];

// Debug flags set by your main argument parser (e.g., main.c)
extern bool        g_debug_mode;    // Set to 1 if -g is passed
extern bool        g_bios_mode;     // Set to 1 if -b is passed (build a BIOS, not a cartridge)
extern const char *g_asm_filename; // Pointer to output filename (e.g., "main.asm")
extern const char *g_lua_filename; // Pointer to input filename (e.g., "main.lua")

// State tracking variables used during AST code generation
extern int   g_temp_asm_line;  // Tracks current relative line inside the temp buffer
extern int   g_current_lua_line;  // Tracks active source line being evaluated
extern char  g_current_label[256]; // Captures a label for the current line
extern FILE *temp_debug_stream; // Temporary buffer for tracking debug lines
extern FILE *active_out_stream;

// Compiler hints for v32opt (comments only; see doc/HINTS.md) and the source
// markers of -g. Both are ';@' comment lines, so the assembled cartridge is
// the same with or without them.
void skip_fn_add     (const char *list);
bool skip_fn_matches (const char *name);
void hook_fn_add     (const char *list);
const char *hook_fn_for (const char *name);
extern bool g_emit_hints;                       // --no-hints turns them off
void   emit_hint          (const char *fmt, ...);   // one ';@' line, as given
bool   hints_fn_begin     (void);               // start tracking frame addresses; returns the outer state
void   hints_fn_end       (bool outer, const char *label, int returns);  // writes ';@fn' (returns: -1 = unknown) and restores
void   emit_debug_line    (const char *fmt, ...);   // ';@var' / ';@scope' (-g only)
void   src_marker_reset   (void);               // forget the last marker (function start / end)
void   src_marker_end     (void);               // ';@src -': what follows has no Lua source
int    hint_bp_offset     (const char *access); // "[BP - 9]" -> -9 (0 if not a BP slot)


////////////////////////////////////////////////////////////////////////////////////////
//
// node type function prototypes
//
void  node_add                 (ASTNode *, int);
void  node_and                 (ASTNode *, int);
void  node_asm                 (ASTNode *);
void  node_rawasm              (ASTNode *);
void  node_boolean             (ASTNode *, int);
void  node_break               (void);
void  node_cart_hint           (ASTNode *, int);
void  node_comment_block       (ASTNode *);
void  node_comment_line        (ASTNode *);
void  node_concat              (ASTNode *, int);
void  node_div                 (ASTNode *, int);
void  node_do_block            (ASTNode *);
void  node_floordiv            (ASTNode *, int);
void  node_for_numeric         (ASTNode *);
void  node_for_generic         (ASTNode *);
void  node_function_call       (ASTNode *, int);
extern ASTNode *g_last_exec_call;
extern bool     g_uses_metatables;   // the source calls setmetatable() (main.c)
extern bool     g_no_direct_calls;
extern bool     g_tic80_commit;       // tic80_commit.c: --tic80-commit (deferred drawing, replayed per frame)
const char *tic80_callee (const char *builtin);   // the routine to CALL for a drawing builtin
void  emit_tic80_commit_runtime (void);
int   tic80_dl_capacity (void);
extern bool     g_no_inline;         // --no-inline: calls are never expanded in place   // --no-direct-calls: calls to named functions go through __builtin_exec
void  node_function_def        (ASTNode *);
void  node_function_pointer    (ASTNode *, int);
void  node_identifier          (ASTNode *, int);
void  diagnose_missing_library (ASTNode *, ASTNode *, int);   // os / io / coroutine (types.c)
void  diagnose_string_method   (ASTNode *, ASTNode *, int);   // ("%d"):format() (types.c)
void  node_if                  (ASTNode *);
void  node_mod                 (ASTNode *, int);
void  node_mul                 (ASTNode *, int);
void  node_multiple_assignment (ASTNode *);
void  node_nil                 (int);
void  node_number              (ASTNode *, int);
void  node_or                  (ASTNode *, int);
void  node_pow                 (ASTNode *, int);
void  emit_safe_pow            (int, int, bool);
void  node_bitop               (ASTNode *, int);   // node/bitops.c
void  node_bnot                (ASTNode *, int);
double bitop_eval              (NodeType, double, double);
void  node_relational          (ASTNode *, int);
void  generate_cond_jump       (ASTNode *, bool when_true, const char *label);
void  generate_bool_value      (ASTNode *, int);
void  emit_truth_jump          (int reg, bool when_true, const char *label);
void  emit_getk_lookup         (int table_reg, int key_reg, ASTNode *key, int dest_reg);
void  emit_index_lookup        (int table_reg, int key_reg, ASTNode *key, int dest_reg);
bool  expr_is_simple_load      (ASTNode *);
void  emit_globals_to_nil      (void);
void  node_repeat              (ASTNode *);
void  node_return              (ASTNode *);
void  node_string              (ASTNode *, int);
void  node_sub                 (ASTNode *, int);
void  node_table_constructor   (ASTNode *, int);

// node/math.c: a numeric-string operand becomes its number
void  emit_arith_coerce        (int, ASTNode *);
void  emit_for_number          (int, ASTNode *, const char *);
void  numlocals_enter          (ASTNode *);
void  numlocals_leave          (void);
void  numlocals_enter_blank    (void);

// node/multivalue.c
bool  mv_is_tail               (ASTNode *);
bool  mv_is_unpack             (ASTNode *);
bool  mv_is_strbyte             (ASTNode *);
bool  body_returns_mv          (ASTNode *);
void  emit_mv_to_buf           (ASTNode *);
void  emit_mv_return           (ASTNode *);
void  emit_mv_table_tail       (ASTNode *, int, int);
void  emit_mv_push_values      (int);
void  node_table_get           (ASTNode *, int);
void  table_cse_arm            (ASTNode *, ASTNode *, int);   // node/table.c: `X and X[k]`
void  table_cse_disarm         (void);
void  node_table_set           (ASTNode *);
void  node_unary               (ASTNode *, int);
void  node_while               (ASTNode *);

FILE *out (void);
void  set_output_stream(FILE* stream);
void  close_output_stream(void);
void  trim_spaces (char *);
int   resolve_static_path (ASTNode *, char *);
extern bool g_emitting_hoisted_functions;
int   check_needs_stack (ASTNode *);
void  generate_block (ASTNode *);
void  generate_asm (ASTNode *, int);
void  generate_global_setup (ASTNode *);
void  generate_functions (ASTNode *);
void  generate_program (ASTNode *);
int   count_function_locals (ASTNode *);
int   get_expected_arity (ASTNode *);

#endif
