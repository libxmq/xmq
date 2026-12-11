// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Declare an extra namespace on an element with xmqAddNamespace, then use it
// for a child with NS_ANCESTOR, which finds the prefix declared on an ancestor.
// Prints: flower(xmlns=urn:power xmlns:s=urn:soft){s:petals=many}
import { xmqInit, xmqNewDoc, xmqNewOutputSettings, xmqSetCompact, xmqSetEscapeNewlines, xmqSetColorMode,
         xmqSetOutputFormat, xmqSetRenderFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_MONO, XMQ_CONTENT_XMQ, XMQ_RENDER_PLAIN,
         xmqAddRootElement, xmqAddNamespace, xmqAddKeyValue, NS_HERE, NS_ANCESTOR } from "libxmq";
import type { XMQOut } from "libxmq";

await xmqInit();

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

let rn = xmqAddRootElement(doc, "flower", NS_HERE("urn:power"));
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);
const flower = rn.node;

const rc = xmqAddNamespace(doc, flower, NS_HERE("{s}urn:soft"));
if (rc !== XMQ_OK) process.exit(1);

rn = xmqAddKeyValue(doc, flower, "petals", "many", NS_ANCESTOR("urn:soft"));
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
