/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.List;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlUri;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Item;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Decimal;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Pattern;
import org.libxmq.imp.xml.xslt30.Xslt30.Arg;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Building;
import org.libxmq.imp.xml.xslt30.Xslt30.Call;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Merged;
import org.libxmq.imp.xml.xslt30.Xslt30.Mode;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Param;
import org.libxmq.imp.xml.xslt30.Xslt30.Part;
import org.libxmq.imp.xml.xslt30.Xslt30.Rule;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.Start;
import org.libxmq.imp.xml.xslt30.Xslt30.State;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * Running a stylesheet, a port of xml_xslt30_run.c: the templates, the variables, the functions and most
 * of the instructions. The memory scopes of C are left out, the garbage collector does it.
 *
 * <p>C restores the dynamic context where an error is caught, so there is no finally around the
 * instructions here either.
 */
final class Xslt30Run
{
    private Xslt30Run()
    {
    }

    private static final String ERR_NS = "http://www.w3.org/2005/xqt-errors";
    private static final String XMLNS_NS = "http://www.w3.org/2000/xmlns/";
    // The deepest nesting of templates, functions and variables.
    private static final int MAX_CALLS = 2500;

    // Errors /////////////////////////////////////////////////////////////////////////////////

    /** Raise an error at the current instruction. */
    // XSLT30_FAIL
    static Xslt30Error fail(Run r, String code, String message)
    {
        throw Xslt30Module.raise(r.c, null, code, message);
    }

    /** Raise the error of the evaluator. An error from a callback keeps its position. */
    // xml_xslt30_rethrow
    static Xslt30Error rethrow(Run r, XPath31Error e)
    {
        if (e.getCause() instanceof Xslt30Error in) throw in;
        throw Xslt30Module.raiseError(r.c, null, e);
    }

    /** The state when an error is caught (Xslt30Saved). */
    static final class Saved
    {
        private final Run r;
        private final State d;
        private final Focus current;
        private final Instr at;

        // xml_xslt30_save
        Saved(Run r)
        {
            this.r = r;
            d = r.save();
            current = r.current;
            at = r.c.at;
        }

        /** Go back to the state, after an error and without one. */
        // xml_xslt30_restore
        void restore()
        {
            r.d = d;
            r.current = current;
            r.c.at = at;
        }
    }

    // Expressions ////////////////////////////////////////////////////////////////////////////

    /** Evaluate the expression in the current focus. */
    // xml_xslt30_eval
    static Seq eval(Run r, Expr e)
    {
        Focus before = r.current;
        r.current = r.d.focus;
        try
        {
            Seq v = XPath31Host.run(r.ctx, e, r.d.focus);
            r.current = before;
            return v;
        }
        catch (XPath31Error x)
        {
            throw rethrow(r, x);
        }
    }

    // x30_test
    private static boolean test(Run r, Expr e)
    {
        Focus before = r.current;
        r.current = r.d.focus;
        try
        {
            boolean b = XPath31Host.runBoolean(r.ctx, e, r.d.focus);
            r.current = before;
            return b;
        }
        catch (XPath31Error x)
        {
            throw rethrow(r, x);
        }
    }

    /** The string value of item i. */
    static String string(Run r, Seq v, int i)
    {
        try
        {
            return XPath31Host.string(v, i);
        }
        catch (XPath31Error x)
        {
            throw rethrow(r, x);
        }
    }

    static Seq atomize(Run r, Seq v)
    {
        try
        {
            return XPath31Host.atomize(v);
        }
        catch (XPath31Error x)
        {
            throw rethrow(r, x);
        }
    }

    // x30_string
    private static Seq stringValue(String s)
    {
        Seq v = new Seq();
        XPath31Host.addString(v, s);
        return v;
    }

    /** The item as a sequence. */
    static Seq single(Item it)
    {
        Seq v = new Seq();
        XPath31Host.addItem(v, it);
        return v;
    }

    /** Item i of the n items as the focus. */
    static Focus focus(Seq v, int i, int n)
    {
        return new Focus(XPath31Host.item(v, i), i + 1, n);
    }

    /** Convert the value to the type of the attribute as, which can be null. A value that does not match is
        the error code. */
    // xml_xslt30_convert
    static Seq convert(Run r, Seq v, Attr as, String what, String code)
    {
        if (as == null) return v;
        try
        {
            return XPath31Host.convert(r.ctx, v, as.expr, what);
        }
        catch (XPath31Error e)
        {
            // Also an untyped value that is not in the lexical space of the type has the wrong type.
            if (e.code.equals("XPTY0004") || e.code.equals("FORG0001")) e = new XPath31Error(code, e.text, e.info);
            throw rethrow(r, e);
        }
    }

    // x30_parts
    private static String parts(Run r, Part[] parts)
    {
        StringBuilder out = new StringBuilder();
        for (Part p : parts) out.append(p.expr() != null ? Xslt30Tree.join(r, eval(r, p.expr()), " ") : p.text());
        return out.toString();
    }

    /** The string of an attribute that can be a value template, absent when there is no attribute. */
    // xml_xslt30_avt
    static String avt(Run r, Instr i, String name, String absent)
    {
        Attr a = Xslt30Compile.attr(i, name);
        if (a == null) return absent;
        return a.parts != null ? parts(r, a.parts) : a.text;
    }

    /** The same without spaces around it. */
    // xml_xslt30_avt_word
    static String avtWord(Run r, Instr i, String name, String absent)
    {
        String s = avt(r, i, name, absent);
        return s != null ? Xslt30Module.trim(s) : null;
    }

    // xml_xslt30_avt_bool
    static boolean avtBool(Run r, Instr i, String name, boolean absent)
    {
        String s = avtWord(r, i, name, absent ? "yes" : "no");
        int b = Xslt30Module.bool(s);
        if (b < 0) throw fail(r, "XTDE0030", "the value \"" + XPath31.cutBytes(s, 100) + "\" of the attribute " + name + " is not yes or no");
        return b != 0;
    }

    /** The number of the word, absent when there is no attribute. */
    // x30_word
    static int word(Attr attrs, String name, int absent)
    {
        // The attributes of a literal result element have a qname, those of xsl: there do not.
        while (attrs != null && (attrs.qname != null || !attrs.name.equals(name))) attrs = attrs.next;
        return attrs != null ? attrs.word : absent;
    }

    /** The default mode of the package. */
    // x30_default_mode
    private static Mode defaultMode(Run r, Package p)
    {
        return Xslt30Package.bindMode(r.s, p, p.defaultMode);
    }

    // Variables and parameters ///////////////////////////////////////////////////////////////

    // x30_has_content
    private static boolean hasContent(Instr i)
    {
        for (Instr n = i.first; n != null; n = n.next)
        {
            if (n.op != Xslt30Tables.SORT && n.op != Xslt30Tables.FALLBACK && n.op != Xslt30Tables.PARAM) return true;
        }
        return false;
    }

    /** The sequence that the content of the instruction gives. */
    // xml_xslt30_content
    static Seq content(Run r, Instr i)
    {
        Out o = new Out(null, new Seq());
        sequence(r, i.first, o);
        return o.seq;
    }

    /** The value of the attribute select, or the sequence of the content. */
    // xml_xslt30_select_or_content
    static Seq selectOrContent(Run r, Instr i)
    {
        Attr select = Xslt30Compile.attr(i, "select");
        return select != null ? eval(r, select.expr) : content(r, i);
    }

    /** The value of a variable, or the default value of a parameter. */
    // x30_variable_value
    private static Seq variableValue(Run r, Instr i, String code)
    {
        Attr select = Xslt30Compile.attr(i, "select"), as = Xslt30Compile.attr(i, "as");
        Seq v;
        boolean wasTemporary = r.d.isTemporary;
        r.d.isTemporary = true;
        if (select != null) v = eval(r, select.expr);
        else if (as != null) v = content(r, i);
        else if (!hasContent(i)) v = stringValue("");
        else
        {
            // The content makes a document.
            Out o = new Out(null, new Seq());
            Out doc = Xslt30Tree.addDocument(r, o);
            sequence(r, i.first, doc);
            v = o.seq;
        }
        r.c.at = i;
        if (as != null)
        {
            String what = i.op == Xslt30Tables.VARIABLE ? "the variable " : "the parameter ";
            v = convert(r, v, as, "value of " + what + XPath31.cutBytes(i.name.local(), 150), code);
        }
        r.d.isTemporary = wasTemporary;
        return v;
    }

    // x30_allows_nothing
    private static boolean allowsNothing(Run r, Attr as)
    {
        if (as == null) return true;
        try
        {
            XPath31Host.convert(r.ctx, new Seq(), as.expr, "value");
            return true;
        }
        catch (XPath31Error e)
        {
            return false;
        }
    }

    // x30_check_depth
    private static void checkDepth(Run r)
    {
        if (++r.d.depth > MAX_CALLS) throw fail(r, "XPDY0130", "the templates and functions are nested too deep (" + r.d.depth + ")");
    }

    /** Start with the variables of another declaration. */
    // xml_xslt30_new_frame
    static void newFrame(Run r, Component k)
    {
        checkDepth(r);
        r.d.slots = new Seq[k.numSlots + 1];
    }

    // x30_find_arg
    private static Arg findArg(Arg a, Name name)
    {
        while (a != null && !a.name().equals(name)) a = a.next();
        return a;
    }

    /** Evaluate the xsl:with-param children. The tunnel parameters are put in front of those in tunnel[0],
        or for null of those of the state, where the parameters after them see them. */
    // xml_xslt30_args
    static Arg args(Run r, Instr i, Arg[] tunnel)
    {
        Arg args = null;
        for (Instr p = i.first; p != null; p = p.next)
        {
            if (p.op != Xslt30Tables.WITH_PARAM) continue;
            r.c.at = p;
            Seq v = variableValue(r, p, i.op == Xslt30Tables.EVALUATE ? "XTTE0590" : "XTTE0570");
            if (word(p.attrs, "tunnel", 0) != 1) args = new Arg(p.name, v, false, args);
            else if (tunnel != null) tunnel[0] = new Arg(p.name, v, true, tunnel[0]);
            else r.d.tunnel = new Arg(p.name, v, true, r.d.tunnel);
        }
        r.c.at = i;
        return args;
    }

