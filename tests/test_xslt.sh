#!/bin/sh
# libxmq - Copyright 2023 Fredrik Öhrström (spdx: MIT)

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2
TEST_FILE=$3
TEST_NAME=$(basename $3 2> /dev/null)
TEST_NAME=${TEST_NAME%.*}

if [ -z "$OUTPUT" ] || [ -z "$TEST_FILE" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_xslt.sh [XQ_BINARY] [OUTPUT_DIR] tests/xslt_999_foo.test"
    exit 1
fi

if [ ! -f "$TEST_FILE" ]
then
    echo "No such test file $TEST_FILE"
    exit 1
fi

mkdir -p $OUTPUT
# The files that the stylesheets read with document("resources/..."), relative to the
# stylesheet, which is written to OUTPUT.
cp -r tests/resources $OUTPUT/

sed -n '/^XML.*$/,/^XSLT$/p' $TEST_FILE | tail -n +2 | sed '$d' > $OUTPUT/${TEST_NAME}.xml
sed -n '/^XSLT$/,/^EXPECTED$/p' $TEST_FILE | tail -n +2 | sed '$d' > $OUTPUT/${TEST_NAME}.xslt
sed -n '/^EXPECTED$/,/^END$/p' $TEST_FILE | tail -n +2 | sed '$d' > $OUTPUT/${TEST_NAME}.expected
CMDS=$(grep ^CMDS $TEST_FILE | cut -b 5- | tr -d '\n')
ARGS=$(grep ^ARGS $TEST_FILE | cut -b 5- | tr -d '\n')
TARGS=$(grep ^TARGS $TEST_FILE | cut -b 6- | tr -d '\n')

$PROG --permit-reading-files=$OUTPUT/resources $ARGS $OUTPUT/${TEST_NAME}.xml :transform $TARGS $OUTPUT/${TEST_NAME}.xslt $CMDS > $OUTPUT/${TEST_NAME}.output

if diff $OUTPUT/${TEST_NAME}.expected $OUTPUT/${TEST_NAME}.output > /dev/null
then
    printOK $TEST_NAME
else
    printERROR $TEST_NAME
    echo "Formatting differ:"
    if [ -n "$USE_MELD" ]
    then
        meld $OUTPUT/${TEST_NAME}.expected $OUTPUT/${TEST_NAME}.output
    else
        diff $OUTPUT/${TEST_NAME}.expected $OUTPUT/${TEST_NAME}.output
    fi
    exit 1
fi
