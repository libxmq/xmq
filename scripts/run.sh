#!/bin/sh

if [ -n "$DEBUG" ]
then
    set -x
fi

# With XMQ_JAVA_DAEMON=$(xmqj --start-daemon) the commands are sent to a java that is already running,
# by xmqjd next to this script. JAVA_OPTS are those of the daemon.
if [ -n "$XMQ_JAVA_DAEMON" ] || [ "$1" = "--start-daemon" ] || [ "$1" = "--stop-daemon" ]
then
    case "$0" in
        */*) XMQJD_PROGRAM=$0 ;;
        *) XMQJD_PROGRAM=./$0 ;;
    esac
    if [ -x "${XMQJD_PROGRAM%/*}/xmqjd" ]
    then
        export XMQJD_PROGRAM
        # shellcheck disable=SC2086
        exec "${XMQJD_PROGRAM%/*}/xmqjd" $RUN_ARGS "$@"
    fi
    if [ -z "$XMQ_JAVA_DAEMON" ]
    then
        echo "xmqj: ${XMQJD_PROGRAM%/*}/xmqjd not found, run make xmqj" >&2
        exit 1
    fi
    unset XMQJD_PROGRAM
fi

WORKING_DIR="$(pwd)"

cd "$(dirname "$0")" || exit 1
jarfile=$(pwd)/$(basename "$0")
jarfolder="$( (cd "$(dirname "$jarfile")" && pwd -P) )"

cd "$WORKING_DIR" || exit 1

if [ -n "$(which java)" ]
then
    javaexe="$(which java)"
elif [ -n "$JAVA_HOME" ] && [ -x "$JAVA_HOME/bin/java" ]
then
    javaexe="$JAVA_HOME/bin/java"
elif type -p java > /dev/null 2>&1
then
    javaexe=$(type -p java)
elif [ -x "/usr/bin/java" ]
then
    javaexe="/usr/bin/java"
else
    echo "Unable to find Java"
    exit 1
fi

# The jvm prints its warnings on stdout, where they corrupt the output, eg in a pipe
# xmqj a.xml :to-json | xmqj ... a warning that the hsperfdata file is locked by another
# process. -XX:-UsePerfData skips that file (only used by monitoring tools like jstat) and
# the jvm warnings are printed on stderr instead.
"$javaexe" -XX:-UsePerfData -Xlog:disable -Xlog:all=warning:stderr -Dsun.misc.URLClassPath.disableJarChecking=true -ea $JAVA_OPTS --enable-preview -jar "$jarfile" $RUN_ARGS "$@"
RC="$?"

if [ "$RC" != "0" ]
then
    if [ -n "$DEBUG" ]
    then
        echo Failure when executing command:
        echo "$javaexe" -XX:-UsePerfData -Xlog:disable -Xlog:all=warning:stderr -Dsun.misc.URLClassPath.disableJarChecking=true -ea $JAVA_OPTS --enable-preview -jar "$jarfile" $RUN_ARGS "$@"
    fi
fi

exit $RC