    /** Give the parameters their values from the arguments, or their defaults. */
    // xml_xslt30_bind_params
    static void bindParams(Run r, Instr decl, Arg args)
    {
        for (Instr p = decl.first; p != null; p = p.next)
        {
            if (p.op != Xslt30Tables.PARAM) continue;
            boolean tunnel = word(p.attrs, "tunnel", 0) == 1;
            Arg a = findArg(tunnel ? r.d.tunnel : args, p.name);
            Attr as = Xslt30Compile.attr(p, "as");
            r.c.at = p;
            if (a != null)
            {
                r.d.slots[p.slot] = as == null ? a.value() : convert(r, a.value(), as, "value of the parameter " + XPath31.cutBytes(p.name.local(), 150), "XTTE0590");
                continue;
            }
            boolean hasDefault = Xslt30Compile.attr(p, "select") != null || hasContent(p);
            if (word(p.attrs, "required", 0) == 1 || (!hasDefault && !allowsNothing(r, as)))
            {
                throw fail(r, "XTDE0700", "the template is called without the parameter " + p.name.local());
            }
            r.d.slots[p.slot] = !hasDefault && as != null ? new Seq() : variableValue(r, p, "XTTE0590");
        }
    }

    /** The name of a parameter of the caller. */
    private static Name nameOf(String uri, String local)
    {
        return new Name(uri != null && !uri.isEmpty() ? uri : null, local);
    }

    /** A global variable or parameter, evaluated when it is used for the first time. */
    // x30_global
    private static Seq global(Run r, int index)
    {
        if (r.globals[index] != null) return r.globals[index];
        Component g = r.s.globals.get(index);
        if (g.value != null) return r.globals[index] = g.value;
        if (r.evaluating[index]) throw fail(r, "XTDE0640", "the global variable " + g.name.local() + " needs its own value");
        State before = r.d;
        Instr at = r.c.at;
        r.d = new State();
        r.d.depth = before.depth;
        if (g.pkg == r.s.top) r.d.focus = r.global;
        r.d.mode = defaultMode(r, g.pkg);
        r.d.noOutputUri = true;
        r.c.at = g.decl;
        if (g.visibility == Xslt30.VIS_ABSTRACT) throw fail(r, "XTDE3052", "the variable " + g.name.local() + " is abstract");
        r.evaluating[index] = true;
        newFrame(r, g);
        Seq v = null;
        Instr d = g.decl;
        Attr as = Xslt30Compile.attr(d, "as");
        for (int i = 0; d.op == Xslt30Tables.PARAM && i < r.start.params.size() && v == null; i++)
        {
            Param p = r.start.params.get(i);
            if (!nameOf(p.uri, p.local).equals(g.name)) continue;
            r.d.focus = null;
            Seq given = p.document != null ? documentParam(r, p.document) : p.value != null ? p.value : given(r, p.select, null);
            v = convert(r, given, as, "value of the parameter", "XTTE0590");
        }
        if (v == null)
        {
            boolean hasDefault = Xslt30Compile.attr(d, "select") != null || hasContent(d);
            if (d.op == Xslt30Tables.PARAM && !hasDefault && !allowsNothing(r, as))
            {
                throw fail(r, "XTDE0700", "the parameter " + d.name.local() + " has no value");
            }
            v = !hasDefault && as != null ? new Seq() : variableValue(r, d, d.op == Xslt30Tables.PARAM ? "XTTE0590" : "XTTE0570");
        }
        r.evaluating[index] = false;
        r.globals[index] = v;
        r.d = before;
        r.c.at = at;
        return v;
    }

    // Template rules /////////////////////////////////////////////////////////////////////////

    /** Whether the context item matches one of n alternatives of the pattern of the element at. */
    // xml_xslt30_matches
    static boolean matches(Run r, Expr pattern, int first, int n, Instr at)
    {
        r.current = r.d.focus;
        for (int i = first; i < first + n; i++)
        {
            try
            {
                if (XPath31Pattern.match(r.ctx, pattern, i, r.d.focus.item)) return true;
            }
            catch (XPath31Error e)
            {
                // An error in a predicate means no match, except for one that stops the transform.
                if (e.notImplemented || e.code.equals("XTDE0640") || e.code.equals("XTDE0000") || e.code.equals("XTMM9000"))
                {
                    r.c.at = at;
                    throw rethrow(r, e);
                }
            }
        }
        return false;
    }

    // x30_rule_matches
    private static boolean ruleMatches(Run r, Rule rule)
    {
        return matches(r, rule.pattern, rule.alternative, rule.numAlternatives, rule.component.decl);
    }

    /** There is no current group, grouping key, captured string and merge group. */
    // xml_xslt30_no_group
    static void noGroup(Run r)
    {
        r.d.group = null;
        r.d.groupKey = null;
        r.d.captured = null;
        r.d.merge = null;
    }

    /** The number of the first rule for the context item from rule number i of the mode with a precedence
        from low up to high, or -1. The precedences only apply to the rules of the package only, the rules
        of others are not used, unless only is null. */
    // x30_find_rule
    private static int findRule(Run r, Mode mode, int i, int low, int high, Package only)
    {
        State d = r.save();
        Focus before = r.current;
        int found = -1;
        r.d.noOutputUri = true;
        noGroup(r);
        // Only the rules that can match a node of its name are tried: the rules for the name and the
        // others merged, in order.
        XmlNode n = r.d.focus != null ? XPath31Host.node(r.d.focus.item) : null;
        int kind = n != null ? XmlDomApi.nodeKind(n) : XmlDomApi.TEXT;
        boolean hasName = kind == XmlDomApi.ELEMENT || kind == XmlDomApi.ATTRIBUTE;
        int[] named = Xslt30Compile.namedRules(mode, hasName ? XmlDomApi.nodeName(n) : null), other = mode.other;
        int a = 0, b = 0;
        while (a < named.length && named[a] < i) a++;
        while (b < other.length && other[b] < i) b++;
        // The variables in a pattern are the global ones.
        while (found < 0)
        {
            if (a < named.length && (b >= other.length || named[a] < other[b])) i = named[a++];
            else if (b < other.length) i = other[b++];
            else break;
            Rule rule = mode.rules[i];
            if (only != null && rule.component.pkg != only) continue;
            if (rule.component.precedence >= low && rule.component.precedence <= high && ruleMatches(r, rule)) found = i;
        }
        boolean fail = mode.decl != null && word(mode.decl.attrs, "on-multiple-match", 0) == 1;
        boolean warn = mode.decl != null && warns(r) && word(mode.decl.attrs, "warning-on-multiple-match", 0) == 1;
        if (found >= 0 && (fail || warn))
        {
            Rule first = mode.rules[found];
            for (i = found + 1; i < mode.rules.length; i++)
            {
                Rule rule = mode.rules[i];
                if (rule.component.precedence != first.component.precedence || rule.priority != first.priority) break;
                if (rule.component == first.component || !ruleMatches(r, rule)) continue;
                if (fail) throw fail(r, "XTDE0540", "two template rules match with the same priority");
                r.start.messages.warning("two template rules match with the same priority");
                break;
            }
        }
        r.d = d;
        r.current = before;
        return found;
    }

    private static boolean warns(Run r)
    {
        return r.start.messages != null && r.start.messages.wantsWarnings();
    }

    /** Run the template in the current focus, and the templates that it calls last (tail calls). */
    // x30_run_template
    private static void runTemplate(Run r, Component k, Arg args, Out o)
    {
        State before = r.save();
        Instr at = r.c.at;
        for (;;)
        {
            runOneTemplate(r, k, args, o);
            if (r.tailTarget == null) break;
            k = r.tailTarget;
            args = r.tailArgs;
            r.c.at = r.tailAt;
            r.d = r.tailState;
            // The same depth, the new template replaces the one that called it.
            r.d.depth = before.depth;
            r.tailTarget = null;
            r.tailState = null;
        }
        r.d = before;
        r.c.at = at;
    }

    // x30_run_one_template
    private static void runOneTemplate(Run r, Component k, Arg args, Out o)
    {
        if (k.visibility == Xslt30.VIS_ABSTRACT) throw fail(r, "XTDE3052", "the template " + k.name.local() + " is abstract");
        Instr decl = k.decl, at = r.c.at;
        Attr as = Xslt30Compile.attr(decl, "as");
        State before = r.save();
        newFrame(r, k);
        for (Instr i = decl.first; i != null; i = i.next)
        {
            if (i.op != Xslt30Tables.CONTEXT_ITEM) continue;
            r.c.at = i;
            int use = word(i.attrs, "use", 1);
            if (use == 2) r.d.focus = null;
            else if (use == 0 && r.d.focus == null) throw fail(r, "XTTE3090", "the template needs a context item");
            Attr type = Xslt30Compile.attr(i, "as");
            if (type == null || r.d.focus == null) continue;
            if (!XPath31Host.isInstance(r.ctx, single(r.d.focus.item), type.expr)) throw fail(r, "XTTE0590", "the context item does not have the type " + type.text);
        }
        bindParams(r, decl, args);
        if (as != null)
        {
            Out all = new Out(null, new Seq());
            all.isFinal = o.isFinal;
            sequence(r, decl.first, all);
            r.c.at = decl;
            Xslt30Tree.addValue(r, o, convert(r, all.seq, as, "result of the template", "XTTE0505"));
        }
        else sequence(r, decl.first, o);
        r.d = before;
        r.c.at = at;
    }

