#ifndef _SYNTH_H
#define _SYNTH_H
// ----------------------------------------------------------------------------
// V32SYNTH in v32lua (src/synth.c): the --#tone hint, synth.* and the
// player runtime (runtime/synth.s). The format, the player model and the
// ROM tables are tool-neutral: inc/v32synth.h, src/v32synth.c.
// ----------------------------------------------------------------------------
#include <stdbool.h>
#include <stdio.h>

struct astnode;

bool synth_wanted            (void);                 // a --#tone hint was read
void synth_hint              (const char *name, const char *path, int line);
const char *synth_bank_path  (int i);                // the i-th .tone file, NULL past the last
void synth_register_sounds   (void);                 // after parsing: wave sounds
int  synth_emit_defines      (FILE *f);              // RAM + %defines; lines printed
void synth_emit_setup        (void);                 // generate_global_setup
void synth_emit_frame_hook   (void);                 // before every frame's WAIT
void synth_emit_rom          (FILE *f);              // tables, in the runtime region
bool synth_is_bank           (const char *name);
bool synth_emit_member       (const char *bank, const char *member, int dest_reg, int line);
bool emit_synth_intrinsic    (struct astnode *node, int dest_reg, const char *func_name);

#endif
