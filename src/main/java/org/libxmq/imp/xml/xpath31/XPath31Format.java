/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

/**
 * The formatting functions of XPath 3.1, a port of xml_xpath31_format.c. So far only the
 * decimal formats of the static context and the digit families, that the compiler checks.
 */
final class XPath31Format
{
    private XPath31Format()
    {
    }

    /** The properties of a decimal format (Xp3DecimalFormat, F&amp;O 4.7.1), the characters are code
        points. A new one is the unnamed decimal format: . , e - % ‰ 0 # ; Infinity NaN. */
    // xp3_decimal_format_default
    static final class DecimalFormat
    {
        int decimalSeparator = '.';
        int groupingSeparator = ',';
        int exponentSeparator = 'e';
        int minusSign = '-';
        int percent = '%';
        int perMille = 0x2030;
        int zeroDigit = '0';
        int digit = '#';
        int patternSeparator = ';';
        String infinity = "Infinity";
        String nan = "NaN";
    }

    /** The ranges of the category Nd (unicode_Nd of text.c). Java 21 has the categories of Unicode 15. */
    private static final int[] ND = XPath31Unicode.category("Nd");

    /** The zero of the digit family of the code point (category Nd), or 0 when it is not a
        decimal digit. */
    // xp3_digit_zero
    static int digitZero(int cp)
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
}
