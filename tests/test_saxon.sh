#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare select3 (the XPath 3.1 evaluator) with Saxon-HE set to XPath 3.1, item by item:
# the types and values of atomic values, the fn:path() of nodes and the error codes. Both
# sides print the same format, tests/saxon/xp3_print.c and tests/saxon/Xp31Saxon.java, and
# tests/saxon/compare.py classifies every case (SAME, NOTIMPL, DIFF, REJECT, ERROR_CODE,
# PARSE) into OUTPUT_DIR/saxon_results.txt. It fails on DIFF, REJECT and ERROR_CODE cases
# that are not in tests/saxon/known_differences.txt.
#
# The cases:
#   - the expressions of tests/select3_*.test on their input documents, this checks the
#     expected results of those tests;
#   - the expressions of tests/saxon/expressions.txt on the xml files of the repository
#     that have no doctype and are smaller than 200 kB. Documents with a doctype are left
#     out, since select3 never expands entities and Saxon does.
# The documents are parsed without whitespace trimming on both sides, and the implicit
# timezone of both sides is UTC (TZ).
#
# Needs Saxon-HE 13.1 and xmlresolver 6.0.23 in ~/.m2 (or SAXON_CP set to the class path)
# and a JDK, else the test is skipped. Optional dev test, not part of make test.
#
# Usage: tests/test_saxon.sh BUILD_DIR OUTPUT_DIR

. "$(dirname "$0")/common.sh"

BUILD=$1
OUTPUT=$2

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_saxon.sh BUILD_DIR OUTPUT_DIR"
    exit 1
fi

M2=$HOME/.m2/repository
SAXON_CP=${SAXON_CP:-$M2/net/sf/saxon/Saxon-HE/13.1/Saxon-HE-13.1.jar:$M2/org/xmlresolver/xmlresolver/6.0.23/xmlresolver-6.0.23.jar:$M2/org/xmlresolver/xmlresolver/6.0.23/xmlresolver-6.0.23-data.jar}
if [ ! -f "${SAXON_CP%%:*}" ] || ! command -v javac > /dev/null
then
    echo "SKIP: Saxon comparison (no ${SAXON_CP%%:*} or no javac)"
    exit 0
fi

export TZ=UTC
mkdir -p "$OUTPUT/classes" "$OUTPUT/select3"
javac -nowarn -d "$OUTPUT/classes" -cp "$SAXON_CP" tests/saxon/Xp31Saxon.java || exit 1
cc -O1 -Wall -Isrc/main/c -o "$OUTPUT/xp3_print" tests/saxon/xp3_print.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1

: > "$OUTPUT/c.txt"
: > "$OUTPUT/saxon.txt"

# run EXPRESSIONS FILES...
run()
{
    local exprs=$1
    shift
    timeout 1800 "$OUTPUT/xp3_print" "$exprs" "$@" >> "$OUTPUT/c.txt" || { printERROR "xp3_print failed"; exit 1; }
    timeout 1800 java -cp "$SAXON_CP:$OUTPUT/classes" Xp31Saxon "$exprs" "$@" >> "$OUTPUT/saxon.txt" || { printERROR "Xp31Saxon failed"; exit 1; }
}

for t in tests/select3_*.test
do
    n=$(basename "$t" .test)
    sed -n '/^INPUT$/,/^END$/p' "$t" | tail -n +2 | sed '$d' > "$OUTPUT/select3/$n.xml"
    sed -n '/^END$/,$p' "$t" | tail -n +2 | grep -v -e '^#' -e '^$' -e '^=>' > "$OUTPUT/select3/$n.exprs"
    run "$OUTPUT/select3/$n.exprs" "$OUTPUT/select3/$n.xml"
done

FILES=()
while IFS= read -r f
do
    [ "$(stat -c %s "$f")" -lt 200000 ] || continue
    grep -q '<!DOCTYPE' "$f" && continue
    FILES+=("$f")
done < <(git ls-files '*.xml')
run tests/saxon/expressions.txt "${FILES[@]}"

python3 tests/saxon/compare.py "$OUTPUT/c.txt" "$OUTPUT/saxon.txt" tests/saxon/known_differences.txt "$OUTPUT/saxon_results.txt"
RC=$?
echo "Results in $OUTPUT/saxon_results.txt"
exit $RC
