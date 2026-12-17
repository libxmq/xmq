/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_ACCUMULATOR_MODULE

/* Accumulators (XSLT 3.0 section 18.2). The first time that an accumulator is used for a tree,
   its rules run for all nodes of the tree and the value before and after every node is kept. */

const Xslt30Attr xml_xslt30_no_accumulators = { "use-accumulators", { NULL, NULL }, XSLT30_V_ACCUMULATORS, "", 0, NULL, NULL, 0, NULL, 0, NULL, NULL };

// Tables of nodes ////////////////////////////////////////////////////////////////////////

static size_t x30_table_place(const Xslt30Table *t, const void *key)
{
    size_t i = (size_t)(((uint64_t)(uintptr_t)key >> 4) * 0x9E3779B97F4A7C15ULL >> 20) & (t->size - 1);
    while (t->keys[i] && t->keys[i] != key) i = (i + 1) & (t->size - 1);
    return i;
}

const void *xml_xslt30_table_find(const Xslt30Table *t, const void *key)
{
    return t->n ? t->values[x30_table_place(t, key)] : NULL;
}

void xml_xslt30_table_set(Xslt30Run *r, Xslt30Table *t, const void *key, const void *value)
{
    if (2 * t->n >= t->size)
    {
        Xslt30Table more;
        more.n = t->n;
        more.size = t->size ? 2 * t->size : 64;
        more.keys = (const void**)xml_xslt30_alloc(&r->c, more.size * sizeof(void*));
        more.values = (const void**)xml_xslt30_alloc(&r->c, more.size * sizeof(void*));
        for (size_t i = 0; i < t->size; i++)
        {
            if (!t->keys[i]) continue;
            size_t k = x30_table_place(&more, t->keys[i]);
            more.keys[k] = t->keys[i];
            more.values[k] = t->values[i];
        }
        *t = more;
    }
    size_t i = x30_table_place(t, key);
    if (!t->keys[i]) t->n++;
    t->keys[i] = key;
    t->values[i] = value;
}

// The values /////////////////////////////////////////////////////////////////////////////

/** The values of an accumulator for the nodes of a tree. */
typedef struct Xslt30Accumulation
{
    const Xslt30Component *accumulator;
    const Xp3Value **before, **after;   // By the number of the node, NULL when not known.
    const Xslt30Error *error;           // What stopped the rules, the nodes after it have no values.
    struct Xslt30Accumulation *next;
} Xslt30Accumulation;

typedef struct Xslt30AccumulatorTree
{
    const XMQNode *root;
    Xslt30Table numbers;                // The number of a node, from 1 in document order.
    Xslt30Accumulation *first;
} Xslt30AccumulatorTree;

static const XMQNode *x30_child(const XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_ELEMENT || k == XML_DOM_DOCUMENT ? xml_node_first_child(n) : NULL;
}

static Xslt30AccumulatorTree *x30_tree(Xslt30Run *r, const XMQNode *root)
{
    Xslt30AccumulatorTree *t = (Xslt30AccumulatorTree*)xml_xslt30_table_find(&r->trees, root);
    if (t) return t;
    t = (Xslt30AccumulatorTree*)xml_xslt30_alloc(&r->c, sizeof(Xslt30AccumulatorTree));
    t->root = root;
    for (const XMQNode *n = root; n;)
    {
        xml_xslt30_table_set(r, &t->numbers, n, (const void*)(uintptr_t)(t->numbers.n + 1));
        const XMQNode *next = x30_child(n);
        while (!next && n != root)
        {
            next = xml_node_next(n);
            if (!next) n = xml_node_parent(n);
        }
        n = next;
    }
    xml_xslt30_table_set(r, &r->trees, root, t);
    return t;
}

