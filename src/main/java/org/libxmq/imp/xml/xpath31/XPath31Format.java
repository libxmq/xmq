/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import org.libxmq.imp.xml.xpath31.XPath31DateTime.DateTime;
import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;

/**
 * The formatting functions of XPath 3.1, a port of xml_xpath31_format.c: fn:format-integer (F&amp;O
 * 3.1 section 4.6.1), fn:format-number (4.7) and fn:format-date, format-time and format-dateTime
 * (9.8.4). The languages, numbering sequences and calendars are described in xml_xpath31_format.h.
 * An invalid picture is the error FODF1310 for numbers and FOFD1340 for dates.
 */
public final class XPath31Format
{
    private XPath31Format()
    {
    }

    // The most grouping separators of one picture.
    private static final int MAX_GROUPS = 64;
    // A count of digits that no value reaches, for unlimited widths.
    private static final int UNLIMITED = 1000000;

    /** The properties of a decimal format (Xp3DecimalFormat, F&amp;O 4.7.1), the characters are code
        points. These are those of the unnamed decimal format (xp3_decimal_format_default). */
    public static final class DecimalFormat
    {
        public int decimalSeparator = '.';
        public int groupingSeparator = ',';
        public int exponentSeparator = 'e';
        public int minusSign = '-';
        public int percent = '%';
        public int perMille = 0x2030;
        public int zeroDigit = '0';
        public int digit = '#';
        public int patternSeparator = ';';
        public String infinity = "Infinity";
        public String nan = "NaN";
    }

    // Unicode //////////////////////////////////////////////////////////////////////////////

    /** The ranges of the category Nd (unicode_Nd of text.c). Java 21 has the categories of Unicode 15. */
    private static final int[] ND = XPath31Unicode.category("Nd");

    /** The zero of the digit family of the code point (category Nd), or 0 when it is not a
        decimal digit. */
    // xp3_digit_zero
    public static int digitZero(int cp)
    {
        // Every range of Nd is made of whole digit families, each starts with its zero.
        int lo = 0, hi = ND.length / 2;
        while (lo < hi)
        {
            int mid = (lo + hi) >>> 1;
            if (cp < ND[2 * mid]) hi = mid;
            else if (cp > ND[2 * mid + 1]) lo = mid + 1;
            else return ND[2 * mid] + (cp - ND[2 * mid]) / 10 * 10;
        }
        return 0;
    }

    /** Whether the code point is a letter or a number (Nd Nl No Lu Ll Lt Lm Lo), which a
        grouping separator of format-integer is not. */
    // xp3_fmt_is_alnum
    public static boolean isAlnum(int cp)
    {
        if (cp < 0x80) return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
        for (int[] part : XPath31Unicode.categoryParts("L")) if (XPath31Tables.inRanges(part, cp)) return true;
        for (int[] part : XPath31Unicode.categoryParts("N")) if (XPath31Tables.inRanges(part, cp)) return true;
        return false;
    }

    // Format tokens ////////////////////////////////////////////////////////////////////////

    // Xp3FmtTokKind
    private static final int TOK_DECIMAL = 0;   // A decimal digit pattern.
    private static final int TOK_ALPHA = 1;     // A bijective alphabetic numbering: A, a, Α, α.
    private static final int TOK_ROMAN = 2;     // I or i.
    private static final int TOK_WORDS = 3;     // w, W or Ww.
    private static final int TOK_SEQUENCE = 4;  // Symbols for 1, 2, 3... of SEQUENCES: ① ⑴ ⒈.
    private static final int TOK_NAME = 5;      // n, N or Nn, only for the date components.

    // Xp3FmtCase
    private static final int CASE_LOWER = 0, CASE_UPPER = 1, CASE_TITLE = 2;

    /** Xp3FmtToken. */
    private static final class Token
    {
        int kind;
        int lcase;
        // TOK_DECIMAL: the digit family, the digit signs and the grouping separators,
        // their positions counted in digit signs from the right. regular is the grouping
        // size G when the grouping is regular, else 0.
        int zero;
        int mandatory, optional;
        int numGroups;
        final int[] groupPos = new int[MAX_GROUPS];
        final int[] groupChar = new int[MAX_GROUPS];
        int regular;
        // TOK_ALPHA: the alphabet. TOK_SEQUENCE: the first symbol.
        String alphabet;
        int first;
        boolean ordinal;

        Token()
        {
        }

        Token(int kind, int lcase)
        {
            this.kind = kind;
            this.lcase = lcase;
        }

        /** The grouping separator at the position pos (digits to its right), 0 for none. */
        // xp3_fmt_group_at
        int groupAt(int pos)
        {
            if (pos <= 0 || numGroups == 0) return 0;
            if (regular != 0) return pos % regular != 0 ? 0 : groupChar[0];
            for (int i = 0; i < numGroups; i++) if (groupPos[i] == pos) return groupChar[i];
            return 0;
        }
    }

    private static final String LATIN_UPPER = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    private static final String LATIN_LOWER = "abcdefghijklmnopqrstuvwxyz";
    // The Greek alphabet without the final sigma.
    private static final String GREEK_UPPER = "ΑΒΓΔΕΖΗΘΙΚΛΜΝΞΟΠΡΣΤΥΦΧΨΩ";
    private static final String GREEK_LOWER = "αβγδεζηθικλμνξοπρστυφχψω";

    /** Whether the grouping is regular: all separators the same character and at the
        multiples of the smallest position, every multiple below the digit signs taken. */
    // xp3_fmt_regular
    private static int regular(int[] pos, int[] chars, int n, int digits)
    {
        if (n == 0) return 0;
        int g = pos[0];
        for (int i = 0; i < n; i++)
        {
            if (chars[i] != chars[0]) return 0;
            if (pos[i] < g) g = pos[i];
        }
        if (g <= 0) return 0;
        for (int i = 0; i < n; i++) if (pos[i] % g != 0) return 0;
        for (int m = g; m < digits; m += g)
        {
            boolean found = false;
            for (int i = 0; i < n && !found; i++) found = pos[i] == m;
            if (!found) return 0;
        }
        return g;
    }

