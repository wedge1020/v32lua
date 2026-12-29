#!/bin/sh
# Compile-time diagnostics around hints, paths and unsupported libraries (no DevTools needed):
#   - a --#tilemap path is read relative to the source file, not the current directory (the old
#     code used the current directory and blamed "--#include" in its error message);
#   - --#tilemap with a Tiled .tmx: layers, errors, the dependency file;
#   - --#tilemap with a .vmap of tiled2vircon: its size, errors, flip marks, the dependency file;
#   - malformed --# hints: --#texture/--#sound/--#tilemap/--#include that cannot be read are errors,
#     a --#title without quotes, a hint without its value and an unknown hint are warnings
#     (which must not disturb the rest of the parse);
#   - --#api accepts everything --api does (vircon32, native, v32);
#   - -o creates its missing parent folders;
#   - the "main() has no WAIT" warning follows calls to user functions;
#   - os.* / io.* / coroutine.* / debug.* / utf8.* / package.* / ("%d"):format() are compile errors, unless the program defines
#     its own os / io / coroutine.
#   usage: tests/hints/hints.sh <v32lua binary>
set -eu
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
fail=0
no() { echo "FAIL: $*" >&2; fail=1; }

# ok NAME  FILE...      : compiles, exit 0     (stderr in NAME.err)
# bad NAME 'text' FILE... : compile fails and stderr contains `text`
ok()  { n=$1; shift; "$bin" --no-build-scripts "$@" >"$n.out" 2>"$n.err" || no "$n: should compile ($(head -c 300 "$n.err"))"; }
bad() { n=$1; t=$2; shift 2
        if "$bin" --no-build-scripts "$@" >"$n.out" 2>"$n.err"; then no "$n: should be refused"
        elif ! grep -qF -- "$t" "$n.err"; then no "$n: error lacks '$t': $(head -c 400 "$n.err")"; fi; }
warns() { grep -qF -- "$2" "$1.err" || no "$1: no warning containing '$2': $(head -c 400 "$1.err")"; }
quiet() { grep -qF -- "$2" "$1.err" && no "$1: unexpected '$2'" || true; }

body='function main() while true do system.wait() end end'

# ---- tilemap: relative to the source file, from any current directory
mkdir -p proj/maps elsewhere
printf '1,2\n3,4\n' > proj/maps/m.csv
printf '%s\n%s\n' '--#tilemap M "maps/m.csv"' "$body" > proj/g.lua
( cd elsewhere && "$bin" --no-build-scripts -o ../out1.asm ../proj/g.lua ) 2>tm1.err || no "tilemap: path beside the source not found from another directory: $(head -c 300 tm1.err)"
( cd proj && "$bin" --no-build-scripts -o ../out2.asm g.lua ) 2>tm2.err || no "tilemap: path not found when run from the source directory"
# a file that exists only relative to the current directory must NOT be found any more
mkdir -p cwdonly && printf '1,2\n' > cwdonly/only.csv && printf '%s\n%s\n' '--#tilemap M "only.csv"' "$body" > proj/h.lua
( cd cwdonly && "$bin" --no-build-scripts -o ../out3.asm ../proj/h.lua ) >/dev/null 2>tm3.err && no "tilemap: found a file relative to the current directory"
grep -qF "relative to the source file" tm3.err || no "tilemap: message does not explain the rule: $(head -c 300 tm3.err)"
grep -qF -- "--#include" tm3.err && no "tilemap: message still mentions --#include"

# ---- tilemap from a Tiled .tmx: layer by name, errors at the hint's line, the dependency file
reads='function main() local v = tilemap.get(M, 0, 0) system.wait() end'    # unread data is trimmed away
printf '%s\n' '<map width="2" height="1" tilewidth="8" tileheight="8" infinite="0">' \
    '<tileset firstgid="1" name="t"/>' \
    '<layer name="ground"><data encoding="csv">1,2147483650</data></layer>' \
    '<layer name="walls"><data encoding="csv">0,3</data></layer></map>' > proj/maps/l.tmx
