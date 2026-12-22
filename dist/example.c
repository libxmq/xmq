
#include"xmq.h"

#include<assert.h>
#include<stdio.h>
#include<string.h>
#include<sys/time.h>

void expect(const char *s, const char *e);
void expect_int(int32_t i, int32_t e);
void expect_double(double d, double e);

int sum_values(XMQDoc *doc, const char *xpath);

void demonstrate_load_xmq_file()
{
    const char *file = "example.xmq";
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    if (xmqParseFile(doc, file, "car", 0) != XMQ_OK) {
        printf("Parse error in %s\n%s",
               file,
               xmqDocError(doc));
        exit(1);
    }
    // The getters read through a query, which frees the strings they join. The value is written
    // only on XMQ_OK, so a default survives XMQ_ERROR_NOT_FOUND.
    XMQQuery *q = NULL;
    rc = xmqNewQuery(doc, NULL, &q);
    assert(rc == XMQ_OK);
    const char *model = NULL;
    int32_t num_wheels = 0;
    double weight = 0;
    const char *not_found = "default";
    xmqGetString(q, "/car/model", &model);
    xmqGetInt(q, "/car/num_wheels", &num_wheels);
    xmqGetDouble(q, "/car/weight", &weight);
    rc = xmqGetString(q, "/car/not_found", &not_found);
    assert(rc == XMQ_ERROR_NOT_FOUND);
    if (xmqQueryStatus(q) != XMQ_OK)
    {
        printf("%s", xmqQueryError(q));
        exit(1);
    }
    expect(not_found, "default");

    expect(model, "EsCarGo");
    expect_int(num_wheels, 36);
    expect_double(weight, 999.123);

    xmqFreeQuery(q);
    xmqFreeDoc(doc);
}

void demonstrate_building_dom_0()
{
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *car = NULL;
    rc = xmqAddRootElement(doc, "greeting", NS_NONE, &car);
    assert(rc == XMQ_OK);
    rc = xmqAddKeyValue(doc, car, "hello", "world", NS_PARENT);
    assert(rc == XMQ_OK);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);

    const char *exp = "greeting{hello=world}\n";
    if (strcmp(start, exp))
    {
        printf("Building of dom 0 tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void demonstrate_building_html()
{
    // Create html output.
    const char *exp = "<!DOCTYPE html>\n<html><body><a href=\"https://libxmq.org\"></a></body></html>\n";

    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    rc = xmqSetDocType(doc, "html");
    assert(rc == XMQ_OK);

    XMQNode *html = NULL;
    rc = xmqAddRootElement(doc, "html", NS_NONE, &html);
    assert(rc == XMQ_OK);

    XMQNode *body = NULL;
    rc = xmqAddElementOut(doc, html, "body", NS_PARENT, &body);
    assert(rc == XMQ_OK);

    rc = xmqAddElementWithAttrs(doc, body, "a", NS_PARENT,
                                XMQ_ATTRS( { "href", "https://libxmq.org" } ));
    assert(rc == XMQ_OK);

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

    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void demonstrate_building_json()
{
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *request = NULL;
    rc = xmqAddRootElement(doc, "request", NS_NONE, &request);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValueWithAttrs(doc, request, "id", "123", NS_NONE,
                                 XMQ_ATTRS( { "S", "" } ));
    assert(rc == XMQ_OK);

    XMQNode *names = NULL;
    rc = xmqAddElementWithAttrsOut(doc, request, "names", NS_NONE,
                                XMQ_ATTRS( { "A", "" } ), &names);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, names, "_", "samuel", NS_NONE);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, names, "_", "isildur", NS_NONE);
    assert(rc == XMQ_OK);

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

    const char *exp = "{\"_\":\"request\",\"id\":\"123\",\"names\":[\"samuel\",\"isildur\"]}\n";
    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void demonstrate_building_dom_1()
{
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *car = NULL;
    rc = xmqAddRootElement(doc, "car", NS_HERE("urn:cargo"), &car);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, car, "color", "green", NS_PARENT);
    assert(rc == XMQ_OK);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);

    xmqSetCompact(os, true);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);

    xmqFreeOutputSettings(os);

    const char *exp = "car(xmlns=urn:cargo){model=escargo color=green}\n";
    if (strcmp(start, exp))
    {
        printf("Building of dom 1 tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void demonstrate_building_dom_2()
{
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *robot = NULL;
    rc = xmqAddRootElement(doc, "robot", NS_HERE("{krf}urn:kraftwerk"), &robot);
    assert(rc == XMQ_OK);
    rc = xmqAddKeyValue(doc, robot, "who", "we are", NS_PARENT);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, robot, "the", "robots", NS_PARENT);
    assert(rc == XMQ_OK);

    XMQNode *car = NULL;
    rc = xmqAddElementOut(doc, robot, "car", NS_HERE("{c}urn:cargo"), &car);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT);
    assert(rc == XMQ_OK);

    XMQNode *box = NULL;
    rc = xmqAddElementOut(doc, robot, "box", NS_NONE, &box);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, box, "color", "blue", NS_PARENT);
    assert(rc == XMQ_OK);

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

    const char *exp = "krf:robot(xmlns:krf=urn:kraftwerk){krf:who='we are'krf:the=robots c:car(xmlns:c=urn:cargo){c:model=escargo}box(xmlns=''){color=blue}}\n";
    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void demonstrate_building_dom_3()
{
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *robot = NULL;
    rc = xmqAddRootElement(doc, "flower", NS_HERE("urn:power"), &robot);
    assert(rc == XMQ_OK);

    rc = xmqAddNamespace(doc, robot, NS_HERE("{s}urn:soft"));
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, robot, "petals", "many", NS_ANCESTOR("urn:soft"));
    assert(rc == XMQ_OK);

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

    const char *exp = "flower(xmlns=urn:power xmlns:s=urn:soft){s:petals=many}\n";
    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void demonstrate_building_dom_4()
{
    XMQDoc *doc = NULL;
    XMQStatus rc = xmqNewDoc(&doc);
    assert(rc == XMQ_OK);

    XMQNode *box = NULL;
    rc = xmqAddRootElement(doc, "box", NS_HERE("urn:blue"), &box);
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, box, "flower", "many", NS_ANCESTOR("urn:soft"));
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, box, "power", "123", NS_ANCESTOR("urn:soft"));
    assert(rc == XMQ_OK);

    rc = xmqAddKeyValue(doc, box, "soft", "petal", NS_ANCESTOR("urn:bar"));
    assert(rc == XMQ_OK);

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

    const char *exp = "box(xmlns=urn:blue xmlns:ns1=urn:soft xmlns:ns2=urn:bar){ns1:flower=many ns1:power=123 ns2:soft=petal}\n";
    if (strcmp(start, exp))
    {
        printf("Building of dom tree failed. Got: %s\nExpected: %s\n", start, exp);
        exit(1);
    }
    free(start);
}

