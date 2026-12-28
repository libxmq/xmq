/* libxmq - Copyright (C) 2023-2026 Fredrik Öhrström (spdx: MIT) */

/**
 * Parsing xmq into a document. XMQParseIntoDOM is a port of the Java XMQParseIntoDOM (a
 * port of the parse callbacks of the C xmq.c), it builds the tree of tree.ts, which
 * parse_xmq then turns into the nodes of an XMQDoc (xmqdoc.ts). Embedded xml (<...>) is
 * parsed with the xml parser of xmlparser.ts, like C.
 */

import { ParseErrorCode } from "./errors.js";
import { XMQParser } from "./parser.js";
import { TAttr, TDocument, TElement, TNode, TNs, XML_NS } from "./tree.js";
import { unQuote } from "./trim.js";
import { XmlParseError, XmlParser } from "./xmlparser.js";
import { tree_to_nodes, XMQDoc } from "./xmqdoc.js";

/**
 * C strtol(s + start, NULL, base) for base 10 or 16: an optional sign, for base 16 an
 * optional 0x, the digits as far as they go, 0 if there are none. A value that does not
 * fit a long is LONG_MAX (or LONG_MIN).
 */
export function c_strtol(s: string, start: number, base: number): number
{
    let i = start;
    let neg = false;
    if (s.charAt(i) === "-" || s.charAt(i) === "+")
    {
        neg = s.charAt(i) === "-";
        i++;
    }
    const digit = (c: string) => base === 16 ? /[0-9a-fA-F]/.test(c) : /[0-9]/.test(c);
    if (base === 16 && s.charAt(i) === "0" && (s.charAt(i + 1) === "x" || s.charAt(i + 1) === "X") && digit(s.charAt(i + 2))) i += 2;
    let v = 0n;
    let any = false;
    while (i < s.length && digit(s.charAt(i)))
    {
        v = v * BigInt(base) + BigInt(parseInt(s.charAt(i), base));
        if (v > 9223372036854775807n) v = 9223372036854775808n;
        any = true;
        i++;
    }
    if (!any) return 0;
    if (neg) v = -v;
    if (v > 9223372036854775807n) return Number.MAX_SAFE_INTEGER;
    return Number(v);
}

/** Java XMQParseIntoDOM.potentially_add_leading_ending_space */
export function potentially_add_leading_ending_space(s: string): string
{
    if (s.length === 0) return s;
    const prefix = s.charAt(0) === "'";
    const postfix = s.charAt(s.length - 1) === "'";
    if (!prefix && !postfix) return s;
    return (prefix ? " " : "") + s + (postfix ? " " : "");
}

/** Java XMQParseIntoDOM.find_ns: a declaration on node or above, also one without uri yet. */
function find_ns(node: TNode | null, prefix: string | null): TNs | null
{
    for (let cur = node; cur !== null; cur = cur.parent)
    {
        if (cur instanceof TElement)
        {
            for (const ns of cur.nsDefs)
            {
                if (ns.prefix === prefix) return ns;
            }
        }
    }
    return null;
}

/** Java XMQParseIntoDOM.default_namespace: that of an element without prefix that is added to parent, or null. */
function default_namespace(parent: TNode): TNs | null
{
    // An ancestor without prefix is itself in the default namespace, so normally the parent decides.
    for (let n: TNode | null = parent; n instanceof TElement; n = n.parent)
    {
        if (n.ns === null || n.ns.prefix === null) return n.ns;
        for (const ns of n.nsDefs)
        {
            // xmlns='' ends the default namespace.
            if (ns.prefix === null) return ns.uri !== null && ns.uri.length > 0 ? ns : null;
        }
    }
    return null;
}

/**
 * Java XMQParseIntoDOM.redeclare_namespace: declare the prefix of ns, which belongs to an
 * ancestor, again on the element. The element and its attributes so far, that use the
 * prefix, get the new declaration.
 */
function redeclare_namespace(element: TElement, ns: TNs): TNs
{
    const own = element.declareNs(ns.prefix, null);
    if (element.ns === ns) element.ns = own;
    for (const a of element.attributes)
    {
        if (a.ns === ns) a.ns = own;
    }
    return own;
}

