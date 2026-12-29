/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.earley;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.Deque;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

import org.libxmq.imp.ixml.glr.Grammar.Call;
import org.libxmq.imp.ixml.glr.Grammar.Chars;
import org.libxmq.imp.ixml.glr.Grammar.Production;
import org.libxmq.imp.ixml.glr.Grammar.Rule;
import org.libxmq.imp.ixml.glr.Grammar.Symbol;
import org.libxmq.imp.ixml.glr.Grammar;

/**
 * Compose the parse tree from a chart that accepted the input.
 *
 * The chart only says which items were alive where. The tree is found by
 * working backwards from the complete start item in the last set:
 *
 * A rule A matched the input from..to if the set at to has the complete item
 * (A → x y z ·, from). To find its children, take the symbols from the last
 * one backwards. The last symbol z ends at to. If z is a terminal it starts at
 * to-1. If z is a rule it starts at some mid, where z matched mid..to, and the
 * symbols before it, x y, matched from..mid. That is true exactly when the set
 * at mid has the item (A → x y · z, from). Then continue with y, ending at mid.
 *
 * When there is more than one way, a production or a split point, the one with
 * the lowest cost wins. The cost of a tree is the sum of the costs of its
 * rules (ixml rule =&lt; ...). If two ways have the same lowest cost the tree is
 * ambiguous, and the first one found is used: productions in grammar order
 * and, for a split, the shortest match of the earlier symbols.
 *
 * A grammar with a cycle, eg A = A | 'a', has infinitely many trees. A rule
 * that is already being composed over the same span is skipped, so the trees
 * without the cycle remain.
 *
 * The results are remembered, each rule over each span is composed once.
 *
 * The steps record the order in which the nodes are added: top-down, from the
 * start rule, and the last symbol of a production first. See steps().
 */
public final class TreeBuilder
{
    private final Chart chart;
    private final Grammar grammar;

    /** A rule over a span of the input. */
    private record RuleSpan(Rule rule, int from, int to) { }
    /** The first count symbols of a production over a span of the input. */
    private record PrefixSpan(Production production, int count, int from, int to) { }

    /** The best tree for a rule over a span, absent if not composed yet, null if none exists. */
    private final Map<RuleSpan, Tree> best_rule = new HashMap<>();
    /** The best children for a production prefix over a span, null if none exists. */
    private final Map<PrefixSpan, Children> best_prefix = new HashMap<>();
    /** The rules being composed right now, to break cycles. */
    private final Set<RuleSpan> in_progress = new HashSet<>();

    /**
     * A node added to the tree: a production over a span of the input.
     *
     * @param step the nodes are numbered 1, 2, ... in the order they are added
     * @param parent the step of the parent node, 0 for the root
     * @param production the production
     * @param from the input position where the node starts
     * @param to the input position after the node
     * @param cost the cost of the node with its children
     * @param chosen true if the node is in the final tree
     * @param tree_parent the step of the parent in the final tree, 0 for the root or if not
     *        chosen. A node is composed once, for its first parent, and can be used by another.
     */
    public record Step(int step, int parent, Production production, int from, int to, int cost, boolean chosen,
                       int tree_parent) { }

    /** A production over a span, a node is composed once for each. */
    private record Node(Production production, int from, int to) { }

    /** The productions that composed a tree, numbered when they were started. */
    private final List<Step> composed = new ArrayList<>();
    /** The parent of every started production, also of those that composed nothing. */
    private final Map<Integer, Integer> parent_of = new HashMap<>();
    /** The productions being composed right now, the innermost first. */
    private final Deque<Integer> composing = new ArrayDeque<>();
    private int num_started;
    /** The tree from build(). */
    private Tree result;

    /** The children found for a prefix of a production: the trees, their total cost,
     * and whether a tie was found. */
    private record Children(List<Tree> trees, int cost, boolean ambiguous)
    {
        static final Children NONE = new Children(List.of(), 0, false);

        Children plus(Tree t)
        {
            List<Tree> l = new ArrayList<>(trees);
            l.add(t);
            return new Children(l, cost + t.cost(), ambiguous || t.ambiguous());
        }
    }

    /** Create a builder for an accepted chart.
     * @param chart the chart, after EarleyParser.removeForbiddenByNots
     * @param grammar the grammar */
    public TreeBuilder(Chart chart, Grammar grammar)
    {
        this.chart = chart;
        this.grammar = grammar;
    }

    /** Compose the tree of the whole input.
     * @return the tree of the start rule, or null if there is none */
    public Tree build()
    {
        result = best(grammar.start, 0, chart.length());
        return result;
    }

