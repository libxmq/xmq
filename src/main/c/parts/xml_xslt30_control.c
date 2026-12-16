/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_CONTROL_MODULE

#define X30_ERROR_NS "http://www.w3.org/2005/xqt-errors"

/* The instructions that decide what runs and what is kept: xsl:iterate (XSLT 3.0 section 8.2),
   xsl:try (8.3), xsl:where-populated, xsl:on-empty and xsl:on-non-empty (8.4), xsl:map (21.3)
   and xsl:source-document (18.1). */

// Iterate ////////////////////////////////////////////////////////////////////////////////

/** What xsl:break and xsl:next-iteration tell the xsl:iterate around them. They are last in its
    content, so nothing else runs after them. */
typedef struct Xslt30Iteration
{
    const Xslt30Arg *next;   // The new values of the parameters.
    bool is_broken;
} Xslt30Iteration;

/** The result of the attribute select or the content. */
static void x30_add_result(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xslt30Attr *select = xml_xslt30_attr(i, "select");
    if (select) xml_xslt30_add_value(r, o, xml_xslt30_eval(r, select->expr));
    else xml_xslt30_sequence(r, i->first, o);
}

void xml_xslt30_break(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    x30_add_result(r, i, o);
    r->d.iteration->is_broken = true;
}

void xml_xslt30_next_iteration(Xslt30Run *r, const Xslt30Instr *i)
{
    const Xslt30Arg *tunnel = NULL;
    r->d.iteration->next = xml_xslt30_args(r, i, &tunnel);
}

/** Give the parameters their new values, which must outlive the scope of the iteration. */
static void x30_next_params(Xslt30Run *r, const Xslt30Instr *i, const Xslt30Arg *args, bool has_scope)
{
    for (const Xslt30Instr *p = i->first; p && args; p = p->next)
    {
        if (p->op != XSLT30_PARAM) continue;
        const Xslt30Arg *a = args;
        while (a && !xml_xslt30_same_name(a->name, p->name)) a = a->next;
        if (!a) continue;
        char what[200];
        snprintf(what, sizeof(what), "value of the parameter %.150s", p->name.local);
        r->c.at = p;
        const Xp3Value *v = xml_xslt30_convert(r, a->value, xml_xslt30_attr(p, "as"), what, "XTTE0590");
        Xp3Error error;
        if (has_scope) v = xp3_value_outer(r->ctx, v, &error);
        if (!v) xml_xslt30_rethrow(r, &error);
        r->d.slots[p->slot] = v;
    }
}

void xml_xslt30_iterate(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    Xslt30State before = r->d;
    if (o->parent) xml_xslt30_enter(r);
    const Xp3Value *v = xml_xslt30_eval(r, xml_xslt30_attr(i, "select")->expr);
    xml_xslt30_bind_params(r, i, NULL);
    Xslt30Iteration state;
    memset(&state, 0, sizeof(state));
    r->d.iteration = &state;
    r->d.rule = NULL;
    size_t n = xp3_value_size(v);
    for (size_t k = 0; k < n && !state.is_broken; k++)
    {
        Xp3ContextItem focus = { v, k, k + 1, n };
        r->d.focus = focus;
        state.next = NULL;
        if (o->parent) xml_xslt30_enter(r);
        xml_xslt30_sequence(r, i->first, o);
        x30_next_params(r, i, state.next, o->parent != NULL);
        if (o->parent) xml_xslt30_leave(r, NULL);
    }
    const Xslt30Instr *completion = i->first;
    while (completion && completion->op != XSLT30_ON_COMPLETION) completion = completion->next;
    if (completion && !state.is_broken)
    {
        memset(&r->d.focus, 0, sizeof(r->d.focus));
        r->c.at = completion;
        x30_add_result(r, completion, o);
    }
    if (o->parent) xml_xslt30_leave(r, NULL);
    r->d = before;
}

// Try ////////////////////////////////////////////////////////////////////////////////////

/** The first xsl:catch for the code of the error, or NULL. */
static const Xslt30Instr *x30_find_catch(const Xslt30Instr *i, const char *uri, const char *local)
{
    if (!uri) uri = "";
    for (const Xslt30Instr *k = i->first; k; k = k->next)
    {
        if (k->op != XSLT30_CATCH) continue;
        const Xslt30Attr *a = xml_xslt30_attr(k, "errors");
        if (!a) return k;
        for (size_t n = 0; n < a->num_names; n++)
        {
            const char *u = a->names[n].uri ? a->names[n].uri : "", *l = a->names[n].local;
            if ((!strcmp(u, "*") || !strcmp(u, uri)) && (!strcmp(l, "*") || !strcmp(l, local))) return k;
        }
    }
    return NULL;
}

