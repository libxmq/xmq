/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* What the first part of the XSLT 3.0 compiler makes of stylesheets as text, to be compared with that of
   ModuleText.java by tests/test_xslt30_module.sh.

     module_text LIST OUT

   The lines of the list are
     T        the table of the elements and the functions of XSLT
     V        the versions of packages
     F FILE   the stylesheets in FILE, see static.txt for its format
     P FILE   a package that the following stylesheets can use
     S FILE   a stylesheet

   For every stylesheet the output has the error, or the packages, the declarations with their precedence and
   the elements in them after the whitespace, use-when and the shadow attributes, each with its static context
   when it is not that of its parent. The values of the attributes are also read as names, value templates,
   versions, types and patterns.

   A line is the stylesheet, a key and the text, a long line ends with its length and a hash, and a declaration
   of another module than the principal one is only a hash. Set MODULE_TEXT_FULL to see all. */

#define main xslt30_static_main
#include"xslt30_static.c"
#undef main

#include<stdint.h>

#ifndef XML_XSLT30_MODULE

int main(void)
{
    return 0;
}

#else

static FILE *file_out, *out;
static char *line_text;
static size_t line_size;
static const char *sheet_;

static void begin_line(const char *key, int number)
{
    out = open_memstream(&line_text, &line_size);
    if (number < 0) fprintf(out, "%s %s ", sheet_, key);
    else fprintf(out, "%s %s%d ", sheet_, key, number);
}

static uint64_t hash(const char *s, size_t n)
{
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211ULL;
    return h;
}

static void end_line(void)
{
    fclose(out);
    size_t keep = line_size;
    if (line_size > 1000 && !getenv("MODULE_TEXT_FULL"))
    {
        keep = 600;
        while ((line_text[keep] & 0xc0) == 0x80) keep--;
    }
    fwrite(line_text, 1, keep, file_out);
    if (keep < line_size) fprintf(file_out, "#%zu:%016llx", line_size, (unsigned long long)hash(line_text + keep, line_size - keep));
    fputc('\n', file_out);
    free(line_text);
}

static void write_text(const char *s)
{
    if (!s)
    {
        fprintf(out, "-");
        return;
    }
    fputc('"', out);
    for (; *s; s++)
    {
        if (*s == '\n') fprintf(out, "\\n");
        else if (*s == '\r') fprintf(out, "\\r");
        else if (*s == '\t') fprintf(out, "\\t");
        else if (*s == '\\') fprintf(out, "\\\\");
        else fputc(*s, out);
    }
    fputc('"', out);
}

static void write_the_error(const Xslt30Error *e)
{
    fprintf(out, "error %s%s %s:%d ", e->code, e->not_implemented ? "not implemented" : "", e->uri, e->line);
    write_text(e->message);
    if (e->info) fprintf(out, " info");
}

static void write_name(Xslt30Name n)
{
    if (n.uri) fprintf(out, "{%s}", n.uri);
    fprintf(out, "%s", n.local ? n.local : "-");
}

static void write_value(Xp3Ctx *ctx, const Xp3Value *v)
{
    for (size_t i = 0; i < xp3_value_size(v); i++)
    {
        fprintf(out, " %s ", xp3_value_type(v, i));
        Xp3Error e;
        char *s = xp3_value_string(ctx, v, i, &e);
        if (s) write_text(s);
        else
        {
            fprintf(out, "%s ", e.code);
            write_text(e.message);
        }
        free(s);
    }
}

static void write_static(const Xslt30Static *st)
{
    fprintf(out, " static version %.4f expand %d mode ", st->version, st->expand_text);
    write_name(st->default_mode);
    fprintf(out, " base ");
    write_text(st->xpath.base_uri);
    fprintf(out, " ns ");
    write_text(st->default_ns);
    for (size_t i = 0; i < st->xpath.num_namespaces; i++) fprintf(out, " %s=%s", st->xpath.namespaces[i].prefix, st->xpath.namespaces[i].uri);
    fprintf(out, " elements ");
    write_text(st->xpath.default_element_namespace);
    fprintf(out, " collation ");
    write_text(st->xpath.default_collation);
    fprintf(out, " excluded");
    for (size_t i = 0; i < st->num_excluded; i++) fprintf(out, " %s", st->excluded[i]);
    fprintf(out, " extensions");
    for (size_t i = 0; i < st->num_extensions; i++) fprintf(out, " %s", st->extensions[i]);
    fprintf(out, " package %s", st->package->name ? st->package->name : "-");
}