/** The value of the expression or the content for the node, for as long as the run lives. */
static const Xp3Value *x30_accumulate(Xslt30Run *r, const Xslt30Accumulation *a, const Xslt30Instr *rule, const Xp3Value *value)
{
    const Xslt30Instr *decl = a->accumulator->decl;
    size_t depth = r->d.depth;
    r->c.at = rule ? rule : decl;
    xml_xslt30_new_frame(r, a->accumulator);
    if (rule) r->d.slots[rule->slot] = value;
    const Xp3Value *v = rule ? xml_xslt30_select_or_content(r, rule) : xml_xslt30_eval(r, xml_xslt30_attr(decl, "initial-value")->expr);
    r->c.at = rule ? rule : decl;
    v = xml_xslt30_convert(r, v, xml_xslt30_attr(decl, "as"), "value of the accumulator", "XPTY0004");
    r->d.depth = depth;
    Xp3Error error;
    v = xp3_value_keep(r->ctx, v, &error);
    if (!v) xml_xslt30_rethrow(r, &error);
    return v;
}

/** The value after the visit of the node. The last of the rules that match gives it. */
static const Xp3Value *x30_visit(Xslt30Run *r, const Xslt30Accumulation *a, const Xslt30Instr *const *rules, size_t num_rules,
                                 const XMQNode *node, bool end, const Xp3Value *value)
{
    for (size_t i = num_rules; i-- > 0;)
    {
        const Xslt30Attr *phase = xml_xslt30_attr(rules[i], "phase");
        const Xp3Expr *pattern = xml_xslt30_attr(rules[i], "match")->expr;
        if ((phase && phase->word == 1) != end || xp3_pattern_excludes(pattern, (XMQNode*)node)) continue;
        xml_xslt30_enter(r);
        Xp3Value *one = xml_xslt30_new_value(r);
        xp3_value_add_node(r->ctx, one, (XMQNode*)node);
        Xp3ContextItem focus = { one, 0, 1, 1 };
        r->d.focus = focus;
        bool matches = xml_xslt30_matches(r, pattern, 0, xp3_pattern_size(pattern), rules[i]);
        if (matches) value = x30_accumulate(r, a, rules[i], value);
        xml_xslt30_leave(r, NULL);
        if (matches) break;
    }
    return value;
}

static void x30_visit_all(Xslt30Run *r, const Xslt30AccumulatorTree *t, Xslt30Accumulation *a)
{
    size_t num = 0;
    for (const Xslt30Instr *k = a->accumulator->decl->first; k; k = k->next) num += k->op == XSLT30_ACCUMULATOR_RULE;
    const Xslt30Instr **rules = (const Xslt30Instr**)xml_xslt30_temp(r, (num + 1) * sizeof(Xslt30Instr*));
    num = 0;
    for (const Xslt30Instr *k = a->accumulator->decl->first; k; k = k->next) if (k->op == XSLT30_ACCUMULATOR_RULE) rules[num++] = k;

    Xp3Value *root = xml_xslt30_new_value(r);
    xp3_value_add_node(r->ctx, root, (XMQNode*)t->root);
    Xp3ContextItem focus = { root, 0, 1, 1 };
    r->d.focus = focus;
    const Xp3Value *value = x30_accumulate(r, a, NULL, NULL);
    for (const XMQNode *n = t->root; n;)
    {
        value = x30_visit(r, a, rules, num, n, false, value);
        a->before[(size_t)(uintptr_t)xml_xslt30_table_find(&t->numbers, n)] = value;
        const XMQNode *next = x30_child(n);
        while (!next)
        {
            value = x30_visit(r, a, rules, num, n, true, value);
            a->after[(size_t)(uintptr_t)xml_xslt30_table_find(&t->numbers, n)] = value;
            if (n == t->root) break;
            next = xml_node_next(n);
            if (!next) n = xml_node_parent(n);
        }
        n = next;
    }
}

