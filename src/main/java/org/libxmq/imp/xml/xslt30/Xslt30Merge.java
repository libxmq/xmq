/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.List;
import java.util.Objects;

import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.State;

/**
 * xsl:merge (XSLT 3.0 section 15), a port of xml_xslt30_merge.c. All input sequences are read first. Each
 * one is checked to be in order, and then all items are sorted together, which keeps those with the same
 * keys in the order of the sources, their input sequences and the items.
 */
final class Xslt30Merge
{
    private Xslt30Merge()
    {
    }

    /** The current merge group and key (Xslt30MergeGroup): the names of the sources, null for one without a
        name, the items of every source and of all of them, and the key. */
    record Group(String[] names, Seq[] items, Seq all, Seq key)
    {
    }

    /** The items of all sources (Xslt30MergeInput). */
    private static final class Input
    {
        final Seq items = new Seq();
        final List<Integer> sources = new ArrayList<>();   // The number of the source of every item,
        final List<Seq> keys = new ArrayList<>();          // and its key values.
        int numKeys;
    }

    // x30_count
    private static int count(Instr i, int op)
    {
        int n = 0;
        for (Instr k = i.first; k != null; k = k.next) if (k.op == op) n++;
        return n;
    }

    private static final String[] KEY_ATTRS = { "lang", "order", "collation", "case-order", "data-type" };

    /** The value of an attribute that must be the same for the keys of all sources, null for none. */
    // x30_merge_attr
    private static String mergeAttr(Run r, Instr key, String name)
    {
        if (Xslt30Compile.attr(key, name) == null) return null;
        r.c.at = key;
        String s = name.equals("collation") ? Xslt30Run.collation(r, key, "XTDE1035") : Xslt30Run.avtWord(r, key, name, "");
        return s != null ? s : "";
    }

    /** How the keys are ordered, which all sources must agree on. */
    // x30_merge_order
    private static XPath31Host.SortKey[] mergeOrder(Run r, Instr i, int numKeys)
    {
        XPath31Host.SortKey[] keys = new XPath31Host.SortKey[numKeys];
        String[] attrs = new String[KEY_ATTRS.length * numKeys];
        for (Instr s = i.first; s != null; s = s.next)
        {
            int n = 0;
            for (Instr k = s.op == Xslt30Tables.MERGE_SOURCE ? s.first : null; k != null; k = k.next)
            {
                if (k.op != Xslt30Tables.MERGE_KEY) continue;
                for (int a = 0; a < KEY_ATTRS.length; a++)
                {
                    String given = mergeAttr(r, k, KEY_ATTRS[a]);
                    int first = KEY_ATTRS.length * n + a;
                    if (s == i.first) attrs[first] = given;
                    else if (!Objects.equals(given, attrs[first])) throw Xslt30Run.fail(r, "XTDE2210", "the sources of xsl:merge order key " + (n + 1) + " in different ways");
                }
                if (s == i.first) keys[n] = Xslt30Run.sortKey(r, k);
                n++;
            }
        }
        r.c.at = i;
        return keys;
    }

