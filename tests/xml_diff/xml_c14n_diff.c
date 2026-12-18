/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

   Differential test of the native canonical xml (parts/xml_c14n.c) against libxml2's c14n.c.

   Every document is parsed by each library on its own, as xmllint --c14n does
   (XML_PARSE_DTDATTR | XML_PARSE_NOENT, the native parser with dtd_attr and xml_expand_entities),
   with no external resources (libxml2 gets an entity loader that loads nothing, the native
   parser never loads), and canonicalized by each library. The bytes are compared:

   1. Every file: Canonical XML 1.0, Exclusive 1.0 and 1.1, with and without comments.
   2. Every file: random document subsets (-r rounds:seed). Each node gets its index in document
      order (an element, then its attributes, then its children; adjacent text nodes share an
      index), a namespace node the index of its element and its prefix; a hash of the seed and the
      index decides visibility, so both trees get the same subset. Exclusive c14n also gets a random
      InclusiveNamespaces prefix list taken from the prefixes of the document.
   3. The libxml2 c14n suite (-s DIR, 3rdparty/libxml2): the XPath node sets and namespace lists
      of test/c14n, evaluated by each library's XPath.

   A document that only one library can parse is classified PARSE (the parsers are compared by
   xml_parse_diff, here it only means no c14n comparison), both rejecting is BOTH_REJECT. Files
   listed in the expected differences file (-x) are reported as EXPECTED. Exit code 1 on any
   unexpected difference, or an expected difference that is no longer seen.

   This tool links libxml2 and is only used as a development test (make testdiff).
*/

#include"parts/xml_dom.h"
#include"parts/xml_parser.h"
#include"parts/xml_xpath.h"
#include"parts/xml_c14n.h"
#include"parts/membuffer.h"

#include<libxml/tree.h>
#include<libxml/parser.h>
#include<libxml/c14n.h>
#include<libxml/xpath.h>
#include<libxml/xpathInternals.h>
#include<libxml/xmlIO.h>

#include<dirent.h>
#include<stdarg.h>
#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

static int verbose_ = 0;
static int same_ = 0, diff_ = 0, parse_ = 0, both_reject_ = 0, expected_ = 0, files_ = 0;

#define MAX_EXPECTED 256
static char *expected_files_[MAX_EXPECTED];
static int expected_hit_[MAX_EXPECTED];
static int num_expected_ = 0;

// The parts' logging (always.c) calls into xmq.c, which is not linked here.
char *xmqLineVPrintf(XMQLineConfig *lc, const char *element_name, va_list ap)
{
    (void)lc; (void)ap;
    return strdup(element_name ? element_name : "");
}

static void load_expected(const char *file)
{
    FILE *f = fopen(file, "r");
    if (!f) return;
    char line[1024];
    while (fgets(line, sizeof(line), f) && num_expected_ < MAX_EXPECTED)
    {
        if (line[0] == '#' || line[0] == '\n') continue;
        char *sp = strpbrk(line, " \t\n");
        if (sp) *sp = 0;
        expected_files_[num_expected_++] = strdup(line);
    }
    fclose(f);
}

/** Is this case (file path, or suite name) listed as an expected difference? */
static int is_expected(const char *name)
{
    size_t fl = strlen(name);
    for (int k = 0; k < num_expected_; ++k)
    {
        size_t el = strlen(expected_files_[k]);
        if (fl >= el && !strcmp(name + fl - el, expected_files_[k]))
        {
            expected_hit_[k] = 1;
            return 1;
        }
    }
    return 0;
}

static char *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    MemBuffer *mb = new_membuffer();
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) membuffer_append_region(mb, buf, buf + n);
    fclose(f);
    *len = membuffer_used(mb);
    membuffer_append_null(mb);
    return free_membuffer_but_return_trimmed_content(mb);
}

