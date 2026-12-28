/* This file is ported from libxml2 (parser.c and SAX2.c).
   libxml2 is covered by the following notice (from libxml2/Copyright):

 Copyright (C) 1998-2012 Daniel Veillard.  All Rights Reserved.
 Copyright (C) The Libxml2 Contributors.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is fur-
nished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FIT-
NESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
*/

/**
 * An xml parser that behaves like the libxml2 parser called by the C version of xmq
 * (xmlReadMemory with XML_PARSE_NOCDATA | XML_PARSE_NONET, and optionally
 * XML_PARSE_NOBLANKS). A port of the Java XmlParser (org.libxmq.imp.xml), with the same
 * names and control flow, of the parts that embedded xml in xmq needs (C
 * parse_xmq_embedded_xml parses the fragment as a document with no_cdata and no_blanks):
 *
 * - the xml declaration;
 * - the doctype with its internal subset: entity, element, attribute list and notation
 *   declarations, comments, pis and parameter entity references, with the same errors;
 * - content: elements with attributes and namespaces, text, character references,
 *   entity references, comments, pis and cdata sections (always merged into the text,
 *   like NOCDATA).
 *
 * Entity references are never expanded, a reference to a declared entity becomes an
 * entity node. The parser builds the tree of tree.ts. Where the C and Java versions
 * differ, this follows C (parts/xml_parser.c), the source of truth: the blanks
 * heuristic is the one of C xml_are_blanks. Not ported: encodings (the text is already a string, the
 * encoding of the xml declaration is not used), DTDATTR, the line numbers of the nodes,
 * and the limit on the length of a text (10MB in C).
 */

import { TAttr, TDocument, TElement, TNode, TNs, XML_NS } from "./tree.js";
import { parse_uri } from "./xmluri.js";
import { utf8_decode, utf8_encode } from "./text.js";

/** libxml2 XML_INTERNAL_GENERAL_ENTITY */
export const INTERNAL_GENERAL = 1;
/** libxml2 XML_EXTERNAL_GENERAL_PARSED_ENTITY */
export const EXTERNAL_GENERAL_PARSED = 2;
/** libxml2 XML_EXTERNAL_GENERAL_UNPARSED_ENTITY */
export const EXTERNAL_GENERAL_UNPARSED = 3;
/** libxml2 XML_INTERNAL_PARAMETER_ENTITY */
export const INTERNAL_PARAMETER = 4;
/** libxml2 XML_EXTERNAL_PARAMETER_ENTITY */
export const EXTERNAL_PARAMETER = 5;

/** An entity declaration (Java XmlEntityDecl). */
export class XmlEntityDecl
{
    /**
     * @param name The entity name.
     * @param etype The entity type, eg INTERNAL_GENERAL.
     * @param external_id The public id or null.
     * @param system_id The system id or null.
     * @param content The value with the character references expanded, the notation of an
     *        unparsed entity, or null.
     * @param orig The literal value as written, without quotes, or null.
     */
    constructor(readonly name: string, readonly etype: number, readonly external_id: string | null,
                readonly system_id: string | null, readonly content: string | null, readonly orig: string | null)
    {
    }
}

/** A declaration of the internal subset other than an entity (Java XmlDtdDecl). */
export interface XmlDtdDecl
{
    kind: "element" | "attribute" | "notation" | "pe_ref" | "comment" | "pi";
    name: string;
    text: string;
}

/** The doctype with its internal subset (Java XmlDtd). */
export class XmlDtd
{
    readonly entities = new Map<string, XmlEntityDecl>();
    readonly pentities = new Map<string, XmlEntityDecl>();
    readonly decls: XmlDtdDecl[] = [];
    readonly notations: XmlDtdDecl[] = [];
    /** True if the internal subset had parameter entity references. */
    has_pe_refs = false;

    constructor(readonly name: string, readonly external_id: string | null, readonly system_id: string | null)
    {
    }

    /** XmlDtd.addEntity (libxml2 xmlAddDocEntity): the first declaration wins. */
    addEntity(e: XmlEntityDecl): XmlEntityDecl | null
    {
        const m = e.etype === INTERNAL_PARAMETER || e.etype === EXTERNAL_PARAMETER ? this.pentities : this.entities;
        if (m.has(e.name)) return null;
        m.set(e.name, e);
        return e;
    }

    /** XmlDtd.addNotation: a redeclared notation is ignored. */
    addNotation(d: XmlDtdDecl): void
    {
        for (const n of this.notations)
        {
            if (n.name === d.name) return;
        }
        this.notations.push(d);
    }

    /** A general entity declaration, or null. */
    getEntity(name: string): XmlEntityDecl | null
    {
        return this.entities.get(name) ?? null;
    }

    /** A parameter entity declaration, or null. */
    getParameterEntity(name: string): XmlEntityDecl | null
    {
        return this.pentities.get(name) ?? null;
    }
}

/** The document that the parser works on (the parts of Java XmlDocument it uses). */
export class XmlDoc
{
    /** The tree, a TDocument for a document. */
    readonly node: TNode = new TDocument();
    dtd: XmlDtd | null = null;
    /** 1 for standalone="yes", 0 for "no", -1 if not declared. */
    standalone = -1;

    /** XmlDocument.getEntity: a general entity of the internal subset. */
    getEntity(name: string): XmlEntityDecl | null
    {
        return this.dtd === null ? null : this.dtd.getEntity(name);
    }
}

/**
 * An error of the xml parser (Java XmlParseException). The message is the message of
 * libxml2, eg "Detected an entity reference loop", which xmq prints after "xmq: ". The
 * context is the full report, like libxml2 prints it: source:line: parser error : message,
 * the line of the input and a ^ under the position.
 */
export class XmlParseError extends Error
{
    /** The full report with the source, the line and the ^. */
    readonly context: string;
    /** The line of the error in the parsed text, the first line is 1. */
    readonly line: number;

    constructor(message: string, context: string, line: number)
    {
        super(message);
        this.name = "XmlParseError";
        this.context = context;
        this.line = line;
    }
}

/** The maximum size of a formatted message (with its terminating zero), like libxml2 MAX_ERR_MSG_SIZE. */
const MAX_MSG = 64000;

/**
 * XmlInput.limit: the UTF-8 bytes of a message truncated like libxml2 xmlStrVASPrintf, at
 * most MAX_MSG - 1 bytes, not ending with a partial UTF-8 sequence.
 */
function limit(m: Uint8Array): Uint8Array
{
    if (m.length < MAX_MSG) return m;
    let i = MAX_MSG - 1;
    while (i > 0)
    {
        // Break after ASCII.
        if (m[i - 1] < 0x80) break;
        i -= 1;
        // Break before non-ASCII.
        if (m[i] >= 0xc0) break;
    }
    return m.subarray(0, i);
}

/** The length in bytes of the UTF-8 sequence starting with b, 0 if b cannot start one. */
function utf8_length_of(s: Uint8Array, k: number): number
{
    const c = s[k];
    if (c < 0x80) return 1;
    if (c < 0xc2) return 0;
    const n = c < 0xe0 ? 2 : c < 0xf0 ? 3 : c < 0xf5 ? 4 : 0;
    if (n === 0 || k + n > s.length) return 0;
    for (let j = 1; j < n; j++)
    {
        if ((s[k + j] & 0xc0) !== 0x80) return 0;
    }
    return n;
}

/**
 * XmlInput.format (libxml2 xmlParserPrintFileContextInternal): a message with source
 * context: source:line: kind : msg, then at most 80 bytes of the line around pos, never
 * splitting a UTF-8 character, and a ^ under pos. pos is a byte offset of s.
 */
function format(source: string, kind: string, msg: string, s: Uint8Array, pos: number): [string, number]
{
    const m = limit(utf8_encode(msg));
    const len = s.length;
    if (pos > len) pos = len;
    let line = 1;
    for (let k = 0; k < pos; k++) if (s[k] === 0x0a) line++;
    const out: number[] = [];
    const push = (b: Uint8Array) => { for (const x of b) out.push(x); };
    push(utf8_encode(source + ":" + line + ": " + kind + " : "));
    push(m);
    if (m.length === 0 || m[m.length - 1] !== 0x0a) out.push(0x0a);
    const at = (k: number) => k < len ? s[k] : 0;
    const size = 80;
    let cur = pos;
    // Skip backwards over any end of lines.
    while (cur > 0 && (at(cur) === 0x0a || at(cur) === 0x0d)) cur--;
    let n = 0;
    // Search backwards for the beginning of the line (to max size).
    while (n < size && cur > 0 && at(cur) !== 0x0a && at(cur) !== 0x0d)
    {
        cur--;
        n++;
    }
    if (n > 0 && (at(cur) === 0x0a || at(cur) === 0x0d))
    {
        cur++;
    }
    else
    {
        // Skip over continuation bytes.
        while (cur < pos && (at(cur) & 0xc0) === 0x80) cur++;
    }
    let col = pos - cur;
    // Search forward for the end of the line (to max size), whole characters only.
    const start = cur;
    n = 0;
    while (at(cur) !== 0 && at(cur) !== 0x0a && at(cur) !== 0x0d)
    {
        const d = utf8_length_of(s, cur);
        if (d === 0 || n + d > size) break;
        cur += d;
        n += d;
    }
    // The column can only point to the end of the buffer if there is space for the marker.
    if (col >= n) col = n < size ? n : size - 1;
    push(s.subarray(start, start + n));
    out.push(0x0a);
    for (let k = 0; k < col; k++) out.push(s[start + k] === 0x09 ? 0x09 : 0x20);
    out.push(0x5e);
    out.push(0x0a);
    return [utf8_decode(new Uint8Array(out)), line];
}

/**
 * C xml_find_declared_encoding: the encoding="..." of a leading xml declaration, looked
 * for in its first 1024 characters (bytes in C, the declaration is ascii), or null.
 */
