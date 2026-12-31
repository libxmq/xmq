// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The wrapper of xmq.h in the npm package libxmq (scripts/build_libxmq_wasm_package.sh):
//   - every function of xmq.h is wrapped, or excluded with a reason (the functions that
//     are not implemented in C are excluded as not_implemented.txt says);
//   - every kind of marshalling works: strings, buffers (string and Uint8Array), handles,
//     struct results, struct arguments (XMQNS, XMQAttrList, XMQContentMark, XMQWriter),
//     out values, callbacks (also an exception thrown by one), BigInt, kept strings,
//     memory output, xslt and xsd with their loaders and messages;
//   - the handles: a double free does nothing, a freed handle or a handle of the wrong
//     type throws, a node of a freed document throws, Symbol.dispose frees;
//   - the esm and the cjs build load and give the same answers.
// Comparing the results with the native xmq over the test suite is a test of its own.
//   node --expose-gc tests/libxmq_wasm/test_002_wrapper.mjs build/libxmq_wasm
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";

const require = createRequire(import.meta.url);
const dir = path.resolve(process.argv[2]);
const pkg = path.join(dir, "package");
const failures = [];
let checks = 0;

function check(what, ok, detail)
{
    checks++;
    if (!ok) failures.push(what + (detail !== undefined ? ": " + JSON.stringify(detail) : ""));
}

function eq(what, got, expected)
{
    check(what, got === expected, { got, expected });
}

function throws(what, f, pattern)
{
    try
    {
        f();
        check(what + " throws", false, "no exception");
    }
    catch (e)
    {
        check(what + " throws", pattern.test(String(e && e.message)), String(e && e.message));
    }
}

// Coverage: every function of xmq.h is wrapped or excluded with a reason.
function testCoverage(x)
{
    const api = JSON.parse(fs.readFileSync(path.join(dir, "api.json"), "utf8"));
    const notImplemented = fs.readFileSync("src/main/libxmq_wasm/not_implemented.txt", "utf8")
        .split("\n").filter(l => l !== "" && !l.startsWith("#"));
    const wrapped = new Set(x.XMQ_H_WRAPPED);
    const excluded = x.XMQ_H_EXCLUDED;
    for (const f of api.functions)
    {
        const w = wrapped.has(f.name);
        const e = Object.prototype.hasOwnProperty.call(excluded, f.name);
        check("coverage " + f.name + " is wrapped or excluded, not both", w !== e);
        if (w) check("coverage " + f.name + " is an exported function", typeof x[f.name] === "function");
        if (e) check("coverage " + f.name + " has a reason", typeof excluded[f.name] === "string" && excluded[f.name].length > 10);
    }
    for (const n of notImplemented) check("coverage " + n + " (not implemented) is excluded", Object.prototype.hasOwnProperty.call(excluded, n));
    return { functions: api.functions.length, wrapped: wrapped.size, excluded: Object.keys(excluded).length };
}

function print(x, doc, format, setup)
{
    const os = x.xmqNewOutputSettings().settings;
    x.xmqSetOutputFormat(os, format);
    if (setup) setup(os);
    // The colors depend on the render format and the theme, so they come after them.
    x.xmqSetupDefaultColors(os);
    const out = { value: null };
    x.xmqSetupPrintMemory(os, out);
    x.xmqPrint(doc, os);
    x.xmqFreeOutputSettings(os);
    return out.value;
}

function parse(x, text, ct)
{
    const { doc } = x.xmqNewDoc();
    if (x.xmqParseBufferWithType(doc, text, null, ct, 0) !== x.XMQ_OK) throw new Error("parse failed: " + x.xmqDocError(doc));
    return doc;
}

// The string at the xpath, read through a query of its own.
function getString(x, doc, xpath)
{
    const q = x.xmqNewQuery(doc, null).query;
    const s = x.xmqGetString(q, xpath).string;
    x.xmqFreeQuery(q);
    return s;
}

