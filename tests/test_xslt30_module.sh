#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the XSLT 3.0 compiler, first the reading of the stylesheet and then the compiled form, in C
# (tests/xslt30/module_text.c) and in Java (tests/xslt30/ModuleText.java). For every stylesheet of the W3C
# XSLT 3.0 test suite and of tests/xslt30/static.txt, run.txt, module_cases.txt and compile_cases.txt the errors, the packages, the
# precedence of the declarations, their elements after the whitespace, use-when and the shadow attributes, and the
# static context must be the same. Also the table of the elements, which Java has in a generated file, the
# functions of XSLT and the versions of packages. The compiled form is all instructions with their attributes,
# expressions and variables, what the names are bound to, the merged declarations and the rules of the modes.
#
# The suite is optional: fetch it with 3rdparty/fetch_and_build.sh xslt30tests, without it only the own cases
# are compared. What differs is in OUTPUT_DIR/modules_compared.txt and compiled_compared.txt. A long line ends with its length and a hash, and a
# declaration of an included or imported module is only a hash, set MODULE_TEXT_FULL=true to see all (2 GB).
#
# Usage: tests/test_xslt30_module.sh BUILD_DIR OUTPUT_DIR
#   eg   tests/test_xslt30_module.sh build/x86_64-pc-linux-gnu/release build/x86_64-pc-linux-gnu/release/test_output/xslt30_module

BUILD=$1
OUTPUT=$2
SUITE=3rdparty/xslt30tests
CLASSES=build/classes

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_xslt30_module.sh BUILD_DIR OUTPUT_DIR"
    exit 1
fi

[ -f "$SUITE/catalog.xml" ] || echo "SKIP: the W3C stylesheets (no $SUITE, run 3rdparty/fetch_and_build.sh xslt30tests)"

# The same current time for both.
export TZ=UTC XSLT30_NOW=1780315200

rm -rf "$OUTPUT/parts"
mkdir -p "$OUTPUT/parts" "$OUTPUT/classes"

# Files of other kinds and encodings, included by files.xsl one at a time.
mkdir -p "$OUTPUT/files/directory"
python3 - "$OUTPUT/files" <<'PYTHON' || exit 1
import sys

start = '<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">'
sheet = start + '\n<xsl:template name="\u00e5">a&#10;<![CDATA[b]]></xsl:template></xsl:stylesheet>'
xmq = 'xsl:stylesheet(version=3.0 xmlns:xsl=http://www.w3.org/1999/XSL/Transform) { xsl:template(name=a) { "x" &#10; } }'
entity = '<!DOCTYPE xsl:stylesheet [<!ENTITY e "<b>\u00e5</b>"><!ENTITY l "&l;"><!ENTITY s SYSTEM "x">]>'
files = {
    'utf8.xsl': sheet.encode(), 'bom.xsl': b'\xef\xbb\xbf  ' + sheet.encode(), 'utf16.xsl': sheet.encode('utf-16'),
    'latin1.xsl': ('<?xml version="1.0" encoding="ISO-8859-1"?>' + sheet).encode('latin-1'),
    'bad.xsl': sheet.encode()[:-5], 'two.xsl': b'<a/><b/>', 'only.xsl': b'<', 'empty.xsl': b'', 'space.xsl': b' \n ',
    'invalid.xsl': sheet.encode('latin-1'), 'good.xslq': xmq.encode(), 'bad.xslq': xmq.encode()[:-3], 'bom.xslq': b'\xef\xbb\xbf' + xmq.encode(),
    'data.json': b'{"a":1}', 'a b.xsl': sheet.encode(), 'html.xsl': b'<html><br></html>',
    'entity.xsl': (entity + start + '<xsl:template name="a">&e;&#xe5;</xsl:template></xsl:stylesheet>').encode(),
    'undefined.xsl': (entity + start + '<xsl:template name="a">&s;x</xsl:template></xsl:stylesheet>').encode(),
    'loop.xsl': (entity + start + '<xsl:template name="a">&l;</xsl:template></xsl:stylesheet>').encode(),
}
# The line of a text is where its first chunk ends, which depends on the line ends and the characters.
for i, text in enumerate(['a\r\nb\r\n', '\r\n\r\na', 'a\n\rb\n', '\r\u00e5\n\n', '\r\n\u00e5\n\n', 'a\n\u00e5\n', '\u00e5\n' * 200, 'b\n' * 200, '\u20ac' * 99 + '\n\n\n\n\n\n']):
    files['text%d.xsl' % i] = (start + '<xsl:template name="a">' + text + '<b/>' + text + '</xsl:template></xsl:stylesheet>').encode()
hrefs = [f.replace(' ', '%20') for f in files] + ['directory', 'missing.xsl', 'http://example.com/x', 'file://localhost', 'file:x', 'a%00b', '%ff.xsl', 'utf8.xsl?q']
for i, href in enumerate(hrefs):
    files['include%02d.xsl' % i] = (start + '<xsl:include href="' + href + '"/></xsl:stylesheet>').encode()