    /** Parse a decimal digit pattern of format-integer (F&amp;O 4.6.1). null when it is invalid. */
    // xp3_fmt_parse_decimal
    private static Token parseDecimal(int[] c)
    {
        Token t = new Token(TOK_DECIMAL, CASE_LOWER);
        boolean prevSep = true;
        int[] sepIndex = new int[MAX_GROUPS];
        for (int i = 0; i < c.length; i++)
        {
            int z;
            if (c[i] == '#')
            {
                if (t.mandatory > 0) return null;
                t.optional++;
                prevSep = false;
            }
            else if ((z = digitZero(c[i])) != 0)
            {
                if (t.zero != 0 && z != t.zero) return null;
                t.zero = z;
                t.mandatory++;
                prevSep = false;
            }
            else if (isAlnum(c[i])) return null;
            else
            {
                if (prevSep || t.numGroups == MAX_GROUPS) return null;
                sepIndex[t.numGroups] = i;
                t.groupChar[t.numGroups] = c[i];
                t.numGroups++;
                prevSep = true;
            }
        }
        if (prevSep || t.mandatory == 0) return null;
        for (int g = 0; g < t.numGroups; g++)
        {
            int right = 0;
            for (int i = sepIndex[g] + 1; i < c.length; i++) if (c[i] == '#' || digitZero(c[i]) != 0) right++;
            t.groupPos[g] = right;
        }
        t.regular = regular(t.groupPos, t.groupChar, t.numGroups, t.mandatory + t.optional);
        return t;
    }

    // xp3_fmt_default_token
    private static Token defaultToken(int mandatory)
    {
        Token t = new Token(TOK_DECIMAL, CASE_LOWER);
        t.zero = '0';
        t.mandatory = mandatory;
        return t;
    }

    /** The symbols that are numbers: the token is the one for 1, the numbers from, from + 1... up
        to to are symbol, symbol + 1... Each row is { token, from, to, symbol }. */
    private static final int[][] SEQUENCES =
    {
        { 0x2460, 1, 20, 0x2460 }, { 0x2460, 0, 0, 0x24EA }, { 0x2460, 21, 35, 0x3251 }, { 0x2460, 36, 50, 0x32B1 }, // ①
        { 0x2474, 1, 20, 0x2474 },                                                        // ⑴
        { 0x2488, 1, 20, 0x2488 }, { 0x2488, 0, 0, 0x1F100 },                             // ⒈
        { 0x24F5, 1, 10, 0x24F5 },                                                        // ⓵
        { 0x2776, 1, 10, 0x2776 }, { 0x2776, 0, 0, 0x24FF }, { 0x2776, 11, 20, 0x24EB },  // ❶
        { 0x2780, 1, 10, 0x2780 }, { 0x2780, 0, 0, 0x1F10B },                             // ➀
        { 0x278A, 1, 10, 0x278A }, { 0x278A, 0, 0, 0x1F10C },                             // ➊
        { 0x3220, 1, 10, 0x3220 },                                                        // ㈠
        { 0x3280, 1, 10, 0x3280 },                                                        // ㊀
        { 0x10107, 1, 10, 0x10107 },                                                      // Aegean numbers
        { 0x102E1, 1, 10, 0x102E1 },                                                      // Coptic epact numbers
        { 0x10E60, 1, 10, 0x10E60 },                                                      // Rumi numerals
        { 0x11052, 1, 10, 0x11052 },                                                      // Brahmi numbers
        { 0x111E1, 1, 10, 0x111E1 },                                                      // Sinhala archaic numbers
        { 0x1D360, 1, 9, 0x1D360 },                                                       // Counting rods
        { 0x1E8C7, 1, 9, 0x1E8C7 },                                                       // Mende Kikakui digits
        { 0x1F102, 1, 9, 0x1F102 }, { 0x1F102, 0, 0, 0x1F101 },                           // 🄂
    };

    /** An invalid decimal digit pattern. */
    private static final Token INVALID = new Token();

    private static Token alpha(String alphabet)
    {
        Token t = new Token(TOK_ALPHA, CASE_LOWER);
        t.alphabet = alphabet;
        return t;
    }

    /** Classify a primary format token. Returns null when it is not supported (the caller falls
        back) and INVALID when it is an invalid decimal digit pattern. */
    // xp3_fmt_parse_token
    private static Token parseToken(int[] c, boolean names)
    {
        for (int cp : c)
        {
            if (digitZero(cp) == 0) continue;
            Token t = parseDecimal(c);
            return t != null ? t : INVALID;
        }
        if (c.length == 2 && c[0] == 'W' && c[1] == 'w') return new Token(TOK_WORDS, CASE_TITLE);
        if (names && c.length == 2 && c[0] == 'N' && c[1] == 'n') return new Token(TOK_NAME, CASE_TITLE);
        if (c.length != 1) return null;
        for (int[] q : SEQUENCES)
        {
            if (q[0] != c[0]) continue;
            Token t = new Token(TOK_SEQUENCE, CASE_LOWER);
            t.first = c[0];
            return t;
        }
        switch (c[0])
        {
            case 'A': return alpha(LATIN_UPPER);
            case 'a': return alpha(LATIN_LOWER);
            case 0x391: return alpha(GREEK_UPPER);
            case 0x3B1: return alpha(GREEK_LOWER);
            case 'I': return new Token(TOK_ROMAN, CASE_UPPER);
            case 'i': return new Token(TOK_ROMAN, CASE_LOWER);
            case 'W': return new Token(TOK_WORDS, CASE_UPPER);
            case 'w': return new Token(TOK_WORDS, CASE_LOWER);
            case 'N': return names ? new Token(TOK_NAME, CASE_UPPER) : null;
            case 'n': return names ? new Token(TOK_NAME, CASE_LOWER) : null;
            default: return null;
        }
    }

    // Numbers as digits ////////////////////////////////////////////////////////////////////

    /** Digits with the grouping separators of the token, in its digit family. */
    // xp3_fmt_put_decimal
    private static void putDecimal(StringBuilder b, String ds, Token t)
    {
        int len = ds.length();
        int pad = Math.max(t.mandatory - len, 0);
        int total = len + pad;
        for (int i = 0; i < total; i++)
        {
            int sep = i > 0 ? t.groupAt(total - i) : 0;
            if (sep != 0) b.appendCodePoint(sep);
            b.appendCodePoint((t.zero != 0 ? t.zero : '0') + (i < pad ? 0 : ds.charAt(i - pad) - '0'));
        }
    }

    // xp3_fmt_ordinal_suffix
    private static String ordinalSuffix(String ds)
    {
        int len = ds.length();
        if (len > 1 && ds.charAt(len - 2) == '1') return "th";
        switch (ds.charAt(len - 1))
        {
            case '1': return "st";
            case '2': return "nd";
            case '3': return "rd";
            default: return "th";
        }
    }

    // English words ////////////////////////////////////////////////////////////////////////

    private static final String[] ONES =
    {
        "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven",
        "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen",
    };
    private static final String[] TENS =
    {
        "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety",
    };
    private static final String[] SCALES =
    {
        "", "thousand", "million", "billion", "trillion", "quadrillion", "quintillion", "sextillion",
        "septillion", "octillion", "nonillion", "decillion", "undecillion",
    };

