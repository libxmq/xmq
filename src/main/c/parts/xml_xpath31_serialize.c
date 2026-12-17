/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The xml, xhtml, html and text output methods of Serialization 3.1, see
   xml_xpath31_serialize.h. */

#include"xml_xpath31_serialize.h"
#include"xml_xpath31_normalize.h"
#include"xml_html.h"

#include<stdarg.h>
#include<ctype.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<strings.h>

#ifdef XML_XPATH31_SERIALIZE_MODULE

#define XP3_SER_XHTML_NS "http://www.w3.org/1999/xhtml"
#define XP3_SER_SVG_NS "http://www.w3.org/2000/svg"
#define XP3_SER_MATHML_NS "http://www.w3.org/1998/Math/MathML"
#define XP3_SER_XML_NS "http://www.w3.org/XML/1998/namespace"
// The deepest nesting of elements that is serialized.
#define XP3_SER_MAX_DEPTH 10000

// The output buffer and the error ////////////////////////////////////////////////////////

typedef struct
{
    const char *prefix; // NULL for the default namespace.
    const char *uri;    // "" for an undeclaration.
} Xp3SerBinding;

typedef struct
{
    const Xp3SerParams *p;
    char *s;
    size_t n, cap;
    bool failed;
    char *code;
    char *error;
    size_t error_size;
    uint32_t max_cp;
    // The namespace bindings written so far, innermost last.
    Xp3SerBinding *bindings;
    size_t num_bindings, cap_bindings;
    size_t depth;
} Xp3Ser;

static bool xp3_ser_fail(Xp3Ser *w, const char *code, const char *fmt, ...)
{
    if (w->failed) return false;
    w->failed = true;
    snprintf(w->code, 16, "%s", code);
    if (w->error_size)
    {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(w->error, w->error_size, fmt, ap);
        va_end(ap);
    }
    return false;
}

static void xp3_ser_add(Xp3Ser *w, const char *s, size_t len)
{
    if (w->failed) return;
    if (w->n + len + 1 > w->cap)
    {
        size_t cap = w->cap ? w->cap * 2 : 256;
        while (cap < w->n + len + 1) cap *= 2;
        char *t = (char*)realloc(w->s, cap);
        if (!t)
        {
            xp3_ser_fail(w, "XPDY0130", "out of memory");
            return;
        }
        w->s = t;
        w->cap = cap;
    }
    memcpy(w->s + w->n, s, len);
    w->n += len;
    w->s[w->n] = 0;
}

static void xp3_ser_str(Xp3Ser *w, const char *s)
{
    xp3_ser_add(w, s, strlen(s));
}

static void xp3_ser_ref(Xp3Ser *w, uint32_t cp)
{
    char b[16];
    snprintf(b, sizeof(b), "&#x%X;", (unsigned)cp);
    xp3_ser_str(w, b);
}

/** The code point at s and its length in bytes. */
static size_t xp3_ser_char(const char *s, uint32_t *cp)
{
    unsigned char c = (unsigned char)*s;
    size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    uint32_t v = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
    for (size_t i = 1; i < n; i++)
    {
        if (!s[i])
        {
            n = i;
            break;
        }
        v = (v << 6) | ((unsigned char)s[i] & 0x3F);
    }
    *cp = v;
    return n;
}

// The parameters ////////////////////////////////////////////////////////////////////////

void xp3_ser_defaults(Xp3SerParams *p)
{
    memset(p, 0, sizeof(*p));
    p->method = XP3_SER_XML;
    p->omit_xml_declaration = true;
    p->escape_uri_attributes = true;
    p->include_content_type = true;
    p->standalone = -1;
    p->version = "1.0";
    p->html_version = 5.0;
    p->encoding = "utf-8";
}

uint32_t xp3_ser_encoding_max(const char *encoding)
{
    static const char *unicode[] = { "utf-8", "utf8", "utf-16", "utf-16be", "utf-16le", "utf-32", "utf-32be", "utf-32le" };
    static const char *ascii[] = { "us-ascii", "ascii", "iso646-us", "ansi_x3.4-1968" };
    static const char *latin1[] = { "iso-8859-1", "latin1", "iso_8859-1", "l1" };
    for (size_t i = 0; i < sizeof(unicode) / sizeof(unicode[0]); i++) if (!strcasecmp(encoding, unicode[i])) return 0x10FFFF;
    for (size_t i = 0; i < sizeof(ascii) / sizeof(ascii[0]); i++) if (!strcasecmp(encoding, ascii[i])) return 0x7F;
    for (size_t i = 0; i < sizeof(latin1) / sizeof(latin1[0]); i++) if (!strcasecmp(encoding, latin1[i])) return 0xFF;
    return 0;
}

const char *xp3_ser_char_map(const Xp3SerParams *p, uint32_t ch)
{
    for (size_t i = 0; i < p->num_maps; i++) if (p->maps[i].ch == ch) return p->maps[i].str;
    return NULL;
}

bool xp3_ser_check(const Xp3SerParams *p, char code[16], char *error, size_t error_size)
{
    Xp3Ser w;
    memset(&w, 0, sizeof(w));
    w.code = code;
    w.error = error;
    w.error_size = error_size;
    if (!xp3_ser_encoding_max(p->encoding)) return xp3_ser_fail(&w, "SESU0007", "the encoding %s is not supported", p->encoding);
    const char *nf = p->normalization_form;
    if (nf && strcmp(nf, "none") && strcmp(nf, "NFC") && strcmp(nf, "NFD") && strcmp(nf, "NFKC") && strcmp(nf, "NFKD"))
    {
        return xp3_ser_fail(&w, "SESU0011", "the normalization form %s is not supported", p->normalization_form);
    }
    for (const char *s = p->doctype_public ? p->doctype_public : ""; *s; s++)
    {
        bool ok = isalnum((unsigned char)*s) || strchr(" \r\n-'()+,./:=?;!*#@$_%", *s);
        if (!ok) return xp3_ser_fail(&w, "SEPM0016", "doctype-public has a character that is not allowed in \"%.200s\"", p->doctype_public);
    }
    bool xml = p->method == XP3_SER_XML || p->method == XP3_SER_XHTML;
    if (xml)
    {
        if (strcmp(p->version, "1.0") && strcmp(p->version, "1.1")) return xp3_ser_fail(&w, "SESU0013", "the xml version %s is not supported", p->version);
        if (p->omit_xml_declaration && (p->standalone >= 0 || (strcmp(p->version, "1.0") && p->doctype_system)))
        {
            return xp3_ser_fail(&w, "SEPM0009", "the xml declaration is omitted, so standalone cannot be set%s",
                                p->standalone >= 0 ? "" : " and a doctype needs version 1.0");
        }
        if (p->undeclare_prefixes && !strcmp(p->version, "1.0"))
        {
            return xp3_ser_fail(&w, "SEPM0010", "undeclare-prefixes needs the xml version 1.1%s", "");
        }
    }
#ifdef XMQ_NO_HTML
    // The html method needs the html elements and attributes of the html part.
    if (p->method == XP3_SER_HTML)
    {
        return xp3_ser_fail(&w, "SEPM0016", "the html output method was excluded when xmq was built (%s)", "XMQ_NO_HTML");
    }
#endif
    if (p->method == XP3_SER_HTML && (p->html_version < 1.0 || p->html_version > 5.0))
    {
        return xp3_ser_fail(&w, "SESU0013", "the html version %g is not supported", p->html_version);
    }
    return true;
}

