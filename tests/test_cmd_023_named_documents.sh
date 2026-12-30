#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The named documents of the command line: :parse --as=NAME keeps a document, :use NAME makes it
# current, and xmq:NAME refers to it as the stylesheet of :transform, in xsl:include, document() and
# doc(), and in --package=. The long command line with XSLT 3.0 packages (in xml and json), xsl:import,
# an ixml parse and doc() is skipped without xslt30 or ixml (see --features).

. "$(dirname "$0")/common.sh"

case "$1" in /*) PROG=$1 ;; *) PROG=$PWD/$1 ;; esac
OUTPUT=$2/test_cmd_023

if [ -z "$2" ] || [ -z "$1" ]
then
    echo "Usage: tests/test_cmd_023_named_documents.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

# ixml:data/csv comes from the library of the source tree, not from an installed library or a
# download (which also prints "fetching ..."), so the test is the same on every machine.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
export XMQ_LIBRARY="$ROOT/library"
export XMQ_INSTALLED_LIBRARY=
export XMQ_LIBRARY_URL="file://$ROOT/library/"
CSV=ixml:data/csv
# The java version does not find the grammars of the library by their names.
if [ "$(basename "$PROG")" = "xmqj" ]; then CSV="$ROOT/library/data/csv.ixml"; fi

mkdir -p "$OUTPUT"
cd "$OUTPUT" || exit 1

FAILED=0

# check NAME EXPECTED GOT
check()
{
    if [ "$3" != "$2" ]
    then
        printERROR "test cmd 023 named documents $1"
        diff <(echo "$2") <(echo "$3")
        FAILED=1
    fi
}

cat > cities.xml <<'END'
<cities><city name="Lund" county="Skåne"/><city name="Umeå" county="Västerbotten"/><city name="Kiruna" county="Norrbotten"/></cities>
END
cat > people.xml <<'END'
<table><tr><td>id</td><td>name</td><td>city</td></tr><tr><td>1</td><td>Alice</td><td>Lund</td></tr><tr><td>2</td><td>Bob</td><td>Umeå</td></tr></table>
END
cat > common1.xslq <<'END'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(name = header) { h1 = Cities }
}
END
cat > main1.xslq <<'END'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:include(href = xmq:common)
    xsl:output(omit-xml-declaration = yes)
    xsl:template(match = /)
    {
        r
        {
            xsl:call-template(name = header)
            xsl:for-each(select = "document('xmq:cities')//city") { c { xsl:value-of(select = @name) } }
            n { xsl:value-of(select = 'count(//td)') }
        }
    }
}
END

R1='<r><h1>Cities</h1><c>Lund</c><c>Umeå</c><c>Kiruna</c><n>9</n></r>'
check "stylesheet, include and document()" "$R1" \
      "$($PROG :parse common1.xslq --as=common :parse cities.xml --as=cities :parse main1.xslq --as=main :parse people.xml :transform xmq:main :to-xml 2>&1)"
check "file stylesheet with a named include" "$R1" \
      "$($PROG :parse common1.xslq --as=common :parse cities.xml --as=cities :parse people.xml :transform main1.xslq :to-xml 2>&1)"
check "the named stylesheet is not changed" "$($PROG main1.xslq :to-xmq 2>&1)" \
      "$($PROG :parse common1.xslq --as=common :parse cities.xml --as=cities :parse main1.xslq --as=main :parse people.xml \
         :transform xmq:main :use main :to-xmq 2>&1)"

# :use, and the commands change the current named document.
check "use" '<cities><city name="Lund" county="Skåne"/><city name="Kiruna" county="Norrbotten"/></cities>' \
      "$($PROG :parse cities.xml --as=c :parse people.xml :use c :delete '//city[2]' :to-xml 2>&1)"
check "use after select" '<city name="Lund" county="Skåne"/>' \
      "$($PROG :parse cities.xml --as=c :select '//city[1]' :parse people.xml :use c :to-xml 2>&1)"

# Errors.
check "duplicate name" "xmq: there is already a document named c
rc=1" "$($PROG :parse cities.xml --as=c :parse people.xml --as=c :to-xml 2>&1; echo rc=$?)"
check "unknown use" "xmq: there is no document named nope
rc=1" "$($PROG :parse cities.xml :use nope :to-xml 2>&1; echo rc=$?)"
check "unknown stylesheet" "xmq: there is no document named nope
rc=1" "$($PROG :parse cities.xml --as=c :transform xmq:nope :to-xml 2>&1; echo rc=$?)"
check "bad name" "xmq: the document name \"1c\" must start with a letter, followed by letters, digits, - and _
rc=1" "$($PROG :parse cities.xml --as=1c :to-xml 2>&1; echo rc=$?)"
check "lines" "xmq: --as cannot be used with --lines
rc=1" "$($PROG :parse people.xml --lines --as=c :to-xml 2>&1; echo rc=$?)"
check "unknown include" "xmq: there is no document named common
compilation error: file main1.xslq line 3 element include
xsl:include : unable to load xmq:common
xmq: the stylesheet xmq:main cannot be compiled
rc=1" "$($PROG :parse cities.xml --as=cities :parse main1.xslq --as=main :parse people.xml :transform xmq:main :to-xml 2>&1; echo rc=$?)"

case " $($PROG --features) " in
    *" xslt30 "*" ixml "*|*" ixml "*" xslt30 "*) ;;
    *)
        if [ "$FAILED" = "1" ]; then exit 1; fi
        printOK "$0 (no xslt30 or ixml)"
        exit 0
        ;;
esac

# The long command line: two packages (xml, and json made from xmq) where one uses the other and
# overrides its variable, an included and an imported module, a lookup document read with doc(),
# and csv data parsed with ixml. The result is the same as with files.
printf 'id,name,city\n1,Alice,Lund\n2,Bob,Umeå\n3,Cecilia,Kiruna\n' > people.csv
cat > greet.xml <<'END'
<xsl:package name="urn:greet" package-version="1.2" version="3.0"
    xmlns:xsl="http://www.w3.org/1999/XSL/Transform" xmlns:g="urn:greet">
  <xsl:variable name="g:mark" select="'!'" visibility="public"/>
  <xsl:function name="g:hello" visibility="public">
    <xsl:param name="who"/>
    <xsl:sequence select="'Hello ' || $who || $g:mark"/>
  </xsl:function>
</xsl:package>
END
cat > format.xslq <<'END'
xsl:package(name = urn:format package-version = 2.0 version = 3.0
            xmlns:xsl = http://www.w3.org/1999/XSL/Transform
            xmlns:g = urn:greet xmlns:f = urn:format)
{
    xsl:use-package(name = urn:greet package-version = 1.*)
    {
        xsl:override { xsl:variable(name = g:mark select = "'.'" visibility = public) }
    }
    xsl:function(name = f:line visibility = public)
    {
        xsl:param(name = who)
        xsl:param(name = county)
        xsl:sequence(select = "g:hello($who) || ' (' || $county || ')'")
    }
}
END
$PROG format.xslq :to-json > format.json
cat > common.xslq <<'END'
xsl:stylesheet(version = 3.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(name = header) { h1 = People }
}
END
cat > lib.xslq <<'END'
xsl:stylesheet(version = 3.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(match = tr) { skipped }
}
END
cat > main.xslq <<'END'
xsl:stylesheet(version = 3.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform
               xmlns:f = urn:format exclude-result-prefixes = f)
{
    xsl:import(href = xmq:lib)
    xsl:include(href = xmq:common)
    xsl:use-package(name = urn:format package-version = 2)
    xsl:output(omit-xml-declaration = yes)
    xsl:param(name = cities select = "doc('xmq:cities')")
    xsl:template(match = /) { html { xsl:call-template(name = header) ul { xsl:apply-templates(select = 'table/tr') } } }
    xsl:template(match = 'tr[position() > 1]')
    {
        li { xsl:value-of(select = "f:line(td[2], $cities//city[@name = current()/td[3]]/@county)") }
    }
    xsl:template(match = 'tr[1]') { xsl:apply-imports }
}
END
R3='<html><h1>People</h1><ul><skipped/><li>Hello Alice. (Skåne)</li><li>Hello Bob. (Västerbotten)</li><li>Hello Cecilia. (Norrbotten)</li></ul></html>'
check "packages, include, import and doc()" "$R3" \
      "$($PROG :parse greet.xml   --as=greet \
               :parse format.json --as=format \
               :parse common.xslq --as=common \
               :parse lib.xslq    --as=lib \
               :parse cities.xml  --as=cities \
               :parse main.xslq   --as=main \
               :parse people.csv  --ixml=$CSV --as=people \
               :use people \
               :transform --package=xmq:greet --package=xmq:format xmq:main \
               :to-xml 2>&1)"
check "unknown package" "xmq: there is no document named nope
rc=1" "$($PROG :parse cities.xml --as=cities :parse people.csv --ixml=$CSV :transform --package=xmq:nope main.xslq :to-xml 2>&1; echo rc=$?)"
check "not a package" "xmq: xmq:cities is not an xsl:package
rc=1" "$($PROG :parse cities.xml --as=cities :parse people.csv --ixml=$CSV :transform --package=xmq:cities main.xslq :to-xml 2>&1; echo rc=$?)"
check "missing doc()" "FODC0002" \
      "$($PROG :parse greet.xml --as=greet :parse format.json --as=format :parse common.xslq --as=common :parse lib.xslq --as=lib \
         :parse people.csv --ixml=$CSV :transform --package=xmq:greet --package=xmq:format main.xslq :to-xml 2>&1 | grep -o FODC0002)"

if [ "$FAILED" = "1" ]; then exit 1; fi

printOK "$0"
