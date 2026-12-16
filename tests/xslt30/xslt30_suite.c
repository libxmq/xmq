/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The W3C XSLT 3.0 test suite (3rdparty/xslt30tests, fetched with
   3rdparty/fetch_and_build.sh xslt30tests), see tests/test_xslt30.sh.

   The suite is run in three steps, so that the same cases and the same checks can be used
   for several engines: the one in C, the one in Java, and Saxon, which tests the harness.

     xslt30_suite jobs SUITE_DIR JOB_DIR
         Read the catalog and write JOB_DIR/<set>.job with what to run.

     engine JOB_DIR OUT_DIR [SET...]
         Run the jobs, all or of the named test sets, and write OUT_DIR/<set>.out with what
         came out. The engines are xslt30_run.c and Xslt30Saxon.java.

     xslt30_suite check SUITE_DIR OUT_DIR TEST_SETS KNOWN_FAILURES WHITESPACE RESULTS
         Compare OUT_DIR/<set>.out with the assertions of the catalog.

   Both files are lines of a keyword and fields with a tab between, in the fields \\ \n \r \t
   are written for backslash, newline, return and tab.

   A job file. A path is absolute, a uri is absolute, a name is Q{uri}local, the expressions
   are XPath without a context item:

     case NAME                  starts a case, which ends with the line: end
     skip REASON                the case does not apply, do not run it
     base URI                   the base uri of the expressions
     ns PREFIX URI              a namespace for the expressions
     stylesheet PATH            the stylesheet, or the top level package
     package PATH               a package that can be used, by the name and version in the file
     embedded                   the stylesheet is found by the xml-stylesheet pi of the source
     source PATH                the document with the context item,
     sourcetext XML             or its text
     select EXPR                the context item in it, when it is not the document node
     document URI PATH          a document for fn:doc and document()
     resource URI PATH ENCODING a text for fn:unparsed-text, ENCODING can be empty
     collection URI             a collection (empty for the default), followed by its
     item URI PATH              documents
     static NAME EXPR           a static parameter
     param NAME EXPR            a stylesheet parameter
     template NAME              start with this template,
     mode NAME                  or this mode, also #default and #unnamed,
     match EXPR                 and these items instead of the context item,
     function NAME              or this function,
     arg EXPR                   with these arguments
     tparam NAME EXPR           a parameter of the initial template, or of the templates of the
     ttunnel NAME EXPR          initial mode, and one that is a tunnel parameter
     output URI                 the base output uri, or #absent
     raw                        write the items of the result, not a tree
     serialize                  write the serialized result, not a tree
     serialize-docs             the same for the results of xsl:result-document
     assertions                 xsl:assert is enabled
     end

   Without template, mode and function: the source in the default mode, or when there is
   none the template xsl:initial-template.

   An output file:

     case NAME                  as in the job file, ends with the line: end
     error CODE MESSAGE         the transform failed, CODE is a local name, eg XTSE0010
     notimpl MESSAGE            the engine does not implement something that the case needs
     crash MESSAGE              the engine crashed or did not finish in time
     tree XML                   the result as a tree, without an xml declaration
     text TEXT                  the serialized result
     item TYPE VALUE            an item of a raw result: xs:integer 3, xs:QName Q{uri}local,
                                document XML, node XML, and for attributes and functions, which
                                are not checked, attribute and function
     doc URI XML                a tree of xsl:result-document
     doctext URI TEXT           the same serialized
     message XML                the content of an xsl:message
     warning TEXT
     end

   RESULTS has a line for every case: "set case STATUS detail", and OUT_DIR/summary.txt a line for
   every set. The statuses:

     PASS         the output satisfies the assertions.
     FAIL         it does not.
     WRONG_ERROR  an error was expected and raised, but with another code. The suite counts
                  this as passed.
     NOTIMPL      the engine, or this program, does not implement what the case needs.
     CRASH        see above.
     SKIP         the case does not apply to this engine, see applies() and feature_supported().
     MISSING      the engine wrote nothing for the case.

   WHITESPACE lists the cases ("set case") where the expected xml of the suite is written with
   other whitespace than the result has, there text nodes of only whitespace are ignored.
   For the other cases such a difference is a FAIL that starts with whitespace:

   TEST_SETS lists the names of the sets that must pass, or the word all, except for the KNOWN_FAILURES ("set
   case", grouped by a # comment with the reason). The check fails (exit 1) when a case of them
   that is not listed does not pass, or when a listed case passes or is skipped. The other
   sets are only counted. */

#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/xml_dom.h"
#include"parts/xml_xpath31.h"

#include<ctype.h>
#include<stdarg.h>
#include<stdbool.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<strings.h>

// Texts and files ////////////////////////////////////////////////////////////////////////

typedef struct
{
    char *s;
    size_t n, cap;
} Buf;

static void buf_add_len(Buf *b, const char *s, size_t len)
{
    if (b->n + len + 1 > b->cap)
    {
        while (b->n + len + 1 > b->cap) b->cap = b->cap ? b->cap * 2 : 256;
        b->s = (char*)realloc(b->s, b->cap);
    }
    memcpy(b->s + b->n, s, len);
    b->n += len;
    b->s[b->n] = 0;
}

static void buf_add(Buf *b, const char *s)
{
    buf_add_len(b, s, strlen(s));
}

static char *format(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    char *s = (char*)malloc((size_t)n + 1);
    va_start(args, fmt);
    vsnprintf(s, (size_t)n + 1, fmt, args);
    va_end(args);
    return s;
}

static void die(const char *msg, const char *what)
{
    fprintf(stderr, "xslt30_suite: %s %s\n", msg, what);
    exit(2);
}

/** Reads the file with a zero after it, NULL if it can not be read. */
static char *read_file(const char *file, size_t *len)
{
    FILE *f = fopen(file, "rb");
    if (!f) return NULL;
    Buf b = { NULL, 0, 0 };
    buf_add(&b, "");
    char tmp[65536];
    size_t n;
    while ((n = fread(tmp, 1, sizeof(tmp), f)) > 0) buf_add_len(&b, tmp, n);
    fclose(f);
    if (len) *len = b.n;
    return b.s;
}

typedef struct
{
    char **lines;
    size_t n;
} Lines;

/** The lines of the file without the empty lines and the # comments. */
static Lines read_lines(const char *file)
{
    Lines l = { NULL, 0 };
    char *s = read_file(file, NULL);
    if (!s) die("cannot read", file);
    for (char *p = strtok(s, "\r\n"); p; p = strtok(NULL, "\r\n"))
    {
        size_t len = strlen(p);
        while (len > 0 && p[len-1] == ' ') p[--len] = 0;
        if (len == 0 || p[0] == '#') continue;
        l.lines = (char**)realloc(l.lines, (l.n + 1) * sizeof(char*));
        l.lines[l.n++] = strdup(p);
    }
    free(s);
    return l;
}

static bool in_lines(const Lines *l, const char *s)
{
    for (size_t i = 0; i < l->n; i++) if (!strcmp(l->lines[i], s)) return true;
    return false;
}

static char *dir_of(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? format("%.*s", (int)(slash - path), path) : strdup(".");
}

/** The absolute path of a local path, which does not need to exist. */
static char *absolute(const char *path)
{
    char *abs = realpath(path, NULL);
    return abs ? abs : strdup(path);
}

static char *file_uri(const char *path)
{
    Buf b = { NULL, 0, 0 };
    buf_add(&b, "file://");
    for (const unsigned char *q = (const unsigned char*)path; *q; q++)
    {
        char t[4] = { (char)*q, 0, 0, 0 };
        if (!isalnum(*q) && !strchr("-._~/", *q)) snprintf(t, sizeof(t), "%%%02X", *q);
        buf_add(&b, t);
    }
    return b.s;
}

/** The uri relative to the directory of the test set. */
static char *resolve_uri(const char *dir, const char *uri)
{
    const char *colon = strchr(uri, ':');
    const char *slash = strchr(uri, '/');
    if (colon && (!slash || colon < slash)) return strdup(uri);
    char *d = file_uri(dir);
    while (!strncmp(uri, "../", 3) && strrchr(d, '/'))
    {
        *strrchr(d, '/') = 0;
        uri += 3;
    }
    char *r = format("%s/%s", d, uri);
    free(d);
    return r;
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

// The catalog ////////////////////////////////////////////////////////////////////////////

static XMQDoc *parse_xml(const char *s, size_t len, XMQContentType type)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    if (xmqParseBufferWithType(doc, s, s + len, NULL, type, XMQ_FLAG_TRIM_NONE) != XMQ_OK)
    {
        xmqFreeDoc(doc);
        return NULL;
    }
    return doc;
}

static XMQDoc *load_xml(const char *file)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    if (xmqParseFileWithType(doc, file, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) != XMQ_OK) die("cannot load", file);
    return doc;
}

