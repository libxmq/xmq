/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.Arrays;
import java.util.List;

import org.libxmq.imp.ixml.glr.Grammar.Call;
import org.libxmq.imp.ixml.glr.Grammar.Chars;
import org.libxmq.imp.ixml.glr.Grammar.Insertion;
import org.libxmq.imp.ixml.glr.Grammar.Symbol;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlText;

/**
 * Write the tree of a parse as an xml document, following the ixml marks:
 *
 * - ^ (or no mark) a rule becomes an element, with its content inside.
 * - @ a rule becomes an attribute of the nearest element, its value is the text of
 *   everything inside it.
 * - - a hidden rule, its content goes directly into its parent. A hidden terminal, -'x', is
 *   dropped.
 *
 * The mark of a call wins over the mark of the rule. Inside an attribute only the text counts.
 * Insertions add their text.
 *
 * The result must be well-formed xml, otherwise it is a dynamic error of the ixml specification
 * (D02 to D07). The first one found is reported, the same as in generate_dom_from_yaep_one in C.
 *
 * The tree can be as deep as the input is long, so it is walked with a stack of its own.
 */
final class TreeWriter
{
    /** A dynamic error, eg D02. */
    static final class DynamicError extends Exception
    {
        private static final long serialVersionUID = 1L;

        DynamicError(String message)
        {
            super("dynamic error" + message);
        }
    }

    /** Like the other parsers, more nested elements than this is an error, as in C. */
    private static final int MAX_NESTING_DEPTH = 10000;

    /** What to do when a node is done. */
    private static final byte NOTHING = 0, END_ELEMENT = 1, END_ATTRIBUTE = 2;

    private final Grammar grammar;
    private final Forest forest;
    /** The input, read from start to end as the characters of the tree are found. */
    private final byte[] buf;
    private final int stop;
    private int at;
    /** The tree has a node with several alternatives, the first one is written. */
    private boolean ambiguous;
    private boolean has_choices;

    private final XmlDocument doc = new XmlDocument();
    /** The element being written, null outside the root element. */
    private XmlElement element;
    private int depth;
    /** The value of the attribute being written, null outside attributes. */
    private StringBuilder attribute;
    /** The text not yet added to text_parent, so that characters next to each other become a
     * single text node. A text_parent that is null is the top of the document. */
    private final StringBuilder text = new StringBuilder();
    private XmlElement text_parent;

    /** The nodes being written: the node, the next symbol of its production, the next child,
     * and what to do when it is done. */
    private int[] node_stack = new int[256], symbol_stack = new int[256], child_stack = new int[256];
    private byte[] end_stack = new byte[256];
    private int top = -1;
    /** The call that gives the attribute being written. */
    private Call attribute_call;

    private TreeWriter(Grammar grammar, Forest forest, byte[] buf, int start, int stop)
    {
        this.grammar = grammar;
        this.forest = forest;
        this.buf = buf;
        this.at = start;
        this.stop = stop;
    }

    /** Write the tree.
     * @param grammar the grammar
     * @param forest the result of the parse
     * @param buf the input as UTF-8
     * @param start the first byte of the input
     * @param stop the end of the input, exclusive
     * @param version_mismatch add version-mismatch to ixml:state on the root element
     * @param has_choices the grammar has costs or =*
     * @return the document
     * @throws DynamicError if the tree can not be written as xml */
    static XmlDocument write(Grammar grammar, Forest forest, byte[] buf, int start, int stop, boolean version_mismatch, boolean has_choices)
        throws DynamicError
    {
        TreeWriter w = new TreeWriter(grammar, forest, buf, start, stop);
        w.has_choices = has_choices;
        w.walk();
        XmlElement root = w.doc.rootElement();
        if (root == null) throw new DynamicError(" D06: the output has no root element");
        String state = (w.ambiguous ? "ambiguous" : "") + (w.ambiguous && version_mismatch ? " " : "")
            + (version_mismatch ? "version-mismatch" : "");
        if (!state.isEmpty())
        {
            XmlNs ns = root.searchNs("ixml");
            if (ns == null) ns = root.declareNs("ixml", IxmlFailure.IXML_NS);
            root.addAttribute(new XmlAttr("state", state)).setNs(ns);
        }
        return w.doc;
    }

    private void walk() throws DynamicError
    {
        // The start rule is written like a call of it without a mark of its own.
        enter(new Call(grammar.start, (char)0, null), forest.root);
        while (top >= 0)
        {
            List<Symbol> symbols = grammar.productions.get(forest.production(node_stack[top])).symbols;
            int i = symbol_stack[top];
            if (i == symbols.size())
            {
                leave();
                continue;
            }
            symbol_stack[top] = i + 1;
            Symbol s = symbols.get(i);
            if (s instanceof Call call)
            {
                enter(call, forest.child(node_stack[top], child_stack[top]++));
            }
            else if (s instanceof Chars chars)
            {
                int c = buf[at], length = 1;
                if (c < 0)
                {
                    int d = Utf8.decode(buf, at, stop);
                    c = Utf8.codepoint(d);
                    length = Utf8.length(d);
                }
                at += length;
                if (!chars.hidden()) addCharacter(c);
            }
            else if (s instanceof Insertion insertion)
            {
                String inserted = insertion.text();
                for (int k = 0; k < inserted.length(); k += Character.charCount(inserted.codePointAt(k)))
                {
                    addCharacter(inserted.codePointAt(k));
                }
            }
            // A not gives nothing.
        }
        flushText();
    }

