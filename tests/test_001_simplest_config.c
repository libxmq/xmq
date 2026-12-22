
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
    ok &= xmqGetString(doc, "/car/model", &model) == XMQ_OK;
    ok &= xmqGetInt(doc, "/car/speed", &speed) == XMQ_OK;
    ok &= xmqGetDouble(doc, "/car/weight", &weight) == XMQ_OK;
    ok &= xmqGetString(doc, "/car/registration", &registration) == XMQ_OK;
    ok &= xmqGetString(doc, "/car/color", &color) == XMQ_OK;
    ok &= xmqGetString(doc, "/car/history", &history) == XMQ_OK;

    ok &= expectString(test, model, "Saab");
    ok &= expectInteger(test, speed, 123);
    ok &= expectDouble(test, weight, 500.123);
    ok &= expectString(test, registration, "ABC 999");
    ok &= expectString(test, color, "red");
    ok &= expectString(test, history, "Bought 1983\nSold   1999");

    xmqFreeDoc(doc);

    return ok ? 0 : 1;
}
