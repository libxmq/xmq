/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Run the cases of static.txt and run.txt, which describe their format, with the XSLT 3.0 engine.
   Prints the cases that fail, and with --update the file with the dumps that came out.

     xslt30_static [--update] static.txt|run.txt */

#include"test_filter.h"
#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/xml_dom.h"
#include"parts/xml_xslt30.h"

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifndef XML_XSLT30_MODULE

int main(void)
{
    printf("SKIP: xslt30 static (excluded from the build)\n");
    return 0;
}

#else

#define MAX_MODULES 8

typedef struct
{
    char *name, *body;
} Module;

static Module modules_[MAX_MODULES];
static size_t num_modules_;
static Xslt30StaticParam params_[MAX_MODULES];
static size_t num_params_;
static XmlDom *packages_[MAX_MODULES];
static size_t num_packages_;
static Xp3Resource documents_[MAX_MODULES];
static size_t num_documents_;

/** The document of a body, see static.txt. */
static XmlDom *parse(const char *body, const char *uri)
{
    static const char start[] = "xsl:stylesheet(version=3.0 xmlns:xsl=http://www.w3.org/1999/XSL/Transform "
        "xmlns:xs=http://www.w3.org/2001/XMLSchema xmlns:f=http://f xmlns:e=http://e) {\n";
    size_t n = strlen(body) + sizeof(start) + 8;
    char *text = (char*)malloc(n);
    if (*body == '=') snprintf(text, n, "%s", body + 1);
    else snprintf(text, n, "%s%s\n}", start, body);
    XMQDoc *doc = NULL;
    XmlDom *dom = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) exit(2);
    if (xmqParseBufferWithType(doc, text, NULL, NULL, XMQ_CONTENT_XMQ, XMQ_FLAG_TRIM_NONE) == XMQ_OK)
    {
        dom = xmq_get_dom(doc);
        xmq_set_dom(doc, NULL);
        xml_dom_set_url(dom, uri);
    }
    else fprintf(stderr, "ERROR: %s\n%s\n", text, xmqDocError(doc));
    xmqFreeDoc(doc);
    free(text);
    return dom;
}

static XmlDom *load(void *user_data, const char *uri)
{
    (void)user_data;
    const char *name = strrchr(uri, '/');
    for (size_t i = 0; name && i < num_modules_; i++) if (!strcmp(modules_[i].name, name + 1)) return parse(modules_[i].body, uri);
    return NULL;
}

// The dump ///////////////////////////////////////////////////////////////////////////////

static void dump_name(FILE *f, Xslt30Name n)
{
    if (n.uri) fprintf(f, "{%s}", n.uri);
    fprintf(f, "%s", n.local ? n.local : "");
}

static void dump_parts(FILE *f, const Xslt30Part *parts, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        if (parts[i].expr) fprintf(f, "[expr]");
        else fprintf(f, "[%s]", parts[i].text);
    }
}

static void dump_attrs(FILE *f, const Xslt30Attr *a)
{
    for (; a; a = a->next)
    {
        fprintf(f, " %s=", a->name);
        if (a->num_names)
        {
            for (size_t i = 0; i < a->num_names; i++)
            {
                if (i) fprintf(f, ",");
                dump_name(f, a->names[i]);
            }
        }
        else if (a->parts) dump_parts(f, a->parts, a->num_parts);
        else fprintf(f, "\"%s\"", a->text);
    }
}

static void dump_instr(FILE *f, const Xslt30Instr *i, int depth)
{
    fprintf(f, ">%*s", depth * 2 + 1, "");
    if (i->op == XSLT30_LITERAL_TEXT) fprintf(f, "text");
    else if (i->op == XSLT30_UNKNOWN) fprintf(f, "unknown");
    else if (i->op != XSLT30_LITERAL_ELEMENT) fprintf(f, "xsl:%s", xml_xslt30_element(i->op)->name);
    else
    {
        fprintf(f, "element %s%s", i->prefix, *i->prefix ? ":" : "");
        dump_name(f, i->name);
    }
    dump_attrs(f, i->attrs);
    for (size_t n = 0; n < i->num_namespaces; n++) fprintf(f, " xmlns:%s=%s", i->namespaces[n].prefix, i->namespaces[n].uri);
    if (i->parts)
    {
        fprintf(f, " ");
        dump_parts(f, i->parts, i->num_parts);
    }
    else if (i->text) fprintf(f, " \"%s\"", i->text);
    if (i->parent && (i->op == XSLT30_VARIABLE || i->op == XSLT30_PARAM)) fprintf(f, " slot %zu", i->slot);
    fprintf(f, "\n");
    for (const Xslt30Instr *n = i->first; n; n = n->next) dump_instr(f, n, depth + 1);
}

