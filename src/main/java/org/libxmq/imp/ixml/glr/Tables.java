/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.BitSet;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

import org.libxmq.imp.ixml.glr.Grammar.Call;
import org.libxmq.imp.ixml.glr.Grammar.Chars;
import org.libxmq.imp.ixml.glr.Grammar.Insertion;
import org.libxmq.imp.ixml.glr.Grammar.Not;
import org.libxmq.imp.ixml.glr.Grammar.Production;
import org.libxmq.imp.ixml.glr.Grammar.Rule;
import org.libxmq.imp.ixml.glr.Grammar.Symbol;

/**
 * The LALR(1) parse tables of a grammar. Any grammar gets tables: where more than one action
 * is possible all of them are kept (a conflict), and the parser follows all of them.
 *
 * The input is read a character at a time, there are no tokens. The columns of the table are
 * the character classes (CharClasses). A state can have several overlapping character sets
 * to read, eg 'i' of 'if' and ['a'-'z'] of a name. It goes to one state for each class, that
 * state has the items of all the sets with the class, so overlapping sets are no conflict.
 *
 * An insertion +'text' reads nothing and decides nothing, it is left out here. The production
 * tells where it is when the tree is written.
 *
 * A not !'x' is a rule of its own that matches the empty input. Several nots after each other are
 * a single rule, a name that is not a keyword can have a hundred of them. For a single character
 * (or set) the tables have no action for it when the next character is forbidden, so
 * nothing remains to check when parsing. That is also used for the lookahead of what comes
 * before it: in name = [L]+, ![L]. the repetition can not end before a letter, so there is no
 * conflict. A not with several characters, !'ab', is checked by the parser, see checks.
 *
 * Built in three steps:
 * 1. The states (LR(0) automaton), each a set of items, a production with a dot.
 * 2. The lookahead of each reduction, by the relations of DeRemer and Pennello (1982).
 * 3. The action table.
 *
 * Nothing here changes after the constructor, so threads can share the tables.
 */
public final class Tables
{
    /** The kinds of an action, its two lowest bits. The rest is the value. No action is 0. */
    public static final int SHIFT = 1, REDUCE = 2, CONFLICT = 3;

    /** The grammar. */
    public final Grammar grammar;
    /** The character classes, the columns. */
    public final CharClasses classes;
    /** The number of states, the rows. State 0 is the start. */
    public final int num_states;
    /** The number of places in the table with more than one action. */
    public final int num_conflicts;

    /** action[state * classes.count + class] is
     * - 0, the input is rejected,
     * - state << 2 | SHIFT, read the character and go to the state,
     * - production << 2 | REDUCE, the production ends here,
     * - index << 2 | CONFLICT, conflicts[index] is the number of actions, they come after it. */
    final int[] action;
    /** The actions of the conflicts, a shift first. */
    final int[] conflicts;

    /** The productions, the first ones are those of the grammar, with the same numbers. Then
     * comes the accept production, and then an empty production for each different group of nots. */
    final int accept_production;
    /** The number of symbols of each production that are on the stack, all but the insertions. */
    final int[] length;
    /** The left hand side of each production, as a number, see goTo. */
    final int[] left;
    /** For the productions of the nots with several characters: the forbidden sequences, each
     * character a set of classes. Null for the others, they need no check. */
    final long[][][][] checks;
    /** The productions that end in state s are reductions[reduction_start[s]] to
     * reductions[reduction_start[s+1]-1]. */
    private final int[] reduction_start, reductions;

    /** For each state the run of characters that can be read there in one go, or null. */
    final Run[] runs;

    /** The gotos: those of state s are goto_start[s] to goto_start[s+1]-1, sorted by goto_left. */
    private int[] goto_start, goto_left, goto_state;
    /** The gotos as a table, goto_table[state * num_left + left], or null if that would be large. */
    private int[] goto_table;
    private static final int MAX_GOTO_TABLE = 1 << 20;

    // The rest is only used to build and to print the tables.

    /** A symbol of an item: a left hand side is its number, a character set is ~number, and
     * END is the end of the production. */
    private static final int END = Integer.MIN_VALUE;
    /** The reachable rules, by their numbers. The nots follow, and then the accept rule. */
    private final List<Rule> rules = new ArrayList<>();
    private final Map<Rule, Integer> rule_numbers = new HashMap<>();
    private final Map<Set<List<BitSet>>, Integer> not_numbers = new LinkedHashMap<>();
    private final Map<BitSet, Integer> set_numbers = new LinkedHashMap<>();
    private final int num_productions, num_left;
    /** The items of production p start at item_start[p], one for each place of the dot. */
    private final int[] item_start, item_symbol, item_production;
    /** The productions of each left hand side. */
    private final int[][] productions_of;
    /** The items of each state that its transitions lead to, sorted. */
    private int[][] kernels;