// Html elements //////////////////////////////////////////////////////////////////////////

static bool xp3_ser_in_list(const char *name, const char *const *list)
{
    for (size_t i = 0; list[i]; i++) if (!strcasecmp(name, list[i])) return true;
    return false;
}

static const char *const xp3_ser_html4_empty[] =
{
    "area", "base", "basefont", "br", "col", "embed", "frame", "hr", "img", "input", "isindex", "link",
    "meta", "param", NULL
};

static const char *const xp3_ser_html5_void[] =
{
    "area", "base", "br", "col", "embed", "hr", "img", "input", "keygen", "link", "meta", "param", "source",
    "track", "wbr", "basefont", "frame", "isindex", NULL
};

// The phrasing elements of HTML5 and the inline elements of HTML 4.01.
static const char *const xp3_ser_html_inline[] =
{
    "a", "abbr", "acronym", "applet", "area", "audio", "b", "basefont", "bdi", "bdo", "big", "br", "button",
    "canvas", "cite", "code", "data", "datalist", "dfn", "em", "embed", "font", "i", "iframe", "img",
    "input", "kbd", "label", "link", "map", "mark", "math", "meter", "noscript", "object", "output",
    "picture", "progress", "q", "ruby", "s", "samp", "script", "select", "slot", "small", "span", "strike",
    "strong", "sub", "sup", "svg", "template", "textarea", "time", "tt", "u", "var", "video", "wbr", NULL
};

static const char *const xp3_ser_html_formatted[] = { "pre", "script", "style", "title", "textarea", NULL };

// The elements of HTML5, to recognize an element in no namespace in xhtml with html version 5.
static const char *const xp3_ser_html5_elements[] =
{
    "a", "abbr", "address", "area", "article", "aside", "audio", "b", "base", "bdi", "bdo", "blockquote",
    "body", "br", "button", "canvas", "caption", "cite", "code", "col", "colgroup", "data", "datalist",
    "dd", "del", "details", "dfn", "dialog", "div", "dl", "dt", "em", "embed", "fieldset", "figcaption",
    "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6", "head", "header", "hgroup", "hr", "html",
    "i", "iframe", "img", "input", "ins", "kbd", "keygen", "label", "legend", "li", "link", "main", "map",
    "mark", "menu", "meta", "meter", "nav", "noscript", "object", "ol", "optgroup", "option", "output", "p",
    "param", "picture", "pre", "progress", "q", "rp", "rt", "ruby", "s", "samp", "script", "section",
    "select", "slot", "small", "source", "span", "strong", "style", "sub", "summary", "sup", "table",
    "tbody", "td", "template", "textarea", "tfoot", "th", "thead", "time", "title", "tr", "track", "u",
    "ul", "var", "video", "wbr", NULL
};

// The URI attributes (Serialization 3.1 appendix D): attribute, then its elements.
static const char *const xp3_ser_uri_attrs[][12] =
{
    { "action", "form", NULL }, { "archive", "object", NULL }, { "background", "body", NULL },
    { "cite", "blockquote", "del", "ins", "q", NULL }, { "classid", "object", NULL },
    { "codebase", "applet", "object", NULL }, { "data", "object", NULL },
    { "datasrc", "button", "div", "input", "object", "select", "span", "table", "textarea", NULL },
    { "for", "script", NULL }, { "formaction", "button", "input", NULL }, { "href", "a", "area", "base", "link", NULL },
    { "icon", "command", NULL }, { "longdesc", "frame", "iframe", "img", NULL }, { "manifest", "html", NULL },
    { "name", "a", NULL }, { "poster", "video", NULL }, { "profile", "head", NULL },
    { "src", "audio", "embed", "frame", "iframe", "img", "input", "script", "source", "track", "video", NULL },
    { "usemap", "img", "input", "object", NULL },
};

static bool xp3_ser_is_uri_attr(const char *element, const char *attr)
{
    for (size_t i = 0; i < sizeof(xp3_ser_uri_attrs) / sizeof(xp3_ser_uri_attrs[0]); i++)
    {
        if (strcasecmp(xp3_ser_uri_attrs[i][0], attr)) continue;
        for (size_t j = 1; xp3_ser_uri_attrs[i][j]; j++) if (!strcasecmp(xp3_ser_uri_attrs[i][j], element)) return true;
    }
    return false;
}

static const char *xp3_ser_ns_uri(const XMQNode *n)
{
    const char *u = xml_node_ns_uri(n);
    return u && u[0] ? u : NULL;
}

/** Is the element serialized as an html element (html method) or recognized as one (xhtml)? */
static bool xp3_ser_html_element(Xp3Ser *w, const XMQNode *e)
{
    const char *uri = xp3_ser_ns_uri(e);
    if (w->p->method == XP3_SER_HTML) return !uri || (w->p->html_version >= 5.0 && !strcmp(uri, XP3_SER_XHTML_NS));
    if (w->p->method == XP3_SER_XHTML)
    {
        if (uri) return !strcmp(uri, XP3_SER_XHTML_NS);
        return w->p->html_version >= 5.0 && xp3_ser_in_list(xml_node_name(e), xp3_ser_html5_elements);
    }
    return false;
}

static bool xp3_ser_expected_empty(Xp3Ser *w, const XMQNode *e)
{
    if (!xp3_ser_html_element(w, e)) return false;
    return xp3_ser_in_list(xml_node_name(e), w->p->html_version >= 5.0 ? xp3_ser_html5_void : xp3_ser_html4_empty);
}

