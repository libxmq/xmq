/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The node builders come in pairs (D149): the plain form gives no node, the Out form gives
// it through its last parameter, which must not be NULL.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmq.h"

static int failures = 0;

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        printf("ERROR: %s\n", what);
        failures++;
    }
}

int main(int argc, char **argv)
{
    XMQDoc *doc = NULL;
    XMQNode *root = NULL, *n = NULL;
    XMQAttr *a = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK || xmqAddRootElement(doc, "r", NS_NONE, &root) != XMQ_OK) return 1;

    check(xmqAddElement(doc, root, "a", NS_NONE) == XMQ_OK, "xmqAddElement");
    check(xmqAddElementOut(doc, root, "b", NS_NONE, &n) == XMQ_OK && !strcmp(xmqGetName(n), "b"), "xmqAddElementOut");
    check(xmqAddKeyValue(doc, n, "k", "v", NS_NONE) == XMQ_OK, "xmqAddKeyValue");
    check(xmqAddKeyValueOut(doc, n, "k2", "v2", NS_NONE, &n) == XMQ_OK && !strcmp(xmqGetName(n), "k2"), "xmqAddKeyValueOut");
    check(xmqAddElementWithAttrs(doc, root, "c", NS_NONE, XMQ_ATTRS({ "x", "1" })) == XMQ_OK, "xmqAddElementWithAttrs");
    check(xmqAddElementWithAttrsOut(doc, root, "d", NS_NONE, XMQ_ATTRS({ "x", "2" }), &n) == XMQ_OK
          && !strcmp(xmqGetName(n), "d"), "xmqAddElementWithAttrsOut");
    check(xmqAddKeyValueWithAttrs(doc, root, "e", "3", NS_NONE, XMQ_ATTRS({ "y", "4" })) == XMQ_OK, "xmqAddKeyValueWithAttrs");
    check(xmqAddKeyValueWithAttrsOut(doc, root, "f", "5", NS_NONE, XMQ_ATTRS({ "y", "6" }), &n) == XMQ_OK
          && !strcmp(xmqGetName(n), "f"), "xmqAddKeyValueWithAttrsOut");
    check(xmqSetAttribute(doc, root, "id", "7", NS_NONE) == XMQ_OK, "xmqSetAttribute");
    check(xmqSetAttributeOut(doc, root, "id2", "8", NS_NONE, &a) == XMQ_OK && !strcmp(xmqGetAttrValue(a), "8"), "xmqSetAttributeOut");

    XMQNode *w = NULL;
    check(xmqAddElementOut(doc, root, "w", NS_NONE, &w) == XMQ_OK, "w");
    XMQContentMark m = xmqContentMark(w);
    check(xmqAddText(doc, w, "1", 1) == XMQ_OK && xmqWrapContent(doc, w, m, "sum") == XMQ_OK, "xmqWrapContent");
    check(xmqAddText(doc, w, "+2", 2) == XMQ_OK && xmqWrapContentOut(doc, w, m, "sum", &n) == XMQ_OK
          && !strcmp(xmqGetName(n), "sum"), "xmqWrapContentOut");

    // The out-parameter of an Out form is required.
    check(xmqAddElementOut(doc, root, "z", NS_NONE, NULL) == XMQ_ERROR_BAD_VALUE, "xmqAddElementOut NULL");
    check(xmqAddKeyValueOut(doc, root, "z", "z", NS_NONE, NULL) == XMQ_ERROR_BAD_VALUE, "xmqAddKeyValueOut NULL");
    check(xmqAddElementWithAttrsOut(doc, root, "z", NS_NONE, XMQ_ATTRS({ "z", "z" }), NULL) == XMQ_ERROR_BAD_VALUE,
          "xmqAddElementWithAttrsOut NULL");
    check(xmqAddKeyValueWithAttrsOut(doc, root, "z", "z", NS_NONE, XMQ_ATTRS({ "z", "z" }), NULL) == XMQ_ERROR_BAD_VALUE,
          "xmqAddKeyValueWithAttrsOut NULL");
    check(xmqSetAttributeOut(doc, root, "z", "z", NS_NONE, NULL) == XMQ_ERROR_BAD_VALUE, "xmqSetAttributeOut NULL");
    check(xmqWrapContentOut(doc, w, m, "z", NULL) == XMQ_ERROR_BAD_VALUE, "xmqWrapContentOut NULL");

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return 1;
    xmqSetCompact(os, true);
    char *start = NULL, *stop = NULL;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    const char *expected = "r(id=7 id2=8){a b{k=v k2=v2}c(x=1)d(x=2)e(y=4)=3 f(y=6)=5 w{sum{sum=1'+2'}}}\n";
    check(start && !strcmp(start, expected), "the document");
    if (start && strcmp(start, expected)) printf("got      %sexpected %s", start, expected);
    free(start);
    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);
    return failures ? 1 : 0;
}