    /** The words of 1..999. */
    // xp3_fmt_words_999
    private static void words999(StringBuilder b, int v)
    {
        if (v >= 100)
        {
            b.append(ONES[v / 100]).append(" hundred");
            v %= 100;
            if (v == 0) return;
            b.append(" and ");
        }
        if (v < 20)
        {
            b.append(ONES[v]);
            return;
        }
        b.append(TENS[v / 10]);
        if (v % 10 != 0) b.append('-').append(ONES[v % 10]);
    }

    /** The English words of the digits, false when the number is too large for the names. */
    // xp3_fmt_words
    private static boolean words(StringBuilder b, String ds)
    {
        int groups = (ds.length() + 2) / 3;
        if (groups > SCALES.length) return false;
        if (ds.equals("0"))
        {
            b.append("zero");
            return true;
        }
        boolean first = true;
        for (int k = groups - 1; k >= 0; k--)
        {
            // Group k counts from the right.
            int end = ds.length() - 3 * k;
            int g = Integer.parseInt(ds.substring(Math.max(end - 3, 0), end));
            if (g == 0) continue;
            if (!first) b.append(k == 0 && g < 100 ? " and " : " ");
            words999(b, g);
            if (k > 0) b.append(' ').append(SCALES[k]);
            first = false;
        }
        return true;
    }

    private static final String[][] IRREGULAR =
    {
        { "one", "first" }, { "two", "second" }, { "three", "third" }, { "five", "fifth" },
        { "eight", "eighth" }, { "nine", "ninth" }, { "twelve", "twelfth" },
    };

    /** Turn the last word of the cardinal words from the position from into an ordinal. */
    // xp3_fmt_ordinal_words
    private static void ordinalWords(StringBuilder b, int from)
    {
        int start = b.length();
        while (start > from && b.charAt(start - 1) != ' ' && b.charAt(start - 1) != '-') start--;
        String w = b.substring(start);
        for (String[] i : IRREGULAR)
        {
            if (!w.equals(i[0])) continue;
            b.setLength(start);
            b.append(i[1]);
            return;
        }
        if (w.endsWith("y"))
        {
            b.setLength(b.length() - 1);
            b.append("ieth");
            return;
        }
        b.append("th");
    }

    /** Apply the case to the ASCII letters of the buffer from start. */
    // xp3_fmt_apply_case
    private static void applyCase(StringBuilder b, int start, int lcase)
    {
        boolean wordStart = true;
        for (int i = start; i < b.length(); i++)
        {
            char ch = b.charAt(i);
            boolean letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
            if (letter)
            {
                // Title case leaves the word "and" in lower case: One Hundred and Two.
                boolean isAnd = wordStart && lcase == CASE_TITLE && b.indexOf("and", i) == i &&
                    (i + 3 == b.length() || b.charAt(i + 3) == ' ');
                boolean upper = lcase == CASE_UPPER || (lcase == CASE_TITLE && wordStart && !isAnd);
                if (upper && ch >= 'a') ch -= 32;
                if (!upper && ch <= 'Z') ch += 32;
                b.setCharAt(i, ch);
            }
            wordStart = !letter && ch != '\'';
        }
    }

    // Formatting a non-negative integer with a token /////////////////////////////////////////

    private static final int[] ROMAN_VALUES = { 1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1 };
    private static final String[] ROMAN_UPPER = { "M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I" };
    private static final String[] ROMAN_LOWER = { "m", "cm", "d", "cd", "c", "xc", "l", "xl", "x", "ix", "v", "iv", "i" };

    /** Write the non-negative integer of the digits with the token; a value that the token
        cannot show (0 in a alphabetic numbering, a large roman number) uses the token 1. */
    // xp3_fmt_put_integer
    private static void putInteger(StringBuilder b, String ds, Token t)
    {
        // The value as an unsigned number, when it fits in 64 bits (xp3_fmt_digits_u64).
        long v = 0;
        boolean fits = true;
        for (int i = 0; i < ds.length() && fits; i++)
        {
            if (Long.compareUnsigned(v, Long.divideUnsigned(-1L - 9, 10)) > 0) fits = false;
            else v = v * 10 + (ds.charAt(i) - '0');
        }
        switch (t.kind)
        {
            case TOK_ALPHA:
                if (fits && v != 0)
                {
                    StringBuilder r = new StringBuilder();
                    for (long x = v; x != 0; x = Long.divideUnsigned(x, t.alphabet.length()))
                    {
                        x--;
                        r.append(t.alphabet.charAt((int)Long.remainderUnsigned(x, t.alphabet.length())));
                    }
                    b.append(r.reverse());
                    return;
                }
                break;
            case TOK_ROMAN:
                if (fits && v >= 1 && v <= 4999)
                {
                    int x = (int)v;
                    for (int i = 0; i < ROMAN_VALUES.length; i++)
                    {
                        while (x >= ROMAN_VALUES[i])
                        {
                            b.append((t.lcase == CASE_UPPER ? ROMAN_UPPER : ROMAN_LOWER)[i]);
                            x -= ROMAN_VALUES[i];
                        }
                    }
                    return;
                }
                break;
            case TOK_WORDS:
            {
                int start = b.length();
                if (words(b, ds))
                {
                    if (t.ordinal) ordinalWords(b, start);
                    applyCase(b, start, t.lcase);
                    return;
                }
                break;
            }
            case TOK_SEQUENCE:
                for (int[] q : SEQUENCES)
                {
                    if (!fits || q[0] != t.first || v < q[1] || v > q[2]) continue;
                    b.appendCodePoint(q[3] + (int)(v - q[1]));
                    return;
                }
                break;
            case TOK_DECIMAL:
                putDecimal(b, ds, t);
                if (t.ordinal) b.append(ordinalSuffix(ds));
                return;
            default:
                break;
        }
        Token one = defaultToken(1);
        one.ordinal = t.ordinal;
        putInteger(b, ds, one);
    }

    /** Whether the format modifier of format-integer that starts at i matches ^([co](\(.+\))?)?[at]?$. */
    // xp3_fmt_parse_modifier
    private static boolean isModifier(int[] c, int i)
    {
        int end = c.length;
        if (end > i && (c[end - 1] == 'a' || c[end - 1] == 't')) end--;
        if (i < end && (c[i] == 'c' || c[i] == 'o'))
        {
            i++;
            if (i < end) return c[i] == '(' && c[end - 1] == ')' && end - i >= 3;
        }
        return i == end;
    }

