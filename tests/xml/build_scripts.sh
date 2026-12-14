#!/bin/sh
# Checks the optimized-cart title (--#titleopt, --titleopt, --no-diff-opt-title)
# and the Make.sh / Make.bat v32lua writes:
#   usage: tests/xml/build_scripts.sh <v32lua binary>
# The scripts are run against stub DevTools, so no Vircon32 tools are needed.
set -eu
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
root=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

fail=0
no()  { echo "FAIL: $*" >&2; fail=1; }
has() {   # has FILE 'fixed string'
    grep -qF -- "$2" "$1" || { no "$1 lacks: $2"; }
}
hasnt() { if grep -qF -- "$2" "$1"; then no "$1 contains: $2"; fi; }
title() { sed -n 's/.*<rom [^>]*title="\([^"]*\)".*/\1/p' "$1"; }

proj() {   # proj DIR : a src/ + obj/ project
    rm -rf "$1"; mkdir -p "$1/src/textures" "$1/src/sounds" "$1/obj"
    touch "$1/src/textures/ship.png" "$1/src/sounds/vroom.wav"
    cat > "$1/src/game.lua" <<'LUA'
--#title "My Game"
--#texture SHIP "textures/ship.png"
--#sound VROOM "sounds/vroom.wav"
function main() while true do system.wait() end end
LUA
}

# ---- optimized title
proj t1
"$bin" -w --no-build-scripts -o t1/obj/game.asm t1/src/game.lua
[ "$(title t1/obj/game.xml)" = "My Game" ]               || no "title: $(title t1/obj/game.xml)"
[ "$(title t1/obj/gameOpt.xml)" = "My Game [optimized]" ] || no "default opt title: $(title t1/obj/gameOpt.xml)"

"$bin" -w --no-build-scripts --no-diff-opt-title -o t1/obj/game.asm t1/src/game.lua
[ "$(title t1/obj/gameOpt.xml)" = "My Game" ]            || no "--no-diff-opt-title: $(title t1/obj/gameOpt.xml)"

"$bin" -w --no-build-scripts --titleopt "Fast & Loose" -o t1/obj/game.asm t1/src/game.lua
[ "$(title t1/obj/gameOpt.xml)" = "Fast &amp; Loose" ]   || no "--titleopt: $(title t1/obj/gameOpt.xml)"
[ "$(title t1/obj/game.xml)" = "My Game" ]               || no "--titleopt changed the regular title"

sed -i '1a --#titleopt "Hint Opt"' t1/src/game.lua
"$bin" -w --no-build-scripts -o t1/obj/game.asm t1/src/game.lua
[ "$(title t1/obj/gameOpt.xml)" = "Hint Opt" ]           || no "--#titleopt: $(title t1/obj/gameOpt.xml)"
"$bin" -w --no-build-scripts --titleopt "Cli Opt" -o t1/obj/game.asm t1/src/game.lua
[ "$(title t1/obj/gameOpt.xml)" = "Cli Opt" ]            || no "CLI over hint: $(title t1/obj/gameOpt.xml)"
"$bin" -w --no-build-scripts --no-diff-opt-title -o t1/obj/game.asm t1/src/game.lua
[ "$(title t1/obj/gameOpt.xml)" = "Hint Opt" ]           || no "explicit titleopt must beat --no-diff-opt-title"
sed -i '/titleopt/d' t1/src/game.lua
sed -i '1a --#no-diff-opt-title' t1/src/game.lua
"$bin" -w --no-build-scripts -o t1/obj/game.asm t1/src/game.lua
[ "$(title t1/obj/gameOpt.xml)" = "My Game" ]            || no "--#no-diff-opt-title: $(title t1/obj/gameOpt.xml)"

