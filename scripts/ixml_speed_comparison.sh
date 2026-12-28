#!/bin/bash
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the speed of ixml parsers on Java, C, json and csv files of four sizes:
#   xmq           the ixml engine of xmq (Earley), interprets the grammar
#   markup-blitz  LALR+GLR in Java, compiles the grammar to tables when it starts
#   gen C         the C parser from xmqj :generate-parser --c
#   gen Java      the Java parser from xmqj :generate-parser --java
#
# Prints a table with all times in ms, medians of several runs:
#   whole command  a new process that parses the file once and prints it as xml. For xmq and
#                  markup-blitz it includes reading the grammar, for Java starting the JVM.
#   warm parse     only the parse, repeated in the same process with the grammar already
#                  prepared. xmq, gen C and gen Java build a document, markup-blitz sends
#                  its result to a handler that ignores it.
#
# The Java and C inputs are source files of xmq (the C files preprocessed, *.o.source of the
# build). The json and csv inputs are generated, the same every time.
#
# The generators refuse =* (controlled ambiguity) in c.ixml, they get a copy with = that
# accepts the same input, like in tests/parse_myself_common.sh. So gen C and gen Java can choose
# another reading of ambiguous C, eg T(x); that can be a call or a declaration.
#
# Usage: scripts/ixml_speed_comparison.sh [BUILD_DIR] [OUTPUT_DIR]
# Needs make release and make xmqj. Settings from the environment:
#   LANGS="java c json csv"   the languages to compare
#   RUNS=5                    whole commands for each value
#   WARM=1                    seconds to measure (and to warm up before that) for each value
#   JOBS=1                    parsers measured at the same time, default 4 with 16 cpus or more
#   BLITZ_JAR=markup-blitz.jar  default ~/opt/markup-blitz.jar, without it the column is -
#   JSON_GRAMMAR=FILE         default library/data/json.ixml, eg tests/ixml/correct/json.ixml, that is slower when generated

export LC_ALL=C

BUILD=${1:-build/default/release}
OUT=${2:-$BUILD/test_output/ixml_speed_comparison}
LANGS=${LANGS:-java c json csv}
RUNS=${RUNS:-5}
WARM=${WARM:-1}
CPUS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)
JOBS=${JOBS:-$([ "$CPUS" -ge 16 ] && echo 4 || echo 1)}
BLITZ_JAR=${BLITZ_JAR:-$HOME/opt/markup-blitz.jar}
JSON_GRAMMAR=${JSON_GRAMMAR:-library/data/json.ixml}
XMQ=$BUILD/xmq
XMQJ=build/xmqj

die()
{
    echo "ERROR: $*" >&2
    exit 1
}

[ -x "$XMQ" ] || die "$XMQ not found, run make release from the root of the source."
[ -x "$XMQJ" ] && [ -d build/classes ] || die "$XMQJ not found, run make xmqj."
[ -f "$BLITZ_JAR" ] || { echo "Note: $BLITZ_JAR not found, set BLITZ_JAR to include markup-blitz." >&2; BLITZ_JAR=""; }

