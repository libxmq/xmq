/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.TreeSet;

import org.libxmq.imp.ixml.IXMLGrammar;

/**
 * Parse one input with the tables of a grammar.
 *
 * For each character the table tells to read it (shift) or that a production ends before it
 * (reduce). A production that ends is replaced on the stack by its left hand side, and becomes
 * a node in the forest.
 *
 * Where the table has several actions (a conflict) all of them are followed at the same time.
 * Their stacks are kept together as a graph (a shared stack, Tomita): readings that get to the
 * same state at the same position are one node again, with an edge to each stack below it. So
 * the work does not double with every conflict. A reading that turns out to be wrong ends when
 * the table has no action for it. The input is rejected when none is left.
 *
 * There are two ways to go over a character:
 * - parseOne, plain LR while there is a single reading. When the character is read, the nodes
 *   above the top of the stack are free and are used again.
 * - parseAll, when there is a conflict, or when a reduction goes below a node with
 *   several edges. It does all the reductions before the character, also those that parseOne
 *   had done. When all but one of the readings have ended, parseOne takes over.
 *
 * parseOne reads a run of characters of a repetition, eg a comment, in a loop of its own, readRun.
 *
 * A production can end over an edge that is added later at the same position, when rules match
 * the empty input. Then its reduction is done again for the paths with the new edge, as
 * shown by Nozohoor-Farshi (1991).
 */
final class GlrParser
{
    /** The nodes, complete if the input was accepted. */
    final Forest forest;
    /** The code point position where the input was rejected, or where it is not valid UTF-8. */
    int position;
    /** The byte offset of position. */
    int offset;
    /** True if the parse stopped at a byte that is not valid UTF-8. */
    boolean invalid_utf8;

    /** The number of reductions in a row that do not go further down the stack, before parseOne
     * takes it for a loop. */
    private static final int MAX_STUCK = 50;

    private final Tables tables;
    private final int[] action, conflicts, length, left;
    private final int columns;
    private final Tables.Run[] runs;
    private final byte[] buf;
    private final int start, stop;
    /** The class of the character at the offset, and the number of bytes of the character. */
    private int look, look_bytes;

    // The nodes of the shared stack. Most have one edge, which is stored with the node.
    private int[] state = new int[256];
    /** The byte offset where the node was made. */
    private int[] level = new int[256];
    /** The edge: the node below, and the node in the forest for the symbol between them, or -1 for
     * a character or a not. */
    private int[] below = new int[256], symbol = new int[256];
    /** The first of the further edges, or -1. */
    private int[] more = new int[256];
    private int num_nodes;
    /** The nodes before this one stay. The others are a plain stack that parseOne can use again. */
    private int num_kept;

    // The further edges.
    private int[] edge_below = new int[64], edge_symbol = new int[64], edge_next = new int[64];
    private int num_edges;

    // The nodes at the current position in parseAll.
    private int[] top = new int[16];
    private int num_top;
    /** For each top node: its reductions have been done, and another top node has an edge to it. */
    private boolean[] reduced = new boolean[16], is_below_top = new boolean[16];
    /** The index in top for each state, if stamp_of_state is the stamp of the position. */
    private final int[] top_of_state, stamp_of_state;
    private int stamp;
    /** Edges added to a top node that already existed, with the index of the node. */
    private int[] added_edge = new int[16], added_top = new int[16];
    private int num_added;
    /** The top nodes for the next position. */
    private int[] next_top = new int[16];

    /** The further edges added by reductions at the current position, a hash table of the two nodes. */
    private long[] pairs = new long[64];
    private int[] pair_stamp = new int[64];
    private int num_pairs;

    /** The nodes of the forest that end at the current position, a hash table on the left hand side
     * and the start. */
    private int[] found = new int[64], found_stamp = new int[64];
    private int num_found;
    /** The alternatives of the forest that end at the current position, a hash table. */
    private int[] alternatives = new int[64], alternative_hash = new int[64], alternative_stamp = new int[64];
    private int num_alternatives;

