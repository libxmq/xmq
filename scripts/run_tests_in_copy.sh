#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the tests in a directory of their own with a copy of the tests and of the binaries, so
# that they are not disturbed by building and by editing tests while they run. Used by
# make test RUN=name (also testd and testa), which builds first.
#
# build/NAME is laid out as a source tree. Copied are the source files of tests/ (those that
# git knows and new ones, with their uncommitted changes), the built xmq, libxmq and
# testinternals, build/xmqj and the Makefile. The other directories that the tests read are
# links to the source tree: library, src (the headers), scripts, examples, doc, web and the
# built packages of libxmq-lite and the wasm libxmq, so a change there is seen by the run.
#
# The tests that compile the sources of the library instead of using the built binaries are
# skipped, they are run by make test: the dist example (it also writes in dist/), the
# libxml2 and libxslt suites and the fuzz regressions.
#
# The output is written to the terminal and to build/NAME/run.log, which starts with what
# was run and ends with the number of OK, ERR, FAIL and SKIP lines and the result.
# The exit code is 1 when a test fails. Several runs, with different names, can run at the
# same time. A run is removed by removing its directory.
#
# CATEGORY in the environment selects the categories to run, see tests/categories.txt.
#
# Usage: scripts/run_tests_in_copy.sh NAME release|debug|asan FILTER BUILD_DIR...

NAME=$1
TYPE=$2
FILTER=$3
shift 3

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 1

if [[ ! "$NAME" =~ ^[A-Za-z0-9_][A-Za-z0-9_.-]*$ ]]
then
    echo "RUN=$NAME must be a name of letters, digits and _ . -"
    exit 1
fi
COPY=$ROOT/build/$NAME
# Created here and not with mkdir -p, so that an existing directory is never written in.
if ! mkdir "$COPY"
then
    echo "Choose another name than $NAME, or remove build/$NAME if it is an old run."
    exit 1
fi
LOG=$COPY/run.log
failed()
{
    echo "ERROR: cannot create the copy for RUN=$NAME, $1" | tee -a "$LOG"
    exit 1
}

# The files of git, and the new files. A deleted file that is not committed is still listed.
git ls-files -z --cached --others --exclude-standard -- tests Makefile jproject.settings > "$COPY/files" || failed "git ls-files failed"
while IFS= read -r -d '' f
do
    if [ -e "$f" ] || [ -L "$f" ]; then printf '%s\0' "$f"; fi
done < "$COPY/files" > "$COPY/existing_files"
tar --null --no-recursion -T "$COPY/existing_files" -cf - | tar -C "$COPY" -xpf -
[ "${PIPESTATUS[*]}" = "0 0" ] || failed "copying the tests failed"
rm -f "$COPY/files" "$COPY/existing_files"

mkdir -p "$COPY/build" "$COPY/dist"
for d in library src scripts examples doc web make build/libxmq_lite build/libxmq_wasm
do
    if [ -d "$d" ]; then ln -s "$ROOT/$d" "$COPY/$d"; fi
done
for f in build/xmqj build/xmq-*.jar
do
    if [ -f "$f" ]; then cp -p "$f" "$COPY/build/"; fi
done

for dir in "$@"
do
    dir=${dir%/}
    host=$(basename "$dir")
    mkdir -p "$COPY/build/$host/$TYPE/parts"
    for f in spec.mk spec.inc
    do
        sed "s|$ROOT/|$COPY/|g; s|$ROOT\$|$COPY|; s|$ROOT\"|$COPY\"|g" "$dir/$f" > "$COPY/build/$host/$f" || failed "copying $dir/$f failed"
    done
    for f in xmq libxmq.a libxmq.so testinternals parts/testinternals
    do
        cp -p "$dir/$TYPE/$f" "$COPY/build/$host/$TYPE/$f" || failed "copying $dir/$TYPE/$f failed"
    done
done
DEFAULT=$(basename "$(readlink -f build/default)")
[ -d "$COPY/build/$DEFAULT" ] || DEFAULT=$(basename "$1")
ln -s "$DEFAULT" "$COPY/build/default"

# The copy is not a git repository, its make takes the version from dist/VERSION.
VERSION=$(cat build/VERSION)
echo "$VERSION" > "$COPY/dist/VERSION"
export GIT_CEILING_DIRECTORIES=$ROOT/build
START=$(date +%s)
{
    echo "Run:     $NAME"
    echo "Tests:   $TYPE${FILTER:+, FILTER=$FILTER}${CATEGORY:+, CATEGORY=$CATEGORY}"
    echo "Version: $VERSION"
    echo "Commit:  $(GIT_CEILING_DIRECTORIES='' git log -1 --format='%h %s')"
    echo "Started: $(date '+%Y-%m-%d %H:%M:%S')"
    echo
} | tee "$LOG"

"${MAKE:-make}" --no-print-directory -C "$COPY" test BINARY="$TYPE" RUN= XMQ_TEST_COPY=true FILTER="$FILTER" CATEGORY="$CATEGORY" 2>&1 | tee -a "$LOG"
RC=${PIPESTATUS[0]}

count() { grep -c -E "$1" "$LOG"; }
OK=$(count '^ OK ')
ERROR=$(count '^ ERROR ')
SKIP=$(count '^SKIP')
RESULT=PASSED
if [ "$RC" != "0" ] || [ "$ERROR" != "0" ]; then RESULT=FAILED; fi
SECONDS_USED=$(($(date +%s) - START))
{
    echo
    echo "Ended:   $(date '+%Y-%m-%d %H:%M:%S'), $((SECONDS_USED / 60)) min $((SECONDS_USED % 60)) s"
    echo "Result:  $RESULT, $OK OK, $ERROR ERROR, $SKIP SKIP, exit code $RC"
} | tee -a "$LOG"
echo "The report is in build/$NAME/run.log"
[ "$RESULT" = "PASSED" ]
