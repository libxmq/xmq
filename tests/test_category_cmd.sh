#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Commands: cmd_*, noinput_*, pipe_*, statistics_*.test, test_cmd_*.sh and test_special_*.sh.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_cmd.sh tests/cmd_???_*.test
run_files tests/test_noinput.sh tests/noinput_???_*.test
run_files tests/test_pipes.sh tests/pipe_???_*.test
run_files tests/test_statistics.sh tests/statistics_???_*.test

# The test is a script: run it, its name is only used to select it.
run_self()
{
    "$3" "$1" "$2"
}
run_files run_self tests/test_special_???_*.sh tests/test_cmd_???_*.sh
