#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The packages of xsl:use-package (XSLT 3.0) given with --package=FILE or --package=DIR: a package
# can be written in xml, xmq or json, the version is chosen from the given packages, a directory
# gives all packages in it, and the option can be written before or after the stylesheet. How
# packages are bound is tested by test_xslt30_static.sh and test_xslt30.sh. The java version does
# not have the engine, there only the refusal of --package is tested.

. "$(dirname "$0")/common.sh"

case "$1" in /*) PROG=$1 ;; *) PROG=$PWD/$1 ;; esac
OUTPUT=$2/test_cmd_022

if [ -z "$2" ] || [ -z "$1" ]
then
    echo "Usage: tests/test_cmd_022_packages.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p "$OUTPUT"
cd "$OUTPUT" || exit 1
# Of an earlier run.
for d in dir mixed
do
    [ -d "$d" ] && find "./$d" -type f -delete && find "./$d" -depth -type d -delete
done
mkdir -p dir mixed

FAILED=0

# check NAME EXPECTED GOT
check()
{
    if [ "$3" != "$2" ]
    then
        printERROR "test cmd 022 packages $1"
        diff <(echo "$2") <(echo "$3")
        FAILED=1
    fi
}

X='xmlns:xsl = http://www.w3.org/1999/XSL/Transform'
echo '<a>World</a>' > in.xml

# A package of version VERSION that greets with GREETING.
package()
{
    cat <<END
<xsl:package name="urn:greet" package-version="$1" version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform" xmlns:g="urn:greet">
  <xsl:function name="g:hello" visibility="public"><xsl:param name="who"/><xsl:sequence select="'$2 ' || \$who || \$g:mark"/></xsl:function>
  <xsl:variable name="g:mark" select="'!'" visibility="public"/>
</xsl:package>
END
}
package 1.2 Hello > greet.xsl

printf 'xsl:stylesheet(version=1.0 %s){xsl:template(match=/){v}}' "$X" > old.xslq
check "old version" "xmq: --package needs a stylesheet of version 2.0 or later
rc=1" "$($PROG in.xml :transform --package=greet.xsl old.xslq :to-xml 2>&1; echo rc=$?)"
check "missing package" "xmq: nope.xsl: no such file or directory
rc=1" "$($PROG in.xml :transform --package=nope.xsl old.xslq :to-xml 2>&1; echo rc=$?)"

case " $($PROG --features) " in
    *" xslt30 "*) ;;
    *)
        if [ "$FAILED" = "1" ]; then exit 1; fi
        printOK "$0 (no xslt30)"
        exit 0
        ;;
esac

# The same package in xmq and json, converted by xmq itself.
$PROG greet.xsl :to-xmq > greet.xslq
$PROG greet.xsl :to-json > greet.json

cat > main.xslq <<END
xsl:stylesheet(version = 3.0 $X xmlns:g = urn:greet exclude-result-prefixes = g)
{
    xsl:output(omit-xml-declaration = yes)
    xsl:use-package(name = urn:greet package-version = 1.*)
    {
        xsl:override { xsl:variable(name = g:mark select = "'?'" visibility = public) }
    }
    xsl:template(match = /) { out { xsl:value-of(select = 'g:hello(string(/a))') } }
}
END
for p in greet.xsl greet.xslq greet.json
do
    check "package $p" "<out>Hello World?</out>" "$($PROG in.xml :transform --package=$p main.xslq :to-xml 2>&1)"
done
check "package after the stylesheet" "<out>Hello World?</out>" "$($PROG in.xml :transform main.xslq --package=greet.json :to-xml 2>&1)"
check "no package" "main.xslq:4: error XTSE3000: there is no package urn:greet with the version 1.*" \
      "$($PROG in.xml :transform main.xslq :to-xml 2>&1 | head -1 | sed 's|file:[^ ]*/test_cmd_022/||')"

# A directory with three versions in the three formats, and files that are not packages. The highest
# version that matches is used.
package 1.0 Hi > dir/a.xml
package 1.5 Hej | $PROG - :to-xmq > dir/b.xmq
package 2.0 Hallo | $PROG - :to-json > dir/c.json
echo '<not-a-package/>' > dir/d.xml
echo 'ignored' > dir/e.txt
check "directory" "<out>Hej World?</out>" "$($PROG in.xml :transform --package=dir main.xslq :to-xml 2>&1)"

# Two packages that use each other's names: a directory and a file together.
cat > mixed/upper.xslq <<END
xsl:package(name = urn:upper package-version = 1.0 version = 3.0 $X xmlns:g = urn:greet xmlns:u = urn:upper)
{
    xsl:use-package(name = urn:greet)
    xsl:function(name = u:shout visibility = public) { xsl:param(name = w) xsl:sequence(select = 'upper-case(g:hello(\$w))') }
}
END
cat > upper.xslq <<END
xsl:stylesheet(version = 3.0 $X xmlns:u = urn:upper exclude-result-prefixes = u)
{
    xsl:output(omit-xml-declaration = yes)
    xsl:use-package(name = urn:upper)
    xsl:template(match = /) { out { xsl:value-of(select = 'u:shout(string(/a))') } }
}
END
check "package that uses a package" "<out>HELLO WORLD!</out>" \
      "$($PROG in.xml :transform --package=mixed --package=greet.json upper.xslq :to-xml 2>&1)"

printf '<a/>' > notpackage.xml
check "not a package" "xmq: notpackage.xml is not an xsl:package" "$($PROG in.xml :transform --package=notpackage.xml main.xslq :to-xml 2>&1)"

if [ "$FAILED" = "1" ]; then exit 1; fi

printOK "$0"
