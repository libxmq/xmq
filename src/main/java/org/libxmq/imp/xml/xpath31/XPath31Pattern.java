/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31.Ast;
import org.libxmq.imp.xml.xpath31.XPath31.Ctx;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Item;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31.Settings;

/**
 * The patterns of XSLT 3.0, a port of the part "Patterns" of xml_xpath31.c.
 *
 * <p>A pattern (XSLT 3.0, 5.5.2) is an expression of a restricted form. A node n matches when some
 * ancestor x of n, or n itself, has n in the value of the expression with x as the context. A path is
 * matched from right to left: the last step must select n, and then the rest must match the parent
 * of n (or an ancestor for the descendant axes). Only a step with a predicate that can depend on the
 * position is evaluated from the parent.
 */
public final class XPath31Pattern
{
    private XPath31Pattern()
    {
    }

    // xp3_bad_pattern
    private static XPath31Error badPattern(String what)
    {
        throw XPath31.raise("XTSE0340", what + " is not allowed in a pattern");
    }

    /** Whether the value of the predicate can depend on position() or last(), or be a number. */
    // xp3_uses_position
    private static boolean usesPosition(Ast a)
    {
        if (a == null) return false;
        if (a.kind == XPath31.XA_CALL && (a.op == XPath31.FN_POSITION || a.op == XPath31.FN_LAST)) return true;
        // A function item can be one of them.
        if (a.kind == XPath31.XA_FUNCTION_REF || a.kind == XPath31.XA_DYNAMIC_CALL) return true;
        if (a.kind == XPath31.XA_CALL && a.op == XPath31.FN_FUNCTION_LOOKUP) return true;
        for (Ast k : a.kids) if (usesPosition(k)) return true;
        if (a.captures != null) for (Ast k : a.captures) if (usesPosition(k)) return true;
        return false;
    }

    // xp3_is_boolean_predicate
    private static boolean isBooleanPredicate(Ast a)
    {
        switch (a.kind)
        {
            case XPath31.XA_OR: case XPath31.XA_AND: case XPath31.XA_GENERAL_COMP: case XPath31.XA_VALUE_COMP:
            case XPath31.XA_NODE_COMP: case XPath31.XA_STEP: case XPath31.XA_UNION: case XPath31.XA_INTERSECT:
            case XPath31.XA_EXCEPT: case XPath31.XA_ROOT: case XPath31.XA_STRING: case XPath31.XA_CASTABLE:
            case XPath31.XA_INSTANCE_OF: case XPath31.XA_SOME: case XPath31.XA_EVERY:
                return !usesPosition(a);
            case XPath31.XA_PATH:
                // The last part of a path can be any expression, eg a/count(b).
                return a.kids.get(1).kind == XPath31.XA_STEP && !usesPosition(a);
            case XPath31.XA_CALL:
                switch (a.op)
                {
                    case XPath31.FN_BOOLEAN: case XPath31.FN_NOT: case XPath31.FN_TRUE: case XPath31.FN_FALSE:
                    case XPath31.FN_EMPTY: case XPath31.FN_EXISTS: case XPath31.FN_CONTAINS: case XPath31.FN_STARTS_WITH:
                    case XPath31.FN_ENDS_WITH: case XPath31.FN_MATCHES: case XPath31.FN_DEEP_EQUAL:
                    case XPath31.FN_HAS_CHILDREN: case XPath31.FN_LANG:
                        return !usesPosition(a);
                    default: return false;
                }
            default: return false;
        }
    }

    // xp3_mark_predicates
    private static void markPredicates(Ast a, int first)
    {
        a.anyPosition = true;
        for (int i = first; i < a.kids.size(); i++) if (!isBooleanPredicate(a.kids.get(i))) a.anyPosition = false;
    }

