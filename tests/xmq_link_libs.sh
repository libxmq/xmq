#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Print the libraries needed to link a program (eg a generated parser)
# against libxmq.a from a build directory. libxmq has no dependencies
# beyond the C library.
#
# Usage: tests/xmq_link_libs.sh build/x86_64-pc-linux-gnu/release

LIBDIR=${1:-build/x86_64-pc-linux-gnu/release}

# The asan build needs the sanitizers and gcov too (configure: LDFLAGS_asan).
case "$LIBDIR" in
    */asan|*/asan/) echo "$LIBDIR/libxmq.a -lm --coverage -fsanitize=address,undefined" ;;
    *) echo "$LIBDIR/libxmq.a -lm" ;;
esac