printf '%s\n%s\n' '--#tilemap M "maps/l.tmx" "walls" -- the second one' "$reads" > proj/t.lua
( cd elsewhere && "$bin" --no-build-scripts -MF ../t.d -o ../t1.asm ../proj/t.lua ) 2>tx1.err || no "tmx: named layer: $(head -c 300 tx1.err)"
grep -q 'integer 0, 2$' t1.asm || no "tmx: the layer 'walls' is not in the program"
grep -qF 'maps/l.tmx' t.d || no "tmx: not in the dependency file"
printf '%s\n%s\n' '--#tilemap M "maps/l.tmx"' "$reads" > proj/t2.lua; ok tmx_flip proj/t2.lua -o t2.asm; warns tmx_flip 'flip marks dropped; 1 tiles'
grep -q 'integer 0, 1$' t2.asm || no "tmx: without a layer name it is the first layer, unflipped"
printf -- '-- x\n%s\n%s\n' '--#tilemap M "maps/l.tmx" "sky"' "$body" > proj/t3.lua
bad tmx_nolayer 'has no layer "sky"; it has "ground", "walls"' proj/t3.lua -o t3.asm
grep -q 'on line 2\|:2\b\|line 2' tmx_nolayer.err || no "tmx: the error is not at the hint's line: $(head -c 300 tmx_nolayer.err)"
printf '%s\n%s\n' '--#tilemap M "maps/none.tmx"' "$body" > proj/t4.lua; bad tmx_nofile "could not open 'maps/none.tmx'" proj/t4.lua -o t4.asm
printf '%s\n%s\n' '--#tilemap M "maps/l.tmx" walls' "$body" > proj/t5.lua; bad tmx_unquoted 'the layer name goes in double quotes' proj/t5.lua -o t5.asm
printf '%s\n%s\n' '--#tilemap M "maps/m.csv"' '--#tilemap M "maps/l.tmx"' > proj/t6.lua; echo "$body" >> proj/t6.lua; bad tmx_twice 'declared more than once' proj/t6.lua -o t6.asm
sed 's/infinite="0"/infinite="1"/' proj/maps/l.tmx > proj/maps/inf.tmx
printf '%s\n%s\n' '--#tilemap M "maps/inf.tmx"' "$body" > proj/t7.lua; bad tmx_infinite 'the map is infinite' proj/t7.lua -o t7.asm

# ---- tilemap from a .vmap of tiled2vircon: raw words, so the hint gives the width (and the height)
printf '\001\0\0\0\002\0\0\0\003\0\0\0\005\0\0\100\377\377\377\377\0\0\0\200' > proj/maps/g.vmap      # 1, 2, 3, 5 flipped, -1, the lowest number
vmap() { printf -- '-- x\n%s\n%s\n' "--#tilemap M $2" "$reads" > "proj/$1.lua"; }
vmap v1 '"maps/g.vmap" 3 -- wide'
( cd elsewhere && "$bin" --no-build-scripts -MF ../v.d -o ../v1.asm ../proj/v1.lua ) 2>vm1.err || no "vmap: width: $(head -c 300 vm1.err)"
grep -q 'integer 1, 2, 3, 5, -1, 0x80000000$' v1.asm || no "vmap: its tiles are not in the program"
grep -q 'MOV  *R0, 2\.0*$' v1.asm || no "vmap: the height is not worked out"
grep -qF 'flip marks dropped; 1 tiles' vm1.err || no "vmap: no warning for a flip mark"
grep -qF 'maps/g.vmap' v.d || no "vmap: not in the dependency file"
cp proj/maps/g.vmap proj/maps/G.VMAP
vmap v2 '"maps/G.VMAP" 2 3--both'; ok vmap_both proj/v2.lua -o v2.asm
vmap v3 '"maps/g.vmap"';       bad vmap_nowidth 'does not say how wide the map is' proj/v3.lua -o v3.asm
grep -qF "has 6 tiles" vmap_nowidth.err || no "vmap: the error does not say how many tiles there are"
grep -q 'on line 2\|:2\b\|line 2' vmap_nowidth.err || no "vmap: the error is not at the hint's line: $(head -c 300 vmap_nowidth.err)"
vmap v4 '"maps/g.vmap" 4';     bad vmap_width  'has 6 tiles, not rows of 4' proj/v4.lua -o v4.asm
vmap v5 '"maps/g.vmap" 3 3';   bad vmap_height 'has 6 tiles, not 3 x 3' proj/v5.lua -o v5.asm
for size in 0 -3 3x2 3.5 '"walls"' '3 2 1' 99999999999999999999; do
    vmap v6 "\"maps/g.vmap\" $size"; bad vmap_size 'WIDTH [HEIGHT]' proj/v6.lua -o v6.asm
