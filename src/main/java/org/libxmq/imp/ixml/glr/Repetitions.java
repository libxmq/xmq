/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.ixml.IXMLGrammar.Rule;
import org.libxmq.imp.ixml.IXMLGrammar.Term;

/**
 * Prepare the generated rules of a grammar (|0, |1, ... for repetitions, options and groups) for
 * the LALR tables. They are hidden, so this does not change the trees.
 *
 * - IXMLGrammar writes the repetition x* right recursive, |0 = x, |0 | ., which suits the
 *   LL(*) parsers. An LR parser then has every x on its stack until the last one is read, and
 *   each place where the repetition may end costs a walk over all of them. Left recursive,
 *   |0 = |0, x | ., the stack does not grow, and each x is a single step.
 * - Generated rules with the same content become one rule. Two rules that both start with
 *   [' ']* then share the states for it, and there is nothing to choose between.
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
        for (Rule r : grammar.rules.values()) makeLeftRecursive(r);
        new Repetitions(grammar).merge();
    }

    /** |0 = x, |0 | . becomes |0 = |0, x | . */
    private static void makeLeftRecursive(Rule r)
    {
        if (!IXMLGrammar.isGenerated(r.name) || r.alternatives.size() != 2 || !r.alternatives.get(1).isEmpty()) return;
        List<Term> turn = r.alternatives.get(0);
        if (turn.size() < 2 || !r.name.equals(turn.get(turn.size() - 1).ref)) return;
        List<Term> left = new ArrayList<>(turn);
        left.add(0, left.remove(left.size() - 1));
        r.alternatives.set(0, left);
    }

    private void merge()
    {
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
