// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Load a configuration file written in xmq and read values from it using xpaths.
// The file car.xmq is parsed into a document, then strings, integers and doubles
// are fetched through a query with xmqGetString, xmqGetInt and xmqGetDouble. In node the wasm libxmq
// reads the real files, relative to the current directory.
import { xmqInit, xmqNewDoc, xmqParseFile, xmqDocError, xmqNewQuery, xmqGetString, xmqGetInt, xmqGetDouble,
         xmqQueryStatus, xmqQueryError, xmqFreeQuery, xmqFreeDoc, XMQ_OK } from "libxmq";

await xmqInit();

const file = process.argv.length > 2 ? process.argv[2] : "car.xmq";

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

// The implicit root "car" is used if the file has no root element.
if (xmqParseFile(doc, file, "car", 0) !== XMQ_OK)
{
    process.stdout.write("Parse error in " + file + "\n" + xmqDocError(doc));
    xmqFreeQuery(q);
xmqFreeDoc(doc);
    process.exit(1);
}

// The getters read through a query. A getter gives { status, value }: exactly one node must
// match, else the status is an error, eg XMQ_ERROR_NOT_FOUND or XMQ_ERROR_DECODING.
const rq = xmqNewQuery(doc, null);
if (rq.status !== XMQ_OK || rq.query === null) process.exit(1);
const q = rq.query;
const model = xmqGetString(q, "/car/model");
const numWheels = xmqGetInt(q, "/car/num_wheels");
const weight = xmqGetDouble(q, "/car/weight");
const history = xmqGetString(q, "/car/history");
// The value is null for a missing color. The query remembers the first error other than
// XMQ_ERROR_NOT_FOUND, eg two colors.
const color = xmqGetString(q, "/car/color");
if (model.string === null || numWheels.int === null || weight.double === null || history.string === null ||
    xmqQueryStatus(q) !== XMQ_OK)
{
    process.stdout.write(xmqQueryError(q) ?? "");
    xmqFreeQuery(q);
    xmqFreeQuery(q);
xmqFreeDoc(doc);
    process.exit(1);
}

console.log("model      = " + model.string);
console.log("num_wheels = " + numWheels.int);
console.log("weight     = " + weight.double.toFixed(3));
console.log("color      = " + (color.string !== null ? color.string : "(not set)"));
console.log("history    =\n" + history.string);

xmqFreeQuery(q);
xmqFreeDoc(doc);
