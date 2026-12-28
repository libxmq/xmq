#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the Java command line (xmqj) with the C command line (xmq): both parse
# the command line with src/main/internal_library/xmqcli.ixml and must give the same
# output, errors and exit codes.
#
# Usage: tests/test_cli_compare.sh XMQ_BINARY XMQJ_BINARY OUTPUT_DIR

. "$(dirname "$0")/common.sh"

X=$1
J=$2
O=$3
if [ ! -x "$X" ] || [ ! -x "$J" ] || [ -z "$O" ]
then
    echo "Usage: tests/test_cli_compare.sh XMQ_BINARY XMQJ_BINARY OUTPUT_DIR"
    exit 1
fi
mkdir -p "$O"

printf '<!DOCTYPE html><html><body><script>x</script>howdy<script>y</script></body></html>' > "$O/d.html"
printf 'rad1\n\nrad2\n' > "$O/t.txt"
printf '"a\\tb\\n"\n' > "$O/q.txt"
echo 'a{b=1 c(x=2)=3 d=&e;}' > "$O/a.xmq"
echo 'b=bold' > "$O/dom.xmq"
printf '<!DOCTYPE goo [<!ENTITY copy "&#169;">\n<!ENTITY prutt "PRUTT&copy;"> ]>\n<goo x="&prutt;alfa">X&copy;Y</goo>\n' > "$O/entcycle.xml"

n=0
f=0
cmp1()
{
    n=$((n+1))
    a=$("$X" "$@" 2>&1; echo "rc=$?")
    b=$("$J" "$@" 2>&1; echo "rc=$?")
    if [ "$a" != "$b" ]
    then
        f=$((f+1))
        echo "DIFF: xmq $*"
        diff <(echo "$a") <(echo "$b") | head -8
    fi
}

