// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// The shared part of the playground pages (playground_convert.html, playground_ixml.html
// and playground_xsl.html) and of the live examples of the ixml tutorial (ixml/index.html). They run the C libxmq compiled to WebAssembly, the npm package
// libxmq, which the page imports through its importmap. libxmq is downloaded when the page
// opens; it is the same url on every page, so the browser downloads it once and then
// revalidates its cached copy.

import { colorEditor } from "./editor.js";

const $ = (id) => document.getElementById(id);

let loading = null;

/** Import and initialize libxmq once, every caller gets the same promise. */
function loadLibxmq()
{
    if (loading === null)
    {
        loading = import("libxmq").then(async (x) => { await x.xmqInit(); return x; });
    }
    return loading;
}

/** Show a text (an error, or a format that is not colored) in the output element. */
function showText(output, text, cls)
{
    const pre = document.createElement("pre");
    if (cls) pre.className = cls;
    pre.textContent = text;
    output.replaceChildren(pre);
}

/**
 * The context of one run: the documents and the xslt it creates are freed afterwards,
 * the messages of xslt are collected for the error text.
 */
class Run
{
    constructor(x)
    {
        this.x = x;
        this.docs = [];
        this.xslts = [];
        this.messages = "";
    }

    /** A new empty document that is freed after the run. */
    newDoc(name)
    {
        const doc = this.x.xmqNewDoc().doc;
        this.x.xmqSetDocSourceName(doc, name);
        this.docs.push(doc);
        return doc;
    }

    /** Parse the text as the content type (eg "XML" or "DETECT"), the error text is thrown. */
    parse(text, type, name)
    {
        const doc = this.newDoc(name);
        if (this.x.xmqParseBufferWithType(doc, text, null, this.x["XMQ_CONTENT_" + type], 0) !== this.x.XMQ_OK)
        {
            throw new Error(this.x.xmqDocError(doc) ?? "cannot parse " + name);
        }
        return doc;
    }

    /**
     * Parse the text with the ixml grammar. When the text does not match the grammar the
     * result is, as on the command line, a document with ixml:state="failed" that says why.
     * A grammar with %error recovers (like xmq --ixml-recover), so that it can be tried here.
     */
    parseIXML(text, grammarText)
    {
        const grammar = this.parse(grammarText, "IXML", "grammar.ixml");
        const doc = this.newDoc("input");
        if (this.x.xmqParseBufferWithIXML(doc, text, grammar, this.x.XMQ_FLAG_IXML_TRY_TO_RECOVER) !== this.x.XMQ_OK)
        {
            const e = this.x.xmqDocError(doc);
            if (e) throw new Error(e);
        }
        return doc;
    }

    /** Transform the document with the stylesheet (xslq or xslt). */
    transform(doc, stylesheetText)
    {
        const x = this.x;
        const stylesheet = this.parse(stylesheetText, "DETECT", "transform.xslq");
        const rx = x.xmqCompileXslt(stylesheet, {
            loader: () => null,
            message_callback: (ud, m) => { this.messages += m; },
        });
        if (rx.status !== x.XMQ_OK) throw new Error(x.xmqDocError(stylesheet) ?? this.messages);
        this.xslts.push(rx.xslt);
        const rd = x.xmqTransform(rx.xslt, doc);
        if (rd.status !== x.XMQ_OK) throw new Error(x.xmqDocError(doc) ?? this.messages);
        this.docs.push(rd.doc);
        return rd.doc;
    }

    free()
    {
        for (const xslt of this.xslts) this.x.xmqFreeXslt(xslt);
        for (const doc of this.docs) this.x.xmqFreeDoc(doc);
    }
}

/**
 * Print the document into the output element in the format of an output select, eg "XMQ",
 * "XMQ_COMPACT" or "JSON".
 */
function print(x, doc, format, output)
{
    const compact = format.endsWith("_COMPACT");
    const to = format.replace("_COMPACT", "");
    const os = x.xmqNewOutputSettings().settings;
    try
    {
        x.xmqSetOutputFormat(os, x["XMQ_CONTENT_" + to]);
        x.xmqSetCompact(os, compact);
        const colored = to === "XMQ" || to === "HTMQ";
        if (colored)
        {
            // As xmq :render-html --theme=lightbg --nostyle, colored by xmq.css.
            x.xmqSetRenderFormat(os, x.XMQ_RENDER_HTML);
            x.xmqSetRenderRaw(os, true);
            x.xmqSetRenderTheme(os, "lightbg");
            x.xmqSetColorMode(os, x.XMQ_BG_LIGHT);
        }
        x.xmqSetupDefaultColors(os);
        const out = { value: null };
        x.xmqSetupPrintMemory(os, out);
        x.xmqPrint(doc, os);
        if (colored) output.innerHTML = out.value ?? "";
        else showText(output, out.value ?? "");
    }
    finally
    {
        x.xmqFreeOutputSettings(os);
    }
}

/** The name of the output for the value of an output select, eg output.xmq for XMQ_COMPACT. */
function outName(format)
{
    return "output." + format.replace("_COMPACT", "").toLowerCase();
}

