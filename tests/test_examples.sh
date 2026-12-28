#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Build the C examples in examples/c against a built libxmq.so, run the command line examples
# in examples/cli with the built xmq, the Java examples in
# examples/java against the built jar, the examples of the wasm libxmq in examples/libxmq
# against the built package and the TypeScript examples in examples/typescript against the
# built libxmq-lite, run them and compare their output with tests/examples/<name>.expected.
# The C, the Java and the wasm version of an example print the same (the wasm examples
# have no line_printf, since xmqLinePrintf is not wrapped). The wasm examples are TypeScript,
# compiled with the tsc of libxmq-lite; the browser example, which has no C version, is run
# in headless firefox by tests/test_examples_browser.mjs if firefox is found and has
# tests/examples/browser.wasm.expected. The TypeScript examples are examples of their own (an editor library, see
# examples/typescript/examples.xmq) with tests/examples/<name>.typescript.expected. The examples
# are copied to the output dir and built there, so the source tree is left clean. The
# timing line printed by parse_with_ixml is removed before the compare. The Java
# examples are skipped if the jar has not been built (make xmqj), the TypeScript
# examples if libxmq-lite has not been built (make libxmq_lite), the wasm examples if the
# package has not been built (make libxmq_wasm).
#
# Usage: tests/test_examples.sh [LIBDIR] [OUTPUT_DIR] [JAR] [LIBXMQ_JS] [LIBXMQ_WASM]
# The defaults are build/default/release, build/test_examples, build/xmq-<version>.jar,
# build/libxmq_lite and build/libxmq_wasm.

. "$(dirname "$0")/common.sh"

LIBDIR=$(realpath "${1:-build/default/release}")
OUT=${2:-build/test_examples}
VERSION=$(sed -n 's/^VERSION=//p' jproject.settings)
JAR=${3:-build/xmq-$VERSION.jar}
LIBXMQ_JS=${4:-build/libxmq_lite}
LIBXMQ_WASM=${5:-build/libxmq_wasm}
ROOT=$(pwd)

if [ ! -f "$LIBDIR/libxmq.so" ]
then
    echo "Cannot find $LIBDIR/libxmq.so, run make first."
    exit 1
fi

rm -rf "$OUT"
mkdir -p "$OUT"
cp -r examples/c "$OUT/c"

FAILED=0
failed()
{
    FAILED=1
    fail_case
}

# skipped directory: count its examples when they are not run.
skipped()
{
    local m
    for m in examples/"$1"/*/Makefile; do count_test skipped; done
}

# check name dir output_file: compare the output of an example with the expected output.
check()
{
    local name=$1 lang=$2 output=$3
    local expected="tests/examples/$name.expected"
    # The bash 3.2 of macos has no ${lang,,}.
    local own
    own="tests/examples/$name.$(echo "$lang" | tr '[:upper:]' '[:lower:]').expected"
    if [ -f "$own" ]
    then
        expected=$own
    fi
    if [ ! -f "$expected" ]
    then
        printERROR "no $expected"
        failed
    elif ! diff -u "$expected" "$output"
    then
        printERROR "$lang example $name printed the wrong output"
        failed
    fi
}

# Build the C examples with the compiler that built libxmq, CC in the spec.mk of the build
# (build/<host>/spec.mk for build/<host>/release), eg filcc, otherwise gcc.
CC=$(sed -n 's/^CC:=//p' "$(dirname "$LIBDIR")/spec.mk" 2>/dev/null)
CC=${CC:-gcc}
CFLAGS="-g -O0 -Wall -Werror"
# A program that uses the asan libxmq.so needs the sanitizers too, see tests/xmq_link_libs.sh.
case "$LIBDIR" in */asan) CFLAGS="$CFLAGS --coverage -fsanitize=address,undefined" ;; esac

for d in "$OUT"/c/*/
do
    name=$(basename "$d")
    begin_case "$name" "C example $name" || continue
    # A binary copied from the source tree could look up to date, remove it.
    make -s -C "$d" clean > /dev/null
    if ! make -s -C "$d" CC="$CC" XMQ_ROOT="$ROOT" LIBDIR="$LIBDIR" CFLAGS="$CFLAGS" > "$OUT/$name.c.build" 2>&1
    then
        printERROR "C example $name failed to build"
        cat "$OUT/$name.c.build"
        failed
        continue
    fi
    (cd "$d" && "./$name") 2>&1 | grep -v ' took [0-9]* us$' > "$OUT/$name.c.output"
    if [ "${PIPESTATUS[0]}" != "0" ]
    then
        printERROR "C example $name failed to run"
        failed
    else
        check "$name" C "$OUT/$name.c.output"
    fi
done

# The command line examples in examples/cli run the xmq of LIBDIR with the library of the source tree.
cp -r examples/cli "$OUT/cli"
for d in "$OUT"/cli/*/
do
    name=$(basename "$d")
    begin_case "$name" "command line example $name" || continue
    (cd "$d" && XMQ_LIBRARY="$ROOT/library" make -s run XMQ="$LIBDIR/xmq") > "$OUT/$name.cli.output" 2>&1
    if [ "$?" != "0" ]
    then
        printERROR "command line example $name failed to run"
        cat "$OUT/$name.cli.output"
        failed
    else
        check "$name" Cli "$OUT/$name.cli.output"
    fi
