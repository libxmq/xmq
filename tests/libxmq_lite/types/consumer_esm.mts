// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// A typescript user of libxmq as an es module in node, also @ts-expect-error misuse.
// Compiled and run by tests/libxmq_lite/test_009_types.mjs.
import { parse, print, toJson, tokens, renderHtml, renderHtmlStyle, tokenizeHtml, XMQParseError, XMQDoc,
         ParseErrorCode, type JsonValue, type PrintOptions, type ParseOptions, type JsonOptions,
         type RenderHtmlOptions, type TokenizeHtmlOptions, type HtmlColorOptions, type XMQToken,
         type XMQTokenKind } from "libxmq-lite";

const po: ParseOptions = { source: "car.xmq" };
const doc: XMQDoc = parse("car { model = Volvo nbsp = &nbsp; }", po);
const options: PrintOptions = { indent: 2, escapeNon7bit: true, compact: false };
const text: string = print(doc, options);
const value: JsonValue | undefined = toJson(doc, { onWarning: (m: string) => console.log(m) });
const j: JsonOptions = {};
const list: XMQToken[] = tokens("a = 1", { source: "a.xmq" });
const kind: XMQTokenKind = list[0].kind;
const ro: RenderHtmlOptions = { theme: "EN=#ff0000", bg: "dark", id: "x", class: "c", page: false, indent: 2 };
const html: string = renderHtml(doc, ro);
const css: string = renderHtmlStyle({ theme: "dark+C=#00ff00" });
const colors: HtmlColorOptions = { bg: "light" };
const to: TokenizeHtmlOptions = { ...colors, source: "a.xmq", id: "y" };
const colored: string = tokenizeHtml("a = 1 // c", to);

// Misuse that tsc must reject, only compiled, never called.
function misuse(): void
{
    // @ts-expect-error the indentation is a number
    print(doc, { indent: "2" });
    // @ts-expect-error print takes a document, not xmq text
    print("a = 1");
    // @ts-expect-error an XMQDoc is made by parse
    new XMQDoc();
    // @ts-expect-error the document is opaque
    doc.nodes_;
    // @ts-expect-error there is no root option
    parse("a = 1", { root: "r" });
    // @ts-expect-error toJson has no pretty option, it gives values
    toJson(doc, { pretty: true });
    // @ts-expect-error the background is auto, dark or light
    renderHtml(doc, { bg: "blue" });
    // @ts-expect-error tokenizeHtml does not pretty print
    tokenizeHtml("a = 1", { indent: 2 });
    // @ts-expect-error a token kind is one of the C token names
    const bad: XMQTokenKind = "name";
}

// A javascript caller that passes something else gets a TypeError.
let type_error = "";
try
{
    print("a = 1" as unknown as XMQDoc);
}
catch (e)
{
    if (e instanceof TypeError) type_error = e.message;
}

let code: ParseErrorCode | null = null;
let offset = -1;
try
{
    parse("a = (x)");
}
catch (e)
{
    if (e instanceof XMQParseError)
    {
        code = e.code;
        offset = e.offset;
    }
}

const ok = text === "car {\n  model = Volvo\n  nbsp  = &nbsp;\n}" && JSON.stringify(value) === JSON.stringify({ _: "car", model: "Volvo", nbsp: " " })
    && kind === "element_key" && list.length === 5 && code === ParseErrorCode.XMQ_ERROR_COMPOUND_MAY_NOT_CONTAIN && offset === 5
    && j.onWarning === undefined && html.startsWith("<pre") && css.length > 0 && colored.startsWith("<pre")
    && type_error === "libxmq: print needs a document made by parse";
console.log(ok ? "OK: esm consumer" : "ERROR: esm consumer " + JSON.stringify([text, value, list, code, offset]));
