/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/**
 * Syntax coloring without pretty printing: the xmq text as it is, with every token wrapped
 * in the html of its color, like xmq FILE :tokenize --type=html. A port of the Java
 * XMQParseIntoColoredTokens (the C tokenize_* callbacks of
 * xmqSetupParseCallbacksColorizeTokens), for html only.
 */

import { XMQParser } from "./parser.js";
import { XMQColor, type XMQTheme } from "./theme.js";

/** XMQParseIntoColoredTokens: collects the colored tokens in a string. */
export class XMQParseIntoColoredTokens extends XMQParser
{
    out = "";

    constructor(private readonly theme: XMQTheme)
    {
        super();
    }

    /** XMQParseIntoColoredTokens.token, C tokenize_html: pre, the escaped token text, post. */
    private token(color: XMQColor, start: number, stop: number): void
    {
        const ts = this.theme.getStringsFor(color);
        if (ts !== null && ts.pre !== null) this.out += ts.pre;
        this.write_safe_html(start, stop);
        if (ts !== null && ts.post !== null) this.out += ts.post;
    }

    /** XMQParseIntoColoredTokens.writeSafeHtml, C write_safe_html. */
    private write_safe_html(start: number, stop: number): void
    {
        for (let i = start; i < stop; ++i)
        {
            const c = this.buffer_[i];
            if (c === "&") this.out += "&amp;";
            else if (c === "<") this.out += "&lt;";
            else if (c === ">") this.out += "&gt;";
            else if (c === "\"") this.out += "&quot;";
            else this.out += c;
        }
    }

    protected do_whitespace(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_whitespace, start, stop); }
    protected do_quote(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_quote, start, stop); }
    protected do_element_value_quote(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_value_quote, start, stop); }
    protected do_element_value_compound_quote(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_value_compound_quote, start, stop); }
    protected do_attr_value_quote(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_attr_value_quote, start, stop); }
    protected do_attr_value_compound_quote(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_attr_value_compound_quote, start, stop); }
    protected do_entity(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_entity, start, stop); }
    protected do_element_value_entity(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_value_entity, start, stop); }
    protected do_element_value_compound_entity(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_value_compound_entity, start, stop); }
    protected do_attr_value_entity(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_attr_value_entity, start, stop); }
    protected do_attr_value_compound_entity(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_attr_value_compound_entity, start, stop); }
    protected do_comment(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_comment, start, stop); }
    protected do_comment_continuation(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_comment_continuation, start, stop); }
    protected do_element_key(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_key, start, stop); }
    protected do_element_name(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_name, start, stop); }
    protected do_element_ns(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_ns, start, stop); }
    protected do_apar_left(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_apar_left, start, stop); }
    protected do_apar_right(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_apar_right, start, stop); }
    protected do_cpar_left(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_cpar_left, start, stop); }
    protected do_cpar_right(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_cpar_right, start, stop); }
    protected do_brace_left(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_brace_left, start, stop); }
    protected do_brace_right(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_brace_right, start, stop); }
    protected do_equals(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_equals, start, stop); }
    // Not a token in C, nothing is printed.
    protected do_equals_done(): void { }
    protected do_attr_value_text(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_attr_value_text, start, stop); }
    protected do_element_value_text(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_element_value_text, start, stop); }
    protected do_ns_declaration(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_ns_declaration, start, stop); }
    protected do_attr_key(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_attr_key, start, stop); }
    protected do_ns_colon(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_ns_colon, start, stop); }
    // The whole embedded xml fragment is one token, grey like C.
    protected do_embedded_xml(start: number, stop: number): void { this.token(XMQColor.COLOR_embedded_xml, start, stop); }
    protected do_attr_ns(_l: number, _c: number, start: number, stop: number): void { this.token(XMQColor.COLOR_attr_ns, start, stop); }
}

/**
 * Java Cli.isXmqContent, like C xmqDetectContentType: neither xml or html (starts with <)
 * nor json. Only xmq can be tokenized.
 */
export function is_xmq_content(content: string): boolean
{
    if (content.startsWith("﻿")) content = content.substring(1);
    let i = 0;
    while (i < content.length && " \t\n\r".includes(content[i])) i++;
    if (i < content.length && content[i] === "<") return false;
    return !is_json(content, i);
}

/** Java Main.is_json: the content at i starts like json. */
function is_json(content: string, i: number): boolean
{
    if (i >= content.length) return false;
    const c = content[i];
    if (c === "{" || c === "\"" || c === "[" || (c >= "0" && c <= "9")) return true;
    const l = c === "t" || c === "n" ? 4 : c === "f" ? 5 : 0;
    if (l === 0 || i + l > content.length) return false;
    const w = content.substring(i, i + l);
    if (w !== "true" && w !== "false" && w !== "null") return false;
    return i + l === content.length || (content[i + l] === "\n" && i + l + 1 === content.length);
}

/**
 * Java Cli.colorTokens for --type=html: the colored tokens inside the content strings of
 * the theme (the pre).
 */
export function color_tokens(xmq: string, source: string, theme: XMQTheme): string
{
    const t = new XMQParseIntoColoredTokens(theme);
    t.out = theme.content?.pre ?? "";
    t.parse(xmq, source);
    return t.out + (theme.content?.post ?? "");
}
