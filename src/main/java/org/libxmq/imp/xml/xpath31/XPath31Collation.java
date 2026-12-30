/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/**
 * The collations of select3 (F&amp;O 3.1 5.3), a port of xml_xpath31_collation.c: the codepoint
 * collation, the HTML ASCII case insensitive collation and the Unicode Collation Algorithm (UTS #10)
 * with the DUCET of XPath31CollationTables and the parameters of F&amp;O 3.1 5.3.3.
 *
 * <p>A text is first decomposed (NFD) character by character, so every code point knows the chars of
 * the source text it comes from, then canonically ordered. The collation elements are found by the
 * longest contiguous contraction, extended by the unblocked non-starters that follow (S2.1 of UTS
 * #10), else by the table or the implicit weights. Variable weighting, the case level, case first,
 * backwards secondaries and numeric digits are applied to the elements, which then give a sort key
 * or the collation units of the matching functions.</p>
 */
public final class XPath31Collation
{
    static final String CODEPOINT = "http://www.w3.org/2005/xpath-functions/collation/codepoint";
    static final String HTML_ASCII = "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive";
    static final String UCA = "http://www.w3.org/2013/collation/UCA";

    // Xp3CollationKind
    static final int KIND_CODEPOINT = 0;
    static final int KIND_HTML_ASCII = 1;
    static final int KIND_UCA = 2;

    // Xp3CollationMatch
    static final int CONTAINS = 0;    // The first match anywhere.
    static final int STARTS_WITH = 1; // A match at the start.
    static final int ENDS_WITH = 2;   // A match at the end.

    int kind;
    int strength = 3;     // 1 primary, 2 secondary, 3 tertiary, 4 quaternary, 5 identical.
    int maxVariable = 1;  // 0 space, 1 punct, 2 symbol, 3 currency.
    int alternate;        // 0 non-ignorable, 1 shifted, 2 blanked.
    boolean backwards;    // The secondary weights are compared from the end.
    boolean caseLevel;    // A level of the case (upper or lower) after the secondary level.
    int caseFirst;        // 0 the DUCET order, 1 lower first, 2 upper first.
    boolean numeric;      // A run of decimal digits collates as its number.

    private XPath31Collation()
    {
    }

    // xp3_coll_root_language
    private static boolean rootLanguage(String lang)
    {
        return lang.isEmpty() || lang.equals("en") || lang.startsWith("en-") || lang.equals("und") || lang.equals("root");
    }

    private static int indexOf(String[] names, String v)
    {
        for (int i = 0; i < names.length; i++) if (names[i].equals(v)) return i;
        return -1;
    }

    private static final String[] STRENGTHS = { "primary", "secondary", "tertiary", "quaternary", "identical" };
    private static final String[] DIGITS = { "1", "2", "3", "4", "5" };
    private static final String[] VARIABLES = { "space", "punct", "symbol", "currency" };
    private static final String[] ALTERNATES = { "non-ignorable", "shifted", "blanked" };

    /** Parse the absolute collation URI. Raises FOCH0002 when the collation is not supported. A
        UCA parameter that is unknown or has a value that is not supported is ignored with
        fallback=yes (the default) and is an error with fallback=no. */
    // xp3_collation_parse
    public static XPath31Collation parse(String uri)
    {
        XPath31Collation out = new XPath31Collation();
        if (uri.equals(CODEPOINT))
        {
            out.kind = KIND_CODEPOINT;
            return out;
        }
        if (uri.equals(HTML_ASCII))
        {
            out.kind = KIND_HTML_ASCII;
            return out;
        }
        int base = UCA.length();
        if (!uri.startsWith(UCA) || (uri.length() > base && uri.charAt(base) != '?'))
        {
            throw XPath31.raise("FOCH0002", "the collation " + uri + " is not supported");
        }
        out.kind = KIND_UCA;
        String q = uri.length() > base ? uri.substring(base + 1) : "";
        // The first pass finds fallback, which decides what an unsupported parameter is.
        boolean fallback = true;
        for (int pass = 0; pass < 2; pass++)
        {
            int p = 0;
            while (p < q.length())
            {
                int semi = q.indexOf(';', p);
                String param = q.substring(p, semi < 0 ? q.length() : semi);
                int eq = param.indexOf('=');
                String key = eq < 0 ? param : param.substring(0, eq);
                String v = eq < 0 ? "" : param.substring(eq + 1);
                boolean yes = v.equals("yes");
                boolean ok = true;
                if (key.equals("fallback"))
                {
                    ok = yes || v.equals("no");
                    if (pass == 0 && v.equals("no")) fallback = false;
                }
                else if (pass == 1)
                {
                    ok = out.parameter(key, v);
                }
                if (!ok && (pass == 0 || !fallback))
                {
                    throw XPath31.raise("FOCH0002", param + " is not supported in the collation " + uri);
                }
                p += param.length() + 1;
            }
        }
        return out;
    }

