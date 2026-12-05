/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* XPath 3.1, see xml_xpath31.h. The expression is parsed by xp3_parse_expression into a
   parse tree (an XMQDoc whose element names are the productions of the grammar
   library/lang/xpath31.ixml), which is turned into a syntax tree of Xp3Ast nodes, then
   evaluated into a sequence of items. All memory of an evaluation is taken from an arena
   that is freed at the end, the result is copied out of it. An error jumps out with
   longjmp. */

#ifndef BUILDING_DIST_XMQ

#include"xml_xpath31.h"
#include"xml_xpath31_parser.h"
#include"xmq_internals.h"

#include<math.h>
#include<setjmp.h>
#include<stdarg.h>
#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#endif

#ifdef XML_XPATH31_MODULE

// The arena ///////////////////////////////////////////////////////////////////////////

typedef struct Xp3Block
{
    struct Xp3Block *next;
    size_t used;
    size_t size;
} Xp3Block;

#define XP3_BLOCK_SIZE 65536
// The deepest nesting of the syntax tree and of the evaluation.
#define XP3_MAX_DEPTH 1000
// The most items a range expression may create.
#define XP3_MAX_RANGE 10000000

typedef enum
{
    XP3_NODE,
    XP3_STRING,
    XP3_UNTYPED,
    XP3_INTEGER,
    XP3_DECIMAL,
    XP3_DOUBLE,
    XP3_BOOLEAN,
} Xp3Type;

typedef struct
{
    int t; // Xp3Type
    union
    {
        XMQNode *n;
        const char *s;
        int64_t i;
        double d;
        bool b;
    } v;
} Xp3Item;

typedef struct
{
    Xp3Item *it;
    size_t n;
    size_t cap;
} Xp3Seq;

typedef enum
{
    XA_SEQUENCE,  // The comma, kids are concatenated, no kids is ().
    XA_INTEGER,
    XA_DECIMAL,
    XA_DOUBLE,
    XA_STRING,
    XA_CONTEXT,   // .
    XA_OR,
    XA_AND,
    XA_GENERAL_COMP,
    XA_VALUE_COMP,
    XA_NODE_COMP,
    XA_CONCAT,    // ||
    XA_RANGE,     // to
    XA_ARITH,
    XA_UNARY,
    XA_UNION,
    XA_INTERSECT,
    XA_EXCEPT,
    XA_MAP,       // !
    XA_ROOT,      // /
    XA_PATH,      // E1/E2
    XA_STEP,
    XA_FILTER,    // E[p]...
    XA_CALL,
    XA_NOT_IMPLEMENTED,
} Xp3AstKind;

typedef enum
{
    XP3_OP_ADD, XP3_OP_SUB, XP3_OP_MUL, XP3_OP_DIV, XP3_OP_IDIV, XP3_OP_MOD,
    XP3_OP_EQ, XP3_OP_NE, XP3_OP_LT, XP3_OP_LE, XP3_OP_GT, XP3_OP_GE,
    XP3_OP_IS, XP3_OP_PRECEDES, XP3_OP_FOLLOWS,
} Xp3Op;

typedef enum
{
    XP3_AXIS_CHILD, XP3_AXIS_DESCENDANT, XP3_AXIS_ATTRIBUTE, XP3_AXIS_SELF,
    XP3_AXIS_DESCENDANT_OR_SELF, XP3_AXIS_FOLLOWING_SIBLING, XP3_AXIS_FOLLOWING,
    XP3_AXIS_PARENT, XP3_AXIS_ANCESTOR, XP3_AXIS_PRECEDING_SIBLING, XP3_AXIS_PRECEDING,
    XP3_AXIS_ANCESTOR_OR_SELF,
} Xp3Axis;

typedef enum
{
    XP3_TEST_NAME,      // uri and local, either may be NULL for a wildcard.
    XP3_TEST_NODE,
    XP3_TEST_TEXT,
    XP3_TEST_COMMENT,
    XP3_TEST_PI,        // local is the target or NULL.
    XP3_TEST_ELEMENT,   // element(name) or element(*), with the name in uri and local.
    XP3_TEST_ATTRIBUTE,
    XP3_TEST_DOCUMENT,
    XP3_TEST_NAMESPACE_NODE,
} Xp3Test;

typedef enum
{
    XP3_FN_COUNT, XP3_FN_STRING, XP3_FN_STRING_LENGTH, XP3_FN_NUMBER, XP3_FN_BOOLEAN,
    XP3_FN_NOT, XP3_FN_TRUE, XP3_FN_FALSE, XP3_FN_POSITION, XP3_FN_LAST,
} Xp3Function;

typedef struct Xp3Ast
{
    int kind; // Xp3AstKind
    int op;   // Xp3Op, the axis of a step or the function of a call.
    struct Xp3Ast **kids;
    size_t num_kids;
    const char *str;      // A string literal, the source of a number, what is not implemented.
    int64_t i;
    double d;
    int test;             // Xp3Test
    bool wildcard_uri;    // *:local
    bool wildcard_local;  // prefix:* or Q{uri}*
    const char *uri;      // The namespace of a name test, NULL for no namespace.
    const char *local;
} Xp3Ast;

typedef struct
{
    Xp3Item item;
    bool has_item;
    size_t pos;
    size_t size;
} Xp3Focus;

typedef struct
{
    jmp_buf on_error;
    Xp3Error *error;
    Xp3Block *blocks;
    const XmlXPathNamespace *namespaces;
    size_t num_namespaces;
    size_t depth;
} Xp3Ctx;

static const XmlXPathNamespace xp3_predeclared[] =
{
    { "xml", "http://www.w3.org/XML/1998/namespace" },
    { "xs", "http://www.w3.org/2001/XMLSchema" },
    { "fn", "http://www.w3.org/2005/xpath-functions" },
    { "math", "http://www.w3.org/2005/xpath-functions/math" },
    { "map", "http://www.w3.org/2005/xpath-functions/map" },
    { "array", "http://www.w3.org/2005/xpath-functions/array" },
    { "err", "http://www.w3.org/2005/xqt-errors" },
};

#define XP3_FN_NS "http://www.w3.org/2005/xpath-functions"

static void xp3_raise(Xp3Ctx *c, const char *code, const char *fmt, ...)
#ifdef __GNUC__
    __attribute__((format(printf, 3, 4)))
#endif
    ;

static void xp3_raise(Xp3Ctx *c, const char *code, const char *fmt, ...)
{
    snprintf(c->error->code, sizeof(c->error->code), "%s", code);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->error->message, sizeof(c->error->message), fmt, ap);
    va_end(ap);
    longjmp(c->on_error, 1);
}

static void xp3_not_implemented(Xp3Ctx *c, const char *what)
{
    c->error->code[0] = 0;
    c->error->not_implemented = true;
    snprintf(c->error->message, sizeof(c->error->message), "%s", what);
    longjmp(c->on_error, 1);
}

static void *xp3_alloc(Xp3Ctx *c, size_t size)
{
    size = (size + 15) & ~(size_t)15;
    Xp3Block *b = c->blocks;
    if (!b || b->used + size > b->size)
    {
        size_t bs = size > XP3_BLOCK_SIZE ? size : XP3_BLOCK_SIZE;
        b = (Xp3Block*)malloc(sizeof(Xp3Block) + 16 + bs);
        if (!b) xp3_raise(c, "XPDY0130", "out of memory");
        b->next = c->blocks;
        b->used = 0;
        b->size = bs;
        c->blocks = b;
    }
    // The data starts 16 bytes after the header, aligned.
    char *data = (char*)b + ((sizeof(Xp3Block) + 15) & ~(size_t)15);
    void *p = data + b->used;
    b->used += size;
    memset(p, 0, size);
    return p;
}

static void xp3_free_blocks(Xp3Ctx *c)
{
    Xp3Block *b = c->blocks;
    while (b)
    {
        Xp3Block *n = b->next;
        free(b);
        b = n;
    }
    c->blocks = NULL;
}

static const char *xp3_strndup(Xp3Ctx *c, const char *s, size_t n)
{
    char *r = (char*)xp3_alloc(c, n + 1);
    memcpy(r, s, n);
    r[n] = 0;
    return r;
}

static const char *xp3_strdup(Xp3Ctx *c, const char *s)
{
    return xp3_strndup(c, s, strlen(s));
}

// Sequences ////////////////////////////////////////////////////////////////////////////

static void xp3_seq_push(Xp3Ctx *c, Xp3Seq *s, Xp3Item it)
{
    if (s->n == s->cap)
    {
        size_t cap = s->cap ? s->cap * 2 : 4;
        Xp3Item *a = (Xp3Item*)xp3_alloc(c, cap * sizeof(Xp3Item));
        if (s->n) memcpy(a, s->it, s->n * sizeof(Xp3Item));
        s->it = a;
        s->cap = cap;
    }
    s->it[s->n++] = it;
}

static void xp3_append(Xp3Ctx *c, Xp3Seq *s, Xp3Seq *t)
{
    for (size_t i = 0; i < t->n; i++) xp3_seq_push(c, s, t->it[i]);
}

static Xp3Seq xp3_empty(void)
{
    Xp3Seq s;
    s.it = NULL;
    s.n = 0;
    s.cap = 0;
    return s;
}

static Xp3Item xp3_node_item(XMQNode *n)
{
    Xp3Item it;
    it.t = XP3_NODE;
    it.v.n = n;
    return it;
}

static Xp3Item xp3_string_item(int type, const char *s)
{
    Xp3Item it;
    it.t = type;
    it.v.s = s;
    return it;
}

static Xp3Item xp3_integer_item(int64_t i)
{
    Xp3Item it;
    it.t = XP3_INTEGER;
    it.v.i = i;
    return it;
}

static Xp3Item xp3_double_item(int type, double d)
{
    Xp3Item it;
    it.t = type;
    it.v.d = d;
    return it;
}

static Xp3Item xp3_boolean_item(bool b)
{
    Xp3Item it;
    it.t = XP3_BOOLEAN;
    it.v.b = b;
    return it;
}

static Xp3Seq xp3_seq1(Xp3Ctx *c, Xp3Item it)
{
    Xp3Seq s = xp3_empty();
    xp3_seq_push(c, &s, it);
    return s;
}

