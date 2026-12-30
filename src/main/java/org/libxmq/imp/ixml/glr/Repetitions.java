/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.ixml.IXMLGrammar.Repetition;
import org.libxmq.imp.ixml.IXMLGrammar.Rule;
import org.libxmq.imp.ixml.IXMLGrammar.Term;

/**
 * Prepare the generated rules of a grammar (|0, |1, ... for repetitions, options and groups) for
 * the LALR tables. They are hidden, so this does not change the trees.
 *
 * - IXMLGrammar writes the repetition x* right recursive, |0 = x, |0 | ., which suits the
 *   LL(*) parsers. An LR parser then has every x on its stack until the last one is read, and
 *   each place where the repetition may end costs a walk over all of them. Left recursive,
 *   |0 = . | |0, x., the stack does not grow, and each x is a single step. The alternatives are
 *   those of make_last_term_repeat and its variants in C, in the same order, since an ambiguity
 *   that is written with all its parses shows them.
 * - Generated rules with the same content become one rule. Two rules that both start with
 *   [' ']* then share the states for it, and there is nothing to choose between. A rule that can
 *   be inside itself over the same characters is not merged. What a loop gives depends on the
 *   productions in it, see Chooser, and they would become fewer than in C.
 */
final class Repetitions
{
    private final IXMLGrammar grammar;
    /** The first rule with each content, and the rule to use for each generated rule. */
    private final Map<List<Object>, String> first = new HashMap<>();
    private final Map<String, String> use = new HashMap<>();

    private Repetitions(IXMLGrammar grammar)
    {
        this.grammar = grammar;
    }

    /** Change the grammar.
     * @param grammar the grammar, not used by any other parser */
    static void prepare(IXMLGrammar grammar)
    {
        for (Rule r : new ArrayList<>(grammar.rules.values()))
        {
            if (r.repetition != null) makeLeftRecursive(grammar, r);
        }
        new Repetitions(grammar).merge();
    }

    private static void makeLeftRecursive(IXMLGrammar grammar, Rule r)
    {
        Repetition p = r.repetition;
        r.alternatives.clear();
        if (p.optional() && p.separator() == null)
        {
            // x* is |0 = . | |0, x.
            r.alternatives.add(new ArrayList<>());
            r.alternatives.add(terms(call(r), p.item()));
            return;
        }
        // x+ is |0 = x | |0, x. and x++s is |0 = x | |0, s, x.
        Rule many = r;
        if (p.optional())
        {
            // x**s is |1 = |0 | . with the |0 of x++s.
            many = p.tail();
            many.alternatives.clear();
            r.alternatives.add(terms(call(many)));
            r.alternatives.add(new ArrayList<>());
        }
        else
        {
            grammar.rules.remove(p.tail().name);
        }
        many.alternatives.add(terms(p.item()));
        many.alternatives.add(p.separator() == null ? terms(call(many), p.item()) : terms(call(many), p.separator(), p.item()));
    }

    private static List<Term> terms(Term... terms)
    {
        return new ArrayList<>(List.of(terms));
    }

    private static Term call(Rule r)
    {
        Term t = Term.call(r.name);
        t.mark = "-";
        return t;
    }

    /** The rules that can be inside themselves over the same characters: they call each other with
     * only what can be empty around the call. */
    private Set<String> findLoops()
    {
        Set<String> nullable = new HashSet<>();
        for (boolean changed = true; changed; )
        {
            changed = false;
            for (Rule r : grammar.rules.values())
            {
                if (r.alternatives.stream().anyMatch(a -> a.stream().allMatch(t -> isEmpty(t, nullable)))) changed |= nullable.add(r.name);
            }
        }
        Map<String, Set<String>> inside = new HashMap<>();
        for (Rule r : grammar.rules.values())
        {
            Set<String> called = new HashSet<>();
            for (List<Term> a : r.alternatives)
            {
                long not_empty = a.stream().filter(t -> !isEmpty(t, nullable)).count();
                for (Term t : a)
                {
                    if (t.ref != null && not_empty == (isEmpty(t, nullable) ? 0 : 1)) called.add(t.ref);
                }
            }
            inside.put(r.name, called);
        }
        Set<String> loops = new HashSet<>();
        for (Rule r : grammar.rules.values())
        {
            if (!IXMLGrammar.isGenerated(r.name)) continue;
            Set<String> seen = new HashSet<>();
            List<String> todo = new ArrayList<>(inside.get(r.name));
            while (!todo.isEmpty())
            {
                String name = todo.remove(todo.size() - 1);
                if (seen.add(name)) todo.addAll(inside.get(name));
            }
            if (seen.contains(r.name)) loops.add(r.name);
        }
        return loops;
    }

    private static boolean isEmpty(Term t, Set<String> nullable)
    {
        return t.ref != null ? nullable.contains(t.ref) : t.chars == null;
    }

    private void merge()
    {
        for (String name : findLoops()) use.put(name, name);
        for (Rule r : grammar.rules.values())
        {
            if (IXMLGrammar.isGenerated(r.name)) find(r.name);
        }
        for (Rule r : grammar.rules.values())
        {
            for (List<Term> alternative : r.alternatives)
            {
                for (Term t : alternative)
                {
                    if (t.ref != null) t.ref = use.getOrDefault(t.ref, t.ref);
                }
            }
        }
    }

    /** The rule to use for a generated rule. A generated rule only calls itself, named rules and
     * the generated rules for what is inside it, so this ends. */
    private String find(String name)
    {
        String known = use.get(name);
        if (known != null) return known;
        List<Object> content = new ArrayList<>();
        int[] priorities = grammar.rules.get(name).priorities;
        if (priorities != null) content.add(Arrays.toString(priorities));
        for (List<Term> alternative : grammar.rules.get(name).alternatives)
        {
            content.add("|");
            for (Term t : alternative)
            {
                content.add(t.mark);
                if (t.ref != null)
                {
                    String called = t.ref.equals(name) ? "itself" : IXMLGrammar.isGenerated(t.ref) ? find(t.ref) : t.ref;
                    content.add(List.of("call", called, t.alias));
                }
                else if (t.chars != null) content.add(List.of("chars", t.chars, t.chars_text == null ? "" : t.chars_text));
                else if (t.insertion != null) content.add(List.of("insertion", t.insertion));
                else content.add(List.of("not", t.not));
            }
        }
        String same = first.putIfAbsent(content, name);
        use.put(name, same == null ? name : same);
        return use.get(name);
    }
}