function find_declared_encoding(s: string): string | null
{
    if (s.length < 6 || !s.startsWith("<?xml") || !XmlParser.is_blank(s.charAt(5))) return null;
    const end = Math.min(s.length, 1024);
    for (let k = 5; k + 1 < end; k++)
    {
        if (s.charAt(k) === "?" && s.charAt(k + 1) === ">") return null;
        if (k + 8 < end && s.startsWith("encoding", k))
        {
            let j = k + 8;
            while (j < end && XmlParser.is_blank(s.charAt(j))) j++;
            if (j >= end || s.charAt(j) !== "=") return null;
            j++;
            while (j < end && XmlParser.is_blank(s.charAt(j))) j++;
            if (j >= end || (s.charAt(j) !== "\"" && s.charAt(j) !== "'")) return null;
            const q = s.charAt(j++);
            const start = j;
            while (j < end && s.charAt(j) !== q) j++;
            if (j >= end) return null;
            return s.substring(start, j);
        }
    }
    return null;
}

/** An open element (Java XmlParser.Open). */
class Open
{
    /** The name has a namespace prefix. */
    prefixed = false;
    /** The element declares namespaces, it is in ns_open_. */
    declares = false;

    constructor(readonly e: TElement, readonly qname: string, readonly line: number)
    {
    }
}

/** An entity reference in an attribute value (Java XmlParser.EntityName). */
interface EntityName
{
    entity: string;
}

/** A part of an attribute value: text, or an entity reference. */
type ValuePart = string | EntityName;

/** An attribute as written in a start tag (Java XmlParser.RawAttr). */
class RawAttr
{
    prefix: string | null = null;
    local = "";
    value: ValuePart[] = [];
    pos = 0;
    /** After the value, where libxml2 reports problems with the value. */
    end = 0;
    /** A namespace declaration that is not kept (an error was reported). */
    ns_skip = false;

    qname(): string
    {
        return this.prefix === null ? this.local : this.prefix + ":" + this.local;
    }
}

const XML_NS_URI = "http://www.w3.org/XML/1998/namespace";
const XMLNS_NS_URI = "http://www.w3.org/2000/xmlns/";

/** At most this many nested elements, like the max_depth of xml_parser.c (libxml2 has 256). */
const MAX_DEPTH = 10000;

/** The namespaces in scope where a content chunk is parsed (Java ns_below_.searchNs). */

/** The xml parser (Java XmlParser). */
export class XmlParser
{
    readonly s: string;
    readonly source_: string;
    i = 0;
    doc_: XmlDoc = new XmlDoc();
    /** The current parent, the document or an element. */
    node_: TNode;
    in_subset_ = false;
    has_external_subset_ = false;
    has_pe_refs_ = false;
    /** The xml:space stack, -1 default, 1 preserve, 0 default declared, -2 mixed content. */
    readonly space_: number[] = [];
    /**
     * The declared attribute types, "element\u0001attr" -> true for CDATA, false for other
     * types whose values are normalized (the first declaration wins, libxml2 attsSpecial).
     */
    readonly attr_cdata_ = new Map<string, boolean>();
    /**
     * The namespace declarations defaulted in the dtd, element qname -> list of [attribute
     * qname, value], like libxml2 attsDefault (only xmlns attributes without DTDATTR).
     */
    readonly att_defaults_ = new Map<string, [string, string][]>();
    /** Receives the formatted warnings and recoverable errors, null to drop them. */
    messages_: ((message: string) => void) | null = null;
    /** Drop the ignorable blank text nodes, like XML_PARSE_NOBLANKS (C no_blanks). */
    no_blanks_ = false;
    /** The encoding of the xml declaration if the parser does not support it. */
    private unsupported_encoding_: string | null = null;

    // The UTF-8 bytes of s, for error messages whose positions are in bytes like C.
    private u8_: Uint8Array | null = null;
    // The first character of the input that is not an xml char. Like libxml2 the parser
    // reports it where it finds it, in the words of the construct it is in.
    has_bad_ = false;
    bad_pos_ = 0;
    bad_cp_ = 0;

    /**
     * @param content The text.
     * @param source The source name used in the messages.
     * @param eol End of line handling like C xml_normalize_eol: \r\n and \r become \n,
     *        for a document and the replacement text of an entity (an input of its own),
     *        not for the scan of an attribute value.
     * @param check_chars Find the first character that is not an xml char, like C
     *        xml_parser_prepare_input does for a document.
     */
    constructor(content: string, source: string | null, eol: boolean, check_chars: boolean)
    {
        let c = content;
        if (check_chars)
        {
            // C xml_parser_prepare_input: the encoding of the xml declaration. The text is
            // the UTF-8 of the xmq, ISO-8859-1 reads its bytes as characters.
            const enc = find_declared_encoding(c);
            if (enc !== null)
            {
                const e = enc.toUpperCase();
                if (e === "ISO-8859-1" || e === "LATIN1" || e === "ISO_8859-1" || e === "ISO-LATIN-1" || e === "L1")
                {
                    const b = utf8_encode(c);
                    let t = "";
                    for (let k = 0; k < b.length; k += 8192) t += String.fromCharCode(...b.subarray(k, k + 8192));
                    c = t;
                }
                else if (!(e === "UTF-8" || e === "UTF8" || e === "US-ASCII" || e === "ASCII" || e === "UTF-16" || e === "UTF16"))
                {
                    this.unsupported_encoding_ = enc;
                }
            }
        }
        if (eol && c.indexOf("\r") >= 0) c = c.replace(/\r\n?/g, "\n");
        if (check_chars)
        {
            for (let k = 0; k < c.length; )
            {
                const cp = c.codePointAt(k)!;
                if (!XmlParser.is_xml_char(cp))
                {
                    this.has_bad_ = true;
                    this.bad_pos_ = k;
                    this.bad_cp_ = cp;
                    break;
                }
                k += cp > 0xffff ? 2 : 1;
            }
        }
        this.s = c;
        this.source_ = source ?? "noname.xml";
        this.node_ = this.doc_.node;
    }

    // ---------------------------------------------------------------- errors

    // Cache for line_at, like C, so that line numbers are not quadratic.
    private line_pos_ = 0;
    private line_no_ = 1;

    line_at(pos: number): number
    {
        const end = Math.min(pos, this.s.length);
        if (end < this.line_pos_)
        {
            this.line_pos_ = 0;
            this.line_no_ = 1;
        }
        for (let k = this.line_pos_; k < end; k++)
        {
            if (this.s.charCodeAt(k) === 0x0a) this.line_no_++;
        }
        this.line_pos_ = end;
        return this.line_no_;
    }

    /** The byte offset in the UTF-8 of s of the char index pos. */
    byte_pos(pos: number): number
    {
        const end = Math.min(pos, this.s.length);
        let n = 0;
        for (let k = 0; k < end; k++)
        {
            const c = this.s.charCodeAt(k);
            if (c < 0x80) n++;
            else if (c < 0x800) n += 2;
            else if (c >= 0xd800 && c <= 0xdbff && k + 1 < end) { n += 4; k++; }
            else n += 3;
        }
        return n;
    }

    /** Format a message with source context like libxml2. */
    format_error(kind: string, msg: string, pos: number): [string, number]
    {
        if (this.u8_ === null) this.u8_ = utf8_encode(this.s);
        return format(this.source_, kind, msg, this.u8_, this.byte_pos(pos));
    }

    /** Report a non fatal message, like the parse message callback of C. */
    message(kind: string, msg: string, pos: number): void
    {
        if (this.messages_ === null) return;
        this.messages_(this.format_error(kind, msg, pos)[0]);
    }

    /** A fatal error at pos (default the current position), to be thrown. */
    fatal(msg: string, pos: number = this.i, kind: string = "parser error"): XmlParseError
    {
        if (this.has_bad_ && pos > this.bad_pos_)
        {
            // The invalid character was passed by a construct that does not check for it.
            this.has_bad_ = false;
            kind = "parser error";
            msg = this.bad_message();
            pos = this.bad_pos_;
        }
        const [full, line] = this.format_error(kind, msg, pos);
        return new XmlParseError(msg, full, line);
    }

    bad_message(): string
    {
        return "Char 0x" + this.bad_cp_.toString(16).toUpperCase() + " out of allowed range";
    }

    // ---------------------------------------------------------------- char classes

    static is_blank(c: string): boolean
    {
        return c === " " || c === "\t" || c === "\n" || c === "\r";
    }