static bool named(XMQNode *n, const char *name)
{
    return !strcmp(xml_node_name(n), name);
}

static XMQNode *next_element_from(XMQNode *n)
{
    while (n && !xml_node_is_element(n)) n = xml_node_next(n);
    return n;
}

static XMQNode *first_element(XMQNode *n) { return next_element_from(xml_node_first_child(n)); }
static XMQNode *next_element(XMQNode *n) { return next_element_from(xml_node_next(n)); }

#define FOR_ELEMENTS(e, parent) for (XMQNode *e = first_element(parent); e; e = next_element(e))

static XMQNode *find_child(XMQNode *parent, const char *name)
{
    FOR_ELEMENTS(e, parent) if (named(e, name)) return e;
    return NULL;
}

/** The value of the attribute, or NULL. The catalog has no entities in attributes. */
static const char *attr(XMQNode *e, const char *name)
{
    XMQAttr *a = xml_node_get_attr(e, name, NULL);
    if (!a) return NULL;
    XMQNode *t = xml_node_first_child(xml_attr_node(a));
    const char *v = t ? xml_node_content(t) : "";
    return v ? v : "";
}

static bool attr_is_yes(XMQNode *e, const char *name)
{
    const char *v = attr(e, name);
    return v && (!strcmp(v, "yes") || !strcmp(v, "true") || !strcmp(v, "1"));
}

static bool attr_is_no(XMQNode *e, const char *name)
{
    const char *v = attr(e, name);
    return v && (!strcmp(v, "no") || !strcmp(v, "false") || !strcmp(v, "0"));
}

static char *text(XMQNode *e)
{
    char *s = xml_node_string_value(e);
    return s ? s : strdup("");
}

/** A lexical QName as Q{uri}local with the namespaces in scope on e. An EQName is kept. */
static char *expand_name(XMQNode *e, const char *name)
{
    if (!strncmp(name, "Q{", 2)) return strdup(name);
    const char *colon = strchr(name, ':');
    if (!colon) return format("Q{}%s", name);
    char *prefix = format("%.*s", (int)(colon - name), name);
    XmlNs *ns = xml_ns_lookup_prefix(e, prefix);
    const char *uri = ns ? xml_ns_uri(ns) : !strcmp(prefix, "xsl") ? "http://www.w3.org/1999/XSL/Transform" : "";
    char *r = format("Q{%s}%s", uri, colon + 1);
    free(prefix);
    return r;
}

/** Is the element, or an element below it, called name? */
static bool contains_element(XMQNode *e, const char *name)
{
    if (named(e, name)) return true;
    FOR_ELEMENTS(c, e) if (contains_element(c, name)) return true;
    return false;
}

/** Does an environment in the element have a source that needs XInclude? */
static bool needs_xinclude(XMQNode *e)
{
    if (named(e, "source") && attr_is_yes(e, "xinclude")) return true;
    FOR_ELEMENTS(c, e) if (needs_xinclude(c)) return true;
    return false;
}

static bool contains_error(XMQNode *e, const char *code)
{
    if (named(e, "error") && attr(e, "code") && !strcmp(attr(e, "code"), code)) return true;
    FOR_ELEMENTS(c, e) if (contains_error(c, code)) return true;
    return false;
}

// Which cases apply //////////////////////////////////////////////////////////////////////

/** The features of the engine. It is not schema aware (D128), xml 1.1 and the namespace axis
    are not implemented, and 1.0 compatibility is for later. The engine has no streaming, but
    the specification allows it to run such a stylesheet in memory, so streaming is handled
    in applies(). */
static bool feature_supported(const char *f)
{
    static const char *no[] =
    {
        "schema_aware", "XSD_1.1", "XML_1.1", "namespace_axis", "backwards_compatibility", "HTML4", NULL
    };
    for (size_t i = 0; no[i]; i++) if (!strcmp(f, no[i])) return false;
    return true;
}

static bool spec_supported(const char *value)
{
    // XSLT20 and XSLT10 without a plus are for processors of exactly that version.
    char *s = format(" %s ", value);
    bool ok = strstr(s, " XSLT30 ") || strstr(s, " XSLT30+ ") || strstr(s, " XSLT20+ ") || strstr(s, " XSLT10+ ");
    free(s);
    return ok;
}

static bool dependency_supported(XMQNode *d)
{
    const char *value = attr(d, "value") ? attr(d, "value") : "";
    if (named(d, "feature")) return feature_supported(value);
    // English only.
    if (named(d, "languages_for_numbering")) return !strcmp(value, "en");
    if (named(d, "ordinal_scheme_name")) return false;
    // D80: 38 digits. The cases ask for a processor with exactly, or at least, this many.
    if (named(d, "maximum_number_of_decimal_digits")) return atoi(value) <= 38;
    if (named(d, "supported_calendars_in_date_formatting_functions")) return !strcmp(value, "ISO");
    // The way of XSLT 3.0, where an XSLT 2.0 processor has a choice.
    if (named(d, "on-multiple-match")) return !strcmp(value, "recover");
    if (named(d, "default_html_version")) return !strcmp(value, "5");
    if (named(d, "package_version_resolution")) return !strcmp(value, "highest_version");
    // Counts and tables of exactly Unicode 9.0, libxmq has 15.1. The few cases for 6.0 are run,
    // most of them hold for later versions.
    if (named(d, "unicode-version")) return strcmp(value, "9.0") != 0;
    // Only local files.
    if (named(d, "available_documents")) return false;
    if (named(d, "extension-function")) return false;
    // An option of XSLT 2.0.
    if (named(d, "ignore_doc_failure")) return false;
    if (named(d, "sweep_and_posture")) return false;
    return true;
}

