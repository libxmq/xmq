// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Parse and print random documents as xmq with libxmq-lite and with the C xmq,
// and compare the text. The xmq inputs of test_005_print are few and small, this test
// reaches the quoting, the compounds, the entities, the alignment and the comment
// printing with random text: quotes, newlines, CR, tabs, spaces at the ends of lines,
// nbsp and the other unicode spaces, braces, & = / *, non-ascii and characters outside
// of the BMP, and cdata sections (text in xmq).
// A random document is written as xml (the text escaped as xml, the easiest way to write
// any text), and C turns it into xmq in three ways: xmq --trim=none FILE.xml to-xmq,
// xmq FILE.xml :to-xmq (trimmed) and xmq --trim=none FILE.xml :to-xmq --compact (the
// escapes and compounds of the compact form). Every such xmq is printed by javascript,
// print(parse(xmq), OPTIONS), and by C, xmq --xmq FILE.xmq :to-xmq OPTIONS. Two option
// sets render html instead, renderHtml against xmq --xmq FILE.xmq :render-html --nostyle,
// also --compact (the escapes of html, the colored parts). Many cases are one document,
// the children of the root element; when the document differs every case of it is
// compared alone, to name the cases that differ. The cases are the same every run (a
// fixed seed). Writes OUTPUT/print_fuzz/*.xmq of the cases that differ.
// Not compared: a case where C cannot parse the xmq that C itself printed from the xml
// (C_INVALID_XMQ, a bug of the printer of C, Java and javascript alike, see doc/TODO.md:
// a value of only whitespace with a tab is printed as a quote and &#9; without the
// parentheses of a compound). It is counted, it does not fail the test.
//   node tests/libxmq_lite/test_006_print_fuzz.mjs build/libxmq_lite/package OUTPUT_DIR [CASES]
// The xmq binary is $XMQ, default build/default/release/xmq.
import { spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "print_fuzz");
const num_cases = Number(process.argv[4] ?? 4000);
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));

const OPTION_SETS = [
    [[], {}],
    [["--indent=2"], { indent: 2 }],
    [["--escape-newlines"], { escapeNewlines: true }],
    [["--escape-non-7bit"], { escapeNon7bit: true }],
    [["--escape-tabs"], { escapeTabs: true }],
    [["--prefer-double-quotes"], { preferDoubleQuotes: true }],
    [["--compact"], { compact: true }],
    // The html rendering, renderHtml against render-html --nostyle.
    [[":render-html", "--nostyle"], { render: true }],
    [[":render-html", "--nostyle", "--compact"], { render: true, compact: true }],
];
const PER_DOCUMENT = 100;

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
function pick(a)
{
    return a[Math.floor(random() * a.length)];
}

const PIECES = ["a", "b", "xyz", "123", " ", "  ", "\n", "\n\n", " \n", "\n ", "\t", "\r\n", "\r", "'", "''", "'''",
                "\"", "\"\"", "(", ")", "{", "}", "&", "=", "/", "*", "//", "/*", "*/", "<", ">", " ", " ",
                "å", "€", "\u{1f600}", "-", "    x", "\n    y"];

/** A random text of a few pieces, sometimes empty. */
function random_text(max)
{
    const n = Math.floor(random() * max);
    let s = "";
    for (let i = 0; i < n; i++) s += pick(PIECES);
    return s;
}

/** A random comment text: an xml comment cannot contain -- or end with -. */
function random_comment()
{
    let s = random_text(6).replace(/\r/g, "");
    while (s.includes("--")) s = s.replace("--", "-");
    if (s.endsWith("-")) s += "x";
    return s;
}

/** The text escaped for xml content, the CR kept as a character reference. */
function esc_text(s)
{
    return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/\r/g, "&#13;");
}

/** The text escaped for an xml attribute value in double quotes, the whitespace kept. */
function esc_attr(s)
{
    return esc_text(s).replace(/"/g, "&quot;").replace(/\n/g, "&#10;").replace(/\t/g, "&#9;");
}

const NAMES = ["a", "bb", "ccc", "dddddd", "e1", "f-g", "h.i"];

/** A random case: the xml of an element with random content. */
/** A random cdata section, it cannot contain ]]>. C reads it as text (NOCDATA). */
function random_cdata()
{
    return "<![CDATA[" + (random_text(4).replace(/\]\]>/g, "]]") || "c") + "]]>";
}

