/* This file is ported from libxml2 (c14n.c, version 2.16.0 as found
   in the libxmq fork in 3rdparty/libxml2).
   libxml2 is covered by the following notice (from libxml2/Copyright):

 Copyright (C) 1998-2012 Daniel Veillard.  All Rights Reserved.
 Copyright (C) The Libxml2 Contributors.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is fur-
nished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FIT-
NESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
*/

#ifndef BUILDING_DIST_XMQ

#include"xml_c14n.h"
#include"xml_dom.h"
#include"xml_uri.h"
#include"xml_xpath.h"
#include"membuffer.h"

#include<stdarg.h>
#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#endif

#ifdef XML_C14N_MODULE

/*
 * "Canonical XML" implementation
 * http://www.w3.org/TR/xml-c14n
 *
 * "Exclusive XML Canonicalization" implementation
 * http://www.w3.org/TR/xml-exc-c14n
 *
 * Author: Aleksey Sanin
 *
 * The native port keeps the structure and the names of libxml2: xmlC14NFooBar is
 * xml_c14n_foo_bar. A libxml2 xmlNs is an XmlNs of the dom, an xmlAttr an XMQAttr,
 * the sorted xmlList a small sorted array with the same insertion order.
 */

#define XML_C14N_XML_NAMESPACE "http://www.w3.org/XML/1998/namespace"
#define XML_C14N_NAMESPACES_DEFAULT 16

typedef enum
{
    XMLC14N_BEFORE_DOCUMENT_ELEMENT = 0,
    XMLC14N_INSIDE_DOCUMENT_ELEMENT = 1,
    XMLC14N_AFTER_DOCUMENT_ELEMENT = 2
} XmlC14NPosition;

// xmlC14NVisibleNsStack
typedef struct XmlC14NVisibleNsStack
{
    int nsCurEnd;               // Number of nodes in the set.
    int nsPrevStart;            // The beginning of the stack for previous visible node.
    int nsPrevEnd;              // The end of the stack for previous visible node.
    int nsMax;                  // Size of the array as allocated.
    const XmlNs **nsTab;        // Array of ns in no particular order.
    const XMQNode **nodeTab;    // Array of nodes in no particular order.
} XmlC14NVisibleNsStack;

// xmlC14NCtx
typedef struct XmlC14NCtx
{
    // Input parameters.
    XmlDom *doc;
    XmlC14NIsVisibleCallback is_visible_callback;
    void *user_data;
    int with_comments;
    MemBuffer *buf;

    // Position in the XML document.
    XmlC14NPosition pos;
    int parent_is_doc;
    XmlC14NVisibleNsStack *ns_rendered;

    // C14N mode.
    XmlC14NMode mode;

    // Exclusive canonicalization.
    const char **inclusive_ns_prefixes;

    // Error number and the messages.
    int error;
    MemBuffer *errors;
} XmlC14NCtx;

typedef enum
{
    XMLC14N_NORMALIZE_ATTR = 0,
    XMLC14N_NORMALIZE_COMMENT = 1,
    XMLC14N_NORMALIZE_PI = 2,
    XMLC14N_NORMALIZE_TEXT = 3
} XmlC14NNormalizationMode;

/* An entry of the sorted attribute list: a libxml2 xmlAttr. value is set (and owned) only for the
   xml:base attribute that xml_c14n_fixup_base_attr creates, else it is read from attr. */
typedef struct XmlC14NAttr
{
    const XMQAttr *attr;
    const XmlNs *ns;
    const char *name;
    char *value;
} XmlC14NAttr;

/* libxml2 xmlList with a compare function: sorted, an insert goes before the first entry that
   is not less than the new one, so equal entries end up newest first. */
typedef struct XmlC14NList
{
    const void **items;
    size_t num;
    size_t cap;
    int (*compare)(const void *a, const void *b);
} XmlC14NList;

// The error codes of libxml2 that c14n uses.
#define XML_C14N_ERR_NO_MEMORY 2
#define XML_C14N_ERR_ARGUMENT 115
#define XML_C14N_ERR_INVALID_URI 91
#define XML_C14N_ERR_CREATE_CTXT 1950
#define XML_C14N_ERR_REQUIRES_UTF8 1951
#define XML_C14N_ERR_CREATE_STACK 1952
#define XML_C14N_ERR_INVALID_NODE 1953
#define XML_C14N_ERR_UNKNOW_NODE 1954
#define XML_C14N_ERR_RELATIVE_NAMESPACE 1955

static int xml_c14n_process_node(XmlC14NCtx *ctx, const XMQNode *cur);
static int xml_c14n_process_node_list(XmlC14NCtx *ctx, const XMQNode *cur);
static char *xml_c11n_normalize_string(const char *input, XmlC14NNormalizationMode mode);

#define xml_c11n_normalize_attr(a) xml_c11n_normalize_string((a), XMLC14N_NORMALIZE_ATTR)
#define xml_c11n_normalize_comment(a) xml_c11n_normalize_string((a), XMLC14N_NORMALIZE_COMMENT)
#define xml_c11n_normalize_pi(a) xml_c11n_normalize_string((a), XMLC14N_NORMALIZE_PI)
#define xml_c11n_normalize_text(a) xml_c11n_normalize_string((a), XMLC14N_NORMALIZE_TEXT)

#define xml_c14n_is_visible(ctx, node, ns, parent) \
    (((ctx)->is_visible_callback != NULL) ? \
     (ctx)->is_visible_callback((ctx)->user_data, (node), (ns), (parent)) : 1)

#define xml_c14n_is_exclusive(ctx) ((ctx)->mode == XML_C14N_MODE_EXCLUSIVE_1_0)

// Strings //////////////////////////////////////////////////////////////////////////////

/** libxml2 xmlStrEqual: NULL equals only NULL. */
static int xml_c14n_xml_str_equal(const char *a, const char *b)
{
    if (a == b) return 1;
    if (a == NULL || b == NULL) return 0;
    return strcmp(a, b) == 0;
}

/** libxml2 xmlStrcmp: NULL is less than every string, the bytes compare unsigned. */
static int xml_c14n_xml_strcmp(const char *a, const char *b)
{
    if (a == b) return 0;
    if (a == NULL) return -1;
    if (b == NULL) return 1;
    const unsigned char *s1 = (const unsigned char*)a;
    const unsigned char *s2 = (const unsigned char*)b;
    do
    {
        int tmp = *s1++ - *s2;
        if (tmp != 0) return tmp;
    } while (*s2++ != 0);
    return 0;
}

static size_t xml_c14n_strlen(const char *s)
{
    return s ? strlen(s) : 0;
}

// The sorted list (libxml2 list.c) /////////////////////////////////////////////////////

// xmlListCreate
static XmlC14NList *xml_c14n_list_create(int (*compare)(const void *a, const void *b))
{
    XmlC14NList *l = (XmlC14NList*)calloc(1, sizeof(XmlC14NList));
    l->compare = compare;
    return l;
}

// xmlListDelete
static void xml_c14n_list_delete(XmlC14NList *l)
{
    if (!l) return;
    free((void*)l->items);
    free(l);
}

// xmlListLowerSearch
static size_t xml_c14n_list_lower_search(XmlC14NList *l, const void *data)
{
    size_t i = 0;
    while (i < l->num && l->compare(l->items[i], data) < 0) i++;
    return i;
}

// xmlListInsert
static void xml_c14n_list_insert(XmlC14NList *l, const void *data)
{
    size_t place = xml_c14n_list_lower_search(l, data);
    if (l->num == l->cap)
    {
        l->cap = l->cap ? l->cap * 2 : 8;
        l->items = (const void**)realloc((void*)l->items, l->cap * sizeof(void*));
    }
    memmove((void*)(l->items + place + 1), l->items + place, (l->num - place) * sizeof(void*));
    l->items[place] = data;
    l->num++;
}

// xmlListSearch
static const void *xml_c14n_list_search(XmlC14NList *l, const void *data)
{
    size_t i = xml_c14n_list_lower_search(l, data);
    if (i == l->num) return NULL;
    if (l->compare(l->items[i], data) == 0) return l->items[i];
    return NULL;
}

// Errors ///////////////////////////////////////////////////////////////////////////////

// xmlC14NErrFull
static void xml_c14n_err_full(XmlC14NCtx *ctxt, int code, MemBuffer *errors, const char *msg, ...)
{
    if (ctxt != NULL) ctxt->error = code;
    if (ctxt != NULL && errors == NULL) errors = ctxt->errors;
    if (errors == NULL) return;

    char buf[1024];
    va_list ap;
    va_start(ap, msg);
    vsnprintf(buf, sizeof(buf), msg, ap);
    va_end(ap);
    membuffer_append(errors, buf);
    // libxml2 ends every reported message with a newline.
    size_t n = strlen(buf);
    if (n == 0 || buf[n-1] != '\n') membuffer_append(errors, "\n");
}

// xmlC14NErrParam
static void xml_c14n_err_param(XmlC14NCtx *ctxt)
{
    xml_c14n_err_full(ctxt, XML_C14N_ERR_ARGUMENT, NULL, "Invalid argument\n");
}

