/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Decimal;
import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Format;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Pattern;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.State;

/**
 * xsl:number (XSLT 3.0 section 12), a port of xml_xslt30_number.c: first the numbers, given or from the
 * position of a node in its document, and then their text. The only language is English, as for
 * fn:format-integer.
 */
final class Xslt30Number
{
    private Xslt30Number()
    {
    }

    // The numbers ////////////////////////////////////////////////////////////////////////////

    /** What xsl:number counts (Xslt30Counter). like is for no count: the nodes of the same kind and name.
        remember says that the patterns always match the same nodes. */
    private record Counter(Instr i, Expr count, Expr from, XmlNode like, boolean remember)
    {
    }

    /* The numbers are remembered in Run.counts, otherwise the time to number the children of a node would
       be quadratic. The count of a node then begins with the one of the last node before it. */

    /** The count that was remembered for the node, 0 for none. */
    // x30_old_count
    private static long oldCount(Run r, Counter c, XmlNode node)
    {
        Map<XmlNode, Long> counts = c.remember ? r.counts.get(c.i) : null;
        return counts != null ? counts.getOrDefault(node, 0L) : 0;
    }

    // x30_remember_count
    private static void rememberCount(Run r, Counter c, XmlNode node, long count)
    {
        if (c.remember && count != 0) r.counts.computeIfAbsent(c.i, i -> new IdentityHashMap<>()).put(node, count);
    }

    /** Whether the pattern has only names, and no predicate or function that can use a variable. */
    // x30_is_plain
    private static boolean isPlain(Attr pattern)
    {
        return pattern == null || pattern.text.chars().noneMatch(ch -> ch == '$' || ch == '[' || ch == '(');
    }

    // x30_node_matches
    private static boolean nodeMatches(Run r, Instr i, Expr pattern, XmlNode n)
    {
        if (XPath31Pattern.excludes(pattern, n)) return false;
        State before = r.save();
        Focus current = r.current;
        r.d.noOutputUri = true;
        Xslt30Run.noGroup(r);
        r.d.focus = Xslt30Group.nodeFocus(n);
        boolean matches = Xslt30Run.matches(r, pattern, 0, XPath31Pattern.size(pattern), i);
        r.d = before;
        r.current = current;
        return matches;
    }

    // x30_number_kind
    private static int numberKind(XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        return k == XmlDomApi.CDATA ? XmlDomApi.TEXT : k;
    }

    // x30_is_counted
    private static boolean isCounted(Run r, Counter c, XmlNode n)
    {
        if (c.count != null) return nodeMatches(r, c.i, c.count, n);
        int kind = numberKind(n);
        if (kind != numberKind(c.like)) return false;
        if (kind != XmlDomApi.ELEMENT && kind != XmlDomApi.ATTRIBUTE && kind != XmlDomApi.PI) return true;
        String a = XmlDomApi.nodeNsUri(n), b = XmlDomApi.nodeNsUri(c.like);
        return XmlDomApi.nodeName(n).equals(XmlDomApi.nodeName(c.like)) && (a != null ? a : "").equals(b != null ? b : "");
    }

    /** Whether the counting starts at the node. */
    // x30_is_start
    private static boolean isStart(Run r, Counter c, XmlNode n)
    {
        return XmlDomApi.nodeParent(n) == null || (c.from != null && nodeMatches(r, c.i, c.from, n));
    }

    // x30_count_siblings
    private static long countSiblings(Run r, Counter c, XmlNode n)
    {
        long count = 1;
        XmlNode p = XmlDomApi.nodeKind(n) == XmlDomApi.ATTRIBUTE ? null : XmlDomApi.nodePrev(n);
        for (; p != null; p = XmlDomApi.nodePrev(p))
        {
            if (!isCounted(r, c, p)) continue;
            long old = oldCount(r, c, p);
            count += old != 0 ? old : 1;
            if (old != 0) break;
        }
        rememberCount(r, c, n, count);
        return count;
    }

    /** The node before this one in document order, also its parent. */
    // x30_node_before
    private static XmlNode nodeBefore(XmlNode n)
    {
        XmlNode p = XmlDomApi.nodeKind(n) == XmlDomApi.ATTRIBUTE ? null : XmlDomApi.nodePrev(n);
        if (p == null) return XmlDomApi.nodeParent(n);
        while (XmlDomApi.nodeKind(p) == XmlDomApi.ELEMENT)
        {
            XmlNode last = XmlDomApi.nodeLastChild(p);
            if (last == null) break;
            p = last;
        }
        return p;
    }