function random_case(depth)
{
    const name = pick(NAMES);
    let attrs = "";
    if (random() < 0.3)
    {
        const used = new Set();
        const n = 1 + Math.floor(random() * 3);
        for (let i = 0; i < n; i++)
        {
            const a = pick(NAMES);
            if (used.has(a)) continue;
            used.add(a);
            attrs += " " + a + "=\"" + esc_attr(random_text(5)) + "\"";
        }
    }
    const r = random();
    let content = "";
    if (r < 0.45)
    {
        // A key = value element, sometimes with a cdata section in the text.
        content = esc_text(random_text(7));
        if (random() < 0.15) content += random_cdata() + esc_text(random_text(3));
    }
    else if (r < 0.6 || depth > 2)
    {
        // An empty element, or a comment in it.
        if (random() < 0.5) content = "<!--" + random_comment() + "-->";
    }
    else
    {
        // Mixed content: elements, text and comments.
        const n = 1 + Math.floor(random() * 4);
        for (let i = 0; i < n; i++)
        {
            const k = random();
            if (k < 0.5) content += random_case(depth + 1);
            else if (k < 0.72) content += esc_text(random_text(5));
            else if (k < 0.8) content += random_cdata();
            else content += "<!--" + random_comment() + "-->";
        }
    }
    return "<" + name + attrs + ">" + content + "</" + name + ">";
}

function document(cases)
{
    return "<root>" + cases.join("") + "</root>";
}

/** The ways C turns the xml into the xmq that is printed: the options before and after FILE. */
const XMQ_FORMS = [
    ["notrim", ["--trim=none"], []],
    ["trim", [], []],
    ["compact", ["--trim=none"], ["--compact"]],
];

/** The xml as xmq, made by C, or null if C cannot. */
function to_xmq(xml, file, form)
{
    fs.writeFileSync(file, xml);
    const c = spawnSync(xmq, [...form[1], file, ":to-xmq", ...form[2]], { encoding: "utf8" });
    return c.status === 0 ? c.stdout : null;
}

/** Print the xmq with options, C and javascript, returns null or the [c, js] outputs. */
function compare(xml, file, form, args, options)
{
    const text = to_xmq(xml, file + ".xml", form);
    if (text === null) return ["C FAILED to make xmq", ""];
    fs.writeFileSync(file + ".xmq", text);
    const cmd = args[0] === ":render-html" ? args : [":to-xmq", ...args];
    const c = spawnSync(xmq, ["--xmq", file + ".xmq", ...cmd], { encoding: "utf8" });
    if (c.status !== 0 && / error: /.test(c.stderr)) return "C_INVALID_XMQ";
    if (c.status !== 0) return ["C FAILED " + c.stderr, ""];
    let js;
    try
    {
        const doc = lib.parse(text, { source: file + ".xmq" });
        js = options.render ? lib.renderHtml(doc, options) : lib.print(doc, options);
        if (js !== "") js += "\n";
    }
    catch (e)
    {
        js = "JS EXCEPTION " + e.message;
    }
    return js === c.stdout ? null : [c.stdout, js, text];
}

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const cases = [];
for (let i = 0; i < num_cases; i++) cases.push(random_case(0));

let same = 0;
let c_invalid = 0;
const failures = [];
const SETS = [];
for (const [args, options] of OPTION_SETS)
{
    for (const form of XMQ_FORMS) SETS.push([args, options, form]);
}
for (const [args, options, form] of SETS)
{
    const opts = [form[0], ...args].join(" ");
    for (let d = 0; d < cases.length; d += PER_DOCUMENT)
    {
        const part = cases.slice(d, d + PER_DOCUMENT);
        const file = path.join(output, "doc");
        if (compare(document(part), file, form, args, options) === null)
        {
            same += part.length;
            continue;
        }
        // Find the cases that differ.
        for (let i = 0; i < part.length; i++)
        {
            const r = compare(document([part[i]]), file, form, args, options);
            if (r === null)
            {
                same++;
                continue;
            }
            if (r === "C_INVALID_XMQ")
            {
                c_invalid++;
                continue;
            }
            const n = "case_" + (d + i) + "_" + opts.replace(/[^a-z0-9]+/g, "_");
            fs.writeFileSync(path.join(output, n + ".xml"), document([part[i]]));
            if (r[2] !== undefined) fs.writeFileSync(path.join(output, n + ".xmq"), r[2]);
            fs.writeFileSync(path.join(output, n + ".c"), r[0]);
            fs.writeFileSync(path.join(output, n + ".js"), r[1]);
            failures.push(n);
        }
    }
}
fs.rmSync(path.join(output, "doc.xml"), { force: true });
fs.rmSync(path.join(output, "doc.xmq"), { force: true });

const total = cases.length * SETS.length;
if (failures.length === 0)
{
    console.log("OK: print fuzz (" + same + " of " + total + " random cases the same as " + xmq + ", " + c_invalid + " C_INVALID_XMQ)");
    process.exit(0);
}
console.log("ERROR: print fuzz (" + failures.length + " of " + total + " random cases differ): " + failures.slice(0, 10).join(" ") +
            (failures.length > 10 ? " ..." : "") + "\nsee " + output);
process.exit(1);
