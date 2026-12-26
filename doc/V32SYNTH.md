# V32SYNTH: a tone synth for Vircon32 programs

V32SYNTH lets a program carry its music and sound effects as **notes**
instead of recordings. A `.tone` text file names some instruments and writes
songs and effects in MML (the music language of QBasic's `PLAY` and the
MSX/NES tools). The compiler turns it into a few small tables and one short
looped sound per waveform; a player in the cartridge plays the notes on the
SPU, one channel per voice, by changing each channel's speed (pitch) and
volume (envelope) once a frame.

It is a layer on top of the native SPU, not a replacement: `--#sound`,
`music.*` and `sfx.*` work as before and next to it.

Status: **format 1, 20261217-dev, in every v32 language tool**: v32lua
(the pilot), v32cc, v32c++, V32BASIC and v32as, with MEDIAtoVIRCON for MIDI
import and for recording a `.tone` to WAV or VSND. This document is the spec
they implement and the v32lua reference; each other tool has its own page
(`docs/SYNTH.md` in v32cc, v32c++ and v32as, "Music: V32SYNTH" in V32BASIC's
`docs/USAGE.md`). The same `.tone` file gives the same audio, sample for
sample, from every tool.

| | |
|---|---|
| Hint | `--#tone NAME "file.tone"` (v32lua) |
| Lua API | `synth.play`, `synth.sfx`, `synth.stop`, `synth.note`, `synth.volume`, `synth.voicevolume`, `synth.playing`; `NAME.song` names |
| Tools | `v32tone` (check, render to WAV, bake to VSND, MIDI to `.tone`); MEDIAtoVIRCON (MIDI to `.tone`, `.tone` to WAV or VSND) |
| Cost | about 1,250 CPU cycles a frame for a 7-voice song (0.5% of a frame); a 15 s song is about 26 KB of cartridge instead of 2.7 MB recorded |
| Channels | SPU channels 4..15 (8 music voices, 4 effect voices); 0..3 stay with `music.*` / `sfx.*` |

---

## 1. The questions, and what this pilot recommends

### A hint in each language: yes

A program asks for the synth with one hint per `.tone` file. The name is the
bank's name in the program, so a program can use more than one bank.

