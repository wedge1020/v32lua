**v32lua** is a Lua compiler for [Vircon32](https://www.vircon32.com): Lua goes in, native Vircon32 assembly and the cartridge XML come out. There is no bytecode interpreter; it is a substitute for the Vircon32 C compiler, so once you have assembly you carry on with the usual toolchain.

## Highlights

- **A practical Lua subset, compiled to native code.** Closures with shared upvalues, tables with metatables (`__index`, `__newindex`, `__call`, `__tostring`, `__len`), varargs and multiple returns, `goto`, bitwise operators, the string library, and inline assembly. Numbers are 32-bit floats (NaN-boxed), or 32-bit integers with `--int`; there are no coroutines, and no garbage collection by default; `--gc arena` adds explicit `arena.mark()` / `arena.release()` heap management, and `--gc marksweep` an opt-in mark-and-sweep collector with `collectgarbage()`.
- **Native Vircon32 API.** Video, sound, input, tilemaps, the memory card and raw I/O ports, with keyboard and mouse support through v32io (needs a v32io device).
- **Integer mode.** `--int` compiles a program with 32-bit integer numbers, and floats where it asks for them (float literals, `sin`, `gpu.angle` and so on). For native Vircon32 programs only.
- **Music as notes.** `--#tone` brings in a V32SYNTH `.tone` file (instruments, songs and sound effects), played by a small synth with the `synth.*` calls: a 15-second song takes tens of kilobytes instead of megabytes. The companion tool `v32tone` checks a `.tone` file, plays it into a WAV and imports MIDI files.
- **Run TIC-80 and PICO-8 carts.** Two compatibility layers compile many existing carts with improved API support, including `.p8` and `.tic` files, to Vircon32 with little or no source change. They are a work in progress: the known gaps are listed in the README and in `doc/PICO8.md` and `doc/TIC80.md`.
- **Tile maps from Tiled.** `--#tilemap` reads a layer of a [Tiled](https://www.mapeditor.org) `.tmx` map, a converted `.vmap`, or a CSV export.
- **Small programs.** Only the parts of the runtime that a program reaches go into its cartridge.
- **Carts without the paperwork.** `--#title`, `--#texture` and `--#sound` hints in your source generate the cartridge XML (and its `v32opt` twin) and ready-to-run `Make.sh` / `Make.bat` build scripts.
- **BIOS builds.** `-b` builds a Vircon32 BIOS instead of a cartridge, under the same rules as the official toolchain.
- **Multi-file projects.** `--#include` pastes in other files, and a small standard library (`lib/*.lua`) ships with the compiler.
- **Debuggable.** `-g` writes a file mapping assembly lines back to Lua lines, for stepping through a cart in v32sim; see `doc/DEBUGGING.md`.
- **Documented.** A manual page, the README, and the API and usage references in English, Spanish and French.

## What's new since 20261207-release

**New**

- **Integer mode** (`--int`, or `--#int` in the source): see `doc/USAGE.md`, section 8. To optimize such a program, use v32opt `20261214` or later: older ones break its loops.
- **V32SYNTH** (`--#tone`, `synth.*`, `doc/V32SYNTH.md`): 12 voices on SPU channels 4 to 15, with separate volumes for music, effects and each voice. The `.tone` format is the one v32as, v32cc, v32c++, v32csharp, V32BASIC and MEDIAtoVIRCON use too.
- **`v32tone`**, a small program beside v32lua: `check` looks for mistakes in a `.tone` file, `render` plays it into a WAV, `bake` into a VSND, and `midi` imports a MIDI file with its instruments and tempo changes. MEDIAtoVIRCON does the last three as well, with the same results.
- **A mark-and-sweep collector** (`--gc marksweep`), with `collectgarbage()`. Off by default.
- **`--#tilemap` reads Tiled maps**: `.tmx`, or `.vmap` with its width. The sizes are there as `NAME_WIDTH` and `NAME_HEIGHT`.
- **`--assembler NAME`** (`--v32as` for short, or `--#assembler`): the assembler that the build scripts run.

**Changed**

- **Smaller cartridges**: the unused part of the runtime is left out. Over the test programs the code is a little over half its old size. `--no-runtime-trim` keeps all of it.

**Fixed**

- **`memcard.save(value, position)` and `memcard[position] = value` could write a wrong value** when the position contained a function call. What an older cartridge wrote wrongly stays on the card until the program writes there again.
- `-g`: with `--#include`, breakpoints and lines pointed at the wrong file and line.
- A long `__asm__` block was cut off after 2048 characters.
- Build scripts notice a media file that arrives after they were written.

See [CHANGELOG.md](https://github.com/wedge1020/v32lua/blob/main/CHANGELOG.md) for the full history.

## Downloads

Pick the zip for your system: `v32lua-@VERSION@-<os>-<arch>.zip`.

| System | Architectures |
| --- | --- |
| Windows | x86_64, arm64 |
| macOS | x86_64 (Intel), arm64 (Apple silicon), once they are built: GitHub does not always have a Mac free |
| Linux | x86_64, arm64, armv7 and armv8 (Raspberry Pi) |
| OpenBSD 7.9, Haiku R1/beta6 | included when their (optional) builds succeeded |

Each zip unpacks straight into your `v32tools` folder (`/usr/local/Vircon32/v32tools`, or `C:\Program Files\Vircon32\v32tools` on Windows) and holds `v32lua`, `v32tone`, its `--#include` library, the documents and the manual page. Check a download against `SHA256SUMS.txt`. You also need the Vircon32 DevTools on your `PATH` to assemble and pack cartridges.

## Quick start

```sh
v32lua game.lua      # writes game.asm, game.xml, Make.sh and Make.bat
bash Make.sh         # assemble, convert assets, pack the cartridge
```

See the [README](https://github.com/wedge1020/v32lua#readme) for the full feature list and the roadmap of what is not implemented yet. Bug reports and feature requests are welcome in the issues.
