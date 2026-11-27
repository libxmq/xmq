#!/bin/sh
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

# Run the tests of libxmq for javascript (make libxmq_js) with node:
#   tests/test_libxmq_js.sh build/libxmq_js build/libxmq_js/test_output
# Every tests/libxmq_js/test_*.mjs gets the package directory and the output directory
# as arguments and prints OK: or ERR: lines. Then the existing test runners of the C xmq
# run with tests/libxmq_js_cli.mjs as the xmq binary, for the tests that it supports:
#   tests/test_single.sh, tests/test_pipes.sh  tokenize --type=debugtokens and debugcontent
#                 of tests/[0-9][0-9][0-9]_*.test and tests/pipe_*.test
#   tests/test_error.sh  the parse errors of tests/error_*.test
#   tests/test_formatting.sh  the XMQ section of tests/format_*.test (pretty printing),
#                 the COMPACT section is not checked (no compact printing yet, the
#                 test runs on a copy where it is IGNORE)
# A test that needs something outside the subset of the cli (it prints "libxmq_js_cli: not
# supported: REASON") is not run: it is listed with the reason in OUTPUT/not_run.txt. Not
# supported, so not run at all:
#   tests/test_special_011_tokenize.sh  tokenize --type=tex and terminal, the colors of tex
#                 and terminals are not part of libxmq for javascript (the html part is
#                 compared with C by test_013_tokenize_html).
#   The other runners (backforth_*, cmd_*, json_*, yaml_*, ixml_*, xslt_*, xsd_*...):
#                 they convert between formats, change the document or need parsers that
#                 the library does not have (xml/html/json/yaml text, ixml, xslt, xsd).
# A test that fails as expected is listed with the reason in
# tests/libxmq_js/format_expected_differences.txt (name|reason), it fails the run if it
# passes.
# Html input of the format tests is not supported: the C html parser builds another DOM
# than a browser does (an implied doctype, html and body), test_007_print_dom prints the
# html DOM of C instead.

BUILD="$1"
OUTPUT="$2"

if [ -z "$BUILD" ] || [ -z "$OUTPUT" ]
then
    echo "Usage: tests/test_libxmq_js.sh build/libxmq_js build/libxmq_js/test_output"
    exit 1
fi

if [ ! -f "$BUILD/package/esm/index.js" ]
then
    echo "tests/test_libxmq_js.sh: $BUILD/package not found, run make libxmq_js"
    exit 1
fi

if ! command -v node > /dev/null
then
    echo "tests/test_libxmq_js.sh: node not found"
    exit 1
fi

rm -rf "$OUTPUT"
mkdir -p "$OUTPUT"

# The tests find @xmldom/xmldom in the tools of the build.
NODE_PATH="$(realpath "$BUILD/tools/node_modules")"
export NODE_PATH

status=0
for t in tests/libxmq_js/test_*.mjs
do
    node "$t" "$BUILD/package" "$OUTPUT" || status=1
done

# The xmq binary for the existing runners.
PROG="$(realpath "$OUTPUT")/xmq"
printf '#!/bin/sh\nLIBXMQ_JS="%s" exec node "%s" "$@"\n' "$(realpath "$BUILD/package")" "$(realpath tests/libxmq_js_cli.mjs)" > "$PROG"
chmod +x "$PROG"

NOT_RUN="$OUTPUT/not_run.txt"
: > "$NOT_RUN"
echo "tests/test_special_011_tokenize.sh|tokenize --type=tex and terminal (the html part is test_013_tokenize_html)" >> "$NOT_RUN"

# run_suite runner test_files...: prints the failures and one summary line. A test that
# fails since the cli does not support what it needs is listed in not_run.txt.
run_suite()
{
    runner="$1"
    shift
    ok=0
    failed=0
    not_run=0
    expected=0
    for t in "$@"
    do
        name=$(basename "$t" .test)
        listed=$(grep -c "^$name|" tests/libxmq_js/format_expected_differences.txt)
        if out=$("$runner" "$PROG" "$OUTPUT/suites" "$t" 2>&1) && echo "$out" | grep -q '^OK'
        then
            if [ "$listed" != 0 ]
            then
                failed=$((failed+1))
                echo "ERR: $name passes, remove it from tests/libxmq_js/format_expected_differences.txt"
            else
                ok=$((ok+1))
            fi
        elif [ "$listed" != 0 ]
        then
            expected=$((expected+1))
        elif reason=$(echo "$out" | grep -m 1 '^libxmq_js_cli: not supported: ')
        then
            not_run=$((not_run+1))
            echo "$(basename "$t")|${reason#libxmq_js_cli: not supported: }" >> "$NOT_RUN"
        else
            failed=$((failed+1))
            echo "$out"
        fi
    done
    if [ "$failed" = 0 ]
    then
        echo "OK: $runner with libxmq_js ($ok tests, $expected expected differences, $not_run not run)"
    else
        echo "ERR: $runner with libxmq_js ($ok ok, $failed failed, $expected expected differences, $not_run not run)"
        status=1
    fi
}

run_suite tests/test_single.sh tests/[0-9][0-9][0-9]_*.test
run_suite tests/test_pipes.sh tests/pipe_*.test
run_suite tests/test_error.sh tests/error_*.test

# The format tests without their COMPACT section.
FORMAT="$OUTPUT/format_tests"
mkdir -p "$FORMAT"
for t in tests/format_*.test
do
    awk '/^COMPACT$/ { print; print "IGNORE"; skip = 1; next } /^XMQ$/ { skip = 0 } !skip { print }' "$t" > "$FORMAT/$(basename "$t")"
done
run_suite tests/test_formatting.sh "$FORMAT"/format_*.test

echo "Not run: $(wc -l < "$NOT_RUN") tests, see $NOT_RUN"

exit $status