static void dump(FILE *f, const Xslt30Stylesheet *s)
{
    for (const Xslt30Component *c = s->first; c; c = c->next)
    {
        if (c->decl->op == XSLT30_STYLESHEET) continue;
        fprintf(f, "> precedence %d slots %zu%s\n", c->precedence, c->num_slots, c->overridden ? " overridden" : "");
        dump_instr(f, c->decl, 1);
    }
    for (const Xslt30Merged *m = s->merged; m; m = m->next)
    {
        fprintf(f, "> merged ");
        dump_name(f, m->name);
        dump_attrs(f, m->attrs);
        fprintf(f, "\n");
    }
}

static void on_message(void *user_data, const char *xml, bool terminate)
{
    (void)terminate;
    fprintf((FILE*)user_data, "[%s] ", xml);
}

// The cases //////////////////////////////////////////////////////////////////////////////

/** The modules and packages of the case, fn:transform compiles with them too. */
static Xslt30Settings settings_;

static Xslt30Stylesheet *compile_only(const char *body, Xslt30Error *error)
{
    memset(&settings_, 0, sizeof(settings_));
    settings_.loader = load;
    settings_.static_params = params_;
    settings_.num_static_params = num_params_;
    settings_.packages = packages_;
    settings_.num_packages = num_packages_;
    XmlDom *dom = parse(body, "file:///test/main");
    if (!dom) exit(2);
    Xslt30Stylesheet *s = xml_xslt30_compile(dom, &settings_, error);
    xml_dom_free(dom);
    return s;
}

/** Forget the modules, packages, parameters and documents of the case. */
static void forget(void)
{
    for (size_t i = 0; i < num_packages_; i++) xml_dom_free(packages_[i]);
    num_packages_ = 0;
    for (size_t i = 0; i < num_modules_; i++)
    {
        free(modules_[i].name);
        free(modules_[i].body);
    }
    for (size_t i = 0; i < num_params_; i++)
    {
        free((char*)params_[i].local);
        free((char*)params_[i].select);
    }
    for (size_t i = 0; i < num_documents_; i++)
    {
        free((char*)documents_[i].uri);
        free((char*)documents_[i].file);
    }
    num_modules_ = num_params_ = num_documents_ = 0;
}

static Xslt30Stylesheet *compile(const char *body, Xslt30Error *error)
{
    Xslt30Stylesheet *s = compile_only(body, error);
    forget();
    return s;
}

static void write_error(FILE *f, const Xslt30Error *error)
{
    fprintf(f, "%s", error->not_implemented ? "not implemented" : error->code);
}

/** The result of the stylesheet for the document of the last source line as text on one line:
    the messages in [], then the result, or the error code. */
static char *run(const char *body, const char *source)
{
    char *out = NULL;
    size_t size = 0;
    FILE *f = open_memstream(&out, &size);
    Xslt30Error error;
    Xslt30Stylesheet *s = compile_only(body, &error);
    XmlDom *dom = source ? parse(source, "file:///test/source") : NULL;
    Xslt30Start start;
    memset(&start, 0, sizeof(start));
    start.source = dom ? xml_dom_document(dom) : NULL;
    if (!dom)
    {
        start.template_uri = "http://www.w3.org/1999/XSL/Transform";
        start.template_name = "initial-template";
    }
    start.on_message = on_message;
    start.user_data = f;
    start.assertions = true;
    start.compile = &settings_;
    start.xpath.resources = documents_;
    start.xpath.num_resources = num_documents_;
    Xslt30Run *r = s ? xml_xslt30_run(s, &start, &error) : NULL;
    if (!r) write_error(f, &error);
    // The results of xsl:result-document come after the principal one, with their uri.
    for (const Xslt30Result *d = r ? xml_xslt30_results(r) : NULL; d; d = d->next)
    {
        if (d != xml_xslt30_results(r)) fprintf(f, " {%s}", d->uri);
        char *text = xml_xslt30_serialize(r, d, &error);
        if (!text) write_error(f, &error);
        for (const char *p = text ? text : ""; *p; p++)
        {
            if (*p == '\n') fputs("\\n", f);
            else fputc(*p, f);
        }
        free(text);
    }
    if (r) xml_xslt30_run_free(r);
    xml_xslt30_free(s);
    forget();
    if (dom) xml_dom_free(dom);
    fclose(f);
    return out;
}

/** The bytes of the text in the encoding, as hex. */
static char *encode(const char *text, const char *encoding)
{
    size_t len = 0;
    char *bytes = xml_xslt30_encode(text, encoding, &len);
    char *hex = (char*)calloc(1, 2 * len + 1);
    for (size_t i = 0; i < len; i++) snprintf(hex + 2 * i, 3, "%02x", (unsigned char)bytes[i]);
    free(bytes);
    return hex;
}