static bool xp3_ser_name_listed(Xp3Ser *w, const XMQNode *e, const Xp3SerName *list, size_t n)
{
    const char *uri = xp3_ser_ns_uri(e);
    const char *local = xml_node_name(e);
    bool html = w->p->method == XP3_SER_HTML || w->p->method == XP3_SER_XHTML;
    for (size_t i = 0; i < n; i++)
    {
        const char *lu = list[i].uri && list[i].uri[0] ? list[i].uri : NULL;
        if (!strcmp(list[i].local, local) && ((!lu && !uri) || (lu && uri && !strcmp(lu, uri)))) return true;
        if (!html || strcasecmp(list[i].local, local)) continue;
        if (!lu && !uri) return true;
        if (w->p->html_version >= 5.0 && ((!lu && uri && !strcmp(uri, XP3_SER_XHTML_NS)) || (!uri && lu && !strcmp(lu, XP3_SER_XHTML_NS)))) return true;
    }
    return false;
}

// Characters ////////////////////////////////////////////////////////////////////////////

typedef enum
{
    XP3_ESC_TEXT,
    XP3_ESC_ATTR,
    XP3_ESC_HTML_TEXT,
    XP3_ESC_HTML_ATTR,
    XP3_ESC_NONE,     // The text method, and script and style in html: character maps only.
} Xp3EscMode;

/** The text in the normalization form, malloced, or NULL when it is used as it is. */
static char *xp3_ser_normalized(Xp3Ser *w, const char *s, size_t len, const char *form)
{
    bool ascii = true;
    for (size_t i = 0; i < len && ascii; i++) ascii = (unsigned char)s[i] < 0x80;
    if (ascii || !form || !strcmp(form, "none")) return NULL;
    Xp3NormalizationForm f = !strcmp(form, "NFC") ? XP3_NFC : !strcmp(form, "NFD") ? XP3_NFD : !strcmp(form, "NFKC") ? XP3_NFKC : XP3_NFKD;
    size_t n;
    char *t = xp3_normalize(s, len, f, &n);
    if (!t) xp3_ser_fail(w, "XPDY0130", "out of memory");
    return t;
}

static void xp3_ser_escape(Xp3Ser *w, const char *s, Xp3EscMode mode, bool use_maps);

/** Write a text or attribute value with character maps, normalization and the escaping of the
    mode. The strings of the character maps are not normalized. */
static void xp3_ser_escaped(Xp3Ser *w, const char *s, Xp3EscMode mode)
{
    size_t len = strlen(s);
    char *t = w->p->num_maps ? NULL : xp3_ser_normalized(w, s, len, w->p->normalization_form);
    if (t || !w->p->num_maps || !w->p->normalization_form || !strcmp(w->p->normalization_form, "none"))
    {
        xp3_ser_escape(w, t ? t : s, mode, true);
        free(t);
        return;
    }
    while (*s && !w->failed)
    {
        // The characters up to the next one in a map.
        uint32_t cp;
        const char *p = s;
        while (*p)
        {
            size_t n = xp3_ser_char(p, &cp);
            const char *mapped = xp3_ser_char_map(w->p, cp);
            if (mapped && p == s)
            {
                xp3_ser_str(w, mapped);
                s = p += n;
                continue;
            }
            if (mapped) break;
            p += n;
        }
        char *run = (char*)malloc((size_t)(p - s) + 1);
        if (!run)
        {
            xp3_ser_fail(w, "XPDY0130", "out of memory");
            return;
        }
        memcpy(run, s, (size_t)(p - s));
        run[p - s] = 0;
        t = xp3_ser_normalized(w, run, (size_t)(p - s), w->p->normalization_form);
        xp3_ser_escape(w, t ? t : run, mode, false);
        free(t);
        free(run);
        s = p;
    }
}

static void xp3_ser_escape(Xp3Ser *w, const char *s, Xp3EscMode mode, bool use_maps)
{
    const char *run = s;
    for (const char *p = s; *p && !w->failed; )
    {
        uint32_t cp;
        size_t len = xp3_ser_char(p, &cp);
        const char *mapped = use_maps ? xp3_ser_char_map(w->p, cp) : NULL;
        const char *rep = NULL;
        bool ref = false;
        if (mapped) rep = mapped;
        else if (mode == XP3_ESC_NONE)
        {
            if (cp > w->max_cp)
            {
                xp3_ser_fail(w, "SERE0008", "the character U+%04X cannot be written in the encoding %s", (unsigned)cp, w->p->encoding);
                return;
            }
        }
        else if (cp == '&')
        {
            if (!(mode == XP3_ESC_HTML_ATTR && p[1] == '{')) rep = "&amp;";
        }
        else if (cp == '<') { if (mode != XP3_ESC_HTML_ATTR) rep = "&lt;"; }
        else if (cp == '>') rep = "&gt;";
        else if (cp == '"' && (mode == XP3_ESC_ATTR || mode == XP3_ESC_HTML_ATTR)) rep = "&quot;";
        else if ((cp == '\n' || cp == '\t') && mode == XP3_ESC_ATTR) ref = true;
        else if (cp == '\r' || cp == 0x85 || cp == 0x2028) ref = mode != XP3_ESC_HTML_TEXT || cp == '\r';
        else if ((cp < 0x20 && cp != '\n' && cp != '\t') || (cp >= 0x7F && cp <= 0x9F))
        {
            if ((mode == XP3_ESC_HTML_TEXT || mode == XP3_ESC_HTML_ATTR) && w->p->html_version < 5.0)
            {
                xp3_ser_fail(w, "SERE0014", "the character U+%04X is not allowed in html before version 5", (unsigned)cp);
                return;
            }
            ref = true;
        }
        else if (cp > w->max_cp) ref = true;
        if (rep || ref)
        {
            xp3_ser_add(w, run, (size_t)(p - run));
            if (rep) xp3_ser_str(w, rep);
            else xp3_ser_ref(w, cp);
            run = p + len;
        }
        p += len;
    }
    if (!w->failed) xp3_ser_str(w, run);
}

