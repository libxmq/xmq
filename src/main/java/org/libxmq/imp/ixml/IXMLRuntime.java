/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml;

import java.util.*;

/**
 * The runtime of the adaptive prediction for the Java parsers that IXMLGenerateJava generates
 * from grammars with decisions without a static lookahead DFA. It is a port of the C runtime
 * that IXMLRuntimeC emits (the C names are in the comments), on the same ATN tables
 * (IXMLGenerateC.Atn), so that the generated C and Java parsers predict the same:
 *
 * - The parser keeps its return stack as an interned Stack, a call that is not the last term
 *   of its alternative pushes the position after the call (tail calls push nothing).
 * - A prediction first walks a lazily built SLL DFA, cached per decision and the top CTX_K
 *   return positions of the stack (the rest is UNKNOWN, ie all call sites). A conflict between
 *   alternatives with an UNKNOWN stack falls back to the exact LL simulation with the full stack.
 *   Costs resolve conflicts, an ambiguity with an exact stack picks the first of the cheapest.
 *
 * The caches live as long as the runtime, which a generated parser keeps in a static field, so
 * the methods are synchronized.
 *
 * Unlike the C runtime, a Stack remembers its latest pushes, its truncation and its start states,
 * so that the common calls find them without a hash lookup. The hash maps decide what is interned,
 * the memories are only shortcuts to what is in them.
 *
 * The sets of configurations are arrays with an open addressing hash, like in C, and are reused
 * between the predictions. This is safe since predict is synchronized.
 */
public final class IXMLRuntime
{
    static final int EOF = IXMLGrammar.EOF;
    static final int WAIT_EOF = -1;
    static final int DONE = -2;
    static final int CTX_K = 4;

    // The ATN: the alternatives of rule r are alt0[r]..alt0[r+1]-1, the terms of alternative k are
    // term0[k]..term0[k+1]-1, a term is a kind (0 match a set, 1 call a rule, 2 negative lookahead,
    // 3 insertion) and its arg.
    private final int start;
    private final int[] alt0, term0, kind, arg, cost, site0, sites, pred0, predsets;
    private final int[][] sets;
    private final long[][] ascii;

    /**
     * Create the runtime of a generated parser from its ATN tables.
     * @param start The start rule.
     * @param alt0 The first alternative of each rule.
     * @param term0 The first term of each alternative.
     * @param kind The kind of each term.
     * @param arg The argument of each term: a set, a rule or a predicate.
     * @param cost The cost of each rule.
     * @param site0 The first call site of each rule.
     * @param sites The call sites, rule, alternative and term triples.
     * @param pred0 The first set of each predicate.
     * @param predsets The sets of the predicates.
     * @param sets The character sets as sorted inclusive code point ranges.
     * @param ascii The ascii members of the character sets as two 64 bit masks.
     */
    public IXMLRuntime(int start, int[] alt0, int[] term0, int[] kind, int[] arg, int[] cost, int[] site0,
                       int[] sites, int[] pred0, int[] predsets, int[][] sets, long[][] ascii)
    {
        this.start = start;
        this.alt0 = alt0;
        this.term0 = term0;
        this.kind = kind;
        this.arg = arg;
        this.cost = cost;
        this.site0 = site0;
        this.sites = sites;
        this.pred0 = pred0;
        this.predsets = predsets;
        this.sets = sets;
        this.ascii = ascii;
    }

    // ------------------------------------------------------------ interned stacks

    /** An immutable return stack of grammar positions, interned so that identity is equality. */
    public static final class Stack
    {
        final int rule, alt, idx;
        final Stack next;
        final int hash;

        // The latest stacks that the parser pushed on this one, by pushSlot. push reads them without
        // a lock: a Stack has only final fields that matter to push, so a racing thread sees either
        // null or a complete interned stack.
        Stack[] pushed;
        // This stack truncated to CTX_K, null until needed. Only used by predict, with the lock.
        Stack truncated;
        // The latest start states of the decisions predicted with this stack, by the low bits of
        // the rule. Only used by predict, with the lock.
        DState[] starts;