    /** The nodes that the axis child (or attribute) gives for the context node. */
    // x30_nodes
    private static Seq nodes(XmlNode n, boolean attributes)
    {
        Seq v = new Seq();
        if (attributes)
        {
            for (XmlAttr a : XmlDomApi.nodeAttrs(n)) XPath31Host.addNode(v, a);
            return v;
        }
        int k = XmlDomApi.nodeKind(n);
        if (k != XmlDomApi.ELEMENT && k != XmlDomApi.DOCUMENT) return v;
        for (XmlNode ch = XmlDomApi.nodeFirstChild(n); ch != null; ch = XmlDomApi.nodeNext(ch))
        {
            k = XmlDomApi.nodeKind(ch);
            if (k == XmlDomApi.ELEMENT || k == XmlDomApi.TEXT || k == XmlDomApi.CDATA || k == XmlDomApi.COMMENT || k == XmlDomApi.PI) XPath31Host.addNode(v, ch);
        }
        return v;
    }

    // The words of on-no-match.
    private static final int DEEP_COPY = 0, SHALLOW_COPY = 1, DEEP_SKIP = 2, SHALLOW_SKIP = 3, TEXT_ONLY_COPY = 4, FAIL = 5;

    /** The built-in template rule of the mode for the context item. */
    // x30_built_in
    private static void builtIn(Run r, Mode mode, Arg args, Out o)
    {
        int rule = mode.decl != null ? word(mode.decl.attrs, "on-no-match", TEXT_ONLY_COPY) : TEXT_ONLY_COPY;
        Item it = r.d.focus.item;
        XmlNode n = XPath31Host.node(it);
        int k = n != null ? XmlDomApi.nodeKind(n) : XmlDomApi.TEXT;
        boolean isParent = n != null && (k == XmlDomApi.ELEMENT || k == XmlDomApi.DOCUMENT);
        String type = XPath31Host.type(it);
        r.d.rule = null;
        if (rule == FAIL)
        {
            String name = n != null ? XmlDomApi.nodeName(n) : null;
            throw fail(r, "XTDE0555", "no template rule matches " + (n != null ? "the node " : type) + (name != null ? name : ""));
        }
        if (rule == DEEP_COPY || (rule == SHALLOW_COPY && !isParent))
        {
            if (n != null) Xslt30Tree.addCopy(r, o, n, true);
            else Xslt30Tree.addItem(r, o, single(it), 0);
            return;
        }
        if (rule == SHALLOW_COPY)
        {
            Out in = o;
            if (k == XmlDomApi.ELEMENT)
            {
                in = Xslt30Tree.addElement(r, o, XmlDomApi.nodeNsPrefix(n), new Name(XmlDomApi.nodeNsUri(n), XmlDomApi.nodeName(n)));
                Xslt30Tree.copyNamespaces(in.parent, n);
            }
            else if (o.parent == null) in = Xslt30Tree.addDocument(r, o);
            if (in != o) Xslt30Tree.copyBase(r, in.parent, n);
            apply(r, nodes(n, true), mode, args, in);
            apply(r, nodes(n, false), mode, args, in);
            return;
        }
        if (n == null && type.equals("array(*)") && rule != DEEP_SKIP)
        {
            apply(r, XPath31Host.flatten(single(it)), mode, args, o);
            return;
        }
        if (isParent && (rule != DEEP_SKIP || k == XmlDomApi.DOCUMENT))
        {
            if (rule == SHALLOW_SKIP) apply(r, nodes(n, true), mode, args, o);
            apply(r, nodes(n, false), mode, args, o);
            return;
        }
        if (rule != TEXT_ONLY_COPY || (n != null && (k == XmlDomApi.COMMENT || k == XmlDomApi.PI || k == XmlDomApi.NAMESPACE))) return;
        if (n == null && (type.equals("map(*)") || type.equals("function(*)"))) return;
        Xslt30Tree.addText(r, o, Xslt30Tree.join(r, single(it), ""));
    }

    /** Apply the rule with the number, or for -1 the built-in one, to the context item. */
    // x30_apply_rule
    private static void applyRule(Run r, Mode mode, int number, Arg args, Out o)
    {
        r.d.mode = mode;
        r.d.rule = number >= 0 ? mode.rules[number] : null;
        r.d.ruleNumber = number;
        if (number >= 0)
        {
            runTemplate(r, r.d.rule.component, args, o);
            return;
        }
        checkDepth(r);
        if (warns(r) && mode.decl != null && word(mode.decl.attrs, "warning-on-no-match", 0) == 1) r.start.messages.warning("no template rule matches");
        builtIn(r, mode, args, o);
    }

    /** Apply templates to all items of the value. */
    // x30_apply
    private static void apply(Run r, Seq v, Mode mode, Arg args, Out o)
    {
        State before = r.d;
        int n = v.n();
        for (int i = 0; i < n; i++)
        {
            r.d = before.copy();
            r.d.focus = focus(v, i, n);
            applyRule(r, mode, findRule(r, mode, 0, 0, Integer.MAX_VALUE, null), args, o);
        }
        r.d = before;
    }

    // Sorting ////////////////////////////////////////////////////////////////////////////////

    /** The collation of the attribute collation, or the default one, null for the codepoint collation. One
        that is not supported is the error code. */
    // xml_xslt30_collation
    static String collation(Run r, Instr i, String code)
    {
        String uri = avtWord(r, i, "collation", "");
        if (uri.isEmpty()) uri = i.st.xpath.defaultCollation;
        else
        {
            String base = i.st.xpath.baseUri;
            int[] error = new int[1];
            String out = XmlUri.buildSafe(uri, base != null && !base.isEmpty() ? base : null, error);
            if (error[0] == 0 && out != null) uri = out;
        }
        if (uri == null) return null;
        for (String[] alias : i.st.xpath.collationAliases) if (alias[0].equals(uri)) return alias[1];
        if (!Xslt30Module.isCollation(r.c, uri)) throw fail(r, code, "the collation \"" + XPath31.cutBytes(uri, 200) + "\" is not supported");
        return uri;
    }

    /** The attribute lang, "" when there is none. */
    // xml_xslt30_language
    static String language(Run r, Instr i)
    {
        String lang = avtWord(r, i, "lang", "");
        int part = 0;
        for (int p = 0; p < lang.length(); p++)
        {
            char ch = lang.charAt(p);
            boolean letter = (ch | 32) >= 'a' && (ch | 32) <= 'z', digit = ch >= '0' && ch <= '9';
            if (ch == '-' && part > 0 && p + 1 < lang.length()) part = 0;
            else if ((!letter && !(digit && lang.lastIndexOf('-', p) >= 0)) || ++part > 8)
            {
                throw fail(r, "XTDE0030", "\"" + XPath31.cutBytes(lang, 100) + "\" is not a language");
            }
        }
        return lang;
    }

    /** The collation of an xsl:sort, for its attributes collation, lang and case-order. */
    // x30_sort_collation
    private static String sortCollation(Run r, Instr sort)
    {
        if (Xslt30Compile.attr(sort, "collation") != null) return collation(r, sort, "XTDE1035");
        String lang = language(r, sort), order = avtWord(r, sort, "case-order", "");
        if (!order.isEmpty() && !order.equals("upper-first") && !order.equals("lower-first"))
        {
            throw fail(r, "XTDE0030", "the case-order \"" + XPath31.cutBytes(order, 100) + "\" is not upper-first or lower-first");
        }
        if (lang.isEmpty() && order.isEmpty()) return collation(r, sort, "XTDE1035");
        return "http://www.w3.org/2013/collation/UCA?fallback=yes" + (lang.isEmpty() ? "" : ";lang=" + lang)
            + (order.isEmpty() ? "" : order.charAt(0) == 'u' ? ";caseFirst=upper" : ";caseFirst=lower");
    }

    /** How the xsl:sort or xsl:merge-key orders its keys. */
    // xml_xslt30_sort_key
    static XPath31Host.SortKey sortKey(Run r, Instr i)
    {
        XPath31Host.SortKey key = new XPath31Host.SortKey();
        r.c.at = i;
        String type = avtWord(r, i, "data-type", ""), dir = avtWord(r, i, "order", "ascending");
        key.kind = type.equals("text") ? XPath31Host.SORT_TEXT : type.equals("number") ? XPath31Host.SORT_NUMBER : XPath31Host.SORT_ANY;
        if (key.kind == XPath31Host.SORT_ANY && !type.isEmpty() && type.indexOf(':') < 0)
        {
            throw fail(r, "XTDE0030", "the data-type \"" + XPath31.cutBytes(type, 100) + "\" is not text or number");
        }
        key.descending = dir.equals("descending");
        if (!key.descending && !dir.equals("ascending")) throw fail(r, "XTDE0030", "the order \"" + XPath31.cutBytes(dir, 100) + "\" is not ascending or descending");
        if (Xslt30Compile.attr(i, "stable") != null) avtBool(r, i, "stable", true);
        key.collation = sortCollation(r, i);
        return key;
    }

    /** The value of the xsl:sort or xsl:merge-key for the context item, which is item x of v. */
    // xml_xslt30_sort_value
    static Seq sortValue(Run r, Instr i, Seq v, int x)
    {
        r.c.at = i;
        if (Xslt30Compile.attr(i, "select") == null && i.first == null) return single(XPath31Host.item(v, x));
        boolean wasTemporary = r.d.isTemporary;
        r.d.isTemporary = true;
        Seq key = selectOrContent(r, i);
        r.d.isTemporary = wasTemporary;
        return key;
    }