    /** When the input is rejected: the stacks at the position, before any reductions there. */
    private int[] rejected_top;
    /** Do the reductions for any next character, see findExpected. */
    private boolean any_character;

    // The path of a reduction: for each symbol the edge to try next, and the symbol.
    private int[] path_node = new int[16], path_edge = new int[16], path_symbol = new int[16];

    GlrParser(Tables tables, byte[] buf, int start, int stop)
    {
        this.tables = tables;
        forest = new Forest(stop - start);
        this.buf = buf;
        this.start = start;
        this.stop = stop;
        action = tables.action;
        conflicts = tables.conflicts;
        length = tables.length;
        left = tables.left;
        columns = tables.classes.count;
        runs = tables.runs;
        top_of_state = new int[tables.num_states];
        stamp_of_state = new int[tables.num_states];
    }

    /** Parse the input.
     * @return true if the input was accepted */
    boolean parse()
    {
        offset = start;
        position = 0;
        int node = newNode(0, -1, -1);
        while (node >= 0)
        {
            node = parseOne(node);
            if (node >= 0) node = parseAll(node);
        }
        return forest.root >= 0;
    }

    /** Find the class of the character at the offset.
     * @return false if it is not valid UTF-8 */
    private boolean look()
    {
        if (offset >= stop)
        {
            look = tables.classes.end_of_input;
            look_bytes = 0;
            return true;
        }
        int b = buf[offset];
        if (b >= 0)
        {
            look = tables.classes.classOf(b);
            look_bytes = 1;
            return true;
        }
        int d = Utf8.decode(buf, offset, stop);
        if (d < 0)
        {
            invalid_utf8 = true;
            return false;
        }
        look = tables.classes.classOf(Utf8.codepoint(d));
        look_bytes = Utf8.length(d);
        return true;
    }

    /** Parse with a single reading, as long as there is one.
     * @param node the top of the stack
     * @return the top of the stack at a position that needs parseAll, before its reductions, or
     *         -1 at the end: the input is accepted (forest.root is set) or rejected */
    private int parseOne(int node)
    {
        num_kept = num_nodes;
        while (true)
        {
            if (!look()) return -1;
            // To go back here if parseAll is needed.
            int first = node;
            long forest_mark = forest.mark();
            int lowest = Integer.MAX_VALUE, stuck = 0;
            while (true)
            {
                int a = action[state[node] * columns + look];
                if ((a & 3) == Tables.CONFLICT)
                {
                    a = onlyAction(a >> 2);
                    if (a == Tables.CONFLICT) return goBack(first, forest_mark);
                }
                if (a == 0) return reject(first, forest_mark);
                int value = a >> 2;
                if ((a & 3) == Tables.SHIFT)
                {
                    Tables.Run run = runs[state[node]];
                    if (run != null && run.shift == a && more[node] < 0) node = readRun(run, node);
                    offset += look_bytes;
                    position++;
                    num_nodes = Math.max(num_kept, node + 1);
                    node = newNode(value, node, -1);
                    break;
                }
                if (value == tables.accept_production)
                {
                    forest.root = symbol[node];
                    return -1;
                }
                if (isForbidden(value)) return reject(first, forest_mark);

                // Go down to where the production started.
                int down = node, n = length[value];
                if (path_symbol.length < n) growPath(n);
                for (int i = n - 1; i >= 0; i--)
                {
                    if (more[down] >= 0) return goBack(first, forest_mark);
                    path_symbol[i] = symbol[down];
                    down = below[down];
                }
                // A loop in the grammar, eg s = !'x', s | 'a'. can go on forever. In parseAll that
                // is a node with an edge to itself.
                if (down < lowest)
                {
                    lowest = down;
                    stuck = 0;
                }
                else if (++stuck > MAX_STUCK)
                {
                    return goBack(first, forest_mark);
                }
                int s = value < tables.accept_production ? addToForest(value, down, n) : -1;
                node = newNode(tables.goTo(state[down], left[value]), down, s);
            }
        }
    }