        Stack(int rule, int alt, int idx, Stack next)
        {
            this.rule = rule;
            this.alt = alt;
            this.idx = idx;
            this.next = next;
            this.hash = positionHash(rule, alt, idx, next);
        }

        // The content decides the hash, but an interned stack is only equal to itself.
        @Override public int hashCode()
        {
            return hash;
        }
    }

    // PFX_stack_hash: of a position and the stack below it.
    private static int positionHash(int rule, int alt, int idx, Stack stack)
    {
        int h = stack == null ? 17 : stack.hash;
        h = (h ^ rule) * 0x9E3779B1;
        h = (h ^ (h >>> 15) ^ (alt << 8) ^ idx) * 0x85EBCA77;
        return h ^ (h >>> 13);
    }

    private static final int PUSH_SLOTS = 8;
    private static final int START_SLOTS = 8;

    private static int pushSlot(int rule, int alt, int idx)
    {
        return (rule + 3 * alt + idx) & (PUSH_SLOTS - 1);
    }

    // The bottom of a stack whose outer context is unknown (PFX_UNKNOWN).
    static final Stack UNKNOWN = new Stack(-3, 0, 0, null);

    private record StackKey(int rule, int alt, int idx, Stack next) { }
    private final Map<StackKey, Stack> stacks = new HashMap<>();

    /**
     * Push a return position, the generated parser does this before a call that is not the last
     * term of its alternative.
     * @param rule The rule of the call.
     * @param alt The alternative of the call.
     * @param idx The term after the call.
     * @param next The stack below, null for the empty stack.
     * @return The interned stack.
     */
    public Stack push(int rule, int alt, int idx, Stack next)
    {
        if (next == null) return pushLocked(rule, alt, idx, null);
        int slot = pushSlot(rule, alt, idx);
        Stack[] pushed = next.pushed;
        if (pushed != null)
        {
            Stack s = pushed[slot];
            if (s != null && s.rule == rule && s.alt == alt && s.idx == idx) return s;
        }
        Stack s = pushLocked(rule, alt, idx, next);
        if (pushed == null)
        {
            pushed = new Stack[PUSH_SLOTS];
            next.pushed = pushed;
        }
        pushed[slot] = s;
        return s;
    }

    private synchronized Stack pushLocked(int rule, int alt, int idx, Stack next)
    {
        return pushInterned(rule, alt, idx, next);
    }

    // PFX_push
    private Stack pushInterned(int rule, int alt, int idx, Stack next)
    {
        StackKey k = new StackKey(rule, alt, idx, next);
        Stack s = stacks.get(k);
        if (s == null)
        {
            s = new Stack(rule, alt, idx, next);
            stacks.put(k, s);
        }
        return s;
    }

    // PFX_truncate: the top k return positions with an UNKNOWN bottom (exact if shallower).
    private Stack truncate(Stack s, int k)
    {
        if (s == null || s == UNKNOWN) return s;
        if (k == 0) return UNKNOWN;
        return pushInterned(s.rule, s.alt, s.idx, truncate(s.next, k - 1));
    }

    // PFX_has_unknown
    private static boolean hasUnknown(Stack s)
    {
        for (; s != null; s = s.next) if (s == UNKNOWN) return true;
        return false;
    }

    // ------------------------------------------------------------ interned negative lookahead constraints

    /** Sorted pairs (predicate, offset into the predicate), interned, null means no constraints. */
    static final class Neg
    {
        final int[] pairs;
        final int hash;

        Neg(int[] pairs)
        {
            this.pairs = pairs;
            this.hash = Arrays.hashCode(pairs) * 0xC2B2AE35;
        }
    }

    // PFX_DEAD: a predicate matched completely.
    static final Neg DEAD = new Neg(new int[0]);

    private record NegKey(int[] pairs)
    {
        @Override public boolean equals(Object o)
        {
            return o instanceof NegKey k && Arrays.equals(pairs, k.pairs);
        }

        @Override public int hashCode()
        {
            return Arrays.hashCode(pairs);
        }
    }
    private final Map<NegKey, Neg> negs = new HashMap<>();
    private Neg[] single = new Neg[0];

