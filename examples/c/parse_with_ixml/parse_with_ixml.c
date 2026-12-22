/* Parse an ixml grammar once, then use it to parse text into a document.
   The values found by the grammar are summed by selecting them with an xpath and reading each
   one with a query.
   The parse is repeated to measure how long each parse takes. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

#define ROUNDS 10000

// The sum of the integers of the nodes that match the xpath.
int sum_values(XMQDoc *doc, const char *xpath)
{
    int sum = 0;
    XMQQuery *q = NULL;
    XMQSelection *sel = NULL;
    XMQNode *node = NULL;
    XMQStatus rc;

    rc = xmqNewQuery(doc, NULL, &q);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqSelect(doc, xpath, &sel);
    if (rc != XMQ_OK) goto cleanup;

    while (xmqSelectionNext(sel, &node))
    {
        int32_t v = 0;
        rc = xmqGetIntRel(q, ".", node, &v);
        if (rc != XMQ_OK) goto cleanup;
        sum += v;
    }

cleanup:
    xmqFreeSelection(sel);
    xmqFreeQuery(q);
    return sum;
}

int main()
{
    XMQDoc *ixml = NULL;
    XMQDoc *decode = NULL;
    struct timeval start, stop;
    int sum = 0;
    XMQStatus rc;

    // The grammar: skip an a, then a comma separated list of numbers B.
    rc = xmqNewDoc(&ixml);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqParseBufferWithType(ixml,
                                "decode = -'a', B++-','. B=[N]+.",
                                NULL, NULL, XMQ_CONTENT_IXML, 0);
    if (rc != XMQ_OK)
    {
        printf("Grammar error\n%s", xmqDocError(ixml));
        goto cleanup;
    }

    gettimeofday(&start, NULL);
    for (int i = 0; i < ROUNDS; ++i)
    {
        rc = xmqNewDoc(&decode);
        if (rc != XMQ_OK) goto cleanup;

        rc = xmqParseBufferWithIXML(decode, "a123,2,444", NULL, ixml, 0);
        if (rc != XMQ_OK)
        {
            printf("Parse error\n%s", xmqDocError(decode));
            goto cleanup;
        }

        sum = sum_values(decode, "//B");
        xmqFreeDoc(decode);
        decode = NULL;
    }
    gettimeofday(&stop, NULL);

    double us = (stop.tv_sec - start.tv_sec) * 1000000.0 + (stop.tv_usec - start.tv_usec);

    printf("sum of a123,2,444 is %d\n", sum);
    printf("each ixml parse and sum took %d us\n", (int)(us / ROUNDS));

cleanup:
    xmqFreeDoc(decode);
    xmqFreeDoc(ixml);
    return rc == XMQ_OK ? 0 : 1;
}
