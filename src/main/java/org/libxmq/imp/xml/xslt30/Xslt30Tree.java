/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.List;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlText;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Serialize;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;

/**
 * The nodes that the instructions make, a port of xml_xslt30_tree.c. An element is made in its place in
 * the result, and its content is then added to it. Only a node in a sequence, eg of a variable with the
 * attribute as, has no parent, and it is copied when it is added to the content of another node.
 */
final class Xslt30Tree
{
    private Xslt30Tree()
    {
    }

    private static final String XMLNS_NS = "http://www.w3.org/2000/xmlns/";

    // Namespaces /////////////////////////////////////////////////////////////////////////////

    private static String text(String s)
    {
        return s != null ? s : "";
    }

    private static String uri(XmlNs ns)
    {
        return text(XmlDomApi.nsHref(ns));
    }

    // x30_same_uri
    private static boolean sameUri(String a, String b)
    {
        return text(a).equals(text(b));
    }

    private static boolean isElement(XmlNode n)
    {
        return n != null && XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT;
    }

    /** The declaration of the prefix on the element itself. */
    // x30_own_ns
    private static XmlNs ownNs(XmlNode e, String prefix)
    {
        for (XmlNs ns : XmlDomApi.nodeNsDecls(e)) if (sameUri(XmlDomApi.nsPrefix(ns), prefix)) return ns;
        return null;
    }

    /** A declaration for the name of the element or an attribute can get another prefix, when a
        namespace node with the prefix comes later. The others have this mark. */
    // x30_ns_node
    private static final Object NS_NODE = new Object();

    /** Declare the prefix on the element, there can be a declaration that only hides an outer one. */
    // x30_new_ns
    private static XmlNs newNs(XmlNode e, String prefix, String uri)
    {
        XmlNs ns = ownNs(e, prefix);
        if (ns == null) return XmlDomApi.nsDeclare(e, prefix, uri);
        XmlDomApi.nsSetHref(ns, uri);
        return ns;
    }

    /** Whether the element has no declaration of the prefix, or one that only hides an outer one. */
    // x30_is_free
    private static boolean isFree(XmlNode e, String prefix)
    {
        XmlNs ns = ownNs(e, prefix);
        return ns == null || uri(ns).isEmpty();
    }

    /** Declare a namespace that a literal or copied element has, when it is not in scope. */
    // xml_xslt30_declare
    static void declare(XmlNode element, String prefix, String uri)
    {
        if (prefix != null && prefix.isEmpty()) prefix = null;
        if ("xml".equals(prefix)) return;
        XmlNs ns = XmlDomApi.nsLookupPrefix(element, prefix);
        if (sameUri(ns != null ? XmlDomApi.nsHref(ns) : null, uri))
        {
            if (ns != null && ownNs(element, prefix) == ns) XmlDomApi.nsSetUserData(ns, NS_NODE);
            return;
        }
        // An element in no namespace cannot have a default namespace.
        if (prefix == null && XmlDomApi.nodeNsUri(element) == null) return;
        if (isFree(element, prefix)) XmlDomApi.nsSetUserData(newNs(element, prefix, uri), NS_NODE);
    }

    /** Hide the namespaces of the parent from the new element. */
    // x30_hide_namespaces
    private static void hideNamespaces(XmlNode e, XmlNode parent)
    {
        for (XmlNode n = parent; isElement(n); n = XmlDomApi.nodeParent(n))
        {
            for (XmlNs ns : XmlDomApi.nodeNsDecls(n))
            {
                String prefix = XmlDomApi.nsPrefix(ns);
                if (ownNs(e, prefix) == null && XmlDomApi.nsLookupPrefix(parent, prefix) == ns && !uri(ns).isEmpty()) XmlDomApi.nsDeclare(e, prefix, "");
            }
        }
    }

    /** A declaration with a prefix and the uri that is in scope for the element, or null. */
    private static XmlNs prefixed(XmlNode e, String uri)
    {
        for (XmlNode n = e; isElement(n); n = XmlDomApi.nodeParent(n))
        {
            for (XmlNs ns : XmlDomApi.nodeNsDecls(n))
            {
                String prefix = XmlDomApi.nsPrefix(ns);
                if (prefix != null && sameUri(XmlDomApi.nsHref(ns), uri) && XmlDomApi.nsLookupPrefix(e, prefix) == ns) return ns;
            }
        }
        return null;
    }

