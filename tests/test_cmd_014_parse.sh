#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The command :parse: a leading :parse is the first parse (xmq :parse a.xml is xmq a.xml),
# a later :parse replaces the document and has its own parse options, --lines can only be
# given to the first parse, and a later :parse is parsed again for every line of the first.
# The normalization is tested by tests/test_cli_plan.sh. Run by both the C (make test) and
# the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_014

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_014_parse.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED_RC EXPECTED_OUTPUT ARGS...
check()
{
    NAME=$1
    EXPECTED_RC=$2
    EXPECTED=$3
    shift 3
    GOT=$($PROG "$@" 2>&1)
    RC=$?
    if [ "$RC" != "$EXPECTED_RC" ] || [ "$GOT" != "$EXPECTED" ]
    then
        printERROR "test cmd 014 parse $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

printf '<r> <a>1</a> </r>' > $OUTPUT/a.xml
printf 'b { c = 2 }\n' > $OUTPUT/b.xmq
printf 'x=1\ny=2\n' > $OUTPUT/lines.xmq

check "the first parse" 0 '<r><a>1</a></r>' :parse $OUTPUT/a.xml :to-xml -n

check "the options of a parse" 0 '<r> <a>1</a> </r>' :parse --trim=none $OUTPUT/a.xml :to-xml -n

check "content" 0 '{"_":"q","w":3}' :parse --content='q{w=3}' :to-json

check "a later parse replaces the document" 0 '{"_":"b","c":2}' $OUTPUT/a.xml :parse $OUTPUT/b.xmq :to-json

check "commands before and after a later parse" 0 '2' \
      $OUTPUT/a.xml :select //a :parse $OUTPUT/b.xmq :select //c :to-text

check "a later parse has its own options" 0 '<r> <a>1</a> </r>' \
      $OUTPUT/b.xmq :parse --trim=none $OUTPUT/a.xml :to-xml -n

check "a later parse for every line" 0 'b{c=2}
b{c=2}' --lines $OUTPUT/lines.xmq :parse $OUTPUT/b.xmq :to-xmq -c

check "a later parse of a missing file" 1 "xmq: $OUTPUT/nosuch.xml: No such file or directory" \
      $OUTPUT/a.xml :parse $OUTPUT/nosuch.xml

check "parse options before a leading parse" 1 'xmq: --trim=none must come after :parse' \
      --trim=none :parse $OUTPUT/a.xml

check "lines in a later parse" 1 'xmq: --lines can only be given to the first parse' \
      $OUTPUT/a.xml :parse --lines $OUTPUT/b.xmq

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 014 parse"
else
    exit 1
fi