    // PFX_neg_make: intern the first n pairs (sorted, duplicates removed), null if empty.
    private Neg negMake(int[] pairs, int n)
    {
        if (n == 0) return null;
        long[] packed = new long[n];
        for (int i = 0; i < n; i++) packed[i] = ((long)pairs[2*i] << 32) | (pairs[2*i+1] & 0xffffffffL);
        Arrays.sort(packed);
        int m = 0;
        int[] r = new int[2 * n];
        for (int i = 0; i < n; i++)
        {
            if (i > 0 && packed[i] == packed[i-1]) continue;
            r[2*m] = (int)(packed[i] >> 32);
            r[2*m+1] = (int)packed[i];
            m++;
        }
        if (m < n) r = Arrays.copyOf(r, 2 * m);
        NegKey k = new NegKey(r);
        Neg g = negs.get(k);
        if (g == null)
        {
            g = new Neg(r);
            negs.put(k, g);
        }
        return g;
    }

    // PFX_neg_add: the constraints with the start of predicate pred added.
    private Neg negAdd(Neg g, int pred)
    {
        if (g == null)
        {
            if (pred >= single.length) single = Arrays.copyOf(single, pred + 64);
            if (single[pred] != null) return single[pred];
        }
        int n = g != null ? g.pairs.length / 2 : 0;
        int[] pairs = new int[2 * (n + 1)];
        if (n > 0) System.arraycopy(g.pairs, 0, pairs, 0, 2 * n);
        pairs[2*n] = pred;
        pairs[2*n+1] = 0;
        Neg r = negMake(pairs, n + 1);
        if (g == null) single[pred] = r;
        return r;
    }

    // PFX_set_has
    private boolean setHas(int set, int c)
    {
        long[] a = ascii[set];
        if (c < 64) return c >= 0 && ((a[0] >>> c) & 1) != 0;
        if (c < 128) return ((a[1] >>> (c - 64)) & 1) != 0;
        int[] r = sets[set];
        int lo = 0, hi = r.length / 2;
        while (lo < hi)
        {
            int m = (lo + hi) >>> 1;
            if (c < r[2*m]) hi = m;
            else if (c > r[2*m+1]) lo = m + 1;
            else return true;
        }
        return false;
    }

    // PFX_neg_step: the constraints after consuming sym, DEAD if a predicate matched completely.
    private Neg negStep(Neg g, int sym)
    {
        if (g == null || sym == EOF) return null;
        int n = g.pairs.length / 2;
        // The common case: no predicate matches sym, all constraints are satisfied.
        boolean any = false;
        for (int i = 0; i < n && !any; i++)
        {
            int pr = g.pairs[2*i], k = g.pairs[2*i+1];
            if (setHas(predsets[pred0[pr] + k], sym)) any = true;
        }
        if (!any) return null;
        int[] pairs = new int[2 * n];
        int m = 0;
        for (int i = 0; i < n; i++)
        {
            int pr = g.pairs[2*i], k = g.pairs[2*i+1];
            int len = pred0[pr+1] - pred0[pr];
            if (!setHas(predsets[pred0[pr] + k], sym)) continue;
            if (k + 1 == len) return DEAD;
            pairs[2*m] = pr;
            pairs[2*m+1] = k + 1;
            m++;
        }
        return negMake(pairs, m);
    }

    // PFX_neg_union: the union of two sets of constraints.
    private Neg negUnion(Neg a, Neg b)
    {
        if (a == null) return b;
        if (b == null || a == b) return a;
        int[] pairs = new int[a.pairs.length + b.pairs.length];
        System.arraycopy(a.pairs, 0, pairs, 0, a.pairs.length);
        System.arraycopy(b.pairs, 0, pairs, a.pairs.length, b.pairs.length);
        return negMake(pairs, pairs.length / 2);
    }

    // ------------------------------------------------------------ the ATN closure

