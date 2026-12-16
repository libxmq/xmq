/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_MERGE_MODULE

/* xsl:merge (XSLT 3.0 section 15). All input sequences are read first. Each one is checked to be
   in order, and then all items are sorted together, which keeps those with the same keys in the
   order of the sources, their input sequences and the items. */

/** The current merge group and key. */
typedef struct Xslt30MergeGroup
{
    const char **names;        // Of the sources, NULL for one without a name.
    Xp3Value **items;          // Of every source,
    Xp3Value *all;             // and of all of them.
    const Xp3Value *key;
    size_t num_sources;
} Xslt30MergeGroup;

/** The items of all sources. */
typedef struct
{
    Xp3Value *items;
    size_t *sources;           // The number of the source of every item,
    const Xp3Value **keys;     // and its key values.
    size_t num_keys, cap;
} Xslt30MergeInput;

static size_t x30_count(const Xslt30Instr *i, Xslt30Op op)
{
    size_t n = 0;
    for (const Xslt30Instr *k = i->first; k; k = k->next) n += k->op == op;
    return n;
}

/** The value of an attribute that must be the same for the keys of all sources, NULL for none. */
static const char *x30_merge_attr(Xslt30Run *r, const Xslt30Instr *key, size_t n)
{
    static const char *names[] = { "lang", "order", "collation", "case-order", "data-type" };
    if (!xml_xslt30_attr(key, names[n])) return NULL;
    r->c.at = key;
    const char *s = n == 2 ? xml_xslt30_collation(r, key, "XTDE1035") : xml_xslt30_avt_word(r, key, names[n], "");
    return s ? s : "";
}

/** How the keys are ordered, which all sources must agree on. */
static Xp3SortKey *x30_merge_order(Xslt30Run *r, const Xslt30Instr *i, size_t num_keys)
{
    Xp3SortKey *keys = (Xp3SortKey*)xml_xslt30_temp(r, num_keys * sizeof(Xp3SortKey));
    const char **attrs = (const char**)xml_xslt30_temp(r, 5 * num_keys * sizeof(char*));
    for (const Xslt30Instr *s = i->first; s; s = s->next)
    {
        size_t n = 0;
        for (const Xslt30Instr *k = s->op == XSLT30_MERGE_SOURCE ? s->first : NULL; k; k = k->next)
        {
            if (k->op != XSLT30_MERGE_KEY) continue;
            for (size_t a = 0; a < 5; a++)
            {
                const char *given = x30_merge_attr(r, k, a), **first = &attrs[5 * n + a];
                if (s == i->first) *first = given;
                else if (!given != !*first || (given && strcmp(given, *first))) XSLT30_FAIL(r, "XTDE2210", "the sources of xsl:merge order key %zu in different ways", n + 1);
            }
            if (s == i->first) xml_xslt30_sort_key(r, k, &keys[n]);
            n++;
        }
    }
    r->c.at = i;
    return keys;
}

/** Sort the n keys, the values of number i begin at values[i * num_keys]. */
static const size_t *x30_merge_sort(Xslt30Run *r, const Xp3SortKey *keys, size_t num_keys, const Xp3Value *const *values, size_t n, bool *same, const char *code)
{
    size_t *order = (size_t*)xml_xslt30_temp(r, (n + 1) * sizeof(size_t));
    Xp3Error error;
    if (!xp3_sort_values(r->ctx, keys, num_keys, values, n, order, same, &error))
    {
        if (!strcmp(error.code, "XPTY0004")) snprintf(error.code, sizeof(error.code), "%s", code);
        xml_xslt30_rethrow(r, &error);
    }
    return order;
}

