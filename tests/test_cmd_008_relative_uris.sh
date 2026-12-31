#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
# A relative uri in a stylesheet or a schema (xsl:import, xsl:include, document(),
# xs:include) is resolved against the stylesheet or schema file, not the current directory
# (XSLT 1.0 2.6.1 and 12.1, like libxslt). The files are in a subdirectory and xmq runs
# from another directory, and from the directory of the stylesheet.

. "$(dirname "$0")/common.sh"

PROG=$(realpath "$1")
OUTPUT=$2/test_cmd_008

if [ -z "$2" ] || [ -z "$1" ]
then
    echo "Usage: tests/test_cmd_008_relative_uris.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

rm -rf "$OUTPUT"
mkdir -p "$OUTPUT/d/inc" "$OUTPUT/elsewhere"
OUTPUT=$(realpath "$OUTPUT")
FAILED=0

printf 'x=1' > "$OUTPUT/in.xmq"
printf 'nav = hello\n' > "$OUTPUT/d/nav.xmq"
printf 'nav = deep\n' > "$OUTPUT/d/inc/nav.xmq"
# An import of an import is resolved against the imported file, so inc/nav.xmq.
cat > "$OUTPUT/d/inc/inc.xslq" <<'XSL'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:include(href = inc2.xslq)
    xsl:template(name = t) { imported = yes xsl:copy-of(select = "document('nav.xmq')") xsl:call-template(name = t2) }
}
XSL
cat > "$OUTPUT/d/inc/inc2.xslq" <<'XSL'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(name = t2) { included = yes }
}
XSL
cat > "$OUTPUT/d/main.xslq" <<'XSL'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:import(href = inc/inc.xslq)
    xsl:template(match = /) { r { xsl:call-template(name = t) xsl:copy-of(select = "document('nav.xmq')") } }
}
XSL
cat > "$OUTPUT/d/main.xsd" <<'XSD'
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:include schemaLocation="inc/types.xsd"/><xs:element name="car" type="carType"/></xs:schema>
XSD
cat > "$OUTPUT/d/inc/types.xsd" <<'XSD'
<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:complexType name="carType"><xs:sequence><xs:element name="model" type="xs:string"/></xs:sequence></xs:complexType></xs:schema>
XSD
printf 'car { model = Volvo }' > "$OUTPUT/car.xmq"

check()
{
    local name=$1 expected=$2 output=$3
    if [ "$expected" = "$output" ]
    then
        printOK "test cmd 008 relative uris $name"
    else
        printERROR "test cmd 008 relative uris $name"
        echo "expected: $expected"
        echo "got:      $output"
        FAILED=1
    fi
}

cd "$OUTPUT/elsewhere" || exit 1
check "xslt absolute" "r{imported=yes nav=deep included=yes nav=hello}" \
      "$("$PROG" --permit-reading-files="$OUTPUT/d" ../in.xmq :transform "$OUTPUT/d/main.xslq" :to-xmq --compact 2>&1)"
check "xslt relative" "r{imported=yes nav=deep included=yes nav=hello}" \
      "$("$PROG" --permit-reading-files=../d ../in.xmq :transform ../d/main.xslq :to-xmq --compact 2>&1)"
check "xsd include" "car{model=Volvo}" \
      "$("$PROG" --permit-reading-files=../d/inc ../car.xmq :validate ../d/main.xsd :to-xmq --compact 2>&1)"
cd "$OUTPUT/d" || exit 1
check "xslt in its directory" "r{imported=yes nav=deep included=yes nav=hello}" \
      "$("$PROG" --permit-reading-files=. ../in.xmq :transform main.xslq :to-xmq --compact 2>&1)"

exit $FAILED
