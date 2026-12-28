#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The regular expressions of XSD.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_cases "" tests/test_regex_xsd.sh "$BUILD" "$OUTPUT"
