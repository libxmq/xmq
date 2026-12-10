// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// The shared part of the playground pages (playground_convert.html, playground_ixml.html
// and playground_xsl.html). They run the C libxmq compiled to WebAssembly, the npm package
// libxmq, which the page imports through its importmap. libxmq is downloaded when the page
// opens; it is the same url on every page, so the browser downloads it once and then
// revalidates its cached copy.

const $ = (id) => document.getElementById(id);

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
        if (!this.x.xmqParseBufferWithType(doc, text, null, this.x["XMQ_CONTENT_" + type], 0))
        {
            throw new Error(this.x.xmqDocError(doc) ?? "cannot parse " + name);
        }
        return doc;
    }

    /** Parse the text with the ixml grammar. */
    parseIXML(text, grammarText)
    {
        const grammar = this.parse(grammarText, "IXML", "grammar.ixml");
        const doc = this.newDoc("input");
        if (!this.x.xmqParseBufferWithIXML(doc, text, grammar, 0))
        {
            throw new Error(this.x.xmqDocError(doc) ?? "cannot parse the input with the grammar");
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

/** Print the document in the format (eg "XMQ" or "JSON") into the output element. */
function print(x, doc, to, compact, output)
{
    const os = x.xmqNewOutputSettings();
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

/**
 * Start a playground page. The page has the elements output, outname (the name of the
 * output, eg output.json), to (the output format) and compact. run(r) makes the document
 * to print with the Run r. The page is updated when one of the elements in watch changes.
 */
export async function playground(run, watch)
{
    const output = $("output");
    let x = null;

    function update()
    {
        const to = $("to").value;
        $("outname").textContent = "output." + to.toLowerCase();
        if (x === null) return;
        const r = new Run(x);
        try
        {
            print(x, run(r), to, $("compact").checked, output);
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
    }

    for (const id of [...watch, "to", "compact"])
    {
        const el = $(id);
        el.addEventListener(el.tagName === "TEXTAREA" ? "input" : "change", update);
    }
    update();
    showText(output, "Loading libxmq...");
    try
    {
        x = await import("libxmq");
        await x.xmqInit();
    }
    catch (e)
    {
        x = null;
        showText(output, "Cannot load libxmq: " + e, "jserror");
        return;
    }
    update();
}
