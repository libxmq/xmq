/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#include"text.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_NUMBER_MODULE

/* xsl:number (XSLT 3.0 section 12): first the numbers, given or from the position of a node in its
   document, and then their text. The only language is English, as for fn:format-integer. */

// The numbers ////////////////////////////////////////////////////////////////////////////

typedef struct
{
    Xp3Dec *d;
    size_t n, cap;
} Xslt30Numbers;

static void x30_add_number(Xslt30Run *r, Xslt30Numbers *v, Xp3Dec d)
{
    if (v->n == v->cap)
    {
        size_t cap = v->cap ? 2 * v->cap : 8;
        Xp3Dec *all = (Xp3Dec*)xml_xslt30_temp(r, cap * sizeof(Xp3Dec));
        if (v->n) memcpy(all, v->d, v->n * sizeof(Xp3Dec));
        v->d = all;
        v->cap = cap;
    }
    v->d[v->n++] = d;
}

/** What xsl:number counts. */
typedef struct
{
    const Xslt30Instr *i;
    const Xp3Expr *count, *from;
    const XMQNode *like;       // Without count: the nodes of the same kind and name.
    bool remember;             // The patterns always match the same nodes.
} Xslt30Counter;

/* The numbers are remembered, otherwise the time to number the children of a node would be
   quadratic. The count of a node then begins with the one of the last node before it. */

/** The number that the instruction gave the node. */
struct Xslt30Count
{
    const Xslt30Instr *i;      // NULL when the entry is free.
    const XMQNode *node;
    int64_t count;
};

static struct Xslt30Count *x30_find_count(struct Xslt30Count *all, size_t size, const Xslt30Instr *i, const XMQNode *node)
{
    uint64_t h = ((uint64_t)(uintptr_t)node >> 4) * 0x9E3779B97F4A7C15ULL ^ (uint64_t)(uintptr_t)i >> 4;
    size_t k = (size_t)(h ^ h >> 32) & (size - 1);
    while (all[k].i && (all[k].i != i || all[k].node != node)) k = (k + 1) & (size - 1);
    return &all[k];
}

/** The count that was remembered for the node, 0 for none. */
static int64_t x30_old_count(const Xslt30Run *r, const Xslt30Counter *c, const XMQNode *node)
{
    if (!c->remember || !r->num_counts) return 0;
    return x30_find_count(r->counts, r->size_counts, c->i, node)->count;
}

static void x30_remember_count(Xslt30Run *r, const Xslt30Counter *c, const XMQNode *node, int64_t count)
{
    if (!c->remember || !count) return;
    if (2 * r->num_counts >= r->size_counts)
    {
        size_t size = r->size_counts ? 2 * r->size_counts : 64;
        struct Xslt30Count *all = (struct Xslt30Count*)calloc(size, sizeof(struct Xslt30Count));
        if (!all) return;
        for (size_t k = 0; k < r->size_counts; k++)
        {
            if (r->counts[k].i) *x30_find_count(all, size, r->counts[k].i, r->counts[k].node) = r->counts[k];
        }
        free(r->counts);
        r->counts = all;
        r->size_counts = size;
    }
    struct Xslt30Count *e = x30_find_count(r->counts, r->size_counts, c->i, node);
    if (!e->i) r->num_counts++;
    e->i = c->i;
    e->node = node;
    e->count = count;
}

/** Whether the pattern has only names, and no predicate or function that can use a variable. */
static bool x30_is_plain(const Xslt30Attr *pattern)
{
    return !pattern || !strpbrk(pattern->text, "$[(");
}

static bool x30_node_matches(Xslt30Run *r, const Xslt30Instr *i, const Xp3Expr *pattern, XMQNode *n)
{
    if (xp3_pattern_excludes(pattern, n)) return false;
    Xslt30State before = r->d;
    Xp3ContextItem current = r->current;
    r->d.no_output_uri = true;
    xml_xslt30_no_group(r);
    xml_xslt30_enter(r);
    Xp3Value *one = xml_xslt30_new_value(r);
    xp3_value_add_node(r->ctx, one, n);
    Xp3ContextItem focus = { one, 0, 1, 1 };
    r->d.focus = focus;
    bool matches = xml_xslt30_matches(r, pattern, 0, xp3_pattern_size(pattern), i);
    xml_xslt30_leave(r, NULL);
    r->d = before;
    r->current = current;
    return matches;
}

