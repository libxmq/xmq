/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#include"xml_parser.h"
#include"xml_uri.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_TRANSFORM_MODULE

/* fn:transform (XPath and XQuery Functions and Operators 3.1 section 14.6): compile and run a
   stylesheet from an expression, of a stylesheet or of select3. The stylesheet and the run live
   as long as the context of the call, since the results (nodes, and with delivery-format raw also
   functions) belong to the run. */

// A stylesheet that transforms with itself ends here, every level is compiled and run in memory.
#define X30T_MAX_DEPTH 100

/** What a call of fn:transform keeps until the context of the call is freed. */
typedef struct X30tKept
{
    Xslt30Stylesheet *stylesheet;
    Xslt30Run *run;
    Xslt30Start start;
    Xslt30Settings settings;
    Xslt30Param *params, *template_params;
    Xslt30StaticParam *static_params;
    const Xp3Value **args;
    char **strings;            // The copied names and URIs.
    size_t num_strings, cap_strings;
} X30tKept;

static void x30t_free(void *data)
{
    X30tKept *k = (X30tKept*)data;
    xml_xslt30_run_free(k->run);
    xml_xslt30_free(k->stylesheet);
    for (size_t i = 0; i < k->num_strings; i++) free(k->strings[i]);
    free(k->strings);
    free(k->params);
    free(k->template_params);
    free(k->static_params);
    free(k->args);
    free(k);
}

/** The state of one call: what is kept, and the error. */
typedef struct
{
    Xp3Ctx *c;
    X30tKept *kept;
    Xp3Error *error;
} X30tCall;

/** Copy the text, cut to the size. */
static void x30t_copy(char *to, size_t size, const char *from)
{
    size_t n = strlen(from);
    if (n >= size) n = size - 1;
    memcpy(to, from, n);
    to[n] = 0;
}

static bool x30t_fail(X30tCall *t, const char *code, const char *fmt, const char *arg)
{
    char text[1024];
    snprintf(text, sizeof(text), fmt, arg);
    memset(t->error, 0, sizeof(*t->error));
    x30t_copy(t->error->code, sizeof(t->error->code), code);
    x30t_copy(t->error->message, sizeof(t->error->message), text);
    return false;
}

/** A copy of the string that lives as long as the call is kept, NULL for NULL. */
static const char *x30t_keep_string(X30tCall *t, const char *s)
{
    if (!s) return NULL;
    X30tKept *k = t->kept;
    if (k->num_strings == k->cap_strings)
    {
        size_t cap = k->cap_strings ? 2 * k->cap_strings : 16;
        char **all = (char**)realloc(k->strings, cap * sizeof(char*));
        if (!all) return NULL;
        k->strings = all;
        k->cap_strings = cap;
    }
    char *copy = strdup(s);
    if (copy) k->strings[k->num_strings++] = copy;
    return copy;
}

/** The value for as long as the context of the call lives. */
static const Xp3Value *x30t_keep(X30tCall *t, const Xp3Value *v)
{
    return xp3_value_keep(t->c, v, t->error);
}

/** The string of an option that must be one string, NULL with the error when it is not. A node
    is atomized, as the function conversion rules say. */
static const char *x30t_string(X30tCall *t, const char *name, const Xp3Value *v)
{
    const char *type = xp3_value_size(v) == 1 ? xp3_value_type(v, 0) : "";
    if (xp3_value_size(v) != 1 || !strcmp(type, "map(*)") || !strcmp(type, "array(*)") || !strcmp(type, "function(*)"))
    {
        x30t_fail(t, "XPTY0004", "the option %s of fn:transform must be one string", name);
        return NULL;
    }
    char *s = xp3_value_string(t->c, v, 0, t->error);
    if (!s) return NULL;
    const char *kept = x30t_keep_string(t, s);
    free(s);
    return kept;
}

static bool x30t_qname(X30tCall *t, const char *name, const Xp3Value *v, const char **uri, const char **local)
{
    if (xp3_value_size(v) != 1 || !xp3_value_qname(v, 0, uri, local))
    {
        return x30t_fail(t, "XPTY0004", "the option %s of fn:transform must be an xs:QName", name);
    }
    *uri = *uri && **uri ? x30t_keep_string(t, *uri) : NULL;
    *local = x30t_keep_string(t, *local);
    return true;
}