/** The parser that builds the tree (Java XMQParseIntoDOM). */
export class XMQParseIntoDOM extends XMQParser
{
    doc_ = new TDocument();
    private element_stack_: (TNode | null)[] = []; // The top is the current parent.
    private element_last_: TNode | null = null; // The last created node.
    private parsing_doctype_ = false;
    private parsing_pi_ = false;
    private pi_name_: string | null = null;
    private element_namespace_: string | null = null;
    private attribute_namespace_: string | null = null;
    private declaring_xmlns_ = false;
    private declaring_xmlns_namespace_: TNs | null = null;
    private root_created_ = false; // The first element is the root of the document.
    private compound_text_: string | null = null; // Collects the compound value of a pi or a doctype.

    protected setup(): void
    {
        this.doc_ = new TDocument();
        this.element_stack_ = [this.doc_];
        this.element_last_ = null;
        this.root_created_ = false;
        this.compound_text_ = null;
    }

    /**
     * XMQParseIntoDOM.top: the node that gets the new children, the top of the stack, or
     * the document when the top is not a node, eg in the body of a pi ?a { b }.
     */
    private top(): TNode
    {
        const n = this.element_stack_[this.element_stack_.length - 1];
        return n !== null && n !== undefined ? n : this.doc_;
    }

    private push(n: TNode | null): void
    {
        this.element_stack_.push(n);
    }

    private pop(): TNode | null
    {
        return this.element_stack_.pop() ?? null;
    }

    /** XMQParseIntoDOM.un_quote: xmq_un_quote(start, stop, true, true) of a quote token. */
    private un_quote(start: number, stop: number): string
    {
        return unQuote(this.buffer_, start, stop, true, true);
    }

    /** XMQParseIntoDOM.add_text: add a text node, merged with a previous text node. */
    private add_text(parent: TNode | null, content: string): TNode | null
    {
        if (parent === null) return null;
        return parent.addChild(new TNode("text", "", content));
    }

    /** XMQParseIntoDOM.create_node */
    private create_node(start: number, stop: number): void
    {
        const name = this.buffer_.substring(start, stop);

        if (name === "!DOCTYPE")
        {
            this.parsing_doctype_ = true;
            return;
        }
        if (name.length > 0 && name.charAt(0) === "?")
        {
            this.parsing_pi_ = true;
            this.pi_name_ = name.substring(1);
            return;
        }

        const new_node = new TElement(name);
        if (!this.root_created_)
        {
            // There is no implicit root (the C --root option is not supported).
            this.root_created_ = true;
            this.doc_.setRootElement(new_node);
        }
        const parent = this.top();
        if (new_node.parent === null) parent.addChild(new_node);

        if (this.element_namespace_ !== null)
        {
            // Have a namespace before the element name, eg abc:work
            let ns = new_node.searchNs(this.element_namespace_);
            if (ns === null)
            {
                // The namespace does not yet exist. Lets hope it will be declared
                // inside the attributes of this node. Use a temporary uri for now.
                ns = new_node.declareNs(this.element_namespace_, null);
            }
            new_node.ns = ns;
            this.element_namespace_ = null;
        }
        else
        {
            new_node.ns = default_namespace(parent);
        }
        this.element_last_ = new_node;
    }

    protected do_whitespace(): void
    {
    }

    /**
     * XMQParseIntoDOM.do_embedded_xml (C parse_xmq_embedded_xml): parse the fragment as an
     * xml document (no_cdata, no_blanks) and add its root element to the current element,
     * after the comments and processing instructions before it. The xml declaration and
     * the doctype are dropped. Like C, a fragment that the xml parser rejects gives "error
     * parsing xml", the messages of the xml parser are not shown.
     */
    protected do_embedded_xml(start: number, stop: number): void
    {
        let node: TElement | null = null;
        let fdoc: TDocument | null = null;
        try
        {
            const p = new XmlParser(this.buffer_.substring(start, stop), this.source_, true, true);
            p.no_blanks_ = true;
            fdoc = p.parse_document().node as TDocument;
            node = fdoc.rootElement();
        }
        catch (e)
        {
            if (!(e instanceof XmlParseError)) throw e;
            node = null;
        }
        if (node === null)
        {
            throw this.error_here(ParseErrorCode.XMQ_ERROR_PARSING_XML);
        }
        // The comments and processing instructions before the root element are added
        // before it, like an xmq comment (they also become element_last), as reading an
        // xml file keeps them.
        for (const k of [...fdoc!.children])
        {
            if (k === node) break;
            if (k.kind !== "comment" && k.kind !== "pi") continue;
            k.unlink();
            this.top().addChild(k);
            this.element_last_ = k;
        }
        node.unlink();
        if (!this.root_created_)
        {
            // There is no implicit root (the C --root option is not supported).
            this.root_created_ = true;
            this.doc_.setRootElement(node);
        }
        if (node.parent === null) this.top().addChild(node);
        this.element_last_ = node;
    }