    /** Sort the n keys, the values of number i begin at values[i * keys.length]. */
    // x30_merge_sort
    private static int[] mergeSort(Run r, XPath31Host.SortKey[] keys, Seq[] values, int n, boolean[] same, String code)
    {
        try
        {
            return XPath31Host.sortValues(r.ctx, keys, values, n, same);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e.code.equals("XPTY0004") ? new XPath31Error(code, e.text, e.info) : e);
        }
    }

    /** Add one input sequence of the source. */
    // x30_merge_add
    private static void add(Run r, Instr source, int number, XPath31Host.SortKey[] keys, Seq v, Input in)
    {
        int n = v.n(), num = in.numKeys;
        if (Xslt30Group.isYes(source, "streamable"))
        {
            // The items are copied with their ancestors.
            Seq copies = new Seq();
            r.d.copyAccumulators = r.hasAccumulators;
            for (int k = 0; k < n; k++)
            {
                XmlNode node = XPath31Host.node(v, k);
                if (node != null) XPath31Host.addNode(copies, Xslt30Tree.snapshot(r, node));
                else XPath31Host.addItem(copies, v, k);
            }
            r.d.copyAccumulators = false;
            v = copies;
        }
        Seq[] values = new Seq[n * num];
        for (int k = 0; k < n; k++)
        {
            r.d.focus = new Focus(XPath31Host.item(v, k), 1, 1);
            int x = 0;
            for (Instr key = source.first; key != null; key = key.next)
            {
                if (key.op == Xslt30Tables.MERGE_KEY) values[k * num + x++] = Xslt30Run.sortValue(r, key, v, k);
            }
        }
        r.c.at = source;
        int[] order = mergeSort(r, keys, values, n, null, "XTTE2230");
        boolean sort = Xslt30Group.isYes(source, "sort-before-merge");
        for (int k = 0; k < n; k++)
        {
            int from = order[k];
            if (from != k && !sort) throw Xslt30Run.fail(r, "XTDE2220", "the items of xsl:merge-source are not in the order of their keys");
            XPath31Host.addItem(in.items, v, from);
            in.sources.add(number);
            for (int x = 0; x < num; x++) in.keys.add(values[from * num + x]);
        }
    }

    /** Add the input sequences of the source, one for every item of for-each-item or for-each-source. */
    // x30_merge_source
    private static void addSource(Run r, Instr source, int number, XPath31Host.SortKey[] keys, Input in)
    {
        Attr item = Xslt30Compile.attr(source, "for-each-item"), uri = Xslt30Compile.attr(source, "for-each-source");
        Expr select = Xslt30Compile.attr(source, "select").expr;
        State before = r.save();
        r.c.at = source;
        if (item == null && uri == null)
        {
            add(r, source, number, keys, Xslt30Run.eval(r, select), in);
            r.d = before;
            return;
        }
        Seq anchors = Xslt30Run.eval(r, (item != null ? item : uri).expr);
        if (uri != null)
        {
            Seq uris = Xslt30Group.strings(r, anchors, true, "value of for-each-source"), documents = new Seq();
            for (int k = 0; k < uris.n(); k++) XPath31Host.addNode(documents, Xslt30Control.readSource(r, source, Xslt30Run.string(r, uris, k)));
            anchors = documents;
        }
        int n = anchors.n();
        for (int k = 0; k < n; k++)
        {
            r.d.focus = Xslt30Run.focus(anchors, k, n);
            r.c.at = source;
            add(r, source, number, keys, Xslt30Run.eval(r, select), in);
        }
        r.d = before;
    }

    // xml_xslt30_merge
    static void merge(Run r, Instr i, Out o)
    {
        State before = r.save();
        r.d.rule = null;
        Input in = new Input();
        in.numKeys = count(i.first, Xslt30Tables.MERGE_KEY);
        XPath31Host.SortKey[] keys = mergeOrder(r, i, in.numKeys);
        int numSources = count(i, Xslt30Tables.MERGE_SOURCE), number = 0;
        String[] names = new String[numSources];
        Instr action = null;
        boolean isStreamed = false;
        for (Instr s = i.first; s != null; s = s.next)
        {
            if (s.op == Xslt30Tables.MERGE_ACTION) action = s;
            if (s.op != Xslt30Tables.MERGE_SOURCE) continue;
            Attr name = Xslt30Compile.attr(s, "name");
            names[number] = name != null ? name.text : null;
            isStreamed = isStreamed || Xslt30Group.isYes(s, "streamable");
            addSource(r, s, number++, keys, in);
        }
        r.c.at = i;
        int n = in.items.n(), numGroups = 0;
        boolean[] same = new boolean[n];
        int[] order = mergeSort(r, keys, in.keys.toArray(new Seq[0]), n, same, "XTTE2230");
        for (int k = 0; k < n; k++) if (!same[k]) numGroups++;

        for (int k = 0, group = 1, end; k < n; k = end, group++)
        {
            Seq all = new Seq(), key = new Seq();
            Seq[] items = new Seq[numSources];
            for (int s = 0; s < numSources; s++) items[s] = new Seq();
            for (end = k; end < n && (end == k || same[end]); end++)
            {
                XPath31Host.addItem(all, in.items, order[end]);
                XPath31Host.addItem(items[in.sources.get(order[end])], in.items, order[end]);
            }
            for (int x = 0; x < in.numKeys; x++)
            {
                Seq one = Xslt30Group.keyValue(r, in.keys.get(order[k] * in.numKeys + x));
                for (int y = 0; y < one.n(); y++) XPath31Host.addItem(key, one, y);
            }
            r.d.merge = new Group(names, items, all, key);
            r.d.focus = new Focus(XPath31Host.item(all, 0), group, isStreamed ? 0 : numGroups);
            Xslt30Run.sequence(r, action.first, o);
        }
        r.d = before;
    }

    /** current-merge-group, the name is null for all sources. */
    // xml_xslt30_merge_group
    static Seq mergeGroup(Run r, Seq name)
    {
        Group g = r.d.merge;
        if (g == null) throw Xslt30Run.fail(r, "XTDE3480", "current-merge-group() is called outside of xsl:merge-action");
        if (name == null) return g.all;
        String s = Xslt30Tree.join(r, name, "");
        for (int i = 0; i < g.names.length; i++) if (s.equals(g.names[i])) return g.items[i];
        throw Xslt30Run.fail(r, "XTDE3490", "there is no xsl:merge-source with the name \"" + XPath31.cutBytes(s, 200) + "\"");
    }

    // xml_xslt30_merge_key
    static Seq mergeKey(Run r)
    {
        if (r.d.merge == null) throw Xslt30Run.fail(r, "XTDE3510", "current-merge-key() is called outside of xsl:merge-action");
        return r.d.merge.key;
    }
}