    /** A configuration, rule WAIT_EOF: the start rule has ended, rule DONE: EOF has been read. */
    static final class Config
    {
        final int rule, alt, idx, predicted, cost;
        final Stack stack;
        final Neg neg;
        // Of the position, the stack and the constraints, where alternatives can conflict.
        final int key_hash;
        final int hash;

        Config(int rule, int alt, int idx, int predicted, int cost, Stack stack, Neg neg)
        {
            this.rule = rule;
            this.alt = alt;
            this.idx = idx;
            this.predicted = predicted;
            this.cost = cost;
            this.stack = stack;
            this.neg = neg;
            int h = positionHash(rule, alt, idx, stack);
            if (neg != null) h ^= neg.hash;
            key_hash = h;
            h = (h ^ (predicted << 16) ^ cost) * 0x27D4EB2F;
            hash = h ^ (h >>> 15);
        }

        // PFX_key_cmp
        boolean sameKey(Config c)
        {
            return rule == c.rule && alt == c.alt && idx == c.idx && stack == c.stack && neg == c.neg;
        }

        // PFX_config_eq
        boolean same(Config c)
        {
            return predicted == c.predicted && cost == c.cost && sameKey(c);
        }
    }

    /** A growing array of configurations (PFX_Vec). */
    private static final class ConfigVec
    {
        Config[] v = new Config[64];
        int n;

        void add(Config c)
        {
            if (n == v.length) v = Arrays.copyOf(v, 2 * n);
            v[n++] = c;
        }
    }

    /** A set of configurations that keeps the order they were added in (PFX_Set). */
    private static final class ConfigSet
    {
        Config[] v = new Config[32];
        int n;
        // Open addressing hash of indexes into v, a slot is used if its generation is gen.
        private int[] slot = new int[64];
        private int[] slot_gen = new int[64];
        private int gen = 1;

        // PFX_set_clear: empty the set but keep its memory, the generation makes all slots unused.
        void clear()
        {
            n = 0;
            gen++;
            if (gen == 0)
            {
                Arrays.fill(slot_gen, 0);
                gen = 1;
            }
        }

        // PFX_set_add: returns false if the configuration was already there.
        boolean add(Config c)
        {
            if ((n + 1) * 2 > slot.length) rehash();
            int mask = slot.length - 1;
            int b = c.hash & mask;
            while (slot_gen[b] == gen)
            {
                Config x = v[slot[b]];
                if (x.hash == c.hash && x.same(c)) return false;
                b = (b + 1) & mask;
            }
            if (n == v.length) v = Arrays.copyOf(v, 2 * n);
            slot_gen[b] = gen;
            slot[b] = n;
            v[n++] = c;
            return true;
        }

        // PFX_set_contains
        boolean contains(Config c)
        {
            int mask = slot.length - 1;
            for (int b = c.hash & mask; slot_gen[b] == gen; b = (b + 1) & mask)
            {
                Config x = v[slot[b]];
                if (x.hash == c.hash && x.same(c)) return true;
            }
            return false;
        }

        // PFX_set_rehash
        private void rehash()
        {
            int mask = 2 * slot.length - 1;
            slot = new int[mask + 1];
            slot_gen = new int[mask + 1];
            gen = 1;
            for (int i = 0; i < n; i++)
            {
                int b = v[i].hash & mask;
                while (slot_gen[b] == gen) b = (b + 1) & mask;
                slot_gen[b] = gen;
                slot[b] = i;
            }
        }
    }

    // PFX_is_transition
    private boolean isTransition(Config c)
    {
        if (c.rule < 0) return true;
        int k = alt0[c.rule] + c.alt;
        int len = term0[k+1] - term0[k];
        return c.idx < len && kind[term0[k] + c.idx] == 0;
    }

    // PFX_closure_raw: follow calls, returns, insertions, negative lookaheads and rule ends.
    // Each configuration is seen once, so the result has no duplicates.
    private final ConfigSet seen = new ConfigSet();
    private final ConfigVec todo = new ConfigVec();

