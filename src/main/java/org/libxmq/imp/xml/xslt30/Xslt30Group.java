/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.List;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.KeyTable;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Pattern;
import org.libxmq.imp.xml.xpath31.XPath31Regex;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.State;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;

/**
 * The instructions and the function that find items by a value or a pattern: xsl:for-each-group (XSLT 3.0
 * section 14), xsl:analyze-string (17) and fn:key (20.2), a port of xml_xslt30_group.c.
 */
final class Xslt30Group
{
    private Xslt30Group()
    {
    }

    /** The atomized value, with strings instead of the untyped values. */
    // xml_xslt30_key_value
    static Seq keyValue(Run r, Seq from)
    {
        Seq v = Xslt30Run.atomize(r, from);
        int n = v.n(), untyped = 0;
        for (int i = 0; i < n; i++) if (XPath31Host.type(v, i).equals("xs:untypedAtomic")) untyped++;
        if (untyped == 0) return v;
        Seq out = new Seq();
        for (int i = 0; i < n; i++)
        {
            if (XPath31Host.type(v, i).equals("xs:untypedAtomic")) XPath31Host.addString(out, Xslt30Run.string(r, v, i));
            else XPath31Host.addItem(out, v, i);
        }
        return out;
    }

    /** The number of the key, -1 when there is none and it is not added. */
    // x30_find_key
    private static int findKey(Run r, KeyTable t, Seq key, int first, int n, boolean add)
    {
        try
        {
            return XPath31Host.findKey(r.ctx, t, key, first, n, add);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e);
        }
    }

    private static KeyTable newKeys(Run r, String collation)
    {
        try
        {
            return XPath31Host.newKeys(collation);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e);
        }
    }

    // x30_is_yes
    static boolean isYes(Instr i, String name)
    {
        Attr a = Xslt30Compile.attr(i, name);
        return a != null && a.word == 1;
    }

    // Groups /////////////////////////////////////////////////////////////////////////////////

    /** The groups in the order of their first items (Xslt30Groups). */
    private static final class Groups
    {
        final List<Seq> items = new ArrayList<>(), keys = new ArrayList<>();
        final List<Integer> last = new ArrayList<>();   // The number of the last item added to the group, or -1.

        // x30_new_group
        void add(Seq key)
        {
            items.add(new Seq());
            keys.add(key);
            last.add(-1);
        }

        // x30_group_add
        void addItem(int group, Seq v, int i)
        {
            if (last.get(group) == i) return;
            XPath31Host.addItem(items.get(group), v, i);
            last.set(group, i);
        }
    }

    /** The groups of group-by and group-adjacent. */
    // x30_group_by_key
    private static void groupByKey(Run r, Instr i, Seq v, Expr expr, boolean adjacent, Groups g)
    {
        boolean composite = isYes(i, "composite");
        KeyTable table = newKeys(r, Xslt30Run.collation(r, i, "XTDE1110"));
        int n = v.n(), previous = -1, numKeys = 0;
        for (int k = 0; k < n; k++)
        {
            r.d.focus = Xslt30Run.focus(v, k, n);
            Seq key = keyValue(r, Xslt30Run.eval(r, expr));
            int size = key.n();
            if (adjacent && !composite && size != 1)
            {
                throw Xslt30Run.fail(r, "XTTE1100", "group-adjacent gives " + size + " values and not one for item " + (k + 1));
            }
            for (int x = 0; x < (composite ? 1 : size); x++)
            {
                int number = findKey(r, table, key, x, composite ? size : 1, true);
                boolean isNew = adjacent ? number != previous : number == numKeys;
                if (number == numKeys) numKeys++;
                previous = number;
                if (isNew) g.add(!composite && size > 1 ? Xslt30Run.single(XPath31Host.item(key, x)) : key);
                g.addItem(adjacent ? g.items.size() - 1 : number, v, k);
            }
        }
    }

    /** The groups of group-starting-with and group-ending-with. */
    // x30_group_by_pattern
    private static void groupByPattern(Run r, Instr i, Seq v, Expr pattern, boolean ending, Groups g)
    {
        int n = v.n(), alternatives = XPath31Pattern.size(pattern);
        Focus current = r.current;
        boolean isNew = true;
        r.d.noOutputUri = true;
        Xslt30Run.noGroup(r);
        for (int k = 0; k < n; k++)
        {
            r.d.focus = Xslt30Run.focus(v, k, n);
            boolean matches = (k > 0 || ending) && Xslt30Run.matches(r, pattern, 0, alternatives, i);
            if (isNew || (matches && !ending)) g.add(null);
            g.addItem(g.items.size() - 1, v, k);
            isNew = ending && matches;
        }
        r.current = current;
    }

    // xml_xslt30_for_each_group
    static void forEachGroup(Run r, Instr i, Out o)
    {
        Seq v = Xslt30Run.eval(r, Xslt30Compile.attr(i, "select").expr);
        Attr by = Xslt30Compile.attr(i, "group-by"), adjacent = Xslt30Compile.attr(i, "group-adjacent");
        Attr starting = Xslt30Compile.attr(i, "group-starting-with"), ending = Xslt30Compile.attr(i, "group-ending-with");
        State before = r.save();
        Groups g = new Groups();
        if (by != null || adjacent != null) groupByKey(r, i, v, (by != null ? by : adjacent).expr, by == null, g);
        else groupByPattern(r, i, v, (starting != null ? starting : ending).expr, starting == null, g);
        r.d = before;
        r.c.at = i;

        Seq initial = new Seq();
        for (Seq items : g.items) XPath31Host.addItem(initial, items, 0);
        int[] order = Xslt30Run.sortOrder(r, i, initial, g.items.toArray(new Seq[0]), g.keys.toArray(new Seq[0]));
        before = r.save();
        r.d.rule = null;
        int n = g.items.size();
        for (int k = 0; k < n; k++)
        {
            int group = order != null ? order[k] : k;
            r.d.focus = new Focus(XPath31Host.item(initial, group), k + 1, n);
            r.d.group = g.items.get(group);
            r.d.groupKey = g.keys.get(group);
            Xslt30Run.sequence(r, i.first, o);
        }
        r.d = before;
    }

    // Regular expressions ////////////////////////////////////////////////////////////////////

    /** The value converted to xs:string*, or to xs:string? when many is false. */
    // xml_xslt30_strings
    static Seq strings(Run r, Seq v, boolean many, String what)
    {
        Expr type = many ? r.stringsType : r.stringType;
        if (type == null)
        {
            Static st = new Static();
            st.xpath = new XPath31.Settings();
            st.xpath.namespaces = new String[][] { { "xs", "http://www.w3.org/2001/XMLSchema" } };
            type = Xslt30Module.expr(r.c, null, st, many ? "xs:string*" : "xs:string?", true);
            if (many) r.stringsType = type;
            else r.stringType = type;
        }
        try
        {
            return XPath31Host.convert(r.ctx, v, type, what);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e);
        }
    }

    // xml_xslt30_analyze_string
    static void analyzeString(Run r, Instr i, Out o)
    {
        String s = Xslt30Tree.join(r, strings(r, Xslt30Run.eval(r, Xslt30Compile.attr(i, "select").expr), false, "value of select"), "");
        r.c.at = i;
        String pattern = Xslt30Run.avt(r, i, "regex", ""), flags = Xslt30Run.avt(r, i, "flags", "");
        XPath31Regex re;
        try
        {
            re = XPath31Host.regex(r.ctx, pattern, flags);
        }
        catch (XPath31Error e)
        {
            String code = e.code.equals("FORX0002") ? "XTDE1140" : e.code.equals("FORX0001") ? "XTDE1145" : null;
            throw Xslt30Run.rethrow(r, code != null ? new XPath31Error(code, e.text, e.info) : e);
        }

        // All parts first, for last(). Those that match have the strings of their groups, the others null.
        Seq parts = new Seq();
        List<Seq> groups = new ArrayList<>();
        int len = s.length(), pos = 0, rest = 0;
        for (;;)
        {
            int[] found;
            try
            {
                found = XPath31Host.regexSearch(re, s, pos);
            }
            catch (XPath31Error e)
            {
                throw Xslt30Run.fail(r, "XPDY0130", "the regular expression \"" + XPath31.cutBytes(pattern, 200) + "\" takes too many steps");
            }
            if (found == null) break;
            int from = found[0], to = found[1];
            if (from > rest)
            {
                XPath31Host.addString(parts, s.substring(rest, from));
                groups.add(null);
            }
            Seq captured = new Seq();
            for (int k = 0; k < found.length; k += 2) XPath31Host.addString(captured, found[k] < 0 ? "" : s.substring(found[k], found[k + 1]));
            XPath31Host.addString(parts, s.substring(from, to));
            groups.add(captured);
            rest = pos = to;
            if (to > from) continue;
            // After an empty match the next character does not match.
            if (to == len) break;
            pos += Character.charCount(s.codePointAt(pos));
        }
        if (rest < len)
        {
            XPath31Host.addString(parts, s.substring(rest));
            groups.add(null);
        }

        Instr matching = null, other = null;
        for (Instr k = i.first; k != null; k = k.next)
        {
            if (k.op == Xslt30Tables.MATCHING_SUBSTRING) matching = k;
            if (k.op == Xslt30Tables.NON_MATCHING_SUBSTRING) other = k;
        }
        State before = r.save();
        r.d.rule = null;
        for (int k = 0; k < parts.n(); k++)
        {
            Instr run = groups.get(k) != null ? matching : other;
            if (run == null) continue;
            r.d.focus = Xslt30Run.focus(parts, k, parts.n());
            r.d.captured = groups.get(k);
            Xslt30Run.sequence(r, run.first, o);
        }
        r.d = before;
    }

    // Keys ///////////////////////////////////////////////////////////////////////////////////

    /** The nodes of a document by the values of a key (Xslt30KeyIndex). It is made when the key is used
        for the first time, and lives as long as the transform. */
    static final class KeyIndex
    {
        Name name;
        Package pkg;               // Keys are private to their package.
        XmlNode document;
        boolean building, composite;
        KeyTable table;
        /** By the number of the value in the table, the nodes in document order. */
        final List<List<XmlNode>> values = new ArrayList<>();
        KeyIndex next;

        // x30_index_add
        void add(int number, XmlNode node)
        {
            while (number >= values.size()) values.add(new ArrayList<>(1));
            List<XmlNode> v = values.get(number);
            if (v.isEmpty() || v.get(v.size() - 1) != node) v.add(node);
        }
    }

    /** NaN is not equal to NaN in a key that is not composite. */
    // x30_is_nan
    private static boolean isNan(Seq v, int i)
    {
        String type = XPath31Host.type(v, i);
        return (type.equals("xs:double") || type.equals("xs:float")) && XPath31Host.string(v, i).equals("NaN");
    }

    /** Add the node to the index for the xsl:key elements that match it. */
    // x30_index_node
    private static void indexNode(Run r, KeyIndex x, XmlNode node)
    {
        for (Component k = r.s.first; k != null; k = k.next)
        {
            if (k.kind != Xslt30.C_KEY || k.pkg != x.pkg || !k.name.equals(x.name)) continue;
            Expr pattern = Xslt30Compile.attr(k.decl, "match").expr;
            if (XPath31Pattern.excludes(pattern, node)) continue;
            r.d.focus = nodeFocus(node);
            if (!Xslt30Run.matches(r, pattern, 0, XPath31Pattern.size(pattern), k.decl)) continue;
            int depth = r.d.depth;
            r.c.at = k.decl;
            Xslt30Run.newFrame(r, k);
            Attr use = Xslt30Compile.attr(k.decl, "use");
            Seq v = keyValue(r, use != null ? Xslt30Run.eval(r, use.expr) : Xslt30Run.content(r, k.decl));
            int n = v.n();
            if (x.composite) x.add(findKey(r, x.table, v, 0, n, true), node);
            else
            {
                for (int i = 0; i < n; i++) if (!isNan(v, i)) x.add(findKey(r, x.table, v, i, 1, true), node);
            }
            r.d.depth = depth;
        }
    }

    /** The node as the only context item. */
    static Focus nodeFocus(XmlNode node)
    {
        Seq one = new Seq();
        XPath31Host.addNode(one, node);
        return Xslt30Run.focus(one, 0, 1);
    }

    /** The package of the instruction that calls a function. */
    static Package callingPackage(Run r)
    {
        return r.c.staticSt != null && r.c.staticSt.pkg != null ? r.c.staticSt.pkg : r.s.top;
    }

    // x30_index
    private static KeyIndex index(Run r, Name name, XmlNode document)
    {
        Package pkg = callingPackage(r);
        for (KeyIndex x = r.indexes; x != null; x = x.next)
        {
            if (x.document != document || x.pkg != pkg || !x.name.equals(name)) continue;
            if (x.building) throw Xslt30Run.fail(r, "XTDE0640", "the key " + name.local() + " needs its own value");
            return x;
        }
        Component k = r.s.first;
        while (k != null && (k.kind != Xslt30.C_KEY || k.pkg != pkg || !k.name.equals(name))) k = k.next;
        if (k == null) throw Xslt30Run.fail(r, "XTDE1260", "there is no key " + name.local());

        KeyIndex x = new KeyIndex();
        x.name = k.name;
        x.pkg = pkg;
        x.document = document;
        x.building = true;
        x.composite = isYes(k.decl, "composite");
        x.table = newKeys(r, Xslt30Run.collation(r, k.decl, "XTDE1035"));
        x.next = r.indexes;
        r.indexes = x;

        State before = r.save();
        Focus current = r.current;
        Instr at = r.c.at;
        r.d.rule = null;
        r.d.tunnel = null;
        r.d.noOutputUri = true;
        Xslt30Run.noGroup(r);
        for (XmlNode n = document; n != null;)
        {
            indexNode(r, x, n);
            boolean isElement = XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT;
            if (isElement) for (XmlAttr a : XmlDomApi.nodeAttrs(n)) indexNode(r, x, a);
            XmlNode next = isElement || n == document ? XmlDomApi.nodeFirstChild(n) : null;
            while (next == null && n != null && n != document)
            {
                next = XmlDomApi.nodeNext(n);
                if (next == null) n = XmlDomApi.nodeParent(n);
            }
            n = next;
        }
        r.d = before;
        r.current = current;
        r.c.at = at;
        x.building = false;
        return x;
    }

    /** The name in the string argument of a function, else the error code. */
    // xml_xslt30_called_name
    static Name calledName(Run r, Seq v, String code)
    {
        String s = Xslt30Run.string(r, v, 0);
        // The calls in a row mostly have the same name.
        if (r.nameText == null || r.nameSt != r.c.staticSt || !r.nameText.equals(s))
        {
            r.nameText = null;
            try
            {
                r.name = Xslt30Module.runtimeName(r.c, s, null, code);
            }
            catch (XPath31Error e)
            {
                throw Xslt30Run.rethrow(r, e);
            }
            r.nameText = s;
            r.nameSt = r.c.staticSt;
        }
        return r.name;
    }

    /** The nodes of fn:key below top, or in the whole document of the node when hasTop is false. */
    // xml_xslt30_key
    static Seq key(Run r, Seq name, Seq value, XmlNode node, boolean hasTop)
    {
        Name key = calledName(r, name, "XTDE1260");
        XmlNode document = node;
        while (document != null && XmlDomApi.nodeParent(document) != null) document = XmlDomApi.nodeParent(document);
        if (document == null || XmlDomApi.nodeKind(document) != XmlDomApi.DOCUMENT) throw Xslt30Run.fail(r, "XTDE1270", "key() needs a node in a document");
        XmlNode top = hasTop && node != document ? node : null;

        KeyIndex x = index(r, key, document);
        Seq v = keyValue(r, value);
        int n = x.composite ? 1 : v.n(), found = 0;
        Seq out = new Seq();
        for (int i = 0; i < n; i++)
        {
            if (!x.composite && isNan(v, i)) continue;
            int number = findKey(r, x.table, v, i, x.composite ? v.n() : 1, false);
            if (number < 0) continue;
            found++;
            for (XmlNode one : x.values.get(number))
            {
                XmlNode up = top != null ? one : null;
                while (up != null && up != top) up = XmlDomApi.nodeParent(up);
                if (top == null || up != null) XPath31Host.addNode(out, one);
            }
        }
        return found < 2 ? out : XPath31Host.inOrder(out);
    }
}
