#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the tests, this is make test, testd, testa and testv. make has already built the binaries.
#
#   make test                                          all of a plain make test
#   make test CATEGORY="yaml json qt3"                 only these categories
#   make test CATEGORY=xsd_regex FILTER='\{2\}'        only the matching cases of a category
#   make test CATEGORY=xsd_regex BINARY=asan           with the asan binaries
#
# From the environment:
#   BINARY    release (default), debug, asan, valgrind (the debug binaries run with valgrind) or
#             fil (the release built with Fil-C, configure it with CC=/opt/fil/bin/filcc).
#             The Fil-C build is tested only by BINARY=fil, or with the word filc: make test filc.
#   CATEGORY  categories of tests/categories.txt. Without it all the parts of make test are run,
#             with another BINARY than release only those that are marked test.sh there.
#   FILTER    a regular expression that selects tests, see tests/category_common.sh.
#   RUN       a name, run in a copy in build/RUN, see scripts/run_tests_in_copy.sh.
#
# The output of a category is in build/test_HOST_BINARY/CATEGORY, so runs with other hosts,
# binaries or categories do not disturb each other. HOST is the name of the build directory, eg
# build/test_x86_64-pc-linux-gnu_asan/yaml. The make targets write where they always do.
#
# The last line is the number of tests, see tests/common.sh.
#
# Usage: tests/run_tests.sh BUILD_DIR...   the build/HOST directories
#        tests/run_tests.sh --list         list the categories

# tags EXPRESSION: the tags of the categories where the awk expression is true, w is where they run.
tags()
{
    awk -F'|' "\$1 ~ /^[a-z]/ { gsub(/ /, \"\"); t = \$1; w = \$2; if ($1) print t }" tests/categories.txt
}

error()
{
    echo "tests/run_tests.sh: $*"
    exit 1
}

if [ "$1" = "--list" ]
then
    awk -F'|' '$1 ~ /^[a-z]/ { gsub(/ /, "", $1); gsub(/ /, "", $2); sub(/^ /, "", $4); printf "%-27s %-32s %s\n", $1, $2, $4 }' tests/categories.txt
    exit 0
fi

# The Fil-C build is a build directory of its own next to the others.
ONLY_FIL=true
for dir in "$@"
do
    case "$dir" in *-filc-*) ;; *) ONLY_FIL=false ;; esac
done
if [ "$ONLY_FIL" = "false" ]
then
    for dir in "$@"
    do
        shift
        case "$dir" in *-filc-*) ;; *) set -- "$@" "$dir" ;; esac
    done
fi

TYPE=$BINARY
case "$BINARY" in
    release|debug|asan) ;;
    valgrind) TYPE=debug; export USE_VALGRIND="valgrind -q --tool=memcheck --leak-check=full" ;;
    fil)
        TYPE=release
        [ $# -gt 0 ] || error "there is no Fil-C build, run: CC=/opt/fil/bin/filcc ./configure"
        ;;
    *) error "BINARY=$BINARY must be release, debug, asan, valgrind or fil" ;;
esac

[[ "" =~ $FILTER ]] 2> /dev/null
if [ $? = 2 ]; then error "FILTER=$FILTER is not a regular expression"; fi

TARGETS=""
for c in $CATEGORY
do
    where=$(awk -F'|' -v c="$c" '{ gsub(/ /, "") } $1 == c { print $2 }' tests/categories.txt)
    case "$where" in
        '') error "unknown CATEGORY $c, it can be:" $(tags 1) ;;
        test.sh|test) ;;
        *)
            [ "$BINARY" = "release" ] || error "CATEGORY $c runs make $where, which has only the release binaries"
            [ -z "$RUN$XMQ_TEST_COPY" ] || error "CATEGORY $c runs make $where, which does not work with RUN"
            TARGETS="$TARGETS $where"
            ;;
    esac
done
export CATEGORY

if [ -n "$RUN" ]
then
    [ "$BINARY" != "valgrind" ] || error "RUN does not work with BINARY=valgrind"
    exec scripts/run_tests_in_copy.sh "$RUN" "$TYPE" "$FILTER" "$@"
fi

# libasan needs address randomization disabled. When it is enabled system wide, the tests are
# run with "setarch -R", which disables it for them (and their children) without root.
NO_ASLR=""
if [ "$(cat /proc/sys/kernel/randomize_va_space 2> /dev/null)" != "0" ]
then
    if setarch "$(uname -m)" -R true 2> /dev/null
    then
        NO_ASLR="setarch $(uname -m) -R"
    elif [ "$BINARY" = "asan" ]
    then
        error "please disable address randomization for libasan to work! make disable_address_randomization"
    fi
fi

# The parts of make test that do not depend on the kind of binary are run only once, for release.
if [ "$BINARY" = "release" ]; then export XMQ_TEST_ALL=true; fi

. tests/common.sh
export XMQ_TEST_FILTER=$FILTER
# tests/test_all.sh wants the sum of each binary.
SHOW=$XMQ_TEST_SHOW_COUNTS
unset XMQ_TEST_SHOW_COUNTS
start_counts
RC=0
echo "Running $BINARY tests"
for dir in "$@"
do
    out=$PWD/build/test_$(basename "$dir")_$BINARY
    if ! $NO_ASLR tests/test.sh "${dir%/}/$TYPE" "$out" "$FILTER"
    then
        RC=1
        export XMQ_TEST_COUNT_ONLY=true
    fi
done

# A category that is a make target is one test here, FILTER must match its name.
XMQ_TEST_TOTAL=$(echo $TARGETS | wc -w | tr -d ' ')
export XMQ_TEST_TOTAL
TESTS_COUNTS=$XMQ_TEST_COUNTS
XMQ_TEST_COUNTS=$XMQ_TEST_COUNTS.targets
: > "$XMQ_TEST_COUNTS"
for t in $TARGETS
do
    selected "$t" || continue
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
end_counts "$SHOW"
if [ "$XMQ_TEST_CONTINUE" = "true" ] && [ "$FAILED_TESTS" != "0" ]; then RC=1; fi
exit $RC
