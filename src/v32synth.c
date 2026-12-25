// ============================================================================
//  v32synth.c -- V32SYNTH core: .tone files, MIDI import, wavetables, offline
//  renderer, ROM tables (see v32synth.h and doc/V32SYNTH.md)
//
//  Tool-neutral on purpose: C99 + the standard library only, no compiler
//  headers, no exit(). Front ends copy v32synth.h / v32synth.c as they are.
// ============================================================================
#include "v32synth.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// a * b + c in two steps, as the console does it: some compilers make one of it (ARM), which rounds differently
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(__GNUC__)
#pragma GCC optimize ("fp-contract=off")
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ---------------------------------------------------------------------------
// Wavetables
// ---------------------------------------------------------------------------
static const char *const k_wave_names[V32S_WAVES] = {
    "sine", "triangle", "nestri", "saw", "square", "pulse25", "pulse12", "noise", "pnoise",
    "epiano", "organ", "strings", "reed", "flute", "brass", "marimba", "choir"
};

const char *v32s_wave_name (int w) { return (w >= 0 && w < V32S_WAVES) ? k_wave_names[w] : "?"; }

// Samples stored per wave: one period plus a copy of the first sample, because
// the SPU's loop period is LoopEnd - LoopStart (LoopEnd = the last sample).
int v32s_wave_length (int w) { return v32s_wave_period (w) + 1; }

int v32s_wave_period (int w)
{
    if (w == V32S_NOISE)  return 4096;
    if (w == V32S_PNOISE) return 93;
    return 256;
}

// Samples per pitch period: what a note's frequency is measured against. For
// noise it sets the LFSR clock instead: A4 (440 Hz) steps it 7,040 times a second.
int v32s_wave_pitch_period (int w)
{
    if (w == V32S_NOISE) return 16;
    return v32s_wave_period (w);
}

// The soft waves are sums of sines: the strength of harmonics 1 to 14, the loudest
// point scaled to 1. The phases are spread a little so that the sum has no spike.
#define SOFT_HARMONICS 14
static const float k_soft[V32S_WAVES - V32S_EPIANO][SOFT_HARMONICS] = {
    /* epiano  */ { 1, .34f, .06f, .16f, .03f, 0, .05f },
    /* organ   */ { 1, .70f, .45f, .35f, 0, .18f, 0, .14f },
    /* strings */ { 1, .55f, .40f, .28f, .20f, .15f, .11f, .08f, .06f, .045f, .035f, .025f },
    /* reed    */ { 1, .06f, .48f, .05f, .26f, .04f, .13f, .02f, .06f },
    /* flute   */ { 1, .22f, .09f, .03f },
    /* brass   */ { 1, .80f, .62f, .46f, .30f, .19f, .12f, .07f, .04f, .02f },
    /* marimba */ { 1, 0, 0, .30f, 0, 0, 0, 0, 0, .07f },
    /* choir   */ { 1, .62f, .50f, .16f, .07f, .10f, .05f }
};
static void wave_fill_soft (const float *h, float *t, int n)
{
    float top = 0;
    for (int i = 0; i < n; i++) {
        double v = 0;
        for (int k = 0; k < SOFT_HARMONICS; k++) v += h[k] * sin (2 * M_PI * (k + 1) * i / n + 0.7 * k * k);
        t[i] = (float) v;
        if (fabs (v) > top) top = (float) fabs (v);
    }
    for (int i = 0; i < n; i++) t[i] /= top;
}

// One wavetable as values in -1..1.
static void wave_fill (int w, float *t)
{
    int n = v32s_wave_period (w);
    if (w == V32S_NOISE || w == V32S_PNOISE) {
        // The NES noise LFSR: 15 bits, feedback bit 0 ^ bit 1 (long) or bit 0 ^ bit 6 (93 steps)
        uint32_t r = 1;
        int tap = (w == V32S_NOISE) ? 1 : 6;
        for (int i = 0; i < n; i++) {
            uint32_t fb = (r ^ (r >> tap)) & 1;
            r = (r >> 1) | (fb << 14);
            t[i] = (r & 1) ? -1.0f : 1.0f;
        }
        return;
    }
    if (w >= V32S_EPIANO) { wave_fill_soft (k_soft[w - V32S_EPIANO], t, n); return; }
    for (int i = 0; i < n; i++) {
        double p = (double) i / n;                  // phase 0..1
        double v = 0;
        switch (w) {
            case V32S_SINE:     v = sin (2 * M_PI * p); break;
            case V32S_TRIANGLE: v = (p < 0.25) ? 4 * p : (p < 0.75) ? 2 - 4 * p : 4 * p - 4; break;
            case V32S_NESTRI: {                     // 32 steps of 16 levels, as the 2A03
                int step = (int) (p * 32);
                int lvl  = (step < 16) ? 15 - step : step - 16;
                v = (lvl - 7.5) / 7.5;
                break;
            }
            case V32S_SAW:      v = 2 * p - 1; break;
            case V32S_SQUARE:   v = (p < 0.5)   ? 1 : -1; break;
            case V32S_PULSE25:  v = (p < 0.25)  ? 1 : -1; break;
            case V32S_PULSE12:  v = (p < 0.125) ? 1 : -1; break;
        }
        t[i] = (float) v;
    }
}

// The waves without jumps in them: sine, triangle, nestri and the soft ones. The player can
// start one of these anywhere in its period, and lets it run to its end when a note is over.
static bool wave_smooth (int w)
{
    return w == V32S_SINE || w == V32S_TRIANGLE || w == V32S_NESTRI || w >= V32S_EPIANO;
}

// The whole stored wave: a period and the loop sample. A smooth wave is turned so that it
// starts, and so ends, where it rises through zero.
static void wave_fill_stored (int w, float *t)
{
    int n = v32s_wave_period (w);
    wave_fill (w, t);
    if (wave_smooth (w)) {
        float turned[256];
        int   at = 0;
        float best = 2;
        for (int i = 0; i < n; i++) {
            float a = t[(i + n - 1) % n], b = t[i];
            if (a <= 1e-6f && b >= -1e-6f && a < b && fabsf (b) < best) { best = fabsf (b); at = i; }
        }
        for (int i = 0; i < n; i++) turned[i] = t[(at + i) % n];
        memcpy (t, turned, sizeof (float) * n);
    }
    t[n] = t[0];
}

// The height of a smooth wave at V32S_TAB_STEPS places of its period, and at its end: what
// the player looks up to find where a wave is as high as another. False: not a smooth wave.
bool v32s_wave_table (int w, int tab[V32S_TAB_STEPS + 1])
{
    float t[257];
    if (!wave_smooth (w)) return false;
    wave_fill_stored (w, t);
    for (int i = 0; i <= V32S_TAB_STEPS; i++) tab[i] = (int) lrintf (t[i * (256 / V32S_TAB_STEPS)] * V32S_PEAK);
    return true;
}

static bool write_vsnd_samples (const char *path, const int16_t *l, const int16_t *r, long n)
{
    FILE *f = fopen (path, "wb");
    if (f == NULL) return false;
    uint32_t cnt = (uint32_t) (n > 0 ? n : 1);
    fwrite ("V32-VSND", 1, 8, f);
    unsigned char b[4] = { cnt & 255, (cnt >> 8) & 255, (cnt >> 16) & 255, (cnt >> 24) & 255 };
    fwrite (b, 1, 4, f);
    for (long i = 0; i < (long) cnt; i++) {
        int16_t a = (i < n) ? l[i] : 0, c = (i < n) ? r[i] : 0;
        unsigned char s[4] = { (unsigned char) (a & 255), (unsigned char) ((a >> 8) & 255),
                               (unsigned char) (c & 255), (unsigned char) ((c >> 8) & 255) };
        fwrite (s, 1, 4, f);
    }
    return fclose (f) == 0;
}

bool v32s_write_wave_vsnd (int w, const char *path)
{
    int n = v32s_wave_length (w);
    float   *t = malloc (sizeof (float) * n);
    int16_t *s = malloc (sizeof (int16_t) * n);
    if (t == NULL || s == NULL) { free (t); free (s); return false; }
    wave_fill_stored (w, t);
    for (int i = 0; i < n; i++) s[i] = (int16_t) lrintf (t[i] * V32S_PEAK);
    bool ok = write_vsnd_samples (path, s, s, n);
    free (t); free (s);
    return ok;
}

// ---------------------------------------------------------------------------
// Errors
// ---------------------------------------------------------------------------
typedef struct {
    char       *err;
    size_t      errsz;
    const char *path;
    int         line;
    bool        failed;
} Ctx;

static void fail (Ctx *c, const char *fmt, ...)
{
    if (c->failed) return;
    c->failed = true;
    char msg[400];
    va_list ap;
    va_start (ap, fmt);
    vsnprintf (msg, sizeof msg, fmt, ap);
    va_end (ap);
    if (c->err) snprintf (c->err, c->errsz, "%s:%d: %s", c->path ? c->path : "<tone>", c->line, msg);
}

