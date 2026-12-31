// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// The wasm side of the comparison of the wasm libxmq with the C libxmq
// (tests/libxmq_wasm/test_003_compare.mjs): it runs the cases with the functions of the npm
// package libxmq exactly like tests/libxmq_wasm/driver.c runs them with xmq.h, and writes
// the same text, see driver.c for the cases. Keep the two drivers in step.
//
// It runs in node and in a browser, io gives the files (the ops readfile, tokenizefile,
// xsltfile and xsdfile use the file functions of xmq.h instead, so they run in node only):
//   io.readFile(path)  the bytes of a file (Uint8Array) or null, relative to io.cwd()
//   io.chdir(dir)      the directory of the relative paths
//   io.takeStderr()    what libxmq wrote to stderr since the last call
//
//   runCases(x, cases, io) returns an array of Uint8Array, one per case, where x is the
//   module of the package and cases the lines of the cases file split at tabs.

const encoder = new TextEncoder();

class Out
{
    constructor()
    {
        this.parts = [];
        this.size = 0;
    }

    put(s)
    {
        const b = encoder.encode(String(s));
        this.parts.push(b);
        this.size += b.length;
    }

    bytes(b)
    {
        this.parts.push(b);
        this.size += b.length;
    }

    result()
    {
        const r = new Uint8Array(this.size);
        let i = 0;
        for (const p of this.parts)
        {
            r.set(p, i);
            i += p.length;
        }
        return r;
    }
}

// The file ops use the file functions of xmq.h instead of io, and no settings, that is the
// default loaders.
let useFiles = false;

function load(x, io, path, ct, flags)
{
    if (useFiles)
    {
        const doc = x.xmqNewDoc().doc;
        return { doc, ok: x.xmqParseFileWithType(doc, path, null, ct, flags) === x.XMQ_OK };
    }
    const buf = io.readFile(path.startsWith("file://") ? path.substring(7) : path);
    if (buf === null) return null;
    const doc = x.xmqNewDoc().doc;
    x.xmqSetDocSourceName(doc, path);
    const ok = x.xmqParseBufferWithType(doc, buf, null, ct, flags) === x.XMQ_OK;
    return { doc, ok };
}

function printAs(x, o, doc, name, format, compact)
{
    const os = x.xmqNewOutputSettings().settings;
    x.xmqSetOutputFormat(os, format);
    x.xmqSetCompact(os, compact);
    x.xmqSetupDefaultColors(os);
    const out = { value: null };
    x.xmqSetupPrintMemory(os, out);
    x.xmqPrint(doc, os);
    x.xmqFreeOutputSettings(os);
    o.put("== " + name + "\n");
    o.put(out.value !== null ? out.value : "(no output)");
    o.put("\n");
}

function putStatus(o, what, status)
{
    o.put(what + " " + (typeof status === "boolean" ? (status ? 1 : 0) : status) + "\n");
}

function putError(x, o, doc)
{
    const e = x.xmqDocError(doc);
    o.put("error: " + (e !== null ? e : "(none)") + "\n");
}

function caseRead(x, io, o, f)
{
    if (f.length < 4) { o.put("bad case\n"); return; }
    const r = load(x, io, f[3], Number(f[1]), Number(f[2]));
    if (r === null) { o.put("cannot read\n"); return; }
    putStatus(o, "parse", r.ok);
    putStatus(o, "errno", x.xmqDocErrno(r.doc));
    if (!r.ok)
    {
        putError(x, o, r.doc);
    }
    else
    {
        printAs(x, o, r.doc, "xmq", x.XMQ_CONTENT_XMQ, false);
        printAs(x, o, r.doc, "compact", x.XMQ_CONTENT_XMQ, true);
        printAs(x, o, r.doc, "xml", x.XMQ_CONTENT_XML, false);
        printAs(x, o, r.doc, "html", x.XMQ_CONTENT_HTML, false);
        printAs(x, o, r.doc, "json", x.XMQ_CONTENT_JSON, false);
        printAs(x, o, r.doc, "yaml", x.XMQ_CONTENT_YAML, false);
        printAs(x, o, r.doc, "clines", x.XMQ_CONTENT_CLINES, false);
        printAs(x, o, r.doc, "text", x.XMQ_CONTENT_TEXT, false);
    }
    x.xmqFreeDoc(r.doc);
}

