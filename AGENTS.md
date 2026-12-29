# v32lua -- notes for agents

(`AGENTS.md` is the shared agent-instruction file; `CLAUDE.md` only imports it.)

v32lua is a Lua-subset compiler written in C (Flex/Bison + a hand-written
emitter): **Lua in, Vircon32 assembly (`.asm`) plus a cartridge `.xml` out.**
There is no VM and no interpreter; Lua compiles straight to native assembly.
It is a *substitute* for the Vircon32 C compiler, not a Lua implementation:
when real Lua and the console disagree, the console wins. Assembling
(`assemble`), asset conversion (`png2vircon`, `wav2vircon`) and packing
(`packrom`) are separate Vircon32 DevTools steps v32lua does not run.

## Writing Lua for v32lua

**Just write it, these work:** `local`/global variables; multiple assignment
and swaps; `while`, `repeat`, numeric and generic `for` (`pairs`/`ipairs`/your
own iterator); `break`, `goto`/`::label::`; closures with shared upvalues;
recursion; variadics `...` and multi-value returns (up to 32 values);
tables with the `:` method sugar; `setmetatable` with `__index`,
`__newindex`, `__call`, `__tostring`, `__len`, `__metatable`; string
methods (`s:sub()`, `rep`, `byte`, `find`, `lower`, `reverse`, `gsub`...);
long `[[strings]]`; `1e-3` literals; `& | ~ << >>` bitwise operators (and
PICO-8's extras in that mode); `__asm__("...{var}...")` / `__rawasm__`.

**Not ordinary Lua -- the mistakes agents make most:**
- **Every number is a float32.** No integer subtype; integers above 2^24 are
  inexact, bitwise results with more than 24 significant bits are rounded.
  Keep test arithmetic inside 2^24. Values are NaN-boxed (`doc/NaN_boxing.md`),
  so a raw 32-bit word can read back as `nil`.
- **`print(x, y, value)`** takes screen coordinates first and draws with the
  BIOS font. It is not stdout and not a function value (`type(print)` fails).
- **A program must define `main()` or `game_loop()`** (missing = compile
  error); `init()` is optional and runs once first. Top-level statements
  (globals, calls) run once at start via `__global_scope_initialization`,
  before `main()`/`game_loop()`. `game_loop()` gets a `WAIT` for free; in
  `main()` you must call `system.wait()` yourself (the compiler only warns:
  `emit_main_wait_status` in `emit.c` follows direct calls to user functions;
  calls through variables/tables/closures make it a "can't follow" note).
- A top-level `local` is **promoted to a global**; a `local` in a top-level
  `do`/`if`/`for` block read from a function is *not* diagnosed (known gap).
- A bare `return` is accepted (in `main()`, other functions, `if` and loops;
  it returns `nil`). The README's quirks section says so.
- Reading `os`, `io`, `coroutine`, `debug`, `utf8` or `package` (or a non-existent string method on a
  string literal, `("%d"):format(x)`) is a compile error (`diagnose_missing_library`
  in `node/types.c`) -- unless the program declares its own symbol of that name.
- **No** `require`/`dofile` (use `--#include`), `pcall`/`error`/`assert`,
  `select`, callable `next`, `string.match`/`gmatch`, `("%d"):format()`,
  arithmetic/comparison/concat metamethods (`__add`, `__eq`, `__lt`,
  `__concat`...), coroutines, or garbage collection by default (bump
  allocator that only reuses the blocks tables outgrow: build tables once, not
  per frame; `s = s .. c` in a loop is quadratic). The opt-in exceptions are `--gc arena` (`--#gc arena`):
  `arena.mark()` / `arena.release(m)` / `arena.used()` free everything
  allocated since a mark in one step; and `--gc marksweep` (`--#gc marksweep`):
  a conservative mark-and-sweep collector, plus `collectgarbage()`
  (`doc/USAGE.md`, section 7).
- Arithmetic on non-numbers (`nil + 1`, `"abc" + 1`) raises nothing; the
  result is meaningless. A numeric `for` whose start, limit or step is not a
  number (a numeric string is converted) panics when the loop is entered
  (`__for_number_*` in `runtime/exec.s`); a step of 0 still loops (a test
  relies on it). Division by zero / `log(0)` give finite answers.
- **Keyboard and mouse need extra hardware** (v32io adapter or the modified
  emulator); the console has only gamepads. Everything compiles and runs
  without them, but no key is ever down, so neither `make tests` nor the
  headless harness can show those paths working.

**Larger programs (lessons from the `nostalgick` platformer, 20+ `--#include`d
files; none of this is a compiler bug, it is what the runtime model implies):**
- **No GC means pool everything that lives per frame.** Per-frame `{...}`
  tables, `a .. b` strings (e.g. a HUD score) and rebuilt lists leak for the
  whole session. Pre-allocate fixed pools of tables with an `alive` flag,
  reuse one scratch list, cache a formatted string and rebuild it only when
  its number changes. Keep an `n_alive` counter so idle pools skip their loop.
  (Default mode only. With `--gc marksweep` the collector frees such garbage,
  at the cost of a collection every so many frames. With `--gc arena`, wrap the per-frame work in
  `arena.mark()` / `arena.release(m)` instead. The rule: after the release,
  nothing that outlives the arena -- a global, a table made before the mark,
  an upvalue or outer local declared before it -- may still hold a value made
  inside it. Tables made before the mark that grow inside it are pinned
  automatically. Build with `--gc-check` while developing to find violations; it checks every open arena, not just the innermost.)
- **Long worlds: keep object lists sorted by x and iterate a window.** With
  hundreds of platforms/enemies/pickups (a 20000px level), every table field
  read is a builtin `CALL`, so a loop over everything per frame blows the
  frame budget. Insert sorted, binary-search (`lower_bound`) the first entry
  near the camera/player, loop forward until past the window, and `break`.
  Compact dead entries in place instead of rebuilding the list. Split very
  wide tiled objects (e.g. ground strips) into short chunks so culling works.
- **Hidden per-frame allocators:** string concatenation in a pause/menu draw
  and building a small table per cloud/particle each frame both ended in the
  red out-of-memory screen after a minute idle. Cache the strings, keep
  module-level arrays for fixed layouts.
- **Table field reads are builtin calls** (`__builtin_table_get`). Hoist
  `local x = o.x` out of loops, and stagger expensive per-entity checks
  across frames.
- **Top-level `local`s become globals shared by every included file**, so two
  files with the same top-level `local` name collide. Prefer `Module = {}`
  plus `function Module.fn()` over top-level `local function` helpers, and
  give constants unique names.
- **Resource hints are positional** (`--#texture`, `--#sound`, `--#include`
  keep source order and ids follow it). Append new sounds at the end rather
  than inserting; inserting renumbers every later sound.
- **Colors:** pack with `rgba()` where it is used; a literal `-1` is folded to
  `0xFFFFFFFF` (white, "no tint"), so `ioports.gpu.multiply = -1` resets a
  tint. A packed word kept in a variable or table field can read back as
  `nil` (see NaN-boxing) -- store the r/g/b components instead.

**API modes** are chosen by `--api`, else `--#api`, else detected (`.p8` =
PICO-8, `.tic` = TIC-80, entry points `TIC()` / `_draw()`/`_update()`). Picking
`pico8` or `tic80` **replaces** the native surface, it does not add to it.
Both layers' known gaps are listed in the README roadmap and `doc/PICO8.md`,
`doc/TIC80.md`; `pal()`/`palt()` in PICO-8 are warned no-ops.

## Hints, assets and the XML (read before touching this)

- `--#title`, `--#texture NAME "path.png"`, `--#sound NAME "path.wav"`,
  `--#tilemap NAME "map.csv"` (or `"map.tmx" ["Layer"]`, `"map.vmap" WIDTH [HEIGHT]`), `--#include "f.lua"`, `--#api` etc. are plain
  Lua comments the compiler reads. `NAME` becomes a global holding the
  resource number, assigned **in source order** (including across includes),
  and that order *is* the order in the XML. Never reorder them casually.
- Precedence: command-line option > `--#` hint > `inc/config.h` default.
- **Malformed hints are reported** (`check_hint_syntax` in `ast.c`): an unreadable
  `--#texture`/`--#sound`/`--#tilemap`/`--#include` is an error; a `--#title`
  without quotes, a hint without its value and an unknown hint name are
  warnings. A new hint must be added to `k_known_hints` (and `k_valued_hints`)
  there or it gets the "unknown hint" warning. `--#api` takes what `--api` takes
  (`pico8`, `tic80`, `vircon32`, `native`, `v32`). `compiler_warning` restores
  the lexer's read position of `yyin` (a warning raised while parsing used to
  re-read lines).
