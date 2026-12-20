// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The package loads as an es module and as commonjs, the parse errors print like C, and
// parse, print, renderHtml, toJson and tokens work.
//   node tests/libxmq_lite/test_001_smoke.mjs build/libxmq_lite/package
import { createRequire } from "node:module";
import path from "node:path";

const pkg = path.resolve(process.argv[2]);
const esm = await import(path.join(pkg, "esm/index.js"));
const require = createRequire(import.meta.url);
const cjs = require(path.join(pkg, "cjs/index.js"));

let failed = 0;
function check(name, got, expected)
{
    if (got === expected) return;
    console.log("ERROR: smoke " + name + "\nexpected: " + JSON.stringify(expected) + "\n     got: " + JSON.stringify(got));
    failed++;
}

for (const [kind, lib] of [["esm", esm], ["cjs", cjs]])
{
    check(kind + " code", lib.ParseErrorCode.XMQ_ERROR_COMPOUND_MAY_NOT_CONTAIN, 11);
    check(kind + " message", lib.parseErrorToString(lib.ParseErrorCode.XMQ_ERROR_BODY_NOT_CLOSED), "body is not closed");
    // The same text as: printf "a = (x)\n" | xmq - :to-xmq
    let e = null;
    try { lib.parse("a = (x)\n", { source: "stdin" }); } catch (x) { e = x; }
    check(kind + " error", e && e.message, "stdin:1:6: error: compound may only contain quotes and entities\na = (x)\n     ^");
    check(kind + " instanceof", e instanceof Error && e instanceof lib.XMQParseError, true);
    check(kind + " position", e && (e.code + " " + e.line + ":" + e.column + " " + e.offset), "11 1:6 5");
    // The column counts code points, the offset UTF-16 code units: printf "a = '\U1f600\U1f600' (x)" | xmq - :to-xmq
    e = null;
    try { lib.tokens("a = '\u{1f600}\u{1f600}' (x)"); } catch (x) { e = x; }
    check(kind + " position after a surrogate pair", e && (e.line + ":" + e.column + " " + e.offset), "1:10 11");
    // Embedded xml: printf 'a { <b x="1">y<!--c--><i/></b> }' | xmq --xmq - :to-xmq --compact
    check(kind + " embedded xml", lib.print(lib.parse('a { <b x="1">y<!--c--><i/></b> }'), { compact: true }), "a{b(x=1){'y'/*c*/i}}");
    // A fragment that is not well formed: printf 'a { <b>x</c> }' | xmq --xmq - :to-xmq
    e = null;
    try { lib.parse("a { <b>x</c> }"); } catch (x) { e = x; }
    check(kind + " bad embedded xml", e && e.message, "-:1:5: error: error parsing xml\na { <b>x</c> }\n    ^");
    // Xml at the top is one fragment, the xml declaration is dropped and the comment
    // before the root element is kept like in C (D69).
    check(kind + " xml", lib.print(lib.parse('<?xml version="1.0"?>\n<!-- c -->\n<r><a>1</a> <a>2</a></r>\n')), "//  c \nr {\n    a = 1\n    a = 2\n}");
    // The same text as: printf "car(id=1){model=Volvo note='a b' nbsp=&nbsp;}\n" | xmq --xmq - :to-xmq
    const doc = lib.parse("car(id=1){model=Volvo note='a b' nbsp=&nbsp;}");
    check(kind + " instanceof XMQDoc", doc instanceof lib.XMQDoc, true);
    check(kind + " print", lib.print(doc), "car(id = 1)\n{\n    model = Volvo\n    note  = 'a b'\n    nbsp  = &nbsp;\n}");
    // printf "car(id=1){model=Volvo note='a b' nbsp=&nbsp;}\n" | xmq --xmq - :to-xmq --compact
    check(kind + " print compact", lib.print(doc, { compact: true }), "car(id=1){model=Volvo note='a b'nbsp=&nbsp;}");
    // Several nodes at the top, entities kept: printf "// c\na = 1 b = &x.y; 't'\n" | xmq --xmq - :to-xmq
    check(kind + " print top", lib.print(lib.parse("// c\na = 1 b = &x.y; 't'")), "// c\na = 1\nb = &x.y;\n't'");
    check(kind + " print empty", lib.print(lib.parse("")), "");
    // An empty id of a doctype is kept: printf "!DOCTYPE = 'html PUBLIC \"\" \"\"' a=1\n" | xmq --xmq - :to-xmq
    check(kind + " print doctype ids", lib.print(lib.parse("!DOCTYPE = 'html PUBLIC \"\" \"\"' a=1")), "!DOCTYPE = 'html PUBLIC \"\" \"\"'\na = 1");
    // printf "a=1\n" | xmq --xmq - :render-html --nostyle
    check(kind + " render", lib.renderHtml(lib.parse("a=1")), '<pre class="xmq xmq_auto"><xmqEK>a</xmqEK> = <xmqEKV>1</xmqEKV></pre>');
    // The same value as: printf "car(id=1){model=Volvo note='a b' nbsp=&nbsp;}\n" | xmq --xmq - :to-json
    check(kind + " json", JSON.stringify(lib.toJson(doc)), '{"_":"car","_id":"1","model":"Volvo","note":"a b","nbsp":"\u00a0"}');
    check(kind + " json year", lib.toJson(lib.parse("car { year = 1999 ok = true }")).year, 1999);
    check(kind + " tokens", JSON.stringify(lib.tokens("a=1")),
          '[{"kind":"element_key","start":0,"end":1,"line":1,"column":1},' +
          '{"kind":"equals","start":1,"end":2,"line":1,"column":2},' +
          '{"kind":"element_value_text","start":2,"end":3,"line":1,"column":3}]');
}

if (failed == 0) console.log("OK: smoke (esm and cjs)");
process.exit(failed == 0 ? 0 : 1);
