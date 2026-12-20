// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// libxmq-lite in a real browser: firefox (headless) loads
// tests/libxmq_lite/browser/test_page.html from a local http server, runs the cases and the
// example page, and posts the results back. Compared:
//   xmq      the inputs of inputs.mjs: tokens, tokenizeHtml, parse, print (also with
//            indent 2 and escapeNewlines, and compact), renderHtml and toJson, or the
//            error messages and offsets (browser/cases.js): the same results as in node,
//            which test_001 to test_013 compare with the C xmq.
//   example  examples/javascript/index.html: the colored source, the formatted xmq and
//            the json of its xmq are the ones of node, the colored parts are in color
//            elements that the style colors, the token at the cursor is shown, and a
//            syntax error shows the message of node and selects the character of the
//            error.
//   to_xmq   examples/javascript/to_xmq.html: the xmq of its xml, pretty and compact, is
//            the print of node, and xml that is not well formed shows the error of node.
// Every case is classified into OUTPUT/browser_results.txt (SAME, DIFF), the differences
// are in OUTPUT/browser/. The test fails on any DIFF and on any failure of the example.
// Without firefox the test is skipped (it says so). Firefox is $FIREFOX, default firefox in
// the PATH.
//   node tests/libxmq_lite/test_010_browser.mjs build/libxmq_lite/package OUTPUT_DIR
import { spawn, spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { xmq_inputs } from "./inputs.mjs";
import { run_xmq } from "./browser/cases.js";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "browser");
const lib = require(path.join(pkg, "cjs/index.js"));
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

// The cases.
const xmq_cases = [];
const expected = {};
for (const [name, text] of xmq_inputs())
{
    const c = { name, text, source: name.replace(/[\/]/g, "_") + ".xmq" };
    xmq_cases.push(c);
    expected[name] = run_xmq(lib, c);
}

// The server: the test page, the cases, the package, the example and the html files.
const TYPES = { ".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".json": "application/json" };
const roots = [
    ["/libxmq-lite/", pkg],
    ["/example/libxmq-lite/", pkg],
    ["/example/", path.resolve("examples/javascript")],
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
        res.end(fs.readFileSync("tests/libxmq_lite/browser/test_page.html"));
        return;
    }
    if (p === "/cases.json")
    {
        res.setHeader("content-type", TYPES[".json"]);
        res.end(JSON.stringify({ xmq: xmq_cases }));
        return;
    }
    if (p === "/cases.js")
    {
        res.setHeader("content-type", TYPES[".js"]);
        res.end(fs.readFileSync("tests/libxmq_lite/browser/cases.js"));
        return;
    }
    for (const [prefix, dir] of roots)
    {
        if (!p.startsWith(prefix)) continue;
        const f = path.resolve(dir, p.substring(prefix.length));
        if (!f.startsWith(dir + path.sep) || !fs.existsSync(f) || !fs.statSync(f).isFile()) break;
        res.setHeader("content-type", TYPES[path.extname(f)] ?? "application/octet-stream");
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
    console.log("ERROR: browser: " + got.fatal + "\n" + ff_err.split("\n").slice(-5).join("\n"));
    process.exit(1);
}

const results = [];
const counts = {};
const failures = [];
function record(name, cls)
{
    counts[cls] = (counts[cls] ?? 0) + 1;
    results.push(cls + " " + name);
    if (cls === "DIFF") failures.push(name);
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
// The example page.
const ex = got.example;
const exp = run_xmq(lib, { text: ex.xmq ?? "", source: "example.xmq" });
const example_errors = [];
for (const id of ["colored", "printed", "json", "token"])
{
    if (ex[id] === null || ex[id] === undefined) example_errors.push("#" + id + " missing");
    else if (ex[id].error) example_errors.push("#" + id + " shows an error: " + ex[id].text);
}
if (example_errors.length === 0)
{
    const doc = lib.parse(ex.xmq, { source: "example.xmq" });
    // The text of the colored html is the text of the xmq.
    const text_of = (html) => html.replace(/<[^>]*>/g, "").replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, "\"").replace(/&amp;/g, "&");
    if (ex.colored.text !== text_of(exp.tokenize_html)) example_errors.push("#colored is not the tokenizeHtml of node");
    if (ex.printed.text !== lib.print(doc, { indent: 2 })) example_errors.push("#printed is not the print of node");
    if (JSON.stringify(JSON.parse(ex.json.text)) !== exp.json) example_errors.push("#json is not the toJson of node");
    if (!/^[a-z_]+ ".*" at [0-9]+:[0-9]+$/.test(ex.token.text)) example_errors.push("#token shows no token: " + ex.token.text);
    for (const id of ["colored", "printed"])
    {
        const col = ex[id + "_colors"];
        if (col === null || col === undefined) example_errors.push("#" + id + " has no pre");
        else
        {
            for (const t of ["xmqc", "xmqen"]) if (!col.tags.includes(t)) example_errors.push("#" + id + " has no " + t + ": " + col.tags.join(" "));
            if (col.en_color !== "rgb(168, 108, 0)" && col.en_color !== "rgb(255, 140, 0)") example_errors.push("#" + id + " element name color " + col.en_color);
        }
    }
    // The error of a = (x) at offset 5.
    let msg = "";
    try { lib.parse("a = (x)", { source: "example.xmq" }); } catch (e) { msg = e.message; }
    if (ex.error.text !== msg) example_errors.push("the error message is not the one of node: " + ex.error.text);
    if (ex.error.start !== 5 || ex.error.end !== 6) example_errors.push("the error is not selected: " + ex.error.start + "-" + ex.error.end);
}

// The xml or xmq to xmq page: the xmq of its xml, pretty and compact, is the one of node,
// and xml that is not well formed shows the message of node.
const tx = got.to_xmq;
if (!tx || typeof tx.input !== "string") example_errors.push("to_xmq.html did not load");
else
{
    const doc = lib.parse(tx.input, { source: "input" });
    if (tx.pretty.error || tx.pretty.text !== lib.print(doc, { indent: 4 })) example_errors.push("to_xmq.html #xmq is not the print of node: " + tx.pretty.text);
    if (!tx.pretty.colored) example_errors.push("to_xmq.html #colored has no element name");
    if (tx.compact.error || tx.compact.text !== lib.print(doc, { indent: 4, compact: true })) example_errors.push("to_xmq.html compact is not the compact print of node: " + tx.compact.text);
    let msg = "";
    try { lib.parse("<a><b>x</c></a>", { source: "input" }); } catch (e) { msg = e.message; }
    if (!tx.bad.error || tx.bad.text !== msg) example_errors.push("to_xmq.html does not show the error of node: " + tx.bad.text);
}
fs.writeFileSync(path.join(path.dirname(output), "browser_results.txt"), results.join("\n") + "\n");

const browser = (/Firefox\/[0-9.]+/.exec(got.userAgent) ?? [got.userAgent])[0];
const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0 && example_errors.length === 0)
{
    console.log("OK: browser (" + browser + ": " + summary + ", the example pages work)");
    process.exit(0);
}
console.log("ERROR: browser (" + browser + ": " + summary + ")" +
            (failures.length > 0 ? " unexpected: " + failures.slice(0, 20).join(" ") + (failures.length > 20 ? " ..." : "") : "") +
            (example_errors.length > 0 ? "\nexample: " + example_errors.join("\n") : "") + "\nsee " + output);
process.exit(1);