    /** The numbers of the node in its document. */
    // x30_node_numbers
    private static void nodeNumbers(Run r, Instr i, XmlNode node, List<Dec> v)
    {
        Attr count = Xslt30Compile.attr(i, "count"), from = Xslt30Compile.attr(i, "from"), level = Xslt30Compile.attr(i, "level");
        Counter c = new Counter(i, count != null ? count.expr : null, from != null ? from.expr : null, node, isPlain(count) && isPlain(from));
        int how = level != null ? level.word : 0;
        if (how == 2)
        {
            // Any: the nodes before it in the document.
            long total = 0;
            for (XmlNode n = node; n != null; n = nodeBefore(n))
            {
                boolean counted = isCounted(r, c, n);
                // Without count the number of another kind of node is for other nodes.
                long old = n != node && (counted || c.count != null) ? oldCount(r, c, n) : 0;
                total += old != 0 ? old : counted ? 1 : 0;
                if (old != 0 || isStart(r, c, n)) break;
            }
            rememberCount(r, c, node, total);
            if (total != 0) v.add(XPath31Decimal.fromInt64(total));
            return;
        }
        for (XmlNode n = node; n != null; n = XmlDomApi.nodeParent(n))
        {
            if (isCounted(r, c, n))
            {
                v.add(XPath31Decimal.fromInt64(countSiblings(r, c, n)));
                if (how == 0) break;
            }
            if (isStart(r, c, n)) break;
        }
        // The outermost is the first.
        Collections.reverse(v);
    }

    /** Add the numbers of start-at minus one, the last one is used for the rest. */
    // x30_start_at
    private static void startAt(Run r, Instr i, List<Dec> v)
    {
        String all = Xslt30Run.avtWord(r, i, "start-at", "1");
        List<Dec> start = new ArrayList<>();
        int[] p = { 0 };
        for (String s = Xslt30Module.token(all, p); s != null; s = Xslt30Module.token(all, p))
        {
            Dec[] d = new Dec[1];
            if (s.charAt(0) == '+' || XPath31Decimal.parse(s, true, d) != XPath31Decimal.DEC_OK) throw badStart(r, all);
            start.add(d[0]);
        }
        if (start.isEmpty()) throw badStart(r, all);
        for (int k = 0; k < v.size(); k++)
        {
            Dec[] d = new Dec[1];
            if (XPath31Decimal.add(start.get(Math.min(k, start.size() - 1)), XPath31Decimal.fromInt64(-1), d) != XPath31Decimal.DEC_OK
                || XPath31Decimal.add(v.get(k), d[0], d) != XPath31Decimal.DEC_OK)
            {
                throw Xslt30Run.fail(r, "XTDE0980", "the number is too large");
            }
            v.set(k, d[0]);
        }
    }

    private static Xslt30Error badStart(Run r, String all)
    {
        throw Xslt30Run.fail(r, "XTDE0030", "the start-at \"" + XPath31.cutBytes(all, 100) + "\" is not a list of integers");
    }

    // The text ///////////////////////////////////////////////////////////////////////////////

    /** The format is split into pieces: separator, token, separator... the first and the last one are
        separators, which can be empty. A token has letters and numbers. */
    // x30_split_format, x30_is_alphanumeric is XPath31Format.isAlnum
    private static List<String> splitFormat(String format)
    {
        List<String> all = new ArrayList<>();
        boolean isToken = false;
        int from = 0;
        for (int s = 0; s < format.length();)
        {
            int ch = format.codePointAt(s);
            if (XPath31Format.isAlnum(ch) != isToken)
            {
                all.add(format.substring(from, s));
                from = s;
                isToken = !isToken;
            }
            s += Character.charCount(ch);
        }
        all.add(format.substring(from));
        if (all.size() % 2 == 0) all.add("");
        return all;
    }

    /** The token as a picture of fn:format-integer. A decimal one must be like 001 (or 000, which the
        specification does not mention), anything else with a digit is 1. */
    // x30_number_picture
    private static String numberPicture(String token)
    {
        int zero = 0, last = 0;
        boolean digits = false, ok = true;
        for (int s = 0; s < token.length();)
        {
            int ch = token.codePointAt(s), z = XPath31Format.digitZero(ch);
            s += Character.charCount(ch);
            digits = digits || z != 0;
            if (z == 0 || (zero != 0 && z != zero) || (s < token.length() && ch != z)) ok = false;
            zero = z;
            last = ch;
        }
        return digits && (!ok || last > zero + 1) ? "1" : token;
    }

    // x30_format_one
    private static String formatOne(Run r, Dec d, String picture, boolean ordinal)
    {
        try
        {
            return XPath31Format.formatInteger(d, picture + (ordinal ? ";o" : ""));
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.fail(r, "XTDE0030", XPath31.cutBytes(e.text, 255));
        }
    }

