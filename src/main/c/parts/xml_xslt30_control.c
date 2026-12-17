/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#include"xml_uri.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_CONTROL_MODULE

#define X30_ERROR_NS "http://www.w3.org/2005/xqt-errors"

/* The instructions that decide what runs and what is kept: xsl:iterate (XSLT 3.0 section 8.2),
   xsl:try (8.3), xsl:where-populated, xsl:on-empty and xsl:on-non-empty (8.4), xsl:map (21.3)
   xsl:source-document (18.1) and xsl:evaluate (10.4). */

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


// Evaluate ///////////////////////////////////////////////////////////////////////////////

/** A target expression of xsl:evaluate that is compiled. The result of an evaluation can be a
    function that refers to the expression, so it lives as long as the run. */
typedef struct Xslt30Evaluated
{
    const Xslt30Instr *instr;
    const char *key;         // The text, the base URI, the namespaces and the names of the parameters.
    const Xp3Expr *expr;
    struct Xslt30Evaluated *next;
} Xslt30Evaluated;

/** The parameters of an evaluation, the target expression sees them as its only variables. */
typedef struct
{
    const Xslt30Package *package;
    const Xslt30Name *names;
    size_t num;
    bool compiling;
    Xp3Names host;
} X30EvaluateNames;

static bool x30_evaluate_variable(void *data, const char *uri, const char *local, size_t *id)
{
    const X30EvaluateNames *n = (const X30EvaluateNames*)data;
    Xslt30Name name = { uri, local };
    for (size_t k = 0; k < n->num; k++)
    {
        if (!xml_xslt30_same_name(n->names[k], name)) continue;
        // A slot of the frame that the evaluation gets.
        *id = k << 1;
        return true;
    }
    return false;
}

static const Xp3HostFunction *x30_evaluate_function(void *data, const char *uri, const char *local, size_t arity)
{
    const X30EvaluateNames *n = (const X30EvaluateNames*)data;
    return xml_xslt30_evaluate_function(n->package, uri, local, arity, n->compiling);
}

/** Add the text to the key. */
static char *x30_key_add(Xslt30Run *r, char *key, size_t *len, const char *text)
{
    size_t n = text ? strlen(text) : 0;
    char *k = (char*)xml_xslt30_temp(r, *len + n + 2);
    memcpy(k, key, *len);
    if (n) memcpy(k + *len, text, n);
    k[*len + n] = '\1';
    k[*len + n + 1] = 0;
    *len += n + 1;
    return k;
}

/** The namespaces in scope of the node of the attribute namespace-context, the default one sets
    the default element namespace. */
static XmlXPathNamespace *x30_node_namespaces(Xslt30Run *r, const XMQNode *node, size_t *num, const char **default_ns)
{
    size_t cap = 8;
    XmlXPathNamespace *all = (XmlXPathNamespace*)xml_xslt30_temp(r, cap * sizeof(XmlXPathNamespace));
    *num = 0;
    *default_ns = NULL;
    bool seen_default = false;
    const XMQNode *e = node;
    while (e && xml_node_kind(e) != XML_DOM_ELEMENT) e = xml_node_parent(e);
    for (; e && xml_node_kind(e) == XML_DOM_ELEMENT; e = xml_node_parent(e))
    {
        for (XmlNs *ns = xml_node_first_ns_decl(e); ns; ns = xml_ns_next_decl(ns))
        {
            const char *prefix = xml_ns_prefix(ns), *uri = xml_ns_uri(ns);
            if (!prefix)
            {
                if (!seen_default) *default_ns = uri && *uri ? uri : NULL;
                seen_default = true;
                continue;
            }
            size_t k = 0;
            while (k < *num && strcmp(all[k].prefix, prefix)) k++;
            if (k < *num || !uri || !*uri) continue;
            if (*num == cap)
            {
                XmlXPathNamespace *more = (XmlXPathNamespace*)xml_xslt30_temp(r, 2 * cap * sizeof(XmlXPathNamespace));
                memcpy(more, all, cap * sizeof(XmlXPathNamespace));
                all = more;
                cap *= 2;
            }
            all[*num].prefix = prefix;
            all[*num].uri = uri;
            (*num)++;
        }
    }
    return all;
}