/** What the value of an attribute is as the kind, or the error. */
static void write_as(Xslt30Compiler *c, XMQNode *node, const Xslt30Static *st, int kind, const char *text)
{
    static const char *const names[] = { "name", "template", "runtime", "type", "pattern" };
    fprintf(out, " | %s ", names[kind]);
    if (setjmp(c->jump))
    {
        write_the_error(c->error);
        return;
    }
    c->static_st = st;
    c->is_static = kind != 4;
    if (kind == 0) write_name(xml_xslt30_name(c, node, st, text));
    if (kind == 1)
    {
        const Xslt30Part *parts;
        size_t n = xml_xslt30_template(c, node, st, text, &parts);
        for (size_t i = 0; i < n; i++)
        {
            if (parts[i].expr) fprintf(out, "[expr]");
            else write_text(parts[i].text);
        }
    }
    if (kind == 2)
    {
        Xslt30Name name;
        Xp3Error e;
        if (xml_xslt30_runtime_name(c, text, "http://default", "XTDE1234", &name, &e)) write_name(name);
        else
        {
            fprintf(out, "%s ", e.code);
            write_text(e.message);
        }
    }
    if (kind == 3)
    {
        xml_xslt30_expr(c, node, st, text, true);
        fprintf(out, "ok");
    }
    if (kind == 4)
    {
        Xp3Expr *p = xml_xslt30_pattern(c, node, st, text);
        fprintf(out, "%zu", xp3_pattern_size(p));
    }
}

static int number_;

static void write_node(Xslt30Compiler *c, XMQNode *n, const Xslt30Static *parent)
{
    begin_line("n", number_++);
    if (xml_node_kind(n) != XML_DOM_ELEMENT)
    {
        fprintf(out, "kind %d ", (int)xml_node_kind(n));
        write_text(xml_node_content(n));
        end_line();
        return;
    }
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(n);
    fprintf(out, "%d {%s}%s", xml_node_line(n), xml_node_ns_uri(n) ? xml_node_ns_uri(n) : "", xml_node_name(n));
    if (st != parent) write_static(st);
    for (XMQAttr *a = xml_node_first_attr(n); a; a = xml_attr_next(a))
    {
        const char *uri = xml_node_ns_uri(xml_attr_node(a)), *name = xml_attr_name(a);
        char *v = xml_node_string_value(xml_attr_node(a));
        fprintf(out, " @{%s}%s=", uri ? uri : "", name);
        write_text(v);
        fprintf(out, " %d%d%d", xml_xslt30_bool(v), xml_xslt30_is_version(v), xml_xslt30_is_reserved(v));
        write_as(c, n, st, 0, v);
        write_as(c, n, st, 1, v);
        write_as(c, n, st, 2, v);
        if (!strcmp(name, "as")) write_as(c, n, st, 3, v);
        if (!strcmp(name, "match") || !strcmp(name, "count") || !strcmp(name, "from")) write_as(c, n, st, 4, v);
        free(v);
    }
    end_line();
    for (XMQNode *k = xml_node_first_child(n); k; k = xml_node_next(k)) write_node(c, k, st);
}

static void write_exposes(const Xslt30Expose *e)
{
    for (; e; e = e->next) fprintf(out, " (%d {%s}%s#%ld rank %d visibility %d)", e->kind, e->uri, e->local, e->arity, e->rank, (int)e->visibility);
}

