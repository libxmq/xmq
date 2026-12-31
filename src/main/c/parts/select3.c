/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ

#include"always.h"
#include"permissions.h"
#include"select3.h"
#include"xml.h"
#include"xml_dom.h"
#include"xml_xpath31.h"
#include"xml_xslt30.h"
#include"xmq_internals.h"
#include<ctype.h>
#include<errno.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#endif

#ifdef SELECT3_MODULE

void xmq_add_uri_path(char *out, size_t size, const char *path)
{
    size_t o = strlen(out);
    for (const unsigned char *p = (const unsigned char*)path; *p && o + 4 < size; p++)
    {
        unsigned char c = *p == '\\' ? '/' : *p;
        if (isalnum(c) || strchr("-._~/:!$&'()*+,;=@", c)) out[o++] = (char)c;
        else o += (size_t)snprintf(out + o, size - o, "%%%02X", c);
    }
    out[o] = 0;
}

#ifdef XML_XPATH31_MODULE

/** How many compiled expressions an XMQXPath3 keeps, the oldest is replaced. */
#define SELECT3_MAX_QUERIES 64

/** A parameter, the external variable $Q{uri}local. */
typedef struct
{
    char *uri;       // NULL for no namespace.
    char *local;
    char *select;    // The expression of the value, or NULL when the value is the document.
    XMQDoc *doc;     // The document, which doc('xmq-param:NAME') returns, or NULL.
    char *doc_uri;
} Select3Param;

/** An expression that has been compiled. */
typedef struct
{
    char *xpath;
    Xp3Query *query;
} Select3Query;

struct XMQXPath3
{
    /** What the compiled expressions refer to. It points to the strings and arrays below. */
    Xp3Settings settings;
    XmlXPathNamespace *namespaces;
    size_t num_namespaces;
    Select3Param *params;
    size_t num_params;
    /** The parameters as the evaluator wants them, filled in before each evaluation. */
    Xp3Variable *variables;
    Xp3Document *documents;
    char *element_namespace;
    char *collation;
    char *base_uri;
    XMQPermissions *permissions;   // A copy, never NULL.
    Select3Query queries[SELECT3_MAX_QUERIES];
    size_t num_queries;
    size_t oldest_query;           // The next one to replace, when there are SELECT3_MAX_QUERIES.
};

struct XMQSequence
{
    /** NULL when the expression failed. */
    Xp3Result *result;
    /** The strings of the nodes that xmqSequenceString has returned, NULL until the first one. */
    char **strings;
    XMQStatus status;
    /** The error message, allocated, or NULL. */
    char *error;
    char code[16];
};

/** The compiled expressions refer to the namespaces, the collation..., so they are dropped when one of
    those is changed. */
static void select3_forget_queries(XMQXPath3 *xp)
{
    for (size_t i = 0; i < xp->num_queries; i++)
    {
        xp3_query_free(xp->queries[i].query);
        free(xp->queries[i].xpath);
    }
    xp->num_queries = 0;
    xp->oldest_query = 0;
}

XMQStatus xmqNewXPath3(XMQXPath3 **xp)
{
    if (!xp) return XMQ_ERROR_BAD_VALUE;
    *xp = (XMQXPath3*)calloc(1, sizeof(XMQXPath3));
    if (!*xp) return XMQ_ERROR_OOM;
    (*xp)->permissions = xmq_permissions_copy(NULL);
    if (!(*xp)->permissions)
    {
        free(*xp);
        *xp = NULL;
        return XMQ_ERROR_OOM;
    }
    // A map or an array has an element too, in the json mapping of xmq (D90).
    (*xp)->settings.maps_as_elements = true;
    (*xp)->settings.permissions = (*xp)->permissions;
#ifdef XML_XSLT30_MODULE
    (*xp)->settings.transform = xml_xslt30_fn_transform;
#endif
    return XMQ_OK;
}

void xmqFreeXPath3(XMQXPath3 *xp)
{
    if (!xp) return;
    select3_forget_queries(xp);
    for (size_t i = 0; i < xp->num_namespaces; i++)
    {
        free((char*)xp->namespaces[i].prefix);
        free((char*)xp->namespaces[i].uri);
    }
    free(xp->namespaces);
    for (size_t i = 0; i < xp->num_params; i++)
    {
        free(xp->params[i].uri);
        free(xp->params[i].local);
        free(xp->params[i].select);
        free(xp->params[i].doc_uri);
    }
    free(xp->params);
    free(xp->variables);
    free(xp->documents);
    free(xp->element_namespace);
    free(xp->collation);
    free(xp->base_uri);
    xmqFreePermissions(xp->permissions);
    free(xp);
}