    /** Start with the node of a call. */
    private void enter(Call call, int node) throws DynamicError
    {
        if (forest.nextAlternative(node) >= 0)
        {
            ambiguous = true;
            if (has_choices) throw new UnsupportedOperationException("choosing with costs and =* is not implemented yet");
        }
        byte end = NOTHING;
        char mark = attribute != null ? '-' : call.effectiveMark();
        if (mark == '@')
        {
            attribute = new StringBuilder();
            attribute_call = call;
            end = END_ATTRIBUTE;
        }
        else if (mark != '-')
        {
            String name = call.effectiveName();
            checkName(name);
            if (depth >= MAX_NESTING_DEPTH)
            {
                throw new DynamicError(": nesting is too deep, the output has more than 10000 nested elements");
            }
            XmlElement e = new XmlElement(name);
            flushText();
            if (element == null)
            {
                if (doc.rootElement() != null) throw new DynamicError(" D06: the output has more than one root element");
                doc.appendRaw(e);
            }
            else
            {
                element.appendRaw(e);
            }
            element = e;
            depth++;
            end = END_ELEMENT;
        }
        if (++top == node_stack.length)
        {
            node_stack = Arrays.copyOf(node_stack, top * 2);
            symbol_stack = Arrays.copyOf(symbol_stack, top * 2);
            child_stack = Arrays.copyOf(child_stack, top * 2);
            end_stack = Arrays.copyOf(end_stack, top * 2);
        }
        node_stack[top] = node;
        symbol_stack[top] = 0;
        child_stack[top] = 0;
        end_stack[top] = end;
    }

    /** All symbols of the node have been written. */
    private void leave() throws DynamicError
    {
        byte end = end_stack[top--];
        if (end == END_ELEMENT)
        {
            depth--;
            element = element.parent() instanceof XmlElement p ? p : null;
        }
        else if (end == END_ATTRIBUTE)
        {
            String name = attribute_call.effectiveName();
            checkName(name);
            if (name.equals("xmlns")) throw new DynamicError(" D07: an attribute can not be named xmlns");
            if (element == null) throw new DynamicError(" D05: the attribute " + name + " is not inside an element");
            if (element.attribute(name) != null)
            {
                throw new DynamicError(" D02: the attribute " + name + " occurs more than once on an element");
            }
            element.setAttribute(name, attribute.toString());
            attribute = null;
        }
    }

    /** Add a character to the attribute or the text. */
    private void addCharacter(int c) throws DynamicError
    {
        if (!isXmlCharacter(c))
        {
            throw new DynamicError(" D04: the character #" + Integer.toHexString(c) + " can not be serialized as xml");
        }
        if (attribute != null)
        {
            attribute.appendCodePoint(c);
            return;
        }
        if (text_parent != element) flushText();
        text_parent = element;
        text.appendCodePoint(c);
    }

    /** Add the collected text as one text node to its parent. */
    private void flushText() throws DynamicError
    {
        if (text.length() == 0) return;
        XmlText t = new XmlText(text.toString());
        if (text_parent != null)
        {
            text_parent.appendRaw(t);
        }
        else
        {
            // Only whitespace can be outside the root element.
            for (int i = 0; i < text.length(); i++)
            {
                char c = text.charAt(i);
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
                throw new DynamicError(" D06: the output has text outside the root element");
            }
            doc.appendRaw(t);
        }
        text.setLength(0);
    }

    /** A name in the grammar can have characters that a name in xml can not have. */
    private static void checkName(String name) throws DynamicError
    {
        for (int i = 0; i < name.length(); )
        {
            int c = name.codePointAt(i);
            if (i == 0 ? !isNameStart(c) : !isNameStart(c) && !isNameFollower(c))
            {
                throw new DynamicError(" D03: the name " + name + " is not a valid xml name");
            }
            i += Character.charCount(c);
        }
    }

    /** NameStartChar of xml, without the colon. */
    private static boolean isNameStart(int c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'
            || (c >= 0xc0 && c <= 0xd6) || (c >= 0xd8 && c <= 0xf6) || (c >= 0xf8 && c <= 0x2ff)
            || (c >= 0x370 && c <= 0x37d) || (c >= 0x37f && c <= 0x1fff) || (c >= 0x200c && c <= 0x200d)
            || (c >= 0x2070 && c <= 0x218f) || (c >= 0x2c00 && c <= 0x2fef) || (c >= 0x3001 && c <= 0xd7ff)
            || (c >= 0xf900 && c <= 0xfdcf) || (c >= 0xfdf0 && c <= 0xfffd) || (c >= 0x10000 && c <= 0xeffff);
    }

    /** The characters that NameChar of xml has and NameStartChar has not. */
    private static boolean isNameFollower(int c)
    {
        return (c >= '0' && c <= '9') || c == '-' || c == '.' || c == 0xb7
            || (c >= 0x300 && c <= 0x36f) || (c >= 0x203f && c <= 0x2040);
    }

    private static boolean isXmlCharacter(int c)
    {
        return c == 0x9 || c == 0xa || c == 0xd || (c >= 0x20 && c <= 0xd7ff) || (c >= 0xe000 && c <= 0xfffd) || c >= 0x10000;
    }
}