- **V32SYNTH (`--#tone NAME "f.tone"`)**: `doc/V32SYNTH.md` is the spec.
  `src/v32synth.c` (`inc/v32synth.h`) is the tool-neutral part (the `.tone`
  parser, MML, waves, the C model of the player, ROM tables, MIDI import) and
  must stay free of v32lua globals: `bin/v32tone` links it alone. `src/synth.c`
  is the v32lua glue (hint, `NAME.member` constants, `synth.*` intrinsics,
  wave sounds, defines); `src/runtime/synth.s` is the player, emitted only
  with the hint (non-synth output stays byte-identical). The runtime and
  `v32s_render()` must change together: `v32tone render` is compared with a
  cart's `v32sim --spu-trace` output. Voices use SPU channels 4..15; with the
  hint `sfx.play()` round robin is 1..3 (`;#if SYNTH` in `vircon32.s`).
  `synth.volume(v, "music"|"sfx")` picks its routine at compile time
  (`emit_synth_volume`); slot word 16 is the address of the slot's group
  volume, and `V32SYNTH_MUSICVOL` / `V32SYNTH_SFXVOL` must stay neighbours.
  Tests: `testing/synth/`; demo: `demos/synth/`.
- **`--#tilemap` and `.tmx`**: `src/tmx.c` + `inc/tmx.h` are the reader
  shared with v32as, v32cc, v32c++, v32csharp, V32BASIC and MEDIAtoVIRCON:
  change them together. The
  `NAME_WIDTH` ... globals (`src/tilemap.c`) are claimed after the symbol
  pre-pass, only for names the program has not declared.