void xmq_show_xpath3_maps(XMQXPath3 *xp)
{
    xp->settings.maps_as_elements = false;
}

XMQStatus xmqAddXPath3Namespace(XMQXPath3 *xp, const char *prefix, const char *uri)
{
    if (!xp || !prefix || !prefix[0] || !uri || !uri[0]) return XMQ_ERROR_BAD_VALUE;
    char *u = strdup(uri);
    if (!u) return XMQ_ERROR_OOM;
    for (size_t i = 0; i < xp->num_namespaces; i++)
    {
        if (strcmp(xp->namespaces[i].prefix, prefix)) continue;
        select3_forget_queries(xp);
        free((char*)xp->namespaces[i].uri);
        xp->namespaces[i].uri = u;
        return XMQ_OK;
    }
    char *p = strdup(prefix);
    // The compiled expressions refer to the array.
    select3_forget_queries(xp);
    XmlXPathNamespace *more = p ? (XmlXPathNamespace*)realloc(xp->namespaces, (xp->num_namespaces + 1) * sizeof(XmlXPathNamespace)) : NULL;
    if (!more)
    {
        free(p);
        free(u);
        return XMQ_ERROR_OOM;
    }
    xp->namespaces = more;
    more[xp->num_namespaces].prefix = p;
    more[xp->num_namespaces].uri = u;
    xp->settings.namespaces = more;
    xp->settings.num_namespaces = ++xp->num_namespaces;
    return XMQ_OK;
}

/** Find the parameter with the name, local or {uri}local, or add it. */
static XMQStatus select3_param(XMQXPath3 *xp, const char *name, Select3Param **param)
{
    const char *local = name;
    size_t uri_len = 0;
    if (name[0] == '{')
    {
        const char *end = strchr(name, '}');
        if (!end) return XMQ_ERROR_BAD_VALUE;
        uri_len = (size_t)(end - name) - 1;
        local = end + 1;
    }
    if (!local[0] || strpbrk(local, ":{}$ \t\r\n")) return XMQ_ERROR_BAD_VALUE;
    for (size_t i = 0; i < xp->num_params; i++)
    {
        Select3Param *p = &xp->params[i];
        if (strcmp(p->local, local) || (p->uri ? strlen(p->uri) : 0) != uri_len) continue;
        if (uri_len && strncmp(p->uri, name + 1, uri_len)) continue;
        *param = p;
        return XMQ_OK;
    }

    size_t n = xp->num_params + 1;
    Select3Param *params = (Select3Param*)realloc(xp->params, n * sizeof(Select3Param));
    if (params) xp->params = params;
    Xp3Variable *variables = (Xp3Variable*)realloc(xp->variables, n * sizeof(Xp3Variable));
    if (variables) xp->settings.variables = xp->variables = variables;
    Xp3Document *documents = (Xp3Document*)realloc(xp->documents, n * sizeof(Xp3Document));
    if (documents) xp->settings.documents = xp->documents = documents;
    if (!params || !variables || !documents) return XMQ_ERROR_OOM;

    Select3Param p;
    memset(&p, 0, sizeof(p));
    p.local = strdup(local);
    if (uri_len) p.uri = strndup(name + 1, uri_len);
    if (!p.local || (uri_len && !p.uri))
    {
        free(p.local);
        free(p.uri);
        return XMQ_ERROR_OOM;
    }
    params[xp->num_params] = p;
    *param = &params[xp->num_params];
    // The variables are found by their index, so the compiled expressions remain valid.
    memset(&variables[xp->num_params], 0, sizeof(Xp3Variable));
    variables[xp->num_params].uri = p.uri;
    variables[xp->num_params].local = p.local;
    // The value until there is one, and that of a document whose content has been taken.
    variables[xp->num_params].select = "()";
    xp->settings.num_variables = xp->num_params = n;
    return XMQ_OK;
}

