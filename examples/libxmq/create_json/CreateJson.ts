// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Build a document and print it as json. The attribute S marks a value as a json
// string and the attribute A marks an element as a json array. The key _ is an
// anonymous value, used for the members of an array.
// Prints: {"_":"request","id":"123","names":["samuel","isildur"]}
import { xmqInit, xmqNewDoc, xmqNewOutputSettings, xmqSetCompact, xmqSetEscapeNewlines, xmqSetColorMode,
         xmqSetOutputFormat, xmqSetRenderFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_MONO, XMQ_CONTENT_JSON, XMQ_RENDER_PLAIN,
         xmqAddRootElement, xmqAddKeyValue, xmqAddKeyValueWithAttrs, xmqAddElementWithAttrs, NS_NONE } from "libxmq";
import type { XMQOut } from "libxmq";

await xmqInit();

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

let rn = xmqAddRootElement(doc, "request", NS_NONE);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);
const request = rn.node;

// Without S the value 123 would be printed as a json number.
rn = xmqAddKeyValueWithAttrs(doc, request, "id", "123", NS_NONE, { array: [ { name: "S", value: "" } ] });
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

const names = xmqAddElementWithAttrs(doc, request, "names", NS_NONE, { array: [ { name: "A", value: "" } ] });
if (names.status !== XMQ_OK || names.node === null) process.exit(1);

rn = xmqAddKeyValue(doc, names.node, "_", "samuel", NS_NONE);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

rn = xmqAddKeyValue(doc, names.node, "_", "isildur", NS_NONE);
if (rn.status !== XMQ_OK || rn.node === null) process.exit(1);

const os = xmqNewOutputSettings().settings;
if (os === null) process.exit(1);
xmqSetCompact(os, true);
xmqSetEscapeNewlines(os, true);
xmqSetColorMode(os, XMQ_MONO);
xmqSetOutputFormat(os, XMQ_CONTENT_JSON);
xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

const out: XMQOut<string | null> = { value: null };
xmqSetupPrintMemory(os, out);
xmqPrint(doc, os);
xmqFreeOutputSettings(os);

process.stdout.write(out.value ?? "");

xmqFreeDoc(doc);
