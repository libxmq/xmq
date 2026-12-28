#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Static errors and results of XSLT 3.0.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_cases "" tests/test_xslt30_static.sh "$BUILD" "$OUTPUT"
