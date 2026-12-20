// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The wasm libxmq (the npm package) against the C libxmq, byte for byte. The same cases run
// through xmq.h in a native driver (tests/libxmq_wasm/driver.c, compiled with dist/xmq.c,
// the C code that the wasm is built from) and through the package in tests/libxmq_wasm/
// driver.js, see driver.c for what a case does. The cases:
//   read      every xmq, htmq, xml, html, json and yaml file of the repository (git ls-files,
//             with the libxml2 suite), printed in all 8 output forms
//   tokenize  every xmq and htmq file, colored as html
//   ixml      the grammar and input of every tests/ixml_*.test, and every input of the
//             grammar library (library/*/test-*/*.inp) with its cleanup transform
//   xslt      every name.xsl with name.xml of the libxslt suite and tests/xml_diff/xslt, run
//             in (a copy of) its directory, with the parameters of libxslt's runtest
//   xsd       the schema and instance pairs of the libxml2 schema suite and the
//             tests/xsd_*.test cases
// In these the drivers read the files themselves and parse buffers, and the xslt and xsd
// loaders are callbacks that read the files the same way. The same again through the file
// functions of xmq.h and the default loaders, that in node read and write the real files
// (D72): readfile (every 10th read case, and a missing file), tokenizefile (every 10th),
// xsltfile and xsdfile (all). After the native run and after the es module run the files
// in the xslt directories, with what xsl:document wrote, must be the same.
// All cases run in node through the es module build; every 10th case also through the
// commonjs build, and every 25th that does not use files in firefox (headless, skipped
// without firefox) with the files fetched from a local server. Each run is classified per case into
// OUTPUT/results.txt: SAME, DIFF, or EXPECTED (a difference listed with its reason in
// tests/libxmq_wasm/expected_differences.txt); the outputs of a difference are in
// OUTPUT/diff/. The test fails on a DIFF, and on an expected difference that is gone.
// FIREFOX is the firefox to use, FIREFOX=none skips it.
// Not compared: what only the command line does (select, replace-entity and the other
// editing commands, the xmq markers that cmd_transform replaces after a transform with an
// internal function, render-terminal and render-tex), the ixml flags (all parses, trace,
// completions).
//   node tests/libxmq_wasm/test_003_compare.mjs build/libxmq_wasm OUTPUT_DIR
import { spawn, spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import http from "node:http";
import path from "node:path";
import { runCase } from "./driver.js";

const require = createRequire(import.meta.url);
const ROOT = process.cwd();
const build = path.resolve(process.argv[2]);
const pkg = path.join(build, "package");
const OUT = path.resolve(process.argv[3]);
const CC = process.env.CC || "gcc";

fs.rmSync(OUT, { recursive: true, force: true });
fs.mkdirSync(path.join(OUT, "diff"), { recursive: true });

////////////////////////////////////////////////////////////////////////////////////////
// The native driver, compiled when dist/xmq.c, dist/xmq.h or driver.c changed.

const driver = path.join(build, "native", "driver");
const sources = ["dist/xmq.c", "dist/xmq.h", "tests/libxmq_wasm/driver.c"];
if (!fs.existsSync(driver) || sources.some(s => fs.statSync(s).mtimeMs > fs.statSync(driver).mtimeMs))
{
    fs.mkdirSync(path.dirname(driver), { recursive: true });
    const r = spawnSync(CC, ["-O2", "-g", "-Idist", "-o", driver, "dist/xmq.c", "tests/libxmq_wasm/driver.c", "-lm", "-lpthread"], { stdio: "inherit" });
    if (r.status !== 0)
    {
        console.log("ERROR: compare: cannot compile the native driver");
        process.exit(1);
    }
}

////////////////////////////////////////////////////////////////////////////////////////
// The cases.

const cases = [];
const YAML = 10, DETECT = 1, IXML = 7;

const tracked = spawnSync("git", ["ls-files"], { encoding: "utf8", maxBuffer: 1 << 28 }).stdout
    .split("\n").filter(f => f !== "" && !/^(3rdparty|fuzz|build)\//.test(f) && fs.existsSync(f));
for (const f of tracked)
{
    const ext = path.extname(f).toLowerCase();
    if ([".xmq", ".htmq", ".xml", ".html", ".htm", ".json"].includes(ext)) cases.push(["read", String(DETECT), "0", f]);
    if (ext === ".yaml" || ext === ".yml") cases.push(["read", String(YAML), "0", f]);
}
for (const f of tracked)
{
    const ext = path.extname(f).toLowerCase();
    if (ext === ".xmq" || ext === ".htmq") cases.push(["tokenize", f]);
}

// The inputs (the first section START or INPUT) of the format, backforth, json, yaml
// and error tests, read and tokenized.
fs.mkdirSync(path.join(OUT, "inline"), { recursive: true });
const SECTION = /^(START|INPUT|OUTPUT|COMPACT|XMQ|JSON|FIRST|SECOND|ERROR|IGNORE|END|ARGS|CMDS|C|XXX)$/;
for (const t of fs.readdirSync("tests").filter(n => /^(format|backforth|json|parse_json|yaml|error)_.*\.test$/.test(n)).sort())
{
    const lines = fs.readFileSync(path.join("tests", t), "utf8").split("\n");
    const s = lines.findIndex(l => l === "START" || l === "INPUT");
    if (s < 0) continue;
    let e = s + 1;
    while (e < lines.length && !SECTION.test(lines[e])) e++;
    const file = path.join(OUT, "inline", t.replace(/\.test$/, ".input"));
    fs.writeFileSync(file, lines.slice(s + 1, e).join("\n") + "\n");
    cases.push(["read", String(t.startsWith("yaml_") ? YAML : DETECT), "0", file]);
    cases.push(["tokenize", file]);
}

// ixml: the sections START (the grammar) and INPUT of the tests.
fs.mkdirSync(path.join(OUT, "ixml"), { recursive: true });
for (const t of fs.readdirSync("tests").filter(n => /^ixml_.*\.test$/.test(n)).sort())
{
    const lines = fs.readFileSync(path.join("tests", t), "utf8").split("\n");
    const s = lines.indexOf("START"), i = lines.indexOf("INPUT"), o = lines.indexOf("OUTPUT");
    if (s < 0 || i < s || o < i) continue;
    const name = path.join(OUT, "ixml", t.replace(/\.test$/, ""));
    fs.writeFileSync(name + ".ixml", lines.slice(s + 1, i).join("\n") + "\n");
    fs.writeFileSync(name + ".inp", lines.slice(i + 1, o).join("\n"));
    cases.push(["ixml", name + ".ixml", name + ".inp"]);
}
for (const cat of fs.readdirSync("library").sort())
{
    const dir = path.join("library", cat);
    if (!fs.statSync(dir).isDirectory()) continue;
    for (const td of fs.readdirSync(dir).filter(n => n.startsWith("test-")).sort())
    {
        const name = td.substring(5);
        const grammar = path.join(dir, name + ".ixml");
        if (!fs.existsSync(grammar)) continue;
        const xslq = path.join(dir, name + ".xslq");
        for (const inp of fs.readdirSync(path.join(dir, td)).filter(n => n.endsWith(".inp")).sort())
        {
            cases.push(["ixml", grammar, path.join(dir, td, inp), fs.existsSync(xslq) ? xslq : ""]);
        }
    }
}

// xslt: run in a fresh copy of the directory, since xsl:document writes files.
const XSLT_RUN = path.join(OUT, "xslt");
const xsltDirs = [];
for (const d of ["REC2", "REC", "general", "encoding", "documents", "numbers", "keys", "namespaces", "extensions", "reports"])
{
    if (fs.existsSync(path.join("tests/libxslt/tests", d))) xsltDirs.push(path.join("tests/libxslt/tests", d));
}
xsltDirs.push("tests/xml_diff/xslt");
function copyXsltDirs()
{
    fs.rmSync(XSLT_RUN, { recursive: true, force: true });
    for (const d of xsltDirs) fs.cpSync(d, path.join(XSLT_RUN, d.replace(/\//g, "_")), { recursive: true });
}
for (const d of xsltDirs)
{
    for (const x of fs.readdirSync(d).filter(n => n.endsWith(".xsl")).sort())
    {
        const b = x.slice(0, -4);
        if (fs.existsSync(path.join(d, b + ".xml"))) cases.push(["xslt", path.join(XSLT_RUN, d.replace(/\//g, "_")), b + ".xsl", b + ".xml"]);
    }
}

// xsd: paired like schemasTest of libxml2's runtest, run from tests/libxml2.
const SCHEMAS = "tests/libxml2/test/schemas";
if (fs.existsSync(SCHEMAS))
{
    const files = fs.readdirSync(SCHEMAS).sort();
    for (const x of files.filter(n => /_.*\.xsd$/.test(n)))
    {
        const b = x.slice(0, -4);
        let p = b.replace(/_.$/, "");
        p = p.replace(/_.$/, "");
        for (const i of files.filter(n => n.startsWith(p + "_") && /_.\.xml$/.test(n)))
        {
            cases.push(["xsd", path.resolve("tests/libxml2"), "./test/schemas/" + x, "./test/schemas/" + i]);
        }
    }
}
fs.mkdirSync(path.join(OUT, "xsd"), { recursive: true });
for (const t of fs.readdirSync("tests").filter(n => /^xsd_.*\.test$/.test(n)).sort())
{
    const lines = fs.readFileSync(path.join("tests", t), "utf8").split("\n");
    const s = lines.findIndex(l => l.startsWith("XSD")), i = lines.indexOf("INPUT"), o = lines.indexOf("OUTPUT");
    if (s < 0 || i < s || o < i) continue;
    const n = t.replace(/\.test$/, "");
    fs.writeFileSync(path.join(OUT, "xsd", n + ".xsd"), lines.slice(s + 1, i).join("\n") + "\n");
    fs.writeFileSync(path.join(OUT, "xsd", n + ".input"), lines.slice(i + 1, o).join("\n") + "\n");
    cases.push(["xsd", path.join(OUT, "xsd"), n + ".xsd", n + ".input"]);
}

// The same through the file functions of xmq.h.
{
    const n = cases.length;
    let reads = 0, tokenizes = 0;
    for (let i = 0; i < n; i++)
    {
        const c = cases[i];
        if (c[0] === "read" && reads++ % 10 === 0) cases.push(["readfile", ...c.slice(1)]);
        if (c[0] === "tokenize" && tokenizes++ % 10 === 0) cases.push(["tokenizefile", ...c.slice(1)]);
        if (c[0] === "xslt" || c[0] === "xsd") cases.push([c[0] + "file", ...c.slice(1)]);
    }
    cases.push(["readfile", String(DETECT), "0", "tests/libxmq_wasm/no_such_file.xml"]);
    cases.push(["tokenizefile", "tests/libxmq_wasm/no_such_file.xmq"]);
}

const casesFile = path.join(OUT, "cases.txt");
fs.writeFileSync(casesFile, cases.map(c => c.join("\t")).join("\n") + "\n");

// A case is named by its line, with the paths relative to the repository and OUTPUT.
const caseName = (c) => c.join(" ").split(OUT).join("OUTPUT").split(ROOT + "/").join("");

////////////////////////////////////////////////////////////////////////////////////////
// The native run.

copyXsltDirs();
const t0 = Date.now();
const cOut = path.join(OUT, "native.out");
{
    const fd = fs.openSync(cOut, "w");
    const r = spawnSync(driver, [casesFile, path.join(OUT, "native.stderr")], { stdio: ["ignore", fd, "inherit"], timeout: 1800000 });
    fs.closeSync(fd);
    if (r.status !== 0)
    {
        console.log("ERROR: compare: the native driver failed, status " + r.status + " " + (r.signal ?? ""));
        process.exit(1);
    }
}
const tNative = Date.now() - t0;

// The files of the xslt directories after a run, path and contents.
function snapshot(dir, res = new Map())
{
    for (const e of fs.readdirSync(dir, { withFileTypes: true }))
    {
        const p = path.join(dir, e.name);
        if (e.isDirectory()) snapshot(p, res);
        else res.set(p, fs.readFileSync(p));
    }
    return res;
}
const nativeFiles = snapshot(XSLT_RUN);

// The outputs per case, split at \001case N\n.
function split(buf)
{
    const res = [];
    let start = -1;
    for (let i = 0; i < buf.length; i++)
    {
        if (buf[i] === 1 && (i === 0 || buf[i - 1] === 10) && buf[i + 1] === 99 /* c */)
        {
            if (start >= 0) res.push(buf.subarray(start, i));
            start = i;
        }
    }
    if (start >= 0) res.push(buf.subarray(start));
    return res;
}
const native = split(fs.readFileSync(cOut));
if (native.length !== cases.length)
{
    console.log("ERROR: compare: the native driver gave " + native.length + " of " + cases.length + " cases");
    process.exit(1);
}

////////////////////////////////////////////////////////////////////////////////////////
// The wasm runs in node.

let stderrText = "";
const consoleError = console.error;
console.error = (...a) => { stderrText += a.join(" ") + "\n"; };
const nodeIo = {
    readFile: (p) => { try { return new Uint8Array(fs.readFileSync(p)); } catch (e) { return null; } },
    chdir: (d) => process.chdir(d),
    cwd: () => process.cwd(),
    takeStderr: () => { const s = stderrText; stderrText = ""; return s; },
};

const esm = await import(path.join(pkg, "esm", "index.js"));
const cjs = require(path.join(pkg, "cjs", "index.js"));
await esm.xmqInit();
await cjs.xmqInit();

const expected = new Map();
const expFile = "tests/libxmq_wasm/expected_differences.txt";
if (fs.existsSync(expFile))
{
    for (const l of fs.readFileSync(expFile, "utf8").split("\n"))
    {
        if (l === "" || l.startsWith("#")) continue;
        const [name, reason] = l.split("\t");
        expected.set(name, reason ?? "");
    }
}

const results = [];
const counts = {};
const failures = [];
const seenExpected = new Set();
function classify(run, i, got)
{
    const name = caseName(cases[i]);
    const same = Buffer.compare(Buffer.from(got), Buffer.from(native[i])) === 0;
    let cls;
    if (same) cls = expected.has(name) ? "GONE" : "SAME";
    else if (expected.has(name)) cls = "EXPECTED";
    else cls = "DIFF";
    if (expected.has(name)) seenExpected.add(name);
    const key = run + " " + cls;
    counts[key] = (counts[key] ?? 0) + 1;
    results.push(run + " " + cls + " " + i + " " + name);
    if (cls === "DIFF" || cls === "GONE") failures.push(run + " " + cls + " " + name);
    if (!same)
    {
        fs.writeFileSync(path.join(OUT, "diff", run + "_" + i + ".c"), native[i]);
        fs.writeFileSync(path.join(OUT, "diff", run + "_" + i + ".w"), got);
    }
}

copyXsltDirs();
const t1 = Date.now();
for (let i = 0; i < cases.length; i++) classify("esm", i, runCase(esm, nodeIo, i, cases[i]));
const tEsm = Date.now() - t1;
const wasmFiles = snapshot(XSLT_RUN);
let written = 0;
for (const [p, b] of nativeFiles)
{
    const w = wasmFiles.get(p);
    if (w === undefined) failures.push("esm FILE " + p + " written by C only");
    else if (Buffer.compare(w, b) !== 0) failures.push("esm FILE " + p + " differs");
}
for (const p of wasmFiles.keys())
{
    if (!nativeFiles.has(p)) failures.push("esm FILE " + p + " written by wasm only");
}
for (const d of xsltDirs)
{
    const copy = path.join(XSLT_RUN, d.replace(/\//g, "_"));
    for (const p of nativeFiles.keys()) if (p.startsWith(copy + path.sep) && !fs.existsSync(path.join(d, p.substring(copy.length + 1)))) written++;
}
copyXsltDirs();
for (let i = 0; i < cases.length; i += 10) classify("cjs", i, runCase(cjs, nodeIo, i, cases[i]));
console.error = consoleError;

////////////////////////////////////////////////////////////////////////////////////////
// The wasm in firefox.

const firefox = process.env.FIREFOX === "none" ? null : process.env.FIREFOX || (() =>
{
    const r = spawnSync("sh", ["-c", "command -v firefox"], { encoding: "utf8" });
    return r.status === 0 ? r.stdout.trim() : null;
})();
let browserNote = "firefox skipped, not found";
if (firefox !== null)
{
    copyXsltDirs();
    const browserCases = [];
    for (let i = 0; i < cases.length; i += 25) if (!cases[i][0].endsWith("file")) browserCases.push(i);
    const got = await runFirefox(firefox, browserCases);
    if (got.fatal !== undefined)
    {
        failures.push("firefox: " + got.fatal);
        browserNote = "firefox failed: " + got.fatal;
    }
    else
    {
        for (const i of browserCases) classify("firefox", i, Buffer.from(got.results[i] ?? "", "base64"));
        browserNote = browserCases.length + " cases in firefox";
    }
}

async function runFirefox(firefox, indexes)
{
    const TYPES = { ".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".mjs": "text/javascript; charset=utf-8", ".wasm": "application/wasm" };
    let resolveResult;
    const result = new Promise(r => { resolveResult = r; });
    const server = http.createServer((req, res) =>
    {
        const u = new URL(req.url, "http://localhost");
        const p = decodeURIComponent(u.pathname);
        if (req.method === "POST" && p === "/result")
        {
            const chunks = [];
            req.on("data", d => chunks.push(d));
            req.on("end", () => { res.end("ok"); resolveResult(Buffer.concat(chunks).toString("utf8")); });
            return;
        }
        if (p === "/" || p === "/test.html")
        {
            res.setHeader("content-type", TYPES[".html"]);
            res.end(fs.readFileSync("tests/libxmq_wasm/browser/test_page.html"));
            return;
        }
        if (p === "/cases.json")
        {
            res.setHeader("content-type", "application/json");
            res.end(JSON.stringify({ cwd: ROOT, cases: indexes.map(i => [i, cases[i]]) }));
            return;
        }
        if (p === "/driver.js")
        {
            res.setHeader("content-type", TYPES[".js"]);
            res.end(fs.readFileSync("tests/libxmq_wasm/driver.js"));
            return;
        }
        if (p === "/fs")
        {
            // A file for io.readFile, by absolute path, under the repository or OUTPUT.
            const f = path.resolve(u.searchParams.get("path") ?? "");
            if ((f.startsWith(ROOT + path.sep) || f.startsWith(OUT + path.sep)) && fs.existsSync(f) && fs.statSync(f).isFile())
            {
                res.setHeader("content-type", "text/plain");
                res.end(fs.readFileSync(f).toString("base64"));
            }
            else
            {
                res.statusCode = 404;
                res.end();
            }
            return;
        }
        if (p.startsWith("/libxmq/"))
        {
            const f = path.resolve(pkg, p.substring(8));
            if (f.startsWith(pkg + path.sep) && fs.existsSync(f) && fs.statSync(f).isFile())
            {
                res.setHeader("content-type", TYPES[path.extname(f)] ?? "application/octet-stream");
                res.end(fs.readFileSync(f));
                return;
            }
        }
        res.statusCode = 404;
        res.end("not found");
    });
    await new Promise(r => server.listen(0, "127.0.0.1", r));
    const url = "http://127.0.0.1:" + server.address().port + "/test.html";
    const profile = path.join(OUT, "profile");
    fs.mkdirSync(profile, { recursive: true });
    const ff = spawn(firefox, ["--headless", "--no-remote", "--profile", profile, url], { stdio: ["ignore", "ignore", "ignore"], detached: true });
    const TIMEOUT = 600000;
    const timer = setTimeout(() => resolveResult(JSON.stringify({ fatal: "timeout after " + TIMEOUT / 1000 + " s" })), TIMEOUT);
    const got = JSON.parse(await result);
    clearTimeout(timer);
    try { process.kill(-ff.pid, "SIGKILL"); } catch (e) { /* already gone */ }
    server.close();
    fs.rmSync(profile, { recursive: true, force: true });
    return got;
}

////////////////////////////////////////////////////////////////////////////////////////
// The report.

for (const name of expected.keys())
{
    if (!seenExpected.has(name)) failures.push("expected difference of a case that does not exist: " + name);
}
fs.writeFileSync(path.join(OUT, "results.txt"), results.join("\n") + "\n");
const summary = Object.entries(counts).sort().map(([k, v]) => k + " " + v).join(", ");
const timing = written + " files written by xsl:document the same; native " + (tNative / 1000).toFixed(0) + " s, wasm " + (tEsm / 1000).toFixed(0) + " s";
if (failures.length === 0)
{
    console.log("OK: wasm against C, " + cases.length + " cases (" + summary + "; " + browserNote + "; " + timing + ")");
    process.exit(0);
}
console.log("ERROR: wasm against C, " + failures.length + " failures of " + cases.length + " cases (" + summary + "; " + browserNote + "; " + timing + ")");
for (const f of failures.slice(0, 40)) console.log("  " + f);
if (failures.length > 40) console.log("  ... see " + path.join(OUT, "results.txt"));
process.exit(1);
