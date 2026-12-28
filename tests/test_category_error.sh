#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Error and warning messages, error_*.test and warning_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

# A failure in an error test does not end the run.
run_all_files tests/test_error.sh tests/error_???_*.test
run_files tests/test_warning.sh tests/warning_???_*.test