    protected do_quote(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.element_last_ = this.add_text(this.top(), this.un_quote(start, stop));
    }

    /** XMQParseIntoDOM.finish_pi: create the pi whose name was found before the content. */
    private finish_pi(content: string): void
    {
        this.top().addChild(new TNode("pi", this.pi_name_ ?? "", potentially_add_leading_ending_space(content)));
        this.parsing_pi_ = false;
        this.pi_name_ = null;
    }

    /**
     * XMQParseIntoDOM.finish_doctype: the C and Java xmq check the doctype with the xml parser
     * (doctype could not be parsed), the javascript version keeps the text as it is.
     */
    private finish_doctype(content: string): void
    {
        this.doc_.appendRaw(new TNode("dtd", "", content));
        this.parsing_doctype_ = false;
    }

    protected do_element_value_quote(start_line: number, start_col: number, start: number, stop: number): void
    {
        const trimmed = this.un_quote(start, stop);
        if (this.parsing_pi_)
        {
            this.finish_pi(trimmed);
        }
        else if (this.parsing_doctype_)
        {
            this.finish_doctype(trimmed);
        }
        else
        {
            this.add_text(this.element_last_, trimmed);
        }
    }

    protected do_element_value_compound_quote(start_line: number, start_col: number, start: number, stop: number): void
    {
        if (this.compound_text_ !== null)
        {
            this.compound_text_ += this.un_quote(start, stop);
            return;
        }
        this.do_quote(start_line, start_col, start, stop);
    }

    protected do_attr_value_quote(start_line: number, start_col: number, start: number, stop: number): void
    {
        const trimmed = this.un_quote(start, stop);
        if (this.declaring_xmlns_)
        {
            if (this.declaring_xmlns_namespace_ !== null)
            {
                this.update_namespace_href(this.declaring_xmlns_namespace_, trimmed);
            }
            this.declaring_xmlns_ = false;
            this.declaring_xmlns_namespace_ = null;
            return;
        }
        this.add_text(this.element_last_, trimmed);
    }

    protected do_attr_value_compound_quote(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.do_quote(start_line, start_col, start, stop);
    }

    /** XMQParseIntoDOM.char_entity: the character of eg &#10; or &#xa;, or null for another entity. */
    private char_entity(start: number, stop: number): string | null
    {
        const tmp = this.buffer_.substring(start, stop);
        if (tmp.length < 2 || tmp.charAt(1) !== "#") return null;
        // The number is read like C strtol: the leading digits, 0 if there are none, eg &#; or &#10a;.
        const hex = tmp.charAt(2) === "x";
        const uc = c_strtol(tmp, hex ? 3 : 2, hex ? 16 : 10);
        // Reject character entities outside the valid Unicode range, ie #2000000.
        if (uc < 0 || uc > 0x10ffff)
        {
            throw this.error_here(ParseErrorCode.XMQ_ERROR_INVALID_CHAR);
        }
        // The character 0 ends the C string: an empty text.
        return uc === 0 ? "" : String.fromCodePoint(uc);
    }

    /** XMQParseIntoDOM.entity_text: the text of an entity in a pi, a character or the entity as written. */
    private entity_text(start: number, stop: number): string
    {
        return this.char_entity(start, stop) ?? this.buffer_.substring(start, stop);
    }

    /** XMQParseIntoDOM.create_entity: a character reference is text, a named one an entity node. */
    private create_entity(start: number, stop: number, parent: TNode | null): TNode | null
    {
        // There is no node for the value, eg the value of a processing instruction
        // attribute ?a(b=&x;), the value is dropped.
        if (parent === null) return null;
        const ch = this.char_entity(start, stop);
        if (ch !== null) return parent.addChild(new TNode("text", "", ch));
        // Named references are kept as is. Like xmlNewReference, drop the & and a
        // trailing ; if present (&ff needs no ; and a lone & gives an empty name).
        let name = this.buffer_.substring(start + 1, stop);
        if (name.endsWith(";")) name = name.substring(0, name.length - 1);
        return parent.appendRaw(new TNode("entity", name));
    }