    static is_name_start_char(c: number): boolean
    {
        return (c >= 0x61 && c <= 0x7a) || (c >= 0x41 && c <= 0x5a) || c === 0x5f || c === 0x3a
            || (c >= 0xC0 && c <= 0xD6) || (c >= 0xD8 && c <= 0xF6) || (c >= 0xF8 && c <= 0x2FF)
            || (c >= 0x370 && c <= 0x37D) || (c >= 0x37F && c <= 0x1FFF) || (c >= 0x200C && c <= 0x200D)
            || (c >= 0x2070 && c <= 0x218F) || (c >= 0x2C00 && c <= 0x2FEF) || (c >= 0x3001 && c <= 0xD7FF)
            || (c >= 0xF900 && c <= 0xFDCF) || (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
    }

    static is_name_char(c: number): boolean
    {
        return XmlParser.is_name_start_char(c) || (c >= 0x30 && c <= 0x39) || c === 0x2d || c === 0x2e || c === 0xB7
            || (c >= 0x300 && c <= 0x36F) || (c >= 0x203F && c <= 0x2040);
    }

    static is_xml_char(c: number): boolean
    {
        return c === 0x9 || c === 0xA || c === 0xD || (c >= 0x20 && c <= 0xD7FF)
            || (c >= 0xE000 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0x10FFFF);
    }

    // ---------------------------------------------------------------- scanning helpers

    eof(): boolean
    {
        return this.i >= this.s.length;
    }

    /** The current character, "" at the end (Java returns 0). */
    cur(): string
    {
        return this.i < this.s.length ? this.s.charAt(this.i) : "";
    }

    nxt(n: number): string
    {
        return this.i + n < this.s.length ? this.s.charAt(this.i + n) : "";
    }

    at(t: string): boolean
    {
        return this.s.startsWith(t, this.i);
    }

    skip_blanks(): boolean
    {
        const start = this.i;
        while (this.i < this.s.length && XmlParser.is_blank(this.s.charAt(this.i))) this.i++;
        return this.i > start;
    }

    private cp_at(k: number): number
    {
        return this.s.codePointAt(k)!;
    }

    /** Parse a Name, returns null if no name starts here. */
    parse_name(): string | null
    {
        if (this.eof()) return null;
        let c = this.cp_at(this.i);
        if (!XmlParser.is_name_start_char(c)) return null;
        const start = this.i;
        this.i += c > 0xffff ? 2 : 1;
        while (this.i < this.s.length)
        {
            c = this.cp_at(this.i);
            if (!XmlParser.is_name_char(c)) break;
            this.i += c > 0xffff ? 2 : 1;
        }
        return this.s.substring(start, this.i);
    }

    /** Parse an NCName, ie a name without colons. */
    parse_ncname(): string | null
    {
        if (this.eof()) return null;
        let c = this.cp_at(this.i);
        if (!XmlParser.is_name_start_char(c) || c === 0x3a) return null;
        const start = this.i;
        this.i += c > 0xffff ? 2 : 1;
        while (this.i < this.s.length)
        {
            c = this.cp_at(this.i);
            if (!XmlParser.is_name_char(c) || c === 0x3a) break;
            this.i += c > 0xffff ? 2 : 1;
        }
        return this.s.substring(start, this.i);
    }

    /** Parse an Nmtoken. */
    parse_nmtoken(): string | null
    {
        const start = this.i;
        while (this.i < this.s.length)
        {
            const c = this.cp_at(this.i);
            if (!XmlParser.is_name_char(c)) break;
            this.i += c > 0xffff ? 2 : 1;
        }
        if (this.i === start) return null;
        return this.s.substring(start, this.i);
    }

    /** Do not report malformed QNames (end tags report them themselves). */
    private qname_quiet_ = false;
    /** The last QName parsed was malformed. */
    private qname_malformed_ = false;

    qname_malformed(name: string): void
    {
        // Like libxml2 xmlParseQNameHashed, reported where the name ends.
        this.qname_malformed_ = true;
        if (!this.qname_quiet_) this.message("namespace error", "Failed to parse QName '" + name + "'", this.i);
    }

    /** Parse a QName, returns [prefix, local] where prefix can be null, or null if no name. */
    parse_qname(): [string | null, string] | null
    {
        const start = this.i;
        this.qname_malformed_ = false;
        const l = this.parse_ncname();
        if (l === null)
        {
            // Names starting with a colon are accepted by libxml2 as plain names.
            const n = this.parse_name();
            if (n === null) return null;
            this.qname_malformed(n);
            return [null, n];
        }
        if (this.cur() === ":")
        {
            this.i++;
            const l2 = this.parse_ncname();
            if (l2 === null || this.cur() === ":")
            {
                // Not a valid QName, treat the whole thing as a name.
                this.i = start;
                const n = this.parse_name()!;
                this.qname_malformed(n);
                return [null, n];
            }
            return [l, l2];
        }
        return [null, l];
    }

    // ---------------------------------------------------------------- document

    /**
     * Parse a document (Java parse_document) without an xml declaration, the parser of
     * the doctype of xmq: C parses "<!DOCTYPE " + text + "><foo></foo>".
     */
    parse_document(): XmlDoc
    {
        this.node_ = this.doc_.node;
        if (this.unsupported_encoding_ !== null)
        {
            const enc = this.unsupported_encoding_;
            throw this.fatal("Unsupported encoding: " + enc, this.s.indexOf(enc) + enc.length + 1);
        }
        if (this.eof())
        {
            throw this.fatal("Document is empty");
        }
        if (this.at("<?xml") && XmlParser.is_blank(this.nxt(5)))
        {
            this.parse_xml_decl();
        }
        this.parse_misc();
        if (this.at("<!DOCTYPE"))
        {
            this.parse_doctype_decl();
            this.parse_misc();
        }
        if (this.eof() || this.cur() !== "<")
        {
            throw this.fatal("Start tag expected, '<' not found");
        }
        this.parse_element_tree();
        this.parse_misc();
        if (!this.eof())
        {
            throw this.fatal("Extra content at the end of the document");
        }
        if (this.has_bad_) throw this.fatal(this.bad_message(), this.bad_pos_);
        return this.doc_;
    }

    /** Java parse_xml_decl: the xml declaration, its values are checked, not used. */
    parse_xml_decl(): void
    {
        this.i += 5;
        this.skip_blanks();
        if (!this.at("version"))
        {
            throw this.fatal("Malformed declaration expecting version");
        }
        this.i += 7;
        this.parse_eq_literal();
        let blank = this.skip_blanks();
        if (this.at("encoding"))
        {
            if (!blank) throw this.fatal("Blank needed here");
            this.i += 8;
            this.parse_eq_literal();
            blank = this.skip_blanks();
        }
        if (this.at("standalone"))
        {
            if (!blank) throw this.fatal("Blank needed here");
            this.i += 10;
            const sa = this.parse_eq_literal();
            if (sa === "yes") this.doc_.standalone = 1;
            else if (sa === "no") this.doc_.standalone = 0;
            else throw this.fatal("standalone accepts only 'yes' or 'no'");
            this.skip_blanks();
        }
        if (this.at("?>"))
        {
            this.i += 2;
        }
        else if (this.cur() === ">")
        {
            throw this.fatal("XML declaration must end-up with '?>'");
        }
        else
        {
            throw this.fatal("parsing XML declaration: '?>' expected");
        }
    }

    /** Java parse_eq_literal: = and a quoted value of the xml declaration. */
    parse_eq_literal(): string
    {
        this.skip_blanks();
        if (this.cur() !== "=") throw this.fatal("Specification mandates value for attribute version");
        this.i++;
        this.skip_blanks();
        const q = this.cur();
        if (q !== "\"" && q !== "'") throw this.fatal("String not started expecting ' or \"");
        const end = this.s.indexOf(q, this.i + 1);
        if (end < 0) throw this.fatal("String not closed expecting \" or '");
        const v = this.s.substring(this.i + 1, end);
        this.i = end + 1;
        return v;
    }

    /** Comments, processing instructions and blanks outside of the root element. */
    parse_misc(): void
    {
        while (!this.eof())
        {
            if (this.at("<?"))
            {
                this.parse_pi();
            }
            else if (this.at("<!--"))
            {
                this.parse_comment();
            }
            else if (XmlParser.is_blank(this.cur()))
            {
                this.skip_blanks();
            }
            else
            {
                return;
            }
        }
    }

    // ---------------------------------------------------------------- elements

    /** The open elements that declare namespaces, innermost last, see lookup_ns. */
    private readonly ns_open_: TElement[] = [];

    push_open(stack: Open[], o: Open): void
    {
        stack.push(o);
        o.declares = o.e.nsDefs.length > 0;
        if (o.declares) this.ns_open_.push(o.e);
    }

    pop_open(stack: Open[]): void
    {
        const o = stack.pop()!;
        if (o.declares) this.ns_open_.pop();
    }

    static declared_on(e: TElement, prefix: string | null): TNs | null
    {
        for (const ns of e.nsDefs)
        {
            if (ns.prefix === prefix) return ns;
        }
        return null;
    }

    /**
     * The namespace of prefix in scope at e, the element of the start tag being parsed
     * (not yet pushed), like e.searchNs(prefix): the open elements that declare
     * namespaces.
     */
    lookup_ns(e: TElement, prefix: string | null): TNs | null
    {
        if (prefix === "xml") return XML_NS;
        let d = XmlParser.declared_on(e, prefix);
        if (d !== null) return d;
        for (let k = this.ns_open_.length - 1; k >= 0; k--)
        {
            d = XmlParser.declared_on(this.ns_open_[k], prefix);
            if (d !== null) return d;
        }
        return null;
    }

    parse_element_tree(): void
    {
        const stack: Open[] = [];
        this.open_depth_ = 0;
        const root = this.parse_start_tag();
        if (root === null) return;
        this.push_open(stack, root);
        while (stack.length > 0)
        {
            const top = stack[stack.length - 1];
            if (this.eof())
            {
                throw this.fatal("Premature end of data in tag " + top.qname + " line " + top.line);
            }
            const c = this.cur();
            if (c === "<")
            {
                const n = this.nxt(1);
                if (n === "/")
                {
                    this.parse_end_tag(top);
                    this.pop_open(stack);
                    this.node_ = stack.length === 0 ? this.doc_.node : stack[stack.length - 1].e;
                    if (this.space_.length > 0) this.space_.pop();
                }
                else if (n === "?")
                {
                    this.parse_pi();
                }
                else if (this.at("<!--"))
                {
                    this.parse_comment();
                }
                else if (this.at("<![CDATA["))
                {
                    this.parse_cdata();
                }
                else if (n === "!")
                {
                    throw this.fatal("StartTag: invalid element name");
                }
                else
                {
                    this.open_depth_ = stack.length;
                    const child = this.parse_start_tag();
                    if (child !== null) this.push_open(stack, child);
                }
            }
            else if (c === "&")
            {
                this.parse_reference();
            }
            else
            {
                this.parse_char_data();
            }
        }
    }

    /**
     * The checks of a namespace declaration of libxml2 xmlParseStartTag2, reported right
     * after the attribute value. Returns false if the declaration is not kept.
     */
    check_ns_decl(ra: RawAttr): boolean
    {
        let pfx: string | null;
        if (ra.prefix === null && ra.local === "xmlns") pfx = null;
        else if (ra.prefix === "xmlns") pfx = ra.local;
        else return true;
        for (const o of ra.value) if (typeof o !== "string") return true; // Rejected later.
        const href = XmlParser.value_to_string(ra.value);
        if (pfx === null)
        {
            if (href !== "")
            {
                const uri = parse_uri(href);
                if (uri === null) this.message("namespace error", "xmlns: '" + href + "' is not a valid URI", ra.end);
                else if (uri.scheme === null) this.message("namespace warning", "xmlns: URI " + href + " is not absolute", ra.end);
                if (href === XML_NS_URI)
                {
                    this.message("namespace error", "xml namespace URI cannot be the default namespace", ra.end);
                    return false;
                }
                if (href === XMLNS_NS_URI)
                {
                    this.message("namespace error", "reuse of the xmlns namespace name is forbidden", ra.end);
                    return false;
                }
            }
            return true;
        }
        if (pfx === "xml")
        {
            if (href !== XML_NS_URI) this.message("namespace error", "xml namespace prefix mapped to wrong URI", ra.end);
            return false;
        }
        if (href === XML_NS_URI)
        {
            this.message("namespace error", "xml namespace URI mapped to wrong prefix", ra.end);
            return false;
        }
        if (pfx === "xmlns")
        {
            this.message("namespace error", "redefinition of the xmlns prefix is forbidden", ra.end);
            return false;
        }
        if (href === XMLNS_NS_URI)
        {
            this.message("namespace error", "reuse of the xmlns namespace name is forbidden", ra.end);
            return false;
        }
        if (href === "")
        {
            this.message("namespace error", "xmlns:" + pfx + ": Empty XML namespace is not allowed", ra.end);
            return false;
        }
        if (parse_uri(href) === null) this.message("namespace error", "xmlns:" + pfx + ": '" + href + "' is not a valid URI", ra.end);
        return true;
    }

    /** The number of open elements when a start tag is parsed. */
    private open_depth_ = 0;

    /** Parse a start tag, returns the open element, or null if it was an empty element tag. */
    parse_start_tag(): Open | null
    {
        const tag_start = this.i;
        const tag_line = this.line_at(this.i);
        this.i++; // Skip <
        const qn = this.parse_qname();
        if (qn === null)
        {
            throw this.fatal("StartTag: invalid element name");
        }
        if (this.open_depth_ >= MAX_DEPTH)
        {
            throw this.fatal("Excessive depth in document: " + MAX_DEPTH, tag_start);
        }
        const qname = qn[0] === null ? qn[1] : qn[0] + ":" + qn[1];
        const attrs: RawAttr[] = [];
        let empty = false;
        // The end of the start tag (the > or />), where libxml2 2.16 reports duplicate
        // attributes and undefined prefixes, since it checks them after reading all attributes.
        let tag_end = this.i;
        while (true)
        {
            const blank = this.skip_blanks();
            if (this.eof())
            {
                throw this.fatal("Couldn't find end of Start Tag " + qname + " line " + tag_line);
            }
            if (this.cur() === ">")
            {
                tag_end = this.i;
                this.i++;
                break;
            }
            if (this.at("/>"))
            {
                tag_end = this.i;
                this.i += 2;
                empty = true;
                break;
            }
            if (!blank)
            {
                throw this.fatal("attributes construct error");
            }
            const apos = this.i;
            const an = this.parse_qname();
            if (an === null)
            {
                throw this.fatal("attributes construct error");
            }
            this.skip_blanks();
            if (this.cur() !== "=")
            {
                const aname = an[0] === null ? an[1] : an[0] + ":" + an[1];
                throw this.fatal("Specification mandates value for attribute " + aname);
            }
            this.i++;
            this.skip_blanks();
            const ra = new RawAttr();
            ra.prefix = an[0];
            ra.local = an[1];
            ra.pos = apos;
            this.parse_att_value(ra.value);
            ra.end = this.i;
            ra.ns_skip = !this.check_ns_decl(ra);
            attrs.push(ra);
        }

        // Duplicate attribute names as written, reported after the namespaced duplicates
        // like libxml2 does.
        let raw_dup: RawAttr | null = null;
        for (let k = 0; k < attrs.length && raw_dup === null; k++)
        {
            const ra = attrs[k];
            for (let j = 0; j < k; j++)
            {
                const prev = attrs[j];
                if (prev.local === ra.local && prev.prefix === ra.prefix)
                {
                    raw_dup = ra;
                    break;
                }
            }
        }
        if (raw_dup !== null && ((raw_dup.prefix === null && raw_dup.local === "xmlns") || raw_dup.prefix === "xmlns"))
        {
            throw this.fatal("Attribute " + raw_dup.qname() + " redefined", tag_end);
        }

        // Values of attributes declared with a type other than CDATA are normalized.
        if (this.attr_cdata_.size > 0)
        {
            for (const ra of attrs)
            {
                const an = ra.prefix === null ? ra.local : ra.prefix + ":" + ra.local;
                if (this.attr_cdata_.get(qname + "\u0001" + an) === false)
                {
                    ra.value = XmlParser.normalize_parts(ra.value);
                }
            }
        }

        const e = new TElement(qn[1]);

        // Namespace declarations first.
        const declared: string[] = [];
        for (const ra of attrs)
        {
            let prefix: string | null = null;
            if (ra.prefix === null && ra.local === "xmlns")
            {
                prefix = null;
            }
            else if (ra.prefix === "xmlns")
            {
                prefix = ra.local;
            }
            else
            {
                continue;
            }
            for (const o of ra.value)
            {
                if (typeof o !== "string")
                {
                    // Entities are never expanded implicitly and a namespace uri is a plain
                    // string, so a reference cannot be kept. Rejected like C.
                    throw this.fatal("Entity references in namespace uris are not supported (xmlns"
                                     + (prefix === null ? "" : ":" + prefix) + ")", ra.end);
                }
            }
            const href = XmlParser.value_to_string(ra.value);
            const key = prefix === null ? "" : prefix;
            if (declared.includes(key))
            {
                throw this.fatal("Attribute xmlns" + (prefix === null ? "" : ":" + prefix) + " redefined", tag_end);
            }
            declared.push(key);
            if (ra.ns_skip) continue;
            e.nsDefs.push(new TNs(prefix, href));
        }

        // Namespace declarations defaulted from the dtd, like libxml2 xmlParseStartTag2.
        const defaults = this.att_defaults_.get(qname);
        if (defaults !== undefined)
        {
            for (const d of defaults)
            {
                let prefix: string | null;
                if (d[0] === "xmlns") prefix = null;
                else if (d[0].startsWith("xmlns:")) prefix = d[0].substring(6);
                else continue;
                const key = prefix === null ? "" : prefix;
                if (declared.includes(key)) continue;
                if (prefix === "xml") continue;
                declared.push(key);
                e.nsDefs.push(new TNs(prefix, d[1]));
            }
        }

        // Attach the element so that namespace lookups see the ancestors.
        this.node_.appendRaw(e);

        // Resolve the element namespace.
        const ens = this.lookup_ns(e, qn[0]);
        const eprefix_undefined = qn[0] !== null && ens === null;
        if (eprefix_undefined)
        {
            // Reported after the attributes, like libxml2. The element keeps the prefix
            // without a namespace (tree.ts: a TNs whose uri is null).
            e.ns = new TNs(qn[0], null);
        }
        else if (ens !== null && !(qn[0] === null && ens.uri === ""))
        {
            e.ns = ens;
        }

        // Then the attributes.
        const seen = new Map<string, RawAttr>();
        let space = this.space_.length === 0 ? -1 : this.space_[this.space_.length - 1];
        if (space === -2) space = -1;
        for (const ra of attrs)
        {
            if ((ra.prefix === null && ra.local === "xmlns") || ra.prefix === "xmlns") continue;
            const a = new TAttr(ra.local);
            let uri: string | null = null;
            if (ra.prefix !== null)
            {
                const ans = this.lookup_ns(e, ra.prefix);
                if (ans === null)
                {
                    this.message("namespace error", "Namespace prefix " + ra.prefix + " for " + ra.local + " on " + qn[1] + " is not defined", tag_end);
                    a.ns = new TNs(ra.prefix, null);
                }
                else
                {
                    a.ns = ans;
                    uri = ans.uri;
                }
            }
            // The first earlier attribute with the same expanded name, like the attribute
            // hash of libxml2 xmlParseStartTag2. The same prefix is a duplicate, another
            // prefix bound to the same uri a recoverable namespace error, both are kept.
            const key = (uri === null ? "" : uri) + "}" + (a.ns !== null && a.ns.uri === null ? ra.prefix + ":" + a.name : a.name);
            const prev = seen.get(key);
            if (prev !== undefined)
            {
                if (prev.prefix === ra.prefix)
                {
                    throw this.fatal("Attribute " + ra.qname() + " redefined", tag_end);
                }
                this.message("namespace error", "Namespaced Attribute " + ra.local + " in '" + uri + "' redefined", tag_end);
            }
            else
            {
                seen.set(key, ra);
            }
            for (const o of ra.value)
            {
                if (typeof o === "string") a.addChild(new TNode("text", "", o));
                else a.appendRaw(new TNode("entity", o.entity));
            }
            e.addAttribute(a);
            if (ra.prefix === "xml" && ra.local === "space")
            {
                const v = XmlParser.value_to_string(ra.value);
                if (v === "preserve") space = 1;
                else if (v === "default") space = 0;
            }
        }

        if (raw_dup !== null) throw this.fatal("Attribute " + raw_dup.qname() + " redefined", tag_end);

        if (eprefix_undefined)
        {
            this.message("namespace error", "Namespace prefix " + qn[0] + " on " + qn[1] + " is not defined", tag_end);
        }

        if (empty)
        {
            return null;
        }
        this.space_.push(space);
        this.node_ = e;
        const o = new Open(e, qname, tag_line);
        o.prefixed = qn[0] !== null;
        return o;
    }

    /**
     * Port of libxml2 xmlAttrNormalizeSpace2: remove leading and trailing spaces and
     * collapse runs of spaces into one. Entity references count as non space.
     */
    static normalize_parts(value: ValuePart[]): ValuePart[]
    {
        const out: ValuePart[] = [];
        let text = "";
        let started = false;
        let pending_space = false;
        for (const o of value)
        {
            if (typeof o !== "string")
            {
                if (pending_space) text += " ";
                pending_space = false;
                if (text.length > 0)
                {
                    out.push(text);
                    text = "";
                }
                out.push(o);
                started = true;
                continue;
            }
            for (let k = 0; k < o.length; k++)
            {
                const c = o.charAt(k);
                if (c === " ")
                {
                    if (started) pending_space = true;
                    continue;
                }
                if (pending_space) text += " ";
                pending_space = false;
                text += c;
                started = true;
            }
        }
        if (text.length > 0) out.push(text);
        return out;
    }

    /** Normalize a default value like libxml2 xmlAttrNormalizeSpace. */
    static normalize_space(v: string): string
    {
        let b = "";
        let k = 0;
        while (k < v.length && v.charAt(k) === " ") k++;
        while (k < v.length)
        {
            if (v.charAt(k) === " ")
            {
                while (k < v.length && v.charAt(k) === " ") k++;
                if (k < v.length) b += " ";
                continue;
            }
            b += v.charAt(k++);
        }
        return b;
    }

    /**
     * The value of an attribute default as libxml2 stores it: entity references written
     * as &name; and a & that came from a reference (&amp;amp; or &amp;#38;) written as &#38;.
     */
    static default_to_string(value: ValuePart[]): string
    {
        let sb = "";
        for (const o of value)
        {
            if (typeof o === "string") sb += o.replace(/&/g, "&#38;");
            else sb += "&" + o.entity + ";";
        }
        return sb;
    }

    static value_to_string(value: ValuePart[]): string
    {
        let sb = "";
        for (const o of value)
        {
            if (typeof o === "string") sb += o;
            else sb += "&" + o.entity + ";";
        }
        return sb;
    }

    parse_end_tag(top: Open): void
    {
        this.i += 2;
        // libxml2 xmlParseQNameAndCompare (used if the start tag has a prefix) only parses
        // the QName (and reports it) if it differs, otherwise a plain name is parsed.
        this.qname_quiet_ = true;
        const qn = this.parse_qname();
        this.qname_quiet_ = false;
        const name = qn === null ? "" : (qn[0] === null ? qn[1] : qn[0] + ":" + qn[1]);
        if (qn !== null && this.qname_malformed_ && top.prefixed && name !== top.qname) this.qname_malformed(qn[1]);
        this.skip_blanks();
        if (this.cur() !== ">")
        {
            throw this.fatal("expected '>'");
        }
        this.i++;
        if (name !== top.qname)
        {
            throw this.fatal("Opening and ending tag mismatch: " + top.qname + " line " + top.line + " and " + name);
        }
    }

    /** Parse an attribute value into text and entity reference parts. */
    parse_att_value(out: ValuePart[]): void
    {
        const q = this.cur();
        if (q !== "\"" && q !== "'")
        {
            throw this.fatal("AttValue: \" or ' expected");
        }
        this.i++;
        let text = "";
        while (true)
        {
            if (this.eof())
            {
                throw this.fatal("AttValue: ' expected");
            }
            if (this.has_bad_ && this.i === this.bad_pos_)
            {
                this.has_bad_ = false;
                throw this.fatal("invalid character in attribute value");
            }
            const c = this.cur();
            if (c === q)
            {
                this.i++;
                break;
            }
            if (c === "<")
            {
                throw this.fatal("Unescaped '<' not allowed in attributes values");
            }
            if (c === "&")
            {
                if (this.nxt(1) === "#")
                {
                    text += String.fromCodePoint(this.parse_char_ref());
                    continue;
                }
                this.i++;
                const name = this.parse_name();
                if (name === null)
                {
                    throw this.fatal("xmlParseEntityRef: no name");
                }
                if (this.cur() !== ";")
                {
                    throw this.fatal("EntityRef: expecting ';'");
                }
                this.i++;
                const pre = XmlParser.predefined(name);
                if (pre !== null)
                {
                    text += pre;
                    continue;
                }
                const ent = this.doc_.getEntity(name);
                if (ent === null)
                {
                    this.undeclared_entity(name);
                }
                else if (ent.etype === EXTERNAL_GENERAL_PARSED || ent.etype === EXTERNAL_GENERAL_UNPARSED)
                {
                    throw this.fatal("Attribute references external entity '" + name + "'");
                }
                else if (ent.content !== null && ent.content.indexOf("<") >= 0)
                {
                    throw this.fatal("'<' in entity '" + name + "' is not allowed in attributes values");
                }
                if (text.length > 0)
                {
                    out.push(text);
                    text = "";
                }
                out.push({ entity: name });
                continue;
            }
            if (c === "\t" || c === "\n" || c === "\r")
            {
                text += " ";
            }
            else
            {
                text += c;
            }
            this.i++;
        }
        if (text.length > 0) out.push(text);
    }

    static predefined(name: string): string | null
    {
        switch (name)
        {
        case "lt": return "<";
        case "gt": return ">";
        case "amp": return "&";
        case "apos": return "'";
        case "quot": return "\"";
        default: return null;
        }
    }

    undeclared_entity(name: string): void
    {
        const dtd = this.doc_.dtd;
        if (dtd === null || this.doc_.standalone === 1 || (!this.has_external_subset_ && !this.has_pe_refs_))
        {
            throw this.fatal("Entity '" + name + "' not defined");
        }
        // Recoverable when the entity could be declared in an external subset, a warning in libxml2.
        this.message("parser warning", "Entity '" + name + "' not defined", this.i);
    }

    /** Parse &#123; or &#x1F; and return the code point. */
    parse_char_ref(): number
    {
        this.i += 2;
        let val = 0;
        let ok = false;
        if (this.cur() === "x")
        {
            this.i++;
            while (!this.eof() && this.cur() !== ";")
            {
                const d = parseInt(this.cur(), 16);
                if (isNaN(d))
                {
                    throw this.fatal("xmlParseCharRef: invalid hexadecimal value");
                }
                val = val * 16 + d;
                if (val > 0x110000) val = 0x110000;
                ok = true;
                this.i++;
            }
        }
        else
        {
            while (!this.eof() && this.cur() !== ";")
            {
                const c = this.cur();
                if (c < "0" || c > "9")
                {
                    throw this.fatal("xmlParseCharRef: invalid decimal value");
                }
                val = val * 10 + (c.charCodeAt(0) - 0x30);
                if (val > 0x110000) val = 0x110000;
                ok = true;
                this.i++;
            }
        }
        if (this.cur() !== ";" || !ok)
        {
            throw this.fatal("xmlParseCharRef: invalid decimal value");
        }
        this.i++;
        // Like libxml2 these are reported after the reference.
        if (val >= 0x110000)
        {
            throw this.fatal("xmlParseCharRef: character reference out of bounds");
        }
        if (!XmlParser.is_xml_char(val))
        {
            throw this.fatal("xmlParseCharRef: invalid xmlChar value " + val);
        }
        return val;
    }

    // ---------------------------------------------------------------- content

    /** Add character data to the current node, merging with a previous text node. */
    characters(t: string): void
    {
        if (t.length === 0) return;
        this.node_.addChild(new TNode("text", "", t));
    }

    parse_reference(): void
    {
        if (this.nxt(1) === "#")
        {
            const cp = this.parse_char_ref();
            this.characters(String.fromCodePoint(cp));
            return;
        }
        this.i++;
        const name = this.parse_name();
        if (name === null)
        {
            throw this.fatal("xmlParseEntityRef: no name");
        }
        if (this.cur() !== ";")
        {
            throw this.fatal("EntityRef: expecting ';'");
        }
        this.i++;
        const pre = XmlParser.predefined(name);
        if (pre !== null)
        {
            this.characters(pre);
            return;
        }
        const ent = this.doc_.getEntity(name);
        if (ent === null)
        {
            this.undeclared_entity(name);
        }
        else if (ent.etype === EXTERNAL_GENERAL_UNPARSED)
        {
            throw this.fatal("Entity reference to unparsed entity " + name);
        }
        this.node_.appendRaw(new TNode("entity", name));
    }

    parse_char_data(): void
    {
        const start = this.i;
        let all_blank = true;
        while (this.i < this.s.length)
        {
            const c = this.s.charAt(this.i);
            if (c === "<" || c === "&") break;
            if (this.has_bad_ && this.i === this.bad_pos_)
            {
                this.has_bad_ = false;
                // libxml2 xmlCurrentChar reports a nul byte itself.
                if (this.bad_cp_ === 0) this.message("parser error", "Invalid character: Char 0x0 out of allowed range\n\n", this.i);
                throw this.fatal("PCDATA invalid Char value " + this.bad_cp_);
            }
            if (c === "]" && this.s.startsWith("]]>", this.i))
            {
                throw this.fatal("Sequence ']]>' not allowed in content");
            }
            if (!XmlParser.is_blank(c)) all_blank = false;
            this.i++;
        }
        const t = this.s.substring(start, this.i);
        if (all_blank && this.are_blanks())
        {
            return;
        }
        this.characters(t);
        if ((!all_blank || this.no_blanks_) && this.space_.length > 0 && this.space_[this.space_.length - 1] === -1)
        {
            // Like libxml2, an element with non blank character data is mixed content,
            // after this no blanks are ignored in this element. With NOBLANKS, kept blanks
            // count too (C xml_chars_chunk).
            this.space_[this.space_.length - 1] = -2;
        }
    }

    /**
     * C xml_are_blanks (libxml2 areBlanks): true if a run of blanks just read (this.i is
     * after it) is ignorable with NOBLANKS. Not inside xml:space="preserve" or mixed
     * content, decided by the element declaration of the dtd if there is one, otherwise
     * blanks are ignorable before a tag when the element has no text.
     */
    are_blanks(): boolean
    {
        if (!this.no_blanks_) return false;
        if (this.node_.kind !== "element" || this.space_.length === 0) return false;
        const space = this.space_[this.space_.length - 1];
        if (space === 1 || space === -2) return false;
        const dtd = this.doc_.dtd;
        if (dtd !== null)
        {
            const name = (this.node_ as TElement).ns !== null && (this.node_ as TElement).ns!.prefix !== null
                ? (this.node_ as TElement).ns!.prefix + ":" + (this.node_ as TElement).name : (this.node_ as TElement).name;
            for (const d of dtd.decls)
            {
                if (d.kind !== "element" || d.name !== name) continue;
                // The content spec after the name: children, ANY, mixed or EMPTY (which
                // falls through to the heuristic, like libxml2).
                const spec = d.text.substring(10 + name.length + 1).trim();
                if (spec.startsWith("ANY") || spec.includes("#PCDATA")) return false;
                if (!spec.startsWith("EMPTY")) return true;
                break;
            }
        }
        const raw = this.cur();
        if (raw !== "<" && raw !== "\r") return false;
        const kids = this.node_.children;
        if (kids.length === 0 && raw === "<" && this.nxt(1) === "/") return false;
        if (kids.length > 0 && (kids[kids.length - 1].kind === "text" || kids[0].kind === "text")) return false;
        return true;
    }

    parse_comment(): void
    {
        const start = this.i;
        this.i += 4;
        const content_start = this.i;
        while (true)
        {
            if (this.has_bad_ && this.i === this.bad_pos_)
            {
                this.has_bad_ = false;
                if (this.bad_cp_ === 0)
                {
                    // libxml2 xmlCurrentChar reports a nul byte, which then ends the comment.
                    this.message("parser error", "Invalid character: Char 0x0 out of allowed range\n\n", this.i);
                    throw this.fatal("Comment not terminated", this.i);
                }
                throw this.fatal("xmlParseComment: invalid xmlChar value " + this.bad_cp_, this.i);
            }
            if (this.eof())
            {
                const head = this.s.substring(content_start, Math.min(this.s.length, content_start + 50));
                throw this.fatal("Comment not terminated \n<!--" + head, start);
            }
            if (this.cur() === "-" && this.nxt(1) === "-")
            {
                if (this.nxt(2) === ">")
                {
                    break;
                }
                const head = this.s.substring(content_start, Math.min(this.i, content_start + 50));
                throw this.fatal("Double hyphen within comment: <!--" + head, this.i);
            }
            this.i++;
        }
        const content = this.s.substring(content_start, this.i);
        this.i += 3;
        if (this.in_subset_) this.doc_.dtd!.decls.push({ kind: "comment", name: "", text: content });
        else this.node_.appendRaw(new TNode("comment", "", content));
    }

    parse_pi(): void
    {
        const start = this.i;
        this.i += 2;
        const target = this.parse_name();
        if (target === null)
        {
            throw this.fatal("xmlParsePI : no target name");
        }
        if (target.toLowerCase() === "xml")
        {
            if (target === "xml")
            {
                throw this.fatal("XML declaration allowed only at the start of the document");
            }
            throw this.fatal("xmlParsePITarget: invalid name prefix 'xml'");
        }
        let data = "";
        if (this.at("?>"))
        {
            this.i += 2;
        }
        else
        {
            if (!this.skip_blanks())
            {
                throw this.fatal("ParsePI: PI " + target + " space expected");
            }
            const end = this.s.indexOf("?>", this.i);
            if (this.has_bad_ && this.bad_pos_ >= this.i && this.bad_pos_ < (end < 0 ? this.s.length : end))
            {
                // Like libxml2 xmlParsePI, the pi ends at a character that is not an xml char.
                this.has_bad_ = false;
                throw this.fatal("ParsePI: PI " + target + " never end ...", this.bad_pos_);
            }
            if (end < 0)
            {
                throw this.fatal("ParsePI: PI " + target + " never end ...", start);
            }
            data = this.s.substring(this.i, end);
            this.i = end + 2;
        }
        if (this.in_subset_) this.doc_.dtd!.decls.push({ kind: "pi", name: target, text: data });
        else this.node_.appendRaw(new TNode("pi", target, data));
    }

    /** A cdata section, always merged into the text like XML_PARSE_NOCDATA. */
    parse_cdata(): void
    {
        const start = this.i;
        this.i += 9;
        const end = this.s.indexOf("]]>", this.i);
        if (end < 0)
        {
            const head = this.s.substring(this.i, Math.min(this.s.length, this.i + 50));
            throw this.fatal("CData section not finished\n" + head, start);
        }
        const content = this.s.substring(this.i, end);
        this.i = end + 3;
        // Like libxml2, even an empty cdata section creates a (empty) text node.
        this.node_.addChild(new TNode("text", "", content));
    }

    // ---------------------------------------------------------------- doctype

    parse_doctype_decl(): void
    {
        this.i += 9;
        if (!this.skip_blanks()) throw this.fatal("Space required after 'DOCTYPE'");
        const name = this.parse_name();
        if (name === null)
        {
            throw this.fatal("xmlParseDocTypeDecl : no DOCTYPE name !");
        }
        this.skip_blanks();
        const ids = this.parse_external_id(false);
        this.skip_blanks();
        const dtd = new XmlDtd(name, ids[0], ids[1]);
        if (ids[0] !== null || ids[1] !== null) this.has_external_subset_ = true;
        this.doc_.dtd = dtd;
        if (this.cur() === "[")
        {
            this.i++;
            this.in_subset_ = true;
            this.parse_internal_subset(dtd);
            this.in_subset_ = false;
            this.skip_blanks();
        }
        if (this.cur() !== ">")
        {
            throw this.fatal("DOCTYPE improperly terminated");
        }
        this.i++;
    }

    /** Parse SYSTEM "x" or PUBLIC "p" "x", returns [publicId, systemId]. */
    parse_external_id(allow_public_only: boolean): [string | null, string | null]
    {
        let pub: string | null = null;
        let sys: string | null = null;
        if (this.at("SYSTEM"))
        {
            this.i += 6;
            if (!this.skip_blanks()) throw this.fatal("Space required after 'SYSTEM'");
            sys = this.parse_quoted("SystemLiteral");
        }
        else if (this.at("PUBLIC"))
        {
            this.i += 6;
            if (!this.skip_blanks()) throw this.fatal("Space required after 'PUBLIC'");
            pub = this.parse_quoted("PubidLiteral");
            const save = this.i;
            const blank = this.skip_blanks();
            if (this.cur() === "\"" || this.cur() === "'")
            {
                if (!blank) throw this.fatal("Space required after the Public Identifier");
                sys = this.parse_quoted("SystemLiteral");
            }
            else
            {
                this.i = save;
                if (!allow_public_only) throw this.fatal("Space required after the Public Identifier");
            }
        }
        return [pub, sys];
    }

    parse_quoted(what: string): string
    {
        const q = this.cur();
        if (q !== "\"" && q !== "'")
        {
            throw this.fatal(what + " \" or ' expected");
        }
        const end = this.s.indexOf(q, this.i + 1);
        if (end < 0)
        {
            throw this.fatal("Unfinished " + what);
        }
        const v = this.s.substring(this.i + 1, end);
        this.i = end + 1;
        return v;
    }

    parse_internal_subset(dtd: XmlDtd): void
    {
        while (true)
        {
            this.skip_blanks();
            if (this.eof())
            {
                throw this.fatal("Content error in the internal subset");
            }
            if (this.cur() === "]")
            {
                this.i++;
                return;
            }
            if (this.at("<!ENTITY"))
            {
                this.parse_entity_decl(dtd);
            }
            else if (this.at("<!ELEMENT"))
            {
                this.parse_element_decl(dtd);
            }
            else if (this.at("<!ATTLIST"))
            {
                this.parse_attlist_decl(dtd);
            }
            else if (this.at("<!NOTATION"))
            {
                this.parse_notation_decl(dtd);
            }
            else if (this.at("<!--"))
            {
                this.parse_comment();
            }
            else if (this.at("<?"))
            {
                this.parse_pi();
            }
            else if (this.cur() === "%")
            {
                this.i++;
                const n = this.parse_name();
                if (n === null || this.cur() !== ";")
                {
                    throw this.fatal("PEReference: no name");
                }
                this.i++;
                this.has_pe_refs_ = true;
                dtd.has_pe_refs = true;
                // Kept as written, parameter entities are never expanded implicitly.
                dtd.decls.push({ kind: "pe_ref", name: n, text: "%" + n + ";\n" });
            }
            else
            {
                // Like libxml2 xmlParseMarkupDecl, an unknown declaration starting with
                // <!E <!A <!N or <!- is skipped by two characters before the error.
                const k = this.nxt(2);
                const skip = this.cur() === "<" && this.nxt(1) === "!" && (k === "E" || k === "A" || k === "N" || k === "-");
                throw this.fatal("Content error in the internal subset", this.i + (skip ? 2 : 0));
            }
        }
    }

    /**
     * An error in an element content declaration. libxml2 reports it and returns from the
     * declaration at the error position, its internal subset loop then reports "Content
     * error in the internal subset" there unless a declaration, a parameter entity
     * reference or the end of the subset follows.
     */
    cm_error(msg: string): XmlParseError
    {
        const pos = this.i;
        if (this.in_subset_)
        {
            let k = pos;
            while (k < this.s.length && XmlParser.is_blank(this.s.charAt(k))) k++;
            const c = k < this.s.length ? this.s.charAt(k) : "";
            const n = k + 1 < this.s.length ? this.s.charAt(k + 1) : "";
            const goes_on = k < this.s.length && ((c === "<" && (n === "!" || n === "?")) || c === "%" || c === "]");
            if (!goes_on)
            {
                this.message("parser error", msg, pos);
                return this.fatal("Content error in the internal subset", k);
            }
        }
        return this.fatal(msg, pos);
    }

    expect_decl_end(what: string): void
    {
        this.skip_blanks();
        if (this.cur() !== ">")
        {
            throw this.fatal(what);
        }
        this.i++;
    }

    parse_entity_decl(dtd: XmlDtd): void
    {
        this.i += 8;
        if (!this.skip_blanks()) throw this.fatal("Space required after '<!ENTITY'");
        let pe = false;
        if (this.cur() === "%")
        {
            this.i++;
            if (!this.skip_blanks()) throw this.fatal("Space required after '%'");
            pe = true;
        }
        const name = this.parse_name();
        if (name === null)
        {
            throw this.fatal("xmlParseEntityDecl: no name");
        }
        if (!this.skip_blanks()) throw this.fatal("Space required after the entity name");
        let e: XmlEntityDecl;
        if (this.cur() === "\"" || this.cur() === "'")
        {
            const q = this.cur();
            const end = this.s.indexOf(q, this.i + 1);
            if (end < 0) throw this.fatal("EntityValue: \" expected");
            const orig = this.s.substring(this.i + 1, end);
            const vpos = this.i + 1;
            if (this.has_bad_ && this.bad_pos_ >= vpos && this.bad_pos_ < end)
            {
                // libxml2 xmlExpandPEsInEntityValue checks the literal once it is read.
                this.has_bad_ = false;
                throw this.fatal("invalid character in entity value", end);
            }
            this.i = end + 1;
            const content = this.expand_pes_in_entity_value(orig, dtd, end);
            e = new XmlEntityDecl(name, pe ? INTERNAL_PARAMETER : INTERNAL_GENERAL, null, null, content, orig);
        }
        else
        {
            const ids = this.parse_external_id(false);
            if (ids[0] === null && ids[1] === null)
            {
                throw this.fatal("Entity value required");
            }
            let ndata: string | null = null;
            if (!pe)
            {
                const save = this.i;
                const blank = this.skip_blanks();
                if (this.at("NDATA"))
                {
                    if (!blank) throw this.fatal("Space required before 'NDATA'");
                    this.i += 5;
                    this.skip_blanks();
                    ndata = this.parse_name();
                }
                else
                {
                    this.i = save;
                }
            }
            const type = pe ? EXTERNAL_PARAMETER : (ndata !== null ? EXTERNAL_GENERAL_UNPARSED : EXTERNAL_GENERAL_PARSED);
            e = new XmlEntityDecl(name, type, ids[0], ids[1], ndata, null);
        }
        this.expect_decl_end("xmlParseEntityDecl: entity " + name + " not terminated");
        const pre = pe ? null : XmlParser.predefined(name);
        if (pre !== null && !XmlParser.valid_predefined_redecl(pre, e.etype, e.content))
        {
            // Port of the libxml2 xmlAddEntity check (4.6 Predefined Entities), reported and
            // ignored. libxml2 adds the entity (and warns) before the closing '>' is consumed.
            this.message("parser warning", "Invalid redeclaration of predefined entity '" + name + "'", this.i - 1);
            return;
        }
        // A valid redeclaration of a predefined entity is kept in the dtd like libxml2
        // does, but references still use the predefined value.
        dtd.addEntity(e);
    }

    /** Is this a valid redeclaration of the predefined entity for c, like libxml2 xmlAddEntity? */
    static valid_predefined_redecl(c: string, etype: number, content: string | null): boolean
    {
        if (etype !== INTERNAL_GENERAL || content === null) return false;
        if (content.length === 1 && content === c && (c === ">" || c === "'" || c === "\"")) return true;
        const code = c.charCodeAt(0);
        if (content.startsWith("&#x"))
        {
            const hex = "0123456789ABCDEF";
            const ref = hex.charAt(Math.floor(code / 16) % 16) + hex.charAt(code % 16) + ";";
            return content.substring(3).toUpperCase() === ref;
        }
        if (content.startsWith("&#"))
        {
            const ref = String.fromCharCode(0x30 + Math.floor(code / 10) % 10) + String.fromCharCode(0x30 + code % 10) + ";";
            return content.substring(2) === ref;
        }
        return false;
    }

    /** xmlParseStringName: the end of the name that starts at k in v, k if there is none. */
    static string_name_end(v: string, k: number): number
    {
        let e = k;
        while (e < v.length)
        {
            const c = v.codePointAt(e)!;
            if (!(e === k ? XmlParser.is_name_start_char(c) : XmlParser.is_name_char(c))) break;
            e += c > 0xffff ? 2 : 1;
        }
        return e;
    }

    /**
     * xml_expand_pes_in_entity_value in C: check an entity value and expand its character
     * references. General entity references are kept, a parameter entity reference is not
     * allowed. Errors are reported at pos, the closing quote.
     */
    expand_pes_in_entity_value(v: string, dtd: XmlDtd, pos: number): string
    {
        let out = "";
        let k = 0;
        while (k < v.length)
        {
            const c = v.charAt(k);
            if (c === "&" && v.charAt(k + 1) === "#")
            {
                // xmlParseStringCharRef
                let d = k + 2;
                const hex = v.charAt(d) === "x";
                if (hex) d++;
                let val = 0;
                for (; v.charAt(d) !== ";"; d++)
                {
                    const h = v.charAt(d);
                    if (!(hex ? /^[0-9a-fA-F]$/ : /^[0-9]$/).test(h))
                    {
                        throw this.fatal(hex ? "CharRef: invalid hexadecimal value" : "CharRef: invalid decimal value", pos);
                    }
                    val = Math.min(val * (hex ? 16 : 10) + parseInt(h, 16), 0x110000);
                }
                k = d + 1;
                if (val >= 0x110000) throw this.fatal("xmlParseStringCharRef: character reference out of bounds", pos);
                if (!XmlParser.is_xml_char(val)) throw this.fatal("xmlParseStringCharRef: invalid xmlChar value " + val, pos);
                out += String.fromCodePoint(val);
            }
            else if (c === "&")
            {
                const e = XmlParser.string_name_end(v, k + 1);
                if (e === k + 1 || v.charAt(e) !== ";")
                {
                    throw this.fatal("EntityValue: '&' forbidden except for entities references", pos);
                }
                out += v.substring(k, e + 1);
                k = e + 1;
            }
            else if (c === "%")
            {
                // xmlParseStringPEReference
                const e = XmlParser.string_name_end(v, k + 1);
                if (e === k + 1) throw this.fatal("xmlParseStringPEReference: no name", pos);
                if (v.charAt(e) !== ";") throw this.fatal("EntityRef: expecting ';'", pos);
                const name = v.substring(k + 1, e);
                this.has_pe_refs_ = true;
                if (dtd.getParameterEntity(name) !== null) throw this.fatal("PEReferences forbidden in internal subset", pos);
                if (this.doc_.standalone === 1) throw this.fatal("Entity '" + name + "' not defined", pos);
                // An unknown one is only a warning, the value ends here.
                this.message("parser warning", "Entity '" + name + "' not defined", pos);
                break;
            }
            else
            {
                out += c;
                k++;
            }
        }
        return out;
    }

    parse_element_decl(dtd: XmlDtd): void
    {
        this.i += 9;
        if (!this.skip_blanks()) throw this.fatal("Space required after 'ELEMENT'");
        const name = this.parse_name();
        if (name === null) throw this.fatal("xmlParseElementDecl: no name for Element");
        if (!this.skip_blanks()) throw this.fatal("Space required after the element name");
        let spec: string;
        if (this.at("EMPTY"))
        {
            this.i += 5;
            spec = "EMPTY";
        }
        else if (this.at("ANY"))
        {
            this.i += 3;
            spec = "ANY";
        }
        else if (this.cur() === "(")
        {
            spec = new ContentModel(this).parse();
        }
        else
        {
            throw this.fatal("xmlParseElementDecl: 'EMPTY', 'ANY' or '(' expected");
        }
        this.expect_decl_end("expected '>' at the end of the element declaration");
        for (const d of dtd.decls)
        {
            if (d.kind === "element" && d.name === name) return;
        }
        dtd.decls.push({ kind: "element", name, text: "<!ELEMENT " + name + " " + spec + ">\n" });
    }

    parse_attlist_decl(dtd: XmlDtd): void
    {
        this.i += 9;
        if (!this.skip_blanks()) throw this.fatal("Space required after '<!ATTLIST'");
        const elem = this.parse_name();
        if (elem === null) throw this.fatal("ATTLIST: no name for Element");
        while (true)
        {
            this.skip_blanks();
            if (this.cur() === ">")
            {
                this.i++;
                return;
            }
            const attr = this.parse_name();
            if (attr === null) throw this.fatal("ATTLIST: no name for Attribute");
            if (!this.skip_blanks()) throw this.fatal("Space required after the attribute name");
            // The declaration as libxml2 prints it, the default value as written: only the
            // start of it is used, to find a redeclaration.
            let decl = "<!ATTLIST " + elem + " " + attr;
            let cdata = false;
            if (this.cur() === "(")
            {
                decl += " (" + this.enumeration() + ")";
            }
            else
            {
                const type = this.parse_name();
                if (type === null) throw this.fatal("attribute type expected");
                if (type === "NOTATION")
                {
                    this.skip_blanks();
                    decl += " NOTATION (" + this.enumeration() + ")";
                }
                else
                {
                    decl += " " + type;
                    cdata = type === "CDATA";
                }
            }
            if (!this.skip_blanks()) throw this.fatal("Space required after the attribute type");
            let default_value: string | null = null;
            if (this.at("#REQUIRED"))
            {
                this.i += 9;
                decl += " #REQUIRED";
            }
            else if (this.at("#IMPLIED"))
            {
                this.i += 8;
                decl += " #IMPLIED";
            }
            else
            {
                if (this.at("#FIXED"))
                {
                    this.i += 6;
                    decl += " #FIXED";
                    if (!this.skip_blanks()) throw this.fatal("Space required after '#FIXED'");
                }
                const v: ValuePart[] = [];
                this.parse_att_value(v);
                default_value = XmlParser.default_to_string(v);
                if (!cdata) default_value = XmlParser.normalize_space(default_value);
            }
            if (!this.attr_cdata_.has(elem + "\u0001" + attr)) this.attr_cdata_.set(elem + "\u0001" + attr, cdata);
            if (default_value !== null) decl += " \"" + default_value + "\"";
            decl += ">\n";
            let dup = false;
            for (const d of dtd.decls)
            {
                if (d.kind === "attribute" && d.name === attr && d.text.startsWith("<!ATTLIST " + elem + " " + attr + " "))
                {
                    dup = true;
                }
            }
            if (!dup)
            {
                dtd.decls.push({ kind: "attribute", name: attr, text: decl });
                if (default_value !== null && (attr === "xmlns" || attr.startsWith("xmlns:")))
                {
                    let l = this.att_defaults_.get(elem);
                    if (l === undefined)
                    {
                        l = [];
                        this.att_defaults_.set(elem, l);
                    }
                    l.push([attr, default_value]);
                }
            }
        }
    }

    /** Parse (a|b|c) and return "a | b | c". */
    enumeration(): string
    {
        if (this.cur() !== "(") throw this.fatal("'(' required to start ATTLIST enumeration");
        this.i++;
        let sb = "";
        while (true)
        {
            this.skip_blanks();
            const n = this.parse_nmtoken();
            if (n === null) throw this.fatal("NmToken expected in ATTLIST enumeration");
            if (sb.length > 0) sb += " | ";
            sb += n;
            this.skip_blanks();
            if (this.cur() === ")")
            {
                this.i++;
                return sb;
            }
            if (this.cur() !== "|") throw this.fatal("')' required to finish ATTLIST enumeration");
            this.i++;
        }
    }

    parse_notation_decl(dtd: XmlDtd): void
    {
        this.i += 10;
        if (!this.skip_blanks()) throw this.fatal("Space required after '<!NOTATION'");
        const name = this.parse_name();
        if (name === null) throw this.fatal("Name expected in NOTATION declaration");
        if (!this.skip_blanks()) throw this.fatal("Space required after the NOTATION name'");
        const ids = this.parse_external_id(true);
        this.expect_decl_end("'>' required to close NOTATION declaration");
        dtd.addNotation({ kind: "notation", name, text: "<!NOTATION " + name + ">" });
    }
}

const PCDATA = 1, ELEMENT = 2, SEQ = 3, OR = 4;
const ONCE = 1, OPT = 2, MULT = 3, PLUS = 4;

/** A node of a content model (Java ContentModel.Node, libxml2 xmlElementContent). */
class CmNode
{
    ocur = ONCE;
    name = "";
    c1: CmNode | null = null;
    c2: CmNode | null = null;
    parent: CmNode | null = null;

