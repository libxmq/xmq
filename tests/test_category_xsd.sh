#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Validation, xsd_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_xsd.sh tests/xsd_???_*.test
