# Changelog

## 20270101-release
- **`make release-build`** makes this system's release zip in `build/dist`, from a copy of the sources, and tries it out; **`make release-upload`** puts it
  into the release on GitHub with its checksum. Scripts: `scripts/release-build.sh`, `scripts/release-upload.sh`.
- `make archive` copies this version's release zips from `build/dist` to `../` before it cleans.
- `make archive` stores `LICENSE` too: a release zip built from a snapshot lacked it.
- `scripts/stage_package.sh` lays out the release zip, for the workflow and for `make release-build`.
- Release workflow: the macOS zips are optional. They are made by a job of its own (`make release-build`) that the release does not wait for, and join the
  release when GitHub had a Mac; `with_macos` turns it off. When something else fails, the release is still made, as a draft whose text says what is missing.
- Release workflow: a push that changes the workflow while a release is being built no longer makes its last step fail (403).
- Release workflow: the Haiku zip is made on R1/beta6. Haiku took the packages of R1/beta5 off its servers, so nothing could be installed there any more.

## 20261229-dev
- **`--#tilemap` reads the `.vmap` files of `tiled2vircon`: `--#tilemap NAME "ground.vmap" WIDTH [HEIGHT]`.** A `.vmap` holds only the tile numbers (one 32-bit word each), not the size, so the hint gives the width in tiles; the height is worked out, or checked if given. A missing width, a size the tiles don't fill and a file that is no `.vmap` are errors at the hint's line. The numbers are those of the same layer read from the `.tmx`; `tilemap.get/set/render`, `NAME_WIDTH` / `NAME_HEIGHT` and the `-MD` / `-MF` files work as before (no `NAME_TILE_WIDTH` / `NAME_TILE_HEIGHT`: the file does not say). `tiled2vircon` leaves Tiled's vertical and diagonal flip marks in the number; they are dropped with a warning, as for a `.tmx` (it makes 0 of a tile flipped horizontally, which cannot be undone). The reader is in `src/tmx.c` / `inc/tmx.h` now, shared with v32as, v32cc, v32c++, v32csharp, V32BASIC and MEDIAtoVIRCON, which take a `.vmap` too. `src/ast.c`, `src/internals.c`, `src/tmx.c`, `inc/tmx.h`. Tests: `testing/api/12_tilemap_vmap.lua`, `tests/hints/hints.sh`. Docs: API, USAGE, README, man page (en/es/fr).
- Fix: a tile of -2147483648 in a `--#tilemap` is written as `0x80000000`; the stock assembler refuses the decimal. `src/tilemap.c`.

## 20261228-dev
- **Fix: `memcard.save(value, position)` and `memcard[position] = value` wrote something else when the position contained a call**, as in `memcard.save(stars, slot(level))`. The value waited in a register while the position was worked out, and the called function used that register. In float and integer mode, since the memory card API began. The value waits on the stack now. A position that is a number or a plain variable gives the same assembly as before; any other costs two instructions more (`PUSH`, `POP`). Reading was right all along. What an older cartridge wrote wrongly stays on the card until the program writes there again. `src/intrinsics/memcard.c`. Tests: `testing/api/11_memcard_computed_position.lua`, `testing/intmode/10_int_memcard_position.lua`.

## 20261227-dev
- **Docs: seven options were only in `--help`**: `--tic80-commit`, `--bdr-step`, `--skip-fn`, `--hook-fn`, `--no-direct-calls`,
  `--no-inline` and `--no-hints` are in the man page and in `doc/USAGE.md` now (English, Spanish, French). The man pages lose a
  `.PP` after `.SS` that mandoc warned about.
- Docs: Windows builds name MSYS2's UCRT64 shell (README, `scripts/testing_harness/README.md`), as MSYS2 is phasing out
  MINGW64.

## 20261226-dev
- **`v32tone midi`: tempo changes are kept.** The import used the first tempo of a file for the whole song. Now each line of the song has `t` commands
  at the places where the MIDI file changes, on the grid and in whole BPM; a note or rest that goes on over a change is tied (`c4& t90 c8`). Before
  the first tempo of a file it is 120 BPM, as the MIDI standard says. A file with one tempo gives the same text as before. A comment says how many
  changes there are. The number of changes is no longer limited to 256. `src/v32synth.c`, `doc/V32SYNTH.md`.

## 20261225-dev
- **Fix (`v32tone midi`): MIDI import kept too few instruments.** Lines were handed out in the order the notes came, so a busy file lost half
  its notes and whole parts were heard only here and there. Now every MIDI channel has a line of its own while there are enough (drums and
  a bass first), and inner notes of chords are what is left out. A tune that a file holds twice (channels 1 to 10 and 13 to 16, as made for
  Windows 3.x) is imported once. New: 26 starting instruments instead of 9, of which only those used are written; channel volume, expression
  and pedal; programs set in another track; notes held to the end of a track. Comments count the notes kept of each channel. A damaged
  file could make the reader write outside its tables. `src/v32synth.c`, `doc/V32SYNTH.md`.
- **Fix: V32SYNTH clicked.** A note that began while another sounded, a note that ended in the middle of its wave, and a large step of a short envelope made the sound jump, which was heard as crackling (HULLABAHUE's music). The player now starts a note, and moves a voice whose volume takes a large step, where its wave is as high as what was heard last, and lets a finished note run to the end of its wave. For `sine`, `triangle`, `nestri` and the soft waves; `saw`, the pulses and the noises are made of jumps and play as before. The ROM has 65 heights for each of these waves in use (word 19 of an instrument points to them), and the waves are stored from their rising zero. A minute of HULLABAHUE had 115 clicks and has none; its mean cost went from 66,030 to 66,350 cycles a frame. `doc/V32SYNTH.md`, "No clicks"; `src/v32synth.c`, `src/runtime/synth.s`, `src/synth.c`; test `08_synth_no_clicks`.

## 20261224-dev
- **`--#tilemap` reads Tiled maps: `--#tilemap NAME "level.tmx" ["Layer"]`.** One tile layer (without a name, the first), numbered as `tiled2vircon` does: the id minus the map's first id, so an empty place and the first tile are both 0 (a Tiled CSV export has -1 for empty: change `tilemap.render()`'s `skip_id` when moving over). CSV, Base64 (plain, zlib, gzip) and XML layer data; flip marks are dropped with a warning. `tilemap.get/set/render` work as before. `src/tmx.c`, `inc/tmx.h` (shared with v32as, v32cc and MEDIAtoVIRCON), `src/internals.c`, `src/ast.c`. Tests: `testing/api/10_tilemap_tmx.lua`, `tests/hints/hints.sh`.
- **`NAME_WIDTH`, `NAME_HEIGHT` for every `--#tilemap`** (`.csv` too), and `NAME_TILE_WIDTH`, `NAME_TILE_HEIGHT` for a `.tmx`. A name the program declares itself stays the program's. `src/tilemap.c`, `src/generator.c`. Docs: API, USAGE, README, man page (en/es/fr).
- **Fix: the Windows build did not link.** `src/rtrim.c` called `strndup()`, which MinGW's C library does not have. Checked with a MinGW build under Wine: a program with two `.tmx` layers gives the same assembly as on Linux.

## 20261223-dev
- **Fix (`-g`): with `--#include`, the debug map named the wrong lines.** The `;@src` markers and `FILE.debug` counted lines in the combined source and gave them all the main file's name, so in a debugger a breakpoint on `main.lua:31` stopped somewhere else, or in another function. They now name the file each line came from and its line there; a program without `--#include` gets the same map as before. Without `-g` the generated code is unchanged. `src/emit.c`, `src/generator.c`. Test: `tests/debug/src_markers.sh`.
- **Fix: warnings and errors found while the code is generated used a file that was already closed.** The source was closed after parsing, but `compiler_warning()` and `compiler_error()` read it to show the line they are about (`rgba(): red component 0.5 ...`, `Undeclared function`, ...). glibc happened to survive that and left the line out; other C libraries may crash, and the WebAssembly build in v32emu's IDE did. The source stays open now, and those messages show their line like the others. The generated code is unchanged. `src/main.c`.

## 20261221-dev
- **V32SYNTH: a volume for each voice, `synth.voicevolume(VOICE, LEVEL)`.** `VOICE` is 1..12 and `LEVEL` 0..15 (15 at the start); it multiplies with the master and group volumes, and it stays when the voice starts another note. A voice out of range or a nil changes nothing. The other v32 players already had it. Cost: 2 instructions per sounding voice. Test: `testing/synth/07_synth_voice_volume.lua`.

## 20261219-dev
- **V32SYNTH: eight soft waves.** `wave=epiano`, `organ`, `strings`, `reed`, `flute`, `brass`, `marimba` and `choir`: sums of up to 14 harmonics, 257 samples like the other tonal waves, mellow where `saw` and the pulses buzz. They follow the old waves in the list, so every existing `.tone` file gives the same data. `src/v32synth.c`, `inc/v32synth.h` (shared: v32as, v32cc, v32c++, V32BASIC and MEDIAtoVIRCON have both files as of 20261219-dev; V32BASIC also needed a longer array). Test: `testing/synth/06_synth_soft_waves.lua`.
- **Fix (integer mode): `cond and x or y` keeps the fraction.** A choice between numbers with a float among them (`big and n * 0.5 or 1.0`, also chained: `a and x or b and y or z`) was cut to an integer before it reached a float local, a float port or a float operator. It is a float expression now, if every side is surely a number (a literal, arithmetic, a float); `c and 0.5 or t.x` still follows Lua's rules and is an integer. `src/intmode.c`, `doc/USAGE.md` section 8 (en/es/fr). Test: `testing/intmode/09_int_float_choice.lua`.

- **Docs: Spanish and French in line with the English.** `README.es.md` / `README.fr.md`: the `demos/api_spu` paragraph (`music.mp3` converted by `ffmpeg`, `make clean`, 3 MB instead of 27 MB) and the last sentence on where `--xml-preserve-paths` writes the XML for a source outside `src/`. `doc/API.*`: the memory card layout says "title/id: 20 words", and the old note about 16 usable characters is gone. `doc/USAGE.*`: a skipped or failed optimized build deletes the old `bin/gameOpt.v32`. `man/v32lua.es.1`: a grammar fix.

## 20261218-dev
- **Fix (V32SYNTH): a bracket ends an instrument's name.** Writing out a repeat glued an `@name` before a `]` to what came next: `[c @maj]2 d` and `@maj[c]2` stopped with `unknown instrument '@majc'`. A name or number after `@` is now kept apart from the text behind a bracket; every other tone file gives the same notes. `src/v32synth.c` (the copies in v32as and MEDIAtoVIRCON are updated too; v32cc, v32c++ and V32BASIC got the same file on 2026-12-19). Test: `testing/synth/05_synth_brackets.lua`.
- **Fix (integer mode): `rgba()` always gives a number.** An alpha of exactly 127 made the word `0x7Fxxxxxx`, which integer mode reads as a string, table or function: adding to such a color, or fading it with `&` and `|`, crashed the program in `__builtin_string_to_number`. In integer mode `rgba()` (constant or not) turns that alpha into 126. Float mode is unchanged. `src/intrinsics/gpu.c`, `doc/USAGE.md` section 8 (en/es/fr). Test: `testing/intmode/07_int_rgba.lua` (3 more checks).
- **Faster: `s:byte(i)` over a string literal.** The length of the last string measured was remembered only from 64 characters up, so a loop over a short literal (drawing text glyph by glyph) measured it again at every character. A literal is in ROM and never changes, so its length is now remembered whatever it is; short strings in RAM are measured each time, as before. `src/runtime/string.s` (`__str_length`). Test: `testing/strings/18_string_len_rom.lua`.
- **V32SYNTH: separate music and effect volumes, `synth.volume(LEVEL, "music" | "sfx")`.** An options screen can now turn the music down and leave the effects alone. Each group has its own level, 0..15 (15 at the start), multiplied with the master volume that `synth.volume(LEVEL)` still sets: `"music"` is voices 1..8, `"sfx"` voices 9..12. It applies from the next frame, to notes already playing too; at 0 the music goes on silently. The group is a name written in the call (it picks the routine at compile time); anything else is an error. Before, any second argument was ignored.
  - Unchanged: a program without `--#tone` compiles to the same assembly (every program in `testing/` and `demos/`, in float, `--int`, `--gc arena` and `--gc marksweep`), and with both groups at 15 the synth writes the same bits to the SPU (the demo song with four effects, 1,500 frames, `v32sim --spu-trace`). The `.tone` format, `src/v32synth.c` and `v32tone` are untouched.
  - Cost: 2 words of RAM, 64 bytes of cartridge, 3 cycles per sounding voice (that demo: 693 cycles a frame on average, was 676).
  - `src/runtime/synth.s`, `src/synth.c`, `src/runtime_clobbers.h` (regenerated). Docs: `doc/V32SYNTH.md`, `doc/API.md` (en/es/fr), AGENTS.md. Tests: `testing/synth/04_synth_volume_groups.lua` (16 checks), `testing/fail/synth_volume00.lua`.
- **Docs: V32SYNTH in Spanish and French.** The Spanish and French translations now cover the tone synth, as the English ones did in 20261217-dev: `doc/API.es.md` / `doc/API.fr.md` have the "Tone synth: synth.\*" section (table of contents, two rows in the quick reference, the calls, the notes on cues, voices, channels and modes, the example and `v32tone`); `README.es.md` / `README.fr.md` and `doc/USAGE.es.md` / `doc/USAGE.fr.md` have the `--#tone` row in their hint tables; `man/v32lua.es.1` / `man/v32lua.fr.1` list `synth.*` and `--#tone` and describe the hint. `doc/V32SYNTH.md` stays in English, like the other documents under `doc/` except API and USAGE. The compiler is unchanged apart from its version string.

