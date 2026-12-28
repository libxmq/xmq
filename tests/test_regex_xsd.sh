#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the regular expressions of XPath 3.1 (xml_xpath31_regex) in their XSD mode with
# the XSD regular expressions of xml_xsd10_regexp (the libxml2 automaton used by the XSD
# validation) on the libxml2 suite and a generated corpus, see
# tests/regex/xsd_regex_compare.c. Every case is classified in OUTPUT_DIR/results.txt;
# the expressions where the two differ on purpose are listed, with the reason, in
# tests/regex/expected_differences.txt.
#
# Usage: tests/test_regex_xsd.sh BUILD_DIR OUTPUT_DIR [count:seed]

. "$(dirname "$0")/common.sh"

BUILD=$1
OUTPUT=$2
CORPUS=${3:-20000:1}

if [ -z "$OUTPUT" ] || [ -z "$BUILD" ]
then
    echo "Usage: tests/test_regex_xsd.sh BUILD_DIR OUTPUT_DIR [count:seed]"
    exit 1
fi

mkdir -p "$OUTPUT"
# Build with the compiler that built libxmq, CC in the spec.mk of the build (build/<host>/spec.mk
# for build/<host>/release), eg aarch64-linux-gnu-gcc for a cross build, otherwise cc.
CC=$(sed -n 's/^CC:=//p' "$(dirname "$BUILD")/spec.mk" 2>/dev/null)
CC=${CC:-cc}
$CC -O1 -Wall -Isrc/main/c -o "$OUTPUT/xsd_regex_compare" tests/regex/xsd_regex_compare.c $(./tests/xmq_link_libs.sh "$BUILD") || exit 1
# timeout is gtimeout (coreutils) on macOS, without either the comparison runs without a limit.
TIMEOUT=""
if command -v timeout > /dev/null; then TIMEOUT="timeout 600"; elif command -v gtimeout > /dev/null; then TIMEOUT="gtimeout 600"; fi
if $TIMEOUT "$OUTPUT/xsd_regex_compare" tests/libxml2/test/regexp "$CORPUS" tests/regex/expected_differences.txt "$OUTPUT/results.txt"
then
    printOK --counted "regex xsd comparison"
else
    printERROR --counted "regex xsd comparison, see $OUTPUT/results.txt"
    exit 1
fi
