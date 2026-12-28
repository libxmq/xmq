#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the W3C XSLT 3.0 test suite with Saxon-HE (tests/xslt30/Xslt30Saxon.java), with the
# same jobs and the same checks as tests/test_xslt30.sh. This tests the harness: each case
# that does not pass is listed with the reason in tests/xslt30/saxon_known_failures.txt.
# When libxmq has been run too, OUTPUT_DIR/compare.txt lists the cases where one of them
# passes and the other does not: "set case LIBXMQ_STATUS SAXON_STATUS".
#
# Saxon-HE 13.1 and its xmlresolver are taken from ~/.m2, or from the class path in
# SAXON_CP. The suite is fetched with 3rdparty/fetch_and_build.sh xslt30tests. The test is
# skipped without one of them or without a JDK.
#
# Usage: tests/test_saxon_xslt.sh BUILD_DIR OUTPUT_DIR [XSLT30_OUTPUT_DIR]

. "$(dirname "$0")/common.sh"

BUILD=$1
OUTPUT=$2
XSLT30=$3
SUITE=3rdparty/xslt30tests

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_saxon_xslt.sh BUILD_DIR OUTPUT_DIR [XSLT30_OUTPUT_DIR]"
    exit 1
fi

M2=$HOME/.m2/repository
SAXON_CP=${SAXON_CP:-$M2/net/sf/saxon/Saxon-HE/13.1/Saxon-HE-13.1.jar:$M2/org/xmlresolver/xmlresolver/6.0.23/xmlresolver-6.0.23.jar:$M2/org/xmlresolver/xmlresolver/6.0.23/xmlresolver-6.0.23-data.jar}
if [ ! -f "${SAXON_CP%%:*}" ] || ! command -v javac > /dev/null
then
    echo "SKIP: XSLT 3.0 with Saxon (no ${SAXON_CP%%:*} or no javac)"
    exit 0
fi

if [ ! -f "$SUITE/catalog.xml" ]
then
    echo "SKIP: XSLT 3.0 with Saxon (no $SUITE, run 3rdparty/fetch_and_build.sh xslt30tests)"
    exit 0
fi

export TZ=UTC
mkdir -p "$OUTPUT/jobs" "$OUTPUT/out" "$OUTPUT/classes"
javac -nowarn -d "$OUTPUT/classes" -cp "$SAXON_CP" tests/xslt30/Xslt30Saxon.java || exit 1
cc -O1 -Wall -Isrc/main/c -o "$OUTPUT/xslt30_suite" tests/xslt30/xslt30_suite.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1

"$OUTPUT/xslt30_suite" jobs "$SUITE" "$OUTPUT/jobs" || exit 1
timeout 3600 java -Xmx6g -Djdk.xml.maxElementDepth=0 -cp "$SAXON_CP:$OUTPUT/classes" Xslt30Saxon "$OUTPUT/jobs" "$OUTPUT/out" > "$OUTPUT/engine.log" 2>&1 \
    || { printERROR "Xslt30Saxon failed, see $OUTPUT/engine.log"; exit 1; }
echo all > "$OUTPUT/test_sets.txt"
"$OUTPUT/xslt30_suite" check "$SUITE" "$OUTPUT/out" "$OUTPUT/test_sets.txt" tests/xslt30/saxon_known_failures.txt \
                       tests/xslt30/whitespace.txt "$OUTPUT/saxon_results.txt" 2> "$OUTPUT/check.log"
RC=$?
echo "Results in $OUTPUT/saxon_results.txt"
if [ -n "$XSLT30" ] && [ -f "$XSLT30/xslt30_results.txt" ]
then
    awk 'NR==FNR { s[$1" "$2]=$3; next } ($3=="PASS") != (s[$1" "$2]=="PASS") { print $1, $2, $3, s[$1" "$2] }' \
        "$OUTPUT/saxon_results.txt" "$XSLT30/xslt30_results.txt" > "$OUTPUT/compare.txt"
    echo "Compared with libxmq in $OUTPUT/compare.txt"
fi
exit $RC
