/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The interface of the XPath 3.1 evaluator for a host (xml_xpath31.h) as text, to compare C and Java:
   tests/xslt30/HostText.java writes the same text.

     host_text LIST OUT

   LIST has the lines "D file.xml", a source document for the stylesheets after it, "S file.xsl", a
   stylesheet, "G", which begins a new group without source documents, and "I", the parts of the
   interface that an expression does not reach. Every expression, pattern
   and type in the attributes of a stylesheet is compiled with a host that knows every variable and
   function. The syntax tree or the error, the alternatives of a pattern with their priorities, the
   nodes that it matches, and the values of the expression with several context items are written,
   and what the functions of the interface make of the values.

   The engine is not used, only its interface. The file includes xml_xpath31.c, as ast_text.c. */

#include"../qt3/ast_text.c"

#include"parts/xml_parser.h"

#include<time.h>

#define XSL "http://www.w3.org/1999/XSL/Transform"
#define FN "http://www.w3.org/2005/xpath-functions"
#define MAX_NODES 150
#define MAX_DOCS 4

/** Used by the library instead of the function of the C library: the current time is XSLT30_NOW. */
time_t time(time_t *t)
{
    const char *fixed = getenv("XSLT30_NOW");
    time_t now = fixed ? (time_t)atoll(fixed) : 0;
    if (t) *t = now;
    return now;
}

// The line being written, and the file it goes to.
static FILE *out, *file_out;
static char *line_text;
static size_t line_size;

static void begin_line(void)
{
    out = open_memstream(&line_text, &line_size);
}

/** Write the line. The rest of a long one is only its length and its hash, unless HOST_TEXT_FULL is set. */
static void end_line(void)
{
    fclose(out);
    size_t keep = line_size;
    if (line_size > 1000 && !getenv("HOST_TEXT_FULL"))
    {
        keep = 600;
        while ((line_text[keep] & 0xc0) == 0x80) keep--;
    }
    fwrite(line_text, 1, keep, file_out);
    if (keep < line_size)
    {
        uint64_t h = 14695981039346656037ULL;
        for (size_t i = keep; i < line_size; i++) h = (h ^ (unsigned char)line_text[i]) * 1099511628211ULL;
        fprintf(file_out, "#%zu:%016llx", line_size, (unsigned long long)h);
    }
    fputc('\n', file_out);
    free(line_text);
}

/** Write the text on one line, a long one as its length in bytes and its FNV-1a hash. */
static void write_text(const char *s)
{
    size_t n = strlen(s);
    if (n > 400)
    {
        uint64_t h = 14695981039346656037ULL;
        for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211ULL;
        fprintf(out, "#%zu:%016llx", n, (unsigned long long)h);
        return;
    }
    for (; *s; s++)
    {
        if (*s == '\n') fputs("\\n", out);
        else if (*s == '\r') fputs("\\r", out);
        else if (*s == '\\') fputs("\\\\", out);
        else fputc(*s, out);
    }
}

static void write_error(const Xp3Error *e)
{
    if (e->not_implemented)
    {
        fputs("N ", out);
        write_text(e->message);
        return;
    }
    fprintf(out, "E %s %zu:%zu ", e->code, e->line, e->col);
    write_text(e->message);
    if (!e->info) return;
    fprintf(out, " info %s %s ", e->info->uri ? e->info->uri : "-", e->info->prefix ? e->info->prefix : "-");
    write_text(e->info->local);
    fputs(" ", out);
    write_text(e->info->description ? e->info->description : "-");
    fprintf(out, " %zu", e->info->value ? xp3_value_size(e->info->value) : 0);
}

static void write_value(Xp3Ctx *c, const Xp3Value *v, const Xp3Error *e)
{
    if (!v)
    {
        write_error(e);
        return;
    }
    Xp3Error error;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, &error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        write_error(&error);
        return;
    }
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_canonical_seq(c, &b, v->s);
    write_text(b.s);
    xp3_leave(c, &en);
}

// The host ///////////////////////////////////////////////////////////////////////////////

#define NUM_IDS 1000
#define NUM_VALUES 9

typedef struct
{
    Xp3Ctx *c;
    const Xp3Value *values[NUM_VALUES];
} HostData;

static Xp3HostFunction functions[NUM_IDS * 8];
static const Xp3Expr *param_types[2][8];
static Xp3Expr *types[8];
static const char *type_texts[8] =
{
    "xs:string?", "xs:integer*", "node()*", "xs:double+", "map(*)", "element()", "function(*)*", "item()"
};

static size_t name_hash(const char *s)
{
    size_t h = 0;
    for (; *s; s++) h = (h * 31 + (unsigned char)*s) % NUM_IDS;
    return h;
}

static bool find_variable(void *data, const char *uri, const char *local, size_t *id)
{
    (void)data;
    (void)uri;
    if (!strcmp(local, "undeclared")) return false;
    *id = name_hash(local);
    return true;
}