/** The parameters of the attribute with-params, a map with xs:QName keys, and of the children
    xsl:with-param. A name in both has the value in the map, as in the W3C suite. */
static size_t x30_evaluate_params(Xslt30Run *r, const Xslt30Instr *i, Xslt30Name **names, const Xp3Value ***values)
{
    const Xslt30Attr *with = xml_xslt30_attr(i, "with-params");
    const Xp3Value *map = with ? xml_xslt30_eval(r, with->expr) : NULL;
    size_t in_map = 0;
    if (map)
    {
        if (xp3_value_size(map) != 1 || xp3_value_map_size(map, 0) == SIZE_MAX)
        {
            XSLT30_FAIL(r, "XTTE3165", "the value of with-params is not a map");
        }
        in_map = xp3_value_map_size(map, 0);
    }
    const Xslt30Arg *tunnel = NULL, *args = xml_xslt30_args(r, i, &tunnel);
    size_t cap = in_map;
    for (const Xslt30Arg *a = args; a; a = a->next) cap++;
    *names = (Xslt30Name*)xml_xslt30_temp(r, (cap + 1) * sizeof(Xslt30Name));
    *values = (const Xp3Value**)xml_xslt30_temp(r, (cap + 1) * sizeof(Xp3Value*));
    size_t n = 0;
    for (size_t k = 0; k < in_map; k++)
    {
        const Xp3Value *key, *value;
        if (!xp3_value_map_entry(r->ctx, map, 0, k, &key, &value, &r->xp_error)) xml_xslt30_rethrow(r, &r->xp_error);
        Xslt30Name name = { NULL, NULL };
        if (xp3_value_size(key) != 1 || !xp3_value_qname(key, 0, &name.uri, &name.local))
        {
            XSLT30_FAIL(r, "XTTE3165", "a key of the map of with-params is not an xs:QName");
        }
        if (name.uri && !*name.uri) name.uri = NULL;
        (*names)[n] = name;
        (*values)[n++] = value;
    }
    for (const Xslt30Arg *a = args; a; a = a->next)
    {
        size_t j = 0;
        while (j < n && !xml_xslt30_same_name((*names)[j], a->name)) j++;
        if (j < n) continue;
        (*names)[n] = a->name;
        (*values)[n++] = a->value;
    }
    return n;
}

