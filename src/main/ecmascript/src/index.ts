/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/**
 * libxmq for javascript: parse xmq into a W3C DOM, print a DOM as xmq and convert a DOM
 * to json. A port of the Java implementation of libxmq (org.libxmq), which gives the
 * same output as the C implementation.
 */

import { tree_to_document, XMQParseIntoDOM, type XmlTextParser } from "./dom.js";
import { print_xmq, type PrintOptions } from "./printer.js";
import { render_html, render_html_style, tokenize_html, type RenderHtmlOptions, type TokenizeHtmlOptions } from "./render.js";
import { json_value, type JsonOptions, type JsonValue } from "./json.js";
import { markXmqSource } from "./marks.js";
import { expand_entities, type ExpandEntitiesOptions } from "./xmlentities.js";

export { ParseErrorCode, parseErrorToString, XMQParseError } from "./errors.js";
export { tokenize, type TokenizeType } from "./tokens.js";
export { XMQDomError, type XmlTextParser } from "./dom.js";
export { entityName, attrParts, doctypeText, type AttrPart } from "./marks.js";
export { type PrintOptions } from "./printer.js";
export { type HtmlColorOptions, type RenderHtmlOptions, type TokenizeHtmlOptions } from "./render.js";
export { type JsonOptions, type JsonValue } from "./json.js";
export { type ExpandEntitiesOptions } from "./xmlentities.js";
export { XmlParseError } from "./xmlparser.js";

/**
 * A DOM implementation, the methods that parse uses: document.implementation of a
 * browser, or eg the DOMImplementation of @xmldom/xmldom or jsdom. D is its document type.
 */
export interface DOMImplementationLike<D = Document>
{
    createDocument(namespace: string | null, qualifiedName: string, doctype?: null): D;
    createDocumentType(qualifiedName: string, publicId: string, systemId: string): object;
}

/**
 * A DOM node, of the browser or of another DOM implementation (eg @xmldom/xmldom), whose
 * types are not the DOM types of typescript. The nodes must have the W3C DOM api.
 */
export interface DOMNodeLike
{
    readonly nodeType: number;
}

/** The options of parse. */
export interface ParseOptions
{
    /**
     * The DOM implementation that creates the document. In a browser the default is
     * document.implementation, node has no DOM: pass eg new DOMImplementation() of
     * @xmldom/xmldom.
     */
    dom?: DOMImplementationLike<unknown>;
    /** Where the xmq comes from, eg a file name, used in the error messages. Default "-". */
    source?: string;
    /**
     * Parses the xml fragments embedded in xmq (<b>bold</b>), default a new DOMParser
     * if there is one (a browser). Without one an embedded fragment is an error.
     */
    xmlParser?: XmlTextParser;
    /**
     * The implicit root element, like the --root option of the xmq command line: unless
     * the first element of the xmq has this name, it and everything after it is placed
     * inside a new root element with this name. Needed for xmq with several elements at
     * the top level, eg a = 1 b = 2, since a W3C Document has only one root element.
     */
    root?: string;
}

/** The DOM implementation of the options, or of the browser. */
function implementation(options: ParseOptions): DOMImplementation
{
    if (options.dom !== undefined) return options.dom as unknown as DOMImplementation;
    const g = globalThis as { document?: Document };
    if (g.document !== undefined && g.document.implementation !== undefined) return g.document.implementation;
    throw new Error("libxmq: there is no DOM, pass a DOMImplementation as the dom option (eg from @xmldom/xmldom)");
}

/** The xml parser of the options, or a DOMParser of the browser, or null. */
function xml_parser(options: ParseOptions): XmlTextParser | null
{
    if (options.xmlParser !== undefined) return options.xmlParser;
    const g = globalThis as { DOMParser?: new () => XmlTextParser };
    // The DOMParser of the browser.
    return g.DOMParser !== undefined ? new g.DOMParser() : null;
}

/**
 * Parse xmq into a new W3C Document.
 *
 * Entity references (eg &nbsp;) become text nodes whose text is the entity, which the
 * library remembers (see entityName), since a W3C DOM cannot store entity references.
 * @param xmq The xmq text.
 * @param options The DOM implementation, the source name for errors, the xml parser for
 *        embedded xml, the implicit root.
 * @returns The document, of the type of the DOM implementation (Document in a browser).
 * @throws XMQParseError If the xmq cannot be parsed, with the same message as the C xmq.
 * @throws XMQDomError If the content cannot be stored in a Document, eg two root
 *         elements or text outside of the root element (give the root option).
 * @throws Error If there is no DOM implementation (node without the dom option).
 */
export function parse<D = Document>(xmq: string, options: ParseOptions & { dom?: DOMImplementationLike<D> } = {}): D
{
    // The syntax errors need no DOM.
    const p = new XMQParseIntoDOM(xml_parser(options), options.root ?? null);
    const source = options.source ?? "-";
    p.parse(xmq, source);
    const doc = tree_to_document(p.doc_, implementation(options));
    // For expandEntities: the source of the messages, the size for the amplification limit.
    markXmqSource(doc, source, new TextEncoder().encode(xmq).length);
    return doc as unknown as D;
}