static const Xp3HostFunction *find_function(void *data, const char *uri, const char *local, size_t arity)
{
    static const char *const known[] =
    {
        "key", "current", "document", "current-group", "current-grouping-key", "regex-group", "system-property", NULL
    };
    (void)data;
    if (!uri || arity > 7) return NULL;
    if (!strcmp(uri, FN))
    {
        size_t i = 0;
        while (known[i] && strcmp(known[i], local)) i++;
        if (!known[i]) return NULL;
    }
    return &functions[name_hash(local) * 8 + arity];
}

static const Xp3Value *get_variable(void *data, size_t id, Xp3Error *error)
{
    if (id % 16 == 15)
    {
        snprintf(error->code, sizeof(error->code), "XTDE0640");
        snprintf(error->message, sizeof(error->message), "the variable %zu is circular", id);
        return NULL;
    }
    return ((HostData*)data)->values[id % NUM_VALUES];
}

/** The value of a call is the arguments, the context item, its position, and how it was called. */
static const Xp3Value *call_function(void *data, size_t id, const Xp3Value *const *args, size_t num_args,
                                     const Xp3ContextItem *context, Xp3Error *error)
{
    Xp3Ctx *c = ((HostData*)data)->c;
    if (id % 16 == 14)
    {
        snprintf(error->code, sizeof(error->code), "XTDE9999");
        snprintf(error->message, sizeof(error->message), "the call of the function %zu", id);
        return NULL;
    }
    Xp3Value *v = xp3_value_new(c);
    for (size_t i = 0; i < num_args; i++) for (size_t k = 0; k < xp3_value_size(args[i]); k++) xp3_value_add_item(c, v, args[i], k);
    // One function in two has only its arguments, so that the results are more than errors.
    if (id % 2 == 0) return v;
    if (context->value)
    {
        xp3_value_add_item(c, v, context->value, context->index);
        xp3_value_add_integer(c, v, (int64_t)context->pos);
        xp3_value_add_integer(c, v, (int64_t)context->size);
    }
    xp3_value_add_boolean(c, v, xp3_ctx_dynamic_call(c));
    xp3_value_add_boolean(c, v, xp3_ctx_in_inline_function(c));
    return v;
}

static void make_functions(void)
{
    for (size_t i = 0; i < 8; i++)
    {
        types[i] = xp3_compile_type(type_texts[i], NULL, NULL);
        param_types[0][i] = i == 0 ? types[0] : NULL;
        param_types[1][i] = i == 1 ? types[1] : NULL;
    }
    for (size_t h = 0; h < NUM_IDS; h++) for (size_t arity = 0; arity < 8; arity++)
    {
        Xp3HostFunction *hf = &functions[h * 8 + arity];
        hf->id = h * 8 + arity + h % 2;
        if (h % 8 == 1) hf->param_types = param_types[0];
        if (h % 8 == 2) hf->param_types = param_types[1];
        if (h % 8 == 3) hf->result_type = types[0];
        if (h % 8 == 4) hf->result_type = types[2];
    }
}

// The values ///////////////////////////////////////////////////////////////////////////

static const Xp3Value *item_value(Xp3Ctx *c, const Xp3Value *v, size_t i)
{
    Xp3Value *r = xp3_value_new(c);
    xp3_value_add_item(c, r, v, i);
    return r;
}

static void write_orders(Xp3Ctx *c, const Xp3Value *a)
{
    size_t n = xp3_value_size(a);
    const Xp3Value *values[40];
    for (size_t i = 0; i < n; i++)
    {
        values[2 * i] = item_value(c, a, i);
        values[2 * i + 1] = item_value(c, a, n - 1 - i);
    }
    static const char *const collations[3] = { NULL, "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive", NULL };
    for (int kind = 0; kind < 3; kind++)
    {
        Xp3SortKey keys[2] = { { (Xp3SortKind)kind, kind == 2, collations[kind] }, { XP3_SORT_TEXT, kind == 1, NULL } };
        size_t order[20];
        bool same[20];
        Xp3Error e;
        fputs(" | sort ", out);
        if (!xp3_sort_values(c, keys, 2, values, n, order, same, &e)) write_error(&e);
        else for (size_t i = 0; i < n; i++) fprintf(out, "%zu%s ", order[i], same[i] ? "=" : "");
    }
    for (int k = 0; k < 2; k++)
    {
        Xp3Error e;
        Xp3KeyTable *t = xp3_keys_new(c, collations[k], k == 1, &e);
        fputs(" | keys ", out);
        for (size_t i = 0; i < n; i++)
        {
            size_t number;
            if (!xp3_keys_find(c, t, a, i, n - i > 1 && i % 3 == 2 ? 2 : 1, i % 5 != 4, &number, &e)) write_error(&e);
            else if (number == SIZE_MAX) fputs("- ", out);
            else fprintf(out, "%zu ", number);
        }
    }
}