    constructor(public type: number)
    {
    }
}

/**
 * Parses a content model like libxml2 xmlParseElementMixedContentDecl and
 * xmlParseElementChildrenContentDeclPriv (including their normalizations of occurrences)
 * and prints it like xmlBufDumpElementContent (Java XmlParser.ContentModel).
 */
class ContentModel
{
    constructor(readonly p: XmlParser)
    {
    }

    static setC1(parent: CmNode, child: CmNode | null): void
    {
        parent.c1 = child;
        if (child !== null) child.parent = parent;
    }

    static setC2(parent: CmNode, child: CmNode | null): void
    {
        parent.c2 = child;
        if (child !== null) child.parent = parent;
    }

    static element(name: string): CmNode
    {
        const n = new CmNode(ELEMENT);
        n.name = name;
        return n;
    }

    /** Parse the content model starting at '(' and return it printed. */
    parse(): string
    {
        const p = this.p;
        p.i++;
        p.skip_blanks();
        const root = p.at("#PCDATA") ? this.parseMixed() : this.parseChildren(1);
        const sb: string[] = [];
        ContentModel.print(sb, root!);
        return sb.join("");
    }

    parseOccur(): number
    {
        const p = this.p;
        const c = p.cur();
        if (c === "?") { p.i++; return OPT; }
        if (c === "*") { p.i++; return MULT; }
        if (c === "+") { p.i++; return PLUS; }
        return ONCE;
    }

