#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The C and Java examples in examples/.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_cases "" tests/test_examples.sh "$BUILD" "$OUTPUT"