| Tool | Hint | Notes |
|---|---|---|
| v32lua | `--#tone NAME "file.tone"` | names `NAME.song`; the runtime advances the player at each frame wait |
| v32cc / v32c++ | `#tone NAME "file.tone"` | `<v32synth.h>` / `v32/synth.hpp`; names `NAME_song`; `synth_update()` once a frame |
| V32BASIC | `'$TONE: 'file.tone'` | `TONE("name")`, `SYNTHPLAY`, `SYNTHSFX`...; advances at `VSYNC` (the player is v32cc's) |
| v32as | `%tone NAME "file.tone"` | `lib/v32synth.inc`; labels `_NAME_song`; `call _synth_update` once a frame |

The `%tone` spelling fits v32as only; BASIC already uses `'$`, and its
metacommands take a quoted file, so it is `'$TONE: 'file.tone'` there, with
names looked up by `TONE("name")`.

### A `.tone` file: yes

A text file the programmer can read, diff and edit, next to the source. It
keeps the music out of the program, the same file works for every language
tool, and `v32tone render` plays it without building a cartridge. Section 3
is the format.

Why MML and not a tracker grid or a list of note numbers: MML is the
shortest readable way to write a tune (`o4 l8 c e g >c`), people already know
it from QBasic `PLAY`, and the commands that matter for chiptunes (`[ ]N`
repeats, `$` loop point, `&` ties, `q` gate, `@` instrument) are small to
parse. A grid can come later as an editor that writes MML.

### MIDI: as an import tool, not in the cartridge

`MEDIAtoVIRCON song.mid` (or `v32tone midi song.mid -o song.tone`) turns a Standard MIDI File into a
`.tone` file: note times are snapped to a grid, General MIDI programs and drums
become starting instruments, and the notes are shared out over up to eight
lines. You then edit the result like any `.tone` file.

How the notes are shared out:

- Every MIDI channel gets a line of its own while there are enough: drums and a
  bass first, then the busiest channels. Its top note (a bass: the lowest) goes
  there.
- The other notes of chords go where a line is free, on a line that has the same
  channel if possible. What finds no room is left out, inner notes of chords and
  small percussion first; a note may also be cut short.
- Comments at the top count the notes of each channel, and how many were kept.
- Tempo changes become `t` commands, on the grid, in whole BPM and at the same
  places in every line, which so stay together. A note or rest that goes on over
  one is tied: `c4& t90 c8`. A slow ritardando can give many of them.
- Files made for Windows 3.x can hold the tune twice, on channels 1 to 10 for
  large synthesizers and on 13 to 16 for small ones. If most notes of 13 to 15
  are also in 1 to 9, 13 to 16 are left out.
- Note volumes are the velocity times the channel's volume and expression
  (controllers 7 and 11), against the loudest channel. The pedal (64) holds a
  note until the pedal is lifted or its line has another note.

The cartridge never reads MIDI. A MIDI file is a stream of note-on/note-off
events with delta times, controllers, tempo maps and 16 channels of patches
that mean nothing without a General MIDI sound set; playing it in the cart
would mean a bigger player, a bigger song (no repeats, no `$` loop) and an
instrument mapping the programmer cannot see. Converting once at build time
gives a readable file and keeps the player small.

Tested on a generated MIDI file (piano, bass, drums): the import plays, and
the cart matches `v32tone render` to within 4 sample units. Real-world MIDI
files will need hand tuning of instruments and volumes. For a channel without a
program the importer guesses bass and lead by pitch range. It pads every line to whole bars so the loop
stays in time.

### Waveforms: the NES set and a few more

`sine`, `triangle`, `nestri` (the NES 4-bit stepped triangle), `saw`,
`square`, `pulse25`, `pulse12` (25% and 12.5% duty, the NES pulse duties;
`pulse75` and `pulse50` are accepted as `pulse25` and `square`, which sound
the same), `noise` (long LFSR, like the NES white noise) and `pnoise` (short
93-step LFSR, the NES "metallic" mode).

Duty is chosen per instrument, not swept: a duty sweep would need a wave per
step. Each tonal wave is 257 samples (1 KB of cartridge), the long noise 4097
samples (16 KB), the short noise 94.

### How notes become sound: live wavetables by default, baked VSND as an option

Two ways were built and measured in v32sim:

| | Live (default) | Baked |
|---|---|---|
| What is in the cart | one looped single-cycle wave per waveform used, plus the notes (2 words per note) | the whole song rendered as one VSND |
| How | `--#tone` + `synth.play(NAME.song)` | `v32tone bake file.tone song song.vsnd`, then `--#sound` + `music.play` |
| Cart for the demo song (15 s, 7 voices) | 35,272 B (base program 4,324 B) | 2,571,128 B |
| CPU per frame (v32sim, mean / max) | 1,233 / 3,487 cycles | 2 cycles (the SPU does the work) |
| SPU channels | one per voice (up to 7 here) | one |
| Change tempo, volume, notes at run time | yes | no |

Live is the point of V32SYNTH: the cart shrinks by a factor of about 80 and
the cost is about 0.5% of the 250,000 cycles of a frame (a song plus four
effects at once: mean 1,371, max 3,846). Baking is there for a jingle that must
cost nothing at run time, or a song that needs more voices than there are
channels; it uses the same renderer as the preview, so it sounds the same.

For comparison, the SNES trans-assembler's sound mapper costs about 2,477
cycles a frame (4.5 voices), because it has to follow another machine's sound
chip; V32SYNTH plays its own format.

Synthesizing samples in the cart (writing a VSND buffer per frame) is not
possible: a cartridge cannot write sound memory, so a voice has to be a
stored sound played at a speed.

### WAV / MP3 to notes (FFT): out of scope

Turning a mixed recording into notes is music transcription. An FFT gives the
frequencies present in each moment, but a real track has many instruments at
once, each with overtones, reverb and drums over everything, so picking out
which notes were played, by which instrument, and when each starts and stops
is an open research problem; tools that try it get piano solos about right
and full mixes badly wrong. The result would then still need instruments made
to match. A MIDI file (from the music tool, or written by hand) is the
practical way in, and `v32tone midi` takes it.

---

## 2. How it fits together

```
 song.tone ──► compiler (--#tone) ──► ROM tables: instruments, songs, waves
     │                     └────────► one VSND per waveform used (*_synth_<wave>.vsnd)
     │                                runtime/synth.s, called once per frame
     └──► v32tone render ──► WAV preview (same model as the cart)
          v32tone bake   ──► VSND of a whole song (for --#sound)
          v32tone check  ──► sizes, length, loudness and drift warnings
```

The model and the parser are in `src/v32synth.c` (`inc/v32synth.h`). It has
no v32lua dependency: v32tone, v32cc, v32c++, V32BASIC (through v32cc), v32as
and MEDIAtoVIRCON each carry an identical copy and compile the same file.
`v32s_midi_data_to_tone` imports a MIDI file already in memory (MEDIAtoVIRCON
uses it); `v32s_midi_to_tone` reads the file and calls it. `src/synth.c` is the v32lua glue (hint, names,
intrinsics, sounds), and `src/runtime/synth.s` is the player. The player's
core (`__v32synth_frame` and everything it calls) is plain Vircon32 assembly
with no Lua in it; only the entry points (`__v32synth_play` and the others)
read Lua values. Another tool can use the core as it is and write its own
entry points.

---

## 3. The `.tone` format (format 1)

A line-based text file. Comments: `#` at the start of a line, or `;` or `//`
anywhere. Names are letters, digits and `_`, case sensitive.

```
tempo 132

instrument lead wave=pulse25 vol=0.6 adsr=1,8,0.6,10 vibrato=0.15,6,12
instrument bass wave=nestri  vol=0.8 adsr=0,4,0.8,3
instrument kick wave=sine    vol=0.8 adsr=0,6,0,0 slide=-1.6 pitch=c3

song theme loop
1: @lead o4 l8 [e g a >c< b a g e]2
2: @bass o2 l8 [c c >c< c a a >a< a]2
3: @kick l4 [c c c c]4
end

sfx coin
1: @lead o6 l32 b >e8
end
```

### `tempo N`

Default tempo in beats a minute (default 120) for the songs after it. A
quarter note lasts `3600 / N` frames.

### `instrument NAME key=value ...`

| Key | Value | Default |
|---|---|---|
| `wave=` | `sine` `triangle` `nestri` `saw` `square` `pulse25` `pulse12` `noise` `pnoise` `epiano` `organ` `strings` `reed` `flute` `brass` `marimba` `choir` (`pulse75` = `pulse25`, `pulse50` = `square`) | `square` |
| `vol=` | 0 to 1 | 0.5 |
| `adsr=` or `env=` | attack, decay (frames), sustain (0 to 1), release (frames) | `0,0,1,4` |
| `vibrato=` or `vib=` | depth (semitones), rate (Hz)[, delay (frames)] | none |
| `slide=` | semitones a frame (negative: down), from the note-on | 0 |
| `detune=` | semitones (fractions allowed) | 0 |
| `pitch=` | a note (`c3`, `f#5`): every note plays at this pitch (drums) | none |
| `arp=` | up to 4 semitone offsets, cycled (`0,4,7` = major chord) | none |
| `arpspeed=` | frames per arpeggio step | 2 |

Instruments are numbered in file order (from 0) across all banks of a
program, in hint order. At most 255.

### `song NAME [loop] [tempo=N]` ... `end`, `sfx NAME [tempo=N]` ... `end`

A song or a sound effect: one to eight channel lines, `1:` to `8:` (or `A:`
to `H:`). A line may continue on the next line with the same label. `loop`
makes the song start again at its end, or at each line's `$`. Songs and
sound effects share one numbering (cues, from 0, in file order).

The difference: `synth.play` starts a song on the music voices (it stops the
song that was playing), `synth.sfx` starts an effect on the effect voices
(several can overlap, round robin).

### Channel lines: MML

| Command | Meaning |
|---|---|
| `c d e f g a b` | a note; `+` or `#` sharp, `-` flat; then an optional length and dots (`c4.`, `e8`) |
| `r` or `p` | rest, with an optional length |
| `n<0..127>[,len]` | a MIDI note number (`n60` = middle C; `n0` is a rest) |
| `l<len>` | default length (`l8` = eighths; default 4) |
| `o<0..9>`, `>`, `<` | octave (default 4; `o4 a` is 440 Hz), up, down |
| `&` | tie to the next note (`c4&c16`) |
| `^<len>` | lengthen the last note |
| `v<0..15>` | note volume (default 15), times the instrument volume |
| `q<1..8>` | gate: how much of each note sounds, in eighths (default 8: held to the next note) |
| `MN` `ML` `MS` | normal (q7), legato (q8), staccato (q6); `MF`/`MB` ignored |
| `t<bpm>` | tempo from here (this channel) |
| `k<n>` | transpose by n semitones (`k-2`) |
| `@name` or `@<n>` | instrument by name or number |
| `[ ... ]N` | repeat N times (nested) |
| `$` | loop point for a looping song (the line starts again here, not at its start) |
| `\|` | ignored (bar lines for reading) |

Lengths are rounded to whole frames when the song is compiled, with the
rounding error carried, so channels stay in step.

### Checks

The compiler (and `v32tone check`) refuses an unknown key, wave, instrument
or command, with the file and line. It warns when a looping song's
channels have different lengths (`channel 3 is 7.27 s of 14.55 s: it drifts
as the song loops`) and `v32tone check` warns when the mix would go past the
SPU's 16-bit range (the SPU wraps, it does not clip, so that is a loud
click): `TOO LOUD: wraps in N samples`.

