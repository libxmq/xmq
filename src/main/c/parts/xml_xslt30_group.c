/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#include"xml_xpath31_regex.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_GROUP_MODULE

/* The instructions and the function that find items by a value or a pattern: xsl:for-each-group
   (XSLT 3.0 section 14), xsl:analyze-string (17) and fn:key (20.2). */

const Xp3Value *xml_xslt30_key_value(Xslt30Run *r, const Xp3Value *from)
{
    Xp3Error error;
    const Xp3Value *v = xp3_value_atomize(r->ctx, from, &error);
    if (!v) xml_xslt30_rethrow(r, &error);
    size_t n = xp3_value_size(v), untyped = 0;
    for (size_t i = 0; i < n; i++) untyped += !strcmp(xp3_value_type(v, i), "xs:untypedAtomic");
    if (!untyped) return v;
    Xp3Value *out = xml_xslt30_new_value(r);
    for (size_t i = 0; i < n; i++)
    {
        if (strcmp(xp3_value_type(v, i), "xs:untypedAtomic"))
        {
            xp3_value_add_item(r->ctx, out, v, i);
            continue;
        }
        char *s = xp3_value_string(r->ctx, v, i, &error);
        if (!s) xml_xslt30_rethrow(r, &error);
        xp3_value_add_string(r->ctx, out, s);
        free(s);
    }
    return out;
}

static size_t x30_find_key(Xslt30Run *r, Xp3KeyTable *t, const Xp3Value *key, size_t first, size_t n, bool add)
{
    Xp3Error error;
    size_t number;
    if (!xp3_keys_find(r->ctx, t, key, first, n, add, &number, &error)) xml_xslt30_rethrow(r, &error);
    return number;
}

static bool x30_is_yes(const Xslt30Instr *i, const char *name)
{
    const Xslt30Attr *a = xml_xslt30_attr(i, name);
    return a && a->word == 1;
}

// Groups /////////////////////////////////////////////////////////////////////////////////

/** The groups in the order of their first items. */
typedef struct
{
    Xp3Value **items;
    const Xp3Value **keys;
    size_t *last;         // The number of the last item added to the group, plus one.
    size_t n, cap;
} Xslt30Groups;

static void x30_new_group(Xslt30Run *r, Xslt30Groups *g)
{
    if (g->n == g->cap)
    {
        size_t cap = g->cap ? 2 * g->cap : 16;
        Xp3Value **items = (Xp3Value**)xml_xslt30_temp(r, cap * sizeof(Xp3Value*));
        const Xp3Value **keys = (const Xp3Value**)xml_xslt30_temp(r, cap * sizeof(Xp3Value*));
        size_t *last = (size_t*)xml_xslt30_temp(r, cap * sizeof(size_t));
        if (g->n)
        {
            memcpy(items, g->items, g->n * sizeof(Xp3Value*));
            memcpy(keys, g->keys, g->n * sizeof(Xp3Value*));
            memcpy(last, g->last, g->n * sizeof(size_t));
        }
        g->items = items;
        g->keys = keys;
        g->last = last;
        g->cap = cap;
    }
    g->items[g->n++] = xml_xslt30_new_value(r);
}

