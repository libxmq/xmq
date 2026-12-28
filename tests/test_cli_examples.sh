#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the examples in the help of the commands (the example elements of the command
# registry src/main/internal_library/xmqcommands.xmq) and check that they exit with 0. Every
# example runs in its own copy of tests/cli_examples, with xmq being the binary under
# test. The Java command line (build/xmqj) runs them too, if it is built; xmqj examples
# run only with it. Every case is classified and written to the results file:
#   OK          exit code 0
#   FAIL        any other exit code, the output is in OUTPUT/NAME.out
#   NOT_IN_JAVA xmqj says the command is not implemented in xmqj yet
#   SKIP        test=no in the registry (network, browser, pager), an xmqj example
#               without build/xmqj, or :sign/:verify without openssl
# Only FAIL fails the test.
#
# Usage: tests/test_cli_examples.sh [XMQ_BINARY] [OUTPUT_DIR]

. "$(dirname "$0")/common.sh"

PROG=${1:-./build/x86_64-pc-linux-gnu/release/xmq}
OUTPUT=${2:-build/x86_64-pc-linux-gnu/release/test_output/cli_examples}
ROOT=$PWD
PROG=$(realpath "$PROG")
XMQJ=$ROOT/${XMQJ:-build/xmqj}
if [ ! -x "$XMQJ" ]
then
    echo "Note: no build/xmqj, skipping the Java command line, run make xmqj."
    XMQJ=""
fi

rm -rf "${OUTPUT:?}"
mkdir -p "$OUTPUT/home"
OUTPUT=$(realpath "$OUTPUT")
RESULTS=$OUTPUT/results.txt
: > "$RESULTS"

# Use the library of the source, never the downloaded or installed one.
export XMQ_LIBRARY=$ROOT/library
export XMQ_INSTALLED_LIBRARY=
export HOME=$OUTPUT/home

# One line per example: the command name, the test attribute and the command line.
# The command lines are single lines, a tab separates the fields.
EXAMPLES=$("$PROG" :commands :select3 'string-join(//command/example/concat(../@name, codepoints-to-string(9), (@test, "yes")[1], codepoints-to-string(9), string(.)), codepoints-to-string(10))' :to-text)
if [ -z "$EXAMPLES" ]
then
    printERROR "cli examples, no examples found in the registry"
    exit 1
fi

KEYS=""
if command -v openssl > /dev/null
then
    KEYS=$OUTPUT/keys
    mkdir -p "$KEYS"
    openssl req -x509 -newkey rsa:2048 -nodes -keyout "$KEYS/key.pem" -out "$KEYS/cert.pem" \
            -days 1 -subj "/CN=example" > /dev/null 2>&1 || KEYS=""
fi

# timeout is gtimeout (coreutils) on macOS, without either the examples run without a limit.
TIMEOUT=""
if command -v timeout > /dev/null; then TIMEOUT="timeout 60"; elif command -v gtimeout > /dev/null; then TIMEOUT="gtimeout 60"; fi

ok=0
failed=0
skipped=0
notinjava=0

# run LABEL BINARY NAME COMMAND
run()
{
    local label=$1 bin=$2 name=$3 cmd=$4
    selected ":$name $cmd" || return
    local dir=$OUTPUT/$label/$name
    local n=1
    while [ -e "$dir.$n" ]; do n=$((n+1)); done
    dir=$dir.$n
    mkdir -p "$dir"
    cp -r "$ROOT"/tests/cli_examples/. "$dir"
    if [ -n "$KEYS" ]; then cp "$KEYS"/*.pem "$dir"; fi
    (cd "$dir" && $TIMEOUT bash -c "xmq() { \"$bin\" \"\$@\"; }; xmqj() { \"$bin\" \"\$@\"; }; $cmd" > out.txt 2>&1 < /dev/null)
    local rc=$?
    if [ "$rc" = "0" ]
    then
        echo "OK $label $name: $cmd" >> "$RESULTS"
        ok=$((ok+1))
        printOK "cli example of :$name with $label: $cmd"
        count_test ok
    elif [ "$label" = "java" ] && grep -q 'not implemented in xmqj' "$dir/out.txt"
    then
        echo "NOT_IN_JAVA $label $name: $cmd" >> "$RESULTS"
        notinjava=$((notinjava+1))
        count_test skipped
    else
        echo "FAIL $label $name (rc=$rc): $cmd" >> "$RESULTS"
        printERROR "cli example of :$name with $label (rc=$rc): $cmd"
        head -5 "$dir/out.txt"
        failed=$((failed+1))
        count_test failed
    fi
}

skip()
{
    echo "SKIP $1 $2 ($3): $4" >> "$RESULTS"
    skipped=$((skipped+1))
    count_test skipped
}

while IFS=$'\t' read -r name test cmd
do
    if [ "$test" = "no" ]
    then
        skip all "$name" "test=no" "$cmd"
        continue
    fi
    if [ -z "$KEYS" ] && [[ "$cmd" =~ key\.pem|cert\.pem ]]
    then
        skip all "$name" "no openssl" "$cmd"
        continue
    fi
    if [[ "$cmd" =~ ^xmqj\  ]]
    then
        if [ -n "$XMQJ" ]; then run java "$XMQJ" "$name" "$cmd"; else skip java "$name" "no build/xmqj" "$cmd"; fi
        continue
    fi
    run c "$PROG" "$name" "$cmd"
    if [ -n "$XMQJ" ]; then run java "$XMQJ" "$name" "$cmd"; fi
done <<< "$EXAMPLES"

if [ "$failed" = "0" ]
then
    echo "cli examples: $ok ok, $skipped skipped, $notinjava not in xmqj"
else
    echo "cli examples ok: $ok failed: $failed skipped: $skipped not in xmqj: $notinjava, see $RESULTS"
    exit 1
fi
