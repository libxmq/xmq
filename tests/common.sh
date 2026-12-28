# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Included by all the test scripts: print the result of a test, select and count test cases.
# printOK and printERROR work in any sh, begin_case, matches and selected need bash.
#
#   printOK format_004_aligns compact       prints  OK  format 4/27 format_004_aligns compact
#   printERROR format_005_foo               prints  ERROR  format 5/27 1 format_005_foo
#
# format is the category, 5/27 is the test 5 of the 27 of the category and 1 the number of errors
# so far. On a terminal OK is black on light green, ERROR and the number of errors white on red,
# otherwise the output is the same without colors. The category and the numbers are left out when
# a test script is run by itself.
#
# A run ends with the lines
#
#   #tests=123 #skipped=20 #ok=100 #failed=3
#   OK=100 ERROR=3
#
# #tests does not depend on FILTER, so with a FILTER that never matches the number of tests of a
# run is known in advance: make test CATEGORY=xsd_regex FILTER=will_never_match
#
# In the environment:
#   XMQ_TEST_COUNTS           the file where the counts are collected, lines with a kind (ok, failed
#                             or skipped) and a number. Without it nothing is counted.
#   XMQ_TEST_TOTAL            the number of tests that are counted in this file.
#   XMQ_TEST_CATEGORY         the category that is run.
#   XMQ_TEST_FILTER           a regular expression, only the cases that match are run.
#   XMQ_TEST_COUNT_ONLY=true  run nothing, count all the cases as skipped.
#
#   XMQ_TEST_FAST=true        make test_fast: no comparisons with xmqj and markup-blitz.
#   XMQ_TEST_LIVE=true        set by the queue (tests/run_job.sh): the output goes to a log, and the
#                             results also to fd 3, in color with XMQ_TEST_COLOR=true. The errors
#                             are also written to the file XMQ_TEST_ERRORS.
#
# The test programs in C do the same with src/main/c/test_filter.h.