static bool x30t_boolean(X30tCall *t, const char *name, const Xp3Value *v, bool *b)
{
    const char *s = x30t_string(t, name, v);
    if (!s) return false;
    if (strcmp(s, "true") && strcmp(s, "false")) return x30t_fail(t, "XPTY0004", "the option %s of fn:transform must be a boolean", name);
    *b = !strcmp(s, "true");
    return true;
}

/** The parameters in a map with xs:QName keys. */
static bool x30t_params(X30tCall *t, const char *name, const Xp3Value *v, bool tunnel, Xslt30Param **params, size_t *num)
{
    size_t n = xp3_value_size(v) == 1 ? xp3_value_map_size(v, 0) : SIZE_MAX;
    if (n == SIZE_MAX) return x30t_fail(t, "XPTY0004", "the option %s of fn:transform must be a map", name);
    Xslt30Param *all = (Xslt30Param*)realloc(*params, (*num + n + 1) * sizeof(Xslt30Param));
    if (!all) return x30t_fail(t, "FOXT0002", "out of memory%s", "");
    *params = all;
    for (size_t i = 0; i < n; i++)
    {
        const Xp3Value *key, *value;
        if (!xp3_value_map_entry(t->c, v, 0, i, &key, &value, t->error)) return false;
        Xslt30Param *p = &all[(*num)++];
        memset(p, 0, sizeof(*p));
        if (!x30t_qname(t, name, key, &p->uri, &p->local)) return false;
        if (!(p->value = x30t_keep(t, value))) return false;
        p->tunnel = tunnel;
    }
    return true;
}

/** The document of the URI, read by the loader of the settings or from the file. */
static XmlDom *x30t_read(X30tCall *t, const Xslt30Settings *settings, const char *uri)
{
    char message[256] = "it cannot be read";
    bool loads = settings && settings->loader && xmq_permissions_uses_loader(xp3_ctx_permissions(t->c), uri);
    XmlDom *dom = loads ? settings->loader(settings->loader_user_data, uri)
                                               : xml_xslt30_load_file(uri, xp3_ctx_permissions(t->c), XMQ_READ_DOCUMENT, message, sizeof(message));
    if (!dom)
    {
        char text[600];
        snprintf(text, sizeof(text), "the stylesheet %.300s cannot be read: %.250s", uri, message);
        x30t_fail(t, "FOXT0002", "%s", text);
    }
    return dom;
}

/** A document with a copy of the node, or the document of a document node. */
static XmlDom *x30t_node_dom(const XMQNode *node, bool *owned)
{
    if (xml_node_kind(node) == XML_DOM_DOCUMENT)
    {
        *owned = false;
        return xml_node_dom(node);
    }
    XmlDom *dom = xml_dom_new();
    if (!dom) return NULL;
    XMQNode *copy = xml_node_copy(dom, node, true);
    if (!copy)
    {
        xml_dom_free(dom);
        return NULL;
    }
    xml_node_append_child(xml_dom_document(dom), copy);
    *owned = true;
    return dom;
}

/** Copy an error of the stylesheet. */
static bool x30t_failed(X30tCall *t, const Xslt30Error *e)
{
    memset(t->error, 0, sizeof(*t->error));
    x30t_copy(t->error->code, sizeof(t->error->code), e->code[0] ? e->code : "FOXT0003");
    x30t_copy(t->error->message, sizeof(t->error->message), e->message);
    t->error->not_implemented = e->not_implemented;
    return false;
}

/** Add the entry key -> value to the entries. */
static bool x30t_entry(X30tCall *t, Xp3Value *entries, const char *key, bool is_uri, const Xp3Value *value)
{
    Xp3Value *k = xp3_value_new(t->c);
    if (!k || !(is_uri ? xp3_value_add_uri(t->c, k, key) : xp3_value_add_string(t->c, k, key)))
    {
        return x30t_fail(t, "FOXT0002", "out of memory%s", "");
    }
    const Xp3Value *e = xp3_map_entry(t->c, k, value, t->error);
    return e && xp3_value_add_item(t->c, entries, e, 0);
}

