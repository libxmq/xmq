// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// libxmq for javascript in a real browser: firefox (headless) loads
// tests/libxmq_js/browser/test_page.html from a local http server, runs the cases with the
// DOM of the browser and posts the results back. The other tests use the DOM of xmldom,
// this one the DOM that the library is made for. Compared:
//   xmq      the inputs of inputs.mjs: parse (with the DOMParser of the browser for the
//            embedded xml), print, print with indent 2 and escapeNewlines, toJson, or the
//            error message: the same as libxmq for javascript in node with xmldom, which
//            test_003 to test_008 compare with the C xmq. With several roots both use the
//            implicit root root: "root". A document with a doctype is then printed with
//            its entities expanded (expandEntities, compared with C by test_014), also
//            for a few cases of expansions (expand_*).
//   html     every tracked .html and .htm file (also the copied libxml2 suite), loaded
//            by the browser in an iframe without scripts: print(the document) against
//            xmq --html FILE to-xmq. The html parser of the browser (html5) builds another
//            DOM than the one of libxml2 that C uses (eg tbody, an empty head, the text
//            after </body> moved into body), so HTML_DIFF is reported, not failed
//            (decision: the DOM is printed as it is). HTML_ERROR, print throws, fails.
//   example  examples/javascript/index.html: the printed xmq, json and xml of its xmq
//            are the ones of node, the printed xmq is colored (renderHtml, its parts in
//            color elements that the style colors), the page prints itself, no errors.
// Every case is classified into OUTPUT/browser_results.txt (SAME, DIFF, HTML_SAME,
// HTML_DIFF, HTML_ERROR), the differences are in OUTPUT/browser/. The test fails on a DIFF that is not
// listed in tests/libxmq_js/browser_expected_differences.txt (name|reason), on HTML_ERROR
// and on any failure of the example. Without firefox the test is skipped (it says so). Firefox is
// $FIREFOX, default firefox in the PATH.
//   node tests/libxmq_js/test_010_browser.mjs build/libxmq_js/package OUTPUT_DIR
import { execFileSync, spawn, spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { xmq_inputs } from "./inputs.mjs";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "browser");
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));
const xmldom = require("@xmldom/xmldom");
const dom = new xmldom.DOMImplementation();
const TIMEOUT = 300000;

const firefox = process.env.FIREFOX || (() =>
{
    const r = spawnSync("sh", ["-c", "command -v firefox"], { encoding: "utf8" });
    return r.status === 0 ? r.stdout.trim() : null;
})();
if (firefox === null)
{
    console.log("OK: browser (skipped, firefox not found)");
    process.exit(0);
}

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });

// The xml parser for embedded xml in node, like test_005_print.
function xml_parser()
{
    return new xmldom.DOMParser({
        onError: (level, msg) =>
        {
            if (level === "warning") return;
            if (/entity not found/.test(msg)) return;
            throw new Error(msg);
        },
    });
}

/** The node results of an xmq case, as the browser page computes them. */
function node_xmq(text, source, root)
{
    const r = {};
    let doc;
    try
    {
        doc = lib.parse(text, { dom, source, xmlParser: xml_parser(), root: root ? "root" : undefined });
    }
    catch (e)
    {
        r.error = e instanceof lib.XMQParseError ? e.message : e instanceof lib.XMQDomError ? "XMQDomError" : "EXCEPTION " + e;
        return r;
    }
    r.print = lib.print(doc);
    r.print_indent_2 = lib.print(doc, { indent: 2, escapeNewlines: true });
    r.json = JSON.stringify(lib.toJson(doc));
    if (text.includes("!DOCTYPE"))
    {
        let warnings = "";
        try
        {
            lib.expandEntities(doc, { onWarning: m => { warnings += m; } });
            r.expanded = warnings + lib.print(doc);
        }
        catch (e)
        {
            if (!(e instanceof lib.XmlParseError)) throw e;
            r.expanded = warnings + "xmq: " + e.message;
        }
    }
    return r;
}

