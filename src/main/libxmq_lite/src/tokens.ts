/* libxmq - Copyright (C) 2025-2026 Fredrik Öhrström (spdx: MIT) */

/**
 * The tokens of an xmq text as printed by xmq :tokenize --type=debugtokens and
 * --type=debugcontent: a port of the Java XMQParseIntoTokens.
 */

import { XMQParser } from "./parser.js";
import { xmq_quote_as_c } from "./text.js";
import { findQuoteStartStop, trimQuoteContent } from "./trim.js";

/** The kinds of token output. */
export type TokenizeType = "debugtokens" | "debugcontent";

/** XMQParseIntoTokens: collects the token output in a string instead of printing it. */
export class XMQParseIntoTokens extends XMQParser
{
    private debug_tokens_ = false;
    private debug_content_ = false;
    private out_ = "";

    constructor(type: TokenizeType)
    {
        super();
        if (type === "debugtokens") this.debug_tokens_ = true;
        else this.debug_content_ = true;
    }

    /** The output so far. */
    output(): string
    {
        return this.out_;
    }

    protected setup(): void
    {
        this.out_ = "";
    }

    /** A token as [name "text" line:col]. */
    private token(name: string, start_line: number, start_col: number, start: number, stop: number): void
    {
        if (this.debug_tokens_)
        {
            this.out_ += "[" + name + " " + xmq_quote_as_c(this.buffer_, start, stop, true) + " " + start_line + ":" + start_col + "]";
        }
    }

    /** The trimmed content of a quote as {quote "text"}. */
    private quote_content(start: number, stop: number): void
    {
        if (this.debug_content_)
        {
            // First remove the surrounding ' or ", then the incidental whitespace.
            const [s, e] = findQuoteStartStop(this.buffer_, start, stop);
            const q = trimQuoteContent(this.buffer_, s, e);
            this.out_ += "{quote " + xmq_quote_as_c(q, 0, q.length, true) + "}";
        }
    }

    /** A text value as {value "text"}. */
    private value_content(start: number, stop: number): void
    {
        if (this.debug_content_)
        {
            this.out_ += "{value " + xmq_quote_as_c(this.buffer_, start, stop, true) + "}";
        }
    }

    protected do_whitespace(l: number, c: number, start: number, stop: number): void { this.token("whitespace", l, c, start, stop); }

    protected do_quote(l: number, c: number, start: number, stop: number): void
    {
        this.token("quote", l, c, start, stop);
        this.quote_content(start, stop);
    }

    protected do_element_value_quote(l: number, c: number, start: number, stop: number): void
    {
        this.token("element_value_quote", l, c, start, stop);
        this.quote_content(start, stop);
    }

    protected do_element_value_compound_quote(l: number, c: number, start: number, stop: number): void
    {
        this.token("element_value_compound_quote", l, c, start, stop);
        // Like C debug_content_quote, also used for compound quotes.
        this.quote_content(start, stop);
    }

    protected do_attr_value_quote(l: number, c: number, start: number, stop: number): void
    {
        this.token("attr_value_quote", l, c, start, stop);
        this.quote_content(start, stop);
    }

    protected do_attr_value_compound_quote(l: number, c: number, start: number, stop: number): void
    {
        this.token("attr_value_compound_quote", l, c, start, stop);
        this.quote_content(start, stop);
    }

    protected do_entity(l: number, c: number, start: number, stop: number): void { this.token("entity", l, c, start, stop); }
    protected do_element_value_entity(l: number, c: number, start: number, stop: number): void { this.token("element_value_entity", l, c, start, stop); }
    protected do_element_value_compound_entity(l: number, c: number, start: number, stop: number): void { this.token("element_value_compound_entity", l, c, start, stop); }
    protected do_attr_value_entity(l: number, c: number, start: number, stop: number): void { this.token("attr_value_entity", l, c, start, stop); }
    protected do_attr_value_compound_entity(l: number, c: number, start: number, stop: number): void { this.token("attr_value_compound_entity", l, c, start, stop); }

    protected do_comment(l: number, c: number, start: number, stop: number): void
    {
        this.token("comment", l, c, start, stop);
        if (this.debug_content_)
        {
            // Like C debug_content_comment, xmq_un_comment removes the comment markers
            // and the incidental whitespace.
            const q = this.xmq_un_comment(start, stop);
            this.out_ += "{comment " + xmq_quote_as_c(q, 0, q.length, true) + "}";
        }
    }

