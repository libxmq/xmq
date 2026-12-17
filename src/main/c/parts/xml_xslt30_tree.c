/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#include"xml_xpath31_serialize.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_TREE_MODULE

/* The nodes that the instructions make. An element is made in its place in the result, and its
   content is then added to it. Only a node in a sequence, eg of a variable with the attribute
   as, has no parent, and it is copied when it is added to the content of another node. */

void *xml_xslt30_temp(Xslt30Run *r, size_t size)
{
    void *p = xp3_ctx_alloc(r->ctx, size);
    if (!p) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    return p;
}

Xslt30Out xml_xslt30_out(XMQNode *parent, Xp3Value *seq)
{
    Xslt30Out o;
    memset(&o, 0, sizeof(o));
    o.parent = parent;
    o.seq = seq;
    return o;
}

static const char *x30_temp_strdup(Xslt30Run *r, const char *s)
{
    size_t n = strlen(s) + 1;
    char *t = (char*)xml_xslt30_temp(r, n);
    memcpy(t, s, n);
    return t;
}

// Namespaces /////////////////////////////////////////////////////////////////////////////

static bool x30_same_uri(const char *a, const char *b)
{
    return !strcmp(a ? a : "", b ? b : "");
}

/** The declaration of the prefix on the element itself. */
static XmlNs *x30_own_ns(const XMQNode *e, const char *prefix)
{
    XmlNs *ns = xml_node_first_ns_decl(e);
    while (ns && !x30_same_uri(xml_ns_prefix(ns), prefix)) ns = xml_ns_next_decl(ns);
    return ns;
}

/* A declaration for the name of the element or an attribute can get another prefix, when a
   namespace node with the prefix comes later. The others have this mark. */
static const char x30_ns_node[] = "node";

/** Declare the prefix on the element, there can be a declaration that only hides an outer one. */
static XmlNs *x30_new_ns(XMQNode *e, const char *prefix, const char *uri)
{
    XmlNs *ns = x30_own_ns(e, prefix);
    if (!ns) return xml_ns_declare(e, prefix, uri);
    xml_ns_set_uri(ns, uri);
    return ns;
}

/** Whether the element has no declaration of the prefix, or one that only hides an outer one. */
static bool x30_is_free(const XMQNode *e, const char *prefix)
{
    const XmlNs *ns = x30_own_ns(e, prefix);
    return !ns || !xml_ns_uri(ns) || !*xml_ns_uri(ns);
}

void xml_xslt30_declare(XMQNode *element, const char *prefix, const char *uri)
{
    if (prefix && !*prefix) prefix = NULL;
    if (prefix && !strcmp(prefix, "xml")) return;
    XmlNs *ns = xml_ns_lookup_prefix(element, prefix);
    if (x30_same_uri(ns ? xml_ns_uri(ns) : NULL, uri))
    {
        if (ns && x30_own_ns(element, prefix) == ns) xml_ns_set_user_data(ns, (void*)x30_ns_node);
        return;
    }
    // An element in no namespace cannot have a default namespace.
    if (!prefix && !xml_node_ns_uri(element)) return;
    if (x30_is_free(element, prefix)) xml_ns_set_user_data(x30_new_ns(element, prefix, uri), (void*)x30_ns_node);
}

/** Hide the namespaces of the parent from the new element. */
static void x30_hide_namespaces(XMQNode *e, const XMQNode *parent)
{
    for (const XMQNode *n = parent; n && xml_node_kind(n) == XML_DOM_ELEMENT; n = xml_node_parent(n))
    {
        for (XmlNs *ns = xml_node_first_ns_decl(n); ns; ns = xml_ns_next_decl(ns))
        {
            const char *prefix = xml_ns_prefix(ns);
            if (!x30_own_ns(e, prefix) && xml_ns_lookup_prefix(parent, prefix) == ns && *xml_ns_uri(ns)) xml_ns_declare(e, prefix, "");
        }
    }
}

/** A namespace in scope with the uri, for the name of the element or of one of its attributes. The
    prefix is used when it is free. */