# Only files that this script creates are written here.
mkdir -p "$OUT/in" "$OUT/classes" "$OUT/res" || exit 1
rm -f "$OUT"/res/*.txt

grammar()
{
    case $1 in
    java) echo library/lang/java.ixml ;;
    c)    echo library/lang/c.ixml ;;
    json) echo "$JSON_GRAMMAR" ;;
    csv)  echo library/data/csv.ixml ;;
    *)    die "unknown language $1" ;;
    esac
}

# Print about SIZE bytes of json or csv. The random numbers are our own, awk's differ.
generate_input()
{
    awk -v kind="$1" -v size="$2" '
    function r(n) { seed = (seed * 16807) % 2147483647; return seed % n }
    function text(n,  s) { s = w[r(nw) + 1]; while (--n > 0) s = s " " w[r(nw) + 1]; return s }
    BEGIN {
        seed = 4711
        nw = split("alpha beta gamma delta parser grammar table engine value order river mountain", w, " ")
        if (kind == "json") printf "["
        else print "id,name,text,price,active"
        for (i = 1; n < size; i++)
        {
            if (kind == "json")
                l = sprintf("%s{\n  \"id\": %d,\n  \"name\": \"%s\",\n  \"text\": \"%s \\\"%s\\\"\\n%s\",\n  \"price\": %d.%02d,\n  \"active\": %s,\n  \"tags\": [\"%s\", \"%s\"],\n  \"size\": {\"w\": %d, \"h\": -%de-3, \"note\": null}\n}",
                            i > 1 ? ",\n" : "", i, text(2), text(8), text(1), text(4), r(1000), r(100),
                            r(2) ? "true" : "false", text(1), text(1), 1 + r(99), 1 + r(99))
            else
                l = sprintf("%d,%s,\"%s, \"\"%s\"\" %s\",%d.%02d,%s\n",
                            i, text(2), text(5), text(1), text(3), r(1000), r(100), r(2) ? "true" : "false")
            printf "%s", l
            n += length(l)
        }
        if (kind == "json") print "]"
    }'
}

# The four input files are named LANG_1 to LANG_4, smallest first.
make_inputs()
{
    local lang=$1 i=1 f files
    local src=src/main/java/org/libxmq/imp
    case $lang in
    java) files="$src/ixml/earley/EarleyTrace.java $src/ixml/IXMLGenerateC.java $src/Cli.java $src/xml/xpath31/XPath31Parser.java" ;;
    c)    files="$BUILD/parts/xml_chars.o.source $BUILD/parts/stack.o.source $BUILD/parts/yaep_util.o.source $BUILD/parts/xml_xpath.o.source" ;;
    *)    files="10000 50000 125000 350000" ;;
    esac
    for f in $files
    do
        case $lang in
        java|c) cp "$f" "$OUT/in/${lang}_$i" || die "missing input $f" ;;
        *)      generate_input "$lang" "$f" > "$OUT/in/${lang}_$i" ;;
        esac
        i=$((i+1))
    done
}

# The C program: gen|engine once|warm SECONDS GRAMMAR FILE...
write_c_harness()
{
    cat <<'END'
#define XMQ_PARSER_NO_MAIN
#include PARSER
#include <time.h>

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static int cmp(const void *a, const void *b)
{
    double x = *(const double*)a, y = *(const double*)b;
    return x < y ? -1 : x > y;
}

static char *load(const char *name, size_t *len)
{
    FILE *f = fopen(name, "rb");
    if (!f) { perror(name); exit(1); }
    fseek(f, 0, SEEK_END);
    *len = (size_t)ftell(f);
    rewind(f);
    char *b = (char*)malloc(*len + 1);
    if (fread(b, 1, *len, f) != *len) { perror(name); exit(1); }
    b[*len] = 0;
    fclose(f);
    return b;
}

static XMQDoc *parse(XMQDoc *grammar, const char *b, size_t len)
{
    XMQDoc *doc = NULL;
    bool ok;
    (void)!xmqNewDoc(&doc);
    if (grammar) ok = xmqParseBufferWithIXML(doc, b, b + len, grammar, 0) == XMQ_OK;
    else
    {
        p_Error e;
        ok = p_parse(doc, b, b + len, &e);
    }
    if (!ok) { fprintf(stderr, "the parse failed\n"); exit(1); }
    return doc;
}

int main(int argc, char **argv)
{
    XMQDoc *grammar = NULL;
    double limit = atof(argv[3]) * 1000;
    static double times[1000000];
    if (!strcmp(argv[1], "engine"))
    {
        (void)!xmqNewDoc(&grammar);
        if (xmqParseFileWithType(grammar, argv[4], NULL, XMQ_CONTENT_IXML, 0) != XMQ_OK) return 1;
    }
    for (int i = 5; i < argc; i++)
    {
        size_t len;
        char *b = load(argv[i], &len);
        if (!strcmp(argv[2], "once"))
        {
            XMQDoc *doc = parse(grammar, b, len);
            XMQOutputSettings *os = NULL;
            (void)!xmqNewOutputSettings(&os);
            xmqSetAddIndent(os, 0);
            xmqSetOutputFormat(os, XMQ_CONTENT_XML);
            xmqSetupPrintStdOutStdErr(os);
            xmqPrint(doc, os);
            return 0;
        }
        /* The first parse is not measured. */
        xmqFreeDoc(parse(grammar, b, len));
        int n = 0;
        double start = now();
        while (n < 1000000 && (n < 3 || now() - start < limit))
        {
            double t = now();
            xmqFreeDoc(parse(grammar, b, len));
            times[n++] = now() - t;
        }
        qsort(times, (size_t)n, sizeof(double), cmp);
        printf("%.3f\n", times[n / 2]);
        fflush(stdout);
        free(b);
    }
    return 0;
}
END
}

