#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# :transform with a stylesheet of version 2.0 or later uses the XSLT 3.0 engine (xslt30):
# the parameters, the messages, the errors and the output methods of the command line. The
# engine itself is tested by test_xslt30_static.sh and test_xslt30.sh. Built without the engine
# (xslt30 is not one of the --features) the stylesheet must be refused.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_020

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_020_xslt30.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED GOT
check()
{
    if [ "$3" != "$2" ]
    then
        printERROR "test cmd 020 xslt30 $1"
        diff <(echo "$2") <(echo "$3")
        FAILED=1
    fi
}

# The messages without the directory of the stylesheet.
run()
{
    $PROG "$@" 2>&1 | sed 's|file:[^ ]*/test_cmd_020/||'
}

echo '<r><a>1</a><a>2</a></r>' > $OUTPUT/in.xml
X='xmlns:xsl = http://www.w3.org/1999/XSL/Transform'

cat > $OUTPUT/a.xslq <<END
xsl:stylesheet(version = 3.0 $X)
{
    xsl:param(name = who select = "'world'")
    xsl:param(name = n select = 2)
    xsl:template(match = /)
    {
        out(who = '{\$who}') {
            xsl:for-each(select = '1 to \$n') { i { xsl:value-of(select = '.*2') } }
            xsl:value-of(select = '//a' separator = ', ')
            xsl:text = &#10;
            xsl:value-of(select = "'<b>'" disable-output-escaping = yes)
            '<'
        }
    }
}
END

case " $($PROG --features) " in
    *" xslt30 "*) ;;
    *)
        GOT=$($PROG $OUTPUT/in.xml :transform $OUTPUT/a.xslq :to-xml 2>&1)
        RC=$?
        case "$GOT" in *xslt30*) ;; *) check refused "a refusal" "$GOT" ;; esac
        [ $RC = 0 ] && check "refused exit code" 1 $RC
        if [ "$FAILED" = "1" ]; then exit 1; fi
        printOK "$0 (no xslt30, refused)"
        exit 0
        ;;
esac

check params '<out who="it&apos;s"><i>2</i><i>4</i><i>6</i>1, 2
<b>&lt;</out>' "$(run $OUTPUT/in.xml :transform $OUTPUT/a.xslq who="it's" n:=1+2 :to-xml | sed "s/it's/it\&apos;s/")"

cat > $OUTPUT/include.xslq <<END
xsl:stylesheet(version = 2.0 $X)
{
    xsl:include(href = a.xslq)
    xsl:template(match = /r priority = 2)
    xsl:output(method = xml)
}
END
check include '<out who="world"><i>2</i><i>4</i>1, 2
<b>&lt;</out>' "$(run $OUTPUT/in.xml :transform $OUTPUT/include.xslq :to-xml)"

# The version decides the engine.
cat > $OUTPUT/version.xslq <<END
xsl:stylesheet(version = VERSION $X)
{
    xsl:template(match = /) { v { xsl:value-of(select = "system-property('xsl:version')") } }
}
END
for v in 1.0 1.1 2.0 3.0
do
    sed "s/VERSION/$v/" $OUTPUT/version.xslq > $OUTPUT/v$v.xslq
    case $v in 1*) WANT=1.0 ;; *) WANT=3.0 ;; esac
    check "version $v" "<v>$WANT</v>" "$(run $OUTPUT/in.xml :transform $OUTPUT/v$v.xslq :to-xml)"
done

# Errors and messages.
printf 'xsl:stylesheet(version=3.0 %s){xsl:template(match=/){xsl:iff}}' "$X" > $OUTPUT/static.xslq
check static "static.xslq:1: error XTSE0010: there is no xsl:iff in XSLT 3.0, in xsl:template
xmq: bad argument \"$OUTPUT/static.xslq\" for command \"transform\"" "$(run $OUTPUT/in.xml :transform $OUTPUT/static.xslq :to-xml)"
printf 'xsl:stylesheet(version=3.0 %s){xsl:template(match=/){xsl:message{ m{"hello"} } xsl:sequence(select="1 div 0")}}' "$X" > $OUTPUT/dynamic.xslq
check dynamic '<m>hello</m>
dynamic.xslq:1: error FOAR0001: division by zero' "$(run $OUTPUT/in.xml :transform $OUTPUT/dynamic.xslq :to-xml)"
$PROG $OUTPUT/in.xml :transform $OUTPUT/dynamic.xslq :to-xml > /dev/null 2>&1
check "dynamic exit code" 1 $?

# A document as a parameter is read as xmq reads any input, and needs no permission.
printf 'o { i = 1 i = 2 }' > "$OUTPUT/o'\".xmq"
printf 'o {' > $OUTPUT/bad.xmq
for v in 1.0 3.0
do
    printf 'xsl:stylesheet(version=%s %s){xsl:param(name=d) xsl:template(match=/){n{xsl:value-of(select="count($d//i)")}}}' $v "$X" > $OUTPUT/param.xslq
    check "param document $v" '<n>2</n>' "$(run $OUTPUT/in.xml :transform $OUTPUT/param.xslq d@="$OUTPUT/o'\".xmq" :to-xml)"
    GOT=$(run $OUTPUT/in.xml :transform $OUTPUT/param.xslq d@=$OUTPUT/bad.xmq :to-xml)
    check "bad param document $v" "xmq: cannot read the file \"$OUTPUT/bad.xmq\" of the parameter d: $OUTPUT/bad.xmq:1:3: error: body is not closed" "${GOT%%
*}"
done

# A map is not a tree, the result is its text.
printf 'xsl:stylesheet(version=3.0 %s){xsl:output(method=json) xsl:template(match=/){xsl:sequence(select="map{%sa%s: array{//a!number()}}")}}' "$X" "'" "'" > $OUTPUT/json.xslq
check json '{"a":[1,2]}' "$(run $OUTPUT/in.xml :transform $OUTPUT/json.xslq :to-text)"

if [ "$FAILED" = "1" ]; then exit 1; fi

printOK "$0"