    // xp3_check_pattern_function
    private static void checkPatternFunction(Ast a)
    {
        boolean ok;
        if (a.kind == XPath31.XA_HOST_CALL) ok = a.local.equals("key") && XPath31.FN_NS.equals(a.uri);
        else if (a.op == XPath31.FN_ROOT) ok = a.kids.isEmpty();
        else ok = a.op == XPath31.FN_DOC || a.op == XPath31.FN_ID || a.op == XPath31.FN_ELEMENT_WITH_ID;
        if (!ok) throw XPath31.raise("XTSE0340", "the function " + (a.local != null ? a.local : "") + " cannot begin a pattern");
        for (Ast kid : a.kids)
        {
            int k = kid.kind;
            boolean literal = k == XPath31.XA_STRING || k == XPath31.XA_INTEGER || k == XPath31.XA_DECIMAL || k == XPath31.XA_DOUBLE;
            if ((!literal && k != XPath31.XA_HOST_VAR) || kid.inParentheses) throw badPattern("an argument that is not a variable or a literal");
        }
    }

    /** Check the form of a pattern that selects nodes. first is false to the right of a slash. */
    // xp3_check_pattern
    private static void checkPattern(Ast a, boolean first)
    {
        switch (a.kind)
        {
            case XPath31.XA_UNION: case XPath31.XA_INTERSECT: case XPath31.XA_EXCEPT:
                if (!first && !a.inParentheses) throw badPattern("this operator");
                // Every operand is a path of its own.
                for (Ast k : a.kids) checkPattern(k, true);
                return;
            case XPath31.XA_PATH:
                if (!first && !a.inParentheses) throw badPattern("this path");
                checkPattern(a.kids.get(0), true);
                checkPattern(a.kids.get(1), false);
                return;
            case XPath31.XA_ROOT:
                if (!first) throw badPattern("a / here");
                return;
            case XPath31.XA_STEP:
                if (a.op != XPath31.AXIS_CHILD && a.op != XPath31.AXIS_DESCENDANT && a.op != XPath31.AXIS_ATTRIBUTE &&
                    a.op != XPath31.AXIS_SELF && a.op != XPath31.AXIS_DESCENDANT_OR_SELF) throw badPattern("this axis");
                // document-node() is a test of the node itself.
                if (first && a.abbreviated && a.test == XPath31.TEST_DOCUMENT) a.op = XPath31.AXIS_SELF;
                markPredicates(a, 0);
                return;
            case XPath31.XA_FILTER:
            {
                Ast e = a.kids.get(0);
                markPredicates(a, 1);
                if (e.inParentheses) checkPattern(e, first);
                else if (first && (e.kind == XPath31.XA_CALL || e.kind == XPath31.XA_HOST_CALL)) checkPatternFunction(e);
                else if (!first || e.kind != XPath31.XA_HOST_VAR) throw badPattern("this expression with a predicate");
                return;
            }
            case XPath31.XA_HOST_VAR:
                if (!first) throw badPattern("a variable after a /");
                if (a.inParentheses) throw badPattern("a variable in parentheses");
                return;
            case XPath31.XA_CALL: case XPath31.XA_HOST_CALL:
                if (!first || a.inParentheses) throw badPattern("a function call here");
                checkPatternFunction(a);
                return;
            case XPath31.XA_CONTEXT:
                throw badPattern("the context item . as a part");
            case XPath31.XA_NOT_IMPLEMENTED:
                throw XPath31.notImplemented(a.str);
            default:
                throw badPattern("this expression");
        }
    }

    // xp3_is_item_pattern
    private static boolean isItemPattern(Ast a)
    {
        return !a.inParentheses && (a.kind == XPath31.XA_CONTEXT ||
            (a.kind == XPath31.XA_FILTER && a.kids.get(0).kind == XPath31.XA_CONTEXT && !a.kids.get(0).inParentheses));
    }

