// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Build a document that mixes namespaces with prefixes. The prefix is given
// inside {} in NS_HERE, eg NS_HERE("{krf}urn:kraftwerk"), and NS_NONE puts
// an element in no namespace at all.
// Prints: krf:robot(xmlns:krf=urn:kraftwerk){krf:who='we are'krf:the=robots
//         c:car(xmlns:c=urn:cargo){c:model=escargo}box(xmlns=''){color=blue}}
import { xmqInit, xmqNewDoc, xmqNewOutputSettings, xmqSetCompact, xmqSetEscapeNewlines, xmqSetColorMode,
         xmqSetOutputFormat, xmqSetRenderFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_MONO, XMQ_CONTENT_XMQ, XMQ_RENDER_PLAIN,
         xmqAddRootElement, xmqAddElement, xmqAddKeyValue, NS_HERE, NS_PARENT, NS_NONE } from "libxmq";
import type { XMQOut } from "libxmq";

await xmqInit();

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

let rn = xmqAddRootElement(doc, "robot", NS_HERE("{krf}urn:kraftwerk"));
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);
const robot = rn.node;

rn = xmqAddKeyValue(doc, robot, "who", "we are", NS_PARENT);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddKeyValue(doc, robot, "the", "robots", NS_PARENT);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddElement(doc, robot, "car", NS_HERE("{c}urn:cargo"));
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddKeyValue(doc, rn.node, "model", "escargo", NS_PARENT);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddElement(doc, robot, "box", NS_NONE);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddKeyValue(doc, rn.node, "color", "blue", NS_PARENT);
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