static const char *xp3_type_name(int t)
{
    switch (t)
    {
    case XP3_NODE: return "node()";
    case XP3_STRING: return "xs:string";
    case XP3_UNTYPED: return "xs:untypedAtomic";
    case XP3_INTEGER: return "xs:integer";
    case XP3_DECIMAL: return "xs:decimal";
    case XP3_DOUBLE: return "xs:double";
    case XP3_BOOLEAN: return "xs:boolean";
    }
    return "item()";
}

static bool xp3_is_numeric(int t)
{
    return t == XP3_INTEGER || t == XP3_DECIMAL || t == XP3_DOUBLE;
}

static double xp3_numeric_value(Xp3Item it)
{
    return it.t == XP3_INTEGER ? (double)it.v.i : it.v.d;
}

// Nodes ////////////////////////////////////////////////////////////////////////////////

/** Only these nodes are visible to XPath: no dtd, declarations or entity references. */
static bool xp3_is_xdm_node(XMQNode *n)
{
    switch (xml_node_kind(n))
    {
    case XML_DOM_DOCUMENT: case XML_DOM_ELEMENT: case XML_DOM_ATTRIBUTE: case XML_DOM_TEXT:
    case XML_DOM_CDATA: case XML_DOM_COMMENT: case XML_DOM_PI: case XML_DOM_NAMESPACE:
        return true;
    default:
        return false;
    }
}

static bool xp3_has_children(XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_DOCUMENT || k == XML_DOM_ELEMENT;
}

static XMQNode *xp3_first_child(XMQNode *n)
{
    if (!xp3_has_children(n)) return NULL;
    XMQNode *c = xml_node_first_child(n);
    while (c && !xp3_is_xdm_node(c)) c = xml_node_next(c);
    return c;
}

static XMQNode *xp3_last_child(XMQNode *n)
{
    if (!xp3_has_children(n)) return NULL;
    XMQNode *c = xml_node_last_child(n);
    while (c && !xp3_is_xdm_node(c)) c = xml_node_prev(c);
    return c;
}

static bool xp3_is_attr_or_ns(XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_ATTRIBUTE || k == XML_DOM_NAMESPACE;
}

static XMQNode *xp3_next_sibling(XMQNode *n)
{
    if (xp3_is_attr_or_ns(n) || xml_node_kind(n) == XML_DOM_DOCUMENT) return NULL;
    XMQNode *s = xml_node_next(n);
    while (s && !xp3_is_xdm_node(s)) s = xml_node_next(s);
    return s;
}

static XMQNode *xp3_prev_sibling(XMQNode *n)
{
    if (xp3_is_attr_or_ns(n) || xml_node_kind(n) == XML_DOM_DOCUMENT) return NULL;
    XMQNode *s = xml_node_prev(n);
    while (s && !xp3_is_xdm_node(s)) s = xml_node_prev(s);
    return s;
}

static XMQNode *xp3_parent(XMQNode *n)
{
    if (xml_node_kind(n) == XML_DOM_DOCUMENT) return NULL;
    return xml_node_parent(n);
}

/** The next node of the subtree of top in document order, without attributes. */
static XMQNode *xp3_next_in_subtree(XMQNode *top, XMQNode *cur)
{
    XMQNode *ch = xp3_first_child(cur);
    if (ch) return ch;
    while (cur && cur != top)
    {
        XMQNode *s = xp3_next_sibling(cur);
        if (s) return s;
        cur = xp3_parent(cur);
    }
    return NULL;
}

static XMQNode *xp3_root(XMQNode *n)
{
    for (XMQNode *p = xp3_parent(n); p; p = xp3_parent(n)) n = p;
    return n;
}

static int xp3_cmp_nodes(const void *a, const void *b)
{
    const Xp3Item *x = (const Xp3Item*)a;
    const Xp3Item *y = (const Xp3Item*)b;
    return xml_node_compare_order(x->v.n, y->v.n);
}

/** Sort the nodes into document order and remove duplicates. */
static void xp3_sort_nodes(Xp3Seq *s)
{
    if (s->n < 2) return;
    bool sorted = true;
    for (size_t i = 1; i < s->n && sorted; i++)
    {
        if (xml_node_compare_order(s->it[i-1].v.n, s->it[i].v.n) >= 0) sorted = false;
    }
    if (sorted) return;
    qsort(s->it, s->n, sizeof(Xp3Item), xp3_cmp_nodes);
    size_t j = 1;
    for (size_t i = 1; i < s->n; i++)
    {
        if (s->it[i].v.n != s->it[j-1].v.n) s->it[j++] = s->it[i];
    }
    s->n = j;
}

static const char *xp3_string_value(Xp3Ctx *c, XMQNode *n)
{
    char *s = xml_node_string_value(n);
    const char *r = xp3_strdup(c, s ? s : "");
    free(s);
    return r;
}

static Xp3Item xp3_atomize_node(Xp3Ctx *c, XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    // The typed value of a comment, processing instruction or namespace node is a string.
    int t = (k == XML_DOM_COMMENT || k == XML_DOM_PI || k == XML_DOM_NAMESPACE) ? XP3_STRING : XP3_UNTYPED;
    return xp3_string_item(t, xp3_string_value(c, n));
}

static Xp3Seq xp3_atomize(Xp3Ctx *c, Xp3Seq s)
{
    bool has_nodes = false;
    for (size_t i = 0; i < s.n; i++) if (s.it[i].t == XP3_NODE) has_nodes = true;
    if (!has_nodes) return s;
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < s.n; i++)
    {
        xp3_seq_push(c, &r, s.it[i].t == XP3_NODE ? xp3_atomize_node(c, s.it[i].v.n) : s.it[i]);
    }
    return r;
}

// Numbers and strings //////////////////////////////////////////////////////////////////