// ---------------------------------------------------------------------------
// Instruments
// ---------------------------------------------------------------------------
static int parse_note_name (const char *s)    // "c4", "f#3", "b-2", or a number
{
    if (isdigit ((unsigned char) s[0])) return atoi (s);
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
    int c = tolower ((unsigned char) s[0]);
    if (c < 'a' || c > 'g') return -1;
    int n = base[c - 'a'];
    s++;
    if (*s == '#' || *s == '+') { n++; s++; }
    else if (*s == '-' && isdigit ((unsigned char) s[1]) && s[2] != '\0') { n--; s++; }
    if (!isdigit ((unsigned char) *s) && *s != '-') return -1;
    int oct = atoi (s);
    n = (oct + 1) * 12 + n;
    return (n >= 1 && n <= 127) ? n : -1;
}

static int floats (const char *v, float *out, int max)   // "1,2.5,3" -> count
{
    int n = 0;
    while (*v && n < max) {
        char *end;
        double x = strtod (v, &end);
        if (end == v) return -1;
        out[n++] = (float) x;
        v = end;
        if (*v == ',') v++;
        else if (*v) return -1;
    }
    return n;
}

// Instrument, song and sfx names become program names (NAME.member in Lua,
// NAME_member in C, C++ and BASIC, NAME.member in v32as): identifiers.
bool v32s_valid_name (const char *s)
{
    if (s == NULL || !(isalpha ((unsigned char) s[0]) || s[0] == '_')) return false;
    for (; *s; s++) if (!(isalnum ((unsigned char) *s) || *s == '_')) return false;
    return true;
}

static void inst_defaults (V32SInst *in)
{
    memset (in, 0, sizeof *in);
    in->wave = V32S_SQUARE;
    in->vol = 0.5f;
    in->a = 0; in->d = 0; in->s = 1.0f; in->r = 4;
    in->fixed_note = -1;
    in->arp_speed = 2;
}

static void parse_instrument (Ctx *c, V32SDoc *doc, char *rest)
{
    char *name = strtok (rest, " \t");
    if (name == NULL) { fail (c, "instrument needs a name"); return; }
    if (!v32s_valid_name (name)) { fail (c, "'%s': a name is letters, digits and _, not starting with a digit", name); return; }
    if (v32s_find_inst (doc, name) >= 0) { fail (c, "instrument '%s' is defined twice", name); return; }
    if (v32s_find_song (doc, name) >= 0) { fail (c, "the name '%s' is used twice in this file", name); return; }
    if (doc->ninst >= V32S_MAX_INST) { fail (c, "too many instruments (at most %d)", V32S_MAX_INST); return; }
    V32SInst *in = &doc->inst[doc->ninst];
    inst_defaults (in);
    snprintf (in->name, sizeof in->name, "%s", name);
    in->line = c->line;
    for (char *kv = strtok (NULL, " \t"); kv != NULL; kv = strtok (NULL, " \t")) {
        char *eq = strchr (kv, '=');
        if (eq == NULL) { fail (c, "instrument '%s': '%s' is not key=value", name, kv); return; }
        *eq = '\0';
        const char *k = kv, *v = eq + 1;
        float f[8];
        int n;
        if (strcmp (k, "wave") == 0) {
            int w = -1;
            for (int i = 0; i < V32S_WAVES; i++) if (strcmp (v, k_wave_names[i]) == 0) w = i;
            if (strcmp (v, "pulse75") == 0) w = V32S_PULSE25;    // sounds the same
            if (strcmp (v, "pulse50") == 0) w = V32S_SQUARE;
            if (w < 0) { fail (c, "unknown wave '%s' (sine triangle nestri saw square pulse25 pulse12 noise pnoise epiano organ strings reed flute brass marimba choir)", v); return; }
            in->wave = w;
        } else if (strcmp (k, "vol") == 0) {
            if (floats (v, f, 1) != 1 || f[0] < 0 || f[0] > 1) { fail (c, "vol= takes 0..1"); return; }
            in->vol = f[0];
        } else if (strcmp (k, "adsr") == 0 || strcmp (k, "env") == 0) {
            if (floats (v, f, 4) != 4 || f[0] < 0 || f[1] < 0 || f[2] < 0 || f[2] > 1 || f[3] < 0) {
                fail (c, "adsr= takes attack,decay,sustain,release (frames, frames, 0..1, frames)"); return;
            }
            in->a = (int) f[0]; in->d = (int) f[1]; in->s = f[2]; in->r = (int) f[3];
        } else if (strcmp (k, "vibrato") == 0 || strcmp (k, "vib") == 0) {
            n = floats (v, f, 3);
            if (n < 2) { fail (c, "vibrato= takes depth,rate[,delay] (semitones, Hz, frames)"); return; }
            in->vib_depth = f[0]; in->vib_rate = f[1]; in->vib_delay = (n > 2) ? (int) f[2] : 0;
        } else if (strcmp (k, "slide") == 0) {
            if (floats (v, f, 1) != 1) { fail (c, "slide= takes semitones per frame"); return; }
            in->slide = f[0];
        } else if (strcmp (k, "detune") == 0) {
            if (floats (v, f, 1) != 1) { fail (c, "detune= takes semitones"); return; }
            in->detune = f[0];
        } else if (strcmp (k, "pitch") == 0) {
            int nn = parse_note_name (v);
            if (nn < 1 || nn > 127) { fail (c, "pitch= takes a note (c4, f#5) or a MIDI number 1..127"); return; }
            in->fixed_note = nn;
        } else if (strcmp (k, "arp") == 0) {
            n = floats (v, f, 4);
            if (n < 1) { fail (c, "arp= takes 1 to 4 semitone offsets"); return; }
            in->arp_n = n;
            for (int i = 0; i < n; i++) in->arp[i] = (int) f[i];
        } else if (strcmp (k, "arpspeed") == 0) {
            if (floats (v, f, 1) != 1 || f[0] < 1) { fail (c, "arpspeed= takes frames per step (1 or more)"); return; }
            in->arp_speed = (int) f[0];
        } else {
            fail (c, "instrument '%s': unknown setting '%s'", name, k); return;
        }
    }
    doc->ninst++;
}

int v32s_find_inst (const V32SDoc *doc, const char *name)
{
    for (int i = 0; i < doc->ninst; i++) if (strcmp (doc->inst[i].name, name) == 0) return i;
    return -1;
}

int v32s_find_song (const V32SDoc *doc, const char *name)
{
    for (int i = 0; i < doc->nsongs; i++) if (strcmp (doc->songs[i].name, name) == 0) return i;
    return -1;
}

// ---------------------------------------------------------------------------
// MML
// ---------------------------------------------------------------------------
typedef struct { char *s; size_t n, cap; } Buf;

static void buf_add (Buf *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) {
        b->cap = (b->n + n + 1) * 2;
        b->s = realloc (b->s, b->cap);
    }
    memcpy (b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = '\0';
}

// Adds one character that stands right after a bracket (or a repeat count) in the
// source. The text before it may end in an instrument, "@maj" or "@2": the
// bracket ended that name, so keep it ended, or "[@maj c]2 d" and "[c @maj]2"
// would ask for an instrument "@majd" or "@majc".
static void buf_add_after_bracket (Buf *b, const char *s)
{
    if (isalnum ((unsigned char) *s) || *s == '_') {
        size_t k = b->n;
        while (k > 0 && (isalnum ((unsigned char) b->s[k - 1]) || b->s[k - 1] == '_')) k--;
        if (k > 0 && k < b->n && b->s[k - 1] == '@') buf_add (b, " ", 1);
    }
    buf_add (b, s, 1);
}

// Expands [ ... ]N repeats (nested) into plain text.
static bool expand_repeats (Ctx *c, const char *s, size_t len, Buf *out, int depth)
{
    if (depth > 16) { fail (c, "repeats nested too deep"); return false; }
    size_t i = 0;
    bool   bracket = depth > 0;          // the next character follows a bracket
    while (i < len) {
        if (s[i] == '[') {
            int lvl = 1;
            size_t j = i + 1;
            while (j < len && lvl > 0) { if (s[j] == '[') lvl++; else if (s[j] == ']') lvl--; j++; }
            if (lvl != 0) { fail (c, "'[' without its ']'"); return false; }
            size_t inner0 = i + 1, inner1 = j - 1;
            int times = 2;
            if (j < len && isdigit ((unsigned char) s[j])) {
                times = 0;
                while (j < len && isdigit ((unsigned char) s[j])) times = times * 10 + (s[j++] - '0');
            }
            if (times < 1 || times > 256) { fail (c, "repeat count must be 1..256"); return false; }
            for (int t = 0; t < times; t++)
                if (!expand_repeats (c, s + inner0, inner1 - inner0, out, depth + 1)) return false;
            i = j;
            bracket = true;
        } else if (s[i] == ']') {
            fail (c, "']' without its '['"); return false;
        } else {
            if (bracket) buf_add_after_bracket (out, s + i); else buf_add (out, s + i, 1);
            bracket = false;
            i++;
        }
    }
    return true;
}

static void ch_add (V32SChannel *ch, V32SEvent e)
{
    if (ch->n == ch->cap) {
        ch->cap = ch->cap ? ch->cap * 2 : 64;
        ch->ev = realloc (ch->ev, sizeof (V32SEvent) * ch->cap);
    }
    ch->ev[ch->n++] = e;
}

static int read_int (const char **p, int dflt)
{
    if (!isdigit ((unsigned char) **p)) return dflt;
    int v = 0;
    while (isdigit ((unsigned char) **p)) v = v * 10 + (*(*p)++ - '0');
    return v;
}