/** What the functions of the interface make of the value. */
static void write_functions(Xp3Ctx *c, const Xp3Value *v, const Xp3Value **before)
{
    Xp3Error e;
    size_t n = xp3_value_size(v);
    const Xp3Value *a = xp3_value_atomize(c, v, &e);
    fputs(" | atomized ", out);
    write_value(c, a, &e);
    fputs(" | flat ", out);
    write_value(c, xp3_value_flatten(c, v, &e), &e);
    if (a && xp3_value_size(a) <= 20) write_orders(c, a);
    size_t num_nodes = 0;
    for (size_t i = 0; i < n; i++)
    {
        const char *uri, *local;
        fprintf(out, " | item %s ", xp3_value_type(v, i));
        if (xp3_value_node(v, i))
        {
            num_nodes++;
            const char *base = xp3_ctx_base_uri(c, xp3_value_node(v, i), &e);
            write_text(base ? base : "-");
        }
        if (xp3_value_qname(v, i, &uri, &local)) fprintf(out, "Q{%s}%s ", uri ? uri : "-", local);
        char *s = xp3_value_string(c, v, i, &e);
        if (s) write_text(s);
        else write_error(&e);
        free(s);
        if (xp3_value_map_size(v, i) != SIZE_MAX)
        {
            fprintf(out, " map %zu", xp3_value_map_size(v, i));
            for (size_t k = 0; k < xp3_value_map_size(v, i) && k < 20; k++)
            {
                const Xp3Value *key, *value;
                xp3_value_map_entry(c, v, i, k, &key, &value, &e);
                fputs(" ", out);
                write_value(c, key, &e);
                fputs("=", out);
                write_value(c, value, &e);
            }
        }
        if (xp3_value_array_size(v, i) != SIZE_MAX)
        {
            fprintf(out, " array %zu", xp3_value_array_size(v, i));
            for (size_t k = 0; k < xp3_value_array_size(v, i) && k < 20; k++)
            {
                fputs(" ", out);
                write_value(c, xp3_value_array_member(c, v, i, k, &e), &e);
            }
        }
    }
    for (size_t i = 0; a && i < xp3_value_size(a); i++)
    {
        Xp3Dec d;
        fputs(i ? " " : " | rounded ", out);
        if (xp3_value_rounded(c, a, i, &d)) write_text(xp3_decimal_to_string(c, d));
        else fputs("-", out);
    }
    if (num_nodes == n)
    {
        Xp3Value *twice = xp3_value_new(c);
        for (size_t i = 2 * n; i-- > 0;) xp3_value_add_item(c, twice, v, i % n);
        fputs(" | in order ", out);
        write_value(c, xp3_value_in_order(c, twice, &e), &e);
    }
    const Xp3Value *entry = xp3_map_entry(c, v, v, &e);
    fputs(" | entry ", out);
    write_value(c, entry, &e);
    fputs(" | join ", out);
    write_value(c, xp3_map_join(c, v, &e), &e);
    if (entry)
    {
        Xp3Value *two = xp3_value_new(c);
        xp3_value_add_item(c, two, entry, 0);
        xp3_value_add_item(c, two, entry, 0);
        fputs(" | join ", out);
        write_value(c, xp3_map_join(c, two, &e), &e);
    }
    fprintf(out, " | identical %d %d", xp3_value_identical(c, v, v), *before ? xp3_value_identical(c, v, *before) : 2);
    if (xp3_value_identical(c, v, v) && xp3_value_hash(v) != xp3_value_hash(xp3_value_keep(c, v, NULL))) fputs(" the hash differs", out);
    for (int k = 0; k < 8; k++)
    {
        fprintf(out, " | type %d %d ", k, xp3_value_instance(c, v, types[k]));
        write_value(c, xp3_value_convert(c, v, types[k], "value", &e), &e);
    }
    const Xp3Value *args[2] = { ((const HostData*)c->host->data)->values[1], ((const HostData*)c->host->data)->values[2] };
    for (size_t k = 0; k < 3; k++)
    {
        fprintf(out, " | call %zu ", k);
        write_value(c, xp3_value_call(c, v, args, k, &e), &e);
    }
    static const char *const params[3] =
    {
        "map { 'method': 'adaptive' }", "map { 'method': 'json', 'indent': true() }", "map { 'method': 'xml', 'indent': 3 }"
    };
    for (int k = 0; k < 3; k++)
    {
        char *s = xp3_value_serialize(c, v, params[k], &e);
        fputs(" | serialized ", out);
        if (s) write_text(s);
        else write_error(&e);
        free(s);
    }
    *before = xp3_value_keep(c, v, &e);
}

// The stylesheets ////////////////////////////////////////////////////////////////////////

static XmlDom *load(const char *file)
{
    FILE *f = fopen(file, "rb");
    if (!f) return NULL;
    char *text = NULL;
    size_t n = 0, cap = 0, k;
    do
    {
        if (n == cap) text = (char*)realloc(text, cap = cap ? 2 * cap : 65536);
        k = fread(text + n, 1, cap - n, f);
        n += k;
    }
    while (k > 0);
    fclose(f);
    XmlParseSettings ps;
    xml_parse_settings_default(&ps);
    ps.no_cdata = true;
    XmlParseError pe;
    memset(&pe, 0, sizeof(pe));
    XmlDom *dom = xml_parse_buffer(text, text + n, &ps, &pe);
    xml_parse_error_free(&pe);
    free(text);
    return dom;
}

