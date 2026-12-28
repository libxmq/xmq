#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# :quote-c, :unquote-c, :quote-json and :unquote-json, and the strings of the clines, json and
# yaml printers. Run by both the C (make test) and the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_026

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_026_quote.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0
F=$OUTPUT/in.txt

# check INPUT COMMAND EXPECTED, the input is the format of printf.
check()
{
    printf "$1" > $F
    GOT=$($PROG --text $F $2 :to-text 2>&1)
    if [ "$GOT" != "$3" ]
    then
        printERROR "test cmd 026 quote $2 of $1"
        diff <(echo "$3") <(echo "$GOT")
        FAILED=1
    fi
}

BADC='[Not a valid C escaped string]'
BADJ='[Not a valid json string]'

TEXT='say "hi" \\n å 😀\n\tend\\'
check "$TEXT" :quote-c '"say \"hi\" \\n å 😀\n\tend\\"'
check "$TEXT" :quote-json '"say \"hi\" \\n å 😀\n\tend\\"'
check 'a\177\302\205\342\200\250b' :quote-c "$(printf '"a\\177\302\205\342\200\250b"')"
check 'a\177\302\205\342\200\250b' :quote-json '"a\u007f\u0085\u2028b"'
check '' :quote-json '""'

check '"\\303\\245\\101b\\x41\\?\\"\\\\" rest' :unquote-c 'åAbA?"\'
check '"a\\q"' :unquote-c "$BADC"
check '"\\u0041"' :unquote-c "$BADC"
check '"\\377"' :unquote-c "$BADC"
check '"a' :unquote-c "$BADC"

check ' "\\u00e5\\ud83d\\ude00\\/\\"\\\\\\u0041"' :unquote-json 'å😀/"\A'
check '"\\ud83d"' :unquote-json "$BADJ"
check '"\\ude00\\ud83d"' :unquote-json "$BADJ"
check '"\\u0000"' :unquote-json "$BADJ"
check '"\\a"' :unquote-json "$BADJ"
check '"\\101"' :unquote-json "$BADJ"
check '"a\nb"' :unquote-json "$BADJ"
check '"a\\"' :unquote-json "$BADJ"

# Control characters in the printers, only json and yaml can hold them.
printf '{"a":"x\\u0007\\u000b\\u001bcd"}' > $OUTPUT/control.json
printers()
{
    GOT=$($PROG $OUTPUT/control.json $1 | tail -1)
    if [ "$GOT" != "$2" ]
    then
        printERROR "test cmd 026 quote $1: $GOT"
        FAILED=1
    fi
}
printers :to-json '{"a":"x\u0007\u000b\u001bcd"}'
printers :to-yaml 'a: "x\u0007\u000b\u001bcd"'
printers :to-clines '/_/a="x\a\v\033cd"'

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 026 quote"
else
    exit 1
fi
