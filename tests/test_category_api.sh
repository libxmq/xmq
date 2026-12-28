#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Programs using the C api, tests/test_NNN_*.c.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

# A build without the C library, eg xmqjs (tests/test_xmqjs.sh), has only the command line.
if [ ! -f "$LIB" ]; then echo "SKIP: tests/test_???_*.c (no $LIB)"; count_test skipped; exit 0; fi

# The programs link with the library instead of running xmq.
PROG=$LIB
run_files tests/test_program.sh tests/test_???_*.c