static Xslt30Accumulation *x30_accumulation(Xslt30Run *r, Xslt30AccumulatorTree *t, const Xslt30Component *accumulator)
{
    for (Xslt30Accumulation *a = t->first; a; a = a->next) if (a->accumulator == accumulator) return a;
    Xslt30Accumulation *a = (Xslt30Accumulation*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Accumulation));
    a->accumulator = accumulator;
    a->before = (const Xp3Value**)xml_xslt30_alloc(&r->c, (t->numbers.n + 1) * sizeof(Xp3Value*));
    a->after = (const Xp3Value**)xml_xslt30_alloc(&r->c, (t->numbers.n + 1) * sizeof(Xp3Value*));
    a->next = t->first;
    t->first = a;
    Xslt30Error *failed = (Xslt30Error*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Error));
    Xslt30Saved saved;
    xml_xslt30_save(r, &saved);
    if (setjmp(r->c.jump) == 0)
    {
        xml_xslt30_enter(r);
        r->d.rule = NULL;
        r->d.tunnel = NULL;
        r->d.iteration = NULL;
        r->d.no_output_uri = true;
        xml_xslt30_no_group(r);
        x30_visit_all(r, t, a);
        xml_xslt30_leave(r, NULL);
    }
    else
    {
        *failed = *r->c.error;
        a->error = failed;
        memset(r->c.error, 0, sizeof(*r->c.error));
        memset(&r->inner, 0, sizeof(r->inner));
    }
    xml_xslt30_restore(r, &saved);
    return a;
}

static bool x30_is_applicable(const Xslt30Attr *use, Xslt30Name name)
{
    for (size_t i = 0; i < use->num_names; i++)
    {
        if (!strcmp(use->names[i].local, "#all") || xml_xslt30_same_name(use->names[i], name)) return true;
    }
    return false;
}

const Xp3Value *xml_xslt30_accumulator(Xslt30Run *r, const Xp3Value *name, bool after, const Xp3ContextItem *context)
{
    const char *function = after ? "accumulator-after" : "accumulator-before";
    Xslt30Name which = xml_xslt30_called_name(r, name, "XTDE3340");
    const Xslt30Package *package = r->c.static_st && r->c.static_st->package ? r->c.static_st->package : r->s->top;
    const Xslt30Component *k = r->s->first;
    while (k && (k->kind != XSLT30_C_ACCUMULATOR || k->overridden || k->package != package || !xml_xslt30_same_name(k->name, which))) k = k->next;
    if (!k) XSLT30_FAIL(r, "XTDE3340", "there is no accumulator %s", which.local);
    if (!context->value) XSLT30_FAIL(r, "XTDE3350", "%s() is called without a context item", function);
    const XMQNode *node = xp3_value_node(context->value, context->index);
    XmlNodeKind kind = node ? xml_node_kind(node) : XML_DOM_ATTRIBUTE;
    if (kind == XML_DOM_ATTRIBUTE || kind == XML_DOM_NAMESPACE) XSLT30_FAIL(r, "XTTE3360", "the context item of %s() is not a node that has accumulators", function);
    for (const void *from; (from = xml_xslt30_table_find(&r->copied, node)) != NULL;) node = (const XMQNode*)from;
    const XMQNode *root = node;
    while (xml_node_parent(root)) root = xml_node_parent(root);
    const Xslt30Attr *use = (const Xslt30Attr*)xml_xslt30_table_find(&r->applicable, root);
    if (use && !x30_is_applicable(use, which)) XSLT30_FAIL(r, "XTDE3362", "the accumulator %s is not used for the document", which.local);

    Xslt30AccumulatorTree *t = x30_tree(r, root);
    const Xslt30Accumulation *a = x30_accumulation(r, t, k);
    size_t number = (size_t)(uintptr_t)xml_xslt30_table_find(&t->numbers, node);
    const Xp3Value *v = after ? a->after[number] : a->before[number];
    // One that depends on itself has no values, also not for the nodes before it is seen.
    bool circular = a->error && !strcmp(a->error->code, "XTDE3400");
    if (v && !circular) return v;
    if (!a->error) XSLT30_FAIL(r, "XTDE3400", "the accumulator %s needs its own value", which.local);
    *r->c.error = *a->error;
    longjmp(r->c.jump, 1);
}

#endif // XML_XSLT30_ACCUMULATOR_MODULE
