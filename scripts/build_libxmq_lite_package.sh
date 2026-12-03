#!/bin/sh
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

# Pack the npm package of libxmq-lite (make libxmq_lite) with npm pack:
#   scripts/build_libxmq_lite_package.sh build/libxmq_lite/package build/libxmq_lite
# The packed file is OUTPUT/libxmq-VERSION.tgz, VERSION from the package.json of the
# package. Install it with npm install OUTPUT/libxmq-VERSION.tgz.

set -e

if [ -z "$1" ] || [ -z "$2" ]
then
    echo "Usage: build_libxmq_lite_package.sh package_dir output_dir"
    exit 1
fi

PKG="$1"
OUTPUT="$2"

if [ ! -f "$PKG/package.json" ] || [ ! -f "$PKG/esm/index.js" ]
then
    echo "build_libxmq_lite_package.sh: $PKG is not built, run make libxmq_lite"
    exit 1
fi

VERSION=$(node -p "require('$(realpath "$PKG")/package.json').version")
mkdir -p "$OUTPUT"
OUTPUT=$(realpath "$OUTPUT")
rm -f "$OUTPUT"/libxmq-lite-*.tgz
(cd "$PKG" && npm pack --silent --pack-destination "$OUTPUT") > /dev/null
echo "Built $2/libxmq-lite-$VERSION.tgz ($(tar tzf "$OUTPUT/libxmq-lite-$VERSION.tgz" | wc -l) files)"
