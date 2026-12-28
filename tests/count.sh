# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Counting and selecting test cases, sourced by the test scripts (bash).
#
# A run ends with the line #tests=123 #skipped=20 #ok=102 #failed=1. #tests does not depend on
# FILTER, so with a FILTER that never matches the number of tests of a run is known in advance:
#
#   make test CATEGORY=xsd_regex FILTER=will_never_match
#
# In the environment:
#   XMQ_TEST_COUNTS           the file where the counts are collected, lines with a kind (ok, failed
#                             or skipped) and a number. Without it nothing is counted. The one that
#                             creates it, with start_counts, prints the sum with end_counts.
#   XMQ_TEST_FILTER           a regular expression, only the cases that match are run.
#   XMQ_TEST_COUNT_ONLY=true  run nothing, count all the cases as skipped.
#
# The test programs in C do the same with src/main/c/test_filter.h.

COUNTS_OWNER=false
start_counts()
{
    if [ -n "$XMQ_TEST_COUNTS" ]; then return; fi
    XMQ_TEST_COUNTS=$(mktemp "${TMPDIR:-/tmp}/xmq_counts.XXXXXX") || exit 1
    export XMQ_TEST_COUNTS
    COUNTS_OWNER=true
}

end_counts()
{
    if [ "$COUNTS_OWNER" != "true" ]; then return; fi
    awk '{ n[$1] += $2 } END { printf "#tests=%d #skipped=%d #ok=%d #failed=%d\n", n["skipped"] + n["ok"] + n["failed"], n["skipped"], n["ok"], n["failed"] }' "$XMQ_TEST_COUNTS"
    rm -f "$XMQ_TEST_COUNTS"
    COUNTS_OWNER=false
}

# count_test ok|failed|skipped [number]
count_test()
{
    if [ -n "$XMQ_TEST_COUNTS" ]; then echo "$1 ${2:-1}" >> "$XMQ_TEST_COUNTS"; fi
}

# selected name: is the case to be run, otherwise it is counted as skipped.
selected()
{
    if [ "$XMQ_TEST_COUNT_ONLY" != "true" ] && [[ "$1" =~ $XMQ_TEST_FILTER ]]; then return 0; fi
    count_test skipped
    return 1
}

# For a case that can fail in several places: begin_case name (false if it is not selected),
# fail_case when something is wrong. It is counted by the next begin_case, or by end_case.
CASE=""
begin_case()
{
    end_case
    selected "$1" || return 1
    CASE=ok
}

fail_case()
{
    CASE=failed
}

end_case()
{
    if [ -n "$CASE" ]; then count_test "$CASE"; fi
    CASE=""
}