static void x30_group_add(Xslt30Run *r, Xslt30Groups *g, size_t group, const Xp3Value *v, size_t i)
{
    if (g->last[group] == i + 1) return;
    if (!xp3_value_add_item(r->ctx, g->items[group], v, i)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    g->last[group] = i + 1;
}

/** The groups of group-by and group-adjacent. */
static void x30_group_by_key(Xslt30Run *r, const Xslt30Instr *i, const Xp3Value *v, const Xp3Expr *expr, bool adjacent, Xslt30Groups *g)
{
    bool composite = x30_is_yes(i, "composite");
    Xp3Error error;
    Xp3KeyTable *table = xp3_keys_new(r->ctx, xml_xslt30_collation(r, i, "XTDE1110"), false, &error);
    if (!table) xml_xslt30_rethrow(r, &error);
    size_t n = xp3_value_size(v), previous = SIZE_MAX, num_keys = 0;
    for (size_t k = 0; k < n; k++)
    {
        Xp3ContextItem focus = { v, k, k + 1, n };
        r->d.focus = focus;
        const Xp3Value *key = xml_xslt30_key_value(r, xml_xslt30_eval(r, expr));
        size_t size = xp3_value_size(key);
        if (adjacent && !composite && size != 1) XSLT30_FAIL(r, "XTTE1100", "group-adjacent gives %zu values and not one for item %zu", size, k + 1);
        for (size_t x = 0; x < (composite ? 1 : size); x++)
        {
            size_t number = x30_find_key(r, table, key, x, composite ? size : 1, true);
            bool is_new = adjacent ? number != previous : number == num_keys;
            if (number == num_keys) num_keys++;
            previous = number;
            if (is_new)
            {
                x30_new_group(r, g);
                const Xp3Value *one = key;
                if (!composite && size > 1)
                {
                    Xp3Value *w = xml_xslt30_new_value(r);
                    xp3_value_add_item(r->ctx, w, key, x);
                    one = w;
                }
                g->keys[g->n - 1] = one;
            }
            x30_group_add(r, g, adjacent ? g->n - 1 : number, v, k);
        }
    }
}

/** The groups of group-starting-with and group-ending-with. */
static void x30_group_by_pattern(Xslt30Run *r, const Xslt30Instr *i, const Xp3Value *v, const Xp3Expr *pattern, bool ending, Xslt30Groups *g)
{
    size_t n = xp3_value_size(v), alternatives = xp3_pattern_size(pattern);
    Xp3ContextItem current = r->current;
    bool is_new = true;
    r->d.no_output_uri = true;
    xml_xslt30_no_group(r);
    for (size_t k = 0; k < n; k++)
    {
        Xp3ContextItem focus = { v, k, k + 1, n };
        r->d.focus = focus;
        bool matches = (k > 0 || ending) && xml_xslt30_matches(r, pattern, 0, alternatives, i);
        if (is_new || (matches && !ending)) x30_new_group(r, g);
        x30_group_add(r, g, g->n - 1, v, k);
        is_new = ending && matches;
    }
    r->current = current;
}

void xml_xslt30_for_each_group(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    if (o->parent) xml_xslt30_enter(r);
    const Xp3Value *v = xml_xslt30_eval(r, xml_xslt30_attr(i, "select")->expr);
    const Xslt30Attr *by = xml_xslt30_attr(i, "group-by"), *adjacent = xml_xslt30_attr(i, "group-adjacent");
    const Xslt30Attr *starting = xml_xslt30_attr(i, "group-starting-with"), *ending = xml_xslt30_attr(i, "group-ending-with");
    Xslt30State before = r->d;
    Xslt30Groups g;
    memset(&g, 0, sizeof(g));
    if (by || adjacent) x30_group_by_key(r, i, v, (by ? by : adjacent)->expr, !by, &g);
    else x30_group_by_pattern(r, i, v, (starting ? starting : ending)->expr, !starting, &g);
    r->d = before;
    r->c.at = i;

    Xp3Value *initial = xml_xslt30_new_value(r);
    for (size_t k = 0; k < g.n; k++) xp3_value_add_item(r->ctx, initial, g.items[k], 0);
    const size_t *order = xml_xslt30_sort_order(r, i, initial, (const Xp3Value *const *)g.items, g.keys);
    r->d.rule = NULL;
    for (size_t k = 0; k < g.n; k++)
    {
        size_t group = order ? order[k] : k;
        Xp3ContextItem focus = { initial, group, k + 1, g.n };
        r->d.focus = focus;
        r->d.group = g.items[group];
        r->d.group_key = g.keys[group];
        if (o->parent) xml_xslt30_enter(r);
        xml_xslt30_sequence(r, i->first, o);
        if (o->parent) xml_xslt30_leave(r, NULL);
    }
    r->d = before;
    if (o->parent) xml_xslt30_leave(r, NULL);
}

// Regular expressions ////////////////////////////////////////////////////////////////////

const Xp3Value *xml_xslt30_strings(Xslt30Run *r, const Xp3Value *v, bool many, const char *what)
{
    const Xp3Expr **type = many ? &r->strings_type : &r->string_type;
    if (!*type)
    {
        Xslt30Static *st = (Xslt30Static*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Static));
        static const XmlXPathNamespace xs = { "xs", "http://www.w3.org/2001/XMLSchema" };
        st->xpath.namespaces = &xs;
        st->xpath.num_namespaces = 1;
        *type = xml_xslt30_expr(&r->c, NULL, st, many ? "xs:string*" : "xs:string?", true);
    }
    Xp3Error error;
    v = xp3_value_convert(r->ctx, v, *type, what, &error);
    if (!v) xml_xslt30_rethrow(r, &error);
    return v;
}

/** The parts of the string, those that match have the number of their groups in groups. */
typedef struct
{
    Xp3Value *strings;
    const Xp3Value **groups;  // NULL for a part that does not match.
    size_t n, cap;
} Xslt30Substrings;