// Length in whole notes: digits (1, 2, 4, 8, 16, 32, 64, or any) and dots.
static double read_len (const char **p, double dflt_whole, bool *given)
{
    double w = dflt_whole;
    *given = false;
    if (isdigit ((unsigned char) **p)) {
        int n = read_int (p, 4);
        if (n < 1) n = 1;
        w = 1.0 / n;
        *given = true;
    }
    double add = w;
    while (**p == '.') { add /= 2; w += add; (*p)++; }
    return w;
}

typedef struct {
    int    oct, vol, q, inst, tempo, transpose;
    double len;        // default length, in whole notes
    double t;          // time so far, in frames (exact)
} MMLState;

// Appends a note (or a rest, note 0) of `whole` whole notes.
static void mml_emit (V32SChannel *ch, MMLState *st, int note, double whole, bool tie_prev)
{
    double frames = whole * 4.0 * 3600.0 / st->tempo;      // a quarter = 3600/BPM frames
    long t0 = lround (st->t), t1 = lround (st->t + frames);
    st->t += frames;
    int dur = (int) (t1 - t0);
    if (dur < 1) return;                                    // shorter than a frame: dropped
    if (tie_prev && ch->n > 0 && ch->ev[ch->n - 1].note == note) {
        V32SEvent *e = &ch->ev[ch->n - 1];
        bool held = e->gate == e->dur;
        e->dur += dur;
        e->gate = held || st->q >= 8 ? e->dur : (int) lround (e->dur * st->q / 8.0);
        if (e->gate < 1) e->gate = 1;
        return;
    }
    V32SEvent e = { note, st->inst, st->vol, dur, dur };
    if (note != 0 && st->q < 8) {
        e.gate = (int) lround (dur * st->q / 8.0);
        if (e.gate < 1) e.gate = 1;
    }
    if (note == 0) e.gate = 0;
    // a rest after a rest: one longer rest
    if (note == 0 && ch->n > 0 && ch->ev[ch->n - 1].note == 0 && !tie_prev) { ch->ev[ch->n - 1].dur += dur; return; }
    ch_add (ch, e);
}

