/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Compile the declarations of an XSLT 3.0 stylesheet into instructions and report the static
   errors, see xml_xslt30.h. First all declarations get a component with their name, so that
   an expression can refer to a variable or function that comes later. Then the instructions
   are made, and last the references between them are checked. */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#endif

#ifdef XML_XSLT30_COMPILE_MODULE

#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

const Xslt30Attr *xml_xslt30_attr(const Xslt30Instr *i, const char *name)
{
    for (const Xslt30Attr *a = i->attrs; a; a = a->next) if (!a->qname.local && !strcmp(a->name, name)) return a;
    return NULL;
}

static bool x30_has_name(const Xslt30Attr *a, Xslt30Name name)
{
    for (size_t n = 0; a && n < a->num_names; n++) if (xml_xslt30_same_name(a->names[n], name)) return true;
    return false;
}

static bool x30_word_is(const Xslt30Instr *i, const char *name, int word)
{
    const Xslt30Attr *a = xml_xslt30_attr(i, name);
    return a && !a->parts && a->word == word;
}

// Attributes /////////////////////////////////////////////////////////////////////////////

/** The number of the word in a list separated by |, or -1. */
static int x30_find_word(const char *words, size_t len, const char *s)
{
    size_t n = strlen(s), start = 0;
    int num = 0;
    for (size_t i = 0; i <= len; i++)
    {
        if (i < len && words[i] != '|') continue;
        if (i - start == n && !strncmp(words + start, s, n)) return num;
        start = i + 1;
        num++;
    }
    return -1;
}

static void x30_bad_value(Xslt30Compiler *c, const XMQNode *node, const char *name, const char *value, const char *expected)
{
    xml_xslt30_raise(c, node, "XTSE0020", "the attribute %s=\"%.100s\" must be %s", name, value, expected);
}

/** The name of a NameTest, the uri or local that can be anything is *. An unprefixed name has the
    default namespace for elements when there is one. */
static Xslt30Name x30_name_test(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *t, bool is_element)
{
    Xslt30Name n = { "*", "*" };
    size_t len = strlen(t);
    if (!strcmp(t, "*")) return n;
    if (!strncmp(t, "*:", 2))
    {
        n.local = xml_xslt30_name(c, node, st, t + 2).local;
        return n;
    }
    bool any = t[len-1] == '*' && len > 1 && (t[len-2] == ':' || t[len-2] == '}');
    if (any)
    {
        // Read prefix:x or Q{uri}x.
        char *s = (char*)xml_xslt30_strdup(c, t);
        s[len-1] = 'x';
        n.uri = xml_xslt30_name(c, node, st, s).uri;
        return n;
    }
    n = xml_xslt30_name(c, node, st, t);
    if (!n.uri && is_element && strncmp(t, "Q{", 2)) n.uri = st->xpath.default_element_namespace;
    if (n.uri && !*n.uri) n.uri = NULL;
    return n;
}

/** Whether s is digits separated by dots and then a - and a name. */
static bool x30_is_version(Xslt30Compiler *c, const char *s)
{
    for (;;)
    {
        size_t n = strspn(s, "0123456789");
        if (!n) return false;
        s += n;
        if (*s != '.') break;
        s++;
    }
    if (!*s) return true;
    if (*s != '-' || !s[1]) return false;
    // After the - a name that can begin with a digit or a dot.
    size_t n = strlen(s) + 1;
    char *name = (char*)xml_xslt30_alloc(c, n + 1);
    snprintf(name, n + 1, "x%s", s + 1);
    return xml_xslt30_is_ncname(name, strlen(name));
}

