/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// xmqSetXsltParamDoc, xmqSetXsltStart and xmqXsltErrorCode, with stylesheets of the versions 1.0 and 3.0.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmq.h"

static int errors = 0;

static void check(const char *what, bool ok)
{
    if (ok) return;
    printf("ERROR: test_018_xslt_api %s\n", what);
    errors++;
}

static XMQDoc *parse(const char *s)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) exit(1);
    if (xmqParseBufferWithType(doc, s, NULL, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) != XMQ_OK) check(s, false);
    return doc;
}

static void ignore(void *user_data, const char *message)
{
    (void)user_data;
    (void)message;
}

/** Compile a stylesheet with the version and the content, NULL and the code of the error when it fails. */
static XMQXslt *compile(const char *version, const char *content, char *code)
{
    char xsl[4096];
    snprintf(xsl, sizeof(xsl), "<xsl:stylesheet version='%s' xmlns:xsl='http://www.w3.org/1999/XSL/Transform' xmlns:p='urn:p'"
             " exclude-result-prefixes='p'><xsl:output omit-xml-declaration='yes'/>%s</xsl:stylesheet>", version, content);
    XMQDoc *style = parse(xsl);
    XMQXsltSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.message_callback = ignore;
    XMQXslt *xslt = NULL;
    XMQStatus rc = xmqCompileXslt(style, &settings, &xslt);
    check("the status of a compile", (rc == XMQ_OK) == (xslt != NULL));
    const char *c = xmqXsltErrorCode(style);
    if (code) strcpy(code, c ? c : "none");
    else check("compile", rc == XMQ_OK && !c);
    xmqFreeDoc(style);
    return xslt;
}

/** The result of the transform, or the code of its error. */
static void expect(const char *what, XMQXslt *xslt, XMQDoc *doc, const char *expected)
{
    XMQDoc *result = NULL;
    XMQStatus rc = xmqTransform(xslt, doc, &result);
    char *s = rc == XMQ_OK ? xmqSaveXsltResult(xslt, result, NULL) : NULL;
    const char *code = xmqXsltErrorCode(doc);
    const char *got = s ? s : code ? code : "none";
    size_t n = strlen(got);
    while (n && got[n - 1] == '\n') n--;
    if (n != strlen(expected) || strncmp(got, expected, n) || (rc == XMQ_OK && code))
    {
        printf("ERROR: test_018_xslt_api %s\n  expected: %s\n  got:      %s\n", what, expected, got);
        errors++;
    }
    free(s);
    xmqFreeDoc(result);
}

/** The parameters are the same in both versions. */
static void test_params(XMQDoc *doc, const char *version)
{
    XMQXslt *x = compile(version, "<xsl:strip-space elements='o'/><xsl:param name='d' select=\"'none'\"/><xsl:param name='p:d'/>"
                         "<xsl:template match='/'><r><xsl:copy-of select='$d'/>,<xsl:value-of select='count($p:d//i)'/></r></xsl:template>", NULL);
    XMQDoc *one = parse("<o> <i>1</i> </o>"), *two = parse("<o><i>2</i><i/></o>");
    xmqSetXsltParam(x, "{urn:p}d", strcmp(version, "3.0") ? "/.." : "()", true);
    expect("no document", x, doc, "<r>none,0</r>");
    check("param doc", xmqSetXsltParamDoc(x, "d", one) == XMQ_OK && xmqSetXsltParamDoc(x, "{urn:p}d", two) == XMQ_OK);
    // The whitespace is stripped from a copy.
    expect("documents", x, doc, "<r><o><i>1</i></o>,2</r>");
    expect("documents again", x, doc, "<r><o><i>1</i></o>,2</r>");
    check("replace", xmqSetXsltParamDoc(x, "d", two) == XMQ_OK);
    expect("another document", x, doc, "<r><o><i>2</i><i/></o>,2</r>");
    xmqSetXsltParam(x, "d", "it's", false);
    expect("a string", x, doc, "<r>it's,2</r>");
    check("the source", xmqSetXsltParamDoc(x, "d", doc) == XMQ_OK);
    expect("the source", x, doc, "<r><a><b>1</b></a>,2</r>");
    XMQSelection *spaces = NULL;
    check("the document is not changed", xmqSelect(one, "/o/text()", &spaces) == XMQ_OK && xmqSelectionCount(spaces) == 2);
    xmqFreeSelection(spaces);
    check("bad values", xmqSetXsltParamDoc(NULL, "d", one) == XMQ_ERROR_BAD_VALUE && xmqSetXsltParamDoc(x, NULL, one) == XMQ_ERROR_BAD_VALUE &&
          xmqSetXsltParamDoc(x, "", one) == XMQ_ERROR_BAD_VALUE && xmqSetXsltParamDoc(x, "d", NULL) == XMQ_ERROR_BAD_VALUE);
    xmqFreeXslt(x);
    xmqFreeDoc(one);
    xmqFreeDoc(two);
}

