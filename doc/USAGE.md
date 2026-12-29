# Using v32lua: from a .lua file to a cartridge

This page walks through building a cartridge: the command line, the
`--#` hints that describe the cartridge, the XML file the compiler writes,
and the Vircon32 tools that finish the job. The language and API are in
the [README](../README.md) and [API.md](API.md).

*Also in: [Español](USAGE.es.md) | [Français](USAGE.fr.md)*

---

## 1. Compile

```bash
v32lua -o obj/game.asm game.lua
```

This writes three files next to each other (plus the build scripts, [section 6](#6-build-scripts-makesh-and-makebat)):

* `obj/game.asm` — the program, in Vircon32 assembly;
* `obj/game.xml` — the cartridge definition that `packrom` reads;
* `obj/gameOpt.xml` — the same cartridge for a build through the
  [optimizer](#5-optional-the-optimizer) (it points at `gameOpt.vbin`).

Without `-o`, the output is `game.asm` (and `game.xml`, `gameOpt.xml`)
beside the source.
Run `v32lua --help` for every option; the common ones:

| Option | Effect |
|---|---|
| `-o FILE` | Output assembly file. Missing folders above it are created (`-o obj/game.asm` makes `obj/`). |
| `-b` | Build a Vircon32 **BIOS** instead of a cartridge: needs `function error_handler()` (run by the console on a CPU hardware error), exactly one `--#texture` and exactly one `--#sound` (packrom's rule, checked at compile time); the XML gets `<rom type="bios">` and the build scripts get `v32lua -b` / `assemble -b`. Native vircon32 API only. |
| `-g` | Also write `FILE.debug`, mapping assembly lines to Lua lines (for v32sim). |
| `-w` | No warnings. |
| `-v` | Show the compiler's stages as it runs. |
| `--api pico8\|tic80\|vircon32` | Choose the API; by default it is detected from the file (`.p8`, `.tic`) or the source. |
| `--title "TEXT"` | Cartridge title (the XML holds at most 63 bytes, `packrom`'s limit; longer is cut). |
| `--titleopt "TEXT"` | Title of the optimized cartridge (`gameOpt.xml`); default: the title followed by ` [optimized]`. |
| `--no-diff-opt-title` | Give the optimized cartridge the same title as the regular one. |
| `--assembler NAME` | The assembler the build scripts run (default: the `--#assembler` hint, else `assemble`; e.g. `v32as`; `--v32as` is short for `--assembler v32as`). `ASSEMBLER` in the environment of the scripts overrides it. |
| `--no-build-scripts` | Don't write `Make.sh` / `Make.bat` ([section 6](#6-build-scripts-makesh-and-makebat)). |
| `--rate 11025\|22050\|44100` | Sample rate of the sound made from a PICO-8 or TIC-80 cart. |
| `--bezel FILE`, `--no-bezel` | PICO-8 side panels: your own art, or none. |
| `--fast-circles` | PICO-8/TIC-80: draw big filled circles faster (slightly different edges). |
| `--gc none\|arena` | Heap management ([section 7](#7-heap-management---gc)): `none` (default) has no collector (it only reuses the blocks tables outgrow); `arena` adds `arena.mark()` / `arena.release(m)`, which free everything allocated between them at once. |
| `--gc-check` | With `--gc arena`: panic when a value made in an open arena is stored somewhere that outlives it. For development builds. |
| `--allow-float-as-clearcolor` | A Lua number given to `ioports.gpu.clear` or TIC-80 `cls()` keeps its float32 bits as the clear color, as in older versions (translucent clear = motion-blur streak). Off by default. |
| `--xml-preserve-paths` | Keep the `--#texture`/`--#sound` paths in the XML as written and write the XML in the project folder, beside the source or in its parent when the source is in `src/` and the output in a sibling like `obj/` ([section 3](#3-the-cartridge-xml)). |
| `--keyboard 0-3` | Gamepad port of a v32kbd keyboard (`key()`, `keyp()`, `kbd.*`); default 2. Needs a v32io device (below). |
| `--mouse 0-3` | Gamepad port of a v32mouse mouse (`mouse()`, `mouse.*`, PICO-8 `stat(32..34)`); default 3. Needs a v32io device (below). |
| `--tic80-commit` | TIC-80: queue the drawing calls while `TIC()` runs and draw them in one burst when it returns, so a slow `TIC()` does not flicker ([TIC80.md](TIC80.md#flicker---tic80-commit)). |
| `--bdr-step N`, `--skip-fn NAMES`, `--hook-fn FN=HOOK` | TIC-80: call `BDR` on every Nth row only; compile functions with an empty body; call a hook at the top of a function. Same as the `--#` hints ([TIC80.md](TIC80.md)). |
| `--no-direct-calls`, `--no-inline` | Debugging switches: call named functions through `__builtin_exec` as before; never expand a tiny `return <expr>` function in place. |
| `--no-hints` | Leave the `;@` hints for v32opt out of the `.asm` ([HINTS.md](HINTS.md)). |
| `--no-runtime-trim` | Keep the whole runtime library in the `.asm`. By default only the runtime routines and data the program can reach are kept ([below](#what-the-runtime-adds)). |
| `--runtime-trim-stats` | Print on stderr how much of the runtime was kept. |
| `--version`, `--help` | Version, usage. |

> **Keyboard and mouse need a v32io device.** Vircon32 has only gamepads.
> A program using the keyboard or mouse functions only gets input when run
> with the **v32io hardware adapter** (a USB keyboard or mouse that the
> computer sees as a gamepad; any Vircon32 emulator) or a **modified
> emulator** that reads the computer's own keyboard and mouse (the
> [`v32io` branch](https://github.com/wedge1020/ComputerSoftware/tree/v32io)
> of wedge1020/ComputerSoftware, or the stock emulator with the v32io
> patches). Otherwise it runs with no keyboard or mouse input at all. See
> [API.md](API.md#keyboard-and-mouse-what-you-need-v32io).

### What the runtime adds

Every program gets the parts of the runtime library (`src/runtime/*.s`:
the allocator, tables, strings, `print`, `tostring`, the API routines...)
it uses, and nothing else. The compiler emits the runtime and then keeps
only the routines and data that the program's code reaches, directly or
through other runtime routines, the way a linker drops unused objects. A
program that only does arithmetic and stores numbers carries about 300
runtime instructions instead of about 7000; one that uses tables and
strings carries about half the runtime. The kept routines are unchanged,
so the program runs the same instructions at the same speed. The `.asm`
says how much was kept in a comment above the runtime;
`--runtime-trim-stats` prints it, and `--no-runtime-trim` keeps everything
(for comparing, or to read the whole runtime in the output).

## 2. Describe the cartridge with `--#` hints

Lines starting with `--#` are ordinary Lua comments, which the compiler
reads as cartridge settings. Put them at the top of the file.

| Hint | Meaning |
|---|---|
| `--#title "Text"` | Cartridge title. |
| `--#titleopt "Text"` | Title of the optimized cartridge. Without it: the title followed by ` [optimized]`. |
| `--#no-diff-opt-title` | Optimized cartridge keeps the same title as the regular one (an explicit `--#titleopt` still wins). |
| `--#assembler "v32as"` | The assembler the build scripts run, unless `--assembler` is given (`ASSEMBLER` in their environment still wins). |
| `--#version "1.2"` | Cartridge version. |
| `--#texture NAME "path/image.png"` | Adds a texture. `NAME` becomes a global holding its texture number (0, 1, 2, … in order). |
| `--#sound NAME "path/sound.wav"` | Adds a sound. `NAME` holds its sound number (0, 1, 2, …). |
| `--#tone NAME "path/song.tone"` | Music and sound effects as notes (V32SYNTH): `synth.play(NAME.song)`. See [V32SYNTH.md](V32SYNTH.md). The compiler writes one small `.vsnd` per waveform next to the assembly and adds it to the XML. |
| `--#tilemap NAME "path/map.csv"` | Embeds a tile map in the program; also `"path/map.tmx" ["Layer"]`, a layer of a Tiled map, or `"path/map.vmap" WIDTH [HEIGHT]`, a file of `tiled2vircon` (see [API.md](API.md#tilemap-tilemap)). The path is relative to the folder of the source file you compile, like the texture and sound paths (not to the current directory). |
| `--#include "file.lua"` | Inserts another source file here. |
| `--#api "pico8"` / `"tic80"` / `"vircon32"` | Chooses the API, with the same values as `--api` (`native` and `v32` also mean `vircon32`). |
| `--#p8 "cart.p8"` | PICO-8: use the sprites, flags and map of a `.p8` file. |
| `--#rate 22050`, `--#bezel off`, `--#fast-circles`, `--#keyboard 2`, `--#mouse 3`, `--#gc arena`, `--#gc-check` | Same as the command-line options, which take precedence. |
| `--#allow-float-as-clearcolor` | Same as the command-line option. |

```lua
--#title "Space Invaders Vircon32"
--#version "1.2"

--#texture bg_space   "assets/textures/background.png"   -- texture 0
--#texture spr_player "assets/textures/ship.png"         -- texture 1

--#sound sfx_laser  "assets/sounds/laser.wav"             -- sound 0
--#sound bgm_stage1 "assets/music/stage1.wav"             -- sound 1

function main()
    ioports.gpu.texture = bg_space
    ioports.gpu.clear()
    music.play(bgm_stage1, 0, true)          -- channel 0, looping
    while true do
        if btnp(5) then sfx.play(sfx_laser) end   -- button A
        system.wait()
    end
end
```

The resource names are set before `init()` or `main()` runs.

**A hint the compiler cannot read is reported, never dropped silently.**
Paths and titles need **double quotes**: `--#texture bg "bg.png"`, not
`--#texture bg bg.png` or `--#texture bg 'bg.png'`.

* A `--#texture`, `--#sound`, `--#tilemap` or `--#include` that cannot be read is
  an **error** (the cartridge would be missing a resource, its numbers shifted,
  or code would be missing):
  `--#texture: cannot read the hint '--#texture bg 'bg.png''; expected --#texture NAME "path" (a name, then the path in double quotes; single quotes and bare paths are not accepted)`.
* A `--#title`/`--#titleopt` without quoted text, a hint that needs a value and
  has none (`--#rate`), and an unknown hint name are **warnings**, and the hint
  is ignored: `--#title: expected the text in double quotes, e.g. --#title "My Game"; hint ignored`,
  `--#rate: missing value; hint ignored`, `unknown hint '--#foo' ignored (known hints: ...)`.
  To write a plain comment that starts with dashes and a hash, put a space
  after the dashes (`-- #...`); `--###...` banners are not reported.

## 3. The cartridge XML

`packrom` reads every path in the XML **relative to the XML file itself**.
So `v32lua` writes the XML beside the `-o` file, and puts only file names
in it. For the example above, `obj/game.xml` is:

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no" ?>
<rom-definition version="1.0">
    <rom type="cartridge" title="Space Invaders Vircon32" version="1.2" />
<binary path="game.vbin" />
<textures>
    <texture path="background.vtex" /> <!-- bg_space -->
    <texture path="ship.vtex" /> <!-- spr_player -->
</textures>
<sounds>
    <sound path="laser.vsnd" /> <!-- sfx_laser -->
    <sound path="stage1.vsnd" /> <!-- bgm_stage1 -->
</sounds>
</rom-definition>
```

The XML names the converted files: `.vtex` for each texture and `.vsnd`
for each sound, with the name of the file in the hint and its folder
dropped. The order of the entries is the order of the hints, which is
what makes `bg_space` texture 0 and so on. The `.vbin`, `.vtex` and
`.vsnd` files are expected **beside the XML**, in `obj/` here (the next
section converts them there). Because everything is relative to the XML,
the project can be built from any folder, and nothing needs to be moved
or edited by hand.

**Same names in different folders.** If two assets collapse to the same
name, the first keeps it and each later one keeps just enough of its
folders to be unique: `textures/ship.png` followed by
`textures/extra/ship.png` gives `ship.vtex` and `extra/ship.vtex`, the
second expected in `obj/extra/`. Only two assets whose whole paths
collapse to one name (differing just by extension, say) still draw a
warning.

**The optimizer's twin.** Beside `obj/game.xml` the compiler also writes
`obj/gameOpt.xml`, identical except for `<binary path="gameOpt.vbin" />`
and the title, for the optimized build in
[section 5](#5-optional-the-optimizer). It is written whether or not you
use the optimizer.

**The optimized cart's title.** So the two cartridges can be told apart
on a memory card or in a menu, the twin's title is the regular title with
` [optimized]` added (`Space Invaders Vircon32 [optimized]`). Choose your
own with `--#titleopt "Text"` (or `--titleopt "Text"`, which wins over the
hint), or keep the two titles identical with `--no-diff-opt-title` (or the
hint `--#no-diff-opt-title`). An explicit `titleopt` always beats
`no-diff-opt-title`.

**`--xml-preserve-paths`** restores the paths as written in the hints
(`assets/textures/ship.vtex`) and writes the XML into the *project folder*
instead of beside the output: the directory of the *source* file (the hints'
own point of reference) — or its parent, when the source is in a folder named
`src` and the output in a sibling such as `obj/`. So `-o obj/game.asm
src/game.lua` gives `game.xml` and `gameOpt.xml` beside `src/` and `obj/`,
the same place the [build scripts](#6-build-scripts-makesh-and-makebat) go.
`<binary>` becomes the `.vbin` path relative to the XML (`obj/game.vbin`),
and, since the XML moved up a level, the hint paths are re-based onto it
(`src/assets/textures/ship.vtex`). Assets the compiler generates itself
(PICO-8 and TIC-80 carts, below) sit beside the output file, so they are
named relative to the XML too (`obj/game_pico8.vtex`). When the source is not
in `src/` (or the output is not in a sibling of it), the XML goes in the
source's own directory, and the paths stay exactly as written
(`../obj/game.vbin`). Use it when your assets already live next to the
source and you want the XML there.

With `-b` (a BIOS build) the `<rom>` element says `type="bios"` instead of
`type="cartridge"`; the rest of the XML is the same. A BIOS needs exactly one
`--#texture` and exactly one `--#sound` (the rule of `packrom`; v32lua checks it when compiling).

## 4. Convert the assets, assemble and pack

With the [Vircon32 DevTools](https://github.com/vircon32/ComputerSoftware/releases):

```bash
png2vircon assets/textures/background.png -o obj/background.vtex
png2vircon assets/textures/ship.png       -o obj/ship.vtex
wav2vircon assets/sounds/laser.wav        -o obj/laser.vsnd
wav2vircon assets/music/stage1.wav        -o obj/stage1.vsnd

assemble -o obj/game.vbin obj/game.asm
packrom obj/game.xml -o bin/game.v32
```

`bin/game.v32` runs in the Vircon32 emulator or
[v32sim](https://github.com/wedge1020/v32sim). Sounds must be 44100 Hz
16-bit stereo WAV files for `wav2vircon`.

PICO-8 and TIC-80 carts need no assets of their own: the compiler writes
their textures and sounds itself, beside the output (`obj/game_pico8.vtex`,
`obj/game_sfx00.vsnd`, ...), and names them in the XML.

## 5. Optional: the optimizer

[v32opt](https://github.com/wedge1020/v32opt) rewrites the assembly to
run faster; it goes between compiling and assembling:

```bash
v32opt -L lua -O3 -o obj/gameOpt.asm obj/game.asm
assemble -o obj/gameOpt.vbin obj/gameOpt.asm
packrom obj/gameOpt.xml -o bin/gameOpt.v32
```

`obj/gameOpt.xml` is the twin the compiler already wrote (section 3), so
nothing has to be edited by hand. The demo Makefiles (`demos/*/Makefile`,
`demos/pico8/*/Makefile`, `demos/tic80/*/Makefile`) do all of the above, and build the optimized cart as well when `v32opt`
is installed; a failure in the optimized steps doesn't stop the regular
cart from being built. Copy one as a starting point for your own project.

## 6. Build scripts: `Make.sh` and `Make.bat`

Along with the XML, `v32lua` writes the traditional Vircon32 build scripts,
`Make.sh` (Linux/macOS) and `Make.bat` (Windows), so a project builds with
one command even if you don't use a Makefile:

```bash
./Make.sh        # or: Make.bat
```

They repeat every step of sections 1 to 5 for this project, from the same
information the XML is made from: they create `obj/` and `bin/` (and any
folder an asset needs), run `v32lua` again with the options you gave,
`assemble`, convert each `--#texture` / `--#sound` (`png2vircon` / `wav2vircon`) into the place the XML expects it, and `packrom` into
`bin/game.v32`. Every command is followed by `|| abort_build`
(`|| goto :failed` in the batch file), ending with `BUILD FAILED` or
`BUILD SUCCESSFUL`.

* **They check for the tools.** If `v32lua`, `assemble`, `packrom` or a converter the project needs is not found, the script says `ERROR: NAME is needed to build, but was not found in PATH` and stops. The optimized build
  (`v32opt`, `assemble`, `packrom` of `gameOpt.xml` into `bin/gameOpt.v32`)
  runs only if `v32opt` is found; otherwise it is skipped and the script
  still succeeds. A failure inside the optimized steps is only a warning.
* **Three variables control the optimized build**, as in the scripts v32as, v32cc and v32c++ write: `V32OPT` names the optimizer (default `v32opt`, for one
  that is not in the `PATH`), `V32OPT_FLAGS` its options (default `-O3`;
  `-L lua` is always added), and `NO_OPT` (any value) skips it:
  `V32OPT_FLAGS=-Os ./Make.sh`, `NO_OPT=1 ./Make.sh`
  (`set NO_OPT=1` before `Make.bat`). A skipped or failed optimized build
  also deletes the `bin/gameOpt.v32` of an earlier build, so the twin in
  `bin/` is always this build's.
* **Where they go.** Beside the source file, or in its parent when the
  source is in a folder named `src` and the output is in a sibling folder
  (`src/game.lua`, `-o obj/game.asm` puts them in the project folder, not
  `src/`). All paths in them are relative to the script's folder, and the
  script changes into that folder first, so it can be run from anywhere.
* **Your own scripts are safe.** The first lines say `Generated by v32lua`.
  A `Make.sh` or `Make.bat` without that mark is never overwritten (a
  warning says so). The generated ones are rewritten on every compile, so
  copy one and remove the mark to keep your edits. The `v32lua` command
  inside them passes `--no-build-scripts`, so building from the script
  doesn't rewrite it.
* **Options carry over.** `--api`, `--title`, `--titleopt`,
  `--no-diff-opt-title`, `--rate`, `--bezel`, `--no-bezel`, `--fast-circles`,
  `--gc`, `--gc-check`, `--allow-float-as-clearcolor`, `--keyboard`, `--mouse`,
  `--xml-preserve-paths` and `-w` are repeated in the script's `v32lua`
  line; `-g` also gives `assemble -g program`, and `-b`
  (a BIOS build) is repeated too and gives `assemble -b` (with both:
  `assemble -b -g program`).
* **Tiled maps**: a `.tmx` or `.vmap` named by `--#tilemap` is read by the
  compiler and needs no step in the script. `tiled2vircon` isn't run: make the
  `.vmap` files first, or add those lines to your own copy, before the `v32lua`
  line.

`--no-build-scripts` turns all of this off (the default can also be changed
in `inc/config.h`, `V32LUA_DEFAULT_BUILD_SCRIPTS`). The demo Makefiles and
the test suites pass it, because they build their own way.

### Makefile, other media formats and messages

The following works the same way in the build scripts of v32as, v32cc, v32c++ and v32lua.

* **Which scripts.** `--build-scripts=sh,bat,make` takes any of the three. `sh,bat` are written by default. `--build-script-dir=DIR` (or `--build-script-dir DIR`) puts them elsewhere. `--title-opt` is accepted as well as `--titleopt`. `-MD` / `-MF FILE` write a make dependency file.
* **The Makefile** (GNU make) has the steps of `Make.sh`: `make` builds, `make clean` removes what it built. It rebuilds what changed, following the source, the `--#include`d files, the `--#tilemap` files and the bezel art. A `Makefile` without the `Generated by v32lua` mark is never replaced.
* **Variables**, in the environment of `Make.sh` / `Make.bat` or on the `make` command line: `V32LUA`, `PACKROM`, `PNG2VIRCON`, `WAV2VIRCON`, `MEDIACONV` and `V32OPT` name programs; `V32OPT_FLAGS` replaces `-O3`; `NO_OPT=1` skips the optimized build. `ASSEMBLER` names the assembler (default `assemble`, or what `--assembler` / `--#assembler` set; `v32as` writes the same bytes).
* **Textures and sounds.** `.png` and `.wav` files are converted by the DevTools' `png2vircon` and `wav2vircon`; [MEDIAtoVIRCON](https://github.com/wedge1020/MEDIAtoVIRCON) stands in when the stock converter is not found, or always with `FORCE_MEDIACONV=1`. Other media (`.jpg`, `.gif`, `.bmp`, `.tga`, `.webp`, ... textures; `.mp3`, `.ogg`, `.flac`, `.opus`, ... sounds) are converted by `MEDIAtoVIRCON`, which only a project that declares such a file needs. In a BIOS build the sounds it converts get `--bios` (the BIOS sound limit). A `.vtex` or `.vsnd` needs no conversion.
* **Media that arrives later.** A `--#sound` / `--#texture` hint may name a file that is not there yet (`music/theme.m4a` while the track is still being made) when a raw `.wav` / `.png` of the same name sits beside it. The scripts then choose when the build runs: the media file once it exists (through `MEDIAtoVIRCON`), the raw file until then. `Make.sh` and `Make.bat` test for the file; the `Makefile` picks the rule with `$(wildcard ...)`, so dropping the new file in is enough, with no need to run `v32lua` to rewrite the scripts.
* **Equal names.** Two files that would become the same converted file (`a.png` and `a.jpg` in one folder) are written as `a.vtex` and `a_2.vtex`.
* **A failing optimized step** is a warning, and the regular cartridge is still built (`make` goes on too). An older `bin/NAMEOpt.v32` is removed.

The messages:

```
note: v32opt not used -- skipping the optimized (Opt) build
warning: v32opt failed -- skipping the optimized (Opt) build
warning: the optimized code did not assemble -- skipping the optimized (Opt) build
warning: the optimized cartridge was not packed
ERROR: NAME is needed to build, but was not found in PATH
ERROR: NAME is needed to convert media other than PNG and WAV, but was not found in PATH
```

```
v32lua ... --build-scripts=sh,bat,make ...
make
make NO_OPT=1
MEDIACONV=/opt/v32/MEDIAtoVIRCON ./Make.sh
```

## 7. Heap management (`--gc`)

By default (`--gc none`) the heap is a bump allocator with no collector:
every string, table and closure you make stays until the console is reset,
so a game that makes new ones every frame will eventually run out of memory
(a red "out of memory" screen). The usual cure is to reuse tables. The one
thing the runtime does free, in every `--gc` mode, is garbage it knows
about: when a table outgrows its array or hash part, the old block goes to
a free list (`__mfree`) and later allocations of any kind (strings, tables,
closures) reuse it, first fit by size class; `tostring(number)` likewise
gives back the unused tail of its number-to-text buffer, so it keeps about
5 words instead of 48. A table grown one element at a time to 64 elements
costs about 75 heap words instead of about 128. The cost is 23 RAM words
and 2 instructions per allocation until something has been freed. Dead
tables, strings and closures are still never freed, and `stat(0)` in PICO-8
mode still reports the heap top, so reusable words count as used. The
opt-in alternatives are **`--gc arena`** (you mark a point, allocate
freely, and release everything allocated since the mark in one step) and
**`--gc marksweep`** (a garbage collector frees what the program can no
longer reach; see [below](#mark-and-sweep---gc-marksweep)).

```lua
local m = arena.mark()   -- open an arena: returns the current heap top
-- ... allocate freely: strings, tables, closures ...
arena.release(m)         -- free everything made since mark m (and close
                         -- every arena opened after it)
arena.used()             -- heap words in use right now
```

`arena.*` works in every API mode (native, PICO-8, TIC-80) and needs
`--gc arena` (or `--#gc arena`); without it, using `arena.*` is a compile
error. Marks nest, up to 16 open at once; releasing an outer mark closes the
inner ones too. Releasing something that is not an open mark (never opened,
or already released) or opening a 17th mark stops the program with a red
`ARENA ERROR` screen. Mark, release and used take a few instructions each,
and the time of a release does not depend on how much was allocated. With
`--gc arena`, block reuse pauses while an arena is open (objects made in an
arena must lie above its mark) and a block freed inside an open arena is not
kept, since the release frees it anyway; blocks freed outside arenas, or
below the outermost open mark, are reused once no arena is open. Without
`--gc arena` there are no arenas and the heap only reuses outgrown blocks.

```lua
--#gc arena

function _draw()
  local m = arena.mark()
  cls()
  print("score: " .. score .. "  " .. tostring(time()), 4, 4, 7)  -- temporary strings
  arena.release(m)            -- all of them freed at once
end
```

In a native Vircon32 program, wrap the body of the `main` loop the same way,
around the work done before `system.wait()`.

With `--tic80-commit`, the drawing calls `TIC()` makes are queued and
replayed after it returns, and a queued `print()` still refers to its
string. Release an arena inside `TIC()` and those strings are freed before
they are drawn. Release the *previous* frame's arena at the start of the
next `TIC()` instead, when the queue has been drawn:

```lua
--#gc arena
local frame_mark
function TIC()
  if frame_mark then arena.release(frame_mark) end
  frame_mark = arena.mark()    -- a number: fine to keep in an upvalue
  cls(0)
  print("t=" .. time(), 4, 4)
end
```

**What is safe automatically.** A table made *before* the arena that grows
*inside* it (`bullets[#bullets+1] = b` on a long-lived list, a new key on an
old table) gets its new storage *pinned*: the release keeps the heap up to
that block, so the old table never points into freed memory. The price is
that the arena's other garbage below the pinned block stays allocated (at
most one arena's worth per pin, and tables grow by doubling, so pins are
rare). The runtime's own long-lived buffers (PICO-8 and TIC-80 emulated RAM,
TIC-80 `pmem` and bank buffers, a promoted tilemap) are always pinned.

**The rule.** A value made inside the arena must not be referenced, after
the release, from anything that outlives the arena: a global, a table made
before the mark, an upvalue (a captured local) declared before the mark, or a
local of an outer function. That reference would point at freed memory
(garbage values, crashes). Create long-lived things before the mark or
outside the arena, copy what must survive (for instance a number instead of
a string), or don't put that code in an arena.

**`--gc-check`** (or `--#gc-check`; only with `--gc arena`, otherwise ignored
with a warning) finds violations of the rule while you develop: it panics at
the store with `ARENA ERROR: A VALUE MADE IN THE OPEN ARENA / WAS STORED IN
SOMETHING OLDER (--gc-check)`, with the value's address, the container's
address (0 = a global) and where the arena starts. It checks stores into
globals, writes to upvalues, every table store (`t[k]=v`, `t.k=v`,
constructors, `rawset`, `table.insert`, PICO-8 `add()`, ...; both value and
key) and `setmetatable`. It checks against every open arena, not just the innermost: an outer-arena value stored into a global (or an older table) while an inner arena is open is reported too, and the address shown is the start of the arena the value belongs to. It does not check locals of outer functions, and
numbers, booleans, nil, string literals and plain (non-closure) functions
always pass. It adds a call to each such store (about 9% more cycles in a
table-heavy PICO-8 cart), so it is meant for development builds.

### Mark and sweep (`--gc marksweep`)

**`--gc marksweep`** (or `--#gc marksweep`) adds a garbage collector: strings,
tables and closures that nothing refers to any more are freed, with no change
to the program. It is off by default.

```lua
--#gc marksweep

function _update()
  local msg = "score: " .. score    -- a new string every frame: freed later
  ...
end
```

A collection runs at the end of a frame (the game loop, `_update`/`_draw`,
`TIC()`, `system.wait()`) once the program has allocated as many words since
the last one as were still in use after it (at least 65536 words, 256 KB),
and also whenever an allocation would otherwise run out of memory -- so a
`main()` that never waits is collected too. Only when the heap is still full
after that collection does the red out-of-memory screen appear.

```lua
collectgarbage()              -- or "collect": a full collection now; 0
collectgarbage("count")       -- heap in use, in KB (a float, like Lua's)
collectgarbage("step")        -- a full collection now; true
collectgarbage("stop")        -- no frame-end collections until "restart"
collectgarbage("restart")
collectgarbage("isrunning")   -- false after "stop"
```

`collectgarbage()` needs `--gc marksweep`; in other modes it is a compile
error (unless the program defines its own `collectgarbage`). The option must
be a string literal; Lua's `"incremental"`, `"generational"` and `"setpause"`
style options are not supported. `"stop"` only stops the frame-end
collections: an allocation that would fail still collects first.

**How it works.** Every heap block gets a 2-word header (a check word and its
size with a few flag bits), so the heap is a row of blocks the collector can
walk. *Mark*: starting from the roots -- every fixed RAM word below the heap
(globals, chunk-level locals, the runtime's own pointers) and the whole stack
(locals, temporaries, and the registers, which the collector pushes first) --
every word that looks like a reference to a block (a table, a RAM string, a
closure record, or a raw block address) marks that block, and the words of
every marked block are scanned the same way. The collector is
*conservative*: it does not know which words are references, so a number
that happens to have the bit pattern of a block's address keeps that block
alive. That can only keep some garbage around; it never frees anything in
use. *Sweep*: one pass over the heap turns every run of unmarked blocks into
one free block (neighbours merge) on the same free lists `__mfree` uses, and
a run that ends at the heap top lowers the heap top instead.

**Costs.** 2 words per allocated block (blocks are at least 2 words), a
heap that starts at word 256 or higher, and a few more instructions per
allocation. A collection takes time in proportion to the live data plus one
pass over the heap; in a frame where it runs, it adds to that frame's work.
Tables, closures and strings never move, so references stay valid.

**Arenas and the collector are alternatives**: `--gc` takes one mode, and
`arena.*` is a compile error with `--gc marksweep`. `--gc-check` belongs to
arenas and is ignored with a warning. For testing the collector itself,
**`--gc-stress`** (with `--gc marksweep`) collects before every allocation:
very slow, but a reference the collector fails to see shows up at once.

The command line wins over the hint, and an unknown mode is an error. The
default mode can be changed at build time (`-DV32LUA_DEFAULT_GC=1` for
arenas, `2` for mark and sweep, and `V32LUA_DEFAULT_GC_CHECK`, in
`inc/config.h`).

**Measuring the heap.** v32sim 20261124-dev and later can watch the heap
while a cart runs: `v32sim --heap=PROG.asm PROG.v32`, or headless
`v32orun --heap -a PROG.asm PROG.vbin`. Both print the same lines:

```
HEAP F<n> ptr=0x... used=N peak=N free=N blocks=N floor=0x... pin=0x... depth=N stack=...|-
HEAP PEAK used=N ptr=0x... frame=F
HEAP END ptr=0x... used=N peak=N free=N blocks=N frame=F ...
```

`used` is the heap top minus `HEAP_START`, so it counts blocks sitting on
the free lists too; `free`/`blocks` total those lists (blocks tables have
outgrown, waiting to be reused), so `used - free` is the memory actually in
use. `floor`, `pin`, `depth` and `stack` appear with `--gc arena`. With
`--gc marksweep`, `used` also counts the 2-word block headers, and `free`
is what the last collection (or `__mfree`) put on the free lists.
`free=? blocks=?` means a list looked corrupt -- report it. Frame numbers
differ between the two: v32sim counts from power-on (BIOS frames
included), headless v32orun from 0.

A `used - free` that climbs frame after frame is a leak. In arena mode,
look for a `pin=` that keeps rising (an older table growing inside the
arena) or a `depth=` above 0 at a frame end (an arena that was never
released). The peak tells you how much heap a level or menu needs.

## 8. Integer mode (`--int`)

By default every v32lua number is a 32-bit float, as in the rest of this
manual. `--int` (or a `--#int` hint in the source; `--float` overrides the
hint) compiles the program with **integer numbers** instead: a number is
a 32-bit two's-complement integer, and a float exists only where the
program asks for one. Float mode is untouched by this: without `--int`
the compiler writes exactly the same assembly as before.

```
v32lua --int game.lua -o game.asm
```

Integer mode is for the native Vircon32 API. PICO-8 and TIC-80 programs
need float numbers and are refused with `--int`.

**Range.** Integers run from `math.mininteger` (-2147483648) to
`math.maxinteger` (2130706431, `0x7EFFFFFF`). The words `0x7F000000` to
`0x7FFFFFFF` hold strings, tables, functions, `nil` and booleans, so a
number there does not read back as a number. A literal in that range gets
a warning; arithmetic wraps on 32 bits like the CPU's `IADD`/`IMUL` and can
land there too. A color is the usual case: an alpha of exactly 127 gives
`0x7Fxxxxxx`. `rgba()` turns that alpha into 126 in integer mode; a program
that packs colors itself (`a << 24 | ...`) has to do the same.
`math.huge` is `math.maxinteger`. Literals are taken
modulo 2^32: `0xFFFFFFFF` is -1, `0x80000000` is `math.mininteger`.

**Where floats come from.** A value is a float when the program says so:

- a float literal (`1.5`, `2.0`, `1e3`), `float(x)` or `asfloat(n)`;
- `math.sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sqrt`,
  `exp`, `log`, `log10`, `pow`, `deg`, `rad`, `sinh`, `cosh`, `tanh`,
  `ldexp`, `math.pi`, `math.e`, and `math.random()` with no argument;
- reading a float port: `ioports.gpu.scaleX`, `scaleY`, `angle`,
  `ioports.spu.volume`, `chanvolume`, `chanspeed`;
- arithmetic or a comparison with a float operand (`n * 0.5`);
- `cond and x or y` when both `x` and `y` are numbers the compiler can see (literals, arithmetic, floats) and
  one of them is a float (`big and n * 0.5 or 1`);
- a local that is given a float (`local speed = 1.5`), and a numeric `for`
  whose start, limit or step is a float.

Everywhere else the value is an integer. A float that is stored in a
global, a table, an integer local, a function argument or a return value
is **truncated toward zero** (like C's `int x = 2.7;`): globals, tables,
parameters and results always hold integers. `int(x)` truncates
explicitly, `asint(x)` gives a float's bit pattern and `asfloat(n)` reads
a bit pattern back as a float. `tostring`, `print`, `..` and
`string.format`'s `%f`, `%e`, `%g` and `%s` show a float with its
fraction (`string.format("%.2f", float(1) / 3)` is `"0.33"`; only the
`-` flag and the width are kept for a float argument).

**Arithmetic.** With two integers, `/` divides and truncates toward zero
(`-7 / 2` is -3, as in C); `//` floors (-4) and `%` is Lua's floored
modulo (`-7 % 3` is 2). `x / 0` and `x // 0` give `math.maxinteger`
(`math.mininteger` for a negative `x`) and `x % 0` gives 0 instead of an
error. `^` is an integer power (`2 ^ 10` is 1024; a negative exponent
gives the truncated `1 / x^n`). The bitwise operators use all 32 bits and
their results are signed (`~0` is -1). `math.floor` and `math.ceil` of an
integer give it back, of a float round first; `math.abs`, `min`, `max`
and `fmod` work on integers (on floats when an argument is a float);
`math.random(n)` and `math.random(m, n)` give integers. `math.modf` and
`math.frexp` are compile errors. `tonumber("1.5")` is 1.

**Tables.** An integer key goes straight to the array part, with no
conversion; a float key is truncated (`t[2.5]` is `t[2]`).

**The Vircon32 API.** `ioports` reads and writes, the memory card,
`system.date`/`time`, `system.frames`/`cycles` and `color()` take and give
integers directly. The drawing, sound and input functions (`spr`, `rect`,
`rectfill`, `btn`, `key`, `mouse`, `kbd.*`, `music.*`, `sfx.*`,
`tilemap.*`, `ioports.gpu.clear`/`draw`/`blending`, ...) take
float arguments internally: an integer argument is converted at the call
(exact up to 2^24) and their results come back as integers. `rgba()`
clamps an integer component to 0-255 with two integer instructions
(`IMAX`/`IMIN`, no conversion); a float component (`rgba(0.5 * x, ...)`)
is clamped and truncated in float as before. Same result either way.

**Memory.** `--gc none`, `arena` and `marksweep` all work. The mark and
sweep collector treats a number that happens to equal the address of a
heap block as a reference (it is conservative), so such a block lives
until the number changes. `collectgarbage("count")` gives whole KB.
A collection is quicker than in float mode: arrays of small numbers are
skipped eight words at a time, so a program whose live data is mostly
numbers (a tile map) pauses for less than half as long.

**Things to know.** `__rawasm__` code sees integers, not floats. Lua
functions take integer parameters, so `lib/math.lua`'s C-style wrappers
(`sin(x)` calling `math.sin(x)`) truncate a float argument; call `math.*`
directly. A program can be checked in both modes with the test runner:
`EXTRA_CFLAGS=--int ../run_tests.sh FILE.lua` (add `OPT="v32opt -L lua -O3"`
to run it through the optimizer too).

**The optimizer.** v32opt 20261214-dev reads the `num=int` on the
`;@hints` line and removes the integer number checks it can prove
unnecessary (the value comes from a loop counter with known bounds, a
small constant, an earlier check, ...). Integer arithmetic wraps on the
CPU, so by default a result that could wrap into the boxed values
(`0x7F000000`-`0x7FFFFFFF`) keeps its check. If your program never
overflows `math.mininteger`..`math.maxinteger` (no hashes or random
generators that count on wrap-around), `v32opt -L lua -O3
-fint-assume-no-tag-wrap` removes more checks; the option is off at every
level. In the build scripts: `V32OPT_FLAGS="-O3 -fint-assume-no-tag-wrap" ./Make.sh`.