static bool xp3_is_ws(int ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

/** The string without leading and trailing whitespace (the xs:double lexical form allows it). */
static const char *xp3_trim(Xp3Ctx *c, const char *s)
{
    while (xp3_is_ws((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && xp3_is_ws((unsigned char)s[n-1])) n--;
    return xp3_strndup(c, s, n);
}

/** Parse the lexical form of xs:double, false when it is not one. */
static bool xp3_parse_double(Xp3Ctx *c, const char *s, double *out)
{
    const char *t = xp3_trim(c, s);
    if (!strcmp(t, "NaN")) { *out = NAN; return true; }
    if (!strcmp(t, "INF") || !strcmp(t, "+INF")) { *out = INFINITY; return true; }
    if (!strcmp(t, "-INF")) { *out = -INFINITY; return true; }
    const char *p = t;
    if (*p == '+' || *p == '-') p++;
    size_t digits = 0;
    while (*p >= '0' && *p <= '9') { p++; digits++; }
    if (*p == '.')
    {
        p++;
        while (*p >= '0' && *p <= '9') { p++; digits++; }
    }
    if (digits == 0) return false;
    if (*p == 'e' || *p == 'E')
    {
        p++;
        if (*p == '+' || *p == '-') p++;
        if (!(*p >= '0' && *p <= '9')) return false;
        while (*p >= '0' && *p <= '9') p++;
    }
    if (*p) return false;
    *out = strtod(t, NULL);
    return true;
}

/** Parse the lexical form of xs:integer, false when it is not one or too large. */
static bool xp3_parse_integer(Xp3Ctx *c, const char *s, int64_t *out, bool *overflow)
{
    const char *t = xp3_trim(c, s);
    const char *p = t;
    bool neg = false;
    if (*p == '+' || *p == '-') { neg = *p == '-'; p++; }
    if (!*p) return false;
    uint64_t v = 0;
    *overflow = false;
    for (; *p; p++)
    {
        if (*p < '0' || *p > '9') return false;
        unsigned d = (unsigned)(*p - '0');
        if (v > (UINT64_C(9223372036854775808) - d) / 10) *overflow = true;
        else v = v * 10 + d;
    }
    if (*overflow) return true;
    if (neg)
    {
        if (v > UINT64_C(9223372036854775808)) { *overflow = true; return true; }
        *out = v == UINT64_C(9223372036854775808) ? INT64_MIN : -(int64_t)v;
    }
    else
    {
        if (v > (uint64_t)INT64_MAX) { *overflow = true; return true; }
        *out = (int64_t)v;
    }
    return true;
}

/** The shortest digits, at most max_digits, that give back d, and the decimal exponent of
    the first digit. */
static void xp3_shortest_digits(double d, int max_digits, char *digits, int *exponent)
{
    char buf[64];
    for (int p = 1; p <= max_digits; p++)
    {
        snprintf(buf, sizeof(buf), "%.*e", p - 1, d);
        if (strtod(buf, NULL) == d) break;
    }
    // buf is d.ddde[+-]xx
    size_t n = 0;
    const char *q = buf;
    if (*q == '-') q++;
    for (; *q && *q != 'e'; q++) if (*q != '.') digits[n++] = *q;
    while (n > 1 && digits[n-1] == '0') n--;
    digits[n] = 0;
    *exponent = atoi(q + 1);
}

/** Write d in plain decimal notation, no exponent, no trailing zeros. */
static void xp3_plain_decimal(double d, int max_digits, char *out, size_t size)
{
    char digits[32];
    int e;
    xp3_shortest_digits(fabs(d), max_digits, digits, &e);
    size_t nd = strlen(digits);
    size_t o = 0;
    char buf[512];
    if (d < 0) buf[o++] = '-';
    if (e < 0)
    {
        buf[o++] = '0';
        buf[o++] = '.';
        for (int i = -1; i > e && o < sizeof(buf) - 40; i--) buf[o++] = '0';
        for (size_t i = 0; i < nd; i++) buf[o++] = digits[i];
    }
    else
    {
        for (int i = 0; i <= e && o < sizeof(buf) - 40; i++) buf[o++] = (size_t)i < nd ? digits[i] : '0';
        if ((size_t)e + 1 < nd)
        {
            buf[o++] = '.';
            for (size_t i = (size_t)e + 1; i < nd; i++) buf[o++] = digits[i];
        }
    }
    buf[o] = 0;
    snprintf(out, size, "%s", buf);
}

static const char *xp3_double_to_string(Xp3Ctx *c, double d)
{
    if (isnan(d)) return "NaN";
    if (isinf(d)) return d > 0 ? "INF" : "-INF";
    if (d == 0) return signbit(d) ? "-0" : "0";
    char out[512];
    double a = fabs(d);
    if (a >= 1e-6 && a < 1e6)
    {
        xp3_plain_decimal(d, 17, out, sizeof(out));
        return xp3_strdup(c, out);
    }
    // The canonical form: one digit before the point, at least one after, and an exponent.
    char digits[32];
    int e;
    xp3_shortest_digits(a, 17, digits, &e);
    snprintf(out, sizeof(out), "%s%c.%sE%d", d < 0 ? "-" : "", digits[0], digits[1] ? digits + 1 : "0", e);
    return xp3_strdup(c, out);
}

/** An xs:decimal is held as a double for now: at most 15 significant digits are written,
    which hides the rounding of binary fractions, eg 0.1 + 0.2 is 0.3. */
static const char *xp3_decimal_to_string(Xp3Ctx *c, double d)
{
    if (d == 0) return "0";
    char out[512];
    xp3_plain_decimal(d, 15, out, sizeof(out));
    return xp3_strdup(c, out);
}

/** Cast an atomic value to xs:string. */
static const char *xp3_to_string(Xp3Ctx *c, Xp3Item it)
{
    char buf[32];
    switch (it.t)
    {
    case XP3_STRING: case XP3_UNTYPED: return it.v.s;
    case XP3_INTEGER:
        snprintf(buf, sizeof(buf), "%lld", (long long)it.v.i);
        return xp3_strdup(c, buf);
    case XP3_DECIMAL: return xp3_decimal_to_string(c, it.v.d);
    case XP3_DOUBLE: return xp3_double_to_string(c, it.v.d);
    case XP3_BOOLEAN: return it.v.b ? "true" : "false";
    case XP3_NODE: return xp3_string_value(c, it.v.n);
    }
    return "";
}

static size_t xp3_utf8_length(const char *s)
{
    size_t n = 0;
    for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
    return n;
}

/** Cast an untyped value to xs:double for arithmetic and comparisons, FORG0001 on failure. */
static double xp3_untyped_to_double(Xp3Ctx *c, const char *s)
{
    double d;
    if (!xp3_parse_double(c, s, &d)) xp3_raise(c, "FORG0001", "cannot cast \"%s\" to xs:double", s);
    return d;
}

static bool xp3_untyped_to_boolean(Xp3Ctx *c, const char *s)
{
    const char *t = xp3_trim(c, s);
    if (!strcmp(t, "true") || !strcmp(t, "1")) return true;
    if (!strcmp(t, "false") || !strcmp(t, "0")) return false;
    xp3_raise(c, "FORG0001", "cannot cast \"%s\" to xs:boolean", s);
    return false;
}

// The effective boolean value ////////////////////////////////////////////////////////

static bool xp3_ebv(Xp3Ctx *c, Xp3Seq s)
{
    if (s.n == 0) return false;
    if (s.it[0].t == XP3_NODE) return true;
    if (s.n > 1) xp3_raise(c, "FORG0006", "the effective boolean value of a sequence of %zu atomic values is not defined", s.n);
    Xp3Item it = s.it[0];
    switch (it.t)
    {
    case XP3_BOOLEAN: return it.v.b;
    case XP3_STRING: case XP3_UNTYPED: return it.v.s[0] != 0;
    case XP3_INTEGER: return it.v.i != 0;
    case XP3_DECIMAL: case XP3_DOUBLE: return !isnan(it.v.d) && it.v.d != 0;
    }
    xp3_raise(c, "FORG0006", "no effective boolean value");
    return false;
}

// Building the syntax tree ////////////////////////////////////////////////////////////

static const char *xp3_elem_text(Xp3Ctx *c, XMQNode *n)
{
    return xp3_string_value(c, n);
}

static bool xp3_named(XMQNode *n, const char *name)
{
    return xml_node_kind(n) == XML_DOM_ELEMENT && !strcmp(xml_node_name(n), name);
}

static XMQNode *xp3_first_element(XMQNode *n)
{
    for (XMQNode *c = xml_node_first_child(n); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) return c;
    }
    return NULL;
}

static XMQNode *xp3_next_element(XMQNode *n)
{
    for (XMQNode *c = xml_node_next(n); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) return c;
    }
    return NULL;
}

static size_t xp3_num_elements(XMQNode *n)
{
    size_t k = 0;
    for (XMQNode *c = xp3_first_element(n); c; c = xp3_next_element(c)) k++;
    return k;
}

static Xp3Ast *xp3_new_ast(Xp3Ctx *c, int kind)
{
    Xp3Ast *a = (Xp3Ast*)xp3_alloc(c, sizeof(Xp3Ast));
    a->kind = kind;
    return a;
}

static void xp3_add_kid(Xp3Ctx *c, Xp3Ast *a, Xp3Ast *k)
{
    Xp3Ast **kids = (Xp3Ast**)xp3_alloc(c, (a->num_kids + 1) * sizeof(Xp3Ast*));
    if (a->num_kids) memcpy(kids, a->kids, a->num_kids * sizeof(Xp3Ast*));
    kids[a->num_kids++] = k;
    a->kids = kids;
}

static Xp3Ast *xp3_binary(Xp3Ctx *c, int kind, int op, Xp3Ast *l, Xp3Ast *r)
{
    Xp3Ast *a = xp3_new_ast(c, kind);
    a->op = op;
    xp3_add_kid(c, a, l);
    xp3_add_kid(c, a, r);
    return a;
}

static Xp3Ast *xp3_not_implemented_ast(Xp3Ctx *c, const char *what)
{
    Xp3Ast *a = xp3_new_ast(c, XA_NOT_IMPLEMENTED);
    a->str = what;
    return a;
}

static const char *xp3_lookup_prefix(Xp3Ctx *c, const char *prefix)
{
    for (size_t i = 0; i < c->num_namespaces; i++)
    {
        if (!strcmp(c->namespaces[i].prefix, prefix)) return c->namespaces[i].uri;
    }
    for (size_t i = 0; i < sizeof(xp3_predeclared) / sizeof(xp3_predeclared[0]); i++)
    {
        if (!strcmp(xp3_predeclared[i].prefix, prefix)) return xp3_predeclared[i].uri;
    }
    xp3_raise(c, "XPST0081", "the prefix %s is not declared", prefix);
    return NULL;
}

/** Resolve a QName or URIQualifiedName element, an unprefixed name gets default_uri. */
static void xp3_resolve_name(Xp3Ctx *c, XMQNode *n, const char *default_uri, const char **uri, const char **local)
{
    const char *t = xp3_elem_text(c, n);
    if (xp3_named(n, "URIQualifiedName"))
    {
        // Q{uri}local
        const char *end = strchr(t, '}');
        const char *u = xp3_strndup(c, t + 2, (size_t)(end - t - 2));
        *uri = u[0] ? u : NULL;
        *local = end + 1;
        return;
    }
    const char *colon = strchr(t, ':');
    if (colon)
    {
        *uri = xp3_lookup_prefix(c, xp3_strndup(c, t, (size_t)(colon - t)));
        *local = colon + 1;
        return;
    }
    *uri = default_uri;
    *local = t;
}

static Xp3Ast *xp3_build(Xp3Ctx *c, XMQNode *n);

static bool xp3_is_level(XMQNode *n)
{
    static const char *levels[] =
    {
        "XPath", "Expr", "OrExpr", "AndExpr", "ComparisonExpr", "StringConcatExpr", "RangeExpr",
        "AdditiveExpr", "MultiplicativeExpr", "UnionExpr", "IntersectExceptExpr",
        "InstanceofExpr", "TreatExpr", "CastableExpr", "CastExpr", "ArrowExpr", "UnaryExpr",
        "SimpleMapExpr", "PathExpr", "RelativePathExpr", "PostfixExpr",
    };
    const char *name = xml_node_name(n);
    for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); i++)
    {
        if (!strcmp(levels[i], name)) return true;
    }
    return false;
}

/** Build the children of n, which are operands, into a left associative chain of kind. */
static Xp3Ast *xp3_build_chain(Xp3Ctx *c, XMQNode *n, int kind)
{
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *left = xp3_build(c, e);
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        left = xp3_binary(c, kind, 0, left, xp3_build(c, e));
    }
    return left;
}

/** Build operand (op operand)* where op is an op element. */
static Xp3Ast *xp3_build_ops(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *left = xp3_build(c, e);
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        const char *op = xp3_elem_text(c, e);
        XMQNode *r = xp3_next_element(e);
        Xp3Ast *right = xp3_build(c, r);
        if (!strcmp(op, "+")) left = xp3_binary(c, XA_ARITH, XP3_OP_ADD, left, right);
        else if (!strcmp(op, "-")) left = xp3_binary(c, XA_ARITH, XP3_OP_SUB, left, right);
        else if (!strcmp(op, "*")) left = xp3_binary(c, XA_ARITH, XP3_OP_MUL, left, right);
        else if (!strcmp(op, "div")) left = xp3_binary(c, XA_ARITH, XP3_OP_DIV, left, right);
        else if (!strcmp(op, "idiv")) left = xp3_binary(c, XA_ARITH, XP3_OP_IDIV, left, right);
        else if (!strcmp(op, "mod")) left = xp3_binary(c, XA_ARITH, XP3_OP_MOD, left, right);
        else if (!strcmp(op, "intersect")) left = xp3_binary(c, XA_INTERSECT, 0, left, right);
        else left = xp3_binary(c, XA_EXCEPT, 0, left, right);
        e = r;
    }
    return left;
}

static Xp3Ast *xp3_new_step(Xp3Ctx *c, int axis, int test)
{
    Xp3Ast *a = xp3_new_ast(c, XA_STEP);
    a->op = axis;
    a->test = test;
    return a;
}

