/* Build a document where the root element declares a default namespace
   and the children inherit it from the parent.
   Prints: car(xmlns=urn:cargo){model=escargo color=green} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    // NS_HERE declares the namespace on this element.
    XMQNode *car = NULL;
    if (xmqAddRootElement(doc, "car", NS_HERE("urn:cargo"), &car) != XMQ_OK) return 1;

    // NS_PARENT uses the same namespace as the parent element.
    if (xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT, NULL) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, car, "color", "green", NS_PARENT, NULL) != XMQ_OK) return 1;

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return 1;
    xmqSetCompact(os, true);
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
