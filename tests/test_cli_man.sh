#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Check that the man page doc/xmq.1 documents every command and option of the command
# registry library/xmq-utils/xmqcommands.xmq (D101): every command has a heading
# .BR ":name", every option (global, parse and of the commands) is written \-\-name
# somewhere, and every command heading of the man page is a command of the registry.
# The registry is read with xmq :commands.
#
# Usage: tests/test_cli_man.sh [XMQ_BINARY]

PROG=${1:-./build/x86_64-pc-linux-gnu/release/xmq}
MAN=doc/xmq.1

FAILED=0
COMMANDS=$("$PROG" :commands :select3 'string-join(//command/@name, " ")' :to-text)
OPTIONS=$("$PROG" :commands :select3 'string-join(distinct-values(//option/@name), " ")' :to-text)
if [ -z "$COMMANDS" ] || [ -z "$OPTIONS" ]
then
    echo "ERROR: test cli man, could not read the registry with $PROG :commands"
    exit 1
fi

count=0
for c in $COMMANDS
do
    count=$((count+1))
    if ! grep -qE "^\.BR \":$c[\": ]" $MAN
    then
        echo "ERROR: test cli man, the command :$c has no heading .BR \":$c\" in $MAN"
        FAILED=1
    fi
done
for o in $OPTIONS
do
    count=$((count+1))
    if ! grep -qE -- "\\\\-\\\\-$o([^a-z0-9-]|$)" $MAN
    then
        echo "ERROR: test cli man, the option --$o is not in $MAN"
        FAILED=1
    fi
done
for c in $(grep -oE '^\.BR ":[a-z0-9-]+' $MAN | sed 's/.*://')
do
    if ! [[ " $COMMANDS " == *" $c "* ]]
    then
        echo "ERROR: test cli man, $MAN has the heading :$c that is not a command of the registry"
        FAILED=1
    fi
done
# A command is written with its colon, also in a heading, and has one heading, except
# :parse that has one for a file and one for --select.
for c in $(grep -oE '^\.BR "?[a-z][a-z0-9-]*' $MAN | sed -E 's/^\.BR "?//')
do
    if [[ " $COMMANDS " == *" $c "* ]]
    then
        echo "ERROR: test cli man, $MAN has the heading $c without the colon, write .BR \":$c\""
        FAILED=1
    fi
done
for c in $(grep -oE '^\.BR ":[a-z0-9-]+' $MAN | sed 's/.*://' | sort | uniq -d)
do
    if [ "$c" != "parse" ]
    then
        echo "ERROR: test cli man, $MAN has more than one heading for :$c"
        FAILED=1
    fi
done

if [ "$FAILED" = "0" ]
then
    echo "OK: test cli man ($count commands and options)"
else
    exit 1
fi
