#!/bin/bash
# libxmq - Copyright 2023-2026 Fredrik Öhrström (spdx: MIT)
#
# Run the tests of a build of xmq. The tests are in tests/test_category_*.sh, one script for
# each category in tests/categories.txt, they are run in the order of that file until one fails.
#
# Usage: tests/test.sh BUILD_DIR OUTPUT_DIR [FILTER]
#   eg   tests/test.sh build/default/release build/test_x86_64-pc-linux-gnu_release
#
# FILTER is a regular expression that selects tests, see tests/category_common.sh.
# The output of a category is in OUTPUT_DIR/CATEGORY.
# In the environment:
#   CATEGORY="yaml json"    run only these categories.
#   XMQ_TEST_ALL=true       run also the parts that only make test runs (test in categories.txt).
#   XMQ_TEST_CONTINUE=true  do not stop at the first failure.
#
# The last line is the number of tests, see tests/common.sh.

BUILD=$1
OUTPUT=$2
FILTER=$3

if [ -z "$BUILD" ] || [ -z "$OUTPUT" ]
then
    echo "Usage: tests/test.sh build_dir output_dir [filter]"
    exit 1
fi

# The categories to run, those that are make targets are not run from here.
RUN=""
while IFS='|' read -r tag where _
do
    tag=${tag// /}
    where=${where// /}
    case "$tag" in ''|'#'*) continue ;; esac
    if [ -n "$CATEGORY" ]
    then
        case " $CATEGORY " in *" $tag "*) ;; *) continue ;; esac
        if [ "$where" != "test.sh" ] && [ "$where" != "test" ]; then continue; fi
    elif [ "$where" != "test.sh" ]
    then
        if [ "$where" != "test" ] || [ "$XMQ_TEST_ALL" != "true" ]; then continue; fi
    fi
    RUN="$RUN $tag"
done < tests/categories.txt

# Without a CATEGORY a FILTER matches only the names of test files and scripts.
if [ -z "$CATEGORY" ]; then export XMQ_TEST_NAMES_ONLY=true; fi

. tests/common.sh
start_counts
RC=0
for tag in $RUN
do
    rm -rf "${OUTPUT:?}/$tag"
    "tests/test_category_$tag.sh" "$BUILD" "$OUTPUT/$tag" "$FILTER" && continue
    # The remaining categories are only counted.
    RC=1
    export XMQ_TEST_COUNT_ONLY=true
done
end_counts
exit $RC