    protected do_entity(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.element_last_ = this.create_entity(start, stop, this.top());
    }

    protected do_element_value_entity(start_line: number, start_col: number, start: number, stop: number): void
    {
        // A pi has only text, the content of ?a=&amp; is the text of the entity.
        if (this.parsing_pi_)
        {
            this.finish_pi(this.entity_text(start, stop));
            return;
        }
        this.create_entity(start, stop, this.element_last_);
    }

    protected do_element_value_compound_entity(start_line: number, start_col: number, start: number, stop: number): void
    {
        if (this.compound_text_ !== null)
        {
            this.compound_text_ += this.entity_text(start, stop);
            return;
        }
        this.do_entity(start_line, start_col, start, stop);
    }

    protected do_attr_value_entity(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.create_entity(start, stop, this.element_last_);
    }

    protected do_attr_value_compound_entity(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.do_entity(start_line, start_col, start, stop);
    }

    protected do_comment(start_line: number, start_col: number, start: number, stop: number): void
    {
        const c = new TNode("comment", "", this.xmq_un_comment(start, stop));
        this.top().appendRaw(c);
        this.element_last_ = c;
    }

    protected do_comment_continuation(start_line: number, start_col: number, start: number, stop: number): void
    {
        // We have ///* alfa *///* beta *///* gamma *///
        // and this function is invoked with "* beta *///"
        let k = stop - 1;
        let n = 0;
        while (k > start && this.buffer_.charAt(k) === "/")
        {
            n++;
            k--;
        }
        const trimmed = this.xmq_un_comment(start - n, stop);
        const last = this.element_last_;
        if (last !== null)
        {
            last.content = last.content + "\n" + trimmed;
        }
    }

    protected do_element_key(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.create_node(start, stop);
    }

    protected do_element_name(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.create_node(start, stop);
    }

    protected do_element_ns(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.element_namespace_ = this.buffer_.substring(start, stop);
    }

    protected do_apar_left(): void
    {
        this.push(this.element_last_);
    }

    /**
     * XMQParseIntoDOM.end_valueless_ns_declaration (C end_valueless_ns_declaration): a
     * namespace declaration without a value, eg xmlns:abc without = uri, declares nothing.
     */
    private end_valueless_ns_declaration(): void
    {
        if (this.declaring_xmlns_)
        {
            this.declaring_xmlns_ = false;
            this.declaring_xmlns_namespace_ = null;
        }
    }

    protected do_apar_right(): void
    {
        this.end_valueless_ns_declaration();
        this.element_last_ = this.pop();
    }

    protected do_cpar_left(): void
    {
        // A pi and a doctype have no node yet, their parts are collected as text.
        if (this.parsing_pi_ || this.parsing_doctype_) this.compound_text_ = "";
        this.push(this.element_last_);
    }

    protected do_cpar_right(): void
    {
        this.element_last_ = this.pop();
        if (this.compound_text_ !== null)
        {
            const text = this.compound_text_;
            this.compound_text_ = null;
            if (this.parsing_pi_) this.finish_pi(text);
            else this.finish_doctype(text);
        }
    }

    protected do_brace_left(): void
    {
        this.push(this.element_last_);
        // The document is at the bottom of the stack, then one entry per nesting level.
        if (this.element_stack_.length > XMQParser.MAX_NESTING_DEPTH + 1)
        {
            throw this.error_here(ParseErrorCode.XMQ_ERROR_TOO_DEEP);
        }
    }

    protected do_brace_right(): void
    {
        this.element_last_ = this.pop();
    }

    protected do_equals(): void
    {
    }

    protected do_equals_done(): void
    {
    }

    /** XMQParseIntoDOM.update_namespace_href: xmlns='' removes the default namespace. */
    private update_namespace_href(declared: TNs, href: string): void
    {
        let ns = declared;
        const element = this.top();
        if (element instanceof TElement && ns.prefix !== null && find_ns(element.parent, ns.prefix) === ns)
        {
            ns = redeclare_namespace(element, ns);
        }
        ns.uri = href;
        if (href.length === 0 && ns.prefix === null && element instanceof TElement && element.ns === ns)
        {
            element.ns = null;
        }
    }