    /** A prefix that is not in scope, made from the one that is taken, null for none. */
    private static String freePrefix(XmlNode e, String prefix)
    {
        for (int i = prefix != null ? 1 : 0; ; i++)
        {
            String name = prefix != null ? XPath31.cutBytes(prefix, 60) + "_" + i : "ns" + i;
            if (XmlDomApi.nsLookupPrefix(e, name) == null) return name;
        }
    }

    /** A namespace in scope with the uri, for the name of the element or of one of its attributes. The
        prefix is used when it is free. */
    // x30_use_ns
    private static XmlNs useNs(XmlNode e, String prefix, String uri, boolean isAttr)
    {
        if (XMLNS_NS.equals(uri)) prefix = null;
        if (prefix != null && prefix.isEmpty()) prefix = null;
        if (uri == null || uri.isEmpty())
        {
            // An element in no namespace below one with a default namespace.
            XmlNs ns = isAttr ? null : XmlDomApi.nsLookupPrefix(e, null);
            if (ns != null && !uri(ns).isEmpty()) XmlDomApi.nsDeclare(e, null, "");
            return null;
        }
        if (uri.equals(Xslt30Module.XML_NS)) return XmlDomApi.nsLookupPrefix(e, "xml");
        if (prefix != null && (prefix.equals("xml") || prefix.equals("xmlns"))) prefix = null;
        boolean reuse = isAttr && prefixed(e, uri) != null;
        XmlNs same = prefix != null ? XmlDomApi.nsLookupPrefix(e, prefix) : null;
        if (same != null && sameUri(XmlDomApi.nsHref(same), uri)) reuse = false;
        if ((prefix != null || !isAttr) && !reuse)
        {
            XmlNs ns = XmlDomApi.nsLookupPrefix(e, prefix);
            if (ns != null && sameUri(XmlDomApi.nsHref(ns), uri)) return ns;
            // An attribute does not hide a namespace of the element, it gets another prefix.
            if (isFree(e, prefix) && !(isAttr && ns != null && !uri(ns).isEmpty())) return newNs(e, prefix, uri);
        }
        // The prefix is taken, or there is none: use another one with the uri, or make one.
        XmlNs other = prefixed(e, uri);
        return other != null ? other : XmlDomApi.nsDeclare(e, freePrefix(e, prefix), uri);
    }

    /** Declare the namespaces in scope for the element from on the element to. */
    // xml_xslt30_copy_namespaces
    static void copyNamespaces(XmlNode to, XmlNode from)
    {
        for (XmlNode n = from; isElement(n); n = XmlDomApi.nodeParent(n))
        {
            for (XmlNs ns : XmlDomApi.nodeNsDecls(n))
            {
                // An inner declaration hides this one.
                if (!uri(ns).isEmpty() && XmlDomApi.nsLookupPrefix(from, XmlDomApi.nsPrefix(ns)) == ns) declare(to, XmlDomApi.nsPrefix(ns), uri(ns));
            }
        }
        // A namespace that the element hides is hidden in the copy too.
        for (XmlNs ns : XmlDomApi.nodeNsDecls(from))
        {
            String prefix = XmlDomApi.nsPrefix(ns);
            if (!uri(ns).isEmpty()) continue;
            XmlNs outer = XmlDomApi.nsLookupPrefix(to, prefix);
            if (outer != null && !uri(outer).isEmpty() && ownNs(to, prefix) == null) XmlDomApi.nsDeclare(to, prefix, "");
        }
    }

    // Adding nodes ///////////////////////////////////////////////////////////////////////////

    /** The base URI of the instruction that runs, which a new node without a parent has. */
    private static void setBase(Run r, XmlNode n)
    {
        if (r.c.at != null && r.c.at.st != null) XmlDomApi.nodeSetUserData(n, r.c.at.st.xpath.baseUri);
    }

