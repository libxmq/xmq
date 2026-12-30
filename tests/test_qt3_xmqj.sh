#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the test sets of tests/qt3/test_sets.txt from the W3C QT3 test suite with the XPath 3.1
# evaluator of xmqj (tests/qt3/Qt3Runner.java), like tests/test_qt3.sh with that of xmq and with the
# same tests/qt3/known_failures.txt. tests/test_qt3j.sh also compares every result with xmq.
#
# The suite is optional: fetch it with 3rdparty/fetch_and_build.sh qt3tests, without it the test is
# skipped. Every case is classified in OUTPUT_DIR/qt3_results.txt.
#
# Usage: tests/test_qt3_xmqj.sh OUTPUT_DIR

OUTPUT=$1
QT3=3rdparty/qt3tests
CLASSES=build/classes

if [ -z "$OUTPUT" ]
then
    echo "Usage: tests/test_qt3_xmqj.sh OUTPUT_DIR"
    exit 1
fi

if [ ! -f "$QT3/catalog.xml" ]
then
    echo "SKIP: QT3 with xmqj (no $QT3, run 3rdparty/fetch_and_build.sh qt3tests)"
    exit 0
fi

mkdir -p "$OUTPUT"

# The environment variables that the fn:environment-variable tests look for.
export QTTEST=42 QTTEST2=other QTTESTEMPTY=

javac -nowarn -cp $CLASSES -d "$OUTPUT/classes" tests/qt3/Qt3Runner.java || exit 1
java -cp "$CLASSES:$OUTPUT/classes" org.libxmq.imp.xml.xpath31.Qt3Runner \
    $QT3 tests/qt3/test_sets.txt tests/qt3/known_failures.txt "$OUTPUT/qt3_results.txt" "$OUTPUT/details.txt" "$OUTPUT/ast.txt"
RC=$?
echo "Results in $OUTPUT/qt3_results.txt"
exit $RC