- **`--#tilemap` and `.vmap`** (`vmap_read` in `src/tmx.c`, called by
  `parse_tilemap_vmap` in `internals.c`): raw
  little-endian words as `tiled2vircon` writes them, with no size in the file,
  so the hint must give the width. Flip marks left in a number (bits 28-30)
  are dropped with a warning; negative numbers are kept.
- **`--#tilemap` paths are relative to the source file** (`path_beside` in
  `pathutil.c`, like the texture/sound paths), not to the current directory.
- **`-o` creates its folders** (`path_make_parent_dirs`, `ensure_output_dir` in
  `main.c`, called before the first thing written beside the output).
- `--#include` is a textual paste before lexing, once per file, cycle-checked.
  Search order: including file's dir, cwd, `$V32LUA_INCLUDE`, built-in
  install path, then `include/v32lua` beside the executable. `lib/*.lua`
  holds the standard-library ports.
- **XML paths (read this before touching `emit_cart_xml`).** `packrom` resolves
  every path in the XML relative to the XML itself. Default: the XML lands
  **next to the `-o` file** (`-o obj/game.asm` gives `obj/game.xml`) and holds
  **bare file names**: `<binary path="game.vbin" />`, and `--#texture S
  "textures/ship.png"` becomes `ship.vtex`, so the converted `.vbin`/`.vtex`/
  `.vsnd` belong **beside the XML** (demo Makefiles run `png2vircon ... -o
  obj/ship.vtex`). Two assets that collapse to one name keep just enough
  directories to be unique (`ship.vtex`, then `extra/ship.vtex`); only a whole-
  path collision warns. `--xml-preserve-paths` restores the hint paths as
  written, puts the XML in the **project folder** (`path_project_dir`: the source's
  directory, or its parent when the source is in `src/` and the output in a
  sibling such as `obj/`, the same folder the build scripts use) under the
  output's base name (`game.xml`), re-bases hint paths onto it
  (`src/textures/ship.vtex`, `emit.c` keeps the source dir in `g_xml_src_dir`)
  and makes `<binary>` relative to it (`obj/game.vbin`). It mirrors v32c++'s option of the same name (same
  collision rule, same `Opt` twin); keep the two in step.
- **An `Opt` twin is always written** beside every XML (`gameOpt.xml`, same
  content but `<binary path="gameOpt.vbin" />`) for builds through `v32opt`.
  Demo Makefiles must not `mv` or `sed` XML any more; they pack
  `obj/$(DEMO).xml` / `obj/$(DEMO)Opt.xml` directly. Never hand-edit these.