/**
 * Print a DOM node as xmq, like xmq FILE to-xmq: a document or a fragment with all its
 * nodes, or a single node with its descendants, with compact: true in the compact form on
 * one line. The text nodes that parse created for entities are printed as entities. A DOM
 * that parse did not
 * make, eg the page of a browser, is printed trimmed like xmq trims the xml and html it
 * reads (see PrintOptions.trim), the elements of html with their lower case localName.
 * A cdata section is text, one text with the text and cdata nodes next to it.
 * @param node The document, fragment, element or other node.
 * @param options The indentation, the escapes and compact, as the to-xmq options of xmq.
 * @returns The xmq text, without a final newline.
 */
export function print(node: DOMNodeLike, options: PrintOptions = {}): string
{
    return print_xmq(node as Node, options);
}

/**
 * Render a DOM node as syntax colored xmq in html, like xmq FILE render-html --nostyle:
 * the xmq that print gives (the same options), inside a
 * `<pre class="xmq xmq_auto">`, every part in an element of its kind, eg
 * `<xmqEN>car</xmqEN>` for an element name, `<xmqC>` a comment, `<xmqQ>` a quote. The
 * colors come from the style sheet of renderHtmlStyle, add it once to the page. With the
 * option page: true the result is a whole html page with the style sheet, like
 * xmq FILE render-html.
 * @param node The document, fragment, element or other node.
 * @param options The options of print, and theme, bg, id, class and page.
 * @returns The html, without a final newline.
 * @throws Error If the theme is not valid.
 */
export function renderHtml(node: DOMNodeLike, options: RenderHtmlOptions = {}): string
{
    return render_html(node as Node, options);
}

/**
 * The css of the html rendering, like xmq render-html --onlystyle: the colors of the
 * theme for the dark and the light background, following the preference of the browser
 * (prefers-color-scheme) for the class xmq_auto, forced for xmq_dark and xmq_light. Put
 * it in a `<style>` element of the page that shows the result of renderHtml.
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
 * page. The text is only tokenized, not built into a DOM, so it needs no DOM and embedded
 * xml is not parsed (it is colored as a value).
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
 * Expand the entities declared in the doctype of a document that parse made, like xmq
 * FILE expand-entities (xmqExpandEntities in C). The document is changed: every reference
 * to an entity declared in the internal subset, eg &logo; for
 * <!ENTITY logo "<b>xmq</b>">, also inside an attribute value, is replaced by its
 * replacement text parsed as xml content (text, elements, comments...), at the place of
 * the reference, so the namespaces in scope there are used. The references inside the
 * replacement text are expanded too. Character references (&#65;), undeclared entities
 * (eg &nbsp; without a declaration) and external entities are kept. Adjacent texts are
 * merged. The limits are those of C (libxml2): an entity loop, more than 19 nested
 * entities, or an expansion beyond 1MB and five times the size of the xmq is an error;
 * the references expanded before the error stay expanded. A document without a doctype
 * that parse read is not changed.
 * @param doc The document.
 * @param options The source name of the messages and a receiver of the warnings.
 * @throws XmlParseError If the doctype cannot be parsed or an entity cannot be expanded,
 *         the message is the one xmq prints after "xmq: ", eg "Detected an entity
 *         reference loop".
 */
export function expandEntities(doc: DOMNodeLike, options: ExpandEntitiesOptions = {}): void
{
    expand_entities(doc as unknown as Document, options);
}

/**
 * Convert a DOM node to a javascript value with the json conventions of xmq, the value of
 * the json that xmq FILE to-json prints: eg car { model = Volvo year = 1999 } gives
 * { _: "car", model: "Volvo", year: 1999 }. The root element name is "_", attributes are
 * "_name", repeated names get [n], text among elements is "|", a comment "//". Numbers
 * become numbers, true false null become booleans and null. A DOM that parse did not make
 * is trimmed like print trims it. Where xmq prints text that is not one json value: a
 * comment, text or entity at the top or in an array is an object with its key, eg
 * { "//": "comment" }, and several values at the top (eg a processing instruction before
 * the root element) are an array.
 * @param node The document, fragment or element.
 * @param options trim, onWarning.
 * @returns The value, undefined for an empty document.
 */
export function toJson(node: DOMNodeLike, options: JsonOptions = {}): JsonValue | undefined
{
    return json_value(node as Node, options);
}

/**
 * Parse xmq and convert it to a javascript value, toJson(parse(xmq, options), options).
 * @param xmq The xmq text.
 * @param options The options of parse and of toJson.
 * @returns The value, undefined for empty xmq.
 * @throws XMQParseError, XMQDomError, Error Like parse.
 */
export function xmqToJson(xmq: string, options: ParseOptions & JsonOptions = {}): JsonValue | undefined
{
    return json_value(parse(xmq, options) as unknown as Node, options);
}