// libxml2 loads no external entity or dtd, like the native parser.
static xmlParserInputPtr no_loader(const char *url, const char *id, xmlParserCtxtPtr ctxt)
{
    (void)url; (void)id; (void)ctxt;
    return NULL;
}

static void quiet_error(void *ctx, const xmlError *error)
{
    (void)ctx; (void)error;
}

static xmlDocPtr lx_parse(const char *path, const char *buf, size_t len)
{
    return xmlReadMemory(buf, (int)len, path, NULL, XML_PARSE_DTDATTR | XML_PARSE_NOENT | XML_PARSE_NONET);
}

static XmlDom *nx_parse(const char *path, const char *buf, size_t len)
{
    XmlParseSettings settings;
    xml_parse_settings_default(&settings);
    settings.source_name = path;
    settings.dtd_attr = true;
    XmlParseError err;
    memset(&err, 0, sizeof(err));
    XmlDom *dom = xml_parse_buffer(buf, buf + len, &settings, &err);
    if (dom && !xml_expand_entities(dom, xml_dom_document(dom), NULL, len, &settings, &err))
    {
        xml_dom_free(dom);
        dom = NULL;
    }
    xml_parse_error_free(&err);
    return dom;
}

// Node indexes //////////////////////////////////////////////////////////////////////////

typedef struct
{
    const void **keys;
    int *values;
    size_t cap, used;
} PtrMap;

static size_t ptr_hash(const void *p)
{
    uintptr_t x = (uintptr_t)p;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    return (size_t)x;
}

static void map_put(PtrMap *m, const void *k, int v);

static void map_grow(PtrMap *m)
{
    PtrMap n = { NULL, NULL, m->cap ? m->cap * 2 : 1024, 0 };
    n.keys = (const void**)calloc(n.cap, sizeof(void*));
    n.values = (int*)calloc(n.cap, sizeof(int));
    for (size_t i = 0; i < m->cap; i++) if (m->keys[i]) map_put(&n, m->keys[i], m->values[i]);
    free(m->keys);
    free(m->values);
    *m = n;
}

static void map_put(PtrMap *m, const void *k, int v)
{
    if ((m->used + 1) * 2 > m->cap) map_grow(m);
    size_t i = ptr_hash(k) & (m->cap - 1);
    while (m->keys[i] && m->keys[i] != k) i = (i + 1) & (m->cap - 1);
    if (!m->keys[i]) m->used++;
    m->keys[i] = k;
    m->values[i] = v;
}

static int map_get(const PtrMap *m, const void *k)
{
    if (!m->cap) return -1;
    size_t i = ptr_hash(k) & (m->cap - 1);
    while (m->keys[i])
    {
        if (m->keys[i] == k) return m->values[i];
        i = (i + 1) & (m->cap - 1);
    }
    return -1;
}

static void map_free(PtrMap *m)
{
    free(m->keys);
    free(m->values);
    memset(m, 0, sizeof(*m));
}

static int is_lx_text(xmlNodePtr n)
{
    return n && (n->type == XML_TEXT_NODE || n->type == XML_CDATA_SECTION_NODE);
}

static void lx_index(xmlNodePtr n, PtrMap *m, int *next)
{
    for (; n; n = n->next)
    {
        switch (n->type)
        {
        case XML_ELEMENT_NODE:
            map_put(m, n, (*next)++);
            for (xmlAttrPtr a = n->properties; a; a = a->next) map_put(m, a, (*next)++);
            lx_index(n->children, m, next);
            break;
        case XML_TEXT_NODE:
        case XML_CDATA_SECTION_NODE:
            map_put(m, n, is_lx_text(n->prev) ? (*next) - 1 : (*next)++);
            break;
        case XML_COMMENT_NODE:
        case XML_PI_NODE:
            map_put(m, n, (*next)++);
            break;
        default:
            break;
        }
    }
}

static int is_nx_text(XMQNode *n)
{
    return n && (xml_node_kind(n) == XML_DOM_TEXT || xml_node_kind(n) == XML_DOM_CDATA);
}