    /** Port of xmlParseElementMixedContentDecl, the '(' and blanks have been skipped. */
    parseMixed(): CmNode | null
    {
        const p = this.p;
        let ret: CmNode | null = null;
        let cur: CmNode | null = null;
        let elem: string | null = null;
        p.i += 7; // #PCDATA
        p.skip_blanks();
        if (p.cur() === ")")
        {
            p.i++;
            ret = new CmNode(PCDATA);
            if (p.cur() === "*")
            {
                ret.ocur = MULT;
                p.i++;
            }
            return ret;
        }
        if (p.cur() === "(" || p.cur() === "|")
        {
            ret = cur = new CmNode(PCDATA);
        }
        while (p.cur() === "|")
        {
            p.i++;
            const n = new CmNode(OR);
            if (elem === null)
            {
                ContentModel.setC1(n, cur);
                ret = cur = n;
            }
            else
            {
                ContentModel.setC2(cur!, n);
                ContentModel.setC1(n, ContentModel.element(elem));
                cur = n;
            }
            p.skip_blanks();
            elem = p.parse_name();
            if (elem === null) throw p.cm_error("xmlParseElementMixedContentDecl : Name expected");
            p.skip_blanks();
        }
        if (p.cur() === ")" && p.nxt(1) === "*")
        {
            if (elem !== null) ContentModel.setC2(cur!, ContentModel.element(elem));
            if (ret !== null) ret.ocur = MULT;
            p.i += 2;
        }
        else
        {
            throw p.cm_error("xmlParseElementMixedContentDecl : '|' or ')*' expected");
        }
        return ret;
    }

