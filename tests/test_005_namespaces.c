
#include<assert.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;

void test_building_doc_0()
{
    // Build a document without namespace.
    const char *exp = "car{model=escargo color=green}\n";
    // <car><model>escargo</model><color>green</color></car>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *car = NULL;
    rc = xmqAddRootElement(doc, "car", NS_NONE, &car);
    assert(rc == XMQ_OK);
    xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT, NULL);
    xmqAddKeyValue(doc, car, "color", "green", NS_PARENT, NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Error.\nExpected:\%s\nGot:\n%s\n", exp, start);
        exit(1);
    }
    free(start);
}

void test_building_doc_1()
{
    // Build a document with a default namespace.
    const char *exp = "car(xmlns=urn:cargo){model=escargo color=green}\n";
    // <car xmlns="urn:cargo"><model>escargo</model><color>green</color></car>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *car = NULL;
    rc = xmqAddRootElement(doc, "car", NS_HERE("urn:cargo"), &car);
    assert(rc == XMQ_OK);
    xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT, NULL);
    xmqAddKeyValue(doc, car, "color", "green", NS_PARENT, NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Error.\nExpected:\%s\nGot:\n%s\n", exp, start);
        exit(1);
    }
    free(start);
}

void test_building_doc_2()
{
    // Build a document with a prefixed namespace.
    const char *exp = "abc:car(xmlns:abc=urn:cargo){abc:model=escargo abc:color=green}\n";
    // <abc:car xmlns:abc="urn:cargo"><abc:model>escargo</abc:model><abc:color>green</abc:color></abc:car>
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *car = NULL;
    rc = xmqAddRootElement(doc, "car", NS_HERE("{abc}urn:cargo"), &car);
    assert(rc == XMQ_OK);
    xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT, NULL);
    xmqAddKeyValue(doc, car, "color", "green", NS_PARENT, NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Error.\nExpected:\%s\nGot:\n%s\n", exp, start);
        exit(1);
    }
    free(start);
}

void test_building_doc_3()
{
    // Use ancestor to find the proper namespace using only the uri.
    const char *exp = "coffee(xmlns=urn:shop){price=12.5}\n";
    // <coffee xmlns="urn:shop"><price>12.5</price></coffee>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *coffee = NULL;
    rc = xmqAddRootElement(doc, "coffee", NS_HERE("urn:shop"), &coffee);
    assert(rc == XMQ_OK);
    xmqAddKeyValue(doc, coffee, "price", "12.5", NS_ANCESTOR("urn:shop"), NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Error.\nExpected:\%s\nGot:\n%s\n", exp, start);
        exit(1);
    }
    free(start);
}

void test_building_doc_4()
{
    // Use ancestor to find the namespace using only the uri. However the found namespace has a prefix, use it!
    const char *exp = "poof:coffee(xmlns:poof=urn:shop){bar(xmlns=urn:barrista){poof:price=12.5 woot=money}}\n";
    // <poof:coffee xmlns:poof="urn:shop"><bar xmlns="urn:barrista"><poof:price>12.5</poof:price><woot>money</woot></poof:coffee>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *coffee = NULL;
    rc = xmqAddRootElement(doc, "coffee", NS_HERE("{poof}urn:shop"), &coffee);
    assert(rc == XMQ_OK);

    XMQNode *bar = NULL;
    rc = xmqAddElement(doc, coffee, "bar", NS_HERE("urn:barrista"), &bar);
    assert(rc == XMQ_OK);

    xmqAddKeyValue(doc, bar, "price", "12.5", NS_ANCESTOR("urn:shop"), NULL);
    xmqAddKeyValue(doc, bar, "woot", "money", NS_PARENT, NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Error.\nExpected:\%s\nGot:\n%s\n", exp, start);
        exit(1);
    }
    free(start);
}

void test_building_doc_5()
{
    // We start with a default namespace urn:blue then later att an element
    // with an ancestor namespace with a prefix {c}urn:coffee.
    // This namespace does not exist and is added to the root node.
    const char *exp = "box(xmlns=urn:blue xmlns:c=urn:coffee){bar{c:price=99}}\n";
    // <box xmlns="urn:blue" xmlns:c="urn:coffee"><bar><c:price>99</c:price></bar></box>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *box = NULL;
    rc = xmqAddRootElement(doc, "box", NS_HERE("urn:blue"), &box);
    assert(rc == XMQ_OK);

    XMQNode *bar = NULL;
    rc = xmqAddElement(doc, box, "bar", NS_PARENT, &bar);
    assert(rc == XMQ_OK);

    xmqAddKeyValue(doc, bar, "price", "99", NS_ANCESTOR("{c}urn:coffee"), NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Error.\nExpected:\%s\nGot:\n%s\n", exp, start);
        exit(1);
    }
    free(start);
}

void test_building_doc_6()
{
    // We start with a default namespace urn:blue then later add an element
    // with an ancestor namespace without a prefix urn:coffee.
    // This namespace does not exist and so a new unique prefix is selected.
    const char *exp = "box(xmlns=urn:blue xmlns:ns1=urn:coffee){bar{ns1:price=99}}\n";
    // <box xmlns="urn:blue" xmlns:ns1="urn:coffee"><bar><ns1:price>99</ns1:price></bar></box>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *box = NULL;
    rc = xmqAddRootElement(doc, "box", NS_HERE("urn:blue"), &box);
    assert(rc == XMQ_OK);

    XMQNode *bar = NULL;
    rc = xmqAddElement(doc, box, "bar", NS_PARENT, &bar);
    assert(rc == XMQ_OK);

    xmqAddKeyValue(doc, bar, "price", "99", NS_ANCESTOR("urn:coffee"), NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Error.\nExpected:\%s\nGot:\n%s\n", exp, start);
        exit(1);
    }
    free(start);
}

