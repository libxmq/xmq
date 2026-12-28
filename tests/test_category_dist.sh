#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The dist build and the sample programs.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

if [ "$FULL" != "true" ]
then
    echo "SKIP: dist and samples, parts are excluded:$FEATURES"
    count_test skipped
    exit 0
fi

if [ -n "$XMQ_TEST_COPY" ]
then
    count_test skipped
    echo "SKIP: dist example (it builds the library, not run in a copy)"
elif [ "$CONF_MNEMONIC" = "linux64" ]
then
    run_script "" tests/test_dist.sh $SPEC
fi

# A failure here does not end the run.
run_script -k "" tests/test_samples.sh "$PROG" "$OUTPUT"
