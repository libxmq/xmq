/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Run test sets of the W3C QT3 test suite (3rdparty/qt3tests, fetched with
   3rdparty/fetch_and_build.sh qt3tests) with the XPath 3.1 evaluator of select3.

   Usage: qt3_runner QT3_DIR TEST_SETS KNOWN_FAILURES RESULTS [DETAILS]

   TEST_SETS lists the names of the test sets to run, one per line. Every test case is
   classified and written to RESULTS, one line per case: "set case STATUS detail".

     PASS         the result satisfies the assertions.
     FAIL         it does not.
     WRONG_ERROR  an error was expected and raised, but with another code.
     NOTIMPL      the evaluator, or this runner, does not implement what the case needs.
     SKIP         the case does not apply: a spec dependency that is not XPath 3.1, or a
                  feature that select3 will not have (eg schemaAware), see applies().

   KNOWN_FAILURES lists the cases ("set case") that are expected not to pass, grouped by a
   # comment with the reason. The run fails (exit 1) when a case that is not listed does
   not pass, or when a listed case passes or is skipped (remove it from the list).

   DETAILS is written for the comparison with xmqj (tests/qt3/Qt3Runner.java, the same runner in
   Java, and tests/qt3/compare_details.py), one line per case that runs: "set case" and
     R size (type text)...   the result, a long text is replaced by its length and a hash.
     E code line:col message
     N what                  not implemented.

   Built with QT3_AST and linked with tests/qt3/ast_text.c before the library, the runner only
   compiles the expression of every case, also of those that do not apply, and writes to DETAILS
     A tree                  the syntax tree
   or the static error, and nothing to RESULTS. */

#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/xml_dom.h"
#include"parts/xml_xpath31.h"

#include<ctype.h>
#include<math.h>
#include<stdbool.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<time.h>

/** Used by the library instead of the function of the C library: the current time is QT3_NOW when
    it is set, so that the results can be compared with those of Qt3Runner.java. */
time_t time(time_t *t)
{
    const char *fixed = getenv("QT3_NOW");
    struct timespec now = { 0, 0 };
    if (fixed) now.tv_sec = (time_t)atoll(fixed);
    else clock_gettime(CLOCK_REALTIME, &now);
    if (t) *t = now.tv_sec;
    return now.tv_sec;
}

#ifdef QT3_AST
/** The syntax tree of the expression as text, malloced, or NULL and the error (ast_text.c). */
char *xp3_ast_text(const char *expr, const Xp3Settings *settings, Xp3Error *error);
#endif

typedef struct
{
    char **lines;
    size_t n;
} Lines;

typedef struct
{
    XMQNode *node;     // The environment element.
    const char *dir;   // The directory that its file references are relative to.
} Env;

typedef struct
{
    Env *envs;
    size_t n;
} Envs;

typedef struct
{
    const char *status;
    char detail[512];
} Verdict;

static int num_pass, num_fail, num_wrong_error, num_notimpl, num_skip, num_unexpected;

static char *join_path(const char *dir, const char *file)
{
    size_t n = strlen(dir) + strlen(file) + 2;
    char *p = (char*)malloc(n);
    snprintf(p, n, "%s/%s", dir, file);
    return p;
}

static char *dir_of(const char *path)
{
    const char *slash = strrchr(path, '/');
    size_t n = slash ? (size_t)(slash - path) : 1;
    char *d = (char*)malloc(n + 1);
    if (slash) memcpy(d, path, n); else d[0] = '.';
    d[n] = 0;
    return d;
}

static Lines read_lines(const char *file, bool required)
{
    Lines l = { NULL, 0 };
    FILE *f = fopen(file, "r");
    if (!f)
    {
        if (required)
        {
            fprintf(stderr, "qt3_runner: cannot read %s\n", file);
            exit(2);
        }
        return l;
    }
    char buf[4096];
    while (fgets(buf, sizeof(buf), f))
    {
        size_t len = strlen(buf);
        while (len > 0 && (buf[len-1] == '\n' || buf[len-1] == '\r' || buf[len-1] == ' ')) buf[--len] = 0;
        if (len == 0 || buf[0] == '#') continue;
        l.lines = (char**)realloc(l.lines, (l.n + 1) * sizeof(char*));
        l.lines[l.n++] = strdup(buf);
    }
    fclose(f);
    return l;
}

static bool in_lines(Lines *l, const char *s)
{
    for (size_t i = 0; i < l->n; i++) if (!strcmp(l->lines[i], s)) return true;
    return false;
}

/** The file: URI of a local path, malloced. */
static char *file_uri(const char *path)
{
    char *abs = realpath(path, NULL);
    const char *p = abs ? abs : path;
    size_t n = strlen(p) * 3 + 16;
    char *uri = (char*)malloc(n);
    size_t o = (size_t)snprintf(uri, n, "file://");
    for (const unsigned char *q = (const unsigned char*)p; *q; q++)
    {
        if (isalnum(*q) || strchr("-._~/", *q)) uri[o++] = (char)*q;
        else o += (size_t)snprintf(uri + o, n - o, "%%%02X", *q);
    }
    uri[o] = 0;
    free(abs);
    return uri;
}

static XMQDoc *load_xml(const char *file)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    if (xmqParseFileWithType(doc, file, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) != XMQ_OK)
    {
        xmqFreeDoc(doc);
        return NULL;
    }
    return doc;
}

static bool named(XMQNode *n, const char *name)
{
    return xml_node_kind(n) == XML_DOM_ELEMENT && !strcmp(xml_node_name(n), name);
}

static XMQNode *first_element(XMQNode *n)
{
    for (XMQNode *c = xml_node_first_child(n); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) return c;
    }
    return NULL;
}

static XMQNode *next_element(XMQNode *n)
{
    for (XMQNode *c = xml_node_next(n); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) return c;
    }
    return NULL;
}

static const char *attr(XMQNode *e, const char *name)
{
    XMQAttr *a = xml_node_get_attr(e, name, NULL);
    return a ? xml_attr_simple_value(a) : NULL;
}

/** The text content of an element, malloced. */
static char *text(XMQNode *e)
{
    char *s = xml_node_string_value(e);
    return s ? s : strdup("");
}

static void add_env(Envs *envs, XMQNode *e, const char *dir)
{
    envs->envs = (Env*)realloc(envs->envs, (envs->n + 1) * sizeof(Env));
    envs->envs[envs->n].node = e;
    envs->envs[envs->n].dir = dir;
    envs->n++;
}

