/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Serialize the result of a stylesheet of version 3.0 with xmqSaveXsltResult. Without a method
// in xsl:output it depends on the result: html for an html element, else xml.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmq.h"

static XMQDoc *parse(const char *s)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    if (xmqParseBufferWithType(doc, s, NULL, NULL, XMQ_CONTENT_XML, 0) != XMQ_OK) printf("ERROR: cannot parse %s\n", s);
    return doc;
}

static bool test(const char *output, const char *content, const char *expected)
{
    char xsl[1024];
    snprintf(xsl, sizeof(xsl), "<xsl:stylesheet version='3.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>"
             "%s<xsl:template match='/'>%s</xsl:template></xsl:stylesheet>", output, content);
    XMQDoc *style = parse(xsl), *doc = parse("<a/>"), *result = NULL;
    XMQXslt *xslt = NULL;
    size_t len = 0;
    char *s = NULL;
    if (xmqCompileXslt(style, NULL, &xslt) == XMQ_OK && xmqTransform(xslt, doc, &result) == XMQ_OK)
    {
        s = xmqSaveXsltResult(xslt, result, &len);
    }
    bool ok = s && !strcmp(s, expected) && len == strlen(expected);
    if (!ok) printf("ERROR: expected >%s< got >%s<\n", expected, s ? s : "nothing");
    free(s);
    xmqFreeDoc(result);
    xmqFreeXslt(xslt);
    xmqFreeDoc(doc);
    xmqFreeDoc(style);
    return ok;
}

int main(int argc, char **argv)
{
    bool ok = test("", "<b>1<br/></b>", "<?xml version=\"1.0\" encoding=\"UTF-8\"?><b>1<br/></b>");
    ok &= test("<xsl:output indent='no'/>", "<html><br/></html>", "<!DOCTYPE html><html><br></html>");
    ok &= test("<xsl:output method='text'/>", "<b>1</b>", "1");
    ok &= test("<xsl:output method='json'/>", "<xsl:sequence select='array{1, 2}'/>", "[1,2]");
    return ok ? 0 : 1;
}
