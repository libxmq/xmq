/* Use the XMQSelection iterator instead of a xmqForeach callback.
   The xpath is evaluated once, when the selection is created, and the
   nodes are then taken one at a time with xmqSelectionNext. No code of
   the caller ever runs inside libxmq, so a C++ wrapper can free the
   selection in a destructor (RAII) and a thrown exception cannot leak it. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

static XMQDoc *parse(const char *library)
{
    XMQReturnDoc rd = xmqNewDoc();
    if (rd.status != XMQ_OK)
    {
        fprintf(stderr, "Could not create a document\n");
        exit(1);
    }
    if (!xmqParseBufferWithType(rd.doc, library, NULL, NULL, XMQ_CONTENT_XMQ, 0))
    {
        fprintf(stderr, "Could not parse the library\n");
        xmqFreeDoc(rd.doc);
        exit(1);
    }
    return rd.doc;
}

int main(void)
{
    XMQDoc *doc = parse(
        "library { "
        "book { title = Dune } "
        "book { } "
        "book { title = Emma } "
        "book { title = Ulysses } "
        "book { title = Neuromancer } }");

    // Create the selection, the xpath "//book" is evaluated once.
    XMQSelection *books = xmqSelect(doc, "//book");

    printf("The library has %zu books.\n", xmqSelectionCount(books));

    // Take the nodes one at a time, like an iterator.
    XMQNode *book = NULL;
    size_t index = 0;
    while (xmqSelectionNext(books, &book))
    {
        // A selection relative to a node, nested inside the loop.
        XMQSelection *titles = xmqSelectRel(doc, "title", book);

        if (xmqSelectionCount(titles) == 1)
            printf("  book %zu: %s\n", index, xmqGetContent(xmqSelectionAt(titles, 0)));
        else
            printf("  book %zu: (untitled)\n", index);

        xmqFreeSelection(titles);
        index++;
    }

    // Random access, at() does not affect what xmqSelectionNext returns.
    XMQSelection *t0 = xmqSelectRel(doc, "title", xmqSelectionAt(books, 0));
    XMQSelection *t3 = xmqSelectRel(doc, "title", xmqSelectionAt(books, 3));
    printf("Random access: book 0 is %s, book 3 is %s.\n",
           xmqGetContent(xmqSelectionAt(t0, 0)),
           xmqGetContent(xmqSelectionAt(t3, 0)));
    xmqFreeSelection(t0);
    xmqFreeSelection(t3);

    // The iterator above is exhausted, start over and count named books.
    xmqSelectionReset(books);
    size_t named = 0;
    while (xmqSelectionNext(books, &book))
    {
        XMQSelection *titles = xmqSelectRel(doc, "title", book);
        if (xmqSelectionCount(titles) > 0) named++;
        xmqFreeSelection(titles);
    }
    printf("%zu of the %zu books have a title.\n", named, xmqSelectionCount(books));

    // An xpath that is not a node set selects nothing, and is not an error.
    XMQSelection *num = xmqSelect(doc, "count(//book)");
    printf("count(//book) selects no nodes: %zu.\n", xmqSelectionCount(num));
    xmqFreeSelection(num);

    // A bad xpath gives a status and an error message, the nodes are never taken.
    XMQSelection *bad = xmqSelect(doc, "//book[");
    if (xmqSelectionStatus(bad) != XMQ_OK)
        printf("The broken xpath gave the error:\n%s\n", xmqSelectionError(bad));
    xmqFreeSelection(bad);

    // The selection must be freed before the document.
    xmqFreeSelection(books);
    xmqFreeDoc(doc);
    return 0;
}
