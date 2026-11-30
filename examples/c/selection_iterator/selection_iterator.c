/* Print the book titles with the XMQSelection iterator instead of an
   xmqForeach callback: the xpath is evaluated once, when the selection
   is created, and the nodes are then taken one at a time with
   xmqSelectionNext. No code of the caller ever runs inside libxmq, so
   a C++ wrapper can free the selection in a destructor (RAII) and a
   thrown exception cannot leak it.

   The document is created and parsed from an xmq buffer in one call
   with xmqFrom. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    XMQReturnDoc rd = xmqFrom(
        "library { "
        "book { title = Dune } "
        "book { } "
        "book { title = Emma } "
        "book { title = Ulysses } "
        "book { title = Neuromancer } }");

    if (rd.status != XMQ_OK)
    {
        fprintf(stderr, "%s\n", xmqDocError(rd.doc));
        xmqFreeDoc(rd.doc);
        exit(1);
    }

    // The xpath //title is evaluated once, the nodes come one at a time.
    XMQSelection *titles = xmqSelect(rd.doc, "//title");

    XMQNode *title = NULL;
    while (xmqSelectionNext(titles, &title))
        printf("%s\n", xmqGetContent(title));

    // The selection must be freed before the document.
    xmqFreeSelection(titles);
    xmqFreeDoc(rd.doc);
    return 0;
}
