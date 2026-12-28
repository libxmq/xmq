#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the tests, this is make test, testd, testa, testv, test_fast and test_all. make has already
# built the binaries.
#
#   make test                                          all of a plain make test
#   make test CATEGORY="yaml json qt3"                 only these categories
#   make test CATEGORY=xsd_regex FILTER='\{2\}'        only the matching cases of a category
#   make test CATEGORY=xsd_regex BINARY="asan debug"   with these binaries
#   make test JOBS=1                                   one test at a time, stops at a failure
#
# The categories are run at the same time: a queue with a job for each category and binary, the
# slowest first, where JOBS of them (default all cores) are running. A job writes its output to
# build/test_HOST_BINARY/CATEGORY.log, only the results are shown while it runs. A failure does
# not stop the others, the errors are listed at the end. The files of a job are in
# build/test_HOST_BINARY/CATEGORY, where HOST is the name of the build directory, eg
# build/test_x86_64-pc-linux-gnu_asan/yaml.
#
# The categories that are make targets are run last, one after the other. They may build, and
# they write where they always do.
#
# From the environment:
#   BINARY    one or more of release (default), debug, asan, valgrind (the debug binaries run with
#             valgrind) and fil (the release built with Fil-C, configure it with
#             CC=/opt/fil/bin/filcc).
#             The Fil-C build is tested only by BINARY=fil, or with the word filc: make test filc.
#   CATEGORY  categories of tests/categories.txt. Without it all the parts of make test are run,
#             with another BINARY than release only those that are marked test.sh there.
#   FILTER    a regular expression that selects tests, see tests/category_common.sh.
#   RUN       a name, run in a copy in build/RUN, see scripts/run_tests_in_copy.sh.
#   JOBS      the number of jobs that run at the same time.
#   XMQ_TEST_FAST=true  make test_fast: the categories that are marked fast in categories.txt,
#             without the comparisons with xmqj and markup-blitz.
#
# The last lines are the number of tests, see tests/common.sh.
#
# Usage: tests/run_tests.sh BUILD_DIR...   the build/HOST directories
#        tests/run_tests.sh --list         list the categories

. tests/common.sh

error()
{
    echo "tests/run_tests.sh: $*"
    exit 1
}

# field N TAG: the field of the category in categories.txt.
field()
{
    awk -F'|' -v n="$1" -v tag="$2" '{ t = $1; gsub(/ /, "", t) } t == tag { v = $n; gsub(/^ +| +$/, "", v); print v }' tests/categories.txt
}

# All the tags in the order of the file.
tags()
{
    awk -F'|' '$1 ~ /^[a-z]/ { gsub(/ /, "", $1); print $1 }' tests/categories.txt
}

if [ "$1" = "--list" ]
then
    awk -F'|' '$1 ~ /^[a-z]/ { gsub(/ /, "", $1); gsub(/ /, "", $2); gsub(/ /, "", $4); sub(/^ /, "", $6); printf "%-27s %-32s %-5s %s\n", $1, $2, $4, $6 }' tests/categories.txt
    exit 0
fi

BINARY=${BINARY:-release}
for b in $BINARY
do
    case "$b" in
        release|debug|asan|valgrind|fil) ;;
        *) error "BINARY=$b must be release, debug, asan, valgrind or fil" ;;
    esac
done
MANY=false
if [ "$(echo $BINARY | wc -w)" -gt 1 ]; then MANY=true; fi

matches "" "$FILTER" 2> /dev/null
if [ $? = 2 ]; then error "FILTER=$FILTER is not a regular expression"; fi

TARGETS=""
for c in $CATEGORY
do
    where=$(field 2 "$c")
    case "$where" in
        '') error "unknown CATEGORY $c, it can be:" $(tags) ;;
        test.sh|test) ;;
        *)
            case " $BINARY " in *" release "*) ;; *) error "CATEGORY $c runs make $where, which has only the release binaries" ;; esac
            [ -z "$RUN$XMQ_TEST_COPY" ] || error "CATEGORY $c runs make $where, which does not work with RUN"
            TARGETS="$TARGETS $c"
            ;;
    esac
done
export CATEGORY FILTER

if [ -z "$JOBS" ]; then JOBS=$(nproc 2> /dev/null || getconf _NPROCESSORS_ONLN 2> /dev/null || echo 4); fi
case "$JOBS" in ''|*[!0-9]*|0) error "JOBS=$JOBS must be a number" ;; esac

if [ -n "$RUN" ]
then
    if [ "$MANY" = "true" ] || [ "$BINARY" = "valgrind" ]; then error "RUN works with one of release, debug, asan and fil"; fi
    setup_binary "$BINARY"
    export JOBS
    exec scripts/run_tests_in_copy.sh "$RUN" "$TYPE" "$FILTER" "$@"
fi

# The pairs of a binary and a build directory. The Fil-C build is a build directory of its own
# next to the others.
ONLY_FIL=true
for dir in "$@"
do
    case "$dir" in *-filc-*) ;; *) ONLY_FIL=false ;; esac
done
PAIRS=()
for b in $BINARY
do
    setup_binary "$b"
    found=false
    for dir in "$@"
    do
        case "$b $dir" in
            "fil "*-filc-*) ;;
            "fil "*) continue ;;
            *-filc-*) if [ "$ONLY_FIL" = "false" ]; then continue; fi ;;
        esac
        # make test_all has several hosts and binaries, but not all of them are built.
        if [ "$XMQ_TEST_BUILT_ONLY" = "true" ] && [ ! -x "${dir%/}/$TYPE/xmq" ]; then continue; fi
        found=true
        PAIRS+=("$b ${dir%/}")
    done
    if [ "$found" = "false" ] && [ "$b" = "fil" ]; then error "there is no Fil-C build, run: CC=/opt/fil/bin/filcc ./configure"; fi
