/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

import org.libxmq.imp.ixml.glr.Grammar.Production;

/**
 * Choose among the alternatives of the nodes in a forest, for a grammar with priorities, costs or
 * =*, or when all parses are wanted. The rules are those of prune_alternatives in C:
 *
 * - The alternatives with the highest priority are the best, {[xmq prefer]}, and among them those
 *   with the lowest cost. The cost of an alternative is the cost of its rule, the number of &lt;
 *   in =&lt;, and of everything inside it. Several best alternatives are an ambiguity, all are kept.
 * - A rule with =* keeps all its alternatives, but only the cheapest way to split the input for
 *   each. It costs as much as the cheapest one.
 * - Without priorities and costs an ambiguity of another rule keeps a single alternative, unless
 *   all parses are wanted.
 *
 * Each node is done once, after its children, so the time does not depend on the number of trees,
 * which can grow exponentially with the input.
 *
 * A grammar with a loop, a = a | 'x', gives a node that is inside itself. The nodes of a loop
 * all match the same characters. As in C a production is never used inside itself over the same
 * characters, an alternative that can only do that is dead and is dropped. So what such a node
 * can be depends on the productions around it, and it is copied for each set of them.
 */
final class Chooser
{
    /** The cost of a node where every alternative goes round a loop. */
    private static final int DEAD = Integer.MAX_VALUE;

    private final Forest forest;
    /** Keep all alternatives that are as good as the best one, not a single one. */
    private final boolean keep_all;

    // For each production: the number of calls, the cost, the priority, and if its rule has =*.
    private final int[] calls, rule_cost, priority;
    private final boolean[] packed;

    // For each node: the first alternative that is kept, and the cost.
    private int[] first, cost;
    /** For each kept alternative the next one, or -1. */
    private int[] next;
    /** For each node: several alternatives are as good, and that is not what =* is for. */
    private boolean[] ambiguous;
    /** For each node: there is a loop inside it that costs nothing. */
    private boolean[] loop;

    // Tarjan's algorithm: the order the nodes were visited in from 1, DONE when it is done, and
    // the lowest order that can be reached from the node.
    private static final int DONE = Integer.MAX_VALUE;
    private int[] order, low;
    /** The loop that a node is part of, 0 for none. */
    private int[] loop_of;
    private int num_loops;

    /** The alternatives of the node being done, each with its cost. */
    private int[] list = new int[16];
    private int count;

    /** In a loop: the productions around the node, outermost first. */
    private int[] around = new int[16];
    private int num_around;
    /** The nodes made for the loop being done: the productions around it and the node, to the copy. */
    private final Map<List<Integer>, Integer> copies = new HashMap<>();
    /** The copies where every alternative is already around it. */
    private final Set<Integer> blocked = new HashSet<>();

    /** Choose.
     * @param grammar the grammar
     * @param forest the result of the parse, nodes are added for loops
     * @param all_parses keep all parses of an ambiguity */
    Chooser(Grammar grammar, Forest forest, boolean all_parses)
    {
        this.forest = forest;
        int n = grammar.productions.size();
        calls = new int[n];
        rule_cost = new int[n];
        priority = new int[n];
        packed = new boolean[n];
        boolean decides = false;
        for (Production p : grammar.productions)
        {
            calls[p.number] = (int)p.symbols.stream().filter(s -> s instanceof Grammar.Call).count();
            rule_cost[p.number] = p.rule.cost;
            priority[p.number] = p.priority;
            packed[p.number] = p.rule.packed;
            decides |= p.rule.cost != 0 || p.priority != 0;
        }
        keep_all = decides || all_parses;

        int size = forest.size();
        first = new int[size];
        cost = new int[size];
        next = new int[size];
        ambiguous = new boolean[size];
        loop = new boolean[size];
        order = new int[size];
        low = new int[size];
        loop_of = new int[size];
        chooseUnambiguous();
        if (order[forest.root] == 0) visit(forest.root);
        order = low = loop_of = null;
    }

    /** Is there a loop in the parse that costs nothing? Then there are infinitely many trees.
     * @return true if there is */
    boolean hasLoop()
    {
        return loop[forest.root];
    }

    /** The first alternative to write for a node.
     * @param node the node
     * @return the alternative */
    int first(int node)
    {
        return first[node];
    }

    /** The next alternative to write.
     * @param alternative the alternative
     * @return the alternative, or -1 if there are no more */
    int next(int alternative)
    {
        return next[alternative];
    }

    /** Is the node ambiguous? The alternatives of a rule with =* are not an ambiguity.
     * @param node the node
     * @return true if it is */
    boolean isAmbiguous(int node)
    {
        return ambiguous[node];
    }

