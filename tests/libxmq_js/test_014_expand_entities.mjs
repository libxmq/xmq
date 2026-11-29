// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Expand the entities of xmq documents with libxmq for javascript (parse, expandEntities,
// print) and compare with the C xmq: xmq FILE expand-entities to-xmq, its output, its
// messages on stderr (the warnings of the xml parser and the error) and its exit code.
// The documents are:
//   - the xmq inputs (inputs.mjs) that have a doctype,
//   - every tracked xml file that declares an entity (the copied libxml2 and libxslt
//     suites, tests/xml_diff/entities...), converted to xmq by C (xmq FILE to-xmq),
//   - generated documents (a fixed seed): entities whose replacement texts have text,
//     elements, namespaces, comments, pis, cdata, character references, references to
//     other entities (also loops) and errors, referenced in content and in attribute
//     values (compounds), with attribute types that normalize the values,
//   - the limits: a loop, too deep nesting and too much amplification.
// Every case is classified into OUTPUT/expand_entities_results.txt:
//   SAME          the same output, messages and exit code
//   REJECT_SAME   both fail with the same messages
//   BAD_DOCTYPE   C rejects the doctype when it parses the xmq (doctype could not be parsed),
//                 parse does not check it, and expandEntities rejects it with the message
//                 that C printed before
//   SKIP_C_REJECTS    C does not read the xml file or the generated xmq for another reason
//   SKIP_JS_REJECTS   parse rejects the xmq, eg several root elements (a W3C Document holds one)
//   DIFF          see OUTPUT/expand_entities/*.c and *.js
// The test fails on any DIFF, and on a BAD_DOCTYPE whose message C did not print.
//   node tests/libxmq_js/test_014_expand_entities.mjs build/libxmq_js/package OUTPUT_DIR
// The xmq binary is $XMQ, default build/default/release/xmq.
import { execFileSync, spawnSync } from "node:child_process";
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";
import { xmq_inputs } from "./inputs.mjs";

const require = createRequire(import.meta.url);
const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "expand_entities");
const xmq = process.env.XMQ || "build/default/release/xmq";
const lib = require(path.join(pkg, "cjs/index.js"));
const xmldom = require("@xmldom/xmldom");

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const results = [];
const counts = {};
const failures = [];

function classify(name, cls, file, c_text, js_text)
{
    if (cls === "DIFF")
    {
        fs.writeFileSync(file + ".c", c_text);
        fs.writeFileSync(file + ".js", js_text);
        failures.push(name);
    }
    counts[cls] = (counts[cls] ?? 0) + 1;
    results.push(cls + " " + name);
}

/** Expand with the library: [stdout, stderr, exit code] like the xmq command line. */
function run_js(text, file)
{
    let err = "";
    let doc;
    try
    {
        const xml_parser = new xmldom.DOMParser({ onError: (level, msg) => { if (level !== "warning") throw new Error(msg); } });
        doc = lib.parse(text, { dom: new xmldom.DOMImplementation(), source: file, xmlParser: xml_parser });
    }
    catch (e)
    {
        return null;
    }
    try
    {
        lib.expandEntities(doc, { onWarning: m => { err += m; } });
    }
    catch (e)
    {
        if (!(e instanceof lib.XmlParseError)) throw e;
        return ["", err + "xmq: " + e.message + "\n", 1, e];
    }
    const out = lib.print(doc);
    return [out === "" ? "" : out + "\n", err, 0, null];
}