    /** Build the tables.
     * @param grammar the grammar */
    public Tables(Grammar grammar)
    {
        this.grammar = grammar;
        findReachable();

        // Number the left hand sides and the productions.
        int num_rules = rules.size(), num_nots = not_numbers.size();
        accept_production = grammar.productions.size();
        num_productions = accept_production + 1 + num_nots;
        num_left = num_rules + num_nots + 1;
        length = new int[num_productions];
        left = new int[num_productions];
        checks = new long[num_productions][][][];
        productions_of = new int[num_left][];
        classes = new CharClasses(new ArrayList<>(set_numbers.keySet()));

        IntList symbols = new IntList(), productions = new IntList();
        item_start = new int[num_productions + 1];
        for (Production p : grammar.productions)
        {
            item_start[p.number] = symbols.size;
            Integer rule = rule_numbers.get(p.rule);
            // A rule that is never used has no items.
            left[p.number] = rule == null ? -1 : rule;
            if (rule == null) continue;
            for (Object s : stackSymbols(p))
            {
                symbols.add(symbolNumber(s));
                productions.add(p.number);
                length[p.number]++;
            }
            symbols.add(END);
            productions.add(p.number);
        }
        item_start[accept_production] = symbols.size;
        left[accept_production] = num_left - 1;
        length[accept_production] = 1;
        symbols.add(rule_numbers.get(grammar.start));
        symbols.add(END);
        productions.add(accept_production);
        productions.add(accept_production);
        for (Map.Entry<Set<List<BitSet>>, Integer> e : not_numbers.entrySet())
        {
            int p = accept_production + 1 + e.getValue();
            item_start[p] = symbols.size;
            left[p] = num_rules + e.getValue();
            symbols.add(END);
            productions.add(p);
            productions_of[left[p]] = new int[] { p };
            List<List<BitSet>> longer = e.getKey().stream().filter(f -> f.size() > 1).toList();
            if (longer.isEmpty()) continue;
            checks[p] = new long[longer.size()][][];
            for (int i = 0; i < checks[p].length; i++)
            {
                checks[p][i] = longer.get(i).stream().map(b -> classes.classesOfSet(set_numbers.get(b))).toArray(long[][]::new);
            }
        }
        item_start[num_productions] = symbols.size;
        item_symbol = symbols.toArray();
        item_production = productions.toArray();
        for (int r = 0; r < num_rules; r++)
        {
            productions_of[r] = rules.get(r).productions.stream().mapToInt(p -> p.number).toArray();
        }
        productions_of[num_left - 1] = new int[] { accept_production };

        States states = new States();
        num_states = states.count;
        kernels = states.kernels.toArray(new int[0][]);
        reduction_start = states.reduction_start.toArray();
        reductions = states.reductions.toArray();
        long[] lookahead = new Lookahead(states).compute();

        // Fill in the actions.
        int columns = classes.count, words = classes.words;
        action = new int[Math.multiplyExact(num_states, columns)];
        IntList lists = new IntList(), actions = new IntList();
        int found = 0;
        for (int s = 0; s < num_states; s++)
        {
            int[] shift = states.shifts.get(s);
            for (int c = 0; c < columns; c++)
            {
                actions.size = 0;
                if (shift[c] >= 0) actions.add(shift[c] << 2 | SHIFT);
                for (int r = states.reduction_start.items[s]; r < states.reduction_start.items[s + 1]; r++)
                {
                    if ((lookahead[r * words + (c >> 6)] >>> c & 1) != 0) actions.add(states.reductions.items[r] << 2 | REDUCE);
                }
                if (actions.size == 0) continue;
                if (actions.size == 1)
                {
                    action[s * columns + c] = actions.items[0];
                    continue;
                }
                found++;
                action[s * columns + c] = lists.size << 2 | CONFLICT;
                lists.add(actions.size);
                for (int i = 0; i < actions.size; i++) lists.add(actions.items[i]);
            }
        }
        num_conflicts = found;
        conflicts = lists.toArray();
        runs = findRuns();
        makeGotoTable();
    }

    /**
     * A state that comes back to itself for each character of a set, like the state inside a
     * comment or a name. It has an item r → r · x, where x is a character set, or a rule that is
     * only a character set: name = name, idchar. idchar = ['a'-'z'].
     *
     * A character is then a shift, the reduction of x if it is a rule, and the reduction of r,
     * which gives this state again. When the next character is also of the run, nothing else can
     * happen in between.
     */
    static final class Run
    {
        /** The shift that reads the character, as in action. */
        int shift;
        /** The production r → r x. */
        int production;
        /** The production of the rule x, or -1 if x is a character set. */
        int item = -1;
        /** For each class: is a character of the run followed by it a complete round, and is the
         * character of this class read by the same shift? */
        boolean[] stays;
    }

