/* Build an html page with a doctype, elements and an attribute, then print it as html.
   Prints: <!DOCTYPE html>
           <html><body><a href="https://libxmq.org"></a></body></html> */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    XMQNode *html = NULL;
    XMQNode *body = NULL;
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqSetDocType(doc, "html");
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddRootElement(doc, "html", NS_NONE, &html);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddElementOut(doc, html, "body", NS_PARENT, &body);
    if (rc != XMQ_OK) goto cleanup;

    // XMQ_ATTRS builds a list of attribute name/value pairs.
    rc = xmqAddElementWithAttrs(doc, body, "a", NS_PARENT,
                                XMQ_ATTRS( { "href", "https://libxmq.org" } ));
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqNewOutputSettings(&os);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_HTML);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    printf("%s", start);

cleanup:
    free(start);
    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);
    return rc == XMQ_OK ? 0 : 1;
}
