#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Parse every TypeScript file of xmq itself (the .ts, .mts and .cts files tracked by
# git: libxmq for javascript, its type tests and the TypeScript examples) using the
# TypeScript grammar library/lang/typescript.ixml, then clean every tree with
# library/lang/typescript.xslq.
#
# Every file must parse completely, the parse must not be ambiguous, and the cleanup
# must work and leave none of the elements of the raw tree.
#
# The grammar is written for the ixml engine. It is not LL(*) (relational has indirect
# left recursion, see the grammar), so there is no fast variant with a generated parser
# like test_java_parse_myself_fast.
#
# Usage: tests/test_typescript_parse_myself.sh [XMQ_BINARY] [OUTPUT_DIR]
#
# Set FILTER to a regex matched against the path to only parse some files, e.g.
# FILTER=printer.ts. Set JOBS to limit the number of parallel parses.

# Use . as decimal separator when printing the parse times.
export LC_ALL=C

PROG=${1:-./build/x86_64-pc-linux-gnu/release/xmq}
OUTPUT=${2:-build/x86_64-pc-linux-gnu/release/test_output/typescript_parse_myself}
SOURCES=.
GRAMMAR=library/lang/typescript.ixml
CLEANUP=library/lang/typescript.xslq
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 4)}

if [ ! -x "$PROG" ] || [ ! -f "$GRAMMAR" ]
then
    echo "Usage: tests/test_typescript_parse_myself.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p "$OUTPUT"
rm -f "$OUTPUT"/*.xml "$OUTPUT"/*.xmq "$OUTPUT"/*.stderr "$OUTPUT"/*.done "$OUTPUT"/*.err

FILES=$(git ls-files '*.ts' '*.mts' '*.cts' | sort)
if [ -n "$FILTER" ]
then
    FILES=$(echo "$FILES" | grep -E "$FILTER")
fi
if [ -z "$FILES" ]
then
    echo "No TypeScript files found."
    exit 1
fi

# The ixml engine only, not a generated parser.
unset XMQJ
WHAT="TypeScript files"
. tests/parse_myself_common.sh
[ "$FAILED" = "0" ] || exit 1

# Clean every file with typescript.xslq, parsing and transforming in one command (the
# printed xml tree is not read back). The result must have none of the raw elements.
RAW='^ *(left_hand_side|property_select|optional_select|type_call|member_chain|lt_free|conditional_expression|leading_comment|rbrace)( |$|\()'
clean_one()
{
    local src=$1
    local out=$OUTPUT/$(echo "$src" | tr '/' '_').clean
    if ! "$PROG" "$GRAMMAR" "$src" transform "$CLEANUP" > "$out" 2> "$out.err"
    then
        echo "FAIL cleanup $src: $(head -1 "$out.err")"
    elif grep -qE "$RAW" "$out"
    then
        echo "FAIL cleanup $src left a raw element: $(grep -m 1 -E "$RAW" "$out" | sed 's/^ *//')"
    fi
}
export -f clean_one
export PROG GRAMMAR CLEANUP OUTPUT RAW
CLEAN_FAILED=$(echo "$FILES" | xargs -P "$JOBS" -I{} bash -c 'clean_one "$@"' _ {})
if [ -n "$CLEAN_FAILED" ]
then
    echo "$CLEAN_FAILED"
    echo "Cleanup failed: $(( $(echo "$CLEAN_FAILED" | wc -l) ))"
    exit 1
fi
echo "Cleanup with $CLEANUP passed: $TOTAL"
