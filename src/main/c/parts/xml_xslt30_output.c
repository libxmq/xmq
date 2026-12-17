/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_uri.h"
#include"xml_xpath31_serialize.h"
#include"xml_xslt30.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_OUTPUT_MODULE

/* The results of a transform: how xsl:output and xsl:result-document (XSLT 3.0 section 25 and
   26) make and serialize them. They are written by the serializer of fn:serialize. Its parameters
   become the text of a map, so there is one place that checks them.

   Nothing is written here. The results are kept until the transform has succeeded, then the caller
   gets them all. So xsl:try can undo a result, and a transform that fails leaves no files. */

#define X30_OUTPUT_NS "http://www.w3.org/2010/xslt-xquery-serialization"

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
static void x30_put_characters(Xslt30Text *t, const Xslt30Stylesheet *s, const Xslt30Package *p, const Xslt30Attr *maps)
{
    for (size_t n = 0; maps && n < maps->num_names; n++)
    {
        for (const Xslt30Component *k = s->first; k; k = k->next)
        {
            if (k->kind != XSLT30_C_CHARACTER_MAP || k->overridden || k->package != p || !xml_xslt30_same_name(k->name, maps->names[n])) continue;
            x30_put_characters(t, s, p, xml_xslt30_attr(k->decl, "use-character-maps"));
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
static const Xslt30Merged *x30_unnamed_output(const Xslt30Stylesheet *s, const Xslt30Package *p)
{
    const Xslt30Merged *m = s->merged;
    while (m && (m->kind != XSLT30_C_OUTPUT || m->name.local || m->package != p)) m = m->next;
    return m;
}

const char *xml_xslt30_method(const Xslt30Result *result)
{
    const Xslt30Attr *a = x30_output_attr(result->output, "method");
    return a && a->word >= 0 ? x30_methods[a->word] : x30_default_method(result->value);
}

const char *xml_xslt30_encoding(const Xslt30Result *result)
{
    const Xslt30Attr *a = x30_output_attr(result->output, "encoding");
    return a && *a->text ? a->text : "UTF-8";
}

char *xml_xslt30_options(const Xslt30Run *r, const Xslt30Result *result, Xslt30Error *error)
{
    const Xslt30Merged *m = result->output;
    const Xslt30Attr *a = x30_output_attr(m, "method");
    const char *method = xml_xslt30_method(result);
    Xslt30Error dummy;
    if (!error) error = &dummy;
    memset(error, 0, sizeof(*error));
    Xslt30Text text, *t = &text;
    memset(&text, 0, sizeof(text));
    if (a && a->word < 0)
    {
        error->not_implemented = true;
        snprintf(error->message, sizeof(error->message), "the output method %s", a->text);
        return NULL;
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
        if (!strcmp(a->name, "method") || !strcmp(a->name, "build-tree") || !strcmp(a->name, "parameter-document")) continue;
        if (!strcmp(a->name, "item-separator") && !strcmp(a->text, "#absent")) continue;
        if (a->kind == XSLT30_V_BOOLOMIT && a->word == 2) continue;
        x30_put(t, ", '");
        x30_put(t, a->name);
        x30_put(t, "': ");
        if (a->kind == XSLT30_V_EXPR) x30_put(t, a->text);
        else if (!strcmp(a->name, "use-character-maps"))
        {
            // The last one wins for a character that is there twice.
            x30_put(t, "map:merge((");
            x30_put_characters(t, r->s, m->package, a);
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
    if (!t->failed) return t->s;
    snprintf(error->code, sizeof(error->code), "XTDE0000");
    snprintf(error->message, sizeof(error->message), "out of memory");
    free(t->s);
    return NULL;
}

static char *x30_serialize(const char *options, Xp3Ctx *ctx, const Xp3Value *v, Xslt30Error *error)
{
    Xp3Error e;
    char *s = xp3_value_serialize(ctx, v, options, &e);
    if (s || !error) return s;
    memset(error, 0, sizeof(*error));
    memcpy(error->code, e.code, sizeof(error->code));
    snprintf(error->message, sizeof(error->message), "%s", e.message);
    error->not_implemented = e.not_implemented;
    return NULL;
}

char *xml_xslt30_serialize(Xslt30Run *r, const Xslt30Result *result, Xslt30Error *error)
{
    char *options = xml_xslt30_options(r, result, error);
    char *s = options ? x30_serialize(options, r->ctx, result->value, error) : NULL;
    free(options);
    return s;
}

char *xml_xslt30_serialize_document(const char *options, XMQNode *document, Xslt30Error *error)
{
    Xp3Settings settings;
    memset(&settings, 0, sizeof(settings));
    Xp3Ctx *ctx = xp3_ctx_new(&settings, NULL);
    Xp3Value *v = ctx ? xp3_value_new(ctx) : NULL;
    char *out = v && xp3_value_add_node(ctx, v, document) ? x30_serialize(options, ctx, v, error) : NULL;
    xp3_ctx_free(ctx);
    return out;
}

/** Append n bytes of u. */
static char *x30_put_unit(char *p, uint32_t u, int n, bool big)
{
    for (int i = 0; i < n; i++) *p++ = (char)(u >> 8 * (big ? n - 1 - i : i));
    return p;
}

char *xml_xslt30_encode(const char *text, const char *encoding, size_t *len)
{
    *len = 0;
    size_t n = strlen(text);
    // No character needs more than four bytes, and there can be a byte order mark.
    char *out = (char*)malloc(4 * n + 5), *p = out;
    if (!out) return NULL;
    uint32_t max = xp3_ser_encoding_max(encoding);
    int width = strstr(encoding, "16") ? 2 : strstr(encoding, "32") ? 4 : 1;
    if (max == 0x10FFFF && width == 1)
    {
        memcpy(out, text, n + 1);
        *len = n;
        return out;
    }
    if (max != 0x10FFFF) width = 1;
    size_t end = strlen(encoding);
    bool big = end > 2 && !strcasecmp(encoding + end - 2, "be"), little = end > 2 && !strcasecmp(encoding + end - 2, "le");
    if (width > 1 && !big && !little && *text && strncmp(text, "\xEF\xBB\xBF", 3)) p = x30_put_unit(p, 0xFEFF, width, false);
    while (*text)
    {
        uint32_t c = xml_xslt30_next_char(&text);
        if (width == 2 && c >= 0x10000)
        {
            p = x30_put_unit(p, 0xD800 | ((c - 0x10000) >> 10), 2, big);
            c = 0xDC00 | ((c - 0x10000) & 0x3FF);
        }
        p = x30_put_unit(p, c, width, big);
    }
    *p = 0;
    *len = (size_t)(p - out);
    return out;
}

// The serialization parameters ///////////////////////////////////////////////////////////

/** The definition with the name, NULL when there is none. */
static const Xslt30Merged *x30_named_output(const Xslt30Run *r, const Xslt30Package *p, Xslt30Name name)
{
    const Xslt30Merged *m = r->s->merged;
    while (m && (m->kind != XSLT30_C_OUTPUT || !m->name.local || m->package != p || !xml_xslt30_same_name(m->name, name))) m = m->next;
    return m;
}

static void x30_bad_parameter(Xslt30Run *r, const Xslt30Attr *a, const char *expected)
{
    XSLT30_FAIL(r, "XTDE0030", "the value \"%.100s\" of the attribute %s is not %s", a->text, a->name, expected);
}

/** The names of a->text. Their prefixes are declared by the element of a parameter document, or
    when that is NULL by the instruction. */
static void x30_parameter_names(Xslt30Run *r, const Xslt30Instr *i, const XMQNode *element, Xslt30Attr *a, bool use_default)
{
    const char *p = a->text, *t;
    size_t max = strlen(p) / 2 + 1, n = 0;
    Xslt30Name *names = (Xslt30Name*)xml_xslt30_alloc(&r->c, max * sizeof(Xslt30Name));
    while ((t = xml_xslt30_token(&r->c, &p)))
    {
        const char *colon = element ? strchr(t, ':') : NULL;
        if (element && strncmp(t, "Q{", 2))
        {
            XmlNs *ns = colon || use_default ? xml_ns_lookup_prefix(element, colon ? xml_xslt30_strndup(&r->c, t, (size_t)(colon - t)) : NULL) : NULL;
            const char *uri = ns ? xml_ns_uri(ns) : NULL;
            names[n].uri = uri && *uri ? xml_xslt30_strdup(&r->c, uri) : NULL;
            names[n++].local = colon ? colon + 1 : t;
            continue;
        }
        Xp3Error error;
        const Xslt30Static *before = r->c.static_st;
        r->c.static_st = i->st;
        bool ok = xml_xslt30_runtime_name(&r->c, t, use_default ? i->st->default_ns : NULL, "XTDE0030", &names[n++], &error);
        r->c.static_st = before;
        if (!ok) x30_bad_parameter(r, a, "a name with a declared prefix");
    }
    a->names = names;
    a->num_names = n;
}

/** Set a parameter of m from a text that is known when the stylesheet runs. */
static void x30_set_parameter(Xslt30Run *r, Xslt30Merged *m, const Xslt30Instr *i, const XMQNode *element, const char *name, const char *text)
{
    Xslt30AttrType type;
    if (!xml_xslt30_find_attr(xml_xslt30_element(XSLT30_OUTPUT), name, &type)) return;
    Xslt30Attr *a = (Xslt30Attr*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Attr));
    a->name = xml_xslt30_strdup(&r->c, name);
    a->kind = type.kind;
    a->text = type.kind == XSLT30_V_STRING ? text : xml_xslt30_trim(&r->c, text);
    a->word = -1;
    const Xslt30Attr *old = x30_output_attr(m, name);
    switch (type.kind)
    {
    case XSLT30_V_BOOL: case XSLT30_V_BOOLOMIT:
        a->word = type.kind == XSLT30_V_BOOLOMIT && !strcmp(a->text, "omit") ? 2 : xml_xslt30_bool(a->text);
        if (a->word < 0) x30_bad_parameter(r, a, "yes or no");
        break;
    case XSLT30_V_METHOD:
        for (int k = 0; k < 6; k++) if (!strcmp(a->text, x30_methods[k])) a->word = k;
        if (a->word >= 0) break;
        x30_parameter_names(r, i, element, a, false);
        if (a->num_names != 1 || !a->names[0].uri) x30_bad_parameter(r, a, "an output method");
        break;
    case XSLT30_V_DECIMAL:
    {
        Xp3Dec d;
        if (xp3_dec_parse(a->text, strlen(a->text), false, &d) != XP3_DEC_OK) x30_bad_parameter(r, a, "a decimal number");
        break;
    }
    case XSLT30_V_QNAMES:
        x30_parameter_names(r, i, element, a, true);
        if (element || !old) break;
        // Both those of xsl:output and of xsl:result-document.
        {
            Xslt30Name *names = (Xslt30Name*)xml_xslt30_alloc(&r->c, (a->num_names + old->num_names + 1) * sizeof(Xslt30Name));
            for (size_t k = 0; k < old->num_names; k++) names[k] = old->names[k];
            for (size_t k = 0; k < a->num_names; k++) names[old->num_names + k] = a->names[k];
            a->names = names;
            a->num_names += old->num_names;
        }
        break;
    default:
        break;
    }
    Xslt30Attr **end = &m->attrs;
    while (*end && *end != old) end = &(*end)->next;
    a->next = *end ? (*end)->next : NULL;
    *end = a;
}

/** The character maps of a parameter document replace the others. */
static void x30_set_characters(Xslt30Run *r, Xslt30Merged *m, const XMQNode *element)
{
    Xslt30Text t;
    memset(&t, 0, sizeof(t));
    x30_put(&t, "map { ");
    bool is_first = true;
    for (XMQNode *n = xml_node_first_child(element); n; n = xml_node_next(n))
    {
        if (xml_node_kind(n) != XML_DOM_ELEMENT) continue;
        char *ch = xml_node_string_value(xml_attr_node(xml_node_get_attr(n, "character", NULL)));
        char *to = xml_node_string_value(xml_attr_node(xml_node_get_attr(n, "map-string", NULL)));
        if (!is_first) x30_put(&t, ", ");
        is_first = false;
        x30_put_string(&t, ch ? ch : "");
        x30_put(&t, ": ");
        x30_put_string(&t, to ? to : "");
        free(ch);
        free(to);
    }
    x30_put(&t, " }");
    x30_set_parameter(r, m, NULL, element, "use-character-maps", "");
    Xslt30Attr *a = m->attrs;
    while (strcmp(a->name, "use-character-maps")) a = a->next;
    a->kind = XSLT30_V_EXPR;
    a->text = xml_xslt30_strdup(&r->c, t.s ? t.s : "map { }");
    free(t.s);
}

/** Set the parameters that the document of the attribute parameter-document has. When there is no
    such document the attribute is ignored. */
static void x30_parameter_document(Xslt30Run *r, Xslt30Merged *m, const char *base)
{
    const Xslt30Attr *a = x30_output_attr(m, "parameter-document");
    if (!a) return;
    Xp3Error error;
    XMQNode *n = xp3_ctx_document(r->ctx, a->text, base, &error);
    if (!n)
    {
        // The same code is used for a file that is not there.
        if (strstr(error.message, "not well-formed")) xml_xslt30_rethrow(r, &error);
        return;
    }
    n = xml_node_first_child(n);
    while (n && xml_node_kind(n) != XML_DOM_ELEMENT) n = xml_node_next(n);
    if (!xp3_ctx_check_parameters(r->ctx, n, &error)) xml_xslt30_rethrow(r, &error);
    for (n = xml_node_first_child(n); n; n = xml_node_next(n))
    {
        const char *uri = xml_node_kind(n) == XML_DOM_ELEMENT ? xml_node_ns_uri(n) : NULL;
        if (!uri || strcmp(uri, X30_OUTPUT_NS)) continue;
        if (!strcmp(xml_node_name(n), "use-character-maps"))
        {
            x30_set_characters(r, m, n);
            continue;
        }
        char *value = xml_node_string_value(xml_attr_node(xml_node_get_attr(n, "value", NULL)));
        const char *text = xml_xslt30_strdup(&r->c, value ? value : "");
        free(value);
        x30_set_parameter(r, m, NULL, n, xml_node_name(n), text);
    }
}

/** A copy of the definition that can be changed. */
static Xslt30Merged *x30_copy_output(Xslt30Run *r, const Xslt30Merged *from, const Xslt30Package *p)
{
    Xslt30Merged *m = (Xslt30Merged*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Merged));
    m->kind = XSLT30_C_OUTPUT;
    m->package = p;
    Xslt30Attr **end = &m->attrs;
    for (const Xslt30Attr *a = from ? from->attrs : NULL; a; a = a->next)
    {
        *end = (Xslt30Attr*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Attr));
        **end = *a;
        (*end)->next = NULL;
        end = &(*end)->next;
    }
    return m;
}

const Xslt30Merged *xml_xslt30_principal_output(Xslt30Run *r)
{
    const Xslt30Merged *m = x30_unnamed_output(r->s, r->s->top);
    if (!x30_output_attr(m, "parameter-document")) return m;
    Xslt30Merged *copy = x30_copy_output(r, m, r->s->top);
    x30_parameter_document(r, copy, NULL);
    return copy;
}

// Making the results /////////////////////////////////////////////////////////////////////

void xml_xslt30_open_result(Xslt30Run *r, const Xslt30Merged *output, bool raw, Xslt30Building *b)
{
    const Xslt30Attr *a = x30_output_attr(output, "method");
    bool is_tree = !a || (strcmp(a->text, "json") && strcmp(a->text, "adaptive"));
    a = x30_output_attr(output, "build-tree");
    b->build_tree = !raw && (a ? a->word == 1 : is_tree);
    a = x30_output_attr(output, "item-separator");
    b->separator = a && strcmp(a->text, "#absent") ? a->text : NULL;
    b->all = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
    b->out = b->build_tree && !b->separator ? xml_xslt30_add_document(r, &b->all) : b->all;
    b->out.is_final = b->out.parent != NULL;
}

const Xp3Value *xml_xslt30_close_result(Xslt30Run *r, Xslt30Building *b)
{
    if (b->build_tree && b->separator)
    {
        // The separator is between all items, also nodes.
        const Xp3Value *items = b->all.seq;
        b->all.seq = xml_xslt30_new_value(r);
        Xslt30Out o = xml_xslt30_add_document(r, &b->all);
        o.is_final = true;
        for (size_t i = 0; i < xp3_value_size(items); i++)
        {
            if (i) xml_xslt30_add_text(r, &o, b->separator);
            xml_xslt30_add_item(r, &o, items, i);
        }
    }
    Xp3Error error;
    const Xp3Value *v = xp3_value_keep(r->ctx, b->all.seq, &error);
    if (!v) xml_xslt30_rethrow(r, &error);
    return v;
}

static bool x30_same_output_uri(const char *a, const char *b)
{
    return a && b ? !strcmp(a, b) : a == b;
}

static void x30_check_not_read(Xslt30Run *r, const char *uri)
{
    if (uri && xp3_ctx_has_read(r->ctx, uri)) XSLT30_FAIL(r, "XTDE1500", "the document %s is both read and written", uri);
}

/** The URI of the attribute href. Characters that a URI cannot have, eg a space, are escaped. */
static const char *x30_output_uri(Xslt30Run *r, const char *href)
{
    const char *base = r->start->base_output_uri;
    if (!*href) return base;
    char *uri = NULL;
    if (xml_uri_build_safe(href, base, &uri) || !uri)
    {
        free(uri);
        uri = NULL;
        char *escaped = xml_uri_escape_str(href, ":/.?,#@!$&()*+;=~'");
        if (escaped && xml_uri_build_safe(escaped, base, &uri))
        {
            free(uri);
            uri = NULL;
        }
        free(escaped);
        if (!uri) XSLT30_FAIL(r, "XTDE0030", "\"%.200s\" is not a uri", href);
    }
    const char *s = xml_xslt30_strdup(&r->c, uri);
    free(uri);
    return s;
}

void xml_xslt30_result_document(Xslt30Run *r, const Xslt30Instr *i)
{
    if (XSLT30_IS_TEMPORARY(r->d)) XSLT30_FAIL(r, "XTDE1480", "xsl:result-document is not allowed in a variable, a function or a sort key");
    Xslt30State before = r->d;
    xml_xslt30_enter(r);

    const char *format = xml_xslt30_avt_word(r, i, "format", NULL);
    const Xslt30Merged *from = x30_unnamed_output(r->s, i->st->package);
    if (format)
    {
        Xslt30Name name;
        Xp3Error error;
        const Xslt30Static *st = r->c.static_st;
        r->c.static_st = i->st;
        bool ok = xml_xslt30_runtime_name(&r->c, format, NULL, "XTDE1460", &name, &error);
        r->c.static_st = st;
        if (!ok) xml_xslt30_rethrow(r, &error);
        from = x30_named_output(r, i->st->package, name);
        if (!from) XSLT30_FAIL(r, "XTDE1460", "there is no output definition %.100s", format);
    }
    Xslt30Merged *output = x30_copy_output(r, from, i->st->package);
    for (const Xslt30Attr *a = i->attrs; a; a = a->next)
    {
        if (!strcmp(a->name, "use-character-maps"))
        {
            const Xslt30Attr *old = x30_output_attr(output, a->name);
            size_t num = old ? old->num_names : 0;
            x30_set_parameter(r, output, i, NULL, a->name, "");
            Xslt30Attr *x = output->attrs;
            while (strcmp(x->name, a->name)) x = x->next;
            // The last map wins.
            Xslt30Name *names = (Xslt30Name*)xml_xslt30_alloc(&r->c, (num + a->num_names + 1) * sizeof(Xslt30Name));
            for (size_t k = 0; k < num; k++) names[k] = old->names[k];
            for (size_t k = 0; k < a->num_names; k++) names[num + k] = a->names[k];
            x->names = names;
            x->num_names = num + a->num_names;
            continue;
        }
        const char *name = !strcmp(a->name, "output-version") ? "version" : a->name;
        // The names that are not serialization parameters are ignored.
        x30_set_parameter(r, output, i, NULL, name, xml_xslt30_strdup(&r->c, xml_xslt30_avt(r, i, a->name, "")));
    }
    x30_parameter_document(r, output, i->st->xpath.base_uri);

    Xslt30Result *result = (Xslt30Result*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Result));
    result->uri = x30_output_uri(r, xml_xslt30_avt_word(r, i, "href", ""));
    result->output = output;
    result->at = i;
    result->next = r->results;
    for (const Xslt30Result *o = r->results; o; o = o->next)
    {
        if (x30_same_output_uri(o->uri, result->uri)) XSLT30_FAIL(r, "XTDE1490", "there are two results for %s", result->uri ? result->uri : "the principal output");
    }
    x30_check_not_read(r, result->uri);
    r->results = result;
    r->d.output_uri = result->uri;

    Xslt30Building b;
    xml_xslt30_open_result(r, output, false, &b);
    if (b.out.parent && result->uri) xml_node_set_user_data(b.out.parent, (void*)result->uri);
    xml_xslt30_sequence(r, i->first, &b.out);
    r->c.at = i;
    result->value = xml_xslt30_close_result(r, &b);
    xml_xslt30_leave(r, NULL);
    r->d = before;
}

/** Whether there is nothing in the result, so that there is no result tree for it. */
static bool x30_is_nothing(const Xp3Value *v)
{
    size_t n = xp3_value_size(v);
    const XMQNode *d = n == 1 ? xp3_value_node(v, 0) : NULL;
    return !n || (d && xml_node_kind(d) == XML_DOM_DOCUMENT && !xml_node_first_child(d));
}

void xml_xslt30_finish_results(Xslt30Run *r, const Xslt30Merged *output, const Xp3Value *v)
{
    Xslt30Result *principal = (Xslt30Result*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Result));
    principal->uri = r->start->base_output_uri;
    principal->output = output;
    principal->value = v;
    const Xslt30Result *others = NULL;
    for (Xslt30Result *o = r->results, *next; o; o = next)
    {
        next = (Xslt30Result*)o->next;
        r->c.at = o->at;
        x30_check_not_read(r, o->uri);
        if (x30_same_output_uri(o->uri, principal->uri))
        {
            if (!x30_is_nothing(v)) XSLT30_FAIL(r, "XTDE1490", "xsl:result-document gives the principal output, and there is also a result outside it");
            principal = o;
            continue;
        }
        o->next = others;
        others = o;
    }
    r->c.at = NULL;
    principal->next = others;
    r->results = principal;
}

#endif // XML_XSLT30_OUTPUT_MODULE
