// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Parse json and print the same document as xmq, compact xmq, xml and yaml, like
// xmq order.json :to-xmq, :to-xmq --compact, :to-xml and :to-yaml on the command line.
import { xmqInit, xmqNewDoc, xmqSetDocSourceName, xmqParseBufferWithType, xmqDocError, xmqNewOutputSettings,
         xmqSetOutputFormat, xmqSetCompact, xmqSetupDefaultColors, xmqSetupPrintMemory, xmqPrint,
         xmqFreeOutputSettings, xmqFreeDoc, XMQ_OK, XMQ_CONTENT_JSON, XMQ_CONTENT_XMQ, XMQ_CONTENT_XML,
         XMQ_CONTENT_YAML } from "libxmq";
import type { XMQContentType, XMQDoc, XMQOut } from "libxmq";

await xmqInit();

const json = '{ "id": 17, "customer": "Anna", "items": [ { "name": "pen", "count": 2 }, { "name": "ink", "count": 1 } ] }';

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;
xmqSetDocSourceName(doc, "order.json");

if (xmqParseBufferWithType(doc, json, null, XMQ_CONTENT_JSON, 0) !== XMQ_OK)
{
    process.stdout.write(xmqDocError(doc) ?? "cannot parse order.json\n");
    xmqFreeDoc(doc);
    process.exit(1);
}

/** Print the document in a format into a string. */
function print(doc: XMQDoc, format: XMQContentType, compact: boolean): string
{
    const os = xmqNewOutputSettings().settings;
    if (os === null) process.exit(1);
    xmqSetOutputFormat(os, format);
    xmqSetCompact(os, compact);
    xmqSetupDefaultColors(os);
    const out: XMQOut<string | null> = { value: null };
    xmqSetupPrintMemory(os, out);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    return out.value ?? "";
}

console.log("== xmq\n" + print(doc, XMQ_CONTENT_XMQ, false));
console.log("== compact xmq\n" + print(doc, XMQ_CONTENT_XMQ, true));
console.log("== xml\n" + print(doc, XMQ_CONTENT_XML, false));
console.log("== yaml\n" + print(doc, XMQ_CONTENT_YAML, false));

xmqFreeDoc(doc);