    private void closureRaw(Config seed, ConfigVec result)
    {
        seen.clear();
        todo.n = 0;
        todo.add(seed);
        while (todo.n > 0)
        {
            Config c = todo.v[--todo.n];
            if (!seen.add(c)) continue;
            if (isTransition(c))
            {
                result.add(c);
                continue;
            }
            int k = alt0[c.rule] + c.alt;
            int t0 = term0[k];
            int len = term0[k+1] - t0;
            if (c.idx == len)
            {
                // The end of the rule.
                if (c.stack == null)
                {
                    todo.add(new Config(WAIT_EOF, 0, 0, c.predicted, c.cost, null, c.neg));
                }
                else if (c.stack == UNKNOWN)
                {
                    // SLL: continue into every call site.
                    if (c.rule == start) todo.add(new Config(WAIT_EOF, 0, 0, c.predicted, c.cost, null, c.neg));
                    for (int s = site0[c.rule]; s < site0[c.rule+1]; s++)
                    {
                        todo.add(new Config(sites[3*s], sites[3*s+1], sites[3*s+2] + 1, c.predicted, c.cost, UNKNOWN, c.neg));
                    }
                }
                else
                {
                    todo.add(new Config(c.stack.rule, c.stack.alt, c.stack.idx, c.predicted, c.cost, c.stack.next, c.neg));
                }
                continue;
            }
            int knd = kind[t0 + c.idx];
            int a = arg[t0 + c.idx];
            if (knd == 1)
            {
                // A call, a tail call pushes nothing.
                Stack s = c.stack;
                if (c.idx + 1 < len) s = pushInterned(c.rule, c.alt, c.idx + 1, c.stack);
                int nalts = alt0[a+1] - alt0[a];
                for (int i = 0; i < nalts; i++) todo.add(new Config(a, i, 0, c.predicted, c.cost + cost[a], s, c.neg));
            }
            else if (knd == 2)
            {
                // A negative lookahead constrains the following input.
                if (pred0[a+1] == pred0[a]) continue; // !'' never succeeds.
                todo.add(new Config(c.rule, c.alt, c.idx + 1, c.predicted, c.cost, c.stack, negAdd(c.neg, a)));
            }
            else
            {
                // An insertion consumes nothing.
                todo.add(new Config(c.rule, c.alt, c.idx + 1, c.predicted, c.cost, c.stack, c.neg));
            }
        }
    }

    // PFX_memo: the closure of a single configuration only depends on its position and stack, so
    // it is computed once with cost 0, no constraints and predicted 0, and adjusted for each use.
    private static final class Memo
    {
        final int hash;
        final Config seed;
        final Config[] v;
        Memo chain;

        Memo(int hash, Config seed, Config[] v)
        {
            this.hash = hash;
            this.seed = seed;
            this.v = v;
        }
    }
    private Memo[] memos = new Memo[1024];
    private int num_memos;
    private final ConfigVec memo_result = new ConfigVec();

    private Config[] memo(Config c)
    {
        int h = positionHash(c.rule, c.alt, c.idx, c.stack);
        for (Memo m = memos[h & (memos.length - 1)]; m != null; m = m.chain)
        {
            Config s = m.seed;
            if (m.hash == h && s.rule == c.rule && s.alt == c.alt && s.idx == c.idx && s.stack == c.stack) return m.v;
        }
        if (num_memos * 2 > memos.length)
        {
            Memo[] old = memos;
            memos = new Memo[2 * old.length];
            for (Memo m : old)
            {
                while (m != null)
                {
                    Memo next = m.chain;
                    addMemo(m);
                    m = next;
                }
            }
        }
        Config seed = new Config(c.rule, c.alt, c.idx, 0, 0, c.stack, null);
        memo_result.n = 0;
        closureRaw(seed, memo_result);
        Memo m = new Memo(h, seed, Arrays.copyOf(memo_result.v, memo_result.n));
        addMemo(m);
        num_memos++;
        return m.v;
    }

    private void addMemo(Memo m)
    {
        int b = m.hash & (memos.length - 1);
        m.chain = memos[b];
        memos[b] = m;
    }