static bool parse_mml (Ctx *c, V32SDoc *doc, V32SChannel *ch, const char *text, MMLState *st)
{
    Buf b = { 0 };
    buf_add (&b, "", 0);
    if (!expand_repeats (c, text, strlen (text), &b, 0)) { free (b.s); return false; }
    const char *p = b.s;
    static const int semis[7] = { 9, 11, 0, 2, 4, 5, 7 };   // a..g
    bool tie = false;
    while (*p && !c->failed) {
        int ch0 = tolower ((unsigned char) *p);
        if (isspace ((unsigned char) *p) || *p == '|') { p++; continue; }
        p++;
        if (ch0 >= 'a' && ch0 <= 'g') {
            int n = (st->oct + 1) * 12 + semis[ch0 - 'a'];
            while (*p == '+' || *p == '#' || *p == '-') { n += (*p == '-') ? -1 : 1; p++; }
            bool given;
            double w = read_len (&p, st->len, &given);
            n += st->transpose;
            if (n < 1 || n > 127) { fail (c, "note out of range (MIDI 1..127)"); break; }
            mml_emit (ch, st, n, w, tie);
            tie = false;
        } else if (ch0 == 'r' || ch0 == 'p') {
            bool given;
            double w = read_len (&p, st->len, &given);
            mml_emit (ch, st, 0, w, false);
            tie = false;
        } else if (ch0 == 'n') {                    // n<MIDI note>[,length]
            int n = read_int (&p, -1);
            double w = st->len;
            if (*p == ',') { p++; bool g; w = read_len (&p, st->len, &g); }
            if (n < 0 || n > 127) { fail (c, "n takes a MIDI note 0..127"); break; }
            mml_emit (ch, st, n, w, tie);       // n0 is a rest, as in QBasic
            tie = false;
        } else if (ch0 == '&' || ch0 == '^') {
            tie = true;
            if (ch0 == '^') {                       // ^8: extend the previous note by an eighth
                bool g;
                double w = read_len (&p, st->len, &g);
                if (ch->n > 0) mml_emit (ch, st, ch->ev[ch->n - 1].note, w, true);
                tie = false;
            }
        } else if (ch0 == 'o') {
            st->oct = read_int (&p, 4);
            if (st->oct > 9) { fail (c, "octave must be 0..9"); break; }
        } else if (ch0 == '>') {
            st->oct++;
        } else if (ch0 == '<') {
            st->oct--;
        } else if (ch0 == 'l') {
            bool g;
            st->len = read_len (&p, st->len, &g);
        } else if (ch0 == 'v') {
            st->vol = read_int (&p, 15);
            if (st->vol > 15) { fail (c, "v takes 0..15"); break; }
        } else if (ch0 == 'q') {
            st->q = read_int (&p, 8);
            if (st->q < 1 || st->q > 8) { fail (c, "q takes 1..8 (eighths of each note that sound)"); break; }
        } else if (ch0 == 't') {
            st->tempo = read_int (&p, 120);
            if (st->tempo < 1 || st->tempo > 999) { fail (c, "t takes 1..999 BPM"); break; }
        } else if (ch0 == 'k') {                    // k<n> / k-<n>: transpose in semitones
            int neg = 0;
            if (*p == '-') { neg = 1; p++; }
            st->transpose = read_int (&p, 0) * (neg ? -1 : 1);
        } else if (ch0 == 'm') {                    // QBasic MN / ML / MS (MF / MB ignored)
            int m = tolower ((unsigned char) *p);
            if (m == 'n') st->q = 7; else if (m == 'l') st->q = 8; else if (m == 's') st->q = 6;
            else if (m != 'f' && m != 'b') { fail (c, "unknown 'm%c' (MN, ML, MS)", *p); break; }
            p++;
        } else if (ch0 == '@') {
            char name[V32S_NAME];
            int k = 0;
            while ((isalnum ((unsigned char) *p) || *p == '_') && k < V32S_NAME - 1) name[k++] = *p++;
            name[k] = '\0';
            int i = v32s_find_inst (doc, name);
            if (i < 0 && k > 0 && isdigit ((unsigned char) name[0])) {
                int num = atoi (name);
                i = (num >= 0 && num < doc->ninst) ? num : -1;
            }
            if (i < 0) { fail (c, "unknown instrument '@%s'", name); break; }
            st->inst = i;
        } else if (ch0 == '$') {
            ch->loop_ev = ch->n;                    // $: the loop point of a looping song
        } else {
            fail (c, "unexpected '%c' in MML", *(p - 1));
            break;
        }
    }
    free (b.s);
    return !c->failed;
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------
static char *trim (char *s)
{
    while (isspace ((unsigned char) *s)) s++;
    char *e = s + strlen (s);
    while (e > s && isspace ((unsigned char) e[-1])) *--e = '\0';
    return s;
}

static void strip_comment (char *s)          // ';' or '//' to the end of the line
{
    for (char *p = s; *p; p++)
        if (*p == ';' || (p[0] == '/' && p[1] == '/')) { *p = '\0'; return; }
}

void v32s_free (V32SDoc *doc)
{
    if (doc == NULL) return;
    for (int i = 0; i < doc->nsongs; i++)
        for (int k = 0; k < V32S_MAX_CH; k++) free (doc->songs[i].ch[k].ev);
    free (doc->songs);
    free (doc);
}

typedef struct { Buf text[V32S_MAX_CH]; bool used[V32S_MAX_CH]; int line[V32S_MAX_CH]; } Block;   // line: the channel's first line

static bool finish_block (Ctx *c, V32SDoc *doc, V32SSong *sg, Block *bl, int tempo)
{
    int last = -1;
    for (int k = 0; k < V32S_MAX_CH; k++) if (bl->used[k]) last = k;
    if (last < 0) { fail (c, "'%s' has no channel lines (1: ... to %d: ...)", sg->name, V32S_MAX_CH); return false; }
    sg->nch = last + 1;
    for (int k = 0; k < sg->nch; k++) {
        V32SChannel *ch = &sg->ch[k];
        ch->loop_ev = -1;
        MMLState st = { 4, 15, 8, 0, tempo, 0, 0.25, 0.0 };
        if (doc->ninst == 0) { fail (c, "define an instrument before '%s'", sg->name); return false; }
        if (bl->used[k]) {
            int end_line = c->line;
            c->line = bl->line[k];          // an MML error names the channel's line (its first, when it goes on over several)
            bool ok = parse_mml (c, doc, ch, bl->text[k].s, &st);
            c->line = end_line;
            if (!ok) return false;
        }
        ch->frames = lround (st.t);
    }
    long longest = 0;
    for (int k = 0; k < sg->nch; k++) if (sg->ch[k].frames > longest) longest = sg->ch[k].frames;
    if (longest == 0) { fail (c, "'%s' plays nothing", sg->name); return false; }
    return true;
}

V32SDoc *v32s_parse_text (const char *text, const char *path, char *err, size_t errsz)
{
    Ctx c = { err, errsz, path, 0, false };
    V32SDoc *doc = calloc (1, sizeof *doc);
    if (doc == NULL) return NULL;
    snprintf (doc->path, sizeof doc->path, "%s", path ? path : "");
    doc->tempo = 120;
    V32SSong *cur = NULL;
    int cur_tempo = 120;
    Block bl;
    memset (&bl, 0, sizeof bl);
    const char *p = text;
    while (*p && !c.failed) {
        const char *e = strchr (p, '\n');
        size_t n = e ? (size_t) (e - p) : strlen (p);
        char *line = malloc (n + 1);
        memcpy (line, p, n);
        line[n] = '\0';
        p += n + (e ? 1 : 0);
        c.line++;
        char *s = line;
        if (trim (s)[0] == '#') { free (line); continue; }  // a comment line
        strip_comment (s);
        s = trim (s);
        if (*s == '\0') { free (line); continue; }
        char word[32] = { 0 };
        sscanf (s, "%31s", word);
        char *rest = trim (s + strlen (word));
        if (cur == NULL) {
            if (strcmp (word, "tempo") == 0) {
                doc->tempo = atoi (rest);
                if (doc->tempo < 1 || doc->tempo > 999) fail (&c, "tempo takes 1..999 BPM");
            } else if (strcmp (word, "instrument") == 0 || strcmp (word, "inst") == 0) {
                parse_instrument (&c, doc, rest);
            } else if (strcmp (word, "song") == 0 || strcmp (word, "sfx") == 0) {
                char *name = strtok (rest, " \t");
                if (name == NULL) { fail (&c, "%s needs a name", word); free (line); break; }
                if (!v32s_valid_name (name)) {
                    fail (&c, "'%s': a name is letters, digits and _, not starting with a digit", name); free (line); break;
                }
                if (v32s_find_song (doc, name) >= 0 || v32s_find_inst (doc, name) >= 0) {
                    fail (&c, "the name '%s' is used twice in this file", name); free (line); break;
                }
                doc->songs = realloc (doc->songs, sizeof (V32SSong) * (doc->nsongs + 1));
                cur = &doc->songs[doc->nsongs++];
                memset (cur, 0, sizeof *cur);
                snprintf (cur->name, sizeof cur->name, "%s", name);
                cur->is_sfx = (word[0] == 's' && word[1] == 'f');
                cur->line = c.line;
                cur_tempo = doc->tempo;
                for (char *o = strtok (NULL, " \t"); o != NULL; o = strtok (NULL, " \t")) {
                    if (strcmp (o, "loop") == 0) cur->loop = true;
                    else if (strcmp (o, "bake") == 0)
                        fail (&c, "'bake' is not a song option: bake a song with `v32tone bake` and add the VSND with --#sound");
                    else if (strncmp (o, "tempo=", 6) == 0) {
                        cur_tempo = atoi (o + 6);
                        if (cur_tempo < 1 || cur_tempo > 999) fail (&c, "tempo= takes 1..999 BPM");
                    } else fail (&c, "unknown option '%s' (loop, tempo=N)", o);
                }
                memset (&bl, 0, sizeof bl);
            } else {
                fail (&c, "expected tempo, instrument, song or sfx, not '%s'", word);
            }
        } else if (strcmp (word, "end") == 0) {
            finish_block (&c, doc, cur, &bl, cur_tempo);
            for (int k = 0; k < V32S_MAX_CH; k++) free (bl.text[k].s);
            memset (&bl, 0, sizeof bl);
            cur = NULL;
        } else {
            // channel line: "1: mml" (1..8) or "A: mml" (A..H)
            char *colon = strchr (s, ':');
            int k = -1;
            if (colon != NULL && colon - s <= 2) {
                if (isdigit ((unsigned char) s[0])) k = atoi (s) - 1;
                else if (isalpha ((unsigned char) s[0]) && colon == s + 1) k = toupper ((unsigned char) s[0]) - 'A';
            }
            if (k < 0 || k >= V32S_MAX_CH) { fail (&c, "expected a channel line ('1: ...' to '%d: ...') or 'end'", V32S_MAX_CH); free (line); break; }
            if (!bl.used[k]) bl.line[k] = c.line;
            bl.used[k] = true;
            buf_add (&bl.text[k], " ", 1);
            buf_add (&bl.text[k], colon + 1, strlen (colon + 1));
        }
        free (line);
    }
    for (int k = 0; k < V32S_MAX_CH; k++) free (bl.text[k].s);
    if (!c.failed && cur != NULL) { c.line++; fail (&c, "'%s' has no 'end'", cur->name); }
    if (!c.failed && doc->nsongs == 0 && doc->ninst == 0) fail (&c, "no instruments, songs or sfx in the file");
    if (c.failed) { v32s_free (doc); return NULL; }
    return doc;
}

V32SDoc *v32s_load (const char *path, char *err, size_t errsz)
{
    FILE *f = fopen (path, "rb");
    if (f == NULL) { snprintf (err, errsz, "%s: cannot open the tone file", path); return NULL; }
    Buf b = { 0 };
    char tmp[4096];
    size_t n;
    buf_add (&b, "", 0);
    while ((n = fread (tmp, 1, sizeof tmp, f)) > 0) buf_add (&b, tmp, n);
    fclose (f);
    V32SDoc *d = v32s_parse_text (b.s, path, err, errsz);
    free (b.s);
    return d;
}

unsigned v32s_waves_used (const V32SDoc *doc)
{
    unsigned m = 0;
    for (int i = 0; i < doc->ninst; i++) m |= 1u << doc->inst[i].wave;
    return m;
}

// ---------------------------------------------------------------------------
// Player model (the run-time player does exactly this, per frame)
// ---------------------------------------------------------------------------
typedef struct {
    const V32SChannel *ch;
    int   pos, timer, gate;       // track
    const V32SInst *in;           // voice
    int   note, stage, t, age;
    float vol, level, rel, slide;
    float speed, amp;             // what the player writes to the SPU this frame
    bool  start;                  // the note's wave starts in this frame's pv_frame
    float from;                   // the attack's first level: what still sounded, as a part of this note
    const int *tab;               // heights of the wave on the channel (NULL: not a smooth one)
    double position;              // SPU channel: position, assigned wave, volume, loop
    int   wave;
    float volume;
    bool  playing, looped;
} PVoice;

static void pv_note_on (PVoice *v, const V32SInst *in, int note, int vol)
{
    v->in = in; v->note = note; v->vol = vol / 15.0f;
    v->stage = 1; v->t = 0; v->age = 0; v->slide = 0; v->level = 0;
    v->start = true;              // what sounds on the channel goes on until then
}

// The channel at the end of a note: a smooth wave runs to the end of its period, a zero, and
// stops there by itself; any other is stopped.
static void pv_end (PVoice *v)
{
    v->stage = 0; v->start = false; v->amp = 0;
    if (v->tab) v->looped = false; else v->playing = false;
}

// How high the channel's wave is, and whether it rises there.
static float pv_height (const PVoice *v, bool *up)
{
    int   p = (int) v->position, i = p >> 2;
    float a, b;
    if (i > V32S_TAB_STEPS - 1) i = V32S_TAB_STEPS - 1;
    a = (float) v->tab[i];
    b = (float) v->tab[i + 1];
    *up = b >= a;
    return (a + (b - a) * ((float) (p - i * 4) * 0.25f)) * v->volume;
}

// Puts the channel where TAB's wave is HIGH at this frame's volume: going the same way if it can,
// else the other way. If it is nowhere as high, the volume falls only so far that its crest is;
// and when the frame would end high again, where the volume could hardly fall further, it goes a
// little faster, to the next place where the wave is low.
static void pv_place (PVoice *v, const int *tab, float high, bool up)
{
    float want = high / v->amp;
    int   other = -1, near = 0;
    float a = (float) tab[0] - want, least = fabsf (a);
    for (int i = 0; i < V32S_TAB_STEPS; i++) {
        float b = (float) tab[i + 1] - want;
        if (a * b <= 0 && a != b) {
            int p = i * 4 + (int) (4.0f * (a / (a - b)));
            if ((b > a) == up) { v->position = p; return; }
            if (other < 0) other = p;
        }
        if (fabsf (b) < least) { least = fabsf (b); near = i * 4 + 4; }
        a = b;
    }
    v->position = other >= 0 ? other : near;
    if (other < 0) {
        int end = ((int) (v->speed * 735.0f + (float) near) & 255) >> 2, crest = abs (tab[near >> 2]), n = 0;
        v->amp = v->amp * (want / (float) tab[near >> 2]);
        if (abs (tab[end]) * 2 > crest) {
            while (n < V32S_TAB_STEPS && abs (tab[(end + n) & 63]) * 3 > crest) n++;
            v->speed = v->speed + (float) (n * 4) / 735.0f;
        }
    }
}

static void pv_release (PVoice *v)
{
    if (v->stage >= 1 && v->stage <= 3) { v->rel = v->level; v->stage = 4; v->t = 0; }
}

// One frame of one voice: envelope, pitch; sets speed and amp, and the channel.
static void pv_frame (PVoice *v, const int *const tabs[V32S_WAVES], float master)
{
    const V32SInst *in = v->in;
    const int *tab;
    float high = 0;
    bool  up = true;
    if (v->stage == 0 || in == NULL) { v->amp = 0; return; }
    tab = tabs[in->wave];
    if (v->start) {
        v->from = 0;
        if (v->playing && v->tab && tab) {
            float full = in->vol * v->vol * master;
            high = pv_height (v, &up);
            if (full > 0.0001f) v->from = v->volume / full;
            if (v->from > 1.0f) v->from = 1.0f;
        }
    }
    switch (v->stage) {
        case 1:
            if (v->t >= in->a) { v->stage = 2; v->t = 0; goto decay; }
            v->level = v->from + (1.0f - v->from) * ((float) v->t / in->a);
            break;
        case 2:
        decay:
            if (v->t >= in->d) {
                v->level = in->s;
                if (in->s <= 0) { pv_end (v); return; }
                v->stage = 3;
                break;
            }
            v->level = 1.0f - (1.0f - in->s) * v->t / in->d;
            break;
        case 3:
            v->level = in->s;
            break;
        case 4:
            if (v->t >= in->r) { pv_end (v); return; }
            v->level = v->rel * (1.0f - (float) v->t / in->r);
            break;
    }
    v->t++;
    float semi = (float) ((in->fixed_note >= 0) ? in->fixed_note : v->note) + in->detune + v->slide;
    if (in->arp_n > 0) semi += in->arp[(v->age / in->arp_speed) % in->arp_n];
    if (in->vib_depth != 0 && v->age >= in->vib_delay)
        semi += in->vib_depth * sinf ((float) (2 * M_PI * in->vib_rate / V32S_FPS) * (v->age - in->vib_delay));
    v->slide += in->slide;
    v->age++;
    float a4 = 440.0f * v32s_wave_pitch_period (in->wave) / V32S_RATE;
    v->speed = powf (2.0f, (semi - 69.0f) * 0.083333336f) * a4;   // as the runtime: FMUL by 1/12, then POW
    if (v->speed > 128.0f) v->speed = 128.0f;
    v->amp = v->level * in->vol * v->vol * master;
    // A wave starts, or goes on after a large step of the volume, where it is as high as what was
    // heard last: a jump there is a click.
    if (v->start) {
        v->start = false;
        v->playing = v->looped = true;
        v->position = 0;
        v->wave = in->wave;
        v->tab = tab;
        if (tab && v->amp > 0.0001f) pv_place (v, tab, high, up);
    } else if (v->tab && v->amp > 0.0001f && fabsf (v->amp - v->volume) > V32S_STEP) {
        high = pv_height (v, &up);
        pv_place (v, v->tab, high, up);
    }
    v->volume = v->amp;
}

// Advances a track by one frame (before the voice's frame).
static void pv_track (PVoice *v, const V32SDoc *doc, bool loop)
{
    if (v->ch == NULL) return;
    if (v->gate > 0 && --v->gate == 0) pv_release (v);
    while (v->ch != NULL && v->timer == 0) {
        if (v->pos >= v->ch->n) {
            if (loop) v->pos = v->ch->loop_ev >= 0 ? v->ch->loop_ev : 0;
            else { v->ch = NULL; pv_release (v); break; }      // the track ends: so does its note
            if (v->pos >= v->ch->n) { v->ch = NULL; pv_release (v); break; }
        }
        const V32SEvent *e = &v->ch->ev[v->pos++];
        if (e->note == 0) pv_release (v);
        else { pv_note_on (v, &doc->inst[e->inst], e->note, e->vol); v->gate = e->gate < e->dur ? e->gate : 0; }
        v->timer = e->dur;
    }
    if (v->timer > 0) v->timer--;
}

// The mix is the DesktopEmulator's (V32SPU.cpp, also modelled in SYStoV32's
// v32spu_model.c): each output sample starts at 0 and adds, channel by channel,
// volume x sample into an int16 that wraps; Position += Speed (a double); a
// looping sound wraps once Position passes LoopEnd.
long v32s_render_wraps;    // samples of the last render where the mix left int16 (a click)

long v32s_render (const V32SDoc *doc, int song, int loops, float **out, long *loop_start)
{
    v32s_render_wraps = 0;
    const V32SSong *sg = &doc->songs[song];
    PVoice v[V32S_MAX_CH];
    memset (v, 0, sizeof v);
    long longest = 0;
    for (int k = 0; k < sg->nch; k++) {
        v[k].ch = sg->ch[k].n > 0 ? &sg->ch[k] : NULL;
        if (sg->ch[k].frames > longest) longest = sg->ch[k].frames;
    }
    if (loops < 1) loops = 1;
    long frames = sg->loop ? longest * loops : longest + 240;      // a one-shot gets 4 s of tail
    int  spf = V32S_RATE / V32S_FPS;
    float *buf = calloc ((size_t) frames * spf * 2 + 2, sizeof (float));
    int16_t *wt[V32S_WAVES] = { 0 };
    float tmp[8200];
    int   heights[V32S_WAVES][V32S_TAB_STEPS + 1];
    const int *tabs[V32S_WAVES];
    for (int w = 0; w < V32S_WAVES; w++) {
        tabs[w] = v32s_wave_table (w, heights[w]) ? heights[w] : NULL;
        int n = v32s_wave_length (w);
        wt[w] = malloc (sizeof (int16_t) * n);
        wave_fill_stored (w, tmp);
        for (int i = 0; i < n; i++) wt[w][i] = (int16_t) lrintf (tmp[i] * V32S_PEAK);
    }
    long last_sound = 0;
    for (long f = 0; f < frames; f++) {
        bool any = false, tracks = false;
        for (int k = 0; k < sg->nch; k++) {
            pv_track (&v[k], doc, sg->loop);
            pv_frame (&v[k], tabs, 1.0f);
            if (v[k].stage != 0 || v[k].playing) any = true;
            if (v[k].ch) tracks = true;
        }
        for (int i = 0; i < spf; i++) {
            int16_t acc = 0;
            for (int k = 0; k < sg->nch; k++) {
                if (!v[k].playing) continue;
                int w = v[k].wave, per = v32s_wave_period (w);
                float t = (float) acc + v[k].volume * (float) wt[w][(int) v[k].position];
                if (t > 32767.0f || t < -32768.0f) v32s_render_wraps++;
                acc = (int16_t) (int32_t) t;
                double prev = v[k].position;
                v[k].position += v[k].speed;
                if (v[k].looped && prev <= per && v[k].position > per) v[k].position = fmod (v[k].position, (double) per);
                if (v[k].position > per) v[k].playing = false;
            }
            buf[(f * spf + i) * 2] = buf[(f * spf + i) * 2 + 1] = acc / 32768.0f;
        }
        if (any) last_sound = f + 1;
        if (!sg->loop && !tracks && !any) break;
    }
    if (!sg->loop) frames = last_sound;
    for (int w = 0; w < V32S_WAVES; w++) free (wt[w]);
    *out = buf;
    if (loop_start) *loop_start = sg->loop ? 0 : -1;
    return frames * spf;
}

static int16_t clip16 (float x)
{
    float v = x * 32768.0f;
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t) lrintf (v);
}