/** Text that cannot hold character references: names, comments, processing instructions. */
static void xp3_ser_raw(Xp3Ser *w, const char *s, const char *what)
{
    char *t = xp3_ser_normalized(w, s, strlen(s), w->p->normalization_form);
    if (t) s = t;
    for (const char *p = s; *p; )
    {
        uint32_t cp;
        size_t len = xp3_ser_char(p, &cp);
        if (cp > w->max_cp)
        {
            xp3_ser_fail(w, "SERE0008", "the character U+%04X of %s cannot be written in the encoding %s", (unsigned)cp, what, w->p->encoding);
            free(t);
            return;
        }
        p += len;
    }
    xp3_ser_str(w, s);
    free(t);
}

/** The text of a cdata section element: CDATA sections, split at ]]> and around the
    characters that the encoding cannot represent. */
static void xp3_ser_cdata(Xp3Ser *w, const char *s)
{
    if (!*s) return;
    char *t = xp3_ser_normalized(w, s, strlen(s), w->p->normalization_form);
    if (t) s = t;
    bool open = false;
    for (const char *p = s; *p && !w->failed; )
    {
        uint32_t cp;
        size_t len = xp3_ser_char(p, &cp);
        if (cp > w->max_cp)
        {
            if (open) xp3_ser_str(w, "]]>");
            open = false;
            xp3_ser_ref(w, cp);
            p += len;
            continue;
        }
        if (!open)
        {
            xp3_ser_str(w, "<![CDATA[");
            open = true;
        }
        if (!strncmp(p, "]]>", 3))
        {
            xp3_ser_str(w, "]]]]><![CDATA[>");
            p += 3;
            continue;
        }
        xp3_ser_add(w, p, len);
        p += len;
    }
    if (open) xp3_ser_str(w, "]]>");
    free(t);
}

/** URI escaping of an attribute value: the value in NFC, with the characters outside the
    printable ascii range percent encoded in utf-8 (fn:escape-html-uri), then it is escaped.
    Character maps are not used. */
static void xp3_ser_uri_escaped(Xp3Ser *w, const char *s, Xp3EscMode mode)
{
    char *nfc = xp3_ser_normalized(w, s, strlen(s), "NFC");
    if (nfc) s = nfc;
    size_t n = 0;
    for (const char *p = s; *p; p++) n += ((unsigned char)*p < 32 || (unsigned char)*p > 126) ? 3 : 1;
    char *t = (char*)malloc(n + 1);
    if (!t)
    {
        xp3_ser_fail(w, "XPDY0130", "out of memory");
        free(nfc);
        return;
    }
    size_t k = 0;
    for (const char *p = s; *p; p++)
    {
        unsigned char ch = (unsigned char)*p;
        if (ch < 32 || ch > 126) k += (size_t)snprintf(t + k, 4, "%%%02X", ch);
        else t[k++] = (char)ch;
    }
    t[k] = 0;
    xp3_ser_escape(w, t, mode, false);
    free(t);
    free(nfc);
}

// Namespaces ///////////////////////////////////////////////////////////////////////////

static const char *xp3_ser_bound(Xp3Ser *w, const char *prefix)
{
    for (size_t i = w->num_bindings; i > 0; i--)
    {
        const Xp3SerBinding *b = &w->bindings[i - 1];
        if ((!prefix && !b->prefix) || (prefix && b->prefix && !strcmp(prefix, b->prefix))) return b->uri;
    }
    return NULL;
}

static void xp3_ser_bind(Xp3Ser *w, const char *prefix, const char *uri)
{
    if (w->num_bindings == w->cap_bindings)
    {
        size_t cap = w->cap_bindings ? w->cap_bindings * 2 : 16;
        Xp3SerBinding *b = (Xp3SerBinding*)realloc(w->bindings, cap * sizeof(Xp3SerBinding));
        if (!b)
        {
            xp3_ser_fail(w, "XPDY0130", "out of memory");
            return;
        }
        w->bindings = b;
        w->cap_bindings = cap;
    }
    w->bindings[w->num_bindings].prefix = prefix;
    w->bindings[w->num_bindings].uri = uri;
    w->num_bindings++;
}

static bool xp3_ser_is_html5_ns(const char *uri)
{
    return uri && (!strcmp(uri, XP3_SER_XHTML_NS) || !strcmp(uri, XP3_SER_SVG_NS) || !strcmp(uri, XP3_SER_MATHML_NS));
}

/** html version 5 (xhtml and html): an element in the xhtml, svg or mathml namespace is
    written without its prefix (prefix normalization). */
static bool xp3_ser_unprefixed(Xp3Ser *w, const XMQNode *e)
{
    return (w->p->method == XP3_SER_XHTML || w->p->method == XP3_SER_HTML) && w->p->html_version >= 5.0 &&
        xp3_ser_is_html5_ns(xp3_ser_ns_uri(e));
}

static void xp3_ser_decl(Xp3Ser *w, const char *prefix, const char *uri)
{
    const char *cur = xp3_ser_bound(w, prefix);
    if (!cur) cur = "";
    if (!strcmp(cur, uri)) return;
    // A prefix is only undeclared with undeclare-prefixes in xml 1.1.
    if (prefix && !uri[0] && !w->p->undeclare_prefixes) return;
    xp3_ser_str(w, prefix ? " xmlns:" : " xmlns");
    if (prefix) xp3_ser_str(w, prefix);
    xp3_ser_str(w, "=\"");
    xp3_ser_escaped(w, uri, XP3_ESC_ATTR);
    xp3_ser_str(w, "\"");
    xp3_ser_bind(w, prefix, uri);
}

/** Is the prefix used by an attribute of the element? */
static bool xp3_ser_attr_prefix(const XMQNode *e, const char *prefix)
{
    for (XMQAttr *a = xml_node_first_attr(e); a; a = xml_attr_next(a))
    {
        const char *ap = xml_node_ns_prefix(xml_attr_node(a));
        if (ap && !strcmp(ap, prefix)) return true;
    }
    return false;
}

/** Write the namespace declarations that the element needs: its in-scope namespaces (the
    declarations on it and its ancestors, the closest first) that differ from what the
    output has declared so far, then the namespaces of its name and attributes. */