function settings(x, io, o, xsd)
{
    return {
        loader: (_ud, uri) =>
        {
            o.put("[load " + uri + "]\n");
            const r = load(x, io, uri, x.XMQ_CONTENT_DETECT, 0);
            if (r !== null && !r.ok)
            {
                x.xmqFreeDoc(r.doc);
                return null;
            }
            return r === null ? null : r.doc;
        },
        message_callback: xsd
            ? (_ud, message, is_warning) => o.put((is_warning ? "[warning]" : "[message]") + message + "[/message]\n")
            : (_ud, message) => o.put("[message]" + message + "[/message]\n"),
    };
}

// The default loaders can read and write every file.
function files(x)
{
    const permissions = x.xmqNewPermissions().permissions;
    x.xmqPermitReading(permissions, "/");
    x.xmqPermitWriting(permissions, "/");
    return { permissions };
}

function transform(x, io, o, stylesheet, doc)
{
    const rx = x.xmqCompileXslt(stylesheet, useFiles ? files(x) : settings(x, io, o, false));
    putStatus(o, "compile", rx.rc);
    if (rx.rc !== x.XMQ_OK)
    {
        putError(x, o, stylesheet);
        return;
    }
    x.xmqSetXsltParam(rx.xslt, "test", "passed_value", false);
    x.xmqSetXsltParam(rx.xslt, "test2", "passed_value2", false);
    const rd = x.xmqTransform(rx.xslt, doc);
    putStatus(o, "transform", rd.rc);
    if (rd.rc !== x.XMQ_OK)
    {
        putError(x, o, doc);
    }
    else
    {
        const len = { value: 0 };
        const s = x.xmqSaveXsltResult(rx.xslt, rd.doc, len);
        o.put("== result " + len.value + "\n");
        if (s !== null) o.bytes(s);
        o.put("\n");
    }
    if (rd.doc !== null) x.xmqFreeDoc(rd.doc);
    x.xmqFreeXslt(rx.xslt);
}

function caseIxml(x, io, o, f)
{
    if (f.length < 3) { o.put("bad case\n"); return; }
    const g = load(x, io, f[1], x.XMQ_CONTENT_IXML, 0);
    if (g === null) { o.put("cannot read\n"); return; }
    putStatus(o, "grammar", g.ok);
    if (!g.ok)
    {
        putError(x, o, g.doc);
        x.xmqFreeDoc(g.doc);
        return;
    }
    const buf = io.readFile(f[2]);
    if (buf === null) { o.put("cannot read\n"); x.xmqFreeDoc(g.doc); return; }
    const doc = x.xmqNewDoc().doc;
    x.xmqSetDocSourceName(doc, f[2]);
    const ok = x.xmqParseBufferWithIXML(doc, buf, g.doc, 0) === x.XMQ_OK;
    putStatus(o, "parse", ok);
    putStatus(o, "errno", x.xmqDocErrno(doc));
    if (!ok) putError(x, o, doc);
    printAs(x, o, doc, "xmq", x.XMQ_CONTENT_XMQ, false);
    printAs(x, o, doc, "xml", x.XMQ_CONTENT_XML, false);
    if (f.length >= 4 && f[3] !== "")
    {
        const xsl = load(x, io, f[3], x.XMQ_CONTENT_DETECT, 0);
        if (xsl === null) o.put("cannot read\n");
        else
        {
            if (xsl.ok) transform(x, io, o, xsl.doc, doc);
            else putError(x, o, xsl.doc);
            x.xmqFreeDoc(xsl.doc);
        }
    }
    x.xmqFreeDoc(doc);
    x.xmqFreeDoc(g.doc);
}

function caseXslt(x, io, o, f)
{
    if (f.length < 4) { o.put("bad case\n"); return; }
    io.chdir(f[1]);
    const xsl = load(x, io, f[2], x.XMQ_CONTENT_DETECT, 0);
    const xml = load(x, io, f[3], x.XMQ_CONTENT_DETECT, 0);
    if (xsl === null || xml === null) o.put("cannot read\n");
    else
    {
        putStatus(o, "stylesheet", xsl.ok);
        putStatus(o, "input", xml.ok);
        if (!xsl.ok) putError(x, o, xsl.doc);
        else if (!xml.ok) putError(x, o, xml.doc);
        else transform(x, io, o, xsl.doc, xml.doc);
    }
    if (xsl !== null) x.xmqFreeDoc(xsl.doc);
    if (xml !== null) x.xmqFreeDoc(xml.doc);
}

