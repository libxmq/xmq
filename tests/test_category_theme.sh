#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Colors and themes, theme_*.test, and the TeX output.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_theme.sh tests/theme_???_*.test

if [ "$FULL" = "true" ] && command -v xelatex > /dev/null
then
    # A failure here does not end the run.
    run_script -k "" tests/test_tex.sh "$PROG" "$OUTPUT"
fi
