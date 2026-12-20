// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Syntax color xmq texts without pretty printing with libxmq-lite (tokenizeHtml)
// and compare with the C xmq: xmq FILE :tokenize --type=html. The texts are the xmq inputs
// (inputs.mjs), the first half of each of them, which ends in the middle of a token or a
// body and exercises the errors, and the xmq that C prints for them, pretty and compact
// (xmq FILE :to-xmq and :to-xmq --compact, which quote and escape in other ways). :tokenize has no options in xmq, so the default colors
// are compared here, the theme, bg, id and class options share their code with renderHtml
// (test_012_render_html). Every case is classified into OUTPUT/tokenize_html_results.txt:
//   SAME          the same html
//   REJECT_SAME   both reject the text with the same syntax error message
//   NOT_XMQ       both refuse the text since it is xml, html or json, only xmq can be
//                 tokenized (the message of the library is not the one of the command line)
//   DIFF          a different html or message, see OUTPUT/tokenize_html/*.c and *.js
// The test fails on any DIFF.
//   node tests/libxmq_lite/test_013_tokenize_html.mjs build/libxmq_lite/package OUTPUT_DIR
// The xmq binary is $XMQ, default build/default/release/xmq.
import { spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";
import { xmq_inputs } from "./inputs.mjs";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "tokenize_html");
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const results = [];
const counts = {};
const failures = [];

function compare(name, text)
{
    const file = path.join(output, name.replace(/[\/]/g, "_") + (name.endsWith(".xmq") ? "" : ".xmq"));
    fs.writeFileSync(file, text);
    const c = spawnSync(xmq, [file, ":tokenize", "--type=html"], { encoding: "utf8" });
    // A failure is the message on stderr, like the C output.
    const c_out = c.status === 0 ? c.stdout : "ERROR " + c.stderr;
    let js, not_xmq = false;
    try
    {
        js = lib.tokenizeHtml(text, { source: file });
    }
    catch (e)
    {
        not_xmq = !(e instanceof lib.XMQParseError) && e.message === "libxmq: you can only tokenize the xmq format";
        js = "ERROR " + e.message + "\n";
    }
    let cls = js === c_out ? (c.status === 0 ? "SAME" : "REJECT_SAME") : "DIFF";
    if (not_xmq && c.status !== 0 && /only tokenize/i.test(c.stderr)) cls = "NOT_XMQ";
    if (cls === "DIFF")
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
        const p = spawnSync(xmq, [path.join(output, "input.xmq"), ":to-xmq", ...args], { encoding: "utf8" });
        if (p.status === 0 && p.stdout !== "") compare(name + suffix, p.stdout);
    }
}
fs.writeFileSync(path.join(path.dirname(output), "tokenize_html_results.txt"), results.join("\n") + "\n");

const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0)
{
    console.log("OK: tokenize html (" + summary + ")");
    process.exit(0);
}
console.log("ERROR: tokenize html (" + summary + ") unexpected: " + failures.slice(0, 20).join(" ") + (failures.length > 20 ? " ..." : "") +
            "\nsee " + output + "/*.c and *.js");
process.exit(1);
