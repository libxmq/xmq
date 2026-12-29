/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collection;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.ixml.glr.Grammar.Chars;
import org.libxmq.imp.ixml.glr.Grammar.Production;
import org.libxmq.imp.ixml.glr.Grammar.Symbol;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlText;

/**
 * An input that the grammar rejects: what the parser could have read there, and the
 * failure document, ixml(ixml:state=failed){info=... line=... column=... pos=...}
 */
public final class IxmlFailure
{
    /** The namespace of the ixml:state attribute. */
    public static final String IXML_NS = "http://invisiblexml.org/NS";
    /** The start of the error message of an input that is not valid UTF-8. */
    public static final String INVALID_UTF8 = "invalid UTF-8";

    private IxmlFailure() { }

    /**
     * What may come next at a position, in a grammar rule.
     *
     * ixml has no tokens, a string like 'gives' is read one character at a time.
     * So the characters from the dot of the item up to the next character set or
     * rule are given together, eg 'gives', or 'ves' when 'gi' has been read.
     *
     * @param rule the named rule, for a generated rule the named rule it was made for,
     *        null for the end of the input
     * @param text the characters, or the character set, as written in the grammar,
     *        eg 'gives', #20 or ['a'-'z'; #a], or "end of input"
     * @param chars the terminal that comes first, null for the end of the input
     */
    public record Expected(String rule, String text, Chars chars) { }

    /** The terminal after the dot of a production, with the characters that follow it.
     * @param production the production
     * @param dot the number of symbols before the dot, the symbol after it is a Chars
     * @return what may come next */
    public static Expected expectedAt(Production production, int dot)
    {
        List<Symbol> symbols = production.symbols;
        Chars chars = (Chars)symbols.get(dot);
        String text = chars.text();
        if (isLiteral(chars))
        {
            // The characters up to the next character set or rule.
            List<Integer> codes = new ArrayList<>();
            for (int i = dot; i < symbols.size() && symbols.get(i) instanceof Chars c && isLiteral(c); i++)
            {
                codes.add(c.set().nextSetBit(0));
            }
            text = stringText(codes);
        }
        return new Expected(production.rule.named, text, chars);
    }

    /** Each rule and text once, sorted by their utf-8 bytes like the C version, the end of the input last.
     * @param expected what may come next, in any order
     * @param end true if the input may end here
     * @return the sorted list */
    public static List<Expected> sorted(Collection<Expected> expected, boolean end)
    {
        Map<String, Expected> found = new LinkedHashMap<>();
        for (Expected e : expected) found.putIfAbsent(e.rule() + "\u0000" + e.text(), e);
        List<Expected> result = new ArrayList<>(found.values());
        result.sort((a, b) ->
        {
            int c = compareUtf8(a.rule(), b.rule());
            return c != 0 ? c : compareUtf8(a.text(), b.text());
        });
        if (end) result.add(new Expected(null, "end of input", null));
        return result;
    }

    /** A character from a string in the grammar, eg 'a' or #a, not a character set. */
    private static boolean isLiteral(Chars chars)
    {
        return !chars.text().startsWith("[") && !chars.text().startsWith("~[");
    }

    /** The characters as an ixml string: 'gives', "it's", or a single character as
     * IXMLGrammar.quote writes it. The string ends before a control character, like C. */
    private static String stringText(List<Integer> codes)
    {
        int len = 0;
        while (len < codes.size() && codes.get(len) >= 0x20 && codes.get(len) != 0x7f) len++;
        if (len < 2) return IXMLGrammar.quote(codes.get(0));
        boolean has_single = false, has_double = false;
        for (int i = 0; i < len; i++)
        {
            if (codes.get(i) == '\'') has_single = true;
            if (codes.get(i) == '"') has_double = true;
        }
        int q = has_single && !has_double ? '"' : '\'';
        StringBuilder b = new StringBuilder().appendCodePoint(q);
        for (int i = 0; i < len; i++)
        {
            if (codes.get(i) == q) b.appendCodePoint(q); // A quote is doubled.
            b.appendCodePoint(codes.get(i));
        }
        return b.appendCodePoint(q).toString();
    }

