// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Parse xmq with libxmq for javascript and check that it accepts what the C xmq accepts,
// and rejects the rest with the same message: xmq --xmq FILE to-xmq. The document is
// opaque, what it holds is compared with C by test_005_print and test_008_json.
//
// The inputs are those of inputs.mjs: the xmq files and the START sections of the tests,
// also those that are not xmq (then both reject them). Every case is classified into
// OUTPUT/parse_results.txt:
//   SAME          both accept it
//   REJECT_SAME   both reject it with the same message
//   EMBEDDED_XML  C accepts it, javascript rejects it with "this feature was excluded when
//                 xmq was built": it has embedded xml (<...>), which libxmq for javascript
//                 does not support (doc/DECISIONS.md D23)
//   C_NOT_XMQ     the content looks like xml or json, xmq --xmq rejects it with the error
//                 "xmq: FILE: expected xmq source" (a forced type must match the detected
//                 one). parse has no content detection, it reads any text as xmq, so there
//                 is no C result to compare with; only the message of C is checked.
//   REJECT_DIFF, ONLY_C_REJECTS, ONLY_JS_REJECTS
// The test fails on any case that is not SAME, REJECT_SAME, EMBEDDED_XML or C_NOT_XMQ.
//   node tests/libxmq_js/test_003_parse.mjs build/libxmq_js/package OUTPUT_DIR
// The xmq binary is $XMQ, default build/default/release/xmq.
import { spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";
import { xmq_inputs } from "./inputs.mjs";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "parse");
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const results = [];
const counts = {};
const failures = [];
for (const [name, text] of xmq_inputs())
{
    const file = path.join(output, name.replace(/[\/]/g, "_") + ".xmq");
    fs.writeFileSync(file, text);
    const c = spawnSync(xmq, ["--xmq", file, "to-xmq"], { encoding: "utf8" });
    let js_error = null;
    try
    {
        lib.parse(text, { source: file });
    }
    catch (e)
    {
        js_error = e;
    }
    const cmsg = c.stderr.replace(/\n+$/, "");
    let cls, detail = "";
    if (c.status !== 0 && / expected xmq source$/.test(cmsg))
    {
        cls = cmsg === "xmq: " + file + ": expected xmq source" ? "C_NOT_XMQ" : "DIFF";
        if (cls === "DIFF") detail = "C:\n" + c.stderr;
    }
    else if (c.status !== 0)
    {
        if (js_error instanceof lib.XMQParseError)
        {
            cls = js_error.message === cmsg ? "REJECT_SAME" : "REJECT_DIFF";
            if (cls !== "REJECT_SAME") detail = "C:\n" + cmsg + "\nJS:\n" + js_error.message;
        }
        else
        {
            cls = "ONLY_C_REJECTS";
            detail = "C:\n" + cmsg + (js_error ? "\nJS: " + js_error.message : "");
        }
    }
    else if (js_error instanceof lib.XMQParseError && js_error.code === lib.ParseErrorCode.XMQ_ERROR_EXCLUDED_FROM_BUILD)
    {
        cls = "EMBEDDED_XML";
    }
    else if (js_error !== null)
    {
        cls = "ONLY_JS_REJECTS";
        detail = "JS:\n" + js_error.message + (js_error.stack && !(js_error instanceof lib.XMQParseError) ? "\n" + js_error.stack : "");
    }
    else
    {
        cls = "SAME";
    }
    counts[cls] = (counts[cls] ?? 0) + 1;
    results.push(cls + " " + name);
    if (cls !== "SAME" && cls !== "REJECT_SAME" && cls !== "EMBEDDED_XML" && cls !== "C_NOT_XMQ")
    {
        failures.push(name);
        fs.writeFileSync(path.join(output, name.replace(/[\/]/g, "_") + ".diff"), detail + "\n");
    }
}
fs.writeFileSync(path.join(path.dirname(output), "parse_results.txt"), results.join("\n") + "\n");

const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0)
{
    console.log("OK: parse (" + summary + ")");
    process.exit(0);
}
console.log("ERR: parse (" + summary + ") unexpected: " + failures.slice(0, 20).join(" ") + (failures.length > 20 ? " ..." : "") +
            "\nsee " + output + "/*.diff");
process.exit(1);
