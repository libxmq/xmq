#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the select3 (XPath 3.1) cases of tests/select3_*.test. A test file starts with the
# input document between INPUT and END, then the cases, each an expression on one line
# followed by the expected result on the next line, starting with "=> ":
#
#   INPUT
#   <r><a>1</a></r>
#   END
#   //a
#   => a=1
#   $x
#   => ERROR XPath error : XPST0008 the variable $x is not declared
#
# The result is xmq file :select3 -- EXPR :to-xmq --compact (one line). An expected result that
# starts with ERROR is the message on stderr, and xmq must exit with 1. Empty lines and
# lines starting with # between the cases are skipped. The implicit timezone is UTC (TZ).
# Also run with xmqj (make testj).
#
# Usage: tests/test_select3.sh XMQ_BINARY OUTPUT_DIR TEST_FILE

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_select3
TEST_FILE=$3

if [ -z "$TEST_FILE" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_select3.sh XMQ_BINARY OUTPUT_DIR TEST_FILE"
    exit 1
fi

export TZ=UTC
mkdir -p "$OUTPUT"
NAME=$(basename "$TEST_FILE" .test)
INPUT="$OUTPUT/$NAME.xml"
sed -n '/^INPUT$/,/^END$/p' "$TEST_FILE" | tail -n +2 | sed '$d' > "$INPUT"

FAILED=0
COUNT=0
EXPR=""
while IFS= read -r line
do
    if [ -z "$EXPR" ]
    then
        if [ -z "$line" ] || [[ "$line" == \#* ]]; then continue; fi
        EXPR="$line"
        continue
    fi
    EXPECTED="${line#=>}"
    EXPECTED="${EXPECTED# }"
    COUNT=$((COUNT+1))
    if [[ "$EXPECTED" == ERROR* ]]
    then
        GOT=$("$PROG" --permit-reading-files=. --permit-env-var=TZ,XMQ_SELECT3_NO_SUCH_VARIABLE "$INPUT" :select3 -- "$EXPR" :to-xmq --compact 2>&1 >/dev/null)
        RC=$?
        GOT="ERROR $GOT"
        WANT_RC=1
    else
        GOT=$("$PROG" --permit-reading-files=. --permit-env-var=TZ,XMQ_SELECT3_NO_SUCH_VARIABLE "$INPUT" :select3 -- "$EXPR" :to-xmq --compact 2>&1)
        RC=$?
        WANT_RC=0
    fi
    if [ "$RC" != "$WANT_RC" ] || [ "$GOT" != "$EXPECTED" ]
    then
        printERROR "$NAME: $EXPR (rc=$RC)"
        echo "  expected: $EXPECTED"
        echo "  got:      $GOT"
        FAILED=1
    fi
    EXPR=""
done < <(sed -n '/^END$/,$p' "$TEST_FILE" | tail -n +2)

if [ "$FAILED" = "0" ]
then
    printOK "$NAME ($COUNT cases)"
else
    exit 1
fi
