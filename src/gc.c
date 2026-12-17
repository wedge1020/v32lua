// ============================================================================
//  gc.c -- heap management mode: --gc none | arena | marksweep, --gc-check
//
//  v32lua's heap is a bump allocator (__malloc in runtime/memory.s): it never
//  frees. That stays the default (--gc none): nothing below is emitted and
//  the generated code is what it always was.
//
//  --gc arena adds explicit arenas: arena.mark() remembers the heap top,
//  arena.release(m) puts it back, freeing in one step everything allocated
//  since (runtime/arena.s). Safe as long as nothing made inside the arena is
//  still referenced from outside it after the release. Two things keep the
//  common cases safe automatically:
//    - a table made BEFORE the arena that grows inside it (t[#t+1] = x on a
//      long-lived list) gets its new array/hash block "pinned": the release
//      keeps the heap up to that block (__malloc_owned, memory.s);
//    - the runtime's own long-lived buffers (PICO-8/TIC-80 RAM, the ftoa
//      scratch strings, promoted tilemaps) are always pinned.
//  What is NOT automatic is a value made in the arena and stored somewhere
//  older (a global, a table made before the mark, an upvalue): after the
//  release that reference dangles. --gc-check (debug builds) turns every
//  such store into a red panic screen naming the problem, at the store.
//
//  --gc marksweep is a collector (runtime/marksweep.s, with the allocator
//  in memory.s): nothing is freed by hand, unreachable tables, strings,
//  closures and upvalue cells are found and reused. Every block gets a
//  two-word header (a check word and size + flags) so the heap can be
//  walked and a word can be told to be a block address or not; marking
//  starts from the fixed RAM words (globals, runtime pointers) and from
//  the whole stack (with the registers pushed on it), and reads every
//  word of a reachable block, so the runtime needs no type information.
//  It runs at a frame end once enough has been allocated since the last
//  run (gc_emit_safepoint), when __malloc runs out of memory, and when
//  the program calls collectgarbage(). --gc-stress (testing) collects
//  before every allocation.
//
//  Runtime .s files hold mode-specific code between ';#if NAME' and
//  ';#endif' lines, which emit_embedded_asm() keeps or drops
//  (gc_asm_flag() below says which names are on). Assembly sees only the
//  lines for the selected mode, so --gc none costs nothing.
// ============================================================================
#include "v32lua.h"

int  g_gc_mode         = V32LUA_DEFAULT_GC;         // GC_NONE / GC_ARENA / GC_MARKSWEEP
bool g_gc_check        = V32LUA_DEFAULT_GC_CHECK;   // --gc-check
bool g_cli_gc_set      = false;                     // --gc given: --#gc is ignored
bool g_cli_gc_check_set = false;                    // --gc-check given
bool g_gc_stress       = false;                     // --gc-stress (marksweep: collect at every __malloc)

// "none" / "arena" / "marksweep" -> mode; -1 = unknown.
int gc_parse_mode (const char *name)
{
    if (name == NULL)                       return -1;
    if (strcmp (name, "none")  == 0)        return GC_NONE;
    if (strcmp (name, "arena") == 0)        return GC_ARENA;
    if (strcmp (name, "marksweep") == 0)    return GC_MARKSWEEP;
    return -1;
}

const char *gc_mode_name (int mode)
{
    switch (mode) {
        case GC_ARENA:     return "arena";
        case GC_MARKSWEEP: return "marksweep";
        default:       return "none";
    }
}

// Is the ';#if NAME' block of the runtime kept? (emit_embedded_asm)
bool gc_asm_flag (const char *name, size_t len)
{
    if (len == 8 && strncmp (name, "GC_ARENA", 8) == 0)  return g_gc_mode == GC_ARENA;
    if (len == 7 && strncmp (name, "GC_NONE", 7) == 0)   return g_gc_mode == GC_NONE;
    if (len == 8 && strncmp (name, "GC_CHECK", 8) == 0)  return g_gc_mode == GC_ARENA && g_gc_check;
    if (len == 12 && strncmp (name, "GC_MARKSWEEP", 12) == 0) return g_gc_mode == GC_MARKSWEEP;
    if (len == 9 && strncmp (name, "GC_STRESS", 9) == 0) return g_gc_mode == GC_MARKSWEEP && g_gc_stress;
    if (len == 7 && strncmp (name, "INTMODE", 7) == 0)   return g_int_mode;          // --int (intmode.c)
    if (len == 5 && strncmp (name, "SYNTH", 5) == 0)     return synth_wanted ();     // --#tone (synth.c)
    return false;
}