/** Add one input sequence of the source. */
static void x30_merge_add(Xslt30Run *r, const Xslt30Instr *source, size_t number, const Xp3SortKey *keys, const Xp3Value *v, Xslt30MergeInput *in)
{
    size_t n = xp3_value_size(v), num = in->num_keys, before = xp3_value_size(in->items);
    const Xslt30Attr *streamable = xml_xslt30_attr(source, "streamable"), *sort = xml_xslt30_attr(source, "sort-before-merge");
    if (streamable && streamable->word == 1)
    {
        // The items are copied with their ancestors.
        Xp3Value *copies = xml_xslt30_new_value(r);
        r->d.copy_accumulators = r->has_accumulators;
        for (size_t k = 0; k < n; k++)
        {
            const XMQNode *node = xp3_value_node(v, k);
            if (node) xp3_value_add_node(r->ctx, copies, xml_xslt30_snapshot(r, node));
            else xp3_value_add_item(r->ctx, copies, v, k);
        }
        r->d.copy_accumulators = false;
        v = copies;
    }
    const Xp3Value **values = (const Xp3Value**)xml_xslt30_temp(r, (n * num + 1) * sizeof(Xp3Value*));
    for (size_t k = 0; k < n; k++)
    {
        Xp3ContextItem focus = { v, k, 1, 1 };
        r->d.focus = focus;
        size_t x = 0;
        for (const Xslt30Instr *key = source->first; key; key = key->next)
        {
            if (key->op == XSLT30_MERGE_KEY) values[k * num + x++] = xml_xslt30_sort_value(r, key, v, k);
        }
    }
    r->c.at = source;
    const size_t *order = x30_merge_sort(r, keys, num, values, n, NULL, "XTTE2230");
    if (before + n > in->cap)
    {
        size_t cap = 2 * in->cap > before + n ? 2 * in->cap : before + n;
        size_t *sources = (size_t*)xml_xslt30_temp(r, cap * sizeof(size_t));
        const Xp3Value **all = (const Xp3Value**)xml_xslt30_temp(r, cap * num * sizeof(Xp3Value*));
        if (before)
        {
            memcpy(sources, in->sources, before * sizeof(size_t));
            memcpy(all, in->keys, before * num * sizeof(Xp3Value*));
        }
        in->sources = sources;
        in->keys = all;
        in->cap = cap;
    }
    for (size_t k = 0; k < n; k++)
    {
        size_t from = order[k];
        if (from != k && !(sort && sort->word == 1)) XSLT30_FAIL(r, "XTDE2220", "the items of xsl:merge-source are not in the order of their keys");
        xp3_value_add_item(r->ctx, in->items, v, from);
        in->sources[before + k] = number;
        memcpy(&in->keys[(before + k) * num], &values[from * num], num * sizeof(Xp3Value*));
    }
}

/** Add the input sequences of the source, one for every item of for-each-item or for-each-source. */
static void x30_merge_source(Xslt30Run *r, const Xslt30Instr *source, size_t number, const Xp3SortKey *keys, Xslt30MergeInput *in)
{
    const Xslt30Attr *item = xml_xslt30_attr(source, "for-each-item"), *uri = xml_xslt30_attr(source, "for-each-source");
    const Xp3Expr *select = xml_xslt30_attr(source, "select")->expr;
    Xslt30State before = r->d;
    r->c.at = source;
    if (!item && !uri)
    {
        x30_merge_add(r, source, number, keys, xml_xslt30_eval(r, select), in);
        r->d = before;
        return;
    }
    const Xp3Value *anchors = xml_xslt30_eval(r, (item ? item : uri)->expr);
    if (uri)
    {
        Xp3Error error;
        const Xp3Value *uris = xml_xslt30_strings(r, anchors, true, "value of for-each-source");
        Xp3Value *documents = xml_xslt30_new_value(r);
        for (size_t k = 0; k < xp3_value_size(uris); k++)
        {
            char *s = xp3_value_string(r->ctx, uris, k, &error);
            if (!s) xml_xslt30_rethrow(r, &error);
            const char *href = xml_xslt30_strdup(&r->c, s);
            free(s);
            xp3_value_add_node(r->ctx, documents, xml_xslt30_read_source(r, source, href));
        }
        anchors = documents;
    }
    size_t n = xp3_value_size(anchors);
    for (size_t k = 0; k < n; k++)
    {
        Xp3ContextItem focus = { anchors, k, k + 1, n };
        r->d.focus = focus;
        r->c.at = source;
        x30_merge_add(r, source, number, keys, xml_xslt30_eval(r, select), in);
    }
    r->d = before;
}