/** The value of a result in the delivery format, after the post-process function. */
static const Xp3Value *x30t_delivered(X30tCall *t, const Xslt30Result *result, const char *format, const Xp3Value *post, const char *key)
{
    const Xp3Value *v = result->value;
    if (!strcmp(format, "serialized"))
    {
        Xslt30Error e;
        memset(&e, 0, sizeof(e));
        char *text = xml_xslt30_serialize(t->kept->run, result, &e);
        if (!text)
        {
            x30t_failed(t, &e);
            return NULL;
        }
        Xp3Value *s = xp3_value_new(t->c);
        bool ok = s && xp3_value_add_string(t->c, s, text);
        free(text);
        if (!ok)
        {
            x30t_fail(t, "FOXT0002", "out of memory%s", "");
            return NULL;
        }
        v = s;
    }
    if (post)
    {
        Xp3Value *k = xp3_value_new(t->c);
        if (!k || !xp3_value_add_string(t->c, k, key)) return NULL;
        const Xp3Value *args[2] = { k, v };
        v = xp3_value_call(t->c, post, args, 2, t->error);
    }
    return v;
}

static const char *const x30t_options[] =
{
    "base-output-uri", "cache", "delivery-format", "enable-assertions", "enable-messages", "enable-trace",
    "function-params", "global-context-item", "initial-function", "initial-match-selection", "initial-mode",
    "initial-template", "package-location", "package-name", "package-node", "package-text", "package-version",
    "post-process", "requested-properties", "serialization-params", "source-node", "static-params",
    "stylesheet-base-uri", "stylesheet-location", "stylesheet-node", "stylesheet-params", "stylesheet-text",
    "template-params", "tunnel-params", "vendor-options", "xslt-version",
};

static int x30t_option(const char *name)
{
    for (size_t i = 0; i < sizeof(x30t_options) / sizeof(x30t_options[0]); i++) if (!strcmp(x30t_options[i], name)) return (int)i;
    return -1;
}

/** Read the options into the kept start and settings. */
static bool x30t_read_options(X30tCall *t, const Xp3Value *options, const Xp3Value **opt)
{
    size_t n = xp3_value_map_size(options, 0);
    for (size_t i = 0; i < n; i++)
    {
        const Xp3Value *key, *value;
        if (!xp3_value_map_entry(t->c, options, 0, i, &key, &value, t->error)) return false;
        // Keys that are not strings, and unknown options, are not used.
        if (xp3_value_size(key) != 1 || xp3_value_node(key, 0)) continue;
        char *name = xp3_value_string(t->c, key, 0, t->error);
        if (!name) return false;
        int o = x30t_option(name);
        free(name);
        if (o >= 0) opt[o] = value;
    }
    return true;
}

#define X30T_OPT(name) opt[x30t_option(name)]

