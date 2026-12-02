#!/bin/sh
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Generate the api documentation page for the TypeScript api of libxmq for javascript,
# what src/main/ecmascript/src/index.ts exports.
#
# Each module is parsed with the ixml grammar library/lang/typescript.ixml and cleaned up
# with library/lang/typescript.xslq, which gives a jsdoc element for each /** ... */ as
# the first child of the declaration it documents. The modules are combined into a
# single document ts-api { file(name) { source_file ... } ... } with replace-entity,
# which is transformed with web/resources/gentypescriptapi.xslq into a page with a
# section for the functions and a section per type.
#
# Usage: scripts/generate_typescript_api_doc.sh [output.html] [xmq binary]
# The defaults are build/web/typescript-api.html and build/default/release/xmq.

OUT=${1:-build/web/typescript-api.html}
XMQ=${2:-build/default/release/xmq}

if [ ! -x "$XMQ" ]
then
    echo "Cannot find the xmq binary $XMQ, run make first."
    exit 1
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# The combined document, with an entity for each parsed module.
echo "ts-api {" > "$TMP/ts-api.xmq"
set --
for f in src/main/ecmascript/src/*.ts
do
    name=$(basename "$f" .ts)
    "$XMQ" library/lang/typescript.ixml "$f" transform library/lang/typescript.xslq to-xml > "$TMP/$name.xml" || exit 1
    echo "    file(name = $name) { &$name; }" >> "$TMP/ts-api.xmq"
    set -- "$@" replace-entity "$name" --with-file="$TMP/$name.xml"
done
echo "}" >> "$TMP/ts-api.xmq"

mkdir -p "$(dirname "$OUT")"
TODAY=$(date +'%Y-%m-%d %H:%M')
"$XMQ" "$TMP/ts-api.xmq" "$@" \
       transform --stringparam=date="$TODAY" \
                 --stringparam=examples="$(pwd)/examples/typescript/examples.xmq" \
                 web/resources/gentypescriptapi.xslq \
       to-html > "$OUT.tmp" || { rm -f "$OUT.tmp"; exit 1; }
mv "$OUT.tmp" "$OUT"
echo "Wrote $OUT"
