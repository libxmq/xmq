/* Build an html page with a doctype, elements and an attribute, then print it as html.
   Prints: <!DOCTYPE html>
           <html><body><a href="https://libxmq.org"></a></body></html> */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    XMQStatus status = xmqSetDocType(doc, "html");
    if (status != XMQ_OK) return 1;

    XMQNode *html = NULL;
    if (xmqAddRootElement(doc, "html", NS_NONE, &html) != XMQ_OK) return 1;

    XMQNode *body = NULL;
    if (xmqAddElement(doc, html, "body", NS_PARENT, &body) != XMQ_OK) return 1;

    // XMQ_ATTRS builds a list of attribute name/value pairs.
    if (xmqAddElementWithAttrs(doc, body, "a", NS_PARENT,
                               XMQ_ATTRS( { "href", "https://libxmq.org" } ), NULL) != XMQ_OK) return 1;

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return 1;
    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_HTML);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);

    printf("%s", start);

    free(start);
    xmqFreeDoc(doc);
    return 0;
}