static void nx_index(XMQNode *n, PtrMap *m, int *next)
{
    XMQNode *prev = NULL;
    for (; n; prev = n, n = xml_node_next(n))
    {
        switch (xml_node_kind(n))
        {
        case XML_DOM_ELEMENT:
            map_put(m, n, (*next)++);
            for (XMQAttr *a = xml_node_first_attr(n); a; a = xml_attr_next(a)) map_put(m, a, (*next)++);
            nx_index(xml_node_first_child(n), m, next);
            break;
        case XML_DOM_TEXT:
        case XML_DOM_CDATA:
            map_put(m, n, is_nx_text(prev) ? (*next) - 1 : (*next)++);
            break;
        case XML_DOM_COMMENT:
        case XML_DOM_PI:
            map_put(m, n, (*next)++);
            break;
        default:
            break;
        }
    }
}

typedef struct
{
    PtrMap map;
    uint64_t seed;
    unsigned density; // A node is invisible when its hash % 8 >= density.
} Subset;

static uint64_t mix(uint64_t x)
{
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return x;
}

static int visible(const Subset *s, int index, const char *prefix)
{
    uint64_t h = mix(s->seed ^ mix((uint64_t)(index + 2)));
    if (prefix)
    {
        h = mix(h ^ 0x6e73);
        for (const char *p = prefix; *p; p++) h = mix(h ^ (unsigned char)*p);
    }
    return (h % 8) < s->density;
}

static int lx_visible(void *user_data, xmlNodePtr node, xmlNodePtr parent)
{
    const Subset *s = (const Subset*)user_data;
    if (node && node->type == XML_NAMESPACE_DECL)
    {
        xmlNsPtr ns = (xmlNsPtr)node;
        return visible(s, map_get(&s->map, parent), ns->prefix ? (const char*)ns->prefix : "");
    }
    if (node && node->type == XML_DOCUMENT_NODE) return 1;
    return visible(s, map_get(&s->map, node), NULL);
}

static int nx_visible(void *user_data, const XMQNode *node, const XmlNs *ns, const XMQNode *parent)
{
    const Subset *s = (const Subset*)user_data;
    if (ns)
    {
        const char *prefix = xml_ns_prefix(ns);
        return visible(s, map_get(&s->map, parent), prefix ? prefix : "");
    }
    if (node && xml_node_kind(node) == XML_DOM_DOCUMENT) return 1;
    return visible(s, map_get(&s->map, node), NULL);
}

// Canonicalization by both //////////////////////////////////////////////////////////////

typedef struct
{
    int ret;
    char *out;
    size_t len;
} Result;

static Result lx_c14n(xmlDocPtr doc, Subset *subset, xmlNodeSetPtr nodes, int mode, const char **prefixes, int comments)
{
    Result r = { -1, NULL, 0 };
    if (subset)
    {
        xmlOutputBufferPtr buf = xmlAllocOutputBuffer(NULL);
        r.ret = xmlC14NExecute(doc, lx_visible, subset, mode, (xmlChar**)prefixes, comments, buf);
        if (r.ret >= 0)
        {
            r.len = xmlOutputBufferGetSize(buf);
            r.out = (char*)malloc(r.len + 1);
            memcpy(r.out, xmlOutputBufferGetContent(buf), r.len);
            r.out[r.len] = 0;
        }
        xmlOutputBufferClose(buf);
        return r;
    }
    xmlChar *out = NULL;
    r.ret = xmlC14NDocDumpMemory(doc, nodes, mode, (xmlChar**)prefixes, comments, &out);
    if (r.ret >= 0 && out)
    {
        r.len = (size_t)r.ret;
        r.out = (char*)malloc(r.len + 1);
        memcpy(r.out, out, r.len);
        r.out[r.len] = 0;
    }
    if (out) xmlFree(out);
    return r;
}

