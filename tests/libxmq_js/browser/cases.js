// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The results of an xmq case, computed the same way in node and in the browser by
// tests/libxmq_js/test_010_browser.mjs: lib is the package (libxmq for javascript).

/** The results of parse, print, renderHtml, toJson, tokens and tokenizeHtml of the case. */
export function run_xmq(lib, c)
{
    const r = {};
    try
    {
        r.tokens = JSON.stringify(lib.tokens(c.text, { source: c.source }));
        r.tokenize_html = lib.tokenizeHtml(c.text, { source: c.source });
    }
    catch (e)
    {
        r.tokens_error = e instanceof lib.XMQParseError ? e.message + " @" + e.offset : "EXCEPTION " + e;
    }
    let doc;
    try
    {
        doc = lib.parse(c.text, { source: c.source });
    }
    catch (e)
    {
        r.error = e instanceof lib.XMQParseError ? e.message + " @" + e.offset : "EXCEPTION " + e;
        return r;
    }
    try
    {
        r.print = lib.print(doc);
        r.print_indent_2 = lib.print(doc, { indent: 2, escapeNewlines: true });
        r.print_compact = lib.print(doc, { compact: true });
        r.render_html = lib.renderHtml(doc);
        r.json = JSON.stringify(lib.toJson(doc));
    }
    catch (e)
    {
        r.error = "EXCEPTION " + e + "\n" + e.stack;
    }
    return r;
}
