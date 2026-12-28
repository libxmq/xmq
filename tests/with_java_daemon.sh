#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Run a command with a java daemon of its own, that is stopped afterwards. Every build/xmqj that the
# command runs is then executed by the daemon, which saves the start of java. XMQ_JAVA_DAEMON is
# only set for the command, another daemon is not affected.
#
# With DAEMON=no the command is run without a daemon, as in the github builds: a java that has
# just started can have other bugs than one that has run for a while.
#
# Usage: tests/with_java_daemon.sh COMMAND [ARG...]

unset XMQ_JAVA_DAEMON
if [ "$DAEMON" = "no" ]; then exec "$@"; fi

# If this script is killed the daemon exits by itself. A single test can take minutes.
XMQ_JAVA_DAEMON=$(build/xmqj --start-daemon --max-idle=10m) || exit 1
export XMQ_JAVA_DAEMON
trap 'build/xmqj --stop-daemon' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
"$@"