cmp1 "$O/d.html" :delete //script :to-xmq --compact
cmp1 "$O/d.html" :select //script
cmp1 "$O/d.html" :select 'count(//script)'
cmp1 "$O/d.html" :select 'count(//script)>1'
cmp1 "$O/a.xmq" :select //@x
cmp1 "$O/a.xmq" :select //b
cmp1 -i 'a{b=1}' :add-root top
cmp1 -i 'a{b=1}' :add 'c=2'
cmp1 -i 'a=&x;' :replace-entity x hello
cmp1 "$O/a.xmq" :replace-entity e hello :to-xml
cmp1 "$O/a.xmq" :replace-entity --with-file e "$O/dom.xmq"
cmp1 "$O/a.xmq" :delete-entity e
cmp1 "$O/entcycle.xml" :expand-entities
cmp1 "$O/entcycle.xml" :expand-entities :to-json
cmp1 "$O/entcycle.xml" :expand-entities :select 'string(/goo/@x)="PRUTT©alfa"'
cmp1 "$O/a.xmq" :expand-entities :to-xml
printf '<!DOCTYPE r [<!ENTITY a "&b;"><!ENTITY b "&a;">]>\n<r>&a;</r>\n' > "$O/entloop.xml"
cmp1 "$O/entloop.xml" :expand-entities
# Redeclared predefined entities (invalid ones are reported and dropped) and
# normalization of attributes declared with a type other than CDATA.
printf '<!DOCTYPE r [\n<!ENTITY amp "&#38;amp;">\n<!ENTITY lt "&#38;#60;">\n<!ENTITY gt ">">\n<!ENTITY ws " a  b ">\n<!ATTLIST r tok NMTOKENS "  x   y  " c CDATA "  p  ">\n]>\n<r tok="  &ws;  q  " c="  k  "/>\n' > "$O/dtdnorm.xml"
cmp1 "$O/dtdnorm.xml" :to-xml
cmp1 "$O/dtdnorm.xml" :expand-entities :to-xml
# Content models printed like libxml2, kept parameter entity references, escaped
# attribute defaults and namespace declarations defaulted from the dtd.
printf '<!DOCTYPE a:r [\n<!ELEMENT a:r (x)*>\n<!ELEMENT x (y | z* | w?)+>\n<!ELEMENT y (#PCDATA | z)*>\n<!ELEMENT z ((a , b) , c?)>\n<!ENTITY %% pe "">\n%%pe;\n<!ATTLIST a:r d CDATA "&lt;&amp;e;&quot;\x27">\n<!ATTLIST x xmlns:a CDATA #FIXED "urn:a">\n<!ATTLIST a:r xmlns:a CDATA #FIXED "urn:a">\n]>\n<a:r xmlns:a="urn:a"><x/></a:r>\n' > "$O/dtd.xml"
cmp1 "$O/dtd.xml" :to-xml
# Errors and warnings worded and placed like libxml2.
printf '<a xmlns="u&amp;v&e;"/>\n' > "$O/nsent.xml"
cmp1 "$O/nsent.xml" :to-xml
printf '<!DOCTYPE a SYSTEM "none.dtd">\n<a b="&u;">x&u;y</a>\n' > "$O/undecl.xml"
cmp1 "$O/undecl.xml" :to-xml
printf '<a>x&u;y</a>\n' > "$O/undecl2.xml"
cmp1 "$O/undecl2.xml" :to-xml
printf '<!DOCTYPEa>\n<a/>\n' > "$O/nospace.xml"
cmp1 "$O/nospace.xml" :to-xml
printf '<a>\x0e</a>\n' > "$O/badchar.xml"
cmp1 "$O/badchar.xml" :to-xml
printf '<!DOCTYPE a [<!ATTLIST a xmlns:p CDATA "u&amp;v">]>\n<a/>\n' > "$O/nsdefault.xml"
cmp1 "$O/nsdefault.xml" :to-xml
# Input encodings (UTF-16 without bom, ISO-8859-1, unsupported, invalid UTF-8, UTF-16 with
# a bom which is refused), and error positions in bytes like libxml2.
printf '<\0?\0x\0m\0l\0 \0v\0e\0r\0s\0i\0o\0n\0=\0"\0001\0.\0000\0"\0?\0>\0<\0a\0>\0\xe5\0<\0/\0a\0>\0' > "$O/utf16le.xml"
cmp1 "$O/utf16le.xml" :to-xml
printf '<?xml version="1.0" encoding="ISO-8859-1"?><a>\xe5\xe4</a>' > "$O/latin1.xml"
cmp1 "$O/latin1.xml" :to-xml
printf '<?xml version="1.0" encoding="EUC-JP"?><a/>' > "$O/eucjp.xml"
cmp1 "$O/eucjp.xml" :to-xml
printf '<a>\xc3\x28</a>' > "$O/badutf8.xml"
cmp1 "$O/badutf8.xml" :to-xml
printf '\xff\xfe<\0a\0/\0>\0' > "$O/utf16bom.xml"
cmp1 "$O/utf16bom.xml" :to-xml
printf '<\xc3\xa5 a="1" b="2" a="3"/>' > "$O/dupattr.xml"
cmp1 "$O/dupattr.xml" :to-xml
printf '<p:\xc3\xa5 x:b="1"/>' > "$O/nsprefix.xml"
cmp1 "$O/nsprefix.xml" :to-xml
printf '<a>&#1100000000000;</a>' > "$O/charref.xml"
cmp1 "$O/charref.xml" :to-xml
printf '<d/>\0' > "$O/nul.xml"
cmp1 "$O/nul.xml" :to-xml
cmp1 "$O/a.xmq" :delete //@x
cmp1 --text "$O/t.txt" :quote-c --add-nl :to-text
cmp1 --text "$O/q.txt" :unquote-c :to-text
cmp1 "$O/a.xmq" :to-xmq --indent=2
cmp1 "$O/a.xmq" :to-xmq --indent=0
cmp1 "$O/a.xmq" :to-xml --add-decl
cmp1 "$O/a.xmq" :to-xmq -c -n
cmp1 "$O/a.xmq" :to-htmq
cmp1 "$O/a.xmq" :no-output
cmp1 "$O/a.xmq" :select //b :to-xml
cmp1 --trim=none "$O/d.html"
cmp1 "$O/d.html" :selekt //x
cmp1 "$O/a.xmq" :select
cmp1 --bogus "$O/a.xmq"
cmp1 "$O/a.xmq" :select -x //b
cmp1 -z :add 'x=1'
echo '{"a":[1,"2",true,null,{"_":"x","b":"c d"}],"_e":"f","//":"note","bad key":3,"n[1]":0}' > "$O/j.json"
cmp1 "$O/j.json"
cmp1 "$O/j.json" :to-json
cmp1 "$O/j.json" :to-json -p
cmp1 "$O/j.json" :to-xml
cmp1 "$O/a.xmq" :to-json
cmp1 "$O/d.html" :to-json --pretty
cmp1 --json "$O/j.json" :select //b
cmp1 -i '[1,2' :to-json
cmp1 -i '{"a":"\q"}'
cmp1 "$O/j.json" :to-clines
cmp1 "$O/a.xmq" :to-clines
cmp1 "$O/d.html" :to-clines
printf "root {\nalfa = 'a\n\n        a'\n  /* x\n     y\n  */\n}\n" > "$O/trim.xmq"
cmp1 "$O/trim.xmq" :to-xml
cmp1 "$O/trim.xmq" :to-json
printf 'doc { v = 1 <address><street>foo</street></address> }\n' > "$O/emb.xmq"
cmp1 "$O/emb.xmq"
printf 'name: Alice\n' > "$O/colon.xmq"
cmp1 "$O/colon.xmq" :to-xml
printf 'a: 1\nlist:\n  - x\n  - "true"\n  - k: v\n    j: w\nblock: |\n  one\n  two\nflow: [1, {b: c}]\nanchor: &id1 hej\nalias: *id1\n# a comment\n' > "$O/y.yaml"
cmp1 "$O/y.yaml"
cmp1 "$O/y.yaml" :to-yaml
cmp1 "$O/y.yaml" :to-json
cmp1 --yaml "$O/y.yaml" :to-xml
cmp1 "$O/a.xmq" :to-yaml
cmp1 "$O/j.json" :to-yaml
printf 'a: 1\nb: [\n' > "$O/bad.yaml"
cmp1 "$O/bad.yaml"
cmp1 "$O/entcycle.xml" :to-json

