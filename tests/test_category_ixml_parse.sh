#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Parse with ixml grammars, ixml_parse_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_ixml_parse.sh tests/ixml_parse_[0-9][0-9][0-9]_*.test
