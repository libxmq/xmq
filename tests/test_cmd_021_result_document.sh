#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The files that xsl:result-document of XSLT 3.0 writes: where they are written (the current
# directory or --output-dir), that the directories are made, the encodings, parameter documents, and
# that nothing is written when the transform fails. How the results are made and serialized is tested
# by test_xslt30_static.sh and test_xslt30.sh. Without the engine (see --features) only the
# refusal of --output-dir for a stylesheet of version 1.0 is tested.

. "$(dirname "$0")/common.sh"

case "$1" in /*) PROG=$1 ;; *) PROG=$PWD/$1 ;; esac
OUTPUT=$2/test_cmd_021

if [ -z "$2" ] || [ -z "$1" ]
then
    echo "Usage: tests/test_cmd_021_result_document.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p "$OUTPUT"
cd "$OUTPUT" || exit 1
# Of an earlier run.
for d in here there deep
do
    [ -d "$d" ] && find "./$d" -type f -delete && find "./$d" -depth -type d -delete
done
mkdir -p here

FAILED=0

# check NAME EXPECTED GOT
check()
{
    if [ "$3" != "$2" ]
    then
        printERROR "test cmd 021 result-document $1"
        diff <(echo "$2") <(echo "$3")
        FAILED=1
    fi
}

X='xmlns:xsl = http://www.w3.org/1999/XSL/Transform'
echo '<r><p id="a">Alfa å</p><p id="b c">Beta</p></r>' > in.xml

printf 'xsl:stylesheet(version=1.0 %s){xsl:template(match=/){v}}' "$X" > old.xslq
check "old version" "xmq: --output-dir needs a stylesheet of version 2.0 or later
rc=1" "$($PROG in.xml :transform --output-dir=there old.xslq :to-xml 2>&1; echo rc=$?)"

case " $($PROG --features) " in
    *" xslt30 "*) ;;
    *)
        if [ "$FAILED" = "1" ]; then exit 1; fi
        printOK "$0 (no xslt30)"
        exit 0
        ;;
esac

# The files below the directory with their contents.
files()
{
    (cd "$1" && find . -type f | LC_ALL=C sort | while read -r f; do echo "$f: $(cat "$f")"; done)
}

cat > split.xslq <<END
xsl:stylesheet(version = 3.0 $X)
{
    xsl:output(omit-xml-declaration = yes)
    xsl:template(match = /)
    {
        index
        {
            xsl:for-each(select = r/p)
            {
                a(href = '{@id}.xml')
                xsl:result-document(href = 'sub/{@id}.xml') { p { xsl:value-of(select = .) } }
            }
            xsl:result-document(href = ../up.txt method = text) { xsl:text = up }
        }
    }
}
END
WANT='./sub/a.xml: <p>Alfa å</p>
./sub/b c.xml: <p>Beta</p>'
INDEX='<index><a href="a.xml"/><a href="b c.xml"/></index>'
check "current directory" "$INDEX" "$(cd here; $PROG --permit-writing-files=.. ../in.xml :transform ../split.xslq :to-xml 2>&1)"
check "current directory files" "$WANT" "$(files here)"
check "outside the directory" up "$(cat up.txt)"
check "output-dir" "$INDEX" "$($PROG --permit-writing-files=there in.xml :transform split.xslq --output-dir=there/x :to-xml 2>&1)"
check "output-dir files" "./up.txt: up
$(echo "$WANT" | sed 's|\./|./x/|')" "$(files there)"
check "absolute output-dir" "$INDEX" "$($PROG --permit-writing-files=deep in.xml :transform "--output-dir=$PWD/deep/å x/" split.xslq :to-xml 2>&1)"
check "absolute output-dir files" "$WANT" "$(files "deep/å x")"

# Nothing is written when there is an error after a result, or when one cannot be serialized or written.
# fails NAME MESSAGE STYLESHEET_BODY
fails()
{
    printf 'xsl:stylesheet(version=3.0 %s){xsl:template(match=/){xsl:result-document(href=first.xml){a} %s}}' "$X" "$3" > fail.xslq
    check "$1" "$2" "$($PROG in.xml :transform --output-dir=none fail.xslq :to-xml 2>&1 | sed 's|file:[^ ]*/test_cmd_021/||')"
    if [ -e none ]; then check "$1 files" "nothing" "$(files none)"; fi
}
fails "error after a result" "fail.xslq:1: error FOER0000: fn:error was called" 'xsl:value-of(select="error()")'
fails "result that cannot be serialized" "fail.xslq:1: error SESU0007: the encoding nope is not supported" \
      'xsl:result-document(href=b.xml encoding=nope){b}'
