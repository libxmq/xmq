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
        }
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

        Neg(int[] pairs)
        {
            this.pairs = pairs;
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
    record Config(int rule, int alt, int idx, int predicted, int cost, Stack stack, Neg neg) { }

    // PFX_is_transition
    private boolean isTransition(Config c)
    {
        if (c.rule < 0) return true;
        int k = alt0[c.rule] + c.alt;
        int len = term0[k+1] - term0[k];
        return c.idx < len && kind[term0[k] + c.idx] == 0;
    }

    // PFX_closure_raw: follow calls, returns, insertions, negative lookaheads and rule ends.
    private void closureRaw(Config seed, Set<Config> result)
    {
        Set<Config> seen = new HashSet<>();
        ArrayList<Config> todo = new ArrayList<>();
        todo.add(seed);
        while (!todo.isEmpty())
        {
            Config c = todo.remove(todo.size() - 1);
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
    private record MemoKey(int rule, int alt, int idx, Stack stack) { }
    private final Map<MemoKey, Config[]> memos = new HashMap<>();

    private Config[] memo(Config c)
    {
        MemoKey k = new MemoKey(c.rule, c.alt, c.idx, c.stack);
        Config[] m = memos.get(k);
        if (m == null)
        {
            Set<Config> set = new LinkedHashSet<>();
            closureRaw(new Config(c.rule, c.alt, c.idx, 0, 0, c.stack, null), set);
            m = set.toArray(new Config[0]);
            memos.put(k, m);
        }
        return m;
    }

    // PFX_closure
    private void closure(Collection<Config> seeds, Set<Config> result)
    {
        for (Config c : seeds)
        {
            if (c.rule < 0)
            {
                result.add(c);
                continue;
            }
            for (Config x : memo(c))
            {
                result.add(new Config(x.rule, x.alt, x.idx, c.predicted, x.cost + c.cost, x.stack, negUnion(c.neg, x.neg)));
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

    // PFX_advance: the configurations that move on sym, advanced (not closed), added to out.
    private void advance(Collection<Config> v, int sym, Collection<Config> out)
    {
        for (Config c : v)
        {
            if (!matches(c, sym)) continue;
            Neg g = negStep(c.neg, sym);
            if (g == DEAD) continue;
            if (c.rule == WAIT_EOF) out.add(new Config(DONE, c.alt, c.idx, c.predicted, c.cost, null, g));
            else out.add(new Config(c.rule, c.alt, c.idx + 1, c.predicted, c.cost, c.stack, g));
        }
    }

    // PFX_move: advanced and closed.
    private void move(Collection<Config> v, int sym, Set<Config> out)
    {
        List<Config> moved = new ArrayList<>();
        advance(v, sym, moved);
        closure(moved, out);
    }

    // ------------------------------------------------------------ resolving conflicts with costs

    private record Key(int rule, int alt, int idx, Stack stack, Neg neg) { }

    // PFX_resolve: where two alternatives reach the same position, stack and constraints, only the
    // cheapest survives (the first of equally cheap ones). With sll, a tie at a stack with an
    // UNKNOWN bottom is a conflict: returns null. The kept configurations keep their order.
    private static List<Config> resolve(Collection<Config> v, boolean sll)
    {
        // The cheapest cost of each alternative at each key.
        Map<Key, TreeMap<Integer, Integer>> at = new HashMap<>();
        for (Config c : v)
        {
            at.computeIfAbsent(new Key(c.rule, c.alt, c.idx, c.stack, c.neg), k -> new TreeMap<>())
                .merge(c.predicted, c.cost, Math::min);
        }
        Map<Key, Integer> keep = new HashMap<>();
        for (Map.Entry<Key, TreeMap<Integer, Integer>> e : at.entrySet())
        {
            TreeMap<Integer, Integer> m = e.getValue();
            if (m.size() < 2) continue;
            int min = Integer.MAX_VALUE, first = -1, cheapest = 0;
            for (Map.Entry<Integer, Integer> a : m.entrySet())
            {
                if (a.getValue() < min) { min = a.getValue(); first = a.getKey(); cheapest = 1; }
                else if (a.getValue() == min) cheapest++;
            }
            if (cheapest > 1 && sll && hasUnknown(e.getKey().stack)) return null;
            keep.put(e.getKey(), first);
        }
        List<Config> r = new ArrayList<>(v.size());
        for (Config c : v)
        {
            Integer first = keep.isEmpty() ? null : keep.get(new Key(c.rule, c.alt, c.idx, c.stack, c.neg));
            if (first == null || first == c.predicted) r.add(c);
        }
        return r;
    }

    // ------------------------------------------------------------ the runtime SLL DFA

    // PFX_DState: identified by its seeds (the configurations that moved here). predict is the
    // alternative, -1 needs more lookahead, -2 no alternative, conflict means use LL.
    private static final class DState
    {
        final int rule;
        final Set<Config> key;
        int predict = -1;
        boolean conflict;
        final DState[] ascii = new DState[128];
        Map<Integer, DState> other;

        DState(int rule, Set<Config> key)
        {
            this.rule = rule;
            this.key = key;
        }
    }

    private record DKey(int rule, Set<Config> seeds) { }
    private final Map<DKey, DState> dstates = new HashMap<>();

    // The resolved closure of the most recently used state, the configurations that move on.
    private DState cfg_state;
    private List<Config> cfg;

    // PFX_resolve_seeds: compute the closure of the seeds and resolve it into cfg, false on a conflict.
    private boolean resolveSeeds(Set<Config> seeds)
    {
        Set<Config> set = new LinkedHashSet<>();
        closure(seeds, set);
        cfg_state = null;
        cfg = resolve(set, true);
        return cfg != null;
    }

    // PFX_state_cfg
    private void stateCfg(DState d)
    {
        if (cfg_state == d) return;
        resolveSeeds(d.key);
        cfg_state = d;
    }

    // PFX_dstate: the cached DFA state for the seeds, its prediction from the resolved closure.
    private DState dstate(int ri, Set<Config> seeds)
    {
        DKey k = new DKey(ri, seeds);
        DState d = dstates.get(k);
        if (d != null) return d;
        Set<Config> key = new LinkedHashSet<>(seeds);
        d = new DState(ri, key);
        if (!resolveSeeds(key))
        {
            d.conflict = true;
        }
        else
        {
            cfg_state = d;
            int predicted = -1;
            boolean unique = true;
            for (Config c : cfg)
            {
                if (predicted == -1) predicted = c.predicted;
                else if (predicted != c.predicted) { unique = false; break; }
            }
            if (predicted == -1) d.predict = -2;
            else if (unique) d.predict = predicted;
        }
        dstates.put(new DKey(ri, key), d);
        return d;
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

    private DState start(int ri, Stack tctx)
    {
        StartKey k = new StartKey(ri, tctx);
        DState d = starts.get(k);
        if (d != null) return d;
        Set<Config> set = new LinkedHashSet<>();
        int nalts = alt0[ri+1] - alt0[ri];
        for (int a = 0; a < nalts; a++) set.add(new Config(ri, a, 0, a, 0, tctx, null));
        d = dstate(ri, set);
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
    private int ll(int ri, Stack ctx, int[] in, int n, int pos)
    {
        int nalts = alt0[ri+1] - alt0[ri];
        List<Config> seeds = new ArrayList<>();
        for (int a = 0; a < nalts; a++) seeds.add(new Config(ri, a, 0, a, 0, ctx, null));
        Set<Config> set = new LinkedHashSet<>();
        closure(seeds, set);
        for (int i = pos; ; i++)
        {
            List<Config> c = resolve(set, false);
            int predicted = -1;
            boolean unique = true;
            for (Config x : c)
            {
                if (predicted == -1) predicted = x.predicted;
                else if (predicted != x.predicted) { unique = false; break; }
            }
            if (predicted == -1 || unique) return predicted;
            if (i > n)
            {
                // All input consumed and still ambiguous, pick the first.
                int min = Integer.MAX_VALUE;
                for (Config x : c) min = Math.min(min, x.predicted);
                return min;
            }
            set = new LinkedHashSet<>();
            move(c, peek(in, n, i), set);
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
                Set<Config> seeds = new LinkedHashSet<>();
                advance(cfg, sym, seeds);
                next = dstate(ri, seeds);
                addEdge(d, sym, next);
            }
            d = next;
        }
        return ll(ri, ctx, in, n, pos);
    }
}