    /** The order that the xsl:sort children give the items of the value, null when there are none. Item
        i can be the first one of groups[i], else groups is null. */
    // xml_xslt30_sort_order
    static int[] sortOrder(Run r, Instr i, Seq v, Seq[] groups, Seq[] groupKeys)
    {
        List<Instr> sorts = new ArrayList<>();
        for (Instr s = i.first; s != null; s = s.next) if (s.op == Xslt30Tables.SORT) sorts.add(s);
        int num = sorts.size(), n = v.n();
        if (num == 0) return null;
        XPath31Host.SortKey[] keys = new XPath31Host.SortKey[num];
        for (int k = 0; k < num; k++) keys[k] = sortKey(r, sorts.get(k));
        Seq[] values = new Seq[n * num];
        State before = r.save();
        r.d.rule = null;
        for (int x = 0; x < n; x++)
        {
            r.d.focus = focus(v, x, n);
            if (groups != null)
            {
                r.d.group = groups[x];
                r.d.groupKey = groupKeys[x];
            }
            for (int k = 0; k < num; k++) values[x * num + k] = sortValue(r, sorts.get(k), v, x);
        }
        r.d = before;
        int[] order;
        try
        {
            order = XPath31Host.sortValues(r.ctx, keys, values, n, null);
        }
        catch (XPath31Error e)
        {
            throw rethrow(r, e.code.equals("XPTY0004") ? new XPath31Error("XTDE1030", e.text, e.info) : e);
        }
        r.c.at = i;
        return order;
    }

    /** The value in the order of the xsl:sort children of the instruction. */
    // x30_sorted
    private static Seq sorted(Run r, Instr i, Seq v)
    {
        int[] order = sortOrder(r, i, v, null, null);
        if (order == null) return v;
        Seq out = new Seq();
        for (int x : order) XPath31Host.addItem(out, v, x);
        return out;
    }

    // Instructions that make nodes ///////////////////////////////////////////////////////////

    /** The name that the attribute name of xsl:element or xsl:attribute gives, with its prefix. */
    // x30_made_name
    private static Name madeName(Run r, Instr i, boolean isElement, String[] prefix)
    {
        String s = avtWord(r, i, "name", ""), ns = avtWord(r, i, "namespace", null);
        String what = isElement ? "element" : "attribute";
        int colon = s.indexOf(':');
        String local = s.substring(colon + 1), p = colon >= 0 ? s.substring(0, colon) : "";
        if (!Xslt30Module.isNcname(local) || (colon >= 0 && !Xslt30Module.isNcname(p)))
        {
            throw fail(r, isElement ? "XTDE0820" : "XTDE0850", "\"" + XPath31.cutBytes(s, 200) + "\" is not a name for an " + what);
        }
        prefix[0] = p;
        if (!isElement && colon < 0 && local.equals("xmlns") && (ns == null || ns.isEmpty())) throw fail(r, "XTDE0855", "an attribute cannot have the name xmlns");
        if (ns != null)
        {
            boolean reserved = ns.equals(XMLNS_NS) || (p.equals("xml") != ns.equals(Xslt30Module.XML_NS) && !ns.isEmpty() && !p.isEmpty());
            int[] error = new int[1];
            if (!reserved) XmlUri.buildSafe(ns, null, error);
            if (reserved || error[0] != 0) throw fail(r, isElement ? "XTDE0835" : "XTDE0865", "the namespace \"" + XPath31.cutBytes(ns, 200) + "\" cannot be used");
            if (ns.isEmpty()) prefix[0] = "";
            return new Name(ns.isEmpty() ? null : ns, local);
        }
        if (colon >= 0)
        {
            String uri = Xslt30Module.prefix(i.st, p);
            if (uri == null) throw fail(r, isElement ? "XTDE0830" : "XTDE0860", "the prefix " + p + " is not declared");
            return new Name(uri, local);
        }
        return new Name(isElement ? i.st.defaultNs : null, local);
    }

    /** The attribute sets that are being added, to find a circle (X30SetChain). */
    private record SetChain(Component set, SetChain outer)
    {
    }

    /** Add the attributes of the attribute sets that the attribute names. */
    // x30_attribute_sets
    private static void attributeSets(Run r, Attr sets, Out o, SetChain chain)
    {
        for (int n = 0; sets != null && sets.targets != null && n < sets.names.length; n++)
        {
            // The sets with the same name in the package are merged, a higher precedence comes later and replaces.
            Component t = sets.targets[n];
            if (t == null) continue;
            if (t.visibility == Xslt30.VIS_ABSTRACT) throw fail(r, "XTDE3052", "the attribute set " + t.name.local() + " is abstract");
            for (SetChain h = chain; h != null; h = h.outer) if (h.set == t) throw fail(r, "XTDE0640", "the attribute set " + t.name.local() + " uses itself");
            SetChain inner = new SetChain(t, chain);
            int last = -1;
            for (;;)
            {
                int next = -1;
                for (Component k = r.s.first; k != null; k = k.next)
                {
                    boolean same = k.kind == Xslt30.C_ATTRIBUTE_SET && k.pkg == t.pkg && k.name.equals(t.name);
                    if (same && k.precedence > last && (next < 0 || k.precedence < next)) next = k.precedence;
                }
                if (next < 0) break;
                for (Component k = r.s.first; k != null; k = k.next)
                {
                    if (k.kind != Xslt30.C_ATTRIBUTE_SET || k.precedence != next || k.pkg != t.pkg || !k.name.equals(t.name)) continue;
                    State before = r.save();
                    newFrame(r, k);
                    r.d.tunnel = null;
                    r.d.merge = null;
                    attributeSets(r, Xslt30Compile.attr(k.decl, "use-attribute-sets"), o, inner);
                    sequence(r, k.decl.first, o);
                    r.d = before;
                }
                last = next;
            }
        }
    }

    // x30_run_literal_element
    private static void runLiteralElement(Run r, Instr i, Out o)
    {
        Out in = Xslt30Tree.addElement(r, o, i.prefix, i.name);
        in.noInherit = word(i.attrs, "inherit-namespaces", 1) == 0;
        for (String[] ns : i.namespaces) Xslt30Tree.declare(in.parent, ns[0], ns[1]);
        attributeSets(r, Xslt30Compile.attr(i, "use-attribute-sets"), in, null);
        r.c.at = i;
        for (Attr a = i.attrs; a != null; a = a.next)
        {
            if (a.qname == null) continue;
            int colon = a.name.indexOf(':');
            Xslt30Tree.addAttribute(r, in, colon >= 0 ? a.name.substring(0, colon) : "", a.qname, a.parts != null ? parts(r, a.parts) : a.text);
        }
        sequence(r, i.first, in);
    }

    /** The string of the attribute select or the content, for a text, an attribute, a comment... */
    // x30_string_content
    private static String stringContent(Run r, Instr i)
    {
        boolean spaced = Xslt30Compile.attr(i, "select") != null || (i.op != Xslt30Tables.ATTRIBUTE && i.op != Xslt30Tables.VALUE_OF);
        String separator = avt(r, i, "separator", spaced ? " " : "");
        Seq v = selectOrContent(r, i);
        r.c.at = i;
        return Xslt30Tree.join(r, v, separator);
    }

