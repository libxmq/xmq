
#include<assert.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;

void add_field(XMQQuery *q, XMQNode *field)
{
    const char *name = NULL;
    if (xmqGetStringRel(q, "name", field, &name) != XMQ_OK) exit(1);

    printf("add %s %s\n", xmqGetName(field), name);
}

void add_driver(XMQDoc *doc, XMQQuery *q, XMQNode *driver)
{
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

    XMQSelection *fields = NULL;
    if (xmqSelectRel(doc, "field", driver, &fields) != XMQ_OK) exit(1);
    XMQNode *field;
    while (xmqSelectionNext(fields, &field)) add_field(q, field);
    xmqFreeSelection(fields);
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
    XMQSelection *drivers = NULL;
    if (xmqSelect(doc, "/config/driver", &drivers) != XMQ_OK) return 1;
    XMQNode *driver;
    while (xmqSelectionNext(drivers, &driver)) add_driver(doc, q, driver);
    xmqFreeSelection(drivers);

    xmqFreeQuery(q);
    xmqFreeDoc(doc);

    return 0;
}