static XmlNs *x30_use_ns(XMQNode *e, const char *prefix, const char *uri, bool is_attr)
{
    if (uri && !strcmp(uri, "http://www.w3.org/2000/xmlns/")) prefix = NULL;
    if (prefix && !*prefix) prefix = NULL;
    if (!uri || !*uri)
    {
        // An element in no namespace below one with a default namespace.
        const XmlNs *ns = is_attr ? NULL : xml_ns_lookup_prefix(e, NULL);
        if (ns && xml_ns_uri(ns) && *xml_ns_uri(ns)) xml_ns_declare(e, NULL, "");
        return NULL;
    }
    if (!strcmp(uri, XML_DOM_XML_NAMESPACE)) return xml_ns_lookup_prefix(e, "xml");
    if (prefix && (!strcmp(prefix, "xml") || !strcmp(prefix, "xmlns"))) prefix = NULL;
    bool reuse = false;
    for (const XMQNode *n = e; is_attr && n && xml_node_kind(n) == XML_DOM_ELEMENT && !reuse; n = xml_node_parent(n))
    {
        for (XmlNs *ns = xml_node_first_ns_decl(n); ns && !reuse; ns = xml_ns_next_decl(ns))
        {
            reuse = xml_ns_prefix(ns) && x30_same_uri(xml_ns_uri(ns), uri) && xml_ns_lookup_prefix(e, xml_ns_prefix(ns)) == ns;
        }
    }
    const XmlNs *same = prefix ? xml_ns_lookup_prefix(e, prefix) : NULL;
    if (same && x30_same_uri(xml_ns_uri(same), uri)) reuse = false;
    if ((prefix || !is_attr) && !reuse)
    {
        XmlNs *ns = xml_ns_lookup_prefix(e, prefix);
        if (ns && x30_same_uri(xml_ns_uri(ns), uri)) return ns;
        // An attribute does not hide a namespace of the element, it gets another prefix.
        if (x30_is_free(e, prefix) && !(is_attr && ns && *xml_ns_uri(ns))) return x30_new_ns(e, prefix, uri);
    }
    // The prefix is taken, or there is none: use another one with the uri, or make one.
    for (const XMQNode *n = e; n; n = xml_node_parent(n))
    {
        if (xml_node_kind(n) != XML_DOM_ELEMENT) break;
        for (XmlNs *ns = xml_node_first_ns_decl(n); ns; ns = xml_ns_next_decl(ns))
        {
            if (xml_ns_prefix(ns) && x30_same_uri(xml_ns_uri(ns), uri) && xml_ns_lookup_prefix(e, xml_ns_prefix(ns)) == ns) return ns;
        }
    }
    char name[100];
    for (int i = prefix ? 1 : 0; ; i++)
    {
        snprintf(name, sizeof(name), prefix ? "%.60s_%d" : "%sns%d", prefix ? prefix : "", i);
        if (!xml_ns_lookup_prefix(e, name)) return xml_ns_declare(e, name, uri);
    }
}

void xml_xslt30_copy_namespaces(XMQNode *to, const XMQNode *from)
{
    for (const XMQNode *n = from; n && xml_node_kind(n) == XML_DOM_ELEMENT; n = xml_node_parent(n))
    {
        for (XmlNs *ns = xml_node_first_ns_decl(n); ns; ns = xml_ns_next_decl(ns))
        {
            const char *uri = xml_ns_uri(ns);
            // An inner declaration hides this one.
            if (uri && *uri && xml_ns_lookup_prefix(from, xml_ns_prefix(ns)) == ns) xml_xslt30_declare(to, xml_ns_prefix(ns), uri);
        }
    }
    // A namespace that the element hides is hidden in the copy too.
    for (XmlNs *ns = xml_node_first_ns_decl(from); ns; ns = xml_ns_next_decl(ns))
    {
        const char *prefix = xml_ns_prefix(ns);
        if (xml_ns_uri(ns) && *xml_ns_uri(ns)) continue;
        const XmlNs *outer = xml_ns_lookup_prefix(to, prefix);
        if (outer && *xml_ns_uri(outer) && !x30_own_ns(to, prefix)) xml_ns_declare(to, prefix, "");
    }
}

// Adding nodes ///////////////////////////////////////////////////////////////////////////

