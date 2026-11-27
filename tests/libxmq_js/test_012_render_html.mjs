// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Render DOMs as syntax colored html with libxmq for javascript (renderHtml) and compare
// with the C xmq: xmq ... FILE render-html OPTIONS. The DOMs are those of test_005_print
// (the xmq inputs parsed by parse, with the implicit root root: "root" and C --root=root
// when needed) and of test_007_print_dom (every html and xml file, the DOM of C read by
// xmldom, rendered trimmed like C trims what it reads). Every DOM is rendered with each
// option set below (the render-html options: --nostyle is the default of renderHtml, the
// page option is render-html without it), and the style of renderHtmlStyle is compared
// with render-html --onlystyle for a few themes. Every case is classified into
// OUTPUT/render_html_results.txt:
//   SAME          the same html
//   DIFF          a different html, see OUTPUT/render_html/*.c and *.js
// Skipped, with the reason (see test_005_print and test_007_print_dom):
//   SKIP_C_REJECTS, SKIP_JS_REJECTS, SKIP_C_XML_UNREADABLE, SKIP_ENTITY_REF
// The rendering is the printed xmq with colors, so the expected differences of printing
// are expected here too: the test fails on any DIFF that is not listed in
// tests/libxmq_js/print_expected_differences.txt (xmq inputs) or
// tests/libxmq_js/print_dom_expected_differences.txt (html and xml files).
//   node tests/libxmq_js/test_012_render_html.mjs build/libxmq_js/package OUTPUT_DIR
// The xmq binary is $XMQ, default build/default/release/xmq.
import { execFileSync, spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";
import { xmq_inputs } from "./inputs.mjs";
import { c_dom } from "./c_dom.mjs";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "render_html");
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));
const xmldom = require("@xmldom/xmldom");
const dom = new xmldom.DOMImplementation();

const THEME = "EN=#ff0000:Q=#00ff00_B_U:FG=#101010,light+EK=#0000ff:BG=#fefefe";
// The option sets: the render-html options and the renderHtml options.
const OPTION_SETS = [
    [["--nostyle"], {}],
    [[], { page: true }],
    [["--nostyle", "--bg=dark"], { bg: "dark" }],
    [["--bg=light"], { page: true, bg: "light" }],
    [["--nostyle", "--id=x1", "--class=big"], { id: "x1", class: "big" }],
    [["--theme=" + THEME], { page: true, theme: THEME }],
    [["--nostyle", "--indent=2", "--escape-newlines"], { indent: 2, escapeNewlines: true }],
    [["--nostyle", "--escape-non-7bit", "--escape-tabs", "--prefer-double-quotes"], { escapeNon7bit: true, escapeTabs: true, preferDoubleQuotes: true }],
    [["--nostyle", "--compact"], { compact: true }],
];
// The xml and html files are rendered with fewer option sets, they are many.
const DOM_OPTION_SETS = [OPTION_SETS[0], OPTION_SETS[1], OPTION_SETS[8]];
const STYLE_THEMES = [undefined, THEME, "dark+C=#123456_U", "AKV=#abcdef:XSL=#000000_B"];

// The xml parser for embedded xml in xmq, like test_005_print.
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

function read_expected(file)
{
    const set = new Set();
    for (const l of fs.readFileSync(file, "utf8").split("\n"))
    {
        if (l !== "" && !l.startsWith("#")) set.add(l.split("|")[0]);
    }
    return set;
}
const expected_diffs = new Set([...read_expected("tests/libxmq_js/print_expected_differences.txt"),
                                ...read_expected("tests/libxmq_js/print_dom_expected_differences.txt")]);

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const results = [];
const counts = {};
const failures = [];

function record(name, opts, cls)
{
    counts[cls] = (counts[cls] ?? 0) + 1;
    results.push(cls + " " + name + (opts ? " " + opts : ""));
    if (cls === "DIFF" && !expected_diffs.has(name)) failures.push(name + (opts ? "(" + opts + ")" : ""));
}

