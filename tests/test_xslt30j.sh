#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the W3C XSLT 3.0 test suite with xmqj (tests/xslt30/Xslt30Run.java) and with xmq
# (tests/xslt30/xslt30_run.c), and compare the outputs case by case with tests/xslt30/compare_out.py:
# the result, the messages, and the errors with their codes, positions and texts. The test fails
# when a case differs. The engine is being ported, a case that needs more of it is NOT_YET.
#
# With the argument java only xmqj is run, and its output is checked as that of xmq in
# tests/test_xslt30.sh, with the same tests/xslt30/known_failures.txt.
#
# The suite is optional: fetch it with 3rdparty/fetch_and_build.sh xslt30tests, without it the test is
# skipped. The class of every case is in OUTPUT_DIR/compared.txt or OUTPUT_DIR/xslt30_results.txt.
#
# Usage: tests/test_xslt30j.sh BUILD_DIR OUTPUT_DIR [java]
#   eg   tests/test_xslt30j.sh build/x86_64-pc-linux-gnu/release build/x86_64-pc-linux-gnu/release/test_output/xslt30j

BUILD=$1
OUTPUT=$2
MODE=$3
SUITE=3rdparty/xslt30tests
CLASSES=build/classes

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_xslt30j.sh BUILD_DIR OUTPUT_DIR [java]"
    exit 1
fi

if [ ! -f "$SUITE/catalog.xml" ]
then
    echo "SKIP: XSLT 3.0 with xmqj (no $SUITE, run 3rdparty/fetch_and_build.sh xslt30tests)"
    exit 0
fi

. tests/xslt30/engine_c.sh

mkdir -p "$OUTPUT/jobs" "$OUTPUT/java"
rm -f "$OUTPUT"/java/*.out
build_xslt30 xslt30_suite || exit 1
"$OUTPUT/xslt30_suite" jobs "$SUITE" "$OUTPUT/jobs" || exit 1
javac -nowarn -cp $CLASSES -d "$OUTPUT/classes" tests/xslt30/Xslt30Run.java || exit 1

run_java()
{
    timeout 1800 java -cp "$CLASSES:$OUTPUT/classes" org.libxmq.imp.xml.xslt30.Xslt30Run "$OUTPUT/jobs" "$OUTPUT/java" > "$OUTPUT/java.log" 2>&1
}

if [ "$MODE" = "java" ]
then
    run_java || { echo "ERR: the runner of xmqj failed, see $OUTPUT/java.log"; exit 1; }
    "$OUTPUT/xslt30_suite" check "$SUITE" "$OUTPUT/java" tests/xslt30/test_sets.txt tests/xslt30/known_failures.txt \
                           tests/xslt30/whitespace.txt "$OUTPUT/xslt30_results.txt" 2> "$OUTPUT/check.log"
    RC=$?
    echo "Results in $OUTPUT/xslt30_results.txt, per set in $OUTPUT/java/summary.txt"
    exit $RC
fi

mkdir -p "$OUTPUT/c"
rm -f "$OUTPUT"/c/*.out
build_xslt30 xslt30_run || exit 1

# The two engines are independent, so they run at the same time.
run_java &
JAVA_PID=$!
run_xslt30_c "$OUTPUT/jobs" "$OUTPUT/c" "$OUTPUT/c.log"
C_RC=$?
wait $JAVA_PID
JAVA_RC=$?
if [ $C_RC != 0 ] || [ $JAVA_RC != 0 ]
then
    echo "ERR: the runner of xmq ($C_RC) or xmqj ($JAVA_RC) failed, see $OUTPUT/c.log and $OUTPUT/java.log"
    exit 1
fi
python3 tests/xslt30/compare_out.py "$OUTPUT/c" "$OUTPUT/java" "$OUTPUT/compared.txt"
RC=$?
echo "Results in $OUTPUT/compared.txt"
exit $RC
