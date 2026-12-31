#!/bin/bash
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the C command line (xmq) with the Java command line (xmqj) byte for byte,
# output, errors and exit code of "to-xml", on every xml file in the repository and in
# the libxml2 test suite (tests/libxml2), plain, after expand-entities and as canonical xml
# ("to-xml --c14n --with-comments", the c14n suite also --exclusive and --c14n11), of "to-html"
# and "to-xml" on every html file, of "transform" (to-xml and to-html) on the libxslt test suite
# (tests/libxslt) and of "validate" on the libxml2 schema test suite
# (tests/libxml2/test/schemas) and the tests/xsd_*.test cases, and of the XPath 3.1 commands: "select3"
# (to-json) with every expression of tests/select3_*.test and the cases of tests/xpath31_commands,
# and of "transform" with XSLT 3.0 the cases of tests/xslt30_commands.
#
# Usage: tests/test_cj.sh XMQ_BINARY XMQJ_BINARY OUTPUT_DIR
# JOBS=n sets the number of parallel jobs, otherwise it is the number of make -jN, otherwise all cores.
#
# The number of finished cases is shown while it runs, eg 123/4367, and how many of them differ.
# On a terminal it is a status line, otherwise a line is printed for every tenth of the cases.

. "$(dirname "$0")/common.sh"

X=$1
J=$2
OUT=$3
if [ ! -x "$X" ] || [ ! -x "$J" ] || [ -z "$OUT" ]
then
    echo "Usage: tests/test_cj.sh XMQ_BINARY XMQJ_BINARY OUTPUT_DIR"
    exit 1
fi

ROOT=$(cd "$(dirname "$0")/.." && pwd)
rm -rf "$OUT"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
X=$(cd "$(dirname "$X")" && pwd)/$(basename "$X")
J=$(cd "$(dirname "$J")" && pwd)/$(basename "$J")

# make -j40 testcj: make has only this command to run, but it passes on the -j40 in MAKEFLAGS.
# There is no number for a plain -j, and in the old make of macos.
if [ -z "$JOBS" ]
then
    for flag in $MAKEFLAGS
    do
        case "$flag" in -j[1-9]*) JOBS=${flag#-j} ;; esac
    done
fi
if [ -z "$JOBS" ]; then JOBS=$(nproc 2> /dev/null || getconf _NPROCESSORS_ONLN 2> /dev/null || echo 4); fi

# Files where C and Java deliberately or knowingly differ (file names, space separated).
EXCLUDE=""

FILES="$OUT/files.txt"
find "$ROOT" \( -path "$ROOT/build" -o -path "$ROOT/.git" -o -path "$ROOT/3rdparty" -o -path "$ROOT/fuzz_testcases" -o -path "$ROOT/fuzz_findings_clang" \) -prune -o -name "*.xml" -print > "$FILES"
# The libxml2 test suite is in tests/libxml2, found by the find above.
HTML_FILES="$OUT/html_files.txt"
find "$ROOT" \( -path "$ROOT/build" -o -path "$ROOT/.git" -o -path "$ROOT/3rdparty" -o -path "$ROOT/fuzz_testcases" -o -path "$ROOT/fuzz_findings_clang" \) -prune -o \( -name "*.html" -o -name "*.htm" \) -print > "$HTML_FILES"
for e in $EXCLUDE
do
    grep -v "/$e\$" "$FILES" > "$FILES.tmp"
    mv "$FILES.tmp" "$FILES"
done

# timeout is gtimeout (coreutils) on macOS, without either the commands run without a limit.
with_timeout()
{
    local t=$1
    shift
    if command -v timeout > /dev/null; then timeout "$t" "$@"
    elif command -v gtimeout > /dev/null; then gtimeout "$t" "$@"
    else "$@"
    fi
}
export -f with_timeout
export X J OUT
# one :to-xml|:to-html file [commands...], like onex and onev below it prints SAME or DIFF when it is done.
one()
{
    to=$1
    f=$2
    shift 2
    # The canonical xml cases, a single word so that xargs keeps them together.
    case "$to" in
    :to-xml-c14n) to=":to-xml --c14n --with-comments" ;;
    :to-xml-exc-c14n) to=":to-xml --exclusive" ;;
    :to-xml-c14n11) to=":to-xml --c14n11" ;;
    esac
    k=$(echo "$to $f $*" | md5sum | cut -c1-12)
    (cd "$OUT"; with_timeout 60 "$X" "$f" "$@" $to > "$OUT/$k.c" 2>&1; echo "rc=$?" >> "$OUT/$k.c")
    (cd "$OUT"; with_timeout 120 "$J" "$f" "$@" $to > "$OUT/$k.j" 2>&1; echo "rc=$?" >> "$OUT/$k.j")
    if cmp -s "$OUT/$k.c" "$OUT/$k.j"
    then
        rm "$OUT/$k.c" "$OUT/$k.j"
    else
        echo "DIFF: $f $* $to (diff $OUT/$k.c $OUT/$k.j)" >> "$OUT/differ.txt"
        echo DIFF
        return
    fi
    echo SAME
}
export -f one

