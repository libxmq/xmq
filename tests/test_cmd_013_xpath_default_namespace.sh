#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# The XPath 1.0 commands use the default namespace of the root element for unprefixed
# element names (not attribute names), the global option --default-element-namespace=URI
# overrides it and an empty URI means no namespace (D96). Run by both the C (make test) and
# the Java (make testj) test suites.

. "$(dirname "$0")/common.sh"

PROG=$1
OUTPUT=$2/test_cmd_013

if [ -z "$2" ] || [ -z "$PROG" ]
then
    echo "Usage: tests/test_cmd_013_xpath_default_namespace.sh [XMQ_BINARY] [OUTPUT_DIR]"
    exit 1
fi

mkdir -p $OUTPUT

FAILED=0

# check NAME EXPECTED_RC EXPECTED_OUTPUT ARGS...
check()
{
    NAME=$1
    EXPECTED_RC=$2
    EXPECTED=$3
    shift 3
    GOT=$($PROG "$@" 2>&1)
    RC=$?
    if [ "$RC" != "$EXPECTED_RC" ] || [ "$GOT" != "$EXPECTED" ]
    then
        printERROR "test cmd 013 xpath default namespace $NAME (rc=$RC)"
        diff <(echo "$EXPECTED") <(echo "$GOT")
        FAILED=1
    fi
}

echo '<project xmlns="urn:pom" a="1"><version>1</version><x:v xmlns:x="urn:x">2</x:v></project>' > $OUTPUT/pom.xml
echo '<r><version>1</version></r>' > $OUTPUT/plain.xml

check "select" 0 '2' $OUTPUT/pom.xml :select 'count(//version) + count(//@a)' :to-text

check "delete" 0 '<project xmlns="urn:pom" a="1"><x:v xmlns:x="urn:x">2</x:v></project>' \
      $OUTPUT/pom.xml :delete //version :to-xml

check "no default element namespace" 0 '0' \
      --default-element-namespace= $OUTPUT/pom.xml :select 'count(//version)' :to-text

check "another default element namespace" 0 '1' \
      --default-element-namespace=urn:x $OUTPUT/pom.xml :select 'count(//v)' :to-text

check "a document without a default namespace" 0 '1' \
      $OUTPUT/plain.xml :select 'count(//version)' :to-text

if [ "$FAILED" = "0" ]
then
    printOK "test cmd 013 xpath default namespace"
else
    exit 1
fi
