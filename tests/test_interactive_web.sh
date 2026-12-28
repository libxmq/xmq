#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Interactive tests of the web site in a headless Firefox: serve WEB_DIR (made by make web,
# with the wasm libxmq of make libxmq_wasm) on a free local port with python3, start
# Firefox with WebDriver BiDi on another free port and a fresh profile, and run every
# tests/web/test_*.mjs with tests/web/bidi.mjs (node 22 or later). Each check prints OK: or
# FAIL:, the results and screenshots are written to OUTPUT_DIR/<test>/. The server and
# Firefox are stopped afterwards. Not part of make test, it needs firefox, node and python3.
#
# Usage: tests/test_interactive_web.sh [WEB_DIR] [OUTPUT_DIR]

. "$(dirname "$0")/common.sh"

WEB=${1:-build/web}
OUTPUT=${2:-build/x86_64-pc-linux-gnu/release/test_output/interactive_web}
TIMEOUT=${TIMEOUT:-300}

for tool in firefox node python3
do
    if ! command -v $tool > /dev/null
    then
        printERROR "test_interactive_web needs $tool"
        exit 1
    fi
done
if [ ! -f "$WEB/libxmq/libxmq.wasm" ]
then
    printERROR "$WEB/libxmq/libxmq.wasm not found, run make libxmq_wasm and make web"
    exit 1
fi

rm -rf "$OUTPUT"
mkdir -p "$OUTPUT/profile"

free_port()
{
    python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1]); s.close()'
}

HTTP_PORT=$(free_port)
python3 -m http.server $HTTP_PORT --bind 127.0.0.1 --directory "$WEB" > "$OUTPUT/http.log" 2>&1 &
HTTP_PID=$!

BIDI_PORT=$(free_port)
firefox --headless --no-remote --profile "$OUTPUT/profile" --remote-debugging-port=$BIDI_PORT about:blank > "$OUTPUT/firefox.log" 2>&1 &
FIREFOX_PID=$!

cleanup()
{
    kill $FIREFOX_PID $HTTP_PID 2> /dev/null
    wait $FIREFOX_PID $HTTP_PID 2> /dev/null
}
trap cleanup EXIT

# Wait for Firefox and the server.
for i in $(seq 1 100)
do
    if grep -q 'WebDriver BiDi listening' "$OUTPUT/firefox.log" && python3 -c "import urllib.request; urllib.request.urlopen('http://127.0.0.1:$HTTP_PORT/')" 2> /dev/null
    then
        break
    fi
    sleep 0.2
done
if ! grep -q 'WebDriver BiDi listening' "$OUTPUT/firefox.log"
then
    printERROR "firefox did not start, see $OUTPUT/firefox.log"
    exit 1
fi

FAILED=0
for test in tests/web/test_*.mjs
do
    name=$(basename $test .mjs)
    mkdir -p "$OUTPUT/$name"
    echo "Running $name"
    if ! timeout $TIMEOUT node tests/web/bidi.mjs $BIDI_PORT "http://127.0.0.1:$HTTP_PORT/" "$OUTPUT/$name" $test
    then
        FAILED=1
    fi
done

if [ "$FAILED" = "0" ]
then
    printOK "test_interactive_web, the results and screenshots are in $OUTPUT"
else
    printERROR "test_interactive_web failed, see $OUTPUT"
fi
exit $FAILED