static void xp3_ser_namespaces(Xp3Ser *w, const XMQNode *e, bool html_element)
{
    bool unprefixed = xp3_ser_unprefixed(w, e);
    // The in-scope declarations, closest first, a prefix only once.
    const XmlNs *seen[256];
    size_t num_seen = 0;
    for (const XMQNode *a = e; a && xml_node_kind(a) == XML_DOM_ELEMENT; a = xml_node_parent(a))
    {
        for (const XmlNs *ns = xml_node_first_ns_decl(a); ns; ns = xml_ns_next_decl(ns))
        {
            const char *prefix = xml_ns_prefix(ns);
            const char *uri = xml_ns_uri(ns);
            if (!uri || (prefix && !strcmp(prefix, "xml"))) continue;
            bool dup = false;
            for (size_t i = 0; i < num_seen && !dup; i++)
            {
                const char *sp = xml_ns_prefix(seen[i]);
                dup = (!sp && !prefix) || (sp && prefix && !strcmp(sp, prefix));
            }
            if (dup || num_seen == sizeof(seen) / sizeof(seen[0])) continue;
            seen[num_seen++] = ns;
        }
    }
    const char *own_uri = xp3_ser_ns_uri(e);
    const char *own_prefix = unprefixed ? NULL : xml_node_ns_prefix(e);
    for (size_t i = num_seen; i > 0; i--)
    {
        const char *prefix = xml_ns_prefix(seen[i - 1]);
        const char *uri = xml_ns_uri(seen[i - 1]);
        if (!prefix)
        {
            // The default namespace is the namespace of an element without prefix.
            if (unprefixed || (own_uri && !own_prefix) || html_element) continue;
            if (!uri[0] && !xp3_ser_bound(w, NULL)) continue;
        }
        else if ((w->p->method == XP3_SER_XHTML || w->p->method == XP3_SER_HTML) && w->p->html_version >= 5.0 &&
                 xp3_ser_is_html5_ns(uri) && !xp3_ser_attr_prefix(e, prefix))
        {
            continue;
        }
        else if (w->p->method == XP3_SER_HTML && own_prefix && !strcmp(prefix, own_prefix) && !xp3_ser_attr_prefix(e, prefix))
        {
            continue;
        }
        xp3_ser_decl(w, prefix, uri);
    }
    const char *bound_default = xp3_ser_bound(w, NULL);
    if (html_element && w->p->method == XP3_SER_HTML && own_uri)
    {
        if (!bound_default || strcmp(bound_default, own_uri)) xp3_ser_decl(w, NULL, own_uri);
    }
    else if (own_uri) xp3_ser_decl(w, own_prefix, own_uri);
    // An element in no namespace undeclares a default namespace that an ancestor declared,
    // as the xml method does, also an HTML element (eg inside an XML island).
    else if (!own_prefix && bound_default && bound_default[0]) xp3_ser_decl(w, NULL, "");
    for (XMQAttr *a = xml_node_first_attr(e); a; a = xml_attr_next(a))
    {
        const XMQNode *an = xml_attr_node(a);
        const char *ap = xml_node_ns_prefix(an);
        const char *au = xp3_ser_ns_uri(an);
        if (ap && au && strcmp(ap, "xml")) xp3_ser_decl(w, ap, au);
    }
}

// Nodes /////////////////////////////////////////////////////////////////////////////////

static void xp3_ser_node(Xp3Ser *w, const XMQNode *n, bool indent, size_t level, bool html_raw, bool in_cdata);

static void xp3_ser_newline(Xp3Ser *w, size_t level)
{
    xp3_ser_str(w, "\n");
    for (size_t i = 0; i < level && !w->failed; i++) xp3_ser_str(w, "  ");
}

static bool xp3_ser_ws_only(const char *s)
{
    for (; *s; s++) if (*s != ' ' && *s != '\t' && *s != '\n' && *s != '\r') return false;
    return true;
}

static bool xp3_ser_is_textlike(const XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_TEXT || k == XML_DOM_CDATA || k == XML_DOM_ENTITY_REF;
}

/** The text of a text, cdata or entity reference node, malloced. */
static char *xp3_ser_text_of(const XMQNode *n)
{
    if (xml_node_kind(n) == XML_DOM_ENTITY_REF) return xml_node_string_value(n);
    const char *c = xml_node_content(n);
    return strdup(c ? c : "");
}

static bool xp3_ser_is_inline(Xp3Ser *w, const XMQNode *e)
{
    if (xml_node_kind(e) != XML_DOM_ELEMENT || !xp3_ser_html_element(w, e)) return false;
    const char *name = xml_node_name(e);
    if (!strcasecmp(name, "ins") || !strcasecmp(name, "del"))
    {
        for (const XMQNode *c = xml_node_first_child(e); c; c = xml_node_next(c)) if (xml_node_kind(c) == XML_DOM_ELEMENT) return false;
        return true;
    }
#ifndef XMQ_NO_HTML
    if (w->p->method == XP3_SER_HTML && !xml_html_element(name)) return true; // An unknown html element is like span.
#endif
    return xp3_ser_in_list(name, xp3_ser_html_inline);
}

/** May whitespace be added in the content of the element (and its descendants)? Not in
    the elements of suppress-indentation, the formatted html elements, or with
    xml:space="preserve". */
static bool xp3_ser_indent_allowed(Xp3Ser *w, const XMQNode *e)
{
    if (xp3_ser_name_listed(w, e, w->p->suppress, w->p->num_suppress)) return false;
    if (w->p->method != XP3_SER_XML && xp3_ser_html_element(w, e) && xp3_ser_in_list(xml_node_name(e), xp3_ser_html_formatted)) return false;
    XMQAttr *space = xml_node_get_attr(e, "space", XP3_SER_XML_NS);
    if (space)
    {
        const char *v = xml_attr_simple_value(space);
        if (v && !strcmp(v, "preserve")) return false;
    }
    return true;
}

/** Are the children of the element only elements, comments, processing instructions and
    whitespace, with no inline html element, so that each can start on a new line? */
static bool xp3_ser_element_only(Xp3Ser *w, const XMQNode *e)
{
    bool any = false;
    for (const XMQNode *c = xml_node_first_child(e); c; c = xml_node_next(c))
    {
        if (xp3_ser_is_textlike(c))
        {
            char *t = xp3_ser_text_of(c);
            bool ws = !t || xp3_ser_ws_only(t);
            free(t);
            if (!ws) return false;
        }
        else if (xml_node_kind(c) == XML_DOM_ELEMENT)
        {
            if (xp3_ser_is_inline(w, c)) return false;
            any = true;
        }
    }
    return any;
}

static void xp3_ser_qname(Xp3Ser *w, const XMQNode *n, bool unprefixed)
{
    const char *prefix = unprefixed ? NULL : xml_node_ns_prefix(n);
    if (prefix)
    {
        xp3_ser_raw(w, prefix, "a name");
        xp3_ser_str(w, ":");
    }
    xp3_ser_raw(w, xml_node_name(n), "a name");
}