static void x30_add_part(Xslt30Run *r, Xslt30Substrings *p, const char *s, size_t n, const Xp3Value *groups)
{
    char *t = (char*)xml_xslt30_temp(r, n + 1);
    memcpy(t, s, n);
    xp3_value_add_string(r->ctx, p->strings, t);
    if (p->n == p->cap)
    {
        size_t cap = p->cap ? 2 * p->cap : 16;
        const Xp3Value **all = (const Xp3Value**)xml_xslt30_temp(r, cap * sizeof(Xp3Value*));
        if (p->n) memcpy(all, p->groups, p->n * sizeof(Xp3Value*));
        p->groups = all;
        p->cap = cap;
    }
    p->groups[p->n++] = groups;
}

void xml_xslt30_analyze_string(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    if (o->parent) xml_xslt30_enter(r);
    const char *s = xml_xslt30_join(r, xml_xslt30_strings(r, xml_xslt30_eval(r, xml_xslt30_attr(i, "select")->expr), false, "value of select"), "");
    r->c.at = i;
    const char *pattern = xml_xslt30_avt(r, i, "regex", ""), *flags = xml_xslt30_avt(r, i, "flags", "");
    Xp3Error error;
    Xp3Regex *re = xp3_ctx_regex(r->ctx, pattern, flags, &error);
    if (!re)
    {
        if (!strcmp(error.code, "FORX0002")) snprintf(error.code, sizeof(error.code), "XTDE1140");
        if (!strcmp(error.code, "FORX0001")) snprintf(error.code, sizeof(error.code), "XTDE1145");
        xml_xslt30_rethrow(r, &error);
    }

    // All parts first, for last().
    Xslt30Substrings parts;
    memset(&parts, 0, sizeof(parts));
    parts.strings = xml_xslt30_new_value(r);
    size_t num = xp3_regex_num_groups(re), len = strlen(s), pos = 0, rest = 0;
    long *groups = (long*)xml_xslt30_temp(r, 2 * (num + 1) * sizeof(long));
    for (;;)
    {
        Xp3RegexStatus status = XP3_RE_OK;
        int found = xp3_regex_search(re, s, len, pos, groups, &status);
        if (found < 0) XSLT30_FAIL(r, "XPDY0130", "the regular expression \"%.200s\" takes too many steps", pattern);
        if (!found) break;
        size_t from = (size_t)groups[0], to = (size_t)groups[1];
        if (from > rest) x30_add_part(r, &parts, s + rest, from - rest, NULL);
        Xp3Value *captured = xml_xslt30_new_value(r);
        for (size_t k = 0; k <= num; k++)
        {
            size_t n = groups[2 * k] < 0 ? 0 : (size_t)(groups[2 * k + 1] - groups[2 * k]);
            char *t = (char*)xml_xslt30_temp(r, n + 1);
            if (n) memcpy(t, s + groups[2 * k], n);
            xp3_value_add_string(r->ctx, captured, t);
        }
        x30_add_part(r, &parts, s + from, to - from, captured);
        rest = pos = to;
        if (to > from) continue;
        // After an empty match the next character does not match.
        if (to == len) break;
        pos++;
        while (pos < len && ((unsigned char)s[pos] & 0xc0) == 0x80) pos++;
    }
    if (rest < len) x30_add_part(r, &parts, s + rest, len - rest, NULL);

    const Xslt30Instr *matching = NULL, *other = NULL;
    for (const Xslt30Instr *k = i->first; k; k = k->next)
    {
        if (k->op == XSLT30_MATCHING_SUBSTRING) matching = k;
        if (k->op == XSLT30_NON_MATCHING_SUBSTRING) other = k;
    }
    Xslt30State before = r->d;
    r->d.rule = NULL;
    for (size_t k = 0; k < parts.n; k++)
    {
        const Xslt30Instr *run = parts.groups[k] ? matching : other;
        if (!run) continue;
        Xp3ContextItem focus = { parts.strings, k, k + 1, parts.n };
        r->d.focus = focus;
        r->d.captured = parts.groups[k];
        if (o->parent) xml_xslt30_enter(r);
        xml_xslt30_sequence(r, run->first, o);
        if (o->parent) xml_xslt30_leave(r, NULL);
    }
    r->d = before;
    if (o->parent) xml_xslt30_leave(r, NULL);
}

// Keys ///////////////////////////////////////////////////////////////////////////////////

/** The nodes of a document that have the same key value, in document order. */
typedef struct
{
    XMQNode **nodes;
    size_t n, cap;
} Xslt30KeyNodes;

