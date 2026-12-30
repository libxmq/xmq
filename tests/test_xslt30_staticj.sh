#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the stylesheets of tests/xslt30/run.txt with the XSLT 3.0 engine of xmqj (tests/xslt30/RunText.java)
# and compare the results with the expected ones, as tests/test_xslt30_static.sh does with xmq. The engine
# is being ported, the cases that need more of it are only counted.
#
# Usage: tests/test_xslt30_staticj.sh CLASSPATH OUTPUT_DIR

. "$(dirname "$0")/common.sh"

CLASSPATH=$1
OUTPUT=$2/xslt30_staticj

if [ -z "$CLASSPATH" ] || [ -z "$2" ]
then
    echo "Usage: tests/test_xslt30_staticj.sh CLASSPATH OUTPUT_DIR"
    exit 1
fi

mkdir -p "$OUTPUT"
javac -nowarn -cp "$CLASSPATH" -d "$OUTPUT" tests/qt3/Qt3Runner.java tests/xslt30/ModuleText.java tests/xslt30/RunText.java || exit 1
if java -cp "$CLASSPATH:$OUTPUT" org.libxmq.imp.xml.xslt30.RunText tests/xslt30/run.txt
then
    printOK --counted "xslt30 run.txt with xmqj"
else
    printERROR --counted "xslt30 run.txt with xmqj"
    exit 1
fi