    private static XPath31Error pictureError(String code, String picture, String what)
    {
        return XPath31.raise(code, "the picture \"" + picture + "\" " + what);
    }

    /** fn:format-integer of an integer value (scale 0). */
    // xp3_format_integer
    public static String formatInteger(Dec value, String picture)
    {
        int[] c = picture.codePoints().toArray();
        int len = c.length;
        for (int i = c.length - 1; i >= 0 && len == c.length; i--) if (c[i] == ';') len = i;
        if (len == 0) throw pictureError("FODF1310", picture, "has no format token");
        boolean ordinal = false;
        if (len < c.length)
        {
            if (!isModifier(c, len + 1)) throw XPath31.raise("FODF1310", "the format modifier of the picture \"" + picture + "\" is invalid");
            ordinal = len + 1 < c.length && c[len + 1] == 'o';
        }
        Token t = parseToken(java.util.Arrays.copyOf(c, len), false);
        if (t == INVALID) throw pictureError("FODF1310", picture, "is not a valid decimal digit pattern");
        if (t == null) t = defaultToken(1);
        t.ordinal = ordinal;
        StringBuilder b = new StringBuilder();
        if (value.neg && !XPath31Decimal.isZero(value)) b.append('-');
        putInteger(b, XPath31Decimal.toString(XPath31Decimal.abs(value)), t);
        return b.toString();
    }

    // format-number //////////////////////////////////////////////////////////////////////////

    /** Xp3FmtSub. */
    private static final class Sub
    {
        int prefixStart, prefixEnd, suffixStart, suffixEnd;  // Indexes in the picture.
        final int[] intGroups = new int[MAX_GROUPS];
        int numIntGroups;
        int regular;
        final int[] fracGroups = new int[MAX_GROUPS];
        int numFracGroups;
        int minInt, minFrac, maxFrac, scaling, minExp;
        boolean hasDecimal, percent, perMille, hasExponent;
    }

    // xp3_fmt_is_family
    private static boolean isFamily(DecimalFormat df, int c)
    {
        return c >= df.zeroDigit && c <= df.zeroDigit + 9;
    }

    /** The active characters of the picture except the exponent separator (F&amp;O 4.7.3). */
    // xp3_fmt_active
    private static boolean active(DecimalFormat df, int c)
    {
        return c == df.decimalSeparator || c == df.groupingSeparator || c == df.digit || c == df.patternSeparator || isFamily(df, c);
    }

    private static boolean isDigitSign(DecimalFormat df, int c)
    {
        return c == df.digit || isFamily(df, c);
    }

    /** Analyze the sub-picture c[a..z) (F&amp;O 4.7.3 and 4.7.4). */
    // xp3_fmt_analyze
    private static Sub analyze(int[] c, int a, int z, DecimalFormat df, String picture)
    {
        Sub s = new Sub();
        // An exponent separator with active characters on both sides is the exponent sign.
        int expAt = z;
        boolean anyBefore = false;
        for (int i = a; i < z; i++)
        {
            if (c[i] == df.exponentSeparator && anyBefore)
            {
                boolean anyAfter = false;
                for (int k = i + 1; k < z && !anyAfter; k++) anyAfter = active(df, c[k]);
                if (anyAfter)
                {
                    if (expAt != z) throw pictureError("FODF1310", picture, "has two exponent separators");
                    expAt = i;
                }
            }
            if (active(df, c[i])) anyBefore = true;
        }
        s.hasExponent = expAt != z;
        int left = z, right = a;
        for (int i = a; i < z; i++)
        {
            if (active(df, c[i]) || i == expAt)
            {
                if (left == z) left = i;
                right = i + 1;
            }
        }
        int percents = 0, perMilles = 0, decimals = 0;
        for (int i = a; i < z; i++)
        {
            if (c[i] == df.percent) percents++;
            if (c[i] == df.perMille) perMilles++;
            if (c[i] == df.decimalSeparator) decimals++;
        }
        if (percents + perMilles > 1) throw pictureError("FODF1310", picture, "has more than one percent or per-mille sign");
        if (decimals > 1) throw pictureError("FODF1310", picture, "has more than one decimal separator");
        s.percent = percents > 0;
        s.perMille = perMilles > 0;
        if (left == z) throw pictureError("FODF1310", picture, "has no digit");
        for (int i = left; i < right; i++)
        {
            if (!active(df, c[i]) && i != expAt) throw pictureError("FODF1310", picture, "has a passive character between active characters");
        }
        if (s.hasExponent && (s.percent || s.perMille))
        {
            throw pictureError("FODF1310", picture, "has both an exponent and a percent or per-mille sign");
        }
        if (s.hasExponent)
        {
            for (int i = expAt + 1; i < right; i++)
            {
                if (!isFamily(df, c[i])) throw XPath31.raise("FODF1310", "the exponent of the picture \"" + picture + "\" is not only digits");
                s.minExp++;
            }
        }
        s.prefixStart = a;
        s.prefixEnd = left;
        s.suffixStart = right;
        s.suffixEnd = z;
        int mantEnd = s.hasExponent ? expAt : right;
        int decAt = mantEnd;
        for (int i = left; i < mantEnd; i++) if (c[i] == df.decimalSeparator) decAt = i;
        s.hasDecimal = decAt != mantEnd;
        boolean digits = false;
        for (int i = left; i < mantEnd; i++)
        {
            if (isDigitSign(df, c[i])) digits = true;
            if (c[i] == df.groupingSeparator)
            {
                if (i + 1 < mantEnd && c[i + 1] == df.groupingSeparator)
                {
                    throw pictureError("FODF1310", picture, "has two adjacent grouping separators");
                }
                if ((i + 1 < mantEnd && c[i + 1] == df.decimalSeparator) || (i > left && c[i - 1] == df.decimalSeparator))
                {
                    throw pictureError("FODF1310", picture, "has a grouping separator next to the decimal separator");
                }
                if (!s.hasDecimal && i + 1 == mantEnd) throw pictureError("FODF1310", picture, "ends its integer part with a grouping separator");
            }
        }
        if (!digits) throw pictureError("FODF1310", picture, "has no digit");
        // The integer part c[left..decAt), the fractional part c[decAt+1..mantEnd).
        boolean seenMandatory = false;
        int intDigits = 0;
        for (int i = left; i < decAt; i++)
        {
            if (isFamily(df, c[i]))
            {
                seenMandatory = true;
                s.minInt++;
                intDigits++;
            }
            else if (c[i] == df.digit)
            {
                if (seenMandatory) throw pictureError("FODF1310", picture, "has an optional digit after a mandatory digit");
                intDigits++;
            }
        }
        int[] chars = new int[MAX_GROUPS];
        for (int i = left; i < decAt; i++)
        {
            if (c[i] != df.groupingSeparator) continue;
            if (s.numIntGroups == MAX_GROUPS) throw pictureError("FODF1310", picture, "has too many grouping separators");
            int r = 0;
            for (int k = i + 1; k < decAt; k++) if (isDigitSign(df, c[k])) r++;
            chars[s.numIntGroups] = c[i];
            s.intGroups[s.numIntGroups++] = r;
        }
        s.regular = regular(s.intGroups, chars, s.numIntGroups, intDigits);
        s.scaling = s.minInt;
        if (s.hasDecimal)
        {
            boolean seenOptional = false;
            int fracDigits = 0;
            for (int i = decAt + 1; i < mantEnd; i++)
            {
                if (isFamily(df, c[i]))
                {
                    if (seenOptional) throw pictureError("FODF1310", picture, "has a mandatory digit after an optional digit");
                    s.minFrac++;
                    fracDigits++;
                }
                else if (c[i] == df.digit)
                {
                    seenOptional = true;
                    fracDigits++;
                }
                else if (c[i] == df.groupingSeparator)
                {
                    if (s.numFracGroups == MAX_GROUPS) throw pictureError("FODF1310", picture, "has too many grouping separators");
                    s.fracGroups[s.numFracGroups++] = fracDigits;
                }
            }
            s.maxFrac = fracDigits;
        }
        if (s.minInt == 0 && s.maxFrac == 0)
        {
            if (s.hasExponent)
            {
                s.minFrac = 1;
                s.maxFrac = 1;
            }
            else s.minInt = 1;
        }
        if (s.hasExponent && s.minInt == 0)
        {
            boolean optional = false;
            for (int i = left; i < decAt; i++) if (c[i] == df.digit) optional = true;
            if (optional) s.minInt = 1;
        }
        if (s.minInt == 0 && s.minFrac == 0) s.minFrac = 1;
        return s;
    }

