#!/bin/sh
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Generate the api documentation page of a TypeScript api: of libxmq-lite (lite), what
# src/main/libxmq_lite/src/index.ts exports, or of libxmq (wasm), the wasm wrapper of
# xmq.h, what src/main/libxmq_wasm/src/index.ts exports, including the types.ts and
# xmq.ts that src/main/libxmq_wasm/generate.mjs generates from xmq.h (parsed with
# library/lang/c.ixml, as scripts/build_libxmq_wasm_package.sh does; emscripten is not
# needed for the page).
#
# Each module is parsed with the ixml grammar library/lang/typescript.ixml and cleaned up
# with library/lang/typescript.xslq, which gives a jsdoc element for each /** ... */ as
# the first child of the declaration it documents. The modules are combined into a
# single document ts-api { file(name) { source_file ... } ... } with replace-entity,
# which is transformed with web/resources/gentypescriptapi.xslq into a page with a
# section for the functions and a section per type.
#
# Usage: scripts/generate_typescript_api_doc.sh [output.html] [xmq binary] [lite|wasm]
# The defaults are build/web/typescript-lite-api.html, build/default/release/xmq and lite.

OUT=${1:-build/web/typescript-lite-api.html}
XMQ=${2:-build/default/release/xmq}
KIND=${3:-lite}
CC=${CC:-gcc}

if [ ! -x "$XMQ" ]
then
    echo "Cannot find the xmq binary $XMQ, run make first."
    exit 1
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

case "$KIND" in
    lite)
        SRC=src/main/libxmq_lite/src
        PACKAGE=libxmq-lite
        SOURCE=src/main/libxmq_lite/src
        TEASER="Parse, print, render and convert."
        EXAMPLES="$(pwd)/examples/typescript/examples.xmq"
        EXAMPLES_DIR=examples/typescript
        ;;
    wasm)
        mkdir -p "$TMP/src"
        cp src/main/libxmq_wasm/src/*.ts "$TMP/src/"
        rm -f "$TMP/src/glue.d.ts"
        echo '#include "xmq.h"' > "$TMP/api.c"
        $CC -E -C -dD -Isrc/main/c "$TMP/api.c" > "$TMP/api.i" || exit 1
        awk '/^# [0-9]+ "/ { keep = ($3 ~ /xmq\.h"$/); print; next } keep' "$TMP/api.i" > "$TMP/xmq_h.i"
        "$XMQ" library/lang/c.ixml "$TMP/xmq_h.i" :transform src/main/libxmq_wasm/xmq_h_api.xslq :to-json > "$TMP/api.json" || exit 1
        node src/main/libxmq_wasm/generate.mjs "$TMP/api.json" - "$TMP/src" > /dev/null || exit 1
        SRC="$TMP/src"
        PACKAGE=libxmq
        SOURCE="src/main/libxmq_wasm and xmq.h"
        TEASER="The functions of xmq.h."
        EXAMPLES="$(pwd)/examples/libxmq/examples.xmq"
        EXAMPLES_DIR=examples/libxmq
        ;;
    *)
        echo "Usage: generate_typescript_api_doc.sh [output.html] [xmq binary] [lite|wasm]"
        exit 1
        ;;
esac

# The combined document, with an entity for each parsed module.
echo "ts-api {" > "$TMP/ts-api.xmq"
set --
for f in "$SRC"/*.ts
do
    name=$(basename "$f" .ts)
    "$XMQ" library/lang/typescript.ixml "$f" :transform library/lang/typescript.xslq :to-xml > "$TMP/$name.xml" || exit 1
    echo "    file(name = $name) { &$name; }" >> "$TMP/ts-api.xmq"
    set -- "$@" :replace-entity "$name" --with-file="$TMP/$name.xml"
done
echo "}" >> "$TMP/ts-api.xmq"

mkdir -p "$(dirname "$OUT")"
TODAY=$(date +'%Y-%m-%d %H:%M')
"$XMQ" "$TMP/ts-api.xmq" "$@" \
       :transform --stringparam=date="$TODAY" \
                 --stringparam=examples="$EXAMPLES" \
                 --stringparam=examples_dir="$EXAMPLES_DIR" \
                 --stringparam=package="$PACKAGE" \
                 --stringparam=source="$SOURCE" \
                 --stringparam=teaser="$TEASER" \
                 --stringparam=nav="$(pwd)/web/resources/nav.htmq" \
                 web/resources/gentypescriptapi.xslq \
       :to-html > "$OUT.tmp" || { rm -f "$OUT.tmp"; exit 1; }
mv "$OUT.tmp" "$OUT"
echo "Wrote $OUT"