function caseXsd(x, io, o, f)
{
    if (f.length < 4) { o.put("bad case\n"); return; }
    io.chdir(f[1]);
    const xsd = load(x, io, f[2], x.XMQ_CONTENT_DETECT, 0);
    const xml = load(x, io, f[3], x.XMQ_CONTENT_DETECT, 0);
    if (xsd === null || xml === null) o.put("cannot read\n");
    else
    {
        putStatus(o, "schema", xsd.ok);
        putStatus(o, "input", xml.ok);
        if (!xsd.ok) putError(x, o, xsd.doc);
        else if (!xml.ok) putError(x, o, xml.doc);
        else
        {
            const rs = x.xmqCompileXsd(xsd.doc, useFiles ? files(x) : settings(x, io, o, true));
            putStatus(o, "compile", rs.rc);
            if (rs.rc !== x.XMQ_OK) putError(x, o, xsd.doc);
            else
            {
                putStatus(o, "validate", x.xmqValidate(rs.xsd, xml.doc));
                x.xmqFreeXsd(rs.xsd);
            }
        }
    }
    if (xsd !== null) x.xmqFreeDoc(xsd.doc);
    if (xml !== null) x.xmqFreeDoc(xml.doc);
}

function caseTokenize(x, io, o, f)
{
    if (f.length < 2) { o.put("bad case\n"); return; }
    const buf = useFiles ? null : io.readFile(f[1]);
    if (!useFiles && buf === null) { o.put("cannot read\n"); return; }
    const os = x.xmqNewOutputSettings().settings;
    x.xmqSetRenderFormat(os, x.XMQ_RENDER_HTML);
    x.xmqSetupDefaultColors(os);
    const out = { value: null };
    x.xmqSetupPrintMemory(os, out);
    const cb = x.xmqNewParseCallbacks().callbacks;
    x.xmqSetupParseCallbacksColorizeTokens(cb, x.XMQ_RENDER_HTML);
    const state = x.xmqNewParseState(cb, os).state;
    x.xmqSetStateSourceName(state, f[1]);
    const ok = useFiles ? x.xmqTokenizeFile(state, f[1]) : x.xmqTokenizeBuffer(state, buf);
    putStatus(o, "tokenize", ok);
    putStatus(o, "errno", x.xmqStateErrno(state));
    if (!ok)
    {
        const e = x.xmqStateErrorMsg(state);
        o.put("error: " + (e !== null ? e : "(none)") + "\n");
    }
    o.put("== html\n");
    if (out.value !== null) o.put(out.value);
    o.put("\n");
    x.xmqFreeParseState(state);
    x.xmqFreeParseCallbacks(cb);
    x.xmqFreeOutputSettings(os);
}

const OPS = { read: caseRead, ixml: caseIxml, xslt: caseXslt, xsd: caseXsd, tokenize: caseTokenize };

/** Run one case, the fields of its line, and return its output. */
export function runCase(x, io, nr, f)
{
    const o = new Out();
    o.put("\x01case " + nr + "\n");
    const cwd = io.cwd();
    io.takeStderr();
    try
    {
        useFiles = f[0].length > 4 && f[0].endsWith("file");
        const op = OPS[useFiles ? f[0].slice(0, -4) : f[0]];
        if (op === undefined) o.put("unknown case\n");
        else op(x, io, o, f);
    }
    catch (e)
    {
        // The C driver has no exceptions, so this is always a difference.
        o.put("exception: " + (e && e.stack ? e.stack : e) + "\n");
    }
    io.chdir(cwd);
    const err = io.takeStderr();
    if (err !== "")
    {
        o.put("== stderr\n");
        o.put(err);
    }
    return o.result();
}

/** Run the cases, the lines of a cases file split at tabs. */
export function runCases(x, io, cases, first = 0)
{
    return cases.map((f, i) => runCase(x, io, first + i, f));
}
