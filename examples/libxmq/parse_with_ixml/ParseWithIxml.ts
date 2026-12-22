// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Parse an ixml grammar once, then use it to parse text into a document.
// The values found by the grammar are summed using xmqForeach over an xpath.
// The parse is repeated to measure how long each parse takes.
import { xmqInit, xmqNewDoc, xmqParseBufferWithType, xmqParseBufferWithIXML, xmqDocError, xmqForeach,
         xmqGetIntRel, xmqFreeDoc, XMQ_OK, XMQ_CONTINUE, XMQ_CONTENT_IXML } from "libxmq";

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

// The user data of C is any value here, an object holds the sum.
type Total = { sum: number };
const total: Total = { sum: 0 };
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

    total.sum = 0;
    // Called by xmqForeach for each node found by the xpath.
    xmqForeach(decode, "//B", (doc, node, t) =>
    {
        (t as Total).sum += xmqGetIntRel(doc, ".", node).int ?? 0;
        return XMQ_CONTINUE;
    }, total);
    xmqFreeDoc(decode);
}
const us = Number(process.hrtime.bigint() - start) / 1000;
xmqFreeDoc(ixml);

console.log("sum of a123,2,444 is " + total.sum);
console.log("each ixml parse and foreach took " + Math.trunc(us / ROUNDS) + " us");
