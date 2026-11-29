// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// A small command line around libxmq for javascript, so that the existing test runners
// (tests/test_single.sh, tests/test_pipes.sh, tests/test_error.sh, tests/test_formatting.sh)
// can run with it as the xmq binary. It accepts only the subset of the xmq command line
// that these tests use:
//   [--xmq|--xml] [--trim=none] FILE|- [to-xmq [--indent=n] [--escape-newlines]
//       [--escape-non-7bit] [--escape-tabs] [--prefer-double-quotes]]
//   [--xmq|--xml] FILE|- expand-entities [to-xmq ...]
//   FILE|- tokenize --type=debugtokens|debugcontent|html
//   -i CONTENT tokenize --type=...
//   tokenize --type=...   (reads stdin)
// The input type is detected like xmq does (xmqDetectContentType): xmq is parsed with
// parse, xml is read with the DOMParser of @xmldom/xmldom (like a browser page loads xml,
// without the xml declaration that xmldom keeps as a processing instruction) and printed, trimmed like C trims the xml it reads unless --trim=none. Html, json and
// anything else is an error with exit code 2 and "libxmq_js_cli: not supported: REASON"
// on stderr, so that a test outside the subset is not mistaken for a pass and the runner
// can list it with the reason. The package directory is $LIBXMQ_JS, default
// build/libxmq_js/package.
import fs from "node:fs";
import path from "node:path";
import { createRequire } from "node:module";

const pkg = path.resolve(process.env.LIBXMQ_JS || "build/libxmq_js/package");
const lib = await import(path.join(pkg, "esm/index.js"));

function unsupported(why)
{
    process.stderr.write("libxmq_js_cli: not supported: " + why + "\n");
    process.exit(2);
}

const args = process.argv.slice(2);
let forced = null;
let trim_none = false;
let i = 0;
// The options before the input.
for (; i < args.length && args[i].startsWith("--"); i++)
{
    if (args[i] === "--xmq" || args[i] === "--htmq") forced = "xmq";
    else if (args[i] === "--xml") forced = "xml";
    else if (args[i] === "--trim=none") trim_none = true;
    else unsupported("the option " + args[i]);
}
let content = null;
let source = null;
if (args[i] === "-i")
{
    if (i + 1 >= args.length) unsupported("-i without content");
    content = args[i + 1];
    source = "-i argument";
    i += 2;
}
else if (args[i] === "-" || args[i] === "tokenize")
{
    // Like xmq, the input is stdin when the command comes first.
    if (args[i] === "-") i++;
    content = fs.readFileSync(0, "utf8");
    source = "stdin";
}
else if (args[i] !== undefined && !args[i].startsWith("-"))
{
    source = args[i];
    content = fs.readFileSync(source, "utf8");
    i++;
}
else
{
    unsupported("no input: " + args.join(" "));
}

/** Like the C find_word_ignore_case, the position after the word or -1. */
function find_word_ignore_case(s, i, word)
{
    while (i < s.length && " \n\t\r".includes(s[i])) i++;
    if (s.substring(i, i + word.length).toLowerCase() !== word) return -1;
    const next = i + word.length;
    return next === s.length || !/[A-Za-z0-9]/.test(s[next]) ? next : -1;
}

/** Like the C xmqDetectContentType: xml, html, json or xmq. */
function detect_content_type(s)
{
    for (let i = 0; i < s.length; i++)
    {
        const c = s[i];
        if (" \n\t\r".includes(c)) continue;
        if (c === "<")
        {
            if (i + 4 < s.length && s.startsWith("?xml", i + 1)) return "xml";
            if (i + 3 < s.length && s.startsWith("!--", i + 1))
            {
                while (i + 2 < s.length && !s.startsWith("-->", i)) i++;
                i += 3;
                if (i >= s.length) return "xml";
            }
            if (find_word_ignore_case(s, i + 1, "html") >= 0) return "html";
            const d = find_word_ignore_case(s, i, "<!doctype");
            if (d >= 0 && find_word_ignore_case(s, d, "html") >= 0) return "html";
            return "xml";
        }
        if ("{\"[".includes(c) || (c >= "0" && c <= "9")) return "json";
        const w = /^(true|false|null)\n?$/.exec(s.substring(i));
        return w !== null ? "json" : "xmq";
    }
    return "xmq";
}