    /** The expected as lines, one per rule, like the C version:
     * "expected verb: 'gives', 'goes' or 'is'" and "expected end of input".
     * @param expected from sorted
     * @return the lines, each starting with a newline */
    public static String expectedLines(List<Expected> expected)
    {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < expected.size(); )
        {
            String rule = expected.get(i).rule();
            int j = i + 1;
            while (rule != null && j < expected.size() && rule.equals(expected.get(j).rule())) j++;
            b.append("\nexpected ");
            if (rule != null) b.append(rule).append(": ");
            for (int k = i; k < j; k++)
            {
                if (k > i) b.append(k == j - 1 ? " or " : ", ");
                b.append(expected.get(k).text());
            }
            i = j;
        }
        return b.toString();
    }

    /** Compare the utf-8 bytes, like strcmp in C. */
    private static int compareUtf8(String a, String b)
    {
        byte[] x = a.getBytes(StandardCharsets.UTF_8), y = b.getBytes(StandardCharsets.UTF_8);
        for (int i = 0; i < Math.min(x.length, y.length); i++)
        {
            int c = Integer.compare(x[i] & 0xff, y[i] & 0xff);
            if (c != 0) return c;
        }
        return Integer.compare(x.length, y.length);
    }

    /** The failure document of a rejected input, like in the C version:
     * ixml(ixml:state=failed){info=... line=... column=... pos=...}
     * A dynamic error, eg D02, has only the info.
     * @param input the input
     * @param failed_at the code point position of the failure
     * @param error the error message
     * @param expected what the parser could read at the position
     * @return the failure document
     */
    public static XmlDocument document(String input, int failed_at, String error, List<Expected> expected)
    {
        if (error.startsWith("dynamic error")) return dynamicErrorDocument(error);
        // Like the C version: the line and column of the failing character, and the
        // input around it with a ^ below the failing character.
        int[] cps = input.codePoints().toArray();
        int at = Math.min(failed_at, cps.length);
        int line = 1, col = 1;
        for (int i = 0; i < at; i++)
        {
            if (cps[i] == '\n')
            {
                line++;
                col = 1;
            }
            else col++;
        }
        int start = Math.max(0, at - 20);
        String around = new String(cps, start, Math.min(cps.length, at + 20) - start);
        return syntaxErrorDocument(line, col, at, around, at - start, expected);
    }

    /** The failure document of a rejected input, like document for a String, but the
     * input is UTF-8 bytes, only the code points up to the failure and around it are decoded.
     * An error starting with INVALID_UTF8 gives the failure document of the C version
     * for an input that is not valid UTF-8, the error is then at the invalid bytes.
     * @param buf the input as UTF-8
     * @param begin the first byte of the input
     * @param stop the end of the input, exclusive
     * @param failed_at the code point position of the failure
     * @param error the error message
     * @param expected what the parser could read at the position
     * @return the failure document
     */
    public static XmlDocument document(byte[] buf, int begin, int stop, int failed_at, String error,
                                       List<Expected> expected)
    {
        if (error.startsWith("dynamic error")) return dynamicErrorDocument(error);
        // The line and column of the failing character, and the byte offset of the
        // code point 20 before it, where the text around it starts.
        int line = 1, col = 1, at = 0, i = begin, around_offset = begin;
        while (at < failed_at && i < stop)
        {
            if (at == failed_at - 20) around_offset = i;
            int d = Utf8.decode(buf, i, stop);
            if (d < 0) break;
            if (Utf8.codepoint(d) == '\n')
            {
                line++;
                col = 1;
            }
            else col++;
            i += Utf8.length(d);
            at++;
        }
        if (error.startsWith(INVALID_UTF8))
        {
            // Like ixml_reject_invalid_utf8: ixml:1:3: invalid UTF-8: 0xC3 0x28
            XmlDocument d = failedDocument();
            XmlElement root = d.rootElement();
            addKey(root, "info", "ixml:" + line + ":" + col + ": " + error);
            addKey(root, "line", Integer.toString(line));
            addKey(root, "column", Integer.toString(col));
            addKey(root, "pos", Integer.toString(at + 1));
            return d;
        }
        // The text around the failing character, up to 20 code points after it.
        StringBuilder around = new StringBuilder();
        int caret = 0;
        for (int k = Math.max(0, at - 20), j = around_offset; k < at + 20 && j < stop; k++)
        {
            int d = Utf8.decode(buf, j, stop);
            if (d < 0) break;
            if (k < at) caret++;
            around.appendCodePoint(Utf8.codepoint(d));
            j += Utf8.length(d);
        }
        return syntaxErrorDocument(line, col, at, around.toString(), caret, expected);
    }

    /** ixml(ixml:state=failed) */
    private static XmlDocument failedDocument()
    {
        XmlDocument d = new XmlDocument();
        XmlElement root = new XmlElement("ixml");
        d.appendRaw(root);
        XmlNs ns = root.declareNs("ixml", IXML_NS);
        root.addAttribute(new XmlAttr("state", "failed")).setNs(ns);
        return d;
    }

    /** A dynamic error, eg D02, has only the info. */
    private static XmlDocument dynamicErrorDocument(String error)
    {
        XmlDocument d = failedDocument();
        addKey(d.rootElement(), "info", error);
        return d;
    }

    /** The failure document of a syntax error at the code point position at, on line:col.
     * around is the input around it, with the failing character caret code points in. */
    private static XmlDocument syntaxErrorDocument(int line, int col, int at, String around, int caret,
                                                   List<Expected> expected)
    {
        XmlDocument d = failedDocument();
        XmlElement root = d.rootElement();
        StringBuilder info = new StringBuilder("ixml:" + line + ":" + col + ": syntax error\n");
        info.append(around).append('\n');
        info.append(" ".repeat(caret)).append('^');
        // Then: expected verb: 'gives', 'goes' or 'is'
        info.append(expectedLines(expected));
        addKey(root, "info", info.toString());
        addKey(root, "line", Integer.toString(line));
        addKey(root, "column", Integer.toString(col));
        addKey(root, "pos", Integer.toString(at + 1));
        for (Expected e : expected)
        {
            // expected(rule=verb) = 'gives'
            XmlElement x = new XmlElement("expected");
            root.appendRaw(x);
            if (e.rule() != null) x.setAttribute("rule", e.rule());
            x.appendRaw(new XmlText(e.text()));
        }
        return d;
    }

    /** Returns true if the document is a failure document.
     * @param d the document
     * @return true if the root has ixml:state=failed
     */
    public static boolean isFailure(XmlDocument d)
    {
        XmlElement root = d.rootElement();
        if (root == null) return false;
        for (XmlAttr a : root.attributes())
        {
            if (a.name().equals("state") && a.ns() != null && IXML_NS.equals(a.ns().uri())) return "failed".equals(a.value());
        }
        return false;
    }

    private static void addKey(XmlElement root, String key, String value)
    {
        XmlElement e = new XmlElement(key);
        e.appendRaw(new XmlText(value));
        root.appendRaw(e);
    }
}