/** Check the dependencies of a test set or a test case. The reason is set when false. */
static bool applies(XMQNode *parent, XMQNode *result, char *reason, size_t size, bool *has_spec)
{
    FOR_ELEMENTS(deps, parent)
    {
        if (!named(deps, "dependencies")) continue;
        FOR_ELEMENTS(d, deps)
        {
            const char *value = attr(d, "value") ? attr(d, "value") : "";
            bool want = !attr_is_no(d, "satisfied");
            bool have;
            if (named(d, "spec"))
            {
                if (has_spec) *has_spec = true;
                have = spec_supported(value);
            }
            else if (named(d, "feature") && !strcmp(value, "streaming"))
            {
                // Run in memory, then nothing is reported as not streamable.
                have = !result || !contains_error(result, "XTSE3430");
            }
            else have = dependency_supported(d);
            if (have != want)
            {
                snprintf(reason, size, "%s %s%s", xml_node_name(d), value, want ? "" : " not");
                return false;
            }
        }
    }
    return true;
}

// Writing the jobs ///////////////////////////////////////////////////////////////////////

static void write_field(FILE *f, const char *s)
{
    fputc('\t', f);
    for (; *s; s++)
    {
        if (*s == '\\') fputs("\\\\", f);
        else if (*s == '\n') fputs("\\n", f);
        else if (*s == '\r') fputs("\\r", f);
        else if (*s == '\t') fputs("\\t", f);
        else fputc(*s, f);
    }
}

static void job_line(FILE *f, const char *key, const char *a, const char *b, const char *c)
{
    fputs(key, f);
    if (a) write_field(f, a);
    if (b) write_field(f, b);
    if (c) write_field(f, c);
    fputc('\n', f);
}

/** The absolute path of a file of the test set. A fragment is not a part of the file name. */
static char *set_file(const char *dir, const char *file)
{
    char *rel = format("%s/%s", dir, file);
    char *hash = strchr(rel + strlen(dir), '#');
    if (hash) *hash = 0;
    char *abs = absolute(rel);
    free(rel);
    return abs;
}

static void write_file_line(FILE *f, const char *key, const char *dir, XMQNode *e)
{
    char *path = set_file(dir, attr(e, "file"));
    job_line(f, key, path, NULL, NULL);
    free(path);
}

static void write_uri_line(FILE *f, const char *key, const char *dir, XMQNode *e, const char *extra)
{
    const char *file = attr(e, "file");
    const char *uri = attr(e, "uri") ? attr(e, "uri") : file;
    if (!file || !uri) return;
    char *path = set_file(dir, file);
    char *u = resolve_uri(dir, uri);
    job_line(f, key, u, path, extra);
    free(u);
    free(path);
}

static void write_param(FILE *f, const char *key, XMQNode *e)
{
    char *name = expand_name(e, attr(e, "name") ? attr(e, "name") : "");
    job_line(f, key, name, attr(e, "select") ? attr(e, "select") : "()", NULL);
    free(name);
}

static void write_packages_and_params(FILE *f, XMQNode *parent, const char *dir, bool principal)
{
    FOR_ELEMENTS(e, parent)
    {
        bool secondary = attr(e, "role") && !strcmp(attr(e, "role"), "secondary");
        if (named(e, "package"))
        {
            if (!secondary) { if (principal) write_file_line(f, "stylesheet", dir, e); }
            else write_file_line(f, "package", dir, e);
        }
        else if (named(e, "stylesheet") && !secondary && principal) write_file_line(f, "stylesheet", dir, e);
        else if (named(e, "param")) write_param(f, attr_is_yes(e, "static") ? "static" : "param", e);
    }
}

/** True if the element has a stylesheet, or a package, to start with. */
static bool has_principal(XMQNode *parent)
{
    FOR_ELEMENTS(e, parent)
    {
        if ((named(e, "stylesheet") || named(e, "package")) && !(attr(e, "role") && !strcmp(attr(e, "role"), "secondary"))) return true;
    }
    return false;
}

static void write_environment(FILE *f, XMQNode *env, const char *dir, bool principal)
{
    write_packages_and_params(f, env, dir, principal);
    FOR_ELEMENTS(e, env)
    {
        if (named(e, "source"))
        {
            const char *role = attr(e, "role");
            if (role && !strcmp(role, "."))
            {
                XMQNode *content = find_child(e, "content");
                if (content)
                {
                    char *t = text(content);
                    job_line(f, "sourcetext", t, NULL, NULL);
                    free(t);
                }
                else if (attr(e, "file")) write_file_line(f, "source", dir, e);
                if (attr(e, "select")) job_line(f, "select", attr(e, "select"), NULL, NULL);
                if (attr_is_yes(e, "defines-stylesheet")) job_line(f, "embedded", NULL, NULL, NULL);
            }
            write_uri_line(f, "document", dir, e, NULL);
        }
        else if (named(e, "resource")) write_uri_line(f, "resource", dir, e, attr(e, "encoding") ? attr(e, "encoding") : "");
        else if (named(e, "collection"))
        {
            const char *uri = attr(e, "uri");
            char *u = uri && uri[0] ? resolve_uri(dir, uri) : strdup("");
            job_line(f, "collection", u, NULL, NULL);
            free(u);
            FOR_ELEMENTS(s, e) if (named(s, "source")) write_uri_line(f, "item", dir, s, NULL);
        }
    }
}

static void write_namespaces(FILE *f, XMQNode *e)
{
    const char *seen[64];
    size_t n = 0;
    for (; e && xml_node_is_element(e); e = xml_node_parent(e))
    {
        for (XmlNs *ns = xml_node_first_ns_decl(e); ns; ns = xml_ns_next_decl(ns))
        {
            const char *prefix = xml_ns_prefix(ns);
            if (!prefix || !prefix[0] || n == 64) continue;
            bool found = false;
            for (size_t i = 0; i < n; i++) found |= !strcmp(seen[i], prefix);
            if (found) continue;
            seen[n++] = prefix;
            job_line(f, "ns", prefix, xml_ns_uri(ns), NULL);
        }
    }
}

static bool has_serialization(XMQNode *e)
{
    return contains_element(e, "assert-serialization") || contains_element(e, "serialization-matches") ||
           contains_element(e, "assert-serialization-error");
}

/** Does an assertion about the principal result look at its serialization? */
static bool checks_serialization(XMQNode *e)
{
    if (named(e, "assert-result-document") || named(e, "assert-message")) return false;
    if (named(e, "assert-serialization") || named(e, "serialization-matches") || named(e, "assert-serialization-error")) return true;
    FOR_ELEMENTS(c, e) if (checks_serialization(c)) return true;
    return false;
}

static bool docs_check_serialization(XMQNode *e)
{
    if (named(e, "assert-result-document")) return has_serialization(e);
    FOR_ELEMENTS(c, e) if (docs_check_serialization(c)) return true;
    return false;
}

