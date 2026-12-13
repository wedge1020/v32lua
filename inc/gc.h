#ifndef _GC_H
#define _GC_H
// Heap management mode (src/gc.c): --gc none | arena | marksweep, --gc-check,
// --gc-stress

#define GC_NONE                0
#define GC_ARENA               1
#define GC_MARKSWEEP           2     // a mark-and-sweep collector (runtime/marksweep.s)

#define ARENA_MAX_DEPTH        16    // open arena.mark()s at once
#define FREE_BIN_COUNT         22    // __malloc free lists: 2^0 .. 2^21 words
#define GC_HEAP_START_MIN      256   // marksweep: the heap starts at or above this word,
                                     // so a character (0..255) never looks like a block
#define GC_MIN_THRESHOLD       65536 // marksweep: words allocated before the first
                                     // collection at a frame end (and the least between two)
#define GC_PAUSE               100   // marksweep: the next frame-end collection comes after
                                     // this % of what the last one left live is allocated

extern int  g_gc_mode;
extern bool g_gc_check;
extern bool g_cli_gc_set;
extern bool g_cli_gc_check_set;
extern bool g_gc_stress;

int         gc_parse_mode       (const char *name);
const char *gc_mode_name        (int mode);
bool        gc_asm_flag         (const char *name, size_t len);
void        gc_settle_options   (void);
int         gc_emit_defines     (FILE *f);
void        gc_emit_init        (void);
void        gc_emit_safepoint   (void);
void        gc_emit_store_check (int container_reg, int value_reg);

#endif
