/* Load a configuration file written in xmq and read values from it using xpaths.
   The file car.xmq is parsed into a document, then strings, integers and doubles
   are fetched through a query with xmqGetString, xmqGetInt and xmqGetDouble. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    const char *file = argc > 1 ? argv[1] : "car.xmq";

    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    // The implicit root "car" is used if the file has no root element.
    if (xmqParseFile(doc, file, "car", 0) != XMQ_OK)
    {
        printf("Parse error in %s\n%s", file, xmqDocError(doc));
        xmqFreeDoc(doc);
        return 1;
    }

    // The getters read through a query, which frees the strings they join, eg the
    // multi-line history. Exactly one node must match, else the getter returns an error
    // status, eg XMQ_ERROR_NOT_FOUND, XMQ_ERROR_TOO_MANY or XMQ_ERROR_DECODING.
    XMQQuery *q = NULL;
    if (xmqNewQuery(doc, NULL, &q) != XMQ_OK) return 1;
    const char *model = NULL, *history = NULL;
    int32_t num_wheels = 0;
    double weight = 0;
    bool ok = xmqGetString(q, "/car/model", &model) == XMQ_OK &&
              xmqGetInt(q, "/car/num_wheels", &num_wheels) == XMQ_OK &&
              xmqGetDouble(q, "/car/weight", &weight) == XMQ_OK &&
              xmqGetString(q, "/car/history", &history) == XMQ_OK;
    // The value is written only on XMQ_OK, so a missing color keeps its default. The query
    // remembers the first error other than XMQ_ERROR_NOT_FOUND, eg two colors.
    const char *color = NULL;
    xmqGetString(q, "/car/color", &color);
    if (!ok || xmqQueryStatus(q) != XMQ_OK)
    {
        printf("%s", xmqQueryError(q));
        xmqFreeQuery(q);
        xmqFreeDoc(doc);
        return 1;
    }

    printf("model      = %s\n", model);
    printf("num_wheels = %d\n", num_wheels);
    printf("weight     = %.3f\n", weight);
    printf("color      = %s\n", color ? color : "(not set)");
    printf("history    =\n%s\n", history);

    xmqFreeQuery(q);
    xmqFreeDoc(doc);
    return 0;
}