XMQStatus xmqSetXPath3Param(XMQXPath3 *xp, const char *name, const char *value, bool is_xpath)
{
    if (!xp || !name || !value) return XMQ_ERROR_BAD_VALUE;
    char *select;
    if (is_xpath) select = strdup(value);
    else
    {
        // A string literal, where a ' is written twice.
        select = (char*)malloc(2 * strlen(value) + 3);
        if (select)
        {
            char *o = select;
            *o++ = '\'';
            for (const char *p = value; *p; p++)
            {
                if (*p == '\'') *o++ = '\'';
                *o++ = *p;
            }
            *o++ = '\'';
            *o = 0;
        }
    }
    if (!select) return XMQ_ERROR_OOM;
    Select3Param *p = NULL;
    XMQStatus rc = select3_param(xp, name, &p);
    if (rc != XMQ_OK)
    {
        free(select);
        return rc;
    }
    free(p->select);
    p->select = select;
    return XMQ_OK;
}

XMQStatus xmqSetXPath3ParamDoc(XMQXPath3 *xp, const char *name, XMQDoc *doc)
{
    if (!xp || !name || !doc) return XMQ_ERROR_BAD_VALUE;
    size_t len = strlen(name) + sizeof("xmq-param:");
    char *uri = (char*)malloc(len);
    if (!uri) return XMQ_ERROR_OOM;
    snprintf(uri, len, "xmq-param:%s", name);
    Select3Param *p = NULL;
    XMQStatus rc = select3_param(xp, name, &p);
    if (rc != XMQ_OK)
    {
        free(uri);
        return rc;
    }
    free(p->select);
    p->select = NULL;
    free(p->doc_uri);
    p->doc_uri = uri;
    p->doc = doc;
    return XMQ_OK;
}

/** Replace a string of the settings, NULL for none. */
static XMQStatus select3_set_string(XMQXPath3 *xp, char **string, const char **setting, const char *value)
{
    char *s = NULL;
    if (value)
    {
        s = strdup(value);
        if (!s) return XMQ_ERROR_OOM;
    }
    select3_forget_queries(xp);
    free(*string);
    *string = s;
    *setting = s;
    return XMQ_OK;
}

XMQStatus xmqSetXPath3ElementNamespace(XMQXPath3 *xp, const char *uri)
{
    if (!xp) return XMQ_ERROR_BAD_VALUE;
    return select3_set_string(xp, &xp->element_namespace, &xp->settings.default_element_namespace, uri);
}

XMQStatus xmqSetXPath3Collation(XMQXPath3 *xp, const char *uri)
{
    if (!xp) return XMQ_ERROR_BAD_VALUE;
    return select3_set_string(xp, &xp->collation, &xp->settings.default_collation, uri);
}

XMQStatus xmqSetXPath3BaseUri(XMQXPath3 *xp, const char *uri)
{
    if (!xp) return XMQ_ERROR_BAD_VALUE;
    return select3_set_string(xp, &xp->base_uri, &xp->settings.base_uri, uri && uri[0] ? uri : NULL);
}

XMQStatus xmqSetXPath3Permissions(XMQXPath3 *xp, XMQPermissions *permissions)
{
    if (!xp) return XMQ_ERROR_BAD_VALUE;
    XMQPermissions *copy = xmq_permissions_copy(permissions);
    if (!copy) return XMQ_ERROR_OOM;
    select3_forget_queries(xp);
    xmqFreePermissions(xp->permissions);
    xp->permissions = copy;
    xp->settings.permissions = copy;
    return XMQ_OK;
}

/** The compiled expression, or NULL and the error. */
static Xp3Query *select3_query(XMQXPath3 *xp, const char *xpath, Xp3Error *error)
{
    for (size_t i = 0; i < xp->num_queries; i++)
    {
        if (!strcmp(xp->queries[i].xpath, xpath)) return xp->queries[i].query;
    }
    Xp3Query *query = xp3_query_new(xpath, &xp->settings, error);
    if (!query) return NULL;
    char *copy = strdup(xpath);
    if (!copy)
    {
        xp3_query_free(query);
        snprintf(error->code, sizeof(error->code), "XPDY0130");
        snprintf(error->message, sizeof(error->message), "out of memory");
        return NULL;
    }
    size_t i;
    if (xp->num_queries < SELECT3_MAX_QUERIES) i = xp->num_queries++;
    else
    {
        i = xp->oldest_query;
        xp->oldest_query = (i + 1) % SELECT3_MAX_QUERIES;
        xp3_query_free(xp->queries[i].query);
        free(xp->queries[i].xpath);
    }
    xp->queries[i].xpath = copy;
    xp->queries[i].query = query;
    return query;
}

