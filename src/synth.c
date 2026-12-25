// ============================================================================
// synth.c -- V32SYNTH in v32lua: --#tone, synth.*, the player runtime
// ============================================================================
//     --#tone tunes "music.tone"          a bank of instruments, songs and sfx
//     synth.play(tunes.theme)             songs on the music voices
//     synth.sfx(tunes.coin)               sound effects on the sfx voices
//     synth.note(1, tunes.lead, 60, 30)   one note, by hand
//
// tunes.NAME is a compile-time number: the cue of a song or sfx, or the
// index of an instrument. Nothing of this is emitted without a --#tone hint,
// so other programs compile byte-for-byte as before.
//
// The .tone parser, the wavetables and the ROM tables are the tool-neutral
// V32SYNTH core (inc/v32synth.h, src/v32synth.c); this file is the v32lua
// glue. doc/V32SYNTH.md is the spec.
// ============================================================================
#include "v32lua.h"
#include "v32synth.h"

#define SYNTH_MAX_BANKS  16
#define SYNTH_NSLOTS     12        // voices: SPU channels 4..15
#define SYNTH_NMUSIC     8         // the first 8 play songs, the rest sfx
#define SYNTH_FIRST_CHAN 4         // channels 0..3 stay with music.*/sfx.*
#define SYNTH_SLOT_WORDS 20

typedef struct {
    char     name[64];
    V32SDoc *doc;
    int      cue_base, inst_base;
    int      line;
    char    *path;             // as opened (for the Makefile's dependencies)
} ToneBank;

static ToneBank banks[SYNTH_MAX_BANKS];
static int      nbanks;
static int      ncues, ninst;
static int      wave_sound[V32S_WAVES];
static int      synth_ram_base = -1;

bool synth_wanted (void) { return nbanks > 0; }

const char *synth_bank_path (int i) { return i < nbanks ? banks[i].path : NULL; }

static const char *const k_reserved[] = {
    "synth", "music", "sfx", "math", "string", "table", "os", "io", "memcard", "arena",
    "kbd", "mouse", "system", "tilemap", "gpu", "spu", "ioports", "coroutine", NULL
};

void synth_hint (const char *name, const char *path, int line)
{
    for (int i = 0; k_reserved[i]; i++)
        if (strcmp (name, k_reserved[i]) == 0)
            compiler_error (ERR_SEMANTIC, line, "--#tone %s: '%s' is a library name; pick another "
                            "name for the bank (e.g. tunes)", name, name);
    for (int i = 0; i < nbanks; i++)
        if (strcmp (banks[i].name, name) == 0)
            compiler_error (ERR_SEMANTIC, line, "--#tone '%s' is declared more than once", name);
    if (nbanks == SYNTH_MAX_BANKS)
        compiler_error (ERR_SEMANTIC, line, "too many --#tone banks (at most %d)", SYNTH_MAX_BANKS);

    // Beside the source file, like --#texture / --#sound / --#tilemap; a
    // path that only exists from the current directory is still accepted
    char err[600];
    char *full = path_beside (g_lua_filename, path);
    FILE *probe = fopen (full, "rb");
    if (probe == NULL) {
        free (full);
        full = strdup (path);
        probe = fopen (full, "rb");
        if (probe == NULL)
            compiler_error (ERR_SEMANTIC, line, "--#tone %s: cannot open '%s'", name, path);
    }
    fclose (probe);
    V32SDoc *doc = v32s_load (full, err, sizeof err);
    if (doc == NULL) compiler_error (ERR_SEMANTIC, line, "--#tone %s: %s", name, err);

    // Each channel of a looping song loops on its own: one whose length
    // doesn't divide the longest drifts out of step (v32tone check says so too)
    for (int s = 0; s < doc->nsongs; s++) {
        const V32SSong *sg = &doc->songs[s];
        long longest = 0;
        for (int k = 0; k < sg->nch; k++) if (sg->ch[k].frames > longest) longest = sg->ch[k].frames;
        for (int k = 0; sg->loop && k < sg->nch; k++) {
            long len = sg->ch[k].frames, r = len > 0 ? longest % len : 0;
            if (len > 0 && r > 1 && r < len - 1) {
                compiler_warning (ERR_SEMANTIC, line, "--#tone %s: song '%s' channel %d is %.2f s of %.2f s, so it "
                                  "drifts out of step each time the song loops", name, sg->name, k + 1,
                                  len / 60.0, longest / 60.0);
                break;
            }
        }
    }

    ToneBank *b = &banks[nbanks++];
    snprintf (b->name, sizeof b->name, "%s", name);
    b->doc       = doc;
    b->cue_base  = ncues;
    b->inst_base = ninst;
    b->line      = line;
    b->path      = full;
    ncues += doc->nsongs;
    ninst += doc->ninst;
    if (ninst > 255)
        compiler_error (ERR_SEMANTIC, line, "--#tone: more than 255 instruments in all banks");
}

