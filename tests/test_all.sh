#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# make test_all: run all the categories of tests/categories.txt with all the binaries that have
# been built: release, debug, asan, valgrind (the debug binaries, when valgrind is installed) and
# fil (a configured and built Fil-C). A binary that has not been built is not tested. One that has
# is first brought up to date with make.
#
# The suites that compile the library themselves (libxml2, libxslt and fuzz_regressions) and the
# categories that are make targets are run once, with the release. A category whose needs in
# categories.txt are not installed is skipped. A failure does not stop the run, the exit code is
# then 1.
#
# CATEGORY and FILTER in the environment select tests as for make test.
#
# Usage: tests/test_all.sh BUILD_DIR...   the build/HOST directories

. tests/common.sh

MAKE=${MAKE:-make}
export MAKE
export XMQ_TEST_CONTINUE=true

# needs_missing need...: print the first one that is missing, a path or else a command.
needs_missing()
{
    local n
    for n in "$@"
    do
        case "$n" in
            "~/"*) [ -e "$HOME/${n#??}" ] || { echo "$n"; return; } ;;
            */*) [ -e "$n" ] || { echo "$n"; return; } ;;
            *) command -v "$n" > /dev/null || { echo "$n"; return; } ;;
        esac
    done
}

# categories release|other: the ones to run, the reasons for those that are skipped go to stderr.
categories()
{
    local tag where needs missing
    while IFS='|' read -r tag where needs _
    do
        tag=${tag// /}
        where=${where// /}
        case "$tag" in ''|'#'*) continue ;; esac
        if [ -n "$CATEGORY" ]
        then
            case " $CATEGORY " in *" $tag "*) ;; *) continue ;; esac
        fi
        if [ "$1" != "release" ]
        then
            case "$where" in test.sh|test) ;; *) continue ;; esac
            case "$tag" in libxml2|libxslt|fuzz_regressions) continue ;; esac
        fi
        # The list of needs is split into words.
        missing=$(needs_missing $needs)
        if [ -n "$missing" ]
        then
            echo "SKIP: $tag (needs $missing)" >&2
            count_test skipped
            continue
        fi
        echo "$tag"
    done < tests/categories.txt
}

for c in $CATEGORY
do
    grep -qE "^$c +\|" tests/categories.txt || { echo "tests/test_all.sh: unknown CATEGORY $c, see make list-test-categories"; exit 1; }
done

start_counts
TESTED=""
for dir in "$@"
do
    dir=${dir%/}
    BINARIES="release debug asan valgrind"
    case "$dir" in *-filc-*) BINARIES=fil ;; esac
    for BINARY in $BINARIES
    do
        case "$BINARY" in
            fil) type=release ;;
            valgrind) type=debug; command -v valgrind > /dev/null || continue ;;
            *) type=$BINARY ;;
        esac
        if [ ! -x "$dir/$type/xmq" ]; then continue; fi
        name="$(basename "$dir") $BINARY"
        TESTED="$TESTED, $name"
        echo "Testing $name"
        if ! "$MAKE" --no-print-directory -C "$dir" "$type" || { [ "$BINARY" = "release" ] && ! "$MAKE" --no-print-directory dist_files; }
        then
            printERROR "building $name"
            count_test failed
            continue
        fi
        kind=other
        if [ "$BINARY" = "release" ]; then kind=release; fi
        wanted=$(categories $kind)
        if [ -z "$wanted" ]; then continue; fi
        BINARY=$BINARY CATEGORY=$(echo $wanted) FILTER=$FILTER RUN="" XMQ_TEST_SHOW_COUNTS=true tests/run_tests.sh "$dir"
    done
done

if [ -z "$TESTED" ]
then
    echo "tests/test_all.sh: nothing is built, run make, make debug or make asan"
    exit 1
fi
echo "Tested${TESTED#,}:"
end_counts
[ "$FAILED_TESTS" = "0" ]