    /** Read the characters of a run, all but the last. For each of them the parser would go round and
     * come back to the same state, with one more node in the forest. Here they get a single
     * node, with the number of characters. The last one can be followed by something else, so it
     * is left to parseOne.
     * @param run the run of the state of the node
     * @param node the top of the stack, the character at the offset is of the run
     * @return the top of the stack before the last character, look is that character */
    private int readRun(Tables.Run run, int node)
    {
        boolean[] stays = run.stays;
        CharClasses classes = tables.classes;
        int from = offset, count = 0;
        while (true)
        {
            int next = offset + look_bytes;
            if (next >= stop) break;
            int b = buf[next], c, length = 1;
            if (b >= 0)
            {
                c = classes.classOf(b);
            }
            else
            {
                int d = Utf8.decode(buf, next, stop);
                // parseOne finds the error again.
                if (d < 0) break;
                c = classes.classOf(Utf8.codepoint(d));
                length = Utf8.length(d);
            }
            if (!stays[c]) break;
            offset = next;
            look = c;
            look_bytes = length;
            count++;
        }
        if (count == 0) return node;
        position += count;

        int down = below[node];
        // The characters of a rule all have the same node, only its production matters.
        int item = run.item >= 0 ? forest.add(run.item, from) : -1;
        int s = forest.add(run.production, level[down]);
        forest.addChild(symbol[node]);
        if (item >= 0) forest.addChild(item);
        if (count > 1) forest.addChild(count);
        num_nodes = Math.max(num_kept, node);
        return newNode(state[node], down, s);
    }

    /** Forget the reductions at this position.
     * @param first the top of the stack before them
     * @param forest_mark the size of the forest before them
     * @return first */
    private int goBack(int first, long forest_mark)
    {
        num_nodes = first + 1;
        forest.goBack(forest_mark);
        return first;
    }

    /** The input is rejected by parseOne.
     * @return -1 */
    private int reject(int first, long forest_mark)
    {
        rejected_top = new int[] { goBack(first, forest_mark) };
        return -1;
    }

    /** After a rejected input: find what could have come at the position, instead of the character
     * that is there. The reductions are done again, now for any next character. Then the
     * states on top of the stacks have all that can be read.
     * @return the expected, sorted */
    List<IxmlFailure.Expected> findExpected()
    {
        List<IxmlFailure.Expected> expected = new ArrayList<>();
        if (rejected_top == null) return expected;
        any_character = true;
        startPosition();
        for (int node : rejected_top) addTop(node);
        reduceAll();
        boolean end = false;
        for (int t = 0; t < num_top; t++)
        {
            for (int item : tables.itemsOf(state[top[t]]))
            {
                IxmlFailure.Expected e = tables.expectedAt(item);
                if (e == null) continue;
                for (String rule : findNamedRules(top[t], item)) expected.add(new IxmlFailure.Expected(rule, e.text(), e.chars()));
            }
            for (int p : tables.reductionsOf(state[top[t]])) end |= p == tables.accept_production;
        }
        return IxmlFailure.sorted(expected, end);
    }

    /** The named rules that an item belongs to. The rule of the item can be a generated rule, for a
     * repetition or a group, that several named rules share (see Repetitions). The stack tells
     * which of them called it here. */
    private Set<String> findNamedRules(int node, int item)
    {
        Set<String> names = new TreeSet<>();
        Set<List<Integer>> seen = new HashSet<>();
        List<List<Integer>> todo = new ArrayList<>();
        todo.add(List.of(node, item));
        while (!todo.isEmpty())
        {
            List<Integer> next = todo.remove(todo.size() - 1);
            if (!seen.add(next)) continue;
            int at = next.get(1);
            Grammar.Rule rule = tables.ruleOf(at);
            if (rule == null) continue;
            if (!IXMLGrammar.isGenerated(rule.name))
            {
                names.add(rule.name);
                continue;
            }
            // Go back to where the rule started, the items there with the rule after the dot called it.
            Set<Integer> nodes = Set.of(next.get(0));
            for (int i = tables.dotOf(at); i > 0; i--) nodes = findBelow(nodes);
            for (int n : nodes)
            {
                for (int caller : tables.itemsOf(state[n]))
                {
                    if (tables.ruleAfter(caller) == tables.leftOf(at)) todo.add(List.of(n, caller));
                }
            }
        }
        return names;
    }

