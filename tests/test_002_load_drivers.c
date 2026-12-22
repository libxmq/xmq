
#include<assert.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;

XMQProceed add_field(XMQDoc *doc, XMQNode *field, void *user_data)
{
    XMQQuery *q = (XMQQuery*)user_data;
    const char *name = NULL;
    if (xmqGetStringRel(q, "name", field, &name) != XMQ_OK) exit(1);

    printf("add %s %s\n", xmqGetName(field), name);

    return XMQ_CONTINUE;
}

XMQProceed add_driver(XMQDoc *doc, XMQNode *driver, void *user_data)
{
    XMQQuery *q = (XMQQuery*)user_data;
    const char *name = NULL;
    int32_t trigger = 0;
    if (xmqGetStringRel(q, "name", driver, &name) != XMQ_OK) exit(1);
    if (xmqGetIntRel(q, "trigger", driver, &trigger) != XMQ_OK) exit(1);

    printf("add %s %s %d\n", xmqGetName(driver), name, trigger);

    XMQNode *node = NULL;
    if (xmqGetNodeRel(q, "trigger", driver, &node) != XMQ_OK) exit(1);
    xmqSetContent(node, "hejsan");
    const char *t = xmqGetContent(node);
    if (strcmp(t, "hejsan"))
    {
        printf("Internal error expected \"hejsan\" but got \"%s\".\n", t);
        exit(1);
    }

    xmqForeachRel(doc, "field", add_field, q, driver);
    return XMQ_CONTINUE;
}

int main(int argc, char **argv)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    if (xmqParseFile(doc, argv[1], "config", 0) != XMQ_OK) {
        printf("Could not load file %s.\n", argv[1]);
        return 1;
    }

    XMQQuery *q = NULL;
    if (xmqNewQuery(doc, NULL, &q) != XMQ_OK) return 1;
    xmqForeach(doc, "/config/driver", add_driver, q);

    xmqFreeQuery(q);
    xmqFreeDoc(doc);

    return 0;
}