/** Fill in the test of a step from a NameTest or kind test element. */
static void xp3_build_node_test(Xp3Ctx *c, Xp3Ast *step, XMQNode *t)
{
    const char *name = xml_node_name(t);
    if (!strcmp(name, "NameTest"))
    {
        step->test = XP3_TEST_NAME;
        XMQNode *q = xp3_first_element(t);
        if (xp3_named(q, "Wildcard"))
        {
            XMQNode *w = xp3_first_element(q);
            if (!w)
            {
                step->wildcard_uri = true;
                step->wildcard_local = true;
            }
            else if (xp3_named(w, "prefix"))
            {
                step->uri = xp3_lookup_prefix(c, xp3_elem_text(c, w));
                step->wildcard_local = true;
            }
            else if (xp3_named(w, "local"))
            {
                step->wildcard_uri = true;
                step->local = xp3_elem_text(c, w);
            }
            else
            {
                const char *u = xp3_elem_text(c, w);
                step->uri = u[0] ? u : NULL;
                step->wildcard_local = true;
            }
            return;
        }
        xp3_resolve_name(c, q, NULL, &step->uri, &step->local);
        return;
    }
    if (!strcmp(name, "AnyKindTest")) { step->test = XP3_TEST_NODE; return; }
    if (!strcmp(name, "TextTest")) { step->test = XP3_TEST_TEXT; return; }
    if (!strcmp(name, "CommentTest")) { step->test = XP3_TEST_COMMENT; return; }
    if (!strcmp(name, "NamespaceNodeTest")) { step->test = XP3_TEST_NAMESPACE_NODE; return; }
    if (!strcmp(name, "PITest"))
    {
        step->test = XP3_TEST_PI;
        XMQNode *a = xp3_first_element(t);
        if (a) step->local = xp3_trim(c, xp3_elem_text(c, a));
        return;
    }
    if (!strcmp(name, "ElementTest") || !strcmp(name, "AttributeTest"))
    {
        step->test = !strcmp(name, "ElementTest") ? XP3_TEST_ELEMENT : XP3_TEST_ATTRIBUTE;
        XMQNode *a = xp3_first_element(t);
        if (!a || xp3_named(a, "Wildcard"))
        {
            step->wildcard_uri = true;
            step->wildcard_local = true;
        }
        else
        {
            xp3_resolve_name(c, a, NULL, &step->uri, &step->local);
        }
        if (a && xp3_next_element(a))
        {
            step->kind = XA_NOT_IMPLEMENTED;
            step->str = "a type name in a kind test";
        }
        return;
    }
    if (!strcmp(name, "DocumentTest"))
    {
        step->test = XP3_TEST_DOCUMENT;
        if (xp3_first_element(t))
        {
            step->kind = XA_NOT_IMPLEMENTED;
            step->str = "document-node() with an element test";
        }
        return;
    }
    if (!strcmp(name, "SchemaElementTest") || !strcmp(name, "SchemaAttributeTest"))
    {
        xp3_raise(c, "XPST0008", "%s: there are no schema declarations",
                 !strcmp(name, "SchemaElementTest") ? "schema-element()" : "schema-attribute()");
    }
    step->kind = XA_NOT_IMPLEMENTED;
    step->str = "this node test";
}

static int xp3_axis_from_name(const char *name)
{
    static const char *names[] =
    {
        "child", "descendant", "attribute", "self", "descendant-or-self", "following-sibling",
        "following", "parent", "ancestor", "preceding-sibling", "preceding", "ancestor-or-self",
    };
    for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
    {
        if (!strcmp(names[i], name)) return i;
    }
    return -1;
}

static Xp3Ast *xp3_build_axis_step(Xp3Ctx *c, XMQNode *n)
{
    Xp3Ast *step = xp3_new_step(c, XP3_AXIS_CHILD, XP3_TEST_NODE);
    XMQNode *e = xp3_first_element(n);
    if (xp3_named(e, "ForwardAxis") || xp3_named(e, "ReverseAxis"))
    {
        const char *axis = xp3_trim(c, xp3_elem_text(c, e));
        if (!strcmp(axis, "namespace")) return xp3_not_implemented_ast(c, "the namespace axis");
        step->op = xp3_axis_from_name(axis);
        e = xp3_next_element(e);
        xp3_build_node_test(c, step, e);
    }
    else if (xp3_named(e, "AbbrevReverseStep"))
    {
        step->op = XP3_AXIS_PARENT;
        step->test = XP3_TEST_NODE;
    }
    else
    {
        // AbbrevForwardStep: @ is the attribute axis, so is attribute(), the others child.
        XMQNode *t = xp3_first_element(e);
        if (xp3_named(t, "AbbrevAttribute"))
        {
            step->op = XP3_AXIS_ATTRIBUTE;
            t = xp3_next_element(t);
        }
        else if (xp3_named(t, "AttributeTest"))
        {
            step->op = XP3_AXIS_ATTRIBUTE;
        }
        xp3_build_node_test(c, step, t);
    }
    // The predicates.
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        xp3_add_kid(c, step, xp3_build(c, xp3_first_element(e)));
    }
    return step;
}

static Xp3Ast *xp3_desc_or_self(Xp3Ctx *c)
{
    return xp3_new_step(c, XP3_AXIS_DESCENDANT_OR_SELF, XP3_TEST_NODE);
}

/** E1 op E2, where op is / or //. */
static Xp3Ast *xp3_path(Xp3Ctx *c, Xp3Ast *left, const char *op, Xp3Ast *right)
{
    if (!strcmp(op, "//")) left = xp3_binary(c, XA_PATH, 0, left, xp3_desc_or_self(c));
    return xp3_binary(c, XA_PATH, 0, left, right);
}

static Xp3Ast *xp3_build_relative_path(Xp3Ctx *c, XMQNode *n, Xp3Ast *left, const char *op)
{
    if (!xp3_named(n, "RelativePathExpr"))
    {
        Xp3Ast *r = xp3_build(c, n);
        return left ? xp3_path(c, left, op, r) : r;
    }
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *path = xp3_build(c, e);
    if (left) path = xp3_path(c, left, op, path);
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        const char *sep = xp3_elem_text(c, e);
        e = xp3_next_element(e);
        path = xp3_path(c, path, sep, xp3_build(c, e));
    }
    return path;
}

static Xp3Ast *xp3_build_path(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *e = xp3_first_element(n);
    if (!xp3_named(e, "op")) return xp3_build_relative_path(c, e, NULL, NULL);
    const char *op = xp3_elem_text(c, e);
    Xp3Ast *root = xp3_new_ast(c, XA_ROOT);
    XMQNode *rel = xp3_next_element(e);
    if (!rel) return root;
    return xp3_build_relative_path(c, rel, root, op);
}

static Xp3Ast *xp3_build_call(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *name = xp3_first_element(n);
    XMQNode *args = xp3_next_element(name);
    const char *uri, *local;
    xp3_resolve_name(c, name, XP3_FN_NS, &uri, &local);
    Xp3Ast *call = xp3_new_ast(c, XA_CALL);
    call->local = local;
    call->uri = uri;
    for (XMQNode *a = xp3_first_element(args); a; a = xp3_next_element(a))
    {
        if (xp3_named(a, "ArgumentPlaceholder")) return xp3_not_implemented_ast(c, "partial function application");
        xp3_add_kid(c, call, xp3_build(c, a));
    }
    static const struct { const char *name; int fn; size_t min, max; } functions[] =
    {
        { "count", XP3_FN_COUNT, 1, 1 },
        { "string", XP3_FN_STRING, 0, 1 },
        { "string-length", XP3_FN_STRING_LENGTH, 0, 1 },
        { "number", XP3_FN_NUMBER, 0, 1 },
        { "boolean", XP3_FN_BOOLEAN, 1, 1 },
        { "not", XP3_FN_NOT, 1, 1 },
        { "true", XP3_FN_TRUE, 0, 0 },
        { "false", XP3_FN_FALSE, 0, 0 },
        { "position", XP3_FN_POSITION, 0, 0 },
        { "last", XP3_FN_LAST, 0, 0 },
    };
    const char *shown = uri && !strcmp(uri, XP3_FN_NS) ? xp3_strdup(c, "fn:") : "";
    if (uri && !strcmp(uri, XP3_FN_NS))
    {
        for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); i++)
        {
            if (strcmp(functions[i].name, local)) continue;
            if (call->num_kids < functions[i].min || call->num_kids > functions[i].max)
            {
                xp3_raise(c, "XPST0017", "fn:%s does not take %zu arguments", local, call->num_kids);
            }
            call->op = functions[i].fn;
            return call;
        }
        // Another function of the fn namespace, it may exist but is not implemented yet.
        char what[200];
        snprintf(what, sizeof(what), "the function %s%s#%zu", shown, local, call->num_kids);
        return xp3_not_implemented_ast(c, xp3_strdup(c, what));
    }
    if (uri && (!strcmp(uri, "http://www.w3.org/2001/XMLSchema") ||
                !strcmp(uri, "http://www.w3.org/2005/xpath-functions/math") ||
                !strcmp(uri, "http://www.w3.org/2005/xpath-functions/map") ||
                !strcmp(uri, "http://www.w3.org/2005/xpath-functions/array")))
    {
        char what[200];
        snprintf(what, sizeof(what), "the function Q{%s}%s#%zu", uri, local, call->num_kids);
        return xp3_not_implemented_ast(c, xp3_strdup(c, what));
    }
    xp3_raise(c, "XPST0017", "unknown function Q{%s}%s#%zu", uri ? uri : "", local, call->num_kids);
    return NULL;
}

static Xp3Ast *xp3_build_postfix(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *base = xp3_build(c, e);
    Xp3Ast *filter = NULL;
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        if (xp3_named(e, "ArgumentList")) return xp3_not_implemented_ast(c, "dynamic function calls");
        if (xp3_named(e, "Lookup")) return xp3_not_implemented_ast(c, "the lookup operator ?");
        if (!filter)
        {
            filter = xp3_new_ast(c, XA_FILTER);
            xp3_add_kid(c, filter, base);
        }
        xp3_add_kid(c, filter, xp3_build(c, xp3_first_element(e)));
    }
    return filter ? filter : base;
}

static Xp3Ast *xp3_build_number(Xp3Ctx *c, XMQNode *n, const char *name)
{
    const char *t = xp3_trim(c, xp3_elem_text(c, n));
    Xp3Ast *a;
    if (!strcmp(name, "IntegerLiteral"))
    {
        a = xp3_new_ast(c, XA_INTEGER);
        bool overflow;
        if (!xp3_parse_integer(c, t, &a->i, &overflow) || overflow)
        {
            xp3_raise(c, "FOAR0002", "the integer %s is too large, the limit is 64 bits", t);
        }
        return a;
    }
    a = xp3_new_ast(c, !strcmp(name, "DecimalLiteral") ? XA_DECIMAL : XA_DOUBLE);
    a->d = strtod(t, NULL);
    a->str = t;
    return a;
}

