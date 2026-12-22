/* Use NS_ANCESTOR with a namespace that no ancestor has declared. The namespace
   is then declared on the root element with a generated prefix, ns1, ns2...
   Prints: box(xmlns=urn:blue xmlns:ns1=urn:soft xmlns:ns2=urn:bar)
           {ns1:flower=many ns1:power=123 ns2:soft=petal} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    XMQNode *box = NULL;
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddRootElement(doc, "box", NS_HERE("urn:blue"), &box);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddKeyValue(doc, box, "flower", "many", NS_ANCESTOR("urn:soft"));
    if (rc != XMQ_OK) goto cleanup;

    // The second use of urn:soft finds the ns1 prefix declared above.
    rc = xmqAddKeyValue(doc, box, "power", "123", NS_ANCESTOR("urn:soft"));
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqAddKeyValue(doc, box, "soft", "petal", NS_ANCESTOR("urn:bar"));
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