    /** The production that ends in a state where nothing else can happen, or -1. */
    private int onlyReduction(int state)
    {
        int[] kernel = kernels[state];
        return kernel.length == 1 && item_symbol[kernel[0]] == END ? item_production[kernel[0]] : -1;
    }

    /** Is it a production r → r x with a hidden r? If r was an element, each round would be an
     * element inside the next. */
    private boolean isRepetition(int production)
    {
        if (production >= accept_production) return false;
        Production p = grammar.productions.get(production);
        return p.symbols.size() == 2 && p.symbols.get(0) instanceof Call c && c.rule() == p.rule && c.effectiveMark() == '-'
            && !(p.symbols.get(1) instanceof Insertion);
    }

    private Run[] findRuns()
    {
        Run[] found = new Run[num_states];
        int columns = classes.count;
        for (int s = 0; s < num_states; s++)
        {
            boolean repeats = false;
            for (int item : kernels[s]) repeats |= item == item_start[item_production[item]] + 1 && isRepetition(item_production[item]);
            if (!repeats) continue;
            // The state can have several shifts that are runs, use the one with the most classes.
            int most = 0;
            Map<Integer, Run> tried = new HashMap<>();
            for (int c = 0; c < columns; c++)
            {
                int a = action[s * columns + c];
                if ((a & 3) != SHIFT || tried.containsKey(a)) continue;
                Run r = findRun(s, a);
                tried.put(a, r);
                if (r == null) continue;
                int count = 0;
                for (boolean b : r.stays) count += b ? 1 : 0;
                if (count <= most) continue;
                most = count;
                found[s] = r;
            }
        }
        return found;
    }

    /** The run of a state with a shift, or null. */
    private Run findRun(int state, int shift)
    {
        Run r = new Run();
        r.shift = shift;
        int read = shift >> 2, after = read;
        int p = onlyReduction(read);
        if (p < 0 || p >= accept_production) return null;
        if (!isRepetition(p))
        {
            List<Symbol> symbols = grammar.productions.get(p).symbols;
            if (symbols.size() != 1 || !(symbols.get(0) instanceof Chars)) return null;
            r.item = p;
            after = goTo(state, left[p]);
            p = onlyReduction(after);
            if (p < 0 || !isRepetition(p)) return null;
        }
        r.production = p;
        int columns = classes.count;
        r.stays = new boolean[columns];
        for (int c = 0; c < columns; c++)
        {
            r.stays[c] = action[state * columns + c] == shift && action[after * columns + c] == (p << 2 | REDUCE)
                && (r.item < 0 || action[read * columns + c] == (r.item << 2 | REDUCE));
        }
        return r;
    }

    /** The state after a production has been reduced.
     * @param state the state that is on top of the stack when the symbols are removed
     * @param left the left hand side of the production
     * @return the state */
    int goTo(int state, int left)
    {
        return goto_table != null ? goto_table[state * num_left + left] : goto_state[findGoto(state, left)];
    }

    private void makeGotoTable()
    {
        if ((long)num_states * num_left > MAX_GOTO_TABLE) return;
        int[] table = new int[num_states * num_left];
        for (int s = 0; s < num_states; s++)
        {
            for (int g = goto_start[s]; g < goto_start[s + 1]; g++) table[s * num_left + goto_left[g]] = goto_state[g];
        }
        goto_table = table;
    }

    /** The productions that end in a state, whatever character comes next.
     * @param state the state
     * @return the numbers of the productions */
    int[] reductionsOf(int state)
    {
        return Arrays.copyOfRange(reductions, reduction_start[state], reduction_start[state + 1]);
    }

    /** All items of a state: those it is made of, and the rules that can start there.
     * @param state the state
     * @return the items */
    int[] itemsOf(int state)
    {
        BitSet started = new BitSet(num_left);
        IntList items = new IntList();
        for (int item : kernels[state]) items.add(item);
        for (int i = 0; i < items.size; i++)
        {
            int s = item_symbol[items.items[i]];
            if (s < 0 || s == END || started.get(s)) continue;
            started.set(s);
            for (int p : productions_of[s]) items.add(item_start[p]);
        }
        return items.toArray();
    }

    /** The rule after the dot of an item.
     * @param item the item
     * @return the number of the rule, -1 if there is a character or nothing */
    int ruleAfter(int item)
    {
        return item_symbol[item] == END ? -1 : Math.max(item_symbol[item], -1);
    }

    /** The number of symbols on the stack before the dot of an item. */
    int dotOf(int item)
    {
        return item - item_start[item_production[item]];
    }

    /** The rule of an item, null for the item that accepts the input. */
    Grammar.Rule ruleOf(int item)
    {
        int p = item_production[item];
        return p < accept_production ? grammar.productions.get(p).rule : null;
    }

