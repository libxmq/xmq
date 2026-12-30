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

    /** The ranges of the category Nd in Unicode 17 (unicode_Nd of text.c), the first and the last
        code point of each. Java 21 has the categories of Unicode 15. */
    private static final int[] ND =
    {
        0x0030, 0x0039, 0x0660, 0x0669, 0x06f0, 0x06f9, 0x07c0, 0x07c9, 0x0966, 0x096f,
        0x09e6, 0x09ef, 0x0a66, 0x0a6f, 0x0ae6, 0x0aef, 0x0b66, 0x0b6f, 0x0be6, 0x0bef,
        0x0c66, 0x0c6f, 0x0ce6, 0x0cef, 0x0d66, 0x0d6f, 0x0de6, 0x0def, 0x0e50, 0x0e59,
        0x0ed0, 0x0ed9, 0x0f20, 0x0f29, 0x1040, 0x1049, 0x1090, 0x1099, 0x17e0, 0x17e9,
        0x1810, 0x1819, 0x1946, 0x194f, 0x19d0, 0x19d9, 0x1a80, 0x1a89, 0x1a90, 0x1a99,
        0x1b50, 0x1b59, 0x1bb0, 0x1bb9, 0x1c40, 0x1c49, 0x1c50, 0x1c59, 0xa620, 0xa629,
        0xa8d0, 0xa8d9, 0xa900, 0xa909, 0xa9d0, 0xa9d9, 0xa9f0, 0xa9f9, 0xaa50, 0xaa59,
        0xabf0, 0xabf9, 0xff10, 0xff19, 0x104a0, 0x104a9, 0x10d30, 0x10d39, 0x10d40, 0x10d49,
        0x11066, 0x1106f, 0x110f0, 0x110f9, 0x11136, 0x1113f, 0x111d0, 0x111d9, 0x112f0, 0x112f9,
        0x11450, 0x11459, 0x114d0, 0x114d9, 0x11650, 0x11659, 0x116c0, 0x116c9, 0x116d0, 0x116e3,
        0x11730, 0x11739, 0x118e0, 0x118e9, 0x11950, 0x11959, 0x11bf0, 0x11bf9, 0x11c50, 0x11c59,
        0x11d50, 0x11d59, 0x11da0, 0x11da9, 0x11de0, 0x11de9, 0x11f50, 0x11f59, 0x16130, 0x16139,
        0x16a60, 0x16a69, 0x16ac0, 0x16ac9, 0x16b50, 0x16b59, 0x16d70, 0x16d79, 0x1ccf0, 0x1ccf9,
        0x1d7ce, 0x1d7ff, 0x1e140, 0x1e149, 0x1e2f0, 0x1e2f9, 0x1e4f0, 0x1e4f9, 0x1e5f1, 0x1e5fa,
        0x1e950, 0x1e959, 0x1fbf0, 0x1fbf9,
    };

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