    /** Set the parameter, false when it is unknown or has a value that is not supported. */
    private boolean parameter(String key, String v)
    {
        boolean yes = v.equals("yes");
        int i;
        switch (key)
        {
            case "lang":
                return rootLanguage(v);
            case "version":
                return v.equals(XPath31CollationTables.VERSION);
            case "strength":
                i = Math.max(indexOf(STRENGTHS, v), indexOf(DIGITS, v));
                if (i < 0) return false;
                strength = i + 1;
                return true;
            case "maxVariable":
                i = indexOf(VARIABLES, v);
                if (i < 0) return false;
                maxVariable = i;
                return true;
            case "alternate":
                i = indexOf(ALTERNATES, v);
                if (i < 0) return false;
                alternate = i;
                return true;
            case "caseFirst":
                if (v.equals("lower")) caseFirst = 1;
                else if (v.equals("upper")) caseFirst = 2;
                else return false;
                return true;
            case "backwards":
            case "caseLevel":
            case "numeric":
            case "normalization":
                if (!yes && !v.equals("no")) return false;
                if (key.equals("backwards")) backwards = yes;
                else if (key.equals("caseLevel")) caseLevel = yes;
                else if (key.equals("numeric")) numeric = yes;
                // The text is always normalized (NFD), normalization=no gives the same result.
                return true;
            case "reorder":
                // Only the default order of the script groups.
                return v.isEmpty() || v.equals("default");
            default:
                return false;
        }
    }

    // The collation elements ////////////////////////////////////////////////////////////////

    /** The decomposed characters, the collation elements and their groups of a text. Xp3CollBuf. */
    private final class Elements
    {
        // The code points, and the start and end of the source character of each. Xp3CollChar.
        private int[] ch;
        private int[] from;
        private int[] to;
        private int numChars;

        // The primary, secondary, tertiary and quaternary weights of each element, whether it is
        // upper case (from its tertiary weight), and its group. Xp3CollElem.
        private int[] w = new int[4 * 64];
        private boolean[] upper = new boolean[64];
        private int[] group = new int[64];
        private int num;

        // The start and end in the source of each group, the character or the contraction that gave
        // the elements. Xp3CollGroup.
        private int[] groups;
        private int numGroups;

        private boolean afterVariable;

        // xp3_coll_build
        Elements(String s)
        {
            chars(s);
            groups = new int[2 * Math.max(numChars, 1)];
            elements();
        }

        // xp3_coll_push_group
        private int pushGroup(int start, int end)
        {
            groups[2 * numGroups] = start;
            groups[2 * numGroups + 1] = end;
            return numGroups++;
        }

        // xp3_coll_push_elem
        private void push(int p, int s, int t, int q, int g)
        {
            if (num == group.length)
            {
                w = Arrays.copyOf(w, 8 * num);
                upper = Arrays.copyOf(upper, 2 * num);
                group = Arrays.copyOf(group, 2 * num);
            }
            w[4 * num] = p;
            w[4 * num + 1] = s;
            w[4 * num + 2] = t;
            w[4 * num + 3] = q;
            // The tertiary weights of DUCET that mark an upper case letter (UTS #10, the case
            // parameters of UTS #35).
            upper[num] = t == 0x08 || t == 0x09 || t == 0x0A || t == 0x0B || t == 0x0C || t == 0x0E ||
                t == 0x11 || t == 0x12 || t == 0x1D;
            group[num++] = g;
        }

