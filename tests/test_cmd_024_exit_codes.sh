#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# A transform that fails, with xsl:message(terminate=yes) or a dynamic error, prints its
# messages, no result, and gives the exit code 1; a transform that works gives 0. Run by
# both the C (make test) and the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_024

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_024_exit_codes.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT
# The checks run in the output directory, so that the messages have no directory.
case "$PROG" in /*) ;; */*) PROG="$PWD/$PROG" ;; esac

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
        printERROR "test cmd 024 exit codes $NAME (rc=$RC, expected $EXPECTED_RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

X='xmlns:xsl=http://www.w3.org/1999/XSL/Transform'
echo '<a/>' > $OUTPUT/in.xml
printf 'xsl:stylesheet(version=1.0 %s){xsl:template(match=/){ok}}' "$X" > $OUTPUT/ok.xslq
printf 'xsl:stylesheet(version=1.0 %s){xsl:template(match=/){xsl:message(terminate=yes)=stop}}' "$X" > $OUTPUT/terminate.xslq
printf 'xsl:stylesheet(version=1.0 %s){xsl:template(match=/){xsl:value-of(select="nosuch()")}}' "$X" > $OUTPUT/dynamic.xslq

cd $OUTPUT

check ok 0 '<ok/>' in.xml :transform ok.xslq :to-xml
check terminate 1 'stop' in.xml :transform terminate.xslq :to-xml
check dynamic 1 'XPath error : Unregistered function: nosuch
runtime error: file dynamic.xslq line 1 element value-of
XPath evaluation returned no result.' in.xml :transform dynamic.xslq :to-xml
# The commands after the failed transform are not run.
check "no later commands" 1 'stop' in.xml :transform terminate.xslq :transform ok.xslq :to-xml

if [ "$FAILED" = "1" ]; then exit 1; fi

printOK "$0"