typedef struct
{
    HostData host;
    Xp3Settings settings;
    // The context items and the nodes that the patterns are matched with.
    const Xp3Value *contexts, *nodes;
    const Xp3Value *before;
    const char *name;   // Of the stylesheet, without spaces.
    size_t number;      // Of the attribute.
} Sheet;

static void add_nodes(Xp3Ctx *c, Xp3Value *nodes, XMQNode *top)
{
    size_t first = xp3_value_size(nodes);
    for (XMQNode *n = top; n && xp3_value_size(nodes) < first + MAX_NODES; n = xp3_next_in_subtree(top, n))
    {
        xp3_value_add_node(c, nodes, n);
        XMQAttr *a = xml_node_kind(n) == XML_DOM_ELEMENT ? xml_node_first_attr(n) : NULL;
        for (; a; a = xml_attr_next(a)) xp3_value_add_node(c, nodes, xml_attr_node(a));
    }
}

static void write_pattern(Sheet *s, const Xp3Expr *p)
{
    Xp3Ctx *c = s->host.c;
    for (size_t i = 0; i < xp3_pattern_size(p); i++)
    {
        const char *name = xp3_pattern_name(p, i);
        fprintf(out, " | %zu %g %s ", i, xp3_pattern_priority(p, i), name ? name : "-");
        size_t num = 0, errors = 0;
        for (size_t k = 0; k < xp3_value_size(s->nodes); k++)
        {
            bool matches = false;
            Xp3Error e;
            if (xp3_pattern_match(c, p, i, s->nodes, k, &matches, &e))
            {
                if (!matches) continue;
                num++;
                fprintf(out, "%zu ", k);
            }
            else if (errors++ < 2) write_error(&e);
        }
        fprintf(out, "= %zu, %zu errors", num, errors);
    }
    size_t excluded = 0;
    for (size_t k = 0; k < xp3_value_size(s->nodes); k++)
    {
        XMQNode *n = xp3_value_node(s->nodes, k);
        if (n && xp3_pattern_excludes(p, n)) excluded++;
    }
    fprintf(out, " | excluded %zu", excluded);
}

static void write_expression(Sheet *s, const Xp3Expr *x)
{
    Xp3Ctx *c = s->host.c;
    bool functions_done = false;
    for (size_t i = 0; i <= xp3_value_size(s->contexts); i++)
    {
        Xp3ContextItem at;
        memset(&at, 0, sizeof(at));
        if (i > 0)
        {
            at.value = s->contexts;
            at.index = i - 1;
            at.pos = i;
            at.size = xp3_value_size(s->contexts);
        }
        Xp3Error e;
        xp3_scope_enter(c);
        const Xp3Value *v = xp3_run(c, x, &at, &e);
        fprintf(out, " | in %zu ", i);
        write_value(c, v, &e);
        bool b = false;
        if (xp3_run_boolean(c, x, &at, &b, &e)) fprintf(out, " %d", b);
        else fputs(" -", out);
        if (v && xp3_value_size(v) > 0 && xp3_value_size(v) <= 20 && !functions_done)
        {
            functions_done = true;
            write_functions(c, v, &s->before);
        }
        xp3_scope_leave(c, NULL, NULL);
    }
}

/** What an attribute is: P a pattern, T a type, X an expression, or 0. */
static int attribute_kind(const char *name)
{
    static const char *const patterns[] = { "match", "count", "from", "group-starting-with", "group-ending-with", NULL };
    static const char *const expressions[] =
    {
        "select", "test", "use", "group-by", "group-adjacent", "initial-value", "key", "value", "use-when", "array", "map",
        "for-each-item", "for-each-source", "xpath", "context-item", "with-params", "namespace-context", NULL
    };
    for (size_t i = 0; patterns[i]; i++) if (!strcmp(patterns[i], name)) return 'P';
    for (size_t i = 0; expressions[i]; i++) if (!strcmp(expressions[i], name)) return 'X';
    return strcmp(name, "as") ? 0 : 'T';
}