bool v32s_write_wav (const char *path, const float *st, long n)
{
    FILE *f = fopen (path, "wb");
    if (f == NULL) return false;
    uint32_t data = (uint32_t) n * 4;
    unsigned char h[44];
    memcpy (h, "RIFF", 4);
    uint32_t v = 36 + data;           memcpy (h + 4, &v, 4);
    memcpy (h + 8, "WAVEfmt ", 8);
    v = 16;                           memcpy (h + 16, &v, 4);
    uint16_t s = 1;                   memcpy (h + 20, &s, 2);
    s = 2;                            memcpy (h + 22, &s, 2);
    v = V32S_RATE;                    memcpy (h + 24, &v, 4);
    v = V32S_RATE * 4;                memcpy (h + 28, &v, 4);
    s = 4;                            memcpy (h + 32, &s, 2);
    s = 16;                           memcpy (h + 34, &s, 2);
    memcpy (h + 36, "data", 4);
    memcpy (h + 40, &data, 4);
    fwrite (h, 1, 44, f);
    for (long i = 0; i < n * 2; i++) { int16_t x = clip16 (st[i]); fwrite (&x, 2, 1, f); }
    return fclose (f) == 0;
}

bool v32s_write_vsnd (const char *path, const float *st, long n)
{
    int16_t *l = malloc (sizeof (int16_t) * (n + 1)), *r = malloc (sizeof (int16_t) * (n + 1));
    if (l == NULL || r == NULL) { free (l); free (r); return false; }
    for (long i = 0; i < n; i++) { l[i] = clip16 (st[i * 2]); r[i] = clip16 (st[i * 2 + 1]); }
    bool ok = write_vsnd_samples (path, l, r, n);
    free (l); free (r);
    return ok;
}

// ---------------------------------------------------------------------------
// ROM tables
// ---------------------------------------------------------------------------
// _LABEL_WAVE: for every smooth wave of WAVES (a bit each), its heights.
void v32s_emit_wave_tables (FILE *f, unsigned waves, const char *label)
{
    int tab[V32S_TAB_STEPS + 1];
    for (int w = 0; w < V32S_WAVES; w++) {
        if (!(waves & (1u << w)) || !v32s_wave_table (w, tab)) continue;
        fprintf (f, "%s_%s:", label, v32s_wave_name (w));
        for (int i = 0; i <= V32S_TAB_STEPS; i++) fprintf (f, "%s%d", i % 13 ? ", " : "\n    integer ", tab[i]);
        fprintf (f, "\n");
    }
}