/** Is this meta element an http-equiv content-type, which the added meta replaces? */
static bool xp3_ser_is_content_type_meta(Xp3Ser *w, const XMQNode *m)
{
    if (xml_node_kind(m) != XML_DOM_ELEMENT || strcasecmp(xml_node_name(m), "meta") || !xp3_ser_html_element(w, m)) return false;
    XMQAttr *a = xml_node_first_attr(m);
    while (a && (xp3_ser_ns_uri(xml_attr_node(a)) || strcasecmp(xml_node_name(xml_attr_node(a)), "http-equiv"))) a = xml_attr_next(a);
    if (!a) return false;
    char *v = xml_node_string_value(xml_attr_node(a));
    if (!v) return false;
    char *s = v;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    size_t len = strlen(s);
    while (len && (s[len-1] == ' ' || s[len-1] == '\t' || s[len-1] == '\n' || s[len-1] == '\r')) len--;
    bool r = len == 12 && !strncasecmp(s, "content-type", 12);
    free(v);
    return r;
}

static void xp3_ser_upper(Xp3Ser *w, const char *s)
{
    for (; *s; s++)
    {
        char c = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : *s;
        xp3_ser_add(w, &c, 1);
    }
}

static void xp3_ser_content_type_meta(Xp3Ser *w, const XMQNode *head, bool indent, size_t level)
{
    if (indent) xp3_ser_newline(w, level);
    xp3_ser_str(w, "<");
    const char *prefix = xp3_ser_unprefixed(w, head) ? NULL : xml_node_ns_prefix(head);
    if (prefix && w->p->method == XP3_SER_XHTML)
    {
        xp3_ser_str(w, prefix);
        xp3_ser_str(w, ":");
    }
    xp3_ser_str(w, "meta http-equiv=\"Content-Type\" content=\"");
    xp3_ser_escaped(w, w->p->media_type ? w->p->media_type : "text/html", XP3_ESC_ATTR);
    xp3_ser_str(w, "; charset=");
    xp3_ser_upper(w, w->p->encoding);
    xp3_ser_str(w, w->p->method == XP3_SER_XHTML ? "\" />" : "\">");
}

static void xp3_ser_attributes(Xp3Ser *w, const XMQNode *e, bool html_element)
{
    bool html = w->p->method == XP3_SER_HTML;
    bool raw = html && html_element && (!strcasecmp(xml_node_name(e), "script") || !strcasecmp(xml_node_name(e), "style"));
    for (XMQAttr *a = xml_node_first_attr(e); a && !w->failed; a = xml_attr_next(a))
    {
        const XMQNode *an = xml_attr_node(a);
        const char *name = xml_node_name(an);
        bool plain = !xp3_ser_ns_uri(an);
        char *v = xml_node_string_value(an);
        const char *value = v ? v : "";
        xp3_ser_str(w, " ");
        xp3_ser_qname(w, an, false);
#ifndef XMQ_NO_HTML
        if (html && html_element && plain && xml_html_is_boolean_attr(name) && !strcasecmp(value, name))
        {
            free(v);
            continue;
        }
#endif
        xp3_ser_str(w, "=\"");
        Xp3EscMode mode = html && html_element ? XP3_ESC_HTML_ATTR : XP3_ESC_ATTR;
        if (raw) mode = XP3_ESC_HTML_ATTR;
        if (w->p->escape_uri_attributes && w->p->method != XP3_SER_XML && html_element && plain &&
            xp3_ser_is_uri_attr(xml_node_name(e), name))
        {
            xp3_ser_uri_escaped(w, value, mode);
        }
        else xp3_ser_escaped(w, value, mode);
        xp3_ser_str(w, "\"");
        free(v);
    }
}

static void xp3_ser_element(Xp3Ser *w, const XMQNode *e, bool indent, size_t level, bool html_raw, bool in_cdata)
{
    if (++w->depth > XP3_SER_MAX_DEPTH)
    {
        xp3_ser_fail(w, "XPDY0130", "the elements are nested deeper than %d levels", XP3_SER_MAX_DEPTH);
        return;
    }
    (void)in_cdata;
    size_t mark = w->num_bindings;
    bool html_element = xp3_ser_html_element(w, e);
    bool unprefixed = xp3_ser_unprefixed(w, e);
    bool html_syntax = w->p->method == XP3_SER_HTML;
    xp3_ser_str(w, "<");
    xp3_ser_qname(w, e, unprefixed || (html_syntax && html_element && !xp3_ser_ns_uri(e)));
    xp3_ser_namespaces(w, e, html_element);
    xp3_ser_attributes(w, e, html_element);
    const char *name = xml_node_name(e);
    bool head = html_element && w->p->include_content_type && !strcasecmp(name, "head") && w->p->method != XP3_SER_XML;
    bool has_children = false;
    for (const XMQNode *c = xml_node_first_child(e); c && !has_children; c = xml_node_next(c))
    {
        XmlNodeKind k = xml_node_kind(c);
        has_children = k == XML_DOM_ELEMENT || k == XML_DOM_COMMENT || k == XML_DOM_PI || xp3_ser_is_textlike(c);
    }
    if (html_syntax && html_element)
    {
        bool is_void = xp3_ser_in_list(name, w->p->html_version >= 5.0 ? xp3_ser_html5_void : xp3_ser_html4_empty);
        xp3_ser_str(w, ">");
        if (is_void && !has_children)
        {
            w->num_bindings = mark;
            w->depth--;
            return;
        }
    }
    else if (!has_children && !head)
    {
        if (w->p->method == XP3_SER_XHTML && html_element)
        {
            if (xp3_ser_expected_empty(w, e)) xp3_ser_str(w, " />");
            else
            {
                xp3_ser_str(w, "></");
                xp3_ser_qname(w, e, unprefixed);
                xp3_ser_str(w, ">");
            }
        }
        // With the html method an element that is not an HTML element is an XML island,
        // written as by the xml method (Serialization 3.1 section 7.1).
        else xp3_ser_str(w, "/>");
        w->num_bindings = mark;
        w->depth--;
        return;
    }
    else xp3_ser_str(w, ">");
    bool sub_indent = indent && xp3_ser_indent_allowed(w, e);
    bool kids_indent = sub_indent && xp3_ser_element_only(w, e);
    bool raw = html_raw || (html_syntax && html_element && (!strcasecmp(name, "script") || !strcasecmp(name, "style")));
    bool cdata = w->p->method != XP3_SER_HTML || !html_element ? xp3_ser_name_listed(w, e, w->p->cdata, w->p->num_cdata) : false;
    if (head) xp3_ser_content_type_meta(w, e, kids_indent || (indent && !has_children), level + 1);
    for (const XMQNode *c = xml_node_first_child(e); c && !w->failed; c = xml_node_next(c))
    {
        if (head && xp3_ser_is_content_type_meta(w, c)) continue;
        if (kids_indent)
        {
            if (xp3_ser_is_textlike(c)) continue;
            xp3_ser_newline(w, level + 1);
        }
        xp3_ser_node(w, c, sub_indent, level + 1, raw, cdata);
    }
    if (kids_indent || (head && indent && !has_children)) xp3_ser_newline(w, level);
    xp3_ser_str(w, "</");
    xp3_ser_qname(w, e, unprefixed || (html_syntax && html_element && !xp3_ser_ns_uri(e)));
    xp3_ser_str(w, ">");
    w->num_bindings = mark;
    w->depth--;
}

