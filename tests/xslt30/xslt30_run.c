/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Run the jobs of the W3C XSLT 3.0 test suite with libxmq, see xslt30_suite.c for the job
   files and the output files.

     xslt30_run JOB_DIR OUT_DIR [SET...]

   Each case runs in its own process with a time limit, so a crash or a hang is one line
   of the output and the other cases go on.

   The XSLT 3.0 engine (xml_xslt30.h) can only compile a stylesheet yet, so a static error is
   written, and a stylesheet without one is notimpl. A stylesheet with version 1.0 or 1.1 is
   run with the XSLT 1.0 engine through the public api, the ways to start a transform that
   XSLT 1.0 does not have are notimpl. */

#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/xml_dom.h"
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

#define TIMEOUT_MS 20000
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

/** Compile a stylesheet of version 2.0 or 3.0. */
static void compile30(const Job *j, XMQDoc *xsl, FILE *out)
{
    Xslt30Settings settings;
    memset(&settings, 0, sizeof(settings));
    Xslt30StaticParam *params = (Xslt30StaticParam*)calloc(j->n + 1, sizeof(Xslt30StaticParam));
    for (size_t i = 0; i < j->n; i++)
    {
        char **f = j->lines[i].f;
        if (strcmp(f[0], "static") || !f[1] || !f[2]) continue;
        Xslt30StaticParam *p = &params[settings.num_static_params++];
        p->local = f[1];
        p->select = f[2];
        char *close = strncmp(f[1], "Q{", 2) ? NULL : strchr(f[1], '}');
        if (!close) continue;
        *close = 0;
        p->uri = f[1] + 2;
        p->local = close + 1;
    }
    settings.static_params = params;
    // The relative uris of the stylesheet are resolved with its path.
    xml_dom_set_url(xmq_get_dom(xsl), first(j, "stylesheet"));
    Xslt30Error error;
    Xslt30Stylesheet *s = xml_xslt30_compile(xmq_get_dom(xsl), &settings, &error);
    if (s) out_line(out, "notimpl", "run", NULL);
    else if (error.not_implemented) out_line(out, "notimpl", error.message, NULL);
    else
    {
        char msg[1200];
        snprintf(msg, sizeof(msg), "%s:%d: %s", error.uri, error.line, error.message);
        out_line(out, "error", error.code, msg);
    }
    xml_xslt30_free(s);
    free(params);
}

/** Run the job in this process. */
static void run_job(const Job *j, FILE *out)
{
    static const char *unsupported[] =
    {
        "embedded", "package", "static", "select", "template", "mode", "function", "raw", "collection", NULL
    };
    const char *stylesheet = first(j, "stylesheet");
    XMQDoc *xsl = NULL, *doc = NULL;
    if (xmqNewDoc(&xsl) != XMQ_OK || xmqNewDoc(&doc) != XMQ_OK) return;
    if (stylesheet)
    {
        if (xmqParseFileWithType(xsl, stylesheet, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) != XMQ_OK)
        {
            out_line(out, "error", "NONE", xmqDocError(xsl));
            return;
        }
        XMQNode *root = xml_dom_root_element(xmq_get_dom(xsl));
        XMQAttr *a = root ? xml_node_get_attr(root, "version", NULL) : NULL;
        if (root && !a) a = xml_node_get_attr(root, "version", "http://www.w3.org/1999/XSL/Transform");
        char *version = a ? xml_node_string_value(xml_attr_node(a)) : NULL;
        if (!version || strncmp(version, "1.", 2))
        {
            compile30(j, xsl, out);
            return;
        }
        free(version);
    }
    for (size_t i = 0; unsupported[i]; i++)
    {
        if (!first(j, unsupported[i])) continue;
        out_line(out, "notimpl", unsupported[i], NULL);
        return;
    }
    const char *source = first(j, "source"), *text = first(j, "sourcetext");
    if (!source && !text)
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
    XMQStatus ok = source ? xmqParseFileWithType(doc, source, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE)
                          : xmqParseBufferWithType(doc, text, NULL, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE);
    if (ok != XMQ_OK)
    {
        out_line(out, "error", "NONE", xmqDocError(doc));
        return;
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