static void write_job(FILE *f, XMQNode *root, XMQNode *tc, const char *dir, bool set_applies, const char *set_reason)
{
    job_line(f, "case", attr(tc, "name"), NULL, NULL);
    XMQNode *test = find_child(tc, "test");
    XMQNode *result = find_child(tc, "result");
    char reason[256] = "";
    bool has_spec = false;
    if (!applies(tc, result, reason, sizeof(reason), &has_spec)) job_line(f, "skip", reason, NULL, NULL);
    // A spec dependency of the case replaces the one of the test set.
    else if (!set_applies && !(has_spec && !strncmp(set_reason, "spec ", 5))) job_line(f, "skip", set_reason, NULL, NULL);
    else if (needs_xinclude(tc)) job_line(f, "skip", "xinclude", NULL, NULL);
    else if (!test || !result) job_line(f, "skip", "no test or no result", NULL, NULL);
    else
    {
        char *base = file_uri(dir);
        char *base_uri = format("%s/", base);
        job_line(f, "base", base_uri, NULL, NULL);
        free(base_uri);
        free(base);
        write_namespaces(f, test);

        bool principal = has_principal(test);
        FOR_ELEMENTS(e, tc)
        {
            if (!named(e, "environment")) continue;
            XMQNode *env = e;
            const char *ref = attr(e, "ref");
            if (ref)
            {
                env = NULL;
                FOR_ELEMENTS(s, root) if (named(s, "environment") && attr(s, "name") && !strcmp(attr(s, "name"), ref)) env = s;
                if (!env)
                {
                    fprintf(stderr, "xslt30_suite: no environment %s for %s\n", ref, attr(tc, "name"));
                    continue;
                }
            }
            write_environment(f, env, dir, !principal);
        }
        write_packages_and_params(f, test, dir, true);

        bool assertions = false;
        XMQNode *both[2] = { root, tc };
        for (int i = 0; i < 2; i++)
        {
            FOR_ELEMENTS(d, both[i])
            {
                XMQNode *ea = named(d, "dependencies") ? find_child(d, "enable_assertions") : NULL;
                if (ea) assertions = !attr_is_no(ea, "satisfied");
            }
        }
        if (assertions) job_line(f, "assertions", NULL, NULL, NULL);

        bool serialize = checks_serialization(result);
        bool raw = false;
        FOR_ELEMENTS(e, test)
        {
            const char *name = attr(e, "name");
            if (named(e, "initial-template") || named(e, "initial-mode"))
            {
                bool is_template = named(e, "initial-template");
                char *q = !name ? strdup(is_template ? "Q{http://www.w3.org/1999/XSL/Transform}initial-template" : "#default")
                                : name[0] == '#' ? strdup(name) : expand_name(e, name);
                job_line(f, is_template ? "template" : "mode", q, NULL, NULL);
                free(q);
                if (attr(e, "select")) job_line(f, "match", attr(e, "select"), NULL, NULL);
                FOR_ELEMENTS(p, e) if (named(p, "param")) write_param(f, attr_is_yes(p, "tunnel") ? "ttunnel" : "tparam", p);
            }
            else if (named(e, "initial-function"))
            {
                char *q = expand_name(e, name ? name : "");
                job_line(f, "function", q, NULL, NULL);
                free(q);
                FOR_ELEMENTS(p, e) if (named(p, "param")) job_line(f, "arg", attr(p, "select") ? attr(p, "select") : "()", NULL, NULL);
            }
            else if (named(e, "output"))
            {
                const char *file = attr(e, "file");
                if (file)
                {
                    char *u = file[0] == '#' ? strdup(file) : resolve_uri(dir, file);
                    job_line(f, "output", u, NULL, NULL);
                    free(u);
                }
                if (attr_is_yes(e, "serialize")) serialize = true;
                if (attr_is_no(e, "tree")) raw = true;
            }
        }
        if (serialize) job_line(f, "serialize", NULL, NULL, NULL);
        else if (raw) job_line(f, "raw", NULL, NULL, NULL);
        if (docs_check_serialization(result)) job_line(f, "serialize-docs", NULL, NULL, NULL);
    }
    job_line(f, "end", NULL, NULL, NULL);
}

// The output of an engine ////////////////////////////////////////////////////////////////

typedef struct
{
    char *key;
    char *a, *b; // The fields, NULL when there are fewer.
} OutLine;

typedef struct
{
    char *name;
    OutLine *lines;
    size_t n;
} OutCase;

typedef struct
{
    OutCase *cases;
    size_t n;
} Output;

/** The next field of the line at *p, unescaped in place, or NULL. */
static char *next_field(char **p)
{
    if (!*p) return NULL;
    char *from = *p, *to = *p, *start = *p;
    for (; *from && *from != '\t'; from++)
    {
        char ch = *from;
        if (ch == '\\' && from[1])
        {
            from++;
            ch = *from == 'n' ? '\n' : *from == 'r' ? '\r' : *from == 't' ? '\t' : *from;
        }
        *to++ = ch;
    }
    *p = *from ? from + 1 : NULL;
    *to = 0;
    return start;
}

/** Read an output file, its text is kept until the program ends. */
static Output read_output(const char *file)
{
    Output o = { NULL, 0 };
    char *s = read_file(file, NULL);
    OutCase *c = NULL;
    for (char *line = s; line && *line; )
    {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char *p = line;
        OutLine l;
        l.key = next_field(&p);
        l.a = next_field(&p);
        l.b = next_field(&p);
        if (!strcmp(l.key, "case") && l.a)
        {
            o.cases = (OutCase*)realloc(o.cases, (o.n + 1) * sizeof(OutCase));
            c = &o.cases[o.n++];
            memset(c, 0, sizeof(*c));
            c->name = l.a;
        }
        else if (c)
        {
            c->lines = (OutLine*)realloc(c->lines, (c->n + 1) * sizeof(OutLine));
            c->lines[c->n++] = l;
        }
        line = nl ? nl + 1 : NULL;
    }
    return o;
}

static OutLine *find_line(OutCase *c, const char *key)
{
    for (size_t i = 0; i < c->n; i++) if (!strcmp(c->lines[i].key, key)) return &c->lines[i];
    return NULL;
}

// Checking ///////////////////////////////////////////////////////////////////////////////

typedef struct
{
    const char *status;
    char detail[512];
} Verdict;

/** What an assertion looks at: the principal result, a result document or a message. */
typedef struct
{
    OutCase *c;
    const char *dir;       // The directory of the test set.
    const char *xml;       // The tree, or NULL.
    const char *text;      // The serialized result, or NULL.
    bool raw;              // The items of c.
    bool any_whitespace;   // The case is listed in WHITESPACE.
    Xp3Result *tree;       // The parsed tree, when it is needed.
    bool tree_done;
    const char *uri;       // Of a result document, else NULL.
} Subject;

