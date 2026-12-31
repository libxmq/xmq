/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Read the modules of an XSLT 3.0 stylesheet: strip the whitespace, evaluate the shadow
   attributes, use-when and the static variables, follow xsl:include and xsl:import, and make
   the list of the declarations in the order of the stylesheet tree. Also the functions that
   the parts of the compiler share. */

#ifndef BUILDING_DIST_XMQ
#include"xmq.h"
#include"xmq_internals.h"
#include"xml_xslt30.h"
#include"xml_xpath31_collation.h"
#include"xml_parser.h"
#include"xml_uri.h"
#endif

#ifdef XML_XSLT30_MODULE_MODULE

#include<stdarg.h>
#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<unistd.h>

#define X30_XML_NS "http://www.w3.org/XML/1998/namespace"
#define X30_FN_NS "http://www.w3.org/2005/xpath-functions"
#define X30_CODEPOINT "http://www.w3.org/2005/xpath-functions/collation/codepoint"
#define X30_BLOCK_SIZE (size_t)32768
// More nested elements than this is an error, the same limit in C and Java.
#define X30_MAX_DEPTH 1000
// Included and imported modules inside each other.
#define X30_MAX_MODULES 100

// Memory and errors //////////////////////////////////////////////////////////////////////

typedef struct X30Block
{
    struct X30Block *next;
    union { long double d; void *p; long long i; } align;
} X30Block;

void *xml_xslt30_alloc(Xslt30Compiler *c, size_t size)
{
    Xslt30Arena *a = &c->s->arena;
    size = (size + 15) & ~(size_t)15;
    if (!a->blocks || size > a->size - a->used)
    {
        size_t n = size > X30_BLOCK_SIZE ? size : X30_BLOCK_SIZE;
        X30Block *b = (X30Block*)malloc(sizeof(X30Block) + n);
        if (!b) xml_xslt30_raise(c, NULL, "XTDE0000", "out of memory");
        b->next = (X30Block*)a->blocks;
        a->blocks = b;
        a->size = n;
        a->used = 0;
    }
    void *p = (char*)a->blocks + sizeof(X30Block) + a->used;
    a->used += size;
    memset(p, 0, size);
    return p;
}

const char *xml_xslt30_strndup(Xslt30Compiler *c, const char *s, size_t n)
{
    char *t = (char*)xml_xslt30_alloc(c, n + 1);
    memcpy(t, s, n);
    return t;
}

const char *xml_xslt30_strdup(Xslt30Compiler *c, const char *s)
{
    return xml_xslt30_strndup(c, s, strlen(s));
}

static const char *x30_module_uri(const XMQNode *node)
{
    const char *uri = node ? xml_dom_url(xml_node_dom(node)) : NULL;
    return uri ? uri : "";
}

static void x30_error_position(Xslt30Error *e, const XMQNode *node, const Xslt30Instr *at)
{
    if (!node && !at) return;
    const char *uri = node ? x30_module_uri(node) : at->uri;
    snprintf(e->uri, sizeof(e->uri), "%s", uri ? uri : "");
    e->line = node ? xml_node_line(node) : at->line;
}

/** Drop the characters of a message that lost their last bytes, when a long text or the message itself
    was cut. */
static void x30_drop_cut_characters(char *s)
{
    char *to = s;
    while (*s)
    {
        unsigned char c = (unsigned char)*s;
        size_t n = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1, i = 1;
        while (i < n && ((unsigned char)s[i] & 0xc0) == 0x80) i++;
        if (i == n)
        {
            memmove(to, s, n);
            to += n;
        }
        s += i;
    }
    *to = 0;
}

void xml_xslt30_raise(Xslt30Compiler *c, const XMQNode *node, const char *code, const char *format, ...)
{
    Xslt30Error *e = c->error;
    memset(e, 0, sizeof(*e));
    snprintf(e->code, sizeof(e->code), "%s", code);
    e->not_implemented = !code[0];
    va_list args;
    va_start(args, format);
    vsnprintf(e->message, sizeof(e->message), format, args);
    va_end(args);
    x30_drop_cut_characters(e->message);
    x30_error_position(e, node, c->at);
    longjmp(c->jump, 1);
}

void xml_xslt30_raise_error(Xslt30Compiler *c, const XMQNode *node, const Xp3Error *e)
{
    Xslt30Error *x = c->error;
    memset(x, 0, sizeof(*x));
    if (!e->not_implemented) snprintf(x->code, sizeof(x->code), "%s", e->code);
    x->not_implemented = e->not_implemented || !e->code[0];
    snprintf(x->message, sizeof(x->message), "%s", e->message);
    x->info = e->info;
    x30_error_position(x, node, c->at);
    longjmp(c->jump, 1);
}

// Elements and texts /////////////////////////////////////////////////////////////////////

bool xml_xslt30_is_xsl(const XMQNode *node)
{
    const char *uri = xml_node_kind(node) == XML_DOM_ELEMENT ? xml_node_ns_uri(node) : NULL;
    return uri && !strcmp(uri, XSLT30_NS);
}

bool xml_xslt30_is_element(const XMQNode *node, const char *local)
{
    return node && xml_xslt30_is_xsl(node) && !strcmp(xml_node_name(node), local);
}

static bool x30_is_text(const XMQNode *node)
{
    XmlNodeKind k = xml_node_kind(node);
    return k == XML_DOM_TEXT || k == XML_DOM_CDATA;
}

static const char *x30_attr_value(Xslt30Compiler *c, XMQAttr *a)
{
    char *v = xml_node_string_value(xml_attr_node(a));
    const char *r = xml_xslt30_strdup(c, v ? v : "");
    free(v);
    return r;
}

const char *xml_xslt30_dom_attr(Xslt30Compiler *c, const XMQNode *node, const char *name, const char *uri)
{
    XMQAttr *a = xml_node_get_attr(node, name, uri);
    return a ? x30_attr_value(c, a) : NULL;
}

static bool x30_is_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

static bool x30_is_blank(const char *s)
{
    while (x30_is_space(*s)) s++;
    return !*s;
}

const char *xml_xslt30_token(Xslt30Compiler *c, const char **p)
{
    const char *s = *p;
    while (x30_is_space(*s)) s++;
    const char *start = s;
    while (*s && !x30_is_space(*s)) s++;
    *p = s;
    return s > start ? xml_xslt30_strndup(c, start, (size_t)(s - start)) : NULL;
}

const char *xml_xslt30_trim(Xslt30Compiler *c, const char *s)
{
    while (x30_is_space(*s)) s++;
    size_t n = strlen(s);
    while (n && x30_is_space(s[n-1])) n--;
    return s[n] ? xml_xslt30_strndup(c, s, n) : s;
}

int xml_xslt30_bool(const char *s)
{
    if (!strcmp(s, "yes") || !strcmp(s, "true") || !strcmp(s, "1")) return 1;
    if (!strcmp(s, "no") || !strcmp(s, "false") || !strcmp(s, "0")) return 0;
    return -1;
}

bool xml_xslt30_is_reserved(const char *uri)
{
    static const char *const reserved[] =
    {
        XSLT30_NS, "http://www.w3.org/2005/xpath-functions", "http://www.w3.org/2005/xpath-functions/math",
        "http://www.w3.org/2005/xpath-functions/map", "http://www.w3.org/2005/xpath-functions/array",
        "http://www.w3.org/XML/1998/namespace", "http://www.w3.org/2001/XMLSchema",
        "http://www.w3.org/2001/XMLSchema-instance", "http://www.w3.org/2005/xqt-errors", "http://www.w3.org/2000/xmlns/",
    };
    for (size_t i = 0; uri && i < sizeof(reserved) / sizeof(reserved[0]); i++) if (!strcmp(reserved[i], uri)) return true;
    return false;
}

// Names //////////////////////////////////////////////////////////////////////////////////

static bool x30_same(const char *a, const char *b)
{
    return a == b || (a && b && !strcmp(a, b));
}

bool xml_xslt30_same_name(Xslt30Name a, Xslt30Name b)
{
    return x30_same(a.local, b.local) && x30_same(a.uri, b.uri);
}

const char *xml_xslt30_prefix(const Xslt30Static *st, const char *prefix)
{
    for (size_t i = 0; i < st->xpath.num_namespaces; i++)
    {
        if (!strcmp(st->xpath.namespaces[i].prefix, prefix)) return st->xpath.namespaces[i].uri;
    }
    return !strcmp(prefix, "xml") ? X30_XML_NS : NULL;
}

/** The characters that a name can begin with (XML 1.0, fifth edition) without the colon. */
static const struct { uint32_t from, to; } x30_name_start[] =
{
    { 'A', 'Z' }, { '_', '_' }, { 'a', 'z' }, { 0xc0, 0xd6 }, { 0xd8, 0xf6 }, { 0xf8, 0x2ff }, { 0x370, 0x37d },
    { 0x37f, 0x1fff }, { 0x200c, 0x200d }, { 0x2070, 0x218f }, { 0x2c00, 0x2fef }, { 0x3001, 0xd7ff },
    { 0xf900, 0xfdcf }, { 0xfdf0, 0xfffd }, { 0x10000, 0xeffff },
};

static bool x30_is_name_char(uint32_t cp, bool first)
{
    for (size_t i = 0; i < sizeof(x30_name_start) / sizeof(x30_name_start[0]); i++)
    {
        if (cp >= x30_name_start[i].from && cp <= x30_name_start[i].to) return true;
    }
    return !first && ((cp >= '0' && cp <= '9') || cp == '-' || cp == '.' || cp == 0xb7 ||
                      (cp >= 0x300 && cp <= 0x36f) || cp == 0x203f || cp == 0x2040);
}

