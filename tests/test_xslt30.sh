#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the W3C XSLT 3.0 test suite with libxmq (tests/xslt30/xslt30_run.c) and check the
# output (tests/xslt30/xslt30_suite.c, which describes the files). The suite is optional:
# fetch it with 3rdparty/fetch_and_build.sh xslt30tests, without it the test is skipped.
# The sets of tests/xslt30/test_sets.txt must pass, except for the cases listed in
# tests/xslt30/known_failures.txt. All sets are run and counted: every case is classified
# in OUTPUT_DIR/xslt30_results.txt, and OUTPUT_DIR/out/summary.txt has the numbers per set.
#
# Usage: tests/test_xslt30.sh BUILD_DIR OUTPUT_DIR
#   eg   tests/test_xslt30.sh build/x86_64-pc-linux-gnu/release build/x86_64-pc-linux-gnu/release/test_output/xslt30

. "$(dirname "$0")/common.sh"

BUILD=$1
OUTPUT=$2
SUITE=3rdparty/xslt30tests

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_xslt30.sh BUILD_DIR OUTPUT_DIR"
    exit 1
fi

if [ ! -f "$SUITE/catalog.xml" ]
then
    echo "SKIP: XSLT 3.0 (no $SUITE, run 3rdparty/fetch_and_build.sh xslt30tests)"
    exit 0
fi

export TZ=UTC
# A crash is reported by the runner, no core dump is needed.
ulimit -c 0
mkdir -p "$OUTPUT/jobs" "$OUTPUT/out"
for p in xslt30_suite xslt30_run
do
    cc -O1 -Wall -Isrc/main/c -o "$OUTPUT/$p" tests/xslt30/$p.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1
done

"$OUTPUT/xslt30_suite" jobs "$SUITE" "$OUTPUT/jobs" || exit 1
timeout 3600 "$OUTPUT/xslt30_run" "$OUTPUT/jobs" "$OUTPUT/out" 2> "$OUTPUT/engine.log" || { printERROR "xslt30_run failed, see $OUTPUT/engine.log"; exit 1; }
"$OUTPUT/xslt30_suite" check "$SUITE" "$OUTPUT/out" tests/xslt30/test_sets.txt tests/xslt30/known_failures.txt \
                       tests/xslt30/whitespace.txt "$OUTPUT/xslt30_results.txt" 2> "$OUTPUT/check.log"
RC=$?
echo "Results in $OUTPUT/xslt30_results.txt, per set in $OUTPUT/out/summary.txt"
exit $RC
