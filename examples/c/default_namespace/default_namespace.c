/* Build a document where the root element declares a default namespace
   and the children inherit it from the parent.
   Prints: car(xmlns=urn:cargo){model=escargo color=green} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    XMQNode *car = NULL;
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;

    // NS_HERE declares the namespace on this element.
    rc = xmqAddRootElement(doc, "car", NS_HERE("urn:cargo"), &car);
    if (rc != XMQ_OK) goto cleanup;

    // NS_PARENT uses the same namespace as the parent element.
    rc = xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddKeyValue(doc, car, "color", "green", NS_PARENT);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqNewOutputSettings(&os);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetCompact(os, true);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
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