- **v32lua also writes assets itself**: PICO-8/TIC-80 carts get
  `<out>_pico8.vtex`, `<out>_shapes.vtex`, `<out>_sfxNN.vsnd`, a `_bezel.vtex`,
  `pico8_toneN.vsnd`, etc., beside the output (the `-o` directory). They are
  registered with `cart_resource_append_generated` (the `generated` flag on
  `CARTresource`), which is how `--xml-preserve-paths` knows to name them
  relative to the XML rather than to the source. Use it for any new file the
  compiler writes; plain `cart_resource_append` is for `--#` hints. Generated
  names get their extension *appended*, hint names get theirs *swapped*.
  Hint-declared assets are only *named*, never converted; the user runs
  `png2vircon`/`wav2vircon`.
- **The `Opt` twin has its own title**: `--#titleopt` / `--titleopt` (CLI
  wins), else the title + `" [optimized]"`, unless `--#no-diff-opt-title` /
  `--no-diff-opt-title` (an explicit titleopt still beats it). The logic is
  `cart_title_for_variant` in `emit.c`; the state is in `ast.c`.
- **`Make.sh` / `Make.bat` are generated too** (`src/buildscript.c`, called
  right after `emit_cart_xml`; `--no-build-scripts` or `V32LUA_DEFAULT_BUILD_SCRIPTS`
  turns them off). They go beside the source, or one level up when the source
  is in `src/` and the output in a sibling (`obj/`); they reuse
  `cart_xml_resolve_names` so asset names match the XML, repeat the CLI
  options recorded in `main.c` (`RECORD_OPT`: add new output-affecting
  options there), check for `v32lua`, and run the `v32opt` path only when
  `v32opt` exists. A script lacking the `Generated by v32lua` mark is never
  overwritten. **Every harness that runs v32lua must pass `--no-build-scripts`**
  (demo/testing Makefiles, CMake tests, `tools/headless/runlua`), or it litters
  source directories with scripts. `tests/xml/build_scripts.sh` runs the
  generated scripts against stub tools.
  The assembler is the scripts' `ASSEMBLER` variable: `--assembler NAME`
  (or `--v32as`) on the command line, else `--#assembler "NAME"`, else
  `assemble` (`g_assembler` in `ast.c`). A media hint whose file is missing
  but has a raw `.wav`/`.png` beside it (`Asset.media`) is chosen when the
  script runs (`[ -f ]`, `if exist`, `$(wildcard)`), so a late `.m4a` needs
  no regeneration.
