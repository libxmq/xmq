#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The start of every tests/test_category_*.sh, it is sourced by them. A category is run by
# tests/test.sh, or alone:
#
#   tests/test_category_yaml.sh BUILD_DIR OUTPUT_DIR [FILTER]
#   eg  tests/test_category_yaml.sh build/default/release build/test_x86_64-pc-linux-gnu_release/yaml
#
# It sets PROG, LIB, OUTPUT, FILTER, WINDOWS, FULL and what is in spec.inc. The files of a
# category are run with run_files. OUTPUT is only used by this category.
#
# FILTER is a regular expression. It selects the test files, and the test scripts, by name, and
# also the cases inside the scripts that are run with run_cases, which get it in XMQ_TEST_FILTER.
# When it is used for all categories (XMQ_TEST_NAMES_ONLY=true, make test FILTER=foo without a
# CATEGORY) only the names of files and scripts are matched, to not build the test programs of
# every category to look for a case.
#
# The tests are counted, see tests/common.sh. After a failure the rest of the category is only
# counted, with XMQ_TEST_CONTINUE=true it is run. The exit code is 1 when a failure ended it.

BUILD=$1
OUTPUT=$2
FILTER=$3

if [ -z "$BUILD" ] || [ -z "$OUTPUT" ]
then
    echo "Usage: $0 build_dir output_dir [filter]"
    exit 1
fi

# Some tests change directory.
BUILD=$(cd "$BUILD" && pwd) || exit 1
mkdir -p "$OUTPUT"
OUTPUT=$(cd "$OUTPUT" && pwd) || exit 1

SPEC=$(dirname "$BUILD")/spec.inc
if [ ! -f "$SPEC" ]
then
    SPEC=$BUILD/spec.inc
    if [ ! -f "$SPEC" ]
    then
        echo "Cannot find spec.inc file: $SPEC"
        echo "Please run configure."
        exit 1
    fi
fi

. $SPEC

. tests/common.sh
unset XMQ_TEST_FILTER
# The number of tests is counted by a run of this script that runs nothing.
if [ "$XMQ_TEST_COUNT_ONLY" != "true" ]
then
    start_counts
    PARENT=$PARENT_COUNTS
    XMQ_TEST_COUNT_ONLY=true "$0" "$BUILD" "$OUTPUT.count" > /dev/null 2>&1
    XMQ_TEST_TOTAL=$(awk '{ n += $2 } END { print n + 0 }' "$XMQ_TEST_COUNTS")
    export XMQ_TEST_TOTAL
    rm -rf "$XMQ_TEST_COUNTS" "$OUTPUT.count" "$OUTPUT.count.bin"
    XMQ_TEST_COUNTS=$PARENT
