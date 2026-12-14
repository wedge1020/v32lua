#!/usr/bin/env bash
##
## run_tests.sh - automate unit test validation
##
## usage: run_tests.sh TEST.lua        (run from the test's directory)
##
## Compiles, assembles and packs the test, runs it on v32sim and compares the
## globals named number_*, string_*, boolean_* (or bool_*) and hex_* with the
## "=== EXPECTED OUTPUT ===" block of the test, by name. A test may instead (or
## also, placed before it) carry a "=== EXPECTED TRAP ===" block with a line
## "label: NAME[,NAME2]": the cart must reach one of those labels. A test with
## neither block only has to build and run without a CPU error.
##
## Header directives (comment lines of the test):
##   --@ frames: N        the cartridge needs N frames (default 30)
##   --@ stub-sounds: N   make every .vsnd the XML names: N samples of silence
##
## Environment: DEBUG=true (details), COMPILE, RUNEVAL (the v32sim to use),
## BOOTFRAMES (frames allowed for the BIOS start-up, default 600),
## OPT (an optimizer run on the assembly before it is assembled, as
## "OPT IN.asm -o OUT.asm": OPT="v32opt -L lua -O3" runs every test through
## v32opt; unset: none).
##
##############################################################################

##############################################################################
##
## Declare/define pass() function
##
function pass()
{
    [ "${DEBUG}" = "true" ] && echo "OK" || echo -n
}

##############################################################################
##
## Declare/define fail() function (a build step failed)
##
function fail()
{
    [ "${DEBUG}" = "true" ] && echo "FAIL"
    printf "evaluating: %30s (%s failed) ... FAIL\n" "${UNIT}" "${STEP}"
    if [ "${DEBUG}" = "true" ]; then
        echo "---------------------------------------------------------------"
        cat "${UNIT}.err"
    fi
    exit 0
}

##############################################################################
##
## le32(): write a number as 4 little-endian bytes
##
function le32()
{
    local shift
    for shift in 0 8 16 24; do
        printf "\\$(printf '%03o' $(( ($1 >> shift) & 255 )))"
    done
}

##############################################################################
##
## Declare variables
##
[ -z "${DEBUG}" ] && DEBUG="false" || DEBUG="true"
UNIT=$(echo "${1}" | cut -d'.' -f1)
# Prefer the compiler built in this tree, so the tests exercise the sources they
# sit next to rather than whatever "v32lua" an earlier install left on the PATH.
# Set COMPILE in the environment to force another one.
if [ -z "${COMPILE}" ]; then
    SELF_DIR=$(cd "$(dirname "$0")" && pwd)
    if [ -x "${SELF_DIR}/../bin/v32lua" ]; then
        COMPILE="${SELF_DIR}/../bin/v32lua"
    else
        COMPILE="v32lua"
    fi
fi
CFLAGS="-w -g --no-build-scripts${EXTRA_CFLAGS:+ ${EXTRA_CFLAGS}}"   # EXTRA_CFLAGS="--int": run a test in integer mode
ASSEMBLE="assemble"
AFLAGS="-g program"
PACKAGE="packrom"
PFLAGS=
RUNEVAL="${RUNEVAL:-v32sim}"

if [ ! -r "${UNIT}.lua" ]; then
    echo "ERROR: ${UNIT} not found/readable"
    exit 0
fi

# header directive "--@ NAME: NUMBER"
function directive()
{
    sed -n "s/^[[:space:]]*--@[[:space:]]*$1:[[:space:]]*\([0-9][0-9]*\).*/\1/p" "${UNIT}.lua" | head -1
}

HAS_OUTPUT="false"
HAS_TRAP="false"
LABELS=
grep -q '=== EXPECTED OUTPUT ===' "${UNIT}.lua" && HAS_OUTPUT="true"
if grep -q '=== EXPECTED TRAP ===' "${UNIT}.lua"; then
    HAS_TRAP="true"
    LABELS=$(sed -n '/=== EXPECTED TRAP ===/,$p' "${UNIT}.lua" |
             sed -n 's/^[[:space:]]*\(--@[[:space:]]*\)\{0,1\}label:[[:space:]]*//p' |
             head -1 | tr -d ' \r')
fi

# What this v32sim can do. --turbo: run as fast as the host allows (no 60 Hz
# pacing, spin loops skipped); an older v32sim gets --fast, or runs paced.
SIMHELP=$(${RUNEVAL} --help 2>&1 </dev/null)
SPEED=
case "${SIMHELP}" in
    *--turbo*) SPEED="--turbo" ;;
    *--fast*)  SPEED="--fast"  ;;
