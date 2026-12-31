// libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
//
// Built with dist style xmq.c and some of XMQ_NO_XMQ_PRINTING, XMQ_NO_JSON, XMQ_NO_YAML,
// XMQ_NO_LIBXSLT, XMQ_NO_XSD, XMQ_NO_IXML and XMQ_NO_HTML (see tests/test_excluded.sh). Every api of an excluded
// part must return XMQ_ERROR_EXCLUDED_FROM_BUILD (or fail), the others must work.

#include"xmq.h"

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

static int failed = 0;

static void check(const char *what, int ok)
{
    if (!ok)
    {
        printf("ERROR: %s\n", what);
        failed = 1;
    }
}

static XMQDoc *new_doc()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) exit(1);
    return doc;
}

static XMQDoc *parse(const char *content, XMQContentType ct, bool *ok)
{
    XMQDoc *doc = new_doc();
    *ok = xmqParseBufferWithType(doc, content, content+strlen(content), NULL, ct, 0) == XMQ_OK;
    return doc;
}

static char *print(XMQDoc *doc, XMQContentType ct)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) exit(1);
    char *start = NULL;
    char *stop = NULL;
    xmqSetOutputFormat(os, ct);
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    return start;
}

// A part that is excluded fails with XMQ_ERROR_EXCLUDED_FROM_BUILD and a message.
static void check_excluded(const char *what, XMQDoc *doc)
{
    char buf[256];
    snprintf(buf, sizeof(buf), "%s: expected XMQ_ERROR_EXCLUDED_FROM_BUILD got %d", what, (int)xmqDocErrno(doc));
    check(buf, xmqDocErrno(doc) == XMQ_ERROR_EXCLUDED_FROM_BUILD);
    const char *e = xmqDocError(doc);
    snprintf(buf, sizeof(buf), "%s: expected an excluded error message got %s", what, e ? e : "NULL");
    check(buf, e && strstr(e, "was excluded when xmq was built"));
}