    /** Compile a pattern of XSLT 3.0. A text that is an expression but not a pattern is the error
        XTSE0340. */
    // xp3_compile_pattern
    public static Expr compilePattern(String pattern, Settings settings)
    {
        Expr e = XPath31.compile(pattern, settings);
        try
        {
            if (!isItemPattern(e.ast)) checkPattern(e.ast, true);
        }
        catch (StackOverflowError s)
        {
            throw XPath31Host.noStack();
        }
        return e;
    }

    // xp3_is_split
    private static boolean isSplit(Ast a)
    {
        return a.kind == XPath31.XA_UNION;
    }

    /** A chain of unions is nested to the left or is one node with many kids. */
    // xp3_count_alternatives
    private static int countAlternatives(Ast a)
    {
        if (!isSplit(a)) return 1;
        int n = 0;
        for (Ast k : a.kids) n += countAlternatives(k);
        return n;
    }

    // xp3_alternative
    private static Ast alternative(Ast a, int i)
    {
        while (isSplit(a))
        {
            int k = 0;
            for (int n = countAlternatives(a.kids.get(k)); i >= n; n = countAlternatives(a.kids.get(k)))
            {
                i -= n;
                k++;
            }
            a = a.kids.get(k);
        }
        return a;
    }

    /** The number of alternatives of the pattern, a | b has two. */
    // xp3_pattern_size
    public static int size(Expr p)
    {
        return countAlternatives(p.ast);
    }

    /** The default priority of alternative i. */
    // xp3_pattern_priority
    public static double priority(Expr p, int i)
    {
        Ast a = alternative(p.ast, i);
        if (isItemPattern(a)) return a.kind == XPath31.XA_CONTEXT ? -1 : 1;
        while ((a.kind == XPath31.XA_INTERSECT || a.kind == XPath31.XA_EXCEPT) && !a.inParentheses) a = a.kids.get(0);
        if (a.inParentheses) return 0.5;
        if (a.kind == XPath31.XA_ROOT) return -0.5;
        if (a.kind != XPath31.XA_STEP || !a.kids.isEmpty()) return 0.5;
        if (a.test == XPath31.TEST_DOCUMENT && a.elementTest != null) a = a.elementTest;
        switch (a.test)
        {
            case XPath31.TEST_NAME:
                if (a.wildcardUri && a.wildcardLocal) return -0.5;
                return a.wildcardUri || a.wildcardLocal ? -0.25 : 0;
            case XPath31.TEST_ELEMENT: case XPath31.TEST_ATTRIBUTE:
                if (a.wildcardLocal) return a.hasTypeName ? 0 : -0.5;
                return a.hasTypeName ? 0.25 : 0;
            case XPath31.TEST_PI:
                return a.local != null ? 0 : -0.5;
            default: return -0.5;
        }
    }

    // xp3_has_node
    private static boolean hasNode(Seq s, XmlNode n)
    {
        for (int i = 0; i < s.n(); i++) if (s.get(i).t == XPath31.NODE && s.get(i).n == n) return true;
        return false;
    }

    // xp3_single_focus
    private static Focus singleFocus(XmlNode n)
    {
        return new Focus(XPath31.nodeItem(n), 1, 1);
    }

    /** Whether the item is kept by the predicates from kid number first when it is alone. */
    // xp3_passes
    private static boolean passes(Ctx c, Ast a, int first, Item it)
    {
        Seq s = XPath31.seq1(it);
        for (int i = first; i < a.kids.size() && s.n() > 0; i++) s = XPath31.applyPredicate(c, s, a.kids.get(i));
        return s.n() > 0;
    }

    /** Whether a node of this kind can be on the axis of the step. */
    // xp3_on_axis
    private static boolean onAxis(Ast a, XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        if (a.op == XPath31.AXIS_ATTRIBUTE) return k == XmlDomApi.ATTRIBUTE;
        if (a.op == XPath31.AXIS_CHILD || a.op == XPath31.AXIS_DESCENDANT) return !XPath31.isAttrOrNs(n) && k != XmlDomApi.DOCUMENT;
        return true;
    }

