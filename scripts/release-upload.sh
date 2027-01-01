#!/bin/sh
# scripts/release-upload.sh [ZIP...], by `make release-upload [FILES=...]`: put zips into the release v<VERSION> of v32lua on GitHub (a draft too),
# and their checksums into its SHA256SUMS.txt. Without ZIP: this version's in build/dist. Files of the same name there are replaced.
# Asks before it does anything; YES=1: does not. Needs GitHub's program: https://cli.github.com, `gh auth login` once.
# The release workflow adds the macOS zips with it.
set -e
cd "$(dirname "$0")/.."
V=$(sed -n 's/^#define[[:space:]]*VERSION[[:space:]]*"\(.*\)".*/\1/p' inc/v32lua.h | head -n 1) REPO=${REPO:-wedge1020/v32lua}
stop() { echo "release-upload: $*" >&2; exit 1; }
[ -n "$V" ] || stop "no version in inc/v32lua.h"
command -v gh >/dev/null || stop "gh is needed (brew install gh; gh auth login). Without it: the release's page, Edit, and the zip and its line in SHA256SUMS.txt by hand"
if [ $# = 0 ]; then
    for z in build/dist/v32lua-"$V"-*.zip; do case $z in *-test-*) ;; *) [ ! -f "$z" ] || set -- "$@" "$z" ;; esac; done
    [ $# -gt 0 ] || stop "no zip of $V in build/dist. make release-build makes it"
fi
for z in "$@"; do
    [ -f "$z" ] || stop "no $z. make release-build makes it"
    case $(basename "$z") in *-test-*) stop "$z is of a test run" ;; v32lua-"$V"-*) ;; *) stop "$z is not of version $V" ;; esac
done
gh release view "v$V" -R "$REPO" >/dev/null || stop "$REPO has no release v$V. The workflow makes it (Actions, Generate Global Binaries, release)"
echo "Into the release v$V of $REPO:"; for z in "$@"; do echo "    $z"; done
if [ -z "$YES" ]; then printf 'Go on? [y/N] '; read -r a; case $a in y|Y|yes) ;; *) exit 1 ;; esac; fi
T=$(mktemp -d)
# the checksums that are there, with these replaced. A failed download must not lose the others'
if gh release view "v$V" -R "$REPO" --json assets -q '.assets[].name' | grep -qx SHA256SUMS.txt; then
    gh release download "v$V" -R "$REPO" -p SHA256SUMS.txt -O "$T/sums"
else : > "$T/sums"; fi
for z in "$@"; do
    n=$(basename "$z")
    awk -v n="$n" '$2 != n && $2 != "*" n' "$T/sums" > "$T/x"; mv "$T/x" "$T/sums"
    printf '%s  %s\n' "$( (sha256sum "$z" 2>/dev/null || shasum -a 256 "$z") | cut -d' ' -f1)" "$n" >> "$T/sums"
done
sort -k2 "$T/sums" > "$T/SHA256SUMS.txt"
gh release upload "v$V" -R "$REPO" --clobber "$@" "$T/SHA256SUMS.txt"
cat "$T/SHA256SUMS.txt"