static XmlNodeKind x30_number_kind(const XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_CDATA ? XML_DOM_TEXT : k;
}

static bool x30_is_counted(Xslt30Run *r, const Xslt30Counter *c, XMQNode *n)
{
    if (c->count) return x30_node_matches(r, c->i, c->count, n);
    XmlNodeKind kind = x30_number_kind(n);
    if (kind != x30_number_kind(c->like)) return false;
    if (kind != XML_DOM_ELEMENT && kind != XML_DOM_ATTRIBUTE && kind != XML_DOM_PI) return true;
    const char *a = xml_node_ns_uri(n), *b = xml_node_ns_uri(c->like);
    return !strcmp(xml_node_name(n), xml_node_name(c->like)) && !strcmp(a ? a : "", b ? b : "");
}

/** Whether the counting starts at the node. */
static bool x30_is_start(Xslt30Run *r, const Xslt30Counter *c, XMQNode *n)
{
    return !xml_node_parent(n) || (c->from && x30_node_matches(r, c->i, c->from, n));
}

static int64_t x30_count_siblings(Xslt30Run *r, const Xslt30Counter *c, XMQNode *n)
{
    int64_t count = 1;
    XMQNode *p = xml_node_kind(n) == XML_DOM_ATTRIBUTE ? NULL : xml_node_prev(n);
    for (; p; p = xml_node_prev(p))
    {
        if (!x30_is_counted(r, c, p)) continue;
        int64_t old = x30_old_count(r, c, p);
        count += old ? old : 1;
        if (old) break;
    }
    x30_remember_count(r, c, n, count);
    return count;
}

/** The node before this one in document order, also its parent. */
static XMQNode *x30_node_before(XMQNode *n)
{
    XMQNode *p = xml_node_kind(n) == XML_DOM_ATTRIBUTE ? NULL : xml_node_prev(n);
    if (!p) return xml_node_parent(n);
    for (XMQNode *last; xml_node_kind(p) == XML_DOM_ELEMENT && (last = xml_node_last_child(p));) p = last;
    return p;
}

/** The numbers of the node in its document. */
static void x30_node_numbers(Xslt30Run *r, const Xslt30Instr *i, XMQNode *node, Xslt30Numbers *v)
{
    const Xslt30Attr *count = xml_xslt30_attr(i, "count"), *from = xml_xslt30_attr(i, "from"), *level = xml_xslt30_attr(i, "level");
    Xslt30Counter c = { i, count ? count->expr : NULL, from ? from->expr : NULL, node, x30_is_plain(count) && x30_is_plain(from) };
    int how = level ? level->word : 0;
    if (how == 2)
    {
        // Any: the nodes before it in the document.
        int64_t total = 0;
        for (XMQNode *n = node; n; n = x30_node_before(n))
        {
            bool counted = x30_is_counted(r, &c, n);
            // Without count the number of another kind of node is for other nodes.
            int64_t old = n != node && (counted || c.count) ? x30_old_count(r, &c, n) : 0;
            total += old ? old : counted;
            if (old || x30_is_start(r, &c, n)) break;
        }
        x30_remember_count(r, &c, node, total);
        if (total) x30_add_number(r, v, xp3_dec_from_int64(total));
        return;
    }
    for (XMQNode *n = node; n; n = xml_node_parent(n))
    {
        if (x30_is_counted(r, &c, n))
        {
            x30_add_number(r, v, xp3_dec_from_int64(x30_count_siblings(r, &c, n)));
            if (how == 0) break;
        }
        if (x30_is_start(r, &c, n)) break;
    }
    // The outermost is the first.
    for (size_t a = 0, b = v->n; a + 1 < b; a++)
    {
        Xp3Dec swap = v->d[a];
        v->d[a] = v->d[--b];
        v->d[b] = swap;
    }
}