        /** The canonical decomposition (NFD) of the text, with the source of every code point. */
        // xp3_coll_chars
        private void chars(String s)
        {
            int size = s.length() + 4;
            ch = new int[size];
            from = new int[size];
            to = new int[size];
            int n = 0;
            for (int i = 0; i < s.length(); )
            {
                // A canonical decomposition has at most 4 code points.
                if (n + 4 > ch.length)
                {
                    size = 2 * ch.length;
                    ch = Arrays.copyOf(ch, size);
                    from = Arrays.copyOf(from, size);
                    to = Arrays.copyOf(to, size);
                }
                int cp = s.codePointAt(i);
                int end = i + Character.charCount(cp);
                int stop = XPath31Normalize.decompose(cp, false, ch, n);
                for (; n < stop; n++)
                {
                    from[n] = i;
                    to[n] = end;
                }
                i = end;
            }
            numChars = n;
            // The canonical ordering: a stable sort of each run of non-starters by their class.
            for (int i = 1; i < n; i++)
            {
                int ci = XPath31Normalize.combiningClass(ch[i]);
                if (ci == 0) continue;
                int c = ch[i], f = from[i], t = to[i];
                int j = i;
                while (j > 0 && XPath31Normalize.combiningClass(ch[j - 1]) > ci)
                {
                    ch[j] = ch[j - 1];
                    from[j] = from[j - 1];
                    to[j] = to[j - 1];
                    j--;
                }
                ch[j] = c;
                from[j] = f;
                to[j] = t;
            }
        }

        /** Add the raw collation element ce of the group with the variable weighting of the collation. */
        // xp3_coll_weigh
        private void weigh(int ce, int g)
        {
            int p = ce >>> 16, s = ce >> 5 & 0x1FF, t = ce & 0x1F;
            if (alternate == 0)
            {
                push(p, s, t, 0, g);
                return;
            }
            boolean variable = p != 0 && p <= XPath31CollationTables.VARIABLE_TOP[maxVariable];
            if (variable)
            {
                // Shifted keeps the primary as the quaternary weight, blanked drops the element.
                push(0, 0, 0, alternate == 1 ? p : 0, g);
                afterVariable = true;
            }
            else if ((p == 0 && s == 0 && t == 0) || (p == 0 && afterVariable))
            {
                push(0, 0, 0, 0, g);
            }
            else
            {
                push(p, s, t, alternate == 1 ? 0xFFFF : 0, g);
                if (p != 0) afterVariable = false;
            }
        }

        /** Whether the code points seq of n match the contraction k exactly. */
        // xp3_coll_is
        private boolean is(int k, int[] seq, int n)
        {
            if (XPath31CollationTables.contractionLength(k) != n) return false;
            for (int i = 0; i < n; i++) if (XPath31CollationTables.contractionChar(k, i) != seq[i]) return false;
            return true;
        }

