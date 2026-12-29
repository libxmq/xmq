#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Not, cost, priority and left recursion, ixml_not_*, ixml_cost_*, ixml_prio_* and ixml_leftrec_*.test.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

# The extensions !, =< and {[xmq prefer]} are only in the internal ixml engine.
if [ -n "$XMQ_IXML_ENGINE" ]; then exit 0; fi

# The left recursive grammars are also run through the generated parsers (test_generate_parser.sh).
run_files tests/test_ixml_not.sh tests/ixml_not_[0-9][0-9][0-9]_*.test tests/ixml_cost_[0-9][0-9][0-9]_*.test tests/ixml_prio_[0-9][0-9][0-9]_*.test tests/ixml_leftrec_[0-9][0-9][0-9]_*.test