    /** The number of the rule of an item. */
    int leftOf(int item)
    {
        return left[item_production[item]];
    }

    /** What can be read after the dot of an item, as it is written in the grammar.
     * @param item the item
     * @return what is expected, null if there is no character after the dot */
    IxmlFailure.Expected expectedAt(int item)
    {
        if (item_symbol[item] >= 0 || item_symbol[item] == END) return null;
        int p = item_production[item];
        Production production = grammar.productions.get(p);
        int dot = symbolIndex(p, dotOf(item));
        while (production.symbols.get(dot) instanceof Insertion) dot++;
        return IxmlFailure.expectedAt(production, dot);
    }

    /** The index in the goto lists, the goto must exist. */
    private int findGoto(int state, int left)
    {
        return Arrays.binarySearch(goto_left, goto_start[state], goto_start[state + 1], left);
    }

    /** Number the rules that can be reached from the start rule, the sets and the nots. */
    private void findReachable()
    {
        rules.add(grammar.start);
        rule_numbers.put(grammar.start, 0);
        for (int i = 0; i < rules.size(); i++)
        {
            for (Production p : rules.get(i).productions)
            {
                for (Object s : stackSymbols(p))
                {
                    if (s instanceof Call c && rule_numbers.putIfAbsent(c.rule(), rules.size()) == null) rules.add(c.rule());
                    if (s instanceof Chars c) set_numbers.putIfAbsent(c.set(), set_numbers.size());
                    if (s instanceof Nots n)
                    {
                        not_numbers.putIfAbsent(n.forbidden(), not_numbers.size());
                        for (List<BitSet> f : n.forbidden())
                        {
                            for (BitSet b : f) set_numbers.putIfAbsent(b, set_numbers.size());
                        }
                    }
                }
            }
        }
    }

    /** The nots that come after each other in a production, each forbids a sequence. */
    private record Nots(Set<List<BitSet>> forbidden)
    {
    }

    /** The symbols of a production that are on the stack: the calls, the characters, and a Nots for
     * the nots that have nothing but insertions between them. */
    private static List<Object> stackSymbols(Production p)
    {
        List<Object> symbols = new ArrayList<>();
        for (Symbol s : p.symbols)
        {
            if (s instanceof Insertion) continue;
            if (!(s instanceof Not n))
            {
                symbols.add(s);
                continue;
            }
            if (symbols.isEmpty() || !(symbols.get(symbols.size() - 1) instanceof Nots)) symbols.add(new Nots(new LinkedHashSet<>()));
            ((Nots)symbols.get(symbols.size() - 1)).forbidden().add(n.forbidden());
        }
        return symbols;
    }

    private int symbolNumber(Object s)
    {
        if (s instanceof Call c) return rule_numbers.get(c.rule());
        if (s instanceof Chars c) return ~set_numbers.get(c.set());
        return rules.size() + not_numbers.get(((Nots)s).forbidden());
    }

    /** A growing array of ints. */
    private static final class IntList
    {
        int[] items = new int[16];
        int size;

        void add(int i)
        {
            if (size == items.length) items = Arrays.copyOf(items, size * 2);
            items[size++] = i;
        }

        int[] toArray()
        {
            return Arrays.copyOf(items, size);
        }
    }

    /** The items of a state, to find a state that already exists. */
    private record Kernel(int[] items)
    {
        @Override
        public boolean equals(Object o)
        {
            return o instanceof Kernel k && Arrays.equals(items, k.items);
        }

        @Override
        public int hashCode()
        {
            return Arrays.hashCode(items);
        }
    }

    /**
     * The states. A state is known by its kernel, the items that the transition to it moved
     * the dot in. The other items of the state (the closure) are the productions, with the dot
     * first, of the rules that can start at a dot. They are found again when needed.
     */
    private final class States
    {
        int count;
        final List<int[]> kernels = new ArrayList<>();
        /** For each state the next state of each class, or -1. */
        final List<int[]> shifts = new ArrayList<>();
        /** The productions that end in each state. */
        final IntList reductions = new IntList(), reduction_start = new IntList();

        private final Map<Kernel, Integer> known = new HashMap<>();
        /** For each left hand side, all that can start where it starts, with itself. */
        private final BitSet[] starts = new BitSet[num_left];
        /** The items of the state being expanded, by the symbol after the dot. */
        private final IntList[] by_left = new IntList[num_left], by_set = new IntList[set_numbers.size()];
        private final BitSet lefts = new BitSet(), sets = new BitSet();

