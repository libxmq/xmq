#!/bin/sh
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2

if [ -z "$OUTPUT" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_ixml_engine.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

OK=true

cat > $OUTPUT/natlang.ixml <<EOF
S  = NP, VP.
NP = det?, adj*, noun.
VP = verb, (PF | NP | PP | NP, PP | ).
PF = adj | NP.
PP = prep, NP.

det  = 'a',s | 'an',s | 'the',s.
adj  = 'red',s | 'blue',s | 'green',s | 'good',s | 'evil',s | 'beautiful',s | 'dark',s.
noun = 'man',s | 'woman',s | 'ball',s | 'computer',s | 'rock',s | 'house',s | 'forest',s.
verb = 'is',s | 'gives',s | 'takes',s | 'looks',s | 'sings',s | 'goes',s | 'stands',s | 'runs',s.
prep = 'to',s | 'at',s | 'from',s | 'in',s | 'into',s | 'inside',s | 'on',s | 'beside',s.

-s = -' '+.
EOF

cat > $OUTPUT/natlang.exp <<EOF
S {
    NP {
        det  = a
        noun = man
    }
    VP {
        verb = runs
    }
}
EOF

# Note the final space which is required.
# printf, the /bin/sh of macOS prints the -n of echo -n.
printf "a man runs " > $OUTPUT/natlang.inp

$PROG $OUTPUT/natlang.ixml $OUTPUT/natlang.inp > $OUTPUT/natlang.out

if ! diff $OUTPUT/natlang.out $OUTPUT/natlang.exp
then
    printERROR "Ouch xmq output differs...."
    OK=false
fi

# kaffepot is slow, it is only tested with TEST_KAFFEPOT=true.
if [ "$TEST_KAFFEPOT" = "true" ] && command -v kaffepot > /dev/null 2>&1
then
    XMQ_IXML_ENGINE=kaffepot $PROG $OUTPUT/natlang.ixml $OUTPUT/natlang.inp > $OUTPUT/natlang.out
    if ! diff $OUTPUT/natlang.out $OUTPUT/natlang.exp
    then
        printERROR "kaffepot output differs...."
    else
        printOK "coffepot generates same output"
    fi
fi

if [ "$XMQ_TEST_FAST" != "true" ] && command -v markup-blitz > /dev/null 2>&1
then
    XMQ_IXML_ENGINE=markup-blitz $PROG $OUTPUT/natlang.ixml $OUTPUT/natlang.inp > $OUTPUT/natlang.out
    if ! diff $OUTPUT/natlang.out $OUTPUT/natlang.exp
    then
        printERROR "markup-blitz output differs...."
        OK=false
    else
        printOK "markup-blitz generates same output"
    fi
fi

$OK
