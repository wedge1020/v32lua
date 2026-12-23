#!/bin/sh
# Debug line markers around the runtime library (-g):
#   the runtime routines emitted after the user's code (__malloc and the rest) must not carry a
#   ";@src FILE:LINE" marker. Before 20261204-dev the line counter kept its last value after
#   ";@src -", so the allocator was marked with the program's last line, and a debugger's
#   backtrace taken inside __malloc named that line.
#   usage: tests/debug/src_markers.sh <v32lua binary>
set -eu
bin=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
cat > leak.lua <<'LUA'
score = 0
function game_loop()
    score = score + 1
    local text = "SCORE " .. score
    print(8, 8, text)
end
LUA
"$bin" -g --no-build-scripts -o leak.asm leak.lua >leak.out 2>leak.err || { echo "FAIL: compile: $(head -c 300 leak.err)" >&2; exit 1; }
fail=0
for label in __malloc __malloc_bump __strcat_alloc; do
    grep -q "^$label:" leak.asm || { echo "FAIL: no $label in the output" >&2; fail=1; continue; }
    # the last ;@src marker before the label
    marker=$(awk -v l="$label:" '/^;@src /{m=$0} $0==l{print m; exit}' leak.asm)
    if [ "$marker" != ";@src -" ]; then
        echo "FAIL: $label is under '$marker', expected ';@src -'" >&2; fail=1
    fi
done
# a runtime routine must not be followed by a marker of the user's file either
awk '/^__malloc:/{r=1} r && /^;@src .*leak\.lua:/{print "FAIL: user line marker inside the runtime: " $0; bad=1} END{exit bad}' leak.asm >&2 || fail=1
# with --#include (20261223-dev): each line under its own file and number, not its place in the combined source
mkdir -p part
printf -- '-- a comment\n\nfunction twice(n)\n    return n * 2\nend\n' > part/more.lua
printf -- '--#include "part/more.lua"\nscore = 1\nfunction game_loop()\n    score = twice(score)\nend\n' > parts.lua
"$bin" -g --no-build-scripts -o parts.asm parts.lua >parts.out 2>parts.err || { echo "FAIL: compile: $(head -c 300 parts.err)" >&2; exit 1; }
for want in 'part/more.lua,4,twice' 'parts.lua,4,game_loop' 'parts.lua,2,__chunk'; do
    grep -q ",$want\$" parts.asm.debug || { echo "FAIL: no $want in the debug map" >&2; cat parts.asm.debug >&2; fail=1; }
done
[ $(grep -c 'parts.lua,[6-9]' parts.asm.debug) -eq 0 ] || { echo "FAIL: lines past the end of parts.lua" >&2; fail=1; }
[ $fail -eq 0 ] && echo "src_markers: ok"
exit $fail
