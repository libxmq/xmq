// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Load a configuration file written in xmq and read values from it using xpaths.
// The file car.xmq is parsed into a document, then strings, integers and doubles
// are fetched with xmqGetString, xmqGetInt and xmqGetDouble. In node the wasm libxmq
// reads the real files, relative to the current directory.
import { xmqInit, xmqNewDoc, xmqParseFile, xmqDocError, xmqGetString, xmqGetInt, xmqGetDouble,
         xmqFreeDoc, XMQ_OK, XMQ_ERROR_NOT_FOUND } from "libxmq";

await xmqInit();

const file = process.argv.length > 2 ? process.argv[2] : "car.xmq";

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

// The implicit root "car" is used if the file has no root element.
if (xmqParseFile(doc, file, "car", 0) !== XMQ_OK)
{
    process.stdout.write("Parse error in " + file + "\n" + xmqDocError(doc));
    xmqFreeDoc(doc);
    process.exit(1);
}

// A getter gives { status, value }: exactly one node must match, else the status is an
// error, eg XMQ_ERROR_NOT_FOUND or XMQ_ERROR_DECODING, with the message in xmqDocError.
const model = xmqGetString(doc, "/car/model");
const numWheels = xmqGetInt(doc, "/car/num_wheels");
const weight = xmqGetDouble(doc, "/car/weight");
const history = xmqGetString(doc, "/car/history");
const color = xmqGetString(doc, "/car/color");
if (model.string === null || numWheels.int === null || weight.double === null || history.string === null ||
    (color.status !== XMQ_OK && color.status !== XMQ_ERROR_NOT_FOUND))
{
    process.stdout.write(xmqDocError(doc) ?? "");
    xmqFreeDoc(doc);
    process.exit(1);
}

console.log("model      = " + model.string);
console.log("num_wheels = " + numWheels.int);
console.log("weight     = " + weight.double.toFixed(3));
console.log("color      = " + (color.string !== null ? color.string : "(not set)"));
console.log("history    =\n" + history.string);

xmqFreeDoc(doc);
