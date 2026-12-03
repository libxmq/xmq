/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Report a syntax error in an editor: the message is the one of the xmq command line, and
// the offset is the position of the error in the text, where an editor puts a mark or the
// cursor.

import { parse, XMQParseError } from "libxmq-lite";

const text = "car {\n    model = Volvo\n    note  = ('Very ' fast)\n}\n";

try
{
    parse(text, { source: "car.xmq" });
}
catch (e)
{
    if (!(e instanceof XMQParseError)) throw e;
    console.log(e.message);
    console.log("line " + e.line + " column " + e.column + " offset " + e.offset);
    console.log("the text at the offset: " + JSON.stringify(text.substring(e.offset, e.offset + 4)));
}