/** Set the message and the code of the sequence. A syntax error has the line of the xpath with a ^
    below the error, like the errors of xmqSelect. */
static void select3_set_error(XMQSequence *seq, const Xp3Error *error, const char *xpath)
{
    free(seq->error);
    seq->error = NULL;
    snprintf(seq->code, sizeof(seq->code), "%s", error->code);
    const char *line = "";
    int line_len = 0;
    if (error->has_position && xpath)
    {
        line = xpath;
        for (size_t l = 1; l < error->line; l++)
        {
            const char *nl = strchr(line, '\n');
            if (!nl) break;
            line = nl + 1;
        }
        const char *end = strchr(line, '\n');
        line_len = end ? (int)(end - line) : (int)strlen(line);
    }
    size_t len = strlen(error->message) + (size_t)line_len + error->col + 64;
    seq->error = (char*)malloc(len);
    if (!seq->error) return;
    if (error->not_implemented) snprintf(seq->error, len, "not implemented: %s", error->message);
    else if (!error->has_position) snprintf(seq->error, len, "XPath error : %s %s", error->code, error->message);
    else snprintf(seq->error, len, "XPath error : %s %s\n%.*s\n%*s^", error->code, error->message, line_len, line, (int)error->col - 1, "");
}

XMQStatus xmqSelect3(XMQDoc *doc, const char *xpath, XMQXPath3 *xp, XMQSequence **sequence)
{
    return xmqSelect3Rel(doc, xpath, NULL, xp, sequence);
}

XMQStatus xmqSelect3Rel(XMQDoc *doc, const char *xpath, XMQNode *relative, XMQXPath3 *xp, XMQSequence **sequence)
{
    if (!sequence) return XMQ_ERROR_BAD_VALUE;
    *sequence = NULL;
    if (!doc || !xpath) return XMQ_ERROR_BAD_VALUE;

    XMQSequence *seq = (XMQSequence*)calloc(1, sizeof(XMQSequence));
    if (!seq) return XMQ_ERROR_OOM;
    XMQXPath3 *own = NULL;
    if (!xp)
    {
        if (xmqNewXPath3(&own) != XMQ_OK)
        {
            free(seq);
            return XMQ_ERROR_OOM;
        }
        xp = own;
    }

    size_t num_documents = 0;
    for (size_t i = 0; i < xp->num_params; i++)
    {
        const Select3Param *p = &xp->params[i];
        XmlDom *dom = p->doc ? xmq_get_dom(p->doc) : NULL;
        XMQNode *node = dom ? xml_dom_document(dom) : NULL;
        xp->variables[i].select = p->select ? p->select : "()";
        xp->variables[i].node = p->select ? NULL : node;
        if (!node) continue;
        memset(&xp->documents[num_documents], 0, sizeof(Xp3Document));
        xp->documents[num_documents].uri = p->doc_uri;
        xp->documents[num_documents].document = node;
        num_documents++;
    }
    xp->settings.num_documents = num_documents;

    // The document has the uri of its file during the evaluation, a later transform must not depend on it.
    XmlDom *dom = xmq_get_dom(doc);
    const char *source = xmqGetDocSourceName(doc);
    xmq_permissions_set_source(xp->permissions, source);
    bool set_url = dom && !xml_dom_url(dom) && source && strcmp(source, "-") && strcmp(source, "stdin") && strcmp(source, "-i argument");
    if (set_url)
    {
        char url[4200] = "";
        xmq_add_uri_path(url, sizeof(url), source);
        xml_dom_set_url(dom, url);
    }

    XMQNode *context = relative ? relative : dom ? xml_dom_document(dom) : NULL;
    Xp3Error error;
    memset(&error, 0, sizeof(error));
    Xp3Query *query = select3_query(xp, xpath, &error);
    if (query) seq->result = xp3_query_run(query, context, &error);
    if (!seq->result)
    {
        seq->status = XMQ_ERROR_XPATH;
        select3_set_error(seq, &error, xpath);
    }

    if (set_url) xml_dom_set_url(dom, NULL);
    xmqFreeXPath3(own);
    *sequence = seq;
    return seq->status;
}