/** Compare the rendering of doc with the C output of args. */
function compare(name, doc, c_args, args, options)
{
    const opts = args.join(" ");
    const c = spawnSync(xmq, [...c_args, "render-html", ...args], { encoding: "utf8" });
    if (c.status !== 0)
    {
        record(name, opts, "SKIP_C_REJECTS");
        return;
    }
    let js;
    try
    {
        // Like C, the html gets a final newline, an empty document renders nothing.
        js = lib.renderHtml(doc, options);
        if (js !== "") js += "\n";
    }
    catch (e)
    {
        js = "JS EXCEPTION " + e.stack;
    }
    const cls = js === c.stdout ? "SAME" : "DIFF";
    if (cls === "DIFF")
    {
        const f = path.join(output, name.replace(/[\/]/g, "_") + (opts ? "." + opts.replace(/[^a-z0-9]+/g, "_") : ""));
        fs.writeFileSync(f + ".c", c.stdout);
        fs.writeFileSync(f + ".js", js);
    }
    record(name, opts, cls);
}

// The xmq inputs.
for (const [name, text] of xmq_inputs())
{
    const file = path.join(output, name.replace(/[\/]/g, "_") + ".xmq");
    fs.writeFileSync(file, text);
    let doc = null, root = false;
    for (const r of [false, true])
    {
        try
        {
            doc = lib.parse(text, { dom, source: file, xmlParser: xml_parser(), root: r ? "root" : undefined });
            root = r;
            break;
        }
        catch (e)
        {
            if (!(e instanceof lib.XMQDomError)) break;
        }
    }
    const c_args = [...(root ? ["--root=root"] : []), "--xmq", file];
    for (const [args, options] of OPTION_SETS)
    {
        if (doc === null)
        {
            const c = spawnSync(xmq, [...c_args, "render-html", ...args], { encoding: "utf8" });
            record(name, args.join(" "), c.status !== 0 ? "SKIP_C_REJECTS" : "SKIP_JS_REJECTS");
            continue;
        }
        compare(name, doc, c_args, args, options);
    }
}

// The html and xml files.
for (const file of execFileSync("git", ["ls-files", "*.html", "*.htm", "*.xml"], { encoding: "utf8" }).split("\n").filter(f => f !== ""))
{
    const [skip, doc] = c_dom(xmq, file);
    for (const [args, options] of DOM_OPTION_SETS)
    {
        if (skip !== null) record(file, args.join(" "), skip);
        else compare(file, doc, [/\.html?$/.test(file) ? "--html" : "--xml", file], args, options);
    }
}

// The style sheet.
const any = path.join(output, "style.xmq");
fs.writeFileSync(any, "a = 1\n");
for (const theme of STYLE_THEMES)
{
    const args = ["render-html", "--onlystyle", ...(theme !== undefined ? ["--theme=" + theme] : [])];
    const c = spawnSync(xmq, [any, ...args], { encoding: "utf8" });
    const js = lib.renderHtmlStyle(theme !== undefined ? { theme } : {}) + "\n";
    const name = "style " + (theme ?? "default");
    const cls = c.status === 0 && js === c.stdout ? "SAME" : "DIFF";
    if (cls === "DIFF")
    {
        fs.writeFileSync(path.join(output, "style_" + STYLE_THEMES.indexOf(theme) + ".c"), c.stdout);
        fs.writeFileSync(path.join(output, "style_" + STYLE_THEMES.indexOf(theme) + ".js"), js);
    }
    record(name, "", cls);
}
fs.writeFileSync(path.join(path.dirname(output), "render_html_results.txt"), results.join("\n") + "\n");

const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0)
{
    console.log("OK: render html (" + summary + ")");
    process.exit(0);
}
console.log("ERR: render html (" + summary + ") unexpected: " + failures.slice(0, 20).join(" ") + (failures.length > 20 ? " ..." : "") +
            "\nsee " + output + "/*.c and *.js");
process.exit(1);
