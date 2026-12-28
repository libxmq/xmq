#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# make test_all: run all the categories of tests/categories.txt with all the binaries that have
# been built: release, debug, asan, valgrind (the debug binaries, when valgrind is installed) and
# fil (a configured and built Fil-C). A binary that has not been built is not tested. One that has
# is first brought up to date with make. Then tests/run_tests.sh runs them, see there.
#
# The categories that are make targets are run once, with the release, and skipped when what they
# need is not installed. A failure does not stop the run, the exit code is then 1.
#
# CATEGORY, FILTER and JOBS in the environment work as for make test.
#
# Usage: tests/test_all.sh BUILD_DIR...   the build/HOST directories

MAKE=${MAKE:-make}
export MAKE

BUILT=""
for dir in "$@"
do
    dir=${dir%/}
    BINARIES="release debug asan"
    case "$dir" in *-filc-*) BINARIES=fil ;; esac
    for b in $BINARIES
    do
        type=$b
        if [ "$b" = "fil" ]; then type=release; fi
        if [ ! -x "$dir/$type/xmq" ]; then continue; fi
        if ! "$MAKE" --no-print-directory -C "$dir" "$type"
        then
            echo "tests/test_all.sh: cannot build $type in $dir"
            exit 1
        fi
        BUILT="$BUILT $b"
        if [ "$b" = "debug" ] && command -v valgrind > /dev/null; then BUILT="$BUILT valgrind"; fi
    done
done
if [ -z "$BUILT" ]
then
    echo "tests/test_all.sh: nothing is built, run make, make debug or make asan"
    exit 1
fi

# In this order, each of them once.
BINARY=""
for b in release debug asan fil valgrind
do
    case " $BUILT " in *" $b "*) BINARY="$BINARY $b" ;; esac
done
BINARY=${BINARY# }
export BINARY

case " $BINARY " in *" release "*) "$MAKE" --no-print-directory dist_files || exit 1 ;; esac

if [ -z "$CATEGORY" ]
then
    # The make targets are tested only with the release.
    CATEGORY=$(tests/run_tests.sh --list | awk -v release="$(case " $BINARY " in *" release "*) echo yes ;; esac)" \
        '$2 == "test.sh" || $2 == "test" || release == "yes" { print $1 }')
    CATEGORY=$(echo $CATEGORY)
    # CATEGORY is all of them, a FILTER still matches only the names of files and scripts.
    export XMQ_TEST_NAMES_ONLY=true
fi
export CATEGORY
export XMQ_TEST_CONTINUE=true XMQ_TEST_BUILT_ONLY=true
exec tests/run_tests.sh "$@"
