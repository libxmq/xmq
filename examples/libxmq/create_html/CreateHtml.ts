// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Build an html page with a doctype, elements and an attribute, then print it as html.
// Prints: <!DOCTYPE html>
//         <html><body><a href="https://libxmq.org"></a></body></html>
import { xmqInit, xmqNewDoc, xmqNewOutputSettings, xmqSetCompact, xmqSetEscapeNewlines, xmqSetColorMode,
         xmqSetOutputFormat, xmqSetRenderFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_MONO, XMQ_CONTENT_HTML, XMQ_RENDER_PLAIN,
         xmqSetDocType, xmqAddRootElement, xmqAddElement, xmqAddElementWithAttrs, NS_NONE, NS_PARENT } from "libxmq";
import type { XMQOut } from "libxmq";

await xmqInit();

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

const status = xmqSetDocType(doc, "html");
if (status !== XMQ_OK) process.exit(1);

const html = xmqAddRootElement(doc, "html", NS_NONE);
if (html.status !== XMQ_OK || html.node === null) process.exit(1);

const body = xmqAddElement(doc, html.node, "body", NS_PARENT);
if (body.status !== XMQ_OK || body.node === null) process.exit(1);

// XMQ_ATTRS of C becomes an object with an array of name/value pairs.
const a = xmqAddElementWithAttrs(doc, body.node, "a", NS_PARENT,
                                 { array: [ { name: "href", value: "https://libxmq.org" } ] });
if (a.status !== XMQ_OK || a.node === null) process.exit(1);

const os = xmqNewOutputSettings().settings;
if (os === null) process.exit(1);
xmqSetCompact(os, true);
xmqSetEscapeNewlines(os, true);
xmqSetColorMode(os, XMQ_MONO);
xmqSetOutputFormat(os, XMQ_CONTENT_HTML);
xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);

const out: XMQOut<string | null> = { value: null };
xmqSetupPrintMemory(os, out);
xmqPrint(doc, os);
xmqFreeOutputSettings(os);

process.stdout.write(out.value ?? "");

xmqFreeDoc(doc);