    protected do_comment_continuation(l: number, c: number, start: number, stop: number): void
    {
        this.token("comment_continuation", l, c, start, stop);
        if (this.debug_content_)
        {
            const q = this.xmq_un_comment(start, stop);
            this.out_ += "{comment_continuation " + xmq_quote_as_c(q, 0, q.length, true) + "}";
        }
    }

    protected do_element_key(l: number, c: number, start: number, stop: number): void { this.token("element_key", l, c, start, stop); }
    protected do_element_name(l: number, c: number, start: number, stop: number): void { this.token("element_name", l, c, start, stop); }
    protected do_element_ns(l: number, c: number, start: number, stop: number): void { this.token("element_ns", l, c, start, stop); }
    protected do_apar_left(l: number, c: number, start: number, stop: number): void { this.token("apar_left", l, c, start, stop); }
    protected do_apar_right(l: number, c: number, start: number, stop: number): void { this.token("apar_right", l, c, start, stop); }
    protected do_cpar_left(l: number, c: number, start: number, stop: number): void { this.token("cpar_left", l, c, start, stop); }
    protected do_cpar_right(l: number, c: number, start: number, stop: number): void { this.token("cpar_right", l, c, start, stop); }
    protected do_brace_left(l: number, c: number, start: number, stop: number): void { this.token("brace_left", l, c, start, stop); }
    protected do_brace_right(l: number, c: number, start: number, stop: number): void { this.token("brace_right", l, c, start, stop); }
    protected do_equals(l: number, c: number, start: number, stop: number): void { this.token("equals", l, c, start, stop); }

    protected do_equals_done(): void
    {
        // An empty token, only used for popping in the DOM parser.
    }

    protected do_attr_value_text(l: number, c: number, start: number, stop: number): void
    {
        this.token("attr_value_text", l, c, start, stop);
        this.value_content(start, stop);
    }

    protected do_element_value_text(l: number, c: number, start: number, stop: number): void
    {
        this.token("element_value_text", l, c, start, stop);
        this.value_content(start, stop);
    }

    protected do_ns_declaration(l: number, c: number, start: number, stop: number): void { this.token("ns_declaration", l, c, start, stop); }
    protected do_attr_key(l: number, c: number, start: number, stop: number): void { this.token("attr_key", l, c, start, stop); }
    protected do_ns_colon(l: number, c: number, start: number, stop: number): void { this.token("ns_colon", l, c, start, stop); }
    // The whole embedded xml fragment is one token, like C.
    protected do_embedded_xml(start: number, stop: number): void { this.token("embedded_xml", this.line_, this.col_, start, stop); }
    protected do_attr_ns(l: number, c: number, start: number, stop: number): void { this.token("attr_ns", l, c, start, stop); }
}

/**
 * The token output of xmq :tokenize --type=debugtokens or --type=debugcontent, with the
 * final newline that the command line prints.
 * @throws XMQParseError If the xmq cannot be parsed.
 */
export function tokenize(xmq: string, type: TokenizeType, source: string = "-"): string
{
    const t = new XMQParseIntoTokens(type);
    t.parse(xmq, source);
    return t.output() + "\n";
}

/**
 * The kind of a token, the names of xmq :tokenize --type=debugtokens (the C token
 * callbacks). The value kinds tell where the text is: an element value (key = value), an
 * attribute value, or inside a compound value ( ... ). An embedded xml fragment (eg
 * <b>x</b>) is one token, embedded_xml.
 */
export type XMQTokenKind =
    | "whitespace"
    | "comment" | "comment_continuation"
    | "element_ns" | "element_name" | "element_key"
    | "attr_ns" | "attr_key" | "ns_declaration" | "ns_colon"
    | "equals" | "apar_left" | "apar_right" | "cpar_left" | "cpar_right" | "brace_left" | "brace_right"
    | "quote" | "element_value_quote" | "element_value_compound_quote" | "attr_value_quote" | "attr_value_compound_quote"
    | "entity" | "element_value_entity" | "element_value_compound_entity" | "attr_value_entity" | "attr_value_compound_entity"
    | "element_value_text" | "attr_value_text"
    | "embedded_xml";

/** A token of an xmq text. */
export interface XMQToken
{
    /** The kind of token. */
    kind: XMQTokenKind;
    /** The position of the first character in the text, in UTF-16 code units (a string index). */
    start: number;
    /** The position after the last character, in UTF-16 code units. */
    end: number;
    /** The line of the first character, the first line is 1. */
    line: number;
    /** The column of the first character in characters (code points), the first column is 1. */
    column: number;
}