function compare(name, text)
{
    const file = path.join(output, name.replace(/[\/]/g, "_") + (name.endsWith(".xmq") ? "" : ".xmq"));
    fs.writeFileSync(file, text);
    const c = spawnSync(xmq, ["--xmq", file, "expand-entities", "to-xmq"], { encoding: "utf8" });
    const c_text = c.stdout + "--- stderr\n" + c.stderr + "--- rc " + c.status + "\n";
    if (/doctype could not be parsed/.test(c.stderr))
    {
        const js = run_js(text, file);
        if (js === null) return classify(name, "SKIP_JS_REJECTS", file);
        const ok = js[2] === 1 && js[3] !== null && c.stderr.includes(" : " + js[3].message.split("\n")[0]);
        return classify(name, ok ? "BAD_DOCTYPE" : "DIFF", file, c_text, js[0] + "--- stderr\n" + js[1] + "--- rc " + js[2] + "\n");
    }
    if (c.status !== 0 && (!/^xmq: /m.test(c.stderr) || /: expected xmq source$/m.test(c.stderr))) return classify(name, "SKIP_C_REJECTS", file);
    const js = run_js(text, file);
    if (js === null) return classify(name, c.status === 0 ? "SKIP_JS_REJECTS" : "SKIP_C_REJECTS", file);
    const js_text = js[0] + "--- stderr\n" + js[1] + "--- rc " + js[2] + "\n";
    classify(name, js_text === c_text ? (c.status === 0 ? "SAME" : "REJECT_SAME") : "DIFF", file, c_text, js_text);
}

// The xmq inputs with a doctype.
for (const [name, text] of xmq_inputs())
{
    if (/!DOCTYPE/.test(text)) compare(name, text);
}

// The xml files that declare entities, converted to xmq by C.
const xml_files = execFileSync("git", ["grep", "-l", "<!ENTITY", "--", "*.xml", "*.xsl", "*.xslt", "*.dtd", "*.html", "*.ent", "*.xsd", "*.rng", "*.svg"],
                               { encoding: "utf8" }).split("\n").filter(f => f !== "");
for (const f of xml_files)
{
    const p = spawnSync(xmq, [f, "to-xmq"], { encoding: "utf8" });
    if (p.status !== 0 || !/!DOCTYPE/.test(p.stdout))
    {
        classify(f, "SKIP_C_REJECTS", path.join(output, "x"));
        continue;
    }
    compare(f + ".xmq", p.stdout);
}

// Generated documents, a fixed seed (mulberry32).
let seed = 14;
function random()
{
    seed = (seed + 0x6D2B79F5) | 0;
    let t = seed;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
}
const pick = list => list[Math.floor(random() * list.length)];

// The parts of a replacement text, n is the number of entities that can be referenced.
// The errors are rare, so that most documents get past the declarations.
function fragment(n)
{
    const e = () => "&e" + Math.floor(random() * n) + ";";
    if (random() < 0.08)
    {
        return pick(["&undefined;", "&ext;", "&ud;", "<b>", "</b>", "<", "&#0;", "&#xZ;", "&", "]]>",
                     "<b x='1' x='2'/>", "%pe;", "<!b>", "&a0;"]);
    }
    return pick([
        () => "text", () => " sp  aces ", () => "\t", () => "&#10;", () => "&#13;", () => "&#65;", () => "&#x1F600;",
        () => "&#38;#60;", () => "&lt;", () => "&amp;", () => "&apos;", () => e(), () => e(), () => e(),
        () => "<b>" + e() + "</b>", () => "<b n=' x  y '>in</b>", () => "<c/>", () => "<b a='&a0;'/>",
        () => "<b a='x&a1;y' n=' &a1; '/>", () => "<p:c/>", () => "<q:c xmlns:q='urn:q'>" + e() + "</q:c>",
        () => "<d xmlns='urn:d'><f/>" + e() + "</d>", () => "<b xmlns='rel'/>", () => "<!-- c -->", () => "<?pi data?>",
        () => "<![CDATA[<x>]]>", () => "<b xml:space='preserve'> </b>", () => "é€",
    ])();
}

// The parts of an entity value that attribute values reference: no markup.
function attr_fragment()
{
    if (random() < 0.08) return pick(["&e0;", "&undefined;", "&ext;", "&a1;"]);
    return pick(["text", " sp  aces ", "\t", "&#10;", "&#13;", "&#9;", "&#65;", "&lt;", "&amp;", "&a0;", "é€", "'"]);
}