# ---- scripts: src/ and obj/ siblings -> the project folder
proj t2
"$bin" --rate 44100 -o t2/obj/game.asm t2/src/game.lua
[ -f t2/Make.sh ] && [ -f t2/Make.bat ] || no "scripts not in the project folder"
[ ! -e t2/src/Make.sh ] || no "script written in src/"
has t2/Make.sh '"$V32LUA" --no-build-scripts --rate 44100 -o obj/game.asm src/game.lua || abort_build'
has t2/Make.sh '"$TEXCONV" src/textures/ship.png -o obj/ship.vtex || abort_build'
has t2/Make.sh '"$SNDCONV" src/sounds/vroom.wav -o obj/vroom.vsnd || abort_build'
has t2/Make.sh 'ASSEMBLER="${ASSEMBLER:-assemble}"'
has t2/Make.sh '"$ASSEMBLER" obj/game.asm -o obj/game.vbin || abort_build'
has t2/Make.sh '"$PACKROM" obj/game.xml -o bin/game.v32 || abort_build'
has t2/Make.sh 'command -v "$V32OPT"'
has t2/Make.sh 'V32OPT_FLAGS="${V32OPT_FLAGS:--O3}"'
has t2/Make.sh 'V32LUA="${V32LUA:-v32lua}"'
has t2/Make.sh 'need_tool "$V32LUA"'
has t2/Make.sh '"$V32OPT" -L lua $V32OPT_FLAGS -o obj/gameOpt.asm obj/game.asm'
has t2/Make.sh '"$PACKROM" obj/gameOpt.xml -o bin/gameOpt.v32'
has t2/Make.sh 'BUILD SUCCESSFUL'
has t2/Make.bat '"%V32LUA%" --no-build-scripts --rate 44100 -o obj\game.asm src\game.lua || goto :failed'
has t2/Make.bat '"%TEXCONV%" src\textures\ship.png -o obj\ship.vtex || goto :failed'
has t2/Make.bat 'call :have_tool "%V32OPT%"'
has t2/Make.bat '"%V32OPT%" -L lua %V32OPT_FLAGS% -o obj\gameOpt.asm obj\game.asm'
has t2/Make.bat 'call :need_tool "%V32LUA%"'
has t2/Make.bat 'BUILD FAILED'
has t2/Make.bat 'echo note: v32opt not used -- skipping the optimized ^(Opt^) build'
[ ! -e t2/Makefile ] || no "a Makefile without asking for one"
grep -q "$(printf '\r')" t2/Make.bat || no "Make.bat lacks CR LF line ends"
grep -q "$(printf '\r')" t2/Make.sh && no "Make.sh has CR LF line ends"
[ -x t2/Make.sh ] || no "Make.sh is not executable"
sh -n t2/Make.sh || no "Make.sh does not parse"
bash -n t2/Make.sh 2>/dev/null || true

# ---- running it against stub tools
stubs="$work/stubs"; mkdir -p "$stubs"
for t in assemble packrom png2vircon wav2vircon; do
    printf '#!/bin/sh\necho "%s $*" >> "%s/calls.txt"\n' "$t" "$work" > "$stubs/$t"
    chmod +x "$stubs/$t"