    /** Add a new node without a parent to the content or the sequence. */
    // x30_add_new
    private static XmlNode addNew(Run r, Out o, XmlNode n)
    {
        o.afterAtomic = false;
        if (o.parent != null) return XmlDomApi.nodeAddChild(o.parent, n);
        XPath31Host.own(r.ctx, n);
        if (isElement(n)) setBase(r, n);
        XPath31Host.addNode(o.seq, n);
        return n;
    }

    // x30_dom
    private static XmlDocument dom(Run r, Out o)
    {
        return o.parent != null ? XmlDomApi.nodeDom(o.parent) : XPath31Host.dom(r.ctx);
    }

    // xml_xslt30_add_text
    static void addText(Run r, Out o, String text)
    {
        // A text node without characters is not added to content, but it can be in a sequence.
        XmlNode last = o.parent != null ? XmlDomApi.nodeLastChild(o.parent) : null;
        if (last != null && !text.isEmpty() && XPath31Serialize.isRaw(last))
        {
            // Text that is escaped is not merged with the raw text before it.
            XmlDomApi.nodeAppendChild(o.parent, XmlDomApi.nodeNewText(dom(r, o), text));
        }
        else if (!text.isEmpty() && last instanceof XmlText t) t.grow(text);
        else if (!text.isEmpty() || o.parent == null) addNew(r, o, XmlDomApi.nodeNewText(dom(r, o), text));
        o.afterAtomic = false;
    }

    /** Text of disable-output-escaping="yes", in the final result it is written as it is. */
    // xml_xslt30_add_raw_text
    static void addRawText(Run r, Out o, String text)
    {
        if (!o.isFinal)
        {
            addText(r, o, text);
            return;
        }
        XmlNode n = XmlDomApi.nodeNewText(dom(r, o), text);
        // The sequence of a template with the attribute as comes into the final result.
        if (o.parent == null) addNew(r, o, n);
        // It is not merged with the text before it.
        else XmlDomApi.nodeAppendChild(o.parent, n);
        XPath31Serialize.setRaw(n);
        o.afterAtomic = false;
    }

    /** The new node has the base URI of the source, when it has no parent. */
    // xml_xslt30_copy_base
    static void copyBase(Run r, XmlNode to, XmlNode from)
    {
        if (XmlDomApi.nodeParent(to) == null) XmlDomApi.nodeSetUserData(to, XPath31Host.baseUri(r.ctx, from));
    }

