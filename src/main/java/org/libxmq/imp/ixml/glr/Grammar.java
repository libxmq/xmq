/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.ArrayList;
import java.util.BitSet;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

import org.libxmq.imp.ixml.IXMLGrammar;

/**
 * The ixml grammar as the parser sees it (see Tables): rules with productions,
 * where each production is a sequence of symbols.
 *
 * The grammar is read by IXMLGrammar, which has already rewritten the ixml
 * repetitions, options and groups into hidden generated rules (|0, |1, ...).
 * So here there are only four kinds of symbols:
 *
 * - Call     a nonterminal, a call of another rule, eg the M in S = M, '+', M.
 * - Chars    a terminal, matches one code point from a set, eg '+' or [L].
 * - Insertion  +'text' inserts text into the output and matches nothing.
 * - Not      a negative lookahead !'x', matches nothing.
 *
 * Insertion and Not are zero width, they read no input.
 */
public final class Grammar
{
    /** A rule: the left hand side of its productions. */
    public static final class Rule
    {
        /** The rule name, eg S, or |1 for a generated rule. */
        public final String name;
        /** The mark of the rule: '^' element, '@' attribute, '-' hidden, or 0 for none. */
        public final char mark;
        /** The name used in the output, rule>alias, or the rule name. */
        public final String output_name;
        /** The cost of the rule, the number of &lt; after = or :, lower is preferred. */
        public final int cost;
        /** A controlled ambiguity (=*), all parses over the same input are kept. */
        public final boolean packed;
        /** The productions of the rule, one for each alternative. */
        public final List<Production> productions = new ArrayList<>();
        /** The named rule: the name, or for a generated rule the named rule it was made for,
         *  used in error messages and completion. */
        public final String named;

        Rule(String name, char mark, String output_name, int cost, boolean packed, String named)
        {
            this.name = name;
            this.mark = mark;
            this.output_name = output_name;
            this.cost = cost;
            this.packed = packed;
            this.named = named;
        }

        @Override
        public String toString()
        {
            return name;
        }
    }

    /** One alternative of a rule: rule → symbol symbol ... */
    public static final class Production
    {
        /** The rule this is an alternative of. */
        public final Rule rule;
        /** The symbols, in order. An empty list is the empty alternative. */
        public final List<Symbol> symbols;
        /** The production number in the grammar, used to print and order productions. */
        public final int number;
        /** The priority, {[xmq prefer]} is 1. The alternative with the highest one is chosen. */
        public final int priority;

        Production(Rule rule, List<Symbol> symbols, int number, int priority)
        {
            this.priority = priority;
            this.rule = rule;
            this.symbols = Collections.unmodifiableList(symbols);
            this.number = number;
        }

        @Override
        public String toString()
        {
            return show(this, -1);
        }
    }

    /** A symbol in a production. */
    public sealed interface Symbol permits Call, Chars, Insertion, Not { }

    /** A call of a rule. The mark and alias of the call override those of the rule.
     * @param rule the called rule
     * @param mark '^', '@', '-' or 0 for no mark on the call
     * @param alias the alias of the call, call>alias, or null */
    public record Call(Rule rule, char mark, String alias) implements Symbol
    {
        /** The mark used in the output: the mark of the call, else the mark of the rule, else '^'.
         * @return '^', '@' or '-' */
        public char effectiveMark()
        {
            if (mark != 0) return mark;
            if (rule.mark != 0) return rule.mark;
            return '^';
        }

        /** The name used in the output: the alias of the call, else the alias or the name of the rule.
         * @return the name */
        public String effectiveName()
        {
            return alias != null ? alias : rule.output_name;
        }
    }

    /** A terminal: one code point from a set. A hidden terminal, -'x', is not output.
     * @param set the code points matched
     * @param hidden true if the terminal is hidden
     * @param text how the terminal is written in the grammar, eg 'a' or ['a'-'z'; #a] */
    public record Chars(BitSet set, boolean hidden, String text) implements Symbol { }

    /** An insertion, +'text': outputs the text, matches no input.
     * @param text the inserted text */
    public record Insertion(String text) implements Symbol { }

    /** A negative lookahead, !'abc' or ![set]: the input that follows must not
     * start with code points from these sets, in order. Matches no input.
     * @param forbidden the sets of the forbidden sequence */
    public record Not(List<BitSet> forbidden) implements Symbol { }