    /** Port of xmlParseElementChildrenContentDeclPriv, the '(' has been skipped. */
    parseChildren(depth: number): CmNode
    {
        const p = this.p;
        let ret: CmNode;
        let cur: CmNode;
        let last: CmNode | null = null;
        let type = "";
        if (depth > 256)
        {
            throw p.fatal("xmlParseElementChildrenContentDecl : depth " + depth + " too deep, use XML_PARSE_HUGE");
        }
        p.skip_blanks();
        if (p.cur() === "(")
        {
            p.i++;
            cur = ret = this.parseChildren(depth + 1);
        }
        else
        {
            const elem = p.parse_name();
            if (elem === null) throw p.cm_error("ContentDecl : Name or '(' expected");
            cur = ret = ContentModel.element(elem);
            cur.ocur = this.parseOccur();
        }
        while (true)
        {
            p.skip_blanks();
            const c = p.cur();
            if (c === ")") break;
            if (c === "," || c === "|")
            {
                if (type === "") type = c;
                else if (type !== c) throw p.cm_error("xmlParseElementChildrenContentDecl : '" + type + "' expected");
                p.i++;
                const op = new CmNode(c === "," ? SEQ : OR);
                if (last === null)
                {
                    ContentModel.setC1(op, ret);
                    ret = cur = op;
                }
                else
                {
                    ContentModel.setC2(cur, op);
                    ContentModel.setC1(op, last);
                    cur = op;
                    last = null;
                }
            }
            else
            {
                throw p.cm_error("ContentDecl : ',' '|' or ')' expected");
            }
            p.skip_blanks();
            if (p.cur() === "(")
            {
                p.i++;
                last = this.parseChildren(depth + 1);
            }
            else
            {
                const elem = p.parse_name();
                if (elem === null) throw p.cm_error("ContentDecl : Name or '(' expected");
                last = ContentModel.element(elem);
                last.ocur = this.parseOccur();
            }
        }
        if (last !== null) ContentModel.setC2(cur, last);
        p.i++; // )

        const o = p.cur();
        if (o === "?")
        {
            ret.ocur = (ret.ocur === PLUS || ret.ocur === MULT) ? MULT : OPT;
            p.i++;
        }
        else if (o === "*")
        {
            ret.ocur = MULT;
            // Some normalization: (a | b* | c?)* == (a | b | c)*
            for (let k: CmNode | null = ret; k !== null && k.type === OR; k = k.c2)
            {
                if (k.c1 !== null && (k.c1.ocur === OPT || k.c1.ocur === MULT)) k.c1.ocur = ONCE;
                if (k.c2 !== null && (k.c2.ocur === OPT || k.c2.ocur === MULT)) k.c2.ocur = ONCE;
            }
            p.i++;
        }
        else if (o === "+")
        {
            let found = false;
            ret.ocur = (ret.ocur === OPT || ret.ocur === MULT) ? MULT : PLUS;
            // Some normalization: (a | b*)+ == (a | b)* and (a | b?)+ == (a | b)*
            for (let k: CmNode | null = cur; k !== null && k.type === OR; k = k.c2)
            {
                if (k.c1 !== null && (k.c1.ocur === OPT || k.c1.ocur === MULT)) { k.c1.ocur = ONCE; found = true; }
                if (k.c2 !== null && (k.c2.ocur === OPT || k.c2.ocur === MULT)) { k.c2.ocur = ONCE; found = true; }
            }
            if (found) ret.ocur = MULT;
            p.i++;
        }
        return ret;
    }