    /** A non-negative number as significant digits and the position of the point: the value
        is 0.d1d2d3... * 10^point. No digits for zero (Xp3FmtDigits). */
    private static final class Digits
    {
        final StringBuilder d = new StringBuilder();
        int point;

        /** The digits of [-]digits[.digits]. */
        // xp3_fmt_digits_from_string
        Digits(String s)
        {
            boolean after = false;
            boolean leading = true;
            for (int i = 0; i < s.length(); i++)
            {
                char ch = s.charAt(i);
                if (ch == '-') continue;
                if (ch == '.')
                {
                    after = true;
                    continue;
                }
                if (leading && ch == '0')
                {
                    if (after) point--;
                    continue;
                }
                leading = false;
                d.append(ch);
                if (!after) point++;
            }
            dropZeros();
        }

        /** The shortest digits that read back as the double (or float). */
        // xp3_fmt_digits_from_double
        Digits(double v, boolean isFloat)
        {
            v = Math.abs(v);
            if (v == 0) return;
            String[] e = XPath31.shortestDigits(v, isFloat);
            d.append(e[0]);
            point = Integer.parseInt(e[1]) + 1;
            dropZeros();
        }

        private void dropZeros()
        {
            int n = d.length();
            while (n > 0 && d.charAt(n - 1) == '0') n--;
            d.setLength(n);
            if (n == 0) point = 0;
        }

        int digit(int k)
        {
            return k < 0 || k >= d.length() ? 0 : d.charAt(k) - '0';
        }

        /** Round to frac digits after the point, a tie to even (fn:round-half-to-even). */
        // xp3_fmt_round
        void round(int frac)
        {
            int keep = point + frac;
            if (d.length() == 0 || keep >= d.length()) return;
            boolean up = false;
            if (keep >= 0)
            {
                char first = d.charAt(keep);
                boolean rest = false;
                for (int i = keep + 1; i < d.length(); i++) if (d.charAt(i) != '0') rest = true;
                if (first > '5' || (first == '5' && rest)) up = true;
                else if (first == '5') up = keep > 0 && (digit(keep - 1) & 1) != 0;
            }
            if (keep <= 0)
            {
                d.setLength(0);
                if (up)
                {
                    d.append('1');
                    point = -frac + 1;
                }
            }
            else
            {
                d.setLength(keep);
                if (up)
                {
                    int i = keep - 1;
                    while (i >= 0 && d.charAt(i) == '9') d.setCharAt(i--, '0');
                    if (i >= 0) d.setCharAt(i, (char)(d.charAt(i) + 1));
                    else
                    {
                        d.insert(0, '1');
                        point++;
                    }
                }
            }
            dropZeros();
        }
    }

    private static boolean contains(int[] a, int n, int v)
    {
        for (int i = 0; i < n; i++) if (a[i] == v) return true;
        return false;
    }

    /** fn:format-number of the decimal dec, or when it is null of the double d, that holds an
        xs:float when isFloat is true. */
    // xp3_format_number
    static String formatNumber(Dec dec, double d, boolean isFloat, String picture, DecimalFormat df)
    {
        int[] c = picture.codePoints().toArray();
        int sep = c.length;
        int seps = 0;
        for (int i = 0; i < c.length; i++)
        {
            if (c[i] == df.patternSeparator)
            {
                seps++;
                sep = i;
            }
        }
        if (seps > 1) throw pictureError("FODF1310", picture, "has more than one pattern separator");
        Sub s = analyze(c, 0, sep, df, picture);
        Sub neg = seps > 0 ? analyze(c, sep + 1, c.length, df, picture) : null;
        if (dec == null && Double.isNaN(d)) return df.nan;
        boolean negative = dec != null ? dec.neg && !XPath31Decimal.isZero(dec) : Double.doubleToRawLongBits(d) < 0;
        if (negative && neg != null) s = neg;
        StringBuilder b = new StringBuilder();
        if (negative && neg == null) b.appendCodePoint(df.minusSign);
        b.append(new String(c, s.prefixStart, s.prefixEnd - s.prefixStart));
        // The adjusted number.
        Digits x = null;
        if (dec != null)
        {
            x = new Digits(XPath31Decimal.toString(dec));
            if (x.d.length() > 0)
            {
                if (s.percent) x.point += 2;
                if (s.perMille) x.point += 3;
            }
        }
        else
        {
            if (s.percent) d = isFloat ? (double)((float)d * 100.0f) : d * 100;
            if (s.perMille) d = isFloat ? (double)((float)d * 1000.0f) : d * 1000;
            if (!Double.isInfinite(d)) x = new Digits(d, isFloat);
        }
        if (x == null) b.append(df.infinity);
        else putNumber(b, x, s, df);
        b.append(new String(c, s.suffixStart, s.suffixEnd - s.suffixStart));
        return b.toString();
    }

