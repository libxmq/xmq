#!/bin/bash
# libxmq - Copyright 2023-2025 Fredrik Öhrström (spdx: MIT)

#set -e
PROG=$1
BUILD=$2
OUTPUT=$3
FILTER=$4

if [ -z "$PROG" ]
then
    . $BUILD/java/spec.sh

    PROG=${BUILD}/$EXECUTABLE
    LIB=${BUILD}/${ARTIFACTID}-${VERSION}.jar
fi

if [ -z "$OUTPUT" ] || [ -z "$PROG" ]
then
    echo "Usage: testj.sh build test_output"
    exit 1
fi

rm -rf "$OUTPUT"
mkdir -p "$OUTPUT"

if [ -n "$LIB" ]
then
    for i in tests/java/*.java
    do
        if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
        tests/test_java.sh $LIB "$OUTPUT" "$i"
        if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
    done
fi

for i in tests/[0-9][0-9][0-9]_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_single.sh "$PROG" "$OUTPUT" "$i"
done

for i in tests/json_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_json.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done

for i in tests/parse_json_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_parse_json.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done

for i in tests/yaml_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_yaml.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done

if [ -z "$FILTER" ] || [[ "yaml" =~ $FILTER ]]
then
    tests/test_special_010_yaml_source_name.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "tokenize" =~ $FILTER ]]
then
    tests/test_special_011_tokenize.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "expand_entities" =~ $FILTER ]]
then
    tests/test_cmd_006_expand_entities.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "invalid_utf8" =~ $FILTER ]]
then
    tests/test_cmd_007_invalid_utf8.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "relative_uris" =~ $FILTER ]]
then
    tests/test_cmd_008_relative_uris.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "select_order" =~ $FILTER ]]
then
    tests/test_cmd_009_select_order.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

# XPath 3.1. for-each3 needs /bin/sh.
for i in tests/select3_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_select3.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done

if [ -z "$FILTER" ] || [[ "select3" =~ $FILTER ]]
then
    tests/test_cmd_010_select3.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
    tests/test_cmd_012_xpath3_edit.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "xpath_default_namespace" =~ $FILTER ]]
then
    tests/test_cmd_013_xpath_default_namespace.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "parse" =~ $FILTER ]]
then
    tests/test_cmd_014_parse.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "complete" =~ $FILTER ]]
then
    tests/test_cmd_015_complete.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "select" =~ $FILTER ]]
then
    tests/test_cmd_016_parse_select.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "hilit" =~ $FILTER ]]
then
    tests/test_cmd_017_hilit_transforms.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "ambiguity" =~ $FILTER ]]
then
    tests/test_cmd_019_controlled_ambiguity.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "xslt30" =~ $FILTER ]]
then
    tests/test_cmd_020_xslt30.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
    tests/test_cmd_021_result_document.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
    tests/test_cmd_022_packages.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "tutorials" =~ $FILTER ]]
then
    tests/test_tutorials.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -n "$LIB" ] && { [ -z "$FILTER" ] || [[ "xslt30" =~ $FILTER ]]; }
then
    tests/test_xslt30_staticj.sh "$LIB" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "permissions" =~ $FILTER ]]
then
    tests/test_cmd_028_permissions.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "named" =~ $FILTER ]]
then
    tests/test_cmd_023_named_documents.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "clines" =~ $FILTER ]]
then
    tests/test_cmd_025_read_clines.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "quote" =~ $FILTER ]]
then
    tests/test_cmd_026_quote.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "xmq_parser" =~ $FILTER ]]
then
    tests/test_cmd_027_xmq_parser.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "exit" =~ $FILTER ]]
then
    tests/test_cmd_024_exit_codes.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

if [ -z "$FILTER" ] || [[ "help" =~ $FILTER ]]
then
    tests/test_cmd_011_help.sh "$PROG" "$OUTPUT"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

# The command tests, without those of the commands that xmqj does not have yet (for-each, heu).
for i in tests/cmd_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    if grep -q '^CMDS :\(for-each\|heu\)' "$i"; then continue; fi
    tests/test_cmd.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done

for i in tests/backforth_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_backforth.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done

# The Java and the C command lines must behave the same, when the C xmq is built.
XMQ_C=$(ls build/*/release/xmq 2>/dev/null | head -1)
if [ -n "$XMQ_C" ] && [ -z "$FILTER" ]
then
    tests/test_cli_compare.sh "$XMQ_C" "$PROG" "$OUTPUT/cli_compare"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
fi

for i in tests/theme_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_theme.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done

for i in tests/format_???_*.test
do
    if [ -n "$FILTER" ] && [[ ! "$i" =~ $FILTER ]]; then continue; fi
    tests/test_formatting.sh "$PROG" "$OUTPUT" "$i"
    if [ "$?" != 0 ]; then echo "Testing aborted"; exit 1 ; fi
done
