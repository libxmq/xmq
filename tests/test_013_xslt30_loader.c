/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The loader of XMQXsltSettings in XSLT 3.0: it gets the uris of xsl:include, fn:doc and
// document() as written when they have a scheme (xmq:name), it reads every document when it is
// set, and a document it cannot give is the error FODC0002.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmq.h"

static XMQDoc *parse(const char *s, XMQContentType type)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    if (xmqParseBufferWithType(doc, s, NULL, NULL, type, XMQ_FLAG_TRIM_NONE) != XMQ_OK) printf("ERROR: cannot parse %s\n%s\n", s, xmqDocError(doc));
    return doc;
}

typedef struct
{
    char asked[1024]; // The uris the loader got.
} Asked;

static XMQDoc *loader(void *user_data, const char *uri)
{
    Asked *a = (Asked*)user_data;
    size_t n = strlen(a->asked);
    snprintf(a->asked + n, sizeof(a->asked) - n, "%s ", uri);
    if (!strcmp(uri, "xmq:cities")) return parse("cities { city = Lund city = Umeå }", XMQ_CONTENT_XMQ);
    if (!strcmp(uri, "xmq:common"))
    {
        return parse("xsl:stylesheet(version = 3.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)"
                     "{ xsl:template(name = head) { h = Cities } }", XMQ_CONTENT_XMQ);
    }
    return NULL;
}

static bool test(const char *name, const char *body, XMQStatus status, const char *expected, const char *asked)
{
    char xsl[2048];
    snprintf(xsl, sizeof(xsl), "<xsl:stylesheet version='3.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>"
             "<xsl:include href='xmq:common'/><xsl:output omit-xml-declaration='yes'/>"
             "<xsl:template match='/'>%s</xsl:template></xsl:stylesheet>", body);
    XMQDoc *style = parse(xsl, XMQ_CONTENT_XML), *doc = parse("<a/>", XMQ_CONTENT_XML), *result = NULL;
    Asked a;
    memset(&a, 0, sizeof(a));
    XMQXslt *xslt = NULL;
    XMQXsltSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.loader = loader;
    settings.loader_user_data = &a;
    settings.message_callback = NULL;
    XMQStatus rc = xmqCompileXslt(style, &settings, &xslt);
    if (rc == XMQ_OK) rc = xmqTransform(xslt, doc, &result);
    char *s = result ? xmqSaveXsltResult(xslt, result, NULL) : NULL;
    const char *error = rc == XMQ_OK ? NULL : xmqDocError(rc == XMQ_ERROR_XSLT_COMPILE ? style : doc);
    const char *got = s ? s : error ? error : "";
    bool ok = rc == status && strstr(got, expected) != NULL && !strcmp(a.asked, asked);
    if (!ok) printf("ERROR: %s expected %d %s asked %s\ngot %d %s asked %s\n", name, status, expected, asked, rc, got, a.asked);
    free(s);
    xmqFreeDoc(result);
    xmqFreeXslt(xslt);
    xmqFreeDoc(doc);
    xmqFreeDoc(style);
    return ok;
}

int main(int argc, char **argv)
{
    bool ok = test("doc", "<r><xsl:call-template name='head'/><xsl:value-of select=\"doc('xmq:cities')//city\" separator=','/></r>",
                   XMQ_OK, "<r><h>Cities</h>Lund,Umeå</r>", "xmq:common xmq:cities ");
    // The same uri gives the same document, it is read once.
    ok &= test("document", "<r><xsl:value-of select=\"count(document('xmq:cities')//city | doc('xmq:cities')//city)\"/></r>",
               XMQ_OK, "<r>2</r>", "xmq:common xmq:cities ");
    ok &= test("doc-available", "<r><xsl:value-of select=\"doc-available('xmq:nope'), doc-available('xmq:cities')\"/></r>",
               XMQ_OK, "<r>false true</r>", "xmq:common xmq:nope xmq:cities ");
    ok &= test("missing", "<r><xsl:value-of select=\"doc('xmq:nope')\"/></r>",
               XMQ_ERROR_XSLT_TRANSFORM, "FODC0002", "xmq:common xmq:nope ");
    return ok ? 0 : 1;
}
