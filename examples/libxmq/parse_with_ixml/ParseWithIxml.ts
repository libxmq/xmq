// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Parse an ixml grammar once, then use it to parse text into a document.
// The values found by the grammar are summed by selecting them with an xpath and reading each
// one with a query.
// The parse is repeated to measure how long each parse takes.
import { xmqInit, xmqNewDoc, xmqParseBufferWithType, xmqParseBufferWithIXML, xmqDocError, xmqSelect,
         xmqSelectionNext, xmqFreeSelection, xmqNewQuery, xmqGetIntRel, xmqFreeQuery, xmqFreeDoc, XMQ_OK,
         XMQ_CONTENT_IXML } from "libxmq";
import type { XMQDoc, XMQNode, XMQOut } from "libxmq";

const ROUNDS = 10000;

await xmqInit();

// The grammar: skip an a, then a comma separated list of numbers B.
let rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const ixml = rd.doc;

if (xmqParseBufferWithType(ixml, "decode = -'a', B++-','. B=[N]+.", null, XMQ_CONTENT_IXML, 0) !== XMQ_OK)
{
    process.stdout.write("Grammar error\n" + xmqDocError(ixml));
    process.exit(1);
}

const start = process.hrtime.bigint();

// The sum of the integers of the nodes that match the xpath.
function sumValues(doc: XMQDoc, xpath: string): number
{
    let sum = 0;
    const q = xmqNewQuery(doc, null).query;
    const sel = xmqSelect(doc, xpath).selection;
    const node: XMQOut<XMQNode | null> = { value: null };
    if (q !== null && sel !== null)
    {
        while (xmqSelectionNext(sel, node) && node.value !== null)
        {
            sum += xmqGetIntRel(q, ".", node.value).int ?? 0;
        }
    }
    xmqFreeSelection(sel);
    xmqFreeQuery(q);
    return sum;
}

let sum = 0;
for (let i = 0; i < ROUNDS; ++i)
{
    rd = xmqNewDoc();
    if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
    const decode = rd.doc;

    if (xmqParseBufferWithIXML(decode, "a123,2,444", ixml, 0) !== XMQ_OK)
    {
        process.stdout.write("Parse error\n" + xmqDocError(decode));
        process.exit(1);
    }

    sum = sumValues(decode, "//B");
    xmqFreeDoc(decode);
}
const us = Number(process.hrtime.bigint() - start) / 1000;
xmqFreeDoc(ixml);

console.log("sum of a123,2,444 is " + sum);
console.log("each ixml parse and sum took " + Math.trunc(us / ROUNDS) + " us");
