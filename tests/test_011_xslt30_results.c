/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The results of xsl:result-document given to the result callback of the settings: the uri, the
// document and the serialized text. The callback can refuse a result, and a transform that fails
// calls it for none.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmq.h"

typedef struct
{
    char text[4096];
    int accept; // How many results to accept.
} Got;

static bool on_result(void *user_data, const char *uri, XMQDoc *result, const char *text, size_t len)
{
    Got *got = (Got*)user_data;
    const char *a = "none";
    XMQQuery *q = NULL;
    if (xmqNewQuery(result, NULL, &q) != XMQ_OK) return false;
    xmqGetString(q, "/a", &a);
    size_t n = strlen(got->text);
    n += (size_t)snprintf(got->text + n, sizeof(got->text) - n, "%s a=%s len=%zu ", uri, a, len);
    xmqFreeQuery(q);
    for (size_t i = 0; i < len; i++) n += (size_t)snprintf(got->text + n, sizeof(got->text) - n, "%02x", (unsigned char)text[i]);
    snprintf(got->text + n, sizeof(got->text) - n, "\n");
    return got->accept-- > 0;
}

static void on_message(void *user_data, const char *message)
{
    Got *got = (Got*)user_data;
    size_t n = strlen(got->text);
    snprintf(got->text + n, sizeof(got->text) - n, "%s", message);
}

static XMQDoc *parse(const char *s)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    if (xmqParseBufferWithType(doc, s, NULL, NULL, XMQ_CONTENT_XML, 0) != XMQ_OK) printf("ERROR: cannot parse %s\n", s);
    return doc;
}

static bool test(const char *content, const char *dir, int accept, XMQStatus status, const char *principal, const char *expected)
{
    char xsl[2048];
    snprintf(xsl, sizeof(xsl), "<xsl:stylesheet version='3.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>"
             "<xsl:output omit-xml-declaration='yes'/><xsl:template match='/'>%s</xsl:template></xsl:stylesheet>", content);
    XMQDoc *style = parse(xsl), *doc = parse("<r/>"), *result = NULL;
    XMQXslt *xslt = NULL;
    Got got;
    memset(&got, 0, sizeof(got));
    got.accept = accept;
    XMQXsltSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.message_callback = on_message;
    settings.message_user_data = &got;
    settings.result_callback = on_result;
    settings.result_user_data = &got;
    XMQStatus rc = xmqCompileXslt(style, &settings, &xslt);
    if (rc == XMQ_OK) rc = xmqSetXsltOutputDir(xslt, dir);
    if (rc == XMQ_OK) rc = xmqTransform(xslt, doc, &result);
    char *s = result ? xmqSaveXsltResult(xslt, result, NULL) : NULL;
    // An error has the position in the stylesheet before it.
    size_t n = strlen(got.text), m = strlen(expected);
    bool ends = n >= m && !strcmp(got.text + n - m, expected);
    bool ok = rc == status && (status == XMQ_OK ? !strcmp(got.text, expected) : ends) && !strcmp(s ? s : "", principal);
    if (!ok) printf("ERROR: expected %d >%s<\n%sgot %d >%s<\n%s", status, principal, expected, rc, s ? s : "", got.text);
    free(s);
    xmqFreeDoc(result);
    xmqFreeXslt(xslt);
    xmqFreeDoc(doc);
    xmqFreeDoc(style);
    return ok;
}

int main(int argc, char **argv)
{
    const char *two = "<main/><xsl:result-document href='x.xml'><a>1</a></xsl:result-document>"
                      "<xsl:result-document href='../y' method='text' encoding='utf-16'>å</xsl:result-document>";
    bool ok = test(two, "https://a.b/c/d", 2, XMQ_OK, "<main/>",
                   "https://a.b/c/d/x.xml a=1 len=8 3c613e313c2f613e\nhttps://a.b/c/y a=none len=4 fffee500\n");
    ok &= test(two, "/o u/./t/", 2, XMQ_OK, "<main/>",
               "file:///o%20u/t/x.xml a=1 len=8 3c613e313c2f613e\nfile:///o%20u/y a=none len=4 fffee500\n");
    ok &= test(two, "/o", 1, XMQ_ERROR_XSLT_TRANSFORM, "",
               "file:///o/x.xml a=1 len=8 3c613e313c2f613e\nfile:///y a=none len=4 fffee500\nerror: cannot write file:///y\n");
    ok &= test("<xsl:result-document href='x'><a/></xsl:result-document><xsl:result-document href='x'/>", "/o", 9,
               XMQ_ERROR_XSLT_TRANSFORM, "", ":1: error XTDE1490: there are two results for file:///o/x\n");
    // Without href it is the principal result, which is serialized as it asks for.
    ok &= test("<xsl:result-document method='html' indent='no'><p><br/></p></xsl:result-document>", NULL, 0, XMQ_OK, "<p><br></p>", "");
    // The encoding of the principal result.
    ok &= test("<xsl:result-document method='text' encoding='iso-8859-1'>å</xsl:result-document>", NULL, 0, XMQ_OK, "\xe5", "");
    ok &= test("<xsl:result-document method='json'><xsl:sequence select='array{1, 2}'/></xsl:result-document>", NULL, 0, XMQ_OK, "[1,2]", "");
    return ok ? 0 : 1;
}
