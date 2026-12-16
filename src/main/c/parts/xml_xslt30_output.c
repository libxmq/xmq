/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_OUTPUT_MODULE

/* The result is written by the serializer of fn:serialize. The attributes of xsl:output become
   the text of a map with its parameters, so there is one place that checks them. */

typedef struct
{
    char *s;
    size_t n, cap;
    bool failed;
} Xslt30Text;

static void x30_put(Xslt30Text *t, const char *s)
{
    size_t n = strlen(s);
    if (t->n + n + 1 > t->cap)
    {
        size_t cap = 2 * (t->n + n) + 200;
        char *more = (char*)realloc(t->s, cap);
        if (!more)
        {
            t->failed = true;
            return;
        }
        t->s = more;
        t->cap = cap;
    }
    memcpy(t->s + t->n, s, n + 1);
    t->n += n;
}

/** A string literal of XPath. */
static void x30_put_string(Xslt30Text *t, const char *s)
{
    char one[2] = { 0, 0 };
    x30_put(t, "'");
    for (; *s; s++)
    {
        one[0] = *s;
        x30_put(t, *s == '\'' ? "''" : one);
    }
    x30_put(t, "'");
}

static const Xslt30Attr *x30_output_attr(const Xslt30Merged *m, const char *name)
{
    const Xslt30Attr *a = m ? m->attrs : NULL;
    while (a && strcmp(a->name, name)) a = a->next;
    return a;
}

/** Add the characters of the map and of those it uses, which come first. */
static void x30_put_characters(Xslt30Text *t, const Xslt30Stylesheet *s, const Xslt30Attr *maps)
{
    for (size_t n = 0; maps && n < maps->num_names; n++)
    {
        for (const Xslt30Component *k = s->first; k; k = k->next)
        {
            if (k->kind != XSLT30_C_CHARACTER_MAP || k->overridden || !xml_xslt30_same_name(k->name, maps->names[n])) continue;
            x30_put_characters(t, s, xml_xslt30_attr(k->decl, "use-character-maps"));
            for (const Xslt30Instr *i = k->decl->first; i; i = i->next)
            {
                if (i->op != XSLT30_OUTPUT_CHARACTER) continue;
                x30_put(t, t->s[t->n-1] == '(' ? "map:entry(" : ", map:entry(");
                x30_put_string(t, xml_xslt30_attr(i, "character")->text);
                x30_put(t, ", ");
                x30_put_string(t, xml_xslt30_attr(i, "string")->text);
                x30_put(t, ")");
            }
        }
    }
}

/** The method when xsl:output has none: html or xhtml for such an element, else xml. */
static const char *x30_default_method(const Xp3Value *v)
{
    XMQNode *doc = xp3_value_size(v) == 1 ? xp3_value_node(v, 0) : NULL;
    if (!doc || xml_node_kind(doc) != XML_DOM_DOCUMENT) return "xml";
    for (XMQNode *n = xml_node_first_child(doc); n; n = xml_node_next(n))
    {
        if (xml_node_is_text(n))
        {
            const char *s = xml_node_content(n);
            if (s && s[strspn(s, " \t\r\n")]) return "xml";
        }
        if (xml_node_kind(n) != XML_DOM_ELEMENT) continue;
        const char *uri = xml_node_ns_uri(n), *name = xml_node_name(n);
        if (!uri || !*uri)
        {
            for (int i = 0; i < 4; i++) if ((name[i] | 32) != "html"[i]) return "xml";
            return name[4] ? "xml" : "html";
        }
        return !strcmp(uri, "http://www.w3.org/1999/xhtml") && !strcmp(name, "html") ? "xhtml" : "xml";
    }
    return "xml";
}

static const char *const x30_methods[] = { "xml", "html", "xhtml", "text", "json", "adaptive" };

/** The unnamed output definition, NULL when there is none. */
static const Xslt30Merged *x30_unnamed_output(const Xslt30Stylesheet *s)
{
    const Xslt30Merged *m = s->merged;
    while (m && (m->kind != XSLT30_C_OUTPUT || m->name.local)) m = m->next;
    return m;
}

const char *xml_xslt30_method(const Xslt30Stylesheet *s, const Xp3Value *v)
{
    const Xslt30Attr *a = x30_output_attr(x30_unnamed_output(s), "method");
    if (a && a->word >= 0) return x30_methods[a->word];
    return v ? x30_default_method(v) : "xml";
}