static Result nx_c14n(XmlDom *dom, Subset *subset, XmlXPathResult *nodes, int mode, const char **prefixes, int comments)
{
    Result r = { -1, NULL, 0 };
    char *error = NULL;
    if (subset)
    {
        MemBuffer *mb = new_membuffer();
        r.ret = xml_c14n_execute(dom, nx_visible, subset, mode, prefixes, comments, mb, &error);
        r.len = membuffer_used(mb);
        membuffer_append_null(mb);
        r.out = free_membuffer_but_return_trimmed_content(mb);
        if (r.ret < 0)
        {
            free(r.out);
            r.out = NULL;
        }
    }
    else
    {
        char *out = NULL;
        r.ret = xml_c14n_doc_dump_memory(dom, nodes, mode, prefixes, comments, &out, &error);
        if (r.ret >= 0)
        {
            r.len = (size_t)r.ret;
            r.out = out;
        }
        else free(out);
    }
    free(error);
    return r;
}

static const char *mode_name(int mode)
{
    return mode == XML_C14N_MODE_1_0 ? "c14n" : mode == XML_C14N_MODE_EXCLUSIVE_1_0 ? "exc" : "c14n11";
}

/** Compare the two results of one case, print a difference. */
static void compare(const char *name, const char *what, Result *lx, Result *nx, int expected)
{
    int differs = (lx->ret < 0) != (nx->ret < 0) ||
                  (lx->ret >= 0 && (lx->len != nx->len || memcmp(lx->out, nx->out, lx->len)));
    if (!differs)
    {
        same_++;
        if (verbose_) printf("SAME %s %s\n", what, name);
    }
    else if (expected) expected_++;
    else
    {
        diff_++;
        printf("DIFF %s %s\n", what, name);
        printf("  libxml2 (%d): %.*s\n", lx->ret, lx->ret >= 0 ? (int)(lx->len < 600 ? lx->len : 600) : 0, lx->out ? lx->out : "");
        printf("  native  (%d): %.*s\n", nx->ret, nx->ret >= 0 ? (int)(nx->len < 600 ? nx->len : 600) : 0, nx->out ? nx->out : "");
    }
    free(lx->out);
    free(nx->out);
}

/** The prefixes declared in the document (libxml2 tree), "#default" for a default namespace. */
static void lx_prefixes(xmlNodePtr n, const char **out, int *num, int max)
{
    for (; n; n = n->next)
    {
        if (n->type != XML_ELEMENT_NODE) continue;
        for (xmlNsPtr ns = n->nsDef; ns; ns = ns->next)
        {
            const char *p = ns->prefix ? (const char*)ns->prefix : "#default";
            int dup = 0;
            for (int i = 0; i < *num && !dup; i++) dup = !strcmp(out[i], p);
            if (!dup && *num < max) out[(*num)++] = p;
        }
        lx_prefixes(n->children, out, num, max);
    }
}

static int rounds_ = 4;
static uint64_t round_seed_ = 1;

