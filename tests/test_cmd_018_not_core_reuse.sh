#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The ixml engine reuses a state set core of rules with a not operator when the not
# operators tested while the core was expanded give the same results at the new position.
# Without the reuse every character of the string below gets its own core (2004 cores),
# which makes long inputs slow and big. A set that depended on a not operator must not be
# reused as the cached goto result of (set, term, lookahead): a not operator can look
# further than the lookahead, the second check failed with an ambiguous parse when it was.
# The goto is off by default, so that check also runs with XMQ_EARLEY_SETTINGS=+goto.
# C only, --trace is a feature of the C ixml engine.

PROG=$1
OUTPUT=$2/test_cmd_018

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_018_not_core_reuse.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED GOT
check()
{
    if [ "$3" != "$2" ]
    then
        echo "ERROR: test cmd 018 not core reuse $1"
        diff <(echo "$2") <(echo "$3")
        FAILED=1
    fi
}

cat > $OUTPUT/string.ixml <<'EOF'
s = -'"', c*, -'"'.
-c = !'"', ~[].
EOF
printf '"%s"' "$(printf 'a%.0s' $(seq 2000))" > $OUTPUT/string.txt

CORES=$($PROG --trace $OUTPUT/string.ixml $OUTPUT/string.txt :to-xml 2>&1 >/dev/null \
            | grep -o '#cores=[0-9]*' | tail -n 1 | cut -d= -f2)
if [ -z "$CORES" ] || [ "$CORES" -gt 20 ]
then
    echo "ERROR: test cmd 018 not core reuse cores, expected at most 20 cores, got ${CORES:-none}"
    FAILED=1
fi

check string-parse "2000" \
      "$($PROG $OUTPUT/string.ixml $OUTPUT/string.txt :to-text 2>&1 | tr -d '\n' | wc -c)"

printf '#define VLO_END(v\n#define VLO_END(void ' > $OUTPUT/define.c
check lookahead-further "c{preproc{directive=#define' 'macro=VLO_END'('name=v}&#10;preproc{directive=#define' 'macro=VLO_END'('primitive=void' '}}" \
      "$($PROG library/lang/c-hilit.ixml $OUTPUT/define.c :to-xmq --compact 2>&1)"
check lookahead-further-goto "c{preproc{directive=#define' 'macro=VLO_END'('name=v}&#10;preproc{directive=#define' 'macro=VLO_END'('primitive=void' '}}" \
      "$(XMQ_EARLEY_SETTINGS=+goto $PROG library/lang/c-hilit.ixml $OUTPUT/define.c :to-xmq --compact 2>&1)"

if [ "$FAILED" = "0" ]
then
    echo "OK: test cmd 018 not core reuse"
fi
exit $FAILED