fi
start_counts
XMQ_TEST_CATEGORY=$(basename "$0" .sh)
export XMQ_TEST_CATEGORY=${XMQ_TEST_CATEGORY#test_category_}
failed_count()
{
    awk '$1 == "failed" { n += $2 } END { print n + 0 }' "$XMQ_TEST_COUNTS"
}

ABORTED=false
finish()
{
    local rc=$? done
    # The script ended before all the tests were counted, eg a test program that does not compile.
    if [ "$XMQ_TEST_COUNT_ONLY" != "true" ] || [ "$ABORTED" = "true" ]
    then
        done=$(awk '{ n += $2 } END { print n + 0 }' "$XMQ_TEST_COUNTS")
        if [ "$done" -lt "${XMQ_TEST_TOTAL:-0}" ]
        then
            if [ "$(failed_count)" = "0" ]
            then
                printERROR "ended after $done of $XMQ_TEST_TOTAL tests (exit code $rc)"
                count_test failed
                done=$((done+1))
            fi
            count_test skipped $((XMQ_TEST_TOTAL-done))
        fi
    fi
    end_counts
    if [ "$ABORTED" = "true" ]; then rc=1; fi
    exit $rc
}
trap finish EXIT

PROG=$BUILD/xmq
LIB=$BUILD/libxmq.so
# The Java xmq that some tests compare with, starting java is slow.
XMQJ=build/xmqj
if [ "$XMQ_TEST_FAST" = "true" ]; then XMQJ=none; fi
export XMQJ

# A windows build (eg i686-w64-mingw32) has xmq.exe, it is run with wine (or $WINE), see below.
WINDOWS=false
if [ ! -f "$PROG" ] && [ -f "$BUILD/xmq.exe" ]
then
    WINDOWS=true
fi

# With valgrind PROG is a script too. Counting the tests does not need it.
if [ -n "$USE_VALGRIND" ] && [ "$XMQ_TEST_COUNT_ONLY" != "true" ]
then
    mkdir -p "$OUTPUT.bin/valgrind"
    printf '#!/bin/sh\nexec %s "%s" "$@"\n' "$USE_VALGRIND" "$PROG" > "$OUTPUT.bin/valgrind/xmq"
    chmod a+x "$OUTPUT.bin/valgrind/xmq"
    # Some tests compile a program with the library next to PROG, with the CC of spec.mk.
    ln -sf "$BUILD/libxmq.a" "$BUILD/libxmq.so" "$OUTPUT.bin/valgrind"
    ln -sf "$(dirname "$BUILD")/spec.mk" "$OUTPUT.bin"
    PROG=$OUTPUT.bin/valgrind/xmq
fi

# For a windows build PROG is a script that runs xmq.exe with wine, so that the tests can use
# it as any xmq binary.
if [ "$WINDOWS" = "true" ]
then
    EXE="$(cd "$BUILD" && pwd)/xmq.exe"
    mkdir -p "$OUTPUT.bin/wine"
    printf '#!/bin/sh\nexec %s "%s" "$@"\n' "${WINE:-wine}" "$EXE" > "$OUTPUT.bin/wine/xmq"
    chmod a+x "$OUTPUT.bin/wine/xmq"
    PROG="$OUTPUT.bin/wine/xmq"
    # libxmq.so is an empty placeholder on windows, the test programs link the static library.
    LIB=$BUILD/libxmq.a
fi
# The test scripts skip what is not implemented on windows, eg running other programs.
export XMQ_TEST_WINDOWS=$WINDOWS
# A 32 bit build (from the host of the configure, eg i686-w64-mingw32) has less memory,
# some tests use smaller inputs there.
case "$CONF_NAME" in i?86-*|armv7*|arm-*|wasm32-*) XMQ_TEST_32BIT=true ;; *) XMQ_TEST_32BIT=false ;; esac
export XMQ_TEST_32BIT

# The optional parts compiled into xmq (see xmq --features and the XMQ_NO_... defines in
# xmq.h). Tests that need an excluded part are skipped.
FEATURES=" $($PROG --features 2> /dev/null) "
has_feature()
{
    case "$FEATURES" in *" $1 "*) return 0 ;; esac
    return 1
}
if ! has_feature xmq-printing
then
    printSKIP "$(basename "$0" .sh), xmq printing is excluded (XMQ_NO_XMQ_PRINTING) and the tests print xmq"
    count_test skipped
    exit 0
fi
FULL=true
for f in json yaml xslt xsd ixml html xpath31 xslt30; do has_feature $f || FULL=false; done
# needs_features file: false (and a SKIP line) when the test file uses an excluded part.
needs_features()
{
    # Match the file name and the content.
    uses() { echo "$1" | grep -q -i -E -e "$2" || grep -q -i -E -e "$2" "$1"; }
    # json is also recognized by its content: a line starting with "key":
    if ! has_feature json && uses "$1" 'json|^[[:space:]]*"[^"]*"[[:space:]]*:'; then printSKIP "$1 (needs json)"; return 1; fi
    if ! has_feature yaml && uses "$1" 'yaml|\.yml'; then printSKIP "$1 (needs yaml)"; return 1; fi
    if ! has_feature xslt && uses "$1" 'transform|xsl'; then printSKIP "$1 (needs xslt)"; return 1; fi
    if ! has_feature xsd && uses "$1" 'validate|xsd|XMLSchema'; then printSKIP "$1 (needs xsd)"; return 1; fi
    if ! has_feature ixml && uses "$1" 'ixml|^IXML'; then printSKIP "$1 (needs ixml)"; return 1; fi
    if ! has_feature xpath31 && uses "$1" 'select3'; then printSKIP "$1 (needs xpath31)"; return 1; fi
    if ! has_feature xslt30 && uses "$1" 'xslt30'; then printSKIP "$1 (needs xslt30)"; return 1; fi
    # html, not htmq or render-html (they are xmq).
    if ! has_feature html && uses "$1" 'to-html|--html|\.html?\b|<html|doctype html|method="html"|method=.html'; then printSKIP "$1 (needs html)"; return 1; fi
    # Running a shell command (for-each --shell) is not implemented on windows.
    if [ "$WINDOWS" = "true" ] && uses "$1" '--shell'; then printSKIP "$1 (--shell is not implemented on windows)"; return 1; fi
    return 0
}