void xml_xslt30_evaluate(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xslt30Static *st = i->st;
    const char *text = xml_xslt30_join(r, xml_xslt30_eval(r, xml_xslt30_attr(i, "xpath")->expr), "");
    // The attribute schema-aware must be a boolean, there are no schema types to import.
    xml_xslt30_avt_bool(r, i, "schema-aware", false);

    Xp3Settings settings = st->xpath;
    settings.decimal_formats = st->package ? st->package->formats : NULL;
    settings.num_decimal_formats = st->package ? st->package->num_formats : 0;
    const char *base = xml_xslt30_avt(r, i, "base-uri", NULL);
    if (base)
    {
        char *uri = NULL;
        if (xml_uri_build_safe(base, st->xpath.base_uri, &uri) || !uri)
        {
            free(uri);
            XSLT30_FAIL(r, "XTDE3160", "the base-uri \"%.200s\" is not a URI", base);
        }
        settings.base_uri = xml_xslt30_strdup(&r->c, uri);
        free(uri);
    }
    const Xslt30Attr *nsc = xml_xslt30_attr(i, "namespace-context");
    if (nsc)
    {
        const Xp3Value *v = xml_xslt30_eval(r, nsc->expr);
        const XMQNode *node = xp3_value_size(v) == 1 ? xp3_value_node(v, 0) : NULL;
        if (!node) XSLT30_FAIL(r, "XTTE3170", "the namespace-context is not a single node");
        XmlXPathNamespace *all = x30_node_namespaces(r, node, &settings.num_namespaces, &settings.default_element_namespace);
        settings.namespaces = all;
    }

    // The context item: absent, or one item.
    Xp3ContextItem focus;
    memset(&focus, 0, sizeof(focus));
    const Xslt30Attr *ci = xml_xslt30_attr(i, "context-item");
    if (ci)
    {
        const Xp3Value *v = xml_xslt30_eval(r, ci->expr);
        if (xp3_value_size(v) > 1) XSLT30_FAIL(r, "XTTE3210", "the context-item is a sequence of %zu items", xp3_value_size(v));
        if (xp3_value_size(v) == 1)
        {
            focus.value = v;
            focus.pos = focus.size = 1;
        }
    }

    Xslt30Name *names;
    const Xp3Value **values;
    size_t num = x30_evaluate_params(r, i, &names, &values);

    // The same text with the same static context is compiled once.
    size_t len = 0;
    char *key = x30_key_add(r, (char*)"", &len, text);
    key = x30_key_add(r, key, &len, settings.base_uri);
    key = x30_key_add(r, key, &len, settings.default_element_namespace);
    for (size_t k = 0; nsc && k < settings.num_namespaces; k++)
    {
        key = x30_key_add(r, key, &len, settings.namespaces[k].prefix);
        key = x30_key_add(r, key, &len, settings.namespaces[k].uri);
    }
    for (size_t k = 0; k < num; k++)
    {
        key = x30_key_add(r, key, &len, names[k].uri);
        key = x30_key_add(r, key, &len, names[k].local);
    }
    Xslt30Evaluated *e = r->evaluated;
    while (e && (e->instr != i || strcmp(e->key, key))) e = e->next;
    if (!e)
    {
        // fn:function-lookup uses the names while the expression is evaluated, so they live as
        // long as the run.
        X30EvaluateNames *en = (X30EvaluateNames*)xml_xslt30_alloc(&r->c, sizeof(X30EvaluateNames));
        Xslt30Name *kept = (Xslt30Name*)xml_xslt30_alloc(&r->c, (num + 1) * sizeof(Xslt30Name));
        for (size_t k = 0; k < num; k++)
        {
            kept[k].uri = names[k].uri ? xml_xslt30_strdup(&r->c, names[k].uri) : NULL;
            kept[k].local = xml_xslt30_strdup(&r->c, names[k].local);
        }
        en->package = st->package;
        en->names = kept;
        en->num = num;
        en->compiling = true;
        en->host.data = en;
        en->host.find_variable = x30_evaluate_variable;
        en->host.find_function = x30_evaluate_function;
        settings.names = &en->host;
        // The compiled expression keeps the namespaces of the namespace-context node, which can go.
        if (nsc)
        {
            XmlXPathNamespace *ns = (XmlXPathNamespace*)xml_xslt30_alloc(&r->c, (settings.num_namespaces + 1) * sizeof(XmlXPathNamespace));
            for (size_t k = 0; k < settings.num_namespaces; k++)
            {
                ns[k].prefix = xml_xslt30_strdup(&r->c, settings.namespaces[k].prefix);
                ns[k].uri = xml_xslt30_strdup(&r->c, settings.namespaces[k].uri);
            }
            settings.namespaces = ns;
            if (settings.default_element_namespace) settings.default_element_namespace = xml_xslt30_strdup(&r->c, settings.default_element_namespace);
        }
        Xp3Error error;
        Xp3Expr *expr = xp3_compile(text, &settings, &error);
        en->compiling = false;
        if (!expr)
        {
            // An undeclared variable keeps its code, as in the W3C suite, the other static errors
            // are XTDE3160.
            const char *code = error.not_implemented ? "" : !strcmp(error.code, "XPST0008") ? "XPST0008" : "XTDE3160";
            XSLT30_FAIL(r, code, "%s in the target expression \"%.200s\" of xsl:evaluate", error.message, text);
        }
        if (!xml_xslt30_own_expr(r, expr)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
        e = (Xslt30Evaluated*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Evaluated));
        e->instr = i;
        e->key = xml_xslt30_strdup(&r->c, key);
        e->expr = expr;
        e->next = r->evaluated;
        r->evaluated = e;
    }

    // The parameters are the slots of a new frame, and the target expression has its own focus.
    Xslt30State before = r->d;
    r->d.slots = values;
    r->d.focus = focus;
    const Xp3Value *v = xml_xslt30_eval(r, e->expr);
    r->d = before;
    r->c.at = i;
    v = xml_xslt30_convert(r, v, xml_xslt30_attr(i, "as"), "result of xsl:evaluate", "XTTE0780");
    xml_xslt30_add_value(r, o, v);
}

#endif // XML_XSLT30_CONTROL_MODULE