// The cases.
const xmq_cases = [];
const expected = {};
for (const [name, text] of xmq_inputs())
{
    const source = name.replace(/[\/]/g, "_") + ".xmq";
    let r = node_xmq(text, source, false);
    let root = false;
    if (r.error === "XMQDomError")
    {
        root = true;
        r = node_xmq(text, source, true);
    }
    xmq_cases.push({ name, text, source, root });
    expected[name] = r;
}
// Entities to expand in the DOM of the browser (expandEntities), compared with node.
const expand_cases = [
    "!DOCTYPE = '''r [<!ENTITY a \"x<b>y &c;</b>z\"> <!ENTITY c \"C\">]'''\nr(t = ( 'q ' &c; )) { &a; v = &c; &nbsp; }\n",
    "!DOCTYPE = '''r [<!ENTITY a \"<q:x/><y/>\">]'''\nr(xmlns:q = urn:q xmlns = urn:d) { a(xmlns:q = urn:other) { &a; } &a; }\n",
    "!DOCTYPE = '''r [<!ENTITY a \"<b xmlns='rel'><p:c/></b>\">]'''\nr { &a; }\n",
    "!DOCTYPE = '''r [<!ATTLIST b n NMTOKENS #IMPLIED> <!ENTITY a \"<b n='  x   y '/>\"> <!ENTITY s \" &#9;s \">]'''\nr { &a; b(n = ( &s; ' t ' )) }\n",
    "!DOCTYPE = '''r [<!ENTITY a \"x&b;\"> <!ENTITY b \"y&a;\">]'''\nr { &a; }\n",
];
for (let k = 0; k < expand_cases.length; k++)
{
    const name = "expand_" + k;
    xmq_cases.push({ name, text: expand_cases[k], source: name + ".xmq", root: false });
    expected[name] = node_xmq(expand_cases[k], name + ".xmq", false);
}
const html_files = execFileSync("git", ["ls-files", "*.html", "*.htm"], { encoding: "utf8" }).split("\n").filter(f => f !== "");

const expected_diffs = new Set();
const ed_file = "tests/libxmq_js/browser_expected_differences.txt";
if (fs.existsSync(ed_file))
{
    for (const l of fs.readFileSync(ed_file, "utf8").split("\n"))
    {
        if (l === "" || l.startsWith("#")) continue;
        expected_diffs.add(l.split("|")[0]);
    }
}