/** The output formats that can be read back as input, by the swap button. */
const READABLE = ["XMQ", "HTMQ", "XML", "HTML", "JSON", "YAML"];

/**
 * Start a playground page. The page has the elements output, outname (the name of the
 * output, eg output.json) and to (the output select). run(r) makes the document to print
 * with the Run r. The page is updated when one of the elements in watch changes.
 * A page that converts the textarea input in the format of the select from can also have
 * a button swap, which moves the output to the input and the formats the other way.
 */
export async function playground(run, watch)
{
    const output = $("output");
    let x = null;
    // The format of the printed document as it was read (the detected one), eg "JSON",
    // or null when the output is an error.
    let readAs = null;

    function update()
    {
        const to = $("to").value;
        $("outname").textContent = outName(to);
        readAs = null;
        if (x === null)
        {
            updateSwap();
            return;
        }
        const r = new Run(x);
        try
        {
            const doc = run(r);
            print(x, doc, to, output);
            const type = x.xmqGetOriginalContentType(doc);
            const name = Object.keys(x).find((k) => k.startsWith("XMQ_CONTENT_") && x[k] === type);
            readAs = name ? name.substring("XMQ_CONTENT_".length) : "DETECT";
        }
        catch (e)
        {
            // The xslt messages, unless they already are the error text.
            const text = String(e.message ?? e);
            showText(output, text + (r.messages !== "" && text !== r.messages ? "\n" + r.messages : ""), "jserror");
        }
        finally
        {
            r.free();
        }
        updateSwap();
    }

    /** The swap button works when there is an output that can be read back. */
    function updateSwap()
    {
        const swap = $("swap");
        if (!swap) return;
        const to = $("to").value.replace("_COMPACT", "");
        swap.disabled = readAs === null || !READABLE.includes(to);
        swap.title = swap.disabled ? "This output cannot be read back as input"
                                   : "Swap: the output becomes the input";
    }

    /** Move the output to the input, its format to from, and the input format to to. */
    function swapInputOutput()
    {
        if ($("swap").disabled) return;
        const to = $("to").value.replace("_COMPACT", "");
        const from = $("from").value === "DETECT" ? readAs : $("from").value;
        // The format first, so that the input is colored as that format.
        $("from").value = to;
        $("input").value = output.textContent;
        if ([...$("to").options].some((o) => o.value === from)) $("to").value = from;
        update();
    }

    if ($("swap")) $("swap").addEventListener("click", swapInputOutput);
    for (const id of [...watch, "to"])
    {
        const el = $(id);
        // A textarea, or the editor of editor.js that replaces one, is updated as you type.
        el.addEventListener(el.tagName === "TEXTAREA" || el.isContentEditable ? "input" : "change", update);
    }
    update();
    showText(output, "Loading libxmq...");
    try
    {
        x = await loadLibxmq();
    }
    catch (e)
    {
        showText(output, "Cannot load libxmq: " + e, "jserror");
        return;
    }
    update();
}

/** The token elements of the highlighting grammars and their nested tokens as spans. */
function tokensToSpans(el, into)
{
    for (const n of el.childNodes)
    {
        if (n.nodeType === Node.TEXT_NODE)
        {
            into.appendChild(document.createTextNode(n.data));
        }
        else if (n.nodeType === Node.ELEMENT_NODE)
        {
            const span = document.createElement("span");
            span.className = n.localName;
            tokensToSpans(n, span);
            into.appendChild(span);
        }
    }
}

const grammars = new Map();

/** Load the highlighting grammar at the url once, every caller gets the same promise. */
function loadGrammar(url)
{
    if (!grammars.has(url))
    {
        grammars.set(url, Promise.all([loadLibxmq(), fetch(url).then((r) => r.ok ? r.text() : Promise.reject(new Error(url)))])
            .then(([x, text]) =>
            {
                const g = x.xmqNewDoc().doc;
                if (x.xmqParseBufferWithType(g, text, null, x.XMQ_CONTENT_IXML, 0) !== x.XMQ_OK)
                {
                    const e = x.xmqDocError(g);
                    x.xmqFreeDoc(g);
                    throw new Error(e ?? "cannot load " + url);
                }
                return g;
            }));
    }
    return grammars.get(url);
}

/**
 * The text parsed with the highlighting grammar, as spans with the names of the tokens as
 * classes, or null when the parse fails.
 */
function colorWith(x, grammar, text)
{
    const doc = x.xmqNewDoc().doc;
    let xml = null;
    try
    {
        if (x.xmqParseBufferWithIXML(doc, text, grammar, 0) !== x.XMQ_OK) return null;
        const os = x.xmqNewOutputSettings().settings;
        try
        {
            x.xmqSetOutputFormat(os, x.XMQ_CONTENT_XML);
            x.xmqSetCompact(os, true);
            x.xmqSetupDefaultColors(os);
            const out = { value: null };
            x.xmqSetupPrintMemory(os, out);
            x.xmqPrint(doc, os);
            xml = out.value;
        }
        finally
        {
            x.xmqFreeOutputSettings(os);
        }
    }
    finally
    {
        x.xmqFreeDoc(doc);
    }
    if (!xml) return null;
    const root = new DOMParser().parseFromString(xml, "application/xml").documentElement;
    if (root.localName === "parsererror" || root.getAttributeNS("http://invisiblexml.org/NS", "state") === "failed")
    {
        return null;
    }
    const fragment = document.createDocumentFragment();
    tokensToSpans(root, fragment);
    // The colored text must be the text exactly, eg an ambiguous parse has its text
    // more than once (xmq:ambiguous), then it is not colored.
    return fragment.textContent === text ? fragment : null;
}