    /** Do the nodes without any ambiguity inside them, which are most of them. Their children
     * have lower numbers, so they can be done in order. */
    private void chooseUnambiguous()
    {
        for (int node = 0, size = forest.size(); node < size; node++)
        {
            if (forest.nextAlternative(node) >= 0) continue;
            int p = forest.production(node), n = calls[p], sum = rule_cost[p];
            boolean done = true;
            int last_cost = 0;
            for (int i = 0; i < n && done; i++)
            {
                int child = forest.child(node, i);
                done = child < node && order[child] == DONE;
                if (done) sum += last_cost = cost[child];
            }
            if (!done) continue;
            int repeats = forest.repeats(node, n);
            // The rounds cost the same. Each has the first child of the next one inside it.
            if (repeats > 1) sum += (repeats - 1) * (rule_cost[p] + (n > 1 ? last_cost : 0));
            order[node] = DONE;
            cost[node] = sum;
            first[node] = node;
            next[node] = -1;
        }
    }

    /** Do the other nodes that can be reached from the root, children first. The nodes that can reach
     * each other, a loop, are found with Tarjan's algorithm and are done together. It has a stack
     * of its own since the forest is as deep as the input is long. */
    private void visit(int root)
    {
        // The node, the alternative and the child to look at next.
        int[] node_stack = new int[256], alternative_stack = new int[256], child_stack = new int[256];
        int[] waiting = new int[256];
        int top = -1, num_waiting = 0, visited = 0;
        int enter = root;
        while (true)
        {
            if (enter >= 0)
            {
                if (++top == node_stack.length)
                {
                    node_stack = Arrays.copyOf(node_stack, top * 2);
                    alternative_stack = Arrays.copyOf(alternative_stack, top * 2);
                    child_stack = Arrays.copyOf(child_stack, top * 2);
                }
                node_stack[top] = alternative_stack[top] = enter;
                child_stack[top] = 0;
                order[enter] = low[enter] = ++visited;
                if (num_waiting == waiting.length) waiting = Arrays.copyOf(waiting, num_waiting * 2);
                waiting[num_waiting++] = enter;
                enter = -1;
            }
            int node = node_stack[top], a = alternative_stack[top];
            if (a >= 0)
            {
                int i = child_stack[top]++;
                if (i == calls[forest.production(a)])
                {
                    alternative_stack[top] = forest.nextAlternative(a);
                    child_stack[top] = 0;
                    continue;
                }
                int child = forest.child(a, i);
                if (order[child] == 0) enter = child;
                else low[node] = Math.min(low[node], order[child]);
                continue;
            }
            top--;
            if (low[node] == order[node])
            {
                // This node, and those that wait after it, can reach each other.
                int from = num_waiting;
                while (waiting[--from] != node) { }
                if (num_waiting - from == 1 && !isInItself(node))
                {
                    choose(node);
                }
                else
                {
                    num_loops++;
                    for (int i = from; i < num_waiting; i++) loop_of[waiting[i]] = num_loops;
                    for (int i = from; i < num_waiting; i++) unroll(waiting[i]);
                    copies.clear();
                    blocked.clear();
                }
                for (int i = from; i < num_waiting; i++) order[waiting[i]] = DONE;
                num_waiting = from;
            }
            if (top < 0) return;
            if (order[node] != DONE) low[node_stack[top]] = Math.min(low[node_stack[top]], low[node]);
        }
    }

    private boolean isInItself(int node)
    {
        for (int a = node; a >= 0; a = forest.nextAlternative(a))
        {
            for (int i = calls[forest.production(a)] - 1; i >= 0; i--)
            {
                if (forest.child(a, i) == node) return true;
            }
        }
        return false;
    }

    /** Do a node that is not in a loop. */
    private void choose(int node)
    {
        count = 0;
        boolean with_loop = false;
        for (int a = node; a >= 0; a = forest.nextAlternative(a))
        {
            int p = forest.production(a), sum = rule_cost[p], repeats = forest.repeats(a, calls[p]);
            for (int i = calls[p] - 1; i >= 0; i--)
            {
                int child = forest.child(a, i);
                with_loop |= loop[child];
                sum = add(sum, cost[child]);
            }
            // As in chooseUnambiguous. The repeated child is a character, it can not be dead.
            if (repeats > 1) sum = add(sum, (repeats - 1) * (rule_cost[p] + (calls[p] > 1 ? cost[forest.child(a, 1)] : 0)));
            addToList(a, sum);
        }
        keepBest(node, with_loop);
    }