done
printf 'abc' > proj/maps/odd.vmap; : > proj/maps/empty.vmap
vmap v7 '"maps/odd.vmap" 1';   bad vmap_odd    'is not a .vmap: it has 3 bytes' proj/v7.lua -o v7.asm
vmap v8 '"maps/empty.vmap" 1'; bad vmap_empty  'is not a .vmap: it has 0 bytes' proj/v8.lua -o v8.asm
vmap v9 '"maps/none.vmap" 1';  bad vmap_nofile "could not open 'maps/none.vmap'" proj/v9.lua -o v9.asm

# ---- malformed hints
printf '%s\n%s\n' '--#texture bg x.png' "$body" > h1.lua;  bad hint_unquoted  '--#texture: cannot read the hint' h1.lua -o h1.asm
printf "%s\n%s\n" "--#texture bg 'x.png'" "$body" > h2.lua; bad hint_single    '--#texture: cannot read the hint' h2.lua -o h2.asm
printf '%s\n%s\n' '--#sound s "a.wav' "$body" > h3.lua;     bad hint_unclosed  '--#sound: cannot read the hint' h3.lua -o h3.asm
printf '%s\n%s\n' '--#tilemap T maps/m.csv' "$body" > h4.lua; bad hint_tilemap  '--#tilemap: cannot read the hint' h4.lua -o h4.asm
printf '%s\n%s\n' '--#include lib.lua' "$body" > h5.lua;   bad hint_include   '--#include: cannot read the hint' h5.lua -o h5.asm
printf '%s\n%s\n' '--#title My Game' "$body" > h6.lua;     ok  hint_title h6.lua -o h6.asm; warns hint_title '--#title: expected the text in double quotes'
grep -q 'title="h6"' h6.xml || no "hint_title: the cart title should stay the file name"
printf '%s\n%s\n' '--#frobnicate on' "$body" > h7.lua;    ok  hint_unknown h7.lua -o h7.asm; warns hint_unknown "unknown hint '--#frobnicate'"
warns hint_unknown ', assembler)'    # the list in the message names the newest hint too
printf '%s\n%s\n' '--#rate' "$body" > h8.lua;             ok  hint_novalue h8.lua -o h8.asm; warns hint_novalue '--#rate: missing value'
printf '%s\n%s\n' '--########## banner' "$body" > h9.lua; ok  hint_banner h9.lua -o h9.asm;  quiet hint_banner 'unknown hint'
printf '%s\n%s\n' '--#title "Fine"' "$body" > h10.lua;    ok  hint_fine h10.lua -o h10.asm;  quiet hint_fine 'Warning'
# a warning raised while parsing must not make the parser read lines twice
printf '%s\n%s\n%s\n' '--#title My Game' 'function f() return 1 end' "$body" > h11.lua
ok hint_reparse h11.lua -o h11.asm; quiet hint_reparse 'more than once'

# ---- --#api takes what --api takes
for v in vircon32 native v32 pico8 tic80; do
    printf '%s\n%s\n' "--#api \"$v\"" "$body" > a_$v.lua
    case $v in pico8) printf '%s\n' 'function _draw() end' > a_$v.lua; sed -i '1i --#api "pico8"' a_$v.lua ;;
               tic80) printf '%s\n' 'function TIC() end' > a_$v.lua; sed -i '1i --#api "tic80"' a_$v.lua ;; esac
    ok api_$v a_$v.lua -o a_$v.asm
done
printf '%s\n%s\n' '--#api "bogus"' "$body" > a_bad.lua; bad api_bad "unknown API 'bogus'" a_bad.lua -o a_bad.asm

# ---- -o creates its parent folders
printf '%s\n' "$body" > o.lua
ok out_dirs o.lua -o deep/er/still/o.asm
[ -f deep/er/still/o.asm ] && [ -f deep/er/still/o.xml ] || no "-o: output and XML not written in the created folders"
ok out_exists o.lua -o deep/er/still/o.asm
# a plain file where a folder is needed is an error, not a crash
: > blocker
bad out_blocked 'Could not create the output folder' o.lua -o blocker/x/o.asm

