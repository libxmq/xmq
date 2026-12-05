#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the test sets of tests/qt3/test_sets.txt from the W3C QT3 test suite with the XPath
# 3.1 evaluator of select3 (tests/qt3/qt3_runner.c). The suite is optional: fetch it with
# 3rdparty/fetch_and_build.sh qt3tests, without it the test is skipped. The cases that do
# not pass yet are listed in tests/qt3/known_failures.txt, every case is classified in
# OUTPUT_DIR/qt3_results.txt.
#
# Usage: tests/test_qt3.sh BUILD_DIR OUTPUT_DIR
#   eg   tests/test_qt3.sh build/x86_64-pc-linux-gnu/release build/x86_64-pc-linux-gnu/release/test_output/qt3

BUILD=$1
OUTPUT=$2
QT3=3rdparty/qt3tests

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_qt3.sh BUILD_DIR OUTPUT_DIR"
    exit 1
fi

if [ ! -f "$QT3/catalog.xml" ]
then
    echo "SKIP: QT3 (no $QT3, run 3rdparty/fetch_and_build.sh qt3tests)"
    exit 0
fi

mkdir -p "$OUTPUT"
cc -O1 -Wall -Isrc/main/c -o "$OUTPUT/qt3_runner" tests/qt3/qt3_runner.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1
timeout 600 "$OUTPUT/qt3_runner" "$QT3" tests/qt3/test_sets.txt tests/qt3/known_failures.txt "$OUTPUT/qt3_results.txt"
RC=$?
echo "Results in $OUTPUT/qt3_results.txt"
exit $RC
