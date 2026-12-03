/* libxmq - Copyright 2023-2026 Fredrik Öhrström (spdx: MIT) */

// Test xmqOf, create a document from an xmq buffer in one call,
// a xmqNewDoc and a xmqParseBufferWithType with XMQ_CONTENT_XMQ.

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
    XMQReturnDoc rd = xmqOf(xmq);
    check(rd.status == XMQ_OK, "status is XMQ_OK");
    check(rd.doc != NULL, "doc is not NULL");
    if (rd.doc)
    {
        XMQNode *root = xmqGetRootNode(rd.doc);
        check(root != NULL, "root is not NULL");
        if (root) all_ok &= expectString(test, xmqGetName(root), "library");
        check(xmqDocError(rd.doc) == NULL, "doc error is NULL");

        // The document behaves like one created with xmqNewDoc and xmqParseBufferWithType.
        XMQSelection *titles = xmqSelect(rd.doc, "//title");
        check(titles != NULL, "xmqSelect does not return NULL");
        check(xmqSelectionCount(titles) == 2, "there are two titles");
        if (xmqSelectionCount(titles) == 2)
            all_ok &= expectString(test, xmqGetContent(xmqSelectionAt(titles, 0)), "Dune");
        xmqFreeSelection(titles);

        xmqFreeDoc(rd.doc);
    }
}

void test_errors()
{
    XMQReturnDoc rd;

    // NULL is not a buffer.
    rd = xmqOf(NULL);
    check(rd.status == XMQ_ERROR_BAD_VALUE, "NULL gives XMQ_ERROR_BAD_VALUE");
    // The doc is returned also on an error, the caller frees it.
    if (rd.doc) xmqFreeDoc(rd.doc);

    // A broken xmq buffer gives the parse error status and message.
    rd = xmqOf("library {");
    check(rd.status == XMQ_ERROR_BODY_NOT_CLOSED, "an unclosed body gives the parse error");
    if (rd.doc)
    {
        check(xmqDocError(rd.doc) != NULL, "the doc error message is set");
        xmqFreeDoc(rd.doc);
    }

    // xmqOf parses the buffer as xmq, "<book/>" is xml and fails.
    rd = xmqOf("<book/>");
    check(rd.status == XMQ_ERROR_EXPECTED_XMQ, "xml is not parsed as xmq");
    if (rd.doc) xmqFreeDoc(rd.doc);
}

int main(int argc, char **argv)
{
    test_ok();
    test_errors();
    if (!all_ok) return 1;
    return 0;
}
