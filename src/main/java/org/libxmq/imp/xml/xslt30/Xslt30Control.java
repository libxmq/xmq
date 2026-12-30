/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlUri;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xslt30.Xslt30.Arg;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Result;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.State;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;

/**
 * The instructions that decide what runs and what is kept, a port of xml_xslt30_control.c: xsl:iterate
 * (XSLT 3.0 section 8.2), xsl:try (8.3), xsl:where-populated, xsl:on-empty and xsl:on-non-empty (8.4),
 * xsl:map (21.3), xsl:source-document (18.1) and xsl:evaluate (10.4).
 */
final class Xslt30Control
{
    // X30_ERROR_NS
    private static final String ERROR_NS = "http://www.w3.org/2005/xqt-errors";

    private Xslt30Control()
    {
    }

    // Iterate ////////////////////////////////////////////////////////////////////////////////

    /** What xsl:break and xsl:next-iteration tell the xsl:iterate around them (Xslt30Iteration). They are
        last in its content, so nothing else runs after them. */
    static final class Iteration
    {
        Arg next;                  // The new values of the parameters.
        boolean isBroken;
    }

    /** The result of the attribute select or the content. */
    // x30_add_result
    private static void addResult(Run r, Instr i, Out o)
    {
        Attr select = Xslt30Compile.attr(i, "select");
        if (select != null) Xslt30Tree.addValue(r, o, Xslt30Run.eval(r, select.expr));
        else Xslt30Run.sequence(r, i.first, o);
    }

    // xml_xslt30_break
    static void breakLoop(Run r, Instr i, Out o)
    {
        addResult(r, i, o);
        r.d.iteration.isBroken = true;
    }

    // xml_xslt30_next_iteration
    static void nextIteration(Run r, Instr i)
    {
        r.d.iteration.next = Xslt30Run.args(r, i, new Arg[1]);
    }

    /** Give the parameters their new values. */
    // x30_next_params
    private static void nextParams(Run r, Instr i, Arg args)
    {
        for (Instr p = i.first; p != null && args != null; p = p.next)
        {
            if (p.op != Xslt30Tables.PARAM) continue;
            Arg a = args;
            while (a != null && !a.name().equals(p.name)) a = a.next();
            if (a == null) continue;
            r.c.at = p;
            r.d.slots[p.slot] = Xslt30Run.convert(r, a.value(), Xslt30Compile.attr(p, "as"),
                                                  "value of the parameter " + XPath31.cutBytes(p.name.local(), 150), "XTTE0590");
        }
    }

    // xml_xslt30_iterate
    static void iterate(Run r, Instr i, Out o)
    {
        State before = r.save();
        Seq v = Xslt30Run.eval(r, Xslt30Compile.attr(i, "select").expr);
        Xslt30Run.bindParams(r, i, null);
        Iteration state = new Iteration();
        r.d.iteration = state;
        r.d.rule = null;
        int n = v.n();
        for (int k = 0; k < n && !state.isBroken; k++)
        {
            r.d.focus = Xslt30Run.focus(v, k, n);
            state.next = null;
            Xslt30Run.sequence(r, i.first, o);
            nextParams(r, i, state.next);
        }
        Instr completion = i.first;
        while (completion != null && completion.op != Xslt30Tables.ON_COMPLETION) completion = completion.next;
        if (completion != null && !state.isBroken)
        {
            r.d.focus = null;
            r.c.at = completion;
            addResult(r, completion, o);
        }
        r.d = before;
    }

    // Try ////////////////////////////////////////////////////////////////////////////////////

    /** The first xsl:catch for the code of the error, or null. */
    // x30_find_catch
    private static Instr findCatch(Instr i, String uri, String local)
    {
        if (uri == null) uri = "";
        for (Instr k = i.first; k != null; k = k.next)
        {
            if (k.op != Xslt30Tables.CATCH) continue;
            Attr a = Xslt30Compile.attr(k, "errors");
            if (a == null) return k;
            for (int n = 0; a.names != null && n < a.names.length; n++)
            {
                String u = a.names[n].uri() != null ? a.names[n].uri() : "", l = a.names[n].local();
                if ((u.equals("*") || u.equals(uri)) && (l.equals("*") || l.equals(local))) return k;
            }
        }
        return null;
    }

