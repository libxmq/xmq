/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

/** Json strings, used by the json and yaml printers, :quote-json and :unquote-json, a port of the functions in the C text.c. */
final class JsonQuote
{
    private JsonQuote()
    {
    }

    /**
     * Quote like a json string, which also is a double quoted yaml string (xmq_quote_as_json).
     * @param s The text.
     * @param add_quotes Surround it with quotes.
     * @return The json string.
     */
    static String quote(String s, boolean add_quotes)
    {
        StringBuilder b = new StringBuilder();
        if (add_quotes) b.append('"');
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            int letter = "\b\t\n\f\r".indexOf(c);
            if (c == '\\' || c == '"') b.append('\\').append(c);
            else if (letter >= 0) b.append('\\').append("btnfr".charAt(letter));
            // Json needs an escape only below the space. In yaml 127 to 159 are not printable,
            // and yaml 1.1 reads U+0085, U+2028 and U+2029 as line breaks.
            else if (c < ' ' || (c >= 127 && c <= 159) || c == 0x2028 || c == 0x2029) b.append(String.format("\\u%04x", (int)c));
            else b.append(c);
        }
        if (add_quotes) b.append('"');
        return b.toString();
    }

    // The value of the four hex digits after the backslash and u at i, or -1.
    private static int unicodeEscape(String s, int i)
    {
        if (s.length() - i < 6 || s.charAt(i) != '\\' || s.charAt(i + 1) != 'u') return -1;
        int c = 0;
        for (int n = 2; n < 6; n++)
        {
            char h = s.charAt(i + n);
            if (!JsonParser.is_hex(h)) return -1;
            c = c * 16 + Character.digit(h, 16);
        }
        return c;
    }

    /**
     * Decode the escapes of a json string (xmq_unescape_json).
     * @param s The string without its quotes.
     * @return The text, or null if an escape is wrong, a quote or a control character is not
     * escaped, or the result has a NUL or a lone surrogate.
     */
    static String unescape(String s)
    {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (c < ' ' || c == '"') return null;
            if (c != '\\')
            {
                b.append(c);
                continue;
            }
            if (i + 1 == s.length()) return null;
            char e = s.charAt(i + 1);
            int letter = "btnfr".indexOf(e);
            if (e == '\\' || e == '"' || e == '/') b.append(e);
            else if (letter >= 0) b.append("\b\t\n\f\r".charAt(letter));
            else
            {
                int u = unicodeEscape(s, i);
                if (u <= 0 || (u >= 0xdc00 && u < 0xe000)) return null;
                b.append((char)u);
                if (u >= 0xd800 && u < 0xdc00)
                {
                    // A character above U+FFFF is written as two surrogates.
                    int low = unicodeEscape(s, i + 6);
                    if (low < 0xdc00 || low > 0xdfff) return null;
                    b.append((char)low);
                    i += 6;
                }
                i += 4;
            }
            i++;
        }
        return b.toString();
    }
}
