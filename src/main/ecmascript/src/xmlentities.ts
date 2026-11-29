/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/**
 * The explicit expansion of entities, like xmqExpandEntities in C (xml_expand_entities in
 * parts/xml_parser.c) and XmlEntityExpander in Java, for a W3C DOM that parse made.
 *
 * Every reference to a declared internal general entity, also inside an attribute value,
 * is replaced by its replacement text parsed as content (xmlparser.ts) at the position of
 * the reference, so the namespaces in scope there are used. References inside the
 * replacement text are expanded too. Character references, undeclared entities and
 * external entities (never loaded) are kept. Adjacent text nodes are merged. The
 * declarations come from the doctype text that parse remembered, parsed like C parses the
 * doctype of xmq ("<!DOCTYPE " + text + "><foo></foo>").
 *
 * The limits of libxml2 are those of C: loops, 19 nested entities (20 inputs counting the
 * document) and the amplification factor 5 once more than 1MB (UTF-8 bytes) has been
 * expanded. On an error the references expanded so far stay expanded, the one being
 * expanded is kept.
 *
 * The tree walks are loops, not recursion, since a browser's stack is too small for 10000
 * nested elements.
 */

import { to_w3c } from "./dom.js";
import { attrParts, doctypeText, entityName, isEntityText, markAttrParts, nsDecls, unmarkAttrParts, xmqSource, type AttrPart } from "./marks.js";
import { TAttr, TElement, TNode, TNs } from "./tree.js";
import { INTERNAL_GENERAL, XmlDoc, XmlEntityDecl, XmlParseError, XmlParser, type NsScope } from "./xmlparser.js";

const MAX_NESTING = 20;
const ALLOWED_EXPANSION = 1000000;
const MAX_AMPLIFICATION = 5;

const XMLNS_NS = "http://www.w3.org/2000/xmlns/";

/** The options of expandEntities. */
export interface ExpandEntitiesOptions
{
    /**
     * The source name in the messages, default the source given to parse (C names the
     * file that was read).
     */
    source?: string;
    /**
     * Receives the warnings and recoverable errors of the xml parser, each a full report
     * like the ones xmq prints to stderr, eg a namespace prefix that is not defined in
     * a replacement text. Default: no warnings.
     */
    onWarning?: (message: string) => void;
}

/** The number of bytes of the text in UTF-8, the C limits count bytes. */
function utf8_length(s: string): number
{
    let n = 0;
    for (let i = 0; i < s.length; i++)
    {
        const c = s.charCodeAt(i);
        if (c < 0x80) n += 1;
        else if (c < 0x800) n += 2;
        else if (c >= 0xd800 && c <= 0xdbff && i + 1 < s.length) { n += 4; i++; }
        else n += 3;
    }
    return n;
}

/** True if the node is a text node that is not an entity reference (a plain text). */
function is_plain_text(n: Node | null): n is Text
{
    return n !== null && n.nodeType === 3 && !isEntityText(n);
}

/**
 * The namespaces in scope at node, like xmlSearchNs from where the replacement text is
 * parsed: the namespace declarations of the element and its ancestors, the innermost
 * first. The declarations of an element with undeclared prefixes come from its marks,
 * the others from its xmlns attributes.
 */
function scope_of(node: Node): NsScope
{
    return (prefix: string | null) =>
    {
        for (let n: Node | null = node; n !== null && n.nodeType === 1; n = n.parentNode)
        {
            const e = n as Element;
            const decls = nsDecls(e);
            if (decls !== undefined)
            {
                for (const d of decls)
                {
                    if (d.prefix === prefix) return new TNs(d.prefix, d.href);
                }
                continue;
            }
            for (let k = 0; k < e.attributes.length; k++)
            {
                const a = e.attributes[k];
                if (a.namespaceURI !== XMLNS_NS) continue;
                const p = a.name === "xmlns" ? null : a.name.startsWith("xmlns:") ? a.name.substring(6) : undefined;
                if (p === prefix) return new TNs(p, a.value);
            }
        }
        return null;
    };
}

/** The namespaces in scope at an element of a replacement text, then those of outer. */
function tree_scope(e: TElement, outer: NsScope): NsScope
{
    return (prefix: string | null) =>
    {
        for (let n: TNode | null = e; n instanceof TElement; n = n.parent)
        {
            const d = XmlParser.declared_on(n, prefix);
            if (d !== null) return d;
        }
        return outer(prefix);
    };
}

/** The qualified name of an element or attribute of the tree. */
function qname(name: string, ns: TNs | null): string
{
    return ns !== null && ns.prefix !== null ? ns.prefix + ":" + name : name;
}