- **`-b` builds a BIOS** (`g_bios_mode`): the output starts with the hardware
  error vector (`generator.c`), `V32_CART_PAGE` is `0x10000000` instead of
  `0x20000000` (`emit.c`; runtime code must use the symbol, never the
  literal), the XML `<rom>` is `type="bios"`, and the build scripts repeat
  `-b` for `v32lua` and `assemble`. `main.c` enforces the three constraints
  (native API, exactly one texture, exactly one sound (packrom's rule), plus `error_handler`).
  `tests/xml/bios.sh bin/v32lua` (`xml/bios`) covers it and needs no DevTools.
- A texture/sound id that disagrees with its XML position is an internal
  warning, not a feature: ids must equal position.

## Working on the project

- Build: `make` (recurses into `src/`, writes `bin/v32lua`). `make clean`
  also cleans `testing/` and `demos/`. CMake is an alternative build over the
  same sources; `ctest` only checks that tests compile (and that
  `testing/fail/` programs are refused).
- Tests: `make tests` compiles, assembles with `assemble`, packs and runs
  every `testing/*/NN_*.lua` on **v32sim** (`--turbo`, frame-limited, with a
  blank memory card; `testing/run_tests.sh`), comparing globals named
  `number_*`/`string_*`/`boolean_*` (or `bool_*`)/`hex_*`, by name, to the
  `=== EXPECTED OUTPUT ===` block in the file. It needs the Vircon32 DevTools and
  v32sim (20261205-dev or newer for every test to pass) on `PATH`.
  `tests/loops/for_errors.sh bin/v32lua` checks the numeric-`for` panics there.
  Expected values must be what the console does: check on `v32orun --bios B
  --cart C` (real GPU/SPU/memory card) when in doubt.
  `tests/hints/hints.sh bin/v32lua` (`hints/diagnostics`, no DevTools) covers
  malformed hints, tilemap paths, `-o` folders, the `main()` WAIT warning and
  the `os`/`io`/`coroutine`/`debug`/`utf8`/`package`/string-method errors.
  `tests/xml/xml_paths.sh bin/v32lua` (also a `ctest` entry, `xml/paths`)
  checks the cartridge XML in both modes and needs no DevTools. `tests/xml/build_scripts.sh bin/v32lua` (`xml/build_scripts`)
  does the same for the optimized title and the build scripts;
  `tests/xml/bios.sh bin/v32lua` (`xml/bios`) for `-b`.
  `make asmcheck` / `make v32check` only assemble / pack. Passing a bare
  compile proves little.
- Without those: `tools/headless/` runs carts on the official CPU cores through v32sim's
  `v32orun` (`make oracle COMPUTERSOFTWARE=...` in v32sim once, `V32SIM_HOME` pointing at it;
  then `runlua prog.lua`, `unittest.py`). v32lua has no runner of its own. GPU/SPU are logging stand-ins, so rendering and audio are
  not checked. `tests/audit/run_all.sh` diffs plain-Lua programs against a
  reference Lua 5.4 (`$LUA54`); `R_*` globals are compared.
- Fix the compiler, don't bend test or demo source to dodge a bug.
- Add a test: a new `testing/<category>/NN_name.lua` with the expected-output
  block; unit tests are `function main()` wrappers (often `__rawasm__` with
  `__debugN:` labels). Compiler-refusal cases go in `testing/fail/`. A test needing
  more than 30 frames says `--@ frames: N` in its header; a test that must end in a
  panic screen (`__arena_err_*`, `__oom_handler`) has a `=== EXPECTED TRAP ===` /
  `label: NAME` block instead of (or, placed before it, with) the values. A test
  that needs sounds declares `--#sound` hints and `--@ stub-sounds: N` (N samples
  of silence, written by `run_tests.sh`).
- Layout: `src/node/*.c` AST node codegen, `src/intrinsics/*.c` built-in
  calls and `ioports.*` paths (add new ones here), `src/emit.c` assembly and
  XML printing, `src/pathutil.c` path helpers for the XML, `src/buildscript.c` Make.sh/Make.bat, `src/main.c` options
  and driver, `src/pico8_*.c` /
  `src/tic80_*.c` the compatibility layers. `inc/` holds the headers;
  `src/Makefile` globs `node/` and `intrinsics/` but lists core files by hand.
- **The runtime is assembly**, `src/runtime/*.s`, pulled into the binary by
  `src/runtime_embed.S` (`.incbin`) and appended to output by file
  (`runtime_req`). Edit the `.s`, rebuild.
- **Runtime trimming** (`src/rtrim.c`, `inc/rtrim.h`, called from
  `generate_program()`): the program is written to a temporary file, then
  the runtime region is cut into units (a label plus the comment lines just
  above it, so `;@fn` hints travel with their routine) and only units
  reachable from the program are written: roots are every identifier
  outside the runtime and every `%define` / `;@src` line; a unit also keeps
  the unit after it when it does not end in `JMP`/`RET`/`HLT` (code falls
  through) or when it ends in data and the next unit starts with data (one
  table split by labels). Rules for runtime code: reach routines and data by
  name (a label named in an instruction or a data word); code that falls into
  the next label is fine; never compute an address past a label from another
  label (an offset from `__tbl` that lands in `__tbl2` keeps only `__tbl`); never put a
  `%`-directive other than `%define` in a runtime file (any `%include`, or
  another directive inside the runtime, makes the trim keep the whole runtime,
  safe but large). Duplicate labels also turn it off. `--no-runtime-trim`
  keeps everything, `--runtime-trim-stats` prints the counts. Panic paths
  that print a fixed boxed string call `__print_string` (`print.s`), not
  `__builtin_print`, so a program that never prints does not carry
  `tostring` and float formatting just for the out-of-memory message. The `*.s.txt` copies from
  `make context` / `make put` are paste-into-chat snapshots: never edit them.
- **Integer mode** (`--int`, `--#int`; `--float` overrides): `src/intmode.c` +
  `inc/intmode.h` (`g_int_mode`; float typing `expr_is_float`, integer
  arithmetic, `float()`/`int()`/`asfloat()`/`asint()`, the integer math
  functions, the float bridge for the drawing/sound/input API). Floats are
  generated by switching back to the float generator for one expression
  (`intmode_emu_begin`/`intmode_emu_end`, `__intmode_float` wrapper nodes).
  The header says `num=int` for v32opt (`generator.c`). Write
  -2147483648 as `0x80000000` (the stock assembler refuses the decimal).
  Tags move to `0x7F000000`-`0x7FFFFFFF` (`doc/NaN_boxing.md`); the boxed
  test is `AND x, BOXED_TESTMASK` / `IEQ x, NAN_VALUE` (emit.c rewrites
  `AND Rx, NAN_VALUE` in int mode). Runtime lines that differ carry a `;#i
  [replacement]` marker (float mode drops the marker, int mode substitutes
  or deletes the line; never on a file's last line) or sit in `;#if
  INTMODE` blocks. **Float output must stay byte-identical:** any C change
  for int mode goes behind `g_int_mode`, and before shipping compare the
  `.asm` of every `testing/**/*.lua` against a build without the change in
  `--gc none`, `arena` and `marksweep`. Tests: `testing/intmode/` (files
  carry `--#int`); `EXTRA_CFLAGS=--int ../run_tests.sh F.lua` runs a float
  test in int mode (string expectations dropped, numbers truncated). The
  test runner cannot read `string_*` globals back in int mode: compare
  strings inside Lua.
- **Heap modes** (`--gc none|arena|marksweep`, `--gc-check`, `--gc-stress`): `src/gc.c` + `inc/gc.h`
  (mode state, emitted defines/init, store-check emitter),
  `src/runtime/arena.s` (emitted only in arena mode), `src/intrinsics/arena.c`
  (the `arena.*` intrinsics), `src/runtime/marksweep.s` (emitted only in
  marksweep mode), `src/intrinsics/collectgarbage.c`, tests in `testing/gc/`.
  `gc_emit_safepoint()` is called at every frame end (beside the v32io
  frame-end hooks); in marksweep mode it emits `CALL __gc_safepoint`.
- **Mark and sweep** (`--gc marksweep`): every block has a 2-word header
  below the address `__malloc` returns (`[P-2]` = P XOR `GC_MAGIC`, `[P-1]` =
  size | `GC_SIG` | `GC_FREE` | `GC_MARK`), so the heap from `HEAP_START` to
  `HEAP_POINTER` is an unbroken row of blocks; `HEAP_START` is at least 256.
  The mark is conservative (fixed RAM words below `HEAP_START`, the stack from
  SP up, every word of a marked block; a stack word or RAM string pointing
  inside a block finds it by looking down for the nearest header), so the
  runtime needs no pointer maps -- but it must keep the row intact: never
  bump or lower `HEAP_POINTER` by hand, give a block back only with `__mfree`
  (the size argument is ignored, the header has it) or `__gc_trim` (a tail).
  Every register is pushed by `__gc_collect`, so a routine may hold a block
  only in a register across `__malloc`. `--gc-stress` collects before every
  allocation: run a new runtime routine's tests with it.
- **Conditional runtime blocks:** runtime `.s` files can bracket lines with
  `;#if NAME` / `;#if !NAME` / `;#else` / `;#endif` (nestable);
  `emit_embedded_asm()` (`emit.c`) keeps only the selected lines. Names:
  `GC_ARENA`, `GC_NONE`, `GC_CHECK`, `GC_MARKSWEEP`, `GC_STRESS` (`gc_asm_flag` in `gc.c`). The markers are
  plain comments to the assembler and to `tools/check_clobbers.py`, which
  therefore computes clobbers over all branches (a superset of any one mode,
  the safe direction for `;@fn ... clobbers=`). Regenerate
  `src/runtime_clobbers.h` after editing a runtime file.
- **Block reuse (all modes):** `__mfree` (`memory.s`; stack: `[BP+3]` = raw
  block, `[BP+2]` = size; preserves every register; drops blocks under 2
  words) puts a block on a free list by size class (bin k = 2^k .. 2^(k+1)-1
  words; 23 fixed RAM words, `FREE_MASK` + 22 bin heads). `__malloc` tries the
  first 4 blocks of its own bin, then the head of the smallest non-empty larger
  bin (splitting; a remainder of 2+ words goes back), else bumps the heap top.
  Reused memory is not zeroed: every allocation site must initialise what it
  allocates. Any runtime code that replaces a block it alone owns (the table
  grow routines, the trimmed tail in `__ftoa_terminate`) may free the old one,
  but only after its last read. `__malloc` keeps its R0-R3, R6 clobber
  contract. In arena mode nothing is reused while an arena is open and blocks
  freed inside one are not kept. Outside marksweep mode this is not a
  collector: dead tables, strings and closures are never freed. Test:
  `testing/gc/04_block_reuse.lua`.
- **Runtime label names:** runtime labels must not end in `_return` or `_skip`,
  or look like `_mvpad_N` / `_mvarg_N`: those are the suffixes the compiler
  generates for user functions (`__NAME_return`), and a clash fails assembly
  (`__ftoa_return` once collided with `lib/string.lua`'s `ftoa`).
- **Heap layout is read by v32sim:** `v32sim --heap` / `v32orun --heap` (v32sim 20261124-dev) decode `HEAP_POINTER`, `HEAP_START`, the arena words (`ARENA_FLOOR`, `ARENA_PIN_TOP`, `ARENA_DEPTH`, `ARENA_STACK`) and the free lists: `FREE_MASK` bit k set while bin k is not empty, 22 bins at `FREE_BINS`, a free block's header `[next, size]` (in marksweep mode the same two words sit after the block's 2-word GC header, so the report still reads; its `used` then includes the headers). Changing any of that (the names, the bin count or rule, the header) breaks its report: tell v32sim in the same change.
- **Runtime routines and v32opt:** `tools/check_clobbers.py` finds the routines the compiler calls from `CALL __name` strings, literal names passed to `emit_runtime_call_intrinsic()`, and `{ "name", nargs, "__routine" }` tables -- a routine reached any other way gets no `clobbers=` hint (safe, just slower). Avoid reading a register-passed input after a `PUSH Rn ... POP Rn` save around a call: v32opt 20261124-dev took such a register for "not an input" and deleted the caller's setup (`__arena_check_core` hit this). `__malloc` / `__malloc_owned` carry a `nonzero` attribute on their `;@fn` line (doc/HINTS.md).
- **Allocation in the runtime:** `__malloc` never returns 0 (it goes to the
  out-of-memory panic screen itself), so callers need no check; never bump the
  heap pointer by hand. A new allocation of a block *owned by an existing
  object* (a table's array/hash block, ...) or of a persistent runtime buffer
  must use `__malloc_owned` (same contract as `__malloc`, plus R0 = raw
  address of the owning object, or 0 for a long-lived runtime buffer); in
  arena mode that is what pins the block. Without arena mode it is just a
  second label on `__malloc`. `__panic_with_message` (`memory.s`) is the
  allocation-free red panic screen (R1 = boxed ROM string).
- Generated `src/lexer.c`, `src/parser.c`, `inc/parser.h` are checked in.
  Editing `lexer.l`/`parser.y` makes `make` call flex/bison (bison 3.x, flex
  2.6.x); if they are not installed the build fails, so regenerate where
  they are and commit the outputs.
- Defaults (sample rates, gamepad ports, include path, bezel, fast circles)
  live in `inc/config.h`.
- Version: the single `#define VERSION` in `inc/v32lua.h`; `make version`
  stamps the three man pages and the `doc/DEBUGGING.md` footer (release
  builds refuse a mismatch: run it after every VERSION change).
  `make sysinstall` needs `PREFIX=`/`DESTDIR=` awareness (it, and cmake,
  install the man page gzipped as `v32lua.1.gz`), and `DEST_LANG=all|en|es|fr`
  picks the installed docs.
- Releases: `.github/workflows/release-builds.yml` ("Generate Global
  Binaries", run by hand) builds every platform; a `release` run then makes
  the GitHub release `v<VERSION>` from `.github/release-notes.md` (`@VERSION@`
  is replaced), a draft unless `publish_release` is ticked. Keep the release
  text's feature list in step with the README. It mirrors v32c++'s workflow
  (the same `release` job); keep the two in step.
- Docs: `README.md`, `doc/API.md` (authoritative intrinsic reference),
  `doc/USAGE.md` (command line, hints, XML, build steps), `doc/PICO8.md`,
  `doc/TIC80.md`, `doc/V32FFI.md`, `doc/NaN_boxing.md`, `doc/FEATURES.md`,
  `doc/DEBUGGING.md`. **Only** README, `doc/API.md` and `doc/USAGE.md` have
  Spanish and French translations (`*.es.md`, `*.fr.md`), as do the man pages
  (`man/v32lua.es.1`, `man/v32lua.fr.1`): when you change an English one,
  update the translations or say they are stale. When a limitation is lifted,
  update the README roadmap / quirks sections and this file.
- Related tools: `v32opt` (assembly optimizer, goes between compile and
  assemble), v32c++ (C++ to Vircon32 C), v32sim, v32io. Sibling projects, not
  part of this tree.