    private static void putNumber(StringBuilder b, Digits x, Sub s, DecimalFormat df)
    {
        int exponent = 0;
        if (s.minExp > 0 && x.d.length() > 0)
        {
            exponent = x.point - s.scaling;
            x.point = s.scaling;
        }
        // The mantissa is rounded after it is chosen, so 0.99999999 with 0.0e0 is 10.0e-1
        // (F&O 4.7.5).
        x.round(s.maxFrac);
        // The integer and fractional digits.
        int intLen = Math.max(x.point, 0);
        int fracLen = Math.max(Math.max(x.d.length() - x.point, 0), s.minFrac);
        int intTotal = Math.max(intLen, s.minInt);
        for (int i = 0; i < intTotal; i++)
        {
            int fromRight = intTotal - i;
            if (i > 0 && (s.regular != 0 ? fromRight % s.regular == 0 : contains(s.intGroups, s.numIntGroups, fromRight)))
            {
                b.appendCodePoint(df.groupingSeparator);
            }
            b.appendCodePoint(df.zeroDigit + x.digit(i - (intTotal - intLen)));
        }
        // #e0 has a fractional part of one digit without a decimal separator.
        if (fracLen > 0)
        {
            b.appendCodePoint(df.decimalSeparator);
            for (int i = 0; i < fracLen; i++)
            {
                if (i > 0 && contains(s.fracGroups, s.numFracGroups, i)) b.appendCodePoint(df.groupingSeparator);
                b.appendCodePoint(df.zeroDigit + x.digit(x.point + i));
            }
        }
        if (s.minExp > 0)
        {
            b.appendCodePoint(df.exponentSeparator);
            if (exponent < 0) b.appendCodePoint(df.minusSign);
            String es = Integer.toString(Math.abs(exponent));
            for (int i = es.length(); i < s.minExp; i++) b.appendCodePoint(df.zeroDigit);
            for (int i = 0; i < es.length(); i++) b.appendCodePoint(df.zeroDigit + es.charAt(i) - '0');
        }
    }

    // Dates and times //////////////////////////////////////////////////////////////////////

    private static final String[] MONTHS =
    {
        "January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
        "November", "December",
    };
    private static final String[] DAYS = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
    private static final String[] DAY_ABBREV = { "Mon", "Tues", "Weds", "Thurs", "Fri", "Sat", "Sun" };

    /** The ISO day of the week, 1 for Monday to 7 for Sunday. */
    // xp3_fmt_weekday
    private static int weekday(long days)
    {
        return (int)Math.floorMod(days + 3, 7L) + 1;  // 1970-01-01 was a Thursday.
    }

    /** The Monday that starts the first week of the month: the week of its first Thursday. */
    // xp3_fmt_month_week_start
    private static long monthWeekStart(long year, int month)
    {
        long first = XPath31DateTime.daysFromCivil(year, month, 1);
        return first + (4 - weekday(first) + 7) % 7 - 3;
    }

    /** The ISO week of the year. */
    // xp3_fmt_weeks
    private static int weekOfYear(DateTime v)
    {
        long days = XPath31DateTime.daysFromCivil(v.year, v.month, v.day);
        long thursday = days + 4 - weekday(days);
        long ty = XPath31DateTime.civilFromDays(thursday, new int[2]);
        return (int)((thursday - XPath31DateTime.daysFromCivil(ty, 1, 1)) / 7 + 1);
    }

    /** The week in the month. The first week of a month is the one with its first Thursday, the
        days before it are in the last week of the previous month, the days after the end of the
        month stay in it (as QT3 format-date-011). */
    // xp3_fmt_weeks
    private static int weekOfMonth(DateTime v)
    {
        long days = XPath31DateTime.daysFromCivil(v.year, v.month, v.day);
        long start = monthWeekStart(v.year, v.month);
        if (days < start) start = v.month == 1 ? monthWeekStart(v.year - 1, 12) : monthWeekStart(v.year, v.month - 1);
        return (int)((days - start) / 7 + 1);
    }

    /** Xp3FmtMarker. */
    private static final class Marker
    {
        int component;
        Token tok;                 // The first presentation modifier, null when not given or not understood.
        boolean explicitFirst;     // A first presentation modifier was given.
        int second;                // The second presentation modifier, or 0.
        int minWidth = -1, maxWidth = -1;  // -1 when not given or *.
        boolean hasWidth;
        int[] first;               // The first presentation modifier.
    }

    /** A width, -1 for *, or -2 when it is invalid. */
    // xp3_fmt_parse_width_number
    private static int widthNumber(int[] c, int from, int to)
    {
        if (to - from == 1 && c[from] == '*') return -1;
        if (to <= from) return -2;
        int v = 0;
        for (int i = from; i < to; i++)
        {
            if (c[i] < '0' || c[i] > '9') return -2;
            if (v < 100000) v = v * 10 + (c[i] - '0');
        }
        return v;
    }

    private static int[] reversed(int[] p)
    {
        int[] r = new int[p.length];
        for (int i = 0; i < p.length; i++) r[i] = p[p.length - 1 - i];
        return r;
    }

    /** Parse the variable marker c without its brackets and whitespace. */
    // xp3_fmt_parse_marker
    private static Marker parseMarker(int[] c, String picture)
    {
        Marker m = new Marker();
        if (c.length == 0) throw pictureError("FOFD1340", picture, "has an empty variable marker");
        m.component = c[0];
        if ("YMDdFWwHhPmsfZzCE".indexOf(m.component) < 0) throw pictureError("FOFD1340", picture, "has an unknown component");
        int comma = c.length;
        for (int i = 1; i < c.length; i++) if (c[i] == ',') comma = i;
        if (comma < c.length)
        {
            m.hasWidth = true;
            int dash = comma + 1;
            while (dash < c.length && c[dash] != '-') dash++;
            m.minWidth = widthNumber(c, comma + 1, dash);
            if (dash < c.length) m.maxWidth = widthNumber(c, dash + 1, c.length);
            if (m.minWidth == -2 || m.maxWidth == -2 || m.minWidth == 0 || m.maxWidth == 0 ||
                (m.maxWidth > 0 && m.minWidth > 0 && m.maxWidth < m.minWidth))
            {
                throw pictureError("FOFD1340", picture, "has an invalid width modifier");
            }
        }
        int end = comma;
        if (end > 2 && (c[end - 1] == 'a' || c[end - 1] == 't' || c[end - 1] == 'c' || c[end - 1] == 'o')) m.second = c[--end];
        m.first = java.util.Arrays.copyOfRange(c, 1, end);
        int n = m.first.length;
        m.explicitFirst = n > 0;
        if (n > 0 && m.component == 'f')
        {
            // The pattern of the fractional seconds is checked reversed (putFraction).
            boolean digit = false;
            for (int cp : m.first) if (digitZero(cp) != 0 || cp == '#') digit = true;
            if (digit && n < 128 && parseDecimal(reversed(m.first)) == null)
            {
                throw pictureError("FOFD1340", picture, "has an invalid pattern of fractional seconds");
            }
        }
        else if (n > 0)
        {
            m.tok = parseToken(m.first, true);
            if (m.tok == INVALID) throw pictureError("FOFD1340", picture, "has an invalid decimal digit pattern");
        }
        return m;
    }

