#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The ixml examples in tests/ixml/correct.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_ixml_correct.sh tests/ixml/correct/*.output.xmq