static void do_sheet(XmlDom *dom, const Xslt30Settings *settings)
{
    Xslt30Compiler *c = (Xslt30Compiler*)calloc(1, sizeof(Xslt30Compiler));
    Xslt30Error error;
    memset(&error, 0, sizeof(error));
    c->s = (Xslt30Stylesheet*)calloc(1, sizeof(Xslt30Stylesheet));
    c->settings = settings;
    c->error = &error;
    if (setjmp(c->jump))
    {
        begin_line("e", -1);
        write_the_error(&error);
        end_line();
        error.info = NULL;
        xml_xslt30_free(c->s);
        free(c);
        return;
    }
    xml_xslt30_set_names(c);
    c->s->ctx = xp3_ctx_new(c->plain, &c->host);
    xml_xslt30_read_modules(c, dom);
    int i = 0;
    for (const Xslt30Package *p = c->s->top; p; p = p->next)
    {
        begin_line("p", i++);
        write_text(p->name);
        fprintf(out, " version %s explicit %d modes %d default ", p->version, p->is_explicit, p->declared_modes);
        write_name(p->default_mode);
        fprintf(out, " user ");
        write_text(p->user ? p->user->name : NULL);
        for (const Xslt30Package *u = p->first_used; u; u = u->next_used) fprintf(out, " uses %s", u->name);
        write_exposes(p->accepts);
        end_line();
    }
    i = 0;
    for (const Xslt30Declaration *d = c->first; d; d = d->next)
    {
        begin_line("d", i++);
        fprintf(out, "precedence %d-%d%s module %s", d->level->first_precedence, d->level->precedence, d->is_root ? " root" : "",
                xml_dom_url(xml_node_dom(d->node)));
        if (d->overrides) fprintf(out, " overrides %s", d->overrides->name ? d->overrides->name : "-");
        if (d->component)
        {
            fprintf(out, " static ");
            write_name(d->component->name);
            fprintf(out, " %zu", d->component->global);
            write_value(c->s->ctx, d->component->value);
        }
        end_line();
    }
    number_ = 0;
    for (const Xslt30Declaration *d = c->first; d; d = d->next)
    {
        // The children of the root element are declarations of their own.
        if (d->is_root && xml_xslt30_is_xsl(d->node)) continue;
        if (xml_node_dom(d->node) == xml_node_dom(c->first->node) || getenv("MODULE_TEXT_FULL"))
        {
            write_node(c, d->node, NULL);
            continue;
        }
        // Another module is included by many stylesheets, so its declaration is one line with the hash of all.
        char *text = NULL;
        size_t size = 0;
        FILE *f = file_out;
        file_out = open_memstream(&text, &size);
        int first = number_;
        write_node(c, d->node, NULL);
        fclose(file_out);
        file_out = f;
        begin_line("h", first);
        fprintf(out, "%d %zu:%016llx", number_ - first, size, (unsigned long long)hash(text, size));
        end_line();
        free(text);
    }
    xml_xslt30_free(c->s);
    free(c);
}

static void do_file(const char *file)
{
    char name[512];
    FILE *in = fopen(file, "r");
    char *line = NULL;
    size_t cap = 0;
    ssize_t len;
    if (!in) exit(2);
    while ((len = getline(&line, &cap, in)) > 0)
    {
        if (line[len-1] == '\n') line[len-1] = 0;
        char *f[4] = { line, NULL, NULL, NULL };
        for (int i = 1; i < 4 && f[i-1]; i++)
        {
            f[i] = strchr(f[i-1], '\t');
            if (f[i]) *f[i]++ = 0;
        }
        if (!strcmp(f[0], "module") && f[2] && num_modules_ < MAX_MODULES)
        {
            modules_[num_modules_].name = strdup(f[1]);
            modules_[num_modules_++].body = strdup(f[2]);
        }
        else if (!strcmp(f[0], "package") && f[2] && num_packages_ < MAX_MODULES)
        {
            char uri[256];
            snprintf(uri, sizeof(uri), "file:///test/%s", f[1]);
            packages_[num_packages_++] = parse(f[2], uri);
        }
        else if (!strcmp(f[0], "param") && f[2] && num_params_ < MAX_MODULES)
        {
            params_[num_params_].local = strdup(f[1]);
            params_[num_params_++].select = strdup(f[2]);
        }
        else
        {
            const char *body = !strcmp(f[0], "dump") ? f[2] : !strcmp(f[0], "case") || !strcmp(f[0], "run") ? f[3] : NULL;
            if (!body) continue;
            snprintf(name, sizeof(name), "%s:%s", file, f[1]);
            sheet_ = name;
            Xslt30Settings settings;
            memset(&settings, 0, sizeof(settings));
            settings.loader = load;
            settings.static_params = params_;
            settings.num_static_params = num_params_;
            settings.packages = packages_;
            settings.num_packages = num_packages_;
            XmlDom *dom = parse(body, "file:///test/main");
            if (!dom) exit(2);
            do_sheet(dom, &settings);
            xml_dom_free(dom);
            forget();
        }
    }
    free(line);
    fclose(in);
}

static XmlDom *load_path(const char *path, char *message, size_t size)
{
    char *full = realpath(path, NULL), uri[4200];
    snprintf(uri, sizeof(uri), "file://%s", full ? full : path);
    free(full);
    XmlDom *dom = xml_xslt30_load_file(uri, message, size);
    if (dom) xml_dom_set_url(dom, path);
    return dom;
}