// xmlC14NErrMemory
static void xml_c14n_err_memory(XmlC14NCtx *ctxt)
{
    xml_c14n_err_full(ctxt, XML_C14N_ERR_NO_MEMORY, NULL, "Memory allocation failed\n");
}

// xmlC14NErrInvalidNode
static void xml_c14n_err_invalid_node(XmlC14NCtx *ctxt, const char *node_type, const char *extra)
{
    xml_c14n_err_full(ctxt, XML_C14N_ERR_INVALID_NODE, NULL, "Node %s is invalid here : %s\n", node_type, extra);
}

// xmlC14NErrUnknownNode
static void xml_c14n_err_unknown_node(XmlC14NCtx *ctxt, int node_type, const char *extra)
{
    xml_c14n_err_full(ctxt, XML_C14N_ERR_UNKNOW_NODE, NULL, "Unknown node type %d found : %s\n", node_type, extra);
}

// xmlC14NErrRelativeNamespace
static void xml_c14n_err_relative_namespace(XmlC14NCtx *ctxt, const char *ns_uri)
{
    // libxml2 passes the (empty) scheme of the uri, glibc prints a NULL as (null).
    xml_c14n_err_full(ctxt, XML_C14N_ERR_RELATIVE_NAMESPACE, NULL, "Relative namespace UR is invalid here : %s\n",
                      ns_uri ? ns_uri : "(null)");
}

// xmlC14NErr
static void xml_c14n_err(XmlC14NCtx *ctxt, int error, const char *msg)
{
    xml_c14n_err_full(ctxt, error, NULL, "%s", msg);
}

// The implementation internals /////////////////////////////////////////////////////////

/** The namespaces of the dom, the default namespace has the prefix NULL, an undeclaration
    xmlns="" the uri "". */
static const char *xml_c14n_ns_prefix(const XmlNs *ns)
{
    return ns ? xml_ns_prefix(ns) : NULL;
}

static const char *xml_c14n_ns_href(const XmlNs *ns)
{
    return ns ? xml_ns_uri(ns) : NULL;
}

/** libxml2 xmlSearchNs: the in scope declaration of prefix, the xml prefix is predefined. */
static const XmlNs *xml_c14n_search_ns(const XMQNode *node, const char *prefix)
{
    if (prefix && !strcmp(prefix, "xml")) return xml_ns_lookup_prefix(node, "xml");
    const XMQNode *orig = node;
    while (node && xml_node_kind(node) != XML_DOM_ELEMENT) node = xml_node_parent(node);
    for (; node && xml_node_kind(node) == XML_DOM_ELEMENT; node = xml_node_parent(node))
    {
        for (const XmlNs *cur = xml_node_first_ns_decl(node); cur; cur = xml_ns_next_decl(cur))
        {
            if (xml_c14n_xml_str_equal(xml_ns_prefix(cur), prefix) && xml_ns_uri(cur) != NULL) return cur;
        }
        if (orig != node)
        {
            const XmlNs *cur = xml_node_ns(node);
            if (cur && xml_c14n_xml_str_equal(xml_ns_prefix(cur), prefix) && xml_ns_uri(cur) != NULL) return cur;
        }
    }
    return NULL;
}

/** The node set of an XPath result as the user data of xml_c14n_is_node_in_nodeset: the nodes sorted
    by address (a faster xmlXPathNodeSetContains) and the namespace nodes. */
typedef struct XmlC14NNodeSet
{
    const XMQNode **nodes;
    size_t num_nodes;
    const XMQNode **ns_nodes;
    size_t num_ns_nodes;
} XmlC14NNodeSet;