for name, text in files.items():
    with open(sys.argv[1] + '/' + name, 'wb') as f:
        f.write(text)
PYTHON

# Groups of at most 20 stylesheets of a directory with the packages in it, each group is a file for C.
python3 - "$SUITE/tests" "$OUTPUT/parts" "$OUTPUT/list.txt" "$OUTPUT/files" <<'PYTHON' || exit 1
import os
import re
import sys

root, parts, list_file, files = sys.argv[1:5]
groups = ['G\nT\nV\n'] + ['G\nF tests/xslt30/%s\n' % f for f in ('static.txt', 'run.txt', 'module_cases.txt', 'compile_cases.txt')]
groups.append('G\n' + ''.join('S %s/%s\n' % (files, f) for f in sorted(os.listdir(files))))
for d, dirs, names in os.walk(root):
    dirs.sort()
    sheets = sorted(f for f in names if re.search(r'\.(xsl|xslt)$', f) and ' ' not in f)
    packages = [f for f in sheets if b'<xsl:package' in open(os.path.join(d, f), 'rb').read()]
    for i in range(0, len(sheets), 20):
        lines = ['G'] + ['P %s/%s' % (d, f) for f in packages[:250]] + ['S %s/%s' % (d, f) for f in sheets[i:i + 20]]
        groups.append('\n'.join(lines) + '\n')
for i, g in enumerate(groups):
    with open('%s/%05d.txt' % (parts, i), 'w') as f:
        f.write(g)
with open(list_file, 'w') as f:
    f.write(''.join(groups))
PYTHON

cc -O1 -Wall -Isrc/main/c -Isrc/main/c/parts -Itests/xml_diff -Itests -o "$OUTPUT/module_text" tests/xslt30/module_text.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1
javac -nowarn -cp $CLASSES -d "$OUTPUT/classes" tests/qt3/Qt3Runner.java tests/xslt30/ModuleText.java || exit 1

JOBS=$(( $(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2) / 2 ))
[ "$JOBS" -lt 1 ] && JOBS=1
[ "$JOBS" -gt 32 ] && JOBS=32

# Read the stylesheets, and compile them. The programs are independent, so they run at the same time.
run_java()
{
    timeout 900 java -cp "$CLASSES:$OUTPUT/classes" org.libxmq.imp.xml.xslt30.ModuleText $2 "$OUTPUT/list.txt" "$OUTPUT/$1_java.txt" > "$OUTPUT/$1_java.log" 2>&1
}
run_java modules "" &
MODULES_PID=$!
run_java compiled --compile &
COMPILED_PID=$!
C_RC=0
for x in modules compiled
do
    OPTION=""
    [ $x = compiled ] && OPTION=--compile
    ls "$OUTPUT/parts" | sed -n 's/\.txt$//p' | xargs -P "$JOBS" -I{} timeout 300 "$OUTPUT/module_text" $OPTION "$OUTPUT/parts/{}.txt" "$OUTPUT/parts/{}.$x" \
        > "$OUTPUT/${x}_c.log" 2>&1 || C_RC=1
    cat "$OUTPUT"/parts/*.$x > "$OUTPUT/${x}_c.txt"
done
wait $MODULES_PID
JAVA_RC=$?
wait $COMPILED_PID || JAVA_RC=1
if [ $C_RC != 0 ] || [ $JAVA_RC != 0 ]
then
    echo "ERR: the program in C ($C_RC) or Java ($JAVA_RC) failed, see $OUTPUT/*.log"
    exit 1
fi
rm -rf "$OUTPUT/parts"
# A stylesheet with fn:transform in a static expression cannot be compiled in Java yet.
for x in c java
do
    awk 'NR == FNR { if ($2 == "NOT_YET") skip[$1] = 1; next } !($1 in skip)' "$OUTPUT/compiled_java.txt" "$OUTPUT/compiled_$x.txt" > "$OUTPUT/$x.tmp"
done
echo "XSLT 3.0 compiled: $(awk '$2 == "NOT_YET"' "$OUTPUT/compiled_java.txt" | wc -l) stylesheets left out, they have fn:transform in a static expression"
mv "$OUTPUT/c.tmp" "$OUTPUT/compiled_c.txt"
mv "$OUTPUT/java.tmp" "$OUTPUT/compiled_java.txt"
python3 tests/qt3/compare_details.py "XSLT 3.0 modules" "$OUTPUT/modules_c.txt" "$OUTPUT/modules_java.txt" "$OUTPUT/modules_compared.txt" &
MODULES_PID=$!
python3 tests/qt3/compare_details.py "XSLT 3.0 compiled" "$OUTPUT/compiled_c.txt" "$OUTPUT/compiled_java.txt" "$OUTPUT/compiled_compared.txt"
RC=$?
wait $MODULES_PID || RC=1
echo "Results in $OUTPUT/modules_compared.txt and compiled_compared.txt"
exit $RC