    protected do_attr_value_text(start_line: number, start_col: number, start: number, stop: number): void
    {
        if (this.declaring_xmlns_)
        {
            if (this.declaring_xmlns_namespace_ !== null)
            {
                this.update_namespace_href(this.declaring_xmlns_namespace_, this.buffer_.substring(start, stop));
            }
            this.declaring_xmlns_ = false;
            this.declaring_xmlns_namespace_ = null;
            return;
        }
        this.add_text(this.element_last_, this.buffer_.substring(start, stop));
    }

    protected do_element_value_text(start_line: number, start_col: number, start: number, stop: number): void
    {
        const text = this.buffer_.substring(start, stop);
        if (this.parsing_pi_)
        {
            this.finish_pi(text);
        }
        else if (this.parsing_doctype_)
        {
            this.finish_doctype(text);
        }
        else
        {
            this.add_text(this.element_last_, text);
        }
    }

    protected do_ns_declaration(start_line: number, start_col: number, start: number, stop: number, stop_suffix: number): void
    {
        this.end_valueless_ns_declaration();
        // A namespace declaration attribute, either a default declaration xmlns=... or
        // xmlns:prefix=... The difference is that stop_suffix is stop (xmlns=) or after
        // stop (xmlns:foo=).
        const element = this.top();
        if (!(element instanceof TElement))
        {
            // There is no element node, eg a processing instruction element.
            this.declaring_xmlns_ = true;
            this.declaring_xmlns_namespace_ = null;
            return;
        }
        let ns: TNs | null;
        if (stop === stop_suffix)
        {
            // A default namespace, eg: xmlns=uri
            ns = null;
            for (const d of element.nsDefs)
            {
                if (d.prefix === null)
                {
                    ns = d;
                    break;
                }
            }
            if (ns === null) ns = element.declareNs(null, null);
            // An element without prefix has the inherited default namespace (or none),
            // the default namespace declared on the element itself replaces it.
            if (element.ns === null || element.ns.prefix === null)
            {
                element.ns = ns;
            }
        }
        else
        {
            // A namespace with a prefix: xmlns:prefix=uri
            const name = this.buffer_.substring(stop + 1, stop_suffix);
            ns = find_ns(element, name);
            if (ns === null && name === "xml") ns = XML_NS;
            if (ns === null) ns = element.declareNs(name, null);
        }
        this.declaring_xmlns_ = true;
        this.declaring_xmlns_namespace_ = ns;
    }

    protected do_attr_key(start_line: number, start_col: number, start: number, stop: number): void
    {
        this.end_valueless_ns_declaration();
        const key = this.buffer_.substring(start, stop);
        const element = this.top();
        if (!(element instanceof TElement))
        {
            // There is no element node, eg a processing instruction with attributes.
            // The attribute is created but not attached.
            this.element_last_ = new TAttr(key);
            this.attribute_namespace_ = null;
            return;
        }
        const attr = new TAttr(key);
        if (this.attribute_namespace_ !== null)
        {
            let ns = find_ns(element, this.attribute_namespace_);
            if (ns === null && this.attribute_namespace_ === "xml") ns = XML_NS;
            if (ns === null)
            {
                // The namespace does not yet exist. Lets hope it will be declared
                // inside the attributes of this node. Use a temporary uri for now.
                ns = element.declareNs(this.attribute_namespace_, null);
            }
            attr.ns = ns;
            this.attribute_namespace_ = null;
        }
        element.addAttribute(attr);
        this.element_last_ = attr;
    }

    protected do_ns_colon(): void
    {
    }

    protected do_attr_ns(start_line: number, start_col: number, start: number, stop: number): void
    {
        if (!this.declaring_xmlns_)
        {
            // Normal attribute namespace found before the attribute key, eg x:alfa=123
            this.attribute_namespace_ = this.buffer_.substring(start, stop);
        }
    }
}

/**
 * Parse xmq into a document.
 * @param xmq The xmq text.
 * @param source Where the xmq comes from, for the error messages.
 * @throws XMQParseError If the xmq cannot be parsed.
 */
export function parse_xmq(xmq: string, source: string): XMQDoc
{
    const p = new XMQParseIntoDOM();
    p.parse(xmq, source);
    return XMQDoc.make_(tree_to_nodes(p.doc_));
}