    /** The step selects n from the node x, or from some node when x is null. */
    // xp3_step_selects
    private static boolean stepSelects(Ctx c, Ast a, XmlNode x, XmlNode n)
    {
        if (a.kids.isEmpty()) return true;
        if (a.anyPosition) return passes(c, a, 0, XPath31.nodeItem(n));
        return hasNode(XPath31.evalStep(c, a, singleFocus(x)), n);
    }

    /** Whether left matches some node x, or is null, and the step a selects n from x. */
    // xp3_matches_step
    private static boolean matchesStep(Ctx c, Ast left, Ast a, XmlNode n)
    {
        if (!onAxis(a, n) || !XPath31.testMatches(a, n)) return false;
        XmlNode p = XPath31.parent(n);
        switch (a.op)
        {
            case XPath31.AXIS_CHILD: case XPath31.AXIS_ATTRIBUTE:
                // A node without a parent matches the first step as if it had one.
                if (p == null) return left == null && passes(c, a, 0, XPath31.nodeItem(n));
                return (left == null || patternMatches(c, left, p)) && stepSelects(c, a, p, n);
            case XPath31.AXIS_SELF:
                return (left == null || patternMatches(c, left, n)) && passes(c, a, 0, XPath31.nodeItem(n));
            default:
                break;
        }
        if (a.op == XPath31.AXIS_DESCENDANT_OR_SELF) p = n;
        // Without predicates any ancestor will do.
        if (left == null && a.kids.isEmpty()) return p != null;
        for (; p != null; p = XPath31.parent(p)) if ((left == null || patternMatches(c, left, p)) && stepSelects(c, a, p, n)) return true;
        return false;
    }

    /** Whether the pattern has a / that needs a document node. */
    // xp3_uses_root
    private static boolean usesRoot(Ast a)
    {
        if (a == null) return false;
        if (a.kind == XPath31.XA_ROOT) return true;
        for (Ast k : a.kids) if (usesRoot(k)) return true;
        return false;
    }

    /** Whether the pattern a selects n, see the top of this class. */
    // xp3_pattern_matches
    private static boolean patternMatches(Ctx c, Ast a, XmlNode n)
    {
        if (++c.depth > XPath31.MAX_DEPTH) throw XPath31.raise("XPDY0130", "the pattern is nested too deep");
        boolean r = false;
        switch (a.kind)
        {
            case XPath31.XA_UNION:
                for (int i = 0; i < a.kids.size() && !r; i++) r = patternMatches(c, a.kids.get(i), n);
                break;
            case XPath31.XA_ROOT:
                r = XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT;
                break;
            case XPath31.XA_STEP:
                r = matchesStep(c, null, a, n);
                break;
            case XPath31.XA_PATH:
                if (a.kids.get(1).kind == XPath31.XA_STEP && !a.kids.get(1).inParentheses) r = matchesStep(c, a.kids.get(0), a.kids.get(1), n);
                else for (XmlNode x = n; x != null && !r; x = XPath31.parent(x))
                {
                    r = patternMatches(c, a.kids.get(0), x) && hasNode(XPath31.eval(c, a.kids.get(1), singleFocus(x)), n);
                }
                break;
            case XPath31.XA_FILTER:
            {
                int k = a.kids.get(0).kind;
                if (k == XPath31.XA_CALL || k == XPath31.XA_HOST_CALL || k == XPath31.XA_HOST_VAR) r = hasNode(XPath31.eval(c, a, singleFocus(n)), n);
                else if (a.anyPosition || XPath31.parent(n) == null) r = patternMatches(c, a.kids.get(0), n) && passes(c, a, 1, XPath31.nodeItem(n));
                else for (XmlNode x = n; x != null && !r; x = XPath31.parent(x)) r = hasNode(XPath31.eval(c, a, singleFocus(x)), n);
                break;
            }
            case XPath31.XA_INTERSECT: case XPath31.XA_EXCEPT:
                if (XPath31.parent(n) == null)
                {
                    r = matchesBoth(c, a, n);
                    break;
                }
                for (XmlNode x = n; x != null && !r; x = XPath31.parent(x))
                {
                    if (XPath31Host.documentOf(x) == null && usesRoot(a)) break;
                    r = hasNode(XPath31.eval(c, a, singleFocus(x)), n);
                }
                if (!r && XPath31Host.documentOf(n) == null && usesRoot(a)) r = matchesBoth(c, a, n);
                break;
            default:
                // root(), and the functions that select nodes.
                if (a.kind == XPath31.XA_CALL && a.op == XPath31.FN_ROOT) r = XPath31.parent(n) == null;
                else r = hasNode(XPath31.eval(c, a, singleFocus(n)), n);
                break;
        }
        c.depth--;
        return r;
    }

