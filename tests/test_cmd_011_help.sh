#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# xmq :help <command> prints the help of the command and exits with 0, an unknown command
# exits with 1. Run by both the C (make test) and the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_011

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_011_help.sh [XMQ_BINARY] [OUTPUT_DIR]"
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
        printERROR "test cmd 011 help $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

check "delete" 0 'Usage: xmq <input> :delete <xpath>
Delete all nodes matching the XPath 1.0 expression. An expression that matches nothing
leaves the document unchanged.
Examples:
  Delete the junit dependency.
    xmq pom.xml :delete '\''//dependency[artifactId="junit"]'\'' :to-xml' :help delete

check "a short command" 0 'Usage: xmq <input> :br
Render the document as html and open it in the default web browser.
Examples:
  Show the pom in the browser.
    xmq pom.xml :br' :help br

check "a dropped command" 1 'xmq: Unknown command browse' :help browse

check "unknown command" 1 'xmq: Unknown command bogus' :help bogus

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 011 help"
else
    exit 1
fi