// tables: the label of v32s_emit_wave_tables; word 19 is the address of the wave's (0: none)
void v32s_emit_instruments (FILE *f, const V32SDoc *doc, const int wave_sound[V32S_WAVES], const char *tables)
{
    for (int i = 0; i < doc->ninst; i++) {
        const V32SInst *in = &doc->inst[i];
        fprintf (f, "    ;; instrument %s (%s, line %d)\n", in->name, v32s_wave_name (in->wave), in->line);
        fprintf (f, "    integer %d\n", wave_sound[in->wave]);
        fprintf (f, "    float %.7f\n", in->vol);
        fprintf (f, "    integer %d, %d\n", in->a, in->d);
        fprintf (f, "    float %.7f\n", in->s);
        fprintf (f, "    integer %d\n", in->r);
        fprintf (f, "    float %.7f, %.7f\n", in->vib_depth, (float) (2 * M_PI * in->vib_rate / V32S_FPS));
        fprintf (f, "    integer %d\n", in->vib_delay);
        fprintf (f, "    float %.7f\n", in->slide);
        fprintf (f, "    integer %d, %d, %d, %d, %d, %d, %d\n", in->fixed_note, in->arp_n,
                 in->arp_speed < 1 ? 1 : in->arp_speed, in->arp[0], in->arp[1], in->arp[2], in->arp[3]);
        fprintf (f, "    float %.7f, %.7f\n", in->detune, 440.0f * v32s_wave_pitch_period (in->wave) / V32S_RATE);
        if (wave_smooth (in->wave)) fprintf (f, "    pointer %s_%s\n", tables, v32s_wave_name (in->wave));
        else                        fprintf (f, "    integer 0\n");
    }
}

// song record: nch, loop, then (start, end, loop) per channel (0: no track);
// then the events of each channel. Addresses use `pointer`, the rest `integer`.
void v32s_emit_song (FILE *f, const V32SDoc *doc, int s, int inst_base, const char *label)
{
    const V32SSong *sg = &doc->songs[s];
    fprintf (f, "%s: ;; %s %s (%s line %d)\n", label, sg->is_sfx ? "sfx" : "song", sg->name, doc->path, sg->line);
    fprintf (f, "    integer %d, %d\n", sg->nch, sg->loop ? 1 : 0);
    for (int k = 0; k < sg->nch; k++) {
        const V32SChannel *ch = &sg->ch[k];
        if (ch->n == 0) { fprintf (f, "    integer 0, 0, 0\n"); continue; }
        fprintf (f, "    pointer %s_c%d\n    pointer %s_c%d_end\n", label, k, label, k);
        if (sg->loop) fprintf (f, "    pointer %s_c%d_loop\n", label, k);
        else          fprintf (f, "    integer 0\n");
    }
    for (int k = 0; k < sg->nch; k++) {
        const V32SChannel *ch = &sg->ch[k];
        if (ch->n == 0) continue;
        int lp = ch->loop_ev >= 0 ? ch->loop_ev : 0;
        fprintf (f, "%s_c%d:\n", label, k);
        for (int i = 0; i < ch->n; i++) {
            const V32SEvent *e = &ch->ev[i];
            if (i == lp && sg->loop) fprintf (f, "%s_c%d_loop:\n", label, k);
            unsigned w0 = (unsigned) e->note | ((unsigned) (e->inst + inst_base) << 8) | ((unsigned) e->vol << 16);
            int gate = e->note == 0 ? 0 : (e->gate >= e->dur ? 0 : e->gate);
            unsigned w1 = (unsigned) (e->dur > 65535 ? 65535 : e->dur) | ((unsigned) gate << 16);
            fprintf (f, "    integer 0x%.8X, 0x%.8X\n", w0, w1);
        }
        if (lp >= ch->n && sg->loop) fprintf (f, "%s_c%d_loop:\n", label, k);
        fprintf (f, "%s_c%d_end:\n", label, k);
    }
}

// ---------------------------------------------------------------------------
// C bank (v32cc, v32c++, V32BASIC): one int array per .tone file
// ---------------------------------------------------------------------------
// Layout, in words (offsets, not addresses, so the array is plain C data):
//   bank:   0 format (1)  1 instrument count  2 offset of instrument 0
//   instrument (V32S_C_INST words, as the v32lua ROM record): 0 sound id
//     1 volume f  2 attack  3 decay  4 sustain f  5 release  6 vibrato depth f
//     7 vibrato rate f (radians/frame)  8 vibrato delay  9 slide f
//     10 fixed note  11 arp count  12 arp frames/step  13-16 arp offsets
//     17 detune f  18 speed of A4 f  19 loop end of the wave (samples - 1), and
//     << 16 where the wave's heights are, from this instrument (0: none)
//   heights of the smooth waves in use: V32S_TAB_STEPS + 1 words each
//   cue (song or sfx): 0 its offset in the bank  1 channels  2 loop (0/1)
//     then per channel: start, end, loop point (offsets from the cue; 0 0 0:
//     no track; loop point 0: none), then the events (2 words, as v32lua's,
//     with the instrument's index in this bank).
// f: a float's bit pattern, as a signed decimal (C has no float in an int).
static int f2w (float x)
{
    if (x == 0.0f) x = 0.0f;              // -0.0: 0
    int32_t w;
    memcpy (&w, &x, 4);
    return w;
}

typedef struct { int *w; int n, cap; } WordBuf;

static void wb_put (WordBuf *b, int w)
{
    if (b->n == b->cap) { b->cap = b->cap ? b->cap * 2 : 1024; b->w = realloc (b->w, sizeof (int) * b->cap); }
    b->w[b->n++] = w;
}

typedef struct { char *s; size_t n, cap; } TextBuf;

static void tb_printf (TextBuf *t, const char *fmt, ...)
{
    va_list ap;
    va_start (ap, fmt);
    int need = vsnprintf (NULL, 0, fmt, ap);
    va_end (ap);
    if (need < 0) return;
    if (t->n + (size_t) need + 1 > t->cap) {
        size_t cap = t->cap ? t->cap : 4096;
        while (t->n + (size_t) need + 1 > cap) cap *= 2;
        char *p = realloc (t->s, cap);
        if (p == NULL) return;
        t->s = p; t->cap = cap;
    }
    va_start (ap, fmt);
    vsnprintf (t->s + t->n, t->cap - t->n, fmt, ap);
    va_end (ap);
    t->n += (size_t) need;
}

// The bank's words (layout above), with where each instrument and cue starts.
static bool bank_words (const V32SDoc *doc, const int wave_sound[V32S_WAVES], WordBuf *out, int **inst_atp, int **cue_atp)
{
    WordBuf b = { 0 };
    int *inst_at = calloc (doc->ninst + 1, sizeof (int));
    int *cue_at  = calloc (doc->nsongs + 1, sizeof (int));
    if (inst_at == NULL || cue_at == NULL) { free (inst_at); free (cue_at); return false; }
    wb_put (&b, 1);
    wb_put (&b, doc->ninst);
    wb_put (&b, 3);
    int tab[V32S_TAB_STEPS + 1], tab_at[V32S_WAVES] = { 0 }, end = 3 + doc->ninst * V32S_C_INST;
    for (int w = 0; w < V32S_WAVES; w++)
        if ((v32s_waves_used (doc) & (1u << w)) && wave_smooth (w)) { tab_at[w] = end; end += V32S_TAB_STEPS + 1; }
    for (int i = 0; i < doc->ninst; i++) {
        const V32SInst *in = &doc->inst[i];
        inst_at[i] = b.n;
        wb_put (&b, wave_sound[in->wave]);
        wb_put (&b, f2w (in->vol));
        wb_put (&b, in->a);
        wb_put (&b, in->d);
        wb_put (&b, f2w (in->s));
        wb_put (&b, in->r);
        wb_put (&b, f2w (in->vib_depth));
        wb_put (&b, f2w ((float) (2 * M_PI * in->vib_rate / V32S_FPS)));
        wb_put (&b, in->vib_delay);
        wb_put (&b, f2w (in->slide));
        wb_put (&b, in->fixed_note);
        wb_put (&b, in->arp_n);
        wb_put (&b, in->arp_speed < 1 ? 1 : in->arp_speed);
        for (int k = 0; k < 4; k++) wb_put (&b, in->arp[k]);
        wb_put (&b, f2w (in->detune));
        wb_put (&b, f2w (440.0f * v32s_wave_pitch_period (in->wave) / V32S_RATE));
        wb_put (&b, (v32s_wave_length (in->wave) - 1) | (tab_at[in->wave] ? (tab_at[in->wave] - inst_at[i]) << 16 : 0));
    }
    for (int w = 0; w < V32S_WAVES; w++) {
        if (!tab_at[w] || !v32s_wave_table (w, tab)) continue;
        for (int i = 0; i <= V32S_TAB_STEPS; i++) wb_put (&b, tab[i]);
    }
    for (int s = 0; s < doc->nsongs; s++) {
        const V32SSong *sg = &doc->songs[s];
        int at = cue_at[s] = b.n;
        wb_put (&b, at);
        wb_put (&b, sg->nch);
        wb_put (&b, sg->loop ? 1 : 0);
        int triples = b.n;
        for (int k = 0; k < sg->nch * 3; k++) wb_put (&b, 0);
        for (int k = 0; k < sg->nch; k++) {
            const V32SChannel *ch = &sg->ch[k];
            if (ch->n == 0) continue;
            int lp = ch->loop_ev >= 0 ? ch->loop_ev : 0;
            b.w[triples + k * 3] = b.n - at;
            if (sg->loop) b.w[triples + k * 3 + 2] = b.n + lp * 2 - at;
            for (int i = 0; i < ch->n; i++) {
                const V32SEvent *e = &ch->ev[i];
                int gate = e->note == 0 ? 0 : (e->gate >= e->dur ? 0 : e->gate);
                wb_put (&b, e->note | (e->inst << 8) | (e->vol << 16));
                wb_put (&b, (e->dur > 65535 ? 65535 : e->dur) | (gate << 16));
            }
            b.w[triples + k * 3 + 1] = b.n - at;
        }
    }
    *out = b;
    *inst_atp = inst_at;
    *cue_atp = cue_at;
    return true;
}