static Env *find_env(Envs *a, Envs *b, const char *name)
{
    for (size_t i = 0; i < a->n; i++) if (attr(a->envs[i].node, "name") && !strcmp(attr(a->envs[i].node, "name"), name)) return &a->envs[i];
    for (size_t i = 0; i < b->n; i++) if (attr(b->envs[i].node, "name") && !strcmp(attr(b->envs[i].node, "name"), name)) return &b->envs[i];
    return NULL;
}

/** Whether a spec dependency value, eg "XP30+ XQ30+", includes XPath 3.1. */
static bool spec_includes_xp31(const char *value)
{
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", value);
    for (char *t = strtok(buf, " "); t; t = strtok(NULL, " "))
    {
        if (!strcmp(t, "XP31") || !strcmp(t, "XP31+") || !strcmp(t, "XP30+") ||
            !strcmp(t, "XP20+") || !strcmp(t, "XP10+")) return true;
    }
    return false;
}

/** The features of decision 4 of the plan: XPath 3.1 with higher order functions, no
    schema awareness or static typing; fn:serialize. */
static bool feature_supported(const char *f)
{
    // The UCA collation has every parameter of F&O 3.1 (the root collation for every language).
    return !strcmp(f, "higherOrderFunctions") || !strcmp(f, "serialization") ||
        !strcmp(f, "simple-uca-fallback") || !strcmp(f, "advanced-uca-fallback");
}

/** Whether format-integer has the numbering sequence that starts with the first
    character of value: the digit families, and the sequences of xml_xpath31_format.h. */