touch "$OUT/differ.txt"
# The two forms of replace-entity with a file.
printf '<!DOCTYPE r [<!ENTITY e "x">]>\n<r a="b">&e;<c>&e;</c></r>\n' > "$OUT/replace_entity.xml"
printf '<!DOCTYPE d><!--n--><d>1</d><?p q?>\n' > "$OUT/with_file.xml"
# Every xml file plain, the files declaring entities also after expand-entities,
# and every html file to-html and to-xml.
CASES="$OUT/cases.txt"
{
    sed 's/^/:to-xml /' "$FILES"
    grep -l "<!ENTITY" $(cat "$FILES") 2>/dev/null | sed 's/^/:to-xml /;s/$/ :expand-entities/'
    sed 's/^/:to-html /' "$HTML_FILES"
    sed 's/^/:to-xml /' "$HTML_FILES"
    sed 's/^/:to-xml-c14n /' "$FILES"
    grep "/tests/libxml2/test/c14n/" "$FILES" | sed 's/^/:to-xml-exc-c14n /'
    grep "/tests/libxml2/test/c14n/" "$FILES" | sed 's/^/:to-xml-c14n11 /'
    echo ":to-xml $OUT/replace_entity.xml :replace-entity --with-file e $OUT/with_file.xml"
    echo ":to-xml $OUT/replace_entity.xml :replace-entity e --with-file=$OUT/with_file.xml"
    echo ":to-xml $OUT/replace_entity.xml :replace-entity e --with-text-file=$OUT/with_file.xml"
} > "$CASES"
NH=$(( $(wc -l < "$HTML_FILES") ))

# The files that the stylesheets, expressions and schemas read, and those that xsl:document and
# xsl:result-document write. What is refused without it is tested by tests/test_cmd_028_permissions.sh.
export PERMIT="--permit-reading-files=/ --permit-writing-files=$OUT --permit-env-var=TZ,HOME,XMQ_SELECT3_NO_SUCH_VARIABLE"

# transform: every stylesheet name.xsl with an input name.xml of the libxslt test suite
# and of tests/xml_diff/xslt, run from inside (a copy of) its directory like libxslt's
# runtest, with the parameters of runtest. C and Java run in their own copies, so that
# the files written by xsl:document can be compared too.
XSLT_DIRS=""
for d in REC2 REC general encoding documents numbers keys namespaces extensions reports
do
    [ -d "$ROOT/tests/libxslt/tests/$d" ] && XSLT_DIRS="$XSLT_DIRS $ROOT/tests/libxslt/tests/$d"