int main(int argc, char **argv)
{
    bool update = argc > 2 && !strcmp(argv[1], "--update");
    FILE *in = argc > 1 ? fopen(argv[argc-1], "r") : NULL;
    if (!in)
    {
        fprintf(stderr, "Usage: xslt30_static [--update] static.txt\n");
        return 2;
    }
    char *line = NULL, *expected = NULL, *got = NULL, *name = NULL, *source = NULL;
    size_t cap = 0, expected_size = 0, got_size = 0, passed = 0, failed = 0, skipped = 0;
    FILE *want = NULL;
    for (;;)
    {
        ssize_t len = getline(&line, &cap, in);
        if (want && (len <= 0 || *line != '>'))
        {
            // The end of a dump.
            fclose(want);
            want = NULL;
            if (!strcmp(expected, got)) passed++;
            else
            {
                failed++;
                if (!update) printf("ERROR: dump %s, expected:\n%sgot:\n%s", name, expected, got);
            }
            if (update) printf("%s", got);
            free(expected);
            free(got);
            free(name);
            expected = got = name = NULL;
        }
        if (len <= 0) break;
        if (*line == '>')
        {
            if (want) fputs(line, want);
            continue;
        }
        if (update) printf("%s", line);
        if (line[len-1] == '\n') line[len-1] = 0;
        char *f[4] = { line, NULL, NULL, NULL };
        for (int i = 1; i < 4 && f[i-1]; i++)
        {
            f[i] = strchr(f[i-1], '\t');
            if (f[i]) *f[i]++ = 0;
        }
        if (!*line || *line == '#') continue;
        if (!strcmp(f[0], "module") && f[2] && num_modules_ < MAX_MODULES)
        {
            modules_[num_modules_].name = strdup(f[1]);
            modules_[num_modules_++].body = strdup(f[2]);
        }
        else if (!strcmp(f[0], "package") && f[2] && num_packages_ < MAX_MODULES)
        {
            char uri[256];
            snprintf(uri, sizeof(uri), "file:///test/%s", f[1]);
            packages_[num_packages_] = parse(f[2], uri);
            if (!packages_[num_packages_++]) exit(2);
        }
        else if (!strcmp(f[0], "param") && f[2] && num_params_ < MAX_MODULES)
        {
            params_[num_params_].local = strdup(f[1]);
            params_[num_params_++].select = strdup(f[2]);
        }
        else if (!strcmp(f[0], "document") && f[2] && num_documents_ < MAX_MODULES)
        {
            size_t n = strlen(f[1]) + 20;
            char *uri = (char*)malloc(n);
            snprintf(uri, n, "file:///test/%s", f[1]);
            documents_[num_documents_].uri = uri;
            documents_[num_documents_++].file = strdup(f[2]);
        }
        else if (!strcmp(f[0], "encode") && f[3])
        {
            char *s = encode(f[3], f[1]);
            if (!strcmp(s, f[2])) passed++;
            else
            {
                failed++;
                printf("ERROR: encode %s\nexpected %s\ngot      %s\n", f[1], f[2], s);
            }
            free(s);
        }
        else if (!update && f[1] && (!strcmp(f[0], "case") || !strcmp(f[0], "run") || !strcmp(f[0], "dump")) && !test_selected(f[1]))
        {
            // Not selected by FILTER. Its modules, packages, parameters and documents are not for the next case.
            forget();
            skipped++;
        }
        else if (!strcmp(f[0], "case") && f[3])
        {
            Xslt30Error error;
            Xslt30Stylesheet *s = compile(f[3], &error);
            const char *code = s ? "ok" : error.code;
            if (!strcmp(code, f[2])) passed++;
            else
            {
                failed++;
                if (!update) printf("ERROR: %s, expected %s got %s %s:%d %s\n", f[1], f[2], code, error.uri, error.line, error.message);
            }
            xml_xslt30_free(s);
        }
        else if (!strcmp(f[0], "source") && f[1])
        {
            free(source);
            source = strcmp(f[1], "none") ? strdup(f[1]) : NULL;
        }
        else if (!strcmp(f[0], "run") && f[3])
        {
            char *s = run(f[3], source);
            if (!strcmp(s, f[2])) passed++;
            else
            {
                failed++;
                if (!update) printf("ERROR: %s\nexpected %s\ngot      %s\n", f[1], f[2], s);
            }
            free(s);
        }
        else if (!strcmp(f[0], "dump") && f[2])
        {
            Xslt30Error error;
            Xslt30Stylesheet *s = compile(f[2], &error);
            FILE *g = open_memstream(&got, &got_size);
            if (s) dump(g, s);
            else fprintf(g, "> %s %s\n", error.code, error.message);
            fclose(g);
            xml_xslt30_free(s);
            name = strdup(f[1]);
            want = open_memstream(&expected, &expected_size);
        }
        else
        {
            fprintf(stderr, "ERROR: cannot read the line %s\n", line);
            return 2;
        }
    }
    free(line);
    free(source);
    fclose(in);
    if (update) return 0;
    test_write_counts((long)passed, (long)failed, (long)skipped);
    if (failed) printf("XSLT 3.0 cases of %s passed: %zu failed: %zu\n", argv[argc-1], passed, failed);
    else if (!getenv("XMQ_TEST_COUNTS")) printf("OK: xslt30 %s (%zu)\n", strrchr(argv[argc-1], '/') ? strrchr(argv[argc-1], '/') + 1 : argv[argc-1], passed);
    return failed ? 1 : 0;
}

#endif