static Xp3Ast *xp3_build(Xp3Ctx *c, XMQNode *n)
{
    // Pass the precedence levels that have a single operand and no operator.
    while (xp3_is_level(n) && xp3_num_elements(n) == 1)
    {
        XMQNode *only = xp3_first_element(n);
        if (xp3_named(only, "op")) break;
        n = only;
    }
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the expression nests too deeply");
    Xp3Ast *a = NULL;
    const char *name = xml_node_name(n);
    if (!strcmp(name, "Expr"))
    {
        a = xp3_new_ast(c, XA_SEQUENCE);
        for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e)) xp3_add_kid(c, a, xp3_build(c, e));
    }
    else if (!strcmp(name, "ParenthesizedExpr"))
    {
        XMQNode *e = xp3_first_element(n);
        a = e ? xp3_build(c, e) : xp3_new_ast(c, XA_SEQUENCE);
    }
    else if (!strcmp(name, "OrExpr")) a = xp3_build_chain(c, n, XA_OR);
    else if (!strcmp(name, "AndExpr")) a = xp3_build_chain(c, n, XA_AND);
    else if (!strcmp(name, "StringConcatExpr")) a = xp3_build_chain(c, n, XA_CONCAT);
    else if (!strcmp(name, "UnionExpr")) a = xp3_build_chain(c, n, XA_UNION);
    else if (!strcmp(name, "SimpleMapExpr")) a = xp3_build_chain(c, n, XA_MAP);
    else if (!strcmp(name, "RangeExpr")) a = xp3_build_chain(c, n, XA_RANGE);
    else if (!strcmp(name, "AdditiveExpr") || !strcmp(name, "MultiplicativeExpr") || !strcmp(name, "IntersectExceptExpr"))
    {
        a = xp3_build_ops(c, n);
    }
    else if (!strcmp(name, "ComparisonExpr"))
    {
        XMQNode *l = xp3_first_element(n);
        XMQNode *op = xp3_next_element(l);
        XMQNode *r = xp3_next_element(op);
        const char *o = xp3_trim(c, xp3_elem_text(c, op));
        int kind = xp3_named(op, "GeneralComp") ? XA_GENERAL_COMP : xp3_named(op, "ValueComp") ? XA_VALUE_COMP : XA_NODE_COMP;
        int code = XP3_OP_EQ;
        if (!strcmp(o, "=") || !strcmp(o, "eq")) code = XP3_OP_EQ;
        else if (!strcmp(o, "!=") || !strcmp(o, "ne")) code = XP3_OP_NE;
        else if (!strcmp(o, "<") || !strcmp(o, "lt")) code = XP3_OP_LT;
        else if (!strcmp(o, "<=") || !strcmp(o, "le")) code = XP3_OP_LE;
        else if (!strcmp(o, ">") || !strcmp(o, "gt")) code = XP3_OP_GT;
        else if (!strcmp(o, ">=") || !strcmp(o, "ge")) code = XP3_OP_GE;
        else if (!strcmp(o, "is")) code = XP3_OP_IS;
        else if (!strcmp(o, "<<")) code = XP3_OP_PRECEDES;
        else if (!strcmp(o, ">>")) code = XP3_OP_FOLLOWS;
        a = xp3_binary(c, kind, code, xp3_build(c, l), xp3_build(c, r));
    }
    else if (!strcmp(name, "UnaryExpr"))
    {
        bool negate = false;
        XMQNode *e = xp3_first_element(n);
        for (; e && xp3_named(e, "op"); e = xp3_next_element(e))
        {
            if (!strcmp(xp3_trim(c, xp3_elem_text(c, e)), "-")) negate = !negate;
        }
        a = xp3_new_ast(c, XA_UNARY);
        a->op = negate ? XP3_OP_SUB : XP3_OP_ADD;
        xp3_add_kid(c, a, xp3_build(c, e));
    }
    else if (!strcmp(name, "PathExpr")) a = xp3_build_path(c, n);
    else if (!strcmp(name, "RelativePathExpr")) a = xp3_build_relative_path(c, n, NULL, NULL);
    else if (!strcmp(name, "AxisStep")) a = xp3_build_axis_step(c, n);
    else if (!strcmp(name, "PostfixExpr")) a = xp3_build_postfix(c, n);
    else if (!strcmp(name, "IntegerLiteral") || !strcmp(name, "DecimalLiteral") || !strcmp(name, "DoubleLiteral"))
    {
        a = xp3_build_number(c, n, name);
    }
    else if (!strcmp(name, "StringLiteral"))
    {
        a = xp3_new_ast(c, XA_STRING);
        a->str = xp3_elem_text(c, n);
    }
    else if (!strcmp(name, "ContextItemExpr")) a = xp3_new_ast(c, XA_CONTEXT);
    else if (!strcmp(name, "FunctionCall")) a = xp3_build_call(c, n);
    else if (!strcmp(name, "VarRef"))
    {
        const char *uri, *local;
        xp3_resolve_name(c, xp3_first_element(n), NULL, &uri, &local);
        xp3_raise(c, "XPST0008", "the variable $%s is not declared", local);
    }
    else if (!strcmp(name, "ForExpr")) a = xp3_not_implemented_ast(c, "the for expression");
    else if (!strcmp(name, "LetExpr")) a = xp3_not_implemented_ast(c, "the let expression");
    else if (!strcmp(name, "QuantifiedExpr")) a = xp3_not_implemented_ast(c, "the some and every expressions");
    else if (!strcmp(name, "IfExpr")) a = xp3_not_implemented_ast(c, "the if expression");
    else if (!strcmp(name, "InstanceofExpr")) a = xp3_not_implemented_ast(c, "instance of");
    else if (!strcmp(name, "TreatExpr")) a = xp3_not_implemented_ast(c, "treat as");
    else if (!strcmp(name, "CastableExpr")) a = xp3_not_implemented_ast(c, "castable as");
    else if (!strcmp(name, "CastExpr")) a = xp3_not_implemented_ast(c, "cast as");
    else if (!strcmp(name, "ArrowExpr")) a = xp3_not_implemented_ast(c, "the arrow operator =>");
    else if (!strcmp(name, "NamedFunctionRef")) a = xp3_not_implemented_ast(c, "named function references");
    else if (!strcmp(name, "InlineFunctionExpr")) a = xp3_not_implemented_ast(c, "inline functions");
    else if (!strcmp(name, "MapConstructor")) a = xp3_not_implemented_ast(c, "maps");
    else if (!strcmp(name, "SquareArrayConstructor") || !strcmp(name, "CurlyArrayConstructor")) a = xp3_not_implemented_ast(c, "arrays");
    else if (!strcmp(name, "UnaryLookup")) a = xp3_not_implemented_ast(c, "the lookup operator ?");
    else
    {
        a = xp3_not_implemented_ast(c, xp3_strdup(c, name));
    }
    c->depth--;
    return a;
}

// Evaluation ///////////////////////////////////////////////////////////////////////////

static Xp3Seq xp3_eval(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f);

static Xp3Item xp3_context_item(Xp3Ctx *c, Xp3Focus *f)
{
    if (!f->has_item) xp3_raise(c, "XPDY0002", "there is no context item");
    return f->item;
}

/** Zero or one atomic value, XPTY0004 for more. */
static bool xp3_atomic_opt(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, const char *what, Xp3Item *out)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a, f));
    if (s.n == 0) return false;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "the %s is a sequence of %zu items, expected at most one", what, s.n);
    *out = s.it[0];
    return true;
}

static bool xp3_add_overflows(int64_t a, int64_t b)
{
    return (b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b);
}

static bool xp3_mul_overflows(int64_t a, int64_t b)
{
    if (a == 0 || b == 0) return false;
    if (a == -1) return b == INT64_MIN;
    if (b == -1) return a == INT64_MIN;
    return (a > 0 && b > 0 && a > INT64_MAX / b) ||
           (a < 0 && b < 0 && a < INT64_MAX / b) ||
           (a > 0 && b < 0 && b < INT64_MIN / a) ||
           (a < 0 && b > 0 && a < INT64_MIN / b);
}

static const char *xp3_op_name(int op)
{
    switch (op)
    {
    case XP3_OP_ADD: return "+";
    case XP3_OP_SUB: return "-";
    case XP3_OP_MUL: return "*";
    case XP3_OP_DIV: return "div";
    case XP3_OP_IDIV: return "idiv";
    case XP3_OP_MOD: return "mod";
    }
    return "?";
}

/** Prepare an operand of arithmetic: untyped becomes xs:double, others must be numeric. */
static Xp3Item xp3_numeric_operand(Xp3Ctx *c, Xp3Item it, int op)
{
    if (it.t == XP3_UNTYPED) return xp3_double_item(XP3_DOUBLE, xp3_untyped_to_double(c, it.v.s));
    if (!xp3_is_numeric(it.t))
    {
        xp3_raise(c, "XPTY0004", "the operator %s is not defined for %s", xp3_op_name(op), xp3_type_name(it.t));
    }
    return it;
}