async function test(kind, x)
{
    await x.xmqInit();
    eq(kind + " initialized", x.xmqIsInitialized(), true);
    eq(kind + " version", x.xmqVersion(), fs.readFileSync("dist/VERSION", "utf8").trim());

    // Strings, struct results, error messages.
    let r = x.xmqOf("car { model = Volvo year = 1999 price = 4.5 big = 9007199254740993 }");
    eq(kind + " xmqOf status", r.rc, x.XMQ_OK);
    const doc = r.doc;
    eq(kind + " root name", x.xmqGetName(x.xmqGetRootNode(doc)), "car");
    // The getters read through a query (D150).
    const q = x.xmqNewQuery(doc, null).query;
    eq(kind + " xmqGetString", x.xmqGetString(q, "/car/model").string, "Volvo");
    eq(kind + " xmqGetInt", x.xmqGetInt(q, "/car/year").int, 1999);
    eq(kind + " xmqGetDouble", x.xmqGetDouble(q, "/car/price").double, 4.5);
    eq(kind + " xmqGetLong (bigint)", x.xmqGetLong(q, "/car/big").long, 9007199254740993n);
    eq(kind + " xmqGetString unicode", getString(x, x.xmqOf("a = 'räksmörgås ☃ 😀'").doc, "/a"), "räksmörgås ☃ 😀");
    eq(kind + " xmqGetString joined", getString(x, x.xmqOf("a { 'x' b = 1 'y' }").doc, "/a"), "xy");
    eq(kind + " xmqGetNode", x.xmqGetName(x.xmqGetNode(q, "/car/model").node), "model");
    eq(kind + " xmqGetStringRel", x.xmqGetStringRel(q, "model", x.xmqGetRootNode(doc)).string, "Volvo");
    // A failed getter gives the status, a null value, and the message in the query.
    r = x.xmqGetString(q, "/car/nothing");
    eq(kind + " xmqGetString not found", r.rc, x.XMQ_ERROR_NOT_FOUND);
    eq(kind + " xmqGetString not found value", r.string, null);
    check(kind + " xmqGetString not found message", /Could not find \/car\/nothing/.test(x.xmqQueryError(q)), x.xmqQueryError(q));
    eq(kind + " xmqQueryStatus ignores not found", x.xmqQueryStatus(q), x.XMQ_OK);
    eq(kind + " xmqGetString too many", x.xmqGetString(q, "/car/*").rc, x.XMQ_ERROR_TOO_MANY);
    r = x.xmqGetInt(q, "/car/model");
    eq(kind + " xmqGetInt decoding", r.rc, x.XMQ_ERROR_DECODING);
    eq(kind + " xmqGetInt decoding value", r.int, null);
    eq(kind + " xmqGetInt range", x.xmqGetInt(q, "/car/big").rc, x.XMQ_ERROR_BAD_RANGE);
    eq(kind + " xmqGetLong xpath", x.xmqGetLong(q, "/car/[").rc, x.XMQ_ERROR_XPATH);
    eq(kind + " xmqQueryStatus first error", x.xmqQueryStatus(q), x.XMQ_ERROR_TOO_MANY);
    eq(kind + " the document is untouched", x.xmqDocError(doc), null);
    x.xmqFreeQuery(q);
    r = x.xmqOf("car {");
    check(kind + " xmqOf error status", r.rc !== x.XMQ_OK, r.rc);
    check(kind + " xmqOf error message", /:1:5: error: body is not closed\ncar \{\n    \^\n$/.test(x.xmqDocError(r.doc)), x.xmqDocError(r.doc));
    eq(kind + " xmqDocErrno", x.xmqDocErrno(r.doc), r.rc);
    eq(kind + " xmqParseErrorToString", typeof x.xmqParseErrorToString(r.rc), "string");
    x.xmqFreeDoc(r.doc);

    // Buffers: a string and the same bytes.
    const bytes = new TextEncoder().encode("<a>ö<b>2</b></a>");
    eq(kind + " xmqDetectContentType string", x.xmqDetectContentType("<a>ö<b>2</b></a>"), x.XMQ_CONTENT_XML);
    eq(kind + " xmqDetectContentType bytes", x.xmqDetectContentType(bytes), x.XMQ_CONTENT_XML);
    let d2 = x.xmqNewDoc().doc;
    eq(kind + " xmqParseBufferWithType bytes", x.xmqParseBufferWithType(d2, bytes, null, x.XMQ_CONTENT_XML, 0), x.XMQ_OK);
    eq(kind + " xmqParseBufferWithType bytes content", getString(x, d2, "/a/b"), "2");
    const d3 = x.xmqNewDoc().doc;
    eq(kind + " xmqParseBuffer xmq bytes", x.xmqParseBuffer(d3, new TextEncoder().encode("x = 'ö'"), null, 0), x.XMQ_OK);
    eq(kind + " xmqParseBuffer implicit root", x.xmqParseBuffer(d3, "y = 1", "top", 0) === x.XMQ_OK && getString(x, d3, "/top/y"), "1");
    x.xmqFreeDoc(d3);
    eq(kind + " xmqPrint xmq", print(x, d2, x.XMQ_CONTENT_XMQ), "a {\n    'ö'\n    b = 2\n}\n");
    eq(kind + " xmqPrint json", print(x, d2, x.XMQ_CONTENT_JSON), "{\n    \"_\": \"a\",\n    \"|\": \"ö\",\n    \"b\": 2\n}\n");
    x.xmqFreeDoc(d2);

    // Building a document: XMQNS, XMQAttrList, xmqAddText (text, len), content marks.
    const b = x.xmqNewDoc().doc;
    const root = x.xmqAddRootElement(b, "root", x.NS_NONE).node;
    x.xmqAddElementWithAttrs(b, root, "e", x.NS_NONE, { array: [{ name: "a", value: "1" }, { name: "b", value: "två" }] });
    x.xmqAddKeyValue(b, root, "k", "v", x.NS_NONE);
    const e = x.xmqAddElementOut(b, root, "sum", x.NS_NONE).node;
    const mark = x.xmqContentMark(e);
    eq(kind + " xmqAddText", x.xmqAddText(b, e, "1"), x.XMQ_OK);
    eq(kind + " xmqWrapContent", x.xmqWrapContent(b, e, mark, "sum"), x.XMQ_OK);
    x.xmqAddText(b, e, "+2€");
    eq(kind + " xmqWrapContentOut", x.xmqGetName(x.xmqWrapContentOut(b, e, mark, "sum").node), "sum");
    eq(kind + " xmqSetAttribute", x.xmqSetAttribute(b, root, "id", "x", x.NS_NONE), x.XMQ_OK);
    eq(kind + " xmqSetAttributeOut", x.xmqGetAttrValue(x.xmqSetAttributeOut(b, root, "id2", "y", x.NS_NONE).attr), "y");
    eq(kind + " xmqAddKeyValueOut", x.xmqGetName(x.xmqAddKeyValueOut(b, root, "k2", "v2", x.NS_NONE).node), "k2");
    eq(kind + " xmqHasAttribute", x.xmqHasAttribute(root, "id"), true);
    eq(kind + " built document", print(x, b, x.XMQ_CONTENT_XMQ),
       "root(id  = x\n     id2 = y)\n{\n    e(a = 1\n      b = två)\n    k = v\n    sum {\n        sum {\n            sum = 1\n            '+2€'\n        }\n    }\n    k2 = v2\n}\n");
    x.xmqFreeDoc(b);

    // Navigation, attributes and node identity through the pointer.
    const p = parse(x, "r { a(x=1 y=2) b c }", x.XMQ_CONTENT_XMQ);
    const r0 = x.xmqGetRootNode(p);
    const a = x.xmqFirstChild(r0);
    eq(kind + " first child", x.xmqGetName(a), "a");
    eq(kind + " next sibling", x.xmqGetName(x.xmqNextSibling(a)), "b");
    eq(kind + " last child", x.xmqGetName(x.xmqLastChild(r0)), "c");
    eq(kind + " parent is the same node", x.xmqGetParent(a).pointer, r0.pointer);
    const names = [];
    for (let at = x.xmqFirstAttr(a); at !== null; at = x.xmqNextAttr(at)) names.push(x.xmqGetAttrName(at) + "=" + x.xmqGetAttrValue(at));
    eq(kind + " attributes", names.join(" "), "x=1 y=2");
    eq(kind + " xmqGetAttrOwner", x.xmqGetAttrOwner(x.xmqGetAttr(a, "y")).pointer, a.pointer);
    eq(kind + " node type", x.xmqGetNodeType(a), x.XMQ_NODE_ELEMENT);

    // Selections and out values.
    const rsel = x.xmqSelect(p, "/r/*");
    eq(kind + " xmqSelect status", rsel.rc, x.XMQ_OK);
    const sel = rsel.selection;
    eq(kind + " xmqSelectionCount", x.xmqSelectionCount(sel), 3);
    eq(kind + " xmqSelectionAt", x.xmqGetName(x.xmqSelectionAt(sel, 2)), "c");
    const out = { value: null };
    const seen = [];
    while (x.xmqSelectionNext(sel, out)) seen.push(x.xmqGetName(out.value));
    eq(kind + " xmqSelectionNext", seen.join(" "), "a b c");
    eq(kind + " xmqSelectionNext end", out.value, null);
    x.xmqFreeSelection(sel);
    x.xmqFreeSelection(sel);
    const rbad = x.xmqSelect(p, "/r/[");
    eq(kind + " xmqSelect bad status", rbad.rc, x.XMQ_ERROR_XPATH);
    const bad = rbad.selection;
    eq(kind + " xmqSelectionStatus", x.xmqSelectionStatus(bad), x.XMQ_ERROR_XPATH);
    eq(kind + " xmqSelectionError", typeof x.xmqSelectionError(bad), "string");
    x.xmqFreeSelection(bad);


    // Writers: the text comes in chunks. Only the xmq printer uses the writer, the xml, html
    // and json printers write only to memory (doc/TODO.md).
    {
        const os = x.xmqNewOutputSettings().settings;
        x.xmqSetupDefaultColors(os);
        x.xmqSetOutputFormat(os, x.XMQ_CONTENT_XMQ);
        const state = { chunks: [] };
        x.xmqSetWriterContent(os, { writer_state: state, write: (s, text) => { s.chunks.push(text); return true; } });
        x.xmqPrint(p, os);
        eq(kind + " xmqSetWriterContent", state.chunks.join(""), print(x, p, x.XMQ_CONTENT_XMQ));
        check(kind + " xmqSetWriterContent chunks", state.chunks.length > 1, state.chunks.length);
        x.xmqSetWriterContent(os, { write: () => { throw new Error("from the writer"); } });
        throws(kind + " writer exception", () => x.xmqPrint(p, os), /from the writer/);
        x.xmqFreeOutputSettings(os);
    }

    // Kept strings: the theme and the html settings are stored by C, not copied.
    {
        const html = print(x, p, x.XMQ_CONTENT_XMQ, os =>
        {
            x.xmqSetRenderFormat(os, x.XMQ_RENDER_HTML);
            x.xmqRenderHtmlSettings(os, "myid", "myclass");
            x.xmqSetRenderTheme(os, "lightbg");
            // Strings allocated after this would reuse freed memory, if the kept ones were freed.
            for (let i = 0; i < 100; i++) x.xmqCompactQuote("garbage " + i);
        });
        check(kind + " xmqRenderHtmlSettings kept", html.includes("myid") && html.includes("myclass"), html.slice(0, 300));
    }

    // char * results that the wrapper frees, and char ** out values.
    eq(kind + " xmqCompactQuote", x.xmqCompactQuote("John Doe"), "'John Doe'");
    {
        const grammar = parse(x, "S = 'a'+.", x.XMQ_CONTENT_IXML);
        const tree = x.xmqOf("ixml { rule(name = S) { alt { literal(string = a) } } }").doc;
        const err = { value: "unset" };
        const text = x.xmqIXMLFromDoc(tree, err);
        check(kind + " xmqIXMLFromDoc", typeof text === "string" && /S\s*[=:]\s*["']a["']/.test(text), text);
        eq(kind + " xmqIXMLFromDoc no error", err.value, null);
        x.xmqFreeDoc(tree);
        const notGrammar = { value: null };
        eq(kind + " xmqIXMLFromDoc of a non grammar", x.xmqIXMLFromDoc(p, notGrammar), null);
        eq(kind + " xmqIXMLFromDoc error", typeof notGrammar.value, "string");
        const id = x.xmqNewDoc().doc;
        eq(kind + " xmqParseBufferWithIXML", x.xmqParseBufferWithIXML(id, "aaa", grammar, 0), x.XMQ_OK);
        eq(kind + " ixml result", print(x, id, x.XMQ_CONTENT_XMQ), "S = aaa\n");
        const cd = x.xmqNewDoc().doc;
        x.xmqParseBufferWithIXML(cd, "aa", grammar, x.XMQ_FLAG_IXML_COMPLETE);
        const completions = x.xmqTakeIXMLCompletions(cd);
        check(kind + " xmqTakeIXMLCompletions", typeof completions === "string" && completions.includes("end"), completions);
        x.xmqFreeDoc(cd);
        x.xmqFreeDoc(id);
        x.xmqFreeDoc(grammar);
    }

    // Tokenizing with a parse state that uses the output settings.
    {
        const os = x.xmqNewOutputSettings().settings;
        x.xmqSetRenderFormat(os, x.XMQ_RENDER_HTML);
        x.xmqSetupDefaultColors(os);
        const out = { value: null };
        x.xmqSetupPrintMemory(os, out);
        const cb = x.xmqNewParseCallbacks().callbacks;
        x.xmqSetupParseCallbacksColorizeTokens(cb, x.XMQ_RENDER_HTML);
        const state = x.xmqNewParseState(cb, os).state;
        eq(kind + " xmqTokenizeBuffer", x.xmqTokenizeBuffer(state, "a = 'b'"), true);
        check(kind + " tokenized html", typeof out.value === "string" && out.value.includes("xmqEK"), out.value);
        x.xmqFreeParseState(state);
        x.xmqFreeParseCallbacks(cb);
        x.xmqFreeOutputSettings(os);
    }

    // xslt: a loader for xsl:import, messages, parameters, the result as bytes.
    {
        const style = parse(x, `<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:import href="imported.xsl"/>
  <xsl:output method="text"/>
  <xsl:param name="p" select="'none'"/>
  <xsl:template match="/"><xsl:message>hello</xsl:message><xsl:value-of select="$p"/>:<xsl:call-template name="t"/></xsl:template>
</xsl:stylesheet>`, x.XMQ_CONTENT_XML);
        const loaded = [];
        const messages = [];
        const settings = {
            loader: (ud, uri) => { loaded.push(ud + uri); return parse(x, `<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"><xsl:template name="t">imported</xsl:template></xsl:stylesheet>`, x.XMQ_CONTENT_XML); },
            loader_user_data: "L:",
            message_callback: (ud, m) => messages.push(ud + m),
            message_user_data: "M:",
        };
        const rx = x.xmqCompileXslt(style, settings);
        eq(kind + " xmqCompileXslt", rx.rc, x.XMQ_OK);
        check(kind + " xslt loader", loaded.length === 1 && loaded[0].startsWith("L:") && loaded[0].endsWith("imported.xsl"), loaded);
        x.xmqSetXsltParam(rx.xslt, "p", "it's \"quoted\"", false);
        const tr = x.xmqTransform(rx.xslt, p);
        eq(kind + " xmqTransform", tr.rc, x.XMQ_OK);
        // libxslt gives the message and the newline after it in two calls.
        check(kind + " xsl:message", messages.join("") === "M:helloM:\n", messages);
        const len = { value: -1 };
        const saved = x.xmqSaveXsltResult(rx.xslt, tr.doc, len);
        eq(kind + " xmqSaveXsltResult", new TextDecoder().decode(saved), "it's \"quoted\":imported");
        eq(kind + " xmqSaveXsltResult len", len.value, saved.length);
        x.xmqFreeDoc(tr.doc);
        x.xmqFreeXslt(rx.xslt);
        x.xmqFreeDoc(style);
        const broken = parse(x, `<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"><xsl:template/></xsl:stylesheet>`, x.XMQ_CONTENT_XML);
        const rb = x.xmqCompileXslt(broken, { message_callback: () => { } });
        eq(kind + " xmqCompileXslt error", rb.rc, x.XMQ_ERROR_XSLT_COMPILE);
        eq(kind + " xmqCompileXslt error no handle", rb.xslt, null);
        x.xmqFreeDoc(broken);
    }

    // xslt 3.0: the results of xsl:result-document.
    {
        const style = parse(x, `<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output omit-xml-declaration="yes"/>
  <xsl:template match="/"><main/><xsl:result-document href="a.xml"><a>å</a></xsl:result-document>
    <xsl:result-document href="b/c.txt" method="text" encoding="iso-8859-1">å</xsl:result-document></xsl:template>
</xsl:stylesheet>`, x.XMQ_CONTENT_XML);
        const got = [];
        let kept = null, answer;
        const rx = x.xmqCompileXslt(style, {
            result_callback: (ud, uri, result, text) =>
            {
                kept = result;
                got.push(ud + uri + " " + getString(x, result, "/a") + " " + [...text].join(","));
                return answer;
            },
            result_user_data: "R:",
        });
        eq(kind + " xmqCompileXslt 3.0", rx.rc, x.XMQ_OK);
        eq(kind + " xmqSetXsltOutputDir", x.xmqSetXsltOutputDir(rx.xslt, "https://a.b/out"), x.XMQ_OK);
        const tr = x.xmqTransform(rx.xslt, p);
        eq(kind + " xmqTransform 3.0", tr.rc, x.XMQ_OK);
        eq(kind + " result callback", got.join(" | "),
           "R:https://a.b/out/a.xml å 60,97,62,195,165,60,47,97,62 | R:https://a.b/out/b/c.txt null 229");
        eq(kind + " result is freed", kept.alive, false);
        eq(kind + " principal result", new TextDecoder().decode(x.xmqSaveXsltResult(rx.xslt, tr.doc, null)), "<main/>");
        x.xmqFreeDoc(tr.doc);
        answer = false;
        eq(kind + " result callback fails", x.xmqTransform(rx.xslt, p).rc, x.XMQ_ERROR_XSLT_TRANSFORM);
        x.xmqFreeXslt(rx.xslt);
        x.xmqFreeDoc(style);
    }

    // A document as a parameter, the start with a template or a mode, and the codes of the errors.
    {
        const style = parse(x, `<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output omit-xml-declaration="yes"/><xsl:param name="d"/><xsl:template match="/" mode="m"><m/></xsl:template>
  <xsl:template name="t"><r><xsl:value-of select="$d//i"/></r></xsl:template></xsl:stylesheet>`, x.XMQ_CONTENT_XML);
        const other = parse(x, "<o><i>1</i></o>", x.XMQ_CONTENT_XML);
        const xslt = x.xmqCompileXslt(style, { message_callback: () => {} }).xslt;
        eq(kind + " xmqSetXsltParamDoc", x.xmqSetXsltParamDoc(xslt, "d", other), x.XMQ_OK);
        for (const [t, m, expected] of [["t", null, "<r>1</r>"], [null, "m", "<m/>"]])
        {
            eq(kind + " xmqSetXsltStart", x.xmqSetXsltStart(xslt, t, m), x.XMQ_OK);
            const tr = x.xmqTransform(xslt, p);
            eq(kind + " start " + expected, new TextDecoder().decode(x.xmqSaveXsltResult(xslt, tr.doc, null)), expected);
            x.xmqFreeDoc(tr.doc);
        }
        eq(kind + " no code", x.xmqXsltErrorCode(p), null);
        x.xmqSetXsltStart(xslt, "nope", null);
        eq(kind + " no template", x.xmqTransform(xslt, p).rc, x.XMQ_ERROR_XSLT_TRANSFORM);
        eq(kind + " xmqXsltErrorCode", x.xmqXsltErrorCode(p), "XTDE0040");
        x.xmqFreeXslt(xslt);
        x.xmqFreeDoc(other);
        x.xmqFreeDoc(style);
    }

    // xslt 3.0: the packages of xsl:use-package, parsed from xmq and json, stay owned by the caller.
    {
        const style = parse(x, `<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform" xmlns:g="urn:g" exclude-result-prefixes="g">
  <xsl:output omit-xml-declaration="yes"/><xsl:use-package name="urn:g" package-version="1.*"/>
  <xsl:template match="/"><r><xsl:value-of select="g:hi()"/></r></xsl:template>
</xsl:stylesheet>`, x.XMQ_CONTENT_XML);
        const one = parse(x, "xsl:package(name=urn:g package-version=1.0 version=3.0 xmlns:xsl=http://www.w3.org/1999/XSL/Transform xmlns:g=urn:g)"
                          + "{xsl:function(name=g:hi visibility=public){xsl:sequence(select=\"'one'\")}}", x.XMQ_CONTENT_XMQ);
        const two = parse(x, JSON.stringify({ "_": "xsl:package", "_name": "urn:g", "_package-version": "1.1", "_version": "3.0",
                                              "_xmlns:xsl": "http://www.w3.org/1999/XSL/Transform", "_xmlns:g": "urn:g",
                                              "xsl:function": { "_name": "g:hi", "_visibility": "public", "xsl:sequence": { "_select": "'two'" } } }),
                          x.XMQ_CONTENT_JSON);
        const rx = x.xmqCompileXslt(style, { packages: [one, two] });
        eq(kind + " xmqCompileXslt packages", rx.rc, x.XMQ_OK);
        eq(kind + " packages stay", one.alive && two.alive, true);
        x.xmqFreeDoc(one);
        x.xmqFreeDoc(two);
        const tr = x.xmqTransform(rx.xslt, p);
        eq(kind + " package result", new TextDecoder().decode(x.xmqSaveXsltResult(rx.xslt, tr.doc, null)), "<r>two</r>");
        x.xmqFreeDoc(tr.doc);
        x.xmqFreeXslt(rx.xslt);
        x.xmqFreeDoc(style);
    }

    // Permissions: a stylesheet reads no files without them, and the compiled stylesheet has a copy.
    {
        const file = new URL("test_002_wrapper.mjs", import.meta.url).pathname;
        const style = parse(x, `<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output omit-xml-declaration="yes"/><xsl:template match="/"><r><xsl:value-of select="unparsed-text-available('${file}')"/></r></xsl:template></xsl:stylesheet>`, x.XMQ_CONTENT_XML);
        const permissions = x.xmqNewPermissions().permissions;
        eq(kind + " xmqPermitReading", x.xmqPermitReading(permissions, file.slice(0, file.lastIndexOf("/"))), x.XMQ_OK);
        eq(kind + " xmqPermitReading empty", x.xmqPermitReading(permissions, ""), x.XMQ_ERROR_BAD_VALUE);
        const refused = x.xmqCompileXslt(style, null), permitted = x.xmqCompileXslt(style, { permissions });
        x.xmqFreePermissions(permissions);
        for (const [c, expected] of [[refused, "<r>false</r>"], [permitted, "<r>true</r>"]])
        {
            const tr = x.xmqTransform(c.xslt, p);
            eq(kind + " permissions " + expected, new TextDecoder().decode(x.xmqSaveXsltResult(c.xslt, tr.doc, null)), expected);
            x.xmqFreeDoc(tr.doc);
            x.xmqFreeXslt(c.xslt);
        }
        x.xmqFreeDoc(style);
    }

    // XPath 3.1: the settings, the items of the sequence and the document made from it.
    {
        const xp = x.xmqNewXPath3().xp;
        const other = parse(x, "<o>x</o>", x.XMQ_CONTENT_XML);
        eq(kind + " xmqSetXPath3Param", x.xmqSetXPath3Param(xp, "n", "it's", false), x.XMQ_OK);
        eq(kind + " xmqSetXPath3Param bad", x.xmqSetXPath3Param(xp, "a b", "1", false), x.XMQ_ERROR_BAD_VALUE);
        eq(kind + " xmqSetXPath3ParamDoc", x.xmqSetXPath3ParamDoc(xp, "d", other), x.XMQ_OK);
        eq(kind + " xmqAddXPath3Namespace", x.xmqAddXPath3Namespace(xp, "u", "urn:u"), x.XMQ_OK);
        eq(kind + " xmqSetXPath3BaseUri", x.xmqSetXPath3BaseUri(xp, null), x.XMQ_OK);
        const rs = x.xmqSelect3(p, "/r/*[1], $n, 9007199254740993, 1.5, true(), map{'k':1}, $d/o, abs#1", xp);
        eq(kind + " xmqSelect3", rs.rc, x.XMQ_OK);
        const seq = rs.sequence;
        // The sequence can be used without the settings.
        x.xmqFreeXPath3(xp);
        const kinds = [];
        for (let i = 0; i < x.xmqSequenceCount(seq); i++) kinds.push(x.xmqSequenceKind(seq, i));
        eq(kind + " xmqSequenceKind", kinds.join(" "), [x.XMQ_ITEM_NODE, x.XMQ_ITEM_ATOMIC, x.XMQ_ITEM_ATOMIC, x.XMQ_ITEM_ATOMIC, x.XMQ_ITEM_ATOMIC,
                                                        x.XMQ_ITEM_MAP, x.XMQ_ITEM_NODE, x.XMQ_ITEM_FUNCTION].join(" "));
        eq(kind + " xmqSequenceType", x.xmqSequenceType(seq, 2), "xs:integer");
        eq(kind + " xmqSequenceNode", x.xmqGetName(x.xmqSequenceNode(seq, 0)), "a");
        eq(kind + " xmqSequenceNode map", x.xmqGetName(x.xmqSequenceNode(seq, 5)), "_");
        eq(kind + " xmqSequenceString", x.xmqSequenceString(seq, 1), "it's");
        eq(kind + " xmqSequenceString map", x.xmqSequenceString(seq, 5), null);
        eq(kind + " xmqSequenceLong", x.xmqSequenceLong(seq, 2).long, 9007199254740993n);
        eq(kind + " xmqSequenceLong decoding", x.xmqSequenceLong(seq, 3).rc, x.XMQ_ERROR_DECODING);
        eq(kind + " xmqSequenceDouble", x.xmqSequenceDouble(seq, 3).double, 1.5);
        eq(kind + " xmqSequenceBool", x.xmqSequenceBool(seq, 4).bool, true);
        const rd = x.xmqSequenceToDoc(seq);
        eq(kind + " xmqSequenceToDoc function", rd.rc, x.XMQ_ERROR_XPATH);
        eq(kind + " xmqSequenceErrorCode", x.xmqSequenceErrorCode(seq), "SENR0001");
        // It uses the documents of the parameters.
        x.xmqFreeDoc(other);
        let thrown = false;
        try { x.xmqSequenceCount(seq); } catch (e) { thrown = true; }
        check(kind + " a sequence with a freed document throws", thrown);
        x.xmqFreeSequence(seq);

        const s2 = x.xmqSelect3(p, "count(//*), 2", null).sequence;
        const d2 = x.xmqSequenceToDoc(s2);
        x.xmqFreeSequence(s2);
        eq(kind + " xmqSequenceToDoc", d2.rc, x.XMQ_OK);
        x.xmqFreeDoc(d2.doc);
        const bad = x.xmqSelect3(p, "1 +", null);
        eq(kind + " xmqSelect3 bad status", bad.rc, x.XMQ_ERROR_XPATH);
        eq(kind + " xmqSelect3 bad code", x.xmqSequenceErrorCode(bad.sequence), "XPST0003");
        eq(kind + " xmqSelect3 bad message", x.xmqSequenceError(bad.sequence).startsWith("XPath error : XPST0003 "), true);
        x.xmqFreeSequence(bad.sequence);
    }

    // xsd: validation messages through the settings and through xmqSetXsdMessageCallback.
    {
        const schema = parse(x, `<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="r" type="xs:int"/></xs:schema>`, x.XMQ_CONTENT_XML);
        const messages = [];
        const rs = x.xmqCompileXsd(schema, { message_callback: (ud, m, w) => messages.push([ud, w]), message_user_data: 7 });
        eq(kind + " xmqCompileXsd", rs.rc, x.XMQ_OK);
        const good = x.xmqOf("r = 12").doc;
        const wrong = x.xmqOf("r = twelve").doc;
        eq(kind + " xmqValidate valid", x.xmqValidate(rs.xsd, good), x.XMQ_OK);
        eq(kind + " xmqValidate invalid", x.xmqValidate(rs.xsd, wrong), x.XMQ_ERROR_XSD_INVALID);
        check(kind + " xsd message", messages.length > 0 && messages[0][0] === 7 && messages[0][1] === false, messages);
        const other = [];
        x.xmqSetXsdMessageCallback(rs.xsd, (ud, m) => other.push(ud + m), ">");
        x.xmqValidate(rs.xsd, wrong);
        check(kind + " xmqSetXsdMessageCallback", other.length > 0 && other[0].startsWith(">") && other[0].includes("twelve"), other);
        x.xmqFreeXsd(rs.xsd);
        x.xmqFreeDoc(good);
        x.xmqFreeDoc(wrong);
        x.xmqFreeDoc(schema);
    }

    // A line for logging.
    {
        const lc = x.xmqNewLineConfig().lc;
        // The final newline is there in C too, although the doc says no newlines (doc/TODO.md).
        eq(kind + " xmqLineDoc", x.xmqLineDoc(lc, x.xmqOf("a { b = 1 }").doc), "a{b=1}");
        x.xmqFreeLineConfig(lc);
    }

    // The edits that were declared only before: entities, prefixes and printing to a file.
    {
        const compact = (os) => { x.xmqSetCompact(os, true); x.xmqSetFinalNewline(os, false); };
        const e = parse(x, "r { a = &x; b = ('1' &x; '2') c(t = &x;) }", x.XMQ_CONTENT_XMQ);
        eq(kind + " xmqReplaceEntity count", x.xmqReplaceEntity(e, "x", "Q"), 3);
        eq(kind + " xmqReplaceEntity", print(x, e, x.XMQ_CONTENT_XMQ, compact), "r{a=Q b=1Q2 c(t=Q)}");
        const part = parse(x, "p = part", x.XMQ_CONTENT_XMQ);
        const w = parse(x, "r { &w; &w; }", x.XMQ_CONTENT_XMQ);
        eq(kind + " xmqReplaceEntityWithNode count", x.xmqReplaceEntityWithNode(w, "w", part, x.xmqGetRootNode(part)), 2);
        eq(kind + " xmqReplaceEntityWithNode", print(x, w, x.XMQ_CONTENT_XMQ, compact), "r{p=part p=part}");
        const ns = parse(x, "a(xmlns:p=urn:p xmlns:q=urn:q){p:b=1 q:c=2}", x.XMQ_CONTENT_XMQ);
        const root = x.xmqGetRootNode(ns);
        const r1 = x.xmqChangePrefix(ns, root, "urn:p", "p", "q");
        eq(kind + " xmqChangePrefix counter", r1.rc + " " + r1.string, x.XMQ_OK + " q1");
        const r2 = x.xmqChangePrefix(ns, root, "urn:nope", "p", "q");
        eq(kind + " xmqChangePrefix not found", r2.rc + " " + r2.string, x.XMQ_ERROR_NAMESPACE_NOT_FOUND + " null");
        eq(kind + " xmqChangePrefix", print(x, ns, x.XMQ_CONTENT_XMQ, compact), "a(xmlns:q1=urn:p xmlns:q=urn:q){q1:b=1 q:c=2}");
        const file = path.join(dir, "test_002_print_" + kind + ".xml");
        const os = x.xmqNewOutputSettings().settings;
        x.xmqSetOutputFormat(os, x.XMQ_CONTENT_XML);
        compact(os);
        x.xmqSetupPrintFile(os, file);
        x.xmqPrint(ns, os);
        eq(kind + " xmqSetupPrintFile", fs.readFileSync(file, "utf8"),
           '<a xmlns:q1="urn:p" xmlns:q="urn:q"><q1:b>1</q1:b><q:c>2</q:c></a>\n');
        x.xmqSetAddDecl(os, true);
        x.xmqPrint(ns, os);
        x.xmqFreeOutputSettings(os);
        eq(kind + " xmqSetAddDecl", fs.readFileSync(file, "utf8"),
           '<?xml version="1.0" encoding="utf-8"?>\n<a xmlns:q1="urn:p" xmlns:q="urn:q"><q1:b>1</q1:b><q:c>2</q:c></a>\n');
        fs.rmSync(file);
        for (const d of [e, part, w, ns]) x.xmqFreeDoc(d);
    }

    // Handles: wrong types, freed handles, double free, dispose.
    throws(kind + " wrong handle type", () => x.xmqGetName(p), /node is not a XMQNode/);
    throws(kind + " a string as handle", () => x.xmqGetRootNode("doc"), /doq is not a XMQDoc/);
    const node = x.xmqGetRootNode(p);
    x.xmqFreeDoc(p);
    x.xmqFreeDoc(p);
    eq(kind + " freed handle is not alive", p.alive, false);
    eq(kind + " node of a freed doc is not alive", node.alive, false);
    throws(kind + " freed doc", () => x.xmqGetRootNode(p), /doq is a freed XMQDoc/);
    throws(kind + " node of a freed doc", () => x.xmqGetName(node), /node \(its XMQDoc\) is a freed XMQDoc/);
    x.xmqFreeDoc(null);
    if (Symbol.dispose)
    {
        const dd = x.xmqOf("a").doc;
        dd[Symbol.dispose]();
        eq(kind + " Symbol.dispose", dd.alive, false);
    }
    x.xmqFreeDoc(doc);

    // The finalization registry frees what was not freed: unfreed documents of 2000
    // elements, 200 a round. Without the finalizer the rss grows by about 64 MB a round.
    if (typeof globalThis.gc === "function")
    {
        const big = "r { " + Array.from({ length: 2000 }, (_, i) => "e" + i + " = 'value " + i + "'").join(" ") + " }";
        const rss = [];
        for (let round = 0; round < 5; round++)
        {
            for (let i = 0; i < 200; i++) x.xmqGetRootNode(x.xmqOf(big).doc);
            for (let j = 0; j < 2; j++)
            {
                globalThis.gc();
                await new Promise(res => setTimeout(res, 20));
            }
            rss.push(process.memoryUsage().rss);
        }
        const growth = (rss[4] - rss[1]) / 1e6;
        check(kind + " the finalizer frees unfreed documents", growth < 40, "rss grew " + growth.toFixed(0) + " MB in 3 rounds");
    }
}

const esm = await import(path.join(pkg, "esm", "index.js"));
const cjs = require(path.join(pkg, "cjs", "index.js"));

// Before xmqInit every function throws.
throws("before xmqInit", () => esm.xmqOf("a"), /call await xmqInit\(\)/);

const coverage = testCoverage(esm);
await test("esm", esm);
await test("cjs", cjs);

if (failures.length === 0)
{
    console.log("OK: wasm wrapper (" + coverage.functions + " functions of xmq.h: " + coverage.wrapped + " wrapped, " +
                coverage.excluded + " excluded; " + checks + " checks, esm and cjs)");
    process.exit(0);
}
console.log("ERROR: wasm wrapper, " + failures.length + " of " + checks + " checks failed:\n  " + failures.join("\n  "));
process.exit(1);
