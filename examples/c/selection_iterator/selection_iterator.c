/* Print the book titles with the XMQSelection iterator instead of an
   xmqForeach callback: the xpath is evaluated once, when the selection
   is created, and the nodes are then taken one at a time with
   xmqSelectionNext. No code of the caller ever runs inside libxmq, so
   a C++ wrapper can free the selection in a destructor (RAII) and a
   thrown exception cannot leak it.

   The document is created and parsed from an xmq buffer in one call
   with xmqOf. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    XMQReturnDoc rd = xmqOf("library{ book{ title=Dune } book{} book{ title=Emma } book{ title=Ulysses } book{ title=Neuromancer }}");

    if (rd.status != XMQ_OK)
    {
        fprintf(stderr, "%s\n", xmqDocError(rd.doc));
        xmqFreeDoc(rd.doc);
        exit(1);
    }

    XMQSelection *titles = xmqSelect(rd.doc, "//title"); // Evaluated here, selection stores result.
    XMQNode *title = NULL;
    while (xmqSelectionNext(titles, &title))
    {
        printf("%s\n", xmqGetContent(title));
    }

    xmqFreeSelection(titles);
    xmqFreeDoc(rd.doc);
    return 0;
}