uint32_t xml_xslt30_next_char(const char **s)
{
    const unsigned char *p = (const unsigned char*)*s;
    uint32_t cp = *p++;
    if (cp >= 0xf0) cp &= 0x07;
    else if (cp >= 0xe0) cp &= 0x0f;
    else if (cp >= 0xc0) cp &= 0x1f;
    while ((*p & 0xc0) == 0x80) cp = cp << 6 | (*p++ & 0x3f);
    *s = (const char*)p;
    return cp;
}

bool xml_xslt30_is_ncname(const char *s, size_t n)
{
    const char *p = s;
    while (p < s + n)
    {
        bool first = p == s;
        if (!x30_is_name_char(xml_xslt30_next_char(&p), first)) return false;
    }
    return n > 0;
}

Xslt30Name xml_xslt30_name(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *s)
{
    Xslt30Name name = { NULL, NULL };
    s = xml_xslt30_trim(c, s);
    const char *code = c->name_code ? c->name_code : "XTSE0020";
    if (!strncmp(s, "Q{", 2))
    {
        const char *close = strchr(s, '}');
        if (!close || !xml_xslt30_is_ncname(close + 1, strlen(close + 1)) || memchr(s + 2, '{', (size_t)(close - s - 2)))
        {
            xml_xslt30_raise(c, node, code, "\"%s\" is not a name", s);
        }
        const char *uri = xml_xslt30_trim(c, xml_xslt30_strndup(c, s + 2, (size_t)(close - s - 2)));
        name.uri = *uri ? uri : NULL;
        name.local = xml_xslt30_strdup(c, close + 1);
        return name;
    }
    const char *colon = strchr(s, ':');
    const char *local = colon ? colon + 1 : s;
    if (!xml_xslt30_is_ncname(local, strlen(local)) || (colon && !xml_xslt30_is_ncname(s, (size_t)(colon - s))))
    {
        xml_xslt30_raise(c, node, code, "\"%s\" is not a name", s);
    }
    if (colon)
    {
        const char *prefix = xml_xslt30_strndup(c, s, (size_t)(colon - s));
        name.uri = xml_xslt30_prefix(st, prefix);
        if (!name.uri) xml_xslt30_raise(c, node, "XTSE0280", "the prefix %s of %s is not declared", prefix, s);
    }
    name.local = xml_xslt30_strdup(c, local);
    return name;
}

// Expressions and value templates ////////////////////////////////////////////////////////

static Xp3Expr *x30_keep_expr(Xslt30Compiler *c, Xp3Expr *e)
{
    Xslt30Stylesheet *s = c->s;
    if (s->num_exprs == s->cap_exprs)
    {
        size_t cap = s->cap_exprs ? 2 * s->cap_exprs : 64;
        Xp3Expr **exprs = (Xp3Expr**)realloc(s->exprs, cap * sizeof(Xp3Expr*));
        if (!exprs)
        {
            xp3_expr_free(e);
            xml_xslt30_raise(c, NULL, "XTDE0000", "out of memory");
        }
        s->exprs = exprs;
        s->cap_exprs = cap;
    }
    s->exprs[s->num_exprs++] = e;
    return e;
}

/** Raise the error of an xsl:original in the expression, not while it is compiled since that would leak it. */
static void x30_check_original(Xslt30Compiler *c, const XMQNode *node)
{
    if (c->original_code) xml_xslt30_raise(c, node, c->original_code, "%s", c->original_message);
}

Xp3Expr *xml_xslt30_expr(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text, bool type)
{
    Xp3Error error;
    Xp3Settings settings = st->xpath;
    // The static context of a value given to the transform has no package.
    settings.decimal_formats = st->package ? st->package->formats : NULL;
    settings.num_decimal_formats = st->package ? st->package->num_formats : 0;
    c->original_code = NULL;
    Xp3Expr *e = type ? xp3_compile_type(text, &settings, &error) : xp3_compile(text, &settings, &error);
    if (e) x30_keep_expr(c, e);
    x30_check_original(c, node);
    if (!e)
    {
        xml_xslt30_raise(c, node, error.not_implemented ? "" : error.code, "%s in %s \"%.200s\"", error.message,
                         type ? "the type" : "the expression", text);
    }
    return e;
}

Xp3Expr *xml_xslt30_pattern(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text)
{
    Xp3Error error;
    Xp3Settings settings = st->xpath;
    // The static context of a value given to the transform has no package.
    settings.decimal_formats = st->package ? st->package->formats : NULL;
    settings.num_decimal_formats = st->package ? st->package->num_formats : 0;
    c->in_pattern = true;
    c->pattern_error = NULL;
    c->original_code = NULL;
    Xp3Expr *e = xp3_compile_pattern(text, &settings, &error);
    c->in_pattern = false;
    if (e) x30_keep_expr(c, e);
    x30_check_original(c, node);
    if (c->pattern_error) xml_xslt30_raise(c, node, c->pattern_error, "the function cannot be called in the pattern \"%.200s\"", text);
    if (!e)
    {
        const char *code = error.not_implemented ? "" : strcmp(error.code, "XPST0003") ? error.code : "XTSE0340";
        xml_xslt30_raise(c, node, code, "%s in the pattern \"%.200s\"", error.message, text);
    }
    return e;
}

/** The end of the comment of XPath that starts at s, or the end of the text. */
static const char *x30_skip_comment(const char *s)
{
    int depth = 0;
    do
    {
        if (s[0] == '(' && s[1] == ':') { depth++; s += 2; }
        else if (s[0] == ':' && s[1] == ')') { depth--; s += 2; }
        else s++;
    }
    while (depth && *s);
    return s;
}

/** The } that ends the expression at s, NULL when there is none. Strings, comments and
    brackets inside the expression are skipped. Blank is set when there is no expression. */
static const char *x30_expression_end(const char *s, bool *blank)
{
    int depth = 0;
    *blank = true;
    while (*s)
    {
        if (*s == '(' && s[1] == ':')
        {
            s = x30_skip_comment(s);
            continue;
        }
        if (*s == '}' && depth == 0) return s;
        if (!x30_is_space(*s)) *blank = false;
        if (*s == '"' || *s == '\'')
        {
            s = strchr(s + 1, *s);
            if (!s) return NULL;
        }
        else if (*s == 'Q' && s[1] == '{')
        {
            // The namespace name of Q{uri}local can have quotes.
            s = strchr(s, '}');
            if (!s) return NULL;
        }
        else if (*s == '{') depth++;
        else if (*s == '}') depth--;
        s++;
    }
    return NULL;
}

size_t xml_xslt30_template(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text, const Xslt30Part **parts)
{
    // There are at most two parts per {.
    size_t max = 1, n = 0, len = 0;
    for (const char *p = text; *p; p++) if (*p == '{') max += 2;
    Xslt30Part *out = (Xslt30Part*)xml_xslt30_alloc(c, max * sizeof(Xslt30Part));
    char *fixed = (char*)xml_xslt30_alloc(c, strlen(text) + 1);
    for (const char *p = text; ; p++)
    {
        bool expression = *p == '{' && p[1] != '{';
        if ((!*p || expression) && len)
        {
            fixed[len] = 0;
            out[n++].text = fixed;
            fixed += len + 1;
            len = 0;
        }
        if (!*p) break;
        if (expression)
        {
            bool blank;
            const char *end = x30_expression_end(p + 1, &blank);
            if (!end) xml_xslt30_raise(c, node, "XTSE0350", "there is no } after the { in \"%.200s\"", text);
            if (!blank) out[n++].expr = xml_xslt30_expr(c, node, st, xml_xslt30_strndup(c, p + 1, (size_t)(end - p - 1)), false);
            p = end;
            continue;
        }
        if (*p == '}' && p[1] != '}') xml_xslt30_raise(c, node, "XTSE0370", "a } outside of an expression must be written }} in \"%.200s\"", text);
        fixed[len++] = *p;
        if (*p == '{' || *p == '}') p++;
    }
    *parts = out;
    return n;
}

// The static context /////////////////////////////////////////////////////////////////////

const char *xml_xslt30_resolve(Xslt30Compiler *c, const XMQNode *node, const char *uri, const char *base)
{
    char *out = NULL;
    if (xml_uri_build_safe(uri, base && *base ? base : NULL, &out) || !out)
    {
        free(out);
        xml_xslt30_raise(c, node, "XTSE0020", "\"%s\" is not a uri", uri);
    }
    const char *r = xml_xslt30_strdup(c, out);
    free(out);
    return r;
}

bool xml_xslt30_is_collation(Xslt30Compiler *c, const char *uri)
{
    for (size_t i = 0; i < c->settings->num_collation_aliases; i++)
    {
        if (!strcmp(c->settings->collation_aliases[i].uri, uri)) return true;
    }
    Xp3Collation collation;
    char error[256];
    return xp3_collation_parse(uri, &collation, error, sizeof(error));
}

/** Add the namespaces that the element declares, an inner declaration replaces an outer one. */
static void x30_add_namespaces(Xslt30Compiler *c, const XMQNode *node, Xslt30Static *st)
{
    size_t n = st->xpath.num_namespaces, num = 0;
    for (XmlNs *ns = xml_node_first_ns_decl(node); ns; ns = xml_ns_next_decl(ns)) num++;
    XmlXPathNamespace *all = (XmlXPathNamespace*)xml_xslt30_alloc(c, (n + num) * sizeof(XmlXPathNamespace));
    if (n) memcpy(all, st->xpath.namespaces, n * sizeof(XmlXPathNamespace));
    for (XmlNs *ns = xml_node_first_ns_decl(node); ns; ns = xml_ns_next_decl(ns))
    {
        const char *prefix = xml_ns_prefix(ns), *uri = xml_ns_uri(ns);
        uri = xml_xslt30_strdup(c, uri ? uri : "");
        if (!prefix || !*prefix)
        {
            st->default_ns = *uri ? uri : NULL;
            continue;
        }
        size_t i = 0;
        while (i < n && strcmp(all[i].prefix, prefix)) i++;
        all[i].prefix = xml_xslt30_strdup(c, prefix);
        all[i].uri = uri;
        if (i == n) n++;
    }
    st->xpath.namespaces = all;
    st->xpath.num_namespaces = n;
}