esac

# --max-frames: a cart that never halts (PICO-8 and TIC-80 programs idle forever)
# is stopped. The count is from power-on, so it includes the BIOS start-up.
FRAMES=$(directive frames)
FRAMES=$(( ${BOOTFRAMES:-600} + ${FRAMES:-30} ))
# -x: the exit status tells a CPU error (3) from a halt (0) or the frame limit (2)
RFLAGS="${SPEED} --max-frames=${FRAMES} -x -r -C ${UNIT}.cmd -L lua"

if [ "${DEBUG}" = "true" ]; then
    echo    "---------------------------------------------------------------"
    echo    "building ${UNIT}: "
    echo    "---------------------------------------------------------------"
fi

STEP="compile"
[ "${DEBUG}" = "true" ] && printf "compiling:  %30s (lua->asm)  ... " "${UNIT}"
${COMPILE}  ${CFLAGS} -o ${UNIT}.asm  ${UNIT}.lua >  ${UNIT}.err 2>&1 && pass || fail
if [ -n "${OPT}" ]; then
    STEP="optimize"
    [ "${DEBUG}" = "true" ] && printf "optimizing: %30s (asm->asm)  ... " "${UNIT}"
    ${OPT} ${UNIT}.asm -o ${UNIT}.opt.asm > ${UNIT}.err 2>&1 && mv -f ${UNIT}.opt.asm ${UNIT}.asm && pass || fail
fi
STEP="assemble"
[ "${DEBUG}" = "true" ] && printf "assembling: %30s (asm->vbin) ... " "${UNIT}"
${ASSEMBLE} ${AFLAGS} -o ${UNIT}.vbin ${UNIT}.asm >  ${UNIT}.err 2>&1 && pass || fail

STUB=$(directive stub-sounds)
if [ -n "${STUB}" ]; then
    for snd in $(sed -n 's/.*<sound path="\([^"]*\.vsnd\)".*/\1/p' ${UNIT}.xml); do
        { printf 'V32-VSND'; le32 "${STUB}"; head -c $(( STUB * 4 )) /dev/zero; } > "${snd}"
    done
fi

STEP="packrom"
[ "${DEBUG}" = "true" ] && printf "packaging:  %30s (vbin->v32) ... " "${UNIT}"
${PACKAGE}  ${PFLAGS} -o ${UNIT}.v32  ${UNIT}.xml >  ${UNIT}.err 2>&1 && pass || fail

# Integer mode (--#int in the source, or --int in CFLAGS): numbers are 32-bit
# integers, read as signed decimal, and booleans are read raw (v32sim decodes
# the float-mode tags only) and named below. string_* globals can't be read
# back in integer mode: test strings through numbers there.
NUMFMT="f"
BOOLFMT="B"
if grep -q '^[[:space:]]*--#int\b' "${UNIT}.lua" || [[ " ${CFLAGS} " == *" --int "* ]]; then
    NUMFMT="d"
    BOOLFMT="x"
fi

# the commands that read the globals back
: > ${UNIT}.cmd
for entry in $(sed -n 's/^%define  var_\([^ ][^ ]*\)  *\(0x[0-9A-F][0-9A-F]*\)$/\1:\2/p' ${UNIT}.asm); do
    name="${entry%%:*}"
    value="${entry##*:}"
    case "${name}" in
        number_*)          echo "d/${NUMFMT} ${value} ${name}" >> ${UNIT}.cmd ;;
        string_*)          echo "d/s ${value} ${name}" >> ${UNIT}.cmd ;;
        boolean_*|bool_*)  echo "d/${BOOLFMT} ${value} ${name}" >> ${UNIT}.cmd ;;
        hex_*)             echo "d ${value} ${name}"   >> ${UNIT}.cmd ;;
    esac
done

# the expected values: "name: value" lines after the marker
if [ "${HAS_OUTPUT}" = "true" ]; then
    sed -n '/=== EXPECTED OUTPUT ===/,$p' ${UNIT}.lua | tr -d '\r' |
        sed -n 's/^[[:space:]]*\(\(number\|string\|boolean\|bool\|hex\)_[A-Za-z0-9_]*:.*[^[:space:]]\)[[:space:]]*$/\1/p' > ${UNIT}.want
else
    : > ${UNIT}.want
fi

