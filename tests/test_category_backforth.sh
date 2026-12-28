#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Convert to another form and back, backforth_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_backforth.sh tests/backforth_???_*.test