/** The document of the input, for the print commands. */
function load()
{
    const text = content.startsWith("﻿") ? content.substring(1) : content;
    const detected = detect_content_type(text);
    if (forced !== null && forced !== detected) unsupported("a forced type that is not the detected one");
    const require = createRequire(import.meta.url);
    const xmldom = require("@xmldom/xmldom");
    if (detected === "xml")
    {
        let error = null;
        const parser = new xmldom.DOMParser({
            onError: (level, msg) => { if (level !== "warning" && error === null) error = msg; },
        });
        const doc = parser.parseFromString(text, "text/xml");
        if (error !== null) unsupported("xml that the DOMParser of xmldom rejects: " + error.split("\n")[0]);
        // xmldom keeps the xml declaration as a processing instruction, the DOMParser of a
        // browser does not (a W3C DOM has no node for it), nor does C.
        const first = doc.firstChild;
        if (first !== null && first.nodeType === 7 && first.target === "xml") doc.removeChild(first);
        return doc;
    }
    if (detected !== "xmq") unsupported(detected + " input");
    const xml_parser = new xmldom.DOMParser({
        onError: (level, msg) => { if (level !== "warning" && !/entity not found/.test(msg)) throw new Error(msg); },
    });
    try
    {
        return lib.parse(text, { dom: new xmldom.DOMImplementation(), source, xmlParser: xml_parser });
    }
    catch (e)
    {
        if (e instanceof lib.XMQDomError) unsupported("several root nodes or text outside of the root element, a W3C Document cannot hold them");
        if (!(e instanceof lib.XMQParseError)) throw e;
        process.stderr.write(e.message + "\n");
        process.exit(1);
    }
}

let cmd = args[i] === undefined ? "to-xmq" : args[i];
i++;
// expand-entities before the print command, like xmq FILE expand-entities to-xmq.
let expand = false;
if (cmd === "expand-entities")
{
    expand = true;
    cmd = args[i] === undefined ? "to-xmq" : args[i];
    i++;
    if (cmd !== "to-xmq") unsupported("expand-entities " + cmd);
}

/** Expand the entities of the document like xmq expand-entities, the messages to stderr. */
function expand_entities(doc)
{
    try
    {
        lib.expandEntities(doc, { onWarning: m => process.stderr.write(m) });
    }
    catch (e)
    {
        if (!(e instanceof lib.XmlParseError)) throw e;
        process.stderr.write("xmq: " + e.message + "\n");
        process.exit(1);
    }
}
if (cmd === "tokenize")
{
    if (forced !== null || trim_none) unsupported("tokenize with input options");
    const opt = args[i++];
    const type = opt === "--type=debugtokens" ? "debugtokens" : opt === "--type=debugcontent" ? "debugcontent" : opt === "--type=html" ? "html" : null;
    if (type === null || i < args.length) unsupported("tokenize " + args.slice(i - 1).join(" "));
    try
    {
        process.stdout.write(type === "html" ? lib.tokenizeHtml(content, { source }) : lib.tokenize(content, type, source));
    }
    catch (e)
    {
        if (!(e instanceof lib.XMQParseError)) throw e;
        process.stderr.write(e.message + "\n");
        process.exit(1);
    }
}
else if (cmd === "to-xmq")
{
    const options = {};
    for (; i < args.length; i++)
    {
        const m = /^--indent=([0-9]+)$/.exec(args[i]);
        if (m !== null) options.indent = Number(m[1]);
        else if (args[i] === "--escape-newlines") options.escapeNewlines = true;
        else if (args[i] === "--escape-non-7bit") options.escapeNon7bit = true;
        else if (args[i] === "--escape-tabs") options.escapeTabs = true;
        else if (args[i] === "--prefer-double-quotes") options.preferDoubleQuotes = true;
        else if (args[i] === "--compact") options.compact = true;
        else unsupported("to-xmq " + args[i]);
    }
    const doc = load();
    if (expand) expand_entities(doc);
    if (trim_none) options.trim = false;
    const out = lib.print(doc, options);
    // Like xmq, a final newline after a non empty document.
    process.stdout.write(out === "" ? "" : out + "\n");
}
else
{
    unsupported("the command " + cmd);
}