/**
 * A highlighter for the editor of editor.js: it parses the text with the highlighting
 * grammar at the url (eg resources/ixml-hilit.ixml, a copy of library/lang/ixml-hilit.ixml)
 * and returns the tokens as spans with their names as classes, eg span(class=keyword),
 * colored by the code .keyword rules of site.css. Until libxmq and the grammar are loaded,
 * or when the parse fails, color returns null and the text is shown without colors.
 */
export function hilit(url)
{
    let x = null;
    let grammar = null;
    const ready = Promise.all([loadLibxmq(), loadGrammar(url)]).then(([lx, g]) => { x = lx; grammar = g; });
    return { ready, color: (text) => grammar === null ? null : colorWith(x, grammar, text) };
}

/** The highlighting grammars of the content types, the others are not colored. */
const HILIT_GRAMMARS =
{
    XMQ: "resources/xmq-hilit.ixml",
    HTMQ: "resources/xmq-hilit.ixml",
    XML: "resources/xml-hilit.ixml",
    HTML: "resources/xml-hilit.ixml",
};

/**
 * A highlighter for the editor of editor.js that colors the text by its content type: the
 * value of the select (eg XML, or DETECT), or with no select (null) always DETECT, where
 * xmqDetectContentType picks the type from the text. xmq and htmq are colored with
 * lang/xmq-hilit, xml and html with lang/xml-hilit, json and yaml are not colored. A
 * grammar is loaded when it is needed first.
 */
export function hilitByType(select)
{
    let x = null;
    const loaded = new Map();
    const listeners = [];
    const changed = () => { for (const fn of listeners) fn(); };
    const ready = loadLibxmq().then((lx) => { x = lx; });
    if (select) select.addEventListener("change", changed);

    function color(text)
    {
        if (x === null) return null;
        let type = select ? select.value : "DETECT";
        if (type === "DETECT")
        {
            const ct = x.xmqDetectContentType(text);
            type = Object.keys(HILIT_GRAMMARS).find((k) => x["XMQ_CONTENT_" + k] === ct);
        }
        const url = HILIT_GRAMMARS[type];
        if (!url) return null;
        if (!loaded.has(url))
        {
            loaded.set(url, null);
            loadGrammar(url).then((g) => { loaded.set(url, g); changed(); }, () => {});
        }
        const grammar = loaded.get(url);
        return grammar === null ? null : colorWith(x, grammar, text);
    }

    return { ready, color, listen: (fn) => listeners.push(fn) };
}

/**
 * Make every element with the class ixmlex a live example: its textarea.grammar and
 * textarea.input become editors of editor.js, the grammar colored by lang/ixml-hilit, and
 * are parsed as you type and the tree is printed into its div.output, in
 * the format of its select.to, with the name of the output in its .outname. A select
 * with the id all, if the page has one, sets the format of every example.
 */
export async function ixmlExamples()
{
    const examples = [...document.querySelectorAll(".ixmlex")];
    let x = null;
    // The grammars are colored with lang/ixml-hilit, the inputs have no known format.
    const ixml = hilit("resources/ixml-hilit.ixml");
    for (const ex of examples)
    {
        colorEditor(ex.querySelector("textarea.grammar"), ixml);
        colorEditor(ex.querySelector("textarea.input"), null);
    }

    function update(ex)
    {
        const output = ex.querySelector(".output");
        const to = ex.querySelector("select.to").value;
        ex.querySelector(".outname").textContent = outName(to);
        if (x === null) return;
        const r = new Run(x);
        try
        {
            const doc = r.parseIXML(ex.querySelector(".input").value, ex.querySelector(".grammar").value);
            print(x, doc, to, output);
        }
        catch (e)
        {
            showText(output, String(e.message ?? e), "jserror");
        }
        finally
        {
            r.free();
        }
    }

    for (const ex of examples)
    {
        for (const t of ex.querySelectorAll(".grammar, .input")) t.addEventListener("input", () => update(ex));
        ex.querySelector("select.to").addEventListener("change", () => update(ex));
        update(ex);
        showText(ex.querySelector(".output"), "Loading libxmq...");
    }
    const all = $("all");
    if (all)
    {
        all.addEventListener("change", () =>
        {
            for (const ex of examples)
            {
                ex.querySelector("select.to").value = all.value;
                update(ex);
            }
        });
    }
    try
    {
        x = await loadLibxmq();
    }
    catch (e)
    {
        for (const ex of examples) showText(ex.querySelector(".output"), "Cannot load libxmq: " + e, "jserror");
        return;
    }
    for (const ex of examples) update(ex);
}