    /** The nodes directly below some nodes. */
    private Set<Integer> findBelow(Set<Integer> nodes)
    {
        Set<Integer> result = new HashSet<>();
        for (int n : nodes)
        {
            if (below[n] >= 0) result.add(below[n]);
            for (int e = more[n]; e >= 0; e = edge_next[e]) result.add(edge_below[e]);
        }
        return result;
    }

    /** Forget the tables of the previous position. */
    private void startPosition()
    {
        stamp++;
        num_top = 0;
        num_found = 0;
        num_pairs = 0;
        num_alternatives = 0;
    }

    /** The only action of a conflict, when the others are nots that forbid what comes here.
     * @param index the index of the conflict
     * @return the action, 0 if all are forbidden, or CONFLICT if several remain */
    private int onlyAction(int index)
    {
        int only = 0;
        for (int i = 1; i <= conflicts[index]; i++)
        {
            int a = conflicts[index + i];
            if ((a & 3) == Tables.REDUCE && isForbidden(a >> 2)) continue;
            if (only != 0) return Tables.CONFLICT;
            only = a;
        }
        return only;
    }

    /** Is the production for nots with several characters, and are the characters of one of them here? */
    private boolean isForbidden(int production)
    {
        if (production <= tables.accept_production || tables.checks[production] == null || any_character) return false;
        for (long[][] sequence : tables.checks[production])
        {
            if ((sequence[0][look >> 6] >>> look & 1) != 0 && startsWith(sequence)) return true;
        }
        return false;
    }

    /** Add a production that ends at the offset, its symbols are in path_symbol.
     * @return the node */
    private int addToForest(int production, int down, int n)
    {
        int node = forest.add(production, level[down]);
        for (int i = 0; i < n; i++)
        {
            if (path_symbol[i] >= 0) forest.addChild(path_symbol[i]);
        }
        return node;
    }

    private int newNode(int s, int down, int symbol_between)
    {
        if (num_nodes == state.length)
        {
            int size = num_nodes * 2;
            state = Arrays.copyOf(state, size);
            level = Arrays.copyOf(level, size);
            below = Arrays.copyOf(below, size);
            symbol = Arrays.copyOf(symbol, size);
            more = Arrays.copyOf(more, size);
        }
        state[num_nodes] = s;
        level[num_nodes] = offset;
        below[num_nodes] = down;
        symbol[num_nodes] = symbol_between;
        more[num_nodes] = -1;
        return num_nodes++;
    }

    /** Parse with all readings, until a single one is left.
     * @param node the top of the stack, where parseOne can not go on
     * @return the top of the stack for parseOne, or -1 at the end as for parseOne */
    private int parseAll(int node)
    {
        startPosition();
        addTop(node);
        while (true)
        {
            int num_started = num_top;
            reduceAll();
            if (offset >= stop)
            {
                acceptAny();
                if (forest.root < 0) rejected_top = Arrays.copyOf(top, num_started);
                return -1;
            }

            // Read the character.
            int num_next = 0;
            int from_top = num_top;
            stamp++;
            offset += look_bytes;
            for (int t = 0; t < from_top; t++)
            {
                int to = shiftOf(state[top[t]]);
                if (to < 0) continue;
                if (stamp_of_state[to] == stamp)
                {
                    addEdge(next_top[top_of_state[to]], top[t], -1);
                    continue;
                }
                stamp_of_state[to] = stamp;
                top_of_state[to] = num_next;
                if (num_next == next_top.length) next_top = Arrays.copyOf(next_top, num_next * 2);
                next_top[num_next++] = newNode(to, top[t], -1);
            }
            if (num_next == 0)
            {
                offset -= look_bytes;
                rejected_top = Arrays.copyOf(top, num_started);
                return -1;
            }
            position++;
            if (num_next == 1) return next_top[0];

            if (!look()) return -1;
            startPosition();
            for (int t = 0; t < num_next; t++) addTop(next_top[t]);
        }
    }