        /** The collation elements of the decomposed text. */
        // xp3_coll_elements
        private void elements()
        {
            int n = numChars;
            boolean[] used = new boolean[n];
            int[] ces = new int[XPath31CollationTables.MAX_ELEMENTS];
            int[] seq = new int[XPath31CollationTables.MAX_ELEMENTS];
            for (int i = 0; i < n; )
            {
                if (used[i])
                {
                    i++;
                    continue;
                }
                int cp = ch[i];
                if (numeric && XPath31CollationTables.digit(cp) >= 0)
                {
                    // A run of decimal digits is one group: the primary of 0, then the number of
                    // significant digits, then the digits, so that the primaries order by value.
                    int j = i;
                    while (j < n && !used[j] && XPath31CollationTables.digit(ch[j]) >= 0) j++;
                    int k = i;
                    while (k + 1 < j && XPath31CollationTables.digit(ch[k]) == 0) k++;
                    int g = pushGroup(from[i], to[j - 1]);
                    XPath31CollationTables.lookup(0x30, ces);
                    int zero = ces[0] & 0xFFFF0000;
                    int digits = Math.min(j - k, 0x7AFF);
                    weigh(zero | (0x20 << 5) | 0x02, g);
                    weigh((0x8000 + digits) << 16 | (0x20 << 5) | 0x02, g);
                    for (; k < j; k++)
                    {
                        int m = XPath31CollationTables.lookup(ch[k], ces);
                        for (int x = 0; x < m; x++) weigh(ces[x], g);
                    }
                    i = j;
                    continue;
                }
                int start = from[i], end = to[i];
                int list = XPath31CollationTables.firstContraction(cp);
                int best = -1;
                int consumed = 1;
                if (list >= 0)
                {
                    // The longest contraction of the contiguous code points.
                    int bestLength = 0;
                    for (int k = list; XPath31CollationTables.contractionStarts(k, cp); k++)
                    {
                        int len = XPath31CollationTables.contractionLength(k);
                        if (i + len > n || len <= bestLength) continue;
                        boolean ok = true;
                        for (int m = 1; m < len && ok; m++) ok = !used[i + m] && ch[i + m] == XPath31CollationTables.contractionChar(k, m);
                        if (!ok) continue;
                        best = k;
                        bestLength = len;
                    }
                    if (best >= 0) consumed = bestLength;
                    // Extend it with the unblocked non-starters that follow (S2.1.1-S2.1.3).
                    int len = consumed;
                    seq[0] = cp;
                    for (int m = 1; m < len; m++) seq[m] = XPath31CollationTables.contractionChar(best, m);
                    int blocking = 0;
                    for (int j = i + consumed; j < n && len < seq.length; j++)
                    {
                        if (used[j]) continue;
                        int cc = XPath31Normalize.combiningClass(ch[j]);
                        if (cc == 0) break;
                        if (blocking < cc)
                        {
                            seq[len] = ch[j];
                            int found = -1;
                            for (int k = list; found < 0 && XPath31CollationTables.contractionStarts(k, cp); k++) if (is(k, seq, len + 1)) found = k;
                            if (found >= 0)
                            {
                                best = found;
                                len++;
                                used[j] = true;
                                start = Math.min(start, from[j]);
                                end = Math.max(end, to[j]);
                                continue;
                            }
                        }
                        blocking = Math.max(blocking, cc);
                    }
                }
                for (int m = 1; m < consumed; m++)
                {
                    start = Math.min(start, from[i + m]);
                    end = Math.max(end, to[i + m]);
                }
                int g = pushGroup(start, end);
                int m = best >= 0 ? XPath31CollationTables.contractionElements(best, ces) : XPath31CollationTables.lookup(cp, ces);
                for (int x = 0; x < m; x++) weigh(ces[x], g);
                i += consumed;
            }
        }

        /** The case weight of an element on the case level, and the case bits of a tertiary weight. */
        // xp3_coll_case
        private int caseWeight(int i)
        {
            return upper[i] == (caseFirst == 2) ? 1 : 2;
        }

        // xp3_coll_tertiary
        private int tertiary(int i)
        {
            if (caseFirst == 0 || caseLevel) return w[4 * i + 2];
            return caseWeight(i) << 5 | w[4 * i + 2];
        }
    }

    // The keys //////////////////////////////////////////////////////////////////////////////

    /** The bytes of a key. Xp3CollKey. */
    private static final class Key
    {
        private byte[] k = new byte[64];
        private int n;

        // xp3_coll_put
        void put(int b)
        {
            if (n == k.length) k = Arrays.copyOf(k, 2 * n);
            k[n++] = (byte)b;
        }

        // xp3_coll_put16
        void put16(int w)
        {
            put(w >> 8);
            put(w);
        }
    }

    // xp3_coll_lower_ascii
    private static String lowerAscii(String s)
    {
        StringBuilder b = new StringBuilder(s);
        for (int i = 0; i < b.length(); i++) if (b.charAt(i) >= 'A' && b.charAt(i) <= 'Z') b.setCharAt(i, (char)(b.charAt(i) + 32));
        return b.toString();
    }

    /** The collation key of the text s: two texts compare like the bytes without sign of their
        keys (a shorter key that is a prefix sorts first). */
    // xp3_collation_key
    byte[] key(String s)
    {
        // The UTF-8 bytes order like the code points.
        if (kind != KIND_UCA) return (kind == KIND_HTML_ASCII ? lowerAscii(s) : s).getBytes(StandardCharsets.UTF_8);
        Elements b = new Elements(s);
        // The levels are separated by 0000, which is lower than every weight.
        Key k = new Key();
        for (int i = 0; i < b.num; i++) if (b.w[4 * i] != 0) k.put16(b.w[4 * i]);
        if (strength >= 2)
        {
            k.put16(0);
            for (int x = 0; x < b.num; x++)
            {
                int i = backwards ? b.num - 1 - x : x;
                if (b.w[4 * i + 1] != 0) k.put16(b.w[4 * i + 1]);
            }
        }
        if (caseLevel)
        {
            k.put16(0);
            for (int i = 0; i < b.num; i++) if (b.w[4 * i] != 0) k.put16(b.caseWeight(i));
        }
        if (strength >= 3)
        {
            k.put16(0);
            for (int i = 0; i < b.num; i++) if (b.w[4 * i + 2] != 0) k.put16(b.tertiary(i));
        }
        if (strength >= 4 && alternate == 1)
        {
            k.put16(0);
            for (int i = 0; i < b.num; i++) if (b.w[4 * i + 3] != 0) k.put16(b.w[4 * i + 3]);
        }
        if (strength >= 5)
        {
            // The identical level: the code points of the NFD.
            k.put16(0);
            for (int i = 0; i < b.numChars; i++)
            {
                k.put(b.ch[i] >> 16);
                k.put16(b.ch[i]);
            }
        }
        return Arrays.copyOf(k.k, k.n);
    }