static bool x30_options(const Xslt30Stylesheet *s, const Xp3Value *v, Xslt30Text *t, Xslt30Error *error)
{
    const Xslt30Merged *m = x30_unnamed_output(s);
    const Xslt30Attr *a = x30_output_attr(m, "method");
    const char *method = xml_xslt30_method(s, v);
    if (a && a->word < 0)
    {
        error->not_implemented = true;
        snprintf(error->message, sizeof(error->message), "the output method %s", a->text);
        return false;
    }
    x30_put(t, "map { 'method': ");
    x30_put_string(t, method);
    // For html the version is the one of html.
    a = x30_output_attr(m, "version");
    if (a && !strcmp(method, "html") && !x30_output_attr(m, "html-version"))
    {
        x30_put(t, ", 'html-version': ");
        x30_put(t, *a->text && !a->text[strspn(a->text, "0123456789.")] ? a->text : "0");
    }
    if (!x30_output_attr(m, "omit-xml-declaration")) x30_put(t, ", 'omit-xml-declaration': false()");
    if (!x30_output_attr(m, "indent")) x30_put(t, !strcmp(method, "html") || !strcmp(method, "xhtml") ? ", 'indent': true()" : ", 'indent': false()");
    for (a = m ? m->attrs : NULL; a; a = a->next)
    {
        if (!strcmp(a->name, "method") || !strcmp(a->name, "build-tree")) continue;
        if (!strcmp(a->name, "parameter-document"))
        {
            error->not_implemented = true;
            snprintf(error->message, sizeof(error->message), "the attribute parameter-document of xsl:output");
            return false;
        }
        if (!strcmp(a->name, "item-separator") && !strcmp(a->text, "#absent")) continue;
        if (a->kind == XSLT30_V_BOOLOMIT && a->word == 2) continue;
        x30_put(t, ", '");
        x30_put(t, a->name);
        x30_put(t, "': ");
        if (!strcmp(a->name, "use-character-maps"))
        {
            // The last one wins for a character that is there twice.
            x30_put(t, "map:merge((");
            x30_put_characters(t, s, a);
            x30_put(t, "), map { 'duplicates': 'use-last' })");
        }
        else if (a->kind == XSLT30_V_BOOL || a->kind == XSLT30_V_BOOLOMIT) x30_put(t, a->word ? "true()" : "false()");
        else if (a->kind == XSLT30_V_DECIMAL) x30_put(t, a->text);
        else if (a->kind == XSLT30_V_QNAMES)
        {
            x30_put(t, "(");
            for (size_t i = 0; i < a->num_names; i++)
            {
                x30_put(t, i ? ", QName(" : "QName(");
                x30_put_string(t, a->names[i].uri ? a->names[i].uri : "");
                x30_put(t, ", ");
                x30_put_string(t, a->names[i].local);
                x30_put(t, ")");
            }
            x30_put(t, ")");
        }
        else if (a->kind == XSLT30_V_METHOD) x30_put_string(t, a->word >= 0 ? x30_methods[a->word] : a->text);
        else x30_put_string(t, a->text);
    }
    x30_put(t, " }");
    if (t->failed) snprintf(error->message, sizeof(error->message), "out of memory");
    return !t->failed;
}

static char *x30_serialize(const Xslt30Stylesheet *sheet, Xp3Ctx *ctx, const Xp3Value *v, Xslt30Error *error)
{
    Xslt30Error dummy;
    if (!error) error = &dummy;
    memset(error, 0, sizeof(*error));
    Xslt30Text options;
    memset(&options, 0, sizeof(options));
    char *s = NULL;
    if (x30_options(sheet, v, &options, error))
    {
        Xp3Error e;
        s = xp3_value_serialize(ctx, v, options.s, &e);
        if (!s)
        {
            memcpy(error->code, e.code, sizeof(error->code));
            snprintf(error->message, sizeof(error->message), "%s", e.message);
            error->not_implemented = e.not_implemented;
        }
    }
    free(options.s);
    return s;
}

char *xml_xslt30_serialize(Xslt30Run *r, Xslt30Error *error)
{
    return x30_serialize(r->s, r->ctx, r->result, error);
}

char *xml_xslt30_serialize_document(const Xslt30Stylesheet *s, XMQNode *document, Xslt30Error *error)
{
    Xp3Settings settings;
    memset(&settings, 0, sizeof(settings));
    Xp3Ctx *ctx = xp3_ctx_new(&settings, NULL);
    Xp3Value *v = ctx ? xp3_value_new(ctx) : NULL;
    char *out = v && xp3_value_add_node(ctx, v, document) ? x30_serialize(s, ctx, v, error) : NULL;
    xp3_ctx_free(ctx);
    return out;
}

#endif // XML_XSLT30_OUTPUT_MODULE
