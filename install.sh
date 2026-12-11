#!/bin/sh

set -e

if [ "$1" = "" ] || [ "$1" = "-h" ]; then
    echo "Usage: install.sh [build_dir] [dest_dir]
    Example: install.sh build/default/release /usr/local
    "
    exit 0
fi

FROM="$1"
DESTDIR="$2"

if [ ! -f "$FROM/../spec.inc" ]; then
    echo "Oups, please supply a build dir such as build/default/release"
    exit 1
fi

if [ -z "$DESTDIR" ]; then
    . "$FROM/../spec.inc"
    DESTDIR="$PREFIX"
fi

if [ ! -d "$DESTDIR" ]; then
    echo "Oups, please supply a valid dest_dir directory. The directory \"$DESTDIR\" does not exist."
    exit 1
fi

#. "${FROM}/../spec.inc"

install_cmd="install -m 755 -s"
install_lib_cmd="install -m 644"
install_shared_lib_cmd="install -m 644 -s"

if [ "$(uname)" = "Darwin" ]; then
    install_cmd="install -m 755 -c"
    install_lib_cmd="install -m 644 -c"
    install_shared_lib_cmd="install -m 644 -c"
fi

# Ensure destination directories exist
mkdir -p "${DESTDIR}/bin"
mkdir -p "${DESTDIR}/lib"
mkdir -p "${DESTDIR}/share/man/man1"
mkdir -p "${DESTDIR}/share/bash-completion/completions"

$install_cmd "${FROM}/xmq" "${DESTDIR}/bin/xmq"
$install_lib_cmd "${FROM}/libxmq.a" "${DESTDIR}/lib/libxmq.a"
$install_shared_lib_cmd "${FROM}/libxmq.so" "${DESTDIR}/lib/libxmq.so"
mkdir -p "${DESTDIR}/include"
cp "src/main/c/xmq.h" "${DESTDIR}/include/xmq.h"
chmod 644 "${DESTDIR}/include/xmq.h"
install -m 644 "doc/xmq.1" "${DESTDIR}/share/man/man1/xmq.1"
install -m 644 "scripts/autocompletion_for_xmq.sh" "${DESTDIR}/share/bash-completion/completions/xmq"

# The library of grammars and stylesheets, used by ixml:name and xsl:name. xmq looks for
# it in share/xmq/library next to its bin directory before it downloads from libxmq.org.
LIBRARY_DEST="${DESTDIR}/share/xmq/library"
(cd library && find . -name 'test-*' -prune -o -name 'c-tests' -prune -o -type f \
     \( -name '*.ixml' -o -name '*.xslq' -o -name '*.xml' -o -name '*.xmq' \) -print) |
while read -r f
do
    mkdir -p "$(dirname "${LIBRARY_DEST}/$f")"
    install -m 644 "library/$f" "${LIBRARY_DEST}/$f"
done

# xmqj (the Java command line) and xmqjs (the wasm command line for node), if they are
# built: install does not build them, since sudo make install would then run maven and
# emcc as root. xmqj is one executable file (a script with the jar appended). xmqjs needs
# xmqjs.wasm next to it, so both go into share/xmq/xmqjs and bin/xmqjs is a symlink (node
# follows it). xmqjs finds the library in share/xmq/library next to that directory.
INSTALLED="xmq and libxmq"
if [ -f build/xmqj ]
then
    install -m 755 build/xmqj "${DESTDIR}/bin/xmqj"
    INSTALLED="$INSTALLED, xmqj"
else
    echo "Not installing xmqj, it is not built (make xmqj)."
fi
if [ -f build/xmqjs ] && [ -f build/xmqjs.wasm/xmqjs.wasm ]
then
    mkdir -p "${DESTDIR}/share/xmq/xmqjs"
    install -m 755 build/xmqjs "${DESTDIR}/share/xmq/xmqjs/xmqjs"
    install -m 644 build/xmqjs.wasm/xmqjs.wasm "${DESTDIR}/share/xmq/xmqjs/xmqjs.wasm"
    ln -sf ../share/xmq/xmqjs/xmqjs "${DESTDIR}/bin/xmqjs"
    INSTALLED="$INSTALLED, xmqjs"
else
    echo "Not installing xmqjs, it is not built (make xmqjs)."
fi

echo
echo "Installed $INSTALLED into: $DESTDIR"