    // x30_copy
    private static void copy(Run r, Instr i, Out o)
    {
        Attr select = Xslt30Compile.attr(i, "select");
        State before = r.save();
        if (select != null)
        {
            Seq v = eval(r, select.expr);
            if (v.n() > 1) throw fail(r, "XTTE3180", "xsl:copy has " + v.n() + " items to copy");
            if (v.n() == 0)
            {
                r.d = before;
                return;
            }
            r.d.focus = focus(v, 0, 1);
            r.d.rule = null;
        }
        if (r.d.focus == null) throw fail(r, "XTTE0945", "xsl:copy has no context item to copy");
        XmlNode n = XPath31Host.node(r.d.focus.item);
        if (n == null) Xslt30Tree.addItem(r, o, single(r.d.focus.item), 0);
        else if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT)
        {
            Out in = Xslt30Tree.addElement(r, o, XmlDomApi.nodeNsPrefix(n), new Name(XmlDomApi.nodeNsUri(n), XmlDomApi.nodeName(n)));
            in.noInherit = word(i.attrs, "inherit-namespaces", 1) == 0;
            Xslt30Tree.copyBase(r, in.parent, n);
            if (word(i.attrs, "copy-namespaces", 1) != 0) Xslt30Tree.copyNamespaces(in.parent, n);
            attributeSets(r, Xslt30Compile.attr(i, "use-attribute-sets"), in, null);
            sequence(r, i.first, in);
        }
        else if (XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT)
        {
            // In content the children of the document replace it.
            Out all = new Out(null, new Seq());
            Out in = Xslt30Tree.addDocument(r, all);
            Xslt30Tree.copyBase(r, in.parent, n);
            sequence(r, i.first, in);
            Xslt30Tree.addValue(r, o, all.seq);
        }
        else Xslt30Tree.addCopy(r, o, n, true);
        r.d = before;
    }

    /** The document with the content of an xsl:message. An error in it does not stop the transform. */
    // x30_message_content
    private static Seq messageContent(Run r, Instr i)
    {
        Out all = new Out(null, new Seq());
        Out doc = Xslt30Tree.addDocument(r, all);
        Saved saved = new Saved(r);
        try
        {
            Attr select = Xslt30Compile.attr(i, "select");
            if (select != null) Xslt30Tree.addValue(r, doc, eval(r, select.expr));
            sequence(r, i.first, doc);
            saved.restore();
        }
        catch (Xslt30Error e)
        {
            saved.restore();
            if (e.notImplemented || e.code.equals("XTMM9000")) throw e;
            Xslt30Tree.addText(r, doc, "the content of the message has an error: ");
            Xslt30Tree.addText(r, doc, e.text);
        }
        return all.seq;
    }

    // x30_message
    private static void message(Run r, Instr i, boolean isAssert)
    {
        Seq content = messageContent(r, i);
        r.c.at = i;
        boolean terminate = isAssert || avtBool(r, i, "terminate", false);
        XPath31Error.Info info = new XPath31Error.Info();
        info.uri = ERR_NS;
        info.prefix = "err";
        info.local = isAssert ? "XTMM9001" : "XTMM9000";
        String name = avtWord(r, i, "error-code", null);
        r.c.staticSt = i.st;
        if (name != null)
        {
            try
            {
                Name given = Xslt30Module.runtimeName(r.c, name, null, "");
                int colon = name.startsWith("Q{") ? -1 : name.indexOf(':');
                info.uri = given.uri();
                info.prefix = colon >= 0 ? name.substring(0, colon) : null;
                info.local = given.local();
            }
            catch (XPath31Error e)
            {
                // A name that is not valid is ignored.
            }
        }
        String text = Xslt30Tree.join(r, content, "");
        if (r.start.messages != null)
        {
            String xml;
            try
            {
                xml = XPath31Host.serialize(r.ctx, content, "map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() }");
            }
            catch (XPath31Error e)
            {
                throw rethrow(r, e);
            }
            r.start.messages.message(xml, terminate);
        }
        if (!terminate) return;
        info.value = content;
        info.description = !text.isEmpty() ? text : isAssert ? "the assertion is false" : "xsl:message stopped the transform";
        throw Xslt30Module.raiseError(r.c, null, new XPath31Error(XPath31.cutBytes(info.local, 15), XPath31.cutBytes(info.description, 250), info));
    }

    // Instructions ///////////////////////////////////////////////////////////////////////////

    // x30_for_each
    private static void forEach(Run r, Instr i, Out o)
    {
        Seq v = sorted(r, i, eval(r, Xslt30Compile.attr(i, "select").expr));
        State before = r.save();
        int n = v.n();
        r.d.rule = null;
        for (int k = 0; k < n; k++)
        {
            r.d.focus = focus(v, k, n);
            sequence(r, i.first, o);
        }
        r.d = before;
    }

    /** Whether the instruction is in a part of the stylesheet that is declared to be streamable. */
    // x30_is_streamed
    private static boolean isStreamed(Run r, Instr i)
    {
        Instr root = i;
        for (Instr p = i; p != null; p = p.parent)
        {
            root = p;
            if (p.op == Xslt30Tables.SOURCE_DOCUMENT && word(p.attrs, "streamable", 0) == 1) return true;
        }
        Merged mode = r.d.mode != null ? r.d.mode.decl : null;
        return r.d.rule != null && r.d.rule.component.decl == root && mode != null && word(mode.attrs, "streamable", 0) == 1;
    }

    /** The instruction is about to run a template: there is no current merge group in it, and in
        streamed parts of the stylesheet no current group. */
    // x30_before_template
    private static void beforeTemplate(Run r, Instr i)
    {
        r.d.merge = null;
        if ((r.d.group == null && r.d.groupKey == null) || !isStreamed(r, i)) return;
        r.d.group = null;
        r.d.groupKey = null;
    }

    // x30_apply_templates
    private static void applyTemplates(Run r, Instr i, Out o)
    {
        Attr select = Xslt30Compile.attr(i, "select");
        Seq v;
        if (select != null) v = eval(r, select.expr);
        else
        {
            XmlNode n = r.d.focus != null ? XPath31Host.node(r.d.focus.item) : null;
            if (n == null) throw fail(r, "XTTE0510", "xsl:apply-templates without select needs a context node");
            v = nodes(n, false);
        }
        Mode mode = i.mode != null ? i.mode : r.d.mode;
        v = sorted(r, i, v);
        State before = r.save();
        Arg args = args(r, i, null);
        beforeTemplate(r, i);
        apply(r, v, mode, args, o);
        r.d = before;
    }

    /** xsl:next-match and xsl:apply-imports. */
    // x30_next_match
    private static void nextMatch(Run r, Instr i, Out o)
    {
        Rule rule = r.d.rule;
        int number = r.d.ruleNumber;
        if (rule == null || r.d.focus == null) throw fail(r, "XTDE0560", "there is no current template rule");
        State before = r.save();
        Mode mode = r.d.mode;
        Arg args = args(r, i, null);
        beforeTemplate(r, i);
        int high = rule.component.precedence;
        // The rules after it have a lower precedence or are in a used package.
        int next = i.op == Xslt30Tables.NEXT_MATCH ? findRule(r, mode, number + 1, 0, Integer.MAX_VALUE, null)
            : findRule(r, mode, 0, rule.component.firstPrecedence, high - 1, rule.component.pkg);
        applyRule(r, mode, next, args, o);
        r.d = before;
    }

    // x30_instruction, XSLT30_CALL_TEMPLATE
    private static void callTemplate(Run r, Instr i, Out o)
    {
        State before = r.save();
        Arg args = args(r, i, null);
        beforeTemplate(r, i);
        if (i.isTail)
        {
            // The template that runs this instruction makes the call, with this dynamic context.
            r.tailTarget = i.target;
            r.tailArgs = args;
            r.tailAt = i;
            r.tailState = r.d;
        }
        else runTemplate(r, i.target, args, o);
        r.d = before;
    }

    // x30_instruction, XSLT30_NAMESPACE
    private static void namespace(Run r, Instr i, Out o)
    {
        String prefix = avtWord(r, i, "name", ""), uri = stringContent(r, i);
        if (!prefix.isEmpty() && !Xslt30Module.isNcname(prefix)) throw fail(r, "XTDE0920", "\"" + XPath31.cutBytes(prefix, 200) + "\" is not a prefix");
        if (prefix.equals("xmlns")) throw fail(r, "XTDE0920", "the prefix xmlns cannot be declared");
        if (prefix.equals("xml") != uri.equals(Xslt30Module.XML_NS)) throw fail(r, "XTDE0925", "only the prefix xml can have its namespace");
        if (uri.isEmpty()) throw fail(r, "XTDE0930", "the namespace of the prefix \"" + prefix + "\" is empty");
        if (uri.equals(XMLNS_NS)) throw fail(r, "XTDE0905", "the namespace " + uri + " cannot be declared");
        Xslt30Tree.addNamespace(r, o, prefix, uri);
    }

    // x30_instruction, XSLT30_COPY_OF
    private static void copyOf(Run r, Instr i, Out o)
    {
        Seq v = eval(r, Xslt30Compile.attr(i, "select").expr);
        boolean copyNamespaces = word(i.attrs, "copy-namespaces", 1) == 1, before = r.d.copyAccumulators;
        r.d.copyAccumulators = r.hasAccumulators && word(i.attrs, "copy-accumulators", 0) == 1;
        for (int k = 0; k < v.n(); k++)
        {
            XmlNode n = XPath31Host.node(v, k);
            if (n != null) Xslt30Tree.addCopy(r, o, n, copyNamespaces);
            else Xslt30Tree.addItem(r, o, v, k);
        }
        r.d.copyAccumulators = before;
    }

    // xml_xslt30_instruction
    static void instruction(Run r, Instr i, Out o)
    {
        if (i.st.version < 2.0) throw fail(r, "XTDE0160", "XSLT " + String.format(java.util.Locale.ROOT, "%.1f", i.st.version) + " in a stylesheet of a later version is not supported");
        r.c.at = i;
        if (i.op == Xslt30.LITERAL_ELEMENT)
        {
            runLiteralElement(r, i, o);
            return;
        }
        if (i.op == Xslt30.UNKNOWN)
        {
            if (i.first == null) throw fail(r, "XTDE1450", "the extension instruction " + i.name.local() + " is not available");
            for (Instr f = i.first; f != null; f = f.next) sequence(r, f.first, o);
            return;
        }
        if (i.op == Xslt30.LITERAL_TEXT || i.op == Xslt30Tables.TEXT || i.op == Xslt30Tables.VALUE_OF)
        {
            String s = i.op == Xslt30Tables.VALUE_OF ? stringContent(r, i) : i.parts != null ? parts(r, i.parts) : i.text;
            if (word(i.attrs, "disable-output-escaping", 0) == 1) Xslt30Tree.addRawText(r, o, s);
            else Xslt30Tree.addText(r, o, s);
            return;
        }
        Attr select = Xslt30Compile.attr(i, "select");
        switch (i.op)
        {
        case Xslt30Tables.SEQUENCE: case Xslt30Tables.ON_EMPTY: case Xslt30Tables.ON_NON_EMPTY:
            if (select != null) Xslt30Tree.addValue(r, o, eval(r, select.expr));
            else sequence(r, i.first, o);
            return;
        case Xslt30Tables.VARIABLE:
            r.d.slots[i.slot] = variableValue(r, i, "XTTE0570");
            return;
        case Xslt30Tables.IF:
            if (test(r, Xslt30Compile.attr(i, "test").expr)) sequence(r, i.first, o);
            return;
        case Xslt30Tables.CHOOSE:
            for (Instr w = i.first; w != null; w = w.next)
            {
                r.c.at = w;
                if (w.op == Xslt30Tables.WHEN && !test(r, Xslt30Compile.attr(w, "test").expr)) continue;
                sequence(r, w.first, o);
                return;
            }
            return;
        case Xslt30Tables.FOR_EACH:
            forEach(r, i, o);
            return;
        case Xslt30Tables.FOR_EACH_GROUP:
            Xslt30Group.forEachGroup(r, i, o);
            return;
        case Xslt30Tables.ANALYZE_STRING:
            Xslt30Group.analyzeString(r, i, o);
            return;
        case Xslt30Tables.NUMBER:
            Xslt30Number.number(r, i, o);
            return;
        case Xslt30Tables.ITERATE:
            Xslt30Control.iterate(r, i, o);
            return;
        case Xslt30Tables.BREAK:
            Xslt30Control.breakLoop(r, i, o);
            return;
        case Xslt30Tables.NEXT_ITERATION:
            Xslt30Control.nextIteration(r, i);
            return;
        case Xslt30Tables.TRY:
            Xslt30Control.tryCatch(r, i, o);
            return;
        case Xslt30Tables.WHERE_POPULATED:
            Xslt30Control.wherePopulated(r, i, o);
            return;
        case Xslt30Tables.MAP:
            Xslt30Control.map(r, i, o);
            return;
        case Xslt30Tables.MAP_ENTRY:
            Xslt30Control.mapEntry(r, i, o);
            return;
        case Xslt30Tables.SOURCE_DOCUMENT:
            Xslt30Control.sourceDocument(r, i, o);
            return;
        case Xslt30Tables.MERGE:
            Xslt30Merge.merge(r, i, o);
            return;
        case Xslt30Tables.EVALUATE:
            Xslt30Control.evaluate(r, i, o);
            return;
        case Xslt30Tables.RESULT_DOCUMENT:
            Xslt30Output.resultDocument(r, i);
            return;
        case Xslt30Tables.FORK:
            // The branches run one after the other.
            sequence(r, i.first, o);
            return;
        case Xslt30Tables.PERFORM_SORT:
            Xslt30Tree.addValue(r, o, sorted(r, i, selectOrContent(r, i)));
            return;
        case Xslt30Tables.APPLY_TEMPLATES:
            applyTemplates(r, i, o);
            return;
        case Xslt30Tables.CALL_TEMPLATE:
            callTemplate(r, i, o);
            return;
        case Xslt30Tables.NEXT_MATCH: case Xslt30Tables.APPLY_IMPORTS:
            nextMatch(r, i, o);
            return;
        case Xslt30Tables.ELEMENT:
        {
            String[] prefix = new String[1];
            Name name = madeName(r, i, true, prefix);
            Out in = Xslt30Tree.addElement(r, o, prefix[0], name);
            in.noInherit = word(i.attrs, "inherit-namespaces", 1) == 0;
            attributeSets(r, Xslt30Compile.attr(i, "use-attribute-sets"), in, null);
            sequence(r, i.first, in);
            return;
        }
        case Xslt30Tables.ATTRIBUTE:
        {
            String[] prefix = new String[1];
            Name name = madeName(r, i, false, prefix);
            Xslt30Tree.addAttribute(r, o, prefix[0], name, stringContent(r, i));
            return;
        }
        case Xslt30Tables.NAMESPACE:
            namespace(r, i, o);
            return;
        case Xslt30Tables.COMMENT:
            Xslt30Tree.addComment(r, o, stringContent(r, i));
            return;
        case Xslt30Tables.PROCESSING_INSTRUCTION:
        {
            String name = avtWord(r, i, "name", "");
            if (!Xslt30Module.isNcname(name) || name.equalsIgnoreCase("xml"))
            {
                throw fail(r, "XTDE0890", "\"" + XPath31.cutBytes(name, 200) + "\" is not a name for a processing instruction");
            }
            Xslt30Tree.addPi(r, o, name, stringContent(r, i));
            return;
        }
        case Xslt30Tables.DOCUMENT:
        {
            Out all = new Out(null, new Seq());
            sequence(r, i.first, Xslt30Tree.addDocument(r, all));
            Xslt30Tree.addValue(r, o, all.seq);
            return;
        }
        case Xslt30Tables.COPY:
            copy(r, i, o);
            return;
        case Xslt30Tables.COPY_OF:
            copyOf(r, i, o);
            return;
        case Xslt30Tables.MESSAGE:
            message(r, i, false);
            return;
        case Xslt30Tables.ASSERT:
            if (r.start.assertions && !test(r, Xslt30Compile.attr(i, "test").expr)) message(r, i, true);
            return;
        case Xslt30Tables.PARAM: case Xslt30Tables.SORT: case Xslt30Tables.WITH_PARAM: case Xslt30Tables.CONTEXT_ITEM: case Xslt30Tables.FALLBACK:
        case Xslt30Tables.CATCH: case Xslt30Tables.ON_COMPLETION:
            // These belong to the instruction around them.
            return;
        default:
            throw fail(r, "", "xsl:" + Xslt30Elements.element(i.op).name());
        }
    }

    /** Run the instructions, beginning with first. */
    // xml_xslt30_sequence
    static void sequence(Run r, Instr first, Out o)
    {
        if (first != null && first.parent != null && first.parent.isConditional) Xslt30Control.conditional(r, first, o);
        else for (Instr i = first; i != null; i = i.next) instruction(r, i, o);
    }

    // Functions //////////////////////////////////////////////////////////////////////////////

    /** Call an xsl:function. */
    // x30_call_function
    private static Seq callFunction(Run r, Component k, Seq[] args)
    {
        if (k.visibility == Xslt30.VIS_ABSTRACT) throw fail(r, "XTDE3052", "the function " + k.name.local() + " is abstract");
        r.d.focus = null;
        r.d.mode = defaultMode(r, k.pkg);
        r.d.rule = null;
        r.d.tunnel = null;
        r.d.noOutputUri = true;
        noGroup(r);
        newFrame(r, k);
        int n = 0;
        for (Instr p = k.decl.first; p != null && n < args.length; p = p.next) if (p.op == Xslt30Tables.PARAM) r.d.slots[p.slot] = args[n++];
        Seq v = content(r, k.decl);
        r.c.at = k.decl;
        return convert(r, v, Xslt30Compile.attr(k.decl, "as"), "result of the function", "XTTE0780");
    }

    // x30_call_remembered
    private static Seq callRemembered(Run r, Component k, Seq[] args)
    {
        long hash = k.position;
        for (Seq a : args) hash = hash * 31 + XPath31Host.hash(a);
        for (Call a : r.calls.getOrDefault(hash, List.of()))
        {
            boolean same = a.function() == k;
            for (int i = 0; i < args.length && same; i++) same = XPath31Host.identical(r.ctx, a.args()[i], args[i]);
            if (same) return a.result();
        }
        Seq v = callFunction(r, k, args);
        // The last one is found first.
        r.calls.computeIfAbsent(hash, h -> new ArrayList<>()).add(0, new Call(k, args, v));
        return v;
    }

    /** Evaluate an expression of the caller with the item as context item, or null for none. */
    // x30_given
    private static Seq given(Run r, String expr, Item context)
    {
        Static st = new Static();
        st.xpath = r.start.xpath;
        Focus before = r.d.focus;
        r.d.focus = XPath31Host.focus(context);
        Seq v = eval(r, Xslt30Module.expr(r.c, null, st, expr, false));
        r.d.focus = before;
        return v;
    }

    /** The node of fn:document for one uri, which can end with the id of an element. */
    // x30_document
    private static void document(Run r, String uri, String base, Seq out)
    {
        // Spaces are allowed, as in other processors.
        String href = uri.replace(" ", "%20");
        int hash = href.indexOf('#');
        String file = hash >= 0 ? href.substring(0, hash) : href, id = hash >= 0 ? href.substring(hash + 1) : null;
        if ((base == null || base.isEmpty()) && file.isEmpty())
        {
            throw fail(r, "XTDE1162", "the uri \"" + XPath31.cutBytes(uri, 200) + "\" is relative and there is no base uri");
        }
        XmlNode doc;
        try
        {
            doc = XPath31Host.document(r.ctx, !file.isEmpty() ? file : base, base);
        }
        catch (XPath31Error e)
        {
            throw rethrow(r, e);
        }
        if (id == null)
        {
            XPath31Host.addNode(out, doc);
            return;
        }
        if (!Xslt30Module.isNcname(id)) throw fail(r, "XTDE1160", "the fragment of the uri \"" + XPath31.cutBytes(uri, 200) + "\" is not an id");
        Seq context = new Seq();
        XPath31Host.addNode(context, doc);
        Seq found = given(r, "id('" + id + "')", XPath31Host.item(context, 0));
        for (int i = 0; i < found.n(); i++) XPath31Host.addItem(out, found, i);
    }

    /** The document node or other root of the tree of the node. */
    static XmlNode root(XmlNode n)
    {
        while (n != null && XmlDomApi.nodeParent(n) != null) n = XmlDomApi.nodeParent(n);
        return n;
    }

    private static String documentUrl(XmlNode n)
    {
        return n != null ? XmlDomApi.domUrl(XmlDomApi.nodeDom(n)) : null;
    }

    /** The function document(). */
    // x30_call_system, "document"
    private static Seq documents(Run r, Seq[] args)
    {
        Seq out = new Seq();
        String given = args.length > 1 ? documentUrl(root(XPath31Host.node(args[1], 0))) : null;
        for (int i = 0; i < args[0].n(); i++)
        {
            XmlNode n = XPath31Host.node(args[0], i);
            String base = args.length > 1 ? given : n != null ? documentUrl(n) : r.c.staticSt.xpath.baseUri;
            Seq uris = atomize(r, single(XPath31Host.item(args[0], i)));
            for (int k = 0; k < uris.n(); k++) document(r, string(r, uris, k), base, out);
        }
        try
        {
            return XPath31Host.inOrder(out);
        }
        catch (XPath31Error e)
        {
            throw rethrow(r, e);
        }
    }

    // x30_call_system, "copy-of" and "snapshot"
    private static Seq copies(Run r, String name, Seq[] args)
    {
        boolean snapshot = name.equals("snapshot");
        if (args.length == 0 && r.current == null) throw fail(r, "XPDY0002", name + "() is called without a context item");
        Seq from = args.length > 0 ? args[0] : single(r.current.item);
        Out o = new Out(null, new Seq());
        boolean before = r.d.copyAccumulators;
        r.d.copyAccumulators = r.hasAccumulators;
        for (int i = 0; i < from.n(); i++)
        {
            XmlNode n = XPath31Host.node(from, i);
            if (n != null && snapshot) XPath31Host.addNode(o.seq, Xslt30Tree.snapshot(r, n));
            else if (n != null) Xslt30Tree.addCopy(r, o, n, true);
            else Xslt30Tree.addItem(r, o, from, i);
        }
        r.d.copyAccumulators = before;
        return o.seq;
    }

    private static final Static NO_STATIC = new Static();

    /** A function of XSLT itself. */
    // x30_call_system
    private static Seq callSystem(Run r, int id, Seq[] args)
    {
        String name = Xslt30Module.functionName(id);
        r.c.staticSt = r.c.at != null ? r.c.at.st : NO_STATIC;
        try
        {
            Seq v = Xslt30Module.staticCall(r.c, id, args);
            if (v != null) return v;
        }
        catch (XPath31Error e)
        {
            throw rethrow(r, e);
        }
        Seq out = new Seq();
        switch (name)
        {
        case "current":
            if (r.current == null) throw fail(r, "XTDE1360", "current() is called without a context item");
            return single(r.current.item);
        case "current-group":
            if (r.d.group == null) throw fail(r, "XTDE1061", "current-group() is called outside of xsl:for-each-group");
            return r.d.group;
        case "current-grouping-key":
            if (r.d.groupKey == null) throw fail(r, "XTDE1071", "there is no current-grouping-key()");
            return r.d.groupKey;
        case "regex-group":
        {
            XPath31Decimal.Dec d = r.d.captured != null ? XPath31Host.rounded(args[0], 0) : null;
            Long n = d != null ? XPath31Decimal.toInt64(d) : null;
            if (n != null && n >= 0 && n < r.d.captured.n()) XPath31Host.addItem(out, r.d.captured, (int)(long)n);
            else XPath31Host.addString(out, "");
            return out;
        }
        case "copy-of": case "snapshot":
            return copies(r, name, args);
        case "key":
            return Xslt30Group.key(r, args[0], args[1], args.length > 2 ? XPath31Host.node(args[2], 0) : r.current != null ? XPath31Host.node(r.current.item) : null, args.length > 2);
        case "accumulator-before": case "accumulator-after":
            return Xslt30Accumulator.accumulator(r, args[0], name.equals("accumulator-after"), r.current);
        case "current-merge-group":
            return Xslt30Merge.mergeGroup(r, args.length > 0 ? args[0] : null);
        case "current-merge-key":
            return Xslt30Merge.mergeKey(r);
        case "stream-available":
        {
            boolean found = false;
            if (args[0].n() > 0)
            {
                String uri = string(r, args[0], 0);
                try
                {
                    found = XPath31Host.document(r.ctx, uri, r.c.staticSt.xpath.baseUri) != null;
                }
                catch (XPath31Error e)
                {
                    if (e.code.equals("FODC0005")) throw rethrow(r, e);
                }
            }
            XPath31Host.addBoolean(out, found);
            return out;
        }
        case "current-output-uri":
        {
            String uri = r.d.outputUri != null ? r.d.outputUri : r.start.baseOutputUri;
            if (uri != null && !r.d.noOutputUri) XPath31Host.addUri(out, uri);
            return out;
        }
        case "document":
            return documents(r, args);
        default:
            throw fail(r, "", "the function " + name);
        }
    }

    /** The callbacks of the evaluator. An error of the stylesheet goes through the evaluator as the cause
        of an error of an expression, the state is restored, and it is raised again after the evaluation. */
    private static final class Host implements XPath31.Host
    {
        private final Run r;

        Host(Run r)
        {
            this.r = r;
        }

        // x30_caught
        private static XPath31Error caught(Xslt30Error e)
        {
            return new XPath31Error(e.code, e.text, e.notImplemented, e.info, e);
        }

        // x30_on_variable
        @Override
        public Seq variable(int id)
        {
            int index = Xslt30.idIndex(id);
            if (!Xslt30.isGlobal(id)) return r.d.slots[index];
            if (r.globals[index] != null) return r.globals[index];
            Saved saved = new Saved(r);
            try
            {
                return global(r, index);
            }
            catch (Xslt30Error e)
            {
                e.isGlobal = true;
                throw caught(e);
            }
            finally
            {
                saved.restore();
                if (r.globals[index] == null) r.evaluating[index] = false;
            }
        }

        // x30_on_call
        @Override
        public Seq call(int id, Seq[] args, Focus context)
        {
            Saved saved = new Saved(r);
            Xslt30Group.KeyIndex indexes = r.indexes;
            try
            {
                if (id >= Xslt30.FIRST_FUNCTION)
                {
                    Component k = r.s.first;
                    while (k.position != id - Xslt30.FIRST_FUNCTION) k = k.next;
                    boolean remember = word(k.decl.attrs, "cache", 0) == 1 || word(k.decl.attrs, "new-each-time", 1) == 0;
                    return remember ? callRemembered(r, k, args) : callFunction(r, k, args);
                }
                if (id == Xslt30.UNAVAILABLE_FUNCTION) throw fail(r, "XTDE3160", "the functions of XSLT cannot be called in xsl:evaluate");
                // copy-of() and snapshot() take the context item of the call itself.
                boolean dynamic = XPath31Host.dynamicCall(r.ctx);
                if (dynamic || XPath31Host.inInlineFunction(r.ctx))
                {
                    r.d.noOutputUri = true;
                    noGroup(r);
                }
                // current() has no context item in the call of a function item.
                if (!Xslt30Module.functionName(id).equals("current")) r.current = context != null && context.item != null ? context : null;
                else if (dynamic) r.current = null;
                return callSystem(r, id, args);
            }
            catch (Xslt30Error e)
            {
                // An index that was being built is not complete.
                r.indexes = indexes;
                throw caught(e);
            }
            finally
            {
                saved.restore();
            }
        }

        // x30_on_loaded
        @Override
        public void loaded(XmlNode document, Object space)
        {
            if (space == NO_SPACE) return;
            Package p = space != null ? (Package)space : r.s.top;
            if (stripsSpace(r.s, p)) stripSource(r.s, p, document, false);
        }

        /** The whitespace rules that fn:doc, fn:document and fn:collection read with: those of the package
            of the instruction (4.3). null for the rules of the top package, which are also those of the
            source document. */
        // x30_on_space
        @Override
        public Object space()
        {
            Package p = r.c.at != null && r.c.at.st != null ? r.c.at.st.pkg : null;
            if (p == null || p == r.s.top) return null;
            if (stripsSpace(r.s, p)) return p;
            return stripsSpace(r.s, r.s.top) ? NO_SPACE : null;
        }

        @Override
        public boolean loads()
        {
            return r.start.loader != null;
        }

        // x30_on_load
        @Override
        public XmlDocument load(String uri)
        {
            return r.start.loader.load(uri);
        }
    }

    // Whitespace in the source ///////////////////////////////////////////////////////////////

    /** Whether the package has xsl:strip-space. */
    // x30_strips_space
    private static boolean stripsSpace(Stylesheet s, Package p)
    {
        for (Component k = s.first; k != null; k = k.next) if (k.decl.op == Xslt30Tables.STRIP_SPACE && k.pkg == p) return true;
        return false;
    }

    /** Whether xsl:strip-space of the package says that the space in the element is dropped. */
    // x30_is_stripped
    private static boolean isStripped(Stylesheet s, Package p, XmlNode e)
    {
        String uri = XmlDomApi.nodeNsUri(e) != null ? XmlDomApi.nodeNsUri(e) : "", local = XmlDomApi.nodeName(e);
        int precedence = -1, specific = -1;
        boolean strip = false;
        for (Component k = s.first; k != null; k = k.next)
        {
            if ((k.decl.op != Xslt30Tables.STRIP_SPACE && k.decl.op != Xslt30Tables.PRESERVE_SPACE) || k.pkg != p) continue;
            Attr a = Xslt30Compile.attr(k.decl, "elements");
            for (int i = 0; a.names != null && i < a.names.length; i++)
            {
                String u = a.names[i].uri() != null ? a.names[i].uri() : "", l = a.names[i].local();
                boolean anyUri = u.equals("*"), anyLocal = l.equals("*");
                if ((!anyUri && !u.equals(uri)) || (!anyLocal && !l.equals(local))) continue;
                int how = anyUri && anyLocal ? 0 : anyUri || anyLocal ? 1 : 2;
                if (k.precedence < precedence || (k.precedence == precedence && how < specific)) continue;
                precedence = k.precedence;
                specific = how;
                strip = k.decl.op == Xslt30Tables.STRIP_SPACE;
            }
        }
        return strip;
    }

    /** Drop the text nodes with only whitespace in the elements of xsl:strip-space of the package. */
    // x30_strip_source
    private static void stripSource(Stylesheet s, Package p, XmlNode node, boolean preserve)
    {
        boolean strip = false;
        if (XmlDomApi.nodeKind(node) == XmlDomApi.ELEMENT)
        {
            String space = Xslt30Module.domAttr(node, "space", Xslt30Module.XML_NS);
            if ("preserve".equals(space)) preserve = true;
            if ("default".equals(space)) preserve = false;
            strip = !preserve && isStripped(s, p, node);
        }
        for (XmlNode n = XmlDomApi.nodeFirstChild(node), next; n != null; n = next)
        {
            next = XmlDomApi.nodeNext(n);
            if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT) stripSource(s, p, n, preserve);
            else if (strip && Xslt30Module.isText(n))
            {
                String t = XmlDomApi.nodeContent(n);
                if (t == null || Xslt30Module.isBlank(t, 0)) XmlDomApi.nodeFree(n);
            }
        }
    }

    /** The whitespace rules of a library package without xsl:strip-space when the top package has it. */
    // x30_no_space
    private static final Object NO_SPACE = new Object();

    /** A copy of the document, with the same URI. */
    // xml_xslt30_copy_document
    static XmlNode copyDocument(Run r, XmlNode document)
    {
        XmlDocument dom = XmlDomApi.domNew();
        XPath31Host.ownDocument(r.ctx, dom);
        XmlDomApi.domSetUrl(dom, XmlDomApi.domUrl(XmlDomApi.nodeDom(document)));
        XmlNode copy = XmlDomApi.domDocument(dom);
        for (XmlNode n = XmlDomApi.nodeFirstChild(document); n != null; n = XmlDomApi.nodeNext(n)) XmlDomApi.nodeAppendChild(copy, XmlDomApi.nodeCopy(dom, n, true));
        return copy;
    }

    /** The source, or a copy of its document with the whitespace stripped. */
    // x30_source
    private static XmlNode source(Run r, XmlNode source)
    {
        if (!stripsSpace(r.s, r.s.top)) return source;
        if (root(source) != source || XmlDomApi.nodeKind(source) != XmlDomApi.DOCUMENT) return source;
        XmlNode copy = copyDocument(r, source);
        stripSource(r.s, r.s.top, copy, false);
        return copy;
    }

    /** The value of a parameter that is a document. */
    // x30_document_param
    private static Seq documentParam(Run r, XmlNode document)
    {
        Seq v = new Seq();
        XPath31Host.addNode(v, source(r, document));
        return v;
    }

    // The start //////////////////////////////////////////////////////////////////////////////

    // x30_given_params
    private static Arg givenParams(Run r, boolean tunnel)
    {
        Arg args = null;
        for (Param p : r.start.templateParams)
        {
            if (p.tunnel == tunnel) args = new Arg(nameOf(p.uri, p.local), p.value != null ? p.value : given(r, p.select, null), tunnel, args);
        }
        return args;
    }

    // x30_check_global_context
    private static void checkGlobalContext(Run r, Seq global)
    {
        for (Component k = r.s.first; k != null; k = k.next)
        {
            if (k.decl.op != Xslt30Tables.GLOBAL_CONTEXT_ITEM) continue;
            r.c.at = k.decl;
            int use = word(k.decl.attrs, "use", 1);
            Attr as = Xslt30Compile.attr(k.decl, "as");
            // Only the principal package has the global context item.
            if (k.pkg != r.s.top)
            {
                if (use == 0) throw fail(r, "XTTE0590", "a used package cannot require a global context item");
                continue;
            }
            if (use == 0 && r.global == null) throw fail(r, "XTDE3086", "the stylesheet needs a global context item");
            if (as != null && r.global != null && use != 2 && !XPath31Host.isInstance(r.ctx, global, as.expr))
            {
                throw fail(r, "XTTE0590", "the global context item does not have the type " + as.text);
            }
            if (use == 2) r.global = null;
        }
        r.c.at = null;
    }

    /** Whether the transform can start with a component of the visibility. */
    // x30_is_visible
    private static boolean isVisible(int v)
    {
        return v == Xslt30.VIS_PUBLIC || v == Xslt30.VIS_FINAL;
    }

    // x30_initial_mode
    private static Mode initialMode(Run r)
    {
        String given = r.start.mode;
        Name name = given == null || given.equals("#default") ? r.s.defaultMode : nameOf(r.start.modeUri, given);
        Mode m = Xslt30Package.bindMode(r.s, r.s.top, name);
        if (name.local() == null || name.local().equals("#unnamed") || name.equals(r.s.defaultMode)) return m;
        int[] v = { Xslt30.VIS_PRIVATE };
        Mode seen = Xslt30Package.seenMode(r.s, r.s.top, name, v, null);
        if (seen == null) throw fail(r, "XTDE0045", "there is no mode " + name.local());
        // A mode that is only used in the principal package can start the transform, unless xsl:expose says otherwise.
        boolean implicit = seen.decl == null && seen.pkg == r.s.top && !Xslt30Package.isExposed(r.s.top, Xslt30.C_MODE, name, 0);
        if (!implicit && !isVisible(v[0])) throw fail(r, "XTDE0045", "the mode " + name.local() + " is not public");
        return m;
    }

    /** Set the global context item, the first one of the value that is returned, null for none. */
    // x30_start, the global context item
    private static Seq startContext(Run r)
    {
        Start start = r.start;
        Seq all = null;
        if (start.source != null)
        {
            Seq v = new Seq();
            XPath31Host.addNode(v, source(r, start.source));
            r.global = focus(v, 0, 1);
            all = v;
            if (start.select != null)
            {
                // A text node that xsl:strip-space removed is not there.
                Seq s = given(r, start.select, XPath31Host.item(v, 0));
                r.global = s.n() > 0 ? focus(s, 0, 1) : null;
                all = s.n() > 0 ? s : null;
            }
        }
        if (start.globalValue != null)
        {
            r.global = start.globalValue.n() == 1 ? focus(start.globalValue, 0, 1) : null;
            all = r.global != null ? start.globalValue : null;
        }
        return all;
    }

    // x30_start, the parameters that must be given
    private static void checkRequired(Run r)
    {
        for (Component g : r.s.globals)
        {
            if (g.overridden || g.value != null || g.decl.op != Xslt30Tables.PARAM || word(g.decl.attrs, "required", 0) != 1) continue;
            // A parameter that a used package overrides is not used.
            if (Xslt30Package.bind(r.s, g.pkg, Xslt30.C_VARIABLE, g.name, 0) != g) continue;
            boolean given = false;
            for (Param p : r.start.params) given |= nameOf(p.uri, p.local).equals(g.name);
            r.c.at = g.decl;
            if (!given) throw fail(r, "XTDE0050", "the parameter " + g.name.local() + " has no value");
        }
        r.c.at = null;
    }

    // x30_start, the initial function
    private static Seq startFunction(Run r)
    {
        Start start = r.start;
        int num = start.argValues != null ? start.argValues.length : start.args.size();
        Name name = nameOf(start.functionUri, start.function);
        int[] v = { Xslt30.VIS_PRIVATE };
        Component k = Xslt30Package.seen(r.s, r.s.top, Xslt30.C_FUNCTION, name, num, v, null);
        if (k == null) throw fail(r, "XTDE0041", "there is no function " + name.local() + " with " + num + " parameters");
        if (!isVisible(v[0])) throw fail(r, "XTDE0041", "the function " + name.local() + " is not public");
        Seq[] values = new Seq[num];
        for (int i = 0; i < num; i++)
        {
            values[i] = start.argValues != null ? start.argValues[i] : given(r, start.args.get(i), null);
            Expr type = k.function.paramTypes != null ? k.function.paramTypes[i] : null;
            if (type == null) continue;
            try
            {
                values[i] = XPath31Host.convert(r.ctx, values[i], type, "argument");
            }
            catch (XPath31Error e)
            {
                throw rethrow(r, e);
            }
        }
        return callFunction(r, k, values);
    }

    private static final Name INITIAL = new Name(Xslt30.XSL_NS, "initial-template");

    // x30_start
    private static void start(Run r)
    {
        Start start = r.start;
        Seq selection = startContext(r);
        checkGlobalContext(r, selection);
        checkRequired(r);
        if (start.matchValue != null) selection = start.matchValue;
        else if (start.matchSelect != null) selection = given(r, start.matchSelect, r.global != null ? r.global.item : null);

        Merged output = start.raw ? null : Xslt30Output.principalOutput(r);
        Building b = Xslt30Output.openResult(r, output, start.raw);
        Out o = b.out;

        r.d.tunnel = givenParams(r, true);
        Arg args = givenParams(r, false);
        r.d.mode = defaultMode(r, r.s.top);
        r.d.focus = r.global;
        if (start.function != null) Xslt30Tree.addValue(r, o, startFunction(r));
        else if (start.templateName != null || (start.mode == null && selection == null))
        {
            Name name = start.templateName != null ? nameOf(start.templateUri, start.templateName) : INITIAL;
            int[] v = { Xslt30.VIS_PRIVATE };
            Component k = Xslt30Package.seen(r.s, r.s.top, Xslt30.C_TEMPLATE, name, 0, v, null);
            if (k == null) throw fail(r, "XTDE0040", "there is no template " + name.local());
            if (!isVisible(v[0])) throw fail(r, "XTDE0040", "the template " + name.local() + " is not public");
            runTemplate(r, k, args, o);
        }
        else
        {
            if (selection == null) throw fail(r, "XTDE0044", "there is nothing to apply the initial mode to");
            Mode mode = initialMode(r);
            // Only the accumulators that the mode names apply to the documents it starts with.
            Attr use = mode.decl != null ? mode.decl.attrs : null;
            while (use != null && !use.name.equals("use-accumulators")) use = use.next;
            for (int i = 0; r.hasAccumulators && i < selection.n(); i++)
            {
                XmlNode n = root(XPath31Host.node(selection, i));
                if (n != null) r.applicable.put(n, use != null ? use : Xslt30.NO_ACCUMULATORS);
            }
            apply(r, selection, mode, args, o);
        }
        Xslt30Output.finishResults(r, output, Xslt30Output.closeResult(r, b));
    }

    /** Run the stylesheet, which can be used by several runs at the same time. The results are in
        results, the principal one first. Throws the error of the stylesheet. */
    // xml_xslt30_run
    static Run run(Stylesheet s, Start start)
    {
        Run r = new Run();
        r.s = s;
        r.start = start;
        r.c.s = new Stylesheet();
        r.c.settings = new Xslt30.Settings();
        for (Component k = s.first; k != null; k = k.next) if (k.kind == Xslt30.C_ACCUMULATOR) r.hasAccumulators = true;
        r.settings = start.xpath.copy();
        // fn:transform compiles with the settings of the start, and starts like this run.
        if (r.settings.transform == null) r.settings.transform = new Xslt30Transform(start.compile, start);
        r.ctx = r.c.s.ctx = XPath31Host.newContext(r.settings, new Host(r));
        XPath31Host.numberAfter(r.ctx, s.ctx);
        r.globals = new Seq[s.globals.size()];
        r.evaluating = new boolean[s.globals.size()];
        try
        {
            start(r);
            return r;
        }
        catch (StackOverflowError e)
        {
            // The stack of the thread is smaller than what the limit of the nesting needs.
            throw new Xslt30Error("XPDY0130", "the templates and functions are nested too deep", false, "", 0, null);
        }
        catch (Xslt30Error e)
        {
            // What fn:error was called with is a value of the run.
            throw e.info == null ? e : new Xslt30Error(e.code, e.text, e.notImplemented, e.uri, e.line, null);
        }
    }
}