    /** Give $err:code and the other variables of the xsl:catch their values. */
    // x30_bind_error
    private static void bindError(Run r, Instr i, Xslt30Error e)
    {
        XPath31Error.Info info = e.info;
        Seq[] v = new Seq[6];
        for (int k = 0; k < 6; k++) v[k] = r.d.slots[i.slot + k] = new Seq();
        if (info != null) XPath31Host.addQName(v[0], info.uri, info.prefix, info.local);
        else XPath31Host.addQName(v[0], ERROR_NS, "err", e.code);
        String description = info != null ? info.description : e.text;
        if (description != null) XPath31Host.addString(v[1], description);
        if (info != null && info.value != null) r.d.slots[i.slot + 2] = info.value;
        if (!e.uri.isEmpty()) XPath31Host.addString(v[3], e.uri);
        if (e.line > 0) XPath31Host.addInteger(v[4], e.line);
    }

    /** Whether the error is one that xsl:try can catch. */
    // x30_is_caught
    private static boolean isCaught(Xslt30Error e)
    {
        return !e.notImplemented && !e.isGlobal && !e.code.equals("XTDE0000");
    }

    // xml_xslt30_try
    static void tryCatch(Run r, Instr i, Out o)
    {
        // The result is added to the content when there has been no error, so nothing is undone.
        Out all = new Out(null, new Seq());
        all.isFinal = o.isFinal;
        Result results = r.results;
        Xslt30Run.Saved saved = new Xslt30Run.Saved(r);
        Instr c;
        try
        {
            addResult(r, i, all);
            saved.restore();
            c = null;
        }
        catch (Xslt30Error e)
        {
            saved.restore();
            r.results = results;
            c = isCaught(e) ? findCatch(i, e.info != null ? e.info.uri : ERROR_NS, e.info != null ? e.info.local : e.code) : null;
            if (c == null) throw e;
            bindError(r, c, e);
        }
        if (c == null)
        {
            Xslt30Tree.addValue(r, o, all.seq);
            return;
        }
        r.c.at = c;
        addResult(r, c, o);
    }

    // Content that depends on what there is //////////////////////////////////////////////////

    /** Whether item i is vacuous, or for xsl:where-populated deemed to be empty, when also an element
        without children, an empty map and any node without text are. */
    // x30_is_empty_item
    private static boolean isEmptyItem(Run r, Seq v, int i, boolean populated)
    {
        XmlNode n = XPath31Host.node(v, i);
        if (n != null)
        {
            int k = XmlDomApi.nodeKind(n);
            if (k == XmlDomApi.DOCUMENT || k == XmlDomApi.ELEMENT) return (populated || k == XmlDomApi.DOCUMENT) && XmlDomApi.nodeFirstChild(n) == null;
            if (!populated && !Xslt30Module.isText(n)) return false;
        }
        else
        {
            String type = XPath31Host.type(v, i);
            if (type.equals("map(*)")) return populated && XPath31Host.mapSize(v, i) == 0;
            if (type.equals("function(*)")) return false;
            if (type.equals("array(*)"))
            {
                Seq flat = XPath31Host.flatten(Xslt30Run.single(XPath31Host.item(v, i)));
                int k = 0;
                while (k < flat.n() && isEmptyItem(r, flat, k, populated)) k++;
                return k == flat.n();
            }
        }
        return Xslt30Run.string(r, v, i).isEmpty();
    }

    // xml_xslt30_where_populated
    static void wherePopulated(Run r, Instr i, Out o)
    {
        Out all = new Out(null, new Seq());
        all.isFinal = o.isFinal;
        Xslt30Run.sequence(r, i.first, all);
        for (int k = 0; k < all.seq.n(); k++) if (!isEmptyItem(r, all.seq, k, true)) Xslt30Tree.addItem(r, o, all.seq, k);
    }