static bool x30_has_uri(const char *const *list, size_t n, const char *uri)
{
    for (size_t i = 0; i < n; i++) if (!strcmp(list[i], uri)) return true;
    return false;
}

/** Add the namespaces of a list of prefixes to a list that is copied first. */
static void x30_add_prefixes(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *prefixes,
                             bool exclude, const char ***list, size_t *num)
{
    const char *p = prefixes, *t;
    size_t max = *num + st->xpath.num_namespaces + 1;
    for (const char *q = prefixes; *q; q++) max++;
    const char **all = (const char**)xml_xslt30_alloc(c, max * sizeof(const char*));
    if (*num) memcpy(all, *list, *num * sizeof(const char*));
    size_t n = *num;
    bool is_first = true;
    while ((t = xml_xslt30_token(c, &p)))
    {
        if (exclude && !strcmp(t, "#all"))
        {
            if (!is_first || !x30_is_blank(p)) xml_xslt30_raise(c, node, "XTSE0020", "#all must be alone in exclude-result-prefixes");
            for (size_t i = 0; i < st->xpath.num_namespaces; i++) all[n++] = st->xpath.namespaces[i].uri;
            if (st->default_ns) all[n++] = st->default_ns;
            break;
        }
        is_first = false;
        const char *uri;
        if (!strcmp(t, "#default"))
        {
            uri = st->default_ns;
            if (!uri) xml_xslt30_raise(c, node, exclude ? "XTSE0809" : "XTSE1430", "there is no default namespace for #default");
        }
        else uri = xml_xslt30_prefix(st, t);
        if (!uri) xml_xslt30_raise(c, node, exclude ? "XTSE0808" : "XTSE1430", "the prefix %s is not declared", t);
        if (!exclude && xml_xslt30_is_reserved(uri))
        {
            xml_xslt30_raise(c, node, "XTSE0085", "the namespace %s is not for extension elements", uri);
        }
        if (!x30_has_uri(all, n, uri)) all[n++] = uri;
    }
    *list = all;
    *num = n;
}

const Xslt30Static *xml_xslt30_static(Xslt30Compiler *c, XMQNode *node, const Xslt30Static *parent)
{
    const char *ns = xml_xslt30_is_xsl(node) ? NULL : XSLT30_NS;
    bool same = parent != NULL && !xml_node_first_ns_decl(node);
    for (XMQAttr *a = xml_node_first_attr(node); a && same; a = xml_attr_next(a))
    {
        const char *uri = xml_node_ns_uri(xml_attr_node(a));
        if (uri && !*uri) uri = NULL;
        if (x30_same(uri, ns) && xml_xslt30_is_standard_attr(xml_attr_name(a))) same = false;
        else if (uri && !strcmp(uri, X30_XML_NS) && !strcmp(xml_attr_name(a), "base")) same = false;
    }
    if (same) return parent;

    Xslt30Static *st = (Xslt30Static*)xml_xslt30_alloc(c, sizeof(Xslt30Static));
    if (parent) *st = *parent;
    else
    {
        st->package = c->package;
        st->xpath.no_predeclared = true;
        st->xpath.names = &c->package->names;
        st->xpath.collation_aliases = c->settings->collation_aliases;
        st->xpath.num_collation_aliases = c->settings->num_collation_aliases;
        st->xpath.base_uri = xml_xslt30_strdup(c, x30_module_uri(node));
        st->default_mode.local = "#unnamed";
        st->version = 3.0;
    }
    x30_add_namespaces(c, node, st);

    const char *v = xml_xslt30_dom_attr(c, node, "base", X30_XML_NS);
    if (v) st->xpath.base_uri = xml_xslt30_resolve(c, node, v, st->xpath.base_uri);
    if ((v = xml_xslt30_dom_attr(c, node, "version", ns)) && !xml_xslt30_is_element(node, "output"))
    {
        v = xml_xslt30_trim(c, v);
        Xp3Dec d;
        if (xp3_dec_parse(v, strlen(v), false, &d) != XP3_DEC_OK) xml_xslt30_raise(c, node, "XTSE0110", "the version \"%s\" is not a decimal number", v);
        st->version = xp3_dec_to_double(d);
    }
    if ((v = xml_xslt30_dom_attr(c, node, "xpath-default-namespace", ns))) st->xpath.default_element_namespace = v;
    if ((v = xml_xslt30_dom_attr(c, node, "expand-text", ns)))
    {
        int b = xml_xslt30_bool(xml_xslt30_trim(c, v));
        if (b < 0) xml_xslt30_raise(c, node, "XTSE0020", "expand-text=\"%s\" must be yes or no", v);
        st->expand_text = b == 1;
    }
    if ((v = xml_xslt30_dom_attr(c, node, "default-mode", ns)))
    {
        v = xml_xslt30_trim(c, v);
        st->default_mode.uri = NULL;
        if (!strcmp(v, "#unnamed")) st->default_mode.local = "#unnamed";
        else st->default_mode = xml_xslt30_name(c, node, st, v);
    }
    if ((v = xml_xslt30_dom_attr(c, node, "default-collation", ns)))
    {
        const char *p = v, *t;
        bool found = false;
        while (!found && (t = xml_xslt30_token(c, &p)))
        {
            t = xml_xslt30_resolve(c, node, t, st->xpath.base_uri);
            if (!xml_xslt30_is_collation(c, t)) continue;
            st->xpath.default_collation = t;
            found = true;
        }
        if (!found) xml_xslt30_raise(c, node, "XTSE0125", "there is no collation in default-collation=\"%s\" that is supported", v);
    }
    if ((v = xml_xslt30_dom_attr(c, node, "default-validation", ns)))
    {
        v = xml_xslt30_trim(c, v);
        if (!strcmp(v, "strict") || !strcmp(v, "lax")) xml_xslt30_raise(c, node, "XTSE1660", "default-validation=\"%s\" needs a schema aware processor", v);
        if (strcmp(v, "preserve") && strcmp(v, "strip")) xml_xslt30_raise(c, node, "XTSE0020", "default-validation=\"%s\" must be preserve or strip", v);
    }
    if ((v = xml_xslt30_dom_attr(c, node, "extension-element-prefixes", ns)))
    {
        x30_add_prefixes(c, node, st, v, false, &st->extensions, &st->num_extensions);
    }
    if ((v = xml_xslt30_dom_attr(c, node, "exclude-result-prefixes", ns)))
    {
        x30_add_prefixes(c, node, st, v, true, &st->excluded, &st->num_excluded);
    }
    return st;
}

// The functions of static expressions ////////////////////////////////////////////////////

enum
{
    X30_F_SYSTEM_PROPERTY, X30_F_AVAILABLE_SYSTEM_PROPERTIES, X30_F_ELEMENT_AVAILABLE, X30_F_FUNCTION_AVAILABLE,
    X30_F_TYPE_AVAILABLE, X30_F_NOT_STATIC,
};

/** The functions that XSLT adds to those of XPath. The kinds before X30_F_NOT_STATIC can be
    called in a static expression. A function with an error code must not be called in a
    pattern. */
struct Xslt30SystemFunction
{
    const char *name;
    size_t arity;
    const char *result;
    const char *params[3];
    const char *pattern_error;
    int kind;
};

static const Xslt30SystemFunction x30_functions[] =
{
    { "system-property", 1, "xs:string", { "xs:string" }, NULL, X30_F_SYSTEM_PROPERTY },
    { "available-system-properties", 0, "xs:QName*", { NULL }, NULL, X30_F_AVAILABLE_SYSTEM_PROPERTIES },
    { "element-available", 1, "xs:boolean", { "xs:string" }, NULL, X30_F_ELEMENT_AVAILABLE },
    { "function-available", 1, "xs:boolean", { "xs:string" }, NULL, X30_F_FUNCTION_AVAILABLE },
    { "function-available", 2, "xs:boolean", { "xs:string", "xs:integer" }, NULL, X30_F_FUNCTION_AVAILABLE },
    { "type-available", 1, "xs:boolean", { "xs:string" }, NULL, X30_F_TYPE_AVAILABLE },
    { "accumulator-after", 1, "item()*", { "xs:string" }, NULL, X30_F_NOT_STATIC },
    { "accumulator-before", 1, "item()*", { "xs:string" }, NULL, X30_F_NOT_STATIC },
    { "copy-of", 0, "item()*", { NULL }, NULL, X30_F_NOT_STATIC },
    { "copy-of", 1, "item()*", { "item()*" }, NULL, X30_F_NOT_STATIC },
    { "current", 0, "item()", { NULL }, NULL, X30_F_NOT_STATIC },
    { "current-group", 0, "item()*", { NULL }, "XTSE1060", X30_F_NOT_STATIC },
    { "current-grouping-key", 0, "xs:anyAtomicType*", { NULL }, "XTSE1070", X30_F_NOT_STATIC },
    { "current-merge-group", 0, "item()*", { NULL }, "XTSE3470", X30_F_NOT_STATIC },
    { "current-merge-group", 1, "item()*", { "xs:string" }, "XTSE3470", X30_F_NOT_STATIC },
    { "current-merge-key", 0, "xs:anyAtomicType*", { NULL }, "XTSE3500", X30_F_NOT_STATIC },
    { "current-output-uri", 0, "xs:anyURI?", { NULL }, NULL, X30_F_NOT_STATIC },
    { "document", 1, "node()*", { "item()*" }, NULL, X30_F_NOT_STATIC },
    { "document", 2, "node()*", { "item()*", "node()" }, NULL, X30_F_NOT_STATIC },
    { "key", 2, "node()*", { "xs:string", "xs:anyAtomicType*" }, NULL, X30_F_NOT_STATIC },
    { "key", 3, "node()*", { "xs:string", "xs:anyAtomicType*", "node()" }, NULL, X30_F_NOT_STATIC },
    { "regex-group", 1, "xs:string", { "xs:integer" }, NULL, X30_F_NOT_STATIC },
    { "snapshot", 0, "item()*", { NULL }, NULL, X30_F_NOT_STATIC },
    { "snapshot", 1, "item()*", { "item()*" }, NULL, X30_F_NOT_STATIC },
    { "stream-available", 1, "xs:boolean", { "xs:string?" }, NULL, X30_F_NOT_STATIC },
    { "unparsed-entity-public-id", 1, "xs:string", { "xs:string" }, NULL, X30_F_NOT_STATIC },
    { "unparsed-entity-public-id", 2, "xs:string", { "xs:string", "node()" }, NULL, X30_F_NOT_STATIC },
    { "unparsed-entity-uri", 1, "xs:anyURI", { "xs:string" }, NULL, X30_F_NOT_STATIC },
    { "unparsed-entity-uri", 2, "xs:anyURI", { "xs:string", "node()" }, NULL, X30_F_NOT_STATIC },
};