// After parsing (main.c): one looped sound per waveform any bank uses,
// written beside the output like the PICO-8/TIC-80 sounds.
void synth_register_sounds (void)
{
    for (int w = 0; w < V32S_WAVES; w++) wave_sound[w] = -1;
    if (!synth_wanted ()) return;
    if (runtime_req.needs_pico8 || runtime_req.needs_tic80)
        compiler_error (ERR_SEMANTIC, banks[0].line, "--#tone is for native Vircon32 carts; the "
                        "pico8/tic80 APIs have their own sound");
    if (g_bios_mode)
        compiler_error (ERR_SEMANTIC, banks[0].line, "--#tone is not available in a BIOS (-b)");
    unsigned used = 0;
    for (int i = 0; i < nbanks; i++) used |= v32s_waves_used (banks[i].doc);

    const char *asm_name = g_asm_filename ? g_asm_filename : "out.asm";
    const char *dot   = strrchr (asm_name, '.');
    const char *slash = strrchr (asm_name, '/');
    int stem = (dot && (!slash || dot > slash)) ? (int) (dot - asm_name) : (int) strlen (asm_name);
    for (int w = 0; w < V32S_WAVES; w++) {
        if (!(used & (1u << w))) continue;
        char path[1024], name[64];
        snprintf (path, sizeof path, "%.*s_synth_%s.vsnd", stem, asm_name, v32s_wave_name (w));
        path_make_parent_dirs (path);
        if (!v32s_write_wave_vsnd (w, path))
            compiler_error (ERR_SEMANTIC, -1, "--#tone: cannot write '%s'", path);
        snprintf (name, sizeof name, "__v32synth_%s", v32s_wave_name (w));
        wave_sound[w] = next_sound_id++;
        cart_resource_append_generated (&sounds_head, &sounds_tail, wave_sound[w], name, path);
    }
}

int synth_emit_defines (FILE *f)
{
    if (!synth_wanted ()) return 0;
    synth_ram_base   = next_ram_address;
    next_ram_address = next_ram_address + SYNTH_NSLOTS * SYNTH_SLOT_WORDS + 4;
    fprintf (f, "%%define  V32SYNTH_SLOTS           0x%.8X\n", synth_ram_base);
    fprintf (f, "%%define  V32SYNTH_MASTER          0x%.8X\n", synth_ram_base + SYNTH_NSLOTS * SYNTH_SLOT_WORDS);
    fprintf (f, "%%define  V32SYNTH_SFXNEXT         0x%.8X\n", synth_ram_base + SYNTH_NSLOTS * SYNTH_SLOT_WORDS + 1);
    // synth.s relies on these two being neighbours, music first
    fprintf (f, "%%define  V32SYNTH_MUSICVOL        0x%.8X\n", synth_ram_base + SYNTH_NSLOTS * SYNTH_SLOT_WORDS + 2);
    fprintf (f, "%%define  V32SYNTH_SFXVOL          0x%.8X\n", synth_ram_base + SYNTH_NSLOTS * SYNTH_SLOT_WORDS + 3);
    fprintf (f, "%%define  V32SYNTH_NSLOTS          %d\n", SYNTH_NSLOTS);
    fprintf (f, "%%define  V32SYNTH_NMUSIC          %d\n", SYNTH_NMUSIC);
    fprintf (f, "%%define  V32SYNTH_NSFX            %d\n", SYNTH_NSLOTS - SYNTH_NMUSIC);
    fprintf (f, "%%define  V32SYNTH_FIRST_CHAN      %d\n", SYNTH_FIRST_CHAN);
    fprintf (f, "%%define  V32SYNTH_NCUES           %d\n", ncues);
    fprintf (f, "%%define  V32SYNTH_NINST           %d\n", ninst);
    return 11;
}

