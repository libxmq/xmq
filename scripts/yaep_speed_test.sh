#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Measure the speed of the ixml engine (yaep). Use it before and after a
# change to yaep to see what the change costs or gains. Two cases are run:
#
# c     tests/grammars/c_costs.ixml, a grammar with not operators and costs, parses
#       a medium sized preprocessed C file, by default parts/always.o.source
#       next to the binary: always.c after gcc -E (about 82 KB, 3000 lines,
#       a few seconds). The build writes a .o.source for every C file, eg
#       parts/stack.o.source (smaller) or parts/membuffer.o.source (larger).
#
# plain library/core/ixml.ixml, the grammar of the ixml specification, which
#       has no not operators and no costs, parses COPIES (default 350) copies
#       of itself (about 800 KB). In such a grammar a state set core depends
#       only on its started dotted rules, so the cores must be reused: the
#       case fails if the number of cores is not below 1% of the number of
#       sets (today 367 cores for 154884 sets).
#
# Usage: scripts/yaep_speed_test.sh [XMQ_BINARY] [C_INPUT]
#
# XMQ_BINARY defaults to build/x86_64-pc-linux-gnu/release/xmq.
# Set CASES to run only some cases, eg CASES=plain (default "c plain").
# Set RUNS to the number of parses per case (default 3); the fastest and the
# median wall clock times are reported. Set XMQ_EARLEY_SETTINGS to compare the
# optimizations of the engine, eg XMQ_EARLEY_SETTINGS=-cores (see man xmq).
#
# Every parse must succeed and must not be ambiguous. The output of the last
# parse of each case is kept in OUTPUT_DIR (default test_output/yaep_speed_test
# next to the binary) and its sha256 is printed: a change that should only
# affect the speed must leave it unchanged. Each case also prints the final
# engine statistics from xmq --verbose (sets, cores, dotted rules, memory).

# Use . as decimal separator in the times.
export LC_ALL=C

PROG=${1:-build/x86_64-pc-linux-gnu/release/xmq}
C_INPUT=${2:-$(dirname "$PROG")/parts/always.o.source}
CASES=${CASES:-c plain}
RUNS=${RUNS:-3}
COPIES=${COPIES:-350}
OUTPUT=${OUTPUT_DIR:-$(dirname "$PROG")/test_output/yaep_speed_test}

if [ ! -x "$PROG" ]
then
    echo "No xmq binary $PROG, run make first."
    echo "Usage: scripts/yaep_speed_test.sh [XMQ_BINARY] [C_INPUT]"
    exit 1
fi
if ! [[ "$RUNS" =~ ^[1-9][0-9]*$ ]] || ! [[ "$COPIES" =~ ^[1-9][0-9]*$ ]]
then
    echo "RUNS and COPIES must be positive numbers."
    exit 1
fi
if [ ! -x /usr/bin/time ]
then
    echo "This script needs /usr/bin/time (apt install time)."
    exit 1
fi

mkdir -p "$OUTPUT"
echo "Binary:  $PROG"

# Get a number from the engine statistics, eg stat cores "#sets=1 #cores=2" prints 2.
stat()
{
    echo "$2" | grep -o "#$1=[0-9]*" | cut -d '=' -f 2
}

