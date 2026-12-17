/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The packages of xsl:use-package given in XMQXsltSettings: documents parsed from xml, xmq and
// json, the highest version that matches is used, the documents can be freed when the stylesheet
// is compiled, and a missing package is an error of the compilation.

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

static bool test(const char *name, const char *range, XMQDoc **packages, size_t num, XMQStatus status, const char *expected)
{
    char xsl[1024];
    snprintf(xsl, sizeof(xsl), "<xsl:stylesheet version='3.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform' xmlns:g='urn:greet'"
             " exclude-result-prefixes='g'><xsl:output omit-xml-declaration='yes'/>"
             "<xsl:use-package name='urn:greet' package-version='%s'/>"
             "<xsl:template match='/'><out><xsl:value-of select='g:hello(string(/a))'/></out></xsl:template></xsl:stylesheet>", range);
    XMQDoc *style = parse(xsl, XMQ_CONTENT_XML), *doc = parse("<a>you</a>", XMQ_CONTENT_XML), *result = NULL;
    XMQXslt *xslt = NULL;
    XMQXsltSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.packages = packages;
    settings.num_packages = num;
    XMQStatus rc = xmqCompileXslt(style, &settings, &xslt);
    // The packages are not needed after the compilation.
    for (size_t i = 0; i < num; i++) xmqFreeDoc(packages[i]);
    if (rc == XMQ_OK) rc = xmqTransform(xslt, doc, &result);
    char *s = result ? xmqSaveXsltResult(xslt, result, NULL) : NULL;
    const char *error = xmqDocError(style);
    const char *got = s ? s : error ? error : "";
    bool ok = rc == status && strstr(got, expected) != NULL;
    if (!ok) printf("ERROR: %s expected %d %s\ngot %d %s\n", name, status, expected, rc, got);
    free(s);
    xmqFreeDoc(result);
    xmqFreeXslt(xslt);
    xmqFreeDoc(doc);
    xmqFreeDoc(style);
    return ok;
}

static const char *xml_package(const char *version, const char *greeting)
{
    static char buf[1024];
    snprintf(buf, sizeof(buf), "<xsl:package name='urn:greet' package-version='%s' version='3.0'"
             " xmlns:xsl='http://www.w3.org/1999/XSL/Transform' xmlns:g='urn:greet'>"
             "<xsl:function name='g:hello' visibility='public'><xsl:param name='w'/>"
             "<xsl:sequence select=\"'%s ' || $w\"/></xsl:function></xsl:package>", version, greeting);
    return buf;
}

int main(int argc, char **argv)
{
    const char *xmq = "xsl:package(name = urn:greet package-version = 1.5 version = 3.0\n"
                      "            xmlns:xsl = http://www.w3.org/1999/XSL/Transform xmlns:g = urn:greet)\n"
                      "{ xsl:function(name = g:hello visibility = public) { xsl:param(name = w) xsl:sequence(select = \"'Hej ' || $w\") } }";
    const char *json = "{\"_\":\"xsl:package\",\"_name\":\"urn:greet\",\"_package-version\":\"2.0\",\"_version\":\"3.0\","
                       "\"_xmlns:xsl\":\"http://www.w3.org/1999/XSL/Transform\",\"_xmlns:g\":\"urn:greet\","
                       "\"xsl:function\":{\"_name\":\"g:hello\",\"_visibility\":\"public\",\"xsl:param\":{\"_name\":\"w\"},"
                       "\"xsl:sequence\":{\"_select\":\"'Hallo ' || $w\"}}}";
    bool ok = true;
    XMQDoc *p[3];
    p[0] = parse(xml_package("1.0", "Hi"), XMQ_CONTENT_XML);
    ok &= test("xml", "1.0", p, 1, XMQ_OK, "<out>Hi you</out>");
    p[0] = parse(xmq, XMQ_CONTENT_XMQ);
    ok &= test("xmq", "*", p, 1, XMQ_OK, "<out>Hej you</out>");
    p[0] = parse(json, XMQ_CONTENT_JSON);
    ok &= test("json", "2", p, 1, XMQ_OK, "<out>Hallo you</out>");
    // All three: the highest version that matches.
    p[0] = parse(xml_package("1.0", "Hi"), XMQ_CONTENT_XML);
    p[1] = parse(xmq, XMQ_CONTENT_XMQ);
    p[2] = parse(json, XMQ_CONTENT_JSON);
    ok &= test("highest", "1.*", p, 3, XMQ_OK, "<out>Hej you</out>");
    p[0] = parse(xml_package("1.0", "Hi"), XMQ_CONTENT_XML);
    ok &= test("no version", "3", p, 1, XMQ_ERROR_XSLT_COMPILE, "XTSE3000");
    ok &= test("none", "*", NULL, 0, XMQ_ERROR_XSLT_COMPILE, "XTSE3000");
    return ok ? 0 : 1;
}