// After option and hint processing: settle the combination. --gc-check
// without an arena has nothing to check (warn once, drop it); --gc-stress
// without the collector has nothing to stress.
void gc_settle_options (void)
{
    if (g_gc_stress && g_gc_mode != GC_MARKSWEEP) {
        compiler_warning (ERR_SEMANTIC, -1,
            "--gc-stress only stresses the collector; ignored without --gc marksweep");
        g_gc_stress = false;
    }
    if (g_gc_check && g_gc_mode != GC_ARENA) {
        compiler_warning (ERR_SEMANTIC, -1,
            "--gc-check / --#gc-check only checks arenas; ignored without --gc arena");
        g_gc_check = false;
    }
}

// Arena RAM (fixed words, from emit_variable_map(), before HEAP_START):
//   ARENA_FLOOR    innermost open mark (raw heap address), 0 = no arena open
//   ARENA_PIN_TOP  heap top that a release must keep (pinned blocks below)
//   ARENA_DEPTH    number of open marks
//   ARENA_STACK    the open marks, oldest first (ARENA_MAX_DEPTH words)
// Returns the number of lines printed (for the source map's line offset).
//
// In every mode, the free lists of __malloc / __mfree (memory.s): the
// blocks a table has outgrown and the unused tails of number texts go back
// to be reused. FREE_MASK bit k is set while FREE_BINS[k] (blocks of 2^k to
// 2^(k+1)-1 words) is not empty. 1 + FREE_BIN_COUNT words. v32sim's --heap
// report decodes these words (and the ARENA_* ones) by name: keep the names
// and layout, or tell v32sim.
int gc_emit_defines (FILE *f)
{
    fprintf (f, "%%define  FREE_MASK                0x%.8X\n", next_ram_address);
    fprintf (f, "%%define  FREE_BINS                0x%.8X\n", next_ram_address + 1);
    next_ram_address += 1 + FREE_BIN_COUNT;
    if (g_gc_mode == GC_MARKSWEEP) {
        // Collector state (runtime/marksweep.s), then the block-header
        // constants: a block is [check, size|flags] + its words, and the
        // payload address P is what __malloc returns. check = P XOR GC_MAGIC;
        // the second word holds the size (22 bits), the GC_SIG pattern
        // (bits 22-29), GC_FREE (bit 30) and GC_MARK (bit 31).
        static const char *words[] = { "GC_DEBT", "GC_THRESHOLD", "GC_LIVE", "GC_COUNT",
                                       "GC_STOPPED", "GC_RETRY", "GC_OVERFLOW" };
        int n = (int) (sizeof words / sizeof words[0]);
        for (int i = 0; i < n; i++)
            fprintf (f, "%%define  %-24s 0x%.8X\n", words[i], next_ram_address + i);
        next_ram_address += n;
        fprintf (f, "%%define  GC_MAGIC                 0x5A5A5A5A\n");
        fprintf (f, "%%define  GC_SIG                   0x0A000000\n");
        fprintf (f, "%%define  GC_SIGMASK               0x7FC00000 ; GC_SIG's bits and GC_FREE\n");
        fprintf (f, "%%define  GC_FREE                  0x40000000\n");
        fprintf (f, "%%define  GC_MARK                  0x80000000\n");
        fprintf (f, "%%define  GC_SIZE                  0x003FFFFF\n");
        fprintf (f, "%%define  GC_BIN_COUNT             %d\n", FREE_BIN_COUNT);
        fprintf (f, "%%define  GC_MIN_THRESHOLD         %d\n", GC_MIN_THRESHOLD);
        fprintf (f, "%%define  GC_PAUSE                 %d\n", GC_PAUSE);
        return 2 + n + 9;
    }
    if (g_gc_mode != GC_ARENA) return 2;
    fprintf (f, "%%define  ARENA_FLOOR              0x%.8X\n", next_ram_address);
    fprintf (f, "%%define  ARENA_PIN_TOP            0x%.8X\n", next_ram_address + 1);
    fprintf (f, "%%define  ARENA_DEPTH              0x%.8X\n", next_ram_address + 2);
    fprintf (f, "%%define  ARENA_STACK              0x%.8X\n", next_ram_address + 3);
    fprintf (f, "%%define  ARENA_MAX_DEPTH          %d\n", ARENA_MAX_DEPTH);
    next_ram_address += 3 + ARENA_MAX_DEPTH;
    return 7;
}

