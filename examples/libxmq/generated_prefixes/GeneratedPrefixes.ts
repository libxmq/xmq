// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Use NS_ANCESTOR with a namespace that no ancestor has declared. The namespace
// is then declared on the root element with a generated prefix, ns1, ns2...
// Prints: box(xmlns=urn:blue xmlns:ns1=urn:soft xmlns:ns2=urn:bar)
//         {ns1:flower=many ns1:power=123 ns2:soft=petal}
import { xmqInit, xmqNewDoc, xmqNewOutputSettings, xmqSetCompact, xmqSetEscapeNewlines, xmqSetColorMode,
         xmqSetOutputFormat, xmqSetRenderFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_MONO, XMQ_CONTENT_XMQ, XMQ_RENDER_PLAIN,
         xmqAddRootElement, xmqAddKeyValue, NS_HERE, NS_ANCESTOR } from "libxmq";
import type { XMQOut } from "libxmq";

await xmqInit();

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

let rn = xmqAddRootElement(doc, "box", NS_HERE("urn:blue"));
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);
const box = rn.node;

rn = xmqAddKeyValue(doc, box, "flower", "many", NS_ANCESTOR("urn:soft"));
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

// The second use of urn:soft finds the ns1 prefix declared above.
rn = xmqAddKeyValue(doc, box, "power", "123", NS_ANCESTOR("urn:soft"));
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddKeyValue(doc, box, "soft", "petal", NS_ANCESTOR("urn:bar"));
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
