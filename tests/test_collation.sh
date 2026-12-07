#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The conformance test of the UCA collation of select3 with CollationTest_NON_IGNORABLE_SHORT.txt
# and CollationTest_SHIFTED_SHORT.txt (tests/unicode/collation_test.c). The files are
# optional: fetch them with 3rdparty/fetch_and_build.sh ucd, without them the test is skipped.
#
# Usage: tests/test_collation.sh OUTPUT_DIR

OUTPUT=$1
UCD=3rdparty/ucd

if [ -z "$OUTPUT" ]
then
    echo "Usage: tests/test_collation.sh OUTPUT_DIR"
    exit 1
fi

if [ ! -f "$UCD/CollationTest_SHIFTED_SHORT.txt" ]
then
    echo "SKIP: collation (no $UCD/CollationTest_SHIFTED_SHORT.txt, run 3rdparty/fetch_and_build.sh ucd)"
    exit 0
fi

mkdir -p "$OUTPUT"
cc -O2 -Wall -o "$OUTPUT/collation_test" tests/unicode/collation_test.c || exit 1
RC=0
for f in NON_IGNORABLE SHIFTED
do
    timeout 300 "$OUTPUT/collation_test" "$UCD/CollationTest_${f}_SHORT.txt" || RC=1
done
exit $RC