void test_building_doc_7()
{
    // We start with a default namespace urn:blue then later
    // add key values with ANCESTOR namespaces. They are automatically
    // assigned unique prefixes.
    const char *exp = "box(xmlns=urn:blue xmlns:ns1=urn:soft xmlns:ns2=urn:bar){ns1:flower=many ns1:power=123 ns2:soft=petal}\n";
    // <box xmlns="urn:blue" xmlns:ns1="urn:soft" xmlns:ns2="urn:bar"><ns1:flower>many</ns1:flower><ns1:power>123</ns1:power><ns2:soft>petal</ns2:soft></box>
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *box = NULL;
    rc = xmqAddRootElement(doc, "box", NS_HERE("urn:blue"), &box);
    assert(rc == XMQ_OK);

    xmqAddKeyValue(doc, box, "flower", "many", NS_ANCESTOR("urn:soft"), NULL); // gets the prefix ns1
    xmqAddKeyValue(doc, box, "power", "123", NS_ANCESTOR("urn:soft"), NULL); // gets the same prefix.
    xmqAddKeyValue(doc, box, "soft", "petal", NS_ANCESTOR("urn:bar"), NULL); // gets a new prefix ns2.

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void test_building_doc_8()
{
    // Add an explicit namespace before adding the child element. The NS_ANCESTOR
    // will find this namespace.
    const char *exp = "flower(xmlns=urn:power xmlns:s=urn:soft){s:petals=many}\n";
    // <flower xmlns="urn:power" xmlns:s="urn:soft"><s:petals>many</s:petals></flower>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *robot = NULL;
    rc = xmqAddRootElement(doc, "flower", NS_HERE("urn:power"), &robot);
    assert(rc == XMQ_OK);

    rc = xmqAddNamespace(doc, robot, NS_HERE("{s}urn:soft"));
    assert(rc == XMQ_OK);

    xmqAddKeyValue(doc, robot, "petals", "many", NS_ANCESTOR("urn:soft"), NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void test_building_doc_9()
{
    // Add attributes to key value element. The attributes get the NS_NONE namespace.
    const char *exp = "p:flower(xmlns:p=urn:power){p:petals(id=123 S)=many}\n";
    // <p:flower xmlns:p="urn:power"><p:petals id="123" S="">many</p:petals></p:flower>

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *robot = NULL;
    rc = xmqAddRootElement(doc, "flower", NS_HERE("{p}urn:power"), &robot);
    assert(rc == XMQ_OK);

    xmqAddKeyValueWithAttrs(doc, robot, "petals", "many", NS_PARENT,
                            XMQ_ATTRS( { "id", "123" },
                                       { "S", "" } ), NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void test_building_doc_10()
{
    // Create json output.
    const char *exp = "{\"_\":\"request\",\"key\":\"123\",\"names\":[\"Bohrlaika\",\"Wolfbane\",\"Isildur\"]}\n";

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *request = NULL;
    rc = xmqAddRootElement(doc, "request", NS_NONE, &request);
    assert(rc == XMQ_OK);

    xmqAddKeyValueWithAttrs(doc, request, "key", "123", NS_PARENT, XMQ_ATTRS( { "S", "" } ), NULL);

    XMQNode *array = NULL;
    xmqAddElementWithAttrs(doc, request, "names", NS_PARENT, XMQ_ATTRS( { "A", "" } ), &array);

    xmqAddKeyValueWithAttrs(doc, array, "_", "Bohrlaika", NS_PARENT, XMQ_ATTRS( { "S", "" } ), NULL);
    xmqAddKeyValueWithAttrs(doc, array, "_", "Wolfbane", NS_PARENT, XMQ_ATTRS( { "S", "" } ), NULL);
    xmqAddKeyValueWithAttrs(doc, array, "_", "Isildur", NS_PARENT, XMQ_ATTRS( { "S", "" } ), NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_JSON);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void test_building_doc_11()
{
    // Create html output.
    const char *exp = "<!DOCTYPE html>\n<html><body><a href=\"https://libxmq.org\"></a></body></html>\n";

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    xmqSetDocType(doc, "html");
    XMQNode *html = NULL;
    xmqAddRootElement(doc, "html", NS_NONE, &html);

    XMQNode *body = NULL;
    xmqAddElement(doc, html, "body", NS_PARENT, &body);

    xmqAddElementWithAttrs(doc, body, "a", NS_PARENT,
                           XMQ_ATTRS( { "href", "https://libxmq.org" } ), NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_HTML);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);

    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

int main(int argc, char **argv)
{
    test_building_doc_0();
    test_building_doc_1();
    test_building_doc_2();
    test_building_doc_3();
    test_building_doc_4();
    test_building_doc_5();
    test_building_doc_6();
    test_building_doc_7();
    test_building_doc_8();
    test_building_doc_9();
    test_building_doc_10();
    test_building_doc_11();
}