done
ln -s "$bin" "$stubs/v32lua"
# without v32opt: skipped, still succeeds
out=$(cd / && PATH="$stubs:/usr/bin:/bin" "$work/t2/Make.sh" 2>&1) || no "Make.sh failed without v32opt: $out"
echo "$out" | grep -q 'BUILD SUCCESSFUL' || no "no BUILD SUCCESSFUL: $out"
echo "$out" | grep -qxF 'note: v32opt not used -- skipping the optimized (Opt) build' || no "v32opt skip not reported: $out"
[ -d t2/bin ] || no "bin/ not created"
grep -q 'packrom obj/game.xml' calls.txt || no "packrom not run"
grep -q 'packrom obj/gameOpt.xml' calls.txt && no "optimized path ran without v32opt"
# with v32opt
printf '#!/bin/sh\necho "v32opt $*" >> "%s/calls.txt"\n' "$work" > "$stubs/v32opt"; chmod +x "$stubs/v32opt"
: > calls.txt
out=$(PATH="$stubs:/usr/bin:/bin" t2/Make.sh 2>&1) || no "Make.sh failed with v32opt: $out"
grep -q 'packrom obj/gameOpt.xml -o bin/gameOpt.v32' calls.txt || no "optimized path did not run"
grep -q 'v32opt -L lua -O3 -o obj/gameOpt.asm obj/game.asm' calls.txt || no "v32opt not run with -L lua -O3"
# V32OPT_FLAGS and V32OPT
: > calls.txt
out=$(V32OPT_FLAGS="-O2 -v" PATH="$stubs:/usr/bin:/bin" t2/Make.sh 2>&1) || no "Make.sh failed with V32OPT_FLAGS: $out"
grep -q 'v32opt -L lua -O2 -v -o obj/gameOpt.asm' calls.txt || no "V32OPT_FLAGS ignored"
cp "$stubs/v32opt" "$work/myopt"; rm "$stubs/v32opt"
: > calls.txt
out=$(V32OPT="$work/myopt" PATH="$stubs:/usr/bin:/bin" t2/Make.sh 2>&1) || no "Make.sh failed with V32OPT: $out"
grep -q 'packrom obj/gameOpt.xml' calls.txt || no "V32OPT ignored"
mv "$work/myopt" "$stubs/v32opt"
# an old twin is removed when the optimized build is skipped or fails
touch t2/bin/gameOpt.v32
out=$(NO_OPT=1 PATH="$stubs:/usr/bin:/bin" t2/Make.sh 2>&1) || no "Make.sh failed with NO_OPT: $out"
[ ! -e t2/bin/gameOpt.v32 ] || no "an old bin/gameOpt.v32 survived a build with NO_OPT"
has t2/Make.bat 'if exist bin\gameOpt.v32 del bin\gameOpt.v32'
# NO_OPT
: > calls.txt
out=$(NO_OPT=1 PATH="$stubs:/usr/bin:/bin" t2/Make.sh 2>&1) || no "Make.sh failed with NO_OPT: $out"
echo "$out" | grep -qxF 'note: v32opt not used -- skipping the optimized (Opt) build' || no "NO_OPT not reported: $out"
grep -q 'packrom obj/gameOpt.xml' calls.txt && no "NO_OPT did not skip the optimized build"
# a failing tool aborts
printf '#!/bin/sh\nexit 1\n' > "$stubs/assemble"
out=$(PATH="$stubs:/usr/bin:/bin" t2/Make.sh 2>&1) && no "Make.sh ignored a failing tool"
echo "$out" | grep -q 'BUILD FAILED' || no "no BUILD FAILED"
# no v32lua on the path
out=$(PATH="/usr/bin:/bin" t2/Make.sh 2>&1) && no "Make.sh ran without v32lua"
echo "$out" | grep -qxF 'ERROR: v32lua is needed to build, but was not found in PATH' || no "missing-v32lua message absent: $out"

# ---- regenerating keeps a generated script current, but never touches a foreign one
echo "mine" > t2/Make.sh
"$bin" --no-build-scripts -w -o t2/obj/game.asm t2/src/game.lua
[ "$(cat t2/Make.sh)" = "mine" ] || no "--no-build-scripts rewrote Make.sh"
"$bin" -o t2/obj/game.asm t2/src/game.lua 2> warn.txt
[ "$(cat t2/Make.sh)" = "mine" ] || no "a Make.sh v32lua did not write was overwritten"
grep -q 'exists and was not generated by v32lua' warn.txt || no "no warning for the foreign Make.sh"
has t2/Make.bat 'Generated by v32lua'

# ---- source and output in the same folder: scripts beside the source
rm -rf t3; mkdir t3; cp t2/src/game.lua t3/; mkdir -p t3/textures t3/sounds; touch t3/textures/ship.png t3/sounds/vroom.wav
"$bin" -w -o t3/game.asm t3/game.lua
[ -f t3/Make.sh ] || no "no script beside the source"
has t3/Make.sh '"$TEXCONV" textures/ship.png -o ship.vtex'
has t3/Make.sh '"$PACKROM" game.xml -o bin/game.v32'

# ---- --xml-preserve-paths
proj t4
"$bin" -w --xml-preserve-paths -o t4/obj/game.asm t4/src/game.lua
has t4/Make.sh '"$PACKROM" game.xml -o bin/game.v32'
[ -f t4/game.xml ] || no "preserve mode: no XML in the project folder"
has t4/game.xml '<binary path="obj/game.vbin" />'
has t4/Make.sh 'src/textures/ship.png -o src/textures/ship.vtex'