fails "not a file" "error: cannot write https://a.b/c.xml, it is not the uri of a file" "xsl:result-document(href='https://a.b/c.xml'){b}"

# A file that cannot be written.
printf 'xsl:stylesheet(version=3.0 %s){xsl:template(match=/){xsl:result-document(href=in.xml/x.xml){b}}}' "$X" > bad.xslq
check "cannot write" "error: cannot write $PWD/in.xml/x.xml: Not a directory" \
      "$($PROG --permit-writing-files=. in.xml :transform bad.xslq :to-xml 2>&1)"

# Encodings, and the serialization parameters of a document next to the stylesheet.
cat > params.xml <<END
<o:serialization-parameters xmlns:o="http://www.w3.org/2010/xslt-xquery-serialization" xmlns:n="urn:n">
  <o:omit-xml-declaration value="yes"/><o:cdata-section-elements value="n:c"/>
  <o:use-character-maps><o:character-map character="x" map-string="[X]"/></o:use-character-maps>
</o:serialization-parameters>
END
cat > encode.xslq <<END
xsl:stylesheet(version = 3.0 $X xmlns:m = urn:n exclude-result-prefixes = '#all')
{
    xsl:template(match = /)
    {
        xsl:result-document(href = latin.txt method = text encoding = iso-8859-1) { xsl:text = å }
        xsl:result-document(href = utf16.txt method = text encoding = utf-16) { xsl:text = å𝄞 }
        xsl:result-document(href = utf16be.txt method = text encoding = utf-16be) { xsl:text = å }
        xsl:result-document(href = bom.txt method = text byte-order-mark = yes) { xsl:text = å }
        xsl:result-document(href = params.out parameter-document = params.xml) { m:c = 'x<' b = x }
        xsl:result-document(href = ignored.out parameter-document = missing.xml omit-xml-declaration = yes) { b = x }
    }
}
END
check "encodings" "" "$($PROG --permit-reading-files=. in.xml :transform encode.xslq --output-dir=here/e 2>&1 | tr -d ' \n')"
for c in "latin.txt e5" "utf16.txt fffee50034d81edd" "utf16be.txt 00e5" "bom.txt efbbbfc3a5"
do
    set -- $c
    check "encoding $1" "$2" "$(od -An -v -tx1 "here/e/$1" | tr -d ' \n')"
done
check "missing parameter document" "<b>x</b>" "$(cat here/e/ignored.out)"
check "parameter document" '<m:c xmlns:m="urn:n"><![CDATA[x<]]></m:c><b>[X]</b>' "$(cat here/e/params.out)"

# An xsl:result-document without href is the principal result.
printf 'xsl:stylesheet(version=3.0 %s){xsl:template(match=/){xsl:result-document(method=text){xsl:text=hi}}}' "$X" > principal.xslq
check "principal result" "hi" "$($PROG in.xml :transform principal.xslq :to-text 2>&1)"

# The same document cannot be read and written.
printf 'xsl:stylesheet(version=3.0 %s){xsl:template(match=/){xsl:result-document(href=params.xml){xsl:copy-of(select="doc(%sparams.xml%s)/*/*[1]")}}}' "$X" "'" "'" > both.xslq
check "read and written" "XTDE1500" "$($PROG --permit-reading-files=. in.xml :transform both.xslq :to-xml 2>&1 | grep -o XTDE1500)"

if [ "$FAILED" = "1" ]; then exit 1; fi

printOK "$0"