size_t xmqSequenceCount(XMQSequence *sequence)
{
    return sequence ? xp3_result_size(sequence->result) : 0;
}

XMQItemKind xmqSequenceKind(XMQSequence *sequence, size_t index)
{
    if (index >= xmqSequenceCount(sequence)) return XMQ_ITEM_NONE;
    const char *type = xp3_result_type(sequence->result, index);
    if (!strcmp(type, "map(*)")) return XMQ_ITEM_MAP;
    if (!strcmp(type, "array(*)")) return XMQ_ITEM_ARRAY;
    if (!strcmp(type, "function(*)")) return XMQ_ITEM_FUNCTION;
    return xp3_result_node(sequence->result, index) ? XMQ_ITEM_NODE : XMQ_ITEM_ATOMIC;
}

const char *xmqSequenceType(XMQSequence *sequence, size_t index)
{
    return index < xmqSequenceCount(sequence) ? xp3_result_type(sequence->result, index) : NULL;
}

XMQNode *xmqSequenceNode(XMQSequence *sequence, size_t index)
{
    return index < xmqSequenceCount(sequence) ? xp3_result_node(sequence->result, index) : NULL;
}

const char *xmqSequenceString(XMQSequence *sequence, size_t index)
{
    size_t count = xmqSequenceCount(sequence);
    if (index >= count) return NULL;
    const char *s = xp3_result_string(sequence->result, index);
    XMQItemKind kind = xmqSequenceKind(sequence, index);
    if (s || kind == XMQ_ITEM_MAP || kind == XMQ_ITEM_ARRAY) return s;
    if (!sequence->strings)
    {
        sequence->strings = (char**)calloc(count, sizeof(char*));
        if (!sequence->strings) return NULL;
    }
    if (!sequence->strings[index]) sequence->strings[index] = xml_node_string_value(xp3_result_node(sequence->result, index));
    return sequence->strings[index];
}

/** The string of the node or the atomic value without the whitespace around it, or the reason why there
    is none. */
static XMQStatus select3_lexical(XMQSequence *sequence, size_t index, const void *value, const char **start, size_t *len)
{
    if (!sequence || !value) return XMQ_ERROR_BAD_VALUE;
    if (sequence->status != XMQ_OK) return sequence->status;
    XMQItemKind kind = xmqSequenceKind(sequence, index);
    if (kind == XMQ_ITEM_NONE) return XMQ_ERROR_NOT_FOUND;
    if (kind != XMQ_ITEM_NODE && kind != XMQ_ITEM_ATOMIC) return XMQ_ERROR_DECODING;
    const char *s = xmqSequenceString(sequence, index);
    if (!s) return XMQ_ERROR_OOM;
    while (*s && strchr(" \t\r\n", *s)) s++;
    size_t n = strlen(s);
    while (n > 0 && strchr(" \t\r\n", s[n-1])) n--;
    *start = s;
    *len = n;
    return XMQ_OK;
}

/** Skip the decimal digits from i, and add how many they were. */
static size_t select3_digits(const char *s, size_t len, size_t i, size_t *count)
{
    size_t from = i;
    while (i < len && s[i] >= '0' && s[i] <= '9') i++;
    *count += i - from;
    return i;
}

XMQStatus xmqSequenceLong(XMQSequence *sequence, size_t index, int64_t *value)
{
    const char *s = NULL;
    size_t len = 0;
    XMQStatus rc = select3_lexical(sequence, index, value, &s, &len);
    if (rc != XMQ_OK) return rc;
    size_t i = len > 0 && (s[0] == '-' || s[0] == '+') ? 1 : 0, digits = 0;
    if (select3_digits(s, len, i, &digits) != len || !digits) return XMQ_ERROR_DECODING;
    errno = 0;
    long long v = strtoll(s, NULL, 10);
    if (errno == ERANGE) return XMQ_ERROR_BAD_RANGE;
    *value = (int64_t)v;
    return XMQ_OK;
}