    /** The state after reading the character in a state, or -1. */
    private int shiftOf(int s)
    {
        int a = action[s * columns + look];
        // A shift is first in a conflict.
        if ((a & 3) == Tables.CONFLICT) a = conflicts[(a >> 2) + 1];
        return (a & 3) == Tables.SHIFT ? a >> 2 : -1;
    }

    /** At the end of the input: is the start rule complete in some reading? */
    private void acceptAny()
    {
        for (int t = 0; t < num_top; t++)
        {
            int a = action[state[top[t]] * columns + look], first = a, count = 1;
            if ((a & 3) == Tables.CONFLICT) count = conflicts[a >> 2];
            for (int i = 1; i <= count; i++)
            {
                if ((a & 3) == Tables.CONFLICT) first = conflicts[(a >> 2) + i];
                if (first == (tables.accept_production << 2 | Tables.REDUCE)) forest.root = symbol[top[t]];
            }
        }
    }

    private void addTop(int node)
    {
        if (num_top == top.length)
        {
            top = Arrays.copyOf(top, num_top * 2);
            reduced = Arrays.copyOf(reduced, num_top * 2);
            is_below_top = Arrays.copyOf(is_below_top, num_top * 2);
        }
        stamp_of_state[state[node]] = stamp;
        top_of_state[state[node]] = num_top;
        reduced[num_top] = false;
        is_below_top[num_top] = false;
        top[num_top++] = node;
    }

    private int addEdge(int node, int down, int symbol_between)
    {
        if (num_edges == edge_below.length)
        {
            edge_below = Arrays.copyOf(edge_below, num_edges * 2);
            edge_symbol = Arrays.copyOf(edge_symbol, num_edges * 2);
            edge_next = Arrays.copyOf(edge_next, num_edges * 2);
        }
        edge_below[num_edges] = down;
        edge_symbol[num_edges] = symbol_between;
        edge_next[num_edges] = more[node];
        more[node] = num_edges;
        return num_edges++;
    }

    /** Do all reductions at this position. They add top nodes, and edges to them. */
    private void reduceAll()
    {
        num_added = 0;
        int done_top = 0, done_added = 0;
        while (done_top < num_top || done_added < num_added)
        {
            if (done_added < num_added)
            {
                // Do the reductions again that go over the new edge. The first symbol of their
                // paths can be on other top nodes, that have a path to this one.
                int t = added_top[done_added], e = added_edge[done_added++];
                if (reduced[t]) reduceNode(t, e, true);
                if (!is_below_top[t]) continue;
                for (int i = 0; i < num_top; i++)
                {
                    if (reduced[i]) reduceNode(i, e, false);
                }
                continue;
            }
            reduced[done_top] = true;
            reduceNode(done_top++, -1, false);
        }
    }

    /** Do the reductions of a top node.
     * @param t the index of the node
     * @param edge only over paths with this edge, -1 for all paths
     * @param first the edge must be the first of the path */
    private void reduceNode(int t, int edge, boolean first)
    {
        if (any_character)
        {
            for (int p : tables.reductionsOf(state[top[t]])) reducePaths(top[t], p, edge, first);
            return;
        }
        int a = action[state[top[t]] * columns + look];
        if ((a & 3) != Tables.CONFLICT)
        {
            if ((a & 3) == Tables.REDUCE) reducePaths(top[t], a >> 2, edge, first);
            return;
        }
        int index = a >> 2;
        for (int i = 1; i <= conflicts[index]; i++)
        {
            int one = conflicts[index + i];
            if ((one & 3) == Tables.REDUCE) reducePaths(top[t], one >> 2, edge, first);
        }
    }

