/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.Arrays;

import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.ixml.glr.Grammar.Call;
import org.libxmq.imp.ixml.glr.Grammar.Chars;
import org.libxmq.imp.ixml.glr.Grammar.Insertion;
import org.libxmq.imp.ixml.glr.Grammar.Production;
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

    /** What to do when a node is done. ALTERNATIVES is a node whose alternatives are written one after
     * the other, node_stack has the next one. */
    private static final byte NOTHING = 0, END_ELEMENT = 1, END_ATTRIBUTE = 2, ALTERNATIVES = 3;

    private final Grammar grammar;
    /** The symbols of each production. */
    private final Symbol[][] symbols_of;
    private final Forest forest;
    /** The input, read from start to end as the characters of the tree are found. */
    private final byte[] buf;
    private final int stop;
    private int at;
    private boolean ambiguous;
    /** What to write for a node with several alternatives, null for the first one. */
    private final Chooser chooser;

    private final XmlDocument doc = new XmlDocument();
    /** The element being written, null outside the root element. */
    private XmlElement element;
    private XmlNs xmq_ns;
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
    /** How many more times to write the last symbol of the node, -1 before that is known. */
    private int[] repeat_stack = new int[256];
    private byte[] end_stack = new byte[256];
    private int top = -1;
    /** The call that gives the attribute being written. */
    private Call attribute_call;

    private TreeWriter(Grammar grammar, Forest forest, Chooser chooser, byte[] buf, int start, int stop)
    {
        this.chooser = chooser;
        this.grammar = grammar;
        symbols_of = grammar.productions.stream().map(p -> p.symbols.toArray(new Symbol[0])).toArray(Symbol[][]::new);
        this.forest = forest;
        this.buf = buf;
        this.at = start;
        this.stop = stop;
    }

    /** Write the tree.
     * @param grammar the grammar
     * @param forest the result of the parse
     * @param chooser what to write for an ambiguity, null for the first alternative of each node
     * @param buf the input as UTF-8
     * @param start the first byte of the input
     * @param stop the end of the input, exclusive
     * @param version_mismatch add version-mismatch to ixml:state on the root element
     * @return the document
     * @throws DynamicError if the tree can not be written as xml */
    static XmlDocument write(Grammar grammar, Forest forest, Chooser chooser, byte[] buf, int start, int stop, boolean version_mismatch)
        throws DynamicError
    {
        TreeWriter w = new TreeWriter(grammar, forest, chooser, buf, start, stop);
        w.ambiguous = chooser != null && chooser.hasLoop();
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
            if (end_stack[top] == ALTERNATIVES)
            {
                int a = node_stack[top];
                if (a < 0)
                {
                    top--;
                    endElement();
                    continue;
                }
                node_stack[top] = chooser.next(a);
                at = forest.from(a);
                enterAlternative(a);
                continue;
            }
            Symbol[] symbols = symbols_of[forest.production(node_stack[top])];
            int i = symbol_stack[top];
            if (i == symbols.length)
            {
                if (isRepeated(i)) continue;
                leave();
                continue;
            }
            symbol_stack[top] = i + 1;
            Symbol s = symbols[i];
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

    /** At the end of the node on top: if its last symbol is to be written again, go back to it.
     * @param size the number of symbols
     * @return true if it is */
    private boolean isRepeated(int size)
    {
        int left = repeat_stack[top];
        if (left < 0) left = forest.repeats(node_stack[top], child_stack[top]);
        if (left <= 1) return false;
        repeat_stack[top] = left - 1;
        symbol_stack[top] = size - 1;
        // The first symbol is a call, the last one can be another.
        child_stack[top] = 1;
        return true;
    }

    /** Start with the node of a call. */
    private void enter(Call call, int node) throws DynamicError
    {
        char mark = attribute != null ? '-' : call.effectiveMark();
        if (chooser == null)
        {
            ambiguous |= forest.nextAlternative(node) >= 0;
        }
        else
        {
            ambiguous |= chooser.isAmbiguous(node);
            int a = chooser.first(node);
            if (chooser.next(a) >= 0)
            {
                if (attribute == null && mark != '@')
                {
                    enterAlternatives(call, node, false);
                    return;
                }
                // The text of an attribute has no room for the others.
                if (call.rule().packed) throw new DynamicError(": a rule with =* is ambiguous inside an attribute");
            }
            node = a;
        }
        byte end = NOTHING;
        if (mark == '@')
        {
            attribute = new StringBuilder();
            attribute_call = call;
            end = END_ATTRIBUTE;
        }
        else if (mark != '-')
        {
            startElement(call.effectiveName());
            end = END_ELEMENT;
        }
        push(node, end);
    }

    private void push(int node, byte end)
    {
        if (++top == node_stack.length)
        {
            node_stack = Arrays.copyOf(node_stack, top * 2);
            symbol_stack = Arrays.copyOf(symbol_stack, top * 2);
            child_stack = Arrays.copyOf(child_stack, top * 2);
            end_stack = Arrays.copyOf(end_stack, top * 2);
            repeat_stack = Arrays.copyOf(repeat_stack, top * 2);
        }
        node_stack[top] = node;
        symbol_stack[top] = 0;
        child_stack[top] = 0;
        repeat_stack[top] = -1;
        end_stack[top] = end;
    }

    /** Start with a node that has several alternatives to write: the element of the rule marked with
     * xmq:ambiguous, with a child marked with xmq:alternative for each. The same as
     * ixml_generate_ambiguous in C.
     * @param alternative the node is itself an alternative */
    private void enterAlternatives(Call call, int node, boolean alternative) throws DynamicError
    {
        startAmbiguityElement(call, true, alternative);
        push(chooser.first(node), ALTERNATIVES);
    }

    /** An alternative that is a single named rule is the element of that rule, other alternatives
     * are an xmq:_ with the position of the alternative in its rule. */
    private void enterAlternative(int a) throws DynamicError
    {
        Production p = grammar.productions.get(forest.production(a));
        Call call = singleNamedCall(p);
        if (call != null)
        {
            int child = forest.child(a, 0);
            ambiguous |= chooser.isAmbiguous(child);
            a = chooser.first(child);
            if (chooser.next(a) >= 0)
            {
                enterAlternatives(call, child, true);
                return;
            }
        }
        startAmbiguityElement(call, false, true);
        if (call == null) setXmqAttribute("position", Integer.toString(p.rule.productions.indexOf(p) + 1));
        push(a, END_ELEMENT);
    }

    /** The only symbol of the production if it calls a rule with a name that gives an element, or
     * would if it was not hidden. Otherwise null. A not gives nothing, so it does not count. */
    private static Call singleNamedCall(Production p)
    {
        Symbol single = null;
        for (Symbol s : p.symbols)
        {
            if (s instanceof Grammar.Not) continue;
            if (single != null) return null;
            single = s;
        }
        return single instanceof Call call && !isGenerated(call) && call.effectiveMark() != '@' ? call : null;
    }

    private static boolean isGenerated(Call call)
    {
        return IXMLGrammar.isGenerated(call.effectiveName());
    }

    /** Start the element of an ambiguity or of an alternative: the rule of the call, or xmq:_ when the
     * call is null or of a generated rule. A rule that the grammar hides is marked with xmq:hidden,
     * its children take its place when an alternative has been chosen. */
    private void startAmbiguityElement(Call call, boolean is_ambiguous, boolean alternative) throws DynamicError
    {
        boolean named = call != null && !isGenerated(call);
        startElement(named ? call.effectiveName() : "_");
        if (!named) element.setNs(xmqNs());
        if (is_ambiguous) setXmqAttribute("ambiguous", "");
        if (alternative) setXmqAttribute("alternative", "");
        if (!named || call.effectiveMark() == '-') setXmqAttribute("hidden", "");
    }

    private void setXmqAttribute(String name, String value)
    {
        XmlNs ns = xmqNs();
        element.addAttribute(new XmlAttr(name, value)).setNs(ns);
    }

    /** The xmq namespace, declared on the root element when it is needed. */
    private XmlNs xmqNs()
    {
        if (xmq_ns == null) xmq_ns = doc.rootElement().declareNs("xmq", IXMLGrammar.XMQ_NS);
        return xmq_ns;
    }

    /** Add an element, what follows goes into it. */
    private void startElement(String name) throws DynamicError
    {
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
    }

    private void endElement()
    {
        depth--;
        element = element.parent() instanceof XmlElement p ? p : null;
    }

    /** All symbols of the node have been written. */
    private void leave() throws DynamicError
    {
        byte end = end_stack[top--];
        if (end == END_ELEMENT)
        {
            endElement();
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
