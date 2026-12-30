#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the test sets of tests/qt3/test_sets.txt from the W3C QT3 test suite with the XPath 3.1
# evaluator of xmqj (tests/qt3/Qt3Runner.java) and with that of xmq (tests/qt3/qt3_runner.c), and
# compare them case by case with tests/qt3/compare_details.py:
#   - the syntax tree, or the static error, of every expression of the suite, also of the cases
#     that do not apply to XPath 3.1;
#   - the result, the types and values of the items, or the error of every case that applies.
#
# The suite is optional: fetch it with 3rdparty/fetch_and_build.sh qt3tests, without it the test is
# skipped. The files in OUTPUT_DIR are qt3j_results.txt (as qt3_results.txt of test_qt3.sh) and
# ast_compared.txt and details_compared.txt with the class of every case.
#
# Usage: tests/test_qt3j.sh BUILD_DIR OUTPUT_DIR
#   eg   tests/test_qt3j.sh build/x86_64-pc-linux-gnu/release build/x86_64-pc-linux-gnu/release/test_output/qt3j

BUILD=$1
OUTPUT=$2
QT3=3rdparty/qt3tests
CLASSES=build/classes

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_qt3j.sh BUILD_DIR OUTPUT_DIR"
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

# The same current time for both.
QT3_NOW=$(date +%s)
export QT3_NOW

LIBS=$(./tests/xmq_link_libs.sh "$BUILD")
SUITE="$QT3 tests/qt3/test_sets.txt tests/qt3/known_failures.txt"

javac -nowarn -cp $CLASSES -d "$OUTPUT/classes" tests/qt3/Qt3Runner.java || exit 1

# The three programs are independent, so they run at the same time.
run_c()
{
    cc -O1 -Wall -Isrc/main/c -o "$OUTPUT/qt3_runner" tests/qt3/qt3_runner.c $LIBS || return 1
    timeout 600 "$OUTPUT/qt3_runner" $SUITE "$OUTPUT/c_results.txt" "$OUTPUT/c_details.txt"
}

run_c_ast()
{
    cc -O1 -Wall -DQT3_AST -Isrc/main/c -Isrc/main/c/parts -o "$OUTPUT/qt3_ast" \
        tests/qt3/qt3_runner.c tests/qt3/ast_text.c $LIBS || return 1
    timeout 600 "$OUTPUT/qt3_ast" $SUITE "$OUTPUT/c_ast_results.txt" "$OUTPUT/c_ast.txt"
}

run_java()
{
    timeout 600 java -cp "$CLASSES:$OUTPUT/classes" org.libxmq.imp.xml.xpath31.Qt3Runner \
        $SUITE "$OUTPUT/qt3j_results.txt" "$OUTPUT/java_details.txt" "$OUTPUT/java_ast.txt"
}

run_c > "$OUTPUT/c.log" 2>&1 &
C_PID=$!
run_c_ast > "$OUTPUT/c_ast.log" 2>&1 &
AST_PID=$!
run_java > "$OUTPUT/java.log" 2>&1
JAVA_RC=$?
wait $C_PID
C_RC=$?
wait $AST_PID
AST_RC=$?

RC=0
if [ $C_RC != 0 ] || [ $AST_RC != 0 ]
then
    echo "ERR: the runner of xmq failed ($C_RC and $AST_RC), see $OUTPUT/c.log and $OUTPUT/c_ast.log"
    exit 1
fi
grep -E "^(UNEXPECTED|QT3)" "$OUTPUT/java.log" | tail -20
if [ $JAVA_RC != 0 ]
then
    echo "ERR: the runner of xmqj failed ($JAVA_RC), see $OUTPUT/java.log"
    RC=1
fi
if [ $JAVA_RC != 0 ] && ! grep -q "^QT3" "$OUTPUT/java.log"
then
    # It did not get to the end, there is nothing to compare.
    tail -20 "$OUTPUT/java.log"
    exit 1
fi
python3 tests/qt3/compare_details.py "syntax trees" "$OUTPUT/c_ast.txt" "$OUTPUT/java_ast.txt" "$OUTPUT/ast_compared.txt" || RC=1
python3 tests/qt3/compare_details.py "results" "$OUTPUT/c_details.txt" "$OUTPUT/java_details.txt" "$OUTPUT/details_compared.txt" || RC=1
echo "Results in $OUTPUT"
exit $RC
