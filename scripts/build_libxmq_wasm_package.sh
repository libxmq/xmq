#!/bin/sh
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

# Build the npm package libxmq (D26) in OUTPUT/package, from the wasm build in OUTPUT
# (scripts/build_libxmq_wasm.sh) and the wrapper in src/main/libxmq_wasm:
#   1. dist/xmq.h is preprocessed (gcc -E -C -dD, the comments are kept), parsed with the
#      ixml grammar library/lang/c.ixml and turned into OUTPUT/api.json by xmq_h_api.xslq.
#   2. generate.mjs writes the wrappers of the functions and the types into OUTPUT/ts,
#      next to a copy of the hand written src/*.ts.
#   3. tsc compiles them to OUTPUT/package/esm (es modules) and cjs (commonjs). The
#      emscripten glue is glue.js in both, libxmq.wasm is in the package root.
#   scripts/build_libxmq_wasm_package.sh build/libxmq_wasm [xmq binary]
# typescript is installed with npm into OUTPUT/tools, pinned as for libxmq-lite.

set -e

TYPESCRIPT=typescript@7.0.2

if [ -z "$1" ]
then
    echo "Usage: build_libxmq_wasm_package.sh output_dir [xmq binary]"
    exit 1
fi

OUT="$1"
XMQ=${2:-build/default/release/xmq}
CC=${CC:-gcc}
SRC=src/main/libxmq_wasm
TOOLS="$OUT/tools"
TSC="$TOOLS/node_modules/.bin/tsc"
PKG="$OUT/package"

for f in libxmq.wasm libxmq.mjs libxmq.cjs exports.txt
do
    if [ ! -f "$OUT/$f" ]
    then
        echo "build_libxmq_wasm_package.sh: $OUT/$f is missing, run scripts/build_libxmq_wasm.sh $OUT first"
        exit 1
    fi
done
if [ ! -x "$XMQ" ]
then
    echo "build_libxmq_wasm_package.sh: cannot find the xmq binary $XMQ, run make first"
    exit 1
fi

if [ ! -x "$TSC" ]
then
    echo "Installing $TYPESCRIPT into $TOOLS"
    mkdir -p "$TOOLS"
    echo '{"private":true}' > "$TOOLS/package.json"
    (cd "$TOOLS" && npm install --silent --no-audit --no-fund --save-exact "$TYPESCRIPT")
fi

# 1. The api of xmq.h, only the lines of xmq.h itself (the line markers tell).
echo '#include "xmq.h"' > "$OUT/api.c"
$CC -E -C -dD -Idist "$OUT/api.c" > "$OUT/api.i"
awk '/^# [0-9]+ "/ { keep = ($3 ~ /xmq\.h"$/); print; next } keep' "$OUT/api.i" > "$OUT/xmq_h.i"
"$XMQ" library/lang/c.ixml "$OUT/xmq_h.i" transform "$SRC/xmq_h_api.xslq" to-json > "$OUT/api.json.tmp"
mv "$OUT/api.json.tmp" "$OUT/api.json"
rm -f "$OUT/api.c" "$OUT/api.i"

# 2. The typescript sources.
rm -rf "$OUT/ts"
mkdir -p "$OUT/ts"
cp "$SRC"/src/*.ts "$OUT/ts/"
node "$SRC/generate.mjs" "$OUT/api.json" "$OUT/exports.txt" "$OUT/ts"
cp "$SRC/tsconfig.json" "$OUT/ts/tsconfig.json"

# 3. The package.
rm -rf "$PKG"
mkdir -p "$PKG"
"$TSC" -p "$OUT/ts/tsconfig.json" --rootDir "$OUT/ts" --module esnext --outDir "$PKG/esm"
"$TSC" -p "$OUT/ts/tsconfig.json" --rootDir "$OUT/ts" --module commonjs --outDir "$PKG/cjs"
# The package is "type": "module", the commonjs files say so themselves.
echo '{"type":"commonjs"}' > "$PKG/cjs/package.json"
cp "$OUT/libxmq.mjs" "$PKG/esm/glue.js"
cp "$OUT/libxmq.cjs" "$PKG/cjs/glue.js"
cp "$SRC/src/glue.d.ts" "$PKG/esm/glue.d.ts"
cp "$SRC/src/glue.d.ts" "$PKG/cjs/glue.d.ts"
cp "$OUT/libxmq.wasm" "$PKG/libxmq.wasm"
cp "$SRC/package.json" LICENSE "$PKG/"
[ -f "$SRC/README.md" ] && cp "$SRC/README.md" "$PKG/"

echo "Built $PKG"
