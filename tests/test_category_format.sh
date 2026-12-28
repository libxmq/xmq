#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Printing xmq, format_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_formatting.sh tests/format_???_*.test