static void test_file(const char *path)
{
    size_t len = 0;
    char *buf = read_file(path, &len);
    if (!buf) return;
    files_++;
    xmlDocPtr doc = lx_parse(path, buf, len);
    XmlDom *dom = nx_parse(path, buf, len);
    int expected = is_expected(path);
    if (!doc || !dom)
    {
        if (!doc && !dom) both_reject_++;
        else
        {
            parse_++;
            if (verbose_) printf("PARSE %s only %s parses\n", path, doc ? "libxml2" : "native");
        }
        if (doc) xmlFreeDoc(doc);
        if (dom) xml_dom_free(dom);
        free(buf);
        return;
    }

    int modes[] = { XML_C14N_MODE_1_0, XML_C14N_MODE_EXCLUSIVE_1_0, XML_C14N_MODE_1_1 };
    char what[64];
    for (int m = 0; m < 3; m++)
    {
        for (int comments = 0; comments < 2; comments++)
        {
            Result lx = lx_c14n(doc, NULL, NULL, modes[m], NULL, comments);
            Result nx = nx_c14n(dom, NULL, NULL, modes[m], NULL, comments);
            snprintf(what, sizeof(what), "%s%s", mode_name(modes[m]), comments ? "+comments" : "");
            compare(path, what, &lx, &nx, expected);
        }
    }

    if (rounds_ > 0)
    {
        Subset ls = { { 0 }, 0, 0 }, ns = { { 0 }, 0, 0 };
        int next = 0;
        lx_index(doc->children, &ls.map, &next);
        int lx_count = next;
        next = 0;
        nx_index(xml_node_first_child(xml_dom_document(dom)), &ns.map, &next);
        if (next != lx_count)
        {
            // The trees differ in shape (text nodes, dtd): no common subset, the full c14n above compares them.
            if (verbose_) printf("SHAPE %s libxml2 %d nodes, native %d\n", path, lx_count, next);
        }
        else
        {
            const char *all[64];
            int num_prefixes = 0;
            lx_prefixes(doc->children, all, &num_prefixes, 64);
            for (int r = 0; r < rounds_; r++)
            {
                uint64_t seed = mix(round_seed_ ^ mix((uint64_t)files_ * 131 + (uint64_t)r));
                ls.seed = ns.seed = seed;
                ls.density = ns.density = 3 + (unsigned)(mix(seed) % 6); // 3/8 .. 8/8 visible
                int mode = modes[mix(seed ^ 7) % 3];
                int comments = (int)(mix(seed ^ 11) % 2);
                const char *prefixes[65];
                int np = 0;
                if (mode == XML_C14N_MODE_EXCLUSIVE_1_0)
                {
                    for (int i = 0; i < num_prefixes; i++) if (mix(seed ^ (uint64_t)(i + 100)) % 2) prefixes[np++] = all[i];
                }
                prefixes[np] = NULL;
                Result lx = lx_c14n(doc, &ls, NULL, mode, np ? prefixes : NULL, comments);
                Result nx = nx_c14n(dom, &ns, NULL, mode, np ? prefixes : NULL, comments);
                snprintf(what, sizeof(what), "subset %s%s density=%u/8 seed=%llu prefixes=%d", mode_name(mode),
                         comments ? "+comments" : "", ls.density, (unsigned long long)seed, np);
                compare(path, what, &lx, &nx, expected);
            }
        }
        map_free(&ls.map);
        map_free(&ns.map);
    }
    xmlFreeDoc(doc);
    xml_dom_free(dom);
    free(buf);
}

// The libxml2 c14n suite ////////////////////////////////////////////////////////////////

/** The XPath element of an .xpath file, parsed by libxml2 (load_xpath_expr of runtest.c). */
static xmlXPathObjectPtr lx_xpath(xmlDocPtr doc, const char *path)
{
    size_t len = 0;
    char *buf = read_file(path, &len);
    if (!buf) return NULL;
    xmlDocPtr xdoc = lx_parse(path, buf, len);
    free(buf);
    if (!xdoc) return NULL;
    xmlNodePtr node = xdoc->children;
    while (node && !(node->type == XML_ELEMENT_NODE && !strcmp((const char*)node->name, "XPath"))) node = node->next;
    xmlXPathObjectPtr r = NULL;
    if (node)
    {
        xmlChar *expr = xmlNodeGetContent(node);
        xmlXPathContextPtr ctx = xmlXPathNewContext(doc);
        for (xmlNsPtr ns = node->nsDef; ns; ns = ns->next)
        {
            if (ns->prefix) xmlXPathRegisterNs(ctx, ns->prefix, ns->href);
        }
        r = xmlXPathEvalExpression(expr, ctx);
        xmlXPathFreeContext(ctx);
        xmlFree(expr);
    }
    xmlFreeDoc(xdoc);
    return r;
}

