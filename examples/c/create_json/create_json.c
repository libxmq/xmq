/* Build a document and print it as json. The attribute S marks a value as a json
   string and the attribute A marks an element as a json array. The key _ is an
   anonymous value, used for the members of an array.
   Prints: {"_":"request","id":"123","names":["samuel","isildur"]} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    XMQNode *request = NULL;
    XMQNode *names = NULL;
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddRootElement(doc, "request", NS_NONE, &request);
    if (rc != XMQ_OK) goto cleanup;

    // Without S the value 123 would be printed as a json number.
    rc = xmqAddKeyValueWithAttrs(doc, request, "id", "123", NS_NONE,
                                 XMQ_ATTRS( { "S", "" } ));
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddElementWithAttrsOut(doc, request, "names", NS_NONE,
                                   XMQ_ATTRS( { "A", "" } ), &names);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddKeyValue(doc, names, "_", "samuel", NS_NONE);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddKeyValue(doc, names, "_", "isildur", NS_NONE);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqNewOutputSettings(&os);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_JSON);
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
