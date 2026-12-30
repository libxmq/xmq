/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Run the jobs of the W3C XSLT 3.0 test suite with libxmq, see xslt30_suite.c for the job
   files and the output files.

     xslt30_run JOB_DIR OUT_DIR [SET...]

   Each case runs in its own process with a time limit, so a crash or a hang is one line
   of the output and the other cases go on.

   A stylesheet with version 1.0 or 1.1 is run with the XSLT 1.0 engine through the public api,
   the ways to start a transform that XSLT 1.0 does not have are notimpl. The others are run
   with the XSLT 3.0 engine (xml_xslt30.h). */

#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/xml_dom.h"
#include"parts/xml_parser.h"
#include"parts/xml_xpath31.h"
#include"parts/xml_xslt30.h"

#include<dirent.h>
#include<poll.h>
#include<signal.h>
#include<stdbool.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<sys/wait.h>
#include<time.h>
#include<unistd.h>

#define TIMEOUT_MS 60000
#define MAX_FIELDS 4
// A case that writes more than this is stopped.
#define MAX_OUTPUT (256u << 20)

typedef struct
{
    char *f[MAX_FIELDS]; // The keyword and the fields, NULL when there are fewer.
} Line;

typedef struct
{
    Line *lines;
    size_t n, cap;
} Job;

/** Used by the library instead of the function of the C library: the current time is XSLT30_NOW when
    it is set, since the suite has cases that expect a date to be in the future. */
time_t time(time_t *t)
{
    const char *fixed = getenv("XSLT30_NOW");
    struct timespec now = { 0, 0 };
    if (fixed) now.tv_sec = (time_t)atoll(fixed);
    else clock_gettime(CLOCK_REALTIME, &now);
    if (t) *t = now.tv_sec;
    return now.tv_sec;
}

static void unescape(char *s)
{
    char *to = s;
    for (; *s; s++)
    {
        if (*s == '\\' && s[1])
        {
            s++;
            *to++ = *s == 'n' ? '\n' : *s == 'r' ? '\r' : *s == 't' ? '\t' : *s;
        }
        else *to++ = *s;
    }
    *to = 0;
}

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

static void out_line(FILE *f, const char *key, const char *a, const char *b)
{
    fputs(key, f);
    if (a) write_field(f, a);
    if (b) write_field(f, b);
    fputc('\n', f);
}

/** The first field of the first line with the keyword, or NULL. */
static const char *first(const Job *j, const char *key)
{
    for (size_t i = 0; i < j->n; i++) if (!strcmp(j->lines[i].f[0], key)) return j->lines[i].f[1] ? j->lines[i].f[1] : "";
    return NULL;
}

// The engine /////////////////////////////////////////////////////////////////////////////

typedef struct
{
    FILE *out;
    bool compiling;
    char error[1024]; // The first message of the compilation.
} Messages;

static void on_message(void *user_data, const char *message)
{
    Messages *m = (Messages*)user_data;
    if (m->compiling)
    {
        if (!m->error[0]) snprintf(m->error, sizeof(m->error), "%s", message);
        return;
    }
    // The api gives the text of a message, written as xml.
    size_t n = strlen(message);
    char *xml = (char*)malloc(n * 5 + 1), *p = xml;
    for (const char *s = message; *s; s++)
    {
        if (*s == '<') p += sprintf(p, "&lt;");
        else if (*s == '&') p += sprintf(p, "&amp;");
        else *p++ = *s;
    }
    *p = 0;
    out_line(m->out, "message", xml, NULL);
    free(xml);
}

/** The document node as xml without a declaration. */
static char *tree_as_xml(XMQDoc *doc)
{
    Xp3Error err;
    Xp3Result *r = xp3_evaluate("serialize(., map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() })",
                                xml_dom_document(xmq_get_dom(doc)), NULL, &err);
    char *s = strdup(r ? xp3_result_string(r, 0) : err.message);
    xp3_result_free(r);
    return s;
}