XMQStatus xmqSequenceDouble(XMQSequence *sequence, size_t index, double *value)
{
    const char *s = NULL;
    size_t len = 0;
    XMQStatus rc = select3_lexical(sequence, index, value, &s, &len);
    if (rc != XMQ_OK) return rc;
    // The lexical form of xs:double. strtod reads INF and NaN, but also hexadecimal numbers.
    size_t i = len > 0 && (s[0] == '-' || s[0] == '+') ? 1 : 0;
    bool special = (len - i == 3 && !strncmp(s + i, "INF", 3)) || (len == 3 && !strncmp(s, "NaN", 3));
    if (!special)
    {
        size_t digits = 0;
        i = select3_digits(s, len, i, &digits);
        if (i < len && s[i] == '.') i = select3_digits(s, len, i + 1, &digits);
        if (!digits) return XMQ_ERROR_DECODING;
        if (i < len && (s[i] == 'e' || s[i] == 'E'))
        {
            i++;
            if (i < len && (s[i] == '-' || s[i] == '+')) i++;
            digits = 0;
            i = select3_digits(s, len, i, &digits);
            if (!digits) return XMQ_ERROR_DECODING;
        }
        if (i != len) return XMQ_ERROR_DECODING;
    }
    // Too large is INF and too small 0, as in xs:double.
    *value = strtod(s, NULL);
    return XMQ_OK;
}

XMQStatus xmqSequenceBool(XMQSequence *sequence, size_t index, bool *value)
{
    const char *s = NULL;
    size_t len = 0;
    XMQStatus rc = select3_lexical(sequence, index, value, &s, &len);
    if (rc != XMQ_OK) return rc;
    if ((len == 4 && !strncmp(s, "true", 4)) || (len == 1 && s[0] == '1')) *value = true;
    else if ((len == 5 && !strncmp(s, "false", 5)) || (len == 1 && s[0] == '0')) *value = false;
    else return XMQ_ERROR_DECODING;
    return XMQ_OK;
}

/** A selected node and its last position in the sequence. */
typedef struct
{
    const XMQNode *node;
    size_t index;
} Select3Selected;

/** The selected nodes, sorted by address to be found fast (the result does not depend on the order). */
typedef struct
{
    Select3Selected *nodes;
    size_t size;
    size_t index;   // The position of the node being copied.
} Select3Selection;

static int select3_compare_selected(const void *a, const void *b)
{
    const Select3Selected *x = (const Select3Selected*)a, *y = (const Select3Selected*)b;
    if (x->node != y->node) return (uintptr_t)x->node < (uintptr_t)y->node ? -1 : 1;
    return x->index < y->index ? -1 : x->index > y->index;
}

/** Whether the node inside a copied node is left out: it comes later in the sequence. */
static bool select3_comes_later(const XMQNode *node, void *data)
{
    const Select3Selection *sel = (const Select3Selection*)data;
    size_t from = 0, to = sel->size;
    while (from < to)
    {
        size_t mid = from + (to - from) / 2;
        const XMQNode *n = sel->nodes[mid].node;
        if (n == node) return sel->nodes[mid].index > sel->index;
        if ((uintptr_t)n < (uintptr_t)node) from = mid + 1;
        else to = mid;
    }
    return false;
}

/** The nodes that are left out of a copy of an ancestor: those with a parent, except attributes and
    namespace nodes. False when memory is exhausted. */
static bool select3_find_selected(const Xp3Result *result, Select3Selection *sel)
{
    size_t size = xp3_result_size(result), n = 0;
    sel->nodes = (Select3Selected*)malloc((size + 1) * sizeof(Select3Selected));
    if (!sel->nodes) return false;
    for (size_t i = 0; i < size; i++)
    {
        const XMQNode *node = xp3_result_node(result, i);
        if (!node || !xml_node_parent(node) || is_attribute_node(node) || xml_node_kind(node) == XML_DOM_NAMESPACE) continue;
        sel->nodes[n].node = node;
        sel->nodes[n++].index = i;
    }
    qsort(sel->nodes, n, sizeof(Select3Selected), select3_compare_selected);
    // Keep the last position of a node that is selected twice.
    size_t o = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (o > 0 && sel->nodes[o-1].node == sel->nodes[i].node) o--;
        sel->nodes[o++] = sel->nodes[i];
    }
    sel->size = o;
    return true;
}

