#ifndef _INTMODE_H
#define _INTMODE_H
// Integer mode (src/intmode.c): --int / --#int. Off by default: then nothing
// below changes a single line of the generated assembly.
//
// In integer mode a Lua number is a plain 32-bit two's-complement integer.
// The boxed values (strings, tables, functions, nil, booleans) move out of
// the float NaN space into the 2^24 largest positive integers:
//
//     0x7F000000 | ROM address   function
//     0x7F400000 | ROM address   string literal (ROM)
//     0x7F800000 | RAM address   table
//     0x7FC00000 | RAM address   string (RAM); payload 0/1/2/3 = nil/false/true/tombstone
//
// The tag byte has to be 0x7F (or 0xFF): a ROM address carries the cartridge
// page bit 0x20000000, and the code boxes it with a plain OR, so that bit must
// already be set in the tag. 0x7F keeps the numbers one contiguous range:
// "is this boxed?" is still one AND and one IEQ (AND 0xFF000000, IEQ
// 0x7F000000), and every number from INT_MODE_MIN to INT_MODE_MAX is a value.
//
// Floats still exist, typed at compile time like C: a literal with a point or
// an exponent (1.5, 2.0, 1e3) is a float, float(x) converts, int(x)
// truncates, asfloat(i) / asint(f) reinterpret the bits; an operator with a
// float operand works in float and gives a float; the float functions of the
// math library take and give floats. A local declared with a float value is a
// float local. Everywhere else (a global, a table field, an argument, a
// return value, a parameter) a value is an integer: a float stored there is
// truncated, as C converts a float to an int.

#define INT_MODE_MIN   (-2147483647 - 1)    // 0x80000000: math.mininteger
#define INT_MODE_MAX   2130706431           // 0x7EFFFFFF: math.maxinteger

extern bool g_int_mode;            // --int / --#int
extern bool g_cli_numbers_set;     // --int or --float given: --#int is ignored
extern bool g_lex_number_is_float; // lexer -> parser: the TOKEN_NUMBER just read had a point / exponent
extern bool g_intmode_floatemu;    // float code of the float-mode generator being reused inside --int

bool  intmode_asm_flag        (const char *name, size_t len);
void  intmode_settle_options  (void);
int   intmode_emit_defines    (FILE *f);
void  intmode_rewrite_line    (char *buf, size_t size);
// A runtime line ending in " ;#i" (+ optional replacement): float mode drops the
// marker; integer mode replaces the instruction with the text after it, or drops
// the line when there is none. Returns false when the line is to be dropped.
bool  intmode_line            (char *line, size_t size);

// Static number kinds (int mode only; in float mode every number is a float)
bool  expr_is_float           (ASTNode *e);
bool  intmode_is_wrapper      (ASTNode *e);            // a __intmode_float(x) node
void  intmode_gen_float       (ASTNode *e, int reg);   // the value as float bits
void  intmode_number          (ASTNode *node, int dest_reg);
void  intmode_binary          (ASTNode *node, int dest_reg);
void  intmode_unm             (ASTNode *node, int dest_reg);
void  intmode_bitop           (ASTNode *node, int dest_reg);
bool  intmode_compare_is_float (ASTNode *node);            // a comparison done in float
ASTNode *intmode_wrap         (ASTNode *e);               // __intmode_float(e)
void  intmode_unwrap          (ASTNode *w);               // frees a wrapper, e untouched
bool  intmode_rgba_int_component (ASTNode *arg, int reg);   // rgba() component under --int: the integer, no CIF
bool  intmode_emu_begin       (void);                     // float-mode generator on
void  intmode_emu_end         (bool saved);
int   intmode_call_intrinsic  (ASTNode *node, const char *name, int dest_reg);
bool  intmode_math_constant   (const char *key, int dest_reg);
bool  intmode_store_is_float  (ASTNode *target, ASTNode *value, bool is_local);
bool  intmode_identifier      (ASTNode *node, int dest_reg);
bool  intmode_tostring_arg    (ASTNode *arg, int reg);  // a float argument as a string
char *intmode_format_rewrite  (const char *fmt, ASTNode *args, int *prec, int max_args);
void  intmode_float_text      (ASTNode *arg, int prec, int reg);

#endif
