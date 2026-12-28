#!/bin/sh
# libxmq - Copyright 2024 Fredrik Öhrström (spdx: MIT)

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2
TEST_FILE=$3
TEST_NAME=$(basename $3 2> /dev/null)
TEST_NAME=${TEST_NAME%.*}

if [ -z "$OUTPUT" ] || [ -z "$TEST_FILE" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_warning.sh [XQ_BINARY] [OUTPUT_DIR] tests/warning_001_foo.test"
    exit 1
fi

if [ ! -f "$TEST_FILE" ]
then
    echo "No such test file $TEST_FILE"
    exit 1
fi

mkdir -p $OUTPUT

sed -n '/^START$/,/^WARNING$/p' $TEST_FILE | tail -n +2 | sed '$d' > $OUTPUT/${TEST_NAME}.input
sed -n '/^WARNING$/,/^END$/p' $TEST_FILE | tail -n +2 | sed '$d' > $OUTPUT/${TEST_NAME}.expected_warning

ARGS=$(grep ARGS $TEST_FILE | cut -b 5- | tr -d '\n')
CMDS=$(grep CMDS $TEST_FILE | cut -b 5- | tr -d '\n')

if [ "$CMDS" = "" ]
then
    CMDS=":to-xmq"
fi

$PROG $ARGS $OUTPUT/${TEST_NAME}.input $CMDS > $OUTPUT/${TEST_NAME}.warn 2>&1

if diff $OUTPUT/${TEST_NAME}.expected_warning $OUTPUT/${TEST_NAME}.warn > /dev/null
then
    printOK "test ${TEST_NAME}"
else
    printERROR $TEST_NAME
    echo "Error differ:"
    if [ -n "$USE_MELD" ]
    then
        meld $OUTPUT/${TEST_NAME}.expected_warning $OUTPUT/${TEST_NAME}.warn
    else
        diff $OUTPUT/${TEST_NAME}.expected_warning $OUTPUT/${TEST_NAME}.warn
    fi
    exit 1
fi
