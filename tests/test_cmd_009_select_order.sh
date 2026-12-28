#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The select command keeps the nodes in document order. A selected node is taken out of a
# selected ancestor, and a selected attribute out of its element. A selected document
# node gives its children. Run by both the C
# (make test) and the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_009

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_009_select_order.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED_OUTPUT ARGS...
check()
{
    NAME=$1
    EXPECTED=$2
    shift 2
    GOT=$($PROG "$@" 2>&1)
    RC=$?
    if [ "$RC" != "0" ] || [ "$GOT" != "$EXPECTED" ]
    then
        printERROR "test cmd 009 select order $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

echo '<r a="1" b="2"><x>1</x><x>2</x><y><x>3</x></y></r>' > $OUTPUT/doc.xml

check "elements" '<x>1</x>
<x>2</x>
<x>3</x>' $OUTPUT/doc.xml :select //x :to-xml

check "attributes" '<a>1</a>
<b>2</b>' $OUTPUT/doc.xml :select '/r/@*' :to-xml

check "nested" '<r a="1" b="2"/>
<x>1</x>
<x>2</x>
<y/>
<x>3</x>' $OUTPUT/doc.xml :select '//*' :to-xml

check "element and its attribute" '<r b="2"><x>1</x><x>2</x><y><x>3</x></y></r>
<a>1</a>' $OUTPUT/doc.xml :select '/r | /r/@a' :to-xml

# The document node gives its top nodes (comments and pis too), not a document in the
# document, and a selected descendant is taken out of it.
printf '<!--c--><?p d?><r a="1"><x/></r><!--e-->' > $OUTPUT/top.xml

check "document node" '<!--c-->
<?p d?>
<r a="1"><x/></r>
<!--e-->' $OUTPUT/top.xml :select / :to-xml

check "document node and a descendant" '<!--c-->
<?p d?>
<r a="1"/>
<!--e-->
<x/>' $OUTPUT/top.xml :select '/ | //x' :to-xml

# A string result is its text, like a number or a boolean.
check "string" "'1'" $OUTPUT/doc.xml :select 'string(/r/x)'
check "concat" 'a2' $OUTPUT/doc.xml :select 'concat("a", /r/@b)' :to-text
check "empty string" "''" $OUTPUT/doc.xml :select 'string(/r/z)'

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 009 select order"
else
    exit 1
fi