void demonstrate_ixml_parse()
{
    XMQDoc *ixml = NULL;
    XMQStatus rc = xmqNewDoc(&ixml);
    assert(rc == XMQ_OK);
    rc = xmqParseBufferWithType(ixml,
                                "decode = -'a', B++-','. B=[N]+.",
                                NULL, NULL, XMQ_CONTENT_IXML, 0);
    assert(rc == XMQ_OK);

    struct timeval stop, start;
    gettimeofday(&start, NULL);

    bool b = false;
    for (int i=0; i<10000; ++i)
    {
        XMQDoc *decode = NULL;
        rc = xmqNewDoc(&decode);
        assert(rc == XMQ_OK);
        b = xmqParseBufferWithIXML(decode,
                                   "a123,2,444",
                                   NULL,
                                   ixml,
                                   0) == XMQ_OK;
        int sum = sum_values(decode, "//B");
        xmqFreeDoc(decode);

        if (sum != (123+2+444))
        {
            printf("Expected sum %d but got %d\n", (123+2+444), sum);
        }
    }
    xmqFreeDoc(ixml);

    gettimeofday(&stop, NULL);
    double time = (stop.tv_sec - start.tv_sec) * 1000000 + stop.tv_usec - start.tv_usec;
    int itime = (int)(time/10000);

    printf("each ixml parse and foreach took %d us\n", itime);
}

void demonstrate_xmq_line_printf()
{
    int num_wheels = 36;

    XMQLineConfig *lc = NULL;
    if (xmqNewLineConfig(&lc) != XMQ_OK) assert(false);
    char *line = xmqLinePrintf(lc,
                               "car{",
                               "nw=", "%d", num_wheels,
                               "model=", "%s %d", "car go ", 3,
                               "decription=", "%s", "howdy\ndowdy",
                               "more=", "'''%s'''", "===",
                               "key=", "",
                               "}");
    const char *expect = "car{nw=36 model='car go  3'decription=('howdy'&#10;'dowdy')more=\"'''==='''\"key=''}";
    if (strcmp(line, expect))
    {
        printf("Expected >%s<\n but got >%s<\n", expect, line);
    }

    free(line);

    line = xmqLinePrintf(lc, "work=", "pi is %f", 3.141590);

    expect = "work='pi is 3.141590'";
    if (strcmp(line, expect))
    {
        printf("Expected >%s<\n but got >%s<\n", expect, line);
    }

    xmqSetLineHumanReadable(lc, true);
    line = xmqLinePrintf(lc, "work=", "pi is %f", 3.141590);

    expect = "(work) pi is 3.141590";
    if (strcmp(line, expect))
    {
        printf("Expected >%s<\n but got >%s<\n", expect, line);
    }
}

int main(int argc, char **argv)
{
    demonstrate_building_dom_0();
    demonstrate_building_html();
    demonstrate_building_json();
    demonstrate_building_dom_1();
    demonstrate_building_dom_2();
    demonstrate_building_dom_3();
    demonstrate_building_dom_4();

    demonstrate_load_xmq_file();

    demonstrate_ixml_parse();

    demonstrate_xmq_line_printf();

    return 0;
}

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

void expect(const char *s, const char *e)
{
    if (strcmp(s, e))
    {
        printf("Expected %s but got %s\n", e, s);
        exit(1);
    }
}

void expect_int(int32_t i, int32_t e)
{
    if (i != e)
    {
        printf("Expected %d but got %d\n", e, i);
        exit(1);
    }
}

void expect_double(double d, double e)
{
    if (d != e)
    {
        printf("Expected %f but got %f\n", e, d);
        exit(1);
    }
}
