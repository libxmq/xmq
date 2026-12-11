/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Evaluate XPath 3.1 expressions with the evaluator of select3, for the comparison with
   Saxon in tests/test_saxon.sh. The same output as tests/saxon/Xp31Saxon.java:

     xp3_print expressions.txt doc.xml...

   Each document starts with "### file", or the single line "### file PARSE" when it cannot
   be parsed. For each expression: "== expression", then a line per item, "xs:type value"
   for an atomic value, "node PATH" for a node (PATH as fn:path() writes it), "map(*) TEXT",
   "array(*) TEXT" or "function(*) TEXT" with the canonical text of xp3_result_string, or
   a single line "ERROR CODE", or "NOTIMPL what" when select3 does not implement the
   expression yet.
   The document is parsed without whitespace trimming, like Saxon does. */

#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/xml_dom.h"
#include"parts/xml_xpath31.h"

#include<stdbool.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<unistd.h>

static void print_escaped(const char *s)
{
    for (; *s; s++)
    {
        switch (*s)
        {
        case '\\': fputs("\\\\", stdout); break;
        case '\n': fputs("\\n", stdout); break;
        case '\r': fputs("\\r", stdout); break;
        case '\t': fputs("\\t", stdout); break;
        default: putchar(*s);
        }
    }
}

static bool is_text(XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_TEXT || k == XML_DOM_CDATA;
}

static bool same_name(XMQNode *a, XMQNode *b)
{
    const char *ua = xml_node_ns_uri(a), *ub = xml_node_ns_uri(b);
    if (!ua) ua = "";
    if (!ub) ub = "";
    return !strcmp(xml_node_name(a), xml_node_name(b)) && !strcmp(ua, ub);
}

/** The position among the preceding siblings that the step of fn:path counts. */
static int position(XMQNode *n)
{
    int p = 1;
    XmlNodeKind k = xml_node_kind(n);
    for (XMQNode *s = xml_node_prev(n); s; s = xml_node_prev(s))
    {
        XmlNodeKind sk = xml_node_kind(s);
        if (k == XML_DOM_ELEMENT && sk == XML_DOM_ELEMENT && same_name(s, n)) p++;
        else if (is_text(n) && is_text(s))
        {
            // Adjacent text nodes are one text node in XDM.
            if (!xml_node_next(s) || !is_text(xml_node_next(s))) p++;
        }
        else if (k == XML_DOM_COMMENT && sk == XML_DOM_COMMENT) p++;
        else if (k == XML_DOM_PI && sk == XML_DOM_PI && !strcmp(xml_node_name(s), xml_node_name(n))) p++;
    }
    return p;
}

static void print_path(XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    if (k == XML_DOM_DOCUMENT)
    {
        putchar('/');
        return;
    }
    XMQNode *parent = xml_node_parent(n);
    if (!parent)
    {
        // A node without a parent (eg the result of fn:analyze-string) is the root itself.
        fputs("Q{http://www.w3.org/2005/xpath-functions}root()", stdout);
        return;
    }
    if (xml_node_kind(parent) != XML_DOM_DOCUMENT)
    {
        print_path(parent);
    }
    putchar('/');
    const char *uri = xml_node_ns_uri(n);
    switch (k)
    {
    case XML_DOM_ELEMENT:
        printf("Q{%s}%s[%d]", uri ? uri : "", xml_node_name(n), position(n));
        break;
    case XML_DOM_ATTRIBUTE:
        if (uri && uri[0]) printf("@Q{%s}%s", uri, xml_node_name(n));
        else printf("@%s", xml_node_name(n));
        break;
    case XML_DOM_TEXT: case XML_DOM_CDATA:
        printf("text()[%d]", position(n));
        break;
    case XML_DOM_COMMENT:
        printf("comment()[%d]", position(n));
        break;
    case XML_DOM_PI:
        printf("processing-instruction(%s)[%d]", xml_node_name(n), position(n));
        break;
    default:
        printf("unknown(%d)", (int)k);
    }
}

static void evaluate_all(const char *file, char **expressions, size_t num_expressions)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK ||
        xmqParseFileWithType(doc, file, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) != XMQ_OK)
    {
        printf("### %s PARSE\n", file);
        xmqFreeDoc(doc);
        return;
    }
    printf("### %s\n", file);
    XmlDom *dom = xmq_get_dom(doc);

    // The prefixes declared on the root element, like select3.
    XmlXPathNamespace namespaces[64];
    Xp3Settings settings;
    memset(&settings, 0, sizeof(settings));
    settings.namespaces = namespaces;
    settings.num_namespaces = 0;
    // Like select3 on the command line: the static base URI is the current directory and
    // the document has the URI of its file. Xp31Saxon sets the same base URI.
    char base_uri[4200] = "";
    char cwd[4096];
    if (getcwd(cwd, sizeof(cwd)))
    {
        snprintf(base_uri, sizeof(base_uri), "file://%s/", cwd);
        settings.base_uri = base_uri;
    }
    if (!xml_dom_url(dom)) xml_dom_set_url(dom, file);
    XMQNode *root = xml_dom_root_element(dom);
    for (XmlNs *ns = root ? xml_node_first_ns_decl(root) : NULL; ns && settings.num_namespaces < 64; ns = xml_ns_next_decl(ns))
    {
        if (!xml_ns_prefix(ns) || !xml_ns_prefix(ns)[0]) continue;
        namespaces[settings.num_namespaces].prefix = xml_ns_prefix(ns);
        namespaces[settings.num_namespaces].uri = xml_ns_uri(ns);
        settings.num_namespaces++;
    }

    for (size_t e = 0; e < num_expressions; e++)
    {
        const char *line = expressions[e];
        printf("== %s\n", line);
        Xp3Error error;
        Xp3Result *r = xp3_evaluate(line, xml_dom_document(dom), &settings, &error);
        if (!r)
        {
            if (error.not_implemented) printf("NOTIMPL %s\n", error.message);
            else printf("ERROR %s\n", error.code);
            continue;
        }
        for (size_t i = 0; i < xp3_result_size(r); i++)
        {
            XMQNode *n = xp3_result_node(r, i);
            if (n)
            {
                fputs("node ", stdout);
                print_path(n);
                putchar('\n');
            }
            else
            {
                printf("%s ", xp3_result_type(r, i));
                print_escaped(xp3_result_string(r, i));
                putchar('\n');
            }
        }
        xp3_result_free(r);
    }
    xmqFreeDoc(doc);
}

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        fprintf(stderr, "Usage: xp3_print expressions.txt doc.xml...\n");
        return 2;
    }
    FILE *f = fopen(argv[1], "r");
    if (!f)
    {
        fprintf(stderr, "xp3_print: cannot read %s\n", argv[1]);
        return 2;
    }
    char **expressions = NULL;
    size_t num = 0;
    char line[8192];
    while (fgets(line, sizeof(line), f))
    {
        size_t len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
        if (len == 0) continue;
        expressions = (char**)realloc(expressions, (num + 1) * sizeof(char*));
        expressions[num++] = strdup(line);
    }
    fclose(f);
    for (int i = 2; i < argc; i++) evaluate_all(argv[i], expressions, num);
    for (size_t i = 0; i < num; i++) free(expressions[i]);
    free(expressions);
    return 0;
}