#define X30_NUM_FUNCTIONS (sizeof(x30_functions) / sizeof(x30_functions[0]))

static const struct { const char *name, *value; } x30_properties[] =
{
    { "version", "3.0" },
    { "vendor", "libxmq" },
    { "vendor-url", "https://libxmq.org" },
    { "product-name", "libxmq" },
    { "product-version", "3.0" },
    { "is-schema-aware", "no" },
    { "supports-serialization", "yes" },
    { "supports-backwards-compatibility", "no" },
    { "supports-namespace-axis", "no" },
    { "supports-streaming", "no" },
    { "supports-dynamic-evaluation", "yes" },
    { "supports-higher-order-functions", "yes" },
    { "xpath-version", "3.1" },
    { "xsd-version", "1.0" },
};

#define X30_NUM_PROPERTIES (sizeof(x30_properties) / sizeof(x30_properties[0]))

/** Compile a type of a function once, NULL is item()*. */
static const Xp3Expr *x30_function_type(Xslt30Compiler *c, size_t index, const char *text)
{
    if (c->types[index]) return c->types[index];
    Xp3Error e;
    Xp3Expr *t = xp3_compile_type(text, c->plain, &e);
    if (t) c->types[index] = x30_keep_expr(c, t);
    return t;
}

static const Xp3HostFunction *x30_system_function(Xslt30Compiler *c, const char *local, size_t arity)
{
    for (size_t i = 0; i < X30_NUM_FUNCTIONS; i++)
    {
        const Xslt30SystemFunction *f = &x30_functions[i];
        if (f->arity != arity || strcmp(f->name, local)) continue;
        if (c->is_static && f->kind == X30_F_NOT_STATIC) return NULL;
        if (c->in_pattern && f->pattern_error) c->pattern_error = f->pattern_error;
        Xp3HostFunction *h = &c->s->system_functions[i];
        if (!h->param_types)
        {
            const Xp3Expr **params = (const Xp3Expr**)xml_xslt30_alloc(c, 3 * sizeof(Xp3Expr*));
            for (size_t p = 0; p < f->arity; p++) params[p] = x30_function_type(c, i * 4 + p, f->params[p]);
            h->id = i;
            h->param_types = params;
            h->result_type = x30_function_type(c, i * 4 + 3, f->result);
        }
        return h;
    }
    return NULL;
}

bool xml_xslt30_runtime_name(Xslt30Compiler *c, const char *s, const char *default_uri, const char *code,
                             Xslt30Name *name, Xp3Error *error)
{
    s = xml_xslt30_trim(c, s);
    const char *brace = !strncmp(s, "Q{", 2) ? strchr(s, '}') : NULL;
    const char *colon = brace ? brace : strchr(s, ':');
    const char *local = colon ? colon + 1 : s;
    bool ok = xml_xslt30_is_ncname(local, strlen(local)) && (!colon || brace || xml_xslt30_is_ncname(s, (size_t)(colon - s)));
    name->uri = default_uri;
    name->local = local;
    if (ok && brace) name->uri = xml_xslt30_strndup(c, s + 2, (size_t)(brace - s - 2));
    else if (ok && colon)
    {
        name->uri = xml_xslt30_prefix(c->static_st, xml_xslt30_strndup(c, s, (size_t)(colon - s)));
        ok = name->uri != NULL;
    }
    if (name->uri && !*name->uri) name->uri = NULL;
    if (ok) return true;
    memset(error, 0, sizeof(*error));
    snprintf(error->code, sizeof(error->code), "%s", code);
    snprintf(error->message, sizeof(error->message), "\"%.100s\" is not a name with a declared prefix", s);
    x30_drop_cut_characters(error->message);
    return false;
}

/** Whether Q{uri}local#arity is a function, or (type) Q{uri}local a type. */
static bool x30_compiles(Xslt30Compiler *c, Xslt30Name name, const char *before, const char *after, bool type)
{
    size_t size = strlen(name.uri ? name.uri : "") + strlen(name.local) + strlen(before) + strlen(after) + 8;
    char *text = (char*)xml_xslt30_alloc(c, size);
    snprintf(text, size, "%sQ{%s}%s%s", before, name.uri ? name.uri : "", name.local, after);
    Xp3Error e;
    Xp3Expr *x = type ? xp3_compile_type(text, &c->static_st->xpath, &e) : xp3_compile(text, &c->static_st->xpath, &e);
    xp3_expr_free(x);
    return x != NULL;
}

/** The functions of XSLT that only depend on the static context, c->static_st. */
static const Xp3Value *x30_static_function(Xslt30Compiler *c, int kind, const Xp3Value *const *args, size_t num_args, Xp3Error *error)
{
    Xp3Ctx *ctx = c->s->ctx;
    Xp3Value *out = xp3_value_new(ctx);
    if (kind == X30_F_AVAILABLE_SYSTEM_PROPERTIES)
    {
        size_t size = X30_NUM_PROPERTIES * 120 + 8;
        char *text = (char*)xml_xslt30_alloc(c, size), *p = text;
        for (size_t i = 0; i < X30_NUM_PROPERTIES; i++)
        {
            p += snprintf(p, size - (size_t)(p - text), "%sfn:QName('%s', 'xsl:%s')", i ? ", " : "", XSLT30_NS, x30_properties[i].name);
        }
        Xp3Expr *e = xp3_compile(text, c->plain, error);
        if (!e) return NULL;
        const Xp3Value *names = xp3_run(ctx, e, NULL, error);
        xp3_expr_free(e);
        return names;
    }
    char *arg = xp3_value_string(ctx, args[0], 0, error);
    if (!arg) return NULL;
    const char *s = xml_xslt30_strdup(c, arg);
    free(arg);
    Xslt30Name name;
    switch (kind)
    {
    case X30_F_SYSTEM_PROPERTY:
    {
        if (!xml_xslt30_runtime_name(c, s, NULL, "XTDE1390", &name, error)) return NULL;
        const char *value = "";
        for (size_t i = 0; name.uri && !strcmp(name.uri, XSLT30_NS) && i < X30_NUM_PROPERTIES; i++)
        {
            if (!strcmp(x30_properties[i].name, name.local)) value = x30_properties[i].value;
        }
        xp3_value_add_string(ctx, out, value);
        break;
    }
    case X30_F_ELEMENT_AVAILABLE:
        if (!xml_xslt30_runtime_name(c, s, c->static_st->default_ns, "XTDE1440", &name, error)) return NULL;
        xp3_value_add_boolean(ctx, out, name.uri && !strcmp(name.uri, XSLT30_NS) && xml_xslt30_find_element(name.local) >= 0 &&
                              strcmp(name.local, "import-schema"));
        break;
    case X30_F_TYPE_AVAILABLE:
        if (!xml_xslt30_runtime_name(c, s, c->static_st->xpath.default_element_namespace, "XTDE1428", &name, error)) return NULL;
        xp3_value_add_boolean(ctx, out, x30_compiles(c, name, "", "", true) || x30_compiles(c, name, "element(*, ", ")", true));
        break;
    default:
    {
        if (!xml_xslt30_runtime_name(c, s, X30_FN_NS, "XTDE1400", &name, error)) return NULL;
        bool found = false;
        char arity[32];
        if (num_args > 1)
        {
            char *n = xp3_value_string(ctx, args[1], 0, error);
            if (!n) return NULL;
            snprintf(arity, sizeof(arity), "#%s", n);
            free(n);
            found = arity[1] != '-' && x30_compiles(c, name, "", arity, false);
        }
        else
        {
            for (int n = 0; n <= 10 && !found; n++)
            {
                snprintf(arity, sizeof(arity), "#%d", n);
                found = x30_compiles(c, name, "", arity, false);
            }
        }
        xp3_value_add_boolean(ctx, out, found);
        break;
    }
    }
    return out;
}

// The variables and functions of the expressions /////////////////////////////////////////

/** Whether a is a level around b. */
static bool x30_is_outer_level(const Xslt30Level *a, const Xslt30Level *b)
{
    for (b = b->parent; b; b = b->parent) if (a == b) return true;
    return false;
}

/** The static variable with the name that has the highest precedence of those read so far. */
static Xslt30Declaration *x30_static_variable(Xslt30Compiler *c, Xslt30Name name)
{
    Xslt30Declaration *best = NULL;
    for (Xslt30Declaration *d = c->first; d; d = d->next)
    {
        if (!d->component || !xml_xslt30_same_name(d->component->name, name)) continue;
        if (((const Xslt30Static*)xml_node_user_data(d->node))->package != c->package) continue;
        if (!best || !x30_is_outer_level(best->level, d->level)) best = d;
    }
    return best;
}