    /** Format the number, with a separator between groups of size digits when size is not 0. */
    // x30_format_token
    private static String formatToken(Run r, Dec d, String token, boolean ordinal, String separator, long size)
    {
        String picture = numberPicture(token), s = formatOne(r, d, picture, false);
        String all = ordinal ? formatOne(r, d, picture, true) : s;
        // Also a number that the sequence does not have, eg 0 in roman numbers, has digits.
        long digits = s.codePoints().filter(ch -> XPath31Format.digitZero(ch) != 0).count();
        if (size == 0 || digits == 0) return all;
        StringBuilder out = new StringBuilder();
        for (int p = 0; p < s.length();)
        {
            int ch = s.codePointAt(p);
            p += Character.charCount(ch);
            out.appendCodePoint(ch);
            if (XPath31Format.digitZero(ch) != 0 && --digits != 0 && digits % size == 0) out.append(separator);
        }
        // The ending of an ordinal number, eg th.
        if (all.startsWith(s)) out.append(all, s.length(), all.length());
        return out.toString();
    }

    // x30_format_numbers
    private static String formatNumbers(Run r, Instr i, List<Dec> v)
    {
        List<String> pieces = splitFormat(Xslt30Run.avt(r, i, "format", "1"));
        int tokens = pieces.size() / 2;
        String letters = Xslt30Run.avtWord(r, i, "letter-value", "alphabetic");
        if (!letters.equals("alphabetic") && !letters.equals("traditional"))
        {
            throw Xslt30Run.fail(r, "XTDE0030", "the letter-value \"" + XPath31.cutBytes(letters, 100) + "\" is not alphabetic or traditional");
        }
        Xslt30Run.language(r, i);
        String word = Xslt30Run.avtWord(r, i, "ordinal", "");
        boolean ordinal = !word.isEmpty() && Xslt30Module.bool(word) != 0;
        String separator = Xslt30Run.avt(r, i, "grouping-separator", null), size = Xslt30Run.avtWord(r, i, "grouping-size", null);
        long group = 0;
        if (size != null)
        {
            Dec[] d = new Dec[1];
            if (XPath31Decimal.parse(size, true, d) != XPath31Decimal.DEC_OK)
            {
                throw Xslt30Run.fail(r, "XTDE0030", "the grouping-size \"" + XPath31.cutBytes(size, 100) + "\" is not an integer");
            }
            Long n = XPath31Decimal.toInt64(d[0]);
            if (separator != null && !XPath31Decimal.isNegative(d[0]) && n != null) group = n;
        }

        StringBuilder out = new StringBuilder(pieces.get(0));
        for (int k = 0; k < v.size(); k++)
        {
            int token = k < tokens ? k : tokens > 0 ? tokens - 1 : 0;
            if (k > 0) out.append(token > 0 ? pieces.get(2 * token) : ".");
            out.append(formatToken(r, v.get(k), tokens > 0 ? pieces.get(2 * token + 1) : "1", ordinal, separator != null ? separator : "", group));
        }
        // Without a token the only piece is both the prefix and the suffix.
        return out.append(pieces.get(pieces.size() - 1)).toString();
    }

    // xml_xslt30_number
    static void number(Run r, Instr i, Out o)
    {
        Attr value = Xslt30Compile.attr(i, "value"), select = Xslt30Compile.attr(i, "select");
        List<Dec> v = new ArrayList<>();
        if (value != null)
        {
            Seq given = Xslt30Run.atomize(r, Xslt30Run.eval(r, value.expr));
            for (int k = 0; k < given.n(); k++)
            {
                Dec d = XPath31Host.rounded(given, k);
                if (d == null || XPath31Decimal.isNegative(d)) throw Xslt30Run.fail(r, "XTDE0980", "the value of xsl:number is not an integer from 0");
                v.add(d);
            }
        }
        else
        {
            XmlNode node = r.d.focus != null ? XPath31Host.node(r.d.focus.item) : null;
            if (select != null)
            {
                Seq s = Xslt30Run.eval(r, select.expr);
                node = s.n() == 1 ? XPath31Host.node(s, 0) : null;
                if (node == null) throw Xslt30Run.fail(r, "XTTE1000", "select of xsl:number does not give one node");
            }
            if (node == null) throw Xslt30Run.fail(r, "XTTE0990", "xsl:number needs a context node");
            nodeNumbers(r, i, node, v);
        }
        r.c.at = i;
        startAt(r, i, v);
        Xslt30Tree.addText(r, o, formatNumbers(r, i, v));
    }
}
