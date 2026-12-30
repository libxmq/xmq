/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Pattern;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;

/**
 * Accumulators (XSLT 3.0 section 18.2), a port of xml_xslt30_accumulator.c. The first time that an
 * accumulator is used for a tree, its rules run for all nodes of the tree and the value before and after
 * every node is kept. The tables of nodes of C are identity maps.
 */
final class Xslt30Accumulator
{
    private Xslt30Accumulator()
    {
    }

    /** The values of an accumulator for the nodes of a tree (Xslt30Accumulation). */
    private static final class Accumulation
    {
        final Component accumulator;
        final Seq[] before, after;          // By the number of the node, null when not known.
        Xslt30Error error;                  // What stopped the rules, the nodes after it have no values.
        final Accumulation next;

        Accumulation(Component accumulator, int numNodes, Accumulation next)
        {
            this.accumulator = accumulator;
            before = new Seq[numNodes];
            after = new Seq[numNodes];
            this.next = next;
        }
    }

    // Xslt30AccumulatorTree
    static final class Tree
    {
        final XmlNode root;
        final Map<XmlNode, Integer> numbers = new IdentityHashMap<>();   // The number of a node, in document order.
        private Accumulation first;

        Tree(XmlNode root)
        {
            this.root = root;
        }
    }

    // x30_child
    private static XmlNode child(XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        return k == XmlDomApi.ELEMENT || k == XmlDomApi.DOCUMENT ? XmlDomApi.nodeFirstChild(n) : null;
    }

    // x30_tree
    private static Tree tree(Run r, XmlNode root)
    {
        Tree t = r.trees.get(root);
        if (t != null) return t;
        t = new Tree(root);
        for (XmlNode n = root; n != null;)
        {
            t.numbers.put(n, t.numbers.size());
            XmlNode next = child(n);
            while (next == null && n != root)
            {
                next = XmlDomApi.nodeNext(n);
                if (next == null) n = XmlDomApi.nodeParent(n);
            }
            n = next;
        }
        r.trees.put(root, t);
        return t;
    }

    /** The value of the expression or the content for the node. The rule is null for the initial value. */
    // x30_accumulate
    private static Seq accumulate(Run r, Accumulation a, Instr rule, Seq value)
    {
        Instr decl = a.accumulator.decl;
        int depth = r.d.depth;
        r.c.at = rule != null ? rule : decl;
        Xslt30Run.newFrame(r, a.accumulator);
        if (rule != null) r.d.slots[rule.slot] = value;
        Seq v = rule != null ? Xslt30Run.selectOrContent(r, rule) : Xslt30Run.eval(r, Xslt30Compile.attr(decl, "initial-value").expr);
        r.c.at = rule != null ? rule : decl;
        v = Xslt30Run.convert(r, v, Xslt30Compile.attr(decl, "as"), "value of the accumulator", "XPTY0004");
        r.d.depth = depth;
        return v;
    }

    /** The value after the visit of the node. The last of the rules that match gives it. */
    // x30_visit
    private static Seq visit(Run r, Accumulation a, List<Instr> rules, XmlNode node, boolean end, Seq value)
    {
        for (int i = rules.size() - 1; i >= 0; i--)
        {
            Instr rule = rules.get(i);
            Attr phase = Xslt30Compile.attr(rule, "phase");
            Expr pattern = Xslt30Compile.attr(rule, "match").expr;
            if ((phase != null && phase.word == 1) != end || XPath31Pattern.excludes(pattern, node)) continue;
            r.d.focus = Xslt30Group.nodeFocus(node);
            if (Xslt30Run.matches(r, pattern, 0, XPath31Pattern.size(pattern), rule)) return accumulate(r, a, rule, value);
        }
        return value;
    }