static bool x30_is_language(const char *s)
{
    for (size_t part = 0; ; part++)
    {
        size_t n = strspn(s, part ? "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789" : "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
        if (n < 1 || n > 8) return false;
        s += n;
        if (!*s) return true;
        if (*s++ != '-') return false;
    }
}

static bool x30_is_integer(const char *s)
{
    if (*s == '-' || *s == '+') s++;
    return *s && !s[strspn(s, "0123456789")];
}

/** The names of a list, for a mode also the words that begin with #. */
static void x30_names(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, Xslt30Attr *a)
{
    const char *p = a->text, *t;
    size_t max = 0;
    while (xml_xslt30_token(c, &p)) max++;
    Xslt30Name *names = (Xslt30Name*)xml_xslt30_alloc(c, (max + 1) * sizeof(Xslt30Name));
    p = a->text;
    while ((t = xml_xslt30_token(c, &p)))
    {
        Xslt30Name n = { NULL, t };
        if (a->kind == XSLT30_V_MODE || a->kind == XSLT30_V_MODES)
        {
            const char *code = a->kind == XSLT30_V_MODE ? "XTSE0020" : "XTSE0550";
            if (!strcmp(t, "#default")) n = st->default_mode;
            else if (!strcmp(t, "#all") ? a->kind == XSLT30_V_MODE : !strcmp(t, "#current") ? a->kind == XSLT30_V_MODES
                     : *t == '#' && strcmp(t, "#unnamed"))
            {
                xml_xslt30_raise(c, node, code, "the mode %s is not allowed here", t);
            }
            else if (*t != '#')
            {
                c->name_code = code;
                n = xml_xslt30_name(c, node, st, t);
            }
            if (a->kind == XSLT30_V_MODES && !strcmp(t, "#all") && max > 1) xml_xslt30_raise(c, node, code, "the mode #all must be alone");
            for (size_t i = 0; i < a->num_names; i++)
            {
                if (xml_xslt30_same_name(names[i], n)) xml_xslt30_raise(c, node, code, "the mode %s is there twice", t);
            }
        }
        else if (a->kind == XSLT30_V_ACCUMULATORS)
        {
            c->name_code = "XTSE3300";
            if (strcmp(t, "#all")) n = xml_xslt30_name(c, node, st, t);
            else if (max > 1) xml_xslt30_raise(c, node, "XTSE3300", "#all must be alone in use-accumulators");
            for (size_t i = 0; i < a->num_names; i++)
            {
                if (xml_xslt30_same_name(names[i], n)) xml_xslt30_raise(c, node, "XTSE3300", "the accumulator %s is there twice", t);
            }
        }
        else if (a->kind == XSLT30_V_NAMETESTS) n = x30_name_test(c, node, st, t, strcmp(a->name, "errors") != 0);
        else if (*t == '#' && !strcmp(t, "#default"))
        {
            // For cdata-section-elements and the like, an unprefixed name there has the default namespace.
            n.uri = st->default_ns;
        }
        else
        {
            if (!strcmp(a->name, "use-attribute-sets")) c->name_code = "XTSE0710";
            n = xml_xslt30_name(c, node, st, t);
            if (!n.uri && strncmp(t, "Q{", 2) && (!strcmp(a->name, "cdata-section-elements") || !strcmp(a->name, "suppress-indentation")))
            {
                n.uri = st->default_ns;
            }
        }
        names[a->num_names++] = n;
        c->name_code = NULL;
    }
    if (!max && a->kind == XSLT30_V_MODES) xml_xslt30_raise(c, node, "XTSE0550", "the attribute mode has no names");
    if (max != 1 && (a->kind == XSLT30_V_MODE || a->kind == XSLT30_V_QNAME)) x30_bad_value(c, node, a->name, a->text, "a name");
    a->names = names;
}

static void x30_method(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, Xslt30Attr *a)
{
    static const char words[] = "xml|html|xhtml|text|json|adaptive";
    a->word = x30_find_word(words, sizeof(words) - 1, a->text);
    if (a->word >= 0) return;
    if (!strchr(a->text, ':') && strncmp(a->text, "Q{", 2)) xml_xslt30_raise(c, node, "XTSE1570", "there is no output method \"%s\"", a->text);
    Xslt30Name *n = (Xslt30Name*)xml_xslt30_alloc(c, sizeof(Xslt30Name));
    c->name_code = "XTSE1570";
    *n = xml_xslt30_name(c, node, st, a->text);
    c->name_code = NULL;
    if (!n->uri) xml_xslt30_raise(c, node, "XTSE1570", "there is no output method \"%s\"", a->text);
    a->names = n;
    a->num_names = 1;
}

static bool x30_is_one_char(const char *s)
{
    if (!*s) return false;
    for (s++; ((unsigned char)*s & 0xc0) == 0x80; s++);
    return !*s;
}

/** Compile the value of an attribute. */
static void x30_value(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const Xslt30AttrType *type, Xslt30Attr *a)
{
    a->word = -1;
    if (type->is_template)
    {
        size_t n = xml_xslt30_template(c, node, st, a->text, &a->parts);
        bool fixed = n == 0 || (n == 1 && !a->parts[0].expr);
        if (!fixed)
        {
            a->num_parts = n;
            return;
        }
        a->text = n ? a->parts[0].text : "";
        a->parts = NULL;
        // An invalid name here is a dynamic error, XTDE0820 and others.
        if (a->kind == XSLT30_V_QNAME || a->kind == XSLT30_V_QNAMES || a->kind == XSLT30_V_METHOD) return;
    }
    Xslt30ValueKind k = a->kind;
    bool keep = k == XSLT30_V_STRING || k == XSLT30_V_CHAR || k == XSLT30_V_EXPR || k == XSLT30_V_PATTERN;
    if (!keep) a->text = xml_xslt30_trim(c, a->text);
    const char *s = a->text, *p = s, *t;
    switch (k)
    {
    case XSLT30_V_URI:
        // The merged attributes of xsl:output do not know where they were.
        if (!type->is_template && !strcmp(a->name, "parameter-document")) a->text = xml_xslt30_resolve(c, node, s, st->xpath.base_uri);
        break;
    case XSLT30_V_STRING: case XSLT30_V_TOKENS:
        break;
    case XSLT30_V_WORD:
        a->word = x30_find_word(type->words, type->words_len, s);
        if (a->word < 0)
        {
            char words[200];
            snprintf(words, sizeof(words), "one of %.*s", (int)type->words_len, type->words);
            x30_bad_value(c, node, a->name, s, words);
        }
        break;
    case XSLT30_V_BOOL: case XSLT30_V_MAYBE: case XSLT30_V_BOOLOMIT: case XSLT30_V_TYPED:
        a->word = xml_xslt30_bool(s);
        if (k == XSLT30_V_MAYBE && !strcmp(s, "maybe")) a->word = 2;
        if (k == XSLT30_V_BOOLOMIT && !strcmp(s, "omit")) a->word = 2;
        if (k == XSLT30_V_TYPED && !strcmp(s, "strict")) a->word = 2;
        if (k == XSLT30_V_TYPED && !strcmp(s, "lax")) a->word = 3;
        if (k == XSLT30_V_TYPED && !strcmp(s, "unspecified")) a->word = 4;
        if (a->word < 0) x30_bad_value(c, node, a->name, s, "yes or no");
        if (k == XSLT30_V_TYPED && (a->word == 1 || a->word == 2)) xml_xslt30_raise(c, node, "XTSE1660", "typed=\"%s\" needs a schema aware processor", s);
        break;
    case XSLT30_V_EXPR:
        a->expr = xml_xslt30_expr(c, node, st, s, false);
        break;
    case XSLT30_V_PATTERN:
    {
        // The pattern of xsl:accumulator-rule does not see $value.
        Xslt30Local *scope = c->scope;
        if (xml_xslt30_is_element(node, "accumulator-rule")) c->scope = NULL;
        a->expr = xml_xslt30_pattern(c, node, st, s);
        c->scope = scope;
        break;
    }
    case XSLT30_V_TYPE: case XSLT30_V_ITEMTYPE:
        a->expr = xml_xslt30_expr(c, node, st, s, true);
        if (k == XSLT30_V_ITEMTYPE && *s && strchr("?*+", s[strlen(s)-1])) x30_bad_value(c, node, a->name, s, "an item type");
        break;
    case XSLT30_V_INTEGERS:
        while ((t = xml_xslt30_token(c, &p))) if (!x30_is_integer(t)) x30_bad_value(c, node, a->name, s, "integers");
        break;
    case XSLT30_V_LANGUAGE:
        if (*s && !x30_is_language(s)) x30_bad_value(c, node, a->name, s, "a language code");
        break;
    case XSLT30_V_VERSION:
        if (!x30_is_version(c, s)) x30_bad_value(c, node, a->name, s, "numbers with dots between and perhaps -name after them");
        break;
    case XSLT30_V_NAMETESTS: case XSLT30_V_ACCUMULATORS:
    case XSLT30_V_QNAME: case XSLT30_V_QNAMES: case XSLT30_V_MODE: case XSLT30_V_MODES:
        x30_names(c, node, st, a);
        break;
    case XSLT30_V_NCNAME:
        if (strchr(s, ':') || !strncmp(s, "Q{", 2)) x30_bad_value(c, node, a->name, s, "a name without a prefix");
        xml_xslt30_name(c, node, st, s);
        break;
    case XSLT30_V_METHOD:
        x30_method(c, node, st, a);
        break;
    case XSLT30_V_PREFIX:
        if (strcmp(s, "#default"))
        {
            if (strchr(s, ':') || !*s) x30_bad_value(c, node, a->name, s, "a prefix or #default");
            if (!xml_xslt30_prefix(st, s)) xml_xslt30_raise(c, node, "XTSE0812", "the prefix %s is not declared", s);
        }
        break;
    case XSLT30_V_TOKEN:
        if (!*s || strpbrk(s, " \t\r\n")) x30_bad_value(c, node, a->name, s, "one word");
        break;
    case XSLT30_V_CHAR:
        if (!x30_is_one_char(s)) x30_bad_value(c, node, a->name, s, "one character");
        break;
    case XSLT30_V_DECIMAL:
    {
        Xp3Dec d;
        if (xp3_dec_parse(s, strlen(s), false, &d) == XP3_DEC_OK) break;
        if (!strcmp(a->name, "priority")) xml_xslt30_raise(c, node, "XTSE0530", "the priority \"%s\" is not a decimal number", s);
        x30_bad_value(c, node, a->name, s, "a decimal number");
        break;
    }
    case XSLT30_V_SCHEMATYPE:
        xml_xslt30_name(c, node, st, s);
        xml_xslt30_raise(c, node, "XTSE1660", "the attribute type needs a schema aware processor");
        break;
    case XSLT30_V_VALIDATION:
    {
        static const char words[] = "strip|preserve|lax|strict";
        a->word = x30_find_word(words, sizeof(words) - 1, s);
        if (a->word < 0) x30_bad_value(c, node, a->name, s, "strip, preserve, lax or strict");
        if (a->word == 3) xml_xslt30_raise(c, node, "XTSE1660", "validation=\"strict\" needs a schema aware processor");
        break;
    }
    }
}

static Xslt30Attr *x30_new_attr(Xslt30Compiler *c, Xslt30Instr *i, const char *name, Xslt30ValueKind kind, const char *text)
{
    Xslt30Attr *a = (Xslt30Attr*)xml_xslt30_alloc(c, sizeof(Xslt30Attr));
    a->name = xml_xslt30_strdup(c, name);
    a->kind = kind;
    a->text = text;
    a->word = -1;
    Xslt30Attr **end = &i->attrs;
    while (*end) end = &(*end)->next;
    *end = a;
    return a;
}

static const char *x30_attr_text(Xslt30Compiler *c, XMQAttr *a)
{
    char *v = xml_node_string_value(xml_attr_node(a));
    const char *r = xml_xslt30_strdup(c, v ? v : "");
    free(v);
    return r;
}

static const char *x30_attr_uri(XMQAttr *a)
{
    const char *uri = xml_node_ns_uri(xml_attr_node(a));
    return uri && *uri ? uri : NULL;
}

/** The type and the validation of a node cannot both be given. */
static void x30_check_validation(Xslt30Compiler *c, const XMQNode *node, const char *ns)
{
    if (xml_node_get_attr(node, "type", ns) && xml_node_get_attr(node, "validation", ns))
    {
        xml_xslt30_raise(c, node, "XTSE1505", "the attributes type and validation cannot both be used");
    }
}

/** Check and compile the attributes of an element of XSLT. */
static void x30_attributes(Xslt30Compiler *c, XMQNode *node, Xslt30Instr *i)
{
    const Xslt30Element *e = xml_xslt30_element(i->op);
    const char *p = e->attrs;
    char name[64];
    bool later = i->st->version > 3.0;
    Xslt30AttrType type;
    for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
    {
        const char *uri = x30_attr_uri(a);
        if (uri && strcmp(uri, XSLT30_NS)) continue;
        if (uri || (!xml_xslt30_is_standard_attr(xml_attr_name(a)) && !xml_xslt30_find_attr(e, xml_attr_name(a), &type)))
        {
            if (!later) xml_xslt30_raise(c, node, "XTSE0090", "xsl:%s cannot have the attribute %s%s", e->name, uri ? "xsl:" : "", xml_attr_name(a));
        }
    }
    if (xml_xslt30_find_attr(e, "type", &type) && type.kind == XSLT30_V_SCHEMATYPE && xml_node_get_attr(node, "type", NULL) &&
        !xml_node_get_attr(node, "validation", NULL))
    {
        xml_xslt30_raise(c, node, "XTSE1660", "the attribute type needs a schema aware processor");
    }
    while (xml_xslt30_next_required(&p, name, sizeof(name)))
    {
        if (!xml_node_get_attr(node, name, NULL)) xml_xslt30_raise(c, node, "XTSE0010", "xsl:%s must have the attribute %s", e->name, name);
    }
    x30_check_validation(c, node, NULL);
    for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
    {
        if (x30_attr_uri(a) || !xml_xslt30_find_attr(e, xml_attr_name(a), &type)) continue;
        Xslt30Attr *x = x30_new_attr(c, i, xml_attr_name(a), type.kind, x30_attr_text(c, a));
        x30_value(c, node, i->st, &type, x);
    }
}

// The content of an element //////////////////////////////////////////////////////////////

static bool x30_is_blank_text(const char *s)
{
    return !s[strspn(s, " \t\r\n")];
}

/** Whether the node can be in a sequence constructor. */
static bool x30_is_constructor(const XMQNode *n)
{
    if (!xml_xslt30_is_xsl(n)) return true;
    int op = xml_xslt30_find_element(xml_node_name(n));
    if (op < 0)
    {
        const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(n);
        return st && st->version > 3.0;
    }
    char kind = xml_xslt30_element(op)->kind;
    return kind == 'I' || kind == 'B';
}

/** Whether the node is one of the names in a(b|c)... up to len. */
static bool x30_is_part(const XMQNode *n, const char *part, size_t len)
{
    if (len == 3 && !strncmp(part, "seq", 3)) return x30_is_constructor(n);
    if (!xml_xslt30_is_xsl(n)) return false;
    return x30_find_word(part, len, xml_node_name(n)) >= 0;
}

/** Check the children with the content of the table, see XSLT30_ELEMENTS. */
static void x30_check_content(Xslt30Compiler *c, const XMQNode *node, const Xslt30Element *e)
{
    const XMQNode *n = xml_node_first_child(node);
    const char *p = e->content;
    if (!strcmp(p, "any") || !strcmp(p, "decls")) return;
    if (!*p)
    {
        if (n) xml_xslt30_raise(c, node, "XTSE0260", "xsl:%s must be empty", e->name);
        return;
    }
    if (!strcmp(p, "text"))
    {
        for (; n; n = xml_node_next(n))
        {
            if (xml_node_kind(n) == XML_DOM_ELEMENT) xml_xslt30_raise(c, n, "XTSE0010", "xsl:%s can only have text in it", e->name);
        }
        return;
    }
    while (*p)
    {
        size_t len = strcspn(p, " "), inner = len;
        char repeat = strchr("?*+", p[len-1]) ? p[len-1] : 0;
        const char *part = p;
        if (repeat) inner--;
        if (*part == '(')
        {
            part++;
            inner -= 2;
        }
        bool many = repeat == '*' || repeat == '+' || (inner == 3 && !strncmp(part, "seq", 3));
        size_t count = 0;
        while (n && (many || !count) && x30_is_part(n, part, inner))
        {
            n = xml_node_next(n);
            count++;
        }
        if (!count && (repeat == '+' || (!repeat && !many)))
        {
            xml_xslt30_raise(c, node, "XTSE0010", "xsl:%s must have xsl:%.*s in it", e->name, (int)inner, part);
        }
        p += len;
        while (*p == ' ') p++;
    }
    if (!n) return;
    if (xml_node_kind(n) == XML_DOM_ELEMENT)
    {
        bool is_xsl = xml_xslt30_is_xsl(n);
        bool known = !is_xsl || xml_xslt30_find_element(xml_node_name(n)) >= 0;
        const char *code = xml_xslt30_is_element(n, "include") ? "XTSE0170" : xml_xslt30_is_element(n, "import") ? "XTSE0190" : "XTSE0010";
        xml_xslt30_raise(c, n, code, known ? "%s%s is not allowed here in xsl:%s" : "there is no %s%s in XSLT 3.0, in xsl:%s",
                         is_xsl ? "xsl:" : "", xml_node_name(n), e->name);
    }
    xml_xslt30_raise(c, node, "XTSE0010", "text is not allowed here in xsl:%s", e->name);
}

/** The errors of an element that has both an expression and a content. */
static void x30_check_select(Xslt30Compiler *c, const XMQNode *node, const Xslt30Instr *i)
{
    const char *code = NULL;
    const char *name = "select";
    bool fallback = false, is_try = false;
    switch (i->op)
    {
    case XSLT30_VARIABLE: case XSLT30_PARAM: case XSLT30_WITH_PARAM: code = "XTSE0620"; break;
    case XSLT30_ATTRIBUTE: code = "XTSE0840"; break;
    case XSLT30_VALUE_OF: code = "XTSE0870"; break;
    case XSLT30_PROCESSING_INSTRUCTION: code = "XTSE0880"; break;
    case XSLT30_NAMESPACE: code = "XTSE0910"; fallback = true; break;
    case XSLT30_COMMENT: code = "XTSE0940"; break;
    case XSLT30_SORT: code = "XTSE1015"; break;
    case XSLT30_PERFORM_SORT: code = "XTSE1040"; fallback = true; break;
    case XSLT30_KEY: code = "XTSE1205"; name = "use"; break;
    case XSLT30_BREAK: case XSLT30_ON_COMPLETION: code = "XTSE3125"; break;
    case XSLT30_TRY: code = "XTSE3140"; is_try = fallback = true; break;
    case XSLT30_CATCH: code = "XTSE3150"; break;
    case XSLT30_SEQUENCE: case XSLT30_ON_EMPTY: case XSLT30_ON_NON_EMPTY: code = "XTSE3185"; fallback = true; break;
    case XSLT30_MERGE_KEY: code = "XTSE3200"; break;
    case XSLT30_MAP_ENTRY: code = "XTSE3280"; fallback = true; break;
    case XSLT30_ACCUMULATOR_RULE: code = "XTSE0010"; break;
    default: return;
    }
    bool content = false;
    for (const XMQNode *n = xml_node_first_child(node); n; n = xml_node_next(n))
    {
        if (fallback && xml_xslt30_is_element(n, "fallback")) continue;
        if (is_try && xml_xslt30_is_element(n, "catch")) continue;
        if (i->op == XSLT30_PERFORM_SORT && xml_xslt30_is_element(n, "sort")) continue;
        content = true;
    }
    bool select = xml_xslt30_attr(i, name) != NULL;
    if (content && select) xml_xslt30_raise(c, node, code, "xsl:%s cannot have both the attribute %s and a content", xml_node_name(node), name);
    if (!content && !select && (i->op == XSLT30_KEY || i->op == XSLT30_NAMESPACE))
    {
        xml_xslt30_raise(c, node, code, "xsl:%s must have the attribute %s or a content", xml_node_name(node), name);
    }
}

// Instructions ///////////////////////////////////////////////////////////////////////////

static Xslt30Instr *x30_element(Xslt30Compiler *c, XMQNode *node, Xslt30Instr *parent);

static Xslt30Instr *x30_new_instr(Xslt30Compiler *c, const XMQNode *node, Xslt30Op op, Xslt30Instr *parent)
{
    Xslt30Instr *i = (Xslt30Instr*)xml_xslt30_alloc(c, sizeof(Xslt30Instr));
    i->op = op;
    const XMQNode *e = node;
    while (e && xml_node_kind(e) != XML_DOM_ELEMENT) e = xml_node_parent(e);
    i->st = (const Xslt30Static*)xml_node_user_data(e);
    i->uri = xml_dom_url(xml_node_dom(node));
    i->line = xml_node_line(node);
    i->parent = parent;
    if (parent)
    {
        if (parent->last) parent->last->next = i;
        else parent->first = i;
        parent->last = i;
    }
    return i;
}

/** Put a local variable in scope, it gets the next slot of the declaration. */
static size_t x30_bind(Xslt30Compiler *c, Xslt30Name name)
{
    Xslt30Local *l = (Xslt30Local*)xml_xslt30_alloc(c, sizeof(Xslt30Local));
    l->name = name;
    l->slot = c->component->num_slots++;
    l->outer = c->scope;
    c->scope = l;
    return l->slot;
}

/** Text, or a text value template. */
static void x30_text(Xslt30Compiler *c, const XMQNode *node, Xslt30Instr *i, const char *text)
{
    i->text = xml_xslt30_strdup(c, text);
    if (!i->st->expand_text) return;
    const Xslt30Part *parts;
    size_t n = xml_xslt30_template(c, node, i->st, i->text, &parts);
    if (n == 0) i->text = "";
    else if (n == 1 && !parts[0].expr) i->text = parts[0].text;
    else
    {
        i->text = NULL;
        i->parts = parts;
        i->num_parts = n;
    }
}

static void x30_children(Xslt30Compiler *c, XMQNode *node, Xslt30Instr *i)
{
    Xslt30Local *scope = c->scope;
    for (XMQNode *n = xml_node_first_child(node); n; n = xml_node_next(n))
    {
        // The variables of xsl:try are not in scope in its xsl:catch.
        if (i->op == XSLT30_TRY && xml_xslt30_is_element(n, "catch")) c->scope = scope;
        if (xml_node_kind(n) == XML_DOM_ELEMENT) x30_element(c, n, i);
        else x30_text(c, node, x30_new_instr(c, n, XSLT30_LITERAL_TEXT, i), xml_node_content(n));
    }
    c->scope = scope;
}

static const Xslt30Alias *x30_find_alias(Xslt30Compiler *c, const char *uri)
{
    for (const Xslt30Alias *a = c->s->aliases; a; a = a->next)
    {
        if (a->package == c->component->package && !strcmp(a->from, uri ? uri : "")) return a;
    }
    return NULL;
}

static bool x30_is_in(const char *const *list, size_t n, const char *uri)
{
    for (size_t i = 0; i < n; i++) if (!strcmp(list[i], uri)) return true;
    return false;
}

/** Whether the URI is the result of an xsl:namespace-alias of the package. */
static bool x30_is_alias_target(Xslt30Compiler *c, const char *uri)
{
    for (const Xslt30Alias *a = c->s->aliases; a; a = a->next)
    {
        if (a->package == c->component->package && *a->to && !strcmp(a->to, uri)) return true;
    }
    return false;
}

static void x30_add_result_namespace(Xslt30Compiler *c, const Xslt30Static *st, XmlXPathNamespace *all, size_t *num, const char *prefix, const char *uri)
{
    const Xslt30Alias *a = x30_find_alias(c, uri);
    // A namespace of a target namespace URI is copied, also when it is excluded or itself aliased (11.1.4).
    if (x30_is_alias_target(c, uri)) {}
    else if (a)
    {
        if (!*a->to) return;
        prefix = a->prefix;
        uri = a->to;
    }
    else if (!strcmp(uri, XSLT30_NS) || x30_is_in(st->excluded, st->num_excluded, uri) ||
             x30_is_in(st->extensions, st->num_extensions, uri)) return;
    for (size_t i = 0; i < *num; i++) if (!strcmp(all[i].prefix, prefix)) return;
    all[*num].prefix = prefix;
    all[*num].uri = uri;
    (*num)++;
}

static void x30_literal_element(Xslt30Compiler *c, XMQNode *node, Xslt30Instr *i)
{
    static const struct { const char *name; Xslt30ValueKind kind; } own[] =
    {
        { "inherit-namespaces", XSLT30_V_BOOL }, { "type", XSLT30_V_SCHEMATYPE },
        { "use-attribute-sets", XSLT30_V_QNAMES }, { "validation", XSLT30_V_VALIDATION },
    };
    const Xslt30Static *st = i->st;
    const char *uri = xml_node_ns_uri(node);
    const char *prefix = xml_node_ns_prefix(node);
    i->name.local = xml_xslt30_strdup(c, xml_node_name(node));
    i->name.uri = uri && *uri ? xml_xslt30_strdup(c, uri) : NULL;
    i->prefix = prefix ? xml_xslt30_strdup(c, prefix) : "";
    const Xslt30Alias *alias = x30_find_alias(c, uri);
    if (alias)
    {
        i->name.uri = *alias->to ? alias->to : NULL;
        i->prefix = alias->prefix;
    }
    x30_check_validation(c, node, XSLT30_NS);
    for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
    {
        const char *name = xml_attr_name(a);
        uri = x30_attr_uri(a);
        Xslt30AttrType type;
        memset(&type, 0, sizeof(type));
        if (uri && !strcmp(uri, XSLT30_NS))
        {
            if (xml_xslt30_is_standard_attr(name)) continue;
            size_t k = 0, num = sizeof(own) / sizeof(own[0]);
            while (k < num && strcmp(own[k].name, name)) k++;
            if (k == num)
            {
                if (st->version > 3.0) continue;
                xml_xslt30_raise(c, node, "XTSE0805", "there is no attribute xsl:%s for a literal result element", name);
            }
            type.kind = own[k].kind;
            x30_value(c, node, st, &type, x30_new_attr(c, i, name, type.kind, x30_attr_text(c, a)));
            continue;
        }
        Xslt30Attr *x = x30_new_attr(c, i, name, XSLT30_V_STRING, x30_attr_text(c, a));
        prefix = xml_node_ns_prefix(xml_attr_node(a));
        x->qname.local = x->name;
        x->qname.uri = uri ? xml_xslt30_strdup(c, uri) : NULL;
        alias = uri ? x30_find_alias(c, uri) : NULL;
        if (alias)
        {
            x->qname.uri = *alias->to ? alias->to : NULL;
            prefix = alias->prefix;
        }
        if (prefix && *prefix && x->qname.uri)
        {
            size_t size = strlen(prefix) + strlen(name) + 2;
            char *q = (char*)xml_xslt30_alloc(c, size);
            snprintf(q, size, "%s:%s", prefix, name);
            x->name = q;
        }
        type.is_template = true;
        x30_value(c, node, st, &type, x);
    }
    XmlXPathNamespace *all = (XmlXPathNamespace*)xml_xslt30_alloc(c, (st->xpath.num_namespaces + 1) * sizeof(XmlXPathNamespace));
    if (st->default_ns) x30_add_result_namespace(c, st, all, &i->num_namespaces, "", st->default_ns);
    for (size_t n = 0; n < st->xpath.num_namespaces; n++)
    {
        const XmlXPathNamespace *ns = &st->xpath.namespaces[n];
        if (strcmp(ns->prefix, "xml")) x30_add_result_namespace(c, st, all, &i->num_namespaces, ns->prefix, ns->uri);
    }
    i->namespaces = all;
}

/** The name of the declaration, variable or parameter, which must not be reserved. */
static Xslt30Name x30_declared_name(Xslt30Compiler *c, const XMQNode *node, const Xslt30Instr *i)
{
    const Xslt30Attr *a = xml_xslt30_attr(i, "name");
    Xslt30Name n = { NULL, NULL };
    if (!a || !a->num_names || i->op == XSLT30_CALL_TEMPLATE) return n;
    n = a->names[0];
    if (xml_xslt30_is_reserved(n.uri) && !(i->op == XSLT30_TEMPLATE && !strcmp(n.uri, XSLT30_NS) && !strcmp(n.local, "initial-template")))
    {
        xml_xslt30_raise(c, node, "XTSE0080", "the namespace of the name %s is reserved", a->text);
    }
    return n;
}

/** Whether a type allows the empty sequence. */
static bool x30_allows_empty(const Xslt30Attr *as)
{
    size_t n = as ? strlen(as->text) : 0;
    return !n || as->text[n-1] == '?' || as->text[n-1] == '*' || !strncmp(as->text, "empty-sequence", 14);
}

/** The rules for xsl:param, and for the attributes that only a global variable can have. */
static void x30_check_variable(Xslt30Compiler *c, const XMQNode *node, const Xslt30Instr *i)
{
    const Xslt30Instr *p = i->parent;
    bool has_value = xml_xslt30_attr(i, "select") || xml_node_first_child(node);
    if (p && x30_word_is(i, "static", 1)) xml_xslt30_raise(c, node, "XTSE0020", "only a global variable can be static");
    if (p && xml_xslt30_attr(i, "visibility")) xml_xslt30_raise(c, node, "XTSE0020", "only a global variable can have a visibility");
    if (!p && x30_word_is(i, "visibility", 3) && has_value) xml_xslt30_raise(c, node, "XTSE0620", "an abstract variable must not have a value");
    if (i->op != XSLT30_PARAM) return;
    bool in_function = p && p->op == XSLT30_FUNCTION;
    if (x30_word_is(i, "tunnel", 1) && !(p && p->op == XSLT30_TEMPLATE))
    {
        xml_xslt30_raise(c, node, "XTSE0020", "only a parameter of a template can be a tunnel parameter");
    }
    if (in_function)
    {
        if (has_value) xml_xslt30_raise(c, node, "XTSE0760", "a parameter of a function cannot have a default value");
        if (x30_word_is(i, "required", 0)) xml_xslt30_raise(c, node, "XTSE0020", "a parameter of a function is always required");
        return;
    }
    bool required = x30_word_is(i, "required", 1);
    if (required && has_value) xml_xslt30_raise(c, node, "XTSE0010", "a required parameter cannot have a default value");
    if (p && p->op == XSLT30_ITERATE)
    {
        if (required) xml_xslt30_raise(c, node, "XTSE0020", "a parameter of xsl:iterate cannot be required");
        if (!has_value && !x30_allows_empty(xml_xslt30_attr(i, "as")))
        {
            xml_xslt30_raise(c, node, "XTSE3520", "the parameter of xsl:iterate must have a value");
        }
    }
}

/** Two sibling xsl:param or xsl:with-param must have different names. */
static void x30_check_siblings(Xslt30Compiler *c, const XMQNode *node, const Xslt30Instr *i, const char *code)
{
    for (const Xslt30Instr *s = i->parent ? i->parent->first : NULL; s && s != i; s = s->next)
    {
        if (s->op == i->op && xml_xslt30_same_name(s->name, i->name)) xml_xslt30_raise(c, node, code, "there are two parameters %s", i->name.local);
    }
}

/** The rules of single instructions that the table does not have. */
static void x30_check_element(Xslt30Compiler *c, const XMQNode *node, const Xslt30Instr *i)
{
    switch (i->op)
    {
    case XSLT30_TEMPLATE:
    {
        bool match = xml_xslt30_attr(i, "match") != NULL, name = xml_xslt30_attr(i, "name") != NULL;
        if (!match && !name) xml_xslt30_raise(c, node, "XTSE0500", "xsl:template must have the attribute match or name");
        if (!match && (xml_xslt30_attr(i, "mode") || xml_xslt30_attr(i, "priority")))
        {
            xml_xslt30_raise(c, node, "XTSE0500", "xsl:template without match cannot have the attributes mode and priority");
        }
        if (!name && xml_xslt30_attr(i, "visibility")) xml_xslt30_raise(c, node, "XTSE0500", "xsl:template without name cannot have the attribute visibility");
        break;
    }
    case XSLT30_FUNCTION:
    {
        if (!i->name.uri) xml_xslt30_raise(c, node, "XTSE0740", "the name of the function %s must have a namespace", i->name.local);
        const Xslt30Attr *a = xml_xslt30_attr(i, "override"), *b = xml_xslt30_attr(i, "override-extension-function");
        if (a && b && a->word != b->word) xml_xslt30_raise(c, node, "XTSE0020", "override and override-extension-function must be the same");
        const Xslt30Attr *s = xml_xslt30_attr(i, "streamability");
        static const char words[] = "unclassified|absorbing|inspection|filter|shallow-descent|deep-descent|ascent";
        if (!s) break;
        int w = x30_find_word(words, sizeof(words) - 1, s->text);
        if (w < 0 && !strchr(s->text, ':') && strncmp(s->text, "Q{", 2)) x30_bad_value(c, node, "streamability", s->text, "one of the categories of XSLT");
        if (w != 0 && !xml_xslt30_is_element(xml_node_first_child(node), "param"))
        {
            xml_xslt30_raise(c, node, "XTSE3155", "a function without parameters has no streamability");
        }
        break;
    }
    case XSLT30_CONTEXT_ITEM: case XSLT30_GLOBAL_CONTEXT_ITEM:
        if (xml_xslt30_attr(i, "as") && x30_word_is(i, "use", 2))
        {
            xml_xslt30_raise(c, node, i->op == XSLT30_CONTEXT_ITEM ? "XTSE3088" : "XTSE3089", "an absent context item has no type");
        }
        if (i->op == XSLT30_CONTEXT_ITEM && x30_word_is(i, "use", 2) && !xml_xslt30_attr(i->parent, "name"))
        {
            xml_xslt30_raise(c, node, "XTSE0020", "a template without a name always has a context item");
        }
        break;
    case XSLT30_MODE:
        if (!xml_xslt30_attr(i, "name") && xml_xslt30_attr(i, "visibility") && !x30_word_is(i, "visibility", 1))
        {
            xml_xslt30_raise(c, node, "XTSE0020", "the unnamed mode must be private");
        }
        break;
    case XSLT30_NUMBER:
        if (xml_xslt30_attr(i, "value") && (xml_xslt30_attr(i, "select") || xml_xslt30_attr(i, "level") ||
                                           xml_xslt30_attr(i, "count") || xml_xslt30_attr(i, "from")))
        {
            xml_xslt30_raise(c, node, "XTSE0975", "xsl:number with value cannot have select, level, count and from");
        }
        break;
    case XSLT30_SORT:
        if (xml_xslt30_attr(i, "stable") && i->parent->first != i) xml_xslt30_raise(c, node, "XTSE1017", "only the first xsl:sort can have the attribute stable");
        break;
    case XSLT30_FOR_EACH_GROUP:
    {
        int by = xml_xslt30_attr(i, "group-by") != NULL, adjacent = xml_xslt30_attr(i, "group-adjacent") != NULL;
        int n = by + adjacent + (xml_xslt30_attr(i, "group-starting-with") != NULL) + (xml_xslt30_attr(i, "group-ending-with") != NULL);
        if (n != 1)
        {
            xml_xslt30_raise(c, node, "XTSE1080", "xsl:for-each-group must have one of group-by, group-adjacent, group-starting-with and group-ending-with");
        }
        if (!by && !adjacent && (xml_xslt30_attr(i, "collation") || xml_xslt30_attr(i, "composite")))
        {
            xml_xslt30_raise(c, node, "XTSE1090", "collation and composite need group-by or group-adjacent");
        }
        break;
    }
    case XSLT30_ANALYZE_STRING:
        if (!xml_xslt30_is_element(xml_node_first_child(node), "matching-substring") &&
            !xml_xslt30_is_element(xml_node_first_child(node), "non-matching-substring"))
        {
            xml_xslt30_raise(c, node, "XTSE1130", "xsl:analyze-string must have xsl:matching-substring or xsl:non-matching-substring in it");
        }
        break;
    case XSLT30_MERGE_SOURCE:
    {
        bool item = xml_xslt30_attr(i, "for-each-item") != NULL, source = xml_xslt30_attr(i, "for-each-source") != NULL;
        // The specification does not allow use-accumulators with for-each-item, the suite does.
        if ((item && (source || x30_word_is(i, "streamable", 1))) || (!item && !source && xml_xslt30_attr(i, "use-accumulators")))
        {
            xml_xslt30_raise(c, node, "XTSE3195", "for-each-item cannot be used with for-each-source and streamable, and use-accumulators needs one of them");
        }
        break;
    }
    case XSLT30_DECIMAL_FORMAT:
    {
        const Xslt30Attr *z = xml_xslt30_attr(i, "zero-digit");
        if (!z) break;
        // The code point of the one character.
        const unsigned char *s = (const unsigned char*)z->text;
        uint32_t cp = *s < 0x80 ? *s : *s < 0xe0 ? *s & 0x1f : *s < 0xf0 ? *s & 0x0f : *s & 0x07;
        for (s++; *s; s++) cp = cp << 6 | (*s & 0x3f);
        if (xp3_digit_zero(cp) != cp) xml_xslt30_raise(c, node, "XTSE1295", "the zero-digit \"%s\" is not a zero", z->text);
        break;
    }
    case XSLT30_KEY:
    {
        Xslt30Attr *a = (Xslt30Attr*)xml_xslt30_attr(i, "collation");
        if (!a) break;
        a->text = xml_xslt30_resolve(c, node, a->text, i->st->xpath.base_uri);
        if (!xml_xslt30_is_collation(c, a->text)) xml_xslt30_raise(c, node, "XTSE1210", "the collation %s is not supported", a->text);
        break;
    }
    case XSLT30_IMPORT_SCHEMA:
        xml_xslt30_raise(c, node, "XTSE1650", "xsl:import-schema needs a schema aware processor");
        break;
    default:
        break;
    }
}

/** Make the instruction of an element with its children. */
static Xslt30Instr *x30_element(Xslt30Compiler *c, XMQNode *node, Xslt30Instr *parent)
{
    static const char err_ns[] = "http://www.w3.org/2005/xqt-errors";
    static const char *const err_vars[] = { "code", "description", "value", "module", "line-number", "column-number" };
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(node);
    if (!xml_xslt30_is_xsl(node) && !x30_is_in(st->extensions, st->num_extensions, xml_node_ns_uri(node) ? xml_node_ns_uri(node) : ""))
    {
        Xslt30Instr *i = x30_new_instr(c, node, XSLT30_LITERAL_ELEMENT, parent);
        x30_literal_element(c, node, i);
        // Checks that the children can be in a sequence constructor.
        for (const XMQNode *n = xml_node_first_child(node); n; n = xml_node_next(n))
        {
            if (!x30_is_constructor(n))
            {
                bool known = xml_xslt30_find_element(xml_node_name(n)) >= 0;
                xml_xslt30_raise(c, n, "XTSE0010", known ? "xsl:%s is not allowed here" : "there is no xsl:%s in XSLT 3.0", xml_node_name(n));
            }
        }
        x30_children(c, node, i);
        return i;
    }
    int op = xml_xslt30_is_xsl(node) ? xml_xslt30_find_element(xml_node_name(node)) : -1;
    if (op < 0)
    {
        Xslt30Instr *i = x30_new_instr(c, node, XSLT30_UNKNOWN, parent);
        i->name.local = xml_xslt30_strdup(c, xml_node_name(node));
        i->name.uri = xml_xslt30_strdup(c, xml_node_ns_uri(node));
        for (XMQNode *n = xml_node_first_child(node); n; n = xml_node_next(n)) if (xml_xslt30_is_element(n, "fallback")) x30_element(c, n, i);
        if (!i->first && xml_xslt30_is_xsl(node)) xml_xslt30_raise(c, node, "XTSE0010", "there is no xsl:%s in XSLT 3.0", xml_node_name(node));
        return i;
    }
    const Xslt30Element *e = xml_xslt30_element(op);
    Xslt30Instr *i = x30_new_instr(c, node, (Xslt30Op)op, parent);
    if (parent && (op == XSLT30_ON_EMPTY || op == XSLT30_ON_NON_EMPTY)) parent->is_conditional = true;
    Xslt30Local *scope = c->scope;
    if (op == XSLT30_CATCH)
    {
        for (size_t v = 0; v < 6; v++)
        {
            Xslt30Name n = { err_ns, err_vars[v] };
            size_t slot = x30_bind(c, n);
            if (!v) i->slot = slot;
        }
    }
    if (op == XSLT30_ACCUMULATOR_RULE)
    {
        Xslt30Name n = { NULL, "value" };
        i->slot = x30_bind(c, n);
    }
    x30_attributes(c, node, i);
    i->name = x30_declared_name(c, node, i);
    if (!parent) c->component->decl = i;
    // These say more than the check of the content.
    x30_check_element(c, node, i);
    x30_check_content(c, node, e);
    x30_check_select(c, node, i);
    bool is_variable = op == XSLT30_VARIABLE || op == XSLT30_PARAM;
    if (is_variable) x30_check_variable(c, node, i);
    if (op == XSLT30_PARAM) x30_check_siblings(c, node, i, "XTSE0580");
    if (op == XSLT30_WITH_PARAM) x30_check_siblings(c, node, i, "XTSE0670");
    if (op == XSLT30_APPLY_IMPORTS && c->component && c->component->overrides && xml_node_get_attr(c->component->node, "match", NULL))
    {
        xml_xslt30_raise(c, node, "XTSE3460", "a template rule in xsl:override cannot have xsl:apply-imports, use xsl:next-match");
    }

    if (op == XSLT30_TEXT)
    {
        const XMQNode *t = xml_node_first_child(node);
        x30_text(c, node, i, t ? xml_node_content(t) : "");
    }
    // The declarations in xsl:override are components of their own.
    else if (op != XSLT30_OVERRIDE) x30_children(c, node, i);

    c->scope = scope;
    // A variable is in scope after its own element.
    if (is_variable && parent) i->slot = x30_bind(c, i->name);
    return i;
}

// Checks of the whole stylesheet /////////////////////////////////////////////////////////

/** Stop with an error at the instruction, the text can have one %s. */
static void x30_fail(Xslt30Compiler *c, const Xslt30Instr *i, const char *code, const char *before, const char *arg, const char *after)
{
    c->at = i;
    xml_xslt30_raise(c, NULL, code, "%s%s%s", before, arg, after);
}

static bool x30_is_original(Xslt30Name name)
{
    return name.uri && !strcmp(name.uri, XSLT30_NS) && !strcmp(name.local, "original");
}

/** The component that a name in the package refers to. */
static const Xslt30Component *x30_find_component(Xslt30Compiler *c, const Xslt30Package *from, Xslt30ComponentKind kind, Xslt30Name name)
{
    if (x30_is_original(name) && (kind == XSLT30_C_TEMPLATE || kind == XSLT30_C_ATTRIBUTE_SET))
    {
        const char *code, *message;
        const Xslt30Component *k = xml_xslt30_original(c, kind, &code, &message);
        if (!k) xml_xslt30_raise(c, NULL, code, "%s", message);
        return k;
    }
    return xml_xslt30_bind(c->s, from, kind, name, 0);
}

/** The child xsl:param (or xsl:with-param) with the name that is not a tunnel parameter. */
static const Xslt30Instr *x30_find_param_instr(const Xslt30Instr *i, Xslt30Op op, Xslt30Name name)
{
    for (const Xslt30Instr *p = i->first; p; p = p->next)
    {
        if (p->op == op && !x30_word_is(p, "tunnel", 1) && xml_xslt30_same_name(p->name, name)) return p;
    }
    return NULL;
}

static void x30_check_call(Xslt30Compiler *c, Xslt30Instr *i)
{
    const Xslt30Attr *a = xml_xslt30_attr(i, "name");
    i->target = (Xslt30Component*)x30_find_component(c, i->st->package, XSLT30_C_TEMPLATE, a->names[0]);
    if (!i->target) x30_fail(c, i, "XTSE0650", "there is no template with the name ", a->text, "");
    const Xslt30Instr *t = i->target->decl;
    for (const Xslt30Instr *w = i->first; w; w = w->next)
    {
        if (w->op != XSLT30_WITH_PARAM || x30_word_is(w, "tunnel", 1)) continue;
        if (!x30_find_param_instr(t, XSLT30_PARAM, w->name)) x30_fail(c, w, "XTSE0680", "the template has no parameter ", w->name.local, "");
    }
    for (const Xslt30Instr *p = t->first; p; p = p->next)
    {
        if (p->op != XSLT30_PARAM || !x30_word_is(p, "required", 1) || x30_word_is(p, "tunnel", 1)) continue;
        if (!x30_find_param_instr(i, XSLT30_WITH_PARAM, p->name)) x30_fail(c, i, "XTSE0690", "the parameter ", p->name.local, " of the template is required");
    }
}

/** Find the xsl:iterate of an xsl:break or xsl:next-iteration, which must be in a tail position. */
static const Xslt30Instr *x30_tail_iterate(Xslt30Compiler *c, const Xslt30Instr *i)
{
    const char *name = xml_xslt30_element(i->op)->name;
    for (const Xslt30Instr *s = i; s; s = s->parent)
    {
        if (s != i && s->op == XSLT30_ITERATE) return s;
        bool is_branch = s->op == XSLT30_WHEN || s->op == XSLT30_OTHERWISE || s->op == XSLT30_CATCH;
        if (s != i && !is_branch && s->op != XSLT30_IF && s->op != XSLT30_CHOOSE && s->op != XSLT30_TRY) break;
        for (const Xslt30Instr *n = is_branch ? NULL : s->next; n; n = n->next)
        {
            if (n->op != XSLT30_FALLBACK && n->op != XSLT30_CATCH) x30_fail(c, i, "XTSE3120", "xsl:", name, " must be the last instruction in xsl:iterate");
        }
    }
    const Xslt30Instr *outer = i;
    while (outer && outer->op != XSLT30_ITERATE) outer = outer->parent;
    x30_fail(c, i, outer ? "XTSE3120" : "XTSE0010", "xsl:", name, outer ? " is not in a tail position of xsl:iterate" : " is not in xsl:iterate");
    return NULL;
}

static void x30_check_merge(Xslt30Compiler *c, const Xslt30Instr *i)
{
    size_t keys = 0;
    for (const Xslt30Instr *s = i->first; s; s = s->next)
    {
        if (s->op != XSLT30_MERGE_SOURCE) continue;
        size_t n = 0;
        for (const Xslt30Instr *k = s->first; k; k = k->next) n += k->op == XSLT30_MERGE_KEY;
        if (s != i->first && n != keys) x30_fail(c, s, "XTSE2200", "every xsl:merge-source must have the same number of xsl:merge-key", "", "");
        keys = n;
        const Xslt30Attr *a = xml_xslt30_attr(s, "name");
        for (const Xslt30Instr *t = i->first; a && t != s; t = t->next)
        {
            const Xslt30Attr *b = xml_xslt30_attr(t, "name");
            if (b && !strcmp(a->text, b->text)) x30_fail(c, s, "XTSE3190", "there are two xsl:merge-source with the name ", a->text, "");
        }
    }
}

static void x30_check_mode_declared(Xslt30Compiler *c, const Xslt30Instr *i, Xslt30Name mode)
{
    const Xslt30Package *p = i->st->package;
    if (!p->declared_modes || !strcmp(mode.local, "#all") || !strcmp(mode.local, "#current")) return;
    // A template in xsl:override adds rules to a mode of the used package.
    if (c->component && c->component->overrides) return;
    if (!xml_xslt30_is_declared_mode(c->s, p, mode)) x30_fail(c, i, "XTSE3085", "the mode ", mode.local, " is not declared");
}

static void x30_check_modes(Xslt30Compiler *c, Xslt30Instr *i)
{
    const Xslt30Attr *a = xml_xslt30_attr(i, "mode");
    if (!a) x30_check_mode_declared(c, i, i->st->default_mode);
    for (size_t n = 0; a && n < a->num_names; n++) x30_check_mode_declared(c, i, a->names[n]);
    if (i->op != XSLT30_APPLY_TEMPLATES) return;
    Xslt30Name mode = a ? a->names[0] : i->st->default_mode;
    if (!strcmp(mode.local, "#current") && !mode.uri) return;
    i->mode = xml_xslt30_bind_mode(c->s, i->st->package, mode);
}

static void x30_check_names(Xslt30Compiler *c, const Xslt30Instr *i, const char *attr, Xslt30ComponentKind kind, const char *code, const char *message)
{
    Xslt30Attr *a = (Xslt30Attr*)xml_xslt30_attr(i, attr);
    if (!a) return;
    const Xslt30Component **targets = (const Xslt30Component**)xml_xslt30_alloc(c, (a->num_names + 1) * sizeof(Xslt30Component*));
    for (size_t n = 0; n < a->num_names; n++)
    {
        if (!strcmp(a->names[n].local, "#all")) continue;
        targets[n] = x30_find_component(c, i->st->package, kind, a->names[n]);
        if (!targets[n]) x30_fail(c, i, code, message, a->names[n].local, "");
    }
    a->targets = targets;
}

/** In a sequence constructor xsl:on-empty is the last, and there is only one. */
static void x30_check_on_empty(Xslt30Compiler *c, const Xslt30Instr *i)
{
    for (const Xslt30Instr *n = i->next; n; n = n->next)
    {
        if (n->op == XSLT30_FALLBACK || n->op == XSLT30_CATCH) continue;
        if (n->op == XSLT30_LITERAL_TEXT && n->text && x30_is_blank_text(n->text)) continue;
        x30_fail(c, i, "XTSE0010", "xsl:on-empty must be last", "", "");
    }
}

static void x30_check_tree(Xslt30Compiler *c, Xslt30Instr *i)
{
    // An error of the checks is at this element.
    c->at = i;
    // The attribute default-mode refers to the mode.
    if (strcmp(i->st->default_mode.local, "#unnamed") && (!i->parent || i->parent->st->default_mode.local != i->st->default_mode.local))
    {
        x30_check_mode_declared(c, i, i->st->default_mode);
    }
    switch (i->op)
    {
    case XSLT30_CALL_TEMPLATE: x30_check_call(c, i); break;
    case XSLT30_APPLY_TEMPLATES: x30_check_modes(c, i); break;
    case XSLT30_TEMPLATE: if (xml_xslt30_attr(i, "match")) x30_check_modes(c, i); break;
    case XSLT30_MERGE: x30_check_merge(c, i); break;
    case XSLT30_ON_EMPTY: x30_check_on_empty(c, i); break;
    case XSLT30_BREAK: x30_tail_iterate(c, i); break;
    case XSLT30_NEXT_ITERATION:
    {
        const Xslt30Instr *iterate = x30_tail_iterate(c, i);
        for (const Xslt30Instr *w = i->first; w; w = w->next)
        {
            if (w->op == XSLT30_WITH_PARAM && !x30_find_param_instr(iterate, XSLT30_PARAM, w->name))
            {
                x30_fail(c, w, "XTSE3130", "the xsl:iterate has no parameter ", w->name.local, "");
            }
        }
        break;
    }
    case XSLT30_FORK:
    {
        size_t groups = 0, others = 0;
        for (const Xslt30Instr *n = i->first; n; n = n->next)
        {
            groups += n->op == XSLT30_FOR_EACH_GROUP;
            others += n->op == XSLT30_SEQUENCE;
        }
        if (groups > 1 || (groups && others)) x30_fail(c, i, "XTSE0010", "xsl:fork has one xsl:for-each-group or only xsl:sequence in it", "", "");
        break;
    }
    default:
        break;
    }
    x30_check_names(c, i, "use-attribute-sets", XSLT30_C_ATTRIBUTE_SET, "XTSE0710", "there is no attribute set ");
    x30_check_names(c, i, "use-accumulators", XSLT30_C_ACCUMULATOR, "XTSE3300", "there is no accumulator ");
    x30_check_names(c, i, "use-character-maps", XSLT30_C_CHARACTER_MAP, "XTSE1590", "there is no character map ");
    for (Xslt30Instr *n = i->first; n; n = n->next) x30_check_tree(c, n);
}

/** Whether the attribute sets or character maps that from uses lead to the name. */
static bool x30_is_circular(Xslt30Compiler *c, const Xslt30Component *from, Xslt30Name name, const char *attr, size_t depth)
{
    if (depth > c->s->num_components) return false;
    for (const Xslt30Component *k = c->s->first; k; k = k->next)
    {
        if (k->kind != from->kind || k->overridden || k->package != from->package || !xml_xslt30_same_name(k->name, from->name)) continue;
        const Xslt30Attr *a = xml_xslt30_attr(k->decl, attr);
        for (size_t n = 0; a && n < a->num_names; n++)
        {
            if (xml_xslt30_same_name(a->names[n], name)) return true;
            if (x30_is_original(a->names[n])) continue;
            // A circle through another package is found when the transform runs.
            const Xslt30Component *next = x30_find_component(c, k->package, from->kind, a->names[n]);
            if (next && next->package == k->package && x30_is_circular(c, next, name, attr, depth + 1)) return true;
        }
    }
    return false;
}

// Declarations ///////////////////////////////////////////////////////////////////////////

static Xslt30ComponentKind x30_component_kind(int op)
{
    switch (op)
    {
    case XSLT30_TEMPLATE: return XSLT30_C_TEMPLATE;
    case XSLT30_FUNCTION: return XSLT30_C_FUNCTION;
    case XSLT30_VARIABLE: case XSLT30_PARAM: return XSLT30_C_VARIABLE;
    case XSLT30_ATTRIBUTE_SET: return XSLT30_C_ATTRIBUTE_SET;
    case XSLT30_KEY: return XSLT30_C_KEY;
    case XSLT30_ACCUMULATOR: return XSLT30_C_ACCUMULATOR;
    case XSLT30_CHARACTER_MAP: return XSLT30_C_CHARACTER_MAP;
    case XSLT30_MODE: return XSLT30_C_MODE;
    case XSLT30_OUTPUT: return XSLT30_C_OUTPUT;
    case XSLT30_DECIMAL_FORMAT: return XSLT30_C_DECIMAL_FORMAT;
    default: return XSLT30_C_OTHER;
    }
}

/** Make the component of a declaration with its name, the rest comes later. */
static void x30_register(Xslt30Compiler *c, Xslt30Declaration *d)
{
    XMQNode *node = d->node;
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(node);
    bool simplified = !xml_xslt30_is_xsl(node);
    int op = simplified ? XSLT30_TEMPLATE : xml_xslt30_find_element(xml_node_name(node));
    bool is_root = d->is_root;
    char kind = op < 0 ? '-' : xml_xslt30_element(op)->kind;
    bool is_expose = op == XSLT30_EXPOSE && xml_xslt30_is_element(xml_node_parent(node), "package");
    if (!is_root && !simplified && kind != 'D' && kind != 'B' && !is_expose)
    {
        // A declaration of a later version is ignored.
        if (st->version > 3.0) return;
        xml_xslt30_raise(c, node, "XTSE0010", op < 0 ? "there is no xsl:%s in XSLT 3.0" : "xsl:%s is not a declaration", xml_node_name(node));
    }
    Xslt30Component *k = d->component;
    if (!k)
    {
        k = (Xslt30Component*)xml_xslt30_alloc(c, sizeof(Xslt30Component));
        k->kind = x30_component_kind(op);
        const char *name = simplified ? NULL : xml_xslt30_dom_attr(c, node, "name", NULL);
        if (name && k->kind != XSLT30_C_OTHER) k->name = xml_xslt30_name(c, node, st, name);
        else if (!name && (kind == 'B' || op == XSLT30_PARAM || op == XSLT30_FUNCTION))
        {
            xml_xslt30_raise(c, node, "XTSE0010", "xsl:%s must have the attribute name", xml_node_name(node));
        }
        if (k->kind == XSLT30_C_VARIABLE) xml_xslt30_add_global(c, k);
        for (XMQNode *n = xml_node_first_child(node); op == XSLT30_FUNCTION && n; n = xml_node_next(n)) k->arity += xml_xslt30_is_element(n, "param");
    }
    k->node = node;
    k->package = st->package;
    k->overrides = d->overrides;
    k->precedence = d->level->precedence;
    k->first_precedence = d->level->first_precedence;
    k->position = c->s->num_components++;
    k->function.id = XSLT30_FIRST_FUNCTION + k->position;
    if (c->s->last) c->s->last->next = k;
    else c->s->first = k;
    c->s->last = k;
}

/** Find the declarations that others with the same name override. */
static void x30_override(Xslt30Compiler *c)
{
    for (Xslt30Component *a = c->s->first; a; a = a->next)
    {
        const char *code = a->kind == XSLT30_C_TEMPLATE ? "XTSE0660" : a->kind == XSLT30_C_FUNCTION ? "XTSE0770"
            : a->kind == XSLT30_C_VARIABLE ? "XTSE0630" : a->kind == XSLT30_C_CHARACTER_MAP ? "XTSE1580"
            : a->kind == XSLT30_C_ACCUMULATOR ? "XTSE3350" : NULL;
        if (!code || !a->name.local) continue;
        const Xslt30Component *same = NULL;
        for (const Xslt30Component *b = c->s->first; b; b = b->next)
        {
            if (b == a || b->kind != a->kind || b->arity != a->arity || b->package != a->package || !xml_xslt30_same_name(a->name, b->name)) continue;
            if (b->precedence > a->precedence) a->overridden = true;
            if (b->precedence == a->precedence && b->position < a->position) same = b;
        }
        if (same && !a->overridden) xml_xslt30_raise(c, a->node, code, "xsl:%s %s is declared twice", xml_node_name(a->node), a->name.local);
    }
}

static const char *x30_alias_uri(Xslt30Compiler *c, const Xslt30Component *k, const char *attr)
{
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(k->node);
    const char *prefix = xml_xslt30_dom_attr(c, k->node, attr, NULL);
    if (!prefix) xml_xslt30_raise(c, k->node, "XTSE0010", "xsl:namespace-alias must have the attribute %s", attr);
    prefix = xml_xslt30_trim(c, prefix);
    const char *uri = !strcmp(prefix, "#default") ? (st->default_ns ? st->default_ns : "") : xml_xslt30_prefix(st, prefix);
    if (!uri) xml_xslt30_raise(c, k->node, "XTSE0812", "the prefix %s is not declared", prefix);
    return uri;
}

static void x30_namespace_alias(Xslt30Compiler *c, const Xslt30Component *k)
{
    const char *from = x30_alias_uri(c, k, "stylesheet-prefix"), *to = x30_alias_uri(c, k, "result-prefix");
    const char *prefix = xml_xslt30_trim(c, xml_xslt30_dom_attr(c, k->node, "result-prefix", NULL));
    Xslt30Alias *a = c->s->aliases;
    while (a && (a->package != k->package || strcmp(a->from, from))) a = a->next;
    if (a)
    {
        // Conflicts are only errors when no other declaration has a higher precedence.
        if (a->precedence > k->precedence) return;
        if (a->precedence == k->precedence && strcmp(a->to, to))
        {
            for (const Xslt30Component *b = k->next; b; b = b->next)
            {
                if (xml_xslt30_is_element(b->node, "namespace-alias") && b->package == k->package && b->precedence > k->precedence &&
                    !strcmp(x30_alias_uri(c, b, "stylesheet-prefix"), from)) return;
            }
            xml_xslt30_raise(c, k->node, "XTSE0810", "there are two aliases for the namespace %s", from);
        }
    }
    else
    {
        a = (Xslt30Alias*)xml_xslt30_alloc(c, sizeof(Xslt30Alias));
        a->from = from;
        a->package = k->package;
        a->next = c->s->aliases;
        c->s->aliases = a;
    }
    a->to = to;
    a->prefix = strcmp(prefix, "#default") ? prefix : "";
    a->precedence = k->precedence;
}

/** Merge the attributes of the declarations of the same mode, output or decimal format. */
static void x30_merge(Xslt30Compiler *c, Xslt30Component *first)
{
    const char *code = first->kind == XSLT30_C_MODE ? "XTSE0545" : first->kind == XSLT30_C_OUTPUT ? "XTSE1560" : "XTSE1290";
    for (const Xslt30Merged *m = c->s->merged; m; m = m->next)
    {
        if (m->kind == first->kind && m->package == first->package && xml_xslt30_same_name(m->name, first->name)) return;
    }
    Xslt30Merged *m = (Xslt30Merged*)xml_xslt30_alloc(c, sizeof(Xslt30Merged));
    m->kind = first->kind;
    m->name = first->name;
    m->package = first->package;
    m->next = c->s->merged;
    c->s->merged = m;
    for (const Xslt30Component *k = first; k; k = k->next)
    {
        if (k->kind != first->kind || k->package != first->package || !xml_xslt30_same_name(k->name, first->name)) continue;
        for (const Xslt30Attr *a = k->decl->attrs; a; a = a->next)
        {
            if (!strcmp(a->name, "name")) continue;
            bool is_list = !strcmp(a->name, "cdata-section-elements") || !strcmp(a->name, "suppress-indentation") ||
                           !strcmp(a->name, "use-character-maps");
            const Xslt30Attr *best = a;
            int precedence = k->precedence;
            bool conflict = false;
            size_t num = 0;
            for (const Xslt30Component *o = first; o; o = o->next)
            {
                if (o->kind != first->kind || o->package != first->package || !xml_xslt30_same_name(o->name, first->name)) continue;
                const Xslt30Attr *b = xml_xslt30_attr(o->decl, a->name);
                if (!b) continue;
                num += b->num_names;
                if (o->precedence > precedence)
                {
                    best = b;
                    precedence = o->precedence;
                    conflict = false;
                }
                else if (o->precedence == precedence && b != best && b->word == best->word)
                {
                    bool same = b->num_names == best->num_names && (b->num_names || b->word >= 0 || !strcmp(b->text, best->text));
                    for (size_t n = 0; same && n < b->num_names; n++) same = x30_has_name(best, b->names[n]);
                    if (!same) conflict = true;
                }
                else if (o->precedence == precedence && b->word != best->word) conflict = true;
            }
            if (conflict && !is_list) xml_xslt30_raise(c, k->node, code, "the attribute %s of xsl:%s has two values", a->name, xml_node_name(k->node));
            Xslt30Attr **end = &m->attrs;
            while (*end && strcmp((*end)->name, a->name)) end = &(*end)->next;
            if (*end) continue;
            Xslt30Attr *x = (Xslt30Attr*)xml_xslt30_alloc(c, sizeof(Xslt30Attr));
            *x = *best;
            x->next = NULL;
            *end = x;
            if (!is_list) continue;
            // The names of all declarations.
            Xslt30Name *names = (Xslt30Name*)xml_xslt30_alloc(c, (num + 1) * sizeof(Xslt30Name));
            x->num_names = 0;
            for (const Xslt30Component *o = first; o; o = o->next)
            {
                const Xslt30Attr *b = o->kind == first->kind && o->package == first->package && xml_xslt30_same_name(o->name, first->name) ? xml_xslt30_attr(o->decl, a->name) : NULL;
                for (size_t n = 0; b && n < b->num_names; n++) names[x->num_names++] = b->names[n];
            }
            x->names = names;
        }
    }
}

static void x30_compile_component(Xslt30Compiler *c, Xslt30Component *k);

/** The characters of a decimal format must be different. */
static void x30_check_decimal_format(Xslt30Compiler *c, const Xslt30Merged *m)
{
    static const struct { const char *name, *value; } chars[] =
    {
        { "decimal-separator", "." }, { "grouping-separator", "," }, { "percent", "%" }, { "per-mille", "\xe2\x80\xb0" },
        { "zero-digit", "0" }, { "digit", "#" }, { "pattern-separator", ";" }, { "exponent-separator", "e" },
    };
    const char *values[8];
    for (size_t i = 0; i < 8; i++)
    {
        const Xslt30Attr *a = m->attrs;
        while (a && strcmp(a->name, chars[i].name)) a = a->next;
        values[i] = a ? a->text : chars[i].value;
        for (size_t k = 0; k < i; k++)
        {
            if (strcmp(values[i], values[k])) continue;
            xml_xslt30_raise(c, NULL, "XTSE1300", "%s and %s of the decimal format are the same character", chars[k].name, chars[i].name);
        }
    }
}

static uint32_t x30_format_char(const Xslt30Merged *m, const char *name, uint32_t absent)
{
    const Xslt30Attr *a = m->attrs;
    while (a && strcmp(a->name, name)) a = a->next;
    const char *s = a ? a->text : NULL;
    return s ? xml_xslt30_next_char(&s) : absent;
}

static void x30_package_formats(Xslt30Compiler *c, Xslt30Package *p, size_t n);

/** The decimal formats are compiled before the expressions, which refer to them. */
static void x30_decimal_formats(Xslt30Compiler *c)
{
    size_t n = 0;
    for (Xslt30Component *k = c->s->first; k; k = k->next)
    {
        if (k->kind != XSLT30_C_DECIMAL_FORMAT) continue;
        x30_compile_component(c, k);
        n++;
    }
    for (Xslt30Component *k = c->s->first; k; k = k->next) if (k->kind == XSLT30_C_DECIMAL_FORMAT) x30_merge(c, k);
    c->at = NULL;
    for (Xslt30Package *p = c->s->top; p; p = p->next) x30_package_formats(c, p, n);
}

static void x30_package_formats(Xslt30Compiler *c, Xslt30Package *p, size_t n)
{
    Xp3NamedDecimalFormat *f = (Xp3NamedDecimalFormat*)xml_xslt30_alloc(c, (n + 1) * sizeof(Xp3NamedDecimalFormat));
    n = 0;
    for (const Xslt30Merged *m = c->s->merged; m; m = m->next)
    {
        if (m->kind != XSLT30_C_DECIMAL_FORMAT || m->package != p) continue;
        x30_check_decimal_format(c, m);
        Xp3DecimalFormat *d = &f[n].format;
        f[n].uri = m->name.uri;
        f[n++].local = m->name.local;
        xp3_decimal_format_default(d);
        d->decimal_separator = x30_format_char(m, "decimal-separator", d->decimal_separator);
        d->grouping_separator = x30_format_char(m, "grouping-separator", d->grouping_separator);
        d->exponent_separator = x30_format_char(m, "exponent-separator", d->exponent_separator);
        d->minus_sign = x30_format_char(m, "minus-sign", d->minus_sign);
        d->percent = x30_format_char(m, "percent", d->percent);
        d->per_mille = x30_format_char(m, "per-mille", d->per_mille);
        d->zero_digit = x30_format_char(m, "zero-digit", d->zero_digit);
        d->digit = x30_format_char(m, "digit", d->digit);
        d->pattern_separator = x30_format_char(m, "pattern-separator", d->pattern_separator);
        for (const Xslt30Attr *a = m->attrs; a; a = a->next)
        {
            if (!strcmp(a->name, "infinity")) d->infinity = a->text;
            if (!strcmp(a->name, "NaN")) d->nan = a->text;
        }
        if (xp3_digit_zero(d->zero_digit) != d->zero_digit) xml_xslt30_raise(c, NULL, "XTSE1295", "the zero-digit of a decimal format is not a zero");
    }
    p->formats = f;
    p->num_formats = n;
}

// The rules of the modes /////////////////////////////////////////////////////////////////

static size_t x30_name_hash(const char *s)
{
    size_t h = 2166136261u;
    while (*s) h = (h ^ (unsigned char)*s++) * 16777619u;
    return h;
}

const size_t *xml_xslt30_named_rules(const Xslt30Mode *m, const char *name, size_t *num)
{
    *num = 0;
    if (!m->index.size || !name) return NULL;
    for (size_t h = x30_name_hash(name) & (m->index.size - 1);; h = (h + 1) & (m->index.size - 1))
    {
        const Xslt30RuleName *e = &m->index.names[h];
        if (!e->name) return NULL;
        if (!strcmp(e->name, name))
        {
            *num = e->num;
            return e->rules;
        }
    }
}

typedef struct
{
    const char *name;
    size_t rule;
} X30NamedRule;

static int x30_compare_named(const void *a, const void *b)
{
    const X30NamedRule *x = (const X30NamedRule*)a, *y = (const X30NamedRule*)b;
    int d = strcmp(x->name, y->name);
    return d ? d : x->rule < y->rule ? -1 : x->rule > y->rule;
}

/** Index the rules of the mode by the local name of the nodes they match. */
static void x30_index_rules(Xslt30Compiler *c, Xslt30Mode *m)
{
    size_t cap = 0;
    for (size_t i = 0; i < m->num_rules; i++) cap += m->rules[i].num_alternatives;
    X30NamedRule *named = (X30NamedRule*)xml_xslt30_alloc(c, (cap + 1) * sizeof(X30NamedRule));
    size_t *other = (size_t*)xml_xslt30_alloc(c, (m->num_rules + 1) * sizeof(size_t));
    size_t num_named = 0, num_other = 0;
    for (size_t i = 0; i < m->num_rules; i++)
    {
        const Xslt30Rule *r = &m->rules[i];
        size_t first = num_named;
        bool any = false;
        for (size_t a = r->alternative; a < r->alternative + r->num_alternatives && !any; a++)
        {
            const char *name = xp3_pattern_name(r->pattern, a);
            if (!name) any = true;
            else
            {
                named[num_named].name = name;
                named[num_named++].rule = i;
            }
        }
        if (!any) continue;
        // A rule that some node of any name can match is only in the other list.
        num_named = first;
        other[num_other++] = i;
    }
    qsort(named, num_named, sizeof(X30NamedRule), x30_compare_named);
    size_t distinct = 0;
    for (size_t i = 0; i < num_named; i++) if (!i || strcmp(named[i].name, named[i - 1].name)) distinct++;
    size_t size = 8;
    while (size < 2 * distinct) size *= 2;
    m->index.names = (Xslt30RuleName*)xml_xslt30_alloc(c, size * sizeof(Xslt30RuleName));
    memset(m->index.names, 0, size * sizeof(Xslt30RuleName));
    size_t *rules = (size_t*)xml_xslt30_alloc(c, (num_named + 1) * sizeof(size_t));
    size_t n = 0;
    for (size_t i = 0; i < num_named;)
    {
        size_t from = n;
        const char *name = named[i].name;
        for (; i < num_named && !strcmp(named[i].name, name); i++)
        {
            // Two alternatives of one rule with the same name.
            if (n == from || rules[n - 1] != named[i].rule) rules[n++] = named[i].rule;
        }
        size_t h = x30_name_hash(name) & (size - 1);
        while (m->index.names[h].name) h = (h + 1) & (size - 1);
        m->index.names[h].name = name;
        m->index.names[h].rules = rules + from;
        m->index.names[h].num = n - from;
    }
    m->index.size = size;
    m->index.other = other;
    m->index.num_other = num_other;
}

static int x30_compare_rules(const void *a, const void *b)
{
    const Xslt30Rule *x = (const Xslt30Rule*)a, *y = (const Xslt30Rule*)b;
    if (x->component->precedence != y->component->precedence) return x->component->precedence > y->component->precedence ? -1 : 1;
    if (x->priority != y->priority) return x->priority > y->priority ? -1 : 1;
    if (x->component != y->component) return x->component->position > y->component->position ? -1 : 1;
    return x->alternative > y->alternative ? -1 : x->alternative < y->alternative;
}

static Xslt30Mode *x30_add_mode(Xslt30Compiler *c, Xslt30Package *p, Xslt30Name name, const Xslt30Package *overrides)
{
    if (!name.local) name.local = "#unnamed";
    Xslt30Mode **end = &c->s->modes;
    for (; *end; end = &(*end)->next)
    {
        if ((*end)->package == p && (*end)->overrides == overrides && xml_xslt30_same_name((*end)->name, name)) return *end;
    }
    Xslt30Mode *m = (Xslt30Mode*)xml_xslt30_alloc(c, sizeof(Xslt30Mode));
    m->name = name;
    m->package = p;
    m->overrides = overrides;
    for (const Xslt30Merged *d = c->s->merged; d && !overrides; d = d->next)
    {
        Xslt30Name n = d->name;
        if (!n.local) n.local = "#unnamed";
        if (d->kind == XSLT30_C_MODE && d->package == p && xml_xslt30_same_name(n, name)) m->decl = d;
    }
    *end = m;
    return m;
}

/** The modes of the template, its default mode when it has no attribute mode. */
static const Xslt30Name *x30_template_modes(const Xslt30Component *k, size_t *n)
{
    const Xslt30Attr *a = xml_xslt30_attr(k->decl, "mode");
    *n = a ? a->num_names : 1;
    return a ? a->names : &k->decl->st->default_mode;
}

/** The modes of a package and their rules. A template rule in xsl:override adds a rule to a mode
    of the used package: the package gets its own mode, whose rules come before those of the
    mode of the used package. */
static void x30_package_modes(Xslt30Compiler *c, Xslt30Package *p)
{
    static const Xslt30Name unnamed = { NULL, "#unnamed" }, all = { NULL, "#all" };
    x30_add_mode(c, p, unnamed, NULL);
    x30_add_mode(c, p, all, NULL);
    for (const Xslt30Merged *m = c->s->merged; m; m = m->next) if (m->kind == XSLT30_C_MODE && m->package == p) x30_add_mode(c, p, m->name, NULL);
    size_t num = 0, n;
    for (const Xslt30Component *k = c->s->first; k; k = k->next)
    {
        const Xslt30Attr *match = k->kind == XSLT30_C_TEMPLATE && k->package == p ? xml_xslt30_attr(k->decl, "match") : NULL;
        if (!match) continue;
        const Xslt30Name *names = x30_template_modes(k, &n);
        for (size_t i = 0; i < n; i++)
        {
            if (!k->overrides)
            {
                x30_add_mode(c, p, names[i], NULL);
                continue;
            }
            c->at = k->decl;
            Xslt30Visibility v;
            const Xslt30Mode *base = xml_xslt30_overridden_mode(c, k, names[i], &v);
            Xslt30Mode *m = x30_add_mode(c, p, names[i], k->overrides);
            m->base = base;
            m->decl = base->decl;
            m->visibility = v;
        }
        num += xp3_pattern_size(match->expr);
    }
    c->at = NULL;
    for (Xslt30Mode *m = c->s->modes; m; m = m->next)
    {
        if (m->package != p) continue;
        if (!m->overrides) m->visibility = xml_xslt30_mode_visibility(c, m);
        m->rules = (Xslt30Rule*)xml_xslt30_alloc(c, (num + (m->base ? m->base->num_rules : 0) + 1) * sizeof(Xslt30Rule));
        for (Xslt30Component *k = c->s->first; k; k = k->next)
        {
            const Xslt30Attr *match = k->kind == XSLT30_C_TEMPLATE ? xml_xslt30_attr(k->decl, "match") : NULL;
            if (!match || k->package != p || k->overrides != m->overrides) continue;
            const Xslt30Name *names = x30_template_modes(k, &n);
            bool in = false;
            for (size_t i = 0; i < n && !in; i++) in = !strcmp(names[i].local, "#all") || xml_xslt30_same_name(names[i], m->name);
            if (!in) continue;
            const Xslt30Attr *priority = xml_xslt30_attr(k->decl, "priority");
            size_t size = xp3_pattern_size(match->expr);
            for (size_t i = 0; i < (priority ? 1 : size); i++)
            {
                Xslt30Rule *r = &m->rules[m->num_rules++];
                r->component = k;
                r->pattern = match->expr;
                r->alternative = i;
                r->num_alternatives = priority ? size : 1;
                r->priority = priority ? strtod(priority->text, NULL) : xp3_pattern_priority(match->expr, i);
            }
        }
        qsort(m->rules, m->num_rules, sizeof(Xslt30Rule), x30_compare_rules);
        for (size_t i = 0; m->base && i < m->base->num_rules; i++) m->rules[m->num_rules++] = m->base->rules[i];
        x30_index_rules(c, m);
    }
}

static void x30_make_modes(Xslt30Compiler *c)
{
    // A used package comes after its user, and its modes are made first.
    size_t num = 0;
    for (Xslt30Package *p = c->s->top; p; p = p->next) num++;
    Xslt30Package **all = (Xslt30Package**)xml_xslt30_alloc(c, num * sizeof(Xslt30Package*));
    num = 0;
    for (Xslt30Package *p = c->s->top; p; p = p->next) all[num++] = p;
    while (num) x30_package_modes(c, all[--num]);
}

/** The declarations of the same key must agree on the collation and composite. */
static void x30_check_key(Xslt30Compiler *c, const Xslt30Component *k)
{
    for (const Xslt30Component *o = c->s->first; o != k; o = o->next)
    {
        if (o->kind != XSLT30_C_KEY || !xml_xslt30_same_name(o->name, k->name)) continue;
        const Xslt30Attr *a = xml_xslt30_attr(o->decl, "collation"), *b = xml_xslt30_attr(k->decl, "collation");
        const char *s = a ? a->text : o->decl->st->xpath.default_collation, *t = b ? b->text : k->decl->st->xpath.default_collation;
        static const char codepoint[] = "http://www.w3.org/2005/xpath-functions/collation/codepoint";
        if (strcmp(s ? s : codepoint, t ? t : codepoint)) xml_xslt30_raise(c, k->node, "XTSE1220", "the key %s has two collations", k->name.local);
        if (x30_word_is(o->decl, "composite", 1) != x30_word_is(k->decl, "composite", 1))
        {
            xml_xslt30_raise(c, k->node, "XTSE1222", "the key %s must always or never be composite", k->name.local);
        }
    }
}

/** A simplified stylesheet: the element in a template with match="/". */
static void x30_simplified(Xslt30Compiler *c, Xslt30Component *k)
{
    Xslt30Instr *t = x30_new_instr(c, k->node, XSLT30_TEMPLATE, NULL);
    k->decl = t;
    Xslt30Attr *a = x30_new_attr(c, t, "match", XSLT30_V_PATTERN, "/");
    a->expr = xml_xslt30_pattern(c, k->node, t->st, a->text);
    x30_element(c, k->node, t);
}

/** Mark the xsl:call-template that the instructions end with, also in the last xsl:choose or
    xsl:if. */
static void x30_mark_tail(const Xslt30Instr *first)
{
    if (!first || (first->parent && first->parent->is_conditional)) return;
    const Xslt30Instr *last = first;
    while (last->next) last = last->next;
    switch (last->op)
    {
    case XSLT30_CALL_TEMPLATE:
        ((Xslt30Instr*)last)->is_tail = true;
        return;
    case XSLT30_CHOOSE:
        for (const Xslt30Instr *w = last->first; w; w = w->next) x30_mark_tail(w->first);
        return;
    case XSLT30_IF:
        x30_mark_tail(last->first);
        return;
    case XSLT30_SEQUENCE:
        if (!xml_xslt30_attr(last, "select")) x30_mark_tail(last->first);
        return;
    default:
        return;
    }
}

static void x30_compile_component(Xslt30Compiler *c, Xslt30Component *k)
{
    c->component = k;
    c->scope = NULL;
    if (!xml_xslt30_is_xsl(k->node))
    {
        x30_simplified(c, k);
        return;
    }
    int op = xml_xslt30_find_element(xml_node_name(k->node));
    if (op == XSLT30_STYLESHEET || op == XSLT30_TRANSFORM || op == XSLT30_PACKAGE)
    {
        k->decl = x30_new_instr(c, k->node, (Xslt30Op)op, NULL);
        if (!xml_node_get_attr(k->node, "version", NULL)) xml_xslt30_raise(c, k->node, "XTSE0010", "xsl:%s must have the attribute version", xml_node_name(k->node));
        x30_attributes(c, k->node, k->decl);
        return;
    }
    x30_element(c, k->node, NULL);
    // The result of a template with as is converted, so its calls are not the last thing it does.
    if (op == XSLT30_TEMPLATE && k->decl && !xml_xslt30_attr(k->decl, "as")) x30_mark_tail(k->decl->first);
    if (op != XSLT30_FUNCTION) return;
    const Xp3Expr **types = (const Xp3Expr**)xml_xslt30_alloc(c, (k->arity + 1) * sizeof(Xp3Expr*));
    size_t n = 0;
    for (const Xslt30Instr *p = k->decl->first; p && n < k->arity; p = p->next)
    {
        const Xslt30Attr *as = xml_xslt30_attr(p, "as");
        if (p->op == XSLT30_PARAM) types[n++] = as ? as->expr : NULL;
    }
    const Xslt30Attr *as = xml_xslt30_attr(k->decl, "as");
    k->function.param_types = types;
    k->function.result_type = as ? as->expr : NULL;
}

static bool x30_same_but_spaces(const char *a, const char *b)
{
    for (;;)
    {
        a += strspn(a, " \t\r\n");
        b += strspn(b, " \t\r\n");
        if (*a != *b) return false;
        if (!*a) return true;
        a++;
        b++;
    }
}

/** The same element in xsl:strip-space and xsl:preserve-space with the same precedence, and
    modules that both strip and preserve the type annotations. */
static void x30_check_pairs(Xslt30Compiler *c, const Xslt30Component *k)
{
    for (const Xslt30Component *o = c->s->first; o != k; o = o->next)
    {
        // Both errors are within one package.
        if (o->package != k->package) continue;
        const Xslt30Attr *a = xml_xslt30_attr(o->decl, "input-type-annotations"), *b = xml_xslt30_attr(k->decl, "input-type-annotations");
        if (a && b && a->word != b->word && a->word != 2 && b->word != 2)
        {
            xml_xslt30_raise(c, k->node, "XTSE0265", "input-type-annotations is strip in one module and preserve in another");
        }
        if (o->precedence != k->precedence || !((o->decl->op == XSLT30_STRIP_SPACE && k->decl->op == XSLT30_PRESERVE_SPACE) ||
                                                (o->decl->op == XSLT30_PRESERVE_SPACE && k->decl->op == XSLT30_STRIP_SPACE))) continue;
        a = xml_xslt30_attr(o->decl, "elements");
        b = xml_xslt30_attr(k->decl, "elements");
        for (size_t n = 0; n < a->num_names; n++)
        {
            if (x30_has_name(b, a->names[n])) xml_xslt30_raise(c, k->node, "XTSE0270", "the space of %s is both stripped and preserved", a->names[n].local);
        }
    }
}

/** The global context item: at most one per module, and they must agree. */
static void x30_check_context_item(Xslt30Compiler *c, const Xslt30Component *k)
{
    for (const Xslt30Component *o = c->s->first; o != k; o = o->next)
    {
        // Each package has its own global context item.
        if (!o->decl || o->decl->op != XSLT30_GLOBAL_CONTEXT_ITEM || o->package != k->package) continue;
        // The text of a type can have other spaces, so compare without them.
        bool same = xml_node_dom(o->node) != xml_node_dom(k->node);
        static const char *const names[] = { "as", "use" };
        for (size_t n = 0; same && n < 2; n++)
        {
            const Xslt30Attr *a = xml_xslt30_attr(o->decl, names[n]), *b = xml_xslt30_attr(k->decl, names[n]);
            same = a && b ? x30_same_but_spaces(a->text, b->text) : a == b;
        }
        if (!same) xml_xslt30_raise(c, k->node, "XTSE3087", "xsl:global-context-item is declared twice");
    }
}

static void x30_compile_all(Xslt30Compiler *c)
{
    for (Xslt30Declaration *d = c->first; d; d = d->next) x30_register(c, d);
    x30_override(c);
    xml_xslt30_visibilities(c);
    for (Xslt30Component *k = c->s->first; k; k = k->next) if (xml_xslt30_is_element(k->node, "namespace-alias")) x30_namespace_alias(c, k);
    x30_decimal_formats(c);
    for (Xslt30Component *k = c->s->first; k; k = k->next) if (k->kind != XSLT30_C_DECIMAL_FORMAT) x30_compile_component(c, k);
    for (Xslt30Component *k = c->s->first; k; k = k->next)
    {
        if (k->kind == XSLT30_C_MODE || k->kind == XSLT30_C_OUTPUT) x30_merge(c, k);
        if (k->kind == XSLT30_C_KEY) x30_check_key(c, k);
        if (k->decl->op == XSLT30_GLOBAL_CONTEXT_ITEM) x30_check_context_item(c, k);
        x30_check_pairs(c, k);
    }
    x30_make_modes(c);
    xml_xslt30_check_packages(c);
    for (Xslt30Component *k = c->s->first; k; k = k->next)
    {
        c->component = k;
        x30_check_tree(c, k->decl);
    }
    c->component = NULL;
    c->at = NULL;
    for (const Xslt30Component *k = c->s->first; k; k = k->next)
    {
        if (k->overridden) continue;
        if (k->kind == XSLT30_C_ATTRIBUTE_SET && x30_is_circular(c, k, k->name, "use-attribute-sets", 0))
        {
            xml_xslt30_raise(c, k->node, "XTSE0720", "the attribute set %s uses itself", k->name.local);
        }
        const Xslt30Attr *sets = k->kind == XSLT30_C_ATTRIBUTE_SET && x30_word_is(k->decl, "streamable", 1) ? xml_xslt30_attr(k->decl, "use-attribute-sets") : NULL;
        for (size_t n = 0; sets && n < sets->num_names; n++)
        {
            const Xslt30Component *o = sets->targets[n];
            if (!x30_word_is(o->decl, "streamable", 1)) xml_xslt30_raise(c, k->node, "XTSE0730", "the attribute set %s is not streamable", o->name.local);
        }
        if (k->kind == XSLT30_C_CHARACTER_MAP && x30_is_circular(c, k, k->name, "use-character-maps", 0))
        {
            xml_xslt30_raise(c, k->node, "XTSE1600", "the character map %s uses itself", k->name.local);
        }
    }
}

// The api ////////////////////////////////////////////////////////////////////////////////

Xslt30Stylesheet *xml_xslt30_compile(XmlDom *dom, const Xslt30Settings *settings, Xslt30Error *error)
{
    Xslt30Error dummy;
    Xslt30Settings none;
    memset(&none, 0, sizeof(none));
    if (!error) error = &dummy;
    memset(error, 0, sizeof(*error));
    Xslt30Compiler *c = (Xslt30Compiler*)calloc(1, sizeof(Xslt30Compiler));
    Xslt30Stylesheet *s = (Xslt30Stylesheet*)calloc(1, sizeof(Xslt30Stylesheet));
    if (!c || !s)
    {
        free(c);
        free(s);
        snprintf(error->code, sizeof(error->code), "XTDE0000");
        snprintf(error->message, sizeof(error->message), "out of memory");
        return NULL;
    }
    c->s = s;
    c->settings = settings ? settings : &none;
    c->error = error;
    if (setjmp(c->jump) == 0)
    {
        xml_xslt30_set_names(c);
        // fn:transform in a static expression compiles with the same settings.
        Xslt30Transformer *transformer = (Xslt30Transformer*)xml_xslt30_alloc(c, sizeof(Xslt30Transformer));
        transformer->settings = settings;
        transformer->start = NULL;
        Xp3Settings with = *c->plain;
        with.transform = xml_xslt30_fn_transform;
        with.transform_data = transformer;
        with.permissions = c->settings->permissions;
        s->ctx = xp3_ctx_new(&with, &c->host);
        if (!s->ctx) xml_xslt30_raise(c, NULL, "XTDE0000", "out of memory");
        xml_xslt30_read_modules(c, dom);
        x30_compile_all(c);
        // The user data of the nodes is only for the compiler, and the callbacks too.
        xml_xslt30_finish_names(c);
        // The settings of the caller are not kept after the compile.
        transformer->settings = NULL;
        free(c);
        return s;
    }
    error->info = NULL;
    xml_xslt30_free(c->s);
    free(c);
    return NULL;
}

void xml_xslt30_free(Xslt30Stylesheet *s)
{
    if (!s) return;
    xp3_ctx_free(s->ctx);
    for (size_t i = 0; i < s->num_exprs; i++) xp3_expr_free(s->exprs[i]);
    free(s->exprs);
    for (size_t i = 0; i < s->num_doms; i++) xml_dom_free(s->doms[i]);
    free(s->doms);
    void *b = s->arena.blocks;
    while (b)
    {
        void *next = *(void**)b;
        free(b);
        b = next;
    }
    free(s);
}

#endif // XML_XSLT30_COMPILE_MODULE
