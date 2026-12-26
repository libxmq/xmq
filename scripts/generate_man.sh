#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Print the man page doc/xmq.1 with its generated part made again from the command
# registry src/main/internal_library/xmqcommands.xmq: the lines between the markers
#   .\" BEGIN GENERATED
#   .\" END GENERATED
# are replaced with the output of src/main/internal_library/commands-to-man.xslq.
# make man writes the result to doc/xmq.1, tests/test_cli_man.sh checks that it is
# up to date.
#
# Usage: scripts/generate_man.sh XMQ_BINARY [MAN_PAGE]

XMQ=$1
MAN=${2:-doc/xmq.1}

if [ -z "$XMQ" ]
then
    echo "Usage: scripts/generate_man.sh XMQ_BINARY [MAN_PAGE]" >&2
    exit 1
fi

if ! grep -q '^\.\\" BEGIN GENERATED' "$MAN" || ! grep -q '^\.\\" END GENERATED' "$MAN"
then
    echo "scripts/generate_man.sh: $MAN has no BEGIN GENERATED and END GENERATED markers" >&2
    exit 1
fi

GENERATED=$("$XMQ" src/main/internal_library/xmqcommands.xmq \
                   :transform src/main/internal_library/commands-to-man.xslq :to-text) || exit 1

sed -n '1,/^\.\\" BEGIN GENERATED/p' "$MAN"
printf '%s\n' "$GENERATED"
sed -n '/^\.\\" END GENERATED/,$p' "$MAN"
