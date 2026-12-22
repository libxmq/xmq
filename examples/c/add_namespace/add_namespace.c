/* Declare an extra namespace on an element with xmqAddNamespace, then use it
   for a child with NS_ANCESTOR, which finds the prefix declared on an ancestor.
   Prints: flower(xmlns=urn:power xmlns:s=urn:soft){s:petals=many} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    XMQNode *flower = NULL;
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddRootElement(doc, "flower", NS_HERE("urn:power"), &flower);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddNamespace(doc, flower, NS_HERE("{s}urn:soft"));
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddKeyValue(doc, flower, "petals", "many", NS_ANCESTOR("urn:soft"));
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqNewOutputSettings(&os);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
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
