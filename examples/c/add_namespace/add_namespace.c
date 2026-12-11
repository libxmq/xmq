/* Declare an extra namespace on an element with xmqAddNamespace, then use it
   for a child with NS_ANCESTOR, which finds the prefix declared on an ancestor.
   Prints: flower(xmlns=urn:power xmlns:s=urn:soft){s:petals=many} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    XMQNode *flower = NULL;
    if (xmqAddRootElement(doc, "flower", NS_HERE("urn:power"), &flower) != XMQ_OK) return 1;

    XMQStatus rc = xmqAddNamespace(doc, flower, NS_HERE("{s}urn:soft"));
    if (rc != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, flower, "petals", "many", NS_ANCESTOR("urn:soft"), NULL) != XMQ_OK) return 1;

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return 1;
    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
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
