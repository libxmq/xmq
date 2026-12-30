/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

/**
 * The tables of numbers of the generated classes XPath31Case, XPath31Normalize,
 * XPath31CollationTables and XPath31Unicode. They are string literals, written by
 * scripts/java_tables.py and scripts/GenUnicodeCategories.java, since an array initializer
 * is code that fills the array, and a method has at most 64 kB of code.
 */
final class XPath31Tables
{
    private XPath31Tables()
    {
    }

    /** The value of a digit, A-Z a-z 0-9 + /. */
    private static int digit(char c)
    {
        if (c >= 'a') return c - 'a' + 26;
        if (c >= 'A') return c - 'A';
        if (c >= '0') return c - '0' + 52;
        return c == '+' ? 62 : 63;
    }

    /** The count numbers of a table with rows of columns numbers. Each is the difference to the
        number columns before it, zigzag coded (0, -1, 1, -2...) into digits of 5 bits, the lowest
        first, where the value 32 marks that more digits follow. */
    static int[] decode(int count, int columns, String... parts)
    {
        int[] out = new int[count];
        int n = 0, value = 0, shift = 0;
        for (String part : parts)
        {
            for (int i = 0; i < part.length(); i++)
            {
                int d = digit(part.charAt(i));
                value |= (d & 31) << shift;
                shift += 5;
                if ((d & 32) != 0) continue;
                out[n] = (value >>> 1 ^ -(value & 1)) + (n >= columns ? out[n - columns] : 0);
                n++;
                value = shift = 0;
            }
        }
        if (n != count) throw new IllegalStateException("a table has " + n + " numbers, not " + count);
        return out;
    }

    /** The index of the row of the table whose first number is key, -1 for none. The rows are sorted. */
    static int find(int[] t, int columns, int key)
    {
        int lo = 0, hi = t.length / columns;
        while (lo < hi)
        {
            int mid = (lo + hi) >>> 1;
            if (t[columns * mid] < key) lo = mid + 1;
            else hi = mid;
        }
        return columns * lo < t.length && t[columns * lo] == key ? columns * lo : -1;
    }

    /** Whether the number is in one of the sorted ranges, from and to inclusive. */
    // category_has_code, xp3_uca_in_ranges
    static boolean inRanges(int[] t, int c)
    {
        int lo = 0, hi = t.length / 2;
        while (lo < hi)
        {
            int mid = (lo + hi) >>> 1;
            if (c < t[2 * mid]) hi = mid;
            else if (c > t[2 * mid + 1]) lo = mid + 1;
            else return true;
        }
        return false;
    }
}