done
XSLT_DIRS="$XSLT_DIRS $ROOT/tests/xml_diff/xslt"
XSLT_CASES="$OUT/xslt_cases.txt"
: > "$XSLT_CASES"
for d in $XSLT_DIRS
do
    k=$(echo "$d" | md5sum | cut -c1-12)
    mkdir -p "$OUT/xslt/c/$k" "$OUT/xslt/j/$k"
    cp -r "$d"/. "$OUT/xslt/c/$k"
    cp -r "$d"/. "$OUT/xslt/j/$k"
    for x in "$d"/*.xsl
    do
        b=$(basename "$x" .xsl)
        [ -f "$d/$b.xml" ] && echo "$k $b $d :to-xml" >> "$XSLT_CASES" && echo "$k $b $d :to-html" >> "$XSLT_CASES"
    done
done
onex()
{
    k=$1
    b=$2
    d=$3
    to=$4
    r="$OUT/x_${k}_${b}_${to}"
    (cd "$OUT/xslt/c/$k"; with_timeout 60 "$X" $PERMIT "$b.xml" :transform "$b.xsl" test=passed_value test2=passed_value2 $to > "$r.c" 2>&1; echo "rc=$?" >> "$r.c")
    (cd "$OUT/xslt/j/$k"; with_timeout 120 "$J" $PERMIT "$b.xml" :transform "$b.xsl" test=passed_value test2=passed_value2 $to > "$r.j" 2>&1; echo "rc=$?" >> "$r.j")
    # The messages of XSLT 3.0 have the whole path of the stylesheet, also that of the copy.
    for c in c j; do sed "s#$OUT/xslt/$c/#DIR/#g" "$r.$c" > "$r.tmp"; mv "$r.tmp" "$r.$c"; done
    if cmp -s "$r.c" "$r.j"
    then
        rm "$r.c" "$r.j"
    else
        echo "DIFF: $d/$b.xsl transform $to (diff $r.c $r.j)" >> "$OUT/differ.txt"
        echo DIFF
        return
    fi
    echo SAME
}
export -f onex
NX=$(( $(wc -l < "$XSLT_CASES") ))

# validate: every schema prefix_N.xsd of the libxml2 schema suite with its instances
# prefix_*_M.xml (paired like schemasTest of runtest), run from tests/libxml2 with the
# relative paths of runtest, and the xsd_*.test cases of tests (see tests/test_xsd.sh).
VALIDATE_CASES="$OUT/validate_cases.txt"
: > "$VALIDATE_CASES"
SCHEMAS="$ROOT/tests/libxml2/test/schemas"
if [ -d "$SCHEMAS" ]
then
    for x in "$SCHEMAS"/*_*.xsd
    do
        b=$(basename "$x" .xsd)
        p=$b
        case "$p" in *_?) p=${p%_?} ;; esac
        case "$p" in *_?) p=${p%_?} ;; esac
        for i in "$SCHEMAS/${p}"_*.xml
        do
            [ -f "$i" ] || continue
            ib=$(basename "$i")
            # runtest only processes instances named ..._M.xml
            case "$ib" in *_?.xml) ;; *) continue ;; esac
            echo "$ROOT/tests/libxml2 ./test/schemas/$ib ./test/schemas/$b.xsd" >> "$VALIDATE_CASES"
        done
    done
fi
mkdir -p "$OUT/xsd"
for t in "$ROOT"/tests/xsd_*.test
do
    [ -f "$t" ] || continue
    n=$(basename "$t" .test)
    sed -n '/^XSD.*$/,/^INPUT$/p' "$t" | tail -n +2 | sed '$d' > "$OUT/xsd/$n.xsd"
    sed -n '/^INPUT$/,/^OUTPUT$/p' "$t" | tail -n +2 | sed '$d' > "$OUT/xsd/$n.input"
    echo "$OUT/xsd $n.input $n.xsd" >> "$VALIDATE_CASES"
done
onev()
{
    d=$1
    i=$2
    s=$3
    k=$(echo "$d $i $s" | md5sum | cut -c1-12)
    (cd "$d"; with_timeout 60 "$X" $PERMIT "$i" :validate "$s" :to-xml > "$OUT/v_$k.c" 2>&1; echo "rc=$?" >> "$OUT/v_$k.c")
    (cd "$d"; with_timeout 120 "$J" $PERMIT "$i" :validate "$s" :to-xml > "$OUT/v_$k.j" 2>&1; echo "rc=$?" >> "$OUT/v_$k.j")
    if cmp -s "$OUT/v_$k.c" "$OUT/v_$k.j"
    then
        rm "$OUT/v_$k.c" "$OUT/v_$k.j"
    else
        echo "DIFF: $d $i validate $s (diff $OUT/v_$k.c $OUT/v_$k.j)" >> "$OUT/differ.txt"
        echo DIFF
        return
    fi
    echo SAME
}
export -f onev
NV=$(( $(wc -l < "$VALIDATE_CASES") ))

# The XPath 3.1 commands: a line of xpath31_cases.txt is an input file and the commands as shell words.
XPATH_CASES="$OUT/xpath31_cases.txt"
: > "$XPATH_CASES"
mkdir -p "$OUT/xpath31"
for t in "$ROOT"/tests/select3_*.test
do
    n=$(basename "$t" .test)
    sed -n '/^INPUT$/,/^END$/p' "$t" | tail -n +2 | sed '$d' > "$OUT/xpath31/$n.xml"
    sed -n '/^END$/,$p' "$t" | tail -n +2 | grep -v '^=>\|^#\|^$' |
        while IFS= read -r e; do printf '%s :select3 -- %q :to-json\n' "$n.xml" "$e"; done >> "$XPATH_CASES"
done
cp "$ROOT"/tests/xpath31_commands/* "$OUT/xpath31"
grep -v '^#\|^$' "$OUT/xpath31/commands.txt" >> "$XPATH_CASES"
NP=$(( $(wc -l < "$XPATH_CASES") ))
# The number of a line of xpath31_cases.txt.
onep()
{
    line=$(sed -n "$1p" "$OUT/xpath31_cases.txt")
    r="$OUT/p_$1"
    (cd "$OUT/xpath31"; export TZ=UTC; eval "with_timeout 60 \"\$X\" $PERMIT $line" > "$r.c" 2>&1 < /dev/null; echo "rc=$?" >> "$r.c")
    (cd "$OUT/xpath31"; export TZ=UTC; eval "with_timeout 120 \"\$J\" $PERMIT $line" > "$r.j" 2>&1 < /dev/null; echo "rc=$?" >> "$r.j")
    if cmp -s "$r.c" "$r.j"
    then
        rm "$r.c" "$r.j"
    else
        echo "DIFF: $line (diff $r.c $r.j)" >> "$OUT/differ.txt"
        echo DIFF
        return
    fi
    echo SAME
}
export -f onep

# transform with XSLT 3.0: a line of xslt30_cases.txt is the arguments as shell words. C and Java run in
# their own copies of the directory, the files that they write are compared below. The name of the copy
# is taken out of the messages.
grep -v '^#\|^$' "$ROOT/tests/xslt30_commands/commands.txt" > "$OUT/xslt30_cases.txt"
NT=$(( $(wc -l < "$OUT/xslt30_cases.txt") ))
export ROOT
onet()
{
    line=$(sed -n "$1p" "$OUT/xslt30_cases.txt")
    r="$OUT/t_$1"
    for b in c j
    do
        d="$OUT/xslt30/$b/$1"
        mkdir -p "$d"
        cp -r "$ROOT/tests/xslt30_commands/." "$d"
        if [ $b = c ]; then P=$X; else P=$J; fi
        (cd "$d"; eval "with_timeout 120 \"\$P\" $PERMIT $line" > "$r.$b.tmp" 2>&1; echo "rc=$?" >> "$r.$b.tmp")
        sed "s#$OUT/xslt30/$b/#DIR/#g" "$r.$b.tmp" > "$r.$b"
        rm "$r.$b.tmp"
    done
    if cmp -s "$r.c" "$r.j"
    then
        rm "$r.c" "$r.j"
    else
        echo "DIFF: $line (diff $r.c $r.j)" >> "$OUT/differ.txt"
        echo DIFF
        return
    fi
    echo SAME
}
export -f onet
N=$(( $(wc -l < "$CASES") + NX + NV + NP + NT ))

# Read a SAME or DIFF for each finished case and show how many of the N cases are done.
progress()
{
    local result n=0 differ=0 text
    while read -r result
    do
        n=$((n+1))
        if [ "$result" = "DIFF" ]; then differ=$((differ+1)); fi
        text="$n/$N"
        if [ "$differ" != "0" ]; then text="$text $differ differ"; fi
        if [ -t 1 ]
        then
            printf '\r%s\033[K' "$text"
        elif [ $((n*10/N)) != $(((n-1)*10/N)) ]
        then
            echo "$text"
        fi
    done
    # The result is printed over the status line.
    if [ -t 1 ]; then printf '\r\033[K'; fi
}

{
    xargs -P "$JOBS" -L 1 bash -c 'one "$@"' _ < "$CASES"
    xargs -P "$JOBS" -L 1 bash -c 'onex "$@"' _ < "$XSLT_CASES"
    xargs -P "$JOBS" -L 1 bash -c 'onev "$@"' _ < "$VALIDATE_CASES"
    seq 1 "$NP" | xargs -P "$JOBS" -L 1 bash -c 'onep "$@"' _
    seq 1 "$NT" | xargs -P "$JOBS" -L 1 bash -c 'onet "$@"' _
} | progress

# The files written by xsl:document.
if ! diff -r "$OUT/xslt/c" "$OUT/xslt/j" > "$OUT/xslt_files.diff"
then
    echo "DIFF: files written by the transforms (see $OUT/xslt_files.diff)" >> "$OUT/differ.txt"
fi
# The files written by xsl:result-document.
if ! diff -r "$OUT/xslt30/c" "$OUT/xslt30/j" > "$OUT/xslt30_files.diff"
then
    echo "DIFF: files written by xsl:result-document (see $OUT/xslt30_files.diff)" >> "$OUT/differ.txt"
fi

D=$(( $(wc -l < "$OUT/differ.txt") ))
sort "$OUT/differ.txt" | sed "s#$ROOT/##"
if [ "$D" = "0" ]
then
    printOK "C and Java command lines give the same to-xml/to-html for $N cases ($NH html files, $NX transforms, $NV validates, $NP XPath 3.1, $NT XSLT 3.0)"
else
    printERROR "C and Java command lines differ in $D of $N cases ($NH html files, $NX transforms, $NV validates, $NP XPath 3.1, $NT XSLT 3.0)"
    exit 1
fi