static const char xp3_ser_raw_mark[] = "raw";

void xp3_ser_set_raw(XMQNode *text)
{
    xml_node_set_user_data(text, (void*)xp3_ser_raw_mark);
}

bool xp3_ser_is_raw(const XMQNode *text)
{
    return xml_node_user_data(text) == (const void*)xp3_ser_raw_mark;
}

static void xp3_ser_node(Xp3Ser *w, const XMQNode *n, bool indent, size_t level, bool html_raw, bool in_cdata)
{
    bool html = w->p->method == XP3_SER_HTML;
    switch (xml_node_kind(n))
    {
    case XML_DOM_ELEMENT:
        xp3_ser_element(w, n, indent, level, html_raw, in_cdata);
        break;
    case XML_DOM_TEXT: case XML_DOM_CDATA: case XML_DOM_ENTITY_REF:
    {
        char *t = xp3_ser_text_of(n);
        if (!t)
        {
            xp3_ser_fail(w, "XPDY0130", "out of memory");
            break;
        }
        // The text of an XML island (an element that is not an HTML element) is escaped as by
        // the xml method.
        const XMQNode *parent = xml_node_parent(n);
        bool island = html && parent && xml_node_kind(parent) == XML_DOM_ELEMENT && !xp3_ser_html_element(w, parent);
        if (xp3_ser_is_raw(n)) xp3_ser_raw(w, t, "a text");
        else if (in_cdata) xp3_ser_cdata(w, t);
        else xp3_ser_escaped(w, t, html_raw ? XP3_ESC_NONE : html && !island ? XP3_ESC_HTML_TEXT : XP3_ESC_TEXT);
        free(t);
        break;
    }
    case XML_DOM_COMMENT:
    {
        const char *t = xml_node_content(n);
        xp3_ser_str(w, "<!--");
        xp3_ser_raw(w, t ? t : "", "a comment");
        xp3_ser_str(w, "-->");
        break;
    }
    case XML_DOM_PI:
    {
        const char *t = xml_node_content(n);
        if (html && t && strchr(t, '>'))
        {
            xp3_ser_fail(w, "SERE0015", "the processing instruction %s contains > which the html method cannot write", xml_node_name(n));
            break;
        }
        xp3_ser_str(w, "<?");
        xp3_ser_raw(w, xml_node_name(n), "a name");
        if (t && t[0])
        {
            xp3_ser_str(w, " ");
            xp3_ser_raw(w, t, "a processing instruction");
        }
        xp3_ser_str(w, html ? ">" : "?>");
        break;
    }
    case XML_DOM_DOCUMENT:
        for (const XMQNode *c = xml_node_first_child(n); c && !w->failed; c = xml_node_next(c)) xp3_ser_node(w, c, indent, level, html_raw, in_cdata);
        break;
    default:
        break;
    }
}

// The normalized sequence: nodes and the joined texts.
typedef struct
{
    Xp3SerItem *items;
    size_t n, cap;
    char *text;      // The text being joined.
    size_t text_len;
    bool oom;
} Xp3SerSeq;

static void xp3_ser_seq_push(Xp3SerSeq *s, const XMQNode *node, const char *text)
{
    if (s->oom) return;
    if (s->n == s->cap)
    {
        size_t cap = s->cap ? s->cap * 2 : 16;
        Xp3SerItem *t = (Xp3SerItem*)realloc(s->items, cap * sizeof(Xp3SerItem));
        if (!t)
        {
            s->oom = true;
            return;
        }
        s->items = t;
        s->cap = cap;
    }
    s->items[s->n].node = node;
    s->items[s->n].text = text;
    s->n++;
}

static void xp3_ser_seq_text(Xp3SerSeq *s, const char *t)
{
    if (s->oom || !t[0]) return;
    size_t len = strlen(t);
    char *r = (char*)realloc(s->text, s->text_len + len + 1);
    if (!r)
    {
        s->oom = true;
        return;
    }
    memcpy(r + s->text_len, t, len + 1);
    s->text = r;
    s->text_len += len;
}

static void xp3_ser_seq_flush(Xp3SerSeq *s)
{
    if (!s->text) return;
    xp3_ser_seq_push(s, NULL, s->text);
    if (s->oom) free(s->text);
    s->text = NULL;
    s->text_len = 0;
}

static void xp3_ser_seq_node(Xp3SerSeq *s, const XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    if (k == XML_DOM_DOCUMENT)
    {
        for (const XMQNode *c = xml_node_first_child(n); c; c = xml_node_next(c)) xp3_ser_seq_node(s, c);
    }
    else if (xp3_ser_is_textlike(n) && !xp3_ser_is_raw(n))
    {
        char *t = xp3_ser_text_of(n);
        if (!t) s->oom = true;
        else xp3_ser_seq_text(s, t);
        free(t);
    }
    else if (k == XML_DOM_ELEMENT || k == XML_DOM_COMMENT || k == XML_DOM_PI || xp3_ser_is_textlike(n))
    {
        xp3_ser_seq_flush(s);
        xp3_ser_seq_push(s, n, NULL);
    }
}

static void xp3_ser_seq_free(Xp3SerSeq *s)
{
    for (size_t i = 0; i < s->n; i++) if (!s->items[i].node) free((char*)s->items[i].text);
    free(s->items);
    free(s->text);
}