---

## 4. The player (what every tool implements)

### Waves

Each waveform the file uses is one SPU sound, looped from sample 0 to its
last sample. The SPU's loop period is `LoopEnd - LoopStart`, so a wave of
period P is stored as P + 1 samples, the last equal to the first, with
LoopEnd = P. Tonal waves: P = 256. `noise`: P = 4096 (a 15-bit LFSR, tap bit
1; the pitch of a noise note is scaled so that `c8` is a hiss and `c3` a
rumble). `pnoise`: P = 93 (tap bit 6). Peak amplitude 8000, so eight full
voices plus four effects at volume 1 fit in 16 bits in the usual case.

`epiano`, `organ`, `strings`, `reed`, `flute`, `brass`, `marimba` and `choir` are soft waves: a fixed mix of up to 14
harmonics, 257 samples like the other tonal waves. They have no hard edges, so they stay mellow where `saw` and the pulses buzz.

### Pitch

`speed = 2 ^ ((note + detune + slide + arp + vibrato - 69) / 12) * speedA4`,
with `speedA4 = 440 * P / 44100`. Notes are MIDI numbers (69 = A4 = 440 Hz).
Vibrato is a sine of the given depth and rate, starting after its delay;
slide adds its rate every frame; the arpeggio steps every `arpspeed` frames.

