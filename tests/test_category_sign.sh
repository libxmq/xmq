#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Signed xml.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_script "" tests/test_sign.sh "$PROG" build/xmqj "$OUTPUT"
