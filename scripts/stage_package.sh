#!/bin/sh
# scripts/stage_package.sh FOLDER: lay out the release zip of v32lua in FOLDER (a new one), from what is built in bin/. Run it from the top of the
# sources. The release workflow and scripts/release-build.sh use it. The layout is that of the v32tools folder (/usr/local/Vircon32/v32tools, or
# C:\Program Files\Vircon32\v32tools), which the tools share:
#     v32lua[.exe], v32tone[.exe], LICENSE
#     include/v32lua/*.lua     the --#include library: v32lua finds it here, next to itself
#     docs/v32lua/             README*.md, doc/ beside them so that links work, and the manual page in each language
set -eu
[ $# = 1 ] && [ -f inc/v32lua.h ] || { echo "usage: scripts/stage_package.sh FOLDER (from the top of the sources)" >&2; exit 2; }
[ ! -e "$1" ] || { echo "stage_package: $1 exists already" >&2; exit 1; }
fail() { echo "stage_package: $*" >&2; exit 1; }
PKG=$1
DOCS=$PKG/docs/v32lua
mkdir -p "$PKG/include/v32lua" "$DOCS/doc"
cp bin/* "$PKG/"
if [ -f LICENSE ]; then cp LICENSE "$PKG/"; fi
cp lib/*.lua "$PKG/include/v32lua/"
cp README*.md man/*.1 "$DOCS/"
cp doc/*.md "$DOCS/doc/"