    /** Run instructions with an xsl:on-empty or xsl:on-non-empty among them. */
    // xml_xslt30_conditional
    static void conditional(Run r, Instr first, Out o)
    {
        // The results before there is an item that is not vacuous, then they go into the content.
        Out vacuous = new Out(null, new Seq());
        Instr onEmpty = null;
        boolean isPopulated = false;
        for (Instr i = first; i != null; i = i.next)
        {
            if (i.op == Xslt30Tables.ON_EMPTY) onEmpty = i;
            else if (isPopulated) Xslt30Run.instruction(r, i, o);
            else if (i.op != Xslt30Tables.ON_NON_EMPTY)
            {
                Out one = new Out(null, new Seq());
                one.isFinal = o.isFinal;
                Xslt30Run.instruction(r, i, one);
                int k = 0, n = one.seq.n();
                while (k < n && isEmptyItem(r, one.seq, k, false)) k++;
                if (k == n)
                {
                    Xslt30Tree.addValue(r, vacuous, one.seq);
                    continue;
                }
                isPopulated = true;
                Xslt30Tree.addValue(r, o, vacuous.seq);
                for (Instr w = first; w != i; w = w.next) if (w.op == Xslt30Tables.ON_NON_EMPTY) Xslt30Run.instruction(r, w, o);
                Xslt30Tree.addValue(r, o, one.seq);
            }
        }
        if (isPopulated) return;
        if (onEmpty != null) Xslt30Run.instruction(r, onEmpty, o);
        else Xslt30Tree.addValue(r, o, vacuous.seq);
    }

    // Maps ///////////////////////////////////////////////////////////////////////////////////