/** Append a node to a child list, a text is merged into a text before it. */
function push_merged(out: TNode[], n: TNode): void
{
    const last = out.length > 0 ? out[out.length - 1] : null;
    if (n.kind === "text" && last !== null && last.kind === "text")
    {
        last.content += n.content;
        return;
    }
    out.push(n);
}

/** XmlEntityExpander */
class XmlEntityExpander
{
    readonly active_: XmlEntityDecl[] = [];
    expanded_size_ = 0;
    /**
     * The replacement text parsed last, errors outside of a parse are reported at its
     * start like C (and libxml2) report them in the current input, "" at first.
     */
    buf_ = "";

    constructor(readonly doc_: Document, readonly xdoc_: XmlDoc, readonly attr_cdata_: Map<string, boolean>,
                readonly input_size_: number, readonly source_: string,
                readonly messages_: ((message: string) => void) | null)
    {
    }

    /** An error at the start of the text parsed last. */
    error(msg: string): XmlParseError
    {
        return new XmlParser(this.buf_, this.source_, false, false).fatal(msg, 0);
    }

    /**
     * The internal general entity to expand for a reference, null if the reference is
     * kept. A predefined entity (eg &amp;, kept as an entity text by parse) is text in C,
     * never a reference.
     */
    expandable(name: string | null): XmlEntityDecl | null
    {
        if (name === null || name.startsWith("#")) return null; // Character reference node (from xmq).
        if (XmlParser.predefined(name) !== null) return null;
        const decl = this.xdoc_.getEntity(name);
        if (decl === null) return null; // Undeclared, kept.
        if (decl.etype !== INTERNAL_GENERAL) return null; // External entities are never loaded.
        return decl;
    }

    enter(decl: XmlEntityDecl, value_len: number): void
    {
        for (const a of this.active_)
        {
            if (a === decl) throw this.error("Detected an entity reference loop");
        }
        // libxml2 limits the input stack, the document is one of the inputs.
        if (this.active_.length + 1 >= MAX_NESTING) throw this.error("Maximum entity nesting depth exceeded");
        this.expanded_size_ += value_len;
        if (this.expanded_size_ > ALLOWED_EXPANSION && Math.floor(this.expanded_size_ / MAX_AMPLIFICATION) > this.input_size_)
        {
            throw this.error("Maximum entity amplification factor exceeded, see xmlCtxtSetMaxAmplification.");
        }
        this.active_.push(decl);
    }

    leave(): void
    {
        this.active_.pop();
    }

    /**
     * XmlEntityExpander.expandChildren: the attributes of an element, then its children in
     * order, the elements before the nodes after them, like the recursion of C and Java.
     */
    expandChildren(root: Node): void
    {
        if (root.nodeType === 1) this.expandAttrs(root as Element);
        const stack: (Node | null)[] = [];
        let c: Node | null = root.firstChild;
        while (true)
        {
            while (c !== null)
            {
                const next: Node | null = c.nextSibling;
                if (c.nodeType === 3)
                {
                    const decl = this.expandable(entityName(c));
                    if (decl !== null) this.expandRef(c as Text, decl);
                }
                else if (c.nodeType === 1)
                {
                    this.expandAttrs(c as Element);
                    stack.push(next);
                    c = c.firstChild;
                    continue;
                }
                c = next;
            }
            if (stack.length === 0) break;
            c = stack.pop()!;
        }
    }

    expandAttrs(e: Element): void
    {
        // A copy, an expanded attribute can be replaced by a new attribute node.
        const attrs: Attr[] = [];
        for (let k = 0; k < e.attributes.length; k++) attrs.push(e.attributes[k]);
        for (const a of attrs) this.expandAttr(e, a);
    }

    expandRef(ref: Text, decl: XmlEntityDecl): void
    {
        // The replacement text, and the entities inside it, are expanded in the tree of
        // tree.ts. Then the result takes the place of the reference in one step, a W3C DOM
        // can be slow to change one node at a time (the child lists of @xmldom/xmldom are
        // arrays). On an error the document is not changed, like C removes the partly
        // parsed content. The namespaces in scope are those where the reference is.
        const parent = ref.parentNode!;
        const content = this.expandText(decl, scope_of(parent));
        const frag = this.doc_.createDocumentFragment();
        for (const c of content) frag.appendChild(to_w3c(c, this.doc_));
        parent.insertBefore(frag, ref);
        parent.removeChild(ref);
    }

