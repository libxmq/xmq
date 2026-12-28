#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Transforms, xslt_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_xslt.sh tests/xslt_???_*.test