/** The nodes of a document by the values of a key. It is made when the key is used for the first
    time, and lives as long as the transform. */
typedef struct Xslt30KeyIndex
{
    Xslt30Name name;
    const Xslt30Package *package;   // Keys are private to their package.
    const XMQNode *document;
    bool building, composite;
    Xp3KeyTable *table;
    Xslt30KeyNodes *values;   // By the number of the value in the table.
    size_t num_values, cap_values;
    struct Xslt30KeyIndex *next;
} Xslt30KeyIndex;

static void x30_index_add(Xslt30Run *r, Xslt30KeyIndex *x, size_t number, XMQNode *node)
{
    if (number >= x->cap_values)
    {
        size_t cap = x->cap_values ? 2 * x->cap_values : 16;
        Xslt30KeyNodes *values = (Xslt30KeyNodes*)xml_xslt30_alloc(&r->c, cap * sizeof(Xslt30KeyNodes));
        if (x->num_values) memcpy(values, x->values, x->num_values * sizeof(Xslt30KeyNodes));
        x->values = values;
        x->cap_values = cap;
    }
    if (number >= x->num_values) x->num_values = number + 1;
    Xslt30KeyNodes *v = &x->values[number];
    if (v->n && v->nodes[v->n - 1] == node) return;
    if (v->n == v->cap)
    {
        size_t cap = v->cap ? 2 * v->cap : 1;
        XMQNode **nodes = (XMQNode**)xml_xslt30_alloc(&r->c, cap * sizeof(XMQNode*));
        if (v->n) memcpy(nodes, v->nodes, v->n * sizeof(XMQNode*));
        v->nodes = nodes;
        v->cap = cap;
    }
    v->nodes[v->n++] = node;
}

/** NaN is not equal to NaN in a key that is not composite. */
static bool x30_is_nan(Xslt30Run *r, const Xp3Value *v, size_t i)
{
    const char *type = xp3_value_type(v, i);
    if (strcmp(type, "xs:double") && strcmp(type, "xs:float")) return false;
    char *s = xp3_value_string(r->ctx, v, i, NULL);
    bool is_nan = s && !strcmp(s, "NaN");
    free(s);
    return is_nan;
}

/** Add the node to the index for the xsl:key elements that match it. */
static void x30_index_node(Xslt30Run *r, Xslt30KeyIndex *x, XMQNode *node)
{
    for (const Xslt30Component *k = r->s->first; k; k = k->next)
    {
        if (k->kind != XSLT30_C_KEY || k->package != x->package || !xml_xslt30_same_name(k->name, x->name)) continue;
        const Xp3Expr *pattern = xml_xslt30_attr(k->decl, "match")->expr;
        if (xp3_pattern_excludes(pattern, node)) continue;
        xml_xslt30_enter(r);
        Xp3Value *one = xml_xslt30_new_value(r);
        xp3_value_add_node(r->ctx, one, node);
        Xp3ContextItem focus = { one, 0, 1, 1 };
        r->d.focus = focus;
        if (xml_xslt30_matches(r, pattern, 0, xp3_pattern_size(pattern), k->decl))
        {
            size_t depth = r->d.depth;
            r->c.at = k->decl;
            xml_xslt30_new_frame(r, k);
            const Xslt30Attr *use = xml_xslt30_attr(k->decl, "use");
            const Xp3Value *v = xml_xslt30_key_value(r, use ? xml_xslt30_eval(r, use->expr) : xml_xslt30_content(r, k->decl));
            size_t n = xp3_value_size(v);
            if (x->composite) x30_index_add(r, x, x30_find_key(r, x->table, v, 0, n, true), node);
            else
            {
                for (size_t i = 0; i < n; i++) if (!x30_is_nan(r, v, i)) x30_index_add(r, x, x30_find_key(r, x->table, v, i, 1, true), node);
            }
            r->d.depth = depth;
        }
        xml_xslt30_leave(r, NULL);
    }
}