# print_result label color --counted|test...: --counted is for the summary of cases that have
# already been counted, otherwise the test is counted after it has been printed.
print_result()
{
    _label=$1 _color=$2 _counted=false
    shift 2
    if [ "$1" = "--counted" ]; then _counted=true; shift; fi
    _numbers=""
    if [ -n "$XMQ_TEST_COUNTS" ] && [ -n "$XMQ_TEST_TOTAL" ]
    then
        # The errors are printed after a space.
        _numbers=$(awk -v total="$XMQ_TEST_TOTAL" -v counted="$_counted" -v label="$_label" '
            { n += $2 } $1 == "failed" { e += $2 } $1 == "ok" { ok += $2 }
            END {
                if (counted == "true" && label == "OK" && !ok) { print "none"; exit }
                if (counted == "false") { n++; if (label == "ERROR") e++ }
                if (n > total) n = total
                printf "%d/%d%s", n, total, e ? " " e : ""
            }' "$XMQ_TEST_COUNTS")
        if [ "$_numbers" = "none" ]; then return 0; fi
    fi
    _errors=""
    case "$_numbers" in *" "*) _errors=${_numbers#* } ;; esac
    _numbers=${_numbers% *}
    _label=" $_label "
    _plain="$_label${XMQ_TEST_CATEGORY:+ $XMQ_TEST_CATEGORY}${_numbers:+ $_numbers}${_errors:+ $_errors} $*"
    _colored=$_plain
    if [ -t 1 ] || [ "$XMQ_TEST_COLOR" = "true" ]
    then
        if [ -n "$_errors" ]; then _errors=$(printf '\033[97;41m%s\033[0m' "$_errors"); fi
        _label=$(printf '\033[%sm%s\033[0m' "$_color" "$_label")
        _colored="$_label${XMQ_TEST_CATEGORY:+ $XMQ_TEST_CATEGORY}${_numbers:+ $_numbers}${_errors:+ $_errors} $*"
    fi
    if [ -t 1 ]; then printf '%s\n' "$_colored"; else printf '%s\n' "$_plain"; fi
    # The queue shows the lines of all the running categories and lists the errors at the end.
    if [ "$XMQ_TEST_LIVE" = "true" ]
    then
        printf '%s\n' "$_colored" >&3
        if [ "$_color" = "97;41" ]; then printf '%s\n' "$_colored" >> "$XMQ_TEST_ERRORS"; fi
    fi
}

printOK()
{
    print_result OK "30;102" "$@"
}

printERROR()
{
    print_result ERROR "97;41" "$@"
}

# printSKIP text: why something is not tested, eg the category or a file.
printSKIP()
{
    echo "SKIP: $*"
    if [ "$XMQ_TEST_LIVE" = "true" ]; then echo "SKIP: $*" >&3; fi
}

# start_counts and end_counts surround the tests that are counted together. They can be nested,
# the outermost end_counts prints the sum. FAILED_TESTS is then the number of failed tests.
start_counts()
{
    PARENT_COUNTS=$XMQ_TEST_COUNTS
    XMQ_TEST_COUNTS=$(mktemp "${TMPDIR:-/tmp}/xmq_counts.XXXXXX") || exit 1
    export XMQ_TEST_COUNTS
}

end_counts()
{
    awk '{ n[$1] += $2 } END { for (k in n) print k, n[k] }' "$XMQ_TEST_COUNTS" > "$XMQ_TEST_COUNTS.sum"
    mv "$XMQ_TEST_COUNTS.sum" "$XMQ_TEST_COUNTS"
    FAILED_TESTS=$(awk '$1 == "failed" { print $2 }' "$XMQ_TEST_COUNTS")
    FAILED_TESTS=${FAILED_TESTS:-0}
    if [ -n "$PARENT_COUNTS" ]; then cat "$XMQ_TEST_COUNTS" >> "$PARENT_COUNTS"; fi
    if [ -z "$PARENT_COUNTS" ]
    then
        awk '{ n[$1] = $2 } END { printf "#tests=%d #skipped=%d #ok=%d #failed=%d\n", n["skipped"] + n["ok"] + n["failed"], n["skipped"], n["ok"], n["failed"] }' "$XMQ_TEST_COUNTS"
        _ok=OK=$(awk '$1 == "ok" { n = $2 } END { print n + 0 }' "$XMQ_TEST_COUNTS")
        _failed=ERROR=$FAILED_TESTS
        if [ -t 1 ]
        then
            _ok=$(printf '\033[30;102m%s\033[0m' "$_ok")
            _failed=$(printf '\033[97;41m%s\033[0m' "$_failed")
        fi
        if [ "$FAILED_TESTS" = "0" ]; then echo "$_ok"; else echo "$_ok $_failed"; fi
    fi
    rm -f "$XMQ_TEST_COUNTS"
    XMQ_TEST_COUNTS=$PARENT_COUNTS
}

# count_test ok|failed|skipped [number]
count_test()
{
    if [ -n "$XMQ_TEST_COUNTS" ]; then echo "$1 ${2:-1}" >> "$XMQ_TEST_COUNTS"; fi
}

# matches name regexp: an empty regexp matches everything. It is tested here, since the regular
# expressions of macos do not accept an empty one.
matches()
{
    [ -z "$2" ] || [[ "$1" =~ $2 ]]
}

# selected name: is the case to be run, otherwise it is counted as skipped.
selected()
{
    if [ "$XMQ_TEST_COUNT_ONLY" != "true" ] && matches "$1" "$XMQ_TEST_FILTER"; then return 0; fi
    count_test skipped
    return 1
}

# For a case that can fail in several places: begin_case name [text] (false if it is not
# selected), fail_case when something is wrong. It is counted by the next begin_case, or by
# end_case, which prints the text with printOK if nothing failed.
CASE=""
begin_case()
{
    end_case
    selected "$1" || return 1
    CASE=ok
    CASE_TEXT=$2
}

fail_case()
{
    CASE=failed
}

end_case()
{
    if [ "$CASE" = "ok" ] && [ -n "$CASE_TEXT" ]; then printOK "$CASE_TEXT"; fi
    if [ -n "$CASE" ]; then count_test "$CASE"; fi
    CASE=""
}

# needs_missing need...: print the first one that is missing, a variable
# with its value (TEST_KAFFEPOT=true), a path (with a /) or else a command.
needs_missing()
{
    local n
    for n in "$@"
    do
        case "$n" in
            *=*) [ "$(printenv "${n%%=*}")" = "${n#*=}" ] || { echo "$n"; return; } ;;
            "~/"*) [ -e "$HOME/${n#??}" ] || { echo "$n"; return; } ;;
            */*) [ -e "$n" ] || { echo "$n"; return; } ;;
            *) command -v "$n" > /dev/null || { echo "$n"; return; } ;;
        esac
    done
}

# setup_binary release|debug|asan|valgrind|fil: set TYPE, the directory with the binaries in
# build/HOST, NO_ASLR, a prefix for the test commands, and USE_VALGRIND.
setup_binary()
{
    TYPE=$1
    NO_ASLR=""
    unset USE_VALGRIND
    case "$1" in
        fil) TYPE=release ;;
        valgrind) TYPE=debug; export USE_VALGRIND="valgrind -q --tool=memcheck --leak-check=full" ;;
    esac
    # libasan needs address randomization disabled. When it is enabled system wide, the tests are
    # run with "setarch -R", which disables it for them (and their children) without root.
    if [ "$(cat /proc/sys/kernel/randomize_va_space 2> /dev/null || echo 0)" != "0" ]
    then
        if setarch "$(uname -m)" -R true 2> /dev/null
        then
            NO_ASLR="setarch $(uname -m) -R"
        elif [ "$1" = "asan" ]
        then
            echo "Please disable address randomization for libasan to work! make disable_address_randomization"
            exit 1
        fi
    fi
}