    /** Do a reduction over all paths from a node that have as many edges as the production has
     * symbols.
     * @param edge only paths with this edge, -1 for all paths */
    private void reducePaths(int node, int production, int edge, boolean first)
    {
        if (production == tables.accept_production) return;
        int n = length[production];
        if (n == 0)
        {
            if (edge < 0 && !isForbidden(production)) reduceOver(node, production, 0);
            return;
        }
        if (path_node.length <= n || path_symbol.length <= n) growPath(n + 1);

        // Walk with a stack of our own, a production can be a long string. path_edge is the next
        // edge to follow from path_node: -1 the edge in the node, -2 none, else a further edge.
        int depth = 0;
        // The depth where the wanted edge was followed, n if not yet.
        int with_edge = edge < 0 ? -1 : n;
        path_node[0] = node;
        path_edge[0] = first ? edge : -1;
        while (depth >= 0)
        {
            int at = path_node[depth], e = path_edge[depth];
            if (with_edge >= depth && edge >= 0) with_edge = n;
            if (e == -2)
            {
                depth--;
                continue;
            }
            int down, between;
            if (e == -1)
            {
                down = below[at];
                between = symbol[at];
                path_edge[depth] = more[at] >= 0 ? more[at] : -2;
            }
            else
            {
                down = edge_below[e];
                between = edge_symbol[e];
                path_edge[depth] = edge_next[e] >= 0 && !(first && depth == 0) ? edge_next[e] : -2;
                if (e == edge && with_edge == n) with_edge = depth;
            }
            // The first node has no edge.
            if (down < 0) continue;
            // The new edge is on a node of this position, so what comes before it is too.
            if (with_edge == n && level[down] != offset) continue;
            path_symbol[n - 1 - depth] = between;
            if (depth + 1 == n)
            {
                if (with_edge < n) reduceOver(down, production, n);
                continue;
            }
            depth++;
            path_node[depth] = down;
            path_edge[depth] = -1;
        }
    }

    /** A production ends here, it started at the node down and its symbols are in path_symbol. */
    private void reduceOver(int down, int production, int n)
    {
        int l = left[production];
        int s = -1;
        if (production < tables.accept_production)
        {
            s = addToForest(production, down, n);
            int known = findFound(l, level[down]);
            if (!isNewAlternative())
            {
                forest.removeLast();
                s = known;
            }
            else if (known >= 0)
            {
                forest.moveTo(known);
                s = known;
            }
            else
            {
                insertFound(s);
            }
        }
        int to = tables.goTo(state[down], l);
        if (stamp_of_state[to] != stamp)
        {
            markBelowTop(down);
            addTop(newNode(to, down, s));
            return;
        }
        int t = top_of_state[to], node = top[t];
        // An edge between the same nodes has the same symbol.
        if (below[node] == down || !isNewEdge(node, down)) return;
        markBelowTop(down);
        if (num_added == added_edge.length)
        {
            added_edge = Arrays.copyOf(added_edge, num_added * 2);
            added_top = Arrays.copyOf(added_top, num_added * 2);
        }
        added_edge[num_added] = addEdge(node, down, s);
        added_top[num_added++] = t;
    }

    /** Remember the edge, to find it again at this position.
     * @return true if the edge was not there */
    private boolean isNewEdge(int node, int down)
    {
        if (++num_pairs * 2 > pairs.length)
        {
            long[] old = pairs;
            int[] old_stamp = pair_stamp;
            pairs = new long[old.length * 2];
            pair_stamp = new int[old.length * 2];
            for (int i = 0; i < old.length; i++)
            {
                if (old_stamp[i] == stamp) putPair(old[i]);
            }
        }
        return putPair((long)node << 32 | down);
    }

    private boolean putPair(long pair)
    {
        int mask = pairs.length - 1;
        int i = hash((int)(pair >>> 32), (int)pair) & mask;
        while (pair_stamp[i] == stamp)
        {
            if (pairs[i] == pair) return false;
            i = i + 1 & mask;
        }
        pairs[i] = pair;
        pair_stamp[i] = stamp;
        return true;
    }