void synth_emit_setup (void)
{
    if (!synth_wanted ()) return;
    emit_asm ("CALL __v32synth_init ; V32SYNTH: wave loops, voices (--#tone)\n");
}

void synth_emit_frame_hook (void)
{
    if (!synth_wanted ()) return;
    emit_asm ("CALL __v32synth_frame ; V32SYNTH: every voice, once a frame\n");
}

void synth_emit_rom (FILE *f)
{
    if (!synth_wanted ()) return;
    fprintf (f, "\n;; ===========================================================================\n");
    fprintf (f, ";; V32SYNTH data (--#tone): instruments, cues, waves (src/synth.c)\n");
    fprintf (f, ";; ===========================================================================\n");
    fprintf (f, "__v32synth_waves:\n");
    int nw = 0;
    for (int w = 0; w < V32S_WAVES; w++) if (wave_sound[w] >= 0) nw++;
    fprintf (f, "    integer %d\n", nw);
    for (int w = 0; w < V32S_WAVES; w++)
        if (wave_sound[w] >= 0)
            fprintf (f, "    integer %d, %d ; %s\n", wave_sound[w], v32s_wave_length (w) - 1, v32s_wave_name (w));
    fprintf (f, "__v32synth_inst:\n");
    for (int i = 0; i < nbanks; i++) v32s_emit_instruments (f, banks[i].doc, wave_sound, "__v32synth_heights");
    unsigned used = 0;
    for (int w = 0; w < V32S_WAVES; w++) if (wave_sound[w] >= 0) used |= 1u << w;
    v32s_emit_wave_tables (f, used, "__v32synth_heights");
    fprintf (f, "__v32synth_cues:\n");
    for (int i = 0; i < nbanks; i++)
        for (int s = 0; s < banks[i].doc->nsongs; s++)
            fprintf (f, "    pointer __v32synth_cue_%d ; %s.%s\n", banks[i].cue_base + s, banks[i].name,
                     banks[i].doc->songs[s].name);
    for (int i = 0; i < nbanks; i++)
        for (int s = 0; s < banks[i].doc->nsongs; s++) {
            char label[64];
            snprintf (label, sizeof label, "__v32synth_cue_%d", banks[i].cue_base + s);
            v32s_emit_song (f, banks[i].doc, s, banks[i].inst_base, label);
        }
}

bool synth_is_bank (const char *name)
{
    for (int i = 0; i < nbanks; i++) if (strcmp (banks[i].name, name) == 0) return true;
    return false;
}

