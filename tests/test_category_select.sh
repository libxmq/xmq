#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# XPath 1.0 and 3.1, select_*.test and select3_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_select.sh tests/select_???_*.test

# XPath 3.1, tests/testj.sh runs them with xmqj.
run_files tests/test_select3.sh tests/select3_???_*.test
