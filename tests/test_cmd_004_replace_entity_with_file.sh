#!/bin/sh
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
# replace-entity --with-file NAME FILE and replace-entity --with-text-file NAME FILE

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2

if [ -z "$OUTPUT" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_....sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

echo "div{&dom; p=&text;}" > $OUTPUT/with_input.xmq
echo "b=bold" > $OUTPUT/with_dom.xmq
printf 'a<b & c' > $OUTPUT/with_text.txt

$PROG $OUTPUT/with_input.xmq :replace-entity --with-file dom $OUTPUT/with_dom.xmq \
      :replace-entity --with-text-file text $OUTPUT/with_text.txt :to-xmq --compact > $OUTPUT/with_output.xmq 2>&1

echo "div{b=bold p='a<b & c'}" > $OUTPUT/with_expected.xmq

if diff $OUTPUT/with_expected.xmq $OUTPUT/with_output.xmq
then
    printOK "test cmd 004 replace-entity --with-file"
else
    printERROR "test cmd 004 replace-entity --with-file"
    exit 1
fi

# All the top level nodes but the doctype are inserted. In an attribute only the texts are.
echo "!DOCTYPE = x // note
b=1 c=2 'end'" > $OUTPUT/with_nodes.xmq
echo "div(a=('x' &dom; 'y')){&dom; p=&dom;}" > $OUTPUT/with_input.xmq
echo "div(a=('x1' '2' 'endy')){/*note*/b=1 c=2'end'p{/*note*/b=1 c=2'end'}}" > $OUTPUT/with_expected.xmq
$PROG $OUTPUT/with_input.xmq :replace-entity --with-file dom $OUTPUT/with_nodes.xmq :to-xmq --compact > $OUTPUT/with_output.xmq 2>&1
# The old form, the file after the equals sign.
$PROG $OUTPUT/with_input.xmq :replace-entity dom --with-file=$OUTPUT/with_nodes.xmq :to-xmq --compact > $OUTPUT/with_output2.xmq 2>&1

if diff $OUTPUT/with_expected.xmq $OUTPUT/with_output.xmq && diff $OUTPUT/with_expected.xmq $OUTPUT/with_output2.xmq
then
    printOK "test cmd 004 replace-entity --with-file with several nodes"
else
    printERROR "test cmd 004 replace-entity --with-file with several nodes"
    exit 1
fi
