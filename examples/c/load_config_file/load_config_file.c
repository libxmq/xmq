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
    XMQQuery *q = NULL;
    const char *model = NULL, *history = NULL, *color = NULL;
    int32_t num_wheels = 0;
    double weight = 0;
    XMQStatus rc;

    rc = xmqNewDoc(&doc);
    if (rc != XMQ_OK) goto cleanup;

    // The implicit root "car" is used if the file has no root element.
    rc = xmqParseFile(doc, file, "car", 0);
    if (rc != XMQ_OK)
    {
        printf("Parse error in %s\n%s", file, xmqDocError(doc));
        goto cleanup;
    }

    // The getters read through a query, which frees the strings they join, eg the
    // multi-line history. Exactly one node must match, else the getter returns an error
    // status, eg XMQ_ERROR_NOT_FOUND, XMQ_ERROR_TOO_MANY or XMQ_ERROR_DECODING.
    rc = xmqNewQuery(doc, NULL, &q);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqGetString(q, "/car/model", &model);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqGetInt(q, "/car/num_wheels", &num_wheels);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqGetDouble(q, "/car/weight", &weight);
    if (rc != XMQ_OK) goto cleanup;

    rc = xmqGetString(q, "/car/history", &history);
    if (rc != XMQ_OK) goto cleanup;

    // The value is written only on XMQ_OK, so a missing color keeps its default.
    rc = xmqGetString(q, "/car/color", &color);
    if (rc == XMQ_ERROR_NOT_FOUND) rc = XMQ_OK;
    if (rc != XMQ_OK) goto cleanup;

    printf("model      = %s\n", model);
    printf("num_wheels = %d\n", num_wheels);
    printf("weight     = %.3f\n", weight);
    printf("color      = %s\n", color ? color : "(not set)");
    printf("history    =\n%s\n", history);

cleanup:
    // The query has the message of a getter that failed.
    if (rc != XMQ_OK && q) printf("%s", xmqQueryError(q));
    xmqFreeQuery(q);
    xmqFreeDoc(doc);
    return rc == XMQ_OK ? 0 : 1;
}
