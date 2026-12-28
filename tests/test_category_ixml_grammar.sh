#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Reading grammars, xmq through ixml, traces and external engines.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

run_files tests/test_ixml_grammar.sh tests/ixml_grammar_[0-9][0-9][0-9]_*.test

if [ -z "$XMQ_IXML_ENGINE" ]
then
    run_files tests/test_xmqixml_format.sh tests/xmqixml_[0-9][0-9][0-9]_*.test
fi

if [ "$WINDOWS" = "true" ]
then
    count_test skipped
    echo "SKIP: tests/test_ixml_engine.sh (running an external ixml engine is not implemented on windows)"
else
    # A failure here does not end the run.
    run_script -k ixml tests/test_ixml_engine.sh "$PROG" "$OUTPUT"
fi

if has_feature xslt
then
    run_script -k ixml tests/test_traceixml.sh "$PROG" "$OUTPUT"
else
    count_test skipped
    echo "SKIP: tests/test_traceixml.sh (needs xslt)"
fi

run_script ixml tests/test_ixml_grammar_forms.sh "$PROG" "$OUTPUT"
run_cases ixml tests/test_java_rejects.sh "$PROG" "$OUTPUT"
