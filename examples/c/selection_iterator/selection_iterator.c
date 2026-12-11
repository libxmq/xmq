/* Print the book titles with the XMQSelection iterator instead of an
   xmqForeach callback: the xpath is evaluated once, when the selection
   is created, and the nodes are then taken one at a time with
   xmqSelectionNext. No code of the caller ever runs inside libxmq, so
   a C++ wrapper can free the selection in a destructor (RAII) and a
   thrown exception cannot leak it.

   The document is created and parsed from an xmq buffer in one call
   with xmqOf. Every call that can fail returns a status and gives its
   result through an out-parameter, the free functions accept NULL, so
   one cleanup block at the end is enough. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    XMQDoc *doc = NULL;
    XMQSelection *titles = NULL;
    int rc;

    rc = xmqOf("library{ book{ title=Dune } book{} book{ title=Emma } book{ title=Ulysses } book{ title=Neuromancer }}", &doc);
    if (rc != XMQ_OK)
    {
        // The doc is set also on a parse error, it carries the message.
        fprintf(stderr, "%s\n", xmqDocError(doc));
        goto cleanup;
    }

    rc = xmqSelect(doc, "//title", &titles); // Evaluated here, selection stores result.
    if (rc != XMQ_OK)
    {
        fprintf(stderr, "%s\n", xmqSelectionError(titles));
        goto cleanup;
    }

    XMQNode *title = NULL;
    while (xmqSelectionNext(titles, &title))
    {
        printf("%s\n", xmqGetContent(title));
    }

cleanup:
    xmqFreeSelection(titles);
    xmqFreeDoc(doc);
    return rc == XMQ_OK ? 0 : 1;
}