### Envelope and volume

Linear ADSR in frames: attack from 0 to 1, decay to the sustain level,
sustain until the note's gate ends, release to 0. Channel volume = level x
instrument volume x note volume (`v`/15) x master volume x group volume x
voice volume (`synth.voicevolume`),
multiplied in that order and written every frame.

### No clicks

A sound that jumps from one height to another clicks. A note that started at the beginning of its wave while the last one
still sounded, a note that stopped in the middle of a wave, or a short envelope that takes a big step in one frame would
do that, so the player hides those jumps for the waves that have none of their own: `sine`, `triangle`, `nestri` and the
soft waves.

- The bank has 65 heights of each of these waves (one every 4 samples), and the wave is stored so that it starts where it
  rises through zero.
- A note-on writes nothing to the SPU: what the voice was playing goes on until the player steps the voice in the same
  frame. The new wave then starts (STOP, ASSIGN sound, PLAY; a sound can only be assigned to a stopped channel, and PLAY
  takes the loop flag from the sound) at the position where it is as high as what was heard last, going the same way if
  it can. Its attack starts from the volume that was still sounding instead of from 0.
- When a voice's volume changes by more than 0.03 in a frame, its position moves in the same way. If the wave is nowhere
  high enough at the new volume, the volume of that frame falls only so far that the crest of the wave is, and the rest
  follows in the next frames. If that frame would end near a crest again, it plays a little faster, to the next place
  where the wave is low. So `SPU_ChannelVolume` can be above the envelope's value for up to three frames.
