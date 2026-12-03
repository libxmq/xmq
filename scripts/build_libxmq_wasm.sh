#!/bin/sh
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

# Build the C libxmq (dist/xmq.c, the library without the command line) with emscripten
# into OUTPUT, for the wasm package libxmq (D64):
#   OUTPUT/libxmq.wasm  the library
#   OUTPUT/libxmq.mjs   the emscripten glue as an es module
#   OUTPUT/libxmq.cjs   the same glue as commonjs
#   OUTPUT/exports.txt  the exported C functions: every function declared in dist/xmq.h
#                       that is implemented, plus malloc and free. The functions that are
#                       declared but implemented nowhere are listed, and checked, in
#                       src/main/libxmq_wasm/not_implemented.txt.
# Both glues are made from the same object file and load the same libxmq.wasm (checked).
# The glue is a factory, createLibxmqModule(options), the wrapper of the package calls it
# from xmqInit. It runs in browsers, web workers and node.
#   scripts/build_libxmq_wasm.sh build/libxmq_wasm
# The emcc binary is $EMCC, default emcc.

set -e

if [ -z "$1" ]
then
    echo "Usage: build_libxmq_wasm.sh output_dir"
    exit 1
fi

OUT="$1"
EMCC=${EMCC:-emcc}

if ! command -v "$EMCC" > /dev/null 2>&1
then
    echo "$EMCC not found, install emscripten (eg apt install emscripten)."
    exit 1
fi

mkdir -p "$OUT/obj"
rm -rf "$OUT/link_esm" "$OUT/link_cjs"
mkdir -p "$OUT/link_esm" "$OUT/link_cjs"

# Only compile again when dist/xmq.c or dist/xmq.h changed.
if [ ! -f "$OUT/obj/xmq.o" ] || [ dist/xmq.c -nt "$OUT/obj/xmq.o" ] || [ dist/xmq.h -nt "$OUT/obj/xmq.o" ]
then
    echo "Compiling wasm dist/xmq.c"
    "$EMCC" -O3 -Idist -c dist/xmq.c -o "$OUT/obj/xmq.o"
fi

# The public functions are the declarations in xmq.h, a line that starts with the return
# type. xmqAttrs, a static inline helper for C++ only, is not one.
grep -E "^[A-Za-z_][A-Za-z0-9_ *]*\bxmq[A-Z][A-Za-z0-9]*\s*\(" dist/xmq.h \
    | grep -v "^static" \
    | grep -oE "\bxmq[A-Z][A-Za-z0-9]*\s*\(" | sed 's/\s*(//' | sort -u > "$OUT/declared.txt"
# The functions that the object file defines.
"${EMNM:-emnm}" --defined-only "$OUT/obj/xmq.o" | awk '$2 == "T" { print $3 }' | grep "^xmq[A-Z]" | sort -u > "$OUT/defined.txt"
grep -v "^#" src/main/libxmq_wasm/not_implemented.txt | grep -v "^$" | sort -u > "$OUT/not_implemented.txt"
MISSING=$(comm -23 "$OUT/declared.txt" "$OUT/defined.txt" | comm -23 - "$OUT/not_implemented.txt")
IMPLEMENTED=$(comm -12 "$OUT/not_implemented.txt" "$OUT/defined.txt")
UNDECLARED=$(comm -23 "$OUT/not_implemented.txt" "$OUT/declared.txt")
if [ -n "$MISSING" ] || [ -n "$IMPLEMENTED" ] || [ -n "$UNDECLARED" ]
then
    [ -n "$MISSING" ] && echo "Declared in xmq.h but not implemented, not in src/main/libxmq_wasm/not_implemented.txt:" $MISSING
    [ -n "$IMPLEMENTED" ] && echo "Implemented now, remove from src/main/libxmq_wasm/not_implemented.txt:" $IMPLEMENTED
    [ -n "$UNDECLARED" ] && echo "No longer declared in xmq.h, remove from src/main/libxmq_wasm/not_implemented.txt:" $UNDECLARED
    exit 1
fi
comm -12 "$OUT/declared.txt" "$OUT/defined.txt" > "$OUT/exports.tmp"
COUNT=$(wc -l < "$OUT/exports.tmp")
{ sed 's/^/_/' "$OUT/exports.tmp"; echo _malloc; echo _free; } > "$OUT/exports.txt"
rm -f "$OUT/exports.tmp" "$OUT/declared.txt" "$OUT/defined.txt" "$OUT/not_implemented.txt"

# The stack is 8 MB (the default is 64 KB) for the recursion of deeply nested documents,
# like the native xmq. The functions of xmq.h that read and write files see the emscripten
# file system: in node xmqInit mounts the host file system into it with NODEFS (D65), in a
# browser it is an empty in-memory file system. The wrapper passes
# int64_t as BigInt (WASM_BIGINT) and adds its callbacks (xmqForeach, the writers, the
# xslt and xsd loaders and messages) to the function table (ALLOW_TABLE_GROWTH).
LDFLAGS="-O3 --no-entry -sMODULARIZE=1 -sEXPORT_NAME=createLibxmqModule \
 -sENVIRONMENT=web,worker,node -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB -sSTACK_SIZE=8MB \
 -sWASM_BIGINT=1 -sALLOW_TABLE_GROWTH=1 -lnodefs.js \
 -sEXPORTED_FUNCTIONS=@$OUT/exports.txt \
 -sEXPORTED_RUNTIME_METHODS=ccall,cwrap,UTF8ToString,stringToUTF8,lengthBytesUTF8,getValue,setValue,HEAPU8,addFunction,removeFunction,FS"

echo "Linking wasm libxmq.mjs and libxmq.cjs"
"$EMCC" $LDFLAGS -sEXPORT_ES6=1 -o "$OUT/link_esm/libxmq.mjs" "$OUT/obj/xmq.o" -lm
"$EMCC" $LDFLAGS -o "$OUT/link_cjs/libxmq.cjs" "$OUT/obj/xmq.o" -lm

if ! cmp -s "$OUT/link_esm/libxmq.wasm" "$OUT/link_cjs/libxmq.wasm"
then
    echo "build_libxmq_wasm.sh: the esm and the cjs link gave different libxmq.wasm files"
    exit 1
fi

mv "$OUT/link_esm/libxmq.wasm" "$OUT/libxmq.wasm"
mv "$OUT/link_esm/libxmq.mjs" "$OUT/libxmq.mjs"
mv "$OUT/link_cjs/libxmq.cjs" "$OUT/libxmq.cjs"
rm -rf "$OUT/link_esm" "$OUT/link_cjs"

size()
{
    wc -c < "$1" | tr -d ' '
}
WASM=$(size "$OUT/libxmq.wasm")
GZ=$(gzip -9 -c "$OUT/libxmq.wasm" | wc -c | tr -d ' ')
SIZES="libxmq.wasm $WASM bytes, $GZ gzipped"
if command -v brotli > /dev/null 2>&1
then
    BR=$(brotli -c -q 11 "$OUT/libxmq.wasm" | wc -c | tr -d ' ')
    SIZES="$SIZES, $BR brotli"
fi
echo "Built $OUT ($COUNT functions of xmq.h exported, $SIZES, glue $(size "$OUT/libxmq.mjs") bytes)"
