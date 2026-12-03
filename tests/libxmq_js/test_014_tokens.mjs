// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The tokens of xmq texts with libxmq for javascript (tokens) against the C xmq: the
// kind, the text (from the UTF-16 offsets start and end), the line and the column of every
// token are written like xmq FILE tokenize --type=debugtokens writes them,
// [kind "text" line:col], and compared with C. The texts are those of
// test_013_tokenize_html: the xmq inputs, their first half (which ends in the middle of a
// token or a body and exercises the errors), and the xmq that C prints for them, pretty
// and compact. An editor colors the text with the tokens, so the tokens of an accepted
// text must also cover it: one after the other from the first to the last character. A
// token can be empty, like in C, eg the value of key= at the end of the text.
// Every case is classified into OUTPUT/tokens_results.txt:
//   SAME          the same tokens, and they cover the text
//   REJECT_SAME   both reject the text with the same syntax error message
//   NOT_XMQ       C refuses the text since it is xml, html or json, only xmq can be
//                 tokenized (tokens has no content detection, there is nothing to compare)
//   DIFF          other tokens or another message, see OUTPUT/tokens/*.c and *.js
//   GAP           the same tokens as C, but they do not cover the text
// The test fails on any DIFF or GAP.
//   node tests/libxmq_js/test_014_tokens.mjs build/libxmq_js/package OUTPUT_DIR
// The xmq binary is $XMQ, default build/default/release/xmq.
import { spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";
import { xmq_inputs } from "./inputs.mjs";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "tokens");
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));
const { xmq_quote_as_c } = await import(path.join(pkg, "esm/text.js"));

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const results = [];
const counts = {};
const failures = [];

/** The tokens as xmq tokenize --type=debugtokens prints them. */
function debugtokens(text, list)
{
    let s = "";
    for (const t of list) s += "[" + t.kind + " " + xmq_quote_as_c(text, t.start, t.end, true) + " " + t.line + ":" + t.column + "]";
    return s + "\n";
}

/** True if the tokens follow each other from the start to the end of the text. */
function covers(text, list)
{
    let at = 0;
    for (const t of list)
    {
        if (t.start !== at || t.end < t.start) return false;
        at = t.end;
    }
    return at === text.length;
}

function compare(name, text)
{
    const file = path.join(output, name.replace(/[\/]/g, "_") + (name.endsWith(".xmq") ? "" : ".xmq"));
    fs.writeFileSync(file, text);
    const c = spawnSync(xmq, [file, "tokenize", "--type=debugtokens"], { encoding: "utf8" });
    const c_out = c.status === 0 ? c.stdout : "ERROR " + c.stderr;
    let js, list = null;
    try
    {
        list = lib.tokens(text, { source: file });
        js = debugtokens(text, list);
    }
    catch (e)
    {
        js = "ERROR " + e.message + "\n";
    }
    let cls;
    if (c.status !== 0 && /only tokenize/i.test(c.stderr)) cls = "NOT_XMQ";
    else if (js !== c_out) cls = "DIFF";
    else if (c.status !== 0) cls = "REJECT_SAME";
    else cls = covers(text, list) ? "SAME" : "GAP";
    if (cls === "DIFF" || cls === "GAP")
    {
        fs.writeFileSync(file + ".c", c_out);
        fs.writeFileSync(file + ".js", js);
        failures.push(name);
    }
    counts[cls] = (counts[cls] ?? 0) + 1;
    results.push(cls + " " + name);
}

for (const [name, text] of xmq_inputs())
{
    fs.writeFileSync(path.join(output, "input.xmq"), text);
    compare(name, text);
    // The first half, cut between two utf16 code units of a pair would not be utf8.
    let half = Math.floor(text.length / 2);
    if (half > 0 && /[\uDC00-\uDFFF]/.test(text[half])) half--;
    if (half > 0) compare(name + ".half", text.substring(0, half));
    for (const [suffix, args] of [[".print", []], [".compact", ["--compact"]]])
    {
        const p = spawnSync(xmq, [path.join(output, "input.xmq"), "to-xmq", ...args], { encoding: "utf8" });
        if (p.status === 0 && p.stdout !== "") compare(name + suffix, p.stdout);
    }
}
fs.writeFileSync(path.join(path.dirname(output), "tokens_results.txt"), results.join("\n") + "\n");

const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0)
{
    console.log("OK: tokens (" + summary + ")");
    process.exit(0);
}
console.log("ERR: tokens (" + summary + ") unexpected: " + failures.slice(0, 20).join(" ") + (failures.length > 20 ? " ..." : "") +
            "\nsee " + output + "/*.c and *.js");
process.exit(1);
