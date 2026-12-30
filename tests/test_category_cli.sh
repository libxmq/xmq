#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The command line grammar, completion, help examples and man page.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_script ixml tests/test_complete.sh "$PROG" "$OUTPUT"

if [ "$FULL" != "true" ]
then
    count_test skipped
    printSKIP "command line grammar, plan, examples and man page, parts are excluded:$FEATURES"
    exit 0
fi

# The xmq command line grammar xmqcli.ixml and the argv joiners.
run_cases "" tests/test_cli_grammar.sh "$PROG" "$OUTPUT/cli_grammar"
# The command line normalized with the command registry xmqcommands.xmq (--show-cli).
run_cases "" tests/test_cli_plan.sh "$PROG" "$OUTPUT/cli_plan"
# The examples in the help of the commands run and exit with 0.
run_cases "" tests/test_cli_examples.sh "$PROG" "$OUTPUT/cli_examples"
# The man page documents every command and option of the registry.
run_script "" tests/test_cli_man.sh "$PROG"
# The examples of the XPath 3.1 and XSLT 3.0 tutorials print what the tutorials say.
run_script "" tests/test_tutorials.sh "$PROG" "$OUTPUT"