        States()
        {
            for (int i = 0; i < by_left.length; i++) by_left[i] = new IntList();
            for (int i = 0; i < by_set.length; i++) by_set[i] = new IntList();
            IntList from = new IntList(), symbol = new IntList(), to = new IntList();
            stateOf(new int[] { item_start[accept_production] });
            // New states are added at the end while this goes on.
            for (int s = 0; s < count; s++)
            {
                from.add(symbol.size);
                reduction_start.add(reductions.size);
                expand(s, symbol, to);
            }
            from.add(symbol.size);
            reduction_start.add(reductions.size);
            goto_start = from.toArray();
            goto_left = symbol.toArray();
            goto_state = to.toArray();
        }

        private int stateOf(int[] kernel)
        {
            Integer s = known.putIfAbsent(new Kernel(kernel), count);
            if (s != null) return s;
            kernels.add(kernel);
            return count++;
        }

        private void expand(int state, IntList symbol, IntList to)
        {
            lefts.clear();
            sets.clear();
            BitSet closure = new BitSet(num_left);
            for (int item : kernels.get(state))
            {
                addItem(item);
                if (item_symbol[item] >= 0) closure.or(startsWith(item_symbol[item]));
            }
            for (int l = closure.nextSetBit(0); l >= 0; l = closure.nextSetBit(l + 1))
            {
                for (int p : productions_of[l]) addItem(item_start[p]);
            }
            for (int l = lefts.nextSetBit(0); l >= 0; l = lefts.nextSetBit(l + 1))
            {
                symbol.add(l);
                to.add(stateOf(next(by_left[l])));
                by_left[l].size = 0;
            }
            shifts.add(shift());
        }

        private void addItem(int item)
        {
            int s = item_symbol[item];
            if (s == END)
            {
                reductions.add(item_production[item]);
            }
            else if (s >= 0)
            {
                lefts.set(s);
                by_left[s].add(item);
            }
            else
            {
                sets.set(~s);
                by_set[~s].add(item);
            }
        }

        /** The items with the dot moved one step, sorted. */
        private int[] next(IntList items)
        {
            int[] kernel = items.toArray();
            for (int i = 0; i < kernel.length; i++) kernel[i]++;
            Arrays.sort(kernel);
            return kernel;
        }

        /** The next state of each class. Divide the classes into groups that are in the same
         * sets of this state, then each group has one next state, with the items of its sets. */
        private int[] shift()
        {
            int columns = classes.count;
            int[] group = new int[columns];
            int groups = 1;
            // The new number of each group for the classes that are in the set.
            int[] split = new int[columns + 1];
            for (int s = sets.nextSetBit(0); s >= 0; s = sets.nextSetBit(s + 1))
            {
                Arrays.fill(split, 0, groups, -1);
                long[] in = classes.classesOfSet(s);
                for (int c = 0; c < columns; c++)
                {
                    if ((in[c >> 6] >>> c & 1) == 0) continue;
                    int g = group[c];
                    if (split[g] < 0) split[g] = groups++;
                    group[c] = split[g];
                }
            }
            int[] next = new int[columns], state_of_group = new int[groups];
            Arrays.fill(state_of_group, -1);
            IntList items = new IntList();
            for (int c = 0; c < columns; c++)
            {
                // The classes in no set are still in group 0.
                if (group[c] == 0)
                {
                    next[c] = -1;
                    continue;
                }
                if (state_of_group[group[c]] < 0)
                {
                    items.size = 0;
                    for (int s = sets.nextSetBit(0); s >= 0; s = sets.nextSetBit(s + 1))
                    {
                        if ((classes.classesOfSet(s)[c >> 6] >>> c & 1) == 0) continue;
                        for (int i = 0; i < by_set[s].size; i++) items.add(by_set[s].items[i]);
                    }
                    state_of_group[group[c]] = stateOf(next(items));
                }
                next[c] = state_of_group[group[c]];
            }
            for (int s = sets.nextSetBit(0); s >= 0; s = sets.nextSetBit(s + 1)) by_set[s].size = 0;
            return next;
        }

        private BitSet startsWith(int l)
        {
            if (starts[l] != null) return starts[l];
            BitSet found = new BitSet(num_left);
            IntList todo = new IntList();
            found.set(l);
            todo.add(l);
            for (int i = 0; i < todo.size; i++)
            {
                for (int p : productions_of[todo.items[i]])
                {
                    int s = item_symbol[item_start[p]];
                    if (s < 0 || found.get(s)) continue;
                    found.set(s);
                    todo.add(s);
                }
            }
            return starts[l] = found;
        }
    }

