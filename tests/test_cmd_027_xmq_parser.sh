#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Namespaces, processing instructions, the implicit root, line numbers, comments and whitespace
# of xmq, the entity values of xml, and surrogate pairs in yaml. Run by both the C (make test)
# and the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_027

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_027_xmq_parser.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check INPUT EXPECTED ARGS, the input is the format of printf.
check()
{
    IN=$1
    EXPECTED=$2
    shift 2
    GOT=$(printf "$IN" | $PROG "$@" 2>&1)
    if [ "$GOT" != "$EXPECTED" ]
    then
        printERROR "test cmd 027 xmq parser $@ of $IN"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

xml()  { check "$1" "$2" --xmq - :to-xml; }
root() { check "$1" "$2" --root=list "$3" - :to-xml; }

# A default namespace is only for the element and what is inside it.
check 'r { a(xmlns=urn:x) = 1 b = 2 }' '<a xmlns="urn:x">1</a>' --xmq - :select '//*[namespace-uri()="urn:x"]' :to-xml
# A prefix can be declared again, also after an attribute that uses it.
xml 'r(xmlns:q = urn:q) { a(xmlns:q = urn:other) { q:x } q:y }' '<r xmlns:q="urn:q"><a xmlns:q="urn:other"><q:x/></a><q:y/></r>'
xml 'r(q:z=1 xmlns:q=urn:u) { q:a(q:x=1 xmlns:q=urn:v) q:b(xmlns:q) }' '<r xmlns:q="urn:u" q:z="1"><q:a xmlns:q="urn:v" q:x="1"/><q:b/></r>'

# The compound value of a pi and of a doctype.
xml "r { &apos; ?pi = ( 'a' ) x = 1 }" '<r>&apos;<?pi a?><x>1</x></r>'
xml "?pi = ( 'a' &#10; &amp; 'b' )" $'<?pi a\n&amp;b?>'
xml "?pi = &#10;" $'<?pi \n?>'
xml "!DOCTYPE = ( 'html' ) a" $'<!DOCTYPE html>\n<a/>'

# The implicit root: the comments, pis and the doctype before the first element are outside.
root '// c\na = 1 b = 2' $'<!--c-->\n<list><a>1</a><b>2</b></list>' --xmq
root "'x' a = 1 &nbsp;" '<list>x<a>1</a>&nbsp;</list>' --xmq
root "'hello'" '<list>hello</list>' --xmq
root '?p=1 !DOCTYPE=list a // d' $'<?p 1?>\n<!DOCTYPE list>\n<list><a/><!--d--></list>' --xmq
root '// c\nlist { x = 1 }' $'<!--c-->\n<list><x>1</x></list>' --xmq
root '// c\n<x><y/></x> z' $'<!--c-->\n<list><x><y/></x><z/></list>' --xmq
root '{"!DOCTYPE":"list","a":1}' $'<!DOCTYPE list>\n<list><_><a>1</a></_></list>' --json
root 'a: 1\n' '<list><_><a>1</a></_></list>' --yaml
root 'a<b' '<list>a&lt;b</list>' --text
root '="t"\n/a/b="1"\n' '<list>t<a><b>1</b></a></list>' --clines

# The final newlines of a comment, and whitespace with tabs.
check '/* a\n\n*/\na = 1' $'/* a\n\n */\na = 1' --xmq - :to-xmq
check 'r { /* a\n     b\n\n   */ }' $'r {\n    /* a\n       b\n\n     */\n}' --xmq - :to-xmq
check '/* a\n\n\n*/' '/*a*/**/**/' --xmq - :to-xmq --compact
check "a(b = ( '  ' &#9; ))" "a(b=('  '&#9;))" --xmq - :to-xmq --compact
check "a(b = ( '  ' &#9; ))" $'a(b = ( \'  \'\n        &#9; ))' --xmq - :to-xmq

# The line of an error in xmq, also inside embedded xml.
XSL='xsl:stylesheet(version=1.0 xmlns:xsl=http://www.w3.org/1999/XSL/Transform)\n{\n'
printf "$XSL"'\n    xsl:foo\n}' > $OUTPUT/line.xslq
printf "$XSL"'\n    <xsl:bar\n        xmlns:xsl="http://www.w3.org/1999/XSL/Transform"/>\n}' > $OUTPUT/embedded.xslq
check '<a/>' "compilation error: file $OUTPUT/line.xslq line 4 element foo
xsltParseStylesheetTop: unknown foo element
xmq: bad argument \"$OUTPUT/line.xslq\" for command \"transform\"" - :transform $OUTPUT/line.xslq
check '<a/>' "compilation error: file $OUTPUT/embedded.xslq line 5 element bar
xsltParseStylesheetTop: unknown bar element
xmq: bad argument \"$OUTPUT/embedded.xslq\" for command \"transform\"" - :transform $OUTPUT/embedded.xslq

# Surrogate pairs in yaml, a lone one is U+FFFD.
check 'a: "\\ud83d\\ude00"\n' '<a>😀</a>' --yaml - :to-xml
check 'a: "\\ude00x\\ud83d"\n' $'<a>\xef\xbf\xbdx\xef\xbf\xbd</a>' --yaml - :to-xml

# The entity values, the messages are those of libxml2 2.16.
entity()
{
    DECL="<!ENTITY a \"$1\">"
    MARK=$(printf '%*s' $((${#DECL}-2)) '')
    printf '%s\n' '<!DOCTYPE r [ <!ENTITY % p "PP">' "$DECL" ']>' '<r/>' > $OUTPUT/entity.xml
    GOT=$($PROG $OUTPUT/entity.xml :to-xml 2>&1 | head -3)
    EXPECTED="$OUTPUT/entity.xml:2: parser $2
$DECL
$MARK^"
    if [ "$GOT" != "$EXPECTED" ]
    then
        printERROR "test cmd 027 xmq parser entity value $1"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}
entity 'x&#q;y' 'error : CharRef: invalid decimal value'
entity '&#xg;' 'error : CharRef: invalid hexadecimal value'
entity '&#0;' 'error : xmlParseStringCharRef: invalid xmlChar value 0'
entity '&#2000000;' 'error : xmlParseStringCharRef: character reference out of bounds'
entity 'x%p;y' 'error : PEReferences forbidden in internal subset'
entity '100%' 'error : xmlParseStringPEReference: no name'
entity '%p' "error : EntityRef: expecting ';'"
entity '%q;' "warning : Entity 'q' not defined"
entity 'a&b' "error : EntityValue: '&' forbidden except for entities references"

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 027 xmq parser"
else
    exit 1
fi