    /** Compare the texts with the collation: -1, 0 or 1. */
    // xp3_collation_compare
    int compare(String a, String b)
    {
        return Integer.signum(Arrays.compareUnsigned(key(a), key(b)));
    }

    // Matching //////////////////////////////////////////////////////////////////////////////

    /** The most weights of a collation unit. */
    // XP3_COLL_UNIT
    private static final int UNIT = 5;

    /** The collation units for matching: the weights of the levels of the strength of the elements that are
        not ignorable at that strength, and the group of each. Xp3CollUnit. */
    private final class Units
    {
        private final int[] w;
        private final int[] group;
        private int num;

        // xp3_coll_units, xp3_coll_unit
        Units(Elements b)
        {
            w = new int[UNIT * b.num];
            group = new int[b.num];
            for (int i = 0; i < b.num; i++)
            {
                int at = UNIT * num, n = at;
                Arrays.fill(w, at, at + UNIT, 0);
                w[n++] = b.w[4 * i];
                if (strength >= 2) w[n++] = b.w[4 * i + 1];
                if (caseLevel) w[n++] = b.w[4 * i] != 0 ? b.caseWeight(i) : 0;
                if (strength >= 3) w[n++] = b.tertiary(i);
                if (strength >= 4 && alternate == 1) w[n++] = b.w[4 * i + 3];
                boolean ignorable = true;
                for (int x = at; x < n; x++) if (w[x] != 0) ignorable = false;
                if (!ignorable) group[num++] = b.group[i];
            }
        }
    }

    // xp3_coll_find_bytes
    private static int[] findChars(String s, String t, int match)
    {
        int at = match == CONTAINS ? s.indexOf(t) : match == STARTS_WITH ? 0 : s.length() - t.length();
        if (at < 0 || !s.startsWith(t, at)) return null;
        return new int[] { at, at + t.length() };
    }

    /** Find the collation units of t in s (F&amp;O 5.3.1, minimal match): the start and the end in s of
        the characters that the matched units come from, null when there is no match. An empty
        match is at the start (at the end for ends-with). */
    // xp3_collation_find
    int[] find(String s, String t, int match)
    {
        if (kind == KIND_CODEPOINT) return findChars(s, t, match);
        if (kind == KIND_HTML_ASCII) return findChars(lowerAscii(s), lowerAscii(t), match);
        Elements sb = new Elements(s);
        Units su = new Units(sb), tu = new Units(new Elements(t));
        int ns = su.num, nt = tu.num;
        if (nt == 0)
        {
            int at = match == ENDS_WITH ? s.length() : 0;
            return new int[] { at, at };
        }
        if (nt > ns) return null;
        int first = match == ENDS_WITH ? ns - nt : 0;
        int last = match == STARTS_WITH ? 0 : ns - nt;
        for (int k = first; k <= last; k++)
        {
            // The match covers whole groups: no contraction or expansion is split.
            if (k > 0 && su.group[k - 1] == su.group[k]) continue;
            if (k + nt < ns && su.group[k + nt] == su.group[k + nt - 1]) continue;
            boolean ok = true;
            for (int x = 0; x < UNIT * nt && ok; x++) ok = su.w[UNIT * k + x] == tu.w[x];
            if (!ok) continue;
            int a = Integer.MAX_VALUE, z = 0;
            for (int x = 0; x < nt; x++)
            {
                int g = su.group[k + x];
                a = Math.min(a, sb.groups[2 * g]);
                z = Math.max(z, sb.groups[2 * g + 1]);
            }
            return new int[] { a, z };
        }
        return null;
    }
}