static Xp3Item xp3_arith(Xp3Ctx *c, int op, Xp3Item x, Xp3Item y)
{
    x = xp3_numeric_operand(c, x, op);
    y = xp3_numeric_operand(c, y, op);
    if (x.t == XP3_INTEGER && y.t == XP3_INTEGER)
    {
        int64_t a = x.v.i, b = y.v.i;
        switch (op)
        {
        case XP3_OP_ADD:
            if (xp3_add_overflows(a, b)) xp3_raise(c, "FOAR0002", "integer overflow in %lld + %lld", (long long)a, (long long)b);
            return xp3_integer_item(a + b);
        case XP3_OP_SUB:
            if ((b == INT64_MIN && a >= 0) || (b != INT64_MIN && xp3_add_overflows(a, -b)))
            {
                xp3_raise(c, "FOAR0002", "integer overflow in %lld - %lld", (long long)a, (long long)b);
            }
            return xp3_integer_item(a - b);
        case XP3_OP_MUL:
            if (xp3_mul_overflows(a, b)) xp3_raise(c, "FOAR0002", "integer overflow in %lld * %lld", (long long)a, (long long)b);
            return xp3_integer_item(a * b);
        case XP3_OP_DIV:
            if (b == 0) xp3_raise(c, "FOAR0001", "division by zero");
            return xp3_double_item(XP3_DECIMAL, (double)a / (double)b);
        case XP3_OP_IDIV:
            if (b == 0) xp3_raise(c, "FOAR0001", "integer division by zero");
            if (a == INT64_MIN && b == -1) xp3_raise(c, "FOAR0002", "integer overflow in idiv");
            return xp3_integer_item(a / b);
        case XP3_OP_MOD:
            if (b == 0) xp3_raise(c, "FOAR0001", "modulus by zero");
            if (b == -1) return xp3_integer_item(0);
            return xp3_integer_item(a % b);
        }
    }
    int t = (x.t == XP3_DOUBLE || y.t == XP3_DOUBLE) ? XP3_DOUBLE : XP3_DECIMAL;
    double a = xp3_numeric_value(x), b = xp3_numeric_value(y);
    switch (op)
    {
    case XP3_OP_ADD: return xp3_double_item(t, a + b);
    case XP3_OP_SUB: return xp3_double_item(t, a - b);
    case XP3_OP_MUL: return xp3_double_item(t, a * b);
    case XP3_OP_DIV:
        if (t == XP3_DECIMAL && b == 0) xp3_raise(c, "FOAR0001", "division by zero");
        return xp3_double_item(t, a / b);
    case XP3_OP_IDIV:
    {
        if (b == 0) xp3_raise(c, "FOAR0001", "integer division by zero");
        if (isnan(a) || isnan(b) || isinf(a)) xp3_raise(c, "FOAR0002", "idiv of %s", xp3_double_to_string(c, a));
        double q = trunc(a / b);
        if (q >= 9223372036854775808.0 || q < -9223372036854775808.0) xp3_raise(c, "FOAR0002", "the result of idiv is too large");
        return xp3_integer_item((int64_t)q);
    }
    case XP3_OP_MOD:
        if (t == XP3_DECIMAL && b == 0) xp3_raise(c, "FOAR0001", "modulus by zero");
        return xp3_double_item(t, fmod(a, b));
    }
    return xp3_integer_item(0);
}

static Xp3Seq xp3_eval_arith(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    if (!xp3_atomic_opt(c, a->kids[0], f, "left operand", &x)) return xp3_empty();
    if (!xp3_atomic_opt(c, a->kids[1], f, "right operand", &y)) return xp3_empty();
    return xp3_seq1(c, xp3_arith(c, a->op, x, y));
}

static Xp3Seq xp3_eval_unary(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x;
    if (!xp3_atomic_opt(c, a->kids[0], f, "operand", &x)) return xp3_empty();
    if (x.t == XP3_UNTYPED) x = xp3_double_item(XP3_DOUBLE, xp3_untyped_to_double(c, x.v.s));
    if (!xp3_is_numeric(x.t)) xp3_raise(c, "XPTY0004", "the unary %s is not defined for %s", a->op == XP3_OP_SUB ? "-" : "+", xp3_type_name(x.t));
    if (a->op == XP3_OP_ADD) return xp3_seq1(c, x);
    if (x.t == XP3_INTEGER)
    {
        if (x.v.i == INT64_MIN) xp3_raise(c, "FOAR0002", "integer overflow in unary minus");
        return xp3_seq1(c, xp3_integer_item(-x.v.i));
    }
    return xp3_seq1(c, xp3_double_item(x.t, -x.v.d));
}

/** Compare two atomic values that have been prepared for comparison, returns -1, 0, 1 or
    2 for unordered (NaN). */
static int xp3_compare_atomic(Xp3Ctx *c, Xp3Item x, Xp3Item y)
{
    bool xs = x.t == XP3_STRING || x.t == XP3_UNTYPED;
    bool ys = y.t == XP3_STRING || y.t == XP3_UNTYPED;
    if (xs && ys)
    {
        int r = strcmp(x.v.s, y.v.s);
        return r < 0 ? -1 : (r > 0 ? 1 : 0);
    }
    if (xp3_is_numeric(x.t) && xp3_is_numeric(y.t))
    {
        if (x.t == XP3_INTEGER && y.t == XP3_INTEGER) return x.v.i < y.v.i ? -1 : (x.v.i > y.v.i ? 1 : 0);
        double a = xp3_numeric_value(x), b = xp3_numeric_value(y);
        if (isnan(a) || isnan(b)) return 2;
        return a < b ? -1 : (a > b ? 1 : 0);
    }
    if (x.t == XP3_BOOLEAN && y.t == XP3_BOOLEAN)
    {
        return x.v.b == y.v.b ? 0 : (x.v.b ? 1 : -1);
    }
    xp3_raise(c, "XPTY0004", "%s and %s cannot be compared", xp3_type_name(x.t), xp3_type_name(y.t));
    return 0;
}

static bool xp3_comparison_holds(int r, int op)
{
    if (r == 2) return op == XP3_OP_NE;
    switch (op)
    {
    case XP3_OP_EQ: return r == 0;
    case XP3_OP_NE: return r != 0;
    case XP3_OP_LT: return r < 0;
    case XP3_OP_LE: return r <= 0;
    case XP3_OP_GT: return r > 0;
    case XP3_OP_GE: return r >= 0;
    }
    return false;
}

static Xp3Seq xp3_eval_value_comp(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    if (!xp3_atomic_opt(c, a->kids[0], f, "left operand", &x)) return xp3_empty();
    if (!xp3_atomic_opt(c, a->kids[1], f, "right operand", &y)) return xp3_empty();
    // Untyped values are compared as strings.
    if (x.t == XP3_UNTYPED) x.t = XP3_STRING;
    if (y.t == XP3_UNTYPED) y.t = XP3_STRING;
    return xp3_seq1(c, xp3_boolean_item(xp3_comparison_holds(xp3_compare_atomic(c, x, y), a->op)));
}

/** One pair of a general comparison, with the casting rules for untyped values. */
static bool xp3_general_pair(Xp3Ctx *c, Xp3Item x, Xp3Item y, int op)
{
    if (x.t == XP3_UNTYPED && y.t == XP3_UNTYPED)
    {
        x.t = XP3_STRING;
        y.t = XP3_STRING;
    }
    else if (x.t == XP3_UNTYPED || y.t == XP3_UNTYPED)
    {
        Xp3Item *u = x.t == XP3_UNTYPED ? &x : &y;
        Xp3Item other = x.t == XP3_UNTYPED ? y : x;
        if (xp3_is_numeric(other.t)) *u = xp3_double_item(XP3_DOUBLE, xp3_untyped_to_double(c, u->v.s));
        else if (other.t == XP3_BOOLEAN) *u = xp3_boolean_item(xp3_untyped_to_boolean(c, u->v.s));
        else u->t = XP3_STRING;
    }
    return xp3_comparison_holds(xp3_compare_atomic(c, x, y), op);
}

static Xp3Seq xp3_eval_general_comp(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq l = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
    Xp3Seq r = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
    for (size_t i = 0; i < l.n; i++)
    {
        for (size_t j = 0; j < r.n; j++)
        {
            if (xp3_general_pair(c, l.it[i], r.it[j], a->op)) return xp3_seq1(c, xp3_boolean_item(true));
        }
    }
    return xp3_seq1(c, xp3_boolean_item(false));
}

static bool xp3_single_node(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, XMQNode **out)
{
    Xp3Seq s = xp3_eval(c, a, f);
    if (s.n == 0) return false;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "a node comparison needs a single node, not %zu items", s.n);
    if (s.it[0].t != XP3_NODE) xp3_raise(c, "XPTY0004", "a node comparison needs a node, not %s", xp3_type_name(s.it[0].t));
    *out = s.it[0].v.n;
    return true;
}

static Xp3Seq xp3_eval_node_comp(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    XMQNode *x, *y;
    if (!xp3_single_node(c, a->kids[0], f, &x)) return xp3_empty();
    if (!xp3_single_node(c, a->kids[1], f, &y)) return xp3_empty();
    int r = xml_node_compare_order(x, y);
    bool b = a->op == XP3_OP_IS ? x == y : (a->op == XP3_OP_PRECEDES ? r < 0 : r > 0);
    return xp3_seq1(c, xp3_boolean_item(b));
}

static Xp3Seq xp3_eval_concat(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    const char *l = xp3_atomic_opt(c, a->kids[0], f, "operand of ||", &x) ? xp3_to_string(c, x) : "";
    const char *r = xp3_atomic_opt(c, a->kids[1], f, "operand of ||", &y) ? xp3_to_string(c, y) : "";
    size_t ln = strlen(l), rn = strlen(r);
    char *s = (char*)xp3_alloc(c, ln + rn + 1);
    memcpy(s, l, ln);
    memcpy(s + ln, r, rn + 1);
    return xp3_seq1(c, xp3_string_item(XP3_STRING, s));
}

static int64_t xp3_range_bound(Xp3Ctx *c, Xp3Item it)
{
    if (it.t == XP3_UNTYPED)
    {
        int64_t v;
        bool overflow;
        if (!xp3_parse_integer(c, it.v.s, &v, &overflow) || overflow)
        {
            xp3_raise(c, "FORG0001", "cannot cast \"%s\" to xs:integer", it.v.s);
        }
        return v;
    }
    if (it.t != XP3_INTEGER) xp3_raise(c, "XPTY0004", "the operands of to must be xs:integer, not %s", xp3_type_name(it.t));
    return it.v.i;
}

static Xp3Seq xp3_eval_range(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    if (!xp3_atomic_opt(c, a->kids[0], f, "left operand of to", &x)) return xp3_empty();
    if (!xp3_atomic_opt(c, a->kids[1], f, "right operand of to", &y)) return xp3_empty();
    int64_t from = xp3_range_bound(c, x), to = xp3_range_bound(c, y);
    Xp3Seq s = xp3_empty();
    if (from > to) return s;
    if ((uint64_t)(to - from) >= XP3_MAX_RANGE) xp3_raise(c, "XPDY0130", "the range %lld to %lld is too large", (long long)from, (long long)to);
    for (int64_t i = from; ; i++)
    {
        xp3_seq_push(c, &s, xp3_integer_item(i));
        if (i == to) break;
    }
    return s;
}

