
#include<assert.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;

XMQProceed add_field(XMQDoc *doc, XMQNode *field, void *user_data)
{
    const char *name = NULL;
    if (xmqGetStringRel(doc, "name", field, &name) != XMQ_OK) exit(1);

    printf("add %s %s\n", xmqGetName(field), name);

    return XMQ_CONTINUE;
}

XMQProceed add_driver(XMQDoc *doc, XMQNode *driver, void *user_data)
{
    const char *name = NULL;
    int32_t trigger = 0;
    if (xmqGetStringRel(doc, "name", driver, &name) != XMQ_OK) exit(1);
    if (xmqGetIntRel(doc, "trigger", driver, &trigger) != XMQ_OK) exit(1);

    printf("add %s %s %d\n", xmqGetName(driver), name, trigger);

    XMQNode *node = NULL;
    if (xmqGetNodeRel(doc, "trigger", driver, &node) != XMQ_OK) exit(1);
    xmqSetContent(node, "hejsan");
    const char *t = xmqGetContent(node);
    if (strcmp(t, "hejsan"))
    {
        printf("Internal error expected \"hejsan\" but got \"%s\".\n", t);
        exit(1);
    }

    xmqForeachRel(doc, "field", add_field, NULL, driver);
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

    xmqForeach(doc, "/config/driver", add_driver, NULL);

    xmqFreeDoc(doc);

    return 0;
}