/** Add the values from first up to end as one text, separated by spaces, as in the sequence
    normalization of the serialization of XPath 3.1. */
static bool select3_add_text(XmlDom *dom, const Xp3Result *result, size_t first, size_t end)
{
    size_t len = 1;
    for (size_t i = first; i < end; i++) len += strlen(xp3_result_string(result, i)) + 1;
    char *text = (char*)malloc(len);
    if (!text) return false;
    char *p = text;
    for (size_t i = first; i < end; i++)
    {
        const char *value = xp3_result_string(result, i);
        size_t n = strlen(value);
        if (i > first) *p++ = ' ';
        memcpy(p, value, n);
        p += n;
    }
    *p = 0;
    xml_add_root_child(dom, xml_node_new_text(dom, text));
    free(text);
    return true;
}

XMQStatus xmqSequenceToDoc(XMQSequence *sequence, XMQDoc **doc)
{
    if (!doc) return XMQ_ERROR_BAD_VALUE;
    *doc = NULL;
    if (!sequence) return XMQ_ERROR_BAD_VALUE;
    if (sequence->status != XMQ_OK) return sequence->status;
    const Xp3Result *result = sequence->result;
    size_t size = xp3_result_size(result);

    if (xp3_result_element_error(result))
    {
        select3_set_error(sequence, xp3_result_element_error(result), NULL);
        return XMQ_ERROR_XPATH;
    }
    for (size_t i = 0; i < size; i++)
    {
        if (xmqSequenceKind(sequence, i) != XMQ_ITEM_FUNCTION) continue;
        Xp3Error error;
        memset(&error, 0, sizeof(error));
        snprintf(error.code, sizeof(error.code), "SENR0001");
        snprintf(error.message, sizeof(error.message), "a function cannot be put in a document");
        select3_set_error(sequence, &error, NULL);
        return XMQ_ERROR_XPATH;
    }

    XMQDoc *out = xmq_new_doc();
    Select3Selection sel;
    memset(&sel, 0, sizeof(sel));
    if (!out || !select3_find_selected(result, &sel))
    {
        xmqFreeDoc(out);
        return XMQ_ERROR_OOM;
    }
    XmlDom *dom = xmq_get_dom(out);
    bool ok = true;
    for (size_t i = 0; ok && i < size; i++)
    {
        XMQNode *n = xp3_result_node(result, i);
        sel.index = i;
        if (!n)
        {
            size_t end = i + 1;
            while (end < size && !xp3_result_node(result, end)) end++;
            ok = select3_add_text(dom, result, i, end);
            i = end - 1;
        }
        else if (is_attribute_node(n))
        {
            XMQNode *element = xml_node_new_element(dom, xml_node_name(n), NULL);
            for (XMQNode *c = xml_node_first_child(n); c; c = xml_node_next(c))
            {
                xml_node_append_child(element, xml_node_copy(dom, c, true));
            }
            xml_add_root_child(dom, element);
        }
        else if (xml_node_kind(n) == XML_DOM_NAMESPACE)
        {
            // Namespace nodes are not copied.
        }
        else if (xml_node_kind(n) == XML_DOM_DOCUMENT)
        {
            for (XMQNode *c = xml_node_first_child(n); c; c = xml_node_next(c))
            {
                if (!select3_comes_later(c, &sel)) xml_add_root_child(dom, xml_node_copy_without(dom, c, select3_comes_later, &sel));
            }
        }
        else xml_add_root_child(dom, xml_node_copy_without(dom, n, select3_comes_later, &sel));
    }
    free(sel.nodes);
    if (!ok)
    {
        xmqFreeDoc(out);
        return XMQ_ERROR_OOM;
    }
    xmq_set_dom(out, dom); // Finds the root element.
    *doc = out;
    return XMQ_OK;
}

XMQStatus xmqSequenceStatus(XMQSequence *sequence)
{
    return sequence ? sequence->status : XMQ_ERROR_OOM;
}

const char *xmqSequenceError(XMQSequence *sequence)
{
    return sequence ? sequence->error : NULL;
}

const char *xmqSequenceErrorCode(XMQSequence *sequence)
{
    return sequence && sequence->code[0] ? sequence->code : NULL;
}

