#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The select3 command (XPath 3.1). The expression is parsed with the generated parser of
# library/lang/xpath31.ixml, a syntax error is XPST0003 with the line of the expression and
# a ^ below the error. The evaluation is tested by tests/select3_*.test. Only run by the C test suite,
# xmqj does not have select3. Skipped by tests/test.sh when xpath31 is excluded.

PROG=$1
OUTPUT=$2/test_cmd_010

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_010_select3.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED_RC EXPECTED_OUTPUT ARGS...
check()
{
    NAME=$1
    EXPECTED_RC=$2
    EXPECTED=$3
    shift 3
    GOT=$($PROG "$@" 2>&1)
    RC=$?
    if [ "$RC" != "$EXPECTED_RC" ] || [ "$GOT" != "$EXPECTED" ]
    then
        echo "ERROR: test cmd 010 select3 $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

echo '<r><x>1</x></r>' > $OUTPUT/doc.xml

check "evaluated" 0 '<x>1</x>' $OUTPUT/doc.xml select3 '//x' to-xml

check "not implemented yet" 1 'xmq: select3 does not implement the function fn:transform#1 yet' \
      $OUTPUT/doc.xml select3 'transform(map{})' to-xml

check "a map in the result" 1 'xmq: select3 cannot put a map in the result' \
      $OUTPUT/doc.xml select3 'map { 1: 2 }' to-xml

check "syntax error" 1 'XPath error : XPST0003 expected EOF in input, found '"'"']'"'"'
//x ]
    ^' $OUTPUT/doc.xml select3 '//x ]' to-xml

check "syntax error on the second line" 1 'XPath error : XPST0003 expected EOF in input, found '"'"']'"'"'
  * ]
    ^' $OUTPUT/doc.xml select3 '1 +
  * ]' to-xml

check "help" 0 'Usage: xmq <input> select3 <xpath>
Select with an XPath 3.1 expression (select uses XPath 1.0), the context item is the
document. Not finished: paths, sequences, arithmetic, comparisons, ! || to, the
atomic types, cast, castable, instance of, treat, the xs: constructor functions,
for, let, some, every and if work, with the F&O 3.1 functions on sequences, strings
(with regex), numbers, math, aggregates, QNames, nodes, dates, times and
durations, and format-number, format-integer and format-date/time (English).
Inline functions, function references, maps, arrays, the lookup ? and the map,
array and higher order functions work, but the result cannot hold a map, an
array or a function. Parse-json, json-doc, json-to-xml, xml-to-json, serialize,
doc, collection, unparsed-text, parse-xml, the uri functions, the environment
variables and random-number-generator work; documents and texts are read from
local files, the static base URI is the current directory. Normalize-unicode
works (NFC, NFD, NFKC and NFKD); transform and load-xquery-module give
"select3 does not implement ... yet".' help select3

if [ "$FAILED" = "0" ]
then
    echo "OK: test cmd 010 select3"
else
    exit 1
fi