    private void markBelowTop(int node)
    {
        int s = state[node];
        if (level[node] == offset && stamp_of_state[s] == stamp && top[top_of_state[s]] == node) is_below_top[top_of_state[s]] = true;
    }

    private static int hash(int l, int from)
    {
        int h = (l * 31 + from) * 0x9e3779b1;
        return h ^ h >>> 15;
    }

    /** The node of the forest with the left hand side and start that ends here, or -1. */
    private int findFound(int l, int from)
    {
        int mask = found.length - 1;
        for (int i = hash(l, from) & mask; found_stamp[i] == stamp; i = i + 1 & mask)
        {
            if (left[forest.production(found[i])] == l && forest.from(found[i]) == from) return found[i];
        }
        return -1;
    }

    private void insertFound(int node)
    {
        if (++num_found * 2 > found.length)
        {
            int[] old = found, old_stamp = found_stamp;
            found = new int[old.length * 2];
            found_stamp = new int[old.length * 2];
            for (int i = 0; i < old.length; i++)
            {
                if (old_stamp[i] == stamp) putFound(old[i]);
            }
        }
        putFound(node);
    }

    private void putFound(int node)
    {
        int mask = found.length - 1;
        int i = hash(left[forest.production(node)], forest.from(node)) & mask;
        while (found_stamp[i] == stamp) i = i + 1 & mask;
        found[i] = node;
        found_stamp[i] = stamp;
    }

    /** Remember the last alternative of the forest, to find it again at this position. The same one
     * comes again over an added edge, or over another way through the shared stack.
     * @return true if it was not there */
    private boolean isNewAlternative()
    {
        if (++num_alternatives * 2 > alternatives.length)
        {
            int[] old = alternatives, old_hash = alternative_hash, old_stamp = alternative_stamp;
            alternatives = new int[old.length * 2];
            alternative_hash = new int[old.length * 2];
            alternative_stamp = new int[old.length * 2];
            for (int i = 0; i < old.length; i++)
            {
                if (old_stamp[i] == stamp) putAlternative(old[i], old_hash[i], false);
            }
        }
        return putAlternative(forest.size() - 1, forest.hashOfLast(), true);
    }

    private boolean putAlternative(int alternative, int h, boolean compare)
    {
        int mask = alternatives.length - 1;
        int i = hash(h, 0) & mask;
        while (alternative_stamp[i] == stamp)
        {
            if (compare && alternative_hash[i] == h && forest.isLast(alternatives[i])) return false;
            i = i + 1 & mask;
        }
        alternatives[i] = alternative;
        alternative_hash[i] = h;
        alternative_stamp[i] = stamp;
        return true;
    }

    private void growPath(int n)
    {
        int size = Math.max(n, path_symbol.length * 2);
        path_node = Arrays.copyOf(path_node, size);
        path_edge = Arrays.copyOf(path_edge, size);
        path_symbol = Arrays.copyOf(path_symbol, size);
    }

    /** Does the input at the offset start with these characters?
     * @param sequence the classes of each character, see Tables.checks */
    private boolean startsWith(long[][] sequence)
    {
        int at = offset;
        for (long[] set : sequence)
        {
            if (at >= stop) return false;
            int d = Utf8.decode(buf, at, stop);
            if (d < 0) return false;
            int c = tables.classes.classOf(Utf8.codepoint(d));
            if ((set[c >> 6] >>> c & 1) == 0) return false;
            at += Utf8.length(d);
        }
        return true;
    }

    /** After a rejected input: is there a byte later in it that is not valid UTF-8? That is a
     * better explanation, and the C version checks it first. If so, the position is moved there. */
    void findInvalidUtf8()
    {
        int count = position;
        for (int i = offset; i < stop; count++)
        {
            int d = Utf8.decode(buf, i, stop);
            if (d < 0)
            {
                invalid_utf8 = true;
                offset = i;
                position = count;
                return;
            }
            i += Utf8.length(d);
        }
    }
}