## 20261217-dev
- **New: V32SYNTH, a tone synth (`--#tone NAME "file.tone"`).** Music and sound effects written as notes instead of recordings: a `.tone` text file names instruments (`wave=` sine, triangle, nestri, saw, square, pulse25, pulse12, noise, pnoise; `vol=`, `adsr=`, `vibrato=`, `slide=`, `detune=`, `pitch=`, `arp=`) and writes songs and sound effects in MML (`c d e`, lengths, `o`/`>`/`<`, `l`, `v`, `q`, `t`, `k`, `&`, `^`, `n60`, `@inst`, `[ ... ]N`, `$` loop point). The compiler puts the instruments and notes (2 words a note) in the cartridge and writes one short looped `.vsnd` per waveform used (`<program>_synth_<wave>.vsnd`, beside the assembly, added to the XML); a player (`runtime/synth.s`) plays them on SPU channels 4..15 once a frame, setting each channel's speed (pitch) and volume (envelope). The spec, with the format, the player model and the measurements: `doc/V32SYNTH.md`.
- **New Lua API (intrinsics, only with `--#tone`):** `synth.play(NAME.song)`, `synth.sfx(NAME.sfx)` (round robin over 4 effect voices), `synth.stop([cue])`, `synth.note(voice, NAME.inst, note [, frames [, vol]])`, `synth.volume(0..15)`, `synth.playing([cue])`. `NAME.member` is a number fixed at compile time (no table at run time); an unknown member is an error listing the names in the file. Float and integer mode; refused in PICO-8 / TIC-80 mode and with `--bios`. With `--#tone`, `sfx.play()` without a channel goes round robin over channels 1..3 (not 1..15) so it never takes a synth voice (`;#if SYNTH` in `runtime/vircon32.s`).
- **New tool: `bin/v32tone`** (`check`, `render` to WAV, `bake` a song to one VSND for `--#sound`, `waves`, `midi` to import a Standard MIDI File as a `.tone` file). `render` uses the same model as the cartridge: a cart's SPU output (`v32sim --spu-trace`) matches it to within 14 sample units over 20 s. `check` warns when a mix would wrap the SPU's 16-bit sum (a loud click) and when a looping song's channels have different lengths; the compiler warns about the second too.
- **Cost (v32sim):** a 7-voice song is 543 cycles a frame on average (max 957) of 250,000; with four effects at once 833 (max 1,416); nothing playing 184. The demo song, 15 s, makes a 33,280-byte cart; baked as a VSND it is 2,571,128 bytes.
- **The same synth in the other v32 tools.** `src/v32synth.c` / `inc/v32synth.h` are now shared, as identical copies, with v32cc, v32c++, V32BASIC, v32as and MEDIAtoVIRCON (all 20261217-dev); a `.tone` file gives the same audio, sample for sample, from all of them (checked with one example cartridge per language in v32sim). New in the core: `v32s_midi_data_to_tone()` imports a MIDI file already in memory (MEDIAtoVIRCON uses it), `v32s_midi_to_tone()` reads the file and calls it (output unchanged). `runtime/synth.s` computes the decay in the same order as the C model (`1 - (1 - S) * t / D`), so the Lua player and the C player write the same volumes. `doc/V32SYNTH.md` now lists every tool's hint and API.
- A program without `--#tone` compiles to the same assembly as 20261216-dev: every program in `testing/` and `demos/` (float and `--int`) is byte-identical.
- The Makefile build script rebuilds when a `.tone` file changes (`-MD` lists it) and `make clean` removes the wave sounds.
- `src/v32synth.c`, `inc/v32synth.h` (tool-neutral core: parser, MML, waves, model, WAV/VSND writers, ROM tables, MIDI import), `src/v32tone.c`, `src/synth.c`, `inc/synth.h`, `src/runtime/synth.s` (new); `src/ast.c` (hint), `src/intrinsics/core.c` (`NAME.member`, `synth.*`), `src/generator.c`, `src/v32mouse.c` (frame hooks), `src/emit.c`, `inc/emit.h`, `src/runtime_embed.S`, `src/main.c`, `src/gc.c` (`SYNTH` flag), `src/buildscript.c` (dependencies), `src/runtime/vircon32.s`, `src/runtime_clobbers.h` (regenerated), `src/Makefile`, `CMakeLists.txt` (`v32tone` target). Docs: `doc/V32SYNTH.md` (new), `doc/API.md`, `doc/USAGE.md`, README, AGENTS.md, man page (English; the Spanish and French README, API, USAGE and man pages do not have the synth yet). Tests: `testing/synth/` (4 programs, 33 checks). Demo: `demos/synth/` (`make wav` renders the song and effects).

## 20261216-dev
- **Fix: clang's `-Wsometimes-uninitialized` warning in `intmode_binary()`** (`variable 'rr' is used uninitialized whenever switch default is taken`). `rr` (the register of the right operand, -1 for none) now starts at -1. The `default:` branch is an internal error that ends the compiler (`compiler_error()` exits), so the uninitialized value was never read and no program was compiled wrongly; 0, the value clang suggests, would have meant "release R0". `src/intmode.c`.
- **Fix: the "unknown hint" warning lists `--#assembler`** among the known hints (the hint itself, new in 20261214-dev, always worked). `src/ast.c`. Test: `tests/hints/hints.sh`.
- The generated code is unchanged: every program in `testing/` and `demos/` compiles to byte-identical assembly (default mode, `--gc arena`, `--gc marksweep`, `--int`).

## 20261215-dev
- **Integer mode: a mark-and-sweep collection takes about a third of the time.** The mark phase called `__gc_mark_value` on every word of every live block. In integer mode `__gc_scan_block` now takes the largest of eight words (`IMAX`) and skips all eight when it is below the first possible block address, since a reference is either a raw address above that or a boxed value (`0x7Fxxxxxx`); a group that may hold a reference is looked at word by word, with small numbers and `nil` rejected inline, and `nil` / `false` / `true` no longer go through the search for a block around a string (`__gc_mark_inside`). ARCAVITA (about 58,000 live words, mostly the map's arrays of numbers, through v32opt -O3): a collection at the same point takes 492,000 cycles instead of 1,723,000, 2.0 frames instead of 6.9. What is marked is the same. Float mode cannot do this (a float's bits are large) and is unchanged: every program in `testing/` compiles to byte-identical float assembly, in `--gc none`, `arena` and `marksweep`. `src/runtime/marksweep.s`. Test: `testing/intmode/08_int_gc_scan.lua` (a reference at every third position of arrays of 1 to 40 words, among numbers that are and are not skipped).
- Docs: `doc/USAGE.md` (en/es/fr), section 8.

## 20261214-dev
- **Integer mode: `rgba()` clamps integer components with `IMAX`/`IMIN`.** A component that is not a float expression was converted to float, clamped (`FMAX`/`FMIN`) and converted back (`CIF`...`CFI`) on every call; it is now tested once to be a number and clamped with `IMAX R, 0` / `IMIN R, 255`. A value that is not a number (a numeric string) and a float component take the old path, so the packed word is the same. ARCAVITA (4 call sites, about 785,000 calls in a 4400-frame session, through v32opt -O3): 21.75% -> 21.61% CPU, 0.66% fewer cycles, same game state. Float mode is unchanged: every program in `testing/` compiles to byte-identical float assembly. `src/intrinsics/gpu.c` (`rgba_push_component`), `src/intmode.c` (`intmode_rgba_int_component`), `inc/intmode.h`. Test: `testing/intmode/07_int_rgba.lua` (7 checks: in range, clamped below 0 and above 255, a nil alpha, very large values, a float component, three arguments, an expression). Docs: `doc/USAGE.md` section 8 (en/es/fr).
- **Fix: a long `__asm__` block is no longer cut off.** The text of an `__asm__("...")` block, after `{var}` substitution, went through a fixed 2048-byte buffer in `emit_interpolated_asm()`, and anything past it was dropped without a word: the assembler then failed on a stray half-instruction or a missing label far from the cause. The buffer now grows as needed. `src/emit.c`. Test: `testing/special/31_asm_long_block.lua` (about 4 KB of `--#int` inline assembly).
- **Tests: `testing/run_tests.sh` takes `OPT`**, an optimizer run on each test's assembly before it is assembled (`OPT IN.asm -o OUT.asm`): `make tests OPT="v32opt -L lua -O3"` runs the suite through v32opt, and `EXTRA_CFLAGS=--int` with it in integer mode. With v32opt 20261214-dev every test gives the same result through `-O1` and `-O3` as without, in float mode (179/179) and in integer mode (the same 130 pass as with plain `--int`). The compiler is unchanged by this entry: float output is byte-identical.
- Docs: `doc/USAGE.md` section 8 (en/es/fr): what v32opt 20261214-dev does with integer output and its `-fint-assume-no-tag-wrap` option.
- **New: `--assembler NAME` (`--v32as` for short) and the `--#assembler "NAME"` hint**: the assembler that `Make.sh`, `Make.bat` and the `Makefile` run, default `assemble` (the command line wins over the hint). The scripts now go through an `ASSEMBLER` variable (`ASSEMBLER="${ASSEMBLER:-NAME}"`, `if not defined ASSEMBLER set ...`, `ASSEMBLER ?= NAME`), so `ASSEMBLER=...` in their environment overrides both. `v32as` accepts the stock assembler's command line (`-b`, `-g program`) and writes the same bytes. `src/ast.c` (hint, `g_assembler`), `inc/ast.h`, `src/main.c` (option, `--help`), `src/buildscript.c`.
- **Build scripts: a media file that arrives later is used without regenerating the scripts.** A `--#sound` / `--#texture` hint naming a media file that is not there yet (an `.m4a` track still being made) with a raw `.wav` / `.png` of the same name beside it was frozen to the raw file when the scripts were written, and dropping the `.m4a` in later changed nothing until `v32lua` rewrote them (and the `Makefile` never noticed it at all). Such an asset is now chosen when the build runs: `Make.sh` tests `[ -f FILE ]`, `Make.bat` `if exist FILE ( ... ) else ( ... )`, and the `Makefile` picks between the two rules with `ifneq ($(wildcard FILE),)`; the media branch checks for `MEDIAtoVIRCON` itself, so a build that only has the raw file still needs only the stock converter. `src/buildscript.c` only (`v32build.h`, shared with v32as, v32cc and v32c++, is unchanged).
- **Fix (integer mode): the most negative integer is written as `0x80000000`.** `-x // 0`, `-x / 0`, `math.mininteger` and a literal that folds to -2147483648 were emitted as the decimal `-2147483648`, which the stock `assemble` refuses (`number out of range for a 32-bit integer`), so any `--int` program with an integer division failed to assemble. `src/intmode.c`. Test: `testing/intmode/06_int_minint.lua`.
- **Integer-mode header for v32opt: `;@hints 1 abi=caller-save lang=lua num=int`.** v32opt's `peephole-lua-checks` folded a counted loop's limit and step into float immediates (`MOV R1, 1.0`), which in integer mode is the step 0x3F800000: every integer `for` loop it touched ended after one pass (at `-O1` and up). v32opt 20261214-dev reads `num=int` and folds integers. Float output is byte-identical (the header is only extended under `--int`). `src/generator.c`, `doc/HINTS.md`.
- Docs: `--help`, README, `doc/USAGE.md` (options, hints, section 6), man pages (en/es/fr), `doc/HINTS.md`, AGENTS.md. Tests: `tests/xml/build_scripts.sh` (the `ASSEMBLER` variable, `--assembler`, `--#assembler`, the build-time media choice run against stub tools for `Make.sh` and `make`), `tests/xml/bios.sh` updated; `make tests` 179/179.