# The Java programs: Gen CLASS once|warm SECONDS FILE... and Blitz GRAMMAR SECONDS FILE...
write_java_harness()
{
    cat > "$OUT/Warm.java" <<'END'
import java.util.*;

class Warm
{
    interface Parse { Object run() throws Exception; }
    static volatile Object sink;

    /** Warm up for the given seconds, then measure as long and print the median in ms. */
    static void measure(double seconds, Parse p) throws Exception
    {
        long limit = (long)(seconds * 1e9);
        long start = System.nanoTime();
        do sink = p.run(); while (System.nanoTime() - start < limit);
        List<Long> times = new ArrayList<>();
        start = System.nanoTime();
        while (times.size() < 3 || System.nanoTime() - start < limit)
        {
            long t = System.nanoTime();
            sink = p.run();
            times.add(System.nanoTime() - t);
        }
        Collections.sort(times);
        System.out.printf(Locale.ROOT, "%.3f%n", times.get(times.size() / 2) / 1e6);
    }

    /** Run in a thread with a stack that is big enough for deep parse trees. */
    static void run(Parse p) throws Exception
    {
        Throwable[] error = new Throwable[1];
        Thread t = new Thread(null, () -> { try { p.run(); } catch (Throwable e) { error[0] = e; } }, "parse", 1L << 29);
        t.start();
        t.join();
        if (error[0] != null)
        {
            error[0].printStackTrace();
            System.exit(1);
        }
    }
}
END
    cat > "$OUT/Gen.java" <<'END'
import java.nio.file.*;

public class Gen
{
    public static void main(String[] args) throws Exception
    {
        Warm.run(() ->
        {
            var parse = Class.forName(args[0]).getMethod("parse", String.class);
            for (int i = 3; i < args.length; i++)
            {
                String in = Files.readString(Path.of(args[i]));
                if (args[1].equals("warm"))
                {
                    Warm.measure(Double.parseDouble(args[2]), () -> parse.invoke(null, in));
                    continue;
                }
                var doc = (org.libxmq.imp.xml.XmlDocument)parse.invoke(null, in);
                System.out.write(org.libxmq.imp.xml.XmlSave.docDump(doc, null, false).getBytes("UTF-8"));
                System.out.flush();
            }
            return null;
        });
    }
}
END
    cat > "$OUT/Blitz.java" <<'END'
import java.nio.file.*;

public class Blitz
{
    static final class Ignore implements de.bottlecaps.markup.blitz.ResultHandler
    {
        long n;
        public void startElement(String name) { n++; }
        public void endElement(String name) { n++; }
        public void attribute(String name, int[] value, int length) { n += length; }
        public void text(int[] content, int length) { n += length; }
    }

    public static void main(String[] args) throws Exception
    {
        Warm.run(() ->
        {
            var parser = de.bottlecaps.markup.Blitz.generate(Files.readString(Path.of(args[0])));
            for (int i = 2; i < args.length; i++)
            {
                String in = Files.readString(Path.of(args[i]));
                Warm.measure(Double.parseDouble(args[1]), () ->
                {
                    Ignore h = new Ignore();
                    parser.parse(in, h);
                    return h;
                });
            }
            return null;
        });
    }
}
END
}

# Generate and compile the C and the Java parser of a language.
build_parsers()
{
    local lang=$1 g=$OUT/$1.ixml
    sed 's/=\*/=/' "$(grammar "$lang")" > "$g"
    "$XMQJ" :generate-parser --c "$g" --prefix=p > "$OUT/$lang.c" || return 1
    mkdir -p "$OUT/gen_$lang"
    "$XMQJ" :generate-parser --java "$g" --package="gen_$lang" --class=P > "$OUT/gen_$lang/P.java" || return 1
    ${CC:-cc} -O2 -Isrc/main/c -I"$OUT" -DPARSER="\"$lang.c\"" -o "$OUT/parser_$lang" "$OUT/harness.c" \
              $(./tests/xmq_link_libs.sh "$BUILD") || return 1
    javac -nowarn -d "$OUT/classes" -cp build/classes "$OUT/gen_$lang/P.java" || return 1
}

# Run one parser on a file in a new process and print xml.
once()
{
    local parser=$1 lang=$2 file=$3
    case $parser in
    xmq)   "$XMQ" --ixml="$(grammar "$lang")" "$file" :to-xml ;;
    blitz) java -jar "$BLITZ_JAR" "$(grammar "$lang")" "$file" ;;
    genc)  "$OUT/parser_$lang" gen once 0 - "$file" ;;
    genj)  java -cp "$OUT/classes:build/classes" Gen "gen_$lang.P" once 0 "$file" ;;
    esac
}

