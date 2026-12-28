#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The examples of each grammar in library/.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

if [ "$FULL" = "true" ]
then
    run_cases "" tests/test_library.sh "$PROG" "$OUTPUT"
fi
run_script ixml tests/test_library_refresh.sh "$PROG" "$OUTPUT"
