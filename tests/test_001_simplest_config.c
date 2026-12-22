
#include<assert.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;

int main(int argc, char **argv)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    if (xmqParseFile(doc, argv[1], "car", 0) != XMQ_OK) {
        printf("Could not load file %s.\n", argv[1]);
        xmqFreeDoc(doc);
        return 1;
    }

    bool ok = true;
    const char *model = NULL, *registration = NULL, *color = NULL, *history = NULL;
    int32_t speed = 0;
    double weight = 0;
    XMQQuery *q = NULL;
    if (xmqNewQuery(doc, NULL, &q) != XMQ_OK) return 1;
    xmqGetString(q, "/car/model", &model);
    xmqGetInt(q, "/car/speed", &speed);
    xmqGetDouble(q, "/car/weight", &weight);
    xmqGetString(q, "/car/registration", &registration);
    xmqGetString(q, "/car/color", &color);
    xmqGetString(q, "/car/history", &history);
    ok &= xmqQueryStatus(q) == XMQ_OK;

    ok &= expectString(test, model, "Saab");
    ok &= expectInteger(test, speed, 123);
    ok &= expectDouble(test, weight, 500.123);
    ok &= expectString(test, registration, "ABC 999");
    ok &= expectString(test, color, "red");
    ok &= expectString(test, history, "Bought 1983\nSold   1999");

    xmqFreeQuery(q);
    xmqFreeDoc(doc);

    return ok ? 0 : 1;
}