static bool x30_find_variable(void *data, const char *uri, const char *local, size_t *id)
{
    const Xslt30Package *package = (const Xslt30Package*)data;
    Xslt30Compiler *c = (Xslt30Compiler*)package->compiler;
    Xslt30Name name = { uri, local };
    if (c->is_static)
    {
        Xslt30Declaration *d = x30_static_variable(c, name);
        if (!d) return false;
        *id = d->component->global << 1 | 1;
        return true;
    }
    for (Xslt30Local *l = c->scope; l; l = l->outer)
    {
        if (!xml_xslt30_same_name(l->name, name)) continue;
        *id = l->slot << 1;
        return true;
    }
    const Xslt30Component *g;
    if (uri && !strcmp(uri, XSLT30_NS) && !strcmp(local, "original")) g = xml_xslt30_original(c, XSLT30_C_VARIABLE, &c->original_code, &c->original_message);
    else g = xml_xslt30_bind(c->s, package, XSLT30_C_VARIABLE, name, 0);
    // A global variable is not in scope in its own declaration.
    if (!g || g == c->component) return false;
    *id = g->global << 1 | 1;
    return true;
}

static const Xp3HostFunction *x30_find_function(void *data, const char *uri, const char *local, size_t arity)
{
    const Xslt30Package *package = (const Xslt30Package*)data;
    Xslt30Compiler *c = (Xslt30Compiler*)package->compiler;
    if (!uri) return NULL;
    if (!strcmp(uri, X30_FN_NS)) return x30_system_function(c, local, arity);
    if (c->is_static) return NULL;
    Xslt30Name name = { uri, local };
    const Xslt30Component *f;
    if (!strcmp(uri, XSLT30_NS) && !strcmp(local, "original"))
    {
        f = xml_xslt30_original(c, XSLT30_C_FUNCTION, &c->original_code, &c->original_message);
        if (!f || f->arity != arity) return NULL;
    }
    else f = xml_xslt30_bind(c->s, package, XSLT30_C_FUNCTION, name, arity);
    return f ? &f->function : NULL;
}

static const Xp3Value *x30_static_value(void *data, size_t id, Xp3Error *error)
{
    (void)error;
    return ((Xslt30Compiler*)data)->s->globals[XSLT30_ID_INDEX(id)]->value;
}

static const Xp3Value *x30_static_call(void *data, size_t id, const Xp3Value *const *args, size_t num_args,
                                       const Xp3ContextItem *context, Xp3Error *error)
{
    (void)context;
    return x30_static_function((Xslt30Compiler*)data, x30_functions[id].kind, args, num_args, error);
}

static const Xp3HostFunction *x30_find_at_run_time(void *data, const char *uri, const char *local, size_t arity)
{
    const Xslt30Package *package = (const Xslt30Package*)data;
    const Xslt30Stylesheet *s = package->s;
    if (!uri) return NULL;
    for (size_t i = 0; !strcmp(uri, X30_FN_NS) && i < X30_NUM_FUNCTIONS; i++)
    {
        if (x30_functions[i].arity == arity && !strcmp(x30_functions[i].name, local)) return &s->system_functions[i];
    }
    // Only the components of the package itself, an abstract one is not there.
    Xslt30Name name = { uri, local };
    for (const Xslt30Component *f = s->first; f; f = f->next)
    {
        if (f->kind != XSLT30_C_FUNCTION || f->package != package || f->overridden || f->arity != arity) continue;
        if (xml_xslt30_same_name(f->name, name)) return f->visibility != XSLT30_VIS_ABSTRACT ? &f->function : NULL;
    }
    return NULL;
}

const Xp3HostFunction *xml_xslt30_evaluate_function(const Xslt30Package *package, const char *uri, const char *local, size_t arity, bool compiling)
{
    // The functions of XSLT, eg current() and document(), are not there: a call of one is a static
    // error, and fn:function-lookup gives a function that fails.
    static const Xp3HostFunction unavailable = { XSLT30_UNAVAILABLE_FUNCTION, NULL, NULL };
    if (!uri) return NULL;
    if (!strcmp(uri, X30_FN_NS))
    {
        if (compiling) return NULL;
        for (size_t i = 0; i < X30_NUM_FUNCTIONS; i++)
        {
            if (x30_functions[i].arity == arity && !strcmp(x30_functions[i].name, local)) return &unavailable;
        }
        return NULL;
    }
    Xslt30Name name = { uri, local };
    for (const Xslt30Component *f = package->s->first; f; f = f->next)
    {
        if (f->kind != XSLT30_C_FUNCTION || f->package != package || f->overridden || f->arity != arity) continue;
        if (!xml_xslt30_same_name(f->name, name)) continue;
        return f->visibility == XSLT30_VIS_PUBLIC || f->visibility == XSLT30_VIS_FINAL ? &f->function : NULL;
    }
    return NULL;
}

void xml_xslt30_finish_names(Xslt30Compiler *c)
{
    for (size_t i = 0; i < X30_NUM_FUNCTIONS; i++) x30_system_function(c, x30_functions[i].name, x30_functions[i].arity);
    for (Xslt30Package *p = c->s->top; p; p = p->next)
    {
        p->names.find_variable = NULL;
        p->names.find_function = x30_find_at_run_time;
        p->compiler = NULL;
    }
}

/** Make a package, it comes after the packages that are already there. */
static Xslt30Package *x30_new_package(Xslt30Compiler *c, Xslt30Package *user, const XMQNode *use)
{
    Xslt30Package *p = (Xslt30Package*)xml_xslt30_alloc(c, sizeof(Xslt30Package));
    p->user = user;
    p->use = use;
    p->version = "1";
    p->default_mode.local = "#unnamed";
    p->s = c->s;
    p->compiler = c;
    p->names.data = p;
    p->names.find_variable = x30_find_variable;
    p->names.find_function = x30_find_function;
    Xslt30Package **end = &c->s->top;
    while (*end) end = &(*end)->next;
    *end = p;
    if (user)
    {
        Xslt30Package **u = &user->first_used;
        while (*u) u = &(*u)->next_used;
        *u = p;
    }
    return p;
}

const char *xml_xslt30_function_name(size_t id)
{
    return x30_functions[id].name;
}

const Xp3Value *xml_xslt30_static_call(Xslt30Compiler *c, size_t id, const Xp3Value *const *args, size_t num_args, bool *found, Xp3Error *error)
{
    *found = x30_functions[id].kind != X30_F_NOT_STATIC;
    return *found ? x30_static_function(c, x30_functions[id].kind, args, num_args, error) : NULL;
}

void xml_xslt30_set_names(Xslt30Compiler *c)
{
    c->host.data = c;
    c->host.variable = x30_static_value;
    c->host.call = x30_static_call;
    c->s->system_functions = (Xp3HostFunction*)xml_xslt30_alloc(c, X30_NUM_FUNCTIONS * sizeof(Xp3HostFunction));
    c->plain = (Xp3Settings*)xml_xslt30_alloc(c, sizeof(Xp3Settings));
    c->types = (const Xp3Expr**)xml_xslt30_alloc(c, X30_NUM_FUNCTIONS * 4 * sizeof(Xp3Expr*));
}

// Static expressions /////////////////////////////////////////////////////////////////////

static const Xp3Value *x30_run_static(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const Xp3Expr *e)
{
    Xp3Error error;
    c->static_st = st;
    const Xp3Value *v = xp3_run(c->s->ctx, e, NULL, &error);
    if (!v) xml_xslt30_raise_error(c, node, &error);
    return v;
}

/** The value of a shadow attribute. */
static const char *x30_shadow_value(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text)
{
    const Xslt30Part *parts;
    size_t n = xml_xslt30_template(c, node, st, text, &parts);
    // Run the expressions before the value is allocated: an error raises (longjmp), which
    // would leak it.
    const Xp3Value **vs = (const Xp3Value**)xml_xslt30_alloc(c, (n ? n : 1) * sizeof(const Xp3Value*));
    for (size_t i = 0; i < n; i++)
    {
        vs[i] = parts[i].expr ? x30_run_static(c, node, st, parts[i].expr) : NULL;
    }
    char *value = NULL;
    size_t len = 0;
    for (size_t i = 0; i < n; i++)
    {
        const Xp3Value *v = vs[i];
        size_t num = v ? xp3_value_size(v) : 1;
        for (size_t k = 0; k < num; k++)
        {
            Xp3Error error;
            char *s = v ? xp3_value_string(c->s->ctx, v, k, &error) : strdup(parts[i].text);
            size_t sn = s ? strlen(s) : 0;
            char *more = s ? (char*)realloc(value, len + sn + 2) : NULL;
            if (!more)
            {
                free(value);
                free(s);
                if (!s && v) xml_xslt30_raise_error(c, node, &error);
                xml_xslt30_raise(c, node, "XTDE0000", "out of memory");
            }
            value = more;
            if (k) value[len++] = ' ';
            memcpy(value + len, s, sn + 1);
            len += sn;
            free(s);
        }
    }
    const char *r = xml_xslt30_strdup(c, value ? value : "");
    free(value);
    return r;
}

