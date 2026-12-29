/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.Arrays;
import java.util.BitSet;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The character classes of a grammar: code points that every character set of the grammar
 * treats alike are in the same class, so the parse tables need a column per class and not one
 * per code point.
 *
 * For s = 'if' | ['a'-'z']+ the classes are: i, f, the other letters a-z, and class 0
 * for all code points that are in no set. The end of the input has a class of its own, the last.
 *
 * Nothing here changes after the constructor, so threads can share it.
 */
public final class CharClasses
{
    private static final int PAGE_BITS = 8;
    private static final int PAGE_SIZE = 1 << PAGE_BITS;
    private static final int CODE_POINTS = 0x110000;

    /** The number of classes, with the class of the end of the input. */
    public final int count;
    /** The class of the end of the input, count-1. */
    public final int end_of_input;
    /** The number of longs in a set of classes. */
    public final int words;

    /** pages[cp >> 8][cp & 0xff] is the class of the code point. Equal pages are often shared. */
    private final char[][] pages = new char[CODE_POINTS >> PAGE_BITS][];
    /** For each character set the classes in it, one bit per class. */
    private final long[][] classes_of_set;
    /** The code points where a new run of one class starts, in order, and the class of each run. */
    private final int[] run_start, run_class;

    /** Divide the code points into classes.
     * @param sets the distinct character sets of the grammar */
    public CharClasses(List<BitSet> sets)
    {
        // Every place where a set starts or ends, as code point << 32 | set number.
        long[] edges = new long[64];
        int num_edges = 0;
        for (int s = 0; s < sets.size(); s++)
        {
            BitSet set = sets.get(s);
            for (int lo = set.nextSetBit(0); lo >= 0 && lo < CODE_POINTS; )
            {
                int hi = set.nextClearBit(lo);
                if (num_edges + 2 > edges.length) edges = Arrays.copyOf(edges, edges.length * 2);
                edges[num_edges++] = (long)lo << 32 | s;
                if (hi < CODE_POINTS) edges[num_edges++] = (long)hi << 32 | s;
                lo = set.nextSetBit(hi);
            }
        }
        Arrays.sort(edges, 0, num_edges);

        // Walk over the code points. The sets that contain the current one decide its class.
        Map<BitSet, Integer> numbers = new HashMap<>();
        BitSet inside = new BitSet(sets.size());
        numbers.put(new BitSet(), 0);
        int[] starts = new int[num_edges + 1], classes = new int[num_edges + 1];
        int runs = 1;
        for (int i = 0; i < num_edges; )
        {
            int cp = (int)(edges[i] >>> 32);
            for (; i < num_edges && (int)(edges[i] >>> 32) == cp; i++) inside.flip((int)edges[i]);
            Integer c = numbers.get(inside);
            if (c == null)
            {
                c = numbers.size();
                numbers.put((BitSet)inside.clone(), c);
            }
            if (cp == 0) runs = 0;
            starts[runs] = cp;
            classes[runs++] = c;
        }
        run_start = Arrays.copyOf(starts, runs);
        run_class = Arrays.copyOf(classes, runs);
        end_of_input = numbers.size();
        count = end_of_input + 1;
        words = (count + 63) >> 6;

        classes_of_set = new long[sets.size()][words];
        for (Map.Entry<BitSet, Integer> e : numbers.entrySet())
        {
            int c = e.getValue();
            for (int s = e.getKey().nextSetBit(0); s >= 0; s = e.getKey().nextSetBit(s + 1))
            {
                classes_of_set[s][c >> 6] |= 1L << c;
            }
        }
        fillPages();
    }

    /** A page inside a single run is shared by all such pages of the class. */
    private void fillPages()
    {
        char[][] uniform = new char[count][];
        int r = 0;
        for (int p = 0; p < pages.length; p++)
        {
            int cp = p << PAGE_BITS, stop = cp + PAGE_SIZE;
            while (runStop(r) <= cp) r++;
            if (runStop(r) >= stop)
            {
                int c = run_class[r];
                if (uniform[c] == null)
                {
                    uniform[c] = new char[PAGE_SIZE];
                    Arrays.fill(uniform[c], (char)c);
                }
                pages[p] = uniform[c];
                continue;
            }
            char[] page = pages[p] = new char[PAGE_SIZE];
            while (cp < stop)
            {
                while (runStop(r) <= cp) r++;
                int to = Math.min(stop, runStop(r));
                Arrays.fill(page, cp & (PAGE_SIZE - 1), to - (p << PAGE_BITS), (char)run_class[r]);
                cp = to;
            }
        }
    }

    private int runStop(int r)
    {
        return r + 1 < run_start.length ? run_start[r + 1] : CODE_POINTS;
    }

    /** The class of a code point.
     * @param codepoint the code point, 0 to 0x10ffff
     * @return the class, 0 if no set of the grammar has the code point */
    public int classOf(int codepoint)
    {
        return pages[codepoint >> PAGE_BITS][codepoint & (PAGE_SIZE - 1)];
    }

    /** The classes of a character set.
     * @param set the number of the set in the list given to the constructor
     * @return one bit per class, not to be changed */
    long[] classesOfSet(int set)
    {
        return classes_of_set[set];
    }

    /** The code points of a set of classes, to print them.
     * @param classes one bit per class
     * @return the code points, without the end of the input */
    BitSet codePoints(long[] classes)
    {
        BitSet b = new BitSet();
        for (int r = 0; r < run_start.length; r++)
        {
            int c = run_class[r];
            if ((classes[c >> 6] >>> c & 1) != 0) b.set(run_start[r], runStop(r));
        }
        return b;
    }
}
