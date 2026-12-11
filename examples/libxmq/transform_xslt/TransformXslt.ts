// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Transform a document with an xslt 1.0 stylesheet written as xslq, with a parameter and an
// xsl:message, like xmq todos.xmq :transform --stringparam=who=Anna todos.xslq. The result
// is printed as xmq, and serialized as the xsl:output of the stylesheet asks for (html).
import { xmqInit, xmqOf, xmqSetDocSourceName, xmqDocError, xmqCompileXslt, xmqSetXsltParam, xmqTransform,
         xmqSaveXsltResult, xmqNewOutputSettings, xmqSetOutputFormat, xmqSetupDefaultColors,
         xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings, xmqFreeXslt, xmqFreeDoc, XMQ_OK,
         XMQ_CONTENT_XMQ } from "libxmq";
import type { XMQDoc, XMQOut } from "libxmq";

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

const todos = parse(`todos {
    todo(done = yes) { what = 'Buy milk' who = Anna }
    todo(done = no)  { what = 'Fix the bike' who = Bertil }
    todo(done = no)  { what = 'Call the bank' who = Anna }
}`, "todos.xmq");

const stylesheet = parse(`xsl:stylesheet(version   = 1.0
               xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:output(method = html)
    xsl:param(name = who)
    xsl:template(match = /)
    {
        xsl:message = 'Listing the todos'
        ul {
            xsl:for-each(select = '//todo[who = $who and @done = "no"]')
            {
                li {
                    xsl:value-of(select = what)
                }
            }
        }
    }
}`, "todos.xslq");

// The messages of xsl:message (and the errors) go to the callback, in pieces.
let messages = "";
const rx = xmqCompileXslt(stylesheet, {
    message_callback: (user_data, message) => { messages += message; },
});
if (rx.status !== XMQ_OK || rx.xslt === null)
{
    process.stdout.write(xmqDocError(stylesheet) ?? "cannot compile todos.xslq\n");
    process.exit(1);
}
const xslt = rx.xslt;
xmqSetXsltParam(xslt, "who", "Anna", false);

const rt = xmqTransform(xslt, todos);
if (rt.status !== XMQ_OK || rt.doc === null)
{
    process.stdout.write(xmqDocError(todos) ?? "cannot transform todos.xmq\n");
    process.exit(1);
}
const result = rt.doc;
process.stdout.write("== messages\n" + messages);

const os = xmqNewOutputSettings().settings;
if (os === null) process.exit(1);
xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
xmqSetupDefaultColors(os);
const out: XMQOut<string | null> = { value: null };
xmqSetupPrintMemory(os, out);
xmqPrint(result, os);
xmqFreeOutputSettings(os);
console.log("== as xmq\n" + out.value);

// The serialization is bytes in the encoding of xsl:output, utf-8 here.
const bytes = xmqSaveXsltResult(xslt, result, null);
console.log("== as the xsl:output asks for\n" + new TextDecoder().decode(bytes ?? new Uint8Array()));

xmqFreeDoc(result);
xmqFreeXslt(xslt);
xmqFreeDoc(stylesheet);
xmqFreeDoc(todos);
