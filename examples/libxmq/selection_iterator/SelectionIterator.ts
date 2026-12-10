// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Print the book titles with the XMQSelection iterator instead of an xmqForeach
// callback: the xpath is evaluated once, when the selection is created, and the nodes
// are then taken one at a time with xmqSelectionNext.
//
// The document is created and parsed from an xmq buffer in one call with xmqOf.
import { xmqInit, xmqOf, xmqDocError, xmqSelect, xmqSelectionNext, xmqGetContent, xmqFreeSelection,
         xmqFreeDoc, XMQ_OK } from "libxmq";
import type { XMQNode, XMQOut } from "libxmq";

await xmqInit();

const rd = xmqOf("library{ book{ title=Dune } book{} book{ title=Emma } book{ title=Ulysses } book{ title=Neuromancer }}");

const doc = rd.doc;
if (doc === null) process.exit(1);
if (rd.status !== XMQ_OK)
{
    console.error(xmqDocError(doc));
    xmqFreeDoc(doc);
    process.exit(1);
}

const titles = xmqSelect(doc, "//title"); // Evaluated here, the selection stores the result.
// The XMQNode** of C becomes an output object, xmqSelectionNext sets its value.
const title: XMQOut<XMQNode | null> = { value: null };
while (xmqSelectionNext(titles, title) && title.value !== null)
{
    console.log(xmqGetContent(title.value));
}

xmqFreeSelection(titles);
xmqFreeDoc(doc);