static XmlDom *x30t_stylesheet(X30tCall *t, const Xslt30Transformer *tr, const Xp3Value **opt, const char *base_uri, bool *owned)
{
    const Xslt30Settings *settings = tr ? tr->settings : NULL;
    const char *ways[] = { "stylesheet-location", "stylesheet-node", "stylesheet-text", "package-name", "package-location", "package-node", "package-text" };
    int given = -1, count = 0;
    for (int i = 0; i < 7; i++)
    {
        if (!X30T_OPT(ways[i])) continue;
        given = i;
        count++;
    }
    if (count != 1)
    {
        x30t_fail(t, "FOXT0002", "fn:transform needs one of stylesheet-location, stylesheet-node, stylesheet-text and package-name%s", "");
        return NULL;
    }
    const char *base = base_uri;
    if (X30T_OPT("stylesheet-base-uri") && !(base = x30t_string(t, "stylesheet-base-uri", X30T_OPT("stylesheet-base-uri")))) return NULL;
    *owned = true;
    XmlDom *dom = NULL;
    const char *url = base;
    switch (given)
    {
    case 0: case 4:
    {
        const char *href = x30t_string(t, ways[given], X30T_OPT(ways[given]));
        if (!href) return NULL;
        char *uri = NULL;
        if (xml_uri_build_safe(href, base_uri && *base_uri ? base_uri : NULL, &uri) || !uri)
        {
            free(uri);
            x30t_fail(t, "FOXT0002", "\"%.300s\" is not a URI", href);
            return NULL;
        }
        url = x30t_keep_string(t, uri);
        free(uri);
        dom = x30t_read(t, settings, url);
        break;
    }
    case 1: case 5:
    {
        const Xp3Value *v = X30T_OPT(ways[given]);
        const XMQNode *node = xp3_value_size(v) == 1 ? xp3_value_node(v, 0) : NULL;
        if (!node)
        {
            x30t_fail(t, "XPTY0004", "the option %s of fn:transform must be one node", ways[given]);
            return NULL;
        }
        dom = x30t_node_dom(node, owned);
        if (!X30T_OPT("stylesheet-base-uri") && dom) url = xml_dom_url(dom) ? xml_dom_url(dom) : base;
        break;
    }
    case 2: case 6:
    {
        const char *text = x30t_string(t, ways[given], X30T_OPT(ways[given]));
        if (!text) return NULL;
        XmlParseSettings ps;
        XmlParseError pe;
        xml_parse_settings_default(&ps);
        memset(&pe, 0, sizeof(pe));
        dom = xml_parse_buffer(text, text + strlen(text), &ps, &pe);
        if (!dom) x30t_fail(t, "FOXT0002", "the stylesheet-text is not xml: %.400s", pe.short_message ? pe.short_message : "");
        xml_parse_error_free(&pe);
        break;
    }
    case 3:
    {
        // The package of the name among those of the settings, with the highest version that matches.
        const char *want = x30t_string(t, "package-name", X30T_OPT("package-name"));
        if (!want) return NULL;
        const char *range = "*";
        if (X30T_OPT("package-version") && !(range = x30t_string(t, "package-version", X30T_OPT("package-version")))) return NULL;
        bool bad_range = false;
        XmlDom *p = settings ? xml_xslt30_package_by_name(settings->packages, settings->num_packages, want, range, &bad_range) : NULL;
        if (!p)
        {
            x30t_fail(t, "FOXT0002", bad_range ? "the package-version \"%.300s\" is not a range of versions" : "there is no package %.300s", bad_range ? range : want);
            return NULL;
        }
        *owned = false;
        return p;
    }
    }
    if (dom && *owned && url && !xml_dom_url(dom)) xml_dom_set_url(dom, url);
    if (dom && *owned && url && X30T_OPT("stylesheet-base-uri")) xml_dom_set_url(dom, url);
    return dom;
}

