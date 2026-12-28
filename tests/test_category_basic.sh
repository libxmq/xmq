#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Basic xmq parsing, NNN_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

# A failure here does not end the run.
run_all_files tests/test_single.sh tests/[0-9][0-9][0-9]_*.test