    // xp3_pattern_matches, the operands of intersect and except one by one.
    private static boolean matchesBoth(Ctx c, Ast a, XmlNode n)
    {
        return patternMatches(c, a.kids.get(0), n) && patternMatches(c, a.kids.get(1), n) == (a.kind == XPath31.XA_INTERSECT);
    }

    /** Whether the test of the last step excludes the node, a quick check before an evaluation. */
    // xp3_cannot_match
    private static boolean cannotMatch(Ast a, XmlNode n)
    {
        if (a.kind == XPath31.XA_PATH) a = a.kids.get(1);
        if (a.kind == XPath31.XA_ROOT) return XmlDomApi.nodeKind(n) != XmlDomApi.DOCUMENT;
        return a.kind == XPath31.XA_STEP && (!onAxis(a, n) || !XPath31.testMatches(a, n));
    }

    /** The local name that a node must have to match alternative i, when its last step tests an element
        or attribute name, else null. An index of template rules uses it. */
    // xp3_pattern_name
    public static String name(Expr p, int i)
    {
        Ast a = alternative(p.ast, i);
        if (isItemPattern(a)) return null;
        while (a.kind == XPath31.XA_PATH && !a.inParentheses) a = a.kids.get(1);
        if (a.kind != XPath31.XA_STEP || a.inParentheses || a.never) return null;
        if (a.test != XPath31.TEST_NAME && a.test != XPath31.TEST_ELEMENT && a.test != XPath31.TEST_ATTRIBUTE) return null;
        return a.wildcardLocal ? null : a.local;
    }

    /** Whether a quick check of the last step shows that the node does not match any alternative. */
    // xp3_pattern_excludes
    public static boolean excludes(Expr p, XmlNode n)
    {
        for (int i = 0; i < countAlternatives(p.ast); i++)
        {
            Ast a = alternative(p.ast, i);
            if (isItemPattern(a) || !cannotMatch(a, n)) return false;
        }
        return true;
    }

    /** Whether item index of the value matches the alternative i. Throws when the evaluation of a
        predicate fails. */
    // xp3_pattern_match
    public static boolean match(Ctx c, Expr p, int i, Seq v, int index)
    {
        return match(c, p, i, v.get(index));
    }

    public static boolean match(Ctx c, Expr p, int i, Item it)
    {
        Ast a = alternative(p.ast, i);
        boolean anyItem = isItemPattern(a);
        if (anyItem && a.kind == XPath31.XA_CONTEXT) return true;
        if (!anyItem && (it.t != XPath31.NODE || cannotMatch(a, it.n))) return false;
        XPath31Host.Entry en = new XPath31Host.Entry(c, p.st);
        try
        {
            c.vars = new Seq[p.numSlots];
            c.contextDoc = it.t == XPath31.NODE ? XPath31Host.documentOf(it.n) : null;
            return anyItem ? passes(c, a, 1, it) : patternMatches(c, a, it.n);
        }
        catch (StackOverflowError s)
        {
            throw XPath31Host.noStack();
        }
        finally
        {
            en.leave();
        }
    }
}
