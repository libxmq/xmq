// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Build a small document from scratch and print it as compact xmq.
// Prints: greeting{hello=world}
import { xmqInit, xmqNewDoc, xmqAddRootElement, xmqAddKeyValue, xmqNewOutputSettings, xmqSetCompact,
         xmqSetOutputFormat, xmqSetRenderFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, NS_NONE, NS_PARENT, XMQ_OK, XMQ_CONTENT_XMQ, XMQ_RENDER_PLAIN } from "libxmq";

await xmqInit();

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK) process.exit(1);
const doc = rd.doc;

let rn = xmqAddRootElement(doc, "greeting", NS_NONE);
if (rn.status !== XMQ_OK) process.exit(1);
const greeting = rn.node;

rn = xmqAddKeyValue(doc, greeting, "hello", "world", NS_PARENT);
if (rn.status !== XMQ_OK) process.exit(1);

const os = xmqNewOutputSettings();
xmqSetCompact(os, true);
xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

// The start and stop of C become one output object: xmqPrint sets its value to the text.
const out = { value: null };
xmqSetupPrintMemory(os, out);
xmqPrint(doc, os);
xmqFreeOutputSettings(os);

process.stdout.write(out.value);

xmqFreeDoc(doc);