    /** The default first presentation modifier of the component. */
    // xp3_fmt_default_presentation
    private static Token defaultPresentation(int component)
    {
        switch (component)
        {
            case 'F': case 'P': case 'C': case 'E': return new Token(TOK_NAME, CASE_LOWER);
            case 'm': case 's': return defaultToken(2);
            default: return defaultToken(1);
        }
    }

    private static void pad(StringBuilder b, int start, int width)
    {
        for (int i = b.codePointCount(start, b.length()); i < width; i++) b.append(' ');
    }

    /** Write a name with the case and the width. */
    // xp3_fmt_put_name
    private static void putName(StringBuilder b, String name, String abbrev, int minWidth, int maxWidth, int lcase)
    {
        if (maxWidth > 0 && name.length() > maxWidth)
        {
            if (abbrev != null) name = abbrev;
            if (name.length() > maxWidth) name = name.substring(0, maxWidth);
        }
        int start = b.length();
        b.append(name);
        applyCase(b, start, lcase);
        pad(b, start, minWidth);
    }

    /** Write an integer component: the marker's token, adjusted to the width, or the default. */
    // xp3_fmt_put_component
    private static void putComponent(StringBuilder b, long value, Marker m, Token def)
    {
        Token t = m.tok != null && m.tok.kind != TOK_NAME ? m.tok : def;
        if (t.kind == TOK_NAME) t = defaultToken(1);
        if (m.second == 'o') t.ordinal = true;
        if (t.kind == TOK_DECIMAL && m.hasWidth && m.minWidth > 0 && t.numGroups == 0 && t.mandatory < m.minWidth)
        {
            int total = t.mandatory + t.optional;
            t.mandatory = m.minWidth;
            t.optional = Math.max(total - t.mandatory, 0);
        }
        int start = b.length();
        if (value < 0) b.append('-');
        putInteger(b, Long.toString(Math.abs(value)), t);
        if (t.kind != TOK_DECIMAL) pad(b, start, m.minWidth);
    }

    /** The fractional seconds (F&amp;O 9.8.4.5). */
    // xp3_fmt_put_fraction
    private static void putFraction(StringBuilder b, int nanos, Marker m)
    {
        // The pattern is the first presentation modifier reversed, a valid decimal digit
        // pattern (checked when parsed); otherwise the default 1.
        Token t = m.explicitFirst && m.first.length < 128 ? parseDecimal(reversed(m.first)) : null;
        boolean single = t == null || (t.mandatory == 1 && t.optional == 0 && t.numGroups == 0);
        if (t == null) t = defaultToken(1);
        int mandatory = t.mandatory;
        // A single digit means as many digits as there are.
        int total = single ? UNLIMITED : t.mandatory + t.optional;
        if (m.hasWidth)
        {
            // The width does not lower the mandatory digits of the pattern, [f111,2-2] is 123.
            mandatory = Math.max(mandatory, m.minWidth);
            total = Math.max(m.maxWidth > 0 ? m.maxWidth : UNLIMITED, mandatory);
        }
        String ds = String.format("%09d", nanos);
        int len = Math.min(9, total);
        // The digits are truncated, then the trailing zeros beyond the mandatory ones dropped.
        while (len > mandatory && len > 0 && ds.charAt(len - 1) == '0') len--;
        int out = Math.max(len, mandatory);
        for (int i = 0; i < out; i++)
        {
            // The positions of the reversed pattern count from the left of the fraction.
            int sep = i > 0 ? t.groupAt(i) : 0;
            if (sep != 0) b.appendCodePoint(sep);
            b.appendCodePoint(t.zero + (i < len ? ds.charAt(i) - '0' : 0));
        }
    }

    /** The timezone (F&amp;O 9.8.4.6). */
    // xp3_fmt_put_timezone
    private static void putTimezone(StringBuilder b, DateTime v, Marker m)
    {
        int start = b.length();
        boolean military = m.first.length == 1 && m.first[0] == 'Z';
        if (!v.hasTz)
        {
            if (military) b.append('J');
            return;
        }
        int hours = Math.abs(v.tz) / 60, minutes = Math.abs(v.tz) % 60;
        if (military && minutes == 0 && hours <= 12)
        {
            b.append((v.tz >= 0 ? "ZABCDEFGHIKLM" : "ZNOPQRSTUVWXY").charAt(hours));
            return;
        }
        if (m.component == 'z') b.append("GMT");
        Token t = m.tok != null && m.tok.kind == TOK_DECIMAL && !military ? m.tok : null;
        if (t != null && m.second == 't' && v.tz == 0)
        {
            b.append('Z');
            return;
        }
        int zero = t != null ? t.zero : '0';
        int digits = t != null ? t.mandatory + t.optional : 4;
        boolean grouped = t == null || t.numGroups > 0;
        int separator = t != null && grouped ? t.groupChar[0] : ':';
        int hourWidth = 2;
        // The mandatory digits before the separator.
        if (t != null && grouped) hourWidth = Math.max(t.mandatory - t.groupPos[0], 1);
        else if (t != null) hourWidth = digits <= 2 ? t.mandatory : (t.mandatory > 2 ? t.mandatory - 2 : 1);
        b.append(v.tz < 0 ? '-' : '+');
        String hs = Integer.toString(hours);
        for (int i = hs.length(); i < hourWidth; i++) b.appendCodePoint(zero);
        for (int i = 0; i < hs.length(); i++) b.appendCodePoint(zero + hs.charAt(i) - '0');
        if (grouped || digits >= 3 || minutes != 0)
        {
            if (grouped) b.appendCodePoint(separator);
            else if (digits <= 2) b.append(':');
            b.appendCodePoint(zero + minutes / 10);
            b.appendCodePoint(zero + minutes % 10);
        }
        pad(b, start, m.minWidth);
    }

