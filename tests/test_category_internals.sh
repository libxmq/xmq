#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The internal unit tests of the C library, testinternals.
# See tests/category_common.sh for the arguments.

. tests/category_common.sh

# The windows binaries end with .exe, a build of only the command line, eg xmqjs, has none.
RUN=$USE_VALGRIND
SUFFIX=
if [ "$WINDOWS" = "true" ]
then
    RUN=${WINE:-wine}
    SUFFIX=.exe
fi
run_internals()
{
    if $RUN "$BUILD/$1$SUFFIX"
    then
        printOK --counted "$1"
    else
        printERROR --counted "$1"
        return 1
    fi
}

for i in testinternals parts/testinternals
do
    if [ ! -f "$BUILD/$i$SUFFIX" ]; then echo "SKIP: $i (no $BUILD/$i$SUFFIX)"; count_test skipped; continue; fi
    run_cases "" run_internals "$i"
done
