// ============================================================================
//  v32synth.h -- V32SYNTH: tone files (.tone) for Vircon32, version 1
//
//  The tool-neutral core of V32SYNTH (doc/V32SYNTH.md): it reads .tone files
//  (instruments + MML songs and sound effects), imports Standard MIDI Files
//  into .tone text, writes the wavetable sounds (VSND), renders songs offline
//  (preview WAV, or a baked VSND) and prints the ROM tables the run-time
//  player reads. It uses only the C standard library and knows nothing of
//  the compiler that includes it, so every v32 front end can carry the same
//  two files (v32synth.h, v32synth.c) unchanged. Errors go to a caller's
//  buffer; nothing here exits.
// ============================================================================
#ifndef V32SYNTH_H
#define V32SYNTH_H

#include <stdio.h>
#include <stdbool.h>

#define V32S_VERSION        1
#define V32S_RATE           44100
#define V32S_FPS            60
#define V32S_MAX_INST       64      // instruments per program (all tone files)
#define V32S_MAX_CH         8       // channels per song or sound effect
#define V32S_NAME           32
#define V32S_INST_WORDS     20      // words per instrument record in ROM
#define V32S_PEAK           8000    // wavetable peak (16-bit), the mix's headroom
#define V32S_TAB_STEPS      64      // places of a period whose heights the player knows
#define V32S_STEP           0.03f   // a larger step of a voice's volume in one frame is hidden

// Waveforms. The order is the ROM order of the wave table (doc/V32SYNTH.md).
typedef enum {
    V32S_SINE, V32S_TRIANGLE, V32S_NESTRI, V32S_SAW, V32S_SQUARE,
    V32S_PULSE25, V32S_PULSE12, V32S_NOISE, V32S_PNOISE,
    // Soft waves: a few harmonics each, so nothing above the note's 14th.
    // New waves go at the end: the numbers are in no file, but keep the order.
    V32S_EPIANO, V32S_ORGAN, V32S_STRINGS, V32S_REED, V32S_FLUTE, V32S_BRASS, V32S_MARIMBA, V32S_CHOIR,
    V32S_WAVES
} V32SWave;

typedef struct {
    char  name[V32S_NAME];
    int   wave;               // V32SWave
    float vol;                // 0..1
    int   a, d;               // attack, decay (frames)
    float s;                  // sustain level 0..1 (0: the note ends after the decay)
    int   r;                  // release (frames)
    float vib_depth;          // semitones
    float vib_rate;           // Hz
    int   vib_delay;          // frames
    float slide;              // semitones per frame
    int   fixed_note;         // -1, or the MIDI note every note plays at (drums)
    int   arp_n;              // 0..4
    int   arp[4];             // semitone offsets
    int   arp_speed;          // frames per arpeggio step
    float detune;             // semitones
    int   line;               // where it was defined
} V32SInst;

typedef struct {
    int note;                 // 0 = rest, else MIDI 1..127
    int inst;                 // index in the document's instrument list
    int vol;                  // 0..15
    int dur;                  // frames until the next event (>= 1)
    int gate;                 // frames the note is held (<= dur)
} V32SEvent;

typedef struct {
    V32SEvent *ev;
    int        n, cap;
    int        loop_ev;       // event index the channel loops to (-1: from the start)
    long       frames;        // total length in frames
} V32SChannel;

typedef struct {
    char        name[V32S_NAME];
    bool        is_sfx;
    bool        loop;
    int         nch;
    V32SChannel ch[V32S_MAX_CH];
    int         line;
} V32SSong;

typedef struct {
    char      path[512];
    V32SInst  inst[V32S_MAX_INST];
    int       ninst;
    V32SSong *songs;
    int       nsongs;
    int       tempo;          // file default tempo (BPM)
} V32SDoc;

// Wavetables: samples stored (one loop period plus a copy of the first
// sample: the SPU loops from LoopEnd = the last sample back to 0), the loop
// period, and the samples per pitch cycle (for noise: per 1/16 of a cycle).
int   v32s_wave_length  (int wave);
int   v32s_wave_period  (int wave);
int   v32s_wave_pitch_period (int wave);
const char *v32s_wave_name (int wave);
bool  v32s_write_wave_vsnd (int wave, const char *path);
bool  v32s_wave_table   (int wave, int tab[V32S_TAB_STEPS + 1]);   // false: a wave with jumps

// Reading. Returns NULL and fills err on failure.
V32SDoc *v32s_load        (const char *path, char *err, size_t errsz);
V32SDoc *v32s_parse_text  (const char *text, const char *path, char *err, size_t errsz);
void     v32s_free        (V32SDoc *doc);
bool     v32s_valid_name  (const char *name);       // letters, digits and _, not a digit first
int      v32s_find_inst   (const V32SDoc *doc, const char *name);
int      v32s_find_song   (const V32SDoc *doc, const char *name);
unsigned v32s_waves_used  (const V32SDoc *doc);   // bit mask of V32SWave

// MIDI import: a Standard MIDI File as .tone text (grid: 16 = sixteenth notes).
bool  v32s_midi_to_tone (const char *midipath, FILE *out, int grid, int maxch, char *err, size_t errsz);
// The same for a file already in memory; name is only used in messages.
bool  v32s_midi_data_to_tone (const unsigned char *data, long size, const char *name, FILE *out,
                              int grid, int maxch, char *err, size_t errsz);

// Offline rendering, the same voice model as the run-time player
// (doc/V32SYNTH.md, "Player model"). Stereo float samples, interleaved.
// loops: how many times a looping song plays. Returns the sample frames.
long  v32s_render (const V32SDoc *doc, int song, int loops, float **out, long *loop_start);
// Samples of the last v32s_render() where the mix went past int16: the SPU
// wraps them (a loud click), so lower the volumes until this is 0.
extern long v32s_render_wraps;
bool  v32s_write_wav  (const char *path, const float *st, long n);
bool  v32s_write_vsnd (const char *path, const float *st, long n);

// ROM data for the run-time player, in Vircon32 assembly. wave_sound[w] is
// the cartridge sound id of wavetable w (-1: not in the cartridge);
// inst_base is the index of this document's first instrument in the
// program-wide instrument table; prefix names this document's labels.
void  v32s_emit_wave_tables (FILE *f, unsigned waves, const char *label);
void  v32s_emit_instruments (FILE *f, const V32SDoc *doc, const int wave_sound[V32S_WAVES], const char *tables);
void  v32s_emit_song        (FILE *f, const V32SDoc *doc, int song, int inst_base, const char *label);


// The same data as C (v32cc, v32c++, V32BASIC): `const int v32synth_bank_NAME[]`
// (array_attr after the declarator, e.g. "__attribute__((rom))") and a
// `#define NAME_member (v32synth_bank_NAME + offset)` per instrument, song and
// sfx. The layout is in v32synth.c; the player is v32synth.h of each tool.
#define V32S_C_INST 20
// Returns the text (malloc'd; NULL when out of memory).
char *v32s_c_bank (const V32SDoc *doc, const char *name, const int wave_sound[V32S_WAVES], const char *array_attr);
// The same bank for an assembly program (v32as %tone): `_v32synth_bank_NAME:`
// then `integer` lines, with a label `_NAME_member:` at each instrument, song
// and sfx. Returns the text (malloc'd; NULL when out of memory).
char *v32s_asm_bank (const V32SDoc *doc, const char *name, const int wave_sound[V32S_WAVES]);

// A wavetable as a 16-bit stereo WAV (for wav2vircon); an identical file is
// not rewritten.
bool  v32s_write_wave_wav (int wave, const char *path);

#endif