    // xp3_fmt_is_english
    private static boolean isEnglish(String language)
    {
        return language.length() >= 2 && (language.charAt(0) == 'e' || language.charAt(0) == 'E') &&
            (language.charAt(1) == 'n' || language.charAt(1) == 'N') &&
            (language.length() == 2 || language.charAt(2) == '-' || language.charAt(2) == '_');
    }

    /** Write one component of the value with the marker. */
    // xp3_fmt_put_marker
    private static void putMarker(StringBuilder b, DateTime v, int kind, Marker m, boolean iso, String picture)
    {
        int comp = m.component;
        if (("YMDdFWwE".indexOf(comp) >= 0 && kind == XPath31DateTime.DT_TIME) ||
            ("HhPmsf".indexOf(comp) >= 0 && kind == XPath31DateTime.DT_DATE))
        {
            throw pictureError("FOFD1350", picture, "uses the component " + (char)comp + " that the value does not have");
        }
        Token def = defaultPresentation(comp);
        boolean named = m.tok != null && m.tok.kind == TOK_NAME;
        boolean byName = m.tok != null ? named : def.kind == TOK_NAME;
        int lcase = named ? m.tok.lcase : CASE_LOWER;
        switch (comp)
        {
            case 'Y':
            {
                // A negative year is shown as its absolute value, -55 is 55 BC (as QT3
                // format-date-en141 expects; there is no year zero shift).
                long y = Math.abs(v.year);
                int digits = -1;
                if (m.hasWidth && m.maxWidth > 0) digits = m.maxWidth;
                else if (m.tok != null && m.tok.kind == TOK_DECIMAL && m.tok.mandatory + m.tok.optional >= 2)
                {
                    digits = m.tok.mandatory + m.tok.optional;
                }
                if (digits > 0 && digits < 18)
                {
                    long mod = 1;
                    for (int i = 0; i < digits; i++) mod *= 10;
                    y %= mod;
                }
                putComponent(b, y, m, def);
                return;
            }
            case 'M':
                if (byName) putName(b, MONTHS[v.month - 1], null, m.minWidth, m.maxWidth, lcase);
                else putComponent(b, v.month, m, def);
                return;
            case 'D':
                putComponent(b, v.day, m, def);
                return;
            case 'd':
                putComponent(b, XPath31DateTime.daysFromCivil(v.year, v.month, v.day) - XPath31DateTime.daysFromCivil(v.year, 1, 1) + 1, m, def);
                return;
            case 'F':
            {
                int wd = weekday(XPath31DateTime.daysFromCivil(v.year, v.month, v.day));
                // A name of two letters at least.
                if (byName) putName(b, DAYS[wd - 1], DAY_ABBREV[wd - 1], m.minWidth, m.maxWidth == 1 ? 2 : m.maxWidth, lcase);
                else putComponent(b, wd, m, def);
                return;
            }
            case 'W':
                putComponent(b, weekOfYear(v), m, def);
                return;
            case 'w':
                putComponent(b, weekOfMonth(v), m, def);
                return;
            case 'H':
                putComponent(b, v.hour, m, def);
                return;
            case 'h':
                putComponent(b, v.hour % 12 == 0 ? 12 : v.hour % 12, m, def);
                return;
            case 'P':
                if (byName)
                {
                    boolean dots = m.minWidth >= 4;
                    putName(b, v.hour < 12 ? (dots ? "a.m." : "am") : (dots ? "p.m." : "pm"), null, 0, m.maxWidth, lcase);
                }
                else putComponent(b, v.hour < 12 ? 0 : 1, m, def);
                return;
            case 'm':
                putComponent(b, v.minute, m, def);
                return;
            case 's':
                putComponent(b, v.second, m, def);
                return;
            case 'f':
                putFraction(b, v.nanos, m);
                return;
            case 'Z': case 'z':
                putTimezone(b, v, m);
                return;
            case 'C':
                putName(b, iso ? "ISO" : "AD", null, m.minWidth, m.maxWidth, byName ? lcase : CASE_UPPER);
                return;
            default: // E
                if (iso)
                {
                    if (v.year < 0) b.append('-');
                    return;
                }
                putName(b, v.year < 0 ? "BC" : "AD", null, m.minWidth, m.maxWidth, named ? lcase : CASE_UPPER);
        }
    }

    private static final java.util.List<String> CALENDARS = java.util.Arrays.asList(
        "AD", "AH", "AME", "AM", "AP", "AS", "BE", "CB", "CE", "CL", "CS", "EE", "FE", "ISO", "JE", "KE", "KY",
        "ME", "MS", "NS", "OS", "RS", "SE", "SH", "SS", "TE", "VE", "VS");

    /** fn:format-date, format-time and format-dateTime (kind DT_DATE, DT_TIME or DT_DATETIME). The
        language is null for the default. The calendar is null for the default, otherwise a designator
        in no namespace (an unknown one is FOFD1340) or "" for a calendar in a namespace, which is not
        supported. */
    // xp3_format_date
    static String formatDate(DateTime value, int kind, String picture, String language, String calendar)
    {
        StringBuilder b = new StringBuilder();
        boolean iso = false;
        if (calendar != null)
        {
            if (!calendar.isEmpty() && !CALENDARS.contains(calendar)) throw XPath31.raise("FOFD1340", "the calendar " + calendar + " is not known");
            if (calendar.equals("ISO")) iso = true;
            else if (!calendar.equals("AD") && !calendar.equals("CE")) b.append("[Calendar: AD]");
        }
        if (language != null && !language.isEmpty() && !isEnglish(language)) b.append("[Language: en]");
        int[] c = picture.codePoints().toArray();
        for (int i = 0; i < c.length; )
        {
            boolean doubled = i + 1 < c.length && c[i + 1] == c[i];
            if ((c[i] == '[' || c[i] == ']') && doubled)
            {
                b.appendCodePoint(c[i]);
                i += 2;
                continue;
            }
            if (c[i] == ']') throw pictureError("FOFD1340", picture, "has a ] that is not doubled");
            if (c[i] != '[')
            {
                b.appendCodePoint(c[i]);
                i++;
                continue;
            }
            int k = i + 1;
            while (k < c.length && c[k] != ']') k++;
            if (k == c.length) throw pictureError("FOFD1340", picture, "has a [ without ]");
            int[] marker = java.util.Arrays.stream(c, i + 1, k).filter(cp -> !XPath31.isWs(cp)).toArray();
            putMarker(b, value, kind, parseMarker(marker, picture), iso, picture);
            i = k + 1;
        }
        return b.toString();
    }
}