done

# wanted BINARY TAG: is the category to be run with the binary.
wanted()
{
    local where
    where=$(field 2 "$2")
    if [ -n "$CATEGORY" ]
    then
        case " $CATEGORY " in *" $2 "*) ;; *) return 1 ;; esac
    elif [ "$XMQ_TEST_FAST" = "true" ]
    then
        [ "$(field 4 "$2")" = "fast" ] || return 1
    elif [ "$where" = "test" ] && [ "$1" != "release" ]
    then
        return 1
    fi
    case "$where" in test.sh|test) ;; *) return 1 ;; esac
    # These compile the library themselves, once is enough.
    case "$2" in libxml2|libxslt|fuzz_regressions) [ "$1" = "${BINARY%% *}" ] || return 1 ;; esac
    return 0
}

# Without a CATEGORY a FILTER matches only the names of test files and scripts.
if [ -z "$CATEGORY" ]; then export XMQ_TEST_NAMES_ONLY=true; fi

export XMQ_TEST_FILTER=$FILTER
start_counts
RC=0
echo "Running $BINARY tests"

if [ "$JOBS" = "1" ]
then
    for pair in ${PAIRS[@]+"${PAIRS[@]}"}
    do
        b=${pair%% *}
        dir=${pair#* }
        setup_binary "$b"
        LIST=""
        for t in $(tags); do if wanted "$b" "$t"; then LIST="$LIST $t"; fi; done
        if [ -z "$LIST" ]; then continue; fi
        if ! env CATEGORY="$LIST" $NO_ASLR tests/test.sh "$dir/$TYPE" "$PWD/build/test_$(basename "$dir")_$b" "$FILTER"
        then
            RC=1
            export XMQ_TEST_COUNT_ONLY=true
        fi
    done
else
    # The jobs, the slowest first. The bash 3.2 of macos needs the ( in a case inside $( ).
    QUEUE=$(
        for pair in ${PAIRS[@]+"${PAIRS[@]}"}
        do
            b=${pair%% *}
            case "$b" in (valgrind) slower=20 ;; (asan|fil) slower=3 ;; (*) slower=1 ;; esac
            for t in $(tags)
            do
                if wanted "$b" "$t"; then echo "$(($(field 3 "$t")*slower)) $b ${pair#* } $t"; fi
            done
        done | sort -s -k1,1nr | cut -d' ' -f2-)
    if [ -n "$QUEUE" ]
    then
        XMQ_TEST_COLOR=false
        if [ -t 1 ]; then XMQ_TEST_COLOR=true; fi
        export XMQ_TEST_COLOR
        # The jobs print the results to this output as fd 3.
        echo "$QUEUE" | XMQ_TEST_COUNTS="" xargs -P "$JOBS" -n 3 tests/run_job.sh 3>&1 || RC=1
        # The counts, and the errors with the place of the output.
        while read -r b dir t
        do
            out=build/test_$(basename "$dir")_$b/$t
            cat "$out.counts" >> "$XMQ_TEST_COUNTS"
            if grep -q '^failed [1-9]' "$out.counts"
            then
                RC=1
                if [ -z "$HEADING" ]; then HEADING="Errors:"; echo "$HEADING"; fi
                cat "$out.errors"
                echo "    see $out.log"
            fi
        done <<< "$QUEUE"
        # The sum of each binary.
        if [ "${#PAIRS[@]}" -gt 1 ]
        then
            for pair in "${PAIRS[@]}"
            do
                b=${pair%% *}
                dir=${pair#* }
                echo "$QUEUE" | grep -F "$pair " | while read -r _ _ t; do cat "build/test_$(basename "$dir")_$b/$t.counts"; done |
                    awk -v name="$(basename "$dir") $b" '{ n[$1] += $2 } END { printf "%s: OK=%d%s\n", name, n["ok"], n["failed"] ? " ERROR=" n["failed"] : "" }'
            done
        fi
        if [ "$RC" = "1" ] && [ "$XMQ_TEST_CONTINUE" != "true" ]; then export XMQ_TEST_COUNT_ONLY=true; fi
    fi
fi

# A category that is a make target is one test here, FILTER must match its name.
XMQ_TEST_TOTAL=$(echo $TARGETS | wc -w | tr -d ' ')
export XMQ_TEST_TOTAL
TESTS_COUNTS=$XMQ_TEST_COUNTS
XMQ_TEST_COUNTS=$XMQ_TEST_COUNTS.targets
: > "$XMQ_TEST_COUNTS"
for c in $TARGETS
do
    t=$(field 2 "$c")
    selected "$t" || continue
    # The list of needs is split into words.
    missing=$(needs_missing $(field 5 "$c"))
    if [ -n "$missing" ]
    then
        echo "SKIP: $t (needs $missing)"
        count_test skipped
        continue
    fi
    if env -u XMQ_TEST_COUNTS -u XMQ_TEST_TOTAL -u XMQ_TEST_FILTER -u XMQ_TEST_CONTINUE \
           "${MAKE:-make}" --no-print-directory CATEGORY= BINARY=release FILTER= "$t"
    then
        printOK "$t"
        count_test ok
    else
        printERROR "$t"
        count_test failed
        RC=1
        if [ "$XMQ_TEST_CONTINUE" != "true" ]; then export XMQ_TEST_COUNT_ONLY=true; fi
    fi
done
cat "$XMQ_TEST_COUNTS" >> "$TESTS_COUNTS"
rm -f "$XMQ_TEST_COUNTS"
XMQ_TEST_COUNTS=$TESTS_COUNTS
end_counts
if [ "$XMQ_TEST_CONTINUE" = "true" ] && [ "$FAILED_TESTS" != "0" ]; then RC=1; fi
exit $RC