/** Split Q{uri}local, the uri is NULL for other names. */
static const char *split_name(char *name, const char **uri)
{
    char *close = strncmp(name, "Q{", 2) ? NULL : strchr(name, '}');
    *uri = close ? name + 2 : NULL;
    if (!close) return name;
    *close = 0;
    return close + 1;
}

static void on_message30(void *user_data, const char *xml, bool terminate)
{
    (void)terminate;
    out_line((FILE*)user_data, "message", xml, NULL);
}

static void on_warning30(void *user_data, const char *text)
{
    out_line((FILE*)user_data, "warning", text, NULL);
}

static void write_error30(FILE *out, const Xslt30Error *error)
{
    char msg[1200];
    if (error->not_implemented)
    {
        out_line(out, "notimpl", error->message, NULL);
        return;
    }
    snprintf(msg, sizeof(msg), "%s:%d: %s", error->uri, error->line, error->message);
    out_line(out, "error", error->code, msg);
}

static void write_items(Xslt30Run *r, FILE *out)
{
    const Xp3Value *v = xml_xslt30_result(r);
    Xp3Ctx *c = xml_xslt30_ctx(r);
    Xp3Error e;
    for (size_t i = 0; i < xp3_value_size(v); i++)
    {
        XMQNode *n = xp3_value_node(v, i);
        const char *type = xp3_value_type(v, i);
        char *s;
        if (n && (xml_node_kind(n) == XML_DOM_ATTRIBUTE || xml_node_kind(n) == XML_DOM_NAMESPACE))
        {
            type = "attribute";
            s = xml_node_string_value(n);
        }
        else if (n)
        {
            Xp3Value *one = xp3_value_new(c);
            xp3_value_add_item(c, one, v, i);
            type = xml_node_kind(n) == XML_DOM_DOCUMENT ? "document" : "node";
            s = xp3_value_serialize(c, one, "map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() }", &e);
        }
        else if (strchr(type, '('))
        {
            type = "function";
            s = NULL;
        }
        else if (!strcmp(type, "xs:QName"))
        {
            const char *uri, *local;
            xp3_value_qname(v, i, &uri, &local);
            s = (char*)malloc(strlen(uri ? uri : "") + strlen(local) + 4);
            sprintf(s, "Q{%s}%s", uri ? uri : "", local);
        }
        else s = xp3_value_string(c, v, i, &e);
        out_line(out, "item", type, s ? s : "");
        free(s);
    }
}

/** Parse a text as xml, NULL when an error was written. The api does not read a text as xml when its
    outermost element is html. */
static XMQDoc *parse_xml(const char *text, size_t n, const char *url, FILE *out)
{
    XMQDoc *doc = NULL;
    XmlParseSettings ps;
    XmlParseError pe;
    xml_parse_settings_default(&ps);
    memset(&pe, 0, sizeof(pe));
    XmlDom *dom = text ? xml_parse_buffer(text, text + n, &ps, &pe) : NULL;
    if (!dom || xmqNewDoc(&doc) != XMQ_OK)
    {
        out_line(out, "error", "NONE", pe.short_message ? pe.short_message : "the file cannot be read");
        return NULL;
    }
    xmq_set_dom(doc, dom);
    xml_dom_set_url(dom, url);
    return doc;
}

static XMQDoc *read_xml(const char *path, FILE *out)
{
    FILE *f = fopen(path, "rb");
    char *buf = NULL;
    size_t n = 0, cap = 0;
    while (f && !feof(f) && !ferror(f))
    {
        if (n + 65536 > cap) buf = (char*)realloc(buf, cap = 2 * cap + 65536);
        n += fread(buf + n, 1, 65536, f);
    }
    if (f) fclose(f);
    XMQDoc *doc = parse_xml(buf, n, path, out);
    free(buf);
    return doc;
}

