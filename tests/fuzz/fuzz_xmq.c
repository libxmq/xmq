// libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
//
// Clang + libFuzzer in-process harness over the xmq, xml, html, json and yaml
// parsers and the xmq/xml/json printers, built with AddressSanitizer and
// UndefinedBehaviorSanitizer from an amalgamation of the parts (like dist/xmq.c).
//
// The first byte of the input selects the content type, the rest is parsed.
// \005 parses the rest as an ixml grammar, \006 parses the rest up to the first
// NUL as an ixml grammar and what follows the NUL as content with that grammar.
// \007 evaluates the rest up to the first NUL as an XPath 3.1 expression (select3) on the
// xml document that follows the NUL, or on a fixed document when there is no NUL.
// Built with -DFUZZ_CONTENT_TYPE=n the type is fixed and the whole input is parsed.
// A successful parse is printed back as xmq, xml and json.
//
// The input is copied into a buffer of exactly its size, without a NUL terminator,
// so AddressSanitizer reports a parser that reads at or beyond stop.
//
//   make build_fuzz_clang
//   build/x86_64-pc-linux-gnu/fuzz_clang/fuzzxmq fuzz_testcases/clang
//   (add a scratch corpus dir first to keep new inputs out of the seeds)

#include"xmq.h"
#include"parts/xml_dom.h"
#include"parts/xml_xpath31.h"
#include"parts/xmq_internals.h"

#include<stddef.h>
#include<stdint.h>
#include<stdlib.h>
#include<string.h>

static const XMQContentType types[] = {
    XMQ_CONTENT_XMQ,
    XMQ_CONTENT_XML,
    XMQ_CONTENT_HTML,
    XMQ_CONTENT_JSON,
    XMQ_CONTENT_YAML,
    XMQ_CONTENT_IXML,
    XMQ_CONTENT_IXML, // Grammar NUL content.
    XMQ_CONTENT_XML,  // XPath 3.1 expression NUL xml document.
};

// The document of an expression without one: elements, attributes, text, a namespace, a
// comment, a processing instruction and ids.
static const char select3_default_doc[] =
    "<?xml version=\"1.0\"?>\n"
    "<!DOCTYPE r [<!ATTLIST b id ID #IMPLIED>]>\n"
    "<r xmlns:p=\"urn:p\" a=\"1\" xml:lang=\"en\"><b id=\"i1\">x<c>2</c></b><b id=\"i2\" p:q=\"y\">3.5</b>"
    "<!--c--><?pi d?><p:d>2020-01-01</p:d><e/></r>";

#ifndef XMQ_NO_XPATH31
// Evaluate the expression (copied with a NUL, as from the command line) on the xml document
// (copied into a buffer of exactly its size), and print every item of the result.
static int eval_select3(const uint8_t *expr, size_t elen, const char *doc, size_t dlen)
{
    char *e = (char*)malloc(elen + 1);
    if (elen) memcpy(e, expr, elen);
    e[elen] = 0;
    char *d = (char*)malloc(dlen ? dlen : 1);
    if (dlen) memcpy(d, doc, dlen);
    XMQDoc *xd = NULL;
    if (xmqNewDoc(&xd) == XMQ_OK && xmqParseBufferWithType(xd, d, d + dlen, NULL, XMQ_CONTENT_XML, 0) == XMQ_OK)
    {
        // No static base URI: the documents are relative paths from the current directory.
        Xp3Settings settings;
        memset(&settings, 0, sizeof(settings));
        Xp3Error error;
        XmlDom *dom = xmq_get_dom(xd);
        Xp3Result *r = xp3_evaluate(e, xml_dom_document(dom), &settings, &error);
        if (r)
        {
            for (size_t i = 0; i < xp3_result_size(r); i++)
            {
                xp3_result_node(r, i);
                xp3_result_string(r, i);
                xp3_result_type(r, i);
            }
            xp3_result_free(r);
        }
    }
    xmqFreeDoc(xd);
    free(d);
    free(e);
    return 0;
}

