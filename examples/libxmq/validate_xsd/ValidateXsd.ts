// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Validate two documents against an xsd schema written in xmq, like
// xmq car.xmq :validate car.xsq on the command line. The first car is valid, the second
// has a year that is not a number.
import { xmqInit, xmqOf, xmqSetDocSourceName, xmqDocError, xmqCompileXsd, xmqValidate, xmqFreeXsd,
         xmqFreeDoc, XMQ_OK } from "libxmq";
import type { XMQDoc } from "libxmq";

await xmqInit();

/** Parse an xmq text, exit with the error message if it is not valid xmq. */
function parse(text: string, name: string): XMQDoc
{
    const rd = xmqOf(text);
    if (rd.doc === null) process.exit(1);
    if (rd.status !== XMQ_OK)
    {
        process.stdout.write(xmqDocError(rd.doc) ?? "cannot parse " + name + "\n");
        process.exit(1);
    }
    xmqSetDocSourceName(rd.doc, name);
    return rd.doc;
}

const schema = parse(`xs:schema(xmlns:xs = http://www.w3.org/2001/XMLSchema)
{
    xs:element(name = car)
    {
        xs:complexType {
            xs:sequence {
                xs:element(name = model
                           type = xs:string)
                xs:element(name = year
                           type = xs:integer)
            }
        }
    }
}`, "car.xsq");

// The messages of the validation are collected here instead of printed on stderr.
let messages = "";
const rx = xmqCompileXsd(schema, {
    message_callback: (user_data, message) => { messages += message; },
});
if (rx.status !== XMQ_OK || rx.xsd === null)
{
    process.stdout.write(xmqDocError(schema) ?? "cannot compile car.xsq\n");
    process.exit(1);
}
const xsd = rx.xsd;

for (const [name, text] of [["car1.xmq", "car { model = Volvo year = 1999 }"],
                            ["car2.xmq", "car { model = Saab year = old }"]])
{
    const doc = parse(text, name);
    messages = "";
    if (xmqValidate(xsd, doc) === XMQ_OK)
    {
        console.log(name + " is valid");
    }
    else
    {
        process.stdout.write(name + " is not valid:\n" + messages);
    }
    xmqFreeDoc(doc);
}

xmqFreeXsd(xsd);
xmqFreeDoc(schema);
