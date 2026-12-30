# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Build and run the programs of the W3C XSLT 3.0 suite, sourced by tests/test_xslt30.sh and
# tests/test_xslt30j.sh, which set BUILD and OUTPUT.

export TZ=UTC
# The current time of both engines, 2026-06-01T12:00:00Z. The case date-018 expects that
# 2026-12-23 is in the future.
export XSLT30_NOW=1780315200
# A crash is reported by the runner, no core dump is needed.
ulimit -c 0

# build_xslt30 PROGRAM...
build_xslt30()
{
    local p
    for p in "$@"
    do
        cc -O1 -Wall -Isrc/main/c -o "$OUTPUT/$p" tests/xslt30/$p.c $(./tests/xmq_link_libs.sh "$BUILD") || return 1
    done
}

# run_xslt30_c JOB_DIR OUT_DIR LOG: the cases are independent, so they run at the same time, on
# half of the cores since every case has a time limit. A set is split into parts of 10 cases, whose
# outputs are joined in the order of the set.
run_xslt30_c()
{
    local jobs=$(( $(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2) / 2 ))
    [ "$jobs" -lt 1 ] && jobs=1
    [ "$jobs" -gt 32 ] && jobs=32
    local parts="$OUTPUT/parts" set
    rm -rf "$parts"
    mkdir -p "$parts/jobs" "$parts/out"
    awk -v dir="$parts/jobs" '
        FNR == 1 { set = FILENAME; sub(/.*\//, "", set); sub(/\.job$/, "", set); cases = 0; part = "" }
        part == "" { part = sprintf("%s/%s@%05d.job", dir, set, cases / 10) }
        { print > part }
        $0 == "end" && ++cases % 10 == 0 { close(part); part = "" }' "$1"/*.job || return 1
    # The slowest set first, so that it is not alone at the end.
    ls "$parts/jobs" | sed -n 's/\.job$//p' | awk '/^regex-classes@/ { print; next } { rest = rest $0 "\n" } END { printf "%s", rest }' |
        xargs -P "$jobs" -n 1 "$OUTPUT/xslt30_run" "$parts/jobs" "$parts/out" 2> "$3" || return 1
    for set in "$1"/*.job
    do
        set=$(basename "$set" .job)
        # A set without cases has no parts.
        if [ -s "$1/$set.job" ]; then cat "$parts/out/$set"@*.out; fi > "$2/$set.out" || return 1
    done
    rm -rf "$parts"
}
