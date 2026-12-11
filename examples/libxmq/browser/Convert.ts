// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The script of index.html: convert the text of a textarea as you type, from xml, json,
// yaml or xmq (detected) to the format of a select. The page loads the package through
// its importmap, the wasm is downloaded by xmqInit.
import { xmqInit, xmqNewDoc, xmqSetDocSourceName, xmqParseBufferWithType, xmqDocError, xmqNewOutputSettings,
         xmqSetOutputFormat, xmqSetupDefaultColors, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_CONTENT_DETECT, XMQ_CONTENT_XMQ, XMQ_CONTENT_XML, XMQ_CONTENT_JSON,
         XMQ_CONTENT_YAML } from "libxmq";
import type { XMQContentType, XMQOut } from "libxmq";

const FORMATS: Record<string, XMQContentType> = {
    xmq: XMQ_CONTENT_XMQ,
    xml: XMQ_CONTENT_XML,
    json: XMQ_CONTENT_JSON,
    yaml: XMQ_CONTENT_YAML,
};

const input = document.getElementById("input") as HTMLTextAreaElement;
const format = document.getElementById("format") as HTMLSelectElement;
const output = document.getElementById("output") as HTMLPreElement;

/** Parse the input and print it in the chosen format, or show the error message. */
function convert(): void
{
    const rd = xmqNewDoc();
    if (rd.status !== XMQ_OK || rd.doc === null) return;
    const doc = rd.doc;
    xmqSetDocSourceName(doc, "input");
    if (xmqParseBufferWithType(doc, input.value, null, XMQ_CONTENT_DETECT, 0) !== XMQ_OK)
    {
        output.textContent = xmqDocError(doc) ?? "cannot parse the input";
        xmqFreeDoc(doc);
        return;
    }
    const os = xmqNewOutputSettings().settings;
    if (os === null) return;
    xmqSetOutputFormat(os, FORMATS[format.value]);
    xmqSetupDefaultColors(os);
    const out: XMQOut<string | null> = { value: null };
    xmqSetupPrintMemory(os, out);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    xmqFreeDoc(doc);
    output.textContent = out.value ?? "";
}

await xmqInit();
input.addEventListener("input", convert);
format.addEventListener("change", convert);
convert();