int main()
{
    bool ok;

    // The xml parser and printer are never excluded.
    XMQDoc *doc = parse("<a><b>1</b></a>", XMQ_CONTENT_XML, &ok);
    check("parse xml", ok);
    char *xml = print(doc, XMQ_CONTENT_XML);
    check("print xml", xml && strstr(xml, "<b>1</b>"));
    free(xml);

    // xmq parsing is never excluded, only the xmq printing.
    XMQDoc *xdoc = parse("a{b=1}", XMQ_CONTENT_XMQ, &ok);
    check("parse xmq", ok);
    xmqFreeDoc(xdoc);

    char *xmq = print(doc, XMQ_CONTENT_XMQ);
#ifdef XMQ_NO_XMQ_PRINTING
    check("print xmq excluded", !xmq || !*xmq);
    check_excluded("print xmq", doc);
    check("xmqCompactQuote excluded", xmqCompactQuote("a b") == NULL);
#else
    check("print xmq", xmq && strstr(xmq, "b = 1"));
    char *q = xmqCompactQuote("a b");
    check("xmqCompactQuote", q && !strcmp(q, "'a b'"));
    free(q);
#endif
    free(xmq);
    xmqFreeDoc(doc);

    doc = parse("{\"a\":1}", XMQ_CONTENT_JSON, &ok);
#ifdef XMQ_NO_JSON
    check("parse json excluded", !ok);
    check_excluded("parse json", doc);
#else
    check("parse json", ok);
#endif
    xmqFreeDoc(doc);

    doc = parse("<a><b>1</b></a>", XMQ_CONTENT_XML, &ok);
    char *json = print(doc, XMQ_CONTENT_JSON);
#ifdef XMQ_NO_JSON
    check("print json excluded", !json || !*json);
    check_excluded("print json", doc);
#else
    check("print json", json && strstr(json, "\"b\": 1"));
#endif
    free(json);
    xmqFreeDoc(doc);

    doc = parse("a: 1\n", XMQ_CONTENT_YAML, &ok);
#ifdef XMQ_NO_YAML
    check("parse yaml excluded", !ok);
    check_excluded("parse yaml", doc);
#else
    check("parse yaml", ok);
#endif
    xmqFreeDoc(doc);

    doc = parse("<a><b>1</b></a>", XMQ_CONTENT_XML, &ok);
    char *yaml = print(doc, XMQ_CONTENT_YAML);
#ifdef XMQ_NO_YAML
    check("print yaml excluded", !yaml || !*yaml);
    check_excluded("print yaml", doc);
#else
    check("print yaml", yaml && strstr(yaml, "b: 1"));
#endif
    free(yaml);

    const char *xsl = "<xsl:stylesheet version='1.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>"
        "<xsl:output method='text'/><xsl:template match='/'><xsl:value-of select='/a/b'/></xsl:template>"
        "</xsl:stylesheet>";
    XMQDoc *style = parse(xsl, XMQ_CONTENT_XML, &ok);
    XMQXslt *xslt = NULL;
    XMQStatus status = xmqCompileXslt(style, NULL, &xslt);
    XMQDoc *result = NULL;
#ifdef XMQ_NO_LIBXSLT
    check("xmqCompileXslt excluded", status == XMQ_ERROR_EXCLUDED_FROM_BUILD && xslt == NULL);
    check("xmqSetXsltParamDoc excluded", xmqSetXsltParamDoc(NULL, "d", doc) == XMQ_ERROR_EXCLUDED_FROM_BUILD);
    check("xmqSetXsltStart excluded", xmqSetXsltStart(NULL, "t", NULL) == XMQ_ERROR_EXCLUDED_FROM_BUILD);
    check("xmqXsltErrorCode excluded", xmqXsltErrorCode(style) == NULL);
    check_excluded("xmqCompileXslt", style);
    status = xmqTransform(NULL, doc, &result);
    check("xmqTransform excluded", status == XMQ_ERROR_EXCLUDED_FROM_BUILD && result == NULL);
#else
    check("xmqCompileXslt", status == XMQ_OK && xslt != NULL);
    status = xmqTransform(xslt, doc, &result);
    check("xmqTransform", status == XMQ_OK);
    size_t len = 0;
    char *out = xmqSaveXsltResult(xslt, result, &len);
    check("xmqSaveXsltResult", out && !strcmp(out, "1"));
    free(out);
    xmqFreeDoc(result);
#endif
    xmqFreeXslt(xslt);
    xmqFreeDoc(style);

#if !defined(XMQ_NO_LIBXSLT)
    // The xslt html output method needs the html serializer.
    const char *xslh = "<xsl:stylesheet version='1.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>"
        "<xsl:output method='html'/><xsl:template match='/'><p><xsl:value-of select='/a/b'/></p></xsl:template>"
        "</xsl:stylesheet>";
    XMQDoc *styleh = parse(xslh, XMQ_CONTENT_XML, &ok);
    XMQXslt *xslth = NULL;
    check("xmqCompileXslt html method", xmqCompileXslt(styleh, NULL, &xslth) == XMQ_OK);
    XMQDoc *resulth = NULL;
    check("xmqTransform html method", xmqTransform(xslth, doc, &resulth) == XMQ_OK);
    size_t hlen = 0;
    char *hout = xmqSaveXsltResult(xslth, resulth, &hlen);
#ifdef XMQ_NO_HTML
    // Like an unknown output method: the message is reported and the result is empty.
    check("xslt html output excluded", !hout || !*hout);
#else
    check("xslt html output", hout && strstr(hout, "<p>1</p>"));
#endif
    free(hout);
    xmqFreeDoc(resulth);
    xmqFreeXslt(xslth);
    xmqFreeDoc(styleh);
#endif

    const char *xsd = "<xs:schema xmlns:xs='http://www.w3.org/2001/XMLSchema'>"
        "<xs:element name='a'><xs:complexType><xs:sequence><xs:element name='b' type='xs:int'/>"
        "</xs:sequence></xs:complexType></xs:element></xs:schema>";
    XMQDoc *schema = parse(xsd, XMQ_CONTENT_XML, &ok);
    XMQXsd *xsdc = NULL;
    status = xmqCompileXsd(schema, NULL, &xsdc);
#ifdef XMQ_NO_XSD
    check("xmqCompileXsd excluded", status == XMQ_ERROR_EXCLUDED_FROM_BUILD && xsdc == NULL);
    check_excluded("xmqCompileXsd", schema);
    check("xmqValidate excluded", xmqValidate(NULL, doc) == XMQ_ERROR_EXCLUDED_FROM_BUILD);
#else
    check("xmqCompileXsd", status == XMQ_OK && xsdc != NULL);
    check("xmqValidate", xmqValidate(xsdc, doc) == XMQ_OK);
#endif
    xmqFreeXsd(xsdc);
    xmqFreeDoc(schema);
    xmqFreeDoc(doc);

    const char *ixml = "s = 'a', b. b = 'b'.";
    XMQDoc *grammar = parse(ixml, XMQ_CONTENT_IXML, &ok);
#ifdef XMQ_NO_IXML
    check("parse ixml grammar excluded", !ok);
    check_excluded("parse ixml grammar", grammar);
    doc = new_doc();
    check("xmqParseBufferWithIXML excluded", xmqParseBufferWithIXML(doc, "ab", NULL, grammar, 0) != XMQ_OK);
    check_excluded("xmqParseBufferWithIXML", doc);
#else
    check("parse ixml grammar", ok);
    doc = new_doc();
    const char *in = "ab";
    check("xmqParseBufferWithIXML", xmqParseBufferWithIXML(doc, in, in+2, grammar, 0) == XMQ_OK);
    char *ix = print(doc, XMQ_CONTENT_XML);
    check("print ixml result", ix && strstr(ix, "<s>a<b>b</b></s>"));
    free(ix);
#endif
    xmqFreeDoc(doc);
    xmqFreeDoc(grammar);

    doc = parse("<html><body><p>x</p></body></html>", XMQ_CONTENT_HTML, &ok);
#ifdef XMQ_NO_HTML
    check("parse html excluded", !ok);
    check_excluded("parse html", doc);
#else
    check("parse html", ok);
#endif
    xmqFreeDoc(doc);
    // (Content starting with <html is detected as html and is not accepted as xml.)
    doc = parse("<a><p>x</p></a>", XMQ_CONTENT_XML, &ok);
    char *html = print(doc, XMQ_CONTENT_HTML);
#ifdef XMQ_NO_HTML
    check("print html excluded", !html || !*html);
    check_excluded("print html", doc);
#else
    check("print html", html && strstr(html, "<p>x</p>"));
#endif
    free(html);
    xmqFreeDoc(doc);

    // The features compiled in.
    const char *f = xmqFeatures();
#ifdef XMQ_NO_JSON
    check("features without json", !strstr(f, " json"));
#else
    check("features with json", strstr(f, " json") != NULL);
#endif
#ifdef XMQ_NO_IXML
    check("features without ixml", !strstr(f, " ixml"));
#else
    check("features with ixml", strstr(f, " ixml") != NULL);
#endif
#ifdef XMQ_NO_HTML
    check("features without html", !strstr(f, " html"));
#else
    check("features with html", strstr(f, " html") != NULL);
#endif
#ifdef XMQ_NO_XPATH31
    check("features without xpath31", !strstr(f, " xpath31"));
#else
    check("features with xpath31", strstr(f, " xpath31") != NULL);
#endif

    // XPath 3.1: without it there are no settings and no sequences, but every function can be called.
    XMQXPath3 *xp = NULL;
    XMQSequence *seq = NULL;
    XMQDoc *from_seq = NULL;
    int64_t number = 0;
    doc = parse("<a><b>1</b></a>", XMQ_CONTENT_XML, &ok);
    status = xmqNewXPath3(&xp);
#ifdef XMQ_NO_XPATH31
    check("xmqNewXPath3 excluded", status == XMQ_ERROR_EXCLUDED_FROM_BUILD && xp == NULL);
    check("xmqSelect3 excluded", xmqSelect3(doc, "//b", NULL, &seq) == XMQ_ERROR_EXCLUDED_FROM_BUILD && seq == NULL);
    check("xmqSetXPath3Param excluded", xmqSetXPath3Param(xp, "n", "1", true) == XMQ_ERROR_EXCLUDED_FROM_BUILD);
    check("the sequence excluded", xmqSequenceStatus(seq) == XMQ_ERROR_EXCLUDED_FROM_BUILD && xmqSequenceCount(seq) == 0 &&
          xmqSequenceLong(seq, 0, &number) == XMQ_ERROR_EXCLUDED_FROM_BUILD && !xmqSequenceNode(seq, 0) && !xmqSequenceError(seq) &&
          xmqSequenceKind(seq, 0) == XMQ_ITEM_NONE && xmqSequenceToDoc(seq, &from_seq) == XMQ_ERROR_EXCLUDED_FROM_BUILD);
#else
    check("xmqNewXPath3", status == XMQ_OK && xp != NULL);
    check("xmqSetXPath3Param", xmqSetXPath3Param(xp, "n", "1", true) == XMQ_OK);
    check("xmqSelect3", xmqSelect3(doc, "//b + $n", xp, &seq) == XMQ_OK && xmqSequenceLong(seq, 0, &number) == XMQ_OK && number == 2);
    check("xmqSequenceToDoc", xmqSequenceToDoc(seq, &from_seq) == XMQ_OK && from_seq != NULL);
#endif
    xmqFreeDoc(from_seq);
    xmqFreeSequence(seq);
    xmqFreeXPath3(xp);
    xmqFreeDoc(doc);

    if (!failed) printf("OK\n");
    return failed;
}
