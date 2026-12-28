#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the highlighting grammar library/lang/xmq-hilit.ixml with the colors of
# xmq :render-html, character by character (tests/xmq_hilit_diff.py), on every .xmq, .htmq
# and .xslq file of the repository. The error_* test inputs are skipped, they are invalid
# xmq on purpose. Each file is SAME, EXPECTED (listed with the reason in
# tests/xmq_hilit_expected.txt), DIFF, REJECT, TEXTDIFF or NORENDER; the results are written
# to OUTPUT_DIR/results.txt. Fails on anything but SAME and EXPECTED, and when a listed file
# is SAME. Takes about 2 minutes, it is not part of make test.
#
# Usage: tests/test_xmq_hilit.sh [XMQ_BINARY] [OUTPUT_DIR]

. "$(dirname "$0")/common.sh"

PROG=${1:-./build/x86_64-pc-linux-gnu/release/xmq}
OUTPUT=${2:-build/x86_64-pc-linux-gnu/release/test_output/xmq_hilit}

mkdir -p "$OUTPUT"

git ls-files '*.xmq' '*.htmq' '*.xslq' | grep -v -E '(^|/)error_' > $OUTPUT/files.txt
python3 tests/xmq_hilit_diff.py $PROG library/lang/xmq-hilit.ixml $OUTPUT $(cat $OUTPUT/files.txt) > $OUTPUT/results.txt 2>&1

grep -v -E '^\s*(#|$)' tests/xmq_hilit_expected.txt > $OUTPUT/expected.txt

FAILED=0
while read -r kind file rest
do
    [ "$kind" = "TOTAL" ] && continue
    if grep -q -x -F "$file" $OUTPUT/expected.txt
    then
        if [ "$kind" = "SAME" ]
        then
            printERROR "$file is listed in tests/xmq_hilit_expected.txt but is SAME now, remove it"
            FAILED=1
        fi
    elif [ "$kind" != "SAME" ]
    then
        printERROR "$kind $file $rest"
        FAILED=1
    fi
done < $OUTPUT/results.txt

if [ "$FAILED" = "0" ]
then
    printOK "xmq-hilit gives the colors of render-html ($(tail -1 $OUTPUT/results.txt | cut -d' ' -f2-), $(wc -l < $OUTPUT/expected.txt) expected)"
else
    echo "See $OUTPUT/results.txt"
    exit 1
fi