# ---- --build-scripts=sh,bat,make, --build-script-dir, -MD/-MF, other media through MEDIAtoVIRCON
cd "$work"
unset NO_OPT OPTFAIL V32OPT V32OPT_FLAGS V32LUA PACKROM PNG2VIRCON WAV2VIRCON MEDIACONV FORCE_MEDIACONV MAKEFLAGS MFLAGS MAKELEVEL
st="$work/stubs2"; mkdir -p "$st"
cat > "$st/assemble" <<'STUB'
#!/bin/sh
echo "assemble $*" >> "$STUBLOG"; while [ "$1" != -o ]; do shift; done; echo VBIN > "$2"
STUB
cat > "$st/packrom" <<'STUB'
#!/bin/sh
echo "packrom $*" >> "$STUBLOG"; [ -f "$1" ] || exit 3
d=$(dirname "$1")
for f in $(sed -n 's/.*<[a-z]* path="\([^"]*\)".*/\1/p' "$1"); do [ -f "$d/$f" ] || { echo "packrom: missing $d/$f"; exit 4; }; done
while [ "$1" != -o ]; do shift; done; echo ROM > "$2"
STUB
cat > "$st/v32opt" <<'STUB'
#!/bin/sh
echo "v32opt $*" >> "$STUBLOG"; [ -z "$OPTFAIL" ] || exit 1
while [ "$1" != -o ]; do shift; done; cp "$3" "$2"
STUB
for c in png2vircon wav2vircon MEDIAtoVIRCON; do
    cat > "$st/$c" <<STUB
