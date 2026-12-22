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
    if (xmqNewQuery(doc, NULL, &q) == XMQ_OK && xmqSelect(doc, xpath, &sel) == XMQ_OK)
    {
        XMQNode *node = NULL;
        while (xmqSelectionNext(sel, &node))
        {
            int32_t v = 0;
            xmqGetIntRel(q, ".", node, &v);
            sum += v;
        }
    }
    xmqFreeSelection(sel);
    xmqFreeQuery(q);
    return sum;
}

int main()
{
    // The grammar: skip an a, then a comma separated list of numbers B.
    XMQDoc *ixml = NULL;
    if (xmqNewDoc(&ixml) != XMQ_OK) return 1;

    if (xmqParseBufferWithType(ixml,
                               "decode = -'a', B++-','. B=[N]+.",
                               NULL, NULL, XMQ_CONTENT_IXML, 0) != XMQ_OK)
    {
        printf("Grammar error\n%s", xmqDocError(ixml));
        return 1;
    }

    struct timeval start, stop;
    gettimeofday(&start, NULL);

    int sum = 0;
    for (int i = 0; i < ROUNDS; ++i)
    {
        XMQDoc *decode = NULL;
        if (xmqNewDoc(&decode) != XMQ_OK) return 1;

        if (xmqParseBufferWithIXML(decode, "a123,2,444", NULL, ixml, 0) != XMQ_OK)
        {
            printf("Parse error\n%s", xmqDocError(decode));
            return 1;
        }

        sum = sum_values(decode, "//B");
        xmqFreeDoc(decode);
    }
    gettimeofday(&stop, NULL);
    xmqFreeDoc(ixml);

    double us = (stop.tv_sec - start.tv_sec) * 1000000.0 + (stop.tv_usec - start.tv_usec);

    printf("sum of a123,2,444 is %d\n", sum);
    printf("each ixml parse and sum took %d us\n", (int)(us / ROUNDS));
    return 0;
}