    // x30_visit_all
    private static void visitAll(Run r, Tree t, Accumulation a)
    {
        List<Instr> rules = new ArrayList<>();
        for (Instr k = a.accumulator.decl.first; k != null; k = k.next) if (k.op == Xslt30Tables.ACCUMULATOR_RULE) rules.add(k);

        r.d.focus = Xslt30Group.nodeFocus(t.root);
        Seq value = accumulate(r, a, null, null);
        for (XmlNode n = t.root; n != null;)
        {
            value = visit(r, a, rules, n, false, value);
            a.before[t.numbers.get(n)] = value;
            XmlNode next = child(n);
            while (next == null)
            {
                value = visit(r, a, rules, n, true, value);
                a.after[t.numbers.get(n)] = value;
                if (n == t.root) break;
                next = XmlDomApi.nodeNext(n);
                if (next == null) n = XmlDomApi.nodeParent(n);
            }
            n = next;
        }
    }

    // x30_accumulation
    private static Accumulation accumulation(Run r, Tree t, Component accumulator)
    {
        for (Accumulation a = t.first; a != null; a = a.next) if (a.accumulator == accumulator) return a;
        Accumulation a = new Accumulation(accumulator, t.numbers.size(), t.first);
        t.first = a;
        Xslt30Run.Saved saved = new Xslt30Run.Saved(r);
        try
        {
            r.d.rule = null;
            r.d.tunnel = null;
            r.d.iteration = null;
            r.d.noOutputUri = true;
            Xslt30Run.noGroup(r);
            visitAll(r, t, a);
        }
        catch (Xslt30Error e)
        {
            a.error = e.copy();
        }
        saved.restore();
        return a;
    }

    // x30_is_applicable
    private static boolean isApplicable(Attr use, Name name)
    {
        if (use.names == null) return false;
        for (Name n : use.names) if (n.local().equals("#all") || n.equals(name)) return true;
        return false;
    }

    /** accumulator-before and accumulator-after for the context item, null for none. */
    // xml_xslt30_accumulator
    static Seq accumulator(Run r, Seq name, boolean after, Focus context)
    {
        String function = after ? "accumulator-after" : "accumulator-before";
        Name which = Xslt30Group.calledName(r, name, "XTDE3340");
        Package pkg = Xslt30Group.callingPackage(r);
        Component k = r.s.first;
        while (k != null && (k.kind != Xslt30.C_ACCUMULATOR || k.overridden || k.pkg != pkg || !k.name.equals(which))) k = k.next;
        if (k == null) throw Xslt30Run.fail(r, "XTDE3340", "there is no accumulator " + which.local());
        if (context == null) throw Xslt30Run.fail(r, "XTDE3350", function + "() is called without a context item");
        XmlNode node = XPath31Host.node(context.item);
        int kind = node != null ? XmlDomApi.nodeKind(node) : XmlDomApi.ATTRIBUTE;
        if (kind == XmlDomApi.ATTRIBUTE || kind == XmlDomApi.NAMESPACE)
        {
            throw Xslt30Run.fail(r, "XTTE3360", "the context item of " + function + "() is not a node that has accumulators");
        }
        for (XmlNode from = r.copied.get(node); from != null; from = r.copied.get(node)) node = from;
        XmlNode root = node;
        while (XmlDomApi.nodeParent(root) != null) root = XmlDomApi.nodeParent(root);
        Attr use = r.applicable.get(root);
        if (use != null && !isApplicable(use, which)) throw Xslt30Run.fail(r, "XTDE3362", "the accumulator " + which.local() + " is not used for the document");

        Tree t = tree(r, root);
        Accumulation a = accumulation(r, t, k);
        int number = t.numbers.get(node);
        Seq v = after ? a.after[number] : a.before[number];
        // One that depends on itself has no values, also not for the nodes before it is seen.
        boolean circular = a.error != null && a.error.code.equals("XTDE3400");
        if (v != null && !circular) return v;
        if (a.error == null) throw Xslt30Run.fail(r, "XTDE3400", "the accumulator " + which.local() + " needs its own value");
        throw a.error.copy();
    }
}