/** The result as xml, or the message when it cannot be written so. */
static char *tree30(Xslt30Run *r, const Xp3Value *v)
{
    Xp3Error e;
    char *text = xp3_value_serialize(xml_xslt30_ctx(r), v, "map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() }", &e);
    return text ? text : strdup(e.message);
}

/** Run a job with a stylesheet of version 2.0 or 3.0. The process ends after it, so nothing is
    freed, except when the memory is checked. */
static void run30(const Job *j, XMQDoc *xsl, XMQDoc *source, FILE *out)
{
    size_t n = j->n + 1;
    Xslt30Settings settings;
    Xslt30Start start;
    memset(&settings, 0, sizeof(settings));
    memset(&start, 0, sizeof(start));
    Xslt30StaticParam *statics = (Xslt30StaticParam*)calloc(n, sizeof(Xslt30StaticParam));
    Xslt30Param *params = (Xslt30Param*)calloc(n, sizeof(Xslt30Param)), *tparams = (Xslt30Param*)calloc(n, sizeof(Xslt30Param));
    const char **args = (const char**)calloc(n, sizeof(char*));
    Xp3Resource *resources = (Xp3Resource*)calloc(n, sizeof(Xp3Resource)), *items = (Xp3Resource*)calloc(n, sizeof(Xp3Resource));
    Xp3Collection *collections = (Xp3Collection*)calloc(n, sizeof(Xp3Collection));
    XmlXPathNamespace *namespaces = (XmlXPathNamespace*)calloc(n, sizeof(XmlXPathNamespace));
    XmlDom **packages = (XmlDom**)calloc(n, sizeof(XmlDom*));
    size_t num_items = 0;
    settings.packages = packages;
    Xp3Settings *x = &start.xpath;
    x->base_uri = first(j, "base");
    settings.static_params = statics;
    start.params = params;
    start.template_params = tparams;
    start.args = args;
    x->resources = resources;
    x->collections = collections;
    x->namespaces = namespaces;
    for (size_t i = 0; i < j->n; i++)
    {
        char **f = j->lines[i].f;
        const char *key = f[0];
        if (!f[1]) continue;
        if (!strcmp(key, "static") && f[2])
        {
            Xslt30StaticParam *p = &statics[settings.num_static_params++];
            p->local = split_name(f[1], &p->uri);
            p->select = f[2];
        }
        else if (!strcmp(key, "param") && f[2])
        {
            Xslt30Param *p = &params[start.num_params++];
            p->local = split_name(f[1], &p->uri);
            p->select = f[2];
        }
        else if ((!strcmp(key, "tparam") || !strcmp(key, "ttunnel")) && f[2])
        {
            Xslt30Param *p = &tparams[start.num_template_params++];
            p->local = split_name(f[1], &p->uri);
            p->select = f[2];
            p->tunnel = key[1] == 't';
        }
        else if (!strcmp(key, "arg")) args[start.num_args++] = f[1];
        else if (!strcmp(key, "package"))
        {
            XMQDoc *p = read_xml(f[1], out);
            if (!p) return;
            packages[settings.num_packages++] = xmq_get_dom(p);
        }
        else if (!strcmp(key, "template")) start.template_name = split_name(f[1], &start.template_uri);
        else if (!strcmp(key, "mode")) start.mode = split_name(f[1], &start.mode_uri);
        else if (!strcmp(key, "function")) start.function = split_name(f[1], &start.function_uri);
        else if (!strcmp(key, "ns") && f[2])
        {
            namespaces[x->num_namespaces].prefix = f[1];
            namespaces[x->num_namespaces++].uri = f[2];
        }
        else if ((!strcmp(key, "document") || !strcmp(key, "resource")) && f[2])
        {
            resources[x->num_resources].uri = f[1];
            resources[x->num_resources++].file = f[2];
        }
        else if (!strcmp(key, "collection"))
        {
            collections[x->num_collections].uri = f[1];
            collections[x->num_collections++].items = &items[num_items];
        }
        else if (!strcmp(key, "item") && f[2])
        {
            items[num_items].uri = f[1];
            items[num_items++].file = f[2];
            collections[x->num_collections - 1].num_items++;
        }
    }
    const char *output = first(j, "output");
    start.base_output_uri = !output || !strcmp(output, "#absent") ? NULL : output;
    start.select = first(j, "select");
    start.match_select = first(j, "match");
    start.raw = first(j, "raw") != NULL;
    start.assertions = first(j, "assertions") != NULL;
    start.on_message = on_message30;
    start.on_warning = on_warning30;
    start.user_data = out;
    start.compile = &settings;
    if (source) start.source = xml_dom_document(xmq_get_dom(source));

    Xslt30Error error;
    Xslt30Stylesheet *s = xml_xslt30_compile(xmq_get_dom(xsl), &settings, &error);
    Xslt30Run *r = s ? xml_xslt30_run(s, &start, &error) : NULL;
    if (!r) write_error30(out, &error);
    else if (start.raw) write_items(r, out);
    else if (first(j, "serialize"))
    {
        char *text = xml_xslt30_serialize(r, xml_xslt30_results(r), &error);
        if (text) out_line(out, "text", text, NULL);
        else write_error30(out, &error);
        free(text);
    }
    else
    {
        char *text = tree30(r, xml_xslt30_result(r));
        out_line(out, "tree", text, NULL);
        free(text);
    }
    for (const Xslt30Result *d = r ? xml_xslt30_results(r)->next : NULL; d; d = d->next)
    {
        bool is_text = first(j, "serialize-docs") != NULL;
        char *text = is_text ? xml_xslt30_serialize(r, d, &error) : tree30(r, d->value);
        if (text) out_line(out, is_text ? "doctext" : "doc", d->uri, text);
        else write_error30(out, &error);
        free(text);
    }
    xml_xslt30_run_free(r);
    xml_xslt30_free(s);
    free(statics);
    free(params);
    free(tparams);
    free(args);
    free(resources);
    free(items);
    free(collections);
    free(namespaces);
}

