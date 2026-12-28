/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

import java.io.ByteArrayOutputStream;
import java.nio.ByteBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.StandardCharsets;

/** C string literals, used by clines, :quote-c, :unquote-c and the tokenizer, a port of the functions in the C text.c. */
final class CQuote
{
    private CQuote()
    {
    }

    /**
     * Quote like a C string literal. The control characters without a letter have three octal
     * digits, since a \x in C takes all the hex digits it finds (xmq_quote_as_c).
     * @param s The text.
     * @param add_quotes Surround it with quotes.
     * @return The literal.
     */
    static String quote(String s, boolean add_quotes)
    {
        StringBuilder b = new StringBuilder();
        if (add_quotes) b.append('"');
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            int letter = "\u0007\b\t\n\u000b\f\r".indexOf(c);
            if (c == '\\' || c == '"') b.append('\\').append(c);
            else if (letter >= 0) b.append('\\').append("abtnvfr".charAt(letter));
            else if (c < ' ' || c == 127) b.append(String.format("\\%03o", (int)c));
            else b.append(c);
        }
        if (add_quotes) b.append('"');
        return b.toString();
    }

    private static boolean isOctal(String s, int i)
    {
        return i < s.length() && s.charAt(i) >= '0' && s.charAt(i) <= '7';
    }

    /**
     * Decode the escapes of a C string literal (xmq_unescape_c).
     * @param s The literal without its quotes.
     * @return The text, or null if an escape is wrong, a quote is not escaped, or the result
     * has a NUL or is not utf8.
     */
    static String unescape(String s)
    {
        // Bytes, since a character can be written as the escapes of its utf8 bytes, eg \303\245.
        ByteArrayOutputStream b = new ByteArrayOutputStream();
        for (int i = 0; i < s.length(); i++)
        {
            int c = s.codePointAt(i);
            if (c == '"' || c == 0) return null;
            if (c != '\\')
            {
                b.writeBytes(Character.toString(c).getBytes(StandardCharsets.UTF_8));
                if (c > 0xffff) i++;
                continue;
            }
            if (++i == s.length()) return null;
            c = s.charAt(i);
            int letter = "abtnvfr".indexOf(c);
            if (letter >= 0) c = "\u0007\b\t\n\u000b\f\r".charAt(letter);
            else if (c == 'x')
            {
                if (i + 2 >= s.length() || !JsonParser.is_hex(s.charAt(i + 1)) || !JsonParser.is_hex(s.charAt(i + 2))) return null;
                c = Integer.parseInt(s.substring(i + 1, i + 3), 16);
                i += 2;
            }
            else if (isOctal(s, i))
            {
                int from = i;
                while (i - from < 2 && isOctal(s, i + 1)) i++;
                c = Integer.parseInt(s.substring(from, i + 1), 8);
            }
            else if (c != '\\' && c != '"' && c != '\'' && c != '?') return null;
            if (c == 0 || c > 255) return null;
            b.write(c);
        }
        try
        {
            return StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(b.toByteArray())).toString();
        }
        catch (CharacterCodingException e)
        {
            return null;
        }
    }
}