/** Replace the shadow attributes _name of an XSLT element with the attributes name. */
static void x30_shadow_attributes(Xslt30Compiler *c, XMQNode *node, const Xslt30Static *parent)
{
    size_t n = 0;
    for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
    {
        if (!xml_node_ns(xml_attr_node(a)) && xml_attr_name(a)[0] == '_' && xml_attr_name(a)[1]) n++;
    }
    if (!n) return;
    const char **names = (const char**)xml_xslt30_alloc(c, n * sizeof(const char*));
    const char **values = (const char**)xml_xslt30_alloc(c, n * sizeof(const char*));
    size_t i = 0;
    for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
    {
        if (xml_node_ns(xml_attr_node(a)) || xml_attr_name(a)[0] != '_' || !xml_attr_name(a)[1]) continue;
        names[i] = xml_xslt30_strdup(c, xml_attr_name(a));
        values[i++] = x30_attr_value(c, a);
    }
    for (i = 0; i < n; i++)
    {
        xml_node_remove_attr(node, names[i], NULL);
        xml_node_remove_attr(node, names[i] + 1, NULL);
    }
    const Xslt30Static *st = xml_xslt30_static(c, node, parent);
    for (i = 0; i < n; i++) xml_node_set_attr(node, names[i] + 1, NULL, x30_shadow_value(c, node, st, values[i]));
}

/** Whether use-when excludes the element. */
static bool x30_is_excluded(Xslt30Compiler *c, XMQNode *node, const Xslt30Static *st)
{
    const char *text = xml_xslt30_dom_attr(c, node, "use-when", xml_xslt30_is_xsl(node) ? NULL : XSLT30_NS);
    if (!text) return false;
    // Static expressions do not use the default collation.
    Xslt30Static *plain = (Xslt30Static*)xml_xslt30_alloc(c, sizeof(Xslt30Static));
    *plain = *st;
    plain->xpath.default_collation = NULL;
    Xp3Expr *e = xml_xslt30_expr(c, node, plain, text, false);
    Xp3Error error;
    bool result = false;
    c->static_st = st;
    if (!xp3_run_boolean(c->s->ctx, e, NULL, &result, &error)) xml_xslt30_raise_error(c, node, &error);
    return !result;
}

/** Evaluate the shadow attributes and use-when of the element. Its static context becomes the
    user data of the node. Returns false when the element is excluded. */
static bool x30_prepare(Xslt30Compiler *c, XMQNode *node, const Xslt30Static *parent)
{
    if (xml_xslt30_is_xsl(node)) x30_shadow_attributes(c, node, parent);
    const Xslt30Static *st = xml_xslt30_static(c, node, parent);
    xml_node_set_user_data(node, (void*)st);
    return !x30_is_excluded(c, node, st);
}

static void x30_drop(XMQNode *node)
{
    xml_node_unlink(node);
    xml_node_free(node);
}

static void x30_prepare_children(Xslt30Compiler *c, XMQNode *node, int depth)
{
    if (depth > X30_MAX_DEPTH) xml_xslt30_raise(c, node, "XTDE0000", "the elements of the stylesheet are nested too deep");
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(node);
    XMQNode *next;
    for (XMQNode *n = xml_node_first_child(node); n; n = next)
    {
        next = xml_node_next(n);
        if (xml_node_kind(n) != XML_DOM_ELEMENT) continue;
        if (x30_prepare(c, n, st)) x30_prepare_children(c, n, depth + 1);
        else x30_drop(n);
    }
}

// Whitespace /////////////////////////////////////////////////////////////////////////////

static bool x30_is_one_of(const XMQNode *node, const char *const *names)
{
    for (; node && *names; names++) if (xml_xslt30_is_element(node, *names)) return true;
    return false;
}

/** Remove the comments and processing instructions and the whitespace text nodes that are not
    part of the stylesheet, and merge the text nodes. */
static void x30_strip(Xslt30Compiler *c, XMQNode *node, bool preserve, int depth)
{
    static const char *const never[] =
    {
        "accumulator", "analyze-string", "apply-imports", "apply-templates", "attribute-set", "call-template", "character-map",
        "choose", "evaluate", "fork", "merge", "merge-source", "mode", "next-iteration", "next-match", "override", "package",
        "stylesheet", "transform", "use-package", NULL
    };
    static const char *const before[] = { "param", "sort", "context-item", "on-completion", NULL };

    if (depth > X30_MAX_DEPTH) xml_xslt30_raise(c, node, "XTDE0000", "the elements of the stylesheet are nested too deep");
    if (xml_node_kind(node) == XML_DOM_ELEMENT)
    {
        const char *space = xml_xslt30_dom_attr(c, node, "space", X30_XML_NS);
        if (space && !strcmp(space, "preserve")) preserve = true;
        if (space && !strcmp(space, "default")) preserve = false;
    }
    XMQNode *next;
    for (XMQNode *n = xml_node_first_child(node); n; n = next)
    {
        next = xml_node_next(n);
        if (xml_node_kind(n) == XML_DOM_ELEMENT) continue;
        XMQNode *prev = xml_node_prev(n);
        bool merge = x30_is_text(n) && prev && x30_is_text(prev);
        if (x30_is_text(n) && !merge) continue;
        if (merge) xml_node_append_content(prev, xml_node_content(n), strlen(xml_node_content(n)));
        x30_drop(n);
    }
    bool is_text = xml_xslt30_is_element(node, "text");
    bool is_never = x30_is_one_of(node, never);
    for (XMQNode *n = xml_node_first_child(node); n; n = next)
    {
        next = xml_node_next(n);
        if (xml_node_kind(n) == XML_DOM_ELEMENT)
        {
            x30_strip(c, n, preserve, depth + 1);
            continue;
        }
        const char *text = xml_node_content(n);
        if (!text || !*text) x30_drop(n);
        else if (!is_text && x30_is_blank(text) &&
                 (!preserve || is_never || x30_is_one_of(next, before) || xml_xslt30_is_element(xml_node_prev(n), "catch"))) x30_drop(n);
    }
}

// Static variables ///////////////////////////////////////////////////////////////////////

/** Whether two values have the same items. */
static bool x30_identical(Xslt30Compiler *c, const Xp3Value *a, const Xp3Value *b)
{
    if (xp3_value_size(a) != xp3_value_size(b)) return false;
    for (size_t i = 0; i < xp3_value_size(a); i++)
    {
        if (strcmp(xp3_value_type(a, i), xp3_value_type(b, i)) || xp3_value_node(a, i) != xp3_value_node(b, i)) return false;
        if (xp3_value_node(a, i)) continue;
        char *s = xp3_value_string(c->s->ctx, a, i, NULL), *t = xp3_value_string(c->s->ctx, b, i, NULL);
        bool same = s && t && !strcmp(s, t);
        free(s);
        free(t);
        if (!same) return false;
    }
    return true;
}

static const Xslt30StaticParam *x30_find_param(Xslt30Compiler *c, Xslt30Name name)
{
    for (size_t i = 0; i < c->settings->num_static_params; i++)
    {
        const Xslt30StaticParam *p = &c->settings->static_params[i];
        Xslt30Name n = { p->uri && *p->uri ? p->uri : NULL, p->local };
        if (xml_xslt30_same_name(n, name)) return p;
    }
    return NULL;
}

void xml_xslt30_add_global(Xslt30Compiler *c, Xslt30Component *g)
{
    Xslt30Stylesheet *s = c->s;
    if (s->num_globals == s->cap_globals)
    {
        size_t cap = s->cap_globals ? 2 * s->cap_globals : 32;
        Xslt30Component **all = (Xslt30Component**)xml_xslt30_alloc(c, cap * sizeof(Xslt30Component*));
        if (s->num_globals) memcpy(all, s->globals, s->num_globals * sizeof(Xslt30Component*));
        s->globals = all;
        s->cap_globals = cap;
    }
    g->global = s->num_globals;
    s->globals[s->num_globals++] = g;
}

/** Evaluate a static variable or parameter. */
static void x30_static_declaration(Xslt30Compiler *c, Xslt30Declaration *d)
{
    XMQNode *node = d->node;
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(node);
    bool is_param = xml_xslt30_is_element(node, "param");
    const char *name = xml_xslt30_dom_attr(c, node, "name", NULL);
    const char *select = xml_xslt30_dom_attr(c, node, "select", NULL);
    const char *as = xml_xslt30_dom_attr(c, node, "as", NULL);
    const char *required = xml_xslt30_dom_attr(c, node, "required", NULL);
    const char *visibility = xml_xslt30_dom_attr(c, node, "visibility", NULL);
    if (!name) xml_xslt30_raise(c, node, "XTSE0010", "xsl:%s must have the attribute name", xml_node_name(node));
    Xslt30Component *v = (Xslt30Component*)xml_xslt30_alloc(c, sizeof(Xslt30Component));
    v->kind = XSLT30_C_VARIABLE;
    v->name = xml_xslt30_name(c, node, st, name);
    v->node = node;
    if (xml_node_first_child(node)) xml_xslt30_raise(c, node, select ? "XTSE0620" : "XTSE0010", "the static variable $%s must be empty", name);
    if (!is_param && !select) xml_xslt30_raise(c, node, "XTSE0010", "the static variable $%s must have the attribute select", name);
    if (!is_param && visibility && strcmp(xml_xslt30_trim(c, visibility), "private"))
    {
        xml_xslt30_raise(c, node, "XTSE0020", "the visibility of the static variable $%s must be private", name);
    }
    bool is_required = is_param && required && xml_xslt30_bool(xml_xslt30_trim(c, required)) == 1;
    if (is_required && select) xml_xslt30_raise(c, node, "XTSE0010", "the required parameter $%s must not have the attribute select", name);

    const Xslt30StaticParam *param = is_param ? x30_find_param(c, v->name) : NULL;
    const Xp3Value *value;
    if (param && param->value) value = param->value;
    else if (param) value = x30_run_static(c, node, st, xml_xslt30_expr(c, node, st, param->select, false));
    else if (is_required) xml_xslt30_raise(c, node, "XTDE0050", "the static parameter $%s must have a value", name);
    else if (select) value = x30_run_static(c, node, st, xml_xslt30_expr(c, node, st, select, false));
    else
    {
        // An empty sequence with a type, else an empty string.
        Xp3Value *empty = xp3_value_new(c->s->ctx);
        if (empty && !as) xp3_value_add_string(c->s->ctx, empty, "");
        value = empty;
    }
    Xp3Error error;
    if (value && as)
    {
        c->is_static = true;
        value = xp3_value_convert(c->s->ctx, value, xml_xslt30_expr(c, node, st, as, true), "value of the variable", &error);
        if (!value)
        {
            // A parameter without a value whose type does not allow that is implicitly required.
            // For the value of xsl:param itself the W3C suite has XTDE0050.
            const char *code = param ? "XTTE0590" : select ? (is_param ? "XTDE0050" : "XTTE0570") : "XTDE0700";
            if (!strcmp(error.code, "XPTY0004")) snprintf(error.code, sizeof(error.code), "%s", code);
            xml_xslt30_raise_error(c, node, &error);
        }
    }
    if (!value) xml_xslt30_raise(c, node, "XTDE0000", "out of memory");
    v->value = value;

    Xslt30Declaration *before = x30_static_variable(c, v->name);
    if (before && before->level != d->level && !x30_is_outer_level(before->level, d->level))
    {
        // The earlier one has a lower precedence.
        if (xml_xslt30_is_element(before->node, "param") != is_param || !x30_identical(c, before->component->value, value))
        {
            xml_xslt30_raise(c, node, "XTSE3450", "the static variable $%s had another value in an imported module", name);
        }
    }
    d->component = v;
    xml_xslt30_add_global(c, v);
}