// The arena words start at 0 (no arena open, nothing pinned): from
// generate_global_setup(), after HEAP_POINTER is set and the ftoa scratch
// pointers are zeroed. The two 48-word ftoa scratch buffers (string.s) are
// allocated here, before any arena can be open, instead of on first use:
// almost every program turns a number into text sooner or later, usually
// inside its frame -- that is, inside an arena -- and a first allocation
// there is a pinned block (memory.s __malloc_owned), which keeps that whole
// arena's garbage below it allocated. 96 words at boot instead.
void gc_emit_init (void)
{
    // Free lists empty (only FREE_MASK is read before a bin is used)
    emit_asm ("MOV R0, 0\n");
    emit_asm ("MOV [FREE_MASK], R0 ; no freed blocks yet (memory.s __mfree)\n");
    if (g_gc_mode == GC_MARKSWEEP) {
        emit_asm ("MOV [GC_DEBT], R0       ; --gc marksweep: nothing allocated yet\n");
        emit_asm ("MOV [GC_LIVE], R0\n");
        emit_asm ("MOV [GC_COUNT], R0\n");
        emit_asm ("MOV [GC_STOPPED], R0\n");
        emit_asm ("MOV [GC_RETRY], R0\n");
        emit_asm ("MOV [GC_OVERFLOW], R0\n");
        emit_asm ("MOV R0, GC_MIN_THRESHOLD\n");
        emit_asm ("MOV [GC_THRESHOLD], R0  ; first frame-end collection\n");
        return;
    }
    if (g_gc_mode != GC_ARENA) return;
    emit_asm ("MOV R0, 0\n");
    emit_asm ("MOV [ARENA_FLOOR], R0   ; --gc arena: no arena open\n");
    emit_asm ("MOV [ARENA_PIN_TOP], R0 ; nothing pinned\n");
    emit_asm ("MOV [ARENA_DEPTH], R0\n");
    emit_asm ("MOV R0, 48\n");
    emit_asm ("PUSH R0\n");
    emit_asm ("CALL __malloc\n");
    emit_asm ("MOV [FTOA_SCRATCH_PTR_A], R0 ; arena mode: allocated before any arena\n");
    emit_asm ("CALL __malloc\n");
    emit_asm ("MOV [FTOA_SCRATCH_PTR_B], R0\n");
    emit_asm ("IADD SP, 1\n");
}

// A point where no allocation is half done and no runtime routine is
// running: the end of a frame (beside the v32io frame-end hooks). Arenas
// are released by the program, not here; --gc marksweep collects here once
// GC_THRESHOLD words have been allocated since the last collection
// (__gc_safepoint preserves every register).
void gc_emit_safepoint (void)
{
    if (g_gc_mode != GC_MARKSWEEP) return;
    emit_asm ("CALL __gc_safepoint ; --gc marksweep: collect if enough was allocated\n");
}

// --gc-check: the escape check before a store of a Lua value. container_reg
// holds the RAW address of the object written into (an upvalue cell), or
// -1 for a global (always older than any arena). value_reg holds the boxed
// value. The routines preserve every register. (Table stores are checked
// inside __builtin_table_set / __builtin_setmetatable, table.s.)
void gc_emit_store_check (int container_reg, int value_reg)
{
    if (!(g_gc_mode == GC_ARENA && g_gc_check)) return;
    if (container_reg < 0) {
        emit_asm ("PUSH R%d ; --gc-check: may this value go in a global?\n", value_reg);
        emit_asm ("CALL __arena_check_global\n");
        emit_asm ("IADD SP, 1\n");
        return;
    }
    emit_asm ("PUSH R%d ; --gc-check: container\n", container_reg);
    emit_asm ("PUSH R%d ; --gc-check: value\n", value_reg);
    emit_asm ("CALL __arena_check_store\n");
    emit_asm ("IADD SP, 2\n");
}
