/* libxmq - Copyright 2023-2026 Fredrik Öhrström (spdx: MIT) */

// Test xmqOf, create a document from an xmq buffer in one call,
// a xmqNewDoc and a xmqParseBufferWithType with XMQ_CONTENT_XMQ,
// and the status and out-parameter convention of the api (doc/C_API.md).

#include<assert.h>
#include<stdlib.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;
bool all_ok = true;

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        printf("ERR: %s %s\n", test, what);
        all_ok = false;
    }
}

void test_ok()
{
    const char *xmq = "library { book { title = Dune } book { } book { title = Emma } }";
    XMQDoc *doc = NULL;
    check(xmqOf(xmq, &doc) == XMQ_OK, "status is XMQ_OK");
    check(doc != NULL, "doc is not NULL");
    if (doc)
    {
        XMQNode *root = xmqGetRootNode(doc);
        check(root != NULL, "root is not NULL");
        if (root) all_ok &= expectString(test, xmqGetName(root), "library");
        check(xmqDocError(doc) == NULL, "doc error is NULL");
        // The document behaves like one created with xmqNewDoc and xmqParseBufferWithType.
        XMQSelection *titles = NULL;
        check(xmqSelect(doc, "//title", &titles) == XMQ_OK, "xmqSelect returns XMQ_OK");
        check(titles != NULL, "xmqSelect gives a selection");
        check(xmqSelectionCount(titles) == 2, "there are two titles");
        if (xmqSelectionCount(titles) == 2)
            all_ok &= expectString(test, xmqGetContent(xmqSelectionAt(titles, 0)), "Dune");
        xmqFreeSelection(titles);
        xmqFreeDoc(doc);
    }
}

void test_errors()
{
    XMQDoc *doc = NULL;

    // NULL is not a buffer.
    check(xmqOf(NULL, &doc) == XMQ_ERROR_BAD_VALUE, "NULL gives XMQ_ERROR_BAD_VALUE");
    // The doc is returned also on an error, the caller frees it (NULL is fine).
    xmqFreeDoc(doc);

    // A broken xmq buffer gives the parse error status and message.
    check(xmqOf("library {", &doc) == XMQ_ERROR_BODY_NOT_CLOSED, "an unclosed body gives the parse error");
    check(doc != NULL, "the doc is returned on a parse error");
    check(xmqDocError(doc) != NULL, "the doc error message is set");
    // The buffer has no source name, the message calls it buffer.
    all_ok &= expectString(test, xmqDocError(doc), "buffer:1:10: error: body is not closed\nlibrary {\n         ^\n");
    xmqFreeDoc(doc);

    // xmqIXMLFromDoc takes a NULL error when the message is not wanted.
    check(xmqOf("a=1", &doc) == XMQ_OK, "a=1 parses");
    check(xmqIXMLFromDoc(doc, NULL) == NULL, "a=1 is not a grammar, without a message");
    char *message = NULL;
    check(xmqIXMLFromDoc(doc, &message) == NULL && message != NULL, "a=1 is not a grammar, with a message");
    free(message);
    xmqFreeDoc(doc);

    // xmqOf parses the buffer as xmq, "<book/>" is xml and fails.
    check(xmqOf("<book/>", &doc) == XMQ_ERROR_EXPECTED_XMQ, "xml is not parsed as xmq");
    xmqFreeDoc(doc);

    // Without a document there is no other message than out of memory.
    all_ok &= expectString(test, xmqDocError(NULL), "out of memory");

    // A NULL out-parameter is a bad value.
    check(xmqOf("a=1", NULL) == XMQ_ERROR_BAD_VALUE, "a NULL out-parameter gives XMQ_ERROR_BAD_VALUE");

    // A wrong xpath gives XMQ_ERROR_XPATH and a selection with the message.
    check(xmqOf("a=1", &doc) == XMQ_OK, "a=1 parses");
    XMQSelection *sel = NULL;
    check(xmqSelect(doc, "//[", &sel) == XMQ_ERROR_XPATH, "a wrong xpath gives XMQ_ERROR_XPATH");
    check(sel != NULL && xmqSelectionError(sel) != NULL, "the selection has the xpath message");
    xmqFreeSelection(sel);
    xmqFreeDoc(doc);
}

int main(int argc, char **argv)
{
    test_ok();
    test_errors();
    if (!all_ok) return 1;
    return 0;
}