/** The same with the native parser and XPath. */
static XmlXPathResult *nx_xpath(XmlDom *doc, const char *path)
{
    size_t len = 0;
    char *buf = read_file(path, &len);
    if (!buf) return NULL;
    XmlDom *xdom = nx_parse(path, buf, len);
    free(buf);
    if (!xdom) return NULL;
    XMQNode *node = xml_node_first_child(xml_dom_document(xdom));
    while (node && !(xml_node_kind(node) == XML_DOM_ELEMENT && !strcmp(xml_node_name(node), "XPath"))) node = xml_node_next(node);
    XmlXPathResult *r = NULL;
    if (node)
    {
        char *expr = xml_node_string_value(node);
        XmlXPathNamespace nss[32];
        size_t num = 0;
        for (const XmlNs *ns = xml_node_first_ns_decl(node); ns && num < 32; ns = xml_ns_next_decl(ns))
        {
            if (!xml_ns_prefix(ns)) continue;
            nss[num].prefix = xml_ns_prefix(ns);
            nss[num].uri = xml_ns_uri(ns);
            num++;
        }
        XmlXPathSettings settings;
        xml_xpath_settings_default(&settings);
        settings.namespaces = nss;
        settings.num_namespaces = num;
        XmlXPathError err;
        memset(&err, 0, sizeof(err));
        r = xml_xpath_eval(expr, xml_dom_document(doc), &settings, &err);
        free(expr);
    }
    xml_dom_free(xdom);
    return r;
}

/** parse_list of runtest.c: strip surrounding single quotes, split on commas. */
static char **parse_list(char *str)
{
    size_t len = strlen(str);
    while (len > 0 && (str[len-1] == '\n' || str[len-1] == '\r')) str[--len] = 0;
    if (len >= 2 && str[0] == '\'' && str[len-1] == '\'')
    {
        str[len-1] = 0;
        str++;
    }
    char **out = (char**)calloc(len + 2, sizeof(char*));
    size_t n = 0;
    while (*str)
    {
        out[n++] = str;
        while (*str != ',' && *str) str++;
        if (*str == ',') *(str++) = 0;
    }
    out[n] = NULL;
    return out;
}

static int name_compare(const void *a, const void *b)
{
    return strcmp(*(char * const *)a, *(char * const *)b);
}

static void test_suite_case(const char *dir, const char *subdir, const char *base, int comments, int mode)
{
    char xml[700], xpath[700], nsf[700], name[700];
    snprintf(xml, sizeof(xml), "%s/test/c14n/%s/%s.xml", dir, subdir, base);
    snprintf(xpath, sizeof(xpath), "%s/test/c14n/%s/%s.xpath", dir, subdir, base);
    snprintf(nsf, sizeof(nsf), "%s/test/c14n/%s/%s.ns", dir, subdir, base);
    snprintf(name, sizeof(name), "c14n-suite/%s/%s", subdir, base);
    int expected = is_expected(name);
    size_t len = 0;
    char *buf = read_file(xml, &len);
    if (!buf) return;
    xmlDocPtr doc = lx_parse(xml, buf, len);
    XmlDom *dom = nx_parse(xml, buf, len);
    free(buf);
    if (!doc || !dom)
    {
        if (!doc && !dom) both_reject_++;
        else if (expected) expected_++;
        else
        {
            parse_++;
            printf("PARSE %s only %s parses\n", name, doc ? "libxml2" : "native");
        }
        if (doc) xmlFreeDoc(doc);
        if (dom) xml_dom_free(dom);
        return;
    }
    xmlXPathObjectPtr lr = NULL;
    XmlXPathResult *nr = NULL;
    FILE *f = fopen(xpath, "rb");
    int has_xpath = f != NULL;
    if (f) fclose(f);
    if (has_xpath)
    {
        lr = lx_xpath(doc, xpath);
        nr = nx_xpath(dom, xpath);
    }
    size_t nslen = 0;
    char *nslist = read_file(nsf, &nslen);
    char **prefixes = nslist ? parse_list(nslist) : NULL;
    if (has_xpath && (!lr || !nr))
    {
        if (expected) expected_++;
        else
        {
            diff_++;
            printf("DIFF %s xpath: libxml2 %s, native %s\n", name, lr ? "ok" : "fails", nr ? "ok" : "fails");
        }
    }
    else
    {
        Result lx = lx_c14n(doc, NULL, lr ? lr->nodesetval : NULL, mode, (const char**)prefixes, comments);
        Result nx = nx_c14n(dom, NULL, nr, mode, (const char**)prefixes, comments);
        compare(name, "suite", &lx, &nx, expected);
    }
    free(prefixes);
    free(nslist);
    if (lr) xmlXPathFreeObject(lr);
    if (nr) xml_xpath_result_free(nr);
    xmlFreeDoc(doc);
    xml_dom_free(dom);
}

