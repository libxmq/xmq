#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The commands that come from the command registry xmqcommands.xmq (D101): :complete
# (bash completion, see scripts/autocompletion_for_xmq.sh), :commands (the registry as a
# document) and :help COMMAND (the usage made from the arguments, the text and the
# options of the registry). Run by both the C (make test) and the Java (make testj) test
# suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_015

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_015_complete.sh [XMQ_BINARY] [OUTPUT_DIR]"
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
        printERROR "test cmd 015 complete $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

check "a command" 0 ':to-xmq
:to-xml' :complete --line='xmq a.xml :to-x'

check "a short command" 0 ':br' :complete --line='xmq a.xml :b'

check "a command with a resource" 0 ':xsl:' :complete --line='xmq a.xml :xs'

check "the options of the command" 0 '-p' :complete --line='xmq a.xml :to-json -p' --point=21

check "the options of the command, long" 0 '--pretty' :complete --line='xmq a.xml :to-json --p'

check "the options of :parse" 0 '--trim=
--traceixml=' :complete --line='xmq a.xml :parse --tr'

check "global and parse options" 0 '--trace
--trim=
--traceixml=' :complete --line='xmq --tr'

check "the cursor in the middle" 0 ':select
:select3' :complete --line='xmq a.xml :sel //a :to-json' --point=14

check "a file name" 0 '' :complete --line='xmq a.x'

check "an unknown command" 0 '' :complete --line='xmq a.xml :bogus --p'

check "commands" 0 '8' :commands :select 'count(//command[@category="to"])' :to-text

check "commands after a parse" 0 '3' \
      -i 'a=1' :commands :select 'count(//command[@category="library" and @input="none"]) - 1' :to-text

check "help made from the registry" 0 'Usage: xmq <input> :replace-entity <name> [<text>] [options]
Replace the references to the entity with the xmq content, or with the parsed content of
the file (xmq, xml, html, json...), or with the content of the file as text.
Also: xmq <input> :replace-entity --with-file <name> <file>
Also: xmq <input> :replace-entity --with-text-file <name> <file>
Options:
  --with-file[=FILE]       Replace with the parsed content of the file.
  --with-text-file[=FILE]  Replace with the text of the file.
Examples:
  Replace the references to company with a text.
    xmq entities.xml :replace-entity company '\''Example Ltd'\'' :to-xml
  Replace them with the text of a file.
    xmq entities.xml :replace-entity --with-text-file company hello.txt :to-xml' :help replace-entity

check "help without options" 0 'Usage: xmq :describe-library <name>
Print the description (the first comment) of a library grammar or transform, its version,
the available versions and when the library index was created.
Examples:
  Describe the csv grammar.
    xmq :describe-library ixml:data/csv' :help describe-library

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 015 complete"
else
    exit 1
fi
