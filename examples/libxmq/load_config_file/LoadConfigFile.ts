// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Load a configuration file written in xmq and read values from it using xpaths.
// The file car.xmq is parsed into a document, then strings, integers and doubles
// are fetched with xmqGetString, xmqGetInt and xmqGetDouble. In node the wasm libxmq
// reads the real files, relative to the current directory.
import { xmqInit, xmqNewDoc, xmqParseFile, xmqDocError, xmqGetString, xmqGetInt, xmqGetDouble,
         xmqFreeDoc, XMQ_OK } from "libxmq";

await xmqInit();

const file = process.argv.length > 2 ? process.argv[2] : "car.xmq";

const rd = xmqNewDoc();
if (rd.status !== XMQ_OK || rd.doc === null) process.exit(1);
const doc = rd.doc;

// The implicit root "car" is used if the file has no root element.
const ok = xmqParseFile(doc, file, "car", 0);
if (!ok)
{
    process.stdout.write("Parse error in " + file + "\n" + xmqDocError(doc));
    xmqFreeDoc(doc);
    process.exit(1);
}

const model = xmqGetString(doc, "/car/model");
const numWheels = xmqGetInt(doc, "/car/num_wheels");
const weight = xmqGetDouble(doc, "/car/weight");
const history = xmqGetString(doc, "/car/history");
// A missing value returns null.
const color = xmqGetString(doc, "/car/color");

console.log("model      = " + model);
console.log("num_wheels = " + numWheels);
console.log("weight     = " + weight.toFixed(3));
console.log("color      = " + (color !== null ? color : "(not set)"));
console.log("history    =\n" + history);

xmqFreeDoc(doc);