static void test_suite(const char *dir)
{
    struct { const char *subdir; int comments; int mode; } suites[] =
    {
        { "with-comments", 1, XML_C14N_MODE_1_0 },
        { "without-comments", 0, XML_C14N_MODE_1_0 },
        { "exc-without-comments", 0, XML_C14N_MODE_EXCLUSIVE_1_0 },
        { "1-1-without-comments", 0, XML_C14N_MODE_1_1 },
    };
    for (size_t s = 0; s < sizeof(suites) / sizeof(suites[0]); s++)
    {
        char path[700];
        snprintf(path, sizeof(path), "%s/test/c14n/%s", dir, suites[s].subdir);
        DIR *d = opendir(path);
        if (!d)
        {
            printf("DIFF cannot open %s\n", path);
            diff_++;
            continue;
        }
        char *names[256];
        int n = 0;
        struct dirent *e;
        while ((e = readdir(d)) != NULL && n < 256)
        {
            size_t l = strlen(e->d_name);
            if (l > 4 && !strcmp(e->d_name + l - 4, ".xml")) names[n++] = strndup(e->d_name, l - 4);
        }
        closedir(d);
        qsort(names, n, sizeof(char*), name_compare);
        for (int i = 0; i < n; i++)
        {
            test_suite_case(dir, suites[s].subdir, names[i], suites[s].comments, suites[s].mode);
            free(names[i]);
        }
    }
}

int main(int argc, char **argv)
{
    // Line buffered, so that the progress can be followed in a log file.
    setvbuf(stdout, NULL, _IOLBF, 0);
    xmlSetExternalEntityLoader(no_loader);
    xmlSetStructuredErrorFunc(NULL, quiet_error);
    int num_files = 0;
    for (int i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "-v")) { verbose_++; continue; }
        if (!strcmp(argv[i], "-x") && i + 1 < argc) { load_expected(argv[++i]); continue; }
        if (!strcmp(argv[i], "-s") && i + 1 < argc) { test_suite(argv[++i]); continue; }
        if (!strcmp(argv[i], "-r") && i + 1 < argc)
        {
            unsigned long long seed = 1;
            if (sscanf(argv[++i], "%d:%llu", &rounds_, &seed) >= 1) round_seed_ = seed;
            continue;
        }
        if (++num_files % 500 == 0) printf("c14n [%d] files\n", num_files);
        test_file(argv[i]);
    }
    xmlCleanupParser();
    int stale = 0;
    for (int k = 0; k < num_expected_; ++k)
    {
        if (!expected_hit_[k])
        {
            printf("EXPECTED DIFFERENCE NOT SEEN (remove from list?): %s\n", expected_files_[k]);
            stale++;
        }
        free(expected_files_[k]);
    }
    printf("xml_c14n_diff: %d files, %d same, %d differ, %d expected differences, %d parsed by only one (PARSE), %d both reject\n",
           files_, same_, diff_, expected_, parse_, both_reject_);
    return (diff_ || stale) ? 1 : 0;
}