/** The stylesheet that the xml-stylesheet instruction of the source names. */
static XMQDoc *embedded_stylesheet(XMQDoc *source, FILE *out)
{
    static const char find[] = "(//processing-instruction('xml-stylesheet') ! parse-xml('<a ' || . || '/>')/a[not(@alternate = 'yes')]/@href) ! "
                               "(if (starts-with(., '#')) then string(.) else string(resolve-uri(., base-uri($d))))";
    Xp3Variable d = { NULL, "d", NULL, xml_dom_document(xmq_get_dom(source)) };
    Xp3Settings settings;
    memset(&settings, 0, sizeof(settings));
    settings.variables = &d;
    settings.num_variables = 1;
    Xp3Error e;
    Xp3Result *r = xp3_evaluate(find, d.node, &settings, &e);
    if (!r || xp3_result_size(r) != 1)
    {
        out_line(out, "notimpl", r ? "several embedded stylesheets" : e.message, NULL);
        return NULL;
    }
    const char *href = xp3_result_string(r, 0);
    if (!href) return NULL;
    if (*href != '#') return read_xml(strncmp(href, "file://", 7) ? href : href + 7, out);
    Xp3Variable vars[2] = { d, { NULL, "id", href + 1, NULL } };
    char id[300];
    snprintf(id, sizeof(id), "'%.250s'", href + 1);
    vars[1].select = id;
    settings.variables = vars;
    settings.num_variables = 2;
    r = xp3_evaluate("//*[@id = $id or @xml:id = $id]", d.node, &settings, &e);
    XMQNode *n = r && xp3_result_size(r) == 1 ? xp3_result_node(r, 0) : NULL;
    XMQDoc *doc = NULL;
    if (!n || xmqNewDoc(&doc) != XMQ_OK)
    {
        out_line(out, "notimpl", "the embedded stylesheet was not found", NULL);
        return NULL;
    }
    XmlDom *dom = xmq_get_dom(doc);
    xml_dom_set_url(dom, xml_dom_url(xmq_get_dom(source)));
    XMQNode *copy = xml_node_copy(dom, n, true);
    xml_node_append_child(xml_dom_document(dom), copy);
    xml_node_reconcile_ns(copy);
    return doc;
}

