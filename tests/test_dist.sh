#!/bin/bash

SPEC="$1"
. $SPEC

rm -f $SRC_ROOT/dist/xmq.c $SRC_ROOT/dist/xmq.h
make dist
cd dist
make
./example

if [ "$?" = "0" ]
then
    echo "OK: dist example"
else
    echo "ERROR: Failed to run example in dist"
    exit 1
fi

# The C++ example where an exception is thrown in a loop over an XMQSelection, ASan reports
# a leak if the selection is not freed. Run without LD_PRELOAD (eatmydata), see the asan tests.
make example_selection || { echo "ERROR: Failed to build example_selection in dist"; exit 1; }
env -u LD_PRELOAD ./example_selection || { echo "ERROR: Failed to run example_selection in dist"; exit 1; }

exit 0