# A test failed: the rest is only counted and the exit code is 1, which ends the whole run.
aborted()
{
    if [ "$XMQ_TEST_CONTINUE" = "true" ]; then echo "Testing continues"; return; fi
    echo "Testing aborted"
    ABORTED=true
    export XMQ_TEST_COUNT_ONLY=true
}

# wanted name: does FILTER select the name of a file or script.
wanted()
{
    [ "$XMQ_TEST_COUNT_ONLY" != "true" ] && [[ "$1" =~ $FILTER ]]
}

# run_file script file: run the test script on the file, if FILTER selects it and xmq has the parts it needs.
run_file()
{
    if ! wanted "$2" || ! needs_features "$2"
    then
        count_test skipped
        return 0
    fi
    if "$1" "$PROG" "$OUTPUT" "$2"
    then
        count_test ok
    else
        count_test failed
        return 1
    fi
}

# run_files script file...: run each file, a failure ends the category.
run_files()
{
    local script=$1 i
    shift
    for i in "$@"; do run_file "$script" "$i" || aborted; done
}

# run_all_files script file...: the same, but a failure is only printed and counted.
run_all_files()
{
    local script=$1 i
    shift
    for i in "$@"; do run_file "$script" "$i"; done
}

# run_script [-k] feature script argument...: a test that is not one file, it is counted as one
# test and FILTER must match its name. The feature is a part of xmq that it needs, or "" when it
# needs none. With -k a failure is only printed and counted.
run_script()
{
    local keep=false
    if [ "$1" = "-k" ]; then keep=true; shift; fi
    local feature=$1
    shift
    if ! wanted "$1"; then count_test skipped; return; fi
    if [ -n "$feature" ] && ! has_feature "$feature"
    then
        printSKIP "$1 (needs $feature)"
        count_test skipped
        return
    fi
    if "$@"
    then
        count_test ok
    else
        count_test failed
        if [ "$keep" = "false" ]; then aborted; fi
    fi
}

# run_cases feature script argument...: the same for a script that selects and counts its own
# cases, see tests/common.sh. When FILTER matches the name of the script all the cases are run.
run_cases()
{
    local feature=$1
    shift
    if [ -n "$feature" ] && ! has_feature "$feature"
    then
        printSKIP "$1 (needs $feature)"
        count_test skipped
        return
    fi
    if ! wanted "$1" && { [ "$XMQ_TEST_COUNT_ONLY" = "true" ] || [ "$XMQ_TEST_NAMES_ONLY" = "true" ]; }
    then
        # Nothing is tested, what the script prints about its zero cases is not interesting.
        XMQ_TEST_COUNT_ONLY=true "$@" > /dev/null
        return
    fi
    local before rc cases=$FILTER
    if [[ "$1" =~ $FILTER ]]; then cases=""; fi
    before=$(failed_count)
    XMQ_TEST_FILTER=$cases "$@"
    rc=$?
    if [ "$rc" != "0" ]
    then
        # It failed before or after its cases, eg when compiling the test program.
        if [ "$(failed_count)" = "$before" ]; then count_test failed; fi
        aborted
    fi
}