    // PFX_closure: of the first n seeds.
    private void closure(Config[] seeds, int n, ConfigSet result)
    {
        for (int i = 0; i < n; i++)
        {
            Config c = seeds[i];
            if (c.rule < 0)
            {
                result.add(c);
                continue;
            }
            for (Config x : memo(c))
            {
                if (c.predicted == 0 && c.cost == 0 && c.neg == null) result.add(x);
                else result.add(new Config(x.rule, x.alt, x.idx, c.predicted, x.cost + c.cost, x.stack, negUnion(c.neg, x.neg)));
            }
        }
    }

    // PFX_matches
    private boolean matches(Config c, int sym)
    {
        if (c.rule == WAIT_EOF) return sym == EOF;
        if (c.rule == DONE) return false;
        int k = alt0[c.rule] + c.alt;
        return setHas(arg[term0[k] + c.idx], sym);
    }

    // The configuration after reading sym, null if it does not move on sym.
    private Config step(Config c, int sym)
    {
        if (!matches(c, sym)) return null;
        Neg g = negStep(c.neg, sym);
        if (g == DEAD) return null;
        if (c.rule == WAIT_EOF) return new Config(DONE, c.alt, c.idx, c.predicted, c.cost, null, g);
        return new Config(c.rule, c.alt, c.idx + 1, c.predicted, c.cost, c.stack, g);
    }

    // PFX_advance: the configurations that move on sym, advanced (not closed), added to out.
    private void advance(ConfigVec v, int sym, ConfigSet out)
    {
        for (int i = 0; i < v.n; i++)
        {
            Config c = step(v.v[i], sym);
            if (c != null) out.add(c);
        }
    }

    // PFX_move: advanced and closed.
    private final ConfigVec moved = new ConfigVec();

    private void move(ConfigVec v, int sym, ConfigSet out)
    {
        moved.n = 0;
        for (int i = 0; i < v.n; i++)
        {
            Config c = step(v.v[i], sym);
            if (c != null) moved.add(c);
        }
        closure(moved.v, moved.n, out);
    }

    // ------------------------------------------------------------ resolving conflicts with costs

    // The groups of configurations with the same position, stack and constraints, for resolve:
    // a hash table of the first configuration of each group, and for each configuration the first
    // one of its group. The other arrays are indexed with the first configuration.
    private int[] group_slot = new int[64];
    private int[] group = new int[32];
    private int[] group_min = new int[32], group_first = new int[32], group_ties = new int[32];
    private boolean[] group_many = new boolean[32];

    // PFX_resolve: where two alternatives reach the same position, stack and constraints, only the
    // cheapest survives (the first of equally cheap ones). With sll, a tie at a stack with an
    // UNKNOWN bottom is a conflict: returns false. The kept configurations are stored in out, in
    // their order. C sorts to find the groups. All configurations of a set differ, so within a
    // group two that cost the same are different alternatives.
    private boolean resolve(ConfigSet set, boolean sll, ConfigVec out)
    {
        Config[] v = set.v;
        int n = set.n;
        out.n = 0;
        if (n > group.length)
        {
            int size = Math.max(n, 2 * group.length);
            group = new int[size];
            group_min = new int[size];
            group_first = new int[size];
            group_ties = new int[size];
            group_many = new boolean[size];
        }
        int slots = 64;
        while (slots < 2 * n) slots *= 2;
        if (slots > group_slot.length) group_slot = new int[slots];
        else Arrays.fill(group_slot, 0, slots, 0);
        boolean many = false;
        for (int i = 0; i < n; i++)
        {
            Config c = v[i];
            int b = c.key_hash & (slots - 1);
            int g = -1;
            while (group_slot[b] != 0)
            {
                int x = group_slot[b] - 1;
                if (v[x].key_hash == c.key_hash && v[x].sameKey(c))
                {
                    g = x;
                    break;
                }
                b = (b + 1) & (slots - 1);
            }
            if (g < 0)
            {
                group_slot[b] = i + 1;
                group[i] = i;
                group_min[i] = c.cost;
                group_first[i] = c.predicted;
                group_ties[i] = 1;
                group_many[i] = false;
                continue;
            }
            group[i] = g;
            if (c.predicted != v[g].predicted)
            {
                group_many[g] = true;
                many = true;
            }
            if (c.cost < group_min[g])
            {
                group_min[g] = c.cost;
                group_first[g] = c.predicted;
                group_ties[g] = 1;
            }
            else if (c.cost == group_min[g])
            {
                group_first[g] = Math.min(group_first[g], c.predicted);
                group_ties[g]++;
            }
        }
        if (many && sll)
        {
            for (int i = 0; i < n; i++)
            {
                if (group[i] == i && group_ties[i] > 1 && hasUnknown(v[i].stack)) return false;
            }
        }
        for (int i = 0; i < n; i++)
        {
            int g = group[i];
            if (!group_many[g] || group_first[g] == v[i].predicted) out.add(v[i]);
        }
        return true;
    }