const Xp3Value *xml_xslt30_fn_transform(void *data, Xp3Ctx *c, const Xp3Value *options, const char *base_uri, Xp3Error *error)
{
    const Xslt30Transformer *tr = (const Xslt30Transformer*)data;
    X30tCall call = { c, (X30tKept*)calloc(1, sizeof(X30tKept)), error };
    X30tCall *t = &call;
    if (!t->kept)
    {
        x30t_fail(t, "FOXT0002", "out of memory%s", "");
        return NULL;
    }
    // From here on the context frees what is kept.
    if (!xp3_ctx_on_free(c, x30t_free, t->kept))
    {
        x30t_free(t->kept);
        x30t_fail(t, "FOXT0002", "out of memory%s", "");
        return NULL;
    }
    X30tKept *k = t->kept;
    // A static expression has the settings, and a run has the start.
    size_t depth = 1;
    if (tr && tr->settings) depth += tr->settings->transform_depth;
    if (tr && tr->start && tr->start->transform_depth >= depth) depth = tr->start->transform_depth + 1;
    if (depth > X30T_MAX_DEPTH)
    {
        x30t_fail(t, "XPDY0130", "the calls of fn:transform are nested too deep%s", "");
        return NULL;
    }
    const Xp3Value *opt[sizeof(x30t_options) / sizeof(x30t_options[0])];
    memset(opt, 0, sizeof(opt));
    if (!x30t_read_options(t, options, opt)) return NULL;

    const char *format = "document";
    if (X30T_OPT("delivery-format") && !(format = x30t_string(t, "delivery-format", X30T_OPT("delivery-format")))) return NULL;
    if (strcmp(format, "document") && strcmp(format, "serialized") && strcmp(format, "raw"))
    {
        x30t_fail(t, "FOXT0002", "the delivery-format \"%.100s\" is not document, serialized or raw", format);
        return NULL;
    }
    if (X30T_OPT("xslt-version"))
    {
        const char *v = x30t_string(t, "xslt-version", X30T_OPT("xslt-version"));
        if (!v) return NULL;
        double d = atof(v);
        if (d != 1.0 && d != 2.0 && d != 3.0)
        {
            x30t_fail(t, "FOXT0001", "there is no XSLT processor of version %.50s", v);
            return NULL;
        }
    }
    const Xp3Value *post = X30T_OPT("post-process");
    if (post && (xp3_value_size(post) != 1 || strcmp(xp3_value_type(post, 0), "function(*)")))
    {
        x30t_fail(t, "XPTY0004", "the option post-process of fn:transform must be a function%s", "");
        return NULL;
    }
    if (post && !(post = x30t_keep(t, post))) return NULL;

    // The static parameters, then the stylesheet is compiled with the settings of the caller.
    if (tr && tr->settings) k->settings = *tr->settings;
    // The static parameters of the caller are not those of this stylesheet.
    k->settings.static_params = NULL;
    k->settings.num_static_params = 0;
    k->settings.transform_depth = depth;
    k->settings.permissions = xp3_ctx_permissions(c);
    if (X30T_OPT("static-params"))
    {
        Xslt30Param *ps = NULL;
        size_t n = 0;
        if (!x30t_params(t, "static-params", X30T_OPT("static-params"), false, &ps, &n))
        {
            free(ps);
            return NULL;
        }
        k->static_params = (Xslt30StaticParam*)calloc(n + 1, sizeof(Xslt30StaticParam));
        for (size_t i = 0; k->static_params && i < n; i++)
        {
            k->static_params[i].uri = ps[i].uri;
            k->static_params[i].local = ps[i].local;
            k->static_params[i].value = ps[i].value;
        }
        free(ps);
        k->settings.static_params = k->static_params;
        k->settings.num_static_params = k->static_params ? n : 0;
    }
    bool owned = false;
    XmlDom *dom = x30t_stylesheet(t, tr, opt, base_uri, &owned);
    if (!dom) return NULL;
    Xslt30Error e;
    memset(&e, 0, sizeof(e));
    k->stylesheet = xml_xslt30_compile(dom, &k->settings, &e);
    if (owned) xml_dom_free(dom);
    if (!k->stylesheet)
    {
        x30t_failed(t, &e);
        return NULL;
    }

    // How it starts.
    Xslt30Start *s = &k->start;
    if (tr && tr->start) *s = *tr->start;
    s->source = NULL;
    s->select = s->match_select = s->mode = s->mode_uri = s->template_name = s->template_uri = NULL;
    s->function = s->function_uri = NULL;
    s->args = NULL;
    s->num_args = 0;
    s->params = s->template_params = NULL;
    s->num_params = s->num_template_params = 0;
    s->base_output_uri = NULL;
    s->global_value = s->match_value = NULL;
    s->has_match_value = false;
    s->arg_values = NULL;
    s->raw = !strcmp(format, "raw");
    s->assertions = false;
    s->transform_depth = depth;
    s->caller = c;
    s->xpath.permissions = xp3_ctx_permissions(c);
    const Xp3Value *v;
    if ((v = X30T_OPT("source-node")))
    {
        s->source = xp3_value_size(v) == 1 ? xp3_value_node(v, 0) : NULL;
        if (!s->source)
        {
            x30t_fail(t, "XPTY0004", "the option source-node of fn:transform must be one node%s", "");
            return NULL;
        }
    }
    if ((v = X30T_OPT("global-context-item")))
    {
        if (xp3_value_size(v) != 1)
        {
            x30t_fail(t, "XPTY0004", "the option global-context-item of fn:transform must be one item%s", "");
            return NULL;
        }
        if (!(s->global_value = x30t_keep(t, v))) return NULL;
    }
    if ((v = X30T_OPT("initial-match-selection")))
    {
        if (!(s->match_value = x30t_keep(t, v))) return NULL;
        s->has_match_value = true;
    }
    if ((v = X30T_OPT("initial-mode")) && !x30t_qname(t, "initial-mode", v, &s->mode_uri, &s->mode)) return NULL;
    if ((v = X30T_OPT("initial-template")) && !x30t_qname(t, "initial-template", v, &s->template_uri, &s->template_name)) return NULL;
    if ((v = X30T_OPT("initial-function")) && !x30t_qname(t, "initial-function", v, &s->function_uri, &s->function)) return NULL;
    if ((v = X30T_OPT("function-params")))
    {
        size_t n = xp3_value_size(v) == 1 ? xp3_value_array_size(v, 0) : SIZE_MAX;
        if (n == SIZE_MAX)
        {
            x30t_fail(t, "XPTY0004", "the option function-params of fn:transform must be an array%s", "");
            return NULL;
        }
        k->args = (const Xp3Value**)calloc(n + 1, sizeof(Xp3Value*));
        if (!k->args)
        {
            x30t_fail(t, "FOXT0002", "out of memory%s", "");
            return NULL;
        }
        for (size_t i = 0; i < n; i++)
        {
            const Xp3Value *m = xp3_value_array_member(c, v, 0, i, error);
            if (!m || !(k->args[i] = x30t_keep(t, m))) return NULL;
        }
        s->arg_values = k->args;
        s->num_args = n;
    }
    if (s->function && !s->arg_values) s->arg_values = k->args = (const Xp3Value**)calloc(1, sizeof(Xp3Value*));
    size_t n = 0;
    if ((v = X30T_OPT("stylesheet-params")) && !x30t_params(t, "stylesheet-params", v, false, &k->params, &n)) return NULL;
    s->params = k->params;
    s->num_params = n;
    n = 0;
    if ((v = X30T_OPT("template-params")) && !x30t_params(t, "template-params", v, false, &k->template_params, &n)) return NULL;
    if ((v = X30T_OPT("tunnel-params")) && !x30t_params(t, "tunnel-params", v, true, &k->template_params, &n)) return NULL;
    s->template_params = k->template_params;
    s->num_template_params = n;
    if ((v = X30T_OPT("base-output-uri")) && !(s->base_output_uri = x30t_string(t, "base-output-uri", v))) return NULL;
    bool b;
    if ((v = X30T_OPT("enable-assertions")))
    {
        if (!x30t_boolean(t, "enable-assertions", v, &b)) return NULL;
        s->assertions = b;
    }
    if ((v = X30T_OPT("enable-messages")))
    {
        if (!x30t_boolean(t, "enable-messages", v, &b)) return NULL;
        if (!b) s->on_message = NULL;
    }

    memset(&e, 0, sizeof(e));
    k->run = xml_xslt30_run(k->stylesheet, s, &e);
    if (!k->run)
    {
        x30t_failed(t, &e);
        return NULL;
    }

    // The map of the results: the principal one has the key output, or its URI when there is a
    // base output URI, the others their URIs.
    Xp3Value *entries = xp3_value_new(c);
    if (!entries)
    {
        x30t_fail(t, "FOXT0002", "out of memory%s", "");
        return NULL;
    }
    for (const Xslt30Result *r = xml_xslt30_results(k->run); r; r = r->next)
    {
        const char *key = r->uri ? r->uri : "output";
        const Xp3Value *value = x30t_delivered(t, r, format, post, key);
        if (!value || !x30t_entry(t, entries, key, r->uri != NULL, value)) return NULL;
    }
    return xp3_map_join(c, entries, error);
}

#undef X30T_OPT
#undef X30T_MAX_DEPTH

#endif // XML_XSLT30_TRANSFORM_MODULE
