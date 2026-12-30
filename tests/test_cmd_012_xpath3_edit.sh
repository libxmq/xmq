#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The XPath 3.1 commands delete3, replace3 and for-each3, which evaluate like select3. Also
# run with xmqj. Skipped by tests/test.sh when xpath31 is
# excluded, and on windows, where for-each3 --shell is not implemented.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_012

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_012_xpath3_edit.sh [XMQ_BINARY] [OUTPUT_DIR]"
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
        printERROR "test cmd 012 xpath3 edit $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

cat > $OUTPUT/books.xmq <<'XMQ'
library {
    book(id = b1 year = 1954) { title = Fellowship price = 12.50 }
    book(id = b2 year = 1965) { title = Dune price = 9.99 }
    book(id = b3 year = 1949) { title = 1984 price = 7.25 }
}
XMQ
B=$OUTPUT/books.xmq

check "delete3" 0 '<library><book id="b2"><title>Dune</title></book><book id="b3"><title>1984</title><price>7.25</price></book></library>' \
      $B :delete3 '//book[xs:decimal(price) > 9]/price, //book[1], //book[1]/title, //@year' :to-xml

check "delete3 keeps the document node" 0 '<library/>' \
      $B :delete3 '/, //book' :to-xml

check "delete3 with a parameter and the default collation" 0 '<library><book id="b1" year="1954"><title>Fellowship</title><price>12.50</price></book></library>' \
      --default-collation='http://www.w3.org/2013/collation/UCA?strength=primary' $B :delete3 '//book[title = ("dune", $t)]' t=1984 :to-xml

check "delete3 of nodes that are not in the document" 0 '<library/>' \
      $B :delete3 'parse-xml("<q><w/></q>")//*, parse-xml-fragment("a<b/>"), //book' :to-xml

check "replace3 of nodes that are not in the document" 0 '<library>X</library>' \
      $B :replace3 'parse-xml("<q><w/></q>")//*, /library' X :to-xml

check "delete3 needs nodes" 1 'xmq: delete3 needs nodes, the result has the xs:integer 1' \
      $B :delete3 '1, //book' :to-xml

check "delete3 syntax error" 1 'XPath error : XPST0003 no alternative of ExprSingle matches, found end of input
//book[
       ^' \
      $B :delete3 '//book[' :to-xml

check "replace3 every node" 0 '<library><book id="X" year="1954">X</book><book id="X" year="1965"><title>Dune</title><price>9.99</price></book><book id="X" year="1949"><title>X</title><price>7.25</price></book></library>' \
      $B :replace3 '//book[@year < 1960]/title, //book[1], //@id' X :to-xml

check "replace3 with a predicate with =" 0 '12.50 9.99 0' \
      $B :replace3 '//book[@id = $x]/price' 0 x=b3 :select3 '//price/string()' :to-text

check "replace3 needs nodes" 1 'xmq: replace3 needs nodes, the result has the map(*) map{xs:integer "1":(xs:integer "2")}' \
      $B :replace3 'map{1:2}' X :to-xml

check "for-each3 in the order of the result" 0 'book 1984
book Dune
book Fellowship' \
      $B :for-each3 'reverse(//book)' --shell='echo ${..} ${title}'

check "for-each3 an attribute runs for its element" 0 'book
book' \
      $B :for-each3 '//book[@year > 1950]/@id' --shell='echo ${..}'

# The names of the children, also after a text, and the bytes that a variable cannot have.
check "for-each3 with text and other names" 0 'r t1u5 1  5 TODO' \
      -i '<!DOCTYPE r [<!ENTITY e "x">]><r k="7">t<a>1</a>u<b-c>5</b-c><!--c--><d>&e;</d></r>' \
      :for-each3 '/r' --shell='echo ${..} $(echo "${.}" | sed s/TODO//) ${a} "${k}" ${b-c} $(echo "${.}" | grep -o TODO)'

check "for-each3 needs --shell" 1 'xmq: for-each3 expects --shell=<command>' \
      $B :for-each3 '//book'

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 012 xpath3 edit"
else
    exit 1
fi