/** Set the verdict and return false. */
static bool verdict(Verdict *v, const char *status, const char *fmt, ...)
{
    v->status = status;
    va_list args;
    va_start(args, fmt);
    vsnprintf(v->detail, sizeof(v->detail), fmt, args);
    va_end(args);
    for (char *p = v->detail; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
    return false;
}

static void buf_escaped(Buf *b, const char *s)
{
    for (; *s; s++)
    {
        if (*s == '<') buf_add(b, "&lt;");
        else if (*s == '&') buf_add(b, "&amp;");
        else if (*s == '"') buf_add(b, "&quot;");
        else buf_add_len(b, s, 1);
    }
}

/** An XPath string literal of the text. */
static void buf_literal(Buf *b, const char *s)
{
    buf_add(b, "\"");
    for (; *s; s++) buf_add_len(b, *s == '"' ? "\"\"" : s, *s == '"' ? 2 : 1);
    buf_add(b, "\"");
}

/** Parse the xml of a fragment, eg text<a/><b/>, the result is a document node. */
static Xp3Result *parse_fragment(const char *xml, Xp3Error *err)
{
    Xp3Variable var;
    memset(&var, 0, sizeof(var));
    Buf lit = { NULL, 0, 0 };
    buf_literal(&lit, xml);
    var.local = "xml";
    var.select = lit.s;
    Xp3Settings settings;
    memset(&settings, 0, sizeof(settings));
    settings.variables = &var;
    settings.num_variables = 1;
    Xp3Result *r = xp3_evaluate("parse-xml-fragment($xml)", NULL, &settings, err);
    free(lit.s);
    return r;
}

/** The serialized xml without what a fragment can not have: the byte order mark, the xml
    declaration with a standalone and the doctype. */
static const char *skip_prolog(const char *s)
{
    if (!strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;
    if (!strncmp(s, "<?xml ", 6) && strstr(s, "?>")) s = strstr(s, "?>") + 2;
    const char *p = s;
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    if (!strncmp(p, "<!DOCTYPE", 9) || !strncmp(p, "<!doctype", 9))
    {
        const char *subset = strchr(p, '[');
        const char *end = strchr(p, '>');
        if (subset && end && subset < end && strstr(subset, "]>")) end = strstr(subset, "]>") + 1;
        if (end) s = end + 1;
    }
    return s;
}

/** The document node of the subject, NULL with the verdict set when there is none. */
static XMQNode *subject_tree(Subject *s, Verdict *v)
{
    if (!s->tree_done)
    {
        s->tree_done = true;
        const char *xml = s->xml ? s->xml : s->text ? skip_prolog(s->text) : NULL;
        if (!xml)
        {
            verdict(v, "FAIL", "there is no result tree");
            return NULL;
        }
        Xp3Error err;
        s->tree = parse_fragment(xml, &err);
        if (s->tree && s->uri) xml_dom_set_url(xml_node_dom(xp3_result_node(s->tree, 0)), s->uri);
    }
    if (!s->tree)
    {
        verdict(v, "FAIL", "the result is not well formed");
        return NULL;
    }
    return xp3_result_node(s->tree, 0);
}

static int compare_strings(const void *a, const void *b)
{
    return strcmp(*(char *const*)a, *(char *const*)b);
}

static bool is_whitespace(const char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    return !*s;
}

/** A canonical text of the node that ignores prefixes and namespace declarations, names
    are Q{uri}local and the attributes are sorted, adjacent text is one text.
    With strip the text nodes that are only whitespace are ignored. */
static void canonical_node(Buf *b, XMQNode *n, bool strip)
{
    const char *content = xml_node_content(n);
    if (!content) content = "";
    switch (xml_node_kind(n))
    {
    case XML_DOM_DOCUMENT:
        for (XMQNode *k = xml_node_first_child(n); k; k = xml_node_next(k)) canonical_node(b, k, strip);
        break;
    case XML_DOM_ELEMENT:
    {
        const char *uri = xml_node_ns_uri(n);
        char *name = format("<Q{%s}%s", uri ? uri : "", xml_node_name(n));
        buf_add(b, name);
        free(name);
        size_t na = 0;
        for (XMQAttr *at = xml_node_first_attr(n); at; at = xml_attr_next(at)) na++;
        char **attrs = (char**)malloc((na + 1) * sizeof(char*));
        na = 0;
        for (XMQAttr *at = xml_node_first_attr(n); at; at = xml_attr_next(at))
        {
            XMQNode *an = xml_attr_node(at);
            Buf ab = { NULL, 0, 0 };
            const char *auri = xml_node_ns_uri(an);
            char *aname = format(" Q{%s}%s=\"", auri ? auri : "", xml_attr_name(at));
            buf_add(&ab, aname);
            free(aname);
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
        free(attrs);
        buf_add(b, ">");
        for (XMQNode *k = xml_node_first_child(n); k; k = xml_node_next(k)) canonical_node(b, k, strip);
        buf_add(b, "</>");
        break;
    }
    case XML_DOM_TEXT:
    case XML_DOM_CDATA:
        if (!strip || !is_whitespace(content)) buf_escaped(b, content);
        break;
    case XML_DOM_COMMENT:
        buf_add(b, "<!--");
        buf_add(b, content);
        buf_add(b, "-->");
        break;
    case XML_DOM_PI:
        buf_add(b, "<?");
        buf_add(b, xml_node_name(n));
        buf_add(b, " ");
        buf_add(b, content);
        buf_add(b, "?>");
        break;
    default:
        break;
    }
}

static char *canonical(XMQNode *n, bool strip)
{
    Buf b = { NULL, 0, 0 };
    buf_add(&b, "");
    canonical_node(&b, n, strip);
    return b.s;
}

static char *trim(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n-1])) s[--n] = 0;
    while (isspace((unsigned char)*s)) s++;
    return s;
}

/** The first place where the texts differ, with some text before it, for the details. */
static bool differ(Verdict *v, const char *what, const char *want, const char *got)
{
    size_t i = 0;
    while (want[i] && want[i] == got[i]) i++;
    size_t from = i > 40 ? i - 40 : 0;
    return verdict(v, "FAIL", "%s: expected ...%.150s got ...%.150s", what, want + from, got + from);
}

/** The expected text of an assertion: its content, or the content of its file. */
static char *expected_text(XMQNode *a, Subject *s, Verdict *v)
{
    const char *file = attr(a, "file");
    if (!file) return text(a);
    char *path = set_file(s->dir, file);
    char *t = read_file(path, NULL);
    const char *encoding = attr(a, "encoding");
    if (t && encoding && !strcasecmp(encoding, "iso-8859-1"))
    {
        Buf b = { NULL, 0, 0 };
        buf_add(&b, "");
        for (const unsigned char *p = (const unsigned char*)t; *p; p++)
        {
            char u[2] = { (char)(0xC0 | (*p >> 6)), (char)(0x80 | (*p & 0x3F)) };
            if (*p < 0x80) buf_add_len(&b, (const char*)p, 1);
            else buf_add_len(&b, u, 2);
        }
        free(t);
        t = b.s;
    }
    if (!t) verdict(v, "NOTIMPL", "the file %s of the assertion can not be read", path);
    free(path);
    return t;
}

static bool check_xml(XMQNode *a, Subject *s, Verdict *v)
{
    XMQNode *n = subject_tree(s, v);
    if (!n) return false;
    char *want = expected_text(a, s, v);
    if (!want) return false;
    Xp3Error err;
    Xp3Result *r = parse_fragment(skip_prolog(want), &err);
    free(want);
    if (!r) return verdict(v, "NOTIMPL", "the expected xml can not be parsed: %s", err.message);
    XMQNode *wn = xp3_result_node(r, 0);
    char *w = canonical(wn, false), *g = canonical(n, false);
    // Whitespace around the expected xml only lays out the catalog or the file.
    bool ok = !strcmp(w, g) || !strcmp(trim(w), trim(g));
    if (!ok)
    {
        char *ws = canonical(wn, true), *gs = canonical(n, true);
        bool only_whitespace = !strcmp(ws, gs);
        ok = only_whitespace && s->any_whitespace;
        if (!ok) differ(v, only_whitespace ? "whitespace" : "xml", trim(w), trim(g));
        free(ws);
        free(gs);
    }
    free(w);
    free(g);
    xp3_result_free(r);
    return ok;
}

