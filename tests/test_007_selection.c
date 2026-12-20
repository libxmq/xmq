/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Test XMQSelection: xmqSelect, xmqSelectRel, xmqSelectionNext and friends, and
// xmqForeach which is built on the selection.

#include<assert.h>
#include<stdlib.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;
bool all_ok = true;

static XMQDoc *parse(const char *xmq)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK ||
        xmqParseBufferWithType(doc, xmq, NULL, NULL, XMQ_CONTENT_XMQ, 0) != XMQ_OK)
    {
        printf("ERROR: %s could not parse %s\n", test, xmq);
        exit(1);
    }
    return doc;
}

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        printf("ERROR: %s %s\n", test, what);
        all_ok = false;
    }
}

static const char *BOOKS = "library { book(id=1) { title = Dune } book(id=2) { title = Emma } book(id=3) { title = Ulysses } }";

void test_next_in_document_order()
{
    XMQDoc *doc = parse(BOOKS);
    XMQSelection *sel = NULL;
    check(xmqSelect(doc, "//title", &sel) == XMQ_OK, "xmqSelect '//title'");
    check(sel != NULL, "xmqSelect returned NULL");
    check(xmqSelectionStatus(sel) == XMQ_OK, "status is not ok");
    check(xmqSelectionError(sel) == NULL, "error is not NULL");
    check(xmqSelectionCount(sel) == 3, "count is not 3");

    const char *expect[] = { "Dune", "Emma", "Ulysses" };
    XMQNode *node = NULL;
    size_t n = 0;
    while (xmqSelectionNext(sel, &node))
    {
        check(n < 3, "too many nodes");
        if (n < 3) all_ok &= expectString(test, xmqGetContent(node), expect[n]);
        n++;
    }
    check(n == 3, "next did not return 3 nodes");
    check(node == NULL, "node is not NULL after the last node");
    check(!xmqSelectionNext(sel, &node), "next after the end is not false");
    check(xmqSelectionCount(sel) == 3, "count changed by next");

    xmqFreeSelection(sel);
    xmqFreeDoc(doc);
}

void test_at_and_reset()
{
    XMQDoc *doc = parse(BOOKS);
    XMQSelection *ids = NULL;
    check(xmqSelect(doc, "/library/book/@id", &ids) == XMQ_OK, "xmqSelect '/library/book/@id'");
    check(xmqSelectionCount(ids) == 3, "three id attributes");
    xmqFreeSelection(ids);

    XMQSelection *sel = NULL;
    check(xmqSelect(doc, "/library/book/title", &sel) == XMQ_OK, "xmqSelect '/library/book/title'");
    all_ok &= expectString(test, xmqGetContent(xmqSelectionAt(sel, 2)), "Ulysses");
    check(xmqSelectionAt(sel, 3) == NULL, "at beyond the end is not NULL");

    XMQNode *node;
    check(xmqSelectionNext(sel, &node), "first next");
    check(xmqSelectionNext(sel, &node), "second next");
    xmqSelectionReset(sel);
    check(xmqSelectionNext(sel, &node) && node == xmqSelectionAt(sel, 0), "reset starts over");

    xmqFreeSelection(sel);
    xmqFreeDoc(doc);
}

void test_relative()
{
    XMQDoc *doc = parse(BOOKS);
    XMQSelection *books = NULL;
    check(xmqSelect(doc, "/library/book", &books) == XMQ_OK, "xmqSelect '/library/book'");
    XMQNode *book;
    int n = 0;
    while (xmqSelectionNext(books, &book))
    {
        // A selection inside the loop of another selection.
        XMQSelection *titles = NULL;
        check(xmqSelectRel(doc, "title", book, &titles) == XMQ_OK, "xmqSelectRel 'title'");
        check(xmqSelectionCount(titles) == 1, "one title per book");
        n += (int)xmqSelectionCount(titles);
        xmqFreeSelection(titles);
    }
    check(n == 3, "three titles relative to the books");

    // Without a context node a relative path selects nothing, like xmqForeach.
    XMQSelection *none = NULL;
    check(xmqSelect(doc, "title", &none) == XMQ_OK, "xmqSelect 'title'");
    check(xmqSelectionStatus(none) == XMQ_OK && xmqSelectionCount(none) == 0, "relative path without context node");
    xmqFreeSelection(none);

    xmqFreeSelection(books);
    xmqFreeDoc(doc);
}

void test_namespace_nodes()
{
    // Namespace nodes are created by the xpath result, the selection keeps them alive.
    XMQDoc *doc = parse("r(xmlns:a=urn:a xmlns:b=urn:b) { x = 1 }");
    XMQSelection *sel = NULL;
    check(xmqSelect(doc, "/r/namespace::*", &sel) == XMQ_OK, "xmqSelect '/r/namespace::*'");
    check(xmqSelectionCount(sel) == 3, "three namespace nodes (a, b and xml)");
    XMQNode *node;
    int n = 0;
    while (xmqSelectionNext(sel, &node)) { check(node != NULL, "namespace node is NULL"); n++; }
    check(n == 3, "next returned the namespace nodes");
    xmqFreeSelection(sel);
    xmqFreeDoc(doc);
}