/** The table of the elements and the functions of XSLT. */
static void do_tables(void)
{
    sheet_ = "tables";
    for (int i = 0; i < XSLT30_NUM_ELEMENTS; i++)
    {
        const Xslt30Element *e = xml_xslt30_element(i);
        begin_line("element", i);
        fprintf(out, "%s %d %c content ", e->name, xml_xslt30_find_element(e->name), e->kind);
        write_text(e->content);
        for (int k = 0; k < XSLT30_NUM_ELEMENTS; k++)
        {
            // All attributes of all elements.
            for (const char *p = xml_xslt30_element(k)->attrs; *p; )
            {
                char name[64];
                snprintf(name, sizeof(name), "%.*s", (int)strcspn(p, ":"), p);
                p += strcspn(p, " ");
                while (*p == ' ') p++;
                Xslt30AttrType t;
                if (!xml_xslt30_find_attr(e, name, &t)) continue;
                fprintf(out, " %s %d %d %d %.*s", name, (int)t.kind, t.is_template, t.required, (int)t.words_len, t.words);
                if (xml_xslt30_is_standard_attr(name)) fprintf(out, " standard");
            }
        }
        const char *p = e->attrs;
        char name[64];
        while (xml_xslt30_next_required(&p, name, sizeof(name))) fprintf(out, " required %s", name);
        end_line();
    }
    // The functions, when the stylesheet is compiled.
    Xslt30Compiler *c = (Xslt30Compiler*)calloc(1, sizeof(Xslt30Compiler));
    Xslt30Error error;
    Xslt30Settings settings;
    memset(&settings, 0, sizeof(settings));
    c->s = (Xslt30Stylesheet*)calloc(1, sizeof(Xslt30Stylesheet));
    c->settings = &settings;
    c->error = &error;
    if (setjmp(c->jump)) exit(3);
    xml_xslt30_set_names(c);
    c->s->ctx = xp3_ctx_new(c->plain, &c->host);
    XmlDom *dom = parse("", "file:///test/main");
    xml_xslt30_read_modules(c, dom);
    c->static_st = (const Xslt30Static*)xml_node_user_data(c->first->node);
    const Xp3Names *names = &c->package->names;
    for (size_t i = 0; i < 29; i++)
    {
        for (int round = 0; round < 3; round++)
        {
            begin_line(round == 0 ? "static" : round == 1 ? "compile" : "run", (int)i);
            fprintf(out, "%s", xml_xslt30_function_name(i));
            c->is_static = round == 0;
            if (round == 2 && i == 0) xml_xslt30_finish_names(c);
            for (size_t arity = 0; arity < 5; arity++)
            {
                const Xp3HostFunction *h = names->find_function(names->data, "http://www.w3.org/2005/xpath-functions", xml_xslt30_function_name(i), arity);
                if (!h)
                {
                    fprintf(out, " -");
                    continue;
                }
                fprintf(out, " %zu", h->id);
                // Which values are of the types.
                static const char *const values[] = { "'a'", "1", "()", "(1, 2)", "xs:anyURI('u')", "parse-xml('<a/>')", "fn:QName('u', 'a:b')", "true()", "map{}" };
                for (size_t k = 0; k < sizeof(values) / sizeof(values[0]); k++)
                {
                    Xp3Expr *e = xp3_compile(values[k], NULL, NULL);
                    const Xp3Value *v = xp3_run(c->s->ctx, e, NULL, NULL);
                    fprintf(out, "%s", k ? "," : ":");
                    for (size_t p = 0; p < arity; p++) fprintf(out, "%d", xp3_value_instance(c->s->ctx, v, h->param_types[p]));
                    fprintf(out, "%d", xp3_value_instance(c->s->ctx, v, h->result_type));
                    xp3_expr_free(e);
                }
            }
            end_line();
        }
    }
    xml_xslt30_free(c->s);
    free(c);
    xml_dom_free(dom);
}