/** An expression for the items of a raw result, NULL with the verdict set if it can not be written. */
static char *raw_expression(OutCase *c, Verdict *v)
{
    Buf b = { NULL, 0, 0 };
    buf_add(&b, "(");
    bool first = true;
    for (size_t i = 0; i < c->n; i++)
    {
        OutLine *l = &c->lines[i];
        if (strcmp(l->key, "item") || !l->a || !l->b) continue;
        if (!first) buf_add(&b, ", ");
        first = false;
        const char *end = strchr(l->b, '}');
        if (!strcmp(l->a, "xs:QName") && end)
        {
            char *uri = format("%.*s", (int)(end - l->b - 2), l->b + 2);
            buf_add(&b, "QName(");
            buf_literal(&b, uri);
            buf_add(&b, ", ");
            buf_literal(&b, end + 1);
            buf_add(&b, ")");
            free(uri);
        }
        else if (!strncmp(l->a, "xs:", 3))
        {
            buf_add(&b, l->a);
            buf_add(&b, "(");
            buf_literal(&b, l->b);
            buf_add(&b, ")");
        }
        else if (!strcmp(l->a, "node"))
        {
            buf_add(&b, "parse-xml-fragment(");
            buf_literal(&b, l->b);
            buf_add(&b, ")/node()");
        }
        else if (!strcmp(l->a, "document"))
        {
            buf_add(&b, "parse-xml-fragment(");
            buf_literal(&b, l->b);
            buf_add(&b, ")");
        }
        else
        {
            verdict(v, "NOTIMPL", "a raw result with an item of type %s", l->a);
            free(b.s);
            return NULL;
        }
    }
    buf_add(&b, ")");
    return b.s;
}

/** The XPath evaluator has no namespace axis, but some assertions use it, always for the last
    step: namespace::p becomes the uri of the prefix p, and namespace::* the uris. */
static char *without_namespace_axis(const char *expr)
{
    Buf b = { NULL, 0, 0 };
    buf_add(&b, "");
    for (const char *p; (p = strstr(expr, "namespace::")); )
    {
        buf_add_len(&b, expr, (size_t)(p - expr));
        p += strlen("namespace::");
        size_t n = 0;
        while (isalnum((unsigned char)p[n]) || p[n] == '-' || p[n] == '_') n++;
        if (*p == '*') { n = 1; buf_add(&b, "(for $p in in-scope-prefixes(.) return namespace-uri-for-prefix($p, .))"); }
        else
        {
            char *f = format("(namespace-uri-for-prefix('%.*s', .))", (int)n, p);
            buf_add(&b, f);
            free(f);
        }
        expr = p + n;
    }
    buf_add(&b, expr);
    return b.s;
}

/** Evaluate the expression with the subject as context item and $result, and the namespaces
    of the assertion. The boolean value must be true. */
static bool check_expression(XMQNode *a, Subject *s, const char *expr, Verdict *v)
{
    XmlXPathNamespace nss[64];
    Xp3Variable var;
    Xp3Settings settings;
    memset(&settings, 0, sizeof(settings));
    memset(&var, 0, sizeof(var));
    settings.namespaces = nss;
    for (XMQNode *e = a; e && xml_node_is_element(e); e = xml_node_parent(e))
    {
        for (XmlNs *ns = xml_node_first_ns_decl(e); ns; ns = xml_ns_next_decl(ns))
        {
            const char *prefix = xml_ns_prefix(ns);
            if (!prefix || !prefix[0] || settings.num_namespaces == 64) continue;
            bool found = false;
            for (size_t i = 0; i < settings.num_namespaces; i++) found |= !strcmp(nss[i].prefix, prefix);
            if (found) continue;
            nss[settings.num_namespaces].prefix = prefix;
            nss[settings.num_namespaces++].uri = xml_ns_uri(ns);
        }
    }
    char *base = file_uri(s->dir);
    char *base_uri = format("%s/", base);
    settings.base_uri = base_uri;
    settings.variables = &var;
    settings.num_variables = 1;
    var.local = "result";
    XMQNode *context = NULL;
    char *select = NULL;
    char *whole = NULL;
    if (s->raw)
    {
        select = raw_expression(s->c, v);
        if (!select) { free(base); free(base_uri); return false; }
        var.select = select;
        // A single item is also the context item.
        whole = format("if (count($result) = 1) then boolean($result ! (%s\n)) else boolean((%s\n))", expr, expr);
    }
    else
    {
        context = subject_tree(s, v);
        if (!context) { free(base); free(base_uri); return false; }
        var.node = context;
        whole = format("boolean((%s\n))", expr);
    }
    Xp3Error err;
    Xp3Result *r = xp3_evaluate(whole, context, &settings, &err);
    bool ok = false;
    if (!r) verdict(v, err.not_implemented ? "NOTIMPL" : "FAIL", "%s fails with %s %s", expr, err.code, err.message);
    else
    {
        ok = xp3_result_size(r) == 1 && xp3_result_string(r, 0) && !strcmp(xp3_result_string(r, 0), "true");
        if (!ok) verdict(v, "FAIL", "not true: %s", expr);
        xp3_result_free(r);
    }
    free(whole);
    free(select);
    free(base_uri);
    free(base);
    return ok;
}

static bool check_string_value(XMQNode *a, Subject *s, Verdict *v)
{
    char *want = text(a), *got;
    if (s->raw)
    {
        Buf b = { NULL, 0, 0 };
        buf_add(&b, "");
        bool first = true;
        for (size_t i = 0; i < s->c->n; i++)
        {
            OutLine *l = &s->c->lines[i];
            if (strcmp(l->key, "item") || !l->b) continue;
            if (!first) buf_add(&b, " ");
            first = false;
            buf_add(&b, l->b);
        }
        got = b.s;
    }
    else
    {
        XMQNode *n = subject_tree(s, v);
        if (!n) { free(want); return false; }
        got = text(n);
    }
    if (!attr_is_no(a, "normalize-space"))
    {
        char *w = normalize_space(want), *g = normalize_space(got);
        free(want);
        free(got);
        want = w;
        got = g;
    }
    bool ok = !strcmp(want, got);
    if (!ok) differ(v, "string value", want, got);
    free(want);
    free(got);
    return ok;
}

/** The serialization is the expected one. As the suite allows, differences that do not matter are
    ignored: whitespace at the ends and line endings, and for the xml methods what the
    same document can be written as, eg the quotes and the order of the attributes. */
static bool check_serialization(XMQNode *a, Subject *s, Verdict *v)
{
    if (!s->text) return verdict(v, "FAIL", "there is no serialized result");
    char *want = expected_text(a, s, v);
    if (!want) return false;
    char *w = normalize_space(want), *g = normalize_space(s->text);
    const char *method = attr(a, "method") ? attr(a, "method") : "xml";
    bool ok = !strcmp(w, g);
    if (!ok && strcmp(method, "text"))
    {
        bool html = !strcmp(method, "html");
        XMQDoc *wd = parse_xml(w, strlen(w), html ? XMQ_CONTENT_HTML : XMQ_CONTENT_XML);
        XMQDoc *gd = parse_xml(g, strlen(g), html ? XMQ_CONTENT_HTML : XMQ_CONTENT_XML);
        if (wd && gd)
        {
            char *wc = canonical(xml_dom_document(xmq_get_dom(wd)), false);
            char *gc = canonical(xml_dom_document(xmq_get_dom(gd)), false);
            ok = !strcmp(wc, gc);
            free(wc);
            free(gc);
        }
        if (wd) xmqFreeDoc(wd);
        if (gd) xmqFreeDoc(gd);
    }
    if (!ok) differ(v, "serialization", w, g);
    free(w);
    free(g);
    free(want);
    return ok;
}

