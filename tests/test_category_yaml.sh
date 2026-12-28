#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Read and write yaml, yaml_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_yaml.sh tests/yaml_???_*.test