/** Collects the tokens as XMQToken objects. */
class XMQParseIntoTokenList extends XMQParser
{
    tokens: XMQToken[] = [];

    protected setup(): void
    {
        this.tokens = [];
    }

    private t(kind: XMQTokenKind, line: number, column: number, start: number, end: number): void
    {
        this.tokens.push({ kind, start, end, line, column });
    }

    protected do_whitespace(l: number, c: number, s: number, e: number): void { this.t("whitespace", l, c, s, e); }
    protected do_quote(l: number, c: number, s: number, e: number): void { this.t("quote", l, c, s, e); }
    protected do_element_value_quote(l: number, c: number, s: number, e: number): void { this.t("element_value_quote", l, c, s, e); }
    protected do_element_value_compound_quote(l: number, c: number, s: number, e: number): void { this.t("element_value_compound_quote", l, c, s, e); }
    protected do_attr_value_quote(l: number, c: number, s: number, e: number): void { this.t("attr_value_quote", l, c, s, e); }
    protected do_attr_value_compound_quote(l: number, c: number, s: number, e: number): void { this.t("attr_value_compound_quote", l, c, s, e); }
    protected do_entity(l: number, c: number, s: number, e: number): void { this.t("entity", l, c, s, e); }
    protected do_element_value_entity(l: number, c: number, s: number, e: number): void { this.t("element_value_entity", l, c, s, e); }
    protected do_element_value_compound_entity(l: number, c: number, s: number, e: number): void { this.t("element_value_compound_entity", l, c, s, e); }
    protected do_attr_value_entity(l: number, c: number, s: number, e: number): void { this.t("attr_value_entity", l, c, s, e); }
    protected do_attr_value_compound_entity(l: number, c: number, s: number, e: number): void { this.t("attr_value_compound_entity", l, c, s, e); }
    protected do_comment(l: number, c: number, s: number, e: number): void { this.t("comment", l, c, s, e); }
    protected do_comment_continuation(l: number, c: number, s: number, e: number): void { this.t("comment_continuation", l, c, s, e); }
    protected do_element_key(l: number, c: number, s: number, e: number): void { this.t("element_key", l, c, s, e); }
    protected do_element_name(l: number, c: number, s: number, e: number): void { this.t("element_name", l, c, s, e); }
    protected do_element_ns(l: number, c: number, s: number, e: number): void { this.t("element_ns", l, c, s, e); }
    protected do_apar_left(l: number, c: number, s: number, e: number): void { this.t("apar_left", l, c, s, e); }
    protected do_apar_right(l: number, c: number, s: number, e: number): void { this.t("apar_right", l, c, s, e); }
    protected do_cpar_left(l: number, c: number, s: number, e: number): void { this.t("cpar_left", l, c, s, e); }
    protected do_cpar_right(l: number, c: number, s: number, e: number): void { this.t("cpar_right", l, c, s, e); }
    protected do_brace_left(l: number, c: number, s: number, e: number): void { this.t("brace_left", l, c, s, e); }
    protected do_brace_right(l: number, c: number, s: number, e: number): void { this.t("brace_right", l, c, s, e); }
    protected do_equals(l: number, c: number, s: number, e: number): void { this.t("equals", l, c, s, e); }
    // Not a token in C.
    protected do_equals_done(): void { }
    protected do_attr_value_text(l: number, c: number, s: number, e: number): void { this.t("attr_value_text", l, c, s, e); }
    protected do_element_value_text(l: number, c: number, s: number, e: number): void { this.t("element_value_text", l, c, s, e); }
    protected do_ns_declaration(l: number, c: number, s: number, e: number): void { this.t("ns_declaration", l, c, s, e); }
    protected do_attr_key(l: number, c: number, s: number, e: number): void { this.t("attr_key", l, c, s, e); }
    protected do_ns_colon(l: number, c: number, s: number, e: number): void { this.t("ns_colon", l, c, s, e); }
    // The whole embedded xml fragment is one token, like C.
    protected do_embedded_xml(s: number, e: number): void { this.t("embedded_xml", this.line_, this.col_, s, e); }
    protected do_attr_ns(l: number, c: number, s: number, e: number): void { this.t("attr_ns", l, c, s, e); }
}

/** The tokens of an xmq text, see the tokens function of index.ts. */
export function token_list(xmq: string, source: string): XMQToken[]
{
    const t = new XMQParseIntoTokenList();
    t.parse(xmq, source);
    return t.tokens;
}
