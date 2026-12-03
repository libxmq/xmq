/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/**
 * libxmq for javascript: a small library for editors that support xmq. It parses xmq
 * (with the same error messages as the C xmq), pretty prints it as xmq, renders it as
 * syntax colored html, converts it to json and splits the source into tokens for syntax
 * coloring. It has no dependencies and needs no DOM. The parsed document is opaque, there
 * is no api to walk or change it (doc/DECISIONS.md D23). Embedded xml (<...> in xmq) is
 * parsed like C does, so a text that is xml is read too. A port of the Java
 * implementation of libxmq (org.libxmq), which gives the same output as the C
 * implementation.
 */

import { parse_xmq } from "./parse.js";
import { print_xmq, type PrintOptions } from "./printer.js";
import { render_html, render_html_style, tokenize_html, type RenderHtmlOptions, type TokenizeHtmlOptions } from "./render.js";
import { json_value, type JsonOptions, type JsonValue } from "./json.js";
import { token_list, type XMQToken } from "./tokens.js";
import { check_doc, type XMQDoc } from "./xmqdoc.js";

export { ParseErrorCode, parseErrorToString, XMQParseError } from "./errors.js";
export { type XMQToken, type XMQTokenKind } from "./tokens.js";
export { type PrintOptions } from "./printer.js";
export { type HtmlColorOptions, type RenderHtmlOptions, type TokenizeHtmlOptions } from "./render.js";
export { type JsonOptions, type JsonValue } from "./json.js";
export { XMQDoc } from "./xmqdoc.js";

/** The options of parse. */
export interface ParseOptions
{
    /** Where the xmq comes from, eg a file name, used in the error messages. Default "-". */
    source?: string;
}

/**
 * Parse xmq into a document. A document can hold several nodes at the top, eg a = 1 b = 2,
 * and keeps the entity references (eg &nbsp;), the comments, the doctype and the
 * namespace prefixes as they were written. Embedded xml (eg a { <b>x</b> }) is parsed
 * like the C xmq parses it: each fragment is an xml document whose root element is
 * added, after the comments and processing instructions before it; its whitespace-only
 * text between elements is dropped (libxml2 NOBLANKS) and a cdata section is text. So xml
 * text (one root element, after an optional xml declaration and doctype, which are
 * dropped, and comments) parses too, eg
 * parse("<car><model>Volvo</model></car>") prints as car { model = Volvo }.
 * @param xmq The xmq text.
 * @param options The source name for the error messages.
 * @returns The document.
 * @throws XMQParseError If the xmq cannot be parsed, with the same message as the C xmq.
 *         Embedded xml that is not well formed is "error parsing xml" at its <.
 */
export function parse(xmq: string, options: ParseOptions = {}): XMQDoc
{
    return parse_xmq(xmq, options.source ?? "-");
}

/**
 * Print a document as xmq, like xmq FILE to-xmq: pretty printed with the indentation of
 * the options, or with compact: true in the compact form on one line.
 * @param doc The document.
 * @param options The indentation, the escapes and compact, as the to-xmq options of xmq.
 * @returns The xmq text, without a final newline.
 * @throws TypeError If doc is not a document made by parse.
 */
export function print(doc: XMQDoc, options: PrintOptions = {}): string
{
    return print_xmq(check_doc(doc, "print"), options);
}

/**
 * Render a document as syntax colored xmq in html, like xmq FILE render-html --nostyle:
 * the xmq that print gives (the same options), inside a `<pre class="xmq xmq_auto">`,
 * every part in an element of its kind, eg `<xmqEN>car</xmqEN>` for an element name,
 * `<xmqC>` a comment, `<xmqQ>` a quote. The colors come from the style sheet of
 * renderHtmlStyle, add it once to the page. With the option page: true the result is a
 * whole html page with the style sheet, like xmq FILE render-html.
 * @param doc The document.
 * @param options The options of print, and theme, bg, id, class and page.
 * @returns The html, without a final newline.
 * @throws Error If the theme is not valid.
 * @throws TypeError If doc is not a document made by parse.
 */
export function renderHtml(doc: XMQDoc, options: RenderHtmlOptions = {}): string
{
    return render_html(check_doc(doc, "renderHtml"), options);
}

/**
 * The css of the html rendering, like xmq render-html --onlystyle: the colors of the
 * theme for the dark and the light background, following the preference of the browser
 * (prefers-color-scheme) for the class xmq_auto, forced for xmq_dark and xmq_light. Put
 * it in a `<style>` element of the page that shows the result of renderHtml or
 * tokenizeHtml.
 * @param options The theme.
 * @returns The css.
 * @throws Error If the theme is not valid.
 */
export function renderHtmlStyle(options: RenderHtmlOptions = {}): string
{
    return render_html_style(options);
}

/**
 * Syntax color an xmq text without pretty printing it, like xmq FILE tokenize --type=html:
 * the text exactly as it is (its whitespace, comments and quoting), every token in an
 * element of its kind inside a `<pre class="xmq xmq_auto">`, the same elements as
 * renderHtml. The colors come from the style sheet of renderHtmlStyle, add it once to the
 * page.
 * @param xmq The xmq text.
 * @param options The source for the error messages, and theme, bg, id and class.
 * @returns The html.
 * @throws XMQParseError If the xmq cannot be tokenized, the same message as xmq.
 * @throws Error If the text is xml, html or json, or the theme is not valid.
 */
export function tokenizeHtml(xmq: string, options: TokenizeHtmlOptions = {}): string
{
    return tokenize_html(xmq, options);
}

/**
 * The tokens of an xmq text, for syntax coloring in an editor: every part of the text in
 * order, whitespace and comments included, with its kind and its position, the same
 * tokens as xmq FILE tokenize --type=debugtokens. The positions start and end are UTF-16
 * code units (string indexes), the positions of editors; line and column are those of the
 * error messages.
 * @param xmq The xmq text.
 * @param options The source name for the error messages.
 * @returns The tokens.
 * @throws XMQParseError If the xmq cannot be tokenized, the same message as xmq. The
 *         error has the offset of the error, for a mark in the editor.
 */
export function tokens(xmq: string, options: ParseOptions = {}): XMQToken[]
{
    return token_list(xmq, options.source ?? "-");
}

/**
 * Convert a document to a javascript value with the json conventions of xmq, the value of
 * the json that xmq FILE to-json prints: eg car { model = Volvo year = 1999 } gives
 * { _: "car", model: "Volvo", year: 1999 }. The root element name is "_", attributes are
 * "_name", repeated names get [n], text among elements is "|", a comment "//". Numbers
 * become numbers, true false null become booleans and null. Where xmq prints text that is
 * not one json value: a comment, text or entity at the top or in an array is an object
 * with its key, eg { "//": "comment" }, and several values at the top (eg a processing
 * instruction before the root element) are an array.
 * @param doc The document.
 * @param options onWarning.
 * @returns The value, undefined for an empty document.
 * @throws TypeError If doc is not a document made by parse.
 */
export function toJson(doc: XMQDoc, options: JsonOptions = {}): JsonValue | undefined
{
    return json_value(check_doc(doc, "toJson"), options);
}