/** Add the numbers of start-at minus one, the last one is used for the rest. */
static void x30_start_at(Xslt30Run *r, const Xslt30Instr *i, Xslt30Numbers *v)
{
    const char *p = xml_xslt30_avt_word(r, i, "start-at", "1"), *all = p, *s;
    Xslt30Numbers start;
    memset(&start, 0, sizeof(start));
    while ((s = xml_xslt30_token(&r->c, &p)))
    {
        Xp3Dec d;
        if (*s == '+' || xp3_dec_parse(s, strlen(s), true, &d) != XP3_DEC_OK) XSLT30_FAIL(r, "XTDE0030", "the start-at \"%.100s\" is not a list of integers", all);
        x30_add_number(r, &start, d);
    }
    if (!start.n) XSLT30_FAIL(r, "XTDE0030", "the start-at \"%.100s\" is not a list of integers", all);
    for (size_t k = 0; k < v->n; k++)
    {
        Xp3Dec d = start.d[k < start.n ? k : start.n - 1], sum;
        if (xp3_dec_add(d, xp3_dec_from_int64(-1), &d) != XP3_DEC_OK || xp3_dec_add(v->d[k], d, &sum) != XP3_DEC_OK)
        {
            XSLT30_FAIL(r, "XTDE0980", "the number is too large");
        }
        v->d[k] = sum;
    }
}

// The text ///////////////////////////////////////////////////////////////////////////////

/** Whether the character is a letter or a number, the others separate the numbers. */
static bool x30_is_alphanumeric(uint32_t ch)
{
    static const char *const parts[] = { "Nd", "Nl", "No", "Lu", "Ll", "Lt", "Lm", "Lo" };
    if (ch < 0x80) return (ch >= '0' && ch <= '9') || ((ch | 32) >= 'a' && (ch | 32) <= 'z');
    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
    {
        UnicodeCategoryRange *ranges;
        size_t n;
        if (unicode_get_category_part(parts[i], &ranges, &n) && category_has_code((int)ch, ranges, n)) return true;
    }
    return false;
}

/** The format is split into pieces: separator, token, separator... the first and the last one are
    separators, which can be empty. */
static size_t x30_split_format(Xslt30Run *r, const char *format, const char ***pieces)
{
    const char **all = (const char**)xml_xslt30_temp(r, (strlen(format) + 3) * sizeof(char*));
    size_t n = 0;
    bool is_token = false;
    const char *s = format, *from = format;
    for (;;)
    {
        const char *here = s;
        uint32_t ch = *s ? xml_xslt30_next_char(&s) : 0;
        if (ch && x30_is_alphanumeric(ch) == is_token) continue;
        char *piece = (char*)xml_xslt30_temp(r, (size_t)(here - from) + 1);
        memcpy(piece, from, (size_t)(here - from));
        all[n++] = piece;
        from = here;
        if (!ch) break;
        is_token = !is_token;
    }
    if (!(n & 1)) all[n++] = "";
    *pieces = all;
    return n;
}

/** The token as a picture of fn:format-integer. A decimal one must be like 001 (or 000, which the
    specification does not mention), anything else with a digit is 1. */
static const char *x30_number_picture(const char *token)
{
    uint32_t zero = 0, last = 0;
    bool digits = false, ok = true;
    for (const char *s = token; *s;)
    {
        uint32_t ch = xml_xslt30_next_char(&s), z = xp3_digit_zero(ch);
        digits = digits || z;
        if (!z || (zero && z != zero) || (*s && ch != z)) ok = false;
        zero = z;
        last = ch;
    }
    return digits && (!ok || last > zero + 1) ? "1" : token;
}

static char *x30_format_one(Xslt30Run *r, Xp3Dec d, const char *picture, bool ordinal)
{
    char *p = (char*)xml_xslt30_temp(r, strlen(picture) + 3), message[256];
    sprintf(p, "%s%s", picture, ordinal ? ";o" : "");
    Xp3FmtStatus status;
    char *s = xp3_format_integer(d, p, &status, message, sizeof(message));
    if (!s) XSLT30_FAIL(r, "XTDE0030", "%s", message);
    char *t = (char*)xml_xslt30_temp(r, strlen(s) + 1);
    strcpy(t, s);
    free(s);
    return t;
}

/** Format the number, with a separator between groups of size digits when size is not 0. */
static const char *x30_format_token(Xslt30Run *r, Xp3Dec d, const char *token, bool ordinal, const char *separator, size_t size)
{
    const char *picture = x30_number_picture(token);
    char *s = x30_format_one(r, d, picture, false);
    const char *all = ordinal ? x30_format_one(r, d, picture, true) : s;
    // Also a number that the sequence does not have, eg 0 in roman numbers, has digits.
    size_t digits = 0;
    for (const char *p = s; *p;) digits += xp3_digit_zero(xml_xslt30_next_char(&p)) != 0;
    if (!size || !digits) return all;
    char *out = (char*)xml_xslt30_temp(r, strlen(all) + digits * strlen(separator) + 1), *to = out;
    for (const char *p = s; *p;)
    {
        const char *from = p;
        bool is_digit = xp3_digit_zero(xml_xslt30_next_char(&p)) != 0;
        memcpy(to, from, (size_t)(p - from));
        to += p - from;
        if (is_digit && --digits && digits % size == 0) to = strcpy(to, separator) + strlen(separator);
    }
    // The ending of an ordinal number, eg th.
    if (!strncmp(all, s, strlen(s))) strcpy(to, all + strlen(s));
    return out;
}

