#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# One job of the queue in tests/run_tests.sh: run a category with the binaries of a build. The
# output goes to build/test_HOST_BINARY/CATEGORY.log, the results also to fd 3, which is where
# the queue prints. The counts are left in CATEGORY.counts and the errors in CATEGORY.errors.
#
# Usage: tests/run_job.sh BINARY BUILD_DIR CATEGORY
#   eg   tests/run_job.sh asan build/x86_64-pc-linux-gnu yaml

. tests/common.sh

BINARY=$1
DIR=${2%/}
TAG=$3
OUT=$PWD/build/test_$(basename "$DIR")_$BINARY/$TAG

mkdir -p "$(dirname "$OUT")"
rm -rf "$OUT" "$OUT.log" "$OUT.errors" "$OUT.counts"
: > "$OUT.counts"
: > "$OUT.errors"
setup_binary "$BINARY"

# A category may start some processes of its own.
export JOBS=4
export XMQ_TEST_CONTINUE=true
export XMQ_TEST_LIVE=true
export XMQ_TEST_ERRORS=$OUT.errors
export XMQ_TEST_COUNTS=$OUT.counts
$NO_ASLR "tests/test_category_$TAG.sh" "$DIR/$TYPE" "$OUT" "$FILTER" > "$OUT.log" 2>&1
RC=$?
if [ "$RC" != "0" ] && [ ! -s "$OUT.counts" ]
then
    # It was killed, or could not start.
    export XMQ_TEST_CATEGORY=$TAG
    printERROR "exit code $RC without any result" >> "$OUT.log"
    count_test failed
fi
# A failure is seen in the counts, it does not stop the queue.
exit 0
