#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The nesting limits of the parsers.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_cases "" tests/test_max_depth_parsers.sh "$PROG" "$OUTPUT"