static void do_element(Sheet *s, XMQNode *e)
{
    // The namespaces in scope, the innermost first.
    XmlXPathNamespace nss[64];
    size_t num = 0;
    s->settings.default_element_namespace = NULL;
    for (XMQNode *p = e; p && xml_node_kind(p) == XML_DOM_ELEMENT; p = xml_node_parent(p))
    {
        for (XmlNs *ns = xml_node_first_ns_decl(p); ns && num < 64; ns = xml_ns_next_decl(ns))
        {
            if (!xml_ns_prefix(ns)) continue;
            nss[num].prefix = xml_ns_prefix(ns);
            nss[num++].uri = xml_ns_uri(ns);
        }
        XMQAttr *a = s->settings.default_element_namespace ? NULL : xml_node_get_attr(p, "xpath-default-namespace", NULL);
        if (a) s->settings.default_element_namespace = xml_node_string_value(xml_attr_node(a));
    }
    s->settings.namespaces = nss;
    s->settings.num_namespaces = num;
    for (XMQAttr *a = xml_node_first_attr(e); a; a = xml_attr_next(a))
    {
        const char *name = xml_attr_name(a);
        int kind = xml_node_ns_uri(xml_attr_node(a)) ? 0 : attribute_kind(name);
        if (!kind) continue;
        char *text = xml_node_string_value(xml_attr_node(a));
        Xp3Error error;
        Xp3Expr *x = kind == 'P' ? xp3_compile_pattern(text, &s->settings, &error) :
            kind == 'T' ? xp3_compile_type(text, &s->settings, &error) : xp3_compile(text, &s->settings, &error);
        begin_line();
        fprintf(out, "%s:%zu %s ", s->name, ++s->number, name);
        if (!x) write_error(&error);
        else
        {
            AstText b = { (char*)malloc(256), 0, 256 };
            if (kind == 'T') ast_seqtype(s->host.c, &b, x->type);
            else
            {
                ast_add(&b, "slots%zu", x->num_slots);
                ast_node(s->host.c, &b, x->ast);
            }
            fputs("A ", out);
            write_text(b.s);
            free(b.s);
            if (kind == 'P') write_pattern(s, x);
            else if (kind == 'X') write_expression(s, x);
            else for (size_t i = 0; i < NUM_VALUES; i++)
            {
                Xp3Error e2;
                fprintf(out, " | value %zu %d ", i, xp3_value_instance(s->host.c, s->host.values[i], x));
                write_value(s->host.c, xp3_value_convert(s->host.c, s->host.values[i], x, "value", &e2), &e2);
            }
        }
        end_line();
        free(text);
        // The functions in the values that are kept refer to the expression, so it is not freed.
    }
}

// The parts that the expressions of a stylesheet do not reach /////////////////////////////////////

typedef struct
{
    Xp3Ctx *c;
    const Xp3Value *value;   // Of every variable.
    const Xp3Expr *nested;   // Evaluated by the variable 1 with the context item value.
    int space;               // The rules, an address in spaces, or 0 for none.
    size_t num_loaded;
} DocHost;

static const char spaces[3] = "";

static bool find_any(void *data, const char *uri, const char *local, size_t *id)
{
    (void)data;
    (void)uri;
    *id = !strcmp(local, "nested");
    return true;
}

static const Xp3Value *doc_variable(void *data, size_t id, Xp3Error *error)
{
    DocHost *h = (DocHost*)data;
    if (!id) return h->value;
    Xp3ContextItem at = { h->value, 0, 1, 1 };
    return xp3_run(h->c, h->nested, &at, error);
}

static const Xp3Value *doc_call(void *data, size_t id, const Xp3Value *const *args, size_t num_args,
                                const Xp3ContextItem *context, Xp3Error *error)
{
    (void)id;
    (void)args;
    (void)num_args;
    (void)context;
    (void)error;
    return ((DocHost*)data)->value;
}

static void doc_loaded(void *data, XMQNode *document, const void *space)
{
    char n[64];
    snprintf(n, sizeof(n), "%zu/%d", ++((DocHost*)data)->num_loaded, space ? (int)((const char*)space - spaces) : 0);
    xml_node_set_attr(xml_dom_root_element(xml_node_dom(document)), "loaded", NULL, n);
}

static const void *doc_space(void *data)
{
    int space = ((DocHost*)data)->space;
    return space ? spaces + space : NULL;
}

static XmlDom *doc_load(void *data, const char *uri)
{
    (void)data;
    if (strstr(uri, "none")) return NULL;
    XmlDom *dom = xml_dom_new();
    XMQNode *e = xml_node_new_element(dom, "loaded", NULL);
    xml_dom_set_root_element(dom, e);
    xml_node_set_attr(e, "uri", NULL, uri);
    return dom;
}

static const Xp3Value *do_transform(void *data, Xp3Ctx *c, const Xp3Value *options, const char *base_uri, Xp3Error *error)
{
    if (xp3_value_map_size(options, 0) == 0)
    {
        snprintf(error->code, sizeof(error->code), "FOXT0002");
        snprintf(error->message, sizeof(error->message), "%s", (const char*)data);
        return NULL;
    }
    Xp3Value *key = xp3_value_new(c);
    xp3_value_add_string(c, key, base_uri ? base_uri : "-");
    return xp3_map_entry(c, key, options, error);
}

static const Xp3HostFunction *find_doc_function(void *data, const char *uri, const char *local, size_t arity)
{
    static const Xp3HostFunction hf = { 0, NULL, NULL };
    (void)data;
    (void)arity;
    return uri && !strcmp(uri, "http://example.com/p") && !strcmp(local, "f") ? &hf : NULL;
}