- A note that is over, or stopped, plays on to the end of its wave's period (`SPU_ChannelLoopEnabled` = 0), a zero, and
  the channel stops there by itself: up to 256 samples of the wave, less than a frame for most notes.

`saw`, `square`, the pulses, `noise` and `pnoise` are made of jumps, so they start, step and stop at once.

### Three volumes: master, music, effects

The master volume is for every voice; the group volume is one of two, for the
music voices (1..8) or for the effect voices (9..12). Each is a level 0..15,
divided by 15 and clamped, 15 at the start. The voice decides the group, not
the cue: a song started with `synth.sfx` is an effect. A change is heard at
the next frame, on notes that already sound too. Starting or stopping a cue
changes no level, and at level 0 the voices go on silently, so music turned
up again is where it would have been. `v32tone` and the C model render with
all three at 15.

### Timing

Everything runs once per frame, after the program's frame (at
`system.wait()` / the end of the game loop). Note lengths are in frames
(60 a second).

### Channels

12 voices on SPU channels 4..15: 8 for music (one per channel line), 4 for
effects. With `--#tone`, `sfx.play()` without a channel goes round robin over
channels 1..3 instead of 1..15, so it never takes a synth voice;
`music.play()` defaults to channel 0. A program that picks channels by hand
should keep to 0..3.

### Loudness

The SPU adds the channels into a 16-bit integer that wraps. The synth does
not limit the sum: keep the instruments' volumes sensible and run
`v32tone check`, which renders every song and says whether it wraps.

---

## 5. v32lua

### The hint

```lua
--#tone tunes "chiptune.tone"
```

The path is relative to the source file. `tunes` cannot be `synth`, `music`,
`sfx` or another library's name. Up to 16 banks. With PICO-8 or TIC-80 mode
or `--bios`, the hint is refused.

### Names

`tunes.theme` (a song or sfx) and `tunes.lead` (an instrument) are numbers
fixed at compile time: no table exists at run time. A name that is not in
the file is an error that lists the names that are. A local or global called
`tunes` hides the bank.

### Functions

```
synth.play(CUE)          start a song on the music voices (stops the current one)
synth.sfx(CUE)           start a song or sfx on the next effect voice (round robin)
synth.stop([CUE])        stop that cue, or all music and effects
synth.note(VOICE, INST, NOTE [, FRAMES [, VOL]])
                         play one note: VOICE 1..12, NOTE a MIDI number
                         (60 = middle C; 0 releases the voice), FRAMES 0 = held,
                         VOL 0..15 (default 15)
synth.volume(V [, GROUP])
                         volume 0..15 (default 15). GROUP "music" (voices 1..8) or
                         "sfx" (voices 9..12); without it, the master volume
synth.voicevolume(VOICE, V)
                         volume 0..15 (default 15) of one voice, 1..12
synth.playing([CUE])     true while that cue (or any music) plays
```

```lua
--#title "Synth demo"
--#tone tunes "chiptune.tone"

function main()
    synth.play(tunes.theme)
    while true do
        if btnp(5) then synth.sfx(tunes.coin) end
        if btnp(6) then synth.note(8, tunes.lead, 72, 20) end
        system.wait()
    end
end
```

