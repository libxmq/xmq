#!/bin/sh
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
# Error messages for command lines that the joiner, the grammar xmqcli.ixml or the
# command registry xmqcommands.xmq rejects.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2

if [ -z "$OUTPUT" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_....sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

check()
{
    expected="$1"
    shift
    got=$($PROG "$@" 2>&1)
    rc=$?
    if [ "$rc" = "0" ] || [ "$got" != "$expected" ]
    then
        printERROR "test cmd 005 bad command line: xmq $*"
        echo "rc=$rc"
        echo "Expected:"; echo "$expected"
        echo "Got:"; echo "$got"
        exit 1
    fi
}

check "xmq: bad command line, bad command :1x, a command is :name or :name:resource, write -- before a value that starts with a colon
Try 'xmq --help' for more information" pom.xml :1x

check "xmq: bad command line, -- must be followed by an argument
Try 'xmq --help' for more information" pom.xml :select --

check "xmq: unknown command :selekt" pom.xml :selekt //x

check "xmq: :select needs the argument xpath" pom.xml :select

check "xmq: too many input files: //x, a command starts with a colon, eg :select" pom.xml select //x

check "xmq: unknown option -x for :select" pom.xml :select -x //a

check "xmq: unknown option --add-nl for :unquote-c" pom.xml :unquote-c --add-nl

check "xmq: unknown option --bogus" --bogus pom.xml

check "xmq: --trim=none must come before the first command" pom.xml :to-xml --trim=none

check "xmq: Unknown command bogus" :help bogus

printOK "test cmd 005 bad command line"
