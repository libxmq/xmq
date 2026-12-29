/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.earley;

import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.ixml.glr.Grammar.Call;
import org.libxmq.imp.ixml.glr.Grammar.Chars;
import org.libxmq.imp.ixml.glr.Grammar.Insertion;
import org.libxmq.imp.ixml.glr.Grammar;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlText;

/**
 * Serialize a parse tree into an xml document, following the ixml marks:
 *
 * - ^ (or no mark) a rule becomes an element, with its content inside.
 * - @ a rule becomes an attribute of the nearest element, its value is the
 *   text of everything inside it.
 * - - a hidden rule, its content goes directly into its parent.
 *     A hidden terminal, -'x', is dropped.
 *
 * The mark of a call wins over the mark of the rule. Inside an attribute
 * every rule is hidden, only the text counts. Insertions add their text.
 *
 * An element must not get the same attribute twice, that is the ixml dynamic
 * error D02.
 */
public final class XmlWriter
{
    /** The namespace of the ixml:state attribute. */
    public static final String IXML_NS = "http://invisiblexml.org/NS";

    /** A dynamic error, eg D02, found when serializing. */
    public static final class DynamicError extends Exception
    {
        private static final long serialVersionUID = 1L;

        DynamicError(String message)
        {
            super(message);
        }
    }

    private XmlWriter() { }

    /** Serialize the tree of the start rule.
     * @param tree the tree from TreeBuilder
     * @param grammar the grammar
     * @return the document
     * @throws DynamicError on a dynamic error, eg D02
     */
    public static XmlDocument toXml(Tree tree, Grammar grammar) throws DynamicError
    {
        // The start rule is written like a call of it without a mark of its own.
        // It is written into a holder element, its first child is the root.
        XmlElement holder = new XmlElement("holder");
        write(tree.as(new Call(grammar.start, (char)0, null)), holder, null, 0);

        XmlDocument doc = new XmlDocument();
        XmlNode root = holder.firstChild();
        if (root instanceof XmlElement e)
        {
            e.unlink();
            doc.appendRaw(e);
            if (tree.ambiguous())
            {
                XmlNs ns = e.declareNs("ixml", IXML_NS);
                e.addAttribute(new org.libxmq.imp.xml.XmlAttr("state", "ambiguous")).setNs(ns);
            }
        }
        return doc;
    }

    /**
     * Write the node into the parent element. If attribute is not null we are
     * inside an attribute and only collect its text.
     */
    /** Like the other parsers, more nested elements than this is an error, as in C. */
    static final int MAX_NESTING_DEPTH = 10000;

    private static void write(Tree node, XmlElement parent, StringBuilder attribute, int depth) throws DynamicError
    {
        if (node.symbol() instanceof Chars chars)
        {
            if (!chars.hidden()) text(new String(Character.toChars(node.codepoint())), parent, attribute);
            return;
        }
        if (node.symbol() instanceof Insertion insertion)
        {
            text(insertion.text(), parent, attribute);
            return;
        }
        if (!(node.symbol() instanceof Call call)) return; // A not, it outputs nothing.

        if (!node.alternatives().isEmpty())
        {
            if (attribute != null)
            {
                throw new DynamicError("dynamic error: a rule with =* is ambiguous inside an attribute");
            }
            writeAmbiguous(node, parent, false, depth);
            return;
        }

        char mark = attribute != null ? '-' : call.effectiveMark();
        String name = call.effectiveName();
        if (name.equals(IXMLGrammar.ERROR_RULE) && mark != '-')
        {
            writeError(node, parent, mark, depth);
            return;
        }
        switch (mark)
        {
        case '^' -> {
            if (depth >= MAX_NESTING_DEPTH)
            {
                throw new DynamicError("dynamic error: nesting is too deep, the output has more than 10000 nested elements");
            }
            XmlElement element = new XmlElement(name);
            parent.appendRaw(element);
            writeChildren(node, element, null, depth + 1);
        }
        case '@' -> {
            StringBuilder value = new StringBuilder();
            writeChildren(node, parent, value, depth);
            if (parent.attribute(name) != null)
            {
                throw new DynamicError("dynamic error D02: the attribute " + name + " occurs more than once on an element");
            }
            parent.setAttribute(name, value.toString());
        }
        default -> writeChildren(node, parent, attribute, depth); // Hidden, the content goes into the parent.
        }
    }

