#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The select3 command (XPath 3.1). The expression is parsed with the generated parser of
# library/lang/xpath31.ixml, a syntax error is XPST0003 with the line of the expression and
# a ^ below the error. The evaluation is tested by tests/select3_*.test. Also run
# with xmqj. Skipped by tests/test.sh when xpath31 is excluded, and fn:transform without xslt30.

. "$(dirname "$0")/common.sh"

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
        printERROR "test cmd 010 select3 $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

echo '<r><x>1</x></r>' > $OUTPUT/doc.xml
echo '<r xmlns:p="urn:p"/>' > $OUTPUT/ns.xml

check "evaluated" 0 '<x>1</x>' $OUTPUT/doc.xml :select3 '//x' :to-xml

# Adjacent atomic values become one text, separated by spaces, as in the sequence normalization
# of serialization 3.1 (the same as Saxon): a b c is not xml without a root, add-root gives one.
check "adjacent atomic values are one text" 0 'a b c' $OUTPUT/doc.xml :select3 '("a", "b", "c")' :to-xml
check "adjacent atomic values with a root" 0 '<r>a b c</r>' \
      $OUTPUT/doc.xml :select3 '("a", "b", "c")' :add-root r :to-xml
check "a node between atomic values" 0 '<r>a b<x>1</x>c d<x>1</x>5</r>' \
      $OUTPUT/doc.xml :select3 '("a", "b", //x, "c", "d", //x, 5)' :add-root r :to-xml
check "adjacent atomic values in xmq" 0 "'1 2 3'" $OUTPUT/doc.xml :select3 '1, 2, 3' :to-xmq

check "not implemented yet" 1 'xmq: select3 does not implement the function fn:load-xquery-module#1 yet' \
      $OUTPUT/doc.xml :select3 "load-xquery-module('urn:x')" :to-xml

# fn:transform runs a stylesheet of a file, relative to the current directory.
printf '<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"><xsl:param name="p"/><xsl:template match="/"><n p="{$p}"><xsl:value-of select="count(//*)"/></n></xsl:template></xsl:stylesheet>' > $OUTPUT/count.xslt
case " $($PROG --features) " in
*" xslt30 "*)
check "transform" 0 '<n p="7">2</n>' \
      $OUTPUT/doc.xml :select3 "transform(map{'stylesheet-location':'$OUTPUT/count.xslt','source-node':/,'stylesheet-params':map{QName('','p'):7}})?output" :to-xml
check "transform without a stylesheet" 1 'XPath error : FOXT0002 fn:transform needs one of stylesheet-location, stylesheet-node, stylesheet-text and package-name' \
      $OUTPUT/doc.xml :select3 'transform(map{})' :to-xml
;;
*)
check "transform without xslt30" 1 'XPath error : FOXT0004 fn:transform is not available here' \
      $OUTPUT/doc.xml :select3 'transform(map{})' :to-xml
;;
esac

check "a map in the result" 0 '{"a":[1,"x"],"b c":"1"}' \
      $OUTPUT/doc.xml :select3 "map { 'a': [1, 'x'], 'b c': '1' }" :to-json

check "the default collation" 0 'true 0 A a b B http://www.w3.org/2013/collation/UCA?strength=secondary' \
      --default-collation='http://www.w3.org/2013/collation/UCA?strength=secondary' $OUTPUT/doc.xml :select3 "'a' eq 'A', compare('a', 'A'), sort(('b', 'A', 'B', 'a')), default-collation()" :to-text

check "an explicit collation overrides the default collation" 0 '1 false' \
      --default-collation='http://www.w3.org/2013/collation/UCA?strength=secondary' $OUTPUT/doc.xml :select3 "compare('a', 'A', 'http://www.w3.org/2005/xpath-functions/collation/codepoint'), contains('A', 'a', 'http://www.w3.org/2005/xpath-functions/collation/codepoint')" :to-text

check "an unsupported default collation" 1 'XPath error : FOCH0002 the collation http://example.com/x is not supported' \
      --default-collation=http://example.com/x $OUTPUT/doc.xml :select3 '1' :to-text

echo '<project xmlns="urn:pom" a="1"><version>1</version><x:v xmlns:x="urn:x">2</x:v></project>' > $OUTPUT/pom.xml

check "the default namespace of the root element" 0 '1 1 1 true' \
      $OUTPUT/pom.xml :select3 "//version/string(), count(//@a), count(//element(version)), xs:QName('v') eq QName('urn:pom', 'v')" :to-text

check "no default element namespace" 0 '0 1' \
      --default-element-namespace= $OUTPUT/pom.xml :select3 'count(//version), count(//*:version)' :to-text

check "another default element namespace" 0 '1 0' \
      --default-element-namespace=urn:x $OUTPUT/pom.xml :select3 'count(//v), count(//version)' :to-text

check "replace3 in the default element namespace" 0 '<project xmlns="urn:pom" a="1"><version>2</version><x:v xmlns:x="urn:x">2</x:v></project>' \
      $OUTPUT/pom.xml :replace3 '//version' 2 :to-xml

check "a function in the result" 1 'xmq: select3 cannot put a function in the result' \
      $OUTPUT/doc.xml :select3 'abs#1' :to-xml

check "liberal json" 0 '[1,2,{"a":[]}]' \
      $OUTPUT/doc.xml :select3 "serialize(parse-json('[1,/* c */ 2, {\"a\":[],}, ]// d', map{'liberal':true()}), map{'method':'json'})" :to-text

check "liberal json with only a comma" 1 'XPath error : FOJS0001 fn:parse-json: expected a JSON value at offset 1' \
      $OUTPUT/doc.xml :select3 "parse-json('[,]', map{'liberal':true()})" :to-text

