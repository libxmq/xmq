#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The files and environment variables that stylesheets, XPath 3.1 expressions and schemas can use: nothing
# without --permit-reading-files, --permit-writing-files and --permit-env-var, except the files named on the
# command line and, for include and import, those beside the stylesheet or schema. Tried are links, .., a
# directory whose name begins like a permitted one, new files, /dev/stdin and named documents, for XSLT 1.0,
# XSLT 3.0, :select3 and :validate. The commands and what they print are compared with
# tests/test_cmd_028_permissions.expected, the same for xmq and xmqj. Update it with UPDATE=true after a
# look at the changes. Skipped when a part is excluded from the build.

. "$(dirname "$0")/common.sh"

case "$1" in /*) PROG=$1 ;; *) PROG=$PWD/$1 ;; esac
OUTPUT=$2/test_cmd_028

if [ -z "$2" ] || [ -z "$1" ]
then
    echo "Usage: tests/test_cmd_028_permissions.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

EXPECTED=$(cd "$(dirname "$0")" && pwd)/test_cmd_028_permissions.expected
FEATURES=$("$PROG" --features) || exit 1
for f in xslt xsd xpath31 xslt30
do
    case " $FEATURES " in
        *" $f "*) ;;
        *) printOK "$0 (no $f)"; exit 0 ;;
    esac
done

rm -rf "$OUTPUT"
mkdir -p "$OUTPUT/a/sub" "$OUTPUT/a/ok" "$OUTPUT/a/okay" "$OUTPUT/b" "$OUTPUT/out"
T=$(cd "$OUTPUT" && pwd -P)

cases()
{
cd "$T/a" || exit 1
echo '<s>hello</s>' > ok/d.xml; cp ok/d.xml d.xml; cp ok/d.xml okay/d.xml; cp ok/d.xml ../b/d.xml; ln -s ../../b/d.xml ok/link.xml; ln -s ../b okdirlink; ln -s ../../b/new.xml ok/dangling.xml; echo '<a/>' > in.xml
ss() { echo "<xsl:stylesheet version=\"$1\" xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\">$2</xsl:stylesheet>"; }
for v in 1.0 3.0; do
ss $v '<xsl:param name="f"/><xsl:template match="/"><r><xsl:value-of select="document($f)"/></r></xsl:template>' > doc$v.xsl
ss $v '<xsl:include href="inc.xsl"/>' > beside$v.xsl; ss $v '<xsl:include href="sub/inc.xsl"/>' > below$v.xsl; ss $v '<xsl:import href="../b/inc.xsl"/>' > up$v.xsl
ss $v '<xsl:template match="/"><r><xsl:value-of select="count(document(&quot;&quot;)//*)"/></r></xsl:template>' > self$v.xsl; done
ss 1.0 '<xsl:template match="/"><i n="{count(document(&quot;&quot;)//*)}"/></xsl:template>' > inc.xsl; cp inc.xsl sub; cp inc.xsl ../b
ss 1.1 '<xsl:param name="f"/><xsl:template match="/"><xsl:document href="{$f}"><w/></xsl:document><r/></xsl:template>' > w1.1.xsl
ss 3.0 '<xsl:param name="f"/><xsl:template match="/"><r/><xsl:result-document href="{$f}"><w/></xsl:result-document></xsl:template>' > w3.0.xsl
R() { echo "\$ $*" | sed "s|$T|T|g"; "$PROG" "$@" > ../o 2>&1; echo "rc=$?" >> ../o; sed "s|$T|T|g" ../o; }
for v in 1.0 3.0; do for f in ok/d.xml d.xml in.xml okay/d.xml ok/link.xml ok/../d.xml ok/nope.xml okdirlink/d.xml; do R in.xml :transform doc$v.xsl f=$f :to-xml; R --permit-reading-files=ok in.xml :transform doc$v.xsl f=$f :to-xml; done
for s in beside below up self; do R in.xml :transform $s$v.xsl :to-xml; done; R in.xml --permit-reading-files=sub:../b :transform below$v.xsl :to-xml;  R --permit-reading-files=/nope:$T/b in.xml :transform up$v.xsl :to-xml
R :parse in.xml --as=q :transform beside$v.xsl :to-xml; R :parse in.xml --as=q :transform doc$v.xsl f=d.xml :to-xml;  R :parse in.xml --as=q :transform doc$v.xsl f=xmq:q :to-xml
R in.xml --permit-reading-files=/ :transform doc$v.xsl f=d.xml :to-xml; R in.xml :transform doc$v.xsl f=d.xml :to-xml --permit-reading-files=. ; done
R in.xml :transform /dev/stdin :to-xml < beside1.0.xsl
for v in 1.1 3.0; do for f in ../out/x.xml ../outx/x.xml; do R in.xml :transform w$v.xsl f=$f :to-xml; R --permit-writing-files=../out in.xml :transform w$v.xsl f=$f :to-xml; ls ../out ../outx 2> /dev/null; rm -f ../out/x.xml ../outx/x.xml; done; done
R in.xml --permit-writing-files=ok :transform w1.1.xsl f=ok/dangling.xml :to-xml; ls ../b
R in.xml :transform w3.0.xsl --output-dir=../newdir f=k/x.xml :to-xml; ls ../newdir/k 2> /dev/null; R in.xml :transform w3.0.xsl --output-dir=../newdir f=../x.xml :to-xml
for e in "doc('d.xml')" "doc('in.xml')" "unparsed-text('d.xml')" "unparsed-text-available('d.xml')" "unparsed-text-lines('d.xml')" "doc-available('d.xml')" "json-doc('d.xml')" "transform(map{'stylesheet-location':'beside3.0.xsl','source-node':/})?output" "doc('ok/d.xml')"; do R in.xml :select3 "$e" :to-xml;  R in.xml --permit-reading-files=. :select3 "$e" :to-xml; done
export FOO=1 BAR=2; R in.xml :select3 "environment-variable('FOO')" :to-text; R --permit-env-var=X,BAR,FOO in.xml :select3 "environment-variable('FOO'), available-environment-variables()" :to-text;  R --permit-env-var= in.xml :select3 "count(available-environment-variables())" :to-text
x() { echo "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\">$1</xs:schema>"; }
x '<xs:element name="a"/>' > e.xsd; cp e.xsd sub; x '<xs:include schemaLocation="e.xsd"/>' > i.xsd; x '<xs:include schemaLocation="sub/e.xsd"/>' > j.xsd; x '<xs:element name="z"/>' > z.xsd
echo '<a xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xsi:noNamespaceSchemaLocation="sub/e.xsd"/>' > xsi.xml; sed 's|sub/e|http://q/e|' xsi.xml > xsih.xml; sed 's|sub/e|z|' xsi.xml > xsiz.xml
for s in i j; do R in.xml :validate $s.xsd :to-xml; R --permit-reading-files=sub in.xml :validate $s.xsd :to-xml; done; for d in xsi xsih xsiz; do R $d.xml :validate z.xsd :to-xml;  R $d.xml --permit-reading-files=. :validate z.xsd :to-xml; R $d.xml :validate e.xsd :to-xml; done
echo '<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema" targetNamespace="urn:b"><xs:element name="a"/></xs:schema>' > sub/b.xsd
x '<xs:import namespace="urn:b" schemaLocation="sub/b.xsd"/><xs:element name="z"/>' > imp.xsd
echo '<a xmlns="urn:b" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xsi:schemaLocation="urn:b sub/b.xsd"/>' > xb.xml; sed 's|sub/b|sub/nope|' xb.xml > xn.xml
for d in xb xn; do R $d.xml :validate z.xsd :to-xml; R --permit-reading-files=sub $d.xml :validate z.xsd :to-xml; R $d.xml :validate --silent z.xsd; done
R xb.xml :validate imp.xsd :to-xml; R --permit-reading-files=sub xb.xml :validate imp.xsd :to-xml
echo hej > ok/t.txt
ss 3.0 '<xsl:variable name="v" static="yes" select="unparsed-text(&quot;ok/t.txt&quot;)"/><xsl:template match="/"><r t="{$v}"/></xsl:template>' > st.xsl
ss 3.0 '<xsl:variable name="v" static="yes" select="environment-variable(&quot;FOO&quot;)"/><xsl:template match="/"><r t="{$v}"/></xsl:template>' > se.xsl
ss 3.0 '<xsl:template match="/"><r><xsl:source-document href="ok/d.xml"><xsl:copy-of select="."/></xsl:source-document></r></xsl:template>' > sd.xsl
ss 3.0 '<xsl:template match="/"><r><xsl:merge><xsl:merge-source for-each-source="&quot;ok/d.xml&quot;" select="s"><xsl:merge-key select="."/></xsl:merge-source><xsl:merge-action><xsl:copy-of select="current-merge-group()"/></xsl:merge-action></xsl:merge></r></xsl:template>' > ms.xsl
ss 3.0 '<xsl:template match="/"><r><xsl:evaluate xpath="&quot;doc(&apos;ok/d.xml&apos;)&quot;"/></r></xsl:template>' > ev.xsl
ss 3.0 '<xsl:template match="/"><r><xsl:copy-of select="transform(map{&quot;stylesheet-location&quot;:&quot;sd.xsl&quot;,&quot;source-node&quot;:/})?output"/></r></xsl:template>' > tr.xsl
for f in st se sd ms ev tr; do R in.xml :transform $f.xsl :to-xml; R --permit-reading-files=. --permit-env-var=FOO in.xml :transform $f.xsl :to-xml; R :parse in.xml --as=q :transform $f.xsl :to-xml; done
}

(cases) > "$T/got.txt" 2>&1
if [ "$UPDATE" = "true" ]; then cp "$T/got.txt" "$EXPECTED"; fi
if diff "$EXPECTED" "$T/got.txt"
then
    printOK "$0"
else
    printERROR "$0"
    exit 1
fi
