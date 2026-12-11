/* Parse json and print the same document as xmq, compact xmq, xml and yaml, like
   xmq order.json :to-xmq, :to-xmq --compact, :to-xml and :to-yaml on the command line. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Print the document in a format into a new string that the caller frees. */
static char *print(XMQDoc *doc, XMQContentType format, bool compact)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return NULL;
    xmqSetOutputFormat(os, format);
    xmqSetCompact(os, compact);
    xmqSetupDefaultColors(os);
    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    return start;
}

int main()
{
    const char *json = "{ \"id\": 17, \"customer\": \"Anna\", \"items\": "
        "[ { \"name\": \"pen\", \"count\": 2 }, { \"name\": \"ink\", \"count\": 1 } ] }";

    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;
    xmqSetDocSourceName(doc, "order.json");

    if (xmqParseBufferWithType(doc, json, json + strlen(json), NULL, XMQ_CONTENT_JSON, 0) != XMQ_OK)
    {
        printf("%s", xmqDocError(doc));
        xmqFreeDoc(doc);
        return 1;
    }

    struct { const char *title; XMQContentType format; bool compact; } outputs[] = {
        { "xmq", XMQ_CONTENT_XMQ, false },
        { "compact xmq", XMQ_CONTENT_XMQ, true },
        { "xml", XMQ_CONTENT_XML, false },
        { "yaml", XMQ_CONTENT_YAML, false },
    };
    for (size_t i = 0; i < sizeof(outputs) / sizeof(outputs[0]); i++)
    {
        char *text = print(doc, outputs[i].format, outputs[i].compact);
        printf("== %s\n%s\n", outputs[i].title, text);
        free(text);
    }

    xmqFreeDoc(doc);
    return 0;
}