static void test_param_result(XMQDoc *doc)
{
    // The result is the document of the parameter itself, which remains the caller's.
    XMQXslt *x = compile("3.0", "<xsl:output build-tree='no'/><xsl:param name='d'/><xsl:template match='/'><xsl:sequence select='$d'/></xsl:template>", NULL);
    XMQDoc *one = parse("<o><i>1</i></o>");
    check("param doc", xmqSetXsltParamDoc(x, "d", one) == XMQ_OK);
    expect("the parameter as the result", x, doc, "<o><i>1</i></o>");
    expect("the parameter as the result again", x, doc, "<o><i>1</i></o>");
    XMQDoc *result = NULL;
    check("a result", xmqTransform(x, doc, &result) == XMQ_OK && xmqGetRootNode(result) != xmqGetRootNode(one));
    xmqFreeDoc(result);
    xmqFreeXslt(x);

    // The type of the parameter is checked, and it has the uri of its file.
    x = compile("3.0", "<xsl:param name='d' as='document-node(element(o))' required='yes'/><xsl:template match='/'><r><xsl:value-of select='base-uri($d)'/></r></xsl:template>", NULL);
    expect("required", x, doc, "XTDE0050");
    check("param doc", xmqSetXsltParamDoc(x, "d", doc) == XMQ_OK);
    expect("the type", x, doc, "XTTE0590");
    xmqSetDocSourceName(one, "/x/a b.xml");
    check("param doc", xmqSetXsltParamDoc(x, "d", one) == XMQ_OK);
    expect("the uri", x, doc, "<r>file:///x/a%20b.xml</r>");
    xmqFreeXslt(x);
    xmqFreeDoc(one);
}

static void test_start(XMQDoc *doc)
{
    XMQXslt *x = compile("3.0", "<xsl:mode name='p:m' visibility='public'/><xsl:template match='/'>default</xsl:template>"
                         "<xsl:template name='t'>t<xsl:value-of select='//b'/></xsl:template><xsl:template name='p:t'>p:t</xsl:template>"
                         "<xsl:template match='/' mode='m'>m</xsl:template><xsl:template match='/' mode='p:m'>p:m</xsl:template>", NULL);
    expect("no start", x, doc, "default");
    check("template", xmqSetXsltStart(x, "t", NULL) == XMQ_OK);
    expect("a template", x, doc, "t1");
    check("template", xmqSetXsltStart(x, "{urn:p}t", NULL) == XMQ_OK);
    expect("a template in a namespace", x, doc, "p:t");
    check("mode", xmqSetXsltStart(x, NULL, "m") == XMQ_OK);
    expect("a mode", x, doc, "m");
    check("mode", xmqSetXsltStart(x, NULL, "{urn:p}m") == XMQ_OK);
    expect("a mode in a namespace", x, doc, "p:m");
    check("no template", xmqSetXsltStart(x, "nope", NULL) == XMQ_OK);
    expect("no template", x, doc, "XTDE0040");
    check("no mode", xmqSetXsltStart(x, NULL, "nope") == XMQ_OK);
    expect("no mode", x, doc, "XTDE0045");
    check("bad values", xmqSetXsltStart(NULL, "t", NULL) == XMQ_ERROR_BAD_VALUE && xmqSetXsltStart(x, "t", "m") == XMQ_ERROR_BAD_VALUE &&
          xmqSetXsltStart(x, "", NULL) == XMQ_ERROR_BAD_VALUE && xmqSetXsltStart(x, NULL, "") == XMQ_ERROR_BAD_VALUE);
    check("the default", xmqSetXsltStart(x, NULL, NULL) == XMQ_OK);
    expect("the default", x, doc, "default");
    xmqFreeXslt(x);

    x = compile("1.0", "<xsl:template match='/'>1</xsl:template>", NULL);
    check("version 1.0", xmqSetXsltStart(x, NULL, NULL) == XMQ_ERROR_BAD_VALUE && xmqSetXsltStart(x, "t", NULL) == XMQ_ERROR_BAD_VALUE);
    xmqFreeXslt(x);
}

static void test_errors(XMQDoc *doc)
{
    char code[64];
    check("no code", xmqXsltErrorCode(NULL) == NULL && xmqXsltErrorCode(doc) == NULL);
    check("compile error", !compile("3.0", "<xsl:nope/>", code) && !strcmp(code, "XTSE0010"));
    check("compile error 1.0", !compile("1.0", "<xsl:template/>", code) && !strcmp(code, "none"));

    XMQXslt *x = compile("3.0", "<xsl:param name='e' select='0'/><xsl:template match='/'><xsl:choose><xsl:when test='$e = 1'><xsl:sequence select=\"error(QName('urn:p', 'p:mine'))\"/></xsl:when>"
                         "<xsl:when test='$e = 2'><xsl:message terminate='yes'>stop</xsl:message></xsl:when><xsl:otherwise>ok</xsl:otherwise></xsl:choose></xsl:template>", NULL);
    xmqSetXsltParam(x, "e", "1", true);
    expect("error()", x, doc, "p:mine");
    xmqSetXsltParam(x, "e", "2", true);
    expect("xsl:message", x, doc, "XTMM9000");
    xmqSetXsltParam(x, "e", "1 +", true);
    expect("a parameter", x, doc, "XPST0003");
    // A transform that succeeds has no code.
    xmqSetXsltParam(x, "e", "0", true);
    expect("no error", x, doc, "ok");
    xmqFreeXslt(x);

    x = compile("1.0", "<xsl:template match='/'><xsl:message terminate='yes'>stop</xsl:message></xsl:template>", NULL);
    expect("xsl:message 1.0", x, doc, "none");
    xmqFreeXslt(x);
}

int main()
{
    XMQDoc *doc = parse("<a><b>1</b></a>");
    test_params(doc, "1.0");
    test_params(doc, "3.0");
    test_param_result(doc);
    test_start(doc);
    test_errors(doc);
    xmqFreeDoc(doc);
    if (!errors) printf("OK: xslt api\n");
    return errors != 0;
}