static Xslt30KeyIndex *x30_index(Xslt30Run *r, Xslt30Name name, XMQNode *document)
{
    const Xslt30Package *package = r->c.static_st && r->c.static_st->package ? r->c.static_st->package : r->s->top;
    for (Xslt30KeyIndex **p = &r->indexes; *p; p = &(*p)->next)
    {
        Xslt30KeyIndex *x = *p;
        if (x->document != document || x->package != package || !xml_xslt30_same_name(x->name, name)) continue;
        if (x->building) XSLT30_FAIL(r, "XTDE0640", "the key %s needs its own value", name.local);
        return x;
    }
    const Xslt30Component *k = r->s->first;
    while (k && (k->kind != XSLT30_C_KEY || k->package != package || !xml_xslt30_same_name(k->name, name))) k = k->next;
    if (!k) XSLT30_FAIL(r, "XTDE1260", "there is no key %s", name.local);

    Xslt30KeyIndex *x = (Xslt30KeyIndex*)xml_xslt30_alloc(&r->c, sizeof(Xslt30KeyIndex));
    x->name = k->name;
    x->package = package;
    x->document = document;
    x->building = true;
    x->composite = x30_is_yes(k->decl, "composite");
    Xp3Error error;
    x->table = xp3_keys_new(r->ctx, xml_xslt30_collation(r, k->decl, "XTDE1035"), true, &error);
    if (!x->table) xml_xslt30_rethrow(r, &error);
    x->next = r->indexes;
    r->indexes = x;

    Xslt30State before = r->d;
    Xp3ContextItem current = r->current;
    const Xslt30Instr *at = r->c.at;
    r->d.rule = NULL;
    r->d.tunnel = NULL;
    r->d.no_output_uri = true;
    xml_xslt30_no_group(r);
    for (XMQNode *n = document; n;)
    {
        x30_index_node(r, x, n);
        bool is_element = xml_node_kind(n) == XML_DOM_ELEMENT;
        for (XMQAttr *a = is_element ? xml_node_first_attr(n) : NULL; a; a = xml_attr_next(a)) x30_index_node(r, x, xml_attr_node(a));
        XMQNode *next = is_element || n == document ? xml_node_first_child(n) : NULL;
        while (!next && n && n != document)
        {
            next = xml_node_next(n);
            if (!next) n = xml_node_parent(n);
        }
        n = next;
    }
    r->d = before;
    r->current = current;
    r->c.at = at;
    x->building = false;
    return x;
}

Xslt30Name xml_xslt30_called_name(Xslt30Run *r, const Xp3Value *v, const char *code)
{
    Xp3Error error;
    char *s = xp3_value_string(r->ctx, v, 0, &error);
    if (!s) xml_xslt30_rethrow(r, &error);
    // The calls in a row mostly have the same name.
    if (!r->name_text || r->name_st != r->c.static_st || strcmp(r->name_text, s))
    {
        r->name_text = NULL;
        const char *text = xml_xslt30_strdup(&r->c, s);
        if (!xml_xslt30_runtime_name(&r->c, text, NULL, code, &r->name, &error))
        {
            free(s);
            xml_xslt30_rethrow(r, &error);
        }
        r->name_text = text;
        r->name_st = r->c.static_st;
    }
    free(s);
    return r->name;
}

const Xp3Value *xml_xslt30_key(Xslt30Run *r, const Xp3Value *name, const Xp3Value *value, const XMQNode *node, bool has_top)
{
    Xp3Error error;
    Xslt30Name key = xml_xslt30_called_name(r, name, "XTDE1260");
    XMQNode *document = (XMQNode*)node;
    while (document && xml_node_parent(document)) document = xml_node_parent(document);
    if (!document || xml_node_kind(document) != XML_DOM_DOCUMENT) XSLT30_FAIL(r, "XTDE1270", "key() needs a node in a document");
    const XMQNode *top = has_top && node != document ? node : NULL;

    Xslt30KeyIndex *x = x30_index(r, key, document);
    const Xp3Value *v = xml_xslt30_key_value(r, value);
    size_t n = x->composite ? 1 : xp3_value_size(v), found = 0;
    Xp3Value *out = xml_xslt30_new_value(r);
    for (size_t i = 0; i < n; i++)
    {
        if (!x->composite && x30_is_nan(r, v, i)) continue;
        size_t number = x30_find_key(r, x->table, v, i, x->composite ? xp3_value_size(v) : 1, false);
        if (number == SIZE_MAX) continue;
        found++;
        const Xslt30KeyNodes *nodes = &x->values[number];
        for (size_t k = 0; k < nodes->n; k++)
        {
            const XMQNode *up = top ? nodes->nodes[k] : NULL;
            while (up && up != top) up = xml_node_parent(up);
            if (!top || up) xp3_value_add_node(r->ctx, out, nodes->nodes[k]);
        }
    }
    if (found < 2) return out;
    const Xp3Value *sorted = xp3_value_in_order(r->ctx, out, &error);
    if (!sorted) xml_xslt30_rethrow(r, &error);
    return sorted;
}

#endif // XML_XSLT30_GROUP_MODULE
