#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the interface of the XPath 3.1 evaluator that XSLT 3.0 uses in C (tests/xslt30/host_text.c)
# and in Java (tests/xslt30/HostText.java). Every expression, pattern and type in the attributes of the
# stylesheets of the W3C XSLT 3.0 test suite is compiled with a host that knows every variable and
# function. The syntax trees, the priorities of the patterns and the nodes that they match, the values
# of the expressions, what the functions of the interface make of them, and the errors must be the same.
# tests/xslt30/host_cases.xsl has what those stylesheets hardly have.
#
# The suite is optional: fetch it with 3rdparty/fetch_and_build.sh xslt30tests, without it the test is
# skipped. What differs is in OUTPUT_DIR/compared.txt. A long line ends with its length and a hash, set
# HOST_TEXT_FULL=true to see all of it.
#
# Usage: tests/test_xslt30_host.sh BUILD_DIR OUTPUT_DIR
#   eg   tests/test_xslt30_host.sh build/x86_64-pc-linux-gnu/release build/x86_64-pc-linux-gnu/release/test_output/xslt30_host

BUILD=$1
OUTPUT=$2
SUITE=3rdparty/xslt30tests
CLASSES=build/classes

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_xslt30_host.sh BUILD_DIR OUTPUT_DIR"
    exit 1
fi

if [ ! -f "$SUITE/catalog.xml" ]
then
    echo "SKIP: XSLT 3.0 host interface (no $SUITE, run 3rdparty/fetch_and_build.sh xslt30tests)"
    exit 0
fi

# The same current time for both.
export TZ=UTC XSLT30_NOW=1780315200

rm -rf "$OUTPUT/parts"
mkdir -p "$OUTPUT/parts" "$OUTPUT/classes"

# Groups of at most 10 stylesheets of a directory with its first two small source documents, each group
# is a file for C.
python3 - "$SUITE/tests" "$OUTPUT/parts" "$OUTPUT/list.txt" <<'PYTHON' || exit 1
import os
import sys

root, parts, list_file = sys.argv[1:4]
groups = ['G\nI\nD tests/xslt30/host_cases.xsl\nS tests/xslt30/host_cases.xsl\n']
for d, dirs, files in os.walk(root):
    dirs.sort()
    files.sort()
    sheets = [f for f in files if f.endswith('.xsl') and ' ' not in f]
    docs = [f for f in files if f.endswith('.xml') and 'test-set' not in f and os.path.getsize(os.path.join(d, f)) < 20000][:2]
    for i in range(0, len(sheets), 10):
        lines = ['G'] + ['D %s/%s' % (d, f) for f in docs] + ['S %s/%s' % (d, f) for f in sheets[i:i + 10]]
        groups.append('\n'.join(lines) + '\n')
for i, g in enumerate(groups):
    with open('%s/%05d.txt' % (parts, i), 'w') as f:
        f.write(g)
with open(list_file, 'w') as f:
    f.write(''.join(groups))
PYTHON

cc -O1 -Wall -Isrc/main/c -Isrc/main/c/parts -o "$OUTPUT/host_text" tests/xslt30/host_text.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1
javac -nowarn -cp $CLASSES -d "$OUTPUT/classes" tests/qt3/Qt3Runner.java tests/xslt30/HostText.java || exit 1

JOBS=$(( $(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2) / 2 ))
[ "$JOBS" -lt 1 ] && JOBS=1
[ "$JOBS" -gt 32 ] && JOBS=32

# The two programs are independent, so they run at the same time.
timeout 900 java -cp "$CLASSES:$OUTPUT/classes" org.libxmq.imp.xml.xpath31.HostText "$OUTPUT/list.txt" "$OUTPUT/java.txt" > "$OUTPUT/java.log" 2>&1 &
JAVA_PID=$!
ls "$OUTPUT/parts" | sed 's/\.txt$//' | xargs -P "$JOBS" -I{} timeout 300 "$OUTPUT/host_text" "$OUTPUT/parts/{}.txt" "$OUTPUT/parts/{}.out" > "$OUTPUT/c.log" 2>&1
C_RC=$?
wait $JAVA_PID
JAVA_RC=$?
if [ $C_RC != 0 ] || [ $JAVA_RC != 0 ]
then
    echo "ERR: the program in C ($C_RC) or Java ($JAVA_RC) failed, see $OUTPUT/c.log and $OUTPUT/java.log"
    exit 1
fi
cat "$OUTPUT"/parts/*.out > "$OUTPUT/c.txt"
rm -rf "$OUTPUT/parts"
python3 tests/qt3/compare_details.py "XSLT 3.0 host interface" "$OUTPUT/c.txt" "$OUTPUT/java.txt" "$OUTPUT/compared.txt"
RC=$?
echo "Results in $OUTPUT/compared.txt"
exit $RC