char *v32s_c_bank (const V32SDoc *doc, const char *name, const int wave_sound[V32S_WAVES], const char *array_attr)
{
    WordBuf b = { 0 };
    TextBuf t = { 0 };
    int *inst_at, *cue_at;
    if (!bank_words (doc, wave_sound, &b, &inst_at, &cue_at)) return NULL;
    tb_printf (&t, "/* V32SYNTH bank %s: %s (%d instruments, %d songs and sfx, %d words) */\n",
             name, doc->path, doc->ninst, doc->nsongs, b.n);
    tb_printf (&t, "const int v32synth_bank_%s[%d]%s%s = {", name, b.n, array_attr && *array_attr ? " " : "",
             array_attr ? array_attr : "");
    for (int i = 0; i < b.n; i++) {
        if (i % 12 == 0) tb_printf (&t, "\n   ");
        tb_printf (&t, " %d%s", b.w[i], i + 1 < b.n ? "," : "");
    }
    tb_printf (&t, "\n};\n");
    for (int i = 0; i < doc->ninst; i++)
        tb_printf (&t, "#define %s_%s (v32synth_bank_%s + %d)\n", name, doc->inst[i].name, name, inst_at[i]);
    for (int s = 0; s < doc->nsongs; s++)
        tb_printf (&t, "#define %s_%s (v32synth_bank_%s + %d)\n", name, doc->songs[s].name, name, cue_at[s]);
    free (b.w);
    free (inst_at);
    free (cue_at);
    return t.s;
}

// The bank for an assembly program (v32as %tone): the same words, labelled
// _v32synth_bank_NAME, with a label _NAME_member where each instrument, song
// and sfx starts (Vircon32 labels start with _), so the program can name them
// before or after this point.
char *v32s_asm_bank (const V32SDoc *doc, const char *name, const int wave_sound[V32S_WAVES])
{
    WordBuf b = { 0 };
    TextBuf t = { 0 };
    int *inst_at, *cue_at;
    int col = 0;
    if (!bank_words (doc, wave_sound, &b, &inst_at, &cue_at)) return NULL;
    tb_printf (&t, "; V32SYNTH bank %s: %s (%d instruments, %d songs and sfx, %d words)\n",
               name, doc->path, doc->ninst, doc->nsongs, b.n);
    tb_printf (&t, "_v32synth_bank_%s:", name);
    for (int i = 0; i < b.n; i++) {
        const char *label = NULL;
        for (int k = 0; k < doc->ninst && !label; k++) if (inst_at[k] == i) label = doc->inst[k].name;
        for (int k = 0; k < doc->nsongs && !label; k++) if (cue_at[k] == i) label = doc->songs[k].name;
        if (label) { tb_printf (&t, "\n_%s_%s:", name, label); col = 0; }
        if (col % 12 == 0) tb_printf (&t, "\n    integer %d", b.w[i]);
        else tb_printf (&t, ", %d", b.w[i]);
        col++;
    }
    tb_printf (&t, "\n");
    free (b.w);
    free (inst_at);
    free (cue_at);
    return t.s;
}

// The same wave as a 16-bit stereo WAV, for tools whose cartridge sounds are
// converted by wav2vircon (packrom gets no loop points from a WAV: the C
// player sets them at each note-on). A file that already holds exactly these
// bytes is left alone, so a build does not see it as changed.
bool v32s_write_wave_wav (int w, const char *path)
{
    int n = v32s_wave_length (w);
    size_t len = 44 + (size_t) n * 4;
    unsigned char *buf = malloc (len);
    float *t = malloc (sizeof (float) * n);
    if (buf == NULL || t == NULL) { free (buf); free (t); return false; }
    uint32_t data = (uint32_t) n * 4;
#define PUT32(o, v) do { uint32_t x_ = (v); buf[o] = x_ & 255; buf[(o)+1] = (x_ >> 8) & 255; \
                         buf[(o)+2] = (x_ >> 16) & 255; buf[(o)+3] = (x_ >> 24) & 255; } while (0)
#define PUT16(o, v) do { unsigned x_ = (v); buf[o] = x_ & 255; buf[(o)+1] = (x_ >> 8) & 255; } while (0)
    memcpy (buf, "RIFF", 4);  PUT32 (4, 36 + data);
    memcpy (buf + 8, "WAVEfmt ", 8);  PUT32 (16, 16);
    PUT16 (20, 1);  PUT16 (22, 2);  PUT32 (24, V32S_RATE);  PUT32 (28, V32S_RATE * 4);
    PUT16 (32, 4);  PUT16 (34, 16);
    memcpy (buf + 36, "data", 4);  PUT32 (40, data);
    wave_fill_stored (w, t);
    for (int i = 0; i < n; i++) {
        int16_t v = (int16_t) lrintf (t[i] * V32S_PEAK);
        PUT16 (44 + i * 4, (uint16_t) v);
        PUT16 (46 + i * 4, (uint16_t) v);
    }
#undef PUT32
#undef PUT16
    free (t);
    bool same = false;
    FILE *in = fopen (path, "rb");
    if (in != NULL) {
        unsigned char *old = malloc (len + 1);
        same = old != NULL && fread (old, 1, len + 1, in) == len && memcmp (old, buf, len) == 0;
        free (old);
        fclose (in);
    }
    bool ok = true;
    if (!same) {
        FILE *f = fopen (path, "wb");
        ok = f != NULL && fwrite (buf, 1, len, f) == len;
        if (f != NULL && fclose (f) != 0) ok = false;
    }
    free (buf);
    return ok;
}

// ---------------------------------------------------------------------------
// MIDI import
// ---------------------------------------------------------------------------
typedef struct { long t0, t1; int note, vel, chan, prog; } MNote;
typedef struct { long tick; double us_per_q; } MTempo;

