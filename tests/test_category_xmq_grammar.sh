#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The xmq examples through library/core/xmq.ixml.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_cases "" tests/test_xmq_grammar.sh "$PROG" build/xmqj "$OUTPUT"
