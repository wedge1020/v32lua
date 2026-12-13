#ifndef __CONTEXT_H
#define __CONTEXT_H

// ============================================================================
// --- Scoped Symbol Table (Replaces flat GlobalVarNode list) ---
// ============================================================================

typedef enum { SYM_GLOBAL, SYM_LOCAL, SYM_UPVALUE } SymbolType;

struct ScopeNode;

typedef struct SymbolNode
{
    char       *name;
    SymbolType  type;
    int         location;
    int         is_function;
    int         arity;
    int         is_c_native;
    int         is_variadic;
    int         is_cart_resource;
    int         return_count;
    bool        returns_mv;   // some `return` ends in `...`, unpack() or a
                              // call of unknown count: RET_COUNT says how
                              // many values came back (node/multivalue.c)
    bool        is_boxed;     // slot holds a box pointer, not the value
    bool        is_float;     // --int: a local declared with a float value holds float bits (intmode.c)
    bool        dbg_global;   // -g: some code reads or writes this name as a global (or it is a chunk-level `local`); the
                              // prepass also registers the targets of plain assignments to names a function declares local,
                              // and those are not globals worth a ";@var"
    ASTNode    *def_node;     // for is_function symbols
    ASTNode    *inline_value; // a parameter of an inlined call: the argument's node, generated in place of
                              // the name, in scope `inline_scope` (the caller's) (node/function.c)
    struct ScopeNode *inline_scope;
    char       *fn_alias;     // local/upvalue bound to a `local function`
                              // (or `local f = function ...`): the mangled
                              // name of that function's own symbol, which
                              // carries its arity / return_count metadata
    struct SymbolNode* next;
} SymbolNode;

// A simple, dedup-on-insert linked set of names. Used both as the scratch
// "currently bound" set during free-variable analysis and as the resolved
// upvalues/boxed_locals list attached to a NODE_FUNCTION_DEF.
//
typedef struct namelist
{
    char            *name;
    struct namelist *next;
} NameList;

// ============================================================================
// --- Function Context Stack ---
// ============================================================================
typedef struct FunctionContextNode
{
    const char                 *name;
    int                         label_counter;
    ASTNode                    *def_node;
    int                         vararg_count_offset; // [BP+N] where the caller-supplied
                                                       // total runtime arg count lives, or
                                                       // -1 if this function isn't variadic
    int                         vararg_first_offset;  // [BP+N] of the FIRST actual vararg
                                                       // value (meaningful only when
                                                       // vararg_count_offset != -1)
    int                         fixed_param_count;     // this function's own declared,
                                                       // non-"..." parameter count
    struct FunctionContextNode *next;
} FunctionContextNode;

typedef struct ScopeNode
{
    SymbolNode       *symbols;              // Variables declared in scope
    SymbolNode       *last;                 // last symbol in list
    int               local_offset_counter; // Tracks [BP - 1], [BP - 2]
    struct ScopeNode *parent;               // Pointer to the enclosing scope
    bool              is_function_boundary; // NEW: true only for the scope a
                                            // function's OWN body starts in
                                            // (see push_function_scope()).
                                            // resolve_symbol() checks this
                                            // scope's own symbols, then
                                            // refuses to keep walking into
                                            // whatever scope happened to be
                                            // active when this function was
                                            // defined -- that's a different,
                                            // possibly-long-gone frame at
                                            // runtime. pop_scope() ignores
                                            // this flag entirely; it always
                                            // restores via `parent`, which
                                            // still points to the REAL
                                            // caller scope.
} ScopeNode;

// ============================================================================
// --- Runtime Module Configuration ---
// ============================================================================
typedef struct {
    // Core features
    bool needs_memory_alloc;  // Always true for heap
    bool needs_exec;
    bool needs_print;
    bool needs_math;
    bool needs_iters;
    bool needs_strings;
    bool needs_tables;

    // API modes (mutually exclusive)
    bool needs_vircon32;
    bool needs_pico8;
    bool needs_tic80;

} RuntimeRequirements;

extern RuntimeRequirements runtime_req;

// ============================================================================
// --- String Literal Tracking ---
// ============================================================================

typedef struct StringLiteralNode {
    int id;
    char* value;
    struct StringLiteralNode* next;
} StringLiteralNode;

#define DEFAULT_FFI_RAM_RESERVE  65536 // 64 kW default (256 KB)
#define FFI_SAFETY_PADDING         256 // 256 word alignment/padding buffer

typedef struct {
    int ffi_ram_reserve_words; // Explicit reserve set by user or default
    int ffi_max_mem_detected;  // Discovered via ;;FFI_MAX_MEM
} CompilerConfig;

extern CompilerConfig o_config;

extern StringLiteralNode *strings_head;
extern int string_counter;

extern ScopeNode *current_scope;
extern ScopeNode *global_scope;
extern int        next_ram_address;
extern FunctionContextNode *context_stack_head;
extern bool g_debug_in_chunk;   // -g: inside the main chunk (see context.c)
extern int global_label_counter; 
  
int         get_next_label               (void);
void        init_global_scope            (void);
SymbolNode *resolve_symbol               (const char *);
int         add_string_literal           (const char *);
void        register_all_globals_prepass (ASTNode    *);
void        settle_return_counts (void);
SymbolNode *register_global              (const char *);
SymbolNode *register_local               (const char *);
SymbolNode *register_parameter           (const char *, int);
void        mark_global_as_function      (ASTNode    *);
void        mark_global_as_c_function    (const char *, int);
const char *get_current_function_name    (void);
void        get_variable_access_string   (const char *, char       *);
void        get_extra_return_slot_access (int,          char *);
void        push_function_context        (const char *, ASTNode    *);
void        pop_function_context         (void);
void        pop_scope                    (void);
void        push_scope                   (void);
void        push_function_scope          (void);
LoopType    current_loop_type            (void);
void        push_loop                    (int,          LoopType);
void        pop_loop                     (void);
int         current_loop                 (void);
void        analyze_closures             (ASTNode    *);
SymbolNode *register_upvalue             (const char *, int);
void        emit_load_variable           (const char *, int);
void        emit_store_variable          (const char *, int);
void        emit_initialize_local        (SymbolNode *, int);
void        emit_load_function_value     (ASTNode    *, const char *, int);
bool        name_list_contains           (NameList   *, const char *);
bool        name_list_add                (NameList  **, const char *);
int         name_list_length             (NameList   *);
SymbolNode *register_upvalue             (const char *, int);
int         count_max_return_values      (ASTNode *);
int         static_return_bound          (ASTNode *);   // most values any return of a body produces, -1 if not known

// A call target's function metadata (arity, return_count, is_variadic):
// the symbol itself for a named function, or -- for a local bound to a
// `local function NAME` / `local NAME = function` -- the mangled function
// symbol it aliases. Otherwise the plain symbol (possibly NULL).
SymbolNode *resolve_function_symbol (const char *name);

#endif