    /**
     * The lookahead: the classes that can come after each reduction.
     *
     * A goto is a pair of a state and a left hand side. The follow of a goto is what can be read
     * after the left hand side when it started in that state:
     * - what the state after it can read, also when empty rules are reduced first, and
     * - when it is last in a production A → α B, or only empty rules come after it, the
     *   follow of the goto of A in the state where α started.
     * A reduction can be followed by the follows of the gotos that it may end in.
     *
     * A not lets only some classes pass, so when a rule is empty through a not
     * only those classes come through it. (This is an addition to DeRemer and Pennello.)
     */
    private final class Lookahead
    {
        private final States states;
        private final int words = classes.words;
        /** For each left hand side the classes that can come next when it is empty. If it can not
         * be empty it has none, not even the end of the input. */
        private final long[][] passes = new long[num_left][words];
        /** The follow of each goto. */
        private final long[] follow = new long[goto_left.length * words];

        Lookahead(States states)
        {
            this.states = states;
            computePasses();
        }

        private boolean canBeEmpty(int left)
        {
            int e = classes.end_of_input;
            return (passes[left][e >> 6] >>> e & 1) != 0;
        }

        private long[] allClasses()
        {
            long[] all = new long[words];
            for (int c = 0; c < classes.count; c++) all[c >> 6] |= 1L << c;
            return all;
        }

        /** An empty production lets the classes pass that all its symbols let pass, a rule
         * those of any of its productions. Repeat until nothing changes. */
        private void computePasses()
        {
            for (Map.Entry<Set<List<BitSet>>, Integer> e : not_numbers.entrySet())
            {
                long[] pass = passes[rules.size() + e.getValue()] = allClasses();
                for (List<BitSet> f : e.getKey())
                {
                    // The parser checks a longer not.
                    if (f.size() != 1) continue;
                    long[] forbidden = classes.classesOfSet(set_numbers.get(f.get(0)));
                    for (int w = 0; w < words; w++) pass[w] &= ~forbidden[w];
                }
            }
            for (boolean changed = true; changed; )
            {
                changed = false;
                for (int r = 0; r < rules.size(); r++)
                {
                    for (int p : productions_of[r])
                    {
                        long[] pass = allClasses();
                        for (int i = item_start[p]; item_symbol[i] != END; i++) through(pass, item_symbol[i]);
                        changed |= add(passes[r], 0, pass, 0, null);
                    }
                }
            }
        }

        /** Keep only the classes that pass an empty symbol. */
        private void through(long[] pass, int symbol)
        {
            for (int w = 0; w < words; w++) pass[w] &= symbol >= 0 ? passes[symbol][w] : 0;
        }

        /** to |= from & mask, returns true if that added something. */
        private boolean add(long[] to, int t, long[] from, int f, long[] mask)
        {
            boolean added = false;
            for (int w = 0; w < words; w++)
            {
                long more = from[f + w] & (mask == null ? -1L : mask[w]) & ~to[t + w];
                if (more == 0) continue;
                to[t + w] |= more;
                added = true;
            }
            return added;
        }

        long[] compute()
        {
            computeReads();

            // The edges between the gotos, what goes from one follow to another through a mask,
            // and for each reduction the gotos that it may end in.
            IntList from = new IntList(), to = new IntList(), mask = new IntList();
            IntList reduction = new IntList(), reduction_goto = new IntList();
            List<long[]> masks = new ArrayList<>();
            // For each item the number of the mask of the symbols from it to the end, or -1 if
            // these can not be empty. The mask 0 lets all through.
            int[] rest = new int[item_symbol.length];
            Map<BitSet, Integer> mask_numbers = new HashMap<>();
            masks.add(null);
            mask_numbers.put(BitSet.valueOf(allClasses()), 0);
            for (int i = item_symbol.length - 1; i >= 0; i--)
            {
                if (item_symbol[i] == END) continue;
                rest[i] = -1;
                if (rest[i + 1] < 0 || item_symbol[i] < 0 || !canBeEmpty(item_symbol[i])) continue;
                long[] pass = rest[i + 1] == 0 ? allClasses() : masks.get(rest[i + 1]).clone();
                through(pass, item_symbol[i]);
                Integer n = mask_numbers.putIfAbsent(BitSet.valueOf(pass), masks.size());
                if (n == null)
                {
                    n = masks.size();
                    masks.add(pass);
                }
                rest[i] = n;
            }

            IntList here = new IntList(), next = new IntList();
            int[] seen = new int[num_states];
            int round = 0;
            for (int s = 0; s < num(); s++)
            {
                for (int g = goto_start[s]; g < goto_start[s + 1]; g++)
                {
                    for (int p : productions_of[goto_left[g]])
                    {
                        // Follow the production from the state. A character set can lead to
                        // several states, one for each group of its classes.
                        here.size = 0;
                        here.add(s);
                        for (int i = item_start[p]; item_symbol[i] != END; i++)
                        {
                            int symbol = item_symbol[i];
                            next.size = 0;
                            round++;
                            for (int h = 0; h < here.size; h++)
                            {
                                int state = here.items[h];
                                if (symbol < 0)
                                {
                                    addShifts(state, ~symbol, next, seen, round);
                                    continue;
                                }
                                int inner = findGoto(state, symbol);
                                if (rest[i + 1] >= 0 && inner != g)
                                {
                                    from.add(g);
                                    to.add(inner);
                                    mask.add(rest[i + 1]);
                                }
                                if (seen[goto_state[inner]] == round) continue;
                                seen[goto_state[inner]] = round;
                                next.add(goto_state[inner]);
                            }
                            IntList swap = here;
                            here = next;
                            next = swap;
                        }
                        for (int h = 0; h < here.size; h++)
                        {
                            reduction.add(findReduction(here.items[h], p));
                            reduction_goto.add(g);
                        }
                    }
                }
            }
            propagate(from, to, mask, masks);

            long[] lookahead = new long[states.reductions.size * words];
            for (int i = 0; i < reduction.size; i++)
            {
                add(lookahead, reduction.items[i] * words, follow, reduction_goto.items[i] * words, null);
            }
            for (int r = 0; r < states.reductions.size; r++) restrict(lookahead, r);
            // The accept production is not after any goto, it ends the input.
            int end = classes.end_of_input;
            int accept = findReduction(goTo(0, rule_numbers.get(grammar.start)), accept_production);
            lookahead[accept * words + (end >> 6)] |= 1L << end;
            return lookahead;
        }

