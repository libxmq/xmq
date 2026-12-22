/* Parse json and print the same document as xmq, compact xmq, xml and yaml, like
   xmq order.json :to-xmq, :to-xmq --compact, :to-xml and :to-yaml on the command line. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Print the document in a format into a new string that the caller frees, NULL if it fails. */
static char *print(XMQDoc *doc, XMQContentType format, bool compact)
{
    XMQOutputSettings *os = NULL;
    char *start = NULL, *stop = NULL;
    XMQStatus rc;

    rc = xmqNewOutputSettings(&os);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetOutputFormat(os, format);
    xmqSetCompact(os, compact);
    xmqSetupDefaultColors(os);
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

cleanup:
    xmqFreeOutputSettings(os);
    return start;
}

int main()
{
    const char *json = "{ \"id\": 17, \"customer\": \"Anna\", \"items\": "
        "[ { \"name\": \"pen\", \"count\": 2 }, { \"name\": \"ink\", \"count\": 1 } ] }";
    XMQDoc *doc = NULL;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;
    xmqSetDocSourceName(doc, "order.json");

    rc = xmqParseBufferWithType(doc, json, json + strlen(json), NULL, XMQ_CONTENT_JSON, 0);
    if (rc != XMQ_OK)
    {
        printf("%s", xmqDocError(doc));
        goto cleanup;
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
        printf("== %s\n%s\n", outputs[i].title, text ? text : "");
        free(text);
    }

cleanup:
    xmqFreeDoc(doc);
    return rc == XMQ_OK ? 0 : 1;
}
