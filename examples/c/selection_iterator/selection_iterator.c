/* Print the book titles with the XMQSelection iterator instead of an
   xmqForeach callback: the xpath is evaluated once, when the selection
   is created, and the nodes are then taken one at a time with
   xmqSelectionNext. No code of the caller ever runs inside libxmq, so
   a C++ wrapper can free the selection in a destructor (RAII) and a
   thrown exception cannot leak it. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    XMQReturnDoc rd = xmqNewDoc();
    XMQDoc *doc = rd.doc;

    if (!xmqParseBufferWithType(doc,
        "library { "
        "book { title = Dune } "
        "book { } "
        "book { title = Emma } "
        "book { title = Ulysses } "
        "book { title = Neuromancer } }", NULL, NULL, XMQ_CONTENT_XMQ, 0))
    {
        fprintf(stderr, "Could not parse the library\n");
        xmqFreeDoc(doc);
        exit(1);
    }

    // The xpath //title is evaluated once, the nodes come one at a time.
    XMQSelection *titles = xmqSelect(doc, "//title");

    XMQNode *title = NULL;
    while (xmqSelectionNext(titles, &title))
        printf("%s\n", xmqGetContent(title));

    // The selection must be freed before the document.
    xmqFreeSelection(titles);
    xmqFreeDoc(doc);
    return 0;
}