    /** The skipped text of a recovered parse, %error without a rename: the element (or with @ the
     * attribute) error in the namespace IXMLGrammar.ERROR_NS with the prefix xmq, like
     * ixml_generate_error_node in C. */
    private static void writeError(Tree node, XmlElement parent, char mark, int depth) throws DynamicError
    {
        if (mark == '@')
        {
            XmlNs ns = errorNs(parent);
            if (parent.attributeByFullName("xmq:error") != null)
            {
                throw new DynamicError("dynamic error D02: the attribute xmq:error occurs more than once on an element");
            }
            StringBuilder value = new StringBuilder();
            writeChildren(node, parent, value, depth);
            parent.addAttribute(new org.libxmq.imp.xml.XmlAttr("error", value.toString())).setNs(ns);
            return;
        }
        if (depth >= MAX_NESTING_DEPTH)
        {
            throw new DynamicError("dynamic error: nesting is too deep, the output has more than 10000 nested elements");
        }
        XmlElement element = new XmlElement("error");
        parent.appendRaw(element);
        element.setNs(errorNs(element));
        writeChildren(node, element, null, depth + 1);
    }

    /** The parses of a controlled ambiguity: the element of the rule marked with xmq:ambiguous,
     * with a child marked with xmq:alternative for each, like ixml_generate_ambiguous in C. */
    private static void writeAmbiguous(Tree node, XmlElement parent, boolean alternative, int depth) throws DynamicError
    {
        XmlElement element = ambiguityElement((Call)node.symbol(), parent, true, alternative, depth);
        for (Tree t : node.alternatives()) writeAlternative(t, element, depth + 1);
    }

    /** An alternative that is a single named rule is the element of that rule, other alternatives
     * are an xmq:_ with the position of the alternative in its rule. */
    private static void writeAlternative(Tree node, XmlElement parent, int depth) throws DynamicError
    {
        Tree child = singleNamedChild(node);
        if (child != null && !child.alternatives().isEmpty())
        {
            writeAmbiguous(child, parent, true, depth);
            return;
        }
        XmlElement element = ambiguityElement(child == null ? null : (Call)child.symbol(), parent, false, true, depth);
        if (child == null)
        {
            int position = node.production().rule.productions.indexOf(node.production()) + 1;
            setXmqAttribute(element, "position", Integer.toString(position));
        }
        writeChildren(child == null ? node : child, element, null, depth + 1);
    }

    /** The only child of the alternative if it is a rule with a name that gives an element (or
     * would if it was not hidden), otherwise null. */
    private static Tree singleNamedChild(Tree node)
    {
        Tree single = null;
        for (Tree child : node.children())
        {
            if (child.symbol() instanceof Grammar.Not) continue; // It gives nothing.
            if (single != null) return null;
            single = child;
        }
        if (single == null || !(single.symbol() instanceof Call call)) return null;
        return isGenerated(call) || call.effectiveMark() == '@' ? null : single;
    }

    /** A rule made for a group, a repetition or an option (|1) or for %error. */
    private static boolean isGenerated(Call call)
    {
        return IXMLGrammar.isGenerated(call.effectiveName()) || call.effectiveName().startsWith("%");
    }

    /** Add the element of an ambiguity or of an alternative: the rule of the call, or xmq:_ when
     * the call is null or of a generated rule. A rule that the grammar hides is marked with
     * xmq:hidden, its children take its place when an alternative has been chosen. */
    private static XmlElement ambiguityElement(Call call, XmlElement parent, boolean ambiguous, boolean alternative, int depth)
        throws DynamicError
    {
        if (depth >= MAX_NESTING_DEPTH)
        {
            throw new DynamicError("dynamic error: nesting is too deep, the output has more than 10000 nested elements");
        }
        boolean named = call != null && !isGenerated(call);
        XmlElement element = new XmlElement(named ? call.effectiveName() : "_");
        parent.appendRaw(element);
        if (!named) element.setNs(errorNs(element));
        if (ambiguous) setXmqAttribute(element, "ambiguous", "");
        if (alternative) setXmqAttribute(element, "alternative", "");
        if (!named || call.effectiveMark() == '-') setXmqAttribute(element, "hidden", "");
        return element;
    }

    /** Set an attribute in the xmq namespace, eg xmq:hidden. */
    private static void setXmqAttribute(XmlElement element, String name, String value)
    {
        XmlNs ns = errorNs(element);
        element.addAttribute(new org.libxmq.imp.xml.XmlAttr(name, value)).setNs(ns);
    }

    /** The xmq namespace for the element, declared once on the root element (the child of the
     * holder), like NS_ANCESTOR in C. */
    private static XmlNs errorNs(XmlElement element)
    {
        XmlNs ns = element.searchNs("xmq");
        if (ns != null && IXMLGrammar.ERROR_NS.equals(ns.uri())) return ns;
        XmlElement top = element;
        while (top.parent() instanceof XmlElement p && p.parent() != null) top = p;
        return top.declareNs("xmq", IXMLGrammar.ERROR_NS);
    }

    private static void writeChildren(Tree node, XmlElement parent, StringBuilder attribute, int depth) throws DynamicError
    {
        for (Tree child : node.children()) write(child, parent, attribute, depth);
    }

    private static void text(String s, XmlElement parent, StringBuilder attribute)
    {
        if (attribute != null) attribute.append(s);
        else parent.addChild(new XmlText(s)); // Merges with a text just before it.
    }
}
