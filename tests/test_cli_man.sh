#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Check that the man page doc/xmq.1 is up to date with the command registry
# src/main/internal_library/xmqcommands.xmq: its generated part, made by
# src/main/internal_library/commands-to-man.xslq, must be what scripts/generate_man.sh
# makes again (run make man after changing the registry). Then check that it documents
# every command and option of the registry (D101): every command has a heading
# \fB:name\fR and every option (global, parse and of the commands) is written \-\-name.
# The registry is read with xmq :commands.
#
# Usage: tests/test_cli_man.sh [XMQ_BINARY]

. "$(dirname "$0")/common.sh"

PROG=${1:-./build/x86_64-pc-linux-gnu/release/xmq}
MAN=doc/xmq.1

FAILED=0
if ! scripts/generate_man.sh "$PROG" "$MAN" | cmp -s - "$MAN"
then
    printERROR "test cli man, $MAN is not up to date with src/main/internal_library/xmqcommands.xmq, run make man"
    scripts/generate_man.sh "$PROG" "$MAN" | diff "$MAN" - | head -20
    FAILED=1
fi

COMMANDS=$("$PROG" :commands :select3 'string-join(//command/@name, " ")' :to-text)
OPTIONS=$("$PROG" :commands :select3 'string-join(distinct-values(//option/@name), " ")' :to-text)
if [ -z "$COMMANDS" ] || [ -z "$OPTIONS" ]
then
    printERROR "test cli man, could not read the registry with $PROG :commands"
    exit 1
fi

count=0
for c in $COMMANDS
do
    count=$((count+1))
    if ! grep -qF "\\fB:$c\\fR" $MAN && ! grep -qF "\\fB:$c:" $MAN
    then
        printERROR "test cli man, the command :$c has no heading \\fB:$c\\fR in $MAN"
        FAILED=1
    fi
done
for o in $OPTIONS
do
    count=$((count+1))
    if ! grep -qE -- "\\\\-\\\\-$o([^a-z0-9-]|$)" $MAN
    then
        printERROR "test cli man, the option --$o is not in $MAN"
        FAILED=1
    fi
done

if [ "$FAILED" = "0" ]
then
    printOK "test cli man ($count commands and options)"
else
    exit 1
fi