/** Give $err:code and the other variables of the xsl:catch their values. */
static void x30_bind_error(Xslt30Run *r, const Xslt30Instr *i, const Xslt30Error *e)
{
    const Xp3ErrorInfo *info = e->info;
    Xp3Value *v[6];
    for (size_t k = 0; k < 6; k++)
    {
        v[k] = xml_xslt30_new_value(r);
        r->d.slots[i->slot + k] = v[k];
    }
    if (info) xp3_value_add_qname(r->ctx, v[0], info->uri, info->prefix, info->local);
    else xp3_value_add_qname(r->ctx, v[0], X30_ERROR_NS, "err", e->code);
    const char *description = info ? info->description : e->message;
    if (description) xp3_value_add_string(r->ctx, v[1], description);
    if (info && info->value) r->d.slots[i->slot + 2] = info->value;
    if (e->uri[0]) xp3_value_add_string(r->ctx, v[3], e->uri);
    if (e->line > 0) xp3_value_add_integer(r->ctx, v[4], e->line);
}

/** Whether the error is one that xsl:try can catch. */
static bool x30_is_caught(const Xslt30Error *e)
{
    return !e->not_implemented && !e->is_global && strcmp(e->code, "XTDE0000");
}

void xml_xslt30_try(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    // The result is added to the content when there has been no error, so nothing is undone.
    Xslt30Out all = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
    all.is_final = o->is_final;
    Xslt30Result *results = r->results;
    Xslt30Saved saved;
    xml_xslt30_save(r, &saved);
    if (setjmp(r->c.jump) == 0)
    {
        x30_add_result(r, i, &all);
        xml_xslt30_restore(r, &saved);
        xml_xslt30_add_value(r, o, all.seq);
        return;
    }
    xml_xslt30_restore(r, &saved);
    r->results = results;
    const Xp3ErrorInfo *info = r->c.error->info;
    const Xslt30Instr *c = NULL;
    if (x30_is_caught(r->c.error)) c = x30_find_catch(i, info ? info->uri : X30_ERROR_NS, info ? info->local : r->c.error->code);
    if (!c) longjmp(r->c.jump, 1);
    x30_bind_error(r, c, r->c.error);
    memset(r->c.error, 0, sizeof(*r->c.error));
    memset(&r->inner, 0, sizeof(r->inner));
    r->c.at = c;
    x30_add_result(r, c, o);
}

// Content that depends on what there is //////////////////////////////////////////////////

/** Whether item i is vacuous, or for xsl:where-populated deemed to be empty, when also an element
    without children, an empty map and any node without text are. */
static bool x30_is_empty_item(Xslt30Run *r, const Xp3Value *v, size_t i, bool populated)
{
    Xp3Error error;
    const XMQNode *n = xp3_value_node(v, i);
    if (n)
    {
        XmlNodeKind k = xml_node_kind(n);
        if (k == XML_DOM_DOCUMENT || k == XML_DOM_ELEMENT) return (populated || k == XML_DOM_DOCUMENT) && !xml_node_first_child(n);
        if (!populated && !xml_node_is_text(n)) return false;
    }
    else
    {
        const char *type = xp3_value_type(v, i);
        if (!strcmp(type, "map(*)")) return populated && !xp3_value_map_size(v, i);
        if (!strcmp(type, "function(*)")) return false;
        if (!strcmp(type, "array(*)"))
        {
            Xp3Value *one = xml_xslt30_new_value(r);
            xp3_value_add_item(r->ctx, one, v, i);
            const Xp3Value *flat = xp3_value_flatten(r->ctx, one, &error);
            if (!flat) xml_xslt30_rethrow(r, &error);
            size_t k = 0;
            while (k < xp3_value_size(flat) && x30_is_empty_item(r, flat, k, populated)) k++;
            return k == xp3_value_size(flat);
        }
    }
    char *s = xp3_value_string(r->ctx, v, i, &error);
    if (!s) xml_xslt30_rethrow(r, &error);
    bool is_empty = !*s;
    free(s);
    return is_empty;
}

void xml_xslt30_where_populated(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    Xslt30Out all = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
    all.is_final = o->is_final;
    xml_xslt30_sequence(r, i->first, &all);
    for (size_t k = 0; k < xp3_value_size(all.seq); k++)
    {
        if (!x30_is_empty_item(r, all.seq, k, true)) xml_xslt30_add_item(r, o, all.seq, k);
    }
}