done

if [ ! -f "$JAR" ]
then
    echo "Skipping the Java examples, $JAR not found, run make xmqj."
    skipped java
else
    JAR=$(realpath "$JAR")
    cp -r examples/java "$OUT/java"
    for d in "$OUT"/java/*/
    do
        name=$(basename "$d")
        begin_case "$name" "Java example $name" || continue
        class=$(sed -n 's/^PROG = //p' "$d/Makefile")
        make -s -C "$d" clean > /dev/null
        if ! make -s -C "$d" JAR="$JAR" > "$OUT/$name.java.build" 2>&1 || [ -s "$OUT/$name.java.build" ]
        then
            printERROR "Java example $name failed to build or has warnings"
            cat "$OUT/$name.java.build"
            failed
            continue
        fi
        (cd "$d" && java -cp "$JAR:." "$class") 2>&1 | grep -v ' took [0-9]* us$' > "$OUT/$name.java.output"
        if [ "${PIPESTATUS[0]}" != "0" ]
        then
            printERROR "Java example $name failed to run"
            failed
        else
            check "$name" Java "$OUT/$name.java.output"
        fi
    done
fi

if [ ! -d "$LIBXMQ_JS/package" ] || [ ! -x "$LIBXMQ_JS/tools/node_modules/.bin/tsc" ]
then
    echo "Skipping the TypeScript examples, $LIBXMQ_JS not built, run make libxmq_lite."
    skipped typescript
else
    LIBXMQ_JS=$(realpath "$LIBXMQ_JS")
    cp -r examples/typescript "$OUT/typescript"
    for d in "$OUT"/typescript/*/
    do
        name=$(basename "$d")
        begin_case "$name" "TypeScript example $name" || continue
        class=$(sed -n 's/^PROG = //p' "$d/Makefile")
        make -s -C "$d" clean > /dev/null
        if ! make -s -C "$d" PKG="$LIBXMQ_JS/package" TOOLS="$LIBXMQ_JS/tools/node_modules" > "$OUT/$name.typescript.build" 2>&1 \
           || [ -s "$OUT/$name.typescript.build" ]
        then
            printERROR "TypeScript example $name failed to build or has errors"
            cat "$OUT/$name.typescript.build"
            failed
            continue
        fi
        (cd "$d" && node "out/$class.js") > "$OUT/$name.typescript.output" 2>&1
        if [ "$?" != "0" ]
        then
            printERROR "TypeScript example $name failed to run"
            failed
        else
            check "$name" TypeScript "$OUT/$name.typescript.output"
        fi
    done
fi

if [ ! -f "$LIBXMQ_WASM/package/package.json" ] || [ ! -x "$LIBXMQ_JS/tools/node_modules/.bin/tsc" ]
then
    echo "Skipping the wasm libxmq examples, $LIBXMQ_WASM not built (make libxmq_wasm) or no tsc (make libxmq_lite)."
    skipped libxmq
else
    LIBXMQ_WASM=$(realpath "$LIBXMQ_WASM")
    LIBXMQ_JS=$(realpath "$LIBXMQ_JS")
    cp -r examples/libxmq "$OUT/libxmq"
    for d in "$OUT"/libxmq/*/
    do
        name=$(basename "$d")
        [ -f "$d/Makefile" ] || continue
        begin_case "$name" "wasm example $name" || continue
        class=$(sed -n 's/^PROG = //p' "$d/Makefile")
        make -s -C "$d" clean > /dev/null
        if ! make -s -C "$d" PKG="$LIBXMQ_WASM/package" TOOLS="$LIBXMQ_JS/tools/node_modules" > "$OUT/$name.wasm.build" 2>&1 \
           || [ -s "$OUT/$name.wasm.build" ]
        then
            printERROR "wasm example $name failed to build or has errors"
            cat "$OUT/$name.wasm.build"
            failed
            continue
        fi
        if [ "$name" = "browser" ]
        then
            # The page runs in headless firefox, skipped without firefox (exit code 2).
            node tests/test_examples_browser.mjs "$d" > "$OUT/$name.wasm.output" 2>&1
            rc=$?
            if [ "$rc" = "2" ]
            then
                echo "Skipping the browser example of the wasm libxmq, firefox not found."
                CASE=skipped
                continue
            fi
        else
            (cd "$d" && node "out/$class.js") 2>&1 | grep -v ' took [0-9]* us$' > "$OUT/$name.wasm.output"
            rc=${PIPESTATUS[0]}
        fi
        if [ "$rc" != "0" ]
        then
            printERROR "wasm example $name failed to run"
            cat "$OUT/$name.wasm.output"
            failed
        else
            check "$name" Wasm "$OUT/$name.wasm.output"
        fi
    done
fi

end_case
exit $FAILED
