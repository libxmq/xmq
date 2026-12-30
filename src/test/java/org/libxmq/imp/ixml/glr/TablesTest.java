/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import static org.junit.Assert.*;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.BitSet;
import java.util.HashSet;
import java.util.List;
import java.util.Random;
import java.util.Set;

import org.junit.Test;
import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.ixml.glr.Grammar.Call;
import org.libxmq.imp.ixml.glr.Grammar.Chars;
import org.libxmq.imp.ixml.glr.Grammar.Not;
import org.libxmq.imp.ixml.glr.Grammar.Production;
import org.libxmq.imp.ixml.glr.Grammar.Symbol;

public class TablesTest
{
    private static Tables tables(String grammar)
    {
        return new Tables(new Grammar(IXMLGrammar.parse(grammar)));
    }

    @Test public void classes()
    {
        Tables t = tables("s = 'if' | ['a'-'z']+ | ~['a'-'z'; #1F600].");
        CharClasses c = t.classes;
        // i, f, the other letters, the rest, the code point outside all sets, and the end.
        assertEquals(6, c.count);
        assertEquals(c.classOf('a'), c.classOf('z'));
        assertNotEquals(c.classOf('i'), c.classOf('a'));
        assertNotEquals(c.classOf('i'), c.classOf('f'));
        assertEquals(c.classOf('A'), c.classOf(0x10ffff));
        assertEquals(c.classOf('A'), c.classOf(0));
        assertEquals(0, c.classOf(0x1f600));
        assertEquals(c.classOf('A'), c.classOf(0x1f601));
    }

    @Test public void overlappingSetsAreNoConflict()
    {
        assertEquals(0, tables("s = 'ab' | ['a'-'z'], 'c'.").num_conflicts);
        assertEquals(0, tables("s = ('ab' | ['a'-'z'], 'c')+.").num_conflicts);
    }

    @Test public void theNotDecidesWhereARepetitionEnds()
    {
        assertTrue(tables("s = w+. w = ['a'-'z']+.").num_conflicts > 0);
        assertEquals(0, tables("s = w+. w = ['a'-'z']+, !['a'-'z'].").num_conflicts);
        assertEquals(0, tables("s = w+. w = ['a'-'z']+, end. end = !['a'-'z'].").num_conflicts);
    }

    @Test public void dump()
    {
        assertEquals("""
            5 states, 4 classes, 1 conflicts
            state 0
                accept → · s
                'a'  shift 2
                s  goto 1
            state 1
                s → s · 'b' s
                accept → s ·
                'b'  shift 3
                end  accept
            state 2
                s → 'a' ·
                'b' end  reduce s → 'a'
            state 3
                s → s 'b' · s
                'a'  shift 2
                s  goto 4
            state 4
                s → s · 'b' s
                s → s 'b' s ·
                'b'  CONFLICT shift 3, reduce s → s 'b' s
                end  reduce s → s 'b' s
            """, tables("s = s, 'b', s | 'a'.").dump(false));
    }

    /** Random grammars with character sets, nots, empty rules and all kinds of recursion. A
     * simple parser that uses the tables must accept the same inputs as a recognizer that
     * tries everything. */
    @Test public void randomGrammars()
    {
        Random random = new Random(4711);
        int accepted = 0, rejected = 0, unknown = 0;
        for (int i = 0; i < 500; i++)
        {
            String source = randomGrammar(random);
            Tables t = tables(source);
            for (int n = 0; n < 31; n++)
            {
                // All strings of a and b up to four characters.
                String input = Integer.toBinaryString(n + 1).substring(1).replace('0', 'a').replace('1', 'b');
                boolean expected = matches(t.grammar, input);
                Boolean actual = parse(t, input);
                if (actual == null) unknown++;
                else assertEquals(source + " on '" + input + "'\n" + t.dump(false), expected, actual);
                if (actual != null && actual) accepted++;
                if (actual != null && !actual) rejected++;
            }
        }
        // Most of them are decided, in both ways.
        assertTrue("" + accepted, accepted > 1000);
        assertTrue("" + rejected, rejected > 1000);
        assertTrue("" + unknown, unknown < accepted + rejected);
    }