#!/bin/sh
echo "$c \$*" >> "\$STUBLOG"; [ -f "\$1" ] || exit 3; echo OUT > "\$3"
STUB
done
chmod +x "$st"/*
ln -s "$bin" "$st/v32lua"
STUBLOG="$work/stub2.log"; export STUBLOG
OLDPATH=$PATH; PATH="$st:/usr/bin:/bin"; export PATH
rm -rf m; mkdir -p m/src m/assets m/obj
for f in a.png a.jpg s.wav s.mp3; do : > m/assets/$f; done
cat > m/src/main.lua <<'LUA'
--#include "other.lua"
--#texture A "../assets/a.png"
--#texture J "../assets/a.jpg"
--#sound W "../assets/s.wav"
--#sound M "../assets/s.mp3"
function main() while true do system.wait() end end
LUA
echo 'N = 1' > m/src/other.lua
cd m
v32lua -w --build-scripts=sh,bat,make --title-opt 'My Opt' -o obj/main.asm src/main.lua 2>err.txt || no "--build-scripts=sh,bat,make: $(cat err.txt)"
{ [ -f Make.sh ] && [ -f Make.bat ] && [ -f Makefile ]; } || no "three scripts"
has obj/main.xml 'path="a.vtex"'
has obj/main.xml 'path="a_2.vtex"'
has obj/main.xml 'path="s_2.vsnd"'
has err.txt 'would both be'
[ "$(title obj/mainOpt.xml)" = "My Opt" ] || no "--title-opt: $(title obj/mainOpt.xml)"
hasnt Make.sh '--build-scripts'
has Make.bat '"%MEDIACONV%" assets\a.jpg -o obj\a_2.vtex'
: > "$STUBLOG"; ./Make.sh > log 2>&1 || no "Make.sh: $(cat log)"
{ [ -f bin/main.v32 ] && [ -f bin/mainOpt.v32 ]; } || no "Make.sh: both cartridges"
has "$STUBLOG" 'png2vircon assets/a.png -o obj/a.vtex'
has "$STUBLOG" 'MEDIAtoVIRCON assets/a.jpg -o obj/a_2.vtex'
has "$STUBLOG" 'wav2vircon assets/s.wav -o obj/s.vsnd'
has "$STUBLOG" 'MEDIAtoVIRCON assets/s.mp3 -o obj/s_2.vsnd'
NOTE='note: v32opt not used -- skipping the optimized (Opt) build'
FAILED='warning: v32opt failed -- skipping the optimized (Opt) build'
OPTFAIL=1 ./Make.sh > log 2>&1 && grep -qxF "$FAILED" log && [ -f bin/main.v32 ] && [ ! -f bin/mainOpt.v32 ] || no "Make.sh: v32opt fails: $(cat log)"
: > "$STUBLOG"; PNG2VIRCON=nosuchpng ./Make.sh > log 2>&1 || no "Make.sh without png2vircon: $(cat log)"
has "$STUBLOG" 'MEDIAtoVIRCON assets/a.png -o obj/a.vtex'
MEDIACONV=nosuchconv ./Make.sh > log 2>&1 && no "Make.sh: a missing MEDIAtoVIRCON passed"
grep -qxF 'ERROR: nosuchconv is needed to convert media other than PNG and WAV, but was not found in PATH' log || no "missing MEDIAtoVIRCON: $(cat log)"
if command -v make >/dev/null 2>&1; then
    make clean > log 2>&1; : > "$STUBLOG"
    make > log 2>&1 || no "make: $(cat log)"
    { [ -f bin/main.v32 ] && [ -f bin/mainOpt.v32 ]; } || no "make: both cartridges"
    has "$STUBLOG" 'MEDIAtoVIRCON assets/s.mp3 -o obj/s_2.vsnd'
    has obj/main.d 'src/other.lua'
    make > log 2>&1; grep -q 'main\.lua' log && no "make: a second run compiles again: $(cat log)"
    sleep 1; touch src/other.lua; make > log 2>&1; grep -q 'main\.lua' log || no "make: a changed --#include: $(cat log)"
    NO_OPT=1 make > log 2>&1 && grep -qxF "$NOTE" log && [ ! -f bin/mainOpt.v32 ] || no "make: NO_OPT: $(cat log)"
    OPTFAIL=1 make > log 2>&1 && grep -qxF "$FAILED" log && [ ! -f bin/mainOpt.v32 ] || no "make: v32opt fails: $(cat log)"
    make clean > log 2>&1
    { [ ! -f bin/main.v32 ] && [ ! -f obj/main.asm ] && [ -f src/main.lua ] && [ -f assets/a.png ]; } || no "make clean"
    NO_OPT=1 make MEDIACONV=nosuchconv > log 2>&1 && no "make: a missing MEDIAtoVIRCON passed"
    grep -q 'ERROR: nosuchconv is needed to convert media other than PNG and WAV' log || no "make: missing MEDIAtoVIRCON message: $(cat log)"
    # the run that writes the Makefile writes no dependency file: the first make must still learn the --#include files
    rm -rf obj bin Makefile; v32lua -w --build-scripts=sh,make -o obj/main.asm src/main.lua >/dev/null 2>&1
    NO_OPT=1 make > log 2>&1; grep -q 'main\.lua' log || no "the first make after generating: $(cat log)"
    sleep 1; touch src/other.lua; NO_OPT=1 make > log 2>&1; grep -q 'main\.lua' log || no "make: an --#include touched after the first make: $(cat log)"
    sleep 1; echo 'depTwo = 2' > src/more.lua; cp src/main.lua main.keep; { echo '--#include "more.lua"'; cat main.keep; } > src/main.lua
    NO_OPT=1 ./Make.sh > log 2>&1; NO_OPT=1 make > log 2>&1; sleep 1; touch src/more.lua; NO_OPT=1 make > log 2>&1
    grep -q 'main\.lua' log || no "make after Make.sh: a new --#include: $(cat log)"
    make clean > log 2>&1; { [ ! -f obj/main.d ] && [ ! -f obj/main.d.made ]; } || no "make clean: the dependency file and its stamp"
    cp main.keep src/main.lua
fi
echo 'all:' > Makefile
v32lua -w --build-scripts=make -o obj/main.asm src/main.lua > err.txt 2>&1
[ "$(cat Makefile)" = "all:" ] || no "a hand-written Makefile was overwritten"
v32lua --build-scripts=make -o obj/main.asm src/main.lua > err.txt 2>&1
has err.txt '[Semantic Warning]'
hasnt err.txt 'Internal Compiler'

v32lua --build-scripts=zsh -o obj/main.asm src/main.lua > err.txt 2>&1 && no "--build-scripts=zsh accepted"
has err.txt "unknown build script format 'zsh' (use sh, bat and/or make)"
v32lua -w --build-scripts=sh --build-script-dir out/s -o obj/main.asm src/main.lua >/dev/null 2>&1
{ [ -f out/s/Make.sh ] && [ ! -f out/s/Make.bat ]; } || no "--build-script-dir"
./out/s/Make.sh > log 2>&1 && [ -f out/s/bin/main.v32 ] || no "--build-script-dir: the script builds: $(cat log)"
v32lua -w --no-build-scripts -MF obj/deps.mk -o obj/main.asm src/main.lua >/dev/null 2>&1
grep -q '^obj/main.asm: src/main.lua .*src/other.lua' obj/deps.mk || no "-MF: $(cat obj/deps.mk)"
printf '%s\n' '--#texture F "f.png"' '--#sound C "c.mp3"' 'function error_handler() end' 'function main() while true do system.wait() end end' > bios.lua
: > f.png; : > c.mp3; rm -f Makefile
v32lua -w -b --build-scripts=sh,make bios.lua >/dev/null 2>&1 || no "BIOS with an .mp3"
has Make.sh '"$MEDIACONV" c.mp3 -o c.vsnd --bios'
has Makefile 'c.mp3 -o c.vsnd --bios'

# ---- --assembler / --#assembler: the assembler the scripts run (ASSEMBLER overrides both)
rm -rf asm1; mkdir -p asm1; cd asm1
printf '%s\n' '--#assembler "v32as"' 'function main() while true do system.wait() end end' > g.lua
v32lua --build-scripts=sh,bat,make -o g.asm g.lua > err.txt 2>&1 || no "--#assembler: compile: $(cat err.txt)"
hasnt err.txt 'unknown hint'
has Make.sh 'ASSEMBLER="${ASSEMBLER:-v32as}"'
has Make.sh '"$ASSEMBLER" g.asm -o g.vbin || abort_build'
has Make.bat 'if not defined ASSEMBLER set "ASSEMBLER=v32as"'
has Make.bat '"%ASSEMBLER%" g.asm -o g.vbin || goto :failed'
has Makefile 'ASSEMBLER ?= v32as'
has Makefile '$(ASSEMBLER) g.asm -o g.vbin'
rm -f Make.sh Make.bat Makefile
v32lua --assembler myas --build-scripts=sh -o g.asm g.lua > err.txt 2>&1 || no "--assembler: $(cat err.txt)"
has Make.sh 'ASSEMBLER="${ASSEMBLER:-myas}"'
cp "$st/assemble" "$st/myas"; sed -i 's/echo "assemble/echo "myas/' "$st/myas"
: > "$STUBLOG"; NO_OPT=1 ./Make.sh > log 2>&1 || no "--assembler: the script fails: $(cat log)"
grep -q '^myas g.asm -o g.vbin' "$STUBLOG" || no "--assembler: myas not run: $(cat "$STUBLOG")"
: > "$STUBLOG"; NO_OPT=1 ASSEMBLER=assemble ./Make.sh > log 2>&1
grep -q '^assemble g.asm -o g.vbin' "$STUBLOG" || no "ASSEMBLER does not override: $(cat "$STUBLOG")"
rm -f Make.sh
v32lua --v32as --build-scripts=sh -o g.asm g.lua > err.txt 2>&1 || no "--v32as: $(cat err.txt)"
has Make.sh 'ASSEMBLER="${ASSEMBLER:-v32as}"'
cd "$work"

# ---- a media hint whose file is missing, with a raw file beside it: chosen when the build runs
rm -rf fb; mkdir -p fb/music; cd fb
printf '%s\n' '--#sound tune "music/tune.m4a"' 'function main() while true do system.wait() end end' > g.lua
printf 'RIFF' > music/tune.wav
v32lua --build-scripts=sh,bat,make -o obj/g.asm g.lua > err.txt 2>&1 || no "fallback: compile: $(cat err.txt)"
has Make.sh 'if [ -f music/tune.m4a ]; then'
has Make.sh '"$MEDIACONV" music/tune.m4a -o obj/tune.vsnd || abort_build'
has Make.sh '"$SNDCONV" music/tune.wav -o obj/tune.vsnd || abort_build'
has Make.bat 'if exist music\tune.m4a ('
has Makefile 'ifneq ($(wildcard music/tune.m4a),)'
: > "$STUBLOG"; NO_OPT=1 ./Make.sh > log 2>&1 || no "fallback: Make.sh fails: $(cat log)"
grep -q '^wav2vircon music/tune.wav' "$STUBLOG" || no "fallback: the .wav was not converted: $(cat "$STUBLOG")"
: > "$STUBLOG"; NO_OPT=1 make > log 2>&1 || no "fallback: make fails: $(cat log)"
sleep 1; printf 'M4A' > music/tune.m4a
: > "$STUBLOG"; NO_OPT=1 make > log 2>&1 || no "fallback: make fails with the .m4a: $(cat log)"
grep -q '^MEDIAtoVIRCON music/tune.m4a' "$STUBLOG" || no "fallback: make did not take the new .m4a: $(cat "$STUBLOG")"
: > "$STUBLOG"; NO_OPT=1 ./Make.sh > log 2>&1 || no "fallback: Make.sh fails with the .m4a: $(cat log)"
grep -q '^MEDIAtoVIRCON music/tune.m4a' "$STUBLOG" || no "fallback: Make.sh did not take the new .m4a: $(cat "$STUBLOG")"
cd "$work"

PATH=$OLDPATH; export PATH

[ $fail = 0 ] && echo "build_scripts: OK"
exit $fail
