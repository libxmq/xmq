#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Test the normalization of the xmq command line with the command registry
# src/main/internal_library/xmqcommands.xmq: every case runs xmq --show-cli with the
# arguments and compares the printed plan (or the error message) and the exit
# code with the expected. The plan is the global options, the implicit parse,
# the commands with the long option names, and the implicit to-xmq and print.
# The Java command line (build/xmqj) must give the same, if it is built.
#
# Usage: tests/test_cli_plan.sh [XMQ_BINARY] [OUTPUT_DIR] [--print]
# With --print the results are printed instead of compared, useful when
# adding new cases.

. "$(dirname "$0")/common.sh"

PROG=${1:-./build/x86_64-pc-linux-gnu/release/xmq}
OUTPUT=${2:-build/x86_64-pc-linux-gnu/release/test_output/cli_plan}
PRINT=$3
XMQJ=${XMQJ:-build/xmqj}
if [ ! -x "$XMQJ" ]
then
    echo "Note: no build/xmqj, skipping the Java command line, run make xmqj."
    XMQJ=""
fi

mkdir -p "$OUTPUT"

passed=0
failed=0

# plan "expected output and rc" arg1 arg2 ...
plan()
{
    local exp="$1"
    shift
    selected "$*" || return 0
    local out=$("$PROG" --show-cli "$@" 2>&1; echo "rc=$?")
    if [ -n "$PRINT" ]
    then
        printf 'plan %q' "$out"
        if [ $# -gt 0 ]; then printf ' %q' "$@"; fi
        echo
        return
    fi
    local ok=true
    if [ "$out" != "$exp" ]
    then
        printERROR "xmq --show-cli $*"
        diff <(echo "$exp") <(echo "$out") | head -10
        ok=false
    fi
    if [ -n "$XMQJ" ]
    then
        local jout=$("$XMQJ" --show-cli "$@" 2>&1; echo "rc=$?")
        if [ "$jout" != "$exp" ]
        then
            printERROR "xmqj --show-cli $*"
            diff <(echo "$exp") <(echo "$jout") | head -10
            ok=false
        fi
    fi
    if $ok
    then
        passed=$((passed+1))
        printOK "cli plan: xmq --show-cli $*"
        count_test ok
    else
        failed=$((failed+1))
        count_test failed
    fi
}

source tests/cli_plan_cases.sh

if [ -n "$PRINT" ]; then exit 0; fi

if [ "$failed" = "0" ]
then
    echo "cli plan: $passed cases"
else
    echo "cli plan passed: $passed failed: $failed"
    exit 1
fi