# The render commands. The terminal colors are ansi codes from the theme.
printf '?pi = 1\ndoc(a=(\x271\x27&lt;\x272\x27) b=\x27x y\x27) {\n    // c\n    t = \x27a<b & c\x27\n    m = \x27l1\n         l2\x27\n    e = &lt;\n}\n' > "$O/r.xmq"
cmp1 "$O/r.xmq" :render-terminal --bg=dark
cmp1 "$O/r.xmq" :render-terminal --bg=light --compact
cmp1 "$O/r.xmq" :render-terminal --bg=dark --theme=EN=#ff0000_B_U:C=#00ff00
cmp1 "$O/r.xmq" :render-terminal --bg=dark --use-is=. --use-es=_ --use-nl=NL
cmp1 "$O/r.xmq" :render-html
cmp1 "$O/r.xmq" :render-html --bg=dark --theme=dark+BG=#101010:FG=#eeeeee,light+BG=#fafafa
cmp1 "$O/r.xmq" :render-html --onlystyle
cmp1 "$O/r.xmq" :render-tex
cmp1 "$O/r.xmq" :render-tex --bg=dark --theme=EK=#123456_U

# tokenize prints every token wrapped in the theme strings of its color.
cmp1 "$O/r.xmq" :tokenize
cmp1 "$O/r.xmq" :tokenize --type=terminal
cmp1 "$O/r.xmq" :tokenize --type=html
cmp1 "$O/r.xmq" :tokenize --type=tex
cmp1 "$O/r.xmq" :tokenize --type=debugtokens
cmp1 "$O/r.xmq" :tokenize --type=debugcontent
cmp1 "$O/d.html" :tokenize --type=html
cmp1 -i 'a = (' :tokenize --type=tex

if [ "$f" = "0" ]
then
    printOK "cli compare xmq xmqj ($n cases)"
else
    printERROR "cli compare xmq xmqj, $f of $n cases differ"
    exit 1
fi