    /**
     * The replacement text of an entity parsed as content (Java expandRef, into the
     * container), with the entities inside it expanded.
     */
    expandText(decl: XmlEntityDecl, scope: NsScope): TNode[]
    {
        const v = decl.content === null ? "" : decl.content;
        this.enter(decl, utf8_length(v));
        // The replacement text is an input of its own, its end of lines are normalized.
        const p = new XmlParser(v, this.source_, true, false);
        p.messages_ = this.messages_;
        // The attributes of the replacement text are normalized by their declared types too.
        for (const [k, t] of this.attr_cdata_) p.attr_cdata_.set(k, t);
        this.buf_ = v;
        const container = new TElement("entity");
        p.parse_content_chunk(this.xdoc_, container, scope);
        this.expandTree(container, scope);
        this.leave();
        return container.children;
    }

    /**
     * expandChildren for the tree of a replacement text: the attributes of an element,
     * then its children in order, the elements before the nodes after them. The child
     * lists are built anew with the expansions in them, adjacent texts merged (Java
     * mergeText merges them at the end).
     */
    expandTree(root: TElement, outer: NsScope): void
    {
        interface Frame { e: TElement; old: TNode[]; k: number; out: TNode[] }
        const frame = (e: TElement): Frame =>
        {
            for (const a of e.attributes) this.expandTreeAttr(e, a);
            return { e, old: e.children, k: 0, out: [] };
        };
        const stack: Frame[] = [frame(root)];
        while (stack.length > 0)
        {
            const f = stack[stack.length - 1];
            if (f.k >= f.old.length)
            {
                f.e.children = f.out;
                for (const c of f.out) c.parent = f.e;
                stack.pop();
                continue;
            }
            const c = f.old[f.k++];
            if (c.kind === "entity")
            {
                const decl = this.expandable(c.name);
                if (decl !== null)
                {
                    for (const x of this.expandText(decl, tree_scope(f.e, outer))) push_merged(f.out, x);
                    continue;
                }
            }
            push_merged(f.out, c);
            if (c.kind === "element") stack.push(frame(c as TElement));
        }
    }

    /** expandAttr for an attribute of the tree, its children are its text and entity parts. */
    expandTreeAttr(e: TElement, a: TAttr): void
    {
        const parts: AttrPart[] = a.children.map(c => c.kind === "entity" ? { entity: c.name } : { text: c.content });
        const result = this.expandParts(qname(e.name, e.ns), qname(a.name, a.ns), parts);
        if (result === null) return;
        a.children = [];
        for (const c of result) a.appendRaw("entity" in c ? new TNode("entity", c.entity) : new TNode("text", "", c.text));
    }

    /**
     * Like libxml2 xmlAttrNormalizeSpace2 for the expanded value of an attribute declared
     * with a non CDATA type. Kept entity references count as non space.
     */
    static normalizeAttr(parts: AttrPart[]): AttrPart[]
    {
        const out: AttrPart[] = [];
        let started = false;
        let pending_space = false;
        for (const c of parts)
        {
            if (!("text" in c))
            {
                if (pending_space) out.push({ text: " " });
                pending_space = false;
                started = true;
                out.push(c);
                continue;
            }
            let b = "";
            for (let k = 0; k < c.text.length; k++)
            {
                const ch = c.text.charAt(k);
                if (ch === " ")
                {
                    if (started) pending_space = true;
                    continue;
                }
                if (pending_space) b += " ";
                pending_space = false;
                b += ch;
                started = true;
            }
            if (b.length > 0) out.push({ text: b });
        }
        return out;
    }

    expandAttr(e: Element, a: Attr): void
    {
        const parts = attrParts(a);
        if (parts === undefined || parts === null) return; // Plain text, or no value.
        const result = this.expandParts(e.tagName, a.name, parts);
        if (result !== null) set_value(e, a, result);
    }

    /**
     * The parts of an attribute value with the entities expanded, null if it has no
     * entity to expand (Java expandAttr). The qualified names of the element and the
     * attribute select the declared type, a value of another type than CDATA is normalized.
     */
    expandParts(element: string, attr: string, parts: AttrPart[]): AttrPart[] | null
    {
        let any = false;
        for (const c of parts)
        {
            if ("entity" in c && this.expandable(c.entity) !== null) any = true;
        }
        if (!any) return null;
        let result: AttrPart[] = [];
        let out = "";
        for (const c of parts)
        {
            let decl: XmlEntityDecl | null = null;
            if ("text" in c)
            {
                out += c.text;
            }
            else if ((decl = this.expandable(c.entity)) !== null)
            {
                out = this.expandAttrEntity(out, decl);
            }
            else
            {
                // A kept reference: the text before it becomes a text part.
                if (out.length > 0)
                {
                    result.push({ text: out });
                    out = "";
                }
                result.push(c);
            }
        }
        if (out.length > 0) result.push({ text: out });
        if (this.attr_cdata_.get(element + "\u0001" + attr) === false) result = XmlEntityExpander.normalizeAttr(result);
        return result;
    }