    // xml_xslt30_add_comment
    static void addComment(Run r, Out o, String text)
    {
        // There is a space after a hyphen that is followed by another one or ends the comment.
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < text.length(); i++)
        {
            char ch = text.charAt(i);
            s.append(ch);
            if (ch == '-' && (i + 1 == text.length() || text.charAt(i + 1) == '-')) s.append(' ');
        }
        addNew(r, o, XmlDomApi.nodeNewComment(dom(r, o), s.toString()));
    }

    // xml_xslt30_add_pi
    static void addPi(Run r, Out o, String target, String text)
    {
        int i = 0;
        while (i < text.length() && Xslt30Module.isSpace(text.charAt(i))) i++;
        addNew(r, o, XmlDomApi.nodeNewPi(dom(r, o), target, text.substring(i).replace("?>", "? >")));
    }

    /** Add an element, its content is made by adding to the new output. */
    // xml_xslt30_add_element
    static Out addElement(Run r, Out o, String prefix, Name name)
    {
        XmlNode e = addNew(r, o, XmlDomApi.nodeNewElement(dom(r, o), name.local(), null));
        if (o.noInherit) hideNamespaces(e, o.parent);
        XmlNs ns = useNs(e, prefix, name.uri(), false);
        if (ns != null) XmlDomApi.nodeSetNs(e, ns);
        Out in = new Out(e, null);
        in.isFinal = o.isFinal;
        return in;
    }

    // xml_xslt30_add_document
    static Out addDocument(Run r, Out o)
    {
        XmlDocument dom = XmlDomApi.domNew();
        XPath31Host.ownDocument(r.ctx, dom);
        XmlNode doc = XmlDomApi.domDocument(dom);
        setBase(r, doc);
        if (o.parent != null) throw Xslt30Run.fail(r, "XTDE0000", "a document in content is replaced by its children");
        o.afterAtomic = false;
        XPath31Host.addNode(o.seq, doc);
        return new Out(doc, null);
    }

    /** Forget what the run has noted on the node. */
    // x30_unmark
    private static void unmark(XmlNode n)
    {
        if (XPath31Serialize.isRaw(n))
        {
            // The name that the other serializers look for, as in a result of XSLT 1.0.
            XmlDomApi.nodeSetName(n, "textnoenc");
            return;
        }
        XmlDomApi.nodeSetUserData(n, null);
        if (!isElement(n)) return;
        for (XmlNs ns : XmlDomApi.nodeNsDecls(n)) XmlDomApi.nsSetUserData(ns, null);
        for (XmlAttr a = XmlDomApi.nodeFirstAttr(n); a != null; a = XmlDomApi.attrNext(a)) XmlDomApi.nodeSetUserData(XmlDomApi.attrNode(a), null);
    }

    /** Take over a document that the run has made or read, without the notes of the run. */
    // xml_xslt30_take_result
    static void takeResult(XmlDocument document)
    {
        XmlDomApi.nodeSetUserData(document, null);
        XmlNode n = XmlDomApi.nodeFirstChild(document);
        while (n != null)
        {
            unmark(n);
            if (isElement(n) && XmlDomApi.nodeFirstChild(n) != null)
            {
                n = XmlDomApi.nodeFirstChild(n);
                continue;
            }
            while (n != null && XmlDomApi.nodeNext(n) == null)
            {
                n = XmlDomApi.nodeParent(n);
                if (n == document) n = null;
            }
            if (n != null) n = XmlDomApi.nodeNext(n);
        }
    }

    /** Check that an attribute or a namespace node can be added to the content. */
    // x30_check_attribute_place
    private static void checkAttributePlace(Run r, Out o, String what, String name)
    {
        if (XmlDomApi.nodeKind(o.parent) == XmlDomApi.DOCUMENT) throw Xslt30Run.fail(r, "XTDE0420", "the " + what + " " + name + " cannot be added to a document node");
        if (XmlDomApi.nodeFirstChild(o.parent) != null)
        {
            throw Xslt30Run.fail(r, "XTDE0410", "the " + what + " " + name + " comes after the children of the element " + XmlDomApi.nodeName(o.parent));
        }
    }

    // xml_xslt30_add_attribute
    static void addAttribute(Run r, Out o, String prefix, Name name, String value)
    {
        if (o.parent != null)
        {
            checkAttributePlace(r, o, "attribute", name.local());
            o.afterAtomic = false;
            XmlDomApi.nodeSetAttr(o.parent, name.local(), useNs(o.parent, prefix, name.uri(), true), value);
            return;
        }
        // Only an element can make an attribute.
        XmlNode e = XmlDomApi.nodeNewElement(dom(r, o), "attribute", null);
        XmlNode n = XmlDomApi.attrNode(XmlDomApi.nodeAppendAttr(e, name.local(), useNs(e, prefix, name.uri(), true), value));
        XmlDomApi.nodeUnlink(n);
        addNew(r, o, n);
    }

    /** Add a namespace node, prefix is "" for the default namespace. */
    // xml_xslt30_add_namespace
    static void addNamespace(Run r, Out o, String prefix, String uri)
    {
        if (o.parent == null)
        {
            XmlNode e = XmlDomApi.nodeNewElement(dom(r, o), "namespace", null);
            XmlNode n = XmlDomApi.nodeNewNamespaceNode(e, prefix.isEmpty() ? null : prefix, uri, 0);
            XmlDomApi.nodeUnlink(n);
            addNew(r, o, n);
            return;
        }
        checkAttributePlace(r, o, "namespace", prefix);
        o.afterAtomic = false;
        if (prefix.equals("xml")) return;
        if (prefix.isEmpty() && XmlDomApi.nodeNsUri(o.parent) == null)
        {
            throw Xslt30Run.fail(r, "XTDE0440", "a default namespace cannot be added to the element " + XmlDomApi.nodeName(o.parent) + ", which is in no namespace");
        }
        XmlNs own = ownNs(o.parent, prefix);
        if (!isFree(o.parent, prefix) && !sameUri(XmlDomApi.nsHref(own), uri))
        {
            if (XmlDomApi.nsUserData(own) != null)
            {
                throw Xslt30Run.fail(r, "XTDE0430", "the element " + XmlDomApi.nodeName(o.parent) + " has another namespace with the prefix \"" + prefix + "\"");
            }
            // The names that use the prefix get another one.
            XmlNs other = XmlDomApi.nsDeclare(o.parent, freePrefix(o.parent, prefix.isEmpty() ? null : prefix), uri(own));
            if (XmlDomApi.nodeNs(o.parent) == own) XmlDomApi.nodeSetNs(o.parent, other);
            for (XmlAttr a : XmlDomApi.nodeAttrs(o.parent)) if (XmlDomApi.nodeNs(a) == own) XmlDomApi.nodeSetNs(a, other);
            XmlDomApi.nsSetHref(own, uri);
            XmlDomApi.nsSetUserData(own, NS_NODE);
            return;
        }
        declare(o.parent, prefix, uri);
    }

    // Copies /////////////////////////////////////////////////////////////////////////////////

    /** The copy has the accumulators of the node. */
    // x30_link
    private static void link(Run r, XmlNode copy, XmlNode node)
    {
        if (r.d.copyAccumulators && copy != null) r.copied.put(copy, node);
    }

    // x30_copy_children
    private static void copyChildren(Run r, Out o, XmlNode node, boolean copyNamespaces)
    {
        for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = XmlDomApi.nodeNext(n)) addCopy(r, o, n, copyNamespaces);
    }

    private static Name nameOf(XmlNode n)
    {
        return new Name(XmlDomApi.nodeNsUri(n), XmlDomApi.nodeName(n));
    }

    /** Add a deep copy of the node. */
    // xml_xslt30_add_copy
    static void addCopy(Run r, Out o, XmlNode node, boolean copyNamespaces)
    {
        String prefix = XmlDomApi.nodeNsPrefix(node), content = text(XmlDomApi.nodeContent(node));
        switch (XmlDomApi.nodeKind(node))
        {
        case XmlDomApi.ELEMENT:
        {
            // The nesting of the source is limited by the parser.
            Out in = addElement(r, o, prefix, nameOf(node));
            // A copied attribute xml:base is relative to the base URI of the instruction.
            if (XmlDomApi.nodeGetAttr(node, "base", Xslt30Module.XML_NS) == null) copyBase(r, in.parent, node);
            link(r, in.parent, node);
            if (copyNamespaces) copyNamespaces(in.parent, node);
            for (XmlAttr a : XmlDomApi.nodeAttrs(node)) addCopy(r, in, a, copyNamespaces);
            copyChildren(r, in, node, copyNamespaces);
            return;
        }
        case XmlDomApi.ATTRIBUTE:
            addAttribute(r, o, prefix, nameOf(node), XmlDomApi.nodeStringValue(node));
            return;
        case XmlDomApi.DOCUMENT:
            if (o.parent != null)
            {
                o.afterAtomic = false;
                copyChildren(r, o, node, copyNamespaces);
            }
            else
            {
                Out in = addDocument(r, o);
                copyBase(r, in.parent, node);
                link(r, in.parent, node);
                copyChildren(r, in, node, copyNamespaces);
            }
            return;
        case XmlDomApi.TEXT: case XmlDomApi.CDATA:
        {
            if (XPath31Serialize.isRaw(node)) addRawText(r, o, content);
            else addText(r, o, content);
            XmlNode copy = o.parent != null ? XmlDomApi.nodeLastChild(o.parent) : XPath31Host.node(o.seq, o.seq.n() - 1);
            if (copy != null && Xslt30Module.isText(copy)) link(r, copy, node);
            return;
        }
        case XmlDomApi.COMMENT:
            link(r, addNew(r, o, XmlDomApi.nodeNewComment(dom(r, o), content)), node);
            return;
        case XmlDomApi.PI:
            link(r, addNew(r, o, XmlDomApi.nodeNewPi(dom(r, o), XmlDomApi.nodeName(node), content)), node);
            return;
        case XmlDomApi.NAMESPACE:
            addNamespace(r, o, text(XmlDomApi.nodeName(node)), content);
            return;
        default:
            // The doctype is not a part of the data model.
            return;
        }
    }

    /** The copy in a copy of the node and its ancestors, without the siblings of any of them. */
    // xml_xslt30_snapshot
    static XmlNode snapshot(Run r, XmlNode node)
    {
        Out o = new Out(null, new Seq());
        List<XmlNode> up = new ArrayList<>();
        for (XmlNode a = XmlDomApi.nodeParent(node); a != null; a = XmlDomApi.nodeParent(a)) up.add(0, a);
        // The ancestors from the outermost one, with their attributes.
        for (XmlNode a : up)
        {
            if (XmlDomApi.nodeKind(a) == XmlDomApi.DOCUMENT) o = addDocument(r, o);
            else
            {
                o = addElement(r, o, XmlDomApi.nodeNsPrefix(a), nameOf(a));
                copyNamespaces(o.parent, a);
                for (XmlAttr x : XmlDomApi.nodeAttrs(a)) addCopy(r, o, x, true);
            }
            copyBase(r, o.parent, a);
            link(r, o.parent, a);
        }
        if (!up.isEmpty() && XmlDomApi.nodeKind(node) == XmlDomApi.ATTRIBUTE)
        {
            return XmlDomApi.nodeGetAttr(o.parent, XmlDomApi.nodeName(node), XmlDomApi.nodeNsUri(node));
        }
        addCopy(r, o, node, true);
        return o.parent != null ? XmlDomApi.nodeLastChild(o.parent) : XPath31Host.node(o.seq, 0);
    }

    // Sequences //////////////////////////////////////////////////////////////////////////////

    /** Add an item of a sequence. */
    // xml_xslt30_add_item
    static void addItem(Run r, Out o, Seq v, int i)
    {
        if (o.parent == null)
        {
            XPath31Host.addItem(o.seq, v, i);
            return;
        }
        XmlNode n = XPath31Host.node(v, i);
        if (n != null)
        {
            addCopy(r, o, n, true);
            return;
        }
        String type = XPath31Host.type(v, i);
        if (type.equals("array(*)"))
        {
            // An array is replaced by its members.
            Seq one = new Seq();
            XPath31Host.addItem(one, v, i);
            addValue(r, o, XPath31Host.flatten(one));
            return;
        }
        if (type.equals("map(*)") || type.equals("function(*)")) throw Xslt30Run.fail(r, "XTDE0450", type + " cannot be the content of a node");
        String s = Xslt30Run.string(r, v, i);
        if (o.afterAtomic) addText(r, o, " ");
        addText(r, o, s);
        o.afterAtomic = true;
    }

    // xml_xslt30_add_value
    static void addValue(Run r, Out o, Seq v)
    {
        int n = v.n();
        for (int i = 0; i < n; i++) addItem(r, o, v, i);
    }

    private static boolean isText(Seq v, int i)
    {
        XmlNode n = XPath31Host.node(v, i);
        return n != null && Xslt30Module.isText(n);
    }

    /** The string of a sequence as the content of a text node or an attribute. */
    // xml_xslt30_join
    static String join(Run r, Seq v, String separator)
    {
        int n = v.n();
        // Text nodes beside each other are one, and those without characters are dropped.
        boolean texts = false;
        for (int i = 0; i < n && !texts; i++) texts = isText(v, i);
        if (n > 1 && texts)
        {
            Seq w = new Seq();
            for (int i = 0; i < n; i++)
            {
                if (!isText(v, i))
                {
                    XPath31Host.addItem(w, v, i);
                    continue;
                }
                StringBuilder s = new StringBuilder();
                for (; i < n && isText(v, i); i++) s.append(text(XmlDomApi.nodeContent(XPath31Host.node(v, i))));
                i--;
                if (s.length() > 0) XPath31Host.addUntyped(w, s.toString());
            }
            v = w;
        }
        v = Xslt30Run.atomize(r, v);
        n = v.n();
        if (n == 1) return Xslt30Run.string(r, v, 0);
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < n; i++)
        {
            if (i > 0) s.append(separator);
            s.append(Xslt30Run.string(r, v, i));
        }
        return s.toString();
    }
}
