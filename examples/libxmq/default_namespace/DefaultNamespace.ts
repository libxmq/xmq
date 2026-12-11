// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Build a document where the root element declares a default namespace
// and the children inherit it from the parent.
// Prints: car(xmlns=urn:cargo){model=escargo color=green}
import { xmqInit, xmqNewDoc, xmqNewOutputSettings, xmqSetCompact, xmqSetEscapeNewlines, xmqSetColorMode,
         xmqSetOutputFormat, xmqSetRenderFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_MONO, XMQ_CONTENT_XMQ, XMQ_RENDER_PLAIN,
         xmqAddRootElement, xmqAddKeyValue, NS_HERE, NS_PARENT } from "libxmq";
import type { XMQOut } from "libxmq";

await xmqInit();

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

// NS_HERE declares the namespace on this element.
let rn = xmqAddRootElement(doc, "car", NS_HERE("urn:cargo"));
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);
const car = rn.node;

// NS_PARENT uses the same namespace as the parent element.
rn = xmqAddKeyValue(doc, car, "model", "escargo", NS_PARENT);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddKeyValue(doc, car, "color", "green", NS_PARENT);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

const os = xmqNewOutputSettings().settings;
if (os === null) process.exit(1);
xmqSetCompact(os, true);
xmqSetEscapeNewlines(os, true);
xmqSetColorMode(os, XMQ_MONO);
xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

const out: XMQOut<string | null> = { value: null };
xmqSetupPrintMemory(os, out);
xmqPrint(doc, os);
xmqFreeOutputSettings(os);

process.stdout.write(out.value ?? "");

xmqFreeDoc(doc);