    static printOccur(out: string[], n: CmNode): void
    {
        switch (n.ocur)
        {
        case OPT: out.push("?"); break;
        case MULT: out.push("*"); break;
        case PLUS: out.push("+"); break;
        default: break;
        }
    }

    /** Port of xmlBufDumpElementContent. */
    static print(out: string[], content: CmNode): void
    {
        out.push("(");
        let cur: CmNode = content;
        do
        {
            if (cur.type === SEQ || cur.type === OR)
            {
                if (cur !== content && cur.parent !== null && (cur.type !== cur.parent.type || cur.ocur !== ONCE))
                {
                    out.push("(");
                }
                cur = cur.c1!;
                continue;
            }
            out.push(cur.type === PCDATA ? "#PCDATA" : cur.name);
            while (cur !== content)
            {
                const parent: CmNode = cur.parent!;
                if ((cur.type === OR || cur.type === SEQ) && (cur.type !== parent.type || cur.ocur !== ONCE))
                {
                    out.push(")");
                }
                ContentModel.printOccur(out, cur);
                if (cur === parent.c1)
                {
                    if (parent.type === SEQ) out.push(" , ");
                    else if (parent.type === OR) out.push(" | ");
                    cur = parent.c2!;
                    break;
                }
                cur = parent;
            }
        }
        while (cur !== content);
        out.push(")");
        ContentModel.printOccur(out, content);
    }
}