    /** The start rule. */
    public final Rule start;
    /** All rules by name, in grammar order. */
    public final Map<String, Rule> rules = new LinkedHashMap<>();
    /** All productions, numbered from 0. */
    public final List<Production> productions = new ArrayList<>();

    /** Build the grammar from an ixml grammar.
     * @param ixml the grammar read by IXMLGrammar (without left recursion elimination)
     */
    public Grammar(IXMLGrammar ixml)
    {
        // First create all rules, so that calls can refer to rules defined later.
        for (IXMLGrammar.Rule r : ixml.rules.values())
        {
            String output_name = r.alias.isEmpty() ? r.name : r.alias;
            String named = r.origin != null ? r.origin : r.name;
            rules.put(r.name, new Rule(r.name, markOf(r.mark), output_name, r.cost, r.packed, named));
        }
        // Then the productions.
        for (IXMLGrammar.Rule r : ixml.rules.values())
        {
            Rule rule = rules.get(r.name);
            for (List<IXMLGrammar.Term> alternative : r.alternatives)
            {
                List<Symbol> symbols = new ArrayList<>();
                for (IXMLGrammar.Term t : alternative) symbols.add(symbolOf(t));
                Production p = new Production(rule, symbols, productions.size(),
                                              r.priorities == null ? 0 : r.priorities[rule.productions.size()]);
                rule.productions.add(p);
                productions.add(p);
            }
        }
        start = rules.get(ixml.start);
    }

    private Symbol symbolOf(IXMLGrammar.Term t)
    {
        if (t.ref != null) return new Call(rules.get(t.ref), markOf(t.mark), t.alias.isEmpty() ? null : t.alias);
        if (t.chars != null)
        {
            String text = t.chars_text != null ? t.chars_text : describe(t.chars);
            return new Chars(t.chars, t.mark.equals("-"), text);
        }
        if (t.insertion != null) return new Insertion(t.insertion);
        return new Not(t.not);
    }

    private static char markOf(String mark)
    {
        return mark.isEmpty() ? 0 : mark.charAt(0);
    }

    /** Write a character set the way the C trace does, eg '+' or ['0'-'9' 'a'].
     * @param set the code points
     * @return the text */
    public static String describe(BitSet set)
    {
        if (set.cardinality() == 1) return quote(set.nextSetBit(0));
        StringBuilder b = new StringBuilder("[");
        int count = 0;
        for (int lo = set.nextSetBit(0); lo >= 0 && count < 8; count++)
        {
            int hi = set.nextClearBit(lo) - 1;
            if (b.length() > 1) b.append(' ');
            b.append(quote(lo));
            if (hi > lo) b.append('-').append(quote(hi));
            lo = set.nextSetBit(hi + 1);
        }
        if (count == 8) b.append(" ...");
        return b.append(']').toString();
    }

    /** Write a character, eg '+' or #a.
     * @param codepoint the code point
     * @return the text */
    public static String quote(int codepoint)
    {
        if (codepoint < 0x21 || codepoint == 0x7f) return "#" + Integer.toHexString(codepoint);
        return "'" + new String(Character.toChars(codepoint)) + "'";
    }

    /** Write a production as rule → a b c, with a · at the dot.
     * @param p the production
     * @param dot the number of symbols before the dot, negative for no dot
     * @return the text */
    public static String show(Production p, int dot)
    {
        StringBuilder b = new StringBuilder(p.rule.name).append(" →");
        for (int i = 0; i < p.symbols.size(); i++)
        {
            if (i == dot) b.append(" ·");
            b.append(' ').append(show(p.symbols.get(i)));
        }
        if (dot == p.symbols.size()) b.append(" ·");
        return b.toString();
    }

    /** Write a symbol, eg -'a' or !['a'-'z'].
     * @param s the symbol
     * @return the text */
    public static String show(Symbol s)
    {
        if (s instanceof Call c) return (c.mark() != 0 ? Character.toString(c.mark()) : "") + c.rule().name;
        if (s instanceof Chars c) return (c.hidden() ? "-" : "") + c.text();
        if (s instanceof Insertion i) return "+'" + i.text() + "'";
        Not n = (Not)s;
        StringBuilder b = new StringBuilder("!");
        for (var set : n.forbidden()) b.append(describe(set));
        return b.toString();
    }
}
