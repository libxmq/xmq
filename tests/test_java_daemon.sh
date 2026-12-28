#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# The java daemon (xmqj --start-daemon): a command gives the same stdout, stderr and exit code
# with it as without it. Also stdin, pipes, many commands at the same time, the environment,
# another directory, and that it stops when told to and when it is not used.
#
# Usage: tests/test_java_daemon.sh build/xmqj OUTPUT_DIR

. "$(dirname "$0")/common.sh"

if [ -z "$1" ] || [ -z "$2" ]
then
    echo "Usage: tests/test_java_daemon.sh build/xmqj OUTPUT_DIR"
    exit 1
fi

XMQJ=$(realpath "$1")
rm -rf "$2/java_daemon"
mkdir -p "$2/java_daemon"
OUT=$(realpath "$2/java_daemon")
FAILED=0
unset XMQ_JAVA_DAEMON

check()
{
    local name=$1
    shift
    if "$@"; then printOK "java daemon: $name"; else printERROR "java daemon: $name (see $OUT)"; FAILED=1; fi
}

gone()
{
    # The files are removed just before it exits.
    for _ in $(seq 100); do if [ ! -e "${1#unix:}" ]; then return 0; fi; sleep 0.1; done
    return 1
}

DAEMON=$("$XMQJ" --start-daemon) || { printERROR "java daemon: it did not start"; exit 1; }
trap 'XMQ_JAVA_DAEMON=$DAEMON "$XMQJ" --stop-daemon' EXIT

# same NAME INPUT COMMAND: the command, which can use $XMQJ and stdin, with and without the daemon.
same()
{
    local name=$1 input=$2 cmd=$3
    printf "$input" | bash -c "$cmd" > "$OUT/$name.java" 2>&1; echo "rc=$?" >> "$OUT/$name.java"
    printf "$input" | XMQ_JAVA_DAEMON=$DAEMON bash -c "$cmd" > "$OUT/$name.daemon" 2>&1; echo "rc=$?" >> "$OUT/$name.daemon"
    check "$name" cmp "$OUT/$name.java" "$OUT/$name.daemon"
}

export XMQJ OUT
printf 'a { b=1 c=åäö }\n' > "$OUT/a.xmq"
awk 'BEGIN { print "x {"; for (i = 0; i < 40000; i++) print "  y = " i; print "}" }' > "$OUT/large.xmq"
same file '' '"$XMQJ" "$OUT/a.xmq" :to-xml'
same stdin 'a=1' '"$XMQJ" :to-xml'
same no_arguments '' '"$XMQJ"'
same large_output '' '"$XMQJ" "$OUT/large.xmq" :to-json'
same parse_error 'a={' '"$XMQJ" :to-xml'
same no_such_file '' '"$XMQJ" nosuch.xmq :to-xml'
same bad_option '' '"$XMQJ" "$OUT/a.xmq" :to-xml --nosuch'
same pipe '' '"$XMQJ" "$OUT/large.xmq" :to-xml | "$XMQJ" - :to-json | "$XMQJ" - :to-xmq'
same stdin_is_left 'one\ntwo\n' 'while read -r l; do echo "$l"; "$XMQJ" "$OUT/a.xmq" :to-json; done'
same closed_pipe '' '"$XMQJ" "$OUT/large.xmq" :to-xml | head -c 10'
same environment '' 'XMQ_BG=dark "$XMQJ" "$OUT/a.xmq" :render-terminal; XMQ_BG=mono "$XMQJ" "$OUT/a.xmq" :render-terminal'
same only_style '' '"$XMQJ" "$OUT/a.xmq" :render-html --only-style'
# :sign runs openssl, with the PATH and stderr of the caller.
printf 'a(ID=x) { b=1 }\n' > "$OUT/sign.xmq"
echo "not a key" > "$OUT/bad.pem"
mkdir -p "$OUT/path"
for i in sh dirname basename which java; do ln -s "$(command -v $i)" "$OUT/path/$i"; done
same no_openssl '' 'PATH="$OUT/path" "$XMQJ" "$OUT/sign.xmq" :sign /a --key="$OUT/bad.pem" :to-xml'
same openssl_stderr '' '"$XMQJ" "$OUT/sign.xmq" :sign /a --key="$OUT/bad.pem" :to-xml 2>&1 | sed "s/^[0-9A-F]*:error/error/"'
same other_directory '' 'cd "$OUT" && "$XMQJ" a.xmq :to-xml'

# Many at the same time, each gets its own output.
seq 200 | XMQ_JAVA_DAEMON=$DAEMON xargs -P 20 -I{} bash -c 'echo "n={}" | "$XMQJ" - :to-xml > "$OUT/many_{}"'
MANY=true
for i in $(seq 200); do if [ "$(cat "$OUT/many_$i")" != "<n>$i</n>" ]; then MANY=false; fi; done
check "200 commands, 20 at the same time" $MANY

check "--start-daemon uses the one that runs" [ "$(XMQ_JAVA_DAEMON=$DAEMON "$XMQJ" --start-daemon)" = "$DAEMON" ]
ELSEWHERE=$(cd "$OUT" && XMQ_JAVA_DAEMON=$DAEMON "$XMQJ" --start-daemon --max-idle=1s)
check "but not in another directory" [ "$ELSEWHERE" != "$DAEMON" ]
OTHER=$(XMQ_JAVA_DAEMON=unix:/nonexistent/socket "$XMQJ" --start-daemon --max-idle=1s)
check "nor if it does not run" [ -S "${OTHER#unix:}" ]
gone "$OTHER"
OTHER=$("$XMQJ" --start-daemon --max-idle=1s)
check "two daemons" [ "$OTHER" != "$DAEMON" ]
check "--max-idle=1s stops it" gone "$OTHER"
check "it runs without the stopped daemon" [ "$(XMQ_JAVA_DAEMON=$OTHER "$XMQJ" "$OUT/a.xmq" :to-xml 2>&1)" = "<a><b>1</b><c>åäö</c></a>" ]
for t in 0s 5 5d -1s s ''
do
    if "$XMQJ" --start-daemon --max-idle="$t" > "$OUT/idle_$t" 2>&1; then BAD=false; else BAD=true; fi
    check "--max-idle=$t is refused" $BAD
done
check "the other one still runs" [ -S "${DAEMON#unix:}" ]
XMQ_JAVA_DAEMON=$DAEMON "$XMQJ" --stop-daemon
check "--stop-daemon" gone "$DAEMON"
check "its directory is removed" [ ! -e "$(dirname "${DAEMON#unix:}")" ]
exit $FAILED