static const char *x30_format_numbers(Xslt30Run *r, const Xslt30Instr *i, const Xslt30Numbers *v)
{
    const char **pieces;
    size_t n = x30_split_format(r, xml_xslt30_avt(r, i, "format", "1"), &pieces), tokens = n / 2;
    const char *letters = xml_xslt30_avt_word(r, i, "letter-value", "alphabetic");
    if (strcmp(letters, "alphabetic") && strcmp(letters, "traditional")) XSLT30_FAIL(r, "XTDE0030", "the letter-value \"%.100s\" is not alphabetic or traditional", letters);
    xml_xslt30_language(r, i);
    const char *word = xml_xslt30_avt_word(r, i, "ordinal", "");
    bool ordinal = *word && xml_xslt30_bool(word) != 0;
    const char *separator = xml_xslt30_avt(r, i, "grouping-separator", NULL), *size = xml_xslt30_avt_word(r, i, "grouping-size", NULL);
    int64_t group = 0;
    if (size)
    {
        Xp3Dec d;
        if (xp3_dec_parse(size, strlen(size), true, &d) != XP3_DEC_OK) XSLT30_FAIL(r, "XTDE0030", "the grouping-size \"%.100s\" is not an integer", size);
        if (!separator || d.neg || !xp3_dec_to_int64(d, &group)) group = 0;
    }

    const char **parts = (const char**)xml_xslt30_temp(r, (2 * v->n + 2) * sizeof(char*));
    size_t num = 0, len = 0;
    parts[num++] = pieces[0];
    for (size_t k = 0; k < v->n; k++)
    {
        size_t token = k < tokens ? k : tokens ? tokens - 1 : 0;
        if (k) parts[num++] = token ? pieces[2 * token] : ".";
        parts[num++] = x30_format_token(r, v->d[k], tokens ? pieces[2 * token + 1] : "1", ordinal, separator ? separator : "", (size_t)group);
    }
    // Without a token the only piece is both the prefix and the suffix.
    parts[num++] = pieces[n - 1];
    for (size_t k = 0; k < num; k++) len += strlen(parts[k]);
    char *out = (char*)xml_xslt30_temp(r, len + 1), *to = out;
    for (size_t k = 0; k < num; k++) to = strcpy(to, parts[k]) + strlen(parts[k]);
    return out;
}

void xml_xslt30_number(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xslt30Attr *value = xml_xslt30_attr(i, "value"), *select = xml_xslt30_attr(i, "select");
    Xslt30Numbers v;
    memset(&v, 0, sizeof(v));
    if (value)
    {
        Xp3Error error;
        const Xp3Value *given = xp3_value_atomize(r->ctx, xml_xslt30_eval(r, value->expr), &error);
        if (!given) xml_xslt30_rethrow(r, &error);
        for (size_t k = 0; k < xp3_value_size(given); k++)
        {
            Xp3Dec d;
            if (!xp3_value_rounded(r->ctx, given, k, &d) || d.neg) XSLT30_FAIL(r, "XTDE0980", "the value of xsl:number is not an integer from 0");
            x30_add_number(r, &v, d);
        }
    }
    else
    {
        XMQNode *node = r->d.focus.value ? xp3_value_node(r->d.focus.value, r->d.focus.index) : NULL;
        if (select)
        {
            const Xp3Value *s = xml_xslt30_eval(r, select->expr);
            node = xp3_value_size(s) == 1 ? xp3_value_node(s, 0) : NULL;
            if (!node) XSLT30_FAIL(r, "XTTE1000", "select of xsl:number does not give one node");
        }
        if (!node) XSLT30_FAIL(r, "XTTE0990", "xsl:number needs a context node");
        x30_node_numbers(r, i, node, &v);
    }
    r->c.at = i;
    x30_start_at(r, i, &v);
    xml_xslt30_add_text(r, o, x30_format_numbers(r, i, &v));
}

#endif // XML_XSLT30_NUMBER_MODULE