static bool check_matches(XMQNode *a, Subject *s, Verdict *v)
{
    if (!s->text) return verdict(v, "FAIL", "there is no serialized result");
    char *pattern = text(a);
    Xp3Variable vars[3];
    memset(vars, 0, sizeof(vars));
    Buf lits[3] = { { NULL, 0, 0 }, { NULL, 0, 0 }, { NULL, 0, 0 } };
    const char *values[3] = { s->text, pattern, attr(a, "flags") ? attr(a, "flags") : "" };
    const char *names[3] = { "t", "p", "f" };
    for (int i = 0; i < 3; i++)
    {
        buf_literal(&lits[i], values[i]);
        vars[i].local = names[i];
        vars[i].select = lits[i].s;
    }
    Xp3Settings settings;
    memset(&settings, 0, sizeof(settings));
    settings.variables = vars;
    settings.num_variables = 3;
    Xp3Error err;
    Xp3Result *r = xp3_evaluate("matches($t, $p, $f)", NULL, &settings, &err);
    bool ok = r && !strcmp(xp3_result_string(r, 0), "true");
    if (!r) verdict(v, "NOTIMPL", "matches fails with %s %s", err.code, err.message);
    else if (!ok) verdict(v, "FAIL", "the serialization does not match %.150s: %.300s", pattern, s->text);
    xp3_result_free(r);
    for (int i = 0; i < 3; i++) free(lits[i].s);
    free(pattern);
    return ok;
}

static bool check(XMQNode *a, Subject *s, Verdict *v);

/** Check the assertions below a with another subject, all must hold. */
static bool check_children(XMQNode *a, Subject *s, Verdict *v)
{
    bool ok = true;
    FOR_ELEMENTS(c, a) if (ok) ok = check(c, s, v);
    xp3_result_free(s->tree);
    return ok;
}

static bool check_result_document(XMQNode *a, Subject *s, Verdict *v)
{
    // Relative to the base output uri, which the engine chooses: compare the ends.
    const char *uri = attr(a, "uri");
    for (size_t i = 0; i < s->c->n; i++)
    {
        OutLine *l = &s->c->lines[i];
        bool is_text = !strcmp(l->key, "doctext");
        if ((strcmp(l->key, "doc") && !is_text) || !l->a || !l->b) continue;
        size_t n = strlen(l->a), m = strlen(uri);
        if (n < m || strcmp(l->a + n - m, uri) || (n > m && l->a[n-m-1] != '/' && uri[0] != '/')) continue;
        Subject d = { s->c, s->dir, is_text ? NULL : l->b, is_text ? l->b : NULL, false, s->any_whitespace, NULL, false, l->a };
        return check_children(a, &d, v);
    }
    return verdict(v, "FAIL", "there is no result document %s", uri);
}

static bool check_message(XMQNode *a, Subject *s, Verdict *v)
{
    verdict(v, "FAIL", "there is no xsl:message");
    for (size_t i = 0; i < s->c->n; i++)
    {
        OutLine *l = &s->c->lines[i];
        if (strcmp(l->key, "message") || !l->a) continue;
        Subject m = { s->c, s->dir, l->a, l->a, false, s->any_whitespace, NULL, false };
        if (check_children(a, &m, v)) return true;
    }
    return false;
}

static bool check(XMQNode *a, Subject *s, Verdict *v)
{
    const char *name = xml_node_name(a);
    OutLine *error = find_line(s->c, "error");
    if (!strcmp(name, "all-of"))
    {
        FOR_ELEMENTS(c, a) if (!check(c, s, v)) return false;
        return true;
    }
    if (!strcmp(name, "any-of"))
    {
        Verdict first = { NULL, "" };
        FOR_ELEMENTS(c, a)
        {
            Verdict cv;
            if (check(c, s, &cv)) return true;
            // Another code is closer than another assertion.
            if (!first.status || !strcmp(cv.status, "WRONG_ERROR")) first = cv;
        }
        *v = first;
        return false;
    }
    if (!strcmp(name, "not"))
    {
        Verdict cv;
        if (!check(first_element(a), s, &cv))
        {
            if (strcmp(cv.status, "NOTIMPL")) return true;
            *v = cv;
            return false;
        }
        return verdict(v, "FAIL", "the assertion in not holds");
    }
    if (!strcmp(name, "error") || !strcmp(name, "assert-serialization-error"))
    {
        const char *code = attr(a, "code");
        if (!error) return verdict(v, "FAIL", "expected error %s", code ? code : "");
        // The error has only the local part of its code.
        if (code && !strncmp(code, "Q{", 2) && strchr(code, '}')) code = strchr(code, '}') + 1;
        if (code && strchr(code, ':')) code = strchr(code, ':') + 1;
        if (!code || !strcmp(code, "*") || !strcmp(code, error->a)) return true;
        return verdict(v, "WRONG_ERROR", "expected %s got %s %s", code, error->a, error->b ? error->b : "");
    }
    if (!strcmp(name, "assert-message")) return check_message(a, s, v);
    if (!strcmp(name, "assert-warning")) return find_line(s->c, "warning") || verdict(v, "FAIL", "there is no warning");
    if (error) return verdict(v, "FAIL", "error %s %s", error->a, error->b ? error->b : "");
    if (!strcmp(name, "assert-result-document")) return check_result_document(a, s, v);
    if (!strcmp(name, "assert-xml")) return check_xml(a, s, v);
    if (!strcmp(name, "assert-string-value")) return check_string_value(a, s, v);
    if (!strcmp(name, "assert-serialization")) return check_serialization(a, s, v);
    if (!strcmp(name, "serialization-matches")) return check_matches(a, s, v);

    char *t = text(a), *expr = NULL;
    if (!strcmp(name, "assert")) expr = without_namespace_axis(t);
    else if (!strcmp(name, "assert-type")) expr = format("$result instance of %s", t);
    else if (!strcmp(name, "assert-eq")) expr = format("$result eq (%s)", t);
    else if (!strcmp(name, "assert-deep-eq")) expr = format("deep-equal($result, (%s))", t);
    else if (!strcmp(name, "assert-count")) expr = format("count($result) eq %s", t);
    else if (!strcmp(name, "assert-empty")) expr = strdup("empty($result)");
    bool ok = expr ? check_expression(a, s, expr, v) : verdict(v, "NOTIMPL", "the assertion %s", name);
    free(expr);
    free(t);
    return ok;
}

