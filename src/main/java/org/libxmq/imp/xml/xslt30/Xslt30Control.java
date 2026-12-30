/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xslt30.Xslt30.Arg;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Result;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.State;

/**
 * The instructions that decide what runs and what is kept, a port of xml_xslt30_control.c: xsl:iterate
 * (XSLT 3.0 section 8.2), xsl:try (8.3), xsl:where-populated, xsl:on-empty and xsl:on-non-empty (8.4),
 * xsl:map (21.3) and xsl:source-document (18.1).
 *
 * <p>xsl:evaluate (10.4) is not ported yet.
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
}