static void xp3_ser_doctype(Xp3Ser *w, const XMQNode *first)
{
    const Xp3SerParams *p = w->p;
    if (p->method == XP3_SER_HTML)
    {
        if (!p->doctype_public && !p->doctype_system) return;
        xp3_ser_str(w, "<!DOCTYPE html");
    }
    else
    {
        if (!p->doctype_system) return;
        xp3_ser_str(w, "<!DOCTYPE ");
        xp3_ser_qname(w, first, xp3_ser_unprefixed(w, first));
    }
    if (p->doctype_public)
    {
        xp3_ser_str(w, " PUBLIC \"");
        xp3_ser_raw(w, p->doctype_public, "the doctype");
        xp3_ser_str(w, "\"");
    }
    else xp3_ser_str(w, " SYSTEM");
    if (p->doctype_system)
    {
        xp3_ser_str(w, strchr(p->doctype_system, '"') ? " '" : " \"");
        xp3_ser_raw(w, p->doctype_system, "the doctype");
        xp3_ser_str(w, strchr(p->doctype_system, '"') ? "'" : "\"");
    }
    xp3_ser_str(w, ">");
}

/** html version 5: the html element first, with only whitespace before it, gets
    <!DOCTYPE html> when no doctype parameter is given. */
static bool xp3_ser_html5_doctype(Xp3Ser *w, const XMQNode *first, bool ws_before)
{
    const Xp3SerParams *p = w->p;
    if (p->method != XP3_SER_HTML && p->method != XP3_SER_XHTML) return false;
    if (p->html_version < 5.0 || p->doctype_system || (p->method == XP3_SER_HTML && p->doctype_public)) return false;
    return ws_before && xp3_ser_html_element(w, first) && !strcasecmp(xml_node_name(first), "html");
}

char *xp3_ser_serialize(const Xp3SerParams *p, const Xp3SerItem *items, size_t num_items, char code[16],
                        char *error, size_t error_size)
{
    Xp3Ser w;
    memset(&w, 0, sizeof(w));
    w.p = p;
    w.code = code;
    w.error = error;
    w.error_size = error_size;
    if (!xp3_ser_check(p, code, error, error_size)) return NULL;
    w.max_cp = xp3_ser_encoding_max(p->encoding);
    Xp3SerSeq s;
    memset(&s, 0, sizeof(s));
    for (size_t i = 0; i < num_items; i++)
    {
        if (items[i].node) xp3_ser_seq_node(&s, items[i].node);
        else xp3_ser_seq_text(&s, items[i].text);
    }
    xp3_ser_seq_flush(&s);
    if (s.oom)
    {
        xp3_ser_seq_free(&s);
        xp3_ser_fail(&w, "XPDY0130", "out of memory");
        return NULL;
    }
    if (p->byte_order_mark && w.max_cp == 0x10FFFF) xp3_ser_str(&w, "\xEF\xBB\xBF");
    if (p->method == XP3_SER_TEXT)
    {
        for (size_t i = 0; i < s.n && !w.failed; i++)
        {
            if (!s.items[i].node) xp3_ser_escaped(&w, s.items[i].text, XP3_ESC_NONE);
            else if (xml_node_kind(s.items[i].node) == XML_DOM_ELEMENT)
            {
                char *t = xml_node_string_value(s.items[i].node);
                xp3_ser_escaped(&w, t ? t : "", XP3_ESC_NONE);
                free(t);
            }
        }
    }
    else
    {
        size_t elements = 0, texts = 0;
        for (size_t i = 0; i < s.n; i++)
        {
            if (!s.items[i].node) texts++;
            else if (xml_node_kind(s.items[i].node) == XML_DOM_ELEMENT) elements++;
        }
        bool xml = p->method == XP3_SER_XML || p->method == XP3_SER_XHTML;
        if (xml && (p->doctype_system || p->standalone >= 0) && (texts || elements != 1))
        {
            xp3_ser_seq_free(&s);
            xp3_ser_fail(&w, "SEPM0004", "a doctype or standalone needs a single element and no text at the top%s", "");
            free(w.s);
            return NULL;
        }
        if (xml && !p->omit_xml_declaration)
        {
            xp3_ser_str(&w, "<?xml version=\"");
            xp3_ser_str(&w, p->version);
            xp3_ser_str(&w, "\" encoding=\"");
            xp3_ser_upper(&w, p->encoding);
            xp3_ser_str(&w, "\"");
            if (p->standalone >= 0) xp3_ser_str(&w, p->standalone ? " standalone=\"yes\"" : " standalone=\"no\"");
            xp3_ser_str(&w, "?>");
            if (p->indent) xp3_ser_str(&w, "\n");
        }
        bool first_element = true, ws_before = true;
        for (size_t i = 0; i < s.n && !w.failed; i++)
        {
            const XMQNode *n = s.items[i].node;
            if (!n)
            {
                if (!xp3_ser_ws_only(s.items[i].text)) ws_before = false;
                xp3_ser_escaped(&w, s.items[i].text, p->method == XP3_SER_HTML ? XP3_ESC_HTML_TEXT : XP3_ESC_TEXT);
                continue;
            }
            if (i > 0 && p->indent && s.items[i - 1].node) xp3_ser_str(&w, "\n");
            if (xml_node_kind(n) == XML_DOM_ELEMENT && first_element)
            {
                first_element = false;
                if (xp3_ser_html5_doctype(&w, n, ws_before))
                {
                    xp3_ser_str(&w, "<!DOCTYPE ");
                    xp3_ser_str(&w, p->method == XP3_SER_HTML ? "html" : xml_node_name(n));
                    xp3_ser_str(&w, ">");
                    if (p->indent) xp3_ser_str(&w, "\n");
                }
                else if (p->doctype_system || (p->method == XP3_SER_HTML && p->doctype_public))
                {
                    xp3_ser_doctype(&w, n);
                    if (p->indent) xp3_ser_str(&w, "\n");
                }
            }
            xp3_ser_node(&w, n, p->indent, 0, false, false);
        }
    }
    xp3_ser_seq_free(&s);
    free(w.bindings);
    if (w.failed)
    {
        free(w.s);
        return NULL;
    }
    if (!w.s) return strdup("");
    return w.s;
}

#undef XP3_SER_XHTML_NS
#undef XP3_SER_SVG_NS
#undef XP3_SER_MATHML_NS
#undef XP3_SER_XML_NS
#undef XP3_SER_MAX_DEPTH

#endif // XML_XPATH31_SERIALIZE_MODULE