    // xml_xslt30_map
    static void map(Run r, Instr i, Out o)
    {
        Seq maps = Xslt30Run.content(r, i);
        r.c.at = i;
        for (int k = 0; k < maps.n(); k++)
        {
            if (XPath31Host.mapSize(maps, k) < 0) throw Xslt30Run.fail(r, "XTTE3375", "the content of xsl:map has an item that is not a map but " + XPath31Host.type(maps, k));
        }
        Seq v;
        try
        {
            v = XPath31Host.mapJoin(r.ctx, maps);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e.code.equals("FOJS0003") ? new XPath31Error("XTDE3365", e.text, e.info) : e);
        }
        Xslt30Tree.addValue(r, o, v);
    }

    // xml_xslt30_map_entry
    static void mapEntry(Run r, Instr i, Out o)
    {
        Seq key = Xslt30Group.keyValue(r, Xslt30Run.eval(r, Xslt30Compile.attr(i, "key").expr));
        Seq value = Xslt30Run.selectOrContent(r, i), v;
        r.c.at = i;
        try
        {
            v = XPath31Host.mapEntry(r.ctx, key, value);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e);
        }
        Xslt30Tree.addValue(r, o, v);
    }

    // Documents //////////////////////////////////////////////////////////////////////////////

    /** A document that was read, and the copy of it that has the accumulators of an instruction (Xslt30Reading). */
    record Reading(XmlNode original, Attr use, XmlNode document, Reading next)
    {
    }

    /** The document of an xsl:source-document or xsl:merge-source, with the accumulators that it uses. */
    // xml_xslt30_read_source
    static XmlNode readSource(Run r, Instr i, String uri)
    {
        XmlNode doc;
        try
        {
            doc = XPath31Host.document(r.ctx, uri, i.st.xpath.baseUri);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e);
        }
        if (!r.hasAccumulators) return doc;
        // fn:doc gives the same document, and there all accumulators can be used.
        Attr use = Xslt30Compile.attr(i, "use-accumulators");
        if (use == null) use = Xslt30.NO_ACCUMULATORS;
        for (Reading d = r.readings; d != null; d = d.next) if (d.original == doc && d.use == use) return d.document;
        r.readings = new Reading(doc, use, Xslt30Run.copyDocument(r, doc), r.readings);
        r.applicable.put(r.readings.document, use);
        return r.readings.document;
    }

    // xml_xslt30_source_document
    static void sourceDocument(Run r, Instr i, Out o)
    {
        State before = r.save();
        r.d.focus = Xslt30Group.nodeFocus(readSource(r, i, Xslt30Run.avtWord(r, i, "href", "")));
        r.d.rule = null;
        Xslt30Run.sequence(r, i.first, o);
        r.d = before;
    }

    // Evaluate ///////////////////////////////////////////////////////////////////////////////

    /** The parameters of an evaluation, the target expression sees them as its only variables
        (X30EvaluateNames). fn:function-lookup uses the names while the expression is evaluated. */
    private static final class EvaluateNames implements XPath31.Names
    {
        private final Package pkg;
        private final List<Name> names;
        private boolean compiling = true;

        EvaluateNames(Package pkg, List<Name> names)
        {
            this.pkg = pkg;
            this.names = names;
        }

        // x30_evaluate_variable
        @Override
        public int findVariable(String uri, String local)
        {
            // A slot of the frame that the evaluation gets.
            int k = names.indexOf(new Name(uri, local));
            return k < 0 ? -1 : k << 1;
        }

        // x30_evaluate_function
        @Override
        public XPath31.HostFunction findFunction(String uri, String local, int arity)
        {
            return Xslt30Module.evaluateFunction(pkg, uri, local, arity, compiling);
        }
    }

    /** Add the text to the key. */
    // x30_key_add
    private static void addKey(StringBuilder key, String text)
    {
        if (text != null) key.append(text);
        key.append('\1');
    }

    /** The namespaces in scope of the node of the attribute namespace-context, the default one sets the
        default element namespace. */
    // x30_node_namespaces
    private static void nodeNamespaces(XmlNode node, XPath31.Settings settings)
    {
        List<String[]> all = new ArrayList<>();
        settings.defaultElementNamespace = null;
        boolean seenDefault = false;
        XmlNode e = node;
        while (e != null && XmlDomApi.nodeKind(e) != XmlDomApi.ELEMENT) e = XmlDomApi.nodeParent(e);
        for (; e != null && XmlDomApi.nodeKind(e) == XmlDomApi.ELEMENT; e = XmlDomApi.nodeParent(e))
        {
            for (XmlNs ns : XmlDomApi.nodeNsDecls(e))
            {
                String prefix = ns.prefix(), uri = ns.uri();
                if (prefix == null)
                {
                    if (!seenDefault) settings.defaultElementNamespace = uri != null && !uri.isEmpty() ? uri : null;
                    seenDefault = true;
                    continue;
                }
                if (uri != null && !uri.isEmpty() && all.stream().noneMatch(a -> a[0].equals(prefix))) all.add(new String[] { prefix, uri });
            }
        }
        settings.namespaces = all.toArray(new String[0][]);
    }

    /** The parameters of the attribute with-params, a map with xs:QName keys, and of the children
        xsl:with-param. A name in both has the value in the map, as in the W3C suite. */
    // x30_evaluate_params
    private static void evaluateParams(Run r, Instr i, List<Name> names, List<Seq> values)
    {
        Attr with = Xslt30Compile.attr(i, "with-params");
        Seq map = with != null ? Xslt30Run.eval(r, with.expr) : null;
        if (map != null && (map.n() != 1 || XPath31Host.mapSize(map, 0) < 0)) throw Xslt30Run.fail(r, "XTTE3165", "the value of with-params is not a map");
        int inMap = map != null ? XPath31Host.mapSize(map, 0) : 0;
        Arg args = Xslt30Run.args(r, i, new Arg[1]);
        for (int k = 0; k < inMap; k++)
        {
            Seq[] entry = XPath31Host.mapEntry(map, 0, k);
            String[] q = entry[0].n() == 1 ? XPath31Host.qname(entry[0], 0) : null;
            if (q == null) throw Xslt30Run.fail(r, "XTTE3165", "a key of the map of with-params is not an xs:QName");
            names.add(new Name(q[0] != null && !q[0].isEmpty() ? q[0] : null, q[1]));
            values.add(entry[1]);
        }
        for (Arg a = args; a != null; a = a.next())
        {
            if (names.contains(a.name())) continue;
            names.add(a.name());
            values.add(a.value());
        }
    }

    // xml_xslt30_evaluate
    static void evaluate(Run r, Instr i, Out o)
    {
        Static st = i.st;
        String text = Xslt30Tree.join(r, Xslt30Run.eval(r, Xslt30Compile.attr(i, "xpath").expr), "");
        // The attribute schema-aware must be a boolean, there are no schema types to import.
        Xslt30Run.avtBool(r, i, "schema-aware", false);

        XPath31.Settings settings = st.xpath.copy();
        settings.decimalFormats = st.pkg != null ? st.pkg.formats : new ArrayList<>();
        String base = Xslt30Run.avt(r, i, "base-uri", null);
        if (base != null)
        {
            int[] error = new int[1];
            settings.baseUri = XmlUri.buildSafe(base, st.xpath.baseUri, error);
            if (error[0] != 0 || settings.baseUri == null) throw Xslt30Run.fail(r, "XTDE3160", "the base-uri \"" + XPath31.cutBytes(base, 200) + "\" is not a URI");
        }
        Attr nsc = Xslt30Compile.attr(i, "namespace-context");
        if (nsc != null)
        {
            Seq v = Xslt30Run.eval(r, nsc.expr);
            XmlNode node = v.n() == 1 ? XPath31Host.node(v, 0) : null;
            if (node == null) throw Xslt30Run.fail(r, "XTTE3170", "the namespace-context is not a single node");
            nodeNamespaces(node, settings);
        }

        // The context item: absent, or one item.
        Focus focus = null;
        Attr ci = Xslt30Compile.attr(i, "context-item");
        if (ci != null)
        {
            Seq v = Xslt30Run.eval(r, ci.expr);
            if (v.n() > 1) throw Xslt30Run.fail(r, "XTTE3210", "the context-item is a sequence of " + v.n() + " items");
            if (v.n() == 1) focus = Xslt30Run.focus(v, 0, 1);
        }

        List<Name> names = new ArrayList<>();
        List<Seq> values = new ArrayList<>();
        evaluateParams(r, i, names, values);

        // The same text with the same static context is compiled once.
        StringBuilder key = new StringBuilder();
        addKey(key, text);
        addKey(key, settings.baseUri);
        addKey(key, settings.defaultElementNamespace);
        for (int k = 0; nsc != null && k < settings.namespaces.length; k++)
        {
            addKey(key, settings.namespaces[k][0]);
            addKey(key, settings.namespaces[k][1]);
        }
        for (Name name : names)
        {
            addKey(key, name.uri());
            addKey(key, name.local());
        }
        Map<String, Expr> evaluated = r.evaluated.computeIfAbsent(i, k -> new HashMap<>());
        Expr expr = evaluated.get(key.toString());
        if (expr == null)
        {
            EvaluateNames en = new EvaluateNames(st.pkg, names);
            settings.names = en;
            try
            {
                expr = XPath31.compile(text, settings);
            }
            catch (XPath31Error e)
            {
                // An undeclared variable keeps its code, as in the W3C suite, the other static errors
                // are XTDE3160.
                String code = e.notImplemented ? "" : e.code.equals("XPST0008") ? "XPST0008" : "XTDE3160";
                throw Xslt30Run.fail(r, code, e.text + " in the target expression \"" + XPath31.cutBytes(text, 200) + "\" of xsl:evaluate");
            }
            en.compiling = false;
            evaluated.put(key.toString(), expr);
        }

        // The parameters are the slots of a new frame, and the target expression has its own focus.
        State before = r.save();
        r.d.slots = values.toArray(new Seq[0]);
        r.d.focus = focus;
        Seq v = Xslt30Run.eval(r, expr);
        r.d = before;
        r.c.at = i;
        Xslt30Tree.addValue(r, o, Xslt30Run.convert(r, v, Xslt30Compile.attr(i, "as"), "result of xsl:evaluate", "XTTE0780"));
    }
}
