#!/bin/sh
# scripts/release-build.sh, by `make release-build`: this system's release zip of v32lua, from start to end: the program, its tests, the zip, and a
# test of what is in the zip. It ends up in build/dist. The release workflow makes the macOS zips with this same script, so a zip made here can
# stand in for one of its; `make release-upload` puts it into the release.
#   MAC_ARCH=     on a Mac: x86_64 or arm64, if not this Mac's own. The tests of x86_64 on Apple silicon need Rosetta
#   CC=, JOBS=    the compiler, and how many jobs make runs at once
#   DISTNAME=     another name for the zip (the workflow's test runs)
# It builds a copy of the sources in build/release: what `make` has built in bin/ and its objects are left alone.
set -e
cd "$(dirname "$0")/.."
MAKE=${MAKE:-make}
say() { printf '\n== %s\n' "$*"; }
stop() { echo "release-build: $*" >&2; exit 1; }
need() { for t in "$@"; do command -v "$t" >/dev/null || stop "$t is needed, and is not here"; done; }
# what the calling make was given is for this script: passed on, it would override what is set here
unset MAKEFLAGS MFLAGS MAKELEVEL MAKEOVERRIDES PREFIX DESTDIR DEST_LANG VERSION V 2>/dev/null || :

V=$(sed -n 's/^#define[[:space:]]*VERSION[[:space:]]*"\(.*\)".*/\1/p' inc/v32lua.h | head -n 1)
[ -n "$V" ] || stop "no version in inc/v32lua.h"
EXE=
case $(uname -s) in
    Darwin) OS=macos ;; MINGW*|MSYS*|UCRT*|CLANG*|CYGWIN*) OS=windows EXE=.exe ;;
    *) OS=$(uname -s | tr A-Z a-z) ;;
esac
ARCH=$(uname -m | sed 's/^aarch64$/arm64/; s/^amd64$/x86_64/; s/^armv7.*/armv7-rpi/')
[ "$MSYSTEM" != CLANGARM64 ] || ARCH=arm64
if [ -z "$CC" ]; then for c in cc gcc clang; do if command -v $c >/dev/null; then CC=$c; break; fi; done; fi
need "${CC%% *}" zip unzip
CANNOT=
if [ $OS = macos ]; then
    ARCH=${MAC_ARCH:-$ARCH}
    case $ARCH in arm64|x86_64) ;; *) stop "MAC_ARCH is x86_64 or arm64" ;; esac
    CC="$CC -arch $ARCH"
    MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-11.0}; export MACOSX_DEPLOYMENT_TARGET
    [ "$ARCH" = "$(uname -m)" ] || arch "-$ARCH" /usr/bin/true 2>/dev/null ||
        CANNOT="this Mac does not run $ARCH programs (on Apple silicon: softwareupdate --install-rosetta)"
fi
NAME=${DISTNAME:-v32lua-$V-$OS-$ARCH}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)}
say "$NAME"

# ---- a copy of the sources: what git has or would add, or (not a clone) everything but what a build leaves
rm -rf build/release
mkdir -p build/release/src build/dist
if [ -e .git ] && command -v git >/dev/null; then
    [ -z "$(git status --porcelain 2>/dev/null)" ] || echo "note: this tree has changes that are not committed"
    git log -1 --format='commit %h, %cs' 2>/dev/null || :
    git -c core.quotePath=false ls-files -co --exclude-standard | while IFS= read -r f; do if [ -f "$f" ]; then printf '%s\n' "$f"; fi; done > build/release/files
    tar cf - -T build/release/files | (cd build/release/src && tar xpf -)
else
    tar cf - --exclude=./build --exclude=./bin --exclude=./obj --exclude=./dist --exclude='./*.zip' . | (cd build/release/src && tar xpf -)
fi
cd build/release/src
mkdir -p bin
m() { "$MAKE" --no-print-directory -j"$JOBS" CC="$CC" "$@"; }
strip_bin() { for f in bin/*; do if [ -f "$f" ] && [ -x "$f" ]; then strip "$f" || echo "note: could not strip $f"; fi; done; }
build() {
    touch src/parser.c inc/parser.h; sleep 1; touch src/lexer.c     # the committed ones: bison and flex do not run
    m; strip_bin
}
tests() { sh scripts/smoke_test.sh "bin/v32lua$EXE" lib "$V"; }

say "the program"
build

say "the tests"
if [ -n "$CANNOT" ]; then echo "NOT RUN: $CANNOT"; else tests || stop "the tests failed"; fi

if [ $OS = macos ]; then
    say "what it needs beside it"
    otool -L "bin/v32lua"
    if otool -L "bin/v32lua" | tail -n +2 | grep -vE '^[[:space:]]+(/usr/lib/|/System/)'; then stop "it needs a library that macOS does not have"; fi
fi

say "the zip"
sh scripts/stage_package.sh ../package
(cd ../package && zip -qr "../$NAME.zip" ./*)
mv -f "../$NAME.zip" ../../dist/
cd ..
mkdir try && unzip -q "../dist/$NAME.zip" -d try
if [ -n "$CANNOT" ]; then echo "NOT TRIED OUT: $CANNOT"
else
    OUT=$("try/v32lua$EXE" --version 2>&1) || stop "the program in the zip does not run: $OUT"
    echo "$OUT" | head -n 1
    case $OUT in *"$V"*) ;; *) stop "the program in the zip is not $V" ;; esac
fi
cd ../dist
printf '\n%s  %s\n' "$( (sha256sum "$NAME.zip" 2>/dev/null || shasum -a 256 "$NAME.zip" 2>/dev/null || sha256 -q "$NAME.zip") | cut -d' ' -f1)" "$NAME.zip"
[ $OS != linux ] || echo "it needs the C library of this system, or a later one"
echo "build/dist/$NAME.zip is ready. Into the release on GitHub: make release-upload"