    /** Do a node in a loop, inside the productions in around.
     * @return the node to use there, a copy unless there are none around */
    private int unroll(int node)
    {
        int[] key = Arrays.copyOf(around, num_around + 1);
        key[num_around] = node;
        Arrays.sort(key, 0, num_around);
        List<Integer> k = Arrays.stream(key).boxed().toList();
        Integer known = copies.get(k);
        if (known != null) return known;

        boolean with_loop = false, only_loops = true;
        // The new alternatives: the one that is copied, the cost, and the children.
        List<int[]> alternatives = new ArrayList<>();
        for (int a = node; a >= 0; a = forest.nextAlternative(a))
        {
            int p = forest.production(a);
            int outer = num_around - 1;
            while (outer >= 0 && around[outer] != p) outer--;
            if (outer >= 0)
            {
                // Going round once more repeats these productions. If that costs something it is
                // never the best tree.
                int round = 0;
                for (int i = outer; i < num_around; i++) round += rule_cost[around[i]];
                with_loop |= round == 0;
                continue;
            }
            if (num_around == around.length) around = Arrays.copyOf(around, num_around * 2);
            around[num_around++] = p;
            int[] alternative = new int[calls[p] + 2];
            int sum = rule_cost[p];
            only_loops = false;
            for (int i = calls[p] - 1; i >= 0; i--)
            {
                int child = forest.child(a, i);
                if (loop_of[child] == num_loops) child = unroll(child);
                with_loop |= loop[child];
                sum = add(sum, cost[child]);
                alternative[i + 2] = child;
                // C goes from the last child to the first, and does not look for loops before one
                // that only goes round.
                if (blocked.contains(child)) break;
            }
            num_around--;
            alternative[0] = a;
            alternative[1] = sum;
            if (sum != DEAD) alternatives.add(alternative);
        }

        // Without any alternative it is a node that is dead.
        int copy = forest.size();
        if (alternatives.isEmpty()) forest.add(forest.production(node), forest.from(node));
        count = 0;
        for (int[] alternative : alternatives)
        {
            addToList(forest.add(forest.production(alternative[0]), forest.from(alternative[0])), alternative[1]);
            for (int i = 2; i < alternative.length; i++) forest.addChild(alternative[i]);
        }
        grow();
        // The nodes outside the loop use the node itself.
        if (num_around == 0) copy = node;
        keepBest(copy, with_loop);
        copies.put(k, copy);
        if (only_loops) blocked.add(copy);
        return copy;
    }

    private static int add(int a, int b)
    {
        return a == DEAD || b == DEAD ? DEAD : a + b;
    }

    /** Make room for the nodes added to the forest. */
    private void grow()
    {
        if (forest.size() <= first.length) return;
        int size = Math.max(forest.size(), first.length * 2);
        first = Arrays.copyOf(first, size);
        cost = Arrays.copyOf(cost, size);
        next = Arrays.copyOf(next, size);
        ambiguous = Arrays.copyOf(ambiguous, size);
        loop = Arrays.copyOf(loop, size);
    }

    /** Add an alternative of the node being done, unless it is dead. */
    private void addToList(int alternative, int sum)
    {
        if (sum == DEAD) return;
        if (count + 2 > list.length) list = Arrays.copyOf(list, list.length * 2);
        list[count++] = alternative;
        list[count++] = sum;
    }

    /** Keep the best alternatives in the list as those of the node. */
    private void keepBest(int node, boolean with_loop)
    {
        loop[node] = with_loop;
        if (count == 0)
        {
            cost[node] = DEAD;
            return;
        }
        int best = 0;
        for (int i = 2; i < count; i += 2)
        {
            if (isBetter(i, best)) best = i;
        }
        cost[node] = list[best + 1];
        first[node] = list[best];
        next[list[best]] = -1;
        if (count == 2) return;

        boolean is_packed = packed[forest.production(list[0])];
        if (!is_packed && !keep_all)
        {
            ambiguous[node] = true;
            return;
        }
        Integer[] kept = new Integer[count / 2];
        int n = 0;
        for (int i = 0; i < count; i += 2)
        {
            if (is_packed || !isBetter(best, i)) kept[n++] = i;
        }
        if (n == 1) return;
        Arrays.sort(kept, 0, n, this::compare);
        int last = -1;
        for (int k = 0; k < n; k++)
        {
            int i = kept[k], a = list[i];
            if (is_packed && last >= 0 && forest.production(last) == forest.production(a))
            {
                // Another way to split the input for the same alternative of =*.
                if (list[i + 1] > list[kept[k - 1] + 1])
                {
                    // It costs more, and so do the others after it.
                    while (k + 1 < n && forest.production(list[kept[k + 1]]) == forest.production(a)) k++;
                    continue;
                }
                ambiguous[node] = true;
                if (!keep_all) continue;
            }
            if (last < 0) first[node] = a;
            else next[last] = a;
            next[a] = -1;
            last = a;
        }
        if (!is_packed) ambiguous[node] = true;
    }

    /** Is the alternative at i in the list better than the one at j? */
    private boolean isBetter(int i, int j)
    {
        int a = priority[forest.production(list[i])], b = priority[forest.production(list[j])];
        return a != b ? a > b : list[i + 1] < list[j + 1];
    }

    /** The order of the alternatives in the result: as in the grammar, then the cheapest, then by
     * where the calls start. */
    private int compare(int i, int j)
    {
        int a = list[i], b = list[j], p = forest.production(a);
        if (p != forest.production(b)) return Integer.compare(p, forest.production(b));
        if (list[i + 1] != list[j + 1]) return Integer.compare(list[i + 1], list[j + 1]);
        for (int k = 0; k < calls[p]; k++)
        {
            int c = Integer.compare(forest.from(forest.child(a, k)), forest.from(forest.child(b, k)));
            if (c != 0) return c;
        }
        return 0;
    }
}