check "strict json" 1 'XPath error : FOJS0001 fn:parse-json: expected a JSON value at offset 3' \
      $OUTPUT/doc.xml :select3 "parse-json('[1,]')" :to-text

check "new and old unicode block names" 0 'true false true true' \
      $OUTPUT/doc.xml :select3 'matches(codepoints-to-string(128512), "\p{IsEmoticons}"), matches("a", "\p{IsEmoticons}"), matches("α", "\p{IsGreek}"), matches("α", "\p{IsGreekandCoptic}")' :to-text

check "param and stringparam" 0 "42 it's" \
      $OUTPUT/doc.xml :select3 '$n + 1, $s' n:=41 "s=it's" :to-text

check "param with a prefix of the root element" 0 '3' \
      $OUTPUT/ns.xml :select3 'sum($p:v)' p:v:='(1,2)' :to-text

check "param with an undeclared prefix" 1 'xmq: the prefix of the parameter q:v is not declared on the root element' \
      $OUTPUT/doc.xml :select3 '1' q:v:=1 :to-text

check "param that is not an expression" 1 'XPath error : XPST0003 the value of the variable $v: no alternative of ExprSingle matches, found '"'"')'"'"'' \
      $OUTPUT/doc.xml :select3 '$v' v:=')' :to-text

echo 'b { c = 1 }' > $OUTPUT/param.xmq
echo '<bad' > $OUTPUT/bad.xml
echo 'a = (' > $OUTPUT/bad.xmq
check "a file as a parameter" 0 '<c>1</c>
true' \
      $OUTPUT/doc.xml :select3 '$x//c, doc("xmq-param:x") is $x' x@=$OUTPUT/param.xmq :to-xml

check "a file that is not xml as a parameter" 1 "$OUTPUT/bad.xml:2: parser error : Couldn't find end of Start Tag bad line 1

^
xmq: cannot read the file \"$OUTPUT/bad.xml\" of the parameter x" \
      $OUTPUT/doc.xml :select3 '$x' x@=$OUTPUT/bad.xml :to-xml

check "a file that is not xmq as a parameter" 1 "xmq: cannot read the file \"$OUTPUT/bad.xmq\" of the parameter x: $OUTPUT/bad.xmq:2:1: error: compound is not closed" \
      $OUTPUT/doc.xml :select3 '$x' x@=$OUTPUT/bad.xmq :to-xml

# The content of -i has no uri, a file has one.
check "the uri of the content of -i" 0 '0 true' \
      -i '<r/>' :select3 'count(document-uri(/)), base-uri() = static-base-uri() or empty(base-uri())' :to-text
check "the uri of a file" 0 'true' \
      $OUTPUT/doc.xml :select3 'ends-with(document-uri(/), "/test_cmd_010/doc.xml")' :to-text

check "syntax error" 1 'XPath error : XPST0003 expected EOF in input, found '"'"']'"'"'
//x ]
    ^' $OUTPUT/doc.xml :select3 '//x ]' :to-xml

check "syntax error on the second line" 1 'XPath error : XPST0003 expected EOF in input, found '"'"']'"'"'
  * ]
    ^' $OUTPUT/doc.xml :select3 '1 +
  * ]' :to-xml

check "help" 0 'Usage: xmq <input> :select3 <xpath> [NAME=VALUE|NAME:=VALUE|NAME@=FILE ...]
Select with an XPath 3.1 expression (select uses XPath 1.0), the context item is the
document. The result is copied like for :select, an atomic value becomes a text and adjacent
atomic values are separated by a space. Not finished: paths, sequences, arithmetic,
comparisons, ! || to, the atomic types, cast, castable, instance of, treat, the xs:
constructor functions, for, let, some, every and if work, with the F&O 3.1 functions on
sequences, strings (with regex), numbers, math, aggregates, QNames, nodes, dates, times and
durations, and format-number, format-integer and format-date/time (English).
Inline functions, function references, partial application, =>, maps, arrays, the lookup ?
and the map, array and higher order functions work. A map or an array in the result becomes
elements as when json is read (a map is _ with an element per key, an array _(A)), so
to-json prints it as json; a function is an error.
Parse-json, json-doc, json-to-xml, xml-to-json, serialize, doc, collection, unparsed-text,
parse-xml, the uri functions, the environment variables and random-number-generator work;
documents and texts are read from local files, the static base URI is the current
directory. Normalize-unicode works (NFC, NFD, NFKC and NFKD), the collations are codepoint,
html-ascii-case-insensitive and UCA (DUCET of UCA 15.1 with all its parameters, no
tailorings). Transform runs XSLT 3.0 stylesheets (not in the java version, which has no
xslt30); load-xquery-module gives "select3 does not implement ... yet". An xs:decimal has at
most 38 digits, years at most nine digits and seconds at most nine fraction digits. The
implicit timezone is the local timezone, set by the environment variable TZ.
The parameters follow the expression: NAME=VALUE binds $NAME to the string VALUE,
NAME:=VALUE to the XPath 3.1 expression VALUE and NAME@=FILE to the document in
FILE (xml, xmq, json...). NAME can have a prefix declared on the root element. The prefixes
declared on the root element are in scope, and its default namespace is the default element
namespace (see --default-element-namespace).
Examples:
  The titles of the books before 1960, the limit is a parameter.
    xmq books.xmq :select3 '\''//book[@year < $limit]/title/string()'\'' limit:=1960 :to-text
  The authors joined into one string.
    xmq books.xmq :select3 '\''string-join(//author, ", ")'\'' :to-text' :help select3

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 010 select3"
else
    exit 1
fi