# Parse INPUT with GRAMMAR RUNS times and report the times.
# Usage: run_case NAME GRAMMAR INPUT CHECK_REUSE
run_case()
{
    local name=$1 grammar=$2 input=$3 check_reuse=$4
    local out=$OUTPUT/$name.xml err=$OUTPUT/$name.stderr times=$OUTPUT/$name.times
    rm -f "$out" "$err" "$times"

    echo "====================================="
    echo "Case $name: $grammar"
    echo "Input:   $input ($(wc -c < "$input") bytes, $(wc -l < "$input") lines, sha256 $(sha256sum "$input" | cut -c 1-16))"

    local i rc secs kib where
    for ((i = 1; i <= RUNS; i++))
    do
        # The last line of stderr is written by /usr/bin/time: seconds and max rss in KiB.
        /usr/bin/time -f "TIME %e %M" "$PROG" --verbose "$grammar" "$input" :to-xml > "$out" 2> "$err"
        rc=$?
        if grep -q 'ixml:state="failed"' "$out"
        then
            where=$(grep -o '<line>[0-9]*</line><column>[0-9]*</column>' "$out" | sed 's|<line>\([0-9]*\)</line><column>\([0-9]*\)</column>|line \1 column \2|')
            echo "ERROR: case $name, syntax error at $where"
            return 1
        fi
        if [ $rc != 0 ]
        then
            echo "ERROR: case $name, xmq exited with $rc"
            grep -v '^(xmq)\|^(ixml)\|^TIME\|^Command exited' "$err" | head -5
            return 1
        fi
        if head -c 1000 "$out" | grep -q 'state="ambiguous"'
        then
            echo "ERROR: case $name, the parse is ambiguous"
            return 1
        fi
        read -r secs kib < <(grep '^TIME ' "$err" | tail -n 1 | cut -d ' ' -f 2-)
        echo "$secs $kib" >> "$times"
        printf "Run %d:   %6.2fs %7.1f MiB\n" "$i" "$secs" "$(echo "$kib / 1024" | bc -l)"
    done

    # The final statistics line of the engine, eg
    # (ixml) @82206/82206 #sets=45076 #cores=44347 #dotted_rules=376782 #matched_lengths=9363 mem=371.52 MiB
    local stats=$(grep '^(ixml) @' "$err" | tail -n 1 | sed 's/^(ixml) @[0-9]*\/[0-9]* //')
    local min=$(cut -d ' ' -f 1 "$times" | sort -g | head -n 1)
    local median=$(cut -d ' ' -f 1 "$times" | sort -g | sed -n "$(( (RUNS + 1) / 2 ))p")
    local maxrss=$(cut -d ' ' -f 2 "$times" | sort -g | tail -n 1)
    local costs=no
    grep -q 'costs are used' "$err" && costs=yes

    printf "Fastest: %.2fs  median: %.2fs  max rss: %.1f MiB  (%d runs)\n" "$min" "$median" "$(echo "$maxrss / 1024" | bc -l)" "$RUNS"
    echo "Engine:  $stats  costs=$costs"
    echo "Output:  $out (sha256 $(sha256sum "$out" | cut -c 1-16))"

    if [ "$check_reuse" = yes ]
    then
        local sets=$(stat sets "$stats") cores=$(stat cores "$stats")
        if [ -z "$sets" ] || [ -z "$cores" ]
        then
            echo "ERROR: case $name, no engine statistics in $err"
            return 1
        fi
        if [ "$costs" = yes ]
        then
            echo "ERROR: case $name, the grammar $grammar uses costs"
            return 1
        fi
        if [ $(( cores * 100 )) -ge "$sets" ]
        then
            echo "ERROR: case $name, the cores are not reused: $cores cores for $sets sets"
            return 1
        fi
        echo "Reuse:   OK, $cores cores for $sets sets"
    fi
    return 0
}

FAILED=0
for c in $CASES
do
    case $c in
        c)
            if [ ! -f "$C_INPUT" ]
            then
                echo "No input file $C_INPUT, run make first (it writes the .o.source files)."
                exit 1
            fi
            run_case c tests/grammars/c_costs.ixml "$C_INPUT" no || FAILED=1
            ;;
        plain)
            PLAIN_INPUT=$OUTPUT/plain_input.ixml
            rm -f "$PLAIN_INPUT"
            for ((i = 0; i < COPIES; i++))
            do
                cat library/core/ixml.ixml
            done > "$PLAIN_INPUT"
            run_case plain library/core/ixml.ixml "$PLAIN_INPUT" yes || FAILED=1
            ;;
        *)
            echo "Unknown case \"$c\", the cases are: c plain"
            exit 1
            ;;
    esac
done

exit $FAILED