    // The alternative that all configurations predict, -1 if there are none, -2 if they differ.
    private static int unique(ConfigVec c)
    {
        if (c.n == 0) return -1;
        int predicted = c.v[0].predicted;
        for (int i = 1; i < c.n; i++) if (c.v[i].predicted != predicted) return -2;
        return predicted;
    }

    // ------------------------------------------------------------ the runtime SLL DFA

    // PFX_DState: identified by its seeds (the configurations that moved here). predict is the
    // alternative, -1 needs more lookahead, -2 no alternative, conflict means use LL.
    private static final class DState
    {
        final int rule;
        final Config[] key;
        final int hash;
        DState chain;
        int predict = -1;
        boolean conflict;
        final DState[] ascii = new DState[128];
        Map<Integer, DState> other;

        DState(int rule, Config[] key, int hash)
        {
            this.rule = rule;
            this.key = key;
            this.hash = hash;
        }
    }

    private DState[] dstates = new DState[1024];
    private int num_dstates;

    // The resolved closure of the most recently used state, the configurations that move on.
    private DState cfg_state;
    private final ConfigVec cfg = new ConfigVec();
    private final ConfigSet cfg_closure = new ConfigSet();

    // PFX_resolve_seeds: compute the closure of the seeds and resolve it into cfg, false on a conflict.
    private boolean resolveSeeds(Config[] seeds)
    {
        cfg_closure.clear();
        closure(seeds, seeds.length, cfg_closure);
        cfg_state = null;
        return resolve(cfg_closure, true, cfg);
    }

    // PFX_state_cfg
    private void stateCfg(DState d)
    {
        if (cfg_state == d) return;
        resolveSeeds(d.key);
        cfg_state = d;
    }

    // PFX_dstate: the cached DFA state for the seeds, its prediction from the resolved closure.
    // The identity is the set of seeds, hashed independently of the order.
    private DState dstate(int ri, ConfigSet seeds)
    {
        int h = 0;
        for (int i = 0; i < seeds.n; i++) h += seeds.v[i].hash;
        h = (h ^ ri) * 0x9E3779B1;
        h ^= h >>> 15;
        for (DState d = dstates[h & (dstates.length - 1)]; d != null; d = d.chain)
        {
            if (d.hash != h || d.rule != ri || d.key.length != seeds.n) continue;
            int i = 0;
            while (i < seeds.n && seeds.contains(d.key[i])) i++;
            if (i == seeds.n) return d;
        }
        if (num_dstates * 2 > dstates.length)
        {
            DState[] old = dstates;
            dstates = new DState[2 * old.length];
            for (DState d : old)
            {
                while (d != null)
                {
                    DState next = d.chain;
                    addDState(d);
                    d = next;
                }
            }
        }
        DState d = new DState(ri, Arrays.copyOf(seeds.v, seeds.n), h);
        if (!resolveSeeds(d.key))
        {
            d.conflict = true;
        }
        else
        {
            cfg_state = d;
            int predicted = unique(cfg);
            if (predicted == -1) d.predict = -2;
            else if (predicted >= 0) d.predict = predicted;
        }
        addDState(d);
        num_dstates++;
        return d;
    }

    private void addDState(DState d)
    {
        int b = d.hash & (dstates.length - 1);
        d.chain = dstates[b];
        dstates[b] = d;
    }

