/* Build a small document from scratch and print it as compact xmq.
   Prints: greeting{hello=world} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    XMQNode *greeting = NULL;
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddRootElement(doc, "greeting", NS_NONE, &greeting);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddKeyValue(doc, greeting, "hello", "world", NS_PARENT);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqNewOutputSettings(&os);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetCompact(os, true);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    // Print into a malloced buffer, start is a null terminated string.
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    printf("%s", start);

cleanup:
    free(start);
    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);
    return rc == XMQ_OK ? 0 : 1;
}