    private static String randomGrammar(Random random)
    {
        String[] terminals = { "'a'", "'b'", "['a'; 'b']", "~['a']", "'ab'", "+'x'", "!'a'", "!'b'", "!'ab'", "!~[]", "!['a'; 'b']",
                               "s", "t", "u", "s", "t", "u", "t?", "'a'*", "u+", "'a'", "'b'" };
        StringBuilder b = new StringBuilder();
        for (String rule : new String[] { "s", "t", "u" })
        {
            b.append(rule).append(" = ");
            int alternatives = 1 + random.nextInt(3);
            for (int a = 0; a < alternatives; a++)
            {
                if (a > 0) b.append(" | ");
                int symbols = random.nextInt(4);
                for (int k = 0; k < symbols; k++) b.append(k > 0 ? ", " : "").append(terminals[random.nextInt(terminals.length)]);
            }
            b.append(". ");
        }
        return b.toString();
    }

    /** Find what every rule matches, until nothing more is found. */
    private static boolean matches(Grammar g, String input)
    {
        Set<String> found = new HashSet<>();
        for (int before = -1; before != found.size(); )
        {
            before = found.size();
            for (Production p : g.productions)
            {
                for (int from = 0; from <= input.length(); from++)
                {
                    BitSet ends = new BitSet();
                    ends.set(from);
                    for (Symbol s : p.symbols)
                    {
                        BitSet next = new BitSet();
                        for (int e = ends.nextSetBit(0); e >= 0; e = ends.nextSetBit(e + 1))
                        {
                            if (s instanceof Chars c)
                            {
                                if (e < input.length() && c.set().get(input.charAt(e))) next.set(e + 1);
                            }
                            else if (s instanceof Call c)
                            {
                                for (int to = e; to <= input.length(); to++)
                                {
                                    if (found.contains(c.rule().name + " " + e + " " + to)) next.set(to);
                                }
                            }
                            else if (!(s instanceof Not n) || !forbids(n, input, e)) next.set(e);
                        }
                        ends = next;
                    }
                    for (int e = ends.nextSetBit(0); e >= 0; e = ends.nextSetBit(e + 1)) found.add(p.rule.name + " " + from + " " + e);
                }
            }
        }
        return found.contains(g.start.name + " 0 " + input.length());
    }

    private static boolean forbids(Not n, String input, int at)
    {
        for (int i = 0; i < n.forbidden().size(); i++)
        {
            if (at + i >= input.length() || !n.forbidden().get(i).get(input.charAt(at + i))) return false;
        }
        return true;
    }

    /** Parse by keeping every possible stack.
     * @return null if there are too many stacks to tell */
    private static Boolean parse(Tables t, String input)
    {
        Set<List<Integer>> stacks = new HashSet<>();
        stacks.add(List.of(0));
        boolean cut = false;
        for (int at = 0; at <= input.length(); at++)
        {
            int here = at, c = at < input.length() ? t.classes.classOf(input.charAt(at)) : t.classes.end_of_input;
            Set<List<Integer>> next = new HashSet<>();
            List<List<Integer>> todo = new ArrayList<>(stacks);
            for (int i = 0; i < todo.size(); i++)
            {
                List<Integer> stack = todo.get(i);
                int a = t.action[stack.get(stack.size() - 1) * t.classes.count + c];
                if (a == 0) continue;
                int first = 0, count = 1;
                boolean conflict = (a & 3) == Tables.CONFLICT;
                if (conflict)
                {
                    count = t.conflicts[a >> 2];
                    first = (a >> 2) + 1;
                }
                for (int k = 0; k < count; k++)
                {
                    int one = conflict ? t.conflicts[first + k] : a;
                    if ((one & 3) == Tables.SHIFT)
                    {
                        List<Integer> s = new ArrayList<>(stack);
                        s.add(one >> 2);
                        next.add(s);
                        continue;
                    }
                    int p = one >> 2;
                    if (p == t.accept_production) return true;
                    if (t.checks[p] != null && Arrays.stream(t.checks[p]).anyMatch(f -> forbids(t, f, input, here))) continue;
                    List<Integer> s = new ArrayList<>(stack.subList(0, stack.size() - t.length[p]));
                    s.add(t.goTo(s.get(s.size() - 1), t.left[p]));
                    if (s.size() > 14 || todo.size() > 400) cut = true;
                    else if (stacks.add(s)) todo.add(s);
                }
            }
            stacks = next;
        }
        return cut ? null : false;
    }

    private static boolean forbids(Tables t, long[][] check, String input, int at)
    {
        for (int i = 0; i < check.length; i++)
        {
            if (at + i >= input.length()) return false;
            int c = t.classes.classOf(input.charAt(at + i));
            if ((check[i][c >> 6] >>> c & 1) == 0) return false;
        }
        return true;
    }
}