// tunes.NAME -> its number, a compile-time constant
bool synth_emit_member (const char *bank, const char *member, int dest_reg, int line)
{
    for (int i = 0; i < nbanks; i++) {
        if (strcmp (banks[i].name, bank) != 0) continue;
        const V32SDoc *d = banks[i].doc;
        int value = -1;
        const char *what = NULL;
        int s = v32s_find_song (d, member);
        if (s >= 0) { value = banks[i].cue_base + s; what = d->songs[s].is_sfx ? "sfx" : "song"; }
        int k = v32s_find_inst (d, member);
        if (k >= 0) { value = banks[i].inst_base + k; what = "instrument"; }
        if (value < 0) {
            char names[1024] = "";
            for (int j = 0; j < d->nsongs; j++)
                snprintf (names + strlen (names), sizeof names - strlen (names), "%s%s", j ? ", " : "", d->songs[j].name);
            for (int j = 0; j < d->ninst; j++)
                snprintf (names + strlen (names), sizeof names - strlen (names), "%s%s", (j || d->nsongs) ? ", " : "", d->inst[j].name);
            compiler_error (ERR_SEMANTIC, line, "--#tone %s has no song, sfx or instrument '%s' (it has: %s)",
                            bank, member, names);
        }
        if (dest_reg != 0) {
            emit_asm ("    ;; %s.%s: %s %d (--#tone)\n", bank, member, what, value);
            if (g_int_mode) emit_asm ("MOV R%d, %d\n", dest_reg, value);
            else            emit_asm ("MOV R%d, %f\n", dest_reg, (float) value);
        }
        return true;
    }
    return false;
}

static const struct { const char *name; int nargs; const char *routine; } synth_calls[] = {
    { "play",    1, "__v32synth_play" },
    { "sfx",     1, "__v32synth_sfx" },
    { "stop",    1, "__v32synth_stop" },
    { "note",    5, "__v32synth_note" },
    { "volume",  1, "__v32synth_volume" },
    { "voicevolume", 2, "__v32synth_voicevolume" },
    { "playing", 1, "__v32synth_playing" },
    { NULL, 0, NULL }
};

// synth.volume(LEVEL, GROUP): the group is a name written in the call, so it picks the
// routine at compile time. A call without it compiles as it always did.
static const struct { const char *name; int nargs; const char *routine; } synth_volume_groups[] = {
    { "music", 1, "__v32synth_volume_music" },
    { "sfx",   1, "__v32synth_volume_sfx" },
    { NULL, 0, NULL }
};

static bool emit_synth_volume (ASTNode *node, int dest_reg)
{
    ASTNode *level = node->as.call.args_head;
    ASTNode *group = level ? level->next : NULL;
    if (!group) return emit_runtime_call_intrinsic (node, dest_reg, 1, "__v32synth_volume");
    if (group->type == NODE_STRING && !group->next)
        for (int i = 0; synth_volume_groups[i].name; i++) {
            if (strcmp (group->as.string_val.value, synth_volume_groups[i].name) != 0) continue;
            level->next = NULL;            // the name is not an argument of the routine
            emit_runtime_call_intrinsic (node, dest_reg, synth_volume_groups[i].nargs, synth_volume_groups[i].routine);
            level->next = group;
            return true;
        }
    compiler_error (ERR_SEMANTIC, node->line_number, "synth.volume(LEVEL [, GROUP]): GROUP must be "
                    "\"music\" or \"sfx\", written in the call (leave it out for the master volume)");
    return false;
}

bool emit_synth_intrinsic (ASTNode *node, int dest_reg, const char *func_name)
{
    const char *fn = func_name + 6;        // after "synth."
    for (int i = 0; synth_calls[i].name; i++) {
        if (strcmp (fn, synth_calls[i].name) != 0) continue;
        if (!synth_wanted ())
            compiler_error (ERR_SEMANTIC, node->line_number, "synth.%s needs a --#tone hint "
                            "(--#tone NAME \"file.tone\")", fn);
        emit_asm ("    ;; --- synth.%s (V32SYNTH) ---\n", fn);
        if (strcmp (fn, "volume") == 0) return emit_synth_volume (node, dest_reg);
        return emit_runtime_call_intrinsic (node, dest_reg, synth_calls[i].nargs, synth_calls[i].routine);
    }
    compiler_error (ERR_SEMANTIC, node->line_number, "unknown function synth.%s (synth.play, sfx, stop, "
                    "note, volume, voicevolume, playing)", fn);
    return false;
}