# ---- main() "no WAIT" warning follows calls
w() { printf '%s\n' "$2" > "$1.lua"; ok "$1" "$1.lua" -o "$1.asm"; }
w w_direct   'function helper() system.wait() end
function main() while true do helper() end end'
quiet w_direct 'no WAIT'
w w_chain    'function a() system.wait() end
function b() a() end
function main() while true do b() end end'
quiet w_chain 'no WAIT'
w w_none     'function r(n) if n > 0 then r(n - 1) end end
function main() r(3) end'
warns w_none 'main(): no WAIT or ioports.gpu.sync() found in main() or in the functions it calls'
quiet w_none 'only a note'
w w_recur    'function r(n) if n > 0 then r(n - 1) else system.wait() end end
function main() r(3) end'
quiet w_recur 'no WAIT'
w w_indirect 'local t = {} function t.f() system.wait() end
function main() t.f() end'
warns w_indirect 'this is only a note'
w w_sync     'function main() ioports.gpu.sync() end'
quiet w_sync 'no WAIT'

# ---- unsupported libraries
m() { printf 'function main()\n%s\nsystem.wait()\nend\n' "$2" > "$1.lua"; }
m u_os   'local t = os.time()';                       bad lib_os   "'os.time' is not supported: v32lua has no 'os' library" u_os.lua -o u_os.asm
m u_osb  'local x = os';                              bad lib_osb  "'os' is not supported" u_osb.lua -o u_osb.asm
m u_io   'io.write("x")';                             bad lib_io   "'io.write' is not supported: v32lua has no 'io' library" u_io.lua -o u_io.asm
m u_co   'local c = coroutine.create(function() end)'; bad lib_co   "'coroutine.create' is not supported: v32lua has no 'coroutine' library" u_co.lua -o u_co.asm
m u_dbg  'local s = debug.traceback()';              bad lib_dbg  "'debug.traceback' is not supported: v32lua has no 'debug' library" u_dbg.lua -o u_dbg.asm
m u_utf  'local s = utf8.char(65)';                  bad lib_utf  "'utf8.char' is not supported: v32lua has no 'utf8' library" u_utf.lua -o u_utf.asm
m u_pkg  'local s = package.path';                   bad lib_pkg  "'package.path' is not supported: v32lua has no 'package' library" u_pkg.lua -o u_pkg.asm
m u_dbgp8 'debug.traceback()';                       bad lib_dbg_p8 "'debug.traceback' is not supported" --api pico8 u_dbgp8.lua -o u_dbgp8.asm
m u_fmt  'local s = ("%d"):format(3)';                bad lib_fmt  "string method ':format()' is not supported" u_fmt.lua -o u_fmt.asm
m u_mat  'local s = ("abc"):match("b")';              bad lib_mat  "string method ':match()' is not supported" u_mat.lua -o u_mat.asm
m u_p8   'local t = os.time()';                       bad lib_os_p8 "'os.time' is not supported" --api pico8 u_p8.lua -o u_p8.asm
printf 'function TIC()\nlocal t = os.time()\nend\n' > u_t80.lua;  bad lib_os_t80 "'os.time' is not supported" --api tic80 u_t80.lua -o u_t80.asm
# user-defined libraries are untouched
m v_os   'os = {time = function() return 5 end} number_a = os.time()'; ok own_os_global v_os.lua -o v_os.asm
m v_io   'local io = {write = function(s) return s end} number_a = io.write(3)'; ok own_io_local v_io.lua -o v_io.asm
printf 'function main()\nnumber_a = coroutine.create(1)\nsystem.wait()\nend\ncoroutine = {create = function(x) return x end}\n' > v_co.lua
ok own_co_late v_co.lua -o v_co.asm
printf 'local os = {clock = function() return 1 end}\nfunction main()\nnumber_a = os.clock()\nsystem.wait()\nend\n' > v_os2.lua
ok own_os_toplevel_local v_os2.lua -o v_os2.asm
m v_dbg  'local debug = {traceback = function() return 1 end} number_a = debug.traceback()'; ok own_debug_local v_dbg.lua -o v_dbg.asm
printf 'function main()\nnumber_a = package.loaded\nsystem.wait()\nend\npackage = {loaded = 3}\n' > v_pkg.lua
ok own_package_late v_pkg.lua -o v_pkg.asm
printf 'function main()\nlocal s = ("abc"):upper()\nlocal n = string.format("%%d", 3)\nsystem.wait()\nend\n' > v_str.lua
ok string_methods_ok v_str.lua -o v_str.asm

[ "$fail" = 0 ] && echo "hints: all checks passed"
exit $fail
