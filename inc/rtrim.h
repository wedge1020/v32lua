#ifndef _RTRIM_H
#define _RTRIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

// Runtime trimming (rtrim.c): the runtime library is emitted whole (file by
// file, see emit_runtime_library) and then cut down to the routines the
// program can reach, the way a linker drops unreferenced objects.
//
//   g_runtime_trim       false with --no-runtime-trim (everything is kept)
//   g_runtime_trim_stats  --runtime-trim-stats: one line on stderr per compile
extern bool g_runtime_trim;
extern bool g_runtime_trim_stats;

typedef struct {
    int    units_total;     // labelled pieces of the runtime
    int    units_kept;
    long   lines_total;     // instruction / data lines in the runtime
    long   lines_kept;
    bool   applied;         // false: the runtime was left whole (see reason)
    const char *reason;     // why it was left whole, or NULL
} RuntimeTrimStats;

// Writes buf[0..len) to dst with the runtime region [rt_start, rt_end) cut
// down to what is reachable from the rest of the file. Returns the stats.
RuntimeTrimStats runtime_trim_write (const char *buf, size_t len,
                                     size_t rt_start, size_t rt_end, FILE *dst);

#endif