// The node set is sorted by address, compared as integers: comparing pointers into different
// allocations with < is undefined behaviour (ASan pointer-compare reports it).
static int xml_c14n_ptr_compare(const void *a, const void *b)
{
    uintptr_t x = (uintptr_t)*(const XMQNode * const *)a;
    uintptr_t y = (uintptr_t)*(const XMQNode * const *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static XmlC14NNodeSet *xml_c14n_node_set_new(const XmlXPathResult *r)
{
    XmlC14NNodeSet *s = (XmlC14NNodeSet*)calloc(1, sizeof(XmlC14NNodeSet));
    size_t n = xml_xpath_result_size(r);
    s->nodes = (const XMQNode**)malloc((n ? n : 1) * sizeof(XMQNode*));
    s->ns_nodes = (const XMQNode**)malloc((n ? n : 1) * sizeof(XMQNode*));
    for (size_t i = 0; i < n; ++i)
    {
        const XMQNode *node = xml_xpath_result_node(r, i);
        if (xml_node_kind(node) == XML_DOM_NAMESPACE) s->ns_nodes[s->num_ns_nodes++] = node;
        else s->nodes[s->num_nodes++] = node;
    }
    qsort((void*)s->nodes, s->num_nodes, sizeof(XMQNode*), xml_c14n_ptr_compare);
    return s;
}

static void xml_c14n_node_set_free(XmlC14NNodeSet *s)
{
    if (!s) return;
    free((void*)s->nodes);
    free((void*)s->ns_nodes);
    free(s);
}

// xmlC14NIsNodeInNodeset
static int xml_c14n_is_node_in_nodeset(void *user_data, const XMQNode *node, const XmlNs *ns, const XMQNode *parent)
{
    XmlC14NNodeSet *nodes = (XmlC14NNodeSet*)user_data;
    if (nodes != NULL && (node != NULL || ns != NULL))
    {
        if (ns == NULL)
        {
            return bsearch(&node, nodes->nodes, nodes->num_nodes, sizeof(XMQNode*), xml_c14n_ptr_compare) != NULL;
        }
        // A namespace node of the set is the same node if it belongs to the same element and has the
        // same prefix (xmlXPathNodeSetContains). The parent of an attribute is its element.
        if (parent != NULL && xml_node_kind(parent) == XML_DOM_ATTRIBUTE) parent = xml_node_parent(parent);
        // If the input is an XPath node-set, then the node-set must explicitly
        // contain every node to be rendered to the canonical form.
        for (size_t i = 0; i < nodes->num_ns_nodes; ++i)
        {
            const XMQNode *n = nodes->ns_nodes[i];
            if (parent != NULL && xml_node_parent(n) == parent &&
                xml_c14n_xml_str_equal(xml_node_name(n), xml_ns_prefix(ns))) return 1;
        }
        return 0;
    }
    return 1;
}

// xmlC14NVisibleNsStackCreate
static XmlC14NVisibleNsStack *xml_c14n_visible_ns_stack_create(void)
{
    return (XmlC14NVisibleNsStack*)calloc(1, sizeof(XmlC14NVisibleNsStack));
}

// xmlC14NVisibleNsStackDestroy
static void xml_c14n_visible_ns_stack_destroy(XmlC14NVisibleNsStack *cur)
{
    if (cur == NULL)
    {
        xml_c14n_err_param(NULL);
        return;
    }
    free((void*)cur->nsTab);
    free((void*)cur->nodeTab);
    free(cur);
}

// xmlC14NVisibleNsStackAdd
static int xml_c14n_visible_ns_stack_add(XmlC14NVisibleNsStack *cur, const XmlNs *ns, const XMQNode *node)
{
    if (cur == NULL || (cur->nsTab == NULL && cur->nodeTab != NULL) || (cur->nsTab != NULL && cur->nodeTab == NULL))
    {
        return 1;
    }
    if (cur->nsMax <= cur->nsCurEnd)
    {
        int newSize = cur->nsMax ? cur->nsMax * 2 : XML_C14N_NAMESPACES_DEFAULT;
        cur->nsTab = (const XmlNs**)realloc((void*)cur->nsTab, newSize * sizeof(XmlNs*));
        cur->nodeTab = (const XMQNode**)realloc((void*)cur->nodeTab, newSize * sizeof(XMQNode*));
        cur->nsMax = newSize;
    }
    cur->nsTab[cur->nsCurEnd] = ns;
    cur->nodeTab[cur->nsCurEnd] = node;
    ++cur->nsCurEnd;
    return 0;
}

// xmlC14NVisibleNsStackSave
static void xml_c14n_visible_ns_stack_save(XmlC14NVisibleNsStack *cur, XmlC14NVisibleNsStack *state)
{
    if (cur == NULL || state == NULL)
    {
        xml_c14n_err_param(NULL);
        return;
    }
    state->nsCurEnd = cur->nsCurEnd;
    state->nsPrevStart = cur->nsPrevStart;
    state->nsPrevEnd = cur->nsPrevEnd;
}

// xmlC14NVisibleNsStackRestore
static void xml_c14n_visible_ns_stack_restore(XmlC14NVisibleNsStack *cur, XmlC14NVisibleNsStack *state)
{
    if (cur == NULL || state == NULL)
    {
        xml_c14n_err_param(NULL);
        return;
    }
    cur->nsCurEnd = state->nsCurEnd;
    cur->nsPrevStart = state->nsPrevStart;
    cur->nsPrevEnd = state->nsPrevEnd;
}

// xmlC14NVisibleNsStackShift
static void xml_c14n_visible_ns_stack_shift(XmlC14NVisibleNsStack *cur)
{
    if (cur == NULL)
    {
        xml_c14n_err_param(NULL);
        return;
    }
    cur->nsPrevStart = cur->nsPrevEnd;
    cur->nsPrevEnd = cur->nsCurEnd;
}

// xmlC14NStrEqual, NULL equals "".
static int xml_c14n_str_equal(const char *str1, const char *str2)
{
    if (str1 == str2) return 1;
    if (str1 == NULL) return *str2 == '\0';
    if (str2 == NULL) return *str1 == '\0';
    return strcmp(str1, str2) == 0;
}

/** Checks whether the namespace prefix=href was already rendered, 1 if so. libxml2 passes an
    xmlNs, a zeroed one for the default namespace xmlns="". */
// xmlC14NVisibleNsStackFind
static int xml_c14n_visible_ns_stack_find(XmlC14NVisibleNsStack *cur, const char *ns_prefix, const char *ns_href)
{
    if (cur == NULL)
    {
        xml_c14n_err_param(NULL);
        return 0;
    }
    // If the default namespace xmlns="" is not defined yet then we do not want to print it out.
    const char *prefix = ns_prefix == NULL ? "" : ns_prefix;
    const char *href = ns_href == NULL ? "" : ns_href;
    int has_empty_ns = xml_c14n_str_equal(prefix, NULL) && xml_c14n_str_equal(href, NULL);

    if (cur->nsTab != NULL)
    {
        int start = has_empty_ns ? 0 : cur->nsPrevStart;
        for (int i = cur->nsCurEnd - 1; i >= start; --i)
        {
            const XmlNs *ns1 = cur->nsTab[i];
            if (xml_c14n_str_equal(prefix, xml_c14n_ns_prefix(ns1)))
            {
                return xml_c14n_str_equal(href, xml_c14n_ns_href(ns1));
            }
        }
    }
    return has_empty_ns;
}

// xmlExcC14NVisibleNsStackFind
static int xml_exc_c14n_visible_ns_stack_find(XmlC14NVisibleNsStack *cur, const char *ns_prefix, const char *ns_href,
                                              XmlC14NCtx *ctx)
{
    if (cur == NULL)
    {
        xml_c14n_err_param(ctx);
        return 0;
    }
    // If the default namespace xmlns="" is not defined yet then we do not want to print it out.
    const char *prefix = ns_prefix == NULL ? "" : ns_prefix;
    const char *href = ns_href == NULL ? "" : ns_href;
    int has_empty_ns = xml_c14n_str_equal(prefix, NULL) && xml_c14n_str_equal(href, NULL);

    if (cur->nsTab != NULL)
    {
        int start = 0;
        for (int i = cur->nsCurEnd - 1; i >= start; --i)
        {
            const XmlNs *ns1 = cur->nsTab[i];
            if (xml_c14n_str_equal(prefix, xml_c14n_ns_prefix(ns1)))
            {
                if (xml_c14n_str_equal(href, xml_c14n_ns_href(ns1)))
                {
                    return xml_c14n_is_visible(ctx, NULL, ns1, cur->nodeTab[i]);
                }
                return 0;
            }
        }
    }
    return has_empty_ns;
}

/** Checks whether the namespace is the predefined xml namespace. */
// xmlC14NIsXmlNs
static int xml_c14n_is_xml_ns(const XmlNs *ns)
{
    return ns != NULL && xml_c14n_xml_str_equal(xml_ns_prefix(ns), "xml") &&
        xml_c14n_xml_str_equal(xml_ns_uri(ns), XML_C14N_XML_NAMESPACE);
}

/** Compares the namespaces by their prefixes. */
// xmlC14NNsCompare
static int xml_c14n_ns_compare(const void *data1, const void *data2)
{
    const XmlNs *ns1 = (const XmlNs*)data1;
    const XmlNs *ns2 = (const XmlNs*)data2;
    if (ns1 == ns2) return 0;
    if (ns1 == NULL) return -1;
    if (ns2 == NULL) return 1;
    return xml_c14n_xml_strcmp(xml_ns_prefix(ns1), xml_ns_prefix(ns2));
}

/** xmlOutputBufferWriteQuotedString */
static void xml_c14n_write_quoted_string(MemBuffer *buf, const char *string)
{
    if (strchr(string, '"'))
    {
        if (strchr(string, '\''))
        {
            membuffer_append(buf, "\"");
            const char *base = string, *cur = string;
            while (*cur != 0)
            {
                if (*cur == '"')
                {
                    if (base != cur) membuffer_append_region(buf, base, cur);
                    membuffer_append(buf, "&quot;");
                    cur++;
                    base = cur;
                }
                else cur++;
            }
            if (base != cur) membuffer_append_region(buf, base, cur);
            membuffer_append(buf, "\"");
        }
        else
        {
            membuffer_append(buf, "'");
            membuffer_append(buf, string);
            membuffer_append(buf, "'");
        }
    }
    else
    {
        membuffer_append(buf, "\"");
        membuffer_append(buf, string);
        membuffer_append(buf, "\"");
    }
}

/** Prints the namespace prefix=href to the output buffer. */
// xmlC14NPrintNamespaces
static int xml_c14n_print_namespaces(const char *prefix, const char *href, XmlC14NCtx *ctx)
{
    if (prefix != NULL)
    {
        membuffer_append(ctx->buf, " xmlns:");
        membuffer_append(ctx->buf, prefix);
        membuffer_append(ctx->buf, "=");
    }
    else
    {
        membuffer_append(ctx->buf, " xmlns=");
    }
    if (href != NULL) xml_c14n_write_quoted_string(ctx->buf, href);
    else membuffer_append(ctx->buf, "\"\"");
    return 1;
}

// xmlListWalk(list, xmlC14NPrintNamespacesWalker, ctx)
static void xml_c14n_print_namespaces_list(XmlC14NList *list, XmlC14NCtx *ctx)
{
    for (size_t i = 0; i < list->num; ++i)
    {
        const XmlNs *ns = (const XmlNs*)list->items[i];
        if (!xml_c14n_print_namespaces(xml_ns_prefix(ns), xml_ns_uri(ns), ctx)) break;
    }
}

/**
 * Prints out canonical namespace axis of the current node to the
 * buffer from C14N context as follows
 *
 * Canonical XML v 1.0 (http://www.w3.org/TR/xml-c14n)
 *
 * Namespace Axis
 * Consider a list L containing only namespace nodes in the
 * axis and in the node-set in lexicographic order (ascending). To begin
 * processing L, if the first node is not the default namespace node (a node
 * with no namespace URI and no local name), then generate a space followed
 * by xmlns="" if and only if the following conditions are met:
 *    - the element E that owns the axis is in the node-set
 *    - The nearest ancestor element of E in the node-set has a default
 *      namespace node in the node-set (default namespace nodes always
 *      have non-empty values in XPath)
 * The latter condition eliminates unnecessary occurrences of xmlns="" in
 * the canonical form since an element only receives an xmlns="" if its
 * default namespace is empty and if it has an immediate parent in the
 * canonical form that has a non-empty default namespace. To finish
 * processing  L, simply process every namespace node in L, except omit
 * namespace node with local name xml, which defines the xml prefix,
 * if its string value is http://www.w3.org/XML/1998/namespace.
 */
// xmlC14NProcessNamespacesAxis
static int xml_c14n_process_namespaces_axis(XmlC14NCtx *ctx, const XMQNode *cur, int visible)
{
    int already_rendered;
    int has_empty_ns = 0;

    if (ctx == NULL || cur == NULL || xml_node_kind(cur) != XML_DOM_ELEMENT)
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    // Create a sorted list to store element namespaces.
    XmlC14NList *list = xml_c14n_list_create(xml_c14n_ns_compare);

    // Check all namespaces.
    for (const XMQNode *n = cur; n != NULL && xml_node_kind(n) == XML_DOM_ELEMENT; n = xml_node_parent(n))
    {
        for (const XmlNs *ns = xml_node_first_ns_decl(n); ns != NULL; ns = xml_ns_next_decl(ns))
        {
            const XmlNs *tmp = xml_c14n_search_ns(cur, xml_ns_prefix(ns));

            if (tmp == ns && !xml_c14n_is_xml_ns(ns) && xml_c14n_is_visible(ctx, NULL, ns, cur))
            {
                already_rendered = xml_c14n_visible_ns_stack_find(ctx->ns_rendered, xml_ns_prefix(ns), xml_ns_uri(ns));
                if (visible)
                {
                    if (xml_c14n_visible_ns_stack_add(ctx->ns_rendered, ns, cur) < 0)
                    {
                        xml_c14n_err_memory(ctx);
                        goto error;
                    }
                }
                if (!already_rendered)
                {
                    xml_c14n_list_insert(list, ns);
                }
                if (xml_c14n_strlen(xml_ns_prefix(ns)) == 0)
                {
                    has_empty_ns = 1;
                }
            }
        }
    }

    /* If the first node is not the default namespace node (a node with no
       namespace URI and no local name), then generate a space followed by
       xmlns="" if and only if the following conditions are met:
        - the element E that owns the axis is in the node-set
        - the nearest ancestor element of E in the node-set has a default
          namespace node in the node-set (default namespace nodes always
          have non-empty values in XPath) */
    if (visible && !has_empty_ns)
    {
        if (!xml_c14n_visible_ns_stack_find(ctx->ns_rendered, NULL, NULL))
        {
            xml_c14n_print_namespaces(NULL, NULL, ctx);
        }
    }

    // Print out all elements from list.
    xml_c14n_print_namespaces_list(list, ctx);

error:
    xml_c14n_list_delete(list);
    return 0;
}

/**
 * Prints out exclusive canonical namespace axis of the current node to the
 * buffer from C14N context as follows
 *
 * Exclusive XML Canonicalization
 * http://www.w3.org/TR/xml-exc-c14n
 *
 * If the element node is in the XPath subset then output the node in
 * accordance with Canonical XML except for namespace nodes which are
 * rendered as follows:
 *
 * 1. Render each namespace node iff:
 *    * it is visibly utilized by the immediate parent element or one of
 *      its attributes, or is present in InclusiveNamespaces PrefixList, and
 *    * its prefix and value do not appear in ns_rendered. ns_rendered is
 *      obtained by popping the state stack in order to obtain a list of
 *      prefixes and their values which have already been rendered by
 *      an output ancestor of the namespace node's parent element.
 * 2. Append the rendered namespace node to the list ns_rendered of namespace
 * nodes rendered by output ancestors. Push ns_rendered on state stack and
 * recurse.
 * 3. After the recursion returns, pop thestate stack.
 */
// xmlExcC14NProcessNamespacesAxis
static int xml_exc_c14n_process_namespaces_axis(XmlC14NCtx *ctx, const XMQNode *cur, int visible)
{
    const XmlNs *ns;
    int already_rendered;
    int has_empty_ns = 0;
    int has_visibly_utilized_empty_ns = 0;
    int has_empty_ns_in_inclusive_list = 0;

    if (ctx == NULL || cur == NULL || xml_node_kind(cur) != XML_DOM_ELEMENT)
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    if (!xml_c14n_is_exclusive(ctx))
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    // Create a sorted list to store element namespaces.
    XmlC14NList *list = xml_c14n_list_create(xml_c14n_ns_compare);

    /* Process inclusive namespaces: all namespace nodes appearing on inclusive ns list are
       handled as provided in Canonical XML. */
    if (ctx->inclusive_ns_prefixes != NULL)
    {
        for (int i = 0; ctx->inclusive_ns_prefixes[i] != NULL; ++i)
        {
            const char *prefix = ctx->inclusive_ns_prefixes[i];
            // Special values for namespace with empty prefix.
            if (xml_c14n_xml_str_equal(prefix, "#default") || xml_c14n_xml_str_equal(prefix, ""))
            {
                prefix = NULL;
                has_empty_ns_in_inclusive_list = 1;
            }

            ns = xml_c14n_search_ns(cur, prefix);
            if (ns != NULL && !xml_c14n_is_xml_ns(ns) && xml_c14n_is_visible(ctx, NULL, ns, cur))
            {
                already_rendered = xml_c14n_visible_ns_stack_find(ctx->ns_rendered, xml_ns_prefix(ns), xml_ns_uri(ns));
                if (visible)
                {
                    if (xml_c14n_visible_ns_stack_add(ctx->ns_rendered, ns, cur) < 0)
                    {
                        xml_c14n_err_memory(ctx);
                        goto error;
                    }
                }
                if (!already_rendered)
                {
                    xml_c14n_list_insert(list, ns);
                }
                if (xml_c14n_strlen(xml_ns_prefix(ns)) == 0)
                {
                    has_empty_ns = 1;
                }
            }
        }
    }

    // Add node namespace.
    if (xml_node_ns(cur) != NULL)
    {
        ns = xml_node_ns(cur);
    }
    else
    {
        ns = xml_c14n_search_ns(cur, NULL);
        has_visibly_utilized_empty_ns = 1;
    }
    if (ns != NULL && !xml_c14n_is_xml_ns(ns))
    {
        if (visible && xml_c14n_is_visible(ctx, NULL, ns, cur))
        {
            if (!xml_exc_c14n_visible_ns_stack_find(ctx->ns_rendered, xml_ns_prefix(ns), xml_ns_uri(ns), ctx))
            {
                xml_c14n_list_insert(list, ns);
            }
        }
        if (visible)
        {
            if (xml_c14n_visible_ns_stack_add(ctx->ns_rendered, ns, cur) < 0)
            {
                xml_c14n_err_memory(ctx);
                goto error;
            }
        }
        if (xml_c14n_strlen(xml_ns_prefix(ns)) == 0)
        {
            has_empty_ns = 1;
        }
    }

    // Add attributes.
    for (const XMQAttr *attr = xml_node_first_attr(cur); attr != NULL; attr = xml_attr_next(attr))
    {
        /* We need to check that attribute is visible and has non default namespace
           (XML Namespaces: "default namespaces do not apply directly to attributes"). */
        const XmlNs *ans = xml_node_ns(xml_attr_node((XMQAttr*)attr));
        if (ans != NULL && !xml_c14n_is_xml_ns(ans) &&
            xml_c14n_is_visible(ctx, xml_attr_node((XMQAttr*)attr), NULL, cur))
        {
            already_rendered = xml_exc_c14n_visible_ns_stack_find(ctx->ns_rendered, xml_ns_prefix(ans), xml_ns_uri(ans), ctx);
            if (xml_c14n_visible_ns_stack_add(ctx->ns_rendered, ans, cur) < 0)
            {
                xml_c14n_err_memory(ctx);
                goto error;
            }
            if (!already_rendered && visible)
            {
                xml_c14n_list_insert(list, ans);
            }
            if (xml_c14n_strlen(xml_ns_prefix(ans)) == 0)
            {
                has_empty_ns = 1;
            }
        }
        else if (ans != NULL && xml_c14n_strlen(xml_ns_prefix(ans)) == 0 && xml_c14n_strlen(xml_ns_uri(ans)) == 0)
        {
            has_visibly_utilized_empty_ns = 1;
        }
    }

    // Process xmlns="".
    if (visible && has_visibly_utilized_empty_ns && !has_empty_ns && !has_empty_ns_in_inclusive_list)
    {
        already_rendered = xml_exc_c14n_visible_ns_stack_find(ctx->ns_rendered, NULL, NULL, ctx);
        if (!already_rendered)
        {
            xml_c14n_print_namespaces(NULL, NULL, ctx);
        }
    }
    else if (visible && !has_empty_ns && has_empty_ns_in_inclusive_list)
    {
        if (!xml_c14n_visible_ns_stack_find(ctx->ns_rendered, NULL, NULL))
        {
            xml_c14n_print_namespaces(NULL, NULL, ctx);
        }
    }

    // Print out all elements from list.
    xml_c14n_print_namespaces_list(list, ctx);

error:
    xml_c14n_list_delete(list);
    return 0;
}

/** Checks whether the attribute is in the predefined xml namespace. */
// xmlC14NIsXmlAttr
static int xml_c14n_is_xml_attr(const XmlC14NAttr *attr)
{
    return attr->ns != NULL && xml_c14n_is_xml_ns(attr->ns) != 0;
}

/** Compares two attributes: -1 if attr1 < attr2, 0 if equal, 1 if attr1 > attr2. */
// xmlC14NAttrsCompare
static int xml_c14n_attrs_compare(const void *data1, const void *data2)
{
    const XmlC14NAttr *attr1 = (const XmlC14NAttr*)data1;
    const XmlC14NAttr *attr2 = (const XmlC14NAttr*)data2;
    int ret = 0;

    // Simple cases.
    if (attr1 == attr2) return 0;
    if (attr1 == NULL) return -1;
    if (attr2 == NULL) return 1;
    if (attr1->ns == attr2->ns)
    {
        return xml_c14n_xml_strcmp(attr1->name, attr2->name);
    }

    /* Attributes in the default namespace are first because the default namespace is not
       applied to unqualified attributes. */
    if (attr1->ns == NULL) return -1;
    if (attr2->ns == NULL) return 1;
    if (xml_ns_prefix(attr1->ns) == NULL) return -1;
    if (xml_ns_prefix(attr2->ns) == NULL) return 1;

    ret = xml_c14n_xml_strcmp(xml_ns_uri(attr1->ns), xml_ns_uri(attr2->ns));
    if (ret == 0)
    {
        ret = xml_c14n_xml_strcmp(attr1->name, attr2->name);
    }
    return ret;
}

/** The value of an attribute with the entity references expanded (xmlNodeListGetString(doc,
    attr->children, 1)), malloced. */
static char *xml_c14n_attr_value(const XmlC14NAttr *attr)
{
    if (attr->value) return strdup(attr->value);
    return xml_node_string_value(xml_attr_node((XMQAttr*)attr->attr));
}

/** Prints out canonical attribute of the current node to the buffer. */
// xmlC14NPrintAttrs
static int xml_c14n_print_attrs(const XmlC14NAttr *attr, XmlC14NCtx *ctx)
{
    if (attr == NULL || ctx == NULL)
    {
        xml_c14n_err_param(ctx);
        return 0;
    }

    membuffer_append(ctx->buf, " ");
    if (attr->ns != NULL && xml_c14n_strlen(xml_ns_prefix(attr->ns)) > 0)
    {
        membuffer_append(ctx->buf, xml_ns_prefix(attr->ns));
        membuffer_append(ctx->buf, ":");
    }
    membuffer_append(ctx->buf, attr->name);
    membuffer_append(ctx->buf, "=\"");

    char *value = xml_c14n_attr_value(attr);
    if (value != NULL)
    {
        char *buffer = xml_c11n_normalize_attr(value);
        free(value);
        membuffer_append(ctx->buf, buffer);
        free(buffer);
    }
    membuffer_append(ctx->buf, "\"");
    return 1;
}

/** A new entry for the attribute list, freed by xml_c14n_free_attrs. */
static XmlC14NAttr *xml_c14n_new_attr(const XMQAttr *attr, XmlC14NAttr ***all, size_t *num)
{
    XmlC14NAttr *a = (XmlC14NAttr*)calloc(1, sizeof(XmlC14NAttr));
    a->attr = attr;
    a->ns = attr ? xml_node_ns(xml_attr_node((XMQAttr*)attr)) : NULL;
    a->name = attr ? xml_attr_name(attr) : NULL;
    *all = (XmlC14NAttr**)realloc(*all, (*num + 1) * sizeof(XmlC14NAttr*));
    (*all)[(*num)++] = a;
    return a;
}

static void xml_c14n_free_attrs(XmlC14NAttr **all, size_t num)
{
    for (size_t i = 0; i < num; ++i)
    {
        free(all[i]->value);
        free(all[i]);
    }
    free(all);
}

/** xmlHasNsProp(cur, name, ns) */
static const XMQAttr *xml_c14n_has_ns_prop(const XMQNode *cur, const char *name, const char *ns)
{
    if (cur == NULL || xml_node_kind(cur) != XML_DOM_ELEMENT) return NULL;
    for (const XMQAttr *a = xml_node_first_attr(cur); a; a = xml_attr_next(a))
    {
        const XmlNs *ans = xml_node_ns(xml_attr_node((XMQAttr*)a));
        if (!xml_c14n_xml_str_equal(xml_attr_name(a), name)) continue;
        if (ns == NULL ? ans == NULL : (ans != NULL && xml_c14n_xml_str_equal(xml_ns_uri(ans), ns))) return a;
    }
    return NULL;
}

/** Finds an attribute in a hidden parent node, NULL if not found. */
// xmlC14NFindHiddenParentAttr
static const XMQAttr *xml_c14n_find_hidden_parent_attr(XmlC14NCtx *ctx, const XMQNode *cur, const char *name, const char *ns)
{
    while (cur != NULL && !xml_c14n_is_visible(ctx, cur, NULL, xml_node_parent(cur)))
    {
        const XMQAttr *res = xml_c14n_has_ns_prop(cur, name, ns);
        if (res != NULL) return res;
        cur = xml_node_parent(cur);
    }
    return NULL;
}

/** Fixes up the xml:base attribute, returns the new attribute (value set) or NULL. */
// xmlC14NFixupBaseAttr
static XmlC14NAttr *xml_c14n_fixup_base_attr(XmlC14NCtx *ctx, const XMQAttr *xml_base_attr, XmlC14NAttr ***all, size_t *num)
{
    char *res = NULL;
    const XMQNode *cur;
    char *tmp_str;
    char *tmp_str2;
    size_t tmp_str_len;

    if (ctx == NULL || xml_base_attr == NULL || xml_attr_owner(xml_base_attr) == NULL)
    {
        xml_c14n_err_param(ctx);
        return NULL;
    }

    // Start from current value.
    res = xml_node_string_value(xml_attr_node((XMQAttr*)xml_base_attr));

    // Go up the stack until we find a node that we rendered already.
    cur = xml_node_parent(xml_attr_owner(xml_base_attr));
    while (cur != NULL && !xml_c14n_is_visible(ctx, cur, NULL, xml_node_parent(cur)))
    {
        const XMQAttr *attr = xml_c14n_has_ns_prop(cur, "base", XML_C14N_XML_NAMESPACE);
        if (attr != NULL)
        {
            // Get attr value.
            tmp_str = xml_node_string_value(xml_attr_node((XMQAttr*)attr));

            /* We need to add '/' if our current base uri ends with '..' or '.'
               to ensure that we are forced to go "up" all the time. */
            tmp_str_len = strlen(tmp_str);
            if (tmp_str_len > 1 && tmp_str[tmp_str_len - 2] == '.')
            {
                tmp_str = (char*)realloc(tmp_str, tmp_str_len + 2);
                strcat(tmp_str, "/");
            }

            // Build uri.
            int code = xml_uri_build_safe(res, tmp_str, &tmp_str2);
            if (code != 0)
            {
                free(tmp_str);
                free(res);
                if (code < 0) xml_c14n_err_memory(ctx);
                else xml_c14n_err(ctx, XML_C14N_ERR_INVALID_URI, "processing xml:base attribute - can't construct uri");
                return NULL;
            }

            // Cleanup and set the new res.
            free(tmp_str);
            free(res);
            res = tmp_str2;
        }

        // Next.
        cur = xml_node_parent(cur);
    }

    // Check if result uri is empty or not.
    if (res == NULL || !strcmp(res, ""))
    {
        free(res);
        return NULL;
    }

    // Create and return the new attribute node.
    XmlC14NAttr *attr = xml_c14n_new_attr(NULL, all, num);
    attr->ns = xml_node_ns(xml_attr_node((XMQAttr*)xml_base_attr));
    attr->name = "base";
    attr->value = res;
    return attr;
}

/**
 * Prints out canonical attribute axis of the current node to the
 * buffer from C14N context as follows
 *
 * Canonical XML v 1.0 (http://www.w3.org/TR/xml-c14n)
 *
 * Attribute Axis
 * In lexicographic order (ascending), process each node that
 * is in the element's attribute axis and in the node-set.
 *
 * The processing of an element node E MUST be modified slightly
 * when an XPath node-set is given as input and the element's
 * parent is omitted from the node-set.
 *
 * Exclusive XML Canonicalization v 1.0 (http://www.w3.org/TR/xml-exc-c14n)
 *
 * Canonical XML applied to a document subset requires the search of the
 * ancestor nodes of each orphan element node for attributes in the xml
 * namespace, such as xml:lang and xml:space. These are copied into the
 * element node except if a declaration of the same attribute is already
 * in the attribute axis of the element (whether or not it is included in
 * the document subset). This search and copying are omitted from the
 * Exclusive XML Canonicalization method.
 */
// xmlC14NProcessAttrsAxis
static int xml_c14n_process_attrs_axis(XmlC14NCtx *ctx, const XMQNode *cur, int parent_visible)
{
    XmlC14NAttr **all = NULL;
    size_t num = 0;

    // Special processing for 1.1 spec.
    const XMQAttr *xml_base_attr = NULL;
    const XMQAttr *xml_lang_attr = NULL;
    const XMQAttr *xml_space_attr = NULL;

    if (ctx == NULL || cur == NULL || xml_node_kind(cur) != XML_DOM_ELEMENT)
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    // Create a sorted list to store element attributes.
    XmlC14NList *list = xml_c14n_list_create(xml_c14n_attrs_compare);

    switch (ctx->mode)
    {
    case XML_C14N_MODE_1_0:
        /* The processing of an element node E MUST be modified slightly when an XPath node-set is
           given as input and the element's parent is omitted from the node-set. The method for processing
           the attribute axis of an element E in the node-set is enhanced. All element nodes along E's
           ancestor axis are examined for nearest occurrences of attributes in the xml namespace, such
           as xml:lang and xml:space (whether or not they are in the node-set). From this list of attributes,
           remove any that are in E's attribute axis (whether or not they are in the node-set). Then,
           lexicographically merge this attribute list with the nodes of E's attribute axis that are in
           the node-set. The result of visiting the attribute axis is computed by processing the attribute
           nodes in this merged attribute list. */

        // Add all visible attributes from current node.
        for (const XMQAttr *attr = xml_node_first_attr(cur); attr != NULL; attr = xml_attr_next(attr))
        {
            // Check that attribute is visible.
            if (xml_c14n_is_visible(ctx, xml_attr_node((XMQAttr*)attr), NULL, cur))
            {
                xml_c14n_list_insert(list, xml_c14n_new_attr(attr, &all, &num));
            }
        }

        // Handle xml attributes.
        if (parent_visible && xml_node_parent(cur) != NULL &&
            !xml_c14n_is_visible(ctx, xml_node_parent(cur), NULL, xml_node_parent(xml_node_parent(cur))))
        {
            // If XPath node-set is not specified then the parent is always visible!
            const XMQNode *tmp = xml_node_parent(cur);
            while (tmp != NULL && xml_node_kind(tmp) == XML_DOM_ELEMENT)
            {
                for (const XMQAttr *attr = xml_node_first_attr(tmp); attr != NULL; attr = xml_attr_next(attr))
                {
                    XmlC14NAttr probe = { attr, xml_node_ns(xml_attr_node((XMQAttr*)attr)), xml_attr_name(attr), NULL };
                    if (xml_c14n_is_xml_attr(&probe) != 0)
                    {
                        if (xml_c14n_list_search(list, &probe) == NULL)
                        {
                            xml_c14n_list_insert(list, xml_c14n_new_attr(attr, &all, &num));
                        }
                    }
                }
                tmp = xml_node_parent(tmp);
            }
        }
        break;

    case XML_C14N_MODE_EXCLUSIVE_1_0:
        /* Attributes in the XML namespace, such as xml:lang and xml:space
           are not imported into orphan nodes of the document subset. */

        // Add all visible attributes from current node.
        for (const XMQAttr *attr = xml_node_first_attr(cur); attr != NULL; attr = xml_attr_next(attr))
        {
            // Check that attribute is visible.
            if (xml_c14n_is_visible(ctx, xml_attr_node((XMQAttr*)attr), NULL, cur))
            {
                xml_c14n_list_insert(list, xml_c14n_new_attr(attr, &all, &num));
            }
        }
        // Do nothing special for xml attributes.
        break;

    case XML_C14N_MODE_1_1:
        /* The processing of an element node E MUST be modified slightly when an XPath node-set is
           given as input and some of the element's ancestors are omitted from the node-set.

           Simple inheritable attributes are attributes that have a value that requires at most a simple
           redeclaration. This redeclaration is done by supplying a new value in the child axis. The
           redeclaration of a simple inheritable attribute A contained in one of E's ancestors is done
           by supplying a value to an attribute Ae inside E with the same name. Simple inheritable attributes
           are xml:lang and xml:space.

           The method for processing the attribute axis of an element E in the node-set is hence enhanced.
           All element nodes along E's ancestor axis are examined for the nearest occurrences of simple
           inheritable attributes in the xml namespace, such as xml:lang and xml:space (whether or not they
           are in the node-set). From this list of attributes, any simple inheritable attributes that are
           already in E's attribute axis (whether or not they are in the node-set) are removed. Then,
           lexicographically merge this attribute list with the nodes of E's attribute axis that are in
           the node-set. The result of visiting the attribute axis is computed by processing the attribute
           nodes in this merged attribute list.

           The xml:id attribute is not a simple inheritable attribute and no processing of these attributes is
           performed.

           The xml:base attribute is not a simple inheritable attribute and requires special processing beyond
           a simple redeclaration.

           Attributes in the XML namespace other than xml:base, xml:id, xml:lang, and xml:space MUST be processed
           as ordinary attributes. */

        // Add all visible attributes from current node.
        for (const XMQAttr *attr = xml_node_first_attr(cur); attr != NULL; attr = xml_attr_next(attr))
        {
            XmlC14NAttr probe = { attr, xml_node_ns(xml_attr_node((XMQAttr*)attr)), xml_attr_name(attr), NULL };
            // Special processing for XML attribute kiks in only when we have invisible parents.
            if (!parent_visible || xml_c14n_is_xml_attr(&probe) == 0)
            {
                // Check that attribute is visible.
                if (xml_c14n_is_visible(ctx, xml_attr_node((XMQAttr*)attr), NULL, cur))
                {
                    xml_c14n_list_insert(list, xml_c14n_new_attr(attr, &all, &num));
                }
            }
            else
            {
                int matched = 0;

                // Check for simple inheritance attributes.
                if (!matched && xml_lang_attr == NULL && xml_c14n_xml_str_equal(xml_attr_name(attr), "lang"))
                {
                    xml_lang_attr = attr;
                    matched = 1;
                }
                if (!matched && xml_space_attr == NULL && xml_c14n_xml_str_equal(xml_attr_name(attr), "space"))
                {
                    xml_space_attr = attr;
                    matched = 1;
                }

                // Check for base attr.
                if (!matched && xml_base_attr == NULL && xml_c14n_xml_str_equal(xml_attr_name(attr), "base"))
                {
                    xml_base_attr = attr;
                    matched = 1;
                }

                // Otherwise, it is a normal attribute, so just check if it is visible.
                if (!matched && xml_c14n_is_visible(ctx, xml_attr_node((XMQAttr*)attr), NULL, cur))
                {
                    xml_c14n_list_insert(list, xml_c14n_new_attr(attr, &all, &num));
                }
            }
        }

        // Special processing for XML attribute kiks in only when we have invisible parents.
        if (parent_visible)
        {
            // Simple inheritance attributes - copy.
            if (xml_lang_attr == NULL)
            {
                xml_lang_attr = xml_c14n_find_hidden_parent_attr(ctx, xml_node_parent(cur), "lang", XML_C14N_XML_NAMESPACE);
            }
            if (xml_lang_attr != NULL)
            {
                xml_c14n_list_insert(list, xml_c14n_new_attr(xml_lang_attr, &all, &num));
            }
            if (xml_space_attr == NULL)
            {
                xml_space_attr = xml_c14n_find_hidden_parent_attr(ctx, xml_node_parent(cur), "space", XML_C14N_XML_NAMESPACE);
            }
            if (xml_space_attr != NULL)
            {
                xml_c14n_list_insert(list, xml_c14n_new_attr(xml_space_attr, &all, &num));
            }

            // Base uri attribute - fix up.
            if (xml_base_attr == NULL)
            {
                // If we don't have base uri attribute, check if we have a "hidden" one above.
                xml_base_attr = xml_c14n_find_hidden_parent_attr(ctx, xml_node_parent(cur), "base", XML_C14N_XML_NAMESPACE);
            }
            if (xml_base_attr != NULL)
            {
                XmlC14NAttr *fixed = xml_c14n_fixup_base_attr(ctx, xml_base_attr, &all, &num);
                if (fixed != NULL)
                {
                    xml_c14n_list_insert(list, fixed);
                }
            }
        }
        break;
    }

    // Print out all elements from list.
    for (size_t i = 0; i < list->num; ++i)
    {
        if (!xml_c14n_print_attrs((const XmlC14NAttr*)list->items[i], ctx)) break;
    }

    // Cleanup.
    xml_c14n_free_attrs(all, num);
    xml_c14n_list_delete(list);
    return 0;
}

/** Checks that current element node has no relative namespaces defined, 0 if so or -1 otherwise. */
// xmlC14NCheckForRelativeNamespaces
static int xml_c14n_check_for_relative_namespaces(XmlC14NCtx *ctx, const XMQNode *cur)
{
    if (ctx == NULL || cur == NULL || xml_node_kind(cur) != XML_DOM_ELEMENT)
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    for (const XmlNs *ns = xml_node_first_ns_decl(cur); ns != NULL; ns = xml_ns_next_decl(ns))
    {
        if (xml_c14n_strlen(xml_ns_uri(ns)) > 0)
        {
            XmlURI *uri = NULL;
            int code = xml_uri_parse_safe(xml_ns_uri(ns), &uri);
            if (uri == NULL)
            {
                if (code < 0) xml_c14n_err_memory(ctx);
                else xml_c14n_err(ctx, XML_C14N_ERR_INVALID_URI, "parsing namespace uri");
                return -1;
            }
            if (xml_c14n_strlen(uri->scheme) == 0)
            {
                xml_c14n_err_relative_namespace(ctx, uri->scheme);
                xml_uri_free(uri);
                return -1;
            }
            xml_uri_free(uri);
        }
    }
    return 0;
}

static void xml_c14n_write_qname(XmlC14NCtx *ctx, const XMQNode *cur)
{
    const XmlNs *ns = xml_node_ns(cur);
    if (ns != NULL && xml_c14n_strlen(xml_ns_prefix(ns)) > 0)
    {
        membuffer_append(ctx->buf, xml_ns_prefix(ns));
        membuffer_append(ctx->buf, ":");
    }
    membuffer_append(ctx->buf, xml_node_name(cur));
}

/**
 * Canonical XML v 1.0 (http://www.w3.org/TR/xml-c14n)
 *
 * Element Nodes
 * If the element is not in the node-set, then the result is obtained
 * by processing the namespace axis, then the attribute axis, then
 * processing the child nodes of the element that are in the node-set
 * (in document order). If the element is in the node-set, then the result
 * is an open angle bracket (<), the element QName, the result of
 * processing the namespace axis, the result of processing the attribute
 * axis, a close angle bracket (>), the result of processing the child
 * nodes of the element that are in the node-set (in document order), an
 * open angle bracket, a forward slash (/), the element QName, and a close
 * angle bracket.
 */
// xmlC14NProcessElementNode
static int xml_c14n_process_element_node(XmlC14NCtx *ctx, const XMQNode *cur, int visible)
{
    int ret;
    XmlC14NVisibleNsStack state;
    int parent_is_doc = 0;

    if (ctx == NULL || cur == NULL || xml_node_kind(cur) != XML_DOM_ELEMENT)
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    /* Check relative relative namespaces: implementations of XML canonicalization MUST report an
       operation failure on documents containing relative namespace URIs. */
    if (xml_c14n_check_for_relative_namespaces(ctx, cur) < 0) return -1;

    // Save ns_rendered stack position.
    memset(&state, 0, sizeof(state));
    xml_c14n_visible_ns_stack_save(ctx->ns_rendered, &state);

    if (visible)
    {
        if (ctx->parent_is_doc)
        {
            // Save this flag into the stack.
            parent_is_doc = ctx->parent_is_doc;
            ctx->parent_is_doc = 0;
            ctx->pos = XMLC14N_INSIDE_DOCUMENT_ELEMENT;
        }
        membuffer_append(ctx->buf, "<");
        xml_c14n_write_qname(ctx, cur);
    }

    if (!xml_c14n_is_exclusive(ctx)) ret = xml_c14n_process_namespaces_axis(ctx, cur, visible);
    else ret = xml_exc_c14n_process_namespaces_axis(ctx, cur, visible);
    if (ret < 0) return -1;
    if (visible)
    {
        xml_c14n_visible_ns_stack_shift(ctx->ns_rendered);
    }

    ret = xml_c14n_process_attrs_axis(ctx, cur, visible);
    if (ret < 0) return -1;

    if (visible)
    {
        membuffer_append(ctx->buf, ">");
    }
    if (xml_node_first_child(cur) != NULL)
    {
        ret = xml_c14n_process_node_list(ctx, xml_node_first_child(cur));
        if (ret < 0) return -1;
    }
    if (visible)
    {
        membuffer_append(ctx->buf, "</");
        xml_c14n_write_qname(ctx, cur);
        membuffer_append(ctx->buf, ">");
        if (parent_is_doc)
        {
            // Restore this flag from the stack for next node.
            ctx->parent_is_doc = parent_is_doc;
            ctx->pos = XMLC14N_AFTER_DOCUMENT_ELEMENT;
        }
    }

    // Restore ns_rendered stack position.
    xml_c14n_visible_ns_stack_restore(ctx->ns_rendered, &state);
    return 0;
}

/** Writes the normalized text, or reports a memory error. */
static int xml_c14n_write_normalized(XmlC14NCtx *ctx, char *buffer)
{
    if (buffer == NULL)
    {
        xml_c14n_err_memory(ctx);
        return -1;
    }
    membuffer_append(ctx->buf, buffer);
    free(buffer);
    return 0;
}

// xmlC14NProcessNode
static int xml_c14n_process_node(XmlC14NCtx *ctx, const XMQNode *cur)
{
    int ret = 0;
    int visible;

    if (ctx == NULL || cur == NULL)
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    visible = xml_c14n_is_visible(ctx, cur, NULL, xml_node_parent(cur));
    switch (xml_node_kind(cur))
    {
    case XML_DOM_ELEMENT:
        ret = xml_c14n_process_element_node(ctx, cur, visible);
        break;
    case XML_DOM_CDATA:
    case XML_DOM_TEXT:
        /* Text Nodes
           the string value, except all ampersands are replaced
           by &amp;, all open angle brackets (<) are replaced by &lt;, all closing
           angle brackets (>) are replaced by &gt;, and all #xD characters are
           replaced by &#xD;. */
        // Cdata sections are processed as text nodes.
        if (visible && xml_node_content(cur) != NULL)
        {
            if (xml_c14n_write_normalized(ctx, xml_c11n_normalize_text(xml_node_content(cur))) < 0) return -1;
        }
        break;
    case XML_DOM_PI:
        /* Processing Instruction (PI) Nodes-
           The opening PI symbol (<?), the PI target name of the node,
           a leading space and the string value if it is not empty, and
           the closing PI symbol (?>). If the string value is empty,
           then the leading space is not added. Also, a trailing #xA is
           rendered after the closing PI symbol for PI children of the
           root node with a lesser document order than the document
           element, and a leading #xA is rendered before the opening PI
           symbol of PI children of the root node with a greater document
           order than the document element. */
        if (visible)
        {
            if (ctx->pos == XMLC14N_AFTER_DOCUMENT_ELEMENT) membuffer_append(ctx->buf, "\x0A<?");
            else membuffer_append(ctx->buf, "<?");

            membuffer_append(ctx->buf, xml_node_name(cur));
            if (xml_node_content(cur) != NULL && *xml_node_content(cur) != '\0')
            {
                membuffer_append(ctx->buf, " ");
                if (xml_c14n_write_normalized(ctx, xml_c11n_normalize_pi(xml_node_content(cur))) < 0) return -1;
            }

            if (ctx->pos == XMLC14N_BEFORE_DOCUMENT_ELEMENT) membuffer_append(ctx->buf, "?>\x0A");
            else membuffer_append(ctx->buf, "?>");
        }
        break;
    case XML_DOM_COMMENT:
        /* Comment Nodes
           Nothing if generating canonical XML without  comments. For
           canonical XML with comments, generate the opening comment
           symbol (<!--), the string value of the node, and the
           closing comment symbol (-->). Also, a trailing #xA is rendered
           after the closing comment symbol for comment children of the
           root node with a lesser document order than the document
           element, and a leading #xA is rendered before the opening
           comment symbol of comment children of the root node with a
           greater document order than the document element. (Comment
           children of the root node represent comments outside of the
           top-level document element and outside of the document type
           declaration). */
        if (visible && ctx->with_comments)
        {
            if (ctx->pos == XMLC14N_AFTER_DOCUMENT_ELEMENT) membuffer_append(ctx->buf, "\x0A<!--");
            else membuffer_append(ctx->buf, "<!--");

            if (xml_node_content(cur) != NULL)
            {
                if (xml_c14n_write_normalized(ctx, xml_c11n_normalize_comment(xml_node_content(cur))) < 0) return -1;
            }

            if (ctx->pos == XMLC14N_BEFORE_DOCUMENT_ELEMENT) membuffer_append(ctx->buf, "-->\x0A");
            else membuffer_append(ctx->buf, "-->");
        }
        break;
    case XML_DOM_DOCUMENT:
        if (xml_node_first_child(cur) != NULL)
        {
            ctx->pos = XMLC14N_BEFORE_DOCUMENT_ELEMENT;
            ctx->parent_is_doc = 1;
            ret = xml_c14n_process_node_list(ctx, xml_node_first_child(cur));
        }
        break;

    case XML_DOM_ATTRIBUTE:
        xml_c14n_err_invalid_node(ctx, "XML_ATTRIBUTE_NODE", "processing node");
        return -1;
    case XML_DOM_NAMESPACE:
        xml_c14n_err_invalid_node(ctx, "XML_NAMESPACE_DECL", "processing node");
        return -1;
    case XML_DOM_ENTITY_REF:
        /* Not in libxml2: the dom keeps a character reference as a node (xmq does), it is text
           with the character. libxml2 has no such nodes since its parser always decodes them. */
        if (xml_node_name(cur) && xml_node_name(cur)[0] == '#')
        {
            if (visible)
            {
                char *c = xml_node_string_value(cur);
                int r = xml_c14n_write_normalized(ctx, xml_c11n_normalize_text(c));
                free(c);
                if (r < 0) return -1;
            }
            break;
        }
        xml_c14n_err_invalid_node(ctx, "XML_ENTITY_REF_NODE", "processing node");
        return -1;

    case XML_DOM_DTD:
    case XML_DOM_NOTATION_DECL:
    case XML_DOM_ELEMENT_DECL:
    case XML_DOM_ATTRIBUTE_DECL:
    case XML_DOM_ENTITY_DECL:
    case XML_DOM_PE_REF:
        // Should be ignored according to "W3C Canonical XML".
        break;
    default:
        xml_c14n_err_unknown_node(ctx, (int)xml_node_kind(cur), "processing node");
        return -1;
    }

    return ret;
}

/** Processes all nodes in the row starting from cur. */
// xmlC14NProcessNodeList
static int xml_c14n_process_node_list(XmlC14NCtx *ctx, const XMQNode *cur)
{
    int ret;

    if (ctx == NULL)
    {
        xml_c14n_err_param(ctx);
        return -1;
    }

    for (ret = 0; cur != NULL && ret >= 0; cur = xml_node_next(cur))
    {
        ret = xml_c14n_process_node(ctx, cur);
    }
    return ret;
}

/** Cleanups the C14N context object. */
// xmlC14NFreeCtx
static void xml_c14n_free_ctx(XmlC14NCtx *ctx)
{
    if (ctx == NULL)
    {
        xml_c14n_err_param(ctx);
        return;
    }
    if (ctx->ns_rendered != NULL)
    {
        xml_c14n_visible_ns_stack_destroy(ctx->ns_rendered);
    }
    free(ctx);
}

/** Creates new C14N context object to store C14N parameters. */
// xmlC14NNewCtx
static XmlC14NCtx *xml_c14n_new_ctx(XmlDom *doc, XmlC14NIsVisibleCallback is_visible_callback, void *user_data,
                                    XmlC14NMode mode, const char **inclusive_ns_prefixes, int with_comments,
                                    MemBuffer *buf, MemBuffer *errors)
{
    XmlC14NCtx *ctx = NULL;

    if (doc == NULL || buf == NULL)
    {
        xml_c14n_err_full(NULL, XML_C14N_ERR_ARGUMENT, errors, "Invalid argument\n");
        return NULL;
    }

    // Allocate a new xmlC14NCtx and fill the fields.
    ctx = (XmlC14NCtx*)calloc(1, sizeof(XmlC14NCtx));

    // Initialize C14N context.
    ctx->doc = doc;
    ctx->with_comments = with_comments;
    ctx->is_visible_callback = is_visible_callback;
    ctx->user_data = user_data;
    ctx->buf = buf;
    ctx->parent_is_doc = 1;
    ctx->pos = XMLC14N_BEFORE_DOCUMENT_ELEMENT;
    ctx->errors = errors;
    ctx->ns_rendered = xml_c14n_visible_ns_stack_create();

    // Set "mode" flag and remember list of inclusive prefixes for exclusive c14n.
    ctx->mode = mode;
    if (xml_c14n_is_exclusive(ctx))
    {
        ctx->inclusive_ns_prefixes = inclusive_ns_prefixes;
    }

    return ctx;
}

static int xml_c14n_return(int ret, MemBuffer *errors, char **error)
{
    if (error) *error = NULL;
    if (ret < 0 && error && membuffer_used(errors) > 0)
    {
        membuffer_append_null(errors);
        *error = free_membuffer_but_return_trimmed_content(errors);
        return ret;
    }
    free_membuffer_and_free_content(errors);
    return ret;
}

// xmlC14NExecute
int xml_c14n_execute(XmlDom *doc, XmlC14NIsVisibleCallback is_visible_callback, void *user_data,
                     int mode, const char **inclusive_ns_prefixes, int with_comments, MemBuffer *buf,
                     char **error)
{
    XmlC14NCtx *ctx;
    XmlC14NMode c14n_mode = XML_C14N_MODE_1_0;
    int ret;
    MemBuffer *errors = new_membuffer();

    if (buf == NULL || doc == NULL)
    {
        xml_c14n_err_full(NULL, XML_C14N_ERR_ARGUMENT, errors, "Invalid argument\n");
        return xml_c14n_return(-1, errors, error);
    }

    // For backward compatibility, we have to have "mode" as "int" and here we check that user gives valid value.
    switch (mode)
    {
    case XML_C14N_MODE_1_0:
    case XML_C14N_MODE_EXCLUSIVE_1_0:
    case XML_C14N_MODE_1_1:
        c14n_mode = (XmlC14NMode)mode;
        break;
    default:
        xml_c14n_err_full(NULL, XML_C14N_ERR_ARGUMENT, errors, "Invalid argument\n");
        return xml_c14n_return(-1, errors, error);
    }

    size_t start = membuffer_used(buf);
    ctx = xml_c14n_new_ctx(doc, is_visible_callback, user_data, c14n_mode, inclusive_ns_prefixes,
                           with_comments, buf, errors);
    if (ctx == NULL)
    {
        xml_c14n_err_full(NULL, XML_C14N_ERR_CREATE_CTXT, errors, "xmlC14NExecute: unable to create C14N context\n");
        return xml_c14n_return(-1, errors, error);
    }

    /* Root Node
       The root node is the parent of the top-level document element. The
       result of processing each of its child nodes that is in the node-set
       in document order. The root node does not generate a byte order mark,
       XML declaration, nor anything from within the document type
       declaration. */
    const XMQNode *children = xml_node_first_child(xml_dom_document(doc));
    if (children != NULL)
    {
        ret = xml_c14n_process_node_list(ctx, children);
        if (ret < 0)
        {
            xml_c14n_free_ctx(ctx);
            return xml_c14n_return(-1, errors, error);
        }
    }

    // The number of bytes written.
    ret = (int)(membuffer_used(buf) - start);

    // Cleanup.
    xml_c14n_free_ctx(ctx);
    return xml_c14n_return(ret, errors, error);
}

// xmlC14NDocSaveTo
int xml_c14n_doc_save_to(XmlDom *doc, const XmlXPathResult *nodes, int mode,
                         const char **inclusive_ns_prefixes, int with_comments, MemBuffer *buf, char **error)
{
    XmlC14NNodeSet *set = nodes ? xml_c14n_node_set_new(nodes) : NULL;
    int ret = xml_c14n_execute(doc, xml_c14n_is_node_in_nodeset, set, mode, inclusive_ns_prefixes,
                               with_comments, buf, error);
    xml_c14n_node_set_free(set);
    return ret;
}

// xmlC14NDocDumpMemory
int xml_c14n_doc_dump_memory(XmlDom *doc, const XmlXPathResult *nodes, int mode,
                             const char **inclusive_ns_prefixes, int with_comments, char **doc_txt_ptr,
                             char **error)
{
    if (doc_txt_ptr == NULL)
    {
        if (error) *error = strdup("Invalid argument\n");
        return -1;
    }
    *doc_txt_ptr = NULL;

    // Create memory buffer with UTF8 (default) encoding.
    MemBuffer *buf = new_membuffer();

    // Canonize document and write to buffer.
    int ret = xml_c14n_doc_save_to(doc, nodes, mode, inclusive_ns_prefixes, with_comments, buf, error);
    if (ret < 0)
    {
        free_membuffer_and_free_content(buf);
        return -1;
    }

    ret = (int)membuffer_used(buf);
    membuffer_append_null(buf);
    *doc_txt_ptr = free_membuffer_but_return_trimmed_content(buf);
    return ret;
}

/**
 * Converts a string to a canonical (normalized) format. The code is stolen
 * from xmlEscapeText. Added normalization of `\x09`, `\x0a`,
 * `\x0A` and the `mode` parameter.
 */
// xmlC11NNormalizeString
static char *xml_c11n_normalize_string(const char *input, XmlC14NNormalizationMode mode)
{
    if (input == NULL) return NULL;

    MemBuffer *out = new_membuffer();
    for (const char *cur = input; *cur != '\0'; cur++)
    {
        if (*cur == '<' && (mode == XMLC14N_NORMALIZE_ATTR || mode == XMLC14N_NORMALIZE_TEXT))
        {
            membuffer_append(out, "&lt;");
        }
        else if (*cur == '>' && mode == XMLC14N_NORMALIZE_TEXT)
        {
            membuffer_append(out, "&gt;");
        }
        else if (*cur == '&' && (mode == XMLC14N_NORMALIZE_ATTR || mode == XMLC14N_NORMALIZE_TEXT))
        {
            membuffer_append(out, "&amp;");
        }
        else if (*cur == '"' && mode == XMLC14N_NORMALIZE_ATTR)
        {
            membuffer_append(out, "&quot;");
        }
        else if (*cur == '\x09' && mode == XMLC14N_NORMALIZE_ATTR)
        {
            membuffer_append(out, "&#x9;");
        }
        else if (*cur == '\x0A' && mode == XMLC14N_NORMALIZE_ATTR)
        {
            membuffer_append(out, "&#xA;");
        }
        else if (*cur == '\x0D' && (mode == XMLC14N_NORMALIZE_ATTR || mode == XMLC14N_NORMALIZE_TEXT ||
                                    mode == XMLC14N_NORMALIZE_COMMENT || mode == XMLC14N_NORMALIZE_PI))
        {
            membuffer_append(out, "&#xD;");
        }
        else
        {
            // Works because on UTF-8, all extended sequences cannot result in bytes in the ASCII range.
            membuffer_append_char(out, *cur);
        }
    }
    membuffer_append_null(out);
    return free_membuffer_but_return_trimmed_content(out);
}

#undef XML_C14N_XML_NAMESPACE
#undef XML_C14N_NAMESPACES_DEFAULT
#undef XML_C14N_ERR_NO_MEMORY
#undef XML_C14N_ERR_ARGUMENT
#undef XML_C14N_ERR_INVALID_URI
#undef XML_C14N_ERR_CREATE_CTXT
#undef XML_C14N_ERR_REQUIRES_UTF8
#undef XML_C14N_ERR_CREATE_STACK
#undef XML_C14N_ERR_INVALID_NODE
#undef XML_C14N_ERR_UNKNOW_NODE
#undef XML_C14N_ERR_RELATIVE_NAMESPACE
#undef xml_c11n_normalize_attr
#undef xml_c11n_normalize_comment
#undef xml_c11n_normalize_pi
#undef xml_c11n_normalize_text
#undef xml_c14n_is_visible
#undef xml_c14n_is_exclusive

#endif // XML_C14N_MODULE