static uint32_t be32 (const unsigned char *p) { return (uint32_t) p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static uint32_t varlen (const unsigned char **p, const unsigned char *end)
{
    uint32_t v = 0;
    while (*p < end) { unsigned char b = *(*p)++; v = (v << 7) | (b & 0x7F); if (!(b & 0x80)) break; }
    return v;
}

static int cmp_note (const void *a, const void *b)
{
    const MNote *x = a, *y = b;
    if (x->t0 != y->t0) return x->t0 < y->t0 ? -1 : 1;
    return y->note - x->note;               // higher first: the melody gets the first line
}

// GM program -> a starting instrument (the user edits the .tone afterwards)
static const char *gm_family (int prog, int chan)
{
    if (chan == 9) return NULL;
    if (prog >= 32 && prog < 40) return "bass";
    if (prog >= 40 && prog < 56) return "strings";
    if (prog >= 56 && prog < 80) return "lead";
    if (prog >= 80 && prog < 88) return "lead";
    if (prog >= 88 && prog < 96) return "pad";
    if (prog < 8)                return "keys";
    return "lead";
}

static const char *gm_drum (int note)
{
    if (note == 35 || note == 36) return "kick";
    if (note == 38 || note == 40 || note == 37 || note == 39) return "snare";
    if (note == 42 || note == 44 || note == 46 || note == 49 || note == 51 || note == 57) return "hat";
    return "tom";
}

// Writes `units` (of 1/grid whole notes) as MML lengths: "c4&c16" or "r4 r16".
static int emit_len (FILE *out, int units, int grid, const char *tok, const char *join)
{
    static const int lens[] = { 1, 2, 4, 8, 16, 32, 64 };
    int col = 0;
    bool first = true;
    while (units > 0) {
        int best = 0, bestlen = 0, dotted = 0;
        for (int q = 0; q < 7; q++) {
            if (grid % lens[q] != 0) continue;
            int u = grid / lens[q];
            if (u <= units && u > best) { best = u; bestlen = lens[q]; dotted = 0; }
            if (u % 2 == 0 && u + u / 2 <= units && u + u / 2 > best) { best = u + u / 2; bestlen = lens[q]; dotted = 1; }
        }
        if (best == 0) break;
        col += fprintf (out, "%s%s%d%s", first ? "" : join, tok, bestlen, dotted ? "." : "");
        first = false;
        units -= best;
    }
    return col;
}

// path only names the file in messages and in the "imported from" comment
bool v32s_midi_data_to_tone (const unsigned char *d, long sz, const char *path, FILE *out, int grid, int maxch,
                             char *err, size_t errsz)
{
    if (sz < 14 || memcmp (d, "MThd", 4) != 0) { snprintf (err, errsz, "%s: not a Standard MIDI File", path); return false; }
    int ntrk = d[10] << 8 | d[11], div = d[12] << 8 | d[13];
    if (div & 0x8000) { snprintf (err, errsz, "%s: SMPTE time division is not supported", path); return false; }
    MNote *notes = NULL; int nn = 0, cn = 0;
    MTempo tempos[256]; int nt = 0;
    long pos = 8 + be32 (d + 4);
    for (int t = 0; t < ntrk && pos + 8 <= sz; t++) {
        if (memcmp (d + pos, "MTrk", 4) != 0) break;
        long len = be32 (d + pos + 4);
        const unsigned char *p = d + pos + 8, *end = p + len;
        if (end > d + sz) end = d + sz;
        long tick = 0;
        int run = 0, prog[16] = { 0 };
        long on_t[16][128]; int on_v[16][128];
        for (int a = 0; a < 16; a++) for (int b = 0; b < 128; b++) on_t[a][b] = -1;
        while (p < end) {
            tick += varlen (&p, end);
            if (p >= end) break;
            int st = *p;
            if (st & 0x80) p++; else st = run;
            if (st == 0xFF) {
                if (p >= end) break;
                int type = *p++;
                uint32_t l = varlen (&p, end);
                if (type == 0x51 && l == 3 && nt < 256) { tempos[nt].tick = tick; tempos[nt].us_per_q = p[0] << 16 | p[1] << 8 | p[2]; nt++; }
                p += l;
                continue;
            }
            if (st == 0xF0 || st == 0xF7) { uint32_t l = varlen (&p, end); p += l; continue; }
            run = st;
            int ty = st & 0xF0, chn = st & 0x0F;
            int a = (p < end) ? *p++ : 0, b = 0;
            if (ty != 0xC0 && ty != 0xD0) b = (p < end) ? *p++ : 0;
            if (ty == 0xC0) prog[chn] = a;
            if (ty == 0x90 && b > 0) {
                if (on_t[chn][a] >= 0) goto off;
                on_t[chn][a] = tick; on_v[chn][a] = b;
            } else if (ty == 0x80 || (ty == 0x90 && b == 0)) {
            off:
                if (on_t[chn][a] >= 0) {
                    if (nn == cn) { cn = cn ? cn * 2 : 256; notes = realloc (notes, sizeof (MNote) * cn); }
                    notes[nn++] = (MNote) { on_t[chn][a], tick, a, on_v[chn][a], chn, prog[chn] };
                    on_t[chn][a] = -1;
                    if (ty == 0x90 && b > 0) { on_t[chn][a] = tick; on_v[chn][a] = b; }
                }
            }
        }
        pos += 8 + len;
    }
    if (nn == 0) { free (notes); snprintf (err, errsz, "%s: no notes", path); return false; }
    double bpm = (nt > 0) ? 60000000.0 / tempos[0].us_per_q : 120.0;
    int tempo = (int) lround (bpm);
    if (nt > 1) fprintf (out, "# note: the file changes tempo %d times; this uses the first, %d BPM\n", nt - 1, tempo);
    // quantize to the grid: ticks per grid unit = div * 4 / grid
    double tpu = div * 4.0 / grid;
    for (int i = 0; i < nn; i++) {
        notes[i].t0 = lround (notes[i].t0 / tpu);
        notes[i].t1 = lround (notes[i].t1 / tpu);
        if (notes[i].t1 <= notes[i].t0) notes[i].t1 = notes[i].t0 + 1;
    }
    qsort (notes, nn, sizeof (MNote), cmp_note);
    // lines: greedy, each a monophonic voice; drums on their own lines
    long line_end[V32S_MAX_CH]; int line_chan[V32S_MAX_CH];
    int  nlines = 0, dropped = 0;
    int *line_of = malloc (sizeof (int) * nn);
    for (int i = 0; i < nn; i++) {
        int best = -1;
        for (int k = 0; k < nlines; k++)
            if (line_end[k] <= notes[i].t0 && line_chan[k] == notes[i].chan) { best = k; break; }
        if (best < 0 && nlines < maxch) { best = nlines++; line_chan[best] = notes[i].chan; }
        if (best < 0) {
            for (int k = 0; k < nlines; k++) if (line_end[k] <= notes[i].t0) { best = k; line_chan[k] = notes[i].chan; break; }
        }
        line_of[i] = best;
        if (best < 0) { dropped++; continue; }
        line_end[best] = notes[i].t1;
    }
    fprintf (out, "# imported from %s: %d notes, %d lines%s; quantized to 1/%d notes\n", path, nn - dropped, nlines,
             dropped ? " (overlapping notes beyond the lines were dropped)" : "", grid);
    if (dropped) fprintf (out, "# %d notes dropped (more than %d at once)\n", dropped, maxch);
    fprintf (out, "tempo %d\n\n", tempo);
    fprintf (out, "instrument lead    wave=pulse25  vol=0.35 adsr=1,8,0.6,8 vibrato=0.12,5.5,18\n");
    fprintf (out, "instrument keys    wave=square   vol=0.30 adsr=0,12,0.4,8\n");
    fprintf (out, "instrument strings wave=saw      vol=0.25 adsr=6,0,1,12 vibrato=0.08,5,20\n");
    fprintf (out, "instrument pad     wave=triangle vol=0.35 adsr=10,0,1,20\n");
    fprintf (out, "instrument bass    wave=nestri   vol=0.55 adsr=0,0,1,3\n");
    fprintf (out, "instrument kick    wave=sine     vol=0.70 adsr=0,10,0,0 slide=-1.6 pitch=c3\n");
    fprintf (out, "instrument snare   wave=noise    vol=0.40 adsr=0,9,0,0 pitch=c6\n");
    fprintf (out, "instrument hat     wave=noise    vol=0.18 adsr=0,3,0,0 pitch=c8\n");
    fprintf (out, "instrument tom     wave=triangle vol=0.50 adsr=0,10,0,0 slide=-0.6 pitch=g3\n\n");
    // Every line runs to the same end (whole bars), or the lines would drift
    // apart each time the song loops.
    long song_end = 0;
    for (int i = 0; i < nn; i++) if (line_of[i] >= 0 && notes[i].t1 > song_end) song_end = notes[i].t1;
    song_end = (song_end + grid - 1) / grid * grid;
    // A line still on the default (piano) sound gets a guess from its range:
    // low lines are bass, the highest line is the lead.
    const char *line_inst[V32S_MAX_CH] = { 0 };
    {
        double avg[V32S_MAX_CH] = { 0 }; int cnt[V32S_MAX_CH] = { 0 }, top = -1;
        for (int i = 0; i < nn; i++) {
            int k = line_of[i];
            if (k < 0 || notes[i].chan == 9) continue;
            avg[k] += notes[i].note; cnt[k]++;
        }
        for (int k = 0; k < nlines; k++) {
            if (cnt[k] == 0) continue;
            avg[k] /= cnt[k];
            if (avg[k] < 48.0) line_inst[k] = "bass";
            else if (top < 0 || avg[k] > avg[top]) top = k;
        }
        if (top >= 0) line_inst[top] = "lead";
    }
    fprintf (out, "song main loop\n");
    for (int k = 0; k < nlines; k++) {
        long t = 0;
        int col = fprintf (out, "  %d: ", k + 1);
        const char *cur_inst = "";
        int cur_oct = -100, cur_vol = -1;
        for (int i = 0; i < nn; i++) {
            if (line_of[i] != k) continue;
            MNote *m = &notes[i];
            if (m->t0 > t) { col += emit_len (out, (int) (m->t0 - t), grid, "r", " "); col += fprintf (out, " "); }
            const char *in = (m->chan == 9) ? gm_drum (m->note) : gm_family (m->prog, m->chan);
            if (m->chan != 9 && strcmp (in, "keys") == 0 && line_inst[k] != NULL) in = line_inst[k];
            if (strcmp (in, cur_inst) != 0) { col += fprintf (out, "@%s ", in); cur_inst = in; }
            int vol = (m->vel * 15 + 63) / 127;
            if (vol != cur_vol) { col += fprintf (out, "v%d ", vol); cur_vol = vol; }
            static const char *nm[12] = { "c", "c+", "d", "d+", "e", "f", "f+", "g", "g+", "a", "a+", "b" };
            int oct = m->note / 12 - 1;
            if (oct != cur_oct) { col += fprintf (out, "o%d ", oct < 0 ? 0 : oct); cur_oct = oct; }
            col += emit_len (out, (int) (m->t1 - m->t0), grid, nm[m->note % 12], "&");
            col += fprintf (out, " ");
            t = m->t1;
            if (col > 100) { fprintf (out, "\n  %d: ", k + 1); col = 5; }
        }
        if (song_end > t) emit_len (out, (int) (song_end - t), grid, "r", " ");
        fprintf (out, "\n");
    }
    fprintf (out, "end\n");
    free (line_of);
    free (notes);
    return true;
}

bool v32s_midi_to_tone (const char *path, FILE *out, int grid, int maxch, char *err, size_t errsz)
{
    FILE *f = fopen (path, "rb");
    if (f == NULL) { snprintf (err, errsz, "%s: cannot open", path); return false; }
    fseek (f, 0, SEEK_END);
    long sz = ftell (f);
    fseek (f, 0, SEEK_SET);
    unsigned char *d = malloc (sz > 0 ? sz : 1);
    if (d == NULL || fread (d, 1, sz, f) != (size_t) sz) {
        fclose (f); free (d); snprintf (err, errsz, "%s: read error", path); return false;
    }
    fclose (f);
    bool ok = v32s_midi_data_to_tone (d, sz, path, out, grid, maxch, err, errsz);
    free (d);
    return ok;
}