static Xp3Seq xp3_nodes_operand(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, const char *op)
{
    Xp3Seq s = xp3_eval(c, a, f);
    for (size_t i = 0; i < s.n; i++)
    {
        if (s.it[i].t != XP3_NODE) xp3_raise(c, "XPTY0004", "the operands of %s must be nodes, not %s", op, xp3_type_name(s.it[i].t));
    }
    return s;
}

static bool xp3_contains_node(Xp3Seq *s, XMQNode *n)
{
    for (size_t i = 0; i < s->n; i++) if (s->it[i].v.n == n) return true;
    return false;
}

static Xp3Seq xp3_eval_set_op(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    const char *name = a->kind == XA_UNION ? "union" : (a->kind == XA_INTERSECT ? "intersect" : "except");
    Xp3Seq l = xp3_nodes_operand(c, a->kids[0], f, name);
    Xp3Seq r = xp3_nodes_operand(c, a->kids[1], f, name);
    Xp3Seq s = xp3_empty();
    if (a->kind == XA_UNION)
    {
        xp3_append(c, &s, &l);
        xp3_append(c, &s, &r);
    }
    else
    {
        xp3_sort_nodes(&r);
        for (size_t i = 0; i < l.n; i++)
        {
            bool in = xp3_contains_node(&r, l.it[i].v.n);
            if (in == (a->kind == XA_INTERSECT)) xp3_seq_push(c, &s, l.it[i]);
        }
    }
    xp3_sort_nodes(&s);
    return s;
}

/** Evaluate the predicate for each item of s, keep those where it holds. */
static Xp3Seq xp3_apply_predicate(Xp3Ctx *c, Xp3Seq s, Xp3Ast *pred)
{
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < s.n; i++)
    {
        Xp3Focus f;
        f.item = s.it[i];
        f.has_item = true;
        f.pos = i + 1;
        f.size = s.n;
        Xp3Seq v = xp3_eval(c, pred, &f);
        bool keep;
        if (v.n == 1 && xp3_is_numeric(v.it[0].t))
        {
            keep = xp3_numeric_value(v.it[0]) == (double)(i + 1);
        }
        else
        {
            keep = xp3_ebv(c, v);
        }
        if (keep) xp3_seq_push(c, &r, s.it[i]);
    }
    return r;
}

static bool xp3_name_matches(Xp3Ast *st, XMQNode *n)
{
    if (!st->wildcard_local && strcmp(st->local, xml_node_name(n))) return false;
    if (st->wildcard_uri) return true;
    const char *uri = xml_node_ns_uri(n);
    if (uri && !uri[0]) uri = NULL;
    if (!st->uri || !st->uri[0]) return uri == NULL;
    return uri && !strcmp(uri, st->uri);
}

static bool xp3_test_matches(Xp3Ast *st, XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    switch (st->test)
    {
    case XP3_TEST_NODE: return true;
    case XP3_TEST_TEXT: return k == XML_DOM_TEXT || k == XML_DOM_CDATA;
    case XP3_TEST_COMMENT: return k == XML_DOM_COMMENT;
    case XP3_TEST_PI: return k == XML_DOM_PI && (!st->local || !strcmp(st->local, xml_node_name(n)));
    case XP3_TEST_DOCUMENT: return k == XML_DOM_DOCUMENT;
    case XP3_TEST_NAMESPACE_NODE: return k == XML_DOM_NAMESPACE;
    case XP3_TEST_ELEMENT: return k == XML_DOM_ELEMENT && xp3_name_matches(st, n);
    case XP3_TEST_ATTRIBUTE: return k == XML_DOM_ATTRIBUTE && xp3_name_matches(st, n);
    case XP3_TEST_NAME:
        // The principal node kind is attribute on the attribute axis, else element.
        if (k != (st->op == XP3_AXIS_ATTRIBUTE ? XML_DOM_ATTRIBUTE : XML_DOM_ELEMENT)) return false;
        return xp3_name_matches(st, n);
    }
    return false;
}

static void xp3_visit(Xp3Ctx *c, Xp3Ast *st, Xp3Seq *out, XMQNode *n)
{
    if (xp3_test_matches(st, n)) xp3_seq_push(c, out, xp3_node_item(n));
}

static void xp3_visit_subtree(Xp3Ctx *c, Xp3Ast *st, Xp3Seq *out, XMQNode *top, bool self)
{
    if (self) xp3_visit(c, st, out, top);
    if (xp3_is_attr_or_ns(top)) return;
    for (XMQNode *d = xp3_first_child(top); d; d = xp3_next_in_subtree(top, d)) xp3_visit(c, st, out, d);
}

/** The nodes of the subtree of top in reverse document order. */
static void xp3_visit_subtree_reverse(Xp3Ctx *c, Xp3Ast *st, Xp3Seq *out, XMQNode *top)
{
    Xp3Seq tmp = xp3_empty();
    Xp3Ast all = *st;
    all.test = XP3_TEST_NODE;
    xp3_visit_subtree(c, &all, &tmp, top, true);
    for (size_t i = tmp.n; i > 0; i--) xp3_visit(c, st, out, tmp.it[i-1].v.n);
}

/** The nodes of the axis from n in axis order (reverse document order for reverse axes). */
static Xp3Seq xp3_axis(Xp3Ctx *c, Xp3Ast *st, XMQNode *n)
{
    Xp3Seq out = xp3_empty();
    switch (st->op)
    {
    case XP3_AXIS_CHILD:
        for (XMQNode *ch = xp3_first_child(n); ch; ch = xp3_next_sibling(ch)) xp3_visit(c, st, &out, ch);
        break;
    case XP3_AXIS_DESCENDANT:
        xp3_visit_subtree(c, st, &out, n, false);
        break;
    case XP3_AXIS_DESCENDANT_OR_SELF:
        xp3_visit_subtree(c, st, &out, n, true);
        break;
    case XP3_AXIS_SELF:
        xp3_visit(c, st, &out, n);
        break;
    case XP3_AXIS_ATTRIBUTE:
        if (xml_node_kind(n) == XML_DOM_ELEMENT)
        {
            for (XMQAttr *at = xml_node_first_attr(n); at; at = xml_attr_next(at)) xp3_visit(c, st, &out, xml_attr_node(at));
        }
        break;
    case XP3_AXIS_PARENT:
    {
        XMQNode *p = xp3_parent(n);
        if (p) xp3_visit(c, st, &out, p);
        break;
    }
    case XP3_AXIS_ANCESTOR_OR_SELF:
        xp3_visit(c, st, &out, n);
        // Fall through.
    case XP3_AXIS_ANCESTOR:
        for (XMQNode *p = xp3_parent(n); p; p = xp3_parent(p)) xp3_visit(c, st, &out, p);
        break;
    case XP3_AXIS_FOLLOWING_SIBLING:
        for (XMQNode *s = xp3_next_sibling(n); s; s = xp3_next_sibling(s)) xp3_visit(c, st, &out, s);
        break;
    case XP3_AXIS_PRECEDING_SIBLING:
        for (XMQNode *s = xp3_prev_sibling(n); s; s = xp3_prev_sibling(s)) xp3_visit(c, st, &out, s);
        break;
    case XP3_AXIS_FOLLOWING:
    {
        // The children of the element of an attribute follow the attribute.
        XMQNode *cur = n;
        if (xp3_is_attr_or_ns(n))
        {
            cur = xml_node_parent(n);
            if (!cur) break;
            xp3_visit_subtree(c, st, &out, cur, false);
        }
        for (; cur; cur = xp3_parent(cur))
        {
            for (XMQNode *s = xp3_next_sibling(cur); s; s = xp3_next_sibling(s)) xp3_visit_subtree(c, st, &out, s, true);
        }
        break;
    }
    case XP3_AXIS_PRECEDING:
    {
        XMQNode *cur = xp3_is_attr_or_ns(n) ? xml_node_parent(n) : n;
        for (; cur; cur = xp3_parent(cur))
        {
            for (XMQNode *s = xp3_prev_sibling(cur); s; s = xp3_prev_sibling(s)) xp3_visit_subtree_reverse(c, st, &out, s);
        }
        break;
    }
    }
    return out;
}

static Xp3Seq xp3_eval_step(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item ctx = xp3_context_item(c, f);
    if (ctx.t != XP3_NODE) xp3_raise(c, "XPTY0020", "the context item of an axis step is not a node but %s", xp3_type_name(ctx.t));
    Xp3Seq s = xp3_axis(c, a, ctx.v.n);
    for (size_t i = 0; i < a->num_kids; i++) s = xp3_apply_predicate(c, s, a->kids[i]);
    xp3_sort_nodes(&s);
    return s;
}

static Xp3Seq xp3_eval_path(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq l = xp3_eval(c, a->kids[0], f);
    Xp3Seq r = xp3_empty();
    bool nodes = false, atomics = false;
    for (size_t i = 0; i < l.n; i++)
    {
        if (l.it[i].t != XP3_NODE) xp3_raise(c, "XPTY0019", "the left side of / is not a node but %s", xp3_type_name(l.it[i].t));
        Xp3Focus g;
        g.item = l.it[i];
        g.has_item = true;
        g.pos = i + 1;
        g.size = l.n;
        Xp3Seq s = xp3_eval(c, a->kids[1], &g);
        for (size_t j = 0; j < s.n; j++)
        {
            if (s.it[j].t == XP3_NODE) nodes = true; else atomics = true;
        }
        xp3_append(c, &r, &s);
    }
    if (nodes && atomics) xp3_raise(c, "XPTY0018", "the result of / mixes nodes and atomic values");
    if (nodes) xp3_sort_nodes(&r);
    return r;
}

static Xp3Seq xp3_eval_root(Xp3Ctx *c, Xp3Focus *f)
{
    Xp3Item ctx = xp3_context_item(c, f);
    if (ctx.t != XP3_NODE) xp3_raise(c, "XPTY0020", "the context item of / is not a node but %s", xp3_type_name(ctx.t));
    XMQNode *root = xp3_root(ctx.v.n);
    if (xml_node_kind(root) != XML_DOM_DOCUMENT) xp3_raise(c, "XPDY0050", "the root of the context node is not a document node");
    return xp3_seq1(c, xp3_node_item(root));
}

static Xp3Seq xp3_eval_map(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq l = xp3_eval(c, a->kids[0], f);
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < l.n; i++)
    {
        Xp3Focus g;
        g.item = l.it[i];
        g.has_item = true;
        g.pos = i + 1;
        g.size = l.n;
        Xp3Seq s = xp3_eval(c, a->kids[1], &g);
        xp3_append(c, &r, &s);
    }
    return r;
}

