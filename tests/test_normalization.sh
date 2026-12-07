#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The conformance test of the Unicode normalization forms of select3 with
# NormalizationTest.txt (tests/unicode/normalization_test.c). The file is optional: fetch
# it with 3rdparty/fetch_and_build.sh ucd, without it the test is skipped.
#
# Usage: tests/test_normalization.sh OUTPUT_DIR

OUTPUT=$1
UCD=3rdparty/ucd

if [ -z "$OUTPUT" ]
then
    echo "Usage: tests/test_normalization.sh OUTPUT_DIR"
    exit 1
fi

if [ ! -f "$UCD/NormalizationTest.txt" ]
then
    echo "SKIP: normalization (no $UCD, run 3rdparty/fetch_and_build.sh ucd)"
    exit 0
fi

mkdir -p "$OUTPUT"
cc -O1 -Wall -o "$OUTPUT/normalization_test" tests/unicode/normalization_test.c || exit 1
timeout 300 "$OUTPUT/normalization_test" "$UCD/NormalizationTest.txt"
