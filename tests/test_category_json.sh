#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Read and write json, json_*.test and parse_json_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_json.sh tests/json_???_*.test
run_files tests/test_parse_json.sh tests/parse_json_???_*.test
