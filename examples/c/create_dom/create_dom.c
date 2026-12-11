/* Build a small document from scratch and print it as compact xmq.
   Prints: greeting{hello=world} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    XMQNode *greeting = NULL;
    if (xmqAddRootElement(doc, "greeting", NS_NONE, &greeting) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, greeting, "hello", "world", NS_PARENT, NULL) != XMQ_OK) return 1;

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return 1;
    xmqSetCompact(os, true);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    // Print into a malloced buffer, start is a null terminated string.
    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);

    printf("%s", start);

    free(start);
    xmqFreeDoc(doc);
    return 0;
}