static size_t num_interface;

/** Evaluate the text and write the value. */
static const Xp3Value *write_run(DocHost *h, const Xp3Settings *settings, const char *text, const Xp3Value *context)
{
    Xp3Error e;
    begin_line();
    fprintf(out, "interface:%zu %s = ", ++num_interface, text);
    Xp3Expr *x = xp3_compile(text, settings, &e);
    Xp3ContextItem at = { context, 0, 1, 1 };
    const Xp3Value *v = x ? xp3_run(h->c, x, &at, &e) : NULL;
    write_value(h->c, v, &e);
    end_line();
    return v;
}

static void do_interface(void)
{
    static const char ctx_text[] = "<ctx><a/></ctx>", other_text[] = "<other/>", third_text[] = "<third/>";
    static const XmlXPathNamespace nss[1] = { { "p", "http://example.com/p" } };
    XmlDom *ctx = xml_parse_buffer(ctx_text, ctx_text + strlen(ctx_text), NULL, NULL);
    XmlDom *other = xml_parse_buffer(other_text, other_text + strlen(other_text), NULL, NULL);
    XmlDom *third = xml_parse_buffer(third_text, third_text + strlen(third_text), NULL, NULL);
    xml_dom_set_url(ctx, "http://example.com/doc/ctx.xml");
    xml_dom_set_url(other, "http://example.com/doc/other.xml");
    // The hosts: one that reads the documents, one that does not, and another without anything.
    DocHost h[3];
    memset(h, 0, sizeof(h));
    Xp3Names names = { NULL, find_any, find_doc_function };
    Xp3Host host[3] =
    {
        { &h[0], doc_variable, doc_call, doc_loaded, doc_space, doc_load },
        { &h[1], doc_variable, doc_call, NULL, NULL, NULL },
        { &h[2], NULL, NULL, NULL, NULL, NULL },
    };
    Xp3Settings settings[3];
    memset(settings, 0, sizeof(settings));
    const Xp3Value *contexts[3];
    for (int i = 0; i < 3; i++)
    {
        settings[i].names = &names;
        settings[i].base_uri = "http://example.com/base/";
        settings[i].namespaces = nss;
        settings[i].num_namespaces = 1;
        if (i < 2) settings[i].transform = do_transform;
        settings[i].transform_data = (void*)"no options";
        h[i].c = xp3_ctx_new(&settings[i], &host[i]);
        Xp3Value *v = xp3_value_new(h[i].c);
        xp3_value_add_node(h[i].c, v, xml_dom_document(ctx));
        contexts[i] = v;
        v = xp3_value_new(h[i].c);
        xp3_value_add_node(h[i].c, v, xml_dom_document(i == 1 ? third : other));
        h[i].value = v;
        h[i].nested = xp3_compile("name(*), doc-available('http://example.com/doc/ctx.xml')", &settings[i], NULL);
    }
    static const char *const texts[] =
    {
        "doc('x.xml') is doc('x.xml'), doc('x.xml')/*/@*/string(), base-uri(doc('x.xml'))",
        "doc-available('none.xml'), doc-available('x.xml')",
        "doc('none.xml')",
        "doc('http://example.com/doc/ctx.xml')/*/name()",
        "name(*), $nested, doc('http://example.com/doc/ctx.xml')/*/name()",
        "$nested",
        "$value/*/name()",
        "p:f()/*/name()",
        "p:f#0()/*/name()",
        "transform(map { })",
        "transform(map { 'a': 1 })",
        "for $i in 1 to 3 return transform(map { 'a': $i })?*?a",
        "static-base-uri(), document-uri(.)", NULL
    };
    for (int i = 0; i < 3; i++) for (size_t k = 0; texts[k]; k++) write_run(&h[i], &settings[i], texts[k], contexts[i]);
    // A document is read once for each rules.
    for (int i = 1; i < 6; i++)
    {
        h[0].space = i % 3;
        write_run(&h[0], &settings[0], "doc('x.xml')/*/@loaded/string(), doc('http://example.com/doc/ctx.xml')/*/name()", contexts[0]);
    }
    h[0].space = 0;
    // A function item keeps its host when it is called in another context.
    const Xp3Value *f = write_run(&h[1], &settings[1], "p:f#0, function() { p:f()/*/name(), $value/*/name() }, function() { error($value) }", contexts[1]);
    for (int i = 0; i < 3; i++)
    {
        for (size_t k = 0; k < 3; k++)
        {
            Xp3Error e;
            begin_line();
            fprintf(out, "interface:%zu call %d %zu ", ++num_interface, i, k);
            write_value(h[i].c, xp3_value_call(h[i].c, item_value(h[i].c, f, k), NULL, 0, &e), &e);
            end_line();
        }
        write_run(&h[i], &settings[i], "$value/*/name()", contexts[i]);
    }
    static const char *const uris[] = { "a.xml", "../b.xml", "http://example.com/c.xml", "a%zz.xml", "a.xml#b", "none.xml", NULL };
    for (size_t k = 0; uris[k]; k++)
    {
        for (int i = 0; i < 2; i++)
        {
            Xp3Error e;
            begin_line();
            XMQNode *d = xp3_ctx_document(h[i].c, uris[k], k == 1 ? "http://example.com/x/y/z" : "http://example.com/x/y", &e);
            fprintf(out, "interface:%zu document %d %s ", ++num_interface, i, uris[k]);
            if (d) write_text(xp3_ctx_base_uri(h[i].c, d, &e));
            else write_error(&e);
            fprintf(out, " %d", xp3_ctx_has_read(h[i].c, uris[k]));
            for (size_t n = 0; uris[n]; n++)
            {
                char abs[100];
                snprintf(abs, sizeof(abs), "http://example.com/x/%s", uris[n]);
                fprintf(out, " %d", xp3_ctx_has_read(h[i].c, abs));
            }
            end_line();
        }
    }
    static const char *const params[] =
    {
        "<serialization-parameters/>",
        "<o:serialization-parameters xmlns:o='http://www.w3.org/2010/xslt-xquery-serialization'><o:indent value='yes'/></o:serialization-parameters>",
        "<o:serialization-parameters xmlns:o='http://www.w3.org/2010/xslt-xquery-serialization'><o:indent value='maybe'/></o:serialization-parameters>",
        "<o:serialization-parameters xmlns:o='http://www.w3.org/2010/xslt-xquery-serialization'><o:nothing value='1'/></o:serialization-parameters>",
        "<o:serialization-parameters xmlns:o='http://www.w3.org/2010/xslt-xquery-serialization'><o:method value='xml'/><o:method value='xml'/></o:serialization-parameters>",
        "<o:other xmlns:o='http://www.w3.org/2010/xslt-xquery-serialization'/>", NULL
    };
    for (size_t k = 0; params[k]; k++)
    {
        XmlDom *dom = xml_parse_buffer(params[k], params[k] + strlen(params[k]), NULL, NULL);
        Xp3Error e;
        begin_line();
        fprintf(out, "interface:%zu parameters %zu ", ++num_interface, k);
        if (xp3_ctx_check_parameters(h[1].c, xml_dom_root_element(dom), &e)) fputs("valid", out);
        else write_error(&e);
        end_line();
        xml_dom_free(dom);
    }
    static const char *const regexes[][2] = { { "a+", "i" }, { "a+", "z" }, { "a(", "" }, { "[a-z&&]", "" }, { "", "" } };
    for (size_t k = 0; k < sizeof(regexes) / sizeof(regexes[0]); k++)
    {
        Xp3Error e;
        begin_line();
        fprintf(out, "interface:%zu regex %zu ", ++num_interface, k);
        if (xp3_ctx_regex(h[1].c, regexes[k][0], regexes[k][1], &e)) fputs("valid", out);
        else write_error(&e);
        end_line();
    }
    // The trees made after those of another context.
    write_run(&h[1], &settings[1], "generate-id(parse-xml('<a/>')), generate-id(parse-xml('<a/>'))", contexts[1]);
    xp3_ctx_number_after(h[2].c, h[1].c);
    write_run(&h[2], &settings[2], "generate-id(parse-xml('<a/>'))", contexts[2]);
    XMQNode *own = xml_node_new_element(xp3_ctx_dom(h[2].c), "own", NULL);
    xp3_ctx_own(h[2].c, own);
    XmlDom *dom = xml_dom_new();
    xp3_ctx_own_document(h[2].c, dom);
    Xp3Value *v = xp3_value_new(h[2].c);
    xp3_value_add_node(h[2].c, v, xml_dom_document(dom));
    xp3_value_add_node(h[2].c, v, own);
    for (int i = 0; i < 2; i++)
    {
        Xp3ContextItem at = { v, (size_t)i, 1, 1 };
        begin_line();
        fprintf(out, "interface:%zu own %d ", ++num_interface, i);
        write_value(h[2].c, xp3_run(h[2].c, xp3_compile("generate-id(), generate-id(parse-xml('<a/>'))", NULL, NULL), &at, NULL), NULL);
        write_value(h[2].c, xp3_value_in_order(h[2].c, v, NULL), NULL);
        end_line();
    }
    for (int i = 2; i >= 0; i--) xp3_ctx_free(h[i].c);
    xml_dom_free(ctx);
    xml_dom_free(other);
    xml_dom_free(third);
}