        private int num()
        {
            return goto_start.length - 1;
        }

        /** A not is reduced only before the classes it lets pass. The same holds for a
         * production that ends with a not, the next character is still the same then. */
        private void restrict(long[] lookahead, int r)
        {
            int p = states.reductions.items[r];
            for (int i = item_start[p + 1] - 2; i >= item_start[p] && isNot(item_symbol[i]); i--)
            {
                for (int w = 0; w < words; w++) lookahead[r * words + w] &= passes[item_symbol[i]][w];
            }
            if (!isNot(left[p])) return;
            for (int w = 0; w < words; w++) lookahead[r * words + w] &= passes[left[p]][w];
        }

        private boolean isNot(int symbol)
        {
            return symbol >= rules.size() && symbol < num_left - 1;
        }

        /** What can be read right after each goto, also through empty rules. */
        private void computeReads()
        {
            int end = classes.end_of_input;
            for (int g = 0; g < goto_left.length; g++)
            {
                int[] shift = states.shifts.get(goto_state[g]);
                for (int c = 0; c < shift.length; c++)
                {
                    if (shift[c] >= 0) follow[g * words + (c >> 6)] |= 1L << c;
                }
            }
            // The end of the input comes after the start rule in the first state.
            follow[findGoto(0, rule_numbers.get(grammar.start)) * words + (end >> 6)] |= 1L << end;
            for (boolean changed = true; changed; )
            {
                changed = false;
                for (int g = goto_left.length - 1; g >= 0; g--)
                {
                    int s = goto_state[g];
                    for (int h = goto_start[s]; h < goto_start[s + 1]; h++)
                    {
                        if (canBeEmpty(goto_left[h])) changed |= add(follow, g * words, follow, h * words, passes[goto_left[h]]);
                    }
                }
            }
        }

        private void addShifts(int state, int set, IntList next, int[] seen, int round)
        {
            int[] shift = states.shifts.get(state);
            long[] in = classes.classesOfSet(set);
            for (int w = 0; w < words; w++)
            {
                for (long bits = in[w]; bits != 0; bits &= bits - 1)
                {
                    int to = shift[(w << 6) + Long.numberOfTrailingZeros(bits)];
                    if (seen[to] == round) continue;
                    seen[to] = round;
                    next.add(to);
                }
            }
        }

        private int findReduction(int state, int production)
        {
            int r = states.reduction_start.items[state];
            while (states.reductions.items[r] != production) r++;
            return r;
        }

        /** Send the follows along the edges until nothing changes. */
        private void propagate(IntList from, IntList to, IntList mask, List<long[]> masks)
        {
            int gotos = goto_left.length;
            // Sort the edges by where they start.
            int[] start = new int[gotos + 1], edge = new int[from.size];
            for (int e = 0; e < from.size; e++) start[from.items[e] + 1]++;
            for (int g = 0; g < gotos; g++) start[g + 1] += start[g];
            int[] at = Arrays.copyOf(start, gotos);
            for (int e = 0; e < from.size; e++) edge[at[from.items[e]]++] = e;

            // A ring with the gotos whose follow has grown, each at most once.
            int[] ring = new int[gotos + 1];
            boolean[] queued = new boolean[gotos];
            int first = 0, last = gotos;
            for (int g = 0; g < gotos; g++)
            {
                ring[g] = g;
                queued[g] = true;
            }
            while (first != last)
            {
                int g = ring[first];
                first = first == gotos ? 0 : first + 1;
                queued[g] = false;
                for (int i = start[g]; i < start[g + 1]; i++)
                {
                    int e = edge[i], t = to.items[e];
                    if (!add(follow, t * words, follow, g * words, masks.get(mask.items[e])) || queued[t]) continue;
                    queued[t] = true;
                    ring[last] = t;
                    last = last == gotos ? 0 : last + 1;
                }
            }
        }
    }

