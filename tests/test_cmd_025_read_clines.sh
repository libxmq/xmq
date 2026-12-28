#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# :parse --clines reads the lines that :to-clines prints. The format does not say where an
# element ends, a line belongs to the elements of the line before it as long as that is
# possible. Run by both the C (make test) and the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_025

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_025_read_clines.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0
F=$OUTPUT/in.clines

# check NAME EXPECTED_OUTPUT, reads the clines from stdin.
check()
{
    cat > $F
    GOT=$($PROG :parse --clines $F :to-xmq --compact 2>&1 | sed "s|$F|FILE|")
    if [ "$GOT" != "$2" ]
    then
        printERROR "test cmd 025 read clines $1"
        diff <(echo "$2") <(echo "$GOT")
        FAILED=1
    fi
}

NOT='expected a line like /path/to/element="text" or /path/to/element/@attribute="text"'

check "mixed content" "a(A){e'H'b=h'S'}" <<'END'
/a/@A=""
/a/e=""
/a="H"
/a/b="h"
/a="S"
END

check "where a new element starts" "r{a{b=1 b=2}a(x=1){c=3}a(x=2)a(x=3){'t'b b=z'u'}'v'}" <<'END'
/r/a/b="1"
/r/a/b="2"
/r/a/@x="1"
/r/a/c="3"
/r/a/@x="2"
/r/a/@x="3"
/r/a="t"
/r/a/b=""
/r/a/b="z"
/r/a="u"
/r="v"
END

check "escapes" "a='x\\\"y'" <<'END'
/a="x\\\"y"
END

check "octal and utf8 bytes" "a=å1" <<'END'
/a="\303\245\061"
END

# A control character is octal in clines, since \x in C would take the c and d too.
printf '{"a":"x\\u001bcd\\u0007"}' > $OUTPUT/control.json
GOT=$($PROG $OUTPUT/control.json :to-clines; $PROG $OUTPUT/control.json :to-clines > $F; $PROG :parse --clines $F :to-clines)
if [ "$GOT" != "$(printf '%s\n%s' '/_/a="x\033cd\a"' '/_/a="x\033cd\a"')" ]
then
    printERROR "test cmd 025 read clines control characters: $GOT"
    FAILED=1
fi

# Quote and unquote gives the text back.
printf 'say "hi" \\n å 😀\n\tend\\' > $OUTPUT/text.txt
GOT=$($PROG --text $OUTPUT/text.txt :quote-c :to-text)
if [ "$GOT" != '"say \"hi\" \\n å 😀\n\tend\\"' ]
then
    printERROR "test cmd 025 read clines quote-c: $GOT"
    FAILED=1
fi
printf '%s' "$GOT" > $OUTPUT/quoted.txt
if [ "$($PROG --text $OUTPUT/quoted.txt :unquote-c :to-text)" != "$(cat $OUTPUT/text.txt)" ]
then
    printERROR "test cmd 025 read clines unquote-c"
    FAILED=1
fi

check "a line without a value" "xmq: FILE:3: $NOT" <<'END'
/a/b="1"

/a/c
END

check "an unknown escape" "xmq: FILE:1: $NOT" <<'END'
/a="\q"
END

check "an attribute without an element" "xmq: FILE:1: $NOT" <<'END'
/@a="1"
END

# The clines of a document are the same after it has been read back.
cat > $OUTPUT/doc.xml <<'END'
<r xmlns:p="urn:p" p:a="1" b=""><p:c>one
	"two" \three</p:c><!-- c --><d/><d x="1">t<e/>u</d><?pi q?></r>
END
$PROG $OUTPUT/doc.xml :to-clines > $OUTPUT/doc.clines
$PROG :parse --clines $OUTPUT/doc.clines :to-clines > $OUTPUT/doc2.clines 2>&1
if [ ! -s $OUTPUT/doc.clines ] || ! diff $OUTPUT/doc.clines $OUTPUT/doc2.clines
then
    printERROR "test cmd 025 read clines round trip"
    FAILED=1
fi

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 025 read clines"
else
    exit 1
fi