/** Run the job in this process. */
static void run_job(const Job *j, FILE *out)
{
    static const char *unsupported[] =
    {
        "package", "static", "select", "template", "mode", "function", "raw", "collection", NULL
    };
    const char *stylesheet = first(j, "stylesheet"), *path = first(j, "source"), *text = first(j, "sourcetext"), *base = first(j, "base");
    XMQDoc *xsl = NULL, *doc = NULL;
    if (path && !(doc = read_xml(path, out))) return;
    if (text)
    {
        char url[4096];
        snprintf(url, sizeof(url), "%sinline.xml", base ? base : "");
        if (!(doc = parse_xml(text, strlen(text), url, out))) return;
    }
    xsl = stylesheet ? read_xml(stylesheet, out) : doc ? embedded_stylesheet(doc, out) : NULL;
    if (!xsl) return;
    XMQNode *root = xml_dom_root_element(xmq_get_dom(xsl));
    XMQAttr *a = root ? xml_node_get_attr(root, "version", NULL) : NULL;
    if (root && !a) a = xml_node_get_attr(root, "version", "http://www.w3.org/1999/XSL/Transform");
    char *version = a ? xml_node_string_value(xml_attr_node(a)) : NULL;
    bool is_old = version && !strncmp(version, "1.", 2);
    free(version);
    if (!is_old)
    {
        run30(j, xsl, doc, out);
        return;
    }
    for (size_t i = 0; unsupported[i]; i++)
    {
        if (!first(j, unsupported[i])) continue;
        out_line(out, "notimpl", unsupported[i], NULL);
        return;
    }
    if (!doc)
    {
        out_line(out, "notimpl", "no source document", NULL);
        return;
    }

    Messages m = { out, true, "" };
    XMQXsltSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.message_callback = on_message;
    settings.message_user_data = &m;
    XMQXslt *xslt = NULL;
    if (xmqCompileXslt(xsl, &settings, &xslt) != XMQ_OK)
    {
        out_line(out, "error", "NONE", m.error);
        return;
    }
    m.compiling = false;
    for (size_t i = 0; i < j->n; i++)
    {
        const char *const *f = (const char *const*)j->lines[i].f;
        if (!strcmp(f[0], "param") && f[1] && f[2]) xmqSetXsltParam(xslt, strncmp(f[1], "Q{}", 3) ? f[1] : f[1] + 3, f[2], true);
    }
    XMQDoc *result = NULL;
    if (xmqTransform(xslt, doc, &result) != XMQ_OK)
    {
        out_line(out, "error", "NONE", xmqDocError(doc));
        return;
    }
    if (first(j, "serialize"))
    {
        size_t len = 0;
        char *s = xmqSaveXsltResult(xslt, result, &len);
        out_line(out, "text", s ? s : "", NULL);
        free(s);
    }
    else
    {
        char *s = tree_as_xml(result);
        out_line(out, "tree", s, NULL);
        free(s);
    }
    // The process ends now, nothing more is freed.
}

// Running ////////////////////////////////////////////////////////////////////////////////