    /**
     * The nodes in the order they were added, numbered 1, 2, ... Every production
     * that was tried and composed a tree is a node, also one that lost on cost,
     * like the alternatives that yaep composes. A rule over a span is only composed
     * once, so a node that is used again is not added again.
     *
     * @return the steps, call build() first
     */
    public List<Step> steps()
    {
        // Number them 1, 2, ... without the productions that composed nothing.
        List<Step> sorted = new ArrayList<>(composed);
        sorted.sort(Comparator.comparingInt(Step::step));
        Map<Integer, Integer> renumbered = new HashMap<>();
        renumbered.put(0, 0);
        for (Step s : sorted) renumbered.put(s.step(), renumbered.size());
        List<Step> steps = new ArrayList<>();
        for (Step s : sorted)
        {
            int parent = s.parent();
            while (!renumbered.containsKey(parent)) parent = parent_of.get(parent);
            steps.add(new Step(renumbered.get(s.step()), renumbered.get(parent), s.production(), s.from(), s.to(), s.cost(),
                               false, 0));
        }
        // Mark the nodes of the final tree, with their parent in it.
        Map<Node, Integer> step_of = new HashMap<>();
        for (Step s : steps) step_of.put(new Node(s.production(), s.from(), s.to()), s.step());
        Map<Integer, Integer> tree_parent_of = new HashMap<>();
        if (result != null) addChosen(result, 0, step_of, tree_parent_of);
        steps.replaceAll(s -> tree_parent_of.containsKey(s.step())
                         ? new Step(s.step(), s.parent(), s.production(), s.from(), s.to(), s.cost(), true,
                                    tree_parent_of.get(s.step()))
                         : s);
        return steps;
    }

    /** Add the steps of the rule nodes of the tree to tree_parent_of, with the step of their parent. */
    private static void addChosen(Tree node, int parent, Map<Node, Integer> step_of, Map<Integer, Integer> tree_parent_of)
    {
        if (!node.isRule()) return;
        if (!node.alternatives().isEmpty())
        {
            for (Tree t : node.alternatives()) addChosen(t, parent, step_of, tree_parent_of);
            return;
        }
        int step = step_of.get(new Node(node.production(), node.from(), node.to()));
        tree_parent_of.putIfAbsent(step, parent);
        for (Tree child : node.children()) addChosen(child, step, step_of, tree_parent_of);
    }

    /** The best tree for the rule matching from..to, or null. */
    private Tree best(Rule rule, int from, int to)
    {
        RuleSpan key = new RuleSpan(rule, from, to);
        if (best_rule.containsKey(key)) return best_rule.get(key);
        if (!in_progress.add(key)) return null; // A cycle, try the other ways.

        Tree best = null;
        boolean tie = false;
        List<Tree> parses = new ArrayList<>(); // All of them, for a controlled ambiguity (=*).
        for (Production p : rule.productions)
        {
            int n = p.symbols.size();
            if (!chart.set(to).contains(new Item(p, n, from))) continue;
            int step = ++num_started;
            int parent = composing.isEmpty() ? 0 : composing.peek();
            parent_of.put(step, parent);
            composing.push(step);
            Children c = prefix(p, n, from, to);
            composing.pop();
            if (c == null) continue;
            Tree candidate = Tree.rule(p, c.trees(), from, to, rule.cost + c.cost(), c.ambiguous());
            composed.add(new Step(step, parent, p, from, to, candidate.cost(), false, 0));
            if (rule.packed) parses.add(candidate);
            if (best == null || candidate.cost() < best.cost())
            {
                best = candidate;
                tie = false;
            }
            else if (candidate.cost() == best.cost())
            {
                tie = true;
            }
        }
        if (parses.size() > 1) best = Tree.packed(parses);
        else if (best != null && tie) best = Tree.rule(best.production(), best.children(), from, to, best.cost(), true);

        in_progress.remove(key);
        best_rule.put(key, best);
        return best;
    }

    /** The best children for the first count symbols of the production matching
     * from..to, or null. The set at to has the item (p, count, from). */
    private Children prefix(Production p, int count, int from, int to)
    {
        if (count == 0) return from == to ? Children.NONE : null;
        PrefixSpan key = new PrefixSpan(p, count, from, to);
        if (best_prefix.containsKey(key)) return best_prefix.get(key);

        Symbol last = p.symbols.get(count - 1);
        Item before = new Item(p, count - 1, from); // The item before the dot moved over last.
        Children best = null;

        if (last.isZeroWidth())
        {
            // An insertion or a not, it ends where it starts.
            if (chart.set(to).contains(before))
            {
                Children c = prefix(p, count - 1, from, to);
                if (c != null) best = c.plus(Tree.zeroWidth(last, to));
            }
        }
        else if (last instanceof Chars chars)
        {
            // A terminal matched the code point just before to.
            int at = to - 1;
            if (at >= from && chars.matchesToken(chart.token(at)) && chart.set(at).contains(before))
            {
                Children c = prefix(p, count - 1, from, at);
                if (c != null) best = c.plus(Tree.character(last, chart.codepoint(at), at));
            }
        }
        else
        {
            // A rule matched mid..to, try each mid, shortest earlier symbols first.
            Rule called = ((Call)last).rule();
            boolean tie = false;
            for (int mid = from; mid <= to; mid++)
            {
                if (!chart.set(mid).contains(before)) continue;
                Tree child = best(called, mid, to);
                if (child == null) continue;
                Children c = prefix(p, count - 1, from, mid);
                if (c == null) continue;
                Children candidate = c.plus(child.as(last));
                if (best == null || candidate.cost() < best.cost())
                {
                    best = candidate;
                    tie = false;
                }
                else if (candidate.cost() == best.cost())
                {
                    tie = true;
                }
            }
            if (best != null && tie) best = new Children(best.trees(), best.cost(), true);
        }

        best_prefix.put(key, best);
        return best;
    }
}