// Modules ////////////////////////////////////////////////////////////////////////////////

/** The uri of the module made absolute, a path becomes a file: uri. */
static const char *x30_absolute_uri(Xslt30Compiler *c, const char *url)
{
    size_t scheme = strcspn(url, ":/?#");
    if (url[scheme] == ':' && scheme > 0) return url;
    char cwd[4096];
    if (*url == '/') cwd[0] = 0;
    else if (!getcwd(cwd, sizeof(cwd))) return url;
    size_t n = strlen(cwd) + strlen(url) + 2;
    char *path = (char*)xml_xslt30_alloc(c, n);
    snprintf(path, n, "%s%s%s", cwd, *url == '/' ? "" : "/", url);
    char *escaped = xml_uri_escape_str(path, "/:@!$&'()*+,;=-._~");
    if (!escaped) return url;
    n = strlen(escaped) + 8;
    char *uri = (char*)xml_xslt30_alloc(c, n);
    snprintf(uri, n, "file://%s", escaped);
    free(escaped);
    return xml_xslt30_resolve(c, NULL, uri, NULL);
}

/** Read a whole file, NUL terminated. */
static char *x30_read_file(const char *file, size_t *len)
{
    FILE *f = fopen(file, "rb");
    if (!f) return NULL;
    size_t n = 0, cap = 65536;
    char *buf = (char*)malloc(cap + 1);
    while (buf)
    {
        size_t got = fread(buf + n, 1, cap - n, f);
        n += got;
        if (got == 0) break;
        if (n < cap) continue;
        cap *= 2;
        char *more = (char*)realloc(buf, cap + 1);
        if (!more) free(buf);
        buf = more;
    }
    fclose(f);
    if (!buf) return NULL;
    buf[n] = 0;
    *len = n;
    return buf;
}

/** Read a local file, xml or xmq. A file that begins with < is xml, also when its outermost
    element is html. */
XmlDom *xml_xslt30_load_file(const char *uri, XMQPermissions *permissions, XmqReadKind kind, char *message, size_t size)
{
    snprintf(message, size, "it is not a file");
    if (strncmp(uri, "file:", 5)) return NULL;
    const char *path = uri + 5;
    if (!strncmp(path, "//localhost/", 12)) path += 11;
    else if (!strncmp(path, "///", 3)) path += 2;
    char *file = xml_uri_unescape_string(path, -1, NULL);
    size_t len = 0;
    if (file && !xmq_permits_reading(permissions, kind, file))
    {
        free(file);
        snprintf(message, size, "it needs --permit-reading-files");
        return NULL;
    }
    char *buf = file ? x30_read_file(file, &len) : NULL;
    free(file);
    snprintf(message, size, "there is no such file");
    if (!buf) return NULL;
    XmlDom *dom = NULL;
    const char *p = buf;
    if (!strncmp(p, "\xef\xbb\xbf", 3)) p += 3;
    while (x30_is_space(*p)) p++;
    // The bytes fe and ff begin a file in UTF-16, which is xml too.
    if (*p == '<' || (unsigned char)*p >= 0xfe)
    {
        XmlParseSettings ps;
        XmlParseError pe;
        xml_parse_settings_default(&ps);
        memset(&pe, 0, sizeof(pe));
        dom = xml_parse_buffer(buf, buf + len, &ps, &pe);
        if (!dom) snprintf(message, size, "%s", pe.short_message ? pe.short_message : "it is not xml");
        xml_parse_error_free(&pe);
    }
    else
    {
        XMQDoc *doc = NULL;
        if (xmqNewDoc(&doc) == XMQ_OK)
        {
            if (xmqParseBufferWithType(doc, buf, buf + len, NULL, XMQ_CONTENT_DETECT, XMQ_FLAG_TRIM_NONE) == XMQ_OK)
            {
                dom = xmq_get_dom(doc);
                xmq_set_dom(doc, NULL);
            }
            else snprintf(message, size, "%s", xmqDocError(doc) ? xmqDocError(doc) : "it is not xmq");
            xmqFreeDoc(doc);
        }
    }
    free(buf);
    return dom;
}

/** Keep the document with the stylesheet, and prepare it. */
static void x30_own_dom(Xslt30Compiler *c, XmlDom *dom, const char *uri)
{
    XmlDom **doms = (XmlDom**)realloc(c->s->doms, (c->s->num_doms + 1) * sizeof(XmlDom*));
    if (!doms)
    {
        xml_dom_free(dom);
        xml_xslt30_raise(c, NULL, "XTDE0000", "out of memory");
    }
    c->s->doms = doms;
    doms[c->s->num_doms++] = dom;
    xml_dom_set_url(dom, uri);
    XmlParseSettings ps;
    xml_parse_settings_default(&ps);
    XmlParseError pe;
    memset(&pe, 0, sizeof(pe));
    bool ok = xml_expand_entities(dom, NULL, NULL, 1 << 20, &ps, &pe);
    xml_parse_error_free(&pe);
    if (!ok) xml_xslt30_raise(c, xml_dom_root_element(dom), "XTSE0165", "the entities of %s cannot be expanded", uri);
    x30_strip(c, xml_dom_document(dom), false, 0);
}

static XMQNode *x30_find_id(Xslt30Compiler *c, XMQNode *node, const char *id)
{
    const char *v = xml_xslt30_dom_attr(c, node, "id", X30_XML_NS);
    if (!v) v = xml_xslt30_dom_attr(c, node, "id", NULL);
    if (v && !strcmp(xml_xslt30_trim(c, v), id)) return node;
    for (XMQNode *n = xml_node_first_child(node); n; n = xml_node_next(n))
    {
        XMQNode *found = xml_node_kind(n) == XML_DOM_ELEMENT ? x30_find_id(c, n, id) : NULL;
        if (found) return found;
    }
    return NULL;
}

static void x30_read_module(Xslt30Compiler *c, XMQNode *root, const Xslt30Module *module, Xslt30Level *level, int depth);
static void x30_use_package(Xslt30Compiler *c, XMQNode *use, Xslt30Level *level, int depth);

/** Follow the xsl:include or xsl:import. */
static void x30_follow(Xslt30Compiler *c, XMQNode *node, const Xslt30Module *module, Xslt30Level *level, int depth)
{
    bool is_import = xml_xslt30_is_element(node, "import");
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(node);
    const char *href = xml_xslt30_dom_attr(c, node, "href", NULL);
    if (!href) xml_xslt30_raise(c, node, "XTSE0010", "xsl:%s must have the attribute href", xml_node_name(node));
    if (xml_node_first_child(node)) xml_xslt30_raise(c, node, "XTSE0260", "xsl:%s must be empty", xml_node_name(node));
    const char *uri = xml_xslt30_resolve(c, node, xml_xslt30_trim(c, href), st->xpath.base_uri);
    for (const Xslt30Module *m = module; m; m = m->parent)
    {
        if (!strcmp(m->uri, uri)) xml_xslt30_raise(c, node, is_import ? "XTSE0210" : "XTSE0180", "the module %s %ss itself", uri, xml_node_name(node));
    }
    if (depth > X30_MAX_MODULES) xml_xslt30_raise(c, node, "XTSE0165", "the modules are nested too deep");
    const char *hash = strchr(uri, '#');
    const char *file = hash ? xml_xslt30_strndup(c, uri, (size_t)(hash - uri)) : uri;
    char message[256] = "it cannot be read";
    bool loads = c->settings->loader && xmq_permissions_uses_loader(c->settings->permissions, file);
    XmlDom *dom = loads ? c->settings->loader(c->settings->loader_user_data, file)
                                      : xml_xslt30_load_file(file, c->settings->permissions, XMQ_READ_INCLUDE, message, sizeof(message));
    if (!dom) xml_xslt30_raise(c, node, "XTSE0165", "the module %s cannot be read: %s", file, message);
    x30_own_dom(c, dom, file);
    XMQNode *root = xml_dom_root_element(dom);
    if (root && hash && hash[1]) root = x30_find_id(c, root, hash + 1);
    if (!root) xml_xslt30_raise(c, node, "XTSE0165", "there is no stylesheet %s", uri);
    Xslt30Module *m = (Xslt30Module*)xml_xslt30_alloc(c, sizeof(Xslt30Module));
    m->uri = uri;
    m->parent = module;
    if (!is_import)
    {
        x30_read_module(c, root, m, level, depth + 1);
        return;
    }
    Xslt30Level *l = (Xslt30Level*)xml_xslt30_alloc(c, sizeof(Xslt30Level));
    l->parent = level;
    l->first_precedence = c->last_precedence + 1;
    x30_read_module(c, root, m, l, depth + 1);
    l->precedence = ++c->last_precedence;
}

