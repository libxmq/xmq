// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Embedded xml (<...> in xmq) with libxmq-lite against the C xmq. The inputs
// are the xml files of the repository (git ls-files *.xml, at most 1 MB), each embedded
// in xmq in two ways: inside an element (w { FILE }) and at the top after another node
// (w = 1 FILE), and two mutations of each file inside an element (a character deleted, a
// < inserted, at positions from a fixed seed), which exercise the rejections. Each text is
// parsed by javascript and printed, pretty and compact, and compared with
// xmq --xmq FILE.xmq :to-xmq [--compact]: the same text, or the same error message.
// C parses a fragment with its xml parser (a port of libxml2) as a document with
// no_cdata and no_blanks and adds its root element; javascript has the same parser,
// ported. Every case is classified into OUTPUT/embedded_xml_results.txt:
//   SAME          the same xmq, pretty and compact
//   REJECT_SAME   both reject it with the same message
//   SKIP_NOT_UTF8 the file is not UTF-8 (C reads its bytes, javascript a string): the xml
//                 parser of C then reports the encoding, there is nothing to compare
//   DIFF, REJECT_DIFF, ONLY_C_REJECTS, ONLY_JS_REJECTS, see OUTPUT/embedded_xml/*.diff
// The test fails on any DIFF, REJECT_DIFF, ONLY_C_REJECTS or ONLY_JS_REJECTS that is not
// listed with the reason in tests/libxmq_lite/embedded_xml_expected_differences.txt
// (name|reason).
//   node tests/libxmq_lite/test_015_embedded_xml.mjs build/libxmq_lite/package OUTPUT_DIR
// The xmq binary is $XMQ, default build/default/release/xmq.
import { execFileSync, spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "embedded_xml");
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const results = [];
const counts = {};
const failures = [];

// A small deterministic random generator (mulberry32).
let seed = 4711;
function random()
{
    seed = (seed + 0x6d2b79f5) | 0;
    let t = seed;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
}

const expected = new Set();
for (const l of fs.readFileSync("tests/libxmq_lite/embedded_xml_expected_differences.txt", "utf8").split("\n"))
{
    if (l !== "" && !l.startsWith("#")) expected.add(l.split("|")[0]);
}

function record(name, cls, detail)
{
    counts[cls] = (counts[cls] ?? 0) + 1;
    results.push(cls + " " + name);
    if (cls === "SAME" || cls === "REJECT_SAME" || cls === "SKIP_NOT_UTF8") return;
    if (!expected.has(name)) failures.push(name);
    fs.writeFileSync(path.join(output, name.replace(/[\/]/g, "_") + ".diff"), detail + "\n");
}

/** Compare the javascript parse and print of text with C. */
function compare(name, text)
{
    const file = path.join(output, "case.xmq");
    fs.writeFileSync(file, text);
    const c = spawnSync(xmq, ["--xmq", file, ":to-xmq"], { encoding: "utf8", maxBuffer: 1 << 30 });
    let doc = null, js_error = null;
    try
    {
        doc = lib.parse(text, { source: file });
    }
    catch (e)
    {
        js_error = e;
    }
    if (c.status !== 0)
    {
        const cmsg = c.stderr.replace(/\n+$/, "");
        if (js_error === null) record(name, "ONLY_C_REJECTS", "C:\n" + cmsg);
        else if (js_error instanceof lib.XMQParseError && js_error.message === cmsg) record(name, "REJECT_SAME");
        else record(name, "REJECT_DIFF", "C:\n" + cmsg + "\nJS:\n" + (js_error.stack ?? js_error.message));
        return;
    }
    if (js_error !== null)
    {
        record(name, "ONLY_JS_REJECTS", "JS:\n" + (js_error.stack ?? js_error.message));
        return;
    }
    const cc = spawnSync(xmq, ["--xmq", file, ":to-xmq", "--compact"], { encoding: "utf8", maxBuffer: 1 << 30 });
    const nl = (s) => s === "" ? "" : s + "\n";
    const pretty = nl(lib.print(doc));
    const compact = nl(lib.print(doc, { compact: true }));
    if (pretty !== c.stdout) record(name, "DIFF", "-- C\n" + c.stdout + "-- JS\n" + pretty);
    else if (compact !== cc.stdout) record(name, "DIFF", "-- C --compact\n" + cc.stdout + "-- JS compact\n" + compact);
    else record(name, "SAME");
}

const files = execFileSync("git", ["ls-files", "*.xml"], { encoding: "utf8" }).split("\n").filter(f => f !== "");
const decoder = new TextDecoder("utf-8", { fatal: true });
for (const f of files)
{
    const bytes = fs.readFileSync(f);
    if (bytes.length > 1 << 20) continue;
    let text;
    try
    {
        text = decoder.decode(bytes);
    }
    catch (e)
    {
        record(f, "SKIP_NOT_UTF8");
        continue;
    }
    // A BOM is the start of the xmq, not of the fragment.
    if (text.startsWith("\ufeff")) text = text.substring(1);
    compare(f + " in w", "w {\n" + text + "\n}\n");
    compare(f + " after w", "w = 1\n" + text + "\n");
    // A deleted character (both halves of a surrogate pair) and an inserted <, not inside
    // a surrogate pair.
    const len = (s, k) => /[\uD800-\uDBFF]/.test(s[k]) ? 2 : 1;
    for (const [what, edit] of [["deleted", (s, k) => s.substring(0, k) + s.substring(k + len(s, k))], ["inserted", (s, k) => s.substring(0, k) + "<" + s.substring(k)]])
    {
        let k = Math.floor(random() * text.length);
        if (k > 0 && /[\uDC00-\uDFFF]/.test(text[k])) k--;
        compare(f + " " + what + " " + k, "w {\n" + edit(text, k) + "\n}\n");
    }
}
fs.writeFileSync(path.join(path.dirname(output), "embedded_xml_results.txt"), results.join("\n") + "\n");

const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0)
{
    console.log("OK: embedded xml (" + summary + ")");
    process.exit(0);
}
console.log("ERROR: embedded xml (" + summary + ") unexpected: " + failures.slice(0, 20).join(" | ") + (failures.length > 20 ? " ..." : "") +
            "\nsee " + output + "/*.diff");
process.exit(1);