static int parse_select3(const uint8_t *data, size_t size)
{
    const uint8_t *nul = (const uint8_t*)memchr(data, 0, size);
    if (!nul) return eval_select3(data, size, select3_default_doc, sizeof(select3_default_doc) - 1);
    size_t elen = nul - data;
    return eval_select3(data, elen, (const char*)nul + 1, size - elen - 1);
}
#endif

static void print_as(XMQDoc *doc, XMQContentType format)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return;
    char *start = NULL;
    char *stop = NULL;
    xmqSetOutputFormat(os, format);
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    free(start);
    xmqFreeOutputSettings(os);
}

// Parse the grammar before the first NUL and then the content after it with the grammar,
// both copied into buffers of exactly their size.
static int parse_with_ixml(const uint8_t *data, size_t size)
{
    const uint8_t *nul = (const uint8_t*)memchr(data, 0, size);
    if (!nul) return 0;
    size_t glen = nul - data;
    size_t clen = size - glen - 1;
    char *g = (char*)malloc(glen ? glen : 1);
    char *c = (char*)malloc(clen ? clen : 1);
    if (glen) memcpy(g, data, glen);
    if (clen) memcpy(c, nul + 1, clen);

    XMQDoc *gd = NULL;
    XMQDoc *cd = NULL;
    if (xmqNewDoc(&gd) == XMQ_OK && xmqNewDoc(&cd) == XMQ_OK &&
        xmqParseBufferWithType(gd, g, g + glen, NULL, XMQ_CONTENT_IXML, 0) == XMQ_OK)
    {
        if (xmqParseBufferWithIXML(cd, c, c + clen, gd, 0) == XMQ_OK)
        {
            print_as(cd, XMQ_CONTENT_XMQ);
            print_as(cd, XMQ_CONTENT_XML);
        }
    }
    xmqFreeDoc(cd);
    xmqFreeDoc(gd);
    free(g);
    free(c);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size > 65536) return 0;
#ifndef FUZZ_CONTENT_TYPE
    if (size < 1) return 0;
#endif

#if defined(FUZZ_CONTENT_TYPE) && FUZZ_CONTENT_TYPE == 7
    // Built for select3 (make run_fuzz_clang_select3): the whole input is the expression.
    return parse_select3(data, size);
#endif
#if defined(FUZZ_CONTENT_TYPE) && FUZZ_CONTENT_TYPE == 6
    // Built for ixml (make run_fuzz_clang_ixmlparse): a grammar, a NUL and the content.
    return parse_with_ixml(data, size);
#endif
#ifdef FUZZ_CONTENT_TYPE
    // Built for one content type (-DFUZZ_CONTENT_TYPE=0 for xmq, see make run_fuzz_clang_xmq),
    // the whole input is the content, so a finding is a plain file of that type.
    XMQContentType ct = types[FUZZ_CONTENT_TYPE];
    size_t skip = 0;
#else
    size_t type = data[0] % (sizeof(types)/sizeof(types[0]));
    XMQContentType ct = types[type];
    size_t skip = 1;
    if (type == 6) return parse_with_ixml(data + skip, size - skip);
#ifndef XMQ_NO_XPATH31
    if (type == 7) return parse_select3(data + skip, size - skip);
#endif
#endif
    size_t len = size - skip;
    char *buf = (char*)malloc(len ? len : 1);
    if (len) memcpy(buf, data + skip, len);
    const char *start = buf;
    const char *stop = buf + len;

    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) { free(buf); return 0; }

    if (xmqParseBufferWithType(doc, start, stop, NULL, ct, 0) == XMQ_OK)
    {
        print_as(doc, XMQ_CONTENT_XMQ);
        print_as(doc, XMQ_CONTENT_XML);
        print_as(doc, XMQ_CONTENT_JSON);
    }

    xmqFreeDoc(doc);
    free(buf);
    return 0;
}
