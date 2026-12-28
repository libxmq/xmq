#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Old fuzz findings, with ASan.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

if [ -n "$XMQ_TEST_COPY" ]
then
    echo "SKIP: fuzz_regressions (it compiles the library, not run in a copy)"
    count_test skipped
    exit 0
fi
run_cases "" tests/test_fuzz_regressions.sh "$OUTPUT"