void test_errors()
{
    XMQDoc *doc = parse(BOOKS);

    XMQSelection *bad = NULL;
    check(xmqSelect(doc, "//book[", &bad) == XMQ_ERROR_XPATH, "xmqSelect '//book['");
    check(bad != NULL, "a bad xpath gives a selection");
    check(xmqSelectionStatus(bad) == XMQ_ERROR_XPATH, "a bad xpath gives XMQ_ERROR_XPATH");
    check(xmqSelectionCount(bad) == 0, "a bad xpath selects nothing");
    XMQNode *node = (XMQNode*)1;
    check(!xmqSelectionNext(bad, &node) && node == NULL, "next of a bad xpath");
    const char *e = xmqSelectionError(bad);
    check(e != NULL && strstr(e, "XPath error : ") == e && strstr(e, "//book[") != NULL, "error message");
    xmqFreeSelection(bad);

    XMQSelection *fun = NULL;
    check(xmqSelect(doc, "nosuchfunction(1)", &fun) == XMQ_ERROR_XPATH, "xmqSelect 'nosuchfunction(1)'");
    check(xmqSelectionStatus(fun) == XMQ_ERROR_XPATH, "an unknown function gives XMQ_ERROR_XPATH");
    xmqFreeSelection(fun);

    // A result that is not a node set selects nothing, and is not an error.
    XMQSelection *num = NULL;
    check(xmqSelect(doc, "count(//book)", &num) == XMQ_OK, "xmqSelect 'count(//book)'");
    check(xmqSelectionStatus(num) == XMQ_OK && xmqSelectionCount(num) == 0, "count() selects nothing");
    xmqFreeSelection(num);

    XMQSelection *none = (XMQSelection*)1;
    check(xmqSelect(NULL, "//book", &none) == XMQ_ERROR_BAD_VALUE && none == NULL, "no document gives XMQ_ERROR_BAD_VALUE");
    none = (XMQSelection*)1;
    check(xmqSelect(doc, NULL, &none) == XMQ_ERROR_BAD_VALUE && none == NULL, "no xpath gives XMQ_ERROR_BAD_VALUE");
    check(xmqSelect(doc, "//book", NULL) == XMQ_ERROR_BAD_VALUE, "no out-parameter gives XMQ_ERROR_BAD_VALUE");

    // NULL is accepted everywhere.
    check(!xmqSelectionNext(NULL, &node) && node == NULL, "next of NULL");
    check(xmqSelectionCount(NULL) == 0, "count of NULL");
    check(xmqSelectionAt(NULL, 0) == NULL, "at of NULL");
    check(xmqSelectionStatus(NULL) == XMQ_ERROR_OOM, "status of NULL");
    check(xmqSelectionError(NULL) == NULL, "error of NULL");
    xmqSelectionReset(NULL);
    xmqFreeSelection(NULL);

    // A new empty document selects nothing.
    XMQDoc *new_doc = NULL;
    check(xmqNewDoc(&new_doc) == XMQ_OK, "a new document");
    XMQSelection *empty = NULL;
    check(xmqSelect(new_doc, "//a", &empty) == XMQ_OK, "select in an empty document");
    check(xmqSelectionStatus(empty) == XMQ_OK && xmqSelectionCount(empty) == 0, "empty document");
    xmqFreeSelection(empty);
    xmqFreeDoc(new_doc);

    xmqFreeDoc(doc);
}

static XMQProceed stop_at_second(XMQDoc *doc, XMQNode *node, void *user_data)
{
    int *n = (int*)user_data;
    (*n)++;
    return *n == 2 ? XMQ_STOP : XMQ_CONTINUE;
}

void test_foreach()
{
    XMQDoc *doc = parse(BOOKS);
    int n = 0;
    int size = xmqForeach(doc, "//book", stop_at_second, &n);
    check(size == 3, "foreach returns the number of matches");
    check(n == 2, "foreach stops when the callback returns XMQ_STOP");
    check(xmqForeach(doc, "//book", NULL, NULL) == 3, "foreach without callback counts");
    check(xmqForeach(doc, "//book[", NULL, NULL) == 0, "foreach with a bad xpath");
    xmqFreeDoc(doc);
}

int main(int argc, char **argv)
{
    test_next_in_document_order();
    test_at_and_reset();
    test_relative();
    test_namespace_nodes();
    test_errors();
    test_foreach();
    if (!all_ok) return 1;
    return 0;
}