static Xp3Seq xp3_eval_filter(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq s = xp3_eval(c, a->kids[0], f);
    for (size_t i = 1; i < a->num_kids; i++) s = xp3_apply_predicate(c, s, a->kids[i]);
    return s;
}

/** The argument of a function that takes the context item when the argument is absent. */
static Xp3Seq xp3_arg_or_context(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->num_kids) return xp3_eval(c, a->kids[0], f);
    return xp3_seq1(c, xp3_context_item(c, f));
}

static Xp3Seq xp3_eval_call(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->op)
    {
    case XP3_FN_COUNT:
        return xp3_seq1(c, xp3_integer_item((int64_t)xp3_eval(c, a->kids[0], f).n));
    case XP3_FN_STRING:
    {
        Xp3Seq s = xp3_arg_or_context(c, a, f);
        if (s.n == 0) return xp3_seq1(c, xp3_string_item(XP3_STRING, ""));
        if (s.n > 1) xp3_raise(c, "XPTY0004", "fn:string takes at most one item, not %zu", s.n);
        return xp3_seq1(c, xp3_string_item(XP3_STRING, xp3_to_string(c, s.it[0])));
    }
    case XP3_FN_STRING_LENGTH:
    {
        Xp3Seq s = a->num_kids ? xp3_atomize(c, xp3_eval(c, a->kids[0], f)) : xp3_seq1(c, xp3_context_item(c, f));
        if (s.n == 0) return xp3_seq1(c, xp3_integer_item(0));
        if (s.n > 1) xp3_raise(c, "XPTY0004", "fn:string-length takes at most one item, not %zu", s.n);
        Xp3Item it = s.it[0];
        if (a->num_kids && it.t != XP3_STRING && it.t != XP3_UNTYPED)
        {
            xp3_raise(c, "XPTY0004", "fn:string-length takes a string, not %s", xp3_type_name(it.t));
        }
        return xp3_seq1(c, xp3_integer_item((int64_t)xp3_utf8_length(xp3_to_string(c, it))));
    }
    case XP3_FN_NUMBER:
    {
        Xp3Seq s = xp3_atomize(c, xp3_arg_or_context(c, a, f));
        if (s.n == 0) return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, NAN));
        if (s.n > 1) xp3_raise(c, "XPTY0004", "fn:number takes at most one item, not %zu", s.n);
        Xp3Item it = s.it[0];
        double d = NAN;
        switch (it.t)
        {
        case XP3_INTEGER: d = (double)it.v.i; break;
        case XP3_DECIMAL: case XP3_DOUBLE: d = it.v.d; break;
        case XP3_BOOLEAN: d = it.v.b ? 1 : 0; break;
        default:
            if (!xp3_parse_double(c, it.v.s, &d)) d = NAN;
        }
        return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, d));
    }
    case XP3_FN_BOOLEAN:
        return xp3_seq1(c, xp3_boolean_item(xp3_ebv(c, xp3_eval(c, a->kids[0], f))));
    case XP3_FN_NOT:
        return xp3_seq1(c, xp3_boolean_item(!xp3_ebv(c, xp3_eval(c, a->kids[0], f))));
    case XP3_FN_TRUE:
        return xp3_seq1(c, xp3_boolean_item(true));
    case XP3_FN_FALSE:
        return xp3_seq1(c, xp3_boolean_item(false));
    case XP3_FN_POSITION:
        xp3_context_item(c, f);
        return xp3_seq1(c, xp3_integer_item((int64_t)f->pos));
    case XP3_FN_LAST:
        xp3_context_item(c, f);
        return xp3_seq1(c, xp3_integer_item((int64_t)f->size));
    }
    return xp3_empty();
}

static Xp3Seq xp3_eval_kind(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->kind)
    {
    case XA_SEQUENCE:
    {
        if (a->num_kids == 1) return xp3_eval(c, a->kids[0], f);
        Xp3Seq s = xp3_empty();
        for (size_t i = 0; i < a->num_kids; i++)
        {
            Xp3Seq k = xp3_eval(c, a->kids[i], f);
            xp3_append(c, &s, &k);
        }
        return s;
    }
    case XA_INTEGER: return xp3_seq1(c, xp3_integer_item(a->i));
    case XA_DECIMAL: return xp3_seq1(c, xp3_double_item(XP3_DECIMAL, a->d));
    case XA_DOUBLE: return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, a->d));
    case XA_STRING: return xp3_seq1(c, xp3_string_item(XP3_STRING, a->str));
    case XA_CONTEXT: return xp3_seq1(c, xp3_context_item(c, f));
    case XA_OR:
        if (xp3_ebv(c, xp3_eval(c, a->kids[0], f))) return xp3_seq1(c, xp3_boolean_item(true));
        return xp3_seq1(c, xp3_boolean_item(xp3_ebv(c, xp3_eval(c, a->kids[1], f))));
    case XA_AND:
        if (!xp3_ebv(c, xp3_eval(c, a->kids[0], f))) return xp3_seq1(c, xp3_boolean_item(false));
        return xp3_seq1(c, xp3_boolean_item(xp3_ebv(c, xp3_eval(c, a->kids[1], f))));
    case XA_GENERAL_COMP: return xp3_eval_general_comp(c, a, f);
    case XA_VALUE_COMP: return xp3_eval_value_comp(c, a, f);
    case XA_NODE_COMP: return xp3_eval_node_comp(c, a, f);
    case XA_CONCAT: return xp3_eval_concat(c, a, f);
    case XA_RANGE: return xp3_eval_range(c, a, f);
    case XA_ARITH: return xp3_eval_arith(c, a, f);
    case XA_UNARY: return xp3_eval_unary(c, a, f);
    case XA_UNION: case XA_INTERSECT: case XA_EXCEPT: return xp3_eval_set_op(c, a, f);
    case XA_MAP: return xp3_eval_map(c, a, f);
    case XA_ROOT: return xp3_eval_root(c, f);
    case XA_PATH: return xp3_eval_path(c, a, f);
    case XA_STEP: return xp3_eval_step(c, a, f);
    case XA_FILTER: return xp3_eval_filter(c, a, f);
    case XA_CALL: return xp3_eval_call(c, a, f);
    case XA_NOT_IMPLEMENTED: xp3_not_implemented(c, a->str);
    }
    return xp3_empty();
}

static Xp3Seq xp3_eval(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the evaluation nests too deeply");
    Xp3Seq s = xp3_eval_kind(c, a, f);
    c->depth--;
    return s;
}

// The result ///////////////////////////////////////////////////////////////////////////

typedef struct
{
    XMQNode *node;
    char *string;
    const char *type;
} Xp3ResultItem;

struct Xp3Result
{
    Xp3ResultItem *items;
    size_t size;
};

static char *xp3_heap_strdup(const char *s)
{
    size_t n = strlen(s);
    char *r = (char*)malloc(n + 1);
    if (r) memcpy(r, s, n + 1);
    return r;
}

Xp3Result *xp3_evaluate(const char *expr, XMQNode *context, const Xp3Settings *settings, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    memset(error, 0, sizeof(*error));

    Xp3SyntaxError se;
    XMQDoc *tree = xmqNewDoc().doc;
    if (!xp3_parse_expression(tree, expr, NULL, &se))
    {
        xmqFreeDoc(tree);
        snprintf(error->code, sizeof(error->code), "XPST0003");
        snprintf(error->message, sizeof(error->message), "%s", se.message);
        error->has_position = true;
        error->line = se.line;
        error->col = se.col;
        return NULL;
    }

    Xp3Ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    Xp3Ctx *volatile c = &ctx;
    c->error = error;
    if (settings)
    {
        c->namespaces = settings->namespaces;
        c->num_namespaces = settings->num_namespaces;
    }
    Xp3Result *volatile result = NULL;
    if (setjmp(c->on_error))
    {
        if (result)
        {
            free(result->items);
            free(result);
        }
        xmqFreeDoc(tree);
        xp3_free_blocks(c);
        return NULL;
    }

    XmlDom *dom = xmq_get_dom(tree);
    Xp3Ast *ast = xp3_build(c, xml_dom_root_element(dom));

    Xp3Focus f;
    memset(&f, 0, sizeof(f));
    if (context)
    {
        f.item = xp3_node_item(context);
        f.has_item = true;
        f.pos = 1;
        f.size = 1;
    }
    Xp3Seq s = xp3_eval(c, ast, &f);

    result = (Xp3Result*)calloc(1, sizeof(Xp3Result));
    if (!result) xp3_raise(c, "XPDY0130", "out of memory");
    result->items = (Xp3ResultItem*)calloc(s.n ? s.n : 1, sizeof(Xp3ResultItem));
    if (!result->items) xp3_raise(c, "XPDY0130", "out of memory");
    for (size_t i = 0; i < s.n; i++)
    {
        Xp3ResultItem *ri = &result->items[i];
        ri->type = xp3_type_name(s.it[i].t);
        if (s.it[i].t == XP3_NODE) ri->node = s.it[i].v.n;
        else
        {
            ri->string = xp3_heap_strdup(xp3_to_string(c, s.it[i]));
            if (!ri->string) xp3_raise(c, "XPDY0130", "out of memory");
        }
        result->size = i + 1;
    }
    xmqFreeDoc(tree);
    xp3_free_blocks(c);
    return result;
}

size_t xp3_result_size(const Xp3Result *r)
{
    return r ? r->size : 0;
}

XMQNode *xp3_result_node(const Xp3Result *r, size_t i)
{
    return i < r->size ? r->items[i].node : NULL;
}

const char *xp3_result_string(const Xp3Result *r, size_t i)
{
    return i < r->size ? r->items[i].string : NULL;
}

const char *xp3_result_type(const Xp3Result *r, size_t i)
{
    return i < r->size ? r->items[i].type : NULL;
}

void xp3_result_free(Xp3Result *r)
{
    if (!r) return;
    for (size_t i = 0; i < r->size; i++) free(r->items[i].string);
    free(r->items);
    free(r);
}

#undef XP3_BLOCK_SIZE
#undef XP3_MAX_DEPTH
#undef XP3_MAX_RANGE
#undef XP3_FN_NS

#endif // XML_XPATH31_MODULE