static const Xp3Value *value_of(Xp3Ctx *c, const char *text)
{
    Xp3Expr *e = xp3_compile(text, NULL, NULL);
    return xp3_run(c, e, NULL, NULL);
}

static void do_sheet(const char *file, char **docs, size_t num_docs)
{
    XmlDom *xsl = load(file);
    if (!xsl)
    {
        begin_line();
        fprintf(out, "%s - not parsed", file);
        end_line();
        return;
    }
    Sheet s;
    memset(&s, 0, sizeof(s));
    s.name = file;
    uint64_t seed = 1;
    Xp3Names names = { &s.host, find_variable, find_function };
    Xp3Host host = { &s.host, get_variable, call_function, NULL, NULL, NULL };
    s.settings.random_seed = &seed;
    s.settings.base_uri = "http://example.com/base/";
    s.settings.no_predeclared = true;
    s.settings.names = &names;
    Xp3Ctx *c = s.host.c = xp3_ctx_new(&s.settings, &host);

    Xp3Value *contexts = xp3_value_new(c), *nodes = xp3_value_new(c);
    XmlDom *doms[MAX_DOCS + 1];
    size_t num_doms = 0;
    doms[num_doms++] = xsl;
    for (size_t i = 0; i < num_docs; i++) if ((doms[num_doms] = load(docs[i]))) num_doms++;
    for (size_t i = 0; i < num_doms; i++)
    {
        XMQNode *d = xml_dom_document(doms[i]), *root = xml_dom_root_element(doms[i]);
        // The order of the trees, the same as in HostText.java.
        xml_node_set_line(d, -1000000 - (int)i);
        xml_dom_set_url(doms[i], i % 2 ? "" : "http://example.com/doc/a.xml");
        if (i % 2) xml_node_set_user_data(d, (void*)"http://example.com/made/b.xml");
        xp3_value_add_node(c, contexts, d);
        xp3_value_add_node(c, contexts, root);
        for (XMQNode *n = xml_node_first_child(root); n; n = xml_node_next(n))
        {
            if (xml_node_kind(n) != XML_DOM_ELEMENT) continue;
            xp3_value_add_node(c, contexts, n);
            break;
        }
        add_nodes(c, nodes, d);
    }
    // A tree without a document node.
    XMQNode *made = xml_node_new_element(xp3_ctx_dom(c), "a", NULL);
    xml_node_set_attr(made, "b", NULL, "c");
    xml_node_set_user_data(made, (void*)"http://example.com/made/c.xml");
    xml_node_append_child(made, xml_node_new_text(xp3_ctx_dom(c), "2"));
    xml_node_append_child(made, xml_node_new_element(xp3_ctx_dom(c), "d", NULL));
    xp3_ctx_own(c, made);
    xp3_value_add_node(c, contexts, made);
    add_nodes(c, nodes, made);
    xp3_value_add_integer(c, contexts, 7);
    xp3_value_add_integer(c, nodes, 7);
    xp3_value_add_string(c, nodes, "a");
    s.contexts = contexts;
    s.nodes = nodes;

    Xp3Value *v = xp3_value_new(c);
    s.host.values[0] = v;
    s.host.values[1] = v = xp3_value_new(c);
    xp3_value_add_string(c, v, "a");
    s.host.values[2] = v = xp3_value_new(c);
    xp3_value_add_integer(c, v, 3);
    s.host.values[3] = value_of(c, "3, 1, 2.0, 1e0, xs:float(1.1), 1.1");
    s.host.values[4] = v = xp3_value_new(c);
    xp3_value_add_double(c, v, 2.5);
    s.host.values[5] = v = xp3_value_new(c);
    xp3_value_add_node(c, v, xml_dom_root_element(doms[num_doms - 1]));
    s.host.values[6] = value_of(c, "'b', 'B', '10', 'a', 'A'");
    s.host.values[7] = v = xp3_value_new(c);
    xp3_value_add_untyped(c, v, "2");
    s.host.values[8] = v = xp3_value_new(c);
    xp3_value_add_qname(c, v, "http://example.com/ns", "p", "q");
    xp3_value_add_uri(c, v, "http://example.com/");
    xp3_value_add_boolean(c, v, true);

    XMQNode *root = xml_dom_root_element(xsl);
    for (XMQNode *n = root; n; n = xp3_next_in_subtree(root, n))
    {
        const char *uri = xml_node_kind(n) == XML_DOM_ELEMENT ? xml_node_ns_uri(n) : NULL;
        if (uri && !strcmp(uri, XSL)) do_element(&s, n);
    }
    xp3_ctx_free(c);
    for (size_t i = 0; i < num_doms; i++) xml_dom_free(doms[i]);
}

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        fprintf(stderr, "Usage: host_text LIST OUT\n");
        return 2;
    }
    FILE *list = fopen(argv[1], "r");
    file_out = fopen(argv[2], "w");
    if (!list || !file_out) return 2;
    make_functions();
    char line[4096];
    char *docs[MAX_DOCS];
    size_t num_docs = 0;
    while (fgets(line, sizeof(line), list))
    {
        line[strcspn(line, "\n")] = 0;
        if (line[0] == 'G') num_docs = 0;
        else if (line[0] == 'D' && num_docs < MAX_DOCS) docs[num_docs++] = strdup(line + 2);
        else if (line[0] == 'I') do_interface();
        else if (line[0] == 'S') do_sheet(line + 2, docs, num_docs);
    }
    fclose(list);
    return fclose(file_out) ? 2 : 0;
}