static bool integer_sequence_supported(const char *value)
{
    const unsigned char *p = (const unsigned char*)value;
    uint32_t c = p[0];
    if (c >= 0xF0) c = ((uint32_t)(p[0] & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) | ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    else if (c >= 0xE0) c = ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    else if (c >= 0xC0) c = ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    if (xp3_digit_zero(c)) return true;
    return c == 'A' || c == 'a' || c == 'i' || c == 'I' || c == 'w' || c == 'W' || c == 0x391 || c == 0x3B1 ||
        c == 0x2460 || c == 0x2474 || c == 0x2488;
}

/** Check the dependencies of a test set or case, false with the reason when it does not apply. */
static bool applies(XMQNode *parent, char *reason, size_t size, bool *has_spec, bool *spec_ok)
{
    for (XMQNode *d = first_element(parent); d; d = next_element(d))
    {
        if (!named(d, "dependency")) continue;
        const char *type = attr(d, "type");
        const char *value = attr(d, "value");
        const char *satisfied = attr(d, "satisfied");
        bool want = !satisfied || !strcmp(satisfied, "true");
        if (!type || !value) continue;
        if (!strcmp(type, "spec"))
        {
            *has_spec = true;
            *spec_ok = spec_includes_xp31(value);
            if (!*spec_ok) snprintf(reason, size, "spec %s", value);
            continue;
        }
        bool have;
        if (!strcmp(type, "feature")) have = feature_supported(value);
        // English is the only language of the formatting functions, others fall back.
        else if (!strcmp(type, "language") || !strcmp(type, "default-language")) have = !strcmp(value, "en");
        else if (!strcmp(type, "format-integer-sequence")) have = integer_sequence_supported(value);
        else if (!strcmp(type, "calendar")) have = !strcmp(value, "AD") || !strcmp(value, "CE") || !strcmp(value, "ISO");
        // xs:date and xs:dateTime have negative years.
        else if (!strcmp(type, "limits")) have = !strcmp(value, "year_lt_0");
        else if (!strcmp(type, "xml-version")) have = strstr(value, "1.0") != NULL;
        else if (!strcmp(type, "xsd-version")) have = strstr(value, "1.1") != NULL;
        else if (!strcmp(type, "unicode-normalization-form")) have = true;
        else have = false;
        if (have != want)
        {
            snprintf(reason, size, "%s%s %s", want ? "" : "not ", type, value);
            return false;
        }
    }
    return true;
}

// Comparing items ////////////////////////////////////////////////////////////////////

/** xs:decimal and the integer types, their values are compared exactly as strings. */
static bool is_decimal_type(const char *t)
{
    static const char *names[] =
    {
        "xs:decimal", "xs:integer", "xs:nonPositiveInteger", "xs:negativeInteger", "xs:long",
        "xs:int", "xs:short", "xs:byte", "xs:nonNegativeInteger", "xs:unsignedLong",
        "xs:unsignedInt", "xs:unsignedShort", "xs:unsignedByte", "xs:positiveInteger",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) if (!strcmp(t, names[i])) return true;
    return false;
}

static bool is_numeric_type(const char *t)
{
    return is_decimal_type(t) || !strcmp(t, "xs:double") || !strcmp(t, "xs:float");
}

static bool is_string_type(const char *t)
{
    return !strcmp(t, "xs:string") || !strcmp(t, "xs:untypedAtomic") || !strcmp(t, "xs:anyURI");
}

static double to_double(const char *s)
{
    if (!strcmp(s, "INF")) return INFINITY;
    if (!strcmp(s, "-INF")) return -INFINITY;
    if (!strcmp(s, "NaN")) return NAN;
    return strtod(s, NULL);
}

/** Compare two atomic items, nan_equal for deep-equal (NaN equals NaN). */
static bool items_equal(const Xp3Result *a, size_t i, const Xp3Result *b, size_t j, bool nan_equal)
{
    XMQNode *na = xp3_result_node(a, i), *nb = xp3_result_node(b, j);
    if (na || nb) return na == nb;
    const char *ta = xp3_result_type(a, i), *tb = xp3_result_type(b, j);
    const char *sa = xp3_result_string(a, i), *sb = xp3_result_string(b, j);
    if (is_numeric_type(ta) && is_numeric_type(tb))
    {
        if (is_decimal_type(ta) && is_decimal_type(tb)) return !strcmp(sa, sb);
        double x = to_double(sa), y = to_double(sb);
        if (isnan(x) && isnan(y)) return nan_equal;
        return x == y;
    }
    if (is_string_type(ta) && is_string_type(tb)) return !strcmp(sa, sb);
    if (!strcmp(ta, tb)) return !strcmp(sa, sb);
    return false;
}

// Assertions ////////////////////////////////////////////////////////////////////////////

typedef struct
{
    Xp3Result *result;  // NULL when the evaluation failed.
    Xp3Error error;
    // The test, to evaluate it again inside an expression of an assertion.
    const char *expr;
    XMQNode *context;
    const Xp3Settings *settings;
} Outcome;

static void set_verdict(Verdict *v, const char *status, const char *fmt, const char *a, const char *b)
{
    v->status = status;
    snprintf(v->detail, sizeof(v->detail), fmt, a ? a : "", b ? b : "");
}

static char *result_text(const Xp3Result *r, const char *sep)
{
    size_t cap = 64, len = 0;
    char *s = (char*)malloc(cap);
    s[0] = 0;
    for (size_t i = 0; i < xp3_result_size(r); i++)
    {
        const char *v = xp3_result_string(r, i);
        char *nv = NULL;
        if (!v)
        {
            nv = xml_node_string_value(xp3_result_node(r, i));
            v = nv ? nv : "";
        }
        size_t need = len + strlen(v) + strlen(sep) + 1;
        if (need > cap)
        {
            while (need > cap) cap *= 2;
            s = (char*)realloc(s, cap);
        }
        if (i > 0)
        {
            strcpy(s + len, sep);
            len += strlen(sep);
        }
        strcpy(s + len, v);
        len += strlen(v);
        free(nv);
    }
    return s;
}

static char *normalize_space(const char *s)
{
    char *r = (char*)malloc(strlen(s) + 1);
    size_t n = 0;
    bool space = false;
    for (; *s; s++)
    {
        if (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')
        {
            space = n > 0;
            continue;
        }
        if (space) r[n++] = ' ';
        space = false;
        r[n++] = *s;
    }
    r[n] = 0;
    return r;
}

/** Evaluate an expected value of an assertion, without context. */
static Xp3Result *expected_value(XMQNode *a, Verdict *v)
{
    char *expr = text(a);
    Xp3Error err;
    Xp3Result *r = xp3_evaluate(expr, NULL, NULL, &err);
    if (!r)
    {
        if (err.not_implemented) set_verdict(v, "NOTIMPL", "the expected value needs %s%s", err.message, NULL);
        else set_verdict(v, "FAIL", "the expected value %s fails: %s", expr, err.message);
    }
    free(expr);
    return r;
}

static bool check(XMQNode *a, Outcome *o, Verdict *v);

// assert-xml ////////////////////////////////////////////////////////////////////////////

static bool is_whitespace(const char *s)
{
    for (; s && *s; s++) if (*s != ' ' && *s != '\t' && *s != '\n' && *s != '\r') return false;
    return true;
}

typedef struct
{
    char *s;
    size_t n, cap;
} Buf;

static void buf_add(Buf *b, const char *s)
{
    size_t len = strlen(s);
    if (b->n + len + 1 > b->cap)
    {
        while (b->n + len + 1 > b->cap) b->cap = b->cap ? b->cap * 2 : 256;
        b->s = (char*)realloc(b->s, b->cap);
    }
    memcpy(b->s + b->n, s, len + 1);
    b->n += len;
}

static void buf_escaped(Buf *b, const char *s)
{
    for (; *s; s++)
    {
        char t[2] = { *s, 0 };
        buf_add(b, *s == '<' ? "&lt;" : *s == '&' ? "&amp;" : *s == '"' ? "&quot;" : t);
    }
}

static int compare_strings(const void *a, const void *b)
{
    return strcmp(*(char *const*)a, *(char *const*)b);
}

/** A canonical text of the node that ignores prefixes and namespace declarations, names
    are Q{uri}local and the attributes are sorted, adjacent text is one text. */
static void canonical_node(Buf *b, XMQNode *n)
{
    switch (xml_node_kind(n))
    {
    case XML_DOM_DOCUMENT:
        for (XMQNode *k = xml_node_first_child(n); k; k = xml_node_next(k)) canonical_node(b, k);
        break;
    case XML_DOM_ELEMENT:
    {
        const char *uri = xml_node_ns_uri(n);
        buf_add(b, "<Q{");
        buf_add(b, uri ? uri : "");
        buf_add(b, "}");
        buf_add(b, xml_node_name(n));
        char *attrs[256];
        size_t na = 0;
        for (XMQAttr *at = xml_node_first_attr(n); at && na < 256; at = xml_attr_next(at))
        {
            XMQNode *an = xml_attr_node(at);
            Buf ab = { NULL, 0, 0 };
            const char *auri = xml_node_ns_uri(an);
            buf_add(&ab, " Q{");
            buf_add(&ab, auri ? auri : "");
            buf_add(&ab, "}");
            buf_add(&ab, xml_attr_name(at));
            buf_add(&ab, "=\"");
            char *value = xml_node_string_value(an);
            buf_escaped(&ab, value ? value : "");
            free(value);
            buf_add(&ab, "\"");
            attrs[na++] = ab.s;
        }
        qsort(attrs, na, sizeof(char*), compare_strings);
        for (size_t i = 0; i < na; i++)
        {
            buf_add(b, attrs[i]);
            free(attrs[i]);
        }
        buf_add(b, ">");
        for (XMQNode *k = xml_node_first_child(n); k; k = xml_node_next(k)) canonical_node(b, k);
        buf_add(b, "</>");
        break;
    }
    case XML_DOM_TEXT:
    case XML_DOM_CDATA:
        buf_escaped(b, xml_node_content(n) ? xml_node_content(n) : "");
        break;
    case XML_DOM_COMMENT:
        buf_add(b, "<!--");
        buf_add(b, xml_node_content(n) ? xml_node_content(n) : "");
        buf_add(b, "-->");
        break;
    case XML_DOM_PI:
        buf_add(b, "<?");
        buf_add(b, xml_node_name(n));
        buf_add(b, " ");
        buf_add(b, xml_node_content(n) ? xml_node_content(n) : "");
        buf_add(b, "?>");
        break;
    default:
        break;
    }
}

// Details ////////////////////////////////////////////////////////////////////////////////

static FILE *details;

/** Write the text on one line, a long one as its length in bytes and its FNV-1a hash. */
static void write_text(const char *s)
{
    size_t n = strlen(s);
    if (n > 400)
    {
        uint64_t h = 14695981039346656037ULL;
        for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211ULL;
        fprintf(details, "#%zu:%016llx", n, (unsigned long long)h);
        return;
    }
    for (; *s; s++)
    {
        if (*s == '\n') fputs("\\n", details);
        else if (*s == '\r') fputs("\\r", details);
        else if (*s == '\\') fputs("\\\\", details);
        else fputc(*s, details);
    }
}

static void write_details(const char *set, const char *name, const Xp3Result *r, const char *ast, const Xp3Error *error)
{
    if (!details) return;
    fprintf(details, "%s %s ", set, name);
    if (ast)
    {
        fputs("A ", details);
        write_text(ast);
    }
    else if (r)
    {
        fprintf(details, "R %zu", xp3_result_size(r));
        for (size_t i = 0; i < xp3_result_size(r); i++)
        {
            fprintf(details, " (%s ", xp3_result_type(r, i));
            XMQNode *n = xp3_result_node(r, i);
            if (n)
            {
                Buf b = { NULL, 0, 0 };
                buf_add(&b, "");
                canonical_node(&b, n);
                write_text(b.s);
                free(b.s);
            }
            else write_text(xp3_result_string(r, i));
            fputs(")", details);
        }
    }
    else if (error->not_implemented)
    {
        fputs("N ", details);
        write_text(error->message);
    }
    else
    {
        fprintf(details, "E %s %zu:%zu ", error->code, error->line, error->col);
        write_text(error->message);
    }
    fputs("\n", details);
}

/** assert-xml: the result serialized is the expected xml, compared as canonical texts. */
static bool check_xml(XMQNode *a, Outcome *o, Verdict *v)
{
    char *want = text(a);
    const char *file = attr(a, "file");
    if (file)
    {
        set_verdict(v, "NOTIMPL", "assert-xml with a file%s%s", NULL, NULL);
        free(want);
        return false;
    }
    Buf got = { NULL, 0, 0 };
    buf_add(&got, "");
    Xp3Result *r = o->result;
    for (size_t i = 0; i < xp3_result_size(r); i++)
    {
        XMQNode *n = xp3_result_node(r, i);
        if (n) canonical_node(&got, n);
        else
        {
            if (i > 0 && !xp3_result_node(r, i - 1)) buf_add(&got, " ");
            buf_escaped(&got, xp3_result_string(r, i));
        }
    }
    // The expected value is a sequence of nodes, parsed inside a wrapper element.
    size_t n = strlen(want) + 32;
    char *wrapped = (char*)malloc(n);
    snprintf(wrapped, n, "<qt3-wrap>%s</qt3-wrap>", want);
    XMQDoc *doc = NULL;
    bool ok = false;
    if (xmqNewDoc(&doc) != XMQ_OK ||
        xmqParseBufferWithType(doc, wrapped, NULL, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) != XMQ_OK)
    {
        set_verdict(v, "FAIL", "the expected xml does not parse: %s%s", want, NULL);
    }
    else
    {
        Buf exp = { NULL, 0, 0 };
        buf_add(&exp, "");
        XMQNode *w = xml_dom_root_element(xmq_get_dom(doc));
        // Whitespace between the expected nodes only lays out the catalog, when there are
        // elements it is not part of the value.
        bool has_element = false;
        for (XMQNode *k = xml_node_first_child(w); k; k = xml_node_next(k)) has_element |= xml_node_kind(k) == XML_DOM_ELEMENT;
        for (XMQNode *k = xml_node_first_child(w); k; k = xml_node_next(k))
        {
            if (has_element && xml_node_kind(k) == XML_DOM_TEXT && is_whitespace(xml_node_content(k))) continue;
            canonical_node(&exp, k);
        }
        ok = !strcmp(exp.s, got.s);
        if (!ok) set_verdict(v, "FAIL", "expected xml %s got %s", exp.s, got.s);
        free(exp.s);
    }
    xmqFreeDoc(doc);
    free(wrapped);
    free(got.s);
    free(want);
    return ok;
}

/** Evaluate before (the test) after, eg ( test ) instance of xs:int, which must give one
    boolean. Returns 1 or 0, or -1 with the verdict set when it fails. */
static int evaluate_around(Outcome *o, const char *before, const char *after, Verdict *v)
{
    // A newline ends a comment that the test might end with.
    size_t n = strlen(before) + strlen(o->expr) + strlen(after) + 2;
    char *expr = (char*)malloc(n);
    snprintf(expr, n, "%s%s\n%s", before, o->expr, after);
    Xp3Error err;
    Xp3Result *r = xp3_evaluate(expr, o->context, o->settings, &err);
    free(expr);
    if (!r)
    {
        if (err.not_implemented) set_verdict(v, "NOTIMPL", "%s%s", err.message, NULL);
        else set_verdict(v, "FAIL", "the assertion fails with %s %s", err.code, err.message);
        return -1;
    }
    int holds = xp3_result_size(r) == 1 && !strcmp(xp3_result_type(r, 0), "xs:boolean") &&
                !strcmp(xp3_result_string(r, 0), "true");
    xp3_result_free(r);
    return holds;
}

static bool check_value(XMQNode *a, Outcome *o, Verdict *v)
{
    if (!o->result)
    {
        if (o->error.not_implemented) set_verdict(v, "NOTIMPL", "%s%s", o->error.message, NULL);
        else set_verdict(v, "FAIL", "error %s %s", o->error.code, o->error.message);
        return false;
    }
    const char *name = xml_node_name(a);
    Xp3Result *r = o->result;
    size_t size = xp3_result_size(r);
    if (!strcmp(name, "assert-true") || !strcmp(name, "assert-false"))
    {
        const char *want = !strcmp(name, "assert-true") ? "true" : "false";
        if (size == 1 && !strcmp(xp3_result_type(r, 0), "xs:boolean") && !strcmp(xp3_result_string(r, 0), want)) return true;
        char *got = result_text(r, " ");
        set_verdict(v, "FAIL", "expected %s got %s", want, got);
        free(got);
        return false;
    }
    if (!strcmp(name, "assert-empty"))
    {
        if (size == 0) return true;
        set_verdict(v, "FAIL", "expected an empty sequence%s%s", NULL, NULL);
        return false;
    }
    if (!strcmp(name, "assert-count"))
    {
        char *want = text(a);
        char got[32];
        snprintf(got, sizeof(got), "%zu", size);
        bool ok = !strcmp(want, got);
        if (!ok) set_verdict(v, "FAIL", "expected count %s got %s", want, got);
        free(want);
        return ok;
    }
    if (!strcmp(name, "assert-string-value"))
    {
        char *want = text(a);
        char *got = result_text(r, " ");
        const char *ns = attr(a, "normalize-space");
        if (ns && !strcmp(ns, "true"))
        {
            char *w = normalize_space(want), *g = normalize_space(got);
            free(want);
            free(got);
            want = w;
            got = g;
        }
        bool ok = !strcmp(want, got);
        if (!ok) set_verdict(v, "FAIL", "expected string \"%s\" got \"%s\"", want, got);
        free(want);
        free(got);
        return ok;
    }
    if (!strcmp(name, "assert-eq"))
    {
        // The result eq the expected value, or both are NaN.
        char *want = text(a);
        size_t n = strlen(want) + 16;
        char *after = (char*)malloc(n);
        snprintf(after, n, ") eq (%s)", want);
        int holds = evaluate_around(o, "(", after, v);
        free(after);
        if (holds == 0)
        {
            Xp3Result *e = expected_value(a, v);
            if (e && size == 1 && xp3_result_size(e) == 1 && items_equal(r, 0, e, 0, true)) holds = 1;
            if (e)
            {
                char *got = result_text(r, ", ");
                set_verdict(v, "FAIL", "expected %s got %s", want, got);
                free(got);
            }
            xp3_result_free(e);
        }
        free(want);
        return holds == 1;
    }
    if (!strcmp(name, "assert-deep-eq"))
    {
        bool deep = true;
        bool function_items = false;
        for (size_t i = 0; i < size; i++) if (strstr(xp3_result_type(r, i), "(*)")) function_items = true;
        if (function_items)
        {
            // Maps and arrays are compared by fn:deep-equal of the evaluator.
            char *want = text(a);
            size_t n = strlen(want) + 16;
            char *after = (char*)malloc(n);
            snprintf(after, n, "), (%s))", want);
            int holds = evaluate_around(o, "deep-equal((", after, v);
            if (holds == 0)
            {
                char *got = result_text(r, ", ");
                set_verdict(v, "FAIL", "expected %s got %s", want, got);
                free(got);
            }
            free(after);
            free(want);
            return holds == 1;
        }
        Xp3Result *e = expected_value(a, v);
        if (!e) return false;
        bool ok = deep ? xp3_result_size(e) == size : (size == 1 && xp3_result_size(e) == 1);
        for (size_t i = 0; ok && i < size; i++) ok = items_equal(r, i, e, i, deep);
        if (!ok)
        {
            char *got = result_text(r, ", ");
            char *want = text(a);
            set_verdict(v, "FAIL", "expected %s got %s", want, got);
            free(got);
            free(want);
        }
        xp3_result_free(e);
        return ok;
    }
    if (!strcmp(name, "assert-permutation"))
    {
        // The same items as the expected sequence in any order.
        Xp3Result *e = expected_value(a, v);
        if (!e) return false;
        bool ok = xp3_result_size(e) == size;
        bool *used = (bool*)calloc(size ? size : 1, sizeof(bool));
        for (size_t i = 0; ok && i < size; i++)
        {
            bool found = false;
            for (size_t j = 0; j < size && !found; j++)
            {
                if (!used[j] && items_equal(r, i, e, j, true)) used[j] = found = true;
            }
            ok = found;
        }
        free(used);
        if (!ok)
        {
            char *got = result_text(r, ", ");
            char *want = text(a);
            set_verdict(v, "FAIL", "expected a permutation of %s got %s", want, got);
            free(got);
            free(want);
        }
        xp3_result_free(e);
        return ok;
    }
    if (!strcmp(name, "assert"))
    {
        // The effective boolean value of an expression over $result:
        // let $result := (test) return boolean(assertion).
        char *want = text(a);
        size_t n = strlen(want) + 32;
        char *after = (char*)malloc(n);
        snprintf(after, n, ") return boolean(%s)", want);
        int holds = evaluate_around(o, "let $result := (", after, v);
        if (holds == 0) set_verdict(v, "FAIL", "the assertion %s does not hold", want, NULL);
        free(after);
        free(want);
        return holds == 1;
    }
    if (!strcmp(name, "assert-xml")) return check_xml(a, o, v);
    if (!strcmp(name, "assert-type"))
    {
        // (test) instance of the sequence type.
        char *want = text(a);
        size_t n = strlen(want) + 16;
        char *after = (char*)malloc(n);
        snprintf(after, n, ") instance of %s", want);
        int holds = evaluate_around(o, "(", after, v);
        if (holds == 0)
        {
            set_verdict(v, "FAIL", "expected type %s got %s", want, size == 1 ? xp3_result_type(r, 0) : "a sequence");
        }
        free(after);
        free(want);
        return holds == 1;
    }
    set_verdict(v, "NOTIMPL", "the assertion %s%s", name, NULL);
    return false;
}

static bool check(XMQNode *a, Outcome *o, Verdict *v)
{
    const char *name = xml_node_name(a);
    if (!strcmp(name, "error"))
    {
        const char *code = attr(a, "code");
        if (o->result)
        {
            set_verdict(v, "FAIL", "expected error %s%s", code, NULL);
            return false;
        }
        if (o->error.not_implemented)
        {
            set_verdict(v, "NOTIMPL", "%s%s", o->error.message, NULL);
            return false;
        }
        // The error has only the local part of its code: Q{}USER9999 is USER9999.
        if (code && !strncmp(code, "Q{", 2) && strchr(code, '}')) code = strchr(code, '}') + 1;
        if (!code || !strcmp(code, "*") || !strcmp(code, o->error.code)) return true;
        set_verdict(v, "WRONG_ERROR", "expected %s got %s", code, o->error.code);
        return false;
    }
    if (!strcmp(name, "all-of"))
    {
        for (XMQNode *c = first_element(a); c; c = next_element(c)) if (!check(c, o, v)) return false;
        return true;
    }
    if (!strcmp(name, "any-of"))
    {
        Verdict first;
        first.status = NULL;
        for (XMQNode *c = first_element(a); c; c = next_element(c))
        {
            Verdict cv;
            if (check(c, o, &cv)) return true;
            if (!first.status) first = cv;
        }
        *v = first;
        return false;
    }
    if (!strcmp(name, "not"))
    {
        Verdict cv;
        if (!check(first_element(a), o, &cv))
        {
            if (!strcmp(cv.status, "NOTIMPL")) { *v = cv; return false; }
            return true;
        }
        set_verdict(v, "FAIL", "the assertion in not holds%s%s", NULL, NULL);
        return false;
    }
    return check_value(a, o, v);
}

// Running ////////////////////////////////////////////////////////////////////////////////

/** Set up the environment: the context document. False with a NOTIMPL verdict when it
    needs something the runner does not do yet. */
/** The first code point of the UTF-8 string, or 0. */
static uint32_t first_code_point(const char *s)
{
    const unsigned char *p = (const unsigned char*)s;
    if (!p[0]) return 0;
    if (p[0] >= 0xF0) return ((uint32_t)(p[0] & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) | ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    if (p[0] >= 0xE0) return ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    if (p[0] >= 0xC0) return ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    return p[0];
}

/** Split the QName attribute value of e into uri and local with the namespaces in scope
    on e (no namespace without a prefix). False when the prefix is not declared. */
static bool resolve_attr_qname(XMQNode *e, const char *name, const char **uri, const char **local)
{
    const char *colon = strchr(name, ':');
    *uri = NULL;
    *local = colon ? colon + 1 : name;
    if (!colon) return true;
    char prefix[128];
    snprintf(prefix, sizeof(prefix), "%.*s", (int)(colon - name), name);
    XmlNs *ns = xml_ns_lookup_prefix(e, prefix);
    if (!ns) return false;
    *uri = xml_ns_uri(ns);
    return true;
}

/** A decimal-format element of the environment. */
static void read_decimal_format(XMQNode *e, Xp3NamedDecimalFormat *d)
{
    memset(d, 0, sizeof(*d));
    xp3_decimal_format_default(&d->format);
    const char *name = attr(e, "name");
    if (name) resolve_attr_qname(e, name, &d->uri, &d->local);
    struct { const char *attr; uint32_t *field; } chars[] =
    {
        { "decimal-separator", &d->format.decimal_separator }, { "grouping-separator", &d->format.grouping_separator },
        { "exponent-separator", &d->format.exponent_separator }, { "minus-sign", &d->format.minus_sign },
        { "percent", &d->format.percent }, { "per-mille", &d->format.per_mille },
        { "zero-digit", &d->format.zero_digit }, { "digit", &d->format.digit },
        { "pattern-separator", &d->format.pattern_separator },
    };
    for (size_t i = 0; i < sizeof(chars) / sizeof(chars[0]); i++)
    {
        const char *v = attr(e, chars[i].attr);
        if (v && v[0]) *chars[i].field = first_code_point(v);
    }
    if (attr(e, "infinity")) d->format.infinity = attr(e, "infinity");
    if (attr(e, "NaN")) d->format.nan = attr(e, "NaN");
}

// The most external variables and decimal formats of a case.
#define MAX_VARS 16
// The most resources of a case.
#define MAX_RESOURCES 64
// The most collections of a case.
#define MAX_COLLECTIONS 8

/** What a case needs besides the settings: the documents of $variables, the collections
    and the strings made for them, freed after the case. */
typedef struct
{
    XMQDoc *docs[MAX_VARS];
    size_t num_docs;
    Xp3Collection collections[MAX_COLLECTIONS];
    Xp3Resource items[MAX_RESOURCES];
    size_t num_items;
    char *strings[MAX_RESOURCES * 2];
    size_t num_strings;
    const char *set_dir;
} Extra;

static char *keep(Extra *x, char *s)
{
    if (x->num_strings < sizeof(x->strings) / sizeof(x->strings[0])) x->strings[x->num_strings++] = s;
    return s;
}

static void free_extra(Extra *x)
{
    for (size_t i = 0; i < x->num_docs; i++) xmqFreeDoc(x->docs[i]);
    for (size_t i = 0; i < x->num_strings; i++) free(x->strings[i]);
    x->num_docs = x->num_strings = 0;
}

static bool setup_env(Env *env, XMQDoc **context, Xp3Settings *settings, XmlXPathNamespace *nss, Xp3Variable *vars,
                      Xp3NamedDecimalFormat *formats, Xp3Resource *resources, Extra *x, Verdict *v)
{
    settings->namespaces = nss;
    settings->num_namespaces = 0;
    for (XMQNode *e = first_element(env->node); e; e = next_element(e))
    {
        const char *n = xml_node_name(e);
        if (!strcmp(n, "description") || !strcmp(n, "created") || !strcmp(n, "modified")) continue;
        if (!strcmp(n, "source"))
        {
            const char *role = attr(e, "role");
            const char *file = attr(e, "file");
            const char *uri = attr(e, "uri");
            // A source without a role or a URI is not used.
            if (!role && !uri) continue;
            if (!file || (role && strcmp(role, ".") && role[0] != '$'))
            {
                set_verdict(v, "NOTIMPL", "the source %s%s", role ? role : "without a role", NULL);
                return false;
            }
            char *path = join_path(env->dir, file);
            if (!role)
            {
                // A document that only fn:doc reads.
                if (settings->num_resources < MAX_RESOURCES)
                {
                    Xp3Resource *r = &resources[settings->num_resources++];
                    r->uri = uri;
                    r->file = path;
                    settings->resources = resources;
                }
                else free(path);
                continue;
            }
            XMQDoc *doc = load_xml(path);
            if (!doc)
            {
                set_verdict(v, "FAIL", "cannot load %s%s", path, NULL);
                free(path);
                return false;
            }
            // The document URI is the uri of the source, or the file.
            XmlDom *dom = xmq_get_dom(doc);
            if (uri) xml_dom_set_url(dom, uri);
            else
            {
                char *u = file_uri(path);
                xml_dom_set_url(dom, u);
                free(u);
            }
            free(path);
            if (!strcmp(role, "."))
            {
                *context = doc;
                continue;
            }
            if (settings->num_variables >= MAX_VARS || x->num_docs >= MAX_VARS)
            {
                xmqFreeDoc(doc);
                set_verdict(v, "NOTIMPL", "too many variables%s%s", NULL, NULL);
                return false;
            }
            x->docs[x->num_docs++] = doc;
            Xp3Variable *var = &vars[settings->num_variables];
            memset(var, 0, sizeof(*var));
            var->local = role + 1;
            var->node = xml_dom_document(dom);
            // The order of the trees, which else depends on their addresses.
            xml_node_set_line(var->node, -1000000 - (int)settings->num_variables);
            settings->variables = vars;
            settings->num_variables++;
            continue;
        }
        if (!strcmp(n, "static-base-uri") && attr(e, "uri"))
        {
            const char *u = attr(e, "uri");
            settings->base_uri = !strcmp(u, "#UNDEFINED") ? NULL : u;
            continue;
        }
        if (!strcmp(n, "collection") && settings->num_collections < MAX_COLLECTIONS)
        {
            Xp3Collection *col = &x->collections[settings->num_collections];
            col->uri = attr(e, "uri") ? attr(e, "uri") : "";
            col->items = &x->items[x->num_items];
            col->num_items = 0;
            for (XMQNode *k = first_element(e); k; k = next_element(k))
            {
                const char *kn = xml_node_name(k);
                if (!strcmp(kn, "description") || !strcmp(kn, "created") || !strcmp(kn, "modified")) continue;
                if (strcmp(kn, "source") || !attr(k, "file") || x->num_items >= MAX_RESOURCES)
                {
                    set_verdict(v, "NOTIMPL", "the collection with a %s%s", kn, NULL);
                    return false;
                }
                Xp3Resource *r = &x->items[x->num_items++];
                char *path = keep(x, join_path(env->dir, attr(k, "file")));
                r->file = path;
                r->uri = attr(k, "uri") ? attr(k, "uri") : keep(x, file_uri(path));
                col->num_items++;
            }
            settings->collections = x->collections;
            settings->num_collections++;
            continue;
        }
        if (!strcmp(n, "namespace") && attr(e, "prefix") && !attr(e, "prefix")[0])
        {
            settings->default_element_namespace = attr(e, "uri");
            continue;
        }
        if (!strcmp(n, "namespace") && settings->num_namespaces < 32)
        {
            nss[settings->num_namespaces].prefix = attr(e, "prefix");
            nss[settings->num_namespaces].uri = attr(e, "uri");
            settings->num_namespaces++;
            continue;
        }
        if (!strcmp(n, "param") && settings->num_variables < MAX_VARS && attr(e, "name") && attr(e, "select"))
        {
            Xp3Variable *var = &vars[settings->num_variables];
            memset(var, 0, sizeof(*var));
            if (!resolve_attr_qname(e, attr(e, "name"), &var->uri, &var->local))
            {
                set_verdict(v, "FAIL", "the prefix of the param %s is not declared%s", attr(e, "name"), NULL);
                return false;
            }
            var->select = attr(e, "select");
            settings->variables = vars;
            settings->num_variables++;
            continue;
        }
        // select3 is not schema aware: a schema environment is read untyped, its sources
        // without validation. The cases that need the types of the schema fail and are
        // listed in known_failures.txt with that reason (those that import the types of a
        // schema into the static context depend on the feature schemaImport).
        if (!strcmp(n, "schema")) continue;
        if (!strcmp(n, "resource") && settings->num_resources < MAX_RESOURCES && attr(e, "uri") && attr(e, "file"))
        {
            // The file name is freed with the resources after the case.
            Xp3Resource *r = &resources[settings->num_resources];
            r->uri = attr(e, "uri");
            r->file = join_path(env->dir, attr(e, "file"));
            settings->resources = resources;
            settings->num_resources++;
            continue;
        }
        if (!strcmp(n, "collation") && attr(e, "uri"))
        {
            // The collations of select3 are known by their URI, the catalog's own caseblind
            // collation compares letters without their case: the UCA with strength=secondary.
            static const Xp3CollationAlias caseblind =
            {
                "http://www.w3.org/2010/09/qt-fots-catalog/collation/caseblind",
                "http://www.w3.org/2013/collation/UCA?strength=secondary"
            };
            settings->collation_aliases = &caseblind;
            settings->num_collation_aliases = 1;
            if (attr(e, "default") && !strcmp(attr(e, "default"), "true")) settings->default_collation = attr(e, "uri");
            continue;
        }
        if (!strcmp(n, "decimal-format") && settings->num_decimal_formats < MAX_VARS)
        {
            read_decimal_format(e, &formats[settings->num_decimal_formats]);
            settings->decimal_formats = formats;
            settings->num_decimal_formats++;
            continue;
        }
        set_verdict(v, "NOTIMPL", "the environment element %s%s", n, NULL);
        return false;
    }
    return true;
}

static void run_case(const char *set, XMQNode *tc, Envs *set_envs, Envs *cat_envs, const char *set_dir,
                     bool set_applies, const char *set_reason, Lines *known, FILE *out)
{
    const char *name = attr(tc, "name");
    Verdict v;
    v.status = "PASS";
    v.detail[0] = 0;
    char reason[256] = "";
    bool has_spec = false, spec_ok = true;
    bool case_applies = applies(tc, reason, sizeof(reason), &has_spec, &spec_ok);
    if (has_spec)
    {
        // A spec dependency of the case replaces the one of the test set.
        if (!spec_ok) case_applies = false;
        else if (!set_applies && !strncmp(set_reason, "spec ", 5)) set_applies = true;
    }
    XMQDoc *context = NULL;
#ifdef QT3_AST
    set_applies = case_applies = true;
#endif
    if (!set_applies || !case_applies)
    {
        set_verdict(&v, "SKIP", "%s%s", !case_applies ? reason : set_reason, NULL);
    }
    else
    {
        XmlXPathNamespace nss[32];
        Xp3Variable vars[MAX_VARS];
        Xp3NamedDecimalFormat formats[MAX_VARS];
        Xp3Resource resources[MAX_RESOURCES];
        Xp3Settings settings;
        memset(&settings, 0, sizeof(settings));
        // With a fixed time the random numbers are the same as those of Qt3Runner.java.
        uint64_t seed = (uint64_t)time(NULL);
        if (getenv("QT3_NOW")) settings.random_seed = &seed;
        settings.namespaces = nss;
        settings.num_namespaces = 0;
        // Without a static-base-uri in the environment the static base URI is the
        // directory of the test set.
        Extra extra;
        memset(&extra, 0, sizeof(extra));
        extra.set_dir = set_dir;
        {
            char *u = keep(&extra, file_uri(set_dir));
            char *b = keep(&extra, (char*)malloc(strlen(u) + 2));
            sprintf(b, "%s/", u);
            settings.base_uri = b;
        }
        bool ok = true;
        for (XMQNode *e = first_element(tc); e && ok; e = next_element(e))
        {
            if (!named(e, "environment")) continue;
            Env inline_env;
            Env *env = NULL;
            const char *ref = attr(e, "ref");
            if (ref)
            {
                env = find_env(set_envs, cat_envs, ref);
                if (!env)
                {
                    set_verdict(&v, "NOTIMPL", "the environment %s is not found%s", ref, NULL);
                    ok = false;
                    break;
                }
            }
            else
            {
                inline_env.node = e;
                inline_env.dir = set_dir;
                env = &inline_env;
            }
            ok = setup_env(env, &context, &settings, nss, vars, formats, resources, &extra, &v);
        }
        XMQNode *test = NULL, *result = NULL;
        for (XMQNode *e = first_element(tc); e; e = next_element(e))
        {
            if (named(e, "test")) test = e;
            if (named(e, "result")) result = e;
        }
        if (ok && test && attr(test, "file")) { set_verdict(&v, "NOTIMPL", "a test in a file%s%s", NULL, NULL); ok = false; }
        if (ok && test && result)
        {
            char *expr = text(test);
#ifdef QT3_AST
            (void)check;
            Xp3Error ast_error;
            char *ast = xp3_ast_text(expr, &settings, &ast_error);
            write_details(set, name, NULL, ast, &ast_error);
            free(ast);
#else
            Outcome o;
            XMQNode *ctx = context ? xml_dom_document(xmq_get_dom(context)) : NULL;
            o.result = xp3_evaluate(expr, ctx, &settings, &o.error);
            o.expr = expr;
            o.context = ctx;
            o.settings = &settings;
            write_details(set, name, o.result, NULL, &o.error);
            Verdict cv;
            if (check(first_element(result), &o, &cv)) v.status = "PASS";
            else v = cv;
            xp3_result_free(o.result);
#endif
            free(expr);
        }
        for (size_t i = 0; i < settings.num_resources; i++) free((char*)resources[i].file);
        free_extra(&extra);
    }
    if (context) xmqFreeDoc(context);
#ifdef QT3_AST
    (void)known;
    (void)out;
    return;
#endif

    char key[512];
    snprintf(key, sizeof(key), "%s %s", set, name);
    bool listed = in_lines(known, key);
    bool pass = !strcmp(v.status, "PASS");
    bool skip = !strcmp(v.status, "SKIP");
    if (pass) num_pass++;
    else if (skip) num_skip++;
    else if (!strcmp(v.status, "NOTIMPL")) num_notimpl++;
    else if (!strcmp(v.status, "WRONG_ERROR")) num_wrong_error++;
    else num_fail++;
    fprintf(out, "%s %s %s%s%s\n", set, name, v.status, v.detail[0] ? " " : "", v.detail);
    if (listed && (pass || skip))
    {
        printf("UNEXPECTED: %s is listed as a known failure but is %s, remove it from the list\n", key, v.status);
        num_unexpected++;
    }
    if (!listed && !pass && !skip)
    {
        printf("UNEXPECTED: %s %s %s\n", key, v.status, v.detail);
        num_unexpected++;
    }
}

int main(int argc, char **argv)
{
    if (argc != 5 && argc != 6)
    {
        fprintf(stderr, "Usage: qt3_runner QT3_DIR TEST_SETS KNOWN_FAILURES RESULTS [DETAILS]\n");
        return 2;
    }
    const char *qt3 = argv[1];
    // The environment variables that fn:environment-variable tests look for.
    setenv("QTTEST", "42", 1);
    setenv("QTTEST2", "other", 1);
    setenv("QTTESTEMPTY", "", 1);
    Lines sets = read_lines(argv[2], true);
    Lines known = read_lines(argv[3], false);
    FILE *out = fopen(argv[4], "w");
    if (!out)
    {
        fprintf(stderr, "qt3_runner: cannot write %s\n", argv[4]);
        return 2;
    }

    if (argc == 6)
    {
        details = fopen(argv[5], "w");
        if (!details)
        {
            fprintf(stderr, "qt3_runner: cannot write %s\n", argv[5]);
            return 2;
        }
    }

    char *catalog_file = join_path(qt3, "catalog.xml");
    XMQDoc *catalog = load_xml(catalog_file);
    if (!catalog)
    {
        fprintf(stderr, "qt3_runner: cannot load %s\n", catalog_file);
        return 2;
    }
    XMQNode *cat_root = xml_dom_root_element(xmq_get_dom(catalog));
    Envs cat_envs = { NULL, 0 };
    for (XMQNode *e = first_element(cat_root); e; e = next_element(e))
    {
        if (named(e, "environment")) add_env(&cat_envs, e, qt3);
    }

    for (size_t s = 0; s < sets.n; s++)
    {
        const char *file = NULL;
        for (XMQNode *e = first_element(cat_root); e; e = next_element(e))
        {
            if (named(e, "test-set") && attr(e, "name") && !strcmp(attr(e, "name"), sets.lines[s])) file = attr(e, "file");
        }
        if (!file)
        {
            fprintf(stderr, "qt3_runner: no test set %s in the catalog\n", sets.lines[s]);
            return 2;
        }
        char *path = join_path(qt3, file);
        char *set_dir = dir_of(path);
        XMQDoc *ts = load_xml(path);
        if (!ts)
        {
            fprintf(stderr, "qt3_runner: cannot load %s\n", path);
            return 2;
        }
        XMQNode *root = xml_dom_root_element(xmq_get_dom(ts));
        char set_reason[256] = "";
        bool has_spec = false, spec_ok = true;
        bool set_applies = applies(root, set_reason, sizeof(set_reason), &has_spec, &spec_ok);
        if (has_spec && !spec_ok) set_applies = false;
        Envs set_envs = { NULL, 0 };
        for (XMQNode *e = first_element(root); e; e = next_element(e))
        {
            if (named(e, "environment")) add_env(&set_envs, e, set_dir);
        }
        for (XMQNode *e = first_element(root); e; e = next_element(e))
        {
            if (named(e, "test-case")) run_case(sets.lines[s], e, &set_envs, &cat_envs, set_dir, set_applies, set_reason, &known, out);
        }
        free(set_envs.envs);
        xmqFreeDoc(ts);
        free(set_dir);
        free(path);
    }
    fclose(out);
    if (details) fclose(details);

    printf("QT3: %d passed, %d failed, %d wrong error, %d not implemented, %d skipped, %d unexpected\n",
           num_pass, num_fail, num_wrong_error, num_notimpl, num_skip, num_unexpected);
    return num_unexpected ? 1 : 0;
}
