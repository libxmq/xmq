/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/**
 * The document that parse returns: an opaque XMQDoc that holds the parsed xmq as a tree
 * of plain arrays and strings in the style of JsonML (doc/DECISIONS.md D34). The tree is
 * internal to the library, it can change between versions.
 *
 *   text          "text"                     merged, a character reference is its character
 *   element       [name, attrs, ...children] name as written, eg "p:a"
 *   attrs         [[name, value], ...]       in the order of the xmq, duplicates kept, the
 *                                            namespace declarations last (as C prints them)
 *   attr value    "text" | null | parts      null: no value, parts: when it has entities
 *   parts         ["text" | ["&", name], ...]
 *   ns declaration ["xmlns" or "xmlns:p", uri | null, true]   null: a prefix that is used
 *                                            but never declared (nothing is printed, json
 *                                            null); marked with true, since embedded xml can
 *                                            have a plain attribute named eg xmlns:
 *   entity        ["&", name]                a named entity reference, eg ["&", "nbsp"]
 *   comment       ["//", text]
 *   pi            ["?", target, data]
 *   doctype       ["!DOCTYPE", text]
 *
 * Neither an element name nor an attribute name can be &, //, ? or !DOCTYPE, so the first
 * item tells the kind of a node.
 */

import { TAttr, TDocument, TElement, TNode, TNs } from "./tree.js";

/** A named entity reference. */
export type XEntity = ["&", string];
/** A part of an attribute value with entities. */
export type XPart = string | XEntity;
/** The value of an attribute: text, null for no value, or parts when it has entities. */
export type XAttrValue = string | null | XPart[];
/** An attribute, or a namespace declaration (marked with true). */
export type XAttr = [string, XAttrValue] | [string, string | null, true];
/** A comment. */
export type XComment = ["//", string];
/** A processing instruction, target and data. */
export type XPi = ["?", string, string];
/** A doctype, the text after !DOCTYPE =. */
export type XDoctype = ["!DOCTYPE", string];
/** An element: name, attributes and children. */
export type XElement = [string, XAttr[], ...XNode[]];
/** A node of the tree. */
export type XNode = string | XEntity | XComment | XPi | XDoctype | XElement;

/**
 * An xmq document parsed by parse. It is opaque: print, renderHtml and toJson read it.
 */
export class XMQDoc
{
    // A private member makes the type nominal: only a document from parse is an XMQDoc,
    // not any object (the other members are internal, not in the .d.ts).
    private readonly xmqdoc_ = true;

    /** @internal The top level nodes. */
    readonly nodes_: XNode[];

    private constructor(nodes: XNode[])
    {
        this.nodes_ = nodes;
    }

    /** @internal */
    static make_(nodes: XNode[]): XMQDoc
    {
        return new XMQDoc(nodes);
    }
}

/** True for a text node. */
export function is_text(n: XNode): n is string
{
    return typeof n === "string";
}

/** True for an entity reference. */
export function is_entity(n: XNode): n is XEntity
{
    return typeof n !== "string" && n[0] === "&";
}

/** True for a comment. */
export function is_comment(n: XNode): n is XComment
{
    return typeof n !== "string" && n[0] === "//";
}

/** True for a processing instruction. */
export function is_pi(n: XNode): n is XPi
{
    return typeof n !== "string" && n[0] === "?";
}

/** True for a doctype. */
export function is_doctype(n: XNode): n is XDoctype
{
    return typeof n !== "string" && n[0] === "!DOCTYPE";
}

/** True for an element. */
export function is_element(n: XNode): n is XElement
{
    if (typeof n === "string") return false;
    const k = n[0];
    return k !== "&" && k !== "//" && k !== "?" && k !== "!DOCTYPE";
}

/** The children of an element, the nodes after the name and the attributes. */
export function children_of(e: XElement): XNode[]
{
    return e.slice(2) as XNode[];
}

/** True if the attribute is a namespace declaration, xmlns or xmlns:prefix. */
export function is_ns_decl(a: XAttr): boolean
{
    return a.length === 3;
}

/** The attributes of an element that are not namespace declarations. */
export function attributes_of(e: XElement): XAttr[]
{
    return e[1].filter(a => !is_ns_decl(a));
}

/** The namespace declarations of an element. */
export function ns_decls_of(e: XElement): XAttr[]
{
    return e[1].filter(is_ns_decl);
}

/**
 * The prefix and the local name of a name as written, eg [p, a] for p:a. Like the xmq
 * parser, the prefix ends at the last colon: f:o:o is the prefix f:o and the name o.
 */
export function split_qname(name: string): [string | null, string]
{
    const colon = name.lastIndexOf(":");
    return colon > 0 ? [name.substring(0, colon), name.substring(colon + 1)] : [null, name];
}

/** The qualified name, prefix:name with a prefix. */
function qname(name: string, ns: TNs | null): string
{
    return ns !== null && ns.prefix !== null ? ns.prefix + ":" + name : name;
}

/** The value of an attribute of the parser's tree. */
function attr_value(a: TAttr): XAttrValue
{
    if (a.children.length === 0) return null;
    if (a.children.every(c => c.kind !== "entity"))
    {
        let v = "";
        for (const c of a.children) v += c.content;
        return v;
    }
    return a.children.map(c => c.kind === "entity" ? ["&", c.name] as XEntity : c.content);
}

/** One node of the parser's tree without its children. */
function convert_node(n: TNode): XNode | null
{
    switch (n.kind)
    {
    case "element":
    {
        const t = n as TElement;
        const attrs: XAttr[] = t.attributes.map(a => [qname(a.name, a.ns), attr_value(a)] as XAttr);
        for (const d of t.nsDefs) attrs.push([d.prefix === null ? "xmlns" : "xmlns:" + d.prefix, d.uri, true]);
        return [qname(t.name, t.ns), attrs];
    }
    case "text": return n.content;
    case "entity": return ["&", n.name];
    case "comment": return ["//", n.content];
    case "pi": return ["?", n.name, n.content];
    case "dtd": return ["!DOCTYPE", n.content];
    default: return null;
    }
}

/**
 * The tree of the parser (tree.ts, the Java XmlDocument that the parse callbacks build)
 * as the nodes of an XMQDoc. Without recursion: 10000 nested elements are allowed.
 */
export function tree_to_nodes(doc: TDocument): XNode[]
{
    const top: XNode[] = [];
    const stack: [TNode, XNode[]][] = [[doc, top]];
    while (stack.length > 0)
    {
        const [t, out] = stack.pop()!;
        for (const c of t.children)
        {
            const x = convert_node(c);
            if (x === null) continue;
            out.push(x);
            if (c.kind === "element" && c.children.length > 0) stack.push([c, x as XNode[]]);
        }
    }
    return top;
}

/** The document, checked: javascript callers can pass anything. */
export function check_doc(doc: XMQDoc, what: string): XMQDoc
{
    if (!(doc instanceof XMQDoc)) throw new TypeError("libxmq: " + what + " needs a document made by parse");
    return doc;
}