static void x30_add_to_sequence(Xslt30Run *r, Xslt30Out *o, XMQNode *n)
{
    if (!xp3_value_add_node(r->ctx, o->seq, n)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
}

/** Add a new node without a parent to the content or the sequence. */
static XMQNode *x30_add_new(Xslt30Run *r, Xslt30Out *o, XMQNode *n)
{
    if (!n) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    o->after_atomic = false;
    if (o->parent) return xml_node_add_child(o->parent, n);
    if (!xp3_ctx_own(r->ctx, n)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    if (xml_node_kind(n) == XML_DOM_ELEMENT && r->c.at && r->c.at->st) xml_node_set_user_data(n, (void*)r->c.at->st->xpath.base_uri);
    x30_add_to_sequence(r, o, n);
    return n;
}

static XmlDom *x30_dom(Xslt30Run *r, const Xslt30Out *o)
{
    XmlDom *dom = o->parent ? xml_node_dom(o->parent) : xp3_ctx_dom(r->ctx);
    if (!dom) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    return dom;
}

void xml_xslt30_add_text(Xslt30Run *r, Xslt30Out *o, const char *text)
{
    // A text node without characters is not added to content, but it can be in a sequence.
    XMQNode *last = o->parent ? xml_node_last_child(o->parent) : NULL;
    if (last && *text && xp3_ser_is_raw(last))
    {
        // Text that is escaped is not merged with the raw text before it.
        XMQNode *n = xml_node_new_text(x30_dom(r, o), text);
        if (!n) XSLT30_FAIL(r, "XTDE0000", "out of memory");
        xml_node_append_child(o->parent, n);
    }
    else if (last && *text && xml_node_kind(last) == XML_DOM_TEXT && xml_node_content(last))
    {
        if (r->tail != last)
        {
            r->tail = last;
            r->tail_len = strlen(xml_node_content(last));
            r->tail_cap = r->tail_len + 1;
        }
        xml_node_grow_content(last, text, strlen(text), &r->tail_len, &r->tail_cap);
    }
    else if (*text || !o->parent) x30_add_new(r, o, xml_node_new_text(x30_dom(r, o), text));
    o->after_atomic = false;
}

void xml_xslt30_add_raw_text(Xslt30Run *r, Xslt30Out *o, const char *text)
{
    if (!o->parent && o->is_final)
    {
        // The sequence of a template with the attribute as comes into the final result.
        xp3_ser_set_raw(x30_add_new(r, o, xml_node_new_text(x30_dom(r, o), text)));
        return;
    }
    if (!o->is_final)
    {
        xml_xslt30_add_text(r, o, text);
        return;
    }
    // It is not merged with the text before it.
    XMQNode *n = xml_node_new_text(x30_dom(r, o), text);
    if (!n) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    xp3_ser_set_raw(n);
    xml_node_append_child(o->parent, n);
    o->after_atomic = false;
}

void xml_xslt30_copy_base(Xslt30Run *r, XMQNode *to, const XMQNode *from)
{
    if (xml_node_parent(to)) return;
    const char *uri = xp3_ctx_base_uri(r->ctx, (XMQNode*)from, NULL);
    if (uri && (!r->last_base || strcmp(r->last_base, uri))) r->last_base = xml_xslt30_strdup(&r->c, uri);
    xml_node_set_user_data(to, uri ? (void*)r->last_base : NULL);
}

void xml_xslt30_add_comment(Xslt30Run *r, Xslt30Out *o, const char *text)
{
    // There is a space after a hyphen that is followed by another one or ends the comment.
    char *s = (char*)xml_xslt30_temp(r, 2 * strlen(text) + 2), *p = s;
    for (; *text; text++)
    {
        *p++ = *text;
        if (*text == '-' && (text[1] == '-' || !text[1])) *p++ = ' ';
    }
    x30_add_new(r, o, xml_node_new_comment(x30_dom(r, o), s));
}

void xml_xslt30_add_pi(Xslt30Run *r, Xslt30Out *o, const char *target, const char *text)
{
    while (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r') text++;
    char *s = (char*)xml_xslt30_temp(r, 2 * strlen(text) + 2), *p = s;
    for (; *text; text++)
    {
        *p++ = *text;
        if (*text == '?' && text[1] == '>') *p++ = ' ';
    }
    x30_add_new(r, o, xml_node_new_pi(x30_dom(r, o), target, s));
}

Xslt30Out xml_xslt30_add_element(Xslt30Run *r, Xslt30Out *o, const char *prefix, Xslt30Name name)
{
    XMQNode *e = x30_add_new(r, o, xml_node_new_element(x30_dom(r, o), name.local, NULL));
    if (o->no_inherit) x30_hide_namespaces(e, o->parent);
    XmlNs *ns = x30_use_ns(e, prefix, name.uri, false);
    if (ns) xml_node_set_ns(e, ns);
    Xslt30Out in = xml_xslt30_out(e, NULL);
    in.is_final = o->is_final;
    return in;
}

Xslt30Out xml_xslt30_add_document(Xslt30Run *r, Xslt30Out *o)
{
    XmlDom *dom = xml_dom_new();
    if (!dom || !xp3_ctx_own_document(r->ctx, dom)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    XMQNode *doc = xml_dom_document(dom);
    if (r->c.at && r->c.at->st) xml_node_set_user_data(doc, (void*)r->c.at->st->xpath.base_uri);
    if (o->parent) XSLT30_FAIL(r, "XTDE0000", "a document in content is replaced by its children");
    o->after_atomic = false;
    x30_add_to_sequence(r, o, doc);
    return xml_xslt30_out(doc, NULL);
}

/** Forget what the run has noted on the node. */
static void x30_unmark(XMQNode *n)
{
    if (xp3_ser_is_raw(n))
    {
        // The name that the other serializers look for, as in a result of XSLT 1.0.
        xml_node_set_name(n, "textnoenc");
        return;
    }
    xml_node_set_user_data(n, NULL);
    if (xml_node_kind(n) != XML_DOM_ELEMENT) return;
    for (XmlNs *ns = xml_node_first_ns_decl(n); ns; ns = xml_ns_next_decl(ns)) xml_ns_set_user_data(ns, NULL);
    for (XMQAttr *a = xml_node_first_attr(n); a; a = xml_attr_next(a)) xml_node_set_user_data((XMQNode*)a, NULL);
}

XmlDom *xml_xslt30_take_result(Xslt30Run *r, const Xslt30Result *result)
{
    const Xp3Value *v = result->value;
    XMQNode *document = xp3_value_size(v) == 1 ? xp3_value_node(v, 0) : NULL;
    if (!document || xml_node_kind(document) != XML_DOM_DOCUMENT) return NULL;
    XmlDom *dom = xp3_ctx_release_document(r->ctx, document);
    if (!dom) return NULL;
    xml_node_set_line(document, 0);
    xml_node_set_user_data(document, NULL);
    XMQNode *n = xml_node_first_child(document);
    while (n)
    {
        x30_unmark(n);
        if (xml_node_kind(n) == XML_DOM_ELEMENT && xml_node_first_child(n))
        {
            n = xml_node_first_child(n);
            continue;
        }
        while (n && !xml_node_next(n))
        {
            n = xml_node_parent(n);
            if (n == document) n = NULL;
        }
        if (n) n = xml_node_next(n);
    }
    return dom;
}

/** Check that an attribute or a namespace node can be added to the content. */
static void x30_check_attribute_place(Xslt30Run *r, const Xslt30Out *o, const char *what, const char *name)
{
    if (xml_node_kind(o->parent) == XML_DOM_DOCUMENT) XSLT30_FAIL(r, "XTDE0420", "the %s %s cannot be added to a document node", what, name);
    if (xml_node_first_child(o->parent)) XSLT30_FAIL(r, "XTDE0410", "the %s %s comes after the children of the element %s", what, name, xml_node_name(o->parent));
}

void xml_xslt30_add_attribute(Xslt30Run *r, Xslt30Out *o, const char *prefix, Xslt30Name name, const char *value)
{
    if (o->parent)
    {
        x30_check_attribute_place(r, o, "attribute", name.local);
        o->after_atomic = false;
        xml_node_set_attr(o->parent, name.local, x30_use_ns(o->parent, prefix, name.uri, true), value);
        return;
    }
    // Only an element can make an attribute.
    XMQNode *e = xml_node_new_element(x30_dom(r, o), "attribute", NULL);
    XMQAttr *a = xml_node_append_attr(e, name.local, x30_use_ns(e, prefix, name.uri, true), value);
    XMQNode *n = xml_attr_node(a);
    xml_node_unlink(n);
    xml_node_free(e);
    x30_add_new(r, o, n);
}

void xml_xslt30_add_namespace(Xslt30Run *r, Xslt30Out *o, const char *prefix, const char *uri)
{
    if (!o->parent)
    {
        XMQNode *e = xml_node_new_element(x30_dom(r, o), "namespace", NULL);
        XMQNode *n = xml_node_new_namespace_node(e, *prefix ? prefix : NULL, uri, 0);
        xml_node_unlink(n);
        xml_node_free(e);
        x30_add_new(r, o, n);
        return;
    }
    x30_check_attribute_place(r, o, "namespace", prefix);
    o->after_atomic = false;
    if (!strcmp(prefix, "xml")) return;
    if (!*prefix && !xml_node_ns_uri(o->parent)) XSLT30_FAIL(r, "XTDE0440", "a default namespace cannot be added to the element %s, which is in no namespace", xml_node_name(o->parent));
    XmlNs *own = x30_own_ns(o->parent, prefix);
    if (!x30_is_free(o->parent, prefix) && !x30_same_uri(xml_ns_uri(own), uri) && !xml_ns_user_data(own))
    {
        // The names that use the prefix get another one.
        const char *old = x30_temp_strdup(r, xml_ns_uri(own));
        char name[100];
        for (int i = *prefix ? 1 : 0; ; i++)
        {
            snprintf(name, sizeof(name), *prefix ? "%.60s_%d" : "%sns%d", prefix, i);
            if (!xml_ns_lookup_prefix(o->parent, name)) break;
        }
        XmlNs *other = xml_ns_declare(o->parent, name, old);
        if (xml_node_ns(o->parent) == own) xml_node_set_ns(o->parent, other);
        for (XMQAttr *a = xml_node_first_attr(o->parent); a; a = xml_attr_next(a))
        {
            if (xml_node_ns(xml_attr_node(a)) == own) xml_node_set_ns(xml_attr_node(a), other);
        }
        xml_ns_set_uri(own, uri);
        xml_ns_set_user_data(own, (void*)x30_ns_node);
        return;
    }
    if (!x30_is_free(o->parent, prefix) && !x30_same_uri(xml_ns_uri(own), uri)) XSLT30_FAIL(r, "XTDE0430", "the element %s has another namespace with the prefix \"%s\"", xml_node_name(o->parent), prefix);
    xml_xslt30_declare(o->parent, prefix, uri);
}

// Copies /////////////////////////////////////////////////////////////////////////////////

/** The copy has the accumulators of the node. */
static void x30_link(Xslt30Run *r, const XMQNode *copy, const XMQNode *node)
{
    if (r->d.copy_accumulators && copy) xml_xslt30_table_set(r, &r->copied, copy, node);
}

static void x30_copy_children(Xslt30Run *r, Xslt30Out *o, const XMQNode *node, bool copy_namespaces)
{
    for (const XMQNode *n = xml_node_first_child(node); n; n = xml_node_next(n)) xml_xslt30_add_copy(r, o, n, copy_namespaces);
}

void xml_xslt30_add_copy(Xslt30Run *r, Xslt30Out *o, const XMQNode *node, bool copy_namespaces)
{
    const char *uri = xml_node_ns_uri(node), *prefix = xml_node_ns_prefix(node);
    Xslt30Name name = { uri && *uri ? uri : NULL, xml_node_name(node) };
    switch (xml_node_kind(node))
    {
    case XML_DOM_ELEMENT:
    {
        // The nesting of the source is limited by the parser.
        Xslt30Out in = xml_xslt30_add_element(r, o, prefix, name);
        // A copied attribute xml:base is relative to the base URI of the instruction.
        if (!xml_node_get_attr(node, "base", XML_DOM_XML_NAMESPACE)) xml_xslt30_copy_base(r, in.parent, node);
        x30_link(r, in.parent, node);
        if (copy_namespaces) xml_xslt30_copy_namespaces(in.parent, node);
        for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a)) xml_xslt30_add_copy(r, &in, xml_attr_node(a), copy_namespaces);
        x30_copy_children(r, &in, node, copy_namespaces);
        return;
    }
    case XML_DOM_ATTRIBUTE:
    {
        char *value = xml_node_string_value(node);
        const char *copy = x30_temp_strdup(r, value ? value : "");
        free(value);
        xml_xslt30_add_attribute(r, o, prefix, name, copy);
        return;
    }
    case XML_DOM_DOCUMENT:
        if (o->parent)
        {
            o->after_atomic = false;
            x30_copy_children(r, o, node, copy_namespaces);
        }
        else
        {
            Xslt30Out in = xml_xslt30_add_document(r, o);
            xml_xslt30_copy_base(r, in.parent, node);
            x30_link(r, in.parent, node);
            x30_copy_children(r, &in, node, copy_namespaces);
        }
        return;
    case XML_DOM_TEXT: case XML_DOM_CDATA:
        if (xp3_ser_is_raw(node)) xml_xslt30_add_raw_text(r, o, xml_node_content(node) ? xml_node_content(node) : "");
        else xml_xslt30_add_text(r, o, xml_node_content(node) ? xml_node_content(node) : "");
        {
            const XMQNode *copy = o->parent ? xml_node_last_child(o->parent) : xp3_value_node(o->seq, xp3_value_size(o->seq) - 1);
            if (copy && xml_node_is_text(copy)) x30_link(r, copy, node);
        }
        return;
    case XML_DOM_COMMENT:
        x30_link(r, x30_add_new(r, o, xml_node_new_comment(x30_dom(r, o), xml_node_content(node) ? xml_node_content(node) : "")), node);
        return;
    case XML_DOM_PI:
        x30_link(r, x30_add_new(r, o, xml_node_new_pi(x30_dom(r, o), name.local, xml_node_content(node) ? xml_node_content(node) : "")), node);
        return;
    case XML_DOM_NAMESPACE:
        xml_xslt30_add_namespace(r, o, name.local ? name.local : "", xml_node_content(node) ? xml_node_content(node) : "");
        return;
    default:
        // The doctype is not a part of the data model.
        return;
    }
}

XMQNode *xml_xslt30_snapshot(Xslt30Run *r, const XMQNode *node)
{
    Xslt30Out o = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
    size_t n = 0;
    for (const XMQNode *a = xml_node_parent(node); a; a = xml_node_parent(a)) n++;
    const XMQNode **up = (const XMQNode**)xml_xslt30_temp(r, (n + 1) * sizeof(XMQNode*));
    size_t k = n;
    for (const XMQNode *a = xml_node_parent(node); a; a = xml_node_parent(a)) up[--k] = a;
    // The ancestors from the outermost one, with their attributes.
    for (k = 0; k < n; k++)
    {
        if (xml_node_kind(up[k]) == XML_DOM_DOCUMENT) o = xml_xslt30_add_document(r, &o);
        else
        {
            const char *uri = xml_node_ns_uri(up[k]);
            Xslt30Name name = { uri && *uri ? uri : NULL, xml_node_name(up[k]) };
            o = xml_xslt30_add_element(r, &o, xml_node_ns_prefix(up[k]), name);
            xml_xslt30_copy_namespaces(o.parent, up[k]);
            for (XMQAttr *a = xml_node_first_attr(up[k]); a; a = xml_attr_next(a)) xml_xslt30_add_copy(r, &o, xml_attr_node(a), true);
        }
        xml_xslt30_copy_base(r, o.parent, up[k]);
        x30_link(r, o.parent, up[k]);
    }
    if (n && xml_node_kind(node) == XML_DOM_ATTRIBUTE)
    {
        return xml_attr_node(xml_node_get_attr(o.parent, xml_node_name(node), xml_node_ns_uri(node)));
    }
    xml_xslt30_add_copy(r, &o, node, true);
    return o.parent ? xml_node_last_child(o.parent) : xp3_value_node(o.seq, 0);
}

// Sequences //////////////////////////////////////////////////////////////////////////////

static char *x30_item_string(Xslt30Run *r, const Xp3Value *v, size_t i)
{
    Xp3Error e;
    char *s = xp3_value_string(r->ctx, v, i, &e);
    if (!s) xml_xslt30_raise_error(&r->c, NULL, &e);
    return s;
}

void xml_xslt30_add_item(Xslt30Run *r, Xslt30Out *o, const Xp3Value *v, size_t i)
{
    if (!o->parent)
    {
        if (!xp3_value_add_item(r->ctx, o->seq, v, i)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
        return;
    }
    const XMQNode *n = xp3_value_node(v, i);
    if (n)
    {
        xml_xslt30_add_copy(r, o, n, true);
        return;
    }
    const char *type = xp3_value_type(v, i);
    if (!strcmp(type, "array(*)"))
    {
        // An array is replaced by its members.
        Xp3Value *one = xp3_value_new(r->ctx);
        if (!one || !xp3_value_add_item(r->ctx, one, v, i)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
        Xp3Error e;
        const Xp3Value *flat = xp3_value_flatten(r->ctx, one, &e);
        if (!flat) xml_xslt30_raise_error(&r->c, NULL, &e);
        xml_xslt30_add_value(r, o, flat);
        return;
    }
    if (!strcmp(type, "map(*)") || !strcmp(type, "function(*)")) XSLT30_FAIL(r, "XTDE0450", "%s cannot be the content of a node", type);
    char *heap = x30_item_string(r, v, i);
    const char *s = x30_temp_strdup(r, heap);
    free(heap);
    if (o->after_atomic) xml_xslt30_add_text(r, o, " ");
    xml_xslt30_add_text(r, o, s);
    o->after_atomic = true;
}

void xml_xslt30_add_value(Xslt30Run *r, Xslt30Out *o, const Xp3Value *v)
{
    for (size_t i = 0; i < xp3_value_size(v); i++) xml_xslt30_add_item(r, o, v, i);
}

const char *xml_xslt30_join(Xslt30Run *r, const Xp3Value *v, const char *separator)
{
    Xp3Error e;
    size_t n = xp3_value_size(v);
    // Text nodes beside each other are one, and those without characters are dropped.
    bool texts = false;
    for (size_t i = 0; i < n && !texts; i++) texts = xp3_value_node(v, i) && xml_node_is_text(xp3_value_node(v, i));
    if (n > 1 && texts)
    {
        Xp3Value *w = xp3_value_new(r->ctx);
        if (!w) XSLT30_FAIL(r, "XTDE0000", "out of memory");
        for (size_t i = 0; i < n; i++)
        {
            size_t len = 0, k = i;
            for (; k < n && xp3_value_node(v, k) && xml_node_is_text(xp3_value_node(v, k)); k++) len += strlen(xml_node_content(xp3_value_node(v, k)));
            if (k == i)
            {
                xp3_value_add_item(r->ctx, w, v, i);
                continue;
            }
            char *s = (char*)xml_xslt30_temp(r, len + 1), *p = s;
            for (; i < k; i++)
            {
                const char *t = xml_node_content(xp3_value_node(v, i));
                size_t tn = strlen(t);
                memcpy(p, t, tn);
                p += tn;
            }
            i--;
            if (len) xp3_value_add_untyped(r->ctx, w, s);
        }
        v = w;
    }
    v = xp3_value_atomize(r->ctx, v, &e);
    if (!v) xml_xslt30_raise_error(&r->c, NULL, &e);
    n = xp3_value_size(v);
    size_t sep = strlen(separator), len = 0, cap = 0;
    char *s = NULL;
    for (size_t i = 0; i < n; i++)
    {
        char *t = x30_item_string(r, v, i);
        size_t tn = strlen(t);
        if (len + tn + sep + 1 > cap)
        {
            cap = 2 * (len + tn + sep) + 16;
            char *more = (char*)xml_xslt30_temp(r, cap);
            if (len) memcpy(more, s, len);
            s = more;
        }
        if (i)
        {
            memcpy(s + len, separator, sep);
            len += sep;
        }
        memcpy(s + len, t, tn + 1);
        len += tn;
        free(t);
    }
    return s ? s : "";
}

#endif // XML_XSLT30_TREE_MODULE