void xmqFreeSequence(XMQSequence *sequence)
{
    if (!sequence) return;
    if (sequence->strings)
    {
        for (size_t i = 0; i < xmqSequenceCount(sequence); i++) free(sequence->strings[i]);
        free(sequence->strings);
    }
    xp3_result_free(sequence->result);
    free(sequence->error);
    free(sequence);
}

#undef SELECT3_MAX_QUERIES

#else // XML_XPATH31_MODULE

/* XPath 3.1 was excluded from the build (XMQ_NO_XPATH31): there is never an XMQXPath3 or an XMQSequence. */

XMQStatus xmqNewXPath3(XMQXPath3 **xp)
{
    if (!xp) return XMQ_ERROR_BAD_VALUE;
    *xp = NULL;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

void xmqFreeXPath3(XMQXPath3 *xp)
{
    (void)xp;
}

void xmq_show_xpath3_maps(XMQXPath3 *xp)
{
    (void)xp;
}

XMQStatus xmqAddXPath3Namespace(XMQXPath3 *xp, const char *prefix, const char *uri)
{
    (void)xp; (void)prefix; (void)uri;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSetXPath3Param(XMQXPath3 *xp, const char *name, const char *value, bool is_xpath)
{
    (void)xp; (void)name; (void)value; (void)is_xpath;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSetXPath3ParamDoc(XMQXPath3 *xp, const char *name, XMQDoc *doc)
{
    (void)xp; (void)name; (void)doc;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSetXPath3ElementNamespace(XMQXPath3 *xp, const char *uri)
{
    (void)xp; (void)uri;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSetXPath3Collation(XMQXPath3 *xp, const char *uri)
{
    (void)xp; (void)uri;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSetXPath3BaseUri(XMQXPath3 *xp, const char *uri)
{
    (void)xp; (void)uri;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSetXPath3Permissions(XMQXPath3 *xp, XMQPermissions *permissions)
{
    (void)xp; (void)permissions;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSelect3(XMQDoc *doc, const char *xpath, XMQXPath3 *xp, XMQSequence **sequence)
{
    return xmqSelect3Rel(doc, xpath, NULL, xp, sequence);
}

XMQStatus xmqSelect3Rel(XMQDoc *doc, const char *xpath, XMQNode *relative, XMQXPath3 *xp, XMQSequence **sequence)
{
    (void)relative; (void)xp;
    if (!sequence) return XMQ_ERROR_BAD_VALUE;
    *sequence = NULL;
    if (!doc || !xpath) return XMQ_ERROR_BAD_VALUE;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

size_t xmqSequenceCount(XMQSequence *sequence)
{
    (void)sequence;
    return 0;
}

XMQItemKind xmqSequenceKind(XMQSequence *sequence, size_t index)
{
    (void)sequence; (void)index;
    return XMQ_ITEM_NONE;
}

const char *xmqSequenceType(XMQSequence *sequence, size_t index)
{
    (void)sequence; (void)index;
    return NULL;
}

XMQNode *xmqSequenceNode(XMQSequence *sequence, size_t index)
{
    (void)sequence; (void)index;
    return NULL;
}

const char *xmqSequenceString(XMQSequence *sequence, size_t index)
{
    (void)sequence; (void)index;
    return NULL;
}

XMQStatus xmqSequenceLong(XMQSequence *sequence, size_t index, int64_t *value)
{
    (void)sequence; (void)index; (void)value;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSequenceDouble(XMQSequence *sequence, size_t index, double *value)
{
    (void)sequence; (void)index; (void)value;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSequenceBool(XMQSequence *sequence, size_t index, bool *value)
{
    (void)sequence; (void)index; (void)value;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSequenceToDoc(XMQSequence *sequence, XMQDoc **doc)
{
    (void)sequence;
    if (doc) *doc = NULL;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSequenceStatus(XMQSequence *sequence)
{
    (void)sequence;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

const char *xmqSequenceError(XMQSequence *sequence)
{
    (void)sequence;
    return NULL;
}

const char *xmqSequenceErrorCode(XMQSequence *sequence)
{
    (void)sequence;
    return NULL;
}

void xmqFreeSequence(XMQSequence *sequence)
{
    (void)sequence;
}

#endif // XML_XPATH31_MODULE

#endif // SELECT3_MODULE