static void check_case(XMQNode *tc, OutCase *c, const char *skip, const char *dir, bool any_whitespace, Verdict *v)
{
    v->status = "PASS";
    v->detail[0] = 0;
    if (skip) { verdict(v, "SKIP", "%s", skip); return; }
    if (!c) { verdict(v, "MISSING", "no output"); return; }
    OutLine *l;
    if ((l = find_line(c, "notimpl"))) { verdict(v, "NOTIMPL", "%s", l->a ? l->a : ""); return; }
    if ((l = find_line(c, "crash"))) { verdict(v, "CRASH", "%s", l->a ? l->a : ""); return; }
    Subject s;
    memset(&s, 0, sizeof(s));
    s.c = c;
    s.dir = dir;
    s.any_whitespace = any_whitespace;
    if ((l = find_line(c, "tree"))) s.xml = l->a ? l->a : "";
    if ((l = find_line(c, "text"))) s.text = l->a ? l->a : "";
    s.raw = !s.xml && !s.text;
    XMQNode *result = find_child(tc, "result");
    FOR_ELEMENTS(a, result)
    {
        Verdict av;
        if (!check(a, &s, &av)) { *v = av; break; }
    }
    xp3_result_free(s.tree);
}

// The program ////////////////////////////////////////////////////////////////////////////

typedef enum { ST_PASS, ST_WRONG_ERROR, ST_FAIL, ST_NOTIMPL, ST_CRASH, ST_MISSING, ST_SKIP, ST_NUM } Status;
static const char *status_names[ST_NUM] = { "PASS", "WRONG_ERROR", "FAIL", "NOTIMPL", "CRASH", "MISSING", "SKIP" };

static int status_index(const char *name)
{
    for (int i = 0; i < ST_NUM; i++) if (!strcmp(status_names[i], name)) return i;
    return ST_FAIL;
}

static void print_counts(FILE *f, const char *name, const int *n)
{
    int run = 0;
    for (int i = 0; i < ST_SKIP; i++) run += n[i];
    fprintf(f, "%-42s %5d", name, run);
    for (int i = 0; i < ST_NUM; i++) fprintf(f, " %11d", n[i]);
    fprintf(f, "\n");
}

static FILE *open_for_writing(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) die("cannot write", path);
    return f;
}

int main(int argc, char **argv)
{
    bool jobs = argc == 4 && !strcmp(argv[1], "jobs");
    bool checks = argc == 8 && !strcmp(argv[1], "check");
    if (!jobs && !checks)
    {
        fprintf(stderr, "Usage: xslt30_suite jobs SUITE_DIR JOB_DIR\n"
                        "       xslt30_suite check SUITE_DIR OUT_DIR TEST_SETS KNOWN_FAILURES WHITESPACE RESULTS\n");
        return 2;
    }
    Lines sets = { NULL, 0 }, known = { NULL, 0 }, whitespace = { NULL, 0 };
    FILE *results = NULL, *summary = NULL;
    if (checks)
    {
        sets = read_lines(argv[4]);
        known = read_lines(argv[5]);
        whitespace = read_lines(argv[6]);
        results = open_for_writing(argv[7]);
        char *path = format("%s/summary.txt", argv[3]);
        summary = open_for_writing(path);
        free(path);
        fprintf(summary, "%-42s %5s", "set", "run");
        for (int i = 0; i < ST_NUM; i++) fprintf(summary, " %11s", status_names[i]);
        fprintf(summary, "\n");
    }
    int total[ST_NUM] = { 0 }, required[ST_NUM] = { 0 };
    int num_unexpected = 0, num_sets = 0;
    size_t num_found = 0;

    char *catalog_file = format("%s/catalog.xml", argv[2]);
    XMQDoc *catalog = load_xml(catalog_file);
    FOR_ELEMENTS(ts, xml_dom_root_element(xmq_get_dom(catalog)))
    {
        if (!named(ts, "test-set")) continue;
        const char *set = attr(ts, "name");
        num_sets++;
        char *rel = format("%s/%s", argv[2], attr(ts, "file"));
        char *path = absolute(rel);
        char *dir = dir_of(path);
        XMQDoc *doc = load_xml(path);
        XMQNode *root = xml_dom_root_element(xmq_get_dom(doc));
        char set_reason[256] = "";
        bool set_applies = applies(root, NULL, set_reason, sizeof(set_reason), NULL);
        bool must_pass = in_lines(&sets, set);
        if (must_pass) num_found++;
        else must_pass = in_lines(&sets, "all");

        FILE *job = NULL;
        Output out = { NULL, 0 };
        char *file = format("%s/%s.%s", argv[3], set, jobs ? "job" : "out");
        if (jobs) job = open_for_writing(file);
        else out = read_output(file);
        int count[ST_NUM] = { 0 };
        // A set-wide streaming dependency: the cases that expect that error do not apply.
        size_t next = 0;
        FOR_ELEMENTS(tc, root)
        {
            if (!named(tc, "test-case")) continue;
            XMQNode *result = find_child(tc, "result");
            char reason[256] = "";
            bool ok = applies(root, result, reason, sizeof(reason), NULL);
            if (!set_applies) { ok = false; snprintf(reason, sizeof(reason), "%s", set_reason); }
            if (jobs)
            {
                write_job(job, root, tc, dir, ok, reason);
                continue;
            }
            // The cases are in the same order, unless the engine lost some.
            const char *name = attr(tc, "name");
            OutCase *c = NULL;
            for (size_t i = 0; i < out.n && !c; i++)
            {
                size_t j = (next + i) % out.n;
                if (!strcmp(out.cases[j].name, name)) { c = &out.cases[j]; next = j + 1; }
            }
            OutLine *skip = c ? find_line(c, "skip") : NULL;
            char *key = format("%s %s", set, name);
            Verdict v;
            check_case(tc, c, skip ? skip->a : NULL, dir, in_lines(&whitespace, key), &v);
            int st = status_index(v.status);
            count[st]++;
            total[st]++;
            fprintf(results, "%s %s %s%s%s\n", set, name, v.status, v.detail[0] ? " " : "", v.detail);
            bool listed = in_lines(&known, key);
            bool fine = st == ST_PASS || st == ST_SKIP;
            if (must_pass) required[st]++;
            if (must_pass && listed && fine) printf("UNEXPECTED: %s is listed as a known failure but is %s, remove it from the list\n", key, v.status);
            if (must_pass && !listed && !fine) printf("UNEXPECTED: %s %s %s\n", key, v.status, v.detail);
            if (must_pass && listed == fine) num_unexpected++;
            free(key);
        }
        if (job) fclose(job);
        if (checks) print_counts(summary, set, count);
        free(file);
        xmqFreeDoc(doc);
        free(dir);
        free(path);
        free(rel);
    }
    if (jobs) printf("Wrote the jobs of %d test sets to %s\n", num_sets, argv[3]);
    if (checks)
    {
        print_counts(summary, "total", total);
        fclose(summary);
        fclose(results);
        if (num_found != sets.n && !in_lines(&sets, "all")) die("a test set is not in the catalog, see", argv[4]);
        printf("All %d test sets:  ", num_sets);
        for (int i = 0; i < ST_NUM; i++) printf(" %s %d", status_names[i], total[i]);
        printf("\nThe required sets: ");
        for (int i = 0; i < ST_NUM; i++) printf(" %s %d", status_names[i], required[i]);
        printf(", %d unexpected\n", num_unexpected);
    }
    xmqFreeDoc(catalog);
    free(catalog_file);
    return num_unexpected ? 1 : 0;
}