static void do_versions(void)
{
    static const char *const versions[] = { "1", "1.0", "1.0.0", "01", "2", "2.0.1", "10", "2-alpha", "2-beta", "2.0-alpha", "2.1-alpha",
        "1.2.3", "1.2.4", " 3 ", "0", "0.0", "0-x", "3.", "", "a", "1..2", "1-", "1-1", "1.-a", "1-å.b", "1-a b", "99999999999999999999.1" };
    static const char *const ranges[] = { "*", "1", "1.0", "2.*", "2.0.*", "1.2.*", "1+", "2.0.1+", "to 2", "to 2.0.*", "1 to 2", "1 to 2.*", "1.2.3 to 1.2.4",
        "2-alpha", "2-alpha.*", "2-alpha+", "2-alpha to 2-beta", "1,2", "1, 3", " 1.2.3 , 10 ", "", ",", "1,", "to", "1 to", "to to 2", "x", "1 to x", "x to 1", "0", "0.*",
        "0+", "+", ".*", "1 *", "* ", "1.*.*", "1\tto\t2", "tot 2", "1to 2", "99999999999999999999+", "2.0.* to 3", "1 to 2 to 3", "to 2-alpha.*", "to 2.0-alpha" };
    enum { NV = sizeof(versions) / sizeof(versions[0]), NR = sizeof(ranges) / sizeof(ranges[0]) };
    sheet_ = "versions";
    XmlDom *packages[NV + 1];
    for (int i = 0; i <= NV; i++)
    {
        char body[256];
        // The last one has no version.
        if (i == NV) snprintf(body, sizeof(body), "=xsl:package(name=' a ' xmlns:xsl=%s)", XSLT30_NS);
        else snprintf(body, sizeof(body), "=xsl:package(name=a package-version='%s' xmlns:xsl=%s)", versions[i], XSLT30_NS);
        packages[i] = parse(body, i < NV ? versions[i] : "none");
    }
    for (int r = 0; r < NR; r++)
    {
        begin_line("range", r);
        write_text(ranges[r]);
        bool bad;
        for (int i = 0; i <= NV; i++) fprintf(out, "%d", xml_xslt30_package_by_name(&packages[i], 1, "a", ranges[r], &bad) != NULL);
        for (int n = 0; n <= NV; n += 3)
        {
            XmlDom *best = xml_xslt30_package_by_name(packages, (size_t)n + 1, "a", ranges[r], &bad);
            fprintf(out, " ");
            write_text(best ? xml_dom_url(best) : NULL);
        }
        fprintf(out, " bad %d other %d", bad, xml_xslt30_package_by_name(packages, NV, "b", ranges[r], &bad) != NULL);
        end_line();
    }
    // Every pair, the highest of the two.
    for (int i = 0; i < NV; i++)
    {
        begin_line("version", i);
        write_text(versions[i]);
        fprintf(out, " %d", xml_xslt30_is_version(versions[i]));
        for (int k = 0; k < NV; k++)
        {
            bool bad;
            XmlDom *two[2] = { packages[i], packages[k] };
            XmlDom *best = xml_xslt30_package_by_name(two, 2, "a", "*", &bad);
            fprintf(out, "%s", !best ? "-" : best == two[0] ? "0" : "1");
        }
        end_line();
    }
    for (int i = 0; i <= NV; i++) xml_dom_free(packages[i]);
}

int main(int argc, char **argv)
{
    FILE *in = argc == 3 ? fopen(argv[1], "r") : NULL;
    file_out = in ? fopen(argv[2], "w") : NULL;
    if (!file_out)
    {
        fprintf(stderr, "Usage: module_text LIST OUT\n");
        return 2;
    }
    char *line = NULL;
    size_t cap = 0, num = 0;
    ssize_t len;
    XmlDom *packages[256];
    while ((len = getline(&line, &cap, in)) > 0)
    {
        if (line[len-1] == '\n') line[len-1] = 0;
        char message[512] = "";
        if (*line == 'T') do_tables();
        if (*line == 'V') do_versions();
        if (*line == 'F') do_file(line + 2);
        if (*line == 'P' && num < 256)
        {
            packages[num] = load_path(line + 2, message, sizeof(message));
            if (packages[num]) num++;
        }
        if (*line == 'S')
        {
            Xslt30Settings settings;
            memset(&settings, 0, sizeof(settings));
            settings.packages = packages;
            settings.num_packages = num;
            sheet_ = line + 2;
            XmlDom *dom = load_path(line + 2, message, sizeof(message));
            if (dom) do_sheet(dom, &settings);
            else
            {
                begin_line("load", -1);
                write_text(message);
                end_line();
            }
            if (dom) xml_dom_free(dom);
        }
    }
    for (size_t i = 0; i < num; i++) xml_dom_free(packages[i]);
    free(line);
    fclose(in);
    return fclose(file_out) ? 1 : 0;
}

#endif