function generated()
{
    const n = 1 + Math.floor(random() * 4);
    let subset = "";
    for (let k = 0; k < n; k++)
    {
        let v = "";
        const parts = Math.floor(random() * 4);
        for (let j = 0; j < parts; j++) v += fragment(n);
        subset += "<!ENTITY e" + k + " \"" + v + "\">\n";
    }
    let a0 = "";
    for (let j = Math.floor(random() * 3); j > 0; j--) a0 += attr_fragment().replace("&a0;", "x");
    let a1 = "";
    for (let j = Math.floor(random() * 3); j > 0; j--) a1 += attr_fragment().replace("&a1;", "y");
    subset += "<!ENTITY a0 \"" + a0 + "\">\n<!ENTITY a1 \"" + a1 + "\">\n";
    if (random() < 0.3) subset += "<!ATTLIST b n NMTOKENS #IMPLIED>\n<!ATTLIST r t ID #IMPLIED>\n";
    if (random() < 0.3) subset += "<!ENTITY ext SYSTEM \"ext.xml\">\n<!ENTITY ud SYSTEM \"u\" NDATA n>\n";
    if (random() < 0.2) subset += "<!ENTITY % pe \"PE\">\n";
    const ids = random() < 0.2 ? " SYSTEM \"r.dtd\"" : "";
    const ref = () => "&e" + Math.floor(random() * n) + ";";
    const aref = () => random() < 0.1 ? ref() : "&a" + Math.floor(random() * 2) + ";";
    const attr = pick(["", "(t = ( '  a ' " + aref() + " ' b  ' ))", "(a = ( " + aref() + " ) xmlns:p = urn:p)", "(xmlns = urn:r)"]);
    let body = "";
    const children = Math.floor(random() * 4);
    for (let k = 0; k < children; k++)
    {
        body += pick([() => ref() + " ", () => "b { " + ref() + " } ", () => "b(n = ( " + aref() + " ' z ' &undefined; )) ",
                      () => "'t' ", () => "p:x { " + ref() + " } ", () => "b(a = ( 'x' " + aref() + " " + aref() + " )) "])();
    }
    return "!DOCTYPE = '''r" + ids + " [\n" + subset + "]'''\nr" + attr + " {\n    " + body + "\n}\n";
}

const count = 2000;
for (let k = 0; k < count; k++) compare("generated_" + k, generated());

// The limits of libxml2.
compare("limit_loop", "!DOCTYPE = '''r [<!ENTITY a \"x&b;\"> <!ENTITY b \"y&a;\">]'''\nr { &a; }\n");
let deep = "";
for (let k = 0; k < 25; k++) deep += "<!ENTITY d" + k + " \"" + (k < 24 ? "&d" + (k + 1) + ";" : "end") + "\">";
compare("limit_nesting", "!DOCTYPE = '''r [" + deep + "]'''\nr { &d0; }\n");
let lol = "<!ENTITY l0 \"" + "lol".repeat(10) + "\">";
for (let k = 1; k < 7; k++) lol += "<!ENTITY l" + k + " \"" + ("&l" + (k - 1) + ";").repeat(10) + "\">";
compare("limit_amplification", "!DOCTYPE = '''r [" + lol + "]'''\nr { &l6; }\n");
compare("limit_amplification_attribute", "!DOCTYPE = '''r [" + lol + "]'''\nr(a = ( &l6; ))\n");
compare("limit_below_amplification", "!DOCTYPE = '''r [" + lol + "]'''\nr { &l4; }\n");

fs.writeFileSync(path.join(path.dirname(output), "expand_entities_results.txt"), results.join("\n") + "\n");

const summary = Object.entries(counts).map(([k, v]) => k + " " + v).join(", ");
if (failures.length === 0)
{
    console.log("OK: expand entities (" + summary + ")");
    process.exit(0);
}
console.log("ERR: expand entities (" + summary + ") unexpected: " + failures.slice(0, 20).join(" ") + (failures.length > 20 ? " ..." : "") +
            "\nsee " + output + "/*.c and *.js");
process.exit(1);