// The server: the test page, the cases, the package, the example and the html files.
const TYPES = { ".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".json": "application/json" };
const roots = [
    ["/libxmq/", pkg],
    ["/example/libxmq/", pkg],
    ["/example/", path.resolve("examples/javascript")],
    ["/file/", path.resolve(".")],
];
let result_resolve;
const result = new Promise(r => { result_resolve = r; });
const server = http.createServer((req, res) =>
{
    const p = decodeURIComponent(new URL(req.url, "http://localhost").pathname);
    if (req.method === "POST" && p === "/result")
    {
        let body = "";
        req.setEncoding("utf8");
        req.on("data", d => { body += d; });
        req.on("end", () => { res.end("ok"); result_resolve(body); });
        return;
    }
    if (p === "/" || p === "/test.html")
    {
        res.setHeader("content-type", TYPES[".html"]);
        res.end(fs.readFileSync("tests/libxmq_js/browser/test_page.html"));
        return;
    }
    if (p === "/cases.json")
    {
        res.setHeader("content-type", TYPES[".json"]);
        res.end(JSON.stringify({ xmq: xmq_cases, html: html_files }));
        return;
    }
    for (const [prefix, dir] of roots)
    {
        if (!p.startsWith(prefix)) continue;
        const f = path.resolve(dir, p.substring(prefix.length));
        if (!f.startsWith(dir + path.sep) || !fs.existsSync(f) || !fs.statSync(f).isFile()) break;
        // The html files of the tests: the browser detects their encoding, like a page.
        const type = prefix === "/file/" ? "text/html" : TYPES[path.extname(f)] ?? "application/octet-stream";
        res.setHeader("content-type", type);
        res.end(fs.readFileSync(f));
        return;
    }
    res.statusCode = 404;
    res.end("not found");
});
await new Promise(r => server.listen(0, "127.0.0.1", r));
const url = "http://127.0.0.1:" + server.address().port + "/test.html";

const profile = path.join(output, "profile");
fs.mkdirSync(profile, { recursive: true });
const ff = spawn(firefox, ["--headless", "--no-remote", "--profile", profile, url], { stdio: ["ignore", "ignore", "pipe"], detached: true });
let ff_err = "";
ff.stderr.on("data", d => { ff_err += d; });
const timer = setTimeout(() => result_resolve(JSON.stringify({ fatal: "timeout after " + TIMEOUT / 1000 + " s" })), TIMEOUT);
const got = JSON.parse(await result);
clearTimeout(timer);
try { process.kill(-ff.pid, "SIGKILL"); } catch (e) { /* already gone */ }
server.close();
fs.rmSync(profile, { recursive: true, force: true });

if (got.fatal !== undefined)
{
    console.log("ERR: browser: " + got.fatal + "\n" + ff_err.split("\n").slice(-5).join("\n"));
    process.exit(1);
}

const results = [];
const counts = {};
const failures = [];
function record(name, cls)
{
    counts[cls] = (counts[cls] ?? 0) + 1;
    results.push(cls + " " + name);
    if ((cls === "DIFF" && !expected_diffs.has(name)) || cls === "HTML_ERROR") failures.push(name);
}
const file_of = (name) => path.join(output, name.replace(/[\/]/g, "_"));

for (const c of xmq_cases)
{
    const a = JSON.stringify(expected[c.name], null, 1), b = JSON.stringify(got.xmq[c.name], null, 1);
    if (a === b) record(c.name, "SAME");
    else
    {
        record(c.name, "DIFF");
        fs.writeFileSync(file_of(c.name) + ".node", a + "\n");
        fs.writeFileSync(file_of(c.name) + ".browser", b + "\n");
    }
}
for (const f of html_files)
{
    const c = spawnSync(xmq, ["--html", f, "to-xmq"], { encoding: "utf8" });
    const r = got.html[f];
    const js = r.error !== undefined ? r.error : r.print === "" ? "" : r.print + "\n";
    const cls = r.error !== undefined ? "HTML_ERROR" : c.status === 0 && js === c.stdout ? "HTML_SAME" : "HTML_DIFF";
    record(f, cls);
    if (cls !== "HTML_SAME")
    {
        fs.writeFileSync(file_of(f) + ".c", c.status === 0 ? c.stdout : "C FAILED\n" + c.stderr);
        fs.writeFileSync(file_of(f) + ".browser", js);
    }
}

// The example page.
const ex = got.example;
const exp = node_xmq(ex.xmq ?? "", "example.xmq", false);
const example_errors = [];
for (const id of ["printed", "xml", "json", "page"])
{
    if (ex[id] === null || ex[id] === undefined) example_errors.push("#" + id + " missing");
    else if (ex[id].error) example_errors.push("#" + id + " shows an error: " + ex[id].text);
}
if (example_errors.length === 0)
{
    if (ex.printed.text !== lib.print(lib.parse(ex.xmq, { dom, xmlParser: xml_parser() }), { indent: 2 })) example_errors.push("#printed is not the print of node");
    if (JSON.stringify(JSON.parse(ex.json.text)) !== exp.json) example_errors.push("#json is not the toJson of node");
    // The printed xmq has its parts in color elements, and the style colors the element
    // name (the light or dark color of xmq, the browser decides).
    const col = ex.colored;
    if (col === null || col === undefined) example_errors.push("#printed has no pre");
    else
    {
        for (const t of ["xmqc", "xmqek", "xmqekv", "xmqen"]) if (!col.tags.includes(t)) example_errors.push("#printed has no " + t + ": " + col.tags.join(" "));
        if (col.en_color !== "rgb(168, 108, 0)" && col.en_color !== "rgb(255, 140, 0)") example_errors.push("#printed element name color " + col.en_color);
    }
    if (!ex.xml.text.includes("<car id=\"1\">")) example_errors.push("#xml has no <car id=\"1\">: " + ex.xml.text.substring(0, 60));
    if (!/^!DOCTYPE = html\n[^]*\nhtml\(lang = en\)\n\{/.test(ex.page.text)) example_errors.push("#page does not print the page: " + ex.page.text.substring(0, 60));
}
fs.writeFileSync(path.join(output, "example_page.xmq"), ex.page ? ex.page.text + "\n" : "");
fs.writeFileSync(path.join(path.dirname(output), "browser_results.txt"), results.join("\n") + "\n");

const browser = (/Firefox\/[0-9.]+/.exec(got.userAgent) ?? [got.userAgent])[0];
const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0 && example_errors.length === 0)
{
    console.log("OK: browser (" + browser + ": " + summary + ", the example page works)");
    process.exit(0);
}
console.log("ERR: browser (" + browser + ": " + summary + ")" +
            (failures.length > 0 ? " unexpected: " + failures.slice(0, 20).join(" ") + (failures.length > 20 ? " ..." : "") : "") +
            (example_errors.length > 0 ? "\nexample: " + example_errors.join("\n") : "") + "\nsee " + output);
process.exit(1);