`GROUP` is written in the call as `"music"` or `"sfx"` (the compiler picks
the routine from it); anything else is an error. An options screen:

```lua
synth.volume(options.music, "music")     -- 0..15
synth.volume(options.effects, "sfx")
```

These names are intrinsics: they work in float and integer mode (`--int`),
and a function or table of your own called `synth` replaces them.

### What the compiler adds

Only with `--#tone`: the player (`runtime/synth.s`, about 820 lines of
source), 244 words of RAM for the voices, the tables, and one
`<program>_synth_<wave>.vsnd` per waveform, written next to the assembly and
added to the cartridge XML (so `assemble`/`packrom` and the build scripts
pick them up). A program without the hint compiles to exactly the same
assembly as before.

### `v32tone`

```
v32tone check  FILE.tone                          sizes, lengths, warnings
v32tone render FILE.tone NAME OUT.wav [--loops N]  preview a song or sfx
v32tone bake   FILE.tone NAME OUT.vsnd [--loops N] a whole song as one sound
v32tone waves  DIR                                the wave VSNDs
v32tone midi   IN.mid [--grid N] [--voices N] [-o OUT.tone]
```

`render` uses the same model as the cartridge; the pilot compared a cart's
SPU output (from `v32sim --spu-trace`) with `render` over 20 seconds: they
match to within 14 sample units of 32768.

---

## 6. Measurements (v32sim, 20261217)

Frame statistics with `v32sim --frame-stats`, skipping the first 300 frames;
cycles per frame (a frame has 250,000).

| Program | Cart | Mean | p95 | Max |
|---|---|---|---|---|
| empty loop | 4,324 B | 2 | 2 | 2 |
| `--#tone`, nothing playing | 34,796 B | 184 | | |
| 7-voice song (`demos/synth`, theme) | 35,272 B | 1,233 | 2,971 | 3,487 |
| song + 4 effects at once | 35,272 B | 1,371 | 3,132 | 3,846 |
| the same song baked (`v32tone bake` + `--#sound`) | 2,571,128 B | 2 | 2 | 2 |

Most of the 28 KB a `--#tone` cart adds is the long noise wave (16 KB) and
the player; the song itself is 2 words a note.

---

## 7. Limits and still to do

- Up to 8 music voices and 4 effect voices; an effect takes over the oldest
  effect voice.
- No per-note effects in MML beyond volume and gate (no pitch bends inside a
  line, no per-note vibrato); make another instrument.
- No duty sweep or wave morph (one wave per sound).
- The player and the format are per frame (60 Hz): very short notes (`l64`
  at fast tempos) round to whole frames.
- MIDI import does not read pitch bends, panning, or controllers other than volume,
  expression and the pedal.
- Each tool carries its own copy of `v32synth.c`: a change to the format or
  the model has to be copied to all six (v32lua, v32cc, v32c++, V32BASIC,
  v32as, MEDIAtoVIRCON) to keep their audio identical.
- The v32ref tutorials compare V32SYNTH with a recorded track in each
  language's sound chapter (a `synth/` example with the same `tune.tone`).

---

## 8. Where the ideas came from

- **VirconSynthesizer** (glebasos): a C library for the stock compiler that
  plays wavetables on the SPU with envelopes and LFOs. It has no license
  file, so no code was taken; the idea of single-cycle waves played at a
  speed per frame, and the NES-like wave set, are common to both.
- **SYStoV32** (the user's NES, SNES, PC Engine, Game Boy, SMS and 2600
  trans-assemblers, read only): the SPU details that the player relies on —
  a looped sound needs period + 1 samples; STOP, ASSIGN, PLAY in that order;
  PLAY copies the sound's loop flag; the mix wraps in 16 bits; and the
  emulator's mixing, which v32tone's renderer follows. Their sound mappers
  are also the cost comparison in section 1.
- **MML**: QBasic `PLAY`, MSX `PLAY`, and the NES MML tools (`[ ]N`, `$`,
  `q`, `@`).