    // PFX_edge
    private static DState edge(DState d, int sym)
    {
        if (sym >= 0 && sym < 128) return d.ascii[sym];
        return d.other == null ? null : d.other.get(sym);
    }

    // PFX_add_edge
    private static void addEdge(DState d, int sym, DState to)
    {
        if (sym >= 0 && sym < 128)
        {
            d.ascii[sym] = to;
            return;
        }
        if (d.other == null) d.other = new HashMap<>();
        d.other.put(sym, to);
    }

    // PFX_start: the start states per decision and truncated context.
    private record StartKey(int rule, Stack ctx) { }
    private final Map<StartKey, DState> starts = new HashMap<>();
    // The seeds of the state being looked up.
    private final ConfigSet seeds = new ConfigSet();

    private DState start(int ri, Stack tctx)
    {
        StartKey k = new StartKey(ri, tctx);
        DState d = starts.get(k);
        if (d != null) return d;
        seeds.clear();
        int nalts = alt0[ri+1] - alt0[ri];
        for (int a = 0; a < nalts; a++) seeds.add(new Config(ri, a, 0, a, 0, tctx, null));
        d = dstate(ri, seeds);
        starts.put(k, d);
        return d;
    }

    // The start state of a decision with the full return stack of the parser.
    private DState startOf(int ri, Stack ctx)
    {
        if (ctx == null) return start(ri, null);
        int slot = ri & (START_SLOTS - 1);
        if (ctx.starts == null) ctx.starts = new DState[START_SLOTS];
        DState d = ctx.starts[slot];
        if (d != null && d.rule == ri) return d;
        if (ctx.truncated == null) ctx.truncated = truncate(ctx, CTX_K);
        d = start(ri, ctx.truncated);
        ctx.starts[slot] = d;
        return d;
    }

    private static int peek(int[] in, int n, int i)
    {
        return i < n ? in[i] : EOF;
    }

    // PFX_ll: the exact LL simulation with the full return stack.
    private final ConfigSet ll_set = new ConfigSet();
    private final ConfigVec ll_cfg = new ConfigVec();

    private int ll(int ri, Stack ctx, int[] in, int n, int pos)
    {
        int nalts = alt0[ri+1] - alt0[ri];
        Config[] alternatives = new Config[nalts];
        for (int a = 0; a < nalts; a++) alternatives[a] = new Config(ri, a, 0, a, 0, ctx, null);
        ll_set.clear();
        closure(alternatives, nalts, ll_set);
        for (int i = pos; ; i++)
        {
            resolve(ll_set, false, ll_cfg);
            int predicted = unique(ll_cfg);
            if (predicted != -2) return predicted;
            if (i > n)
            {
                // All input consumed and still ambiguous, pick the first.
                int min = Integer.MAX_VALUE;
                for (int k = 0; k < ll_cfg.n; k++) min = Math.min(min, ll_cfg.v[k].predicted);
                return min;
            }
            ll_set.clear();
            move(ll_cfg, peek(in, n, i), ll_set);
        }
    }

    /**
     * Predict the alternative of a decision (PFX_adaptive).
     * @param ri The rule of the decision, numbered as in the ATN.
     * @param ctx The return stack of the parser.
     * @param in The input code points.
     * @param n The number of input code points.
     * @param pos The position of the decision.
     * @return The alternative, or -1 if no alternative matches.
     */
    public synchronized int predict(int ri, Stack ctx, int[] in, int n, int pos)
    {
        DState d = startOf(ri, ctx);
        for (int i = pos; ; i++)
        {
            if (d.conflict) break;
            if (d.predict >= 0) return d.predict;
            if (d.predict == -2) return -1;
            if (i > n) break;
            int sym = peek(in, n, i);
            DState next = edge(d, sym);
            if (next == null)
            {
                stateCfg(d);
                seeds.clear();
                advance(cfg, sym, seeds);
                next = dstate(ri, seeds);
                addEdge(d, sym, next);
            }
            d = next;
        }
        return ll(ri, ctx, in, n, pos);
    }
}