# a float-mode test run in integer mode (EXTRA_CFLAGS="--int"): a number is
# expected as its integer (truncated, as integer mode stores a float), and the
# string_* values are not checked (they can't be read back)
if [[ " ${EXTRA_CFLAGS} " == *" --int "* ]] && ! grep -q '^[[:space:]]*--#int\b' "${UNIT}.lua"; then
    awk '
        /^string_/ { next }
        /^number_/ {
            v = substr($0, index($0, ":") + 1); sub(/^[ \t]+/, "", v)
            if (v ~ /^-?[0-9]+(\.[0-9]+)?$/) { printf "%s: %d\n", substr($0, 1, index($0, ":") - 1), int(v + 0); next }
        }
        { print }
    ' ${UNIT}.want > ${UNIT}.want.int && mv ${UNIT}.want.int ${UNIT}.want
fi

if [ "${DEBUG}" = "true" ]; then
    echo "---------------------------------------------------------------"
fi
printf "evaluating: %30s " "${UNIT}"

if [ "${HAS_TRAP}" = "true" ]; then
    case "${SIMHELP}" in
        *--expect-reach*) ;;
        *)  echo "(trap test: skipped, this v32sim has no --expect-reach)"
            exit 0 ;;
    esac
    if [ -z "${LABELS}" ]; then
        echo "(EXPECTED TRAP block without a 'label:' line) ... FAIL"
        exit 0
    fi
    RFLAGS="${RFLAGS} --expect-reach=${LABELS}"
fi

# a fresh, blank memory card for every run (the tests start from an empty card)
{ printf 'V32-MEMC'; head -c 1048576 /dev/zero; } > ${UNIT}.memc

# stdin from /dev/null: the simulator must never sit waiting at a prompt
${RUNEVAL} ${RFLAGS} -M ${UNIT}.memc ${UNIT}.v32 > ${UNIT}.out 2> ${UNIT}.err < /dev/null
status=$?
rm -f ${UNIT}.memc

# "[ 0] 0x00000087/f:5.0000:number_x"  ->  "number_x: 5.0000"
sed -n 's/^\[ *[0-9]*\] 0x[0-9A-F]*\(\/.\)\{0,1\}:\(.*\):\([A-Za-z_][A-Za-z0-9_]*\)$/\3: \2/p' ${UNIT}.out > ${UNIT}.have

# compare by name, so the order of the globals does not matter and one missing
# value does not make the following ones fail. nil read as a number is a NaN
# with the sign bit set, which printf may show as "-nan".
awk -v have="${UNIT}.have" '
    function name(l)  { return substr(l, 1, index(l, ":") - 1) }
    function value(l, v) {
        v = substr(l, index(l, ":") + 1)
        sub(/^[ \t]+/, "", v); sub(/[ \t]+$/, "", v)
        return v
    }
    BEGIN {
        while ((getline l < have) > 0) {
            v = value(l)
            if (name(l) ~ /^number_/ && v == "-nan") v = "nan"
            if (name(l) ~ /^bool(ean)?_/) {          # integer mode: raw tags
                if (tolower(v) == "0x7fc00002") v = "true"
                else if (tolower(v) == "0x7fc00001") v = "false"
                else if (tolower(v) == "0x7fc00000") v = "nil"
            }
            got[name(l)] = v
        }
    }
    {
        n = name($0); e = value($0)
        g = (n in got) ? got[n] : "<missing>"
        if (e != g) printf "%-24s expected %-24s received %s\n", n, e, g
    }
' ${UNIT}.want > ${UNIT}.diff

total=$(wc -l < ${UNIT}.want | tr -d ' ')
missed=$(wc -l < ${UNIT}.diff | tr -d ' ')
note=

if [ "${HAS_TRAP}" = "true" ]; then
    total=$(( total + 1 ))
    if ! grep -q '^EXPECT REACHED' ${UNIT}.out; then
        missed=$(( missed + 1 ))
        echo "trap                     expected ${LABELS}: not reached" >> ${UNIT}.diff
    fi
elif [ "${status}" -eq 3 ]; then
    note="  (CPU error)"
elif [ "${status}" -ne 0 ] && [ "${status}" -ne 2 ]; then
    note="  (v32sim exit status ${status})"
fi

passed=$(( total - missed ))
qual="PASS"
[ "${missed}" -ne 0 ] && qual="FAIL"
[ -n "${note}" ] && qual="FAIL"

printf "(%2s/%2s)     ... %4s%s\n" "${passed}" "${total}" "${qual}" "${note}"

if [ "${qual}" = "FAIL" ] && [ "${DEBUG}" = "true" ]; then
    echo "---------------------------------------------------------------"
    cat ${UNIT}.diff
    cat ${UNIT}.err
fi

if [ "${DEBUG}" = "true" ]; then
    echo "---------------------------------------------------------------"
fi

exit 0