void xml_xslt30_merge(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    Xslt30State before = r->d;
    if (o->parent) xml_xslt30_enter(r);
    r->d.rule = NULL;
    Xslt30MergeInput in;
    memset(&in, 0, sizeof(in));
    in.items = xml_xslt30_new_value(r);
    in.num_keys = x30_count(i->first, XSLT30_MERGE_KEY);
    const Xp3SortKey *keys = x30_merge_order(r, i, in.num_keys);
    size_t num_sources = x30_count(i, XSLT30_MERGE_SOURCE), number = 0;
    const char **names = (const char**)xml_xslt30_temp(r, num_sources * sizeof(char*));
    const Xslt30Instr *action = NULL;
    bool is_streamed = false;
    for (const Xslt30Instr *s = i->first; s; s = s->next)
    {
        if (s->op == XSLT30_MERGE_ACTION) action = s;
        if (s->op != XSLT30_MERGE_SOURCE) continue;
        const Xslt30Attr *name = xml_xslt30_attr(s, "name"), *streamable = xml_xslt30_attr(s, "streamable");
        names[number] = name ? name->text : NULL;
        is_streamed = is_streamed || (streamable && streamable->word == 1);
        x30_merge_source(r, s, number++, keys, &in);
    }
    r->c.at = i;
    size_t n = xp3_value_size(in.items), num_groups = 0;
    bool *same = (bool*)xml_xslt30_temp(r, (n + 1) * sizeof(bool));
    const size_t *order = x30_merge_sort(r, keys, in.num_keys, in.keys, n, same, "XTTE2230");
    for (size_t k = 0; k < n; k++) num_groups += !same[k];

    for (size_t k = 0, group = 1, end; k < n; k = end, group++)
    {
        if (o->parent) xml_xslt30_enter(r);
        Xslt30MergeGroup g;
        g.num_sources = num_sources;
        g.names = names;
        g.all = xml_xslt30_new_value(r);
        g.items = (Xp3Value**)xml_xslt30_temp(r, num_sources * sizeof(Xp3Value*));
        for (size_t s = 0; s < num_sources; s++) g.items[s] = xml_xslt30_new_value(r);
        for (end = k; end < n && (end == k || same[end]); end++)
        {
            xp3_value_add_item(r->ctx, g.all, in.items, order[end]);
            xp3_value_add_item(r->ctx, g.items[in.sources[order[end]]], in.items, order[end]);
        }
        Xp3Value *key = xml_xslt30_new_value(r);
        for (size_t x = 0; x < in.num_keys; x++)
        {
            const Xp3Value *one = xml_xslt30_key_value(r, in.keys[order[k] * in.num_keys + x]);
            for (size_t y = 0; y < xp3_value_size(one); y++) xp3_value_add_item(r->ctx, key, one, y);
        }
        g.key = key;
        r->d.merge = &g;
        Xp3ContextItem focus = { g.all, 0, group, is_streamed ? 0 : num_groups };
        r->d.focus = focus;
        xml_xslt30_sequence(r, action->first, o);
        if (o->parent) xml_xslt30_leave(r, NULL);
    }
    r->d = before;
    if (o->parent) xml_xslt30_leave(r, NULL);
}

const Xp3Value *xml_xslt30_merge_group(Xslt30Run *r, const Xp3Value *name)
{
    const Xslt30MergeGroup *g = r->d.merge;
    if (!g) XSLT30_FAIL(r, "XTDE3480", "current-merge-group() is called outside of xsl:merge-action");
    if (!name) return g->all;
    const char *s = xml_xslt30_join(r, name, "");
    for (size_t i = 0; i < g->num_sources; i++) if (g->names[i] && !strcmp(g->names[i], s)) return g->items[i];
    XSLT30_FAIL(r, "XTDE3490", "there is no xsl:merge-source with the name \"%.200s\"", s);
    return NULL;
}

const Xp3Value *xml_xslt30_merge_key(Xslt30Run *r)
{
    if (!r->d.merge) XSLT30_FAIL(r, "XTDE3510", "current-merge-key() is called outside of xsl:merge-action");
    return r->d.merge->key;
}

#endif // XML_XSLT30_MERGE_MODULE
