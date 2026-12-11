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
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    XMQNode *request = NULL;
    if (xmqAddRootElement(doc, "request", NS_NONE, &request) != XMQ_OK) return 1;

    // Without S the value 123 would be printed as a json number.
    if (xmqAddKeyValueWithAttrs(doc, request, "id", "123", NS_NONE,
                                XMQ_ATTRS( { "S", "" } ), NULL) != XMQ_OK) return 1;

    XMQNode *names = NULL;
    if (xmqAddElementWithAttrs(doc, request, "names", NS_NONE,
                               XMQ_ATTRS( { "A", "" } ), &names) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, names, "_", "samuel", NS_NONE, NULL) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, names, "_", "isildur", NS_NONE, NULL) != XMQ_OK) return 1;

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return 1;
    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_JSON);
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