void xml_xslt30_conditional(Xslt30Run *r, const Xslt30Instr *first, Xslt30Out *o)
{
    // The results before there is an item that is not vacuous, then they go into the content.
    Xslt30Out vacuous = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
    const Xslt30Instr *on_empty = NULL;
    bool is_populated = false;
    for (const Xslt30Instr *i = first; i; i = i->next)
    {
        if (i->op == XSLT30_ON_EMPTY) on_empty = i;
        else if (is_populated) xml_xslt30_instruction(r, i, o);
        else if (i->op != XSLT30_ON_NON_EMPTY)
        {
            Xslt30Out one = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
            one.is_final = o->is_final;
            xml_xslt30_instruction(r, i, &one);
            size_t k = 0, n = xp3_value_size(one.seq);
            while (k < n && x30_is_empty_item(r, one.seq, k, false)) k++;
            if (k == n)
            {
                xml_xslt30_add_value(r, &vacuous, one.seq);
                continue;
            }
            is_populated = true;
            xml_xslt30_add_value(r, o, vacuous.seq);
            for (const Xslt30Instr *w = first; w != i; w = w->next) if (w->op == XSLT30_ON_NON_EMPTY) xml_xslt30_instruction(r, w, o);
            xml_xslt30_add_value(r, o, one.seq);
        }
    }
    if (is_populated) return;
    if (on_empty) xml_xslt30_instruction(r, on_empty, o);
    else xml_xslt30_add_value(r, o, vacuous.seq);
}

// Maps ///////////////////////////////////////////////////////////////////////////////////

void xml_xslt30_map(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xp3Value *maps = xml_xslt30_content(r, i);
    r->c.at = i;
    for (size_t k = 0; k < xp3_value_size(maps); k++)
    {
        if (xp3_value_map_size(maps, k) == SIZE_MAX) XSLT30_FAIL(r, "XTTE3375", "the content of xsl:map has an item that is not a map but %s", xp3_value_type(maps, k));
    }
    Xp3Error error;
    const Xp3Value *v = xp3_map_join(r->ctx, maps, &error);
    if (!v)
    {
        if (!strcmp(error.code, "FOJS0003")) snprintf(error.code, sizeof(error.code), "XTDE3365");
        xml_xslt30_rethrow(r, &error);
    }
    xml_xslt30_add_value(r, o, v);
}

void xml_xslt30_map_entry(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xp3Value *key = xml_xslt30_key_value(r, xml_xslt30_eval(r, xml_xslt30_attr(i, "key")->expr));
    const Xp3Value *value = xml_xslt30_select_or_content(r, i);
    Xp3Error error;
    r->c.at = i;
    const Xp3Value *v = xp3_map_entry(r->ctx, key, value, &error);
    if (!v) xml_xslt30_rethrow(r, &error);
    xml_xslt30_add_value(r, o, v);
}

// Documents //////////////////////////////////////////////////////////////////////////////

/** A document that was read, and the copy of it that has the accumulators of an instruction. */
typedef struct Xslt30Reading
{
    const XMQNode *original;
    const Xslt30Attr *use;
    XMQNode *document;
    struct Xslt30Reading *next;
} Xslt30Reading;

XMQNode *xml_xslt30_read_source(Xslt30Run *r, const Xslt30Instr *i, const char *uri)
{
    Xp3Error error;
    XMQNode *doc = xp3_ctx_document(r->ctx, uri, i->st->xpath.base_uri, &error);
    if (!doc) xml_xslt30_rethrow(r, &error);
    if (!r->has_accumulators) return doc;
    // fn:doc gives the same document, and there all accumulators can be used.
    const Xslt30Attr *use = xml_xslt30_attr(i, "use-accumulators");
    if (!use) use = &xml_xslt30_no_accumulators;
    for (const Xslt30Reading *d = r->readings; d; d = d->next) if (d->original == doc && d->use == use) return d->document;
    Xslt30Reading *d = (Xslt30Reading*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Reading));
    d->original = doc;
    d->use = use;
    d->document = xml_xslt30_copy_document(r, doc);
    d->next = r->readings;
    r->readings = d;
    xml_xslt30_table_set(r, &r->applicable, d->document, use);
    return d->document;
}

void xml_xslt30_source_document(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    Xslt30State before = r->d;
    if (o->parent) xml_xslt30_enter(r);
    Xp3Value *v = xml_xslt30_new_value(r);
    xp3_value_add_node(r->ctx, v, xml_xslt30_read_source(r, i, xml_xslt30_avt_word(r, i, "href", "")));
    Xp3ContextItem focus = { v, 0, 1, 1 };
    r->d.focus = focus;
    r->d.rule = NULL;
    xml_xslt30_sequence(r, i->first, o);
    if (o->parent) xml_xslt30_leave(r, NULL);
    r->d = before;
}

#endif // XML_XSLT30_CONTROL_MODULE
