/* Build a document that mixes namespaces with prefixes. The prefix is given
   inside {} in NS_HERE, eg NS_HERE("{krf}urn:kraftwerk"), and NS_NONE puts
   an element in no namespace at all.
   Prints: krf:robot(xmlns:krf=urn:kraftwerk){krf:who='we are'krf:the=robots
           c:car(xmlns:c=urn:cargo){c:model=escargo}box(xmlns=''){color=blue}} */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return 1;

    XMQNode *robot = NULL;
    if (xmqAddRootElement(doc, "robot", NS_HERE("{krf}urn:kraftwerk"), &robot) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, robot, "who", "we are", NS_PARENT, NULL) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, robot, "the", "robots", NS_PARENT, NULL) != XMQ_OK) return 1;

    XMQNode *car = NULL;
    if (xmqAddElement(doc, robot, "car", NS_HERE("{c}urn:cargo"), &car) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT, NULL) != XMQ_OK) return 1;

    XMQNode *box = NULL;
    if (xmqAddElement(doc, robot, "box", NS_NONE, &box) != XMQ_OK) return 1;

    if (xmqAddKeyValue(doc, box, "color", "blue", NS_PARENT, NULL) != XMQ_OK) return 1;

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return 1;
    xmqSetCompact(os, true);
    xmqSetEscapeNewlines(os, true);
    xmqSetColorMode(os, XMQ_MONO);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);

    printf("%s", start);

    free(start);
    xmqFreeDoc(doc);
    return 0;
}
