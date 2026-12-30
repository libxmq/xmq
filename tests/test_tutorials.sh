#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run every example of the tutorials doc/README_XPATH3.md and doc/README_XSLT3.md and compare the
# output with what the tutorial says. See tests/tutorial_examples.py, which with --update writes
# the output into the tutorial. A tutorial is skipped when its engine is not built in (see --features).

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/tutorials

if [ -z "$2" ] || [ -z "$1" ]
then
    echo "Usage: tests/test_tutorials.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

if ! command -v python3 > /dev/null
then
    printSKIP "$0 (needs python3)"
    exit 0
fi

RC=0
for t in "XPATH3 xpath31" "XSLT3 xslt30"
do
    set -- $t
    case " $($PROG --features) " in
        *" $2 "*) ;;
        *) printSKIP "doc/README_$1.md (needs $2)"; continue ;;
    esac
    rm -rf "${OUTPUT:?}/$1"
    mkdir -p "$OUTPUT/$1"
    if python3 "$(dirname "$0")/tutorial_examples.py" "$PROG" "doc/README_$1.md" "$OUTPUT/$1" > "$OUTPUT/$1.log" 2>&1
    then
        printOK "doc/README_$1.md, $(tail -1 "$OUTPUT/$1.log")"
    else
        cat "$OUTPUT/$1.log"
        printERROR "doc/README_$1.md"
        RC=1
    fi
done
exit $RC
