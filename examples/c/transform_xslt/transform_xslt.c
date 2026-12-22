/* Transform a document with an xslt 1.0 stylesheet written as xslq, with a parameter and an
   xsl:message, like xmq todos.xmq :transform todos.xslq who=Anna. The result
   is printed as xmq, and serialized as the xsl:output of the stylesheet asks for (html). */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The messages of xsl:message (and the errors) arrive in pieces, they are collected here. */
typedef struct
{
    char *text;
    size_t len;
} Messages;

static void collect(void *user_data, const char *message)
{
    Messages *m = (Messages*)user_data;
    size_t n = strlen(message);
    m->text = (char*)realloc(m->text, m->len + n + 1);
    memcpy(m->text + m->len, message, n + 1);
    m->len += n;
}

/* Parse an xmq text into *doc, print the error message if it is not valid xmq. The doc
   is set also on an error, the caller frees it. */
static XMQStatus parse(const char *text, const char *name, XMQDoc **doc)
{
    XMQStatus rc = xmqOf(text, doc);
    if (rc != XMQ_OK)
    {
        printf("%s", xmqDocError(*doc));
        return rc;
    }
    xmqSetDocSourceName(*doc, name);
    return XMQ_OK;
}

int main()
{
    XMQDoc *todos = NULL;
    XMQDoc *stylesheet = NULL;
    XMQXslt *xslt = NULL;
    XMQDoc *result = NULL;
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    char *serialized = NULL;
    Messages messages = { NULL, 0 };
    XMQXsltSettings settings = { NULL, NULL, collect, &messages };
    XMQStatus rc;

    rc = parse("todos {\n"
               "    todo(done = yes) { what = 'Buy milk' who = Anna }\n"
               "    todo(done = no)  { what = 'Fix the bike' who = Bertil }\n"
               "    todo(done = no)  { what = 'Call the bank' who = Anna }\n"
               "}", "todos.xmq", &todos);
    if (rc != XMQ_OK) goto cleanup;

    rc = parse("xsl:stylesheet(version   = 1.0\n"
               "               xmlns:xsl = http://www.w3.org/1999/XSL/Transform)\n"
               "{\n"
               "    xsl:output(method = html)\n"
               "    xsl:param(name = who)\n"
               "    xsl:template(match = /)\n"
               "    {\n"
               "        xsl:message = 'Listing the todos'\n"
               "        ul {\n"
               "            xsl:for-each(select = '//todo[who = $who and @done = \"no\"]')\n"
               "            {\n"
               "                li {\n"
               "                    xsl:value-of(select = what)\n"
               "                }\n"
               "            }\n"
               "        }\n"
               "    }\n"
               "}", "todos.xslq", &stylesheet);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqCompileXslt(stylesheet, &settings, &xslt);
    if (rc != XMQ_OK)
    {
        printf("%s", xmqDocError(stylesheet));
        goto cleanup;
    }
    xmqSetXsltParam(xslt, "who", "Anna", false);

    rc = xmqTransform(xslt, todos, &result);
    if (rc != XMQ_OK)
    {
        printf("%s", xmqDocError(todos));
        goto cleanup;
    }
    printf("== messages\n%s", messages.text ? messages.text : "");

    rc = xmqNewOutputSettings(&os);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetupDefaultColors(os);
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(result, os);
    printf("== as xmq\n%s\n", start);

    // The serialization is in the encoding of xsl:output, utf-8 here.
    size_t len;
    serialized = xmqSaveXsltResult(xslt, result, &len);
    printf("== as the xsl:output asks for\n%s\n", serialized ? serialized : "");

cleanup:
    free(serialized);
    free(start);
    xmqFreeOutputSettings(os);
    free(messages.text);
    xmqFreeDoc(result);
    xmqFreeXslt(xslt);
    xmqFreeDoc(stylesheet);
    xmqFreeDoc(todos);
    return rc == XMQ_OK ? 0 : 1;
}