## 20261213-dev
- **New: integer mode, `--int` (or `--#int`; `--float` overrides the hint).** Off by default; float mode is unchanged: every program in `testing/` compiles to byte-identical assembly with and without this change, in `--gc none`, `arena` and `marksweep` (so the same size and the same cycles). In integer mode a number is a 32-bit two's-complement integer, from `math.mininteger` (-2147483648) to `math.maxinteger` (2130706431); the boxed values move to `0x7F000000`-`0x7FFFFFFF` (function `0x7F000000`, ROM string `0x7F400000`, table `0x7F800000`, RAM string / nil / false / true `0x7FC00000`-`0x7FC00002`), keeping the 22-bit payloads and the `0xFFC00000` type mask (`doc/NaN_boxing.md`). Native Vircon32 API only: PICO-8 and TIC-80 programs are refused.
- **Floats where the program asks:** float literals, `float(x)`, `asfloat(n)`, the float math functions (`sin` ... `sqrt`, `pow`, `log`, `math.pi`, `math.random()`), the float ports (`gpu.scaleX/scaleY/angle`, `spu.volume/chanvolume/chanspeed`), arithmetic with a float operand, float locals and numeric `for` loops with a float bound. Stored into a global, a table, an integer local, an argument or a return value, a float is truncated toward zero (C-like). `int(x)` truncates, `asint(x)` gives a float's bits. Float expressions are generated by the float code generator itself (`intmode_emu_begin/end`), so they compile exactly as in float mode.
- **Integer semantics:** `/` truncates (`-7 / 2` = -3), `//` floors, `%` is floored, `x / 0` and `x // 0` give `math.maxinteger` (`math.mininteger` for a negative `x`), `x % 0` is 0, `^` is an integer power, bitwise operators use all 32 bits (signed results), `math.huge` = `math.maxinteger`. `math.floor/ceil/abs/min/max/fmod` and `math.random(n)` / `(m, n)` work on integers (math functions used as values too: `__intfn_*` wrappers), `math.modf/frexp` are compile errors, `tonumber("1.5")` is 1, `collectgarbage("count")` is whole KB. `tostring`, `print`, `..` and `string.format`'s `%f/%e/%g/%s` print a float with its fraction (a float argument of those specifiers is formatted at the call and its specifier becomes `%s`, keeping `-` and the width).
- **The Vircon32 API in integer mode:** `ioports` reads and writes, the memory card, `system.date/time/frames/cycles`, `print` coordinates and `color()` take and give integers directly (their `CIF`/`CFI` conversions are left out); the drawing, sound and input functions (`spr`, `rect`, `rectfill`, `btn(p)`, `key(p)`, `mouse*`, `kbd.*`, `music.*`, `sfx.*`, `tilemap.*`, `gpu.clear/draw/blending`, `spu.cmd`, `rgba`) are reached through a float bridge: integer arguments are converted at the call (exact up to 2^24) and results come back as integers.
- **Runtime:** one runtime for both modes. A runtime line that only works on floats carries a `;#i [replacement]` marker (float mode: the marker is dropped, the line is unchanged; integer mode: the line is replaced or removed), longer differences sit in `;#if INTMODE` blocks; `emit.c` rewrites `AND Rx, NAN_VALUE` to `BOXED_TESTMASK` in integer mode. Integer-mode-only routines: `__builtin_ipow`, `__builtin_ftostring`, `__builtin_ftoa_float`, `__intfn_*`. The mark-and-sweep collector treats numbers conservatively in integer mode (a number equal to a block's address keeps the block) and ignores negative words.
- `src/intmode.c`, `inc/intmode.h` (new); `src/emit.c`, `src/main.c`, `src/ast.c`, `inc/ast.h`, `src/context.c`, `inc/context.h`, `inc/v32lua.h`, `src/gc.c`, `src/lexer.l`, `src/parser.y` (and the generated `lexer.c` / `parser.c`), `src/table.c`, `src/node/{bitops,comment,cond,loop,math,multiple_assignment,table,types,unary}.c`, `src/intrinsics/{core,input,memcard,print,string,table,timing}.c`, `src/runtime/{arena,datetime,iters,marksweep,math,memory,string,table,vircon32}.s`, `src/runtime_clobbers.h` (regenerated: adds `__builtin_ipow`), `src/Makefile`, `CMakeLists.txt`. Docs: `--help`, README (en/es/fr), `doc/USAGE.md` section 8 (en/es/fr), `doc/API.md` (en/es/fr), `doc/NaN_boxing.md`, AGENTS.md, man pages (en/es/fr).
- Tests: `testing/intmode/` (6 programs, 123 checks: arithmetic, values, functions and closures, floats and `string.format`, the API, the collector), run by `make tests`; they pass with `--gc none`, `arena`, `arena --gc-check`, `marksweep` and `marksweep --gc-stress`. `testing/run_tests.sh` takes `EXTRA_CFLAGS` (`EXTRA_CFLAGS=--int` runs a float test in integer mode: string checks are dropped and numbers truncated). `make tests` 178/178, ctest 200/200. Run in integer mode, 122 of the float tests pass unchanged; the rest differ by design (fractions truncated, PICO-8/TIC-80 refused, `__rawasm__` that assumes floats).
- **New: optional mark-and-sweep collector, `--gc marksweep`** (off by default; `--gc none` stays the default, `--gc arena` is unchanged). The heap becomes a row of blocks, each with a two-word header (a check word and its size, with free and mark bits). A collection marks from the roots, conservatively: the static words below `HEAP_START` (globals, the multiple-return buffer, the metamethod stack, the scratch pointers) and every word on the stack; a value that points into a block (a table, a closure record, a RAM string) keeps the block, and a raw word does too when it points anywhere inside one. Marking follows the tables' array and hash parts, their metatables and the closures' upvalue cells, with a mark stack in the free gap between the heap and the stack (a rescan pass when it fills). The sweep joins dead and free blocks into free blocks, gives the top of the heap back by lowering the heap pointer, and rebuilds the size bins that `__malloc` reuses. Nothing is moved, so a value never changes address.
- **When it runs:** at the end of a frame (the same safepoints as the arena, `system.wait()` and the game loop's frame end) once about as many words were allocated as survived the last collection (64K words at least); when `__malloc` finds no room (one collection, then the out-of-memory panic as before); and on `collectgarbage()`.
- **`collectgarbage([opt])`** with `--gc marksweep` (or a `--#gc marksweep` hint): `"collect"` (default), `"count"` (KB in use, a float), `"step"`, `"stop"`, `"restart"`, `"isrunning"`. Without the collector it is a compile error that names the option. `arena.*` is refused in marksweep mode, as before in `none`.
- **`--gc-stress`** (with `--gc marksweep`): collect at every allocation, to find a value the collector does not see. Slow; for tests only. Without marksweep it is ignored with a warning.
- `--#gc marksweep` is accepted as a hint; the reserved name in `inc/gc.h` became the mode. In marksweep mode `HEAP_START` is at least 256 words, and `v32sim --heap` reads the free list the same way as before (free blocks keep `[next, size]`).
- `src/runtime/marksweep.s` (new), `src/runtime/memory.s` (`__malloc`, `__mfree` under `;#if GC_MARKSWEEP`), `src/runtime/string.s` (`ftoa` gives back the end of its buffer), `src/gc.c`, `inc/gc.h`, `src/emit.c`, `src/main.c`, `src/ast.c`, `src/intrinsics/collectgarbage.c` (new), `src/intrinsics/core.c`, `src/runtime_embed.S`, `src/runtime_clobbers.h` (regenerated). Docs: README, `doc/USAGE.md` section 7, `doc/API.md`, `doc/FEATURES.md`, `doc/HINTS.md`, `doc/NaN_boxing.md`, AGENTS.md, man pages (en/es/fr; README, USAGE and API in es/fr too).
- Tests: `testing/gc/13_marksweep_basic`, `14_marksweep_churn`, `15_marksweep_frames`. `make tests` passes in the default mode; with `COMPILE="bin/v32lua --gc marksweep"` every test passes except the twelve arena tests, which use `arena.*`.
- **Smaller programs: only the runtime a program reaches is kept.** The runtime library was added to every program by whole file (memory, strings, tables, iterators, `print`, the Vircon32 API, date/time, ...), so even a program that only adds numbers carried about 7000 runtime instructions (some 45 KB of `.vbin`). The compiler now emits the runtime as before and then keeps only the routines and data the program's code reaches, directly or through other runtime routines, as a linker drops unused objects (`src/rtrim.c`, new; called from `generate_program()`). Kept routines are byte for byte the same, so speed does not change (the `primes` benchmark's `--frame-stats` are identical). On the 172 test programs the `.vbin` files total 11.0 MB → 6.0 MB (median 0.51 of the old size; a program with no tables or strings about 0.1); examples: `primes` 67 KB → 39 KB, `breakout` 85 KB → 63 KB, `apidemo_gpu` 48 KB → 10 KB, `celeste.p8` 345 KB → 310 KB, TIC-80 `hello` 111 KB → 75 KB. Data-heavy carts shrink less, since their banks are used.
- **`--no-runtime-trim`** keeps the whole runtime (to compare, or to read it all in the `.asm`); **`--runtime-trim-stats`** prints on stderr how much was kept. The `.asm` says it in a comment above the runtime. The trim keeps everything when the runtime holds a `%`-directive other than `%define` or the program uses `%include`.
- **`__print_string`** (`print.s`, new): prints a boxed string without `tostring`. The out-of-memory and panic-message screens (`memory.s`) and the arena error screens (`arena.s`) use it instead of `__builtin_print`, so a program that never prints numbers does not carry the float formatter for them. Same screens as before (compared pixel for pixel). `src/runtime_clobbers.h` regenerated (adds `__print_string`).
- `src/rtrim.c`, `inc/rtrim.h` (new), `src/generator.c`, `src/main.c`, `src/Makefile`, `CMakeLists.txt`, `src/runtime/print.s`, `src/runtime/memory.s`, `src/runtime/arena.s`, `src/runtime_clobbers.h`. Docs: `--help`, `doc/USAGE.md` ("What the runtime adds") and README step 4 (en/es/fr), man pages (en/es/fr), AGENTS.md. Tests: `make tests` 172/172 and ctest 194/194 as before; with `--gc arena`, `--gc marksweep`, `--gc-stress` and through `v32opt -O3` the same tests pass and fail as without the change.

## 20261205-dev
- **Makefile: the first `make` learns the included files.** The run that writes the `Makefile` writes no dependency file, so the first `make` took the output as current and a changed include went unnoticed. The compile rule now touches a stamp (`NAME.d.made`), and `make` compiles again whenever something else wrote the output last (the generating run, `Make.sh`, a command typed by hand).
- The warnings about a build script that is not replaced or cannot be written are labelled `[Semantic Warning]`, not `[Internal Compiler Warning]`.
- **Build scripts: `--build-scripts[=sh,bat,make]`.** `make` writes a GNU `Makefile` that rebuilds what changed and has a `clean` target; the default is still `sh,bat`. New: `--build-script-dir=DIR`, `-MD` / `-MF FILE` (make dependency file), `--title-opt` (as well as `--titleopt`), and `V32LUA`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON` in the scripts.
- **Build scripts: MEDIAtoVIRCON in the asset conversion.** PNG and WAV go to `png2vircon` / `wav2vircon` as before; MEDIAtoVIRCON stands in when the stock converter is not found (`FORCE_MEDIACONV=1`: always) and converts other media (`.jpg`, `.gif`, `.mp3`, `.ogg`, `.flac`, ...); `MEDIACONV` names the program; BIOS sounds it converts get `--bios`. A declared `a.jpg` is now the file that is converted, also when an `a.png` is beside it. Assets that would become the same `.vtex` / `.vsnd` are told apart (`_2`, `_3`, ...) instead of sharing one (`src/emit.c`, XML names).
- **Build scripts: the same messages as v32as, v32cc and v32c++** (`note: v32opt not used -- skipping the optimized (Opt) build`, `warning: v32opt failed -- skipping the optimized (Opt) build`, `ERROR: NAME is needed to build, but was not found in PATH`, ...). The order is now compile, assemble, convert, pack, with `v32opt` after the compile. `Make.bat` no longer turns `/` into `\` in option values that are not paths.
- `src/buildscript.c`, `inc/buildscript.h`, `inc/v32build.h`, `src/main.c`, `src/emit.c`; `--help`, README, `doc/USAGE*.md`, man pages (en/es/fr). Tests: `tests/xml/build_scripts.sh`, `tests/xml/bios.sh`.
- **Fix: `make tests` passes, and runs as fast as the host allows.** `testing/run_tests.sh` ran v32sim paced at 60 frames a second and never returned from a cartridge that idles forever (the PICO-8 and TIC-80 tests). It now runs `v32sim --turbo` (`--fast` with an older v32sim) with a frame limit (`BOOTFRAMES`, 600 for the BIOS start-up, plus the test's `--@ frames: N`) and stdin from `/dev/null`. The values are compared by name instead of line by line (also `bool_*` globals; strings may contain `:`; a NaN is `nan`), every run gets a blank memory card, `=== EXPECTED TRAP ===` tests run with `--expect-reach`, a test with no expected block only has to run without a CPU error, `--@ stub-sounds: N` writes silent `.vsnd` files for the sounds a test declares, and a failed build step names the test. `tests/loops/for_errors.sh` uses `--turbo` and a frame limit that gets past the BIOS. `special/21_ioport_literal_words` needs v32sim 20261205-dev.
- **Fix: a cartridge title over 63 characters made `packrom` fail** (`ROM title is longer than the maximum of 63 characters`), for example a PICO-8 cart titled after its first comment line. The XML title is cut to 63 bytes (keeping ` [optimized]` on the twin, never splitting a UTF-8 character), with a warning for the regular title (`src/emit.c`).
- **Fix: after `reset()` / `run()` the cart started with another stack pointer than on its first boot** (the BIOS hands a cartridge over with some words on the stack; the restart began at the top of RAM). The start-up code now sets `SP` and `BP` to the top of RAM itself, so every boot starts the same (`src/generator.c`; two instructions at the cart's entry).
- **Tests corrected to the console's behaviour** (checked on the official console logic with the real BIOS, GPU, SPU and memory card, `v32orun --bios --cart`): `v32stdapi/09_random` expected another generator's numbers (the console returns the seed on the first read after `srand()`); `v32stdapi/10_audio_select` and `11_audio_channels` selected and assigned sounds their cartridges did not have, which the console ignores (they now declare silent ones); `api/08_music_channel_cmds` read the write-only `SPU_Command` port and wrote the read-only `SPU_ChannelState` port, both CPU errors on the console, and now checks the channel states that `music.pause/resume/stop` leave.
- **`tools/headless/unittest.py`** checks `bool_*` globals too (it skipped them) and runs the SPU stand-in with `--spu-state`; 2158/2164, the 6 misses being stand-in limits (`tools/headless/README.md`).

## 20261204-dev
- **Test: `testing/math/07_math_random` no longer depends on the generator's sequence.** It compared the values drawn after `math.randomseed(42)` with numbers from another generator (4, 6, 62 expected; the console's gives 3, 8, 24), so it failed with a correct `math.random`. It now checks what holds for any working generator, as counts that are the same on every run: 200 draws of `random()`, `random(10)` and `random(5, 10)` all in range (integers for the last two), every value of the last two seen, both halves of [0, 1) reached, the same seed giving the same 20 draws again, and another seed giving another sequence.
- **Fix: `tools/check_clobbers.py` had the string instructions writing the wrong registers.** `MOVS`, `SETS` and `CMPS` advance CR, SR and DR (R11-R13: v32sim's `decode.c`, the console's own rule), not R0-R2. The analysis counted R0-R2 instead, so a routine that used them and saved R11-R13 itself got a list that was too long, and one that did not save them would have got a list that was too short (none does). Regenerated `src/runtime_clobbers.h`: the only change is `__builtin_pico8_cls`, `R0,R2` → `R0` (it saves R11-R13 around its `SETS`). Found while adding `clobbers=` lists to v32cc.
- **The generated `Make.sh` / `Make.bat` take `V32OPT`, `V32OPT_FLAGS` and `NO_OPT`**, like the scripts v32as and v32cc write (found while writing the v32opt tutorial). The optimizer line was fixed at `v32opt -L lua -O3`; now `V32OPT` names the optimizer (default `v32opt`), `V32OPT_FLAGS` its options (default `-O3`, `-L lua` always added) and `NO_OPT` skips the optimized build (`NO_OPT is set: skipping the optimized build`). With none of them set the scripts build what they built before. They also delete `bin/NAMEOpt.v32` before the optimized build, and again when it fails, so after a build that skipped or failed it, `bin/` never holds the twin of an older program. `src/buildscript.c`; `doc/USAGE*.md` section 6; test `tests/xml/build_scripts.sh` (the three variables against stub tools).

Found while writing the v32sim tutorial's chapter on Lua debugging.
- **Fix: `-g` marked the runtime library with the program's last line.** After `;@src -` (the end of the user's code) `src_marker_end()` left the current line set, so the runtime routines that are emitted one instruction at a time (`__malloc`, `__malloc_bump`, `__strcat_alloc`, ...) got `;@src FILE:LASTLINE` again. In v32sim a backtrace taken inside the allocator (a watchpoint on the heap pointer) showed `game_loop (game.lua:LAST)` on top of the real caller, and `step` could land on the wrong line. The line is reset after `;@src -` (`src/emit.c`); the runtime now has no source line (`??` / `-` in the debug files). The generated code is unchanged: the 225 programs of `testing/` compile to the same instructions with and without `-g` (only `;@src` lines differ). Test: `tests/debug/src_markers.sh` (ctest `debug/src_markers`).

## 20261203-dev
- **Docs: `spr()`'s `x`, `y` place the region's hotspot**, not its top-left corner (`doc/API.md`, es, fr). The two are the same only for a region that has the default hotspot.

## 20261128-dev
Fixes found while writing a tutorial against the code.
- **Docs: `spr()` rotates clockwise.** `doc/API.md` (and es/fr) said counter-clockwise; the GPU, and so `spr()`, turn the sprite clockwise on screen (checked in v32sim: a mark at the sprite's top-right moves to the bottom-right at 90). The unit is **degrees**: the runtime multiplies by pi/180 before writing `GPU_DrawingAngle` (radians, also clockwise), so `ioports.gpu.angle` takes radians and `spr()` degrees. The runtime is unchanged; the comment in `src/intrinsics/vircon32.c` is corrected.
- **Docs: `math.random` is the hardware RNG.** `math.random()` reads and `math.randomseed()` writes `RNG_CurrentValue`, the same register as `ioports.rng.value` / `.seed`, so they share one generator (the docs said they were independent). Also documented: sign dropped, seed 0 ignored, a non-number seed uses the clock. `lib/misc.lua` header updated.
- **Fix: `--#tilemap` paths are relative to the source file**, like texture and sound paths (they were read from the current directory). The error no longer says `--#include`: `--#tilemap 'M': could not open 'x.csv' (a tilemap path is relative to the source file's folder, not to the current directory; tried 'dir/x.csv')`. New `path_beside()` in `src/pathutil.c`.
- **`os.*`, `io.*`, `coroutine.*` and `("%d"):format()` are compile errors** instead of lookups that did nothing: `'os.time' is not supported: v32lua has no 'os' library (...)`, `string method ':format()' is not supported (...)`. Only reads of the undefined library are diagnosed: a program that assigns its own global `os`, or has a local/parameter of that name, is unaffected; same in the PICO-8 and TIC-80 modes. The string-method check applies to string literal receivers only. Code: `diagnose_missing_library` / `diagnose_string_method` in `src/node/types.c`.
- **Malformed `--#` hints are reported.** An unreadable `--#texture` / `--#sound` / `--#tilemap` / `--#include` (bare or single-quoted path, unclosed quote) is an error (`--#texture: cannot read the hint '...'; expected --#texture NAME "path" ...`); a `--#title` without quoted text, a hint missing its value (`--#rate: missing value; hint ignored`) and an unknown hint name (`unknown hint '--#foo' ignored (...)`) are warnings. `--###` banners are not reported.
- **Fix: a warning raised while parsing re-read lines.** `compiler_warning` rewound `yyin` to print the source line and did not restore the lexer's position, so any warning from the parser (the new hint warnings) made the rest of the file parse twice ("Function 'main' is defined more than once"). The position is restored now.
- **`--#api "vircon32"` is accepted** (also `native` and `v32`), the same values as `--api`; the unknown-API error lists them.
- **`-o` creates missing folders** (`-o obj/x.asm` makes `obj/`), POSIX `mkdir` / Windows `_mkdir` (`path_make_parent_dirs` in `src/pathutil.c`); a failure is `Could not create the output folder '...'`.
- **The `main()` "no WAIT" warning follows calls.** It looks through direct calls to user functions, transitively (recursion safe). Not found: `main(): no WAIT or ioports.gpu.sync() found in main() or in the functions it calls`; not found but main or a callee also calls through variables, tables or closures (which it cannot follow): the same text plus a note that it is only a note. (`emit_main_wait_status`, `src/emit.c`; only a WAIT instruction counts, not the text in a string.)
- **Stale comments:** `lib/time.lua` no longer says there are no bitwise operators; `doc/DEBUGGING.md` describes the 5-word table header (word 4 = metatable) instead of 4 words / 16 bytes.
- **`demos/v32_breakout`:** `FONT_CHAR_WIDTH` is 10 (the BIOS font is 10x20), so centered and right-aligned text is placed correctly.
- Tests: `tests/hints/hints.sh` (ctest `hints/diagnostics`; no DevTools), `testing/special/30_user_defined_stdlib_names.lua`, `testing/fail/{os,io,coroutine,strformat,hint_texture}00.lua`; `tests/xml/build_scripts.sh` expected `v32opt -O3` where the generated script has said `v32opt -L lua -O3` for a while. The unit suite is 2123/2138 headless (the same 15 SPU/RNG misses as before, plus the 5 new tests passing).
- **Follow-ups from the tutorial review.**
  - **`debug.*`, `utf8.*`, `package.*` are compile errors** like `os`/`io`/`coroutine` (same rules: only reads of the undefined library, a user-defined `debug`/`utf8`/`package` is untouched, also in the PICO-8/TIC-80 modes). `'debug.traceback' is not supported: v32lua has no 'debug' library (for tracebacks and breakpoints use the v32sim debugger, for arena escapes build with --gc-check, to show a value use print(x, y, value)). A program that defines its own 'debug' table is not affected`; `utf8` points to `string.byte`/`string.sub`/`#`, `package` to `--#include`. Checked and left alone: `require`, `load`, `dofile`, `loadfile`, `loadstring`, `collectgarbage`, `select`, `pcall`, `error`, `assert`, `unpack` calls were already `Undeclared function` errors. Tests: `testing/fail/{debug,utf8,package}00.lua`, `tests/hints/hints.sh`.
  - **`-b` (BIOS) needs exactly one `--#sound`**, as `packrom` does (v32lua allowed none, and the cart then failed to pack). New: `Compiler Error: -b (BIOS) requires exactly one --#sound (found 0); packrom refuses a BIOS with no sound or with more than one`; the texture message got the same suffix (`requires exactly one --#texture (found N); packrom refuses ...`). `--help`, `doc/USAGE*.md`, the man pages and AGENTS.md updated. Test: `tests/xml/bios.sh`.
  - **Fix: `math.randomseed(-5)` seeds like `math.randomseed(5)`.** The runtime only cleared the sign bit (two's complement), so `-5` became 2147483643. `__builtin_randomseed` (`src/runtime/math.s`) now takes the absolute value of the integer seed; 0 is still ignored, a non-number still seeds from the clock, `ioports.rng.seed = x` is the raw port write (sign bit cleared only). `doc/API*.md` say so. Test: `testing/math/11_randomseed_negative.lua`.
  - **`--gc-check` checks every open arena**, not only the innermost: a table made in an outer arena stored into a global (or an older table) while an inner arena is open is reported (`__arena_check_core` scans `ARENA_STACK`; the panic screen shows the start of the arena the value belongs to). `__arena_check_*` use R3 now (saved by the wrappers; `src/runtime_clobbers.h` regenerated). Docs: `doc/USAGE*.md` section 7. Tests: `testing/gc/10_arena_err_inner_into_outer.lua`, `11_arena_err_outer_global.lua` (traps), `12_arena_check_nested_clean.lua` (no false positives).
- v32sim's home is now https://github.com/wedge1020/v32sim (links in the READMEs and `doc/USAGE*.md`). `make version VERSION=20261128-dev` re-stamped the header, the man pages and `doc/DEBUGGING.md`.

## 20261126-dev
- **Release prep.** New top-level `.gitignore`: build outputs (`bin/`, `src/*.o`, the test and demo products under `testing/` and `demos/`), `*.zip` and `*.patch`. The committed generated `src/parser.c`, `src/lexer.c` and `inc/parser.h`, the test fixtures and `demos/primes/*.xml` are not ignored.
- `make archive` names the zip after the first 8 characters of `VERSION` (it used today's date), includes `.gitignore` and excludes `*.zip`, `*.patch` and `.DS_Store`; `make clean` also removes `*.patch`.
- `make install` creates `~/bin` when neither `~/bin/bin.<arch>` nor `~/bin` exists, instead of skipping silently.
- `make version VERSION=20261126-dev` re-stamped `inc/v32lua.h`, the three man pages (English, Spanish, French) and `doc/DEBUGGING.md`; `.github/release-notes.md` mentions `--gc arena`; the README tables (en/es/fr) describe the `archive` rule accurately.

## 20261124-dev
- `v32lua --help` fits an 80-column terminal (no line over 79 columns; option descriptions start at column 21, an option too long for its column gets a line to itself). The code-generation switches (`--no-direct-calls`, `--no-inline`, `--no-hints`) have their own "Code generation:" section instead of sitting under "Build scripts:", and the TIC-80 `--tic80-commit` / `--bdr-step` and `--skip-fn` / `--hook-fn` moved to the cartridge options with the other `--#` hint overrides. The texts are the same apart from capitalisation.
- **Fix: "label `__pico8_sgn_done_26` has already been declared" (and the same for `math.atan2` and PICO-8 `stat()`).** `get_next_label()` counts per function, so a label built from it must also carry the function's name; `sgn()`'s (`__pico8_sgn_done_N`), `atan2()`'s (`__atan2_ok_N` / `__atan2_done_N`) and `stat()`'s mouse-dispatch labels (`__stat_general_N` / `__stat_done_N`) did not, and a cart whose 27th `sgn()` fell in a second function failed to assemble (found on nanoman.p8, a PICO-8 cart, with every compiler since the label scheme). They are now `__<function>_sgn_done_N`, `__<function>_atan2_ok_N`, ... like every other per-function label; the other `get_next_label()` users already were.
- **PICO-8 `menuitem()` no longer allocates, so it is safe inside an arena.** It kept its five slots in a table made on first use plus a `{label, cb}` table per item; called from a frame wrapped in an arena (nanoman.p8 calls `menuitem(1)` from its title screen), `--gc-check` stopped on the store into the global list, and without the check the menu would have read freed memory after the release. The slots are now ten fixed globals (`__p8_mi_l1`..`5`, `__p8_mi_c1`..`5`) read by the pause menu through `__p8_menuitem_get(i)`; a label or callback made inside an arena is now the cart's own escape and `--gc-check` reports it at the store like any other. The prelude also follows `needs` to the end of a chain now (menuitem -> `__p8_pausemenu` -> `__p8_menuitem_get`), not one link. Test: `testing/special/29_pico8_menuitem_arena.lua`. Verified: the whole `testing/` suite (2124/2139, the 4 SPU/RNG misses) unoptimized and through v32opt 20261124-dev at -O1 and -Os.
- doc/USAGE.md section 7 (and es/fr): "Measuring the heap" follows v32sim 20261124-dev's second pass -- the same `HEAP` lines from `v32sim --heap` and `v32orun --heap` (also with `-q`), `free=`/`blocks=` for the free lists so that `used - free` is live memory, and the two runners' frame numbering. AGENTS.md, `memory.s` and `gc.c` note that v32sim decodes the heap, arena and free-list words: changing their names or layout means telling v32sim. Checked: `--heap`'s `free=65 blocks=6` on a test cart matches a walk of the free lists in a RAM dump, and `FREE_MASK` matches the non-empty bins.
- doc/V32FFI.md section 5 (FFI memory and arena rules, settled with v32cc; the FFI itself is still unimplemented): with the FFI, C keeps the bottom of RAM (word 0 is its null pointer, globals from word 1) and all of v32lua's RAM moves above the reserve; v32cc 2026-11-24's `--ffi-c-heap=WORDS` link option writes `;;FFI_MAX_MEM` and `;;FFI_C_HEAP` (words) at the top of the linked `.asm`, which v32lua will read; the C heap lives in the reserve; rules for Lua values held by C across `arena.release`. Also corrected: the marshalling (a Lua number is a plain float -- the old `AND 0x003FFFFF` / `OR 0x7FF00000` would destroy it) and the memory map's end (`0x003FFFFF`). v32lua's reader for those lines is not written yet (the old one in `src/ast.c` is commented out).
- **Fix: the numeric-`for` panic screen showed the wrong message.** `__runtime_error_for` (`src/runtime/exec.s`) took the message in R1 and read it after its first `CALL __builtin_print`, which overwrites R1 (the X coordinate) and does not restore it, so the second line drew garbage (an empty line, `?4???3?`, `????` for the start / limit / step cases) instead of "'for' initial value must be a number" and the like. The message now goes to the frame with the value (`[BP-2]` beside `[BP-1]`). Found from v32opt: its dead-register pass deleted the `MOV R1, __const_str_err_for_*` before `JMP __for_number`, rightly, since nothing read that R1 before it was overwritten; with the fix the store is used and v32opt keeps it. Test: `tests/audit/panic_text.py` (in `run_all.sh`) runs the three cases headless and reads the message row back from the GPU log (`runlua -g`): all three failed before, pass now, also through `v32opt -L lua -O3`. No other runtime routine reads a register after `CALL __builtin_print` (checked over `src/runtime/*.s`).
- `tests/audit/run_all.sh`: its clean-up deleted every file that is not `.lua` / `.p8` / `.sh` / `.md`, which included `hints/check_hints.py`; `.py` files are kept now.
- Verification with v32opt 20261124-dev (which fixes two register bugs found with this suite: an input read after a save pair, and a loop promotion into a register the body POPs into): the whole `testing/` suite headless on v32sim's oracle gives the same result at `-O1`, `-O2`, `-O3` and `-Os` as unoptimized, test for test (151/166 files pass in the default mode; the 15 others fail the same way unoptimized: the `v32stdapi/` files and `math/07_math_random`). With `--gc arena --gc-check` likewise, apart from where `gc/09_oom_handler` stops after running out of frames (it does unoptimized too: `--gc-check` on top of its `--#gc arena` slows it past its 700 frames).
- **Every runtime routine the compiler calls now gets its `;@fn ... clobbers=` hint.** `tools/check_clobbers.py` only looked for `CALL __name` in the compiler's C, so the six routines reached through `emit_runtime_call_intrinsic()` -- `__arena_release` (a literal name) and `__builtin_setmetatable`, `__builtin_getmetatable`, `__builtin_rawget`, `__builtin_rawset`, `__builtin_rawlen` (from the `{ "name", nargs, "__routine" }` table in `intrinsics/core.c`) -- had none, and v32opt treated their calls as clobbering everything. The script also reads those two forms now; `src/runtime_clobbers.h` regenerated (`__arena_release` is `R0-R2`). Reported by v32opt 20261124-dev.
- **`;@fn __malloc ... nonzero` (and on `__malloc_owned`)**: says outright that R0 is never 0 on return (doc/HINTS.md), so v32opt can stop inferring it from `__malloc_owned` being defined. Tools that don't know the attribute ignore it.
- **`--gc-check` under v32opt**: `__arena_check_core` read its R1 input (the container) after a `PUSH R1 / CALL __arena_value_addr / POP R1` save, which v32opt 20261124-dev's input analysis read as "R1 is not an input"; it removed the caller's `MOV R1, [BP+3]` and every checked store then panicked as an escape at -O1 and above. `__arena_value_addr` now leaves R1 alone (clobbers R0, R2) and the save is gone. Checked: the whole `testing/` suite through v32opt -O2 (default mode) and -O3 (`--gc arena --gc-check`) on v32sim's oracle -- all `testing/gc` tests pass, and the 9 tests that fail are the same at -O2 and -O3 and with the 20261120 and earlier compilers: the 5 known misses plus 4 that failed only optimized (`special/13_metatables`, `tables/19_index_computed_key`, `tables/20_index_known_number_key` from -O1, `special/26_pico8_stat` from -O2). Those were v32opt bugs, fixed in v32opt 20261124-dev (see the verification entry above). One thing blamed on v32opt here was v32lua's own: the `MOV R1, __const_str_err_for_*` that its dead-register pass removed really was dead -- see the numeric-`for` panic message fix above.
- **Block reuse in every `--gc` mode (also the default `none`).** When a table outgrows its array part or its hash part, the old block is now given back to the allocator (`__mfree`, `src/runtime/memory.s`) instead of being abandoned, and `__malloc` reuses such blocks for later allocations of any kind (strings, tables, closures...). Free lists by size class: bin k holds free blocks of 2^k .. 2^(k+1)-1 words; `__malloc` first tries the first 4 blocks of the request's own bin (first fit; this is where same-size table blocks are found: arrays are 8, 16, 32... words, hash parts 18, 34, 66...), then the head of the smallest non-empty larger bin, and splits a block, returning a remainder of 2 or more words to its bin; otherwise it bumps the heap top as before. Reused memory is not zeroed; every allocation site initialises what it allocates. Cost: 23 fixed RAM words (`FREE_MASK` + 22 bin heads) and 2 instructions per allocation while nothing has been freed yet; cycle counts over 600 frames of five demo carts (Celeste, froggo, BlasTIC, Superblock Adventure, Witchem Up) are within +-0.5% of the previous version. Measured (`testing/gc/04_block_reuse.lua`): a table grown one element at a time to 64 elements costs about 75 heap words instead of about 128 (header 5 + arrays of 8+16+32+64). With `--gc arena` there is no reuse while an arena is open (objects made in an arena must lie above its mark) and a block freed inside an open arena is not kept (the release frees it anyway); blocks freed outside arenas, or below the outermost open mark, are reused once no arena is open. This is NOT a garbage collector: only blocks the runtime knows to be garbage are freed (outgrown table parts, the unused tail of number text); dead tables, strings and closures are still never freed in `--gc none`, so the advice to reuse tables stands. PICO-8 `stat(0)` still reports the heap top, so freed-and-reusable words count as used there. This corrects the 20261120-dev claims that `--gc none` generates exactly the code and RAM it did before and never frees. See doc/USAGE.md section 7.
- **`tostring(number)` (and other uses of the fresh number-to-text buffer) keeps only the words its text needs.** It allocated 48 words per call and kept them all; the unused tail is now given back (the heap top is lowered when the buffer is the newest block, otherwise the tail is freed to the lists). Measured: about 4.9 words per `tostring(i + 0.5)` instead of 48. The two shared scratch buffers used by `print`, `string.format` and `..` coercion are unchanged.
- **Fix: programs including `lib/string.lua` failed to assemble.** The runtime label `__ftoa_return`, added in 20261120-dev, collided with the label the compiler generates for the end of a user function named `ftoa` (`__NAME_return`), and `lib/string.lua` defines `ftoa`. The runtime label is now `__ftoa_tail_done`. Rule for runtime authors (AGENTS.md): runtime labels must not end in `_return` or `_skip`, or look like `_mvpad_N` / `_mvarg_N`, the suffixes generated for user functions.
- Internals: `__mfree` (stack: `[BP+3]` = raw block, `[BP+2]` = size; preserves every register; drops blocks under 2 words); `__malloc` keeps its R0-R3, R6 clobber contract. Verification: the whole `testing/` suite headless is 2101/2123 in the default mode (the same 5 known misses as before: the 4 SPU/RNG tests and `16_table_large_array`, which ran out of `unittest.py`'s default 30 frames -- it now sets `--@ frames: 150` itself, see the `unittest.py` entry below); with `--gc arena --gc-check` the result was the same.

- **`unittest.py`: per-file frame cap and expected-trap tests.** A header line `--@ frames: N` sets that file's frame cap (wins over `-f N`, which stays the default, 30). A `=== EXPECTED TRAP ===` block with `label: NAME[,NAME2]` (inside the `--[[ ]]` comment, before any EXPECTED OUTPUT block) runs the cart with v32orun's `--expect-reach` (v32sim 20261124-dev) and passes when a label is reached (one test in the total; with an EXPECTED OUTPUT block as well, the globals are checked too). `testing/run_tests.sh` (v32sim) skips trap-only files. New tests: `testing/gc/06_arena_err_double_release` (`__arena_err_mark`), `07_arena_err_depth` (`__arena_err_depth`), `08_arena_err_escape` (`--gc-check`, `__arena_err_escape`), `09_oom_handler` (`__oom_handler`, `--@ frames: 700`); `testing/tables/16_table_large_array` now carries `--@ frames: 150` and passes without `-f`.
- `make archive` writes `../v32lua-project-YYYYMMDD.zip`; `make clean` removes it (and the undated name).

## 20261120-dev
- **`--gc arena`: explicit arenas, with `arena.mark()` / `arena.release(m)` / `arena.used()` and `--gc-check`.** The heap never freed anything, so a game that built strings or tables every frame ran out of memory. With `--gc arena` (or `--#gc arena`; the CLI wins) a program can open an arena with `m = arena.mark()` and free everything allocated since with `arena.release(m)`, in a few instructions whatever the amount; marks nest up to 16 deep and releasing an outer mark closes the inner ones (a release of something that is not an open mark, or a 17th mark, shows a red `ARENA ERROR` screen). Works in every API mode. Tables made before the arena that grow inside it get their new array/hash block pinned, so the release never leaves an old table pointing into freed memory (the arena's other garbage below the pin stays allocated); the runtime's long-lived buffers (PICO-8/TIC-80 RAM, `pmem`, banks, a promoted tilemap) are always pinned, and the two number-to-text scratch buffers are allocated at boot in arena mode. The rule is that nothing that outlives the arena (a global, an older table, an upvalue or outer local) may keep a value made inside it; `--gc-check` (`--#gc-check`) panics at such a store (globals, upvalue writes, every table store, `setmetatable`), at about 9% more cycles in a table-heavy PICO-8 cart, so it is for development builds. `--gc none` is the default (`V32LUA_DEFAULT_GC`, `V32LUA_DEFAULT_GC_CHECK` in `inc/config.h`) and generates exactly the code and RAM it did before; `--gc marksweep` is reserved and rejected; `arena.*` without arena mode is a compile error. Both options go into the generated `Make.sh`/`Make.bat`. Tests: `testing/gc/` (basic, pinning, check without false positives). See doc/USAGE.md section 7 and doc/API.md.
- **Fix: running out of memory could corrupt RAM instead of reaching the out-of-memory screen.** (1) `__malloc` returned 0 when the heap would run into the stack, and about half of its callers (`string.sub`/`upper`/`lower`/`rep`/`format`/`gsub`, `split`, date formatting, ...) never checked, so they wrote their result over RAM word 0 (the heap pointer) onwards; `__malloc` now goes to the out-of-memory panic itself and never returns 0. (2) String concatenation (`..`) had no check at all: it bumped the heap pointer by hand, so a long enough `s = s .. c` loop wrote over the stack; it now allocates through `__malloc`. (3) `table.concat` of an empty range returns a shared ROM empty string instead of allocating one word each time. Applies to every mode.
- **Boot-time cartridge layout check.** Function values are NaN-boxed with a 22-bit ROM offset and a closure is a function-tagged value with bit 21 set, so a plain function whose code sits 2M words (8 MB) or more into the ROM would have been called as a closure record, and a string literal past 4M words cannot be addressed. The entry vector now compares two labels the assembler resolves (`__v32lua_code_end`, `__v32lua_rom_end`) once at boot and shows `CART ERROR: PROGRAM CODE EXCEEDS 2M ROM WORDS` or `CART ERROR: PROGRAM DATA EXCEEDS 4M ROM WORDS` instead of misbehaving later. Practically unreachable for real carts. See doc/NaN_boxing.md.
- Internals (heap modes): new `src/gc.c` / `inc/gc.h`, `src/runtime/arena.s` (emitted only in arena mode) and `src/intrinsics/arena.c`. Runtime `.s` files can now bracket lines with `;#if NAME` / `;#if !NAME` / `;#else` / `;#endif` (nestable; names `GC_ARENA`, `GC_NONE`, `GC_CHECK`), resolved by `emit_embedded_asm()`; `tools/check_clobbers.py` sees the markers as comments and so computes clobbers over all branches (a safe superset for v32opt's `clobbers=` hints), and `src/runtime_clobbers.h` is regenerated. `__malloc_owned` (R0 = owning object, 0 = long-lived runtime buffer) is `__malloc` plus the owner, used by the table grow paths and the runtime's persistent buffers; without arena mode it is a second label on `__malloc`. `gc_emit_safepoint()` is called at every frame end (beside the v32io hooks) and emits nothing yet: the hook for a future collecting mode. `__panic_with_message` is an allocation-free red panic screen. Verification: the whole `testing/` suite headless (`tools/headless/unittest.py` on v32sim's oracle) in the default mode is identical to before (2076/2098 before, 2094/2116 with the 18 new checks; the same 5 known misses: the 4 SPU/RNG tests and `16_table_large_array`, which needs `-f 150`); the whole suite compiled with `--gc arena --gc-check` also passes, except that `16_table_large_array` runs out of its 30 frames (it passes with `-f 150`). Celeste, froggo, BlasTIC and Superblock Adventure run 300 frames of random input with no trap in both modes.
- New `--tic80-commit` (TIC-80 API): the drawing calls are queued while `TIC()` runs and replayed in one burst when it returns (at once if the rest of the hardware frame can hold it, else on the next frame), so a `TIC()` that spans several hardware frames no longer shows a cleared or half-drawn screen. `peek`/`poke`/`memcpy`/`memset` (below 0x10000), `mset`, `fset`, `sync` and a raw-color `cls()` replay the queue first; a queued `print()` still returns its width. On BlasTIC's battle screen every presented frame is complete (tests/audit/commit). See doc/TIC80.md.
- Fix: plain `print(x, y, text)` (Vircon32, PICO-8 shorthand and every non-TIC-80 program) drew a single glyph with a garbage advance since the TIC-80 print-scale change. `__bios_print_text` tested its zoom flag with `JF`, but every global is initialised to nil, which is not 0, so every print took the zoomed path. The flag is now tested against an explicit raw 1 (tests/audit/plainprint).
- `X and X[k]` where X is the same side-effect-free read of variables/literals (the `map[r] and map[r][c] or D` idiom, `t.a and t.a.b`) reads X once: the right operand starts from the value the left operand left in the result register. Not applied in programs that use `setmetatable` (an `__index` function could observe the second read). About 10% on BlasTIC drawMap (testing/tables/21).
- Inline `t[i]` array reads are tighter: the table payload is computed once, the range test is a single fused check, and the "is it a number" test is skipped when the key is provably a number (literal, arithmetic, number local / for variable). About 3% on BlasTIC drawMap. NaN, 0, negative, fractional and too-large keys still miss correctly (testing/tables/20).
- Calls to named (static) functions are now direct `CALL __function_NAME` instead of going through the `__builtin_exec` trampoline (about 2.7% on BlasTIC BATTLE). `--no-direct-calls` restores the old path.
- Small functions whose body is a single `return <expr>` (at most 16 AST nodes, no loops/calls to themselves) are inlined at call sites when every argument is a simple expression (literal, local/global name, or simple arithmetic). Parameters are bound to the caller's argument expressions, evaluated in the caller's scope. `--no-inline` disables it.

- **TIC-80 `rect` / `rectb`: leaner runtime path.** `__builtin_tic80_rect[b]` no longer builds a BP frame (arguments are read relative to SP), tests width and height together (`IMIN`, one compare), and the draw routine computes the zoom as `n * 0.875` (2.625 / 3, exact; it was `n * 2.625 * 0.333333333`) and the position with integer math (`(21 n + 4) >> 3` = floor(2.625 n + 0.5)) instead of five float/convert steps per coordinate. A filled rectangle goes from ~66 to ~52 instructions in the runtime. Measured on BlasTIC BATTLE (headless): ~1.6% of the cycles (~823k -> ~810k per game frame); the runtime part of `rect` is now ~8% of the frame, the rest of a `rect` call's cost is evaluating its arguments at the call site. Test: `tests/audit/rectpix/check.sh` (all 240x136 TIC-80 pixels against an independent model: filled, 1-pixel, border, clipping on all four edges, fractional arguments, zero / negative sizes); the older runtime passes it too.
- **Table reads: fewer calls to the general lookup.** (1) `t[expr]` with a computed key (`sp[i+1]`, `t[f(x)]`, `warn[c*100+r]`) used to always CALL `__builtin_table_get`; the table is now pushed while the key is evaluated, popped, and the inline array-part read used for `t[i]` applies (a key that is not a whole number in range still takes the CALL). (2) A `t.field` / `s:sub()` read whose first hash slot is empty (the field is absent) answers nil inline instead of calling `__builtin_table_getk` (a table with a metatable still asks the general routine). (3) A string receiver with a string-library name (`s:sub`, `len`, `upper`, `lower`, `rep`, `byte`, `find`, `reverse`, `gsub`) resolves to its method wrapper at the call site instead of walking `__builtin_string_method_lookup`'s chain of name compares. (4) `__builtin_table_get` probes the hash part inline for number keys (0, negatives, fractions, keys past the array, sparse `y*100+x` keys) instead of going through `__table_hash_find` / `__table_hash`. (5) The `ipairs` iterator reads the array part directly. Measured on BlasTIC BATTLE (headless, cycles per presented game frame): 905k -> ~820k (-9%); `__builtin_table_get` 11.2% -> 4.1% of cycles. Test: `testing/tables/19_index_computed_key.lua` (computed keys, holes, 0 / negative / fractional keys, a metatable's `__index` answering for holes, 50 sparse numeric keys with 50 misses, string methods on strings and on a table with a `sub` field). Baseline (older) compiler passes the same test, so the expected values are the language's, not the new code's.
- **TIC-80 `print`: `scale` and `smallfont` honored, 6-pixel advance.** `print(text, x, y, color, fixed, scale, smallfont)` took only four arguments and drew every glyph unzoomed at the BIOS font's 10-pixel advance (3.8 TIC-80 pixels), while the width it returned assumed 6 -- so text came out narrow and scaled titles (BlasTIC's logo: `print(ch, x, y, col, true, 3)`) were drawn at scale 1. Each glyph is now drawn zoomed (x 1.3125 * scale, y 0.984 * scale; small font 0.79 / 0.82) and advances 6 TIC-80 pixels * scale (4 for the small font); the returned width is `#text * 6 * scale` (`* 4` for the small font). `fixed` is accepted and ignored (the font is always fixed-width). Other `print` calls (PICO-8, plain Lua) are unchanged; the zoom state is four globals (`PRINT_EX_*`) read by `__bios_print_text`, so every program now carries four more RAM words. Test: `tests/audit/printscale/check.sh` (bounding boxes at scale 1 / 3 / small font and the returned widths, on a screenshot).
- **Screen RAM: a row's base color is drawn once.** A row segment of 24 or more bytes is first filled, as one run, with the color most of a 16-pixel sample has (a majority vote of 8 bytes spread over the segment); the runs of that color are then skipped, so every pixel is the same and a row costs 1 + (runs of the other colors) draws at most. A dithered test image: 6080 draws for 10297 runs (-41%); BlasTIC's cutscene art (8+ colors, mostly 1-pixel runs): about -17%, and no change in cycles (the vote costs about what the skipped runs saved). Fixed while testing: the row's Y position is now set before the first draw of the row. Test: `tests/audit/screenbase/check.sh` (all 240x136 pixels of a dithered / noisy / banded image against palette colors computed independently, plus the draw count). Measured on BlasTIC's cutscene: the screen-RAM backdrop is essentially the whole cost -- `--skip-fn showBackdrop` takes it from ~200k cycles and ~2000 draws per hardware frame to ~29k and ~250.
- **`--hook-fn FN=HOOK` and `tools/tic80_pcm_capture.py`: music a TIC-80 cart synthesizes itself.** `--hook-fn` (also `--#hook-fn`, repeatable) inserts `if HOOK(<FN's parameters>) then return end` at the top of FN's body, so a function can be intercepted without editing the cart (the hook returns `true` to take the call over; `Obj.method` names work like `--skip-fn`'s). The tool uses it to replace a software synth (BlasTIC's `updateMusic()`: 128 samples a frame at 7680 Hz into RAM at 0x14E24, ~8 frames of CPU per frame of sound, and nothing to stream a RAM buffer to) with sounds rendered offline: for each `--event` (a call of the music function, e.g. `startSong(3,true)`, `startSong(1~,true,MOODS.calm)` with `1~` a wildcard) it compiles the cart with a driver, runs it headless with the SPU port log as the sample sink, and writes a `.vsnd`. Calls the cart makes to the music function while the sound renders (the next song; the same one, to loop) are skipped and recorded with their position; the generated hooks (`<stem>_pcm.lua`, compiled via the generated `<stem>_pcm_main.lua` that includes the cart) play the sound on SPU channels 8-11 (sfx 12-15), replace the mixer with a tick that fires the recorded follow-ups at the same position of the sound (a crossfade overlaps as the synth's did), and fade out the music a game call interrupts (`--fade`). The functions' own bodies still run, so the cart's bookkeeping keeps working. BlasTIC: 12 songs, 3 moods and the explosion = 17 sounds, 60 MB at the default `--upsample 2`, ~10 minutes to render on 2 cores; on the console logic the title song starts at frame 311 and the follow-up into song 2 comes exactly 3367 frames later. Limits: follow-ups to the nearest 128 samples; mixer effects tied to other game state (the music ducking under an explosion) are not reproduced. Tests: `testing/special/22_hook_fn.lua`, `tools/test_tic80_pcm_capture.py` (synthetic synth cart: follow-up timing, interrupt fade and cancelled follow-up, on the real BIOS).
- **TIC-80 `BDR(row)` (per-scanline callback).** A cart that defines `BDR` now has it called before each screen row is drawn from screen RAM (`row = y + 4`, the console's scanline numbering); whatever it pokes into the palette (0x3FC0, e.g. BlasTIC's sky gradient on entry 11) is in force for that row, and the next rows. The renderer rebuilds only the color-table entries whose palette bytes were written since the last call (`TIC80_PALETTE_DIRTY` is a mask of colors, set by `poke` into 0x3FC0-0x3FEF; `memset`/`memcpy` and `sync` set all 16); a cart without `BDR` pays nothing (a one-word test per row). `--bdr-step N` / `--#bdr-step N` calls it on every Nth row only (default 1 = every row, exact), the palette it set holding for the rows between: a Lua `BDR` costing ~1500 cycles a row would otherwise eat 200k+ cycles of the 250k budget over 136 rows. Limits: only draws from screen RAM see it; `spr`, `rect`, `print` and the other GPU calls draw at call time with the palette as it is then (they are not scanline-timed). Measured on BlasTIC's cutscene: a Lua `BDR` is ~13% of the cycles (about 60k per presented frame) and `--bdr-step 4` cuts that to ~4%; the console presents a frame only when the game's frame is done, so a game frame just over 250k cycles takes two hardware frames (the cutscene is at ~300-450k: 30 fps, whatever BDR costs). Tests: `testing/special/21_tic80_bdr.lua`, `tests/audit/bdr/check.sh` (screenshot: red = 4 * row at step 1, held per group at step 4).
- **TIC-80 `sync()` memory banks.** `sync(mask, bank, tocart)` was a no-op, so a cart that keeps data in banks 1-7 read the wrong data (BlasTIC's backdrops, packed in `<MAP1>`/`<MAP2>`, came out as noise). Now `-- <MAP1>` ... `-- <MAP7>` (and TILES, SPRITES, FLAGS, PALETTE with a bank digit) are read -- from `.lua` projects by a text scan (the lexer's section tags are letters only, so to it they stay comments) and from binary `.tic` carts (bank > 0 chunks) -- and emitted as bank images next to bank 0's own (only when the program calls `sync`). `sync` copies bank -> RAM, or RAM -> bank with `tocart = true`, for mask bits 1 tiles, 2 sprites, 4 map (the live map buffer and its RAM mirror at 0x8000, one `MOVS` each), 32 palette (0x3FC0, so it feeds the screen-RAM colors), 64 flags; mask 0 = all; 8/16 (sfx/music) are accepted and ignored. A bank the cart lacks reads as zeros (the palette is left alone); `tocart` keeps the saved bank in a heap buffer, made on first use. Limit: only RAM changes -- `spr()` still draws the sheet built from bank 0 at compile time. BlasTIC's title screen and menu now draw. Tests: `testing/special/20_tic80_sync_banks.lua`, `tests/audit/ticbanks/check.sh` (a synthetic `.tic` with two map banks).
- **Screen RAM draws faster.** `__tic80_scr_render` scans a row in one tight loop (a byte equal to the current run's just lengthens it) and draws each run with inline integer position math (the Y scale and position once a row): about 2.7x fewer cycles on a dithered backdrop (BlasTIC's title: ~320k -> ~240k a frame, 3000 runs; it overran the 250k budget before).
- **TIC-80 screen RAM (0-0x3FBF) is drawn; `cls` follows the RAM palette.** The 240x136 screen is 4 bits a pixel in RAM (low nibble = left pixel, 120 bytes a row); carts that `memcpy` an image or `poke` pixels into it drew nothing. Writes there (`poke*`, `memset`, `memcpy`) now draw at once, as horizontal runs of one color, one `DrawRegionZoomed` per run (`__tic80_scr_render`); the swatch bank gained a white swatch (region 528, `vtex_generator.c`) that is tinted with `GPU_MultiplyColor` from the **RAM palette** (3 bytes a color at 0x3FC0), so a cart that pokes its palette (BlasTIC's `fadePal`) is honoured for these draws. Once the cart has written screen RAM, `cls(c)` takes its color from the RAM palette and fills the screen RAM with `c` (all literal `cls` calls now go through `__tic80_cls_idx`; before the first screen write nothing changes). Limits: the other drawing calls (`spr`, `rect`, `print`...) do not write screen RAM, so reading it back shows only what the cart itself wrote; a palette poke does not recolor pixels already on screen (the GPU keeps no indices); `pix` still reads nothing. The cost is data dependent (one draw per run, a full-screen noise image is ~230k cycles). Tests: `testing/special/19_tic80_screen_ram.lua`, `tests/audit/screenram/check.sh` (screenshot pixel check).
- **TIC-80 `memset`/`memcpy` run in bulk; `peek`/`poke` fast path; `#s` uses the length cache.** `memset`/`memcpy` went through `__tic80_rd`/`__tic80_wr` one byte at a time (~30 cycles a byte plus a RAM-existence check each; BlasTIC copies whole screens). Runs of 8 or more bytes inside plain storage (0-0x7FFF, 0xFF84-0x14403, 0x14604 up -- not the live map, gamepad bytes or sprite flags) now use SETS / MOVS (one word per cycle); anything else, overlapping copies (forward byte semantics kept), and short runs stay byte by byte. `__tic80_rd`/`__tic80_wr` handle addresses 0-0x7FFF inline (the RAM pointer test no longer costs a call). `__builtin_string_len` (`#s`) now goes through `__str_length`'s one-entry cache, so `for i = 1, #s` / `i <= #s` over a long string measures it once. BlasTIC: load 650 -> ~400 frames, steady state 72k -> ~32k cycles a frame of the 250k budget. Tests: `testing/special/18_tic80_memcpy_bulk.lua`, `testing/strings/17_string_len_long.lua`.
- **TIC-80 map buffer was half the size of the map (heap overflow, `peek` past 0xC000 read 0).** `TIC80_MAP_BUFFER_WORDS` was 16384 while a 240x136 map is 32640 cells, so `__builtin_tic80_init_map` copied twice the buffer's size into it: the heap was overrun and every cell from map row 68 on (RAM 0xC000-0xFF7F) was lost -- `peek` there returned 0, `mget`/`mset` failed on those rows. BlasTIC keeps its LZ-packed art in the high rows, so `loadCast` read zero distances and panicked (`'for' must be a number`, frame ~357). The buffer is now 32640 words, and the zero-fill fallback no longer multiplies the size by 4. Test: `testing/special/17_tic80_map_full.lua` (6 of 7 values fail on the old size).
- **Strings holding NUL bytes.** Strings end at the first zero word, so `string.char(0)` silently truncated them (BlasTIC's packed sprite runs). A NUL byte is now stored as the word 256; `string.byte` reads 256 back as 0 and `print` draws it as a space. A `\0` escape inside a string literal is still not supported. Test: `testing/strings/16_string_nul_byte.lua`.
- **`tools/tic80_audio_snapshot.py`: sound a cart defines at run time.** A cart that `poke`s its waveforms and SFX into RAM while it runs (BlasTIC's `initAudio()` / `putSfx()`) has no `<WAVES>` / `<SFX>` sections, so the compile-time synthesizer had nothing to render and its `sfx()` calls played the placeholder tones. The tool compiles the cart with the named functions called at the end of its top-level code, runs it headless for a few frames, reads waveform and SFX RAM (0x0FFE4..0x11163) back and writes a copy of the cart with the matching sections; the copy compiles as usual and `sfx()` plays the cart's own sounds (`python3 tools/tic80_audio_snapshot.py blastic.lua -o blastic_audio.lua --call initAudio`: BlasTIC's 5 SFX, 6 renders). Test: `tools/test_tic80_audio_snapshot.py`. Sound a cart mixes itself into a RAM buffer (BlasTIC's music) is covered by `tools/tic80_pcm_capture.py`.
- **`--skip-fn NAME[,NAME...]` / `--#skip-fn NAME`: compile named functions with an empty body.** They still exist and return nil, so every call to them stays valid, but they cost a call and a return. For work the target can't show: BlasTIC's `updateMusic` is a software synth that writes PCM into RAM at 0x14E24, which nothing plays, and took 36% of the cart's cycles. Names are as written (`f`, `obj.f`, `obj:f`); the option repeats and takes commas, the hint takes a comma or space separated list. (An earlier version of this entry claimed BlasTIC then ran at 22k cycles a frame; that was the panic screen idling, not the game -- see the map-buffer fix below. Measured steady state, no panic: about 72k of the 250k budget, after a ~650-frame load.) Test: `testing/functions/skipfn00.lua`.
- **`string.byte` measures a long string once.** Strings carry no length, so each call scanned to the terminator: BlasTIC reads a 60k-character string a byte at a time, and `__mv_string_byte` alone was 35% of its cycles. `__str_length` (`src/runtime/string.s`) remembers the address and length of the last string of 64 or more characters (`STRLEN_CACHE`, 2 words of RAM); strings are never modified once built, and the shorter number-to-text scratch buffers that are rewritten in place are never cached. Test: `testing/strings/15_string_byte_long.lua`.
- **Native `tri()`.** The triangle fill was Lua (a prelude, ~2,300 cycles per BlasTIC blade triangle plus a `rect` call per row); it is now `__builtin_tic80_tri` in `src/runtime/tic80.s`, called as an intrinsic (`emit_tic80_tri_intrinsic`) with the same algorithm: per-edge column bounds `c + m * row`, flat edges as a row range, one swatch blit per row straight to `__tic80_rect_draw`. 150 random triangles (on screen, clipped, fractional, flat and vertical edges) produce the identical 7,440 GPU draws as the Lua version, in 38% of the cycles (about 5.3k against 13.8k per triangle including the draws). A program defining its own `tri` still shadows it. `tic80_append_prelude` is now a no-op. Check: `tests/audit/tri/compare.sh`.
- **Fix: `string.byte(s, i, j)` returns every byte; works through an alias and as `s:byte(i, j)`.** It returned only the first byte for `string.byte(s, 2, 5)`, and nil for `local byte = string.byte; byte(s, 2, 5)` (`string.byte` as a value was a lookup in a `string` table that does not exist) and for `s:byte(1, 2)`. BlasTIC's `loadCast` reads `local w,h,ox,oy = byte(castRuns, i+len+1, i+len+4)` and stopped with `'for' must be a number`. A call with three arguments is now a multi-value expression (`__mv_string_byte`, `src/runtime/string.s`): it fills any number of targets, table constructors, call arguments and `return` lists. `string.byte` as a value is `__strfn_byte`, which reads the real argument count from R13 (missing arguments are nil) and returns the list in the Lua return form; `s:byte` uses the same routine. Negative indices count from the end and ranges clamp to the string, in this form and now in the single-value `string.byte(s, -1)` too. One-argument and two-argument calls compile as before. Test: `testing/strings/14_string_byte_multi.lua`.
- **Fix: tables with more than 32,768 sequential elements lost every element.** The array part's capacity is a 16-bit header field; doubling 32768 gave 65536, which overflowed it and read back as capacity 0, so a table holding 32,769 elements was empty (`t[1]` nil, `#t` stuck at 32769). BlasTIC's art loader builds a 35,000-entry table and then spun forever on `nil`. `__table_array_grow` now clamps at 65,535 (`TABLE_ARRAYSIZE`), keys beyond it go to the hash part, and the border (`#t`) follows the sequence into the hash part (`__table_border_follow`), so `t[#t+1] = v`, `#t` and `table.concat` keep working to any length. Test: `testing/tables/16_table_large_array.lua` (run with `unittest.py -f 150`). Elements past 65,535 are in the hash part, about 300 cycles each instead of 150.
- **`table.concat` is linear.** It appended one element at a time with `strcat`, copying the whole accumulator every step: quadratic time (1,000 elements: 14.4M cycles) and, with no GC, quadratic memory. It now measures the result, allocates once and copies (1,000 elements: 0.32M cycles, 44x faster; 500: 23x). Same results, including numbers as elements or separator and empty ranges. Test: `testing/tables/15_table_concat_ext.lua`.
- **Bitwise operators have an inline fast path.** `& | ~ << >>` of whole numbers in [0, 2^24) (shift counts 0..7 for `<<`, 0..31 for `>>`) are computed inline: about 6 cycles over the loop instead of about 96 for the `__builtin_bitop` call. Negative, fractional, larger or non-number operands, other counts, unary `~` and every PICO-8 operator still use `__builtin_bitop`. Checked against the old build on 4,278 operand pairs covering those edges: identical results. Test: `testing/math/10_bitops_fast_path.lua`.
- **Fix: `table.unpack` in two functions gave `label "__unpack_nil_3" has already been declared`** (the assembler stopped on BlasTIC, which unpacks tables in two functions). The label and the `__unpack_t/i/j_N` temporaries were numbered with `get_next_label()`, which restarts in every function and, unlike the other labels, these carry no function name, so each function reused the same names. They now take ids from a program-wide counter (`next_unpack_id`, `src/table.c`). The code was always wrong this way; only a program that unpacks in more than one function showed it. Test: `testing/table_unpack_twofunc00.lua`. No other duplicate labels across the 180 test programs.
- **`math.min` / `math.max` take any number of arguments**, as in Lua (one or more, folded left: `min(a, b, c) == min(min(a, b), c)`; one argument is returned unchanged). They were refused for anything but exactly two (`math.min() expects exactly two arguments`), which stopped BlasTIC's `math.min(1, v.t/200, (v.len-v.t)/300)`. One shared emitter (`emit_math_minmax`, `src/intrinsics/math.c`) does the `PUSH`/evaluate/`POP`/`FMIN|FMAX` step per extra argument, so a later argument may still `CALL`. A call with no arguments is refused (`expects at least one argument`). Two-argument calls compile to the same instructions as before (30 programs diffed). Tests: `testing/math/09_math_minmax_variadic.lua`, `tests/audit/minmax.lua`, `testing/fail/minmax00.lua`.
- **TIC-80 `tri(x1, y1, x2, y2, x3, y3, color)`.** A filled triangle, written in Lua (a prelude appended when a TIC-80 program calls `tri` and does not define it: `tic80_append_prelude`, `src/pico8_prelude.c`). It follows TIC-80's own `drawTri` (core/draw.c): the same bounding box, degenerate-triangle rejection, winding normalization and the same three barycentric weights, but since each weight is linear in x it finds each row's covered run directly and draws it with ONE `rect()` per row, instead of testing every pixel. Compared against a port of `drawTri` on 600 random triangles (clipped and unclipped): 0.03% of pixels differ, all on edges (float32 here, double there). Test: `testing/api/09_tri_basic.lua` (compile only), `tests/audit/tri_span_check.py`. Per-row work was cut (one reciprocal, per-edge bounds computed once, flat edges become a row range): measured on the stock console logic, 27 grass-blade triangles went from 100,086 to 83,884 cycles per frame (-16%). The rest is the Lua arithmetic itself; a native routine would be the next step.
- **TIC-80 `rect()` with literal geometry is drawn inline.** When x, y, w, h are whole-number literals and the rectangle is fully on screen, the scale and position are computed at compile time (with the same float32 steps the runtime uses) and the GPU writes are emitted directly: no argument pushes, no `CALL`, no clip test. Variable, fractional, off-screen or empty rectangles take the existing path unchanged.
- **`tools/tic80_unload.py`: inline a cart's packed code before compiling.** Carts that keep code compressed in cart memory and run it with `assert(load(table.concat(o),"name"))()` (BlasTIC does) cannot be compiled, since `load()` needs the program at run time. The tool rebuilds the cart's RAM image from its `-- <PATTERNS>` / `-- <TILES>` ... sections, decodes the LZ blob at the loader's address and replaces the loader with the code (stripping a `(function() ... end)()` wrapper, as v32lua's global prepass does not see functions declared inside one). `python3 tools/tic80_unload.py game.lua -o game.unpacked.lua`; `--dump-code` prints the code. Self-test: `tools/test_tic80_unload.py`. Checked against BlasTIC: the decoded 18,087 bytes are identical to the hand-decoded story.

## 20261114-dev

- **`AGENTS.md`: notes for larger programs.** Pooling instead of per-frame allocation (no GC), table field reads as builtin calls, top-level `local`s shared across `--#include`d files, positional resource hints, `-1` as the no-tint multiply color. Documentation only; `AGENTS.md` is English only, `README`/`API`/`USAGE` translations unchanged. Also: sorted lists with windowed iteration for long levels, and two hidden per-frame allocators (menu string concatenation, per-frame cloud tables).

## 20261113-dev

- **`;@fn __function_f returns=N`.** The most values any `return` of the function produces (0 for no value). Not written for a function
  with a `return f(...)` or `return ...` (they forward however many values come back) or with inline assembly. A caller reads R2/R3
  only after checking `[RET_COUNT]`, so with N <= 1 `v32opt` knows they are dead at the function's `RET`. `doc/HINTS.md`; test in
  `tests/audit/hints/check_hints.py`. An older `v32opt` ignores the attribute.
- **`Make.sh` / `Make.bat` run `v32opt -L lua -O3`.** They ran `v32opt -O3`, which treats the file as C output. (A `v32opt` that reads the
  `lang=lua` of the `;@hints` header does this by itself; `-L lua` is for the ones that do not.) `doc/USAGE*.md`.
- **`tools/check_clobbers.py`**: a join of paths with different stack depths before a `MOV SP, BP` epilogue and a conditional tail
  call to another routine are followed instead of leaving the routine out. `__pico8_add`, `__builtin_vircon32_memcard_append` and
  `__builtin_vircon32_memcard_load_table` now have a `clobbers=` list (217 of 237 routines). The lists of the 214 routines that
  had one are unchanged.

## 20261112-dev

- **A numeric `for` whose start, limit or step is not a number is a runtime error.** `for i = 1, nil do` used to loop forever and
  a nil step ran zero iterations; now the loop entry panics with `RUNTIME ERROR: 'FOR' LIMIT MUST BE A NUMBER` (`INITIAL VALUE`,
  `STEP`). A numeric string is converted, as in Lua 5.4; a step of 0 is still not an error. Nothing is added for a value the
  compiler sees is a number. Tests: `testing/loops/08_for_variable_bounds.lua`, `tests/loops/for_errors.sh`.

## 20261109-dev

- **A minus sign before a number literal is folded.** `-1`, `-(2)`, `- -3` and `-0` are compiled as the negated constant
  (`MOV R1, 0xBF800000 ; -1`) instead of `MOV` / `PUSH` / `CALL __builtin_unm` / `IADD SP` / `MOV`: same bits as the call
  returned (`-0` is still negative zero), fewer instructions. `-x`, `-"2"` and `-(a + b)` are unchanged. The numeric `for` then
  sees a constant step: `for i = 10, 1, -1` gets the short loop header (`control < limit` exits) and
  `;@loop ... stepval=-1 from=10 to=1`, where it used to test the sign of the step on every iteration and write no `stepval=`.
  A constant step is now loaded with its exact float bits (it went through `%f`, six decimals, so a step like `-0.0000004`
  would have become zero). Tests: `testing/loops/06_negative_step_loops.lua`, `testing/math/08_unary_minus_literals.lua`,
  `tests/audit/hints/check_hints.py`.
- **`-g` cleanup.** `;@var ... global` is written only for names that really are globals (a name assigned only inside a function
  that declares it `local` is no longer listed). A function's prologue carries the `function` line, so `v32opt` no longer
  leaves `;@src -` straight after the label (which ended the function early in `v32as`).
- **`;@loop ... var=N`.** A numeric `for` says which frame word holds the visible loop variable (a copy of the counter,
  refreshed at the top of each iteration), after `step=`: `;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1 from=1 to=10`.
  Left out when the body assigns a variable of that name, a closure captured it, the body has inline assembly or the
  function is variadic. `doc/HINTS.md`; tests in `tests/audit/hints/check_hints.py` and `testing/loops/07_loop_variable_copy.lua`. An older `v32opt` ignores the attribute.

## 20261105-dev

- **`-g`: `;@var` for upvalues.** Inside a closure the captured variable is listed:
  `;@var n loc=BP+2 type=lua boxed upvalue` (the hidden leading parameter holding the shared box).
- **`-g`: `;@var` for globals and chunk-level locals**, one per name before the code:
  `;@var counter loc=@0x00000075 type=lua global`. With `v32as -g` they reach `.vbin.vars`/`.vbin.sym`.
- **No private runner any more: v32sim's `v32orun`.** `tools/headless/v32run.cpp`, `build.sh` and `sdlshim/` are gone;
  the same runner (same options, same log format, byte-identical output on the test carts) lives in v32sim
  (`tools/oracle/orun.cpp`, `make oracle COMPUTERSOFTWARE=...`), built on ComputerSoftware's `DesktopEmulator/ConsoleLogic`,
  and also runs a real BIOS + cartridge with `-g -s -t -B -P`. `runlua`, `trap`, `unittest.py`, `circles.py`, `difftest.py`
  and `tests/audit/hints` find it through `tools/headless/oracle.sh` / `oracle.py` (`$V32ORUN`, `$V32SIM_HOME`, a
  v32sim checkout next to this one, `$PATH`). `scripts/testing_harness`: `-v32orun` replaces `-v32run` and `-v32bench`
  (`-b` is v32bench's per-frame cycle counts); `build_tools.py -only v32orun` builds it from a v32sim checkout.
  `unittest.py`: 1811/1826 as before.
- **`demos/api_spu`**: `music.wav` (27 MB) is made from `music.mp3` (3 MB) with `ffmpeg` at build time and removed by
  `make clean`; the source tree shrinks by 24 MB.
- Version `20261105-dev`.

## Unreleased (2026-09 audit)

All fixes below were found by running programs on the official Vircon32
CPU core in a headless harness (`tools/headless/`). Rendering and audio
were not run: GPU and SPU commands were checked from logs, not on screen
or speakers.

### Added

- `;@fn LABEL clobbers=...` for 214 runtime routines, from `tools/check_clobbers.py`
  (`src/runtime_clobbers.h`, checked by `tests/audit/hints/check_hints.py`). `doc/HINTS.md`.

### Fixed

- **Stale register comments in the runtime.** `__table_metamethod`, `__table_rawget_rk`,
  `__table_newindex`, `__table_index_miss` and `__table_unary_meta` said they preserve
  R1-R13 but call `__builtin_table_get` (R6-R13); `__pico8_poke_w` said it preserves R0;
  `__builtin_random` listed R0-R5 in one place, R0-R6 in another. Comments only; no code changed.

- **`-g` wrote a wrong source map.** The map was estimated while generating (an entry said
  line 32720, 11 entries for an 11,000-line program) and several AST nodes (`make_node_*`)
  had an uninitialised line number. The assembly now carries `;@src FILE:LINE` markers and
  `FILE.asm.debug` is made from them, so the lines are exact and survive a tool that
  rewrites the file. `doc/HINTS.md`; test `tests/audit/hints/check_hints.py`.

- **PICO-8 `stat(1)` counted the idle wait as CPU.** To keep a half-drawn
  frame off the screen the runtime starts `_draw()` on a fresh frame when it
  would not fit in the rest of this one, and that wait (up to a whole frame)
  was read as CPU: a light cart showed 1.5 where the work was ~0.6. Idle
  cycles are now accumulated (`PICO8_IDLE`) and left out; a pause is skipped
  and `flip()` starts the count again. Test: `testing/special/28_pico8_stat_cpu.lua`.

### New

- **Compiler hints for `v32opt`, as comments**: `;@hints 1 abi=caller-save lang=lua`,
  `;@fn ... escapes=none`, `;@loop kind=for counter= limit= step= [stepval= from= to=]` and
  `;@cold` on slow paths. Nothing changes in the cartridge (`--no-hints` leaves them out).
  An inline `;@cold {` ... `;@cold }` region marks the `__arith_coerce` call. With `-g`
  also `;@var NAME loc=BP-n type=lua [boxed]` for locals and parameters and balanced
  `;@scope {` / `;@scope }` per block, for a source-level debugger. v32opt does not use the
  loop/cold facts yet; the proposals for it, `v32sim` and `v32as` are in `proposals/`.

- **PICO-8 `stat(30)` / `stat(31)` read the keyboard** (a v32kbd device,
  `--#keyboard N`): a typed-character queue, `stat(30)` true while one waits
  (without consuming it) and `stat(31)` taking it. Switched on by a literal
  `stat(30)` / `stat(31)` or `poke(0x5f2d, …)`; other carts pay nothing.
  Test: `tests/audit/kbd/p8_stat_keys.py`. `stat(28, scancode)` and `stat(2)`
  are not implemented.

- **PICO-8 `stat()` reports real values.** `stat(n)` was a stub that knew
  only the devkit mouse (32-34). It now answers Lua memory in KB (0), CPU
  used this tick (1, from the cycle counter: 1.0 is the whole tick), the
  version id (5, 43), the frame rates (7-9), the sound state (the sfx index
  playing on each channel, 16-19 / 46-49; the music pattern, 24 / 54; music
  playing, 57; a channel reports its `sfx()` sound first, else the music's),
  the clock (80-85, and 90-95 which is the same clock), and the string / nil
  / false ids (4, 6, 31, 100, 101, 30, 110). The mouse ids still go to the
  v32mouse decoder. Not tracked: the note on a channel (-1), patterns and
  ticks played (0), the devkit keyboard, system CPU. Froggo's
  `srand(stat(95))` and `stat(54) == 63` now do what they say.
  `__builtin_pico8_stat` (pico8.s), `emit_pico8_stat_intrinsic`
  (v32mouse.c), the prelude's `stat`. Tests: `testing/special/26_...` and
  `27_...` (with the mouse), `tests/audit/pico8/stat_audio.p8` (sound
  state, needs `V32_SPU_STATE=1`).
- **PICO-8 `all(t)` works as a value.** It was a compile error anywhere but
  `for v in all(t)`. `local it = all(t)`, `f = all`, an iterator stored in a
  table or passed to a function, and `for v in all(t), x do` now call a
  prelude `all()` that returns PICO-8's own iterator function (same
  deletion-tolerant order as the inline loop; `all(nil)` is empty). It is a
  closure, so it costs a heap block per call that nothing frees; carts that
  only use `for v in all(t)` (or `all{...}`) are unchanged and do not get the
  function (`all_needs_function` in pico8_prelude.c; a mention in a `--`
  comment doesn't count). Test: `testing/special/25_pico8_all_value.lua`,
  its expected values produced by PICO-8's definition under real Lua 5.4.
- **Headless harness: `V32_SPU_STATE=1`** gives the SPU stand-in a state per
  channel (`ChannelState`, `ChannelAssignedSound` read back what the selected
  channel was given; Play / Pause / Stop and the `*All` commands). Sounds
  never end. Off by default, so existing `-s` logs are unchanged.

- **`-b` builds a Vircon32 BIOS** instead of a cartridge, under the same
  rules as the Vircon32 toolchain's `compile -b`: a `function error_handler()`
  (run by the console on a CPU hardware error), exactly one `--#texture`
  and at most one `--#sound`, native vircon32 API only (every violation is
  reported at once). The assembly begins with the hardware error vector
  (`CALL __function_error_handler`, `WAIT`, `HLT`), ROM addresses use the
  BIOS page (`0x10000000`, `V32_CART_PAGE`), the XML `<rom>` gets
  `type="bios"`, and the build scripts pass `-b` to `v32lua` and `assemble`.
  Checked by `tests/xml/bios.sh` (`ctest` entry `xml/bios`). See the README.
- **Releases can publish themselves.** The `release` run of the
  "Generate Global Binaries" workflow can publish the GitHub release at once
  (`publish_release`) instead of leaving a draft, attaches a `SHA256SUMS.txt`,
  and takes its text from `.github/release-notes.md` (`@VERSION@` is the
  version). Only the release job has write access.
- **Tables have a real array part and real hashing.** Keys 1..n live in a
  plain array (O(1) reads and writes, doubling growth); every other key
  lives in an open-addressing hash table. String keys hash by content, and
  string literals carry their hash precomputed in ROM, so `obj.field` never
  scans. `t.field` / `obj:method()` use a dedicated literal-key lookup.
  (Previously every table, arrays included, was a linked list of 7-pair
  buckets scanned linearly with a string compare per key.)
- **PICO-8 `sfx()`/`music()` play the cart's own sound.** When a cart's
  `__sfx__`/`__music__` data is available (a `.p8`, or `--#p8`), the
  compiler synthesizes the 64 SFX into `.vsnd` files, and the runtime
  sequences `music()` from them pattern by pattern on SPU channels 0–3
  (`sfx()` uses 4–7). Looping SFX loop until stopped, as in PICO-8;
  `music(n)` with a computed `n` works. Sounds are 22050 Hz (PICO-8's own
  rate) played at half speed; `--#p8rate 11025|22050|44100` picks another
  rate. Celeste's sound: 18 MB (9 MB lo-fi), where pre-rendered 44.1 kHz
  songs took 66 MB. Patterns are a whole number of frames long, so they
  join seamlessly. See `doc/PICO8.md`.
- PICO-8 dialect: `f"str"` / `f{...}` calls, `?` print shorthand, `\` and
  `\=` integer division, `..=`, `^=`, button glyphs (⬅️➡️⬆️⬇️🅾️❎),
  numeric strings in number arguments (`rnd"128"`, `sfx"38"`),
  `unpack(split"...")` as a builtin's last argument, one-argument
  `min`/`max`, `_ENV[name]` read and write of globals.
- PICO-8 functions: `sspr`, `split`, `unpack`, `tostr`, `tonum`, `chr`,
  `ord`, `reload`, and `stat`/`printh` (stubs, usable as values).
- `ioports.gpu.clear(r, g, b [, a])`: color from components (0–255, alpha
  defaults to opaque). Literal values fold to a constant.
- `spr()` blend mode accepts `"alpha"`/`"default"`, `"add"`, `"subtract"`.
- `goto` and `::label::` (block-scoped, forward references allowed).
- Single-quoted strings, `[[long]]` strings, exponent literals (`1e-3`).
- String library calls as methods: `s:sub(2, #s)`, `("x"):upper()`, …
- PICO-8: a `.p8` cart compiles directly (`__lua__` is the code; `__gfx__`,
  `__gff__`, `__map__` become sprite sheet, flags and map), or `--#p8
  "cart.p8"` gives a `.lua` a cart's assets. New `rect`, `pset`, `circ`,
  `color`, `fget`, `fset`, `sub`, `for v in all(t)`, `_update60`;
  `pal`/`palt` are accepted as no-ops with a warning. See `doc/PICO8.md`.
- TIC-80 `sfx()`/`music()` play from a generated placeholder tone bank;
  `print()` uses its color argument and returns the text width.

### Changed

- `spr()`'s `color_mult` is now passed to `GPU_MultiplyColor` as the raw
  packed `0xAABBGGRR` word, with no float → integer conversion (the same
  model as `ioports.gpu.clear(color)`). `hex("0xFFFFFFFF")` used to become
  0 on ARM64 hosts and `0x80000000` on x86_64. A value computed at runtime
  must be a packed word (from `hex()`), not a plain number.
- **Faster generated code** (see Performance):
  * Conditions in `if`/`while`/`repeat` and inside `and`/`or`/`not` compile
    to jumps; no true/false value is built and re-tested at every level.
  * `x == nil/true/false` and `x == <number>` are one compare; `<`, `<=`,
    `>`, `>=` on numbers are inline; general `==` only calls the runtime
    for two strings.
  * `t.field` (and `obj:method()` lookup) does its first hash probe inline,
    with the key's hash computed at compile time; `t[i]` reads the array
    part inline; the hash part is kept at most half full (was 3/4) so
    lookups of absent fields stay short; PICO-8 `count(t)` is O(1) (it is
    `#t`, as in PICO-8 0.2+); `for v in all(t)` steps read the array
    directly.
- PICO-8 main loop is paced by the frame counter, and `_draw()` never
  crosses a frame boundary. The GPU draws straight into the displayed
  frame, so a `_draw()` still running when a frame ended was shown
  half-drawn (Celeste's 400m room flickered). The loop checks the timer's
  cycle counter against the last draw's cost and starts the draw on the
  next frame only when it wouldn't fit. A tick too slow for its frames
  drops to a lower frame rate cleanly, as PICO-8 does.
- PICO-8 `map()` only visits cells that can appear on screen and draws them
  directly (it used to call `spr()` for every cell of the whole region).

### Fixed — compiler core

- **A comment (or string) that merely mentioned `--#api pico8` half-enabled
  PICO-8.** `main.c` looked for the hint with a plain `strstr()`, so
  `-- no --#api pico8 here` switched on the PICO-8 shorthand pass and
  prelude while the API stayed native: `Undeclared function:
  '__p8_cursor_get'` (any source also containing the word "cursor"), and
  then-less `if`s were silently expanded in native mode. It also disabled
  entry-point API auto-detection. Hints are now found the way the lexer
  finds them (a `--#` that opens a comment; text inside comments, long
  brackets and strings is skipped). Tests: `testing/apihint00.lua`,
  `testing/fail/apihint00.lua`.

- Globals started out as 0.0 (a truthy number) instead of `nil` -- and on
  hardware, as whatever the BIOS left in RAM. evercore's player never
  moved: `if pause_player then return end` with `pause_player` never
  assigned. Every global is now set to `nil` before any top-level code.
- Number literals were emitted with 6 decimals: `1e-7` compiled to 0 and
  `0.70710678` lost precision. They are now emitted as their exact bits.

- The register allocator could hand the same register to two live values;
  `2*sign(this.spd.x)` then indexed a string, giving Celeste's
  "attempt to index a non-table value: spd".
- `function t.f()` / `function t:m()` / `local function f()` inside another
  function didn't capture that function's locals (evercore's
  `function obj.left() return obj.x ... end`).
- Functions defined inside a block, or as anonymous values at file scope,
  had their bodies run inline where they were defined.
- `t[expr]` could lose the table when the key needed a call to compute.
- String keys compared by address, not contents (`t["a".."b"]` missed
  `t.ab`).
- `pairs()` looped forever on tables with more than 7 entries.
- `#t` stopped at the first gap in fill order (`t[2]=b; t[1]=a` gave 1).
- `table.remove()` on an array wrote before the array's start.
- Calls through a variable left missing arguments as stack garbage instead
  of `nil`.
- `math.random()` with fewer than 2 arguments read the caller's stack.
- String functions with several arguments could overwrite one argument with
  another (`string.sub(s, i, j)` with computed `i`/`j`).
- `...` used as a value was a stub.
- Concatenating math calls (`"x" .. math.floor(y)`) used the wrong register.
- Numbers printed with trailing zeros (`"0.500000"`); now `"0.5"`.
- `-0 == 0` was false.
- A comment such as `-- 5:6` broke parsing.
- Windows (CRLF) line endings leaked `\r` into long strings.
- Two memory-safety bugs in the compiler itself (an out-of-scope buffer in
  the assembly emitter, a fixed 8-argument array in PICO-8 intrinsics).
- `-w` only silenced the `main()` WAIT warning; it now silences all
  warnings, as documented.
- `make` failed on a fresh checkout because `bin/` didn't exist.

### Fixed — PICO-8 layer

- `cos()` emitted an instruction that doesn't exist (the cart failed to
  assemble).
- Several runtime labels and defines were missing or invalid assembly
  (`VIRCON32_SFX_CURSOR`, `__builtin_tan`, labels used as immediates).
- Map loading read past the end of ROM; `mget`/`mset` corrupted a caller
  register.
- Sprites were drawn off by the hotspot, mis-centered, and flipped sprites
  were one tile off.
- `btn()` directions were wrong; `btnp()` only worked for button 0 and read
  the wrong gamepad.
- `del()` had its arguments swapped; `foreach()` skipped elements after a
  deletion; `count()` counted string keys.
- `mid()` lost its first argument when another argument was a call.
- `circfill()` passed integers to a float routine.
- `rect()` drew wrong edges.
- The palette was Sweetie-16, not PICO-8's.
- `_update` now runs at 30 fps (`_update60` at 60), in PICO-8's order.
- `music()` passed its loop flag as the channel.

### Fixed — TIC-80 layer

- After the first `print()`, sprites and shapes were drawn almost
  invisible: `print()` restored the GPU multiply color from a register
  that the print routine overwrites.

- `spr()` with colorkey `-1` drew from the BIOS texture; flips used
  uninitialized registers.
- Shapes drawn after a sprite used the sprite's texture.
- `map()` could read outside the map (negative origin, `sy = 0` path).
- `sfx()`/`music()` were empty stubs.

### Performance (headless harness, CPU cycles)

Cycles per game update, before and after the condition / equality /
table-access work:

| Workload | Before | Now |
|---|---|---|
| Celeste, first rooms | ~172k | ~134k |
| Celeste, 400m room | ~790k (15 updates/s) | ~442k (full 30 updates/s) |
| evercore level 1 | ~1.35M (player frozen, see Fixed) | ~1.13M with the player moving (~12 updates/s) |
| `primes` demo, fixed work | 50.9M total | 18.9M total (2.7x) |

(The table rewrite before that had already taken Celeste from ~267k.)

evercore is still well short of 30 updates per second: its every-object-
against-every-object collision loops need register-resident locals and
call inlining (`v32opt`), see `design-performance-plan`.

### Known limitations

See the README roadmap. The main ones: `{f()}`/`g(f())` keep only the first
return value; no `select`, `next()`, bitwise operators, or arithmetic on
numeric strings; no garbage collection.

### Not verified

Everything was checked on the real CPU core only. Not checked on real
hardware or a full emulator: what the GPU actually draws, how the
synthesized PICO-8 audio sounds, and packing the generated `.vtex`/`.vsnd`
files with `packrom`.

# Release prep: DEST_LANG docs install, VERSION sync, release workflow (2026-10-11)

Patch: `v32lua-dest-lang-release.patch` (against the 20261011-dev project zip). Compiler output is unchanged: all 209 testing/ + tests/ programs produce byte-identical asm vs. the previous build. ctest 127/127.

## DEST_LANG (Makefile and CMake, same semantics)
- Values: `all` (default; every language under its own name, English man page), `en`, `es`, `fr`. An invalid value is a hard error in both builds.
- es/fr: README, doc/API, doc/USAGE translations installed under plain names (README.md, doc/API.md, doc/USAGE.md); `.<lang>.md` links rewritten to `.md`; English-only docs (PICO8, TIC80, FEATURES, ...) installed beside them. The language-switcher links dangle, same as in v32opt.
- Man page: `man/v32lua.<lang>.1` if present, else English plus a notice. No translated man pages exist yet. `make version` already stamps es/fr pages (localized month) if they're added.
- `make sysinstall` now also installs the docs to `.../v32tools/docs/v32lua` (previously CMake only). Also new: PREFIX/BINDIR/MANDIR/LIBDIR/DOCDIR/DESTDIR. LIBDIR defaults to config.h's path; with a non-default PREFIX it is `$(PREFIX)/Vircon32/v32tools/include/v32lua`.
- Verified: make-es install == cmake-es install (diff -r); cpack names es/fr packages `-es`/`-fr`.

## VERSION sync
- The v32opt bug (workflow `grep -i VERSION | head -1` picking a comment line) was latent in v32lua: only one line of v32lua.h mentions "version" today. The workflow now uses the anchored `#define` sed in a single `version` job; build and release jobs read its output.
- The workflow checks that the man page .TH and the DEBUGGING.md footer match the header: warning on test builds, error on release builds. At patch time both were still stamped 20261010-dev, so run `make version` before a release.
- `make version VERSION=...` now writes the header, as in v32opt. It validates first: an empty value or characters outside `[A-Za-z0-9._+-]` refuse to run, and a missing YYYYMMDD prefix warns. v32opt's `make version` has no such guard (`VERSION=` writes `""`; `/` or `&` break the sed).
- Base Makefile: `bin/$(TARGET)` is now a phony target that recurses into src/, as in v32opt (stale or missing binary for install/sysinstall/tests). src/Makefile names the target `v32lua.exe` on Windows_NT.

## --#include for release zips
- New last-resort search step 5 in resolve_include_path(): `<exe_dir>/include/v32lua`, then `<exe_dir>/../Vircon32/v32tools/include/v32lua`.
- How the exe location is found:
  - Windows: GetModuleFileNameA, declared by hand (no windows.h).
  - macOS: _NSGetExecutablePath.
  - Linux: /proc/self/exe.
  - Elsewhere: argv[0], or a PATH search.
- main() calls include_set_program_name(argv[0]).
- config.h: `_WIN32` default is `V32LUA_WIN32_INCLUDE_PATH` ("C:/Program Files/Vircon32/v32tools/include/v32lua"). It is named so the Makefile's INCPATH sed still matches only the Unix line.
- Tested in five layouts: zip layout, via PATH, symlink, prefix layout, and the argv0/PATH fallback built with -U__linux__.

## Workflow (ported from v32opt's overhaul)
- Windows x86_64 UCRT64 gcc; Windows arm64 CLANGARM64 clang on windows-11-arm.
- OpenBSD 7.9 x86_64/arm64 and Haiku r1beta5 via cross-platform-actions; optional (continue-on-error). Direct compile from inside src/ (for the runtime_embed.S .incbin paths), excluding the dead vsnd_generator.c; no -lm on Haiku.
- Touches parser.c/parser.h then lexer.c after checkout, so make never runs bison/flex.
- `scripts/smoke_test.sh BIN LIBDIR [VERSION]` runs on native jobs (Windows x2, macOS arm64, Linux x86_64) and inside the VMs: checks `--version` and compiles a program that --#includes every lib/*.lua, with V32LUA_INCLUDE unset.
- Zip layout mirrors the Windows install: `v32lua[.exe]`, `include/v32lua/*.lua`, `docs/v32lua/{README*.md, doc/, v32lua*.1}`.
- Not run on GitHub from the session (no actionlint or MinGW reachable). The run blocks were syntax-checked; the version and packaging steps were simulated locally. runtime_embed.S assembles for aarch64/x86_64 Windows, OpenBSD and Haiku targets with clang.
