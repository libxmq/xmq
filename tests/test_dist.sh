#!/bin/bash

SPEC="$1"
. $SPEC

# Build and run the examples of dist/, the make target of the tests brought dist/xmq.c and
# dist/xmq.h up to date before the tests started (make dist_files).
if [ ! -s "$SRC_ROOT/dist/xmq.c" ] || [ ! -s "$SRC_ROOT/dist/xmq.h" ]
then
    echo "ERROR: dist/xmq.c or dist/xmq.h is missing, run make dist"
    exit 1
fi
cd "$SRC_ROOT/dist" || exit 1
make example || { echo "ERROR: Failed to build example in dist"; exit 1; }
./example

if [ "$?" = "0" ]
then
    echo "OK: dist example"
else
    echo "ERROR: Failed to run example in dist"
    exit 1
fi

# dist/xmq.c also compiles as C++.
make examplecc || { echo "ERROR: Failed to build examplecc (dist/xmq.c as C++) in dist"; exit 1; }
./examplecc > /dev/null || { echo "ERROR: Failed to run examplecc in dist"; exit 1; }
echo "OK: dist examplecc"

# The C++ example where an exception is thrown in a loop over an XMQSelection, ASan reports
# a leak if the selection is not freed. Run without LD_PRELOAD (eatmydata), see the asan tests.
make example_selection || { echo "ERROR: Failed to build example_selection in dist"; exit 1; }
env -u LD_PRELOAD ./example_selection || { echo "ERROR: Failed to run example_selection in dist"; exit 1; }

exit 0