    /** The size of the tables on a line, eg "56 states, 30 classes, 0 conflicts".
     * @return the text */
    public String summary()
    {
        return num_states + " states, " + classes.count + " classes, " + num_conflicts + " conflicts";
    }

    /** The states with their items and actions, for debugging. Characters with the same
     * action are together, and a conflict is marked:
     * <pre>
     * state 3
     *     s → · 'a' s
     *     'a'  shift 4
     *     end  CONFLICT reduce s →, reduce t →
     * </pre>
     * @param only_conflicts true for only the states and characters that have conflicts
     * @return the text */
    public String dump(boolean only_conflicts)
    {
        StringBuilder b = new StringBuilder(summary()).append('\n');
        for (int s = 0; s < num_states; s++)
        {
            // The classes of each action, a conflict by its list of actions.
            Map<String, long[]> by_action = new LinkedHashMap<>();
            for (int c = 0; c < classes.count; c++)
            {
                int a = action[s * classes.count + c];
                if (a == 0 || (only_conflicts && (a & 3) != CONFLICT)) continue;
                by_action.computeIfAbsent(describeAction(a), k -> new long[classes.words])[c >> 6] |= 1L << c;
            }
            if (only_conflicts && by_action.isEmpty()) continue;
            b.append("state ").append(s).append('\n');
            for (int item : kernels[s]) b.append("    ").append(describeItem(item)).append('\n');
            for (Map.Entry<String, long[]> e : by_action.entrySet())
            {
                b.append("    ").append(describeClasses(e.getValue())).append("  ").append(e.getKey()).append('\n');
            }
            if (only_conflicts) continue;
            for (int g = goto_start[s]; g < goto_start[s + 1]; g++)
            {
                b.append("    ").append(describeLeft(goto_left[g])).append("  goto ").append(goto_state[g]).append('\n');
            }
        }
        return b.toString();
    }

    private String describeAction(int a)
    {
        if ((a & 3) == SHIFT) return "shift " + (a >> 2);
        if ((a & 3) == REDUCE) return (a >> 2) == accept_production ? "accept" : "reduce " + describeProduction(a >> 2);
        StringBuilder b = new StringBuilder("CONFLICT ");
        int at = a >> 2;
        for (int i = 1; i <= conflicts[at]; i++)
        {
            if (i > 1) b.append(", ");
            b.append(describeAction(conflicts[at + i]));
        }
        return b.toString();
    }

    private String describeProduction(int p)
    {
        return p < accept_production ? Grammar.show(grammar.productions.get(p), -1) : describeLeft(left[p]);
    }

    private String describeItem(int item)
    {
        int p = item_production[item], dot = item - item_start[p];
        if (p == accept_production) return "accept → " + (dot == 0 ? "· " : "") + grammar.start + (dot == 1 ? " ·" : "");
        return Grammar.show(grammar.productions.get(p), symbolIndex(p, dot));
    }

    /** The symbol after the dot in a production of the grammar.
     * @param dot the number of symbols on the stack before it, see stackSymbols
     * @return its index among all the symbols, with the insertions and each of the nots */
    private int symbolIndex(int p, int dot)
    {
        List<Symbol> symbols = grammar.productions.get(p).symbols;
        int i = 0;
        boolean in_nots = false;
        for (int seen = 0; i < symbols.size(); i++)
        {
            Symbol s = symbols.get(i);
            if (s instanceof Insertion && seen < dot) continue;
            if (s instanceof Not && in_nots) continue;
            if (seen == dot) break;
            in_nots = s instanceof Not;
            seen++;
        }
        return i;
    }

    private String describeLeft(int l)
    {
        if (l < rules.size()) return rules.get(l).name;
        for (Map.Entry<Set<List<BitSet>>, Integer> e : not_numbers.entrySet())
        {
            if (rules.size() + e.getValue() != l) continue;
            return String.join(" ", e.getKey().stream().map(f -> Grammar.show(new Not(f))).toList());
        }
        return "accept";
    }

    private String describeClasses(long[] set)
    {
        BitSet b = classes.codePoints(set);
        int e = classes.end_of_input;
        boolean end = (set[e >> 6] >>> e & 1) != 0;
        if (b.isEmpty()) return "end";
        return Grammar.describe(b) + (end ? " end" : "");
    }
}