static Xslt30Declaration *x30_declare(Xslt30Compiler *c, XMQNode *node, const Xslt30Level *level, bool is_root)
{
    Xslt30Declaration *d = (Xslt30Declaration*)xml_xslt30_alloc(c, sizeof(Xslt30Declaration));
    d->node = node;
    d->level = level;
    d->is_root = is_root;
    return d;
}

static void x30_add_declaration(Xslt30Compiler *c, Xslt30Declaration *d)
{
    if (c->last) c->last->next = d;
    else c->first = d;
    c->last = d;
}

/** A copy of the document, which the stylesheet keeps. */
static XmlDom *x30_copy_dom(Xslt30Compiler *c, XmlDom *dom, const char *uri)
{
    XmlDom *copy = xml_dom_new();
    if (!copy) xml_xslt30_raise(c, NULL, "XTDE0000", "out of memory");
    // The entities are declared in the dtd, which is a child of the document.
    for (XMQNode *n = xml_node_first_child(xml_dom_document(dom)); n; n = xml_node_next(n))
    {
        XMQNode *m = xml_node_copy(copy, n, true);
        if (m) xml_node_append_child(xml_dom_document(copy), m);
    }
    for (XMQNode *n = xml_node_first_child(xml_dom_document(copy)); n; n = xml_node_next(n))
    {
        if (xml_node_kind(n) == XML_DOM_ELEMENT) xml_node_reconcile_ns(n);
    }
    x30_own_dom(c, copy, uri);
    return copy;
}

/** Read the package that xsl:use-package uses, then the declarations in its xsl:override. */
static void x30_use_package(Xslt30Compiler *c, XMQNode *use, Xslt30Level *level, int depth)
{
    if ((const void*)level != c->package->level)
    {
        xml_xslt30_raise(c, use, "XTSE3008", "xsl:use-package must be in the principal module of the package or in a module it includes");
    }
    if (depth > X30_MAX_MODULES) xml_xslt30_raise(c, use, "XTSE0165", "the packages are nested too deep");
    Xslt30Expose *accepts = xml_xslt30_read_accepts(c, use);
    const char *name, *version;
    XmlDom *dom = xml_xslt30_find_package(c, use, &name, &version);
    for (const Xslt30Package *p = c->package; p; p = p->user)
    {
        if (p->name && !strcmp(p->name, name) && !strcmp(p->version, version))
        {
            xml_xslt30_raise(c, use, "XTSE3005", "the package %s uses itself", name);
        }
    }
    const char *url = xml_dom_url(dom);
    const char *uri = x30_absolute_uri(c, url && *url ? url : name);
    XmlDom *copy = x30_copy_dom(c, dom, uri);
    Xslt30Package *user = c->package;
    Xslt30Package *p = x30_new_package(c, user, use);
    p->name = name;
    p->version = version;
    p->accepts = accepts;
    Xslt30Module *m = (Xslt30Module*)xml_xslt30_alloc(c, sizeof(Xslt30Module));
    m->uri = uri;
    Xslt30Level *l = (Xslt30Level*)xml_xslt30_alloc(c, sizeof(Xslt30Level));
    l->first_precedence = c->last_precedence + 1;
    p->level = l;
    c->package = p;
    x30_read_module(c, xml_dom_root_element(copy), m, l, depth + 1);
    l->precedence = ++c->last_precedence;
    c->package = user;
    // The children of xsl:override are declarations of the using package.
    for (XMQNode *o = xml_node_first_child(use); o; o = xml_node_next(o))
    {
        if (!xml_xslt30_is_element(o, "override")) continue;
        static const char *const allowed[] = { "template", "function", "variable", "param", "attribute-set", NULL };
        for (XMQNode *n = xml_node_first_child(o); n; n = xml_node_next(n))
        {
            if (xml_node_kind(n) != XML_DOM_ELEMENT) continue;
            bool ok = false;
            for (size_t i = 0; allowed[i] && !ok; i++) ok = xml_xslt30_is_element(n, allowed[i]);
            if (!ok) xml_xslt30_raise(c, n, "XTSE0010", "%s is not allowed in xsl:override", xml_node_name(n));
            Xslt30Declaration *d = x30_declare(c, n, level, false);
            d->overrides = p;
            x30_add_declaration(c, d);
        }
    }
}

static void x30_read_module(Xslt30Compiler *c, XMQNode *root, const Xslt30Module *module, Xslt30Level *level, int depth)
{
    bool is_package = xml_xslt30_is_element(root, "package");
    bool is_included = module->parent != NULL;
    if (!xml_xslt30_is_element(root, "stylesheet") && !xml_xslt30_is_element(root, "transform") && !is_package)
    {
        if (xml_xslt30_is_xsl(root) || !xml_node_get_attr(root, "version", XSLT30_NS))
        {
            xml_xslt30_raise(c, root, is_included && !xml_xslt30_is_xsl(root) ? "XTSE0165" : "XTSE0150",
                             "%s is not a stylesheet and has no attribute xsl:version", xml_node_name(root));
        }
        // A simplified stylesheet, the element is the content of a template with match="/".
        if (!x30_prepare(c, root, NULL)) return;
        x30_prepare_children(c, root, 1);
        x30_add_declaration(c, x30_declare(c, root, level, true));
        return;
    }
    if (is_package && is_included) xml_xslt30_raise(c, root, "XTSE0165", "a package cannot be included or imported");
    bool is_empty = !x30_prepare(c, root, NULL);
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(root);
    if (!is_included)
    {
        const char *declared = is_package ? xml_xslt30_dom_attr(c, root, "declared-modes", NULL) : NULL;
        Xslt30Package *p = c->package;
        p->is_explicit = is_package;
        p->declared_modes = is_package && (!declared || xml_xslt30_bool(xml_xslt30_trim(c, declared)) != 0);
        p->default_mode = st->default_mode;
        if (!p->user)
        {
            c->s->is_package = is_package;
            c->s->default_mode = st->default_mode;
        }
    }
    // The declaration of the root element is for the check of its attributes.
    x30_add_declaration(c, x30_declare(c, root, level, true));
    if (is_empty) return;
    XMQNode *next;
    for (XMQNode *n = xml_node_first_child(root); n; n = next)
    {
        next = xml_node_next(n);
        if (xml_node_kind(n) != XML_DOM_ELEMENT)
        {
            xml_xslt30_raise(c, root, "XTSE0120", "xsl:%s must not have text in it", xml_node_name(root));
        }
        if (!xml_node_ns_uri(n) || !*xml_node_ns_uri(n))
        {
            if (!x30_prepare(c, n, st)) continue;
            xml_xslt30_raise(c, n, "XTSE0130", "the top level element %s must have a namespace", xml_node_name(n));
        }
        // A declaration of a later version is ignored.
        if (xml_xslt30_is_xsl(n) && xml_xslt30_find_element(xml_node_name(n)) < 0 && xml_xslt30_static(c, n, st)->version > 3.0) continue;
        if (!x30_prepare(c, n, st))
        {
            x30_drop(n);
            continue;
        }
        // Other namespaces are user defined data.
        if (!xml_xslt30_is_xsl(n)) continue;
        x30_prepare_children(c, n, 2);
        Xslt30Declaration *d = x30_declare(c, n, level, false);
        if (xml_xslt30_is_element(n, "variable") || xml_xslt30_is_element(n, "param"))
        {
            const char *is_static = xml_xslt30_dom_attr(c, n, "static", NULL);
            if (is_static && xml_xslt30_bool(xml_xslt30_trim(c, is_static)) == 1) x30_static_declaration(c, d);
        }
        x30_add_declaration(c, d);
        if (xml_xslt30_is_element(n, "include") || xml_xslt30_is_element(n, "import")) x30_follow(c, n, module, level, depth);
        if (xml_xslt30_is_element(n, "use-package")) x30_use_package(c, n, level, depth);
    }
}

void xml_xslt30_read_modules(Xslt30Compiler *c, XmlDom *dom)
{
    // The document is changed, so make a copy.
    const char *url = xml_dom_url(dom);
    const char *uri = x30_absolute_uri(c, url && *url ? url : "stylesheet");
    const char *hash = strchr(uri, '#');
    c->package = x30_new_package(c, NULL, NULL);
    XmlDom *copy = x30_copy_dom(c, dom, hash ? xml_xslt30_strndup(c, uri, (size_t)(hash - uri)) : uri);
    XMQNode *root = xml_dom_root_element(copy);
    if (root && hash && hash[1]) root = x30_find_id(c, root, hash + 1);
    if (!root) xml_xslt30_raise(c, NULL, "XTSE0165", "there is no stylesheet %s", uri);

    Xslt30Module *module = (Xslt30Module*)xml_xslt30_alloc(c, sizeof(Xslt30Module));
    module->uri = uri;
    Xslt30Level *level = (Xslt30Level*)xml_xslt30_alloc(c, sizeof(Xslt30Level));
    level->first_precedence = 1;
    c->package->level = level;
    if (xml_xslt30_is_element(root, "package"))
    {
        const char *name = xml_xslt30_dom_attr(c, root, "name", NULL), *version = xml_xslt30_dom_attr(c, root, "package-version", NULL);
        c->package->name = name ? xml_xslt30_trim(c, name) : NULL;
        if (version) c->package->version = xml_xslt30_trim(c, version);
    }
    c->is_static = true;
    x30_read_module(c, root, module, level, 0);
    c->is_static = false;
    level->precedence = ++c->last_precedence;
}

#endif // XML_XSLT30_MODULE_MODULE