static long long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/** Run the job in a child and copy what it wrote to out when it ended well. */
static void run_guarded(const Job *j, FILE *out)
{
    int fds[2];
    fflush(out);
    if (pipe(fds)) { perror("xslt30_run: pipe"); exit(2); }
    pid_t pid = fork();
    if (pid < 0) { perror("xslt30_run: fork"); exit(2); }
    if (pid == 0)
    {
        close(fds[0]);
        FILE *f = fdopen(fds[1], "w");
        run_job(j, f);
        fflush(f);
        _exit(0);
    }
    close(fds[1]);
    char *buf = NULL;
    size_t n = 0, cap = 0;
    const char *stopped = NULL;
    long long deadline = now_ms() + TIMEOUT_MS;
    for (;;)
    {
        long long left = deadline - now_ms();
        struct pollfd p = { fds[0], POLLIN, 0 };
        if (left <= 0 || poll(&p, 1, (int)left) == 0) { stopped = "timeout"; break; }
        if (n + 65536 > cap) buf = (char*)realloc(buf, cap = cap ? cap * 2 : 65536 * 2);
        ssize_t got = read(fds[0], buf + n, 65536);
        if (got <= 0) break;
        n += (size_t)got;
        if (n > MAX_OUTPUT) { stopped = "too much output"; break; }
    }
    if (stopped) kill(pid, SIGKILL);
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    if (stopped) out_line(out, "crash", stopped, NULL);
    else if (WIFSIGNALED(status)) out_line(out, "crash", strsignal(WTERMSIG(status)), NULL);
    else if (WEXITSTATUS(status) != 0) out_line(out, "crash", "exit", NULL);
    else fwrite(buf, 1, n, out);
    free(buf);
}

static void free_job(Job *j)
{
    for (size_t i = 0; i < j->n; i++) free(j->lines[i].f[0]);
    j->n = 0;
}

static void run_set(const char *job_dir, const char *out_dir, const char *set)
{
    char path[4096];
    snprintf(path, sizeof(path), "%s/%s.job", job_dir, set);
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); exit(2); }
    snprintf(path, sizeof(path), "%s/%s.out", out_dir, set);
    FILE *out = fopen(path, "w");
    if (!out) { perror(path); exit(2); }

    Job job = { NULL, 0, 0 };
    char *line = NULL;
    size_t cap = 0;
    ssize_t len;
    while ((len = getline(&line, &cap, in)) > 0)
    {
        if (!strncmp(line, "case\t", 5) || !strncmp(line, "skip\t", 5))
        {
            fputs(line, out);
            continue;
        }
        if (!strcmp(line, "end\n"))
        {
            if (job.n > 0) run_guarded(&job, out);
            free_job(&job);
            fputs(line, out);
            continue;
        }
        if (line[len-1] == '\n') line[len-1] = 0;
        if (job.n == job.cap) job.lines = (Line*)realloc(job.lines, (job.cap = job.cap ? job.cap * 2 : 32) * sizeof(Line));
        Line *l = &job.lines[job.n++];
        memset(l, 0, sizeof(*l));
        char *p = strdup(line);
        for (int i = 0; i < MAX_FIELDS && p; i++)
        {
            char *tab = strchr(p, '\t');
            if (tab) *tab = 0;
            l->f[i] = p;
            unescape(p);
            p = tab ? tab + 1 : NULL;
        }
    }
    free(line);
    free(job.lines);
    fclose(in);
    fclose(out);
}

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        fprintf(stderr, "Usage: xslt30_run JOB_DIR OUT_DIR [SET...]\n");
        return 2;
    }
    for (int i = 3; i < argc; i++) run_set(argv[1], argv[2], argv[i]);
    if (argc > 3) return 0;
    DIR *d = opendir(argv[1]);
    if (!d) { perror(argv[1]); return 2; }
    for (struct dirent *e = readdir(d); e; e = readdir(d))
    {
        size_t n = strlen(e->d_name);
        if (n < 5 || strcmp(e->d_name + n - 4, ".job")) continue;
        e->d_name[n - 4] = 0;
        run_set(argv[1], argv[2], e->d_name);
    }
    closedir(d);
    return 0;
}
