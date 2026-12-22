/* Load a configuration file written in xmq and read values from it using xpaths.
   The file car.xmq is parsed into a document, then strings, integers and doubles
   are fetched with xmqGetString, xmqGetInt and xmqGetDouble. */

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

    const char *model = NULL, *history = NULL;
    int32_t num_wheels = 0;
    double weight = 0;
    // Exactly one node must match, else the getter returns an error status, eg
    // XMQ_ERROR_NOT_FOUND, XMQ_ERROR_TOO_MANY or XMQ_ERROR_DECODING, with the message
    // in xmqDocError.
    if (xmqGetString(doc, "/car/model", &model) != XMQ_OK ||
        xmqGetInt(doc, "/car/num_wheels", &num_wheels) != XMQ_OK ||
        xmqGetDouble(doc, "/car/weight", &weight) != XMQ_OK ||
        xmqGetString(doc, "/car/history", &history) != XMQ_OK)
    {
        printf("%s", xmqDocError(doc));
        xmqFreeDoc(doc);
        return 1;
    }
    // The value is written only on XMQ_OK, so a missing value keeps its default.
    const char *color = NULL;
    XMQStatus rc = xmqGetString(doc, "/car/color", &color);
    if (rc != XMQ_OK && rc != XMQ_ERROR_NOT_FOUND)
    {
        printf("%s", xmqDocError(doc));
        xmqFreeDoc(doc);
        return 1;
    }

    printf("model      = %s\n", model);
    printf("num_wheels = %d\n", num_wheels);
    printf("weight     = %.3f\n", weight);
    printf("color      = %s\n", color ? color : "(not set)");
    printf("history    =\n%s\n", history);

    xmqFreeDoc(doc);
    return 0;
}