    /** Append the expanded replacement text of an entity referenced from an attribute value. */
    expandAttrEntity(out: string, decl: XmlEntityDecl): string
    {
        const v = decl.content === null ? "" : decl.content;
        if (v.indexOf("<") >= 0) throw this.error("'<' in entity '" + decl.name + "' is not allowed in attributes values");
        this.enter(decl, utf8_length(v));
        // Not an input of its own, the end of lines are not normalized (each becomes a space).
        const p = new XmlParser(v, this.source_, false, false);
        p.doc_ = this.xdoc_;
        this.buf_ = v;
        while (!p.eof())
        {
            const ch = p.cur();
            if (ch === "&")
            {
                if (p.nxt(1) === "#")
                {
                    out += String.fromCodePoint(p.parse_char_ref());
                    continue;
                }
                p.i++;
                const name = p.parse_name();
                if (name === null) throw p.fatal("xmlParseEntityRef: no name");
                if (p.cur() !== ";") throw p.fatal("EntityRef: expecting ';'");
                p.i++;
                const pre = XmlParser.predefined(name);
                if (pre !== null)
                {
                    out += pre;
                    continue;
                }
                const d = this.xdoc_.getEntity(name);
                if (d === null) throw p.fatal("Entity '" + name + "' not defined");
                if (d.etype !== INTERNAL_GENERAL)
                {
                    throw p.fatal("Attribute references external entity '" + name + "'");
                }
                out = this.expandAttrEntity(out, d);
                // Restore the scan of this value.
                this.buf_ = v;
                continue;
            }
            if (ch === "\t" || ch === "\n" || ch === "\r") out += " ";
            else out += ch;
            p.i++;
        }
        this.leave();
        return out;
    }
}

/** Set the value of an attribute from its parts, remembering the parts if an entity is kept. */
function set_value(e: Element, a: Attr, parts: AttrPart[]): void
{
    let value = "";
    let has_entity = false;
    for (const c of parts)
    {
        if ("entity" in c)
        {
            has_entity = true;
            value += "&" + c.entity + ";";
        }
        else
        {
            value += c.text;
        }
    }
    // Set through the element, some DOM implementations replace the attribute node.
    const ns = a.namespaceURI;
    if (ns === null) e.setAttribute(a.name, value);
    else e.setAttributeNS(ns, a.name, value);
    const attr = ns === null ? e.getAttributeNode(a.name) : e.getAttributeNodeNS(ns, a.localName);
    if (attr === null) return;
    if (attr !== a) unmarkAttrParts(a);
    if (has_entity) markAttrParts(attr, parts);
    else unmarkAttrParts(attr);
}

/** Merge adjacent text nodes, created where expanded text meets existing text. */
function merge_text(root: Node): void
{
    const stack: Node[] = [root];
    while (stack.length > 0)
    {
        const node = stack.pop()!;
        let c: Node | null = node.firstChild;
        while (c !== null)
        {
            let next: Node | null = c.nextSibling;
            if (is_plain_text(c))
            {
                let data = c.data;
                let merged = false;
                while (is_plain_text(next))
                {
                    data += next.data;
                    const nn: Node | null = next.nextSibling;
                    node.removeChild(next);
                    next = nn;
                    merged = true;
                }
                if (merged) c.data = data;
            }
            else if (c.nodeType === 1)
            {
                stack.push(c);
            }
            c = next;
        }
    }
}

/**
 * Expand the entities of a document that parse made, like xmqExpandEntities. Nothing
 * happens if the document has no doctype that parse read.
 * @throws XmlParseError If the doctype cannot be parsed, or an entity cannot be expanded.
 */
export function expand_entities(doc: Document, options: ExpandEntitiesOptions): void
{
    // The document type node, xmldom does not set doc.doctype for an appended one.
    let dt: Node | null = null;
    for (let c = doc.firstChild; c !== null; c = c.nextSibling)
    {
        if (c.nodeType === 10) dt = c;
    }
    if (dt === null) return;
    const text = doctypeText(dt);
    if (text === undefined) return;
    const src = xmqSource(doc);
    const source = options.source ?? src?.source ?? "-";
    const messages = options.onWarning ?? null;
    // Like C parse_doctype_raw.
    const p = new XmlParser("<!DOCTYPE " + text + "><foo></foo>", source, true, true);
    p.messages_ = messages;
    const xdoc = p.parse_document();
    if (xdoc.dtd === null) return; // No declared entities.
    const x = new XmlEntityExpander(doc, xdoc, p.attr_cdata_, src?.size ?? 0, source, messages);
    x.expandChildren(doc);
    merge_text(doc);
}