# Measure one parser on all files. RESULT.once and RESULT.warm get one line per file.
measure()
{
    local parser=$1 lang f i xml TIMEFORMAT=%R
    for lang in $LANGS
    do
        local res=$OUT/res/${parser}_$lang files=""
        for i in 1 2 3 4
        do
            f=$OUT/in/${lang}_$i
            files="$files $f"
            xml=$OUT/res/${parser}_${lang}_$i.xml
            # A failed parse must not be reported as a fast one.
            if ! once "$parser" "$lang" "$f" > "$xml" 2> "$xml.err" || head -c 1000 "$xml" | grep -q 'ixml:state="failed"'
            then
                echo "ERROR: $parser failed to parse $f, see $xml" >&2
                echo FAILED
                continue
            fi
            for ((n = 0; n < RUNS; n++))
            do
                { time once "$parser" "$lang" "$f" > /dev/null 2>&1 ; } 2>&1
            done | sort -n | awk '{ t[NR] = $1 } END { printf "%.0f\n", t[int((NR + 1) / 2)] * 1000 }'
        done > "$res.once.txt"
        if grep -q FAILED "$res.once.txt"; then continue; fi
        case $parser in
        xmq)   "$OUT/parser_$lang" engine warm "$WARM" "$(grammar "$lang")" $files ;;
        blitz) java -cp "$OUT/classes:$BLITZ_JAR" Blitz "$(grammar "$lang")" "$WARM" $files ;;
        genc)  "$OUT/parser_$lang" gen warm "$WARM" - $files ;;
        genj)  java -cp "$OUT/classes:build/classes" Gen "gen_$lang.P" warm "$WARM" $files ;;
        esac > "$res.warm.txt" || echo "ERROR: the warm parses of $lang with $parser failed" >&2
    done
}

# Line N of a result file, or - if there is none.
value()
{
    local v
    v=$(sed -n "$2p" "$OUT/res/$1.txt" 2>/dev/null)
    echo "${v:--}"
}

echo "Generating and compiling the parsers..." >&2
write_c_harness > "$OUT/harness.c"
write_java_harness
javac -d "$OUT/classes" -cp build/classes "$OUT/Warm.java" "$OUT/Gen.java" || exit 1
if [ -n "$BLITZ_JAR" ]
then
    javac -d "$OUT/classes" -cp "$OUT/classes:$BLITZ_JAR" "$OUT/Blitz.java" || exit 1
fi
pids=""
for lang in $LANGS
do
    grammar "$lang" > /dev/null || exit 1
    make_inputs "$lang"
    build_parsers "$lang" &
    pids="$pids $!"
done
for pid in $pids; do wait "$pid" || die "could not build the generated parsers"; done

echo "Measuring, $JOBS at a time..." >&2
for parser in xmq ${BLITZ_JAR:+blitz} genc genj
do
    if [ "$JOBS" -gt 1 ]
    then
        while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do sleep 0.2; done
        measure "$parser" &
    else
        measure "$parser"
    fi
done
wait

echo
echo "All times in ms, the median of $RUNS commands and of ${WARM}s of warm parses."
echo
printf '%-5s %8s | %37s | %37s\n' "" "" "whole command             " "warm parse              "
ROW='%-5s %8s | %8s %12s %7s %8s | %8s %12s %7s %8s\n'
printf "$ROW" file bytes xmq markup-blitz "gen C" "gen Java" xmq markup-blitz "gen C" "gen Java"
for lang in $LANGS
do
    echo "---------------+---------------------------------------+--------------------------------------"
    for i in 1 2 3 4
    do
        printf "$ROW" "$lang" "$(($(wc -c < "$OUT/in/${lang}_$i")))" \
               "$(value "xmq_$lang.once" $i)" "$(value "blitz_$lang.once" $i)" "$(value "genc_$lang.once" $i)" "$(value "genj_$lang.once" $i)" \
               "$(value "xmq_$lang.warm" $i)" "$(value "blitz_$lang.warm" $i)" "$(value "genc_$lang.warm" $i)" "$(value "genj_$lang.warm" $i)"
    done
done

! grep -q FAILED "$OUT"/res/*.once.txt
