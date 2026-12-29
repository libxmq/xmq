#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the ixml engine of xmqj with that of xmq, on every grammar and input of:
#   tests/ixml/correct/*            the ixml community group examples
#   tests/ixml_{parse,not,cost,leftrec}_*.test
#   library/*/test-*/*.inp          the library grammars
#
# Each case is run as: xmq --ixml=GRAMMAR ARGS INPUT :to-xml, and the same with xmqj. The
# classes, and what is needed for them, are described in tests/compare_ixml_glr.py.
# The script fails on DIFF, REJECT, REFUSED and TIMEOUT.
#
# Not run: the tests with --ixml-recover, since xmqj will not recover with %error, and
# tests/ixml_grammar_*.test and a few grammars in tests/ixml/correct, which have no input.
#
# Usage: tests/test_ixml_glr.sh XMQ_BINARY XMQJ_BINARY OUTPUT_DIR
#   ENGINE=glr      the engine of xmqj (XMQJ_IXML): glr (default), or old for the one it replaces.
#   FILTER=regexp   only the cases with a matching name.
#   JOBS=n          the number of parallel jobs, default all cores.
#   TIMEOUT=n       seconds for one command, default 60.
# The result of every case is in OUTPUT_DIR/results.txt, its outputs in OUTPUT_DIR/NAME.*

. "$(dirname "$0")/common.sh"

X=$1
J=$2
OUT=$3
if [ ! -x "$X" ] || [ ! -x "$J" ] || [ -z "$OUT" ]
then
    echo "Usage: tests/test_ixml_glr.sh XMQ_BINARY XMQJ_BINARY OUTPUT_DIR"
    exit 1
fi

rm -rf "$OUT"
mkdir -p "$OUT"
CASES="$OUT/cases.txt"

# add_case NAME GRAMMAR INPUT [ARGS]
add_case()
{
    if [ -n "$FILTER" ] && ! matches "$1" "$FILTER"; then return; fi
    printf '%s\t%s\t%s\t%s\n' "$1" "$2" "$3" "$4" >> "$CASES"
}

touch "$CASES"
for g in tests/ixml/correct/*.ixml
do
    if [ -f "${g%.ixml}.inp" ]; then add_case "correct_$(basename "$g" .ixml)" "$g" "${g%.ixml}.inp"; fi
done

for t in tests/ixml_parse_*.test tests/ixml_not_*.test tests/ixml_cost_*.test tests/ixml_leftrec_*.test
do
    n=$(basename "$t" .test)
    args=$(sed -n 's/^ARGS=//p' "$t" | tr -d '\n')
    case "$args" in *--ixml-recover*) continue ;; esac
    sed -n '/^START$/,/^INPUT$/p' "$t" | tail -n +2 | sed '$d' > "$OUT/$n.ixml"
    sed -n '/^INPUT$/,/^OUTPUT$/p' "$t" | tail -n +2 | sed '$d' > "$OUT/$n.inp"
    # As in test_ixml_parse.sh and test_ixml_not.sh: the first drops all newlines of the input,
    # the second the one of a single line.
    lines=$(( $(wc -l < "$OUT/$n.inp") ))
    case "$n" in
        ixml_parse_*) lines=1 ;;
    esac
    if [ "$lines" = 1 ]
    then
        tr -d '\n' < "$OUT/$n.inp" > "$OUT/$n.tmp"
        mv "$OUT/$n.tmp" "$OUT/$n.inp"
    fi
    add_case "$n" "$OUT/$n.ixml" "$OUT/$n.inp" "$args"
done

for d in library/*/test-*
do
    kind=$(basename "$d")
    kind=${kind#test-}
    g=$(dirname "$d")/$kind.ixml
    [ -f "$g" ] || continue
    for i in "$d"/*.inp
    do
        if [ -f "$i" ]; then add_case "library_${kind}_$(basename "$i" .inp)" "$g" "$i"; fi
    done
done

# A java daemon would run the commands with its own environment.
unset XMQ_JAVA_DAEMON
unset XMQ_IXML_ENGINE
export XMQJ_IXML=${ENGINE:-glr}
if [ "$XMQJ_IXML" = "old" ]; then unset XMQJ_IXML; fi
exec python3 "$(dirname "$0")/compare_ixml_glr.py" "$X" "$J" "$OUT" "${JOBS:-0}" "${TIMEOUT:-60}"
