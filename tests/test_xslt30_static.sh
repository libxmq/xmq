#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compile the stylesheets of tests/xslt30/static.txt with the XSLT 3.0 compiler and compare
# the static errors and the compiled forms (tests/xslt30/xslt30_static.c), then run those of
# tests/xslt30/run.txt and compare the results. After a change that
# is right, write new compiled forms with: OUTPUT_DIR/xslt30_static --update tests/xslt30/static.txt
#
# Usage: tests/test_xslt30_static.sh BUILD_DIR OUTPUT_DIR

BUILD=$1
OUTPUT=$2

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_xslt30_static.sh BUILD_DIR OUTPUT_DIR"
    exit 1
fi

mkdir -p "$OUTPUT"
CC=$(sed -n 's/^CC:=//p' "$(dirname "$BUILD")/spec.mk" 2>/dev/null)
CC=${CC:-cc}
$CC -O1 -Wall -Isrc/main/c -o "$OUTPUT/xslt30_static" tests/xslt30/xslt30_static.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1
RC=0
"$OUTPUT/xslt30_static" tests/xslt30/static.txt || RC=1
"$OUTPUT/xslt30_static" tests/xslt30/run.txt || RC=1
exit $RC
