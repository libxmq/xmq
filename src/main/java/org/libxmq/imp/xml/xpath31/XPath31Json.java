/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.util.ArrayList;
import java.util.List;

/**
 * The JSON text parser of XPath 3.1, a port of xml_xpath31_json.c, for fn:parse-json, json-doc and
 * json-to-xml (F&amp;O 3.1 section 17.5). The input is a JSON-text of RFC 7159 after an optional byte
 * order mark. The result is a tree that keeps every string in its escaped form (the text between the
 * quotes) and every number as its text, since the functions treat escapes and numbers differently;
 * the escapes are already checked, stringChar decodes them.
 */
final class XPath31Json
{
    // Xp3JsonKind
    static final int OBJECT = 0;
    static final int ARRAY = 1;
    static final int STRING = 2;
    static final int NUMBER = 3;
    static final int TRUE = 4;
    static final int FALSE = 5;
    static final int NULL = 6;

    /** The deepest nesting of arrays and objects. */
    // XP3_JSON_MAX_DEPTH
    static final int MAX_DEPTH = 1000;

    /** Xp3JsonValue. */
    static final class Value
    {
        int kind;
        /** A string: the text between the quotes, escapes not decoded. A number: its text. */
        String text;
        /** The members of an array, the values of an object. */
        final List<Value> kids = new ArrayList<>(0);
        /** The keys of an object, escaped like a string. */
        final List<String> keys = new ArrayList<>(0);
    }

    /** Not a JSON text, or one that is nested too deep. */
    static final class JsonError extends RuntimeException
    {
        private static final long serialVersionUID = 1L;
        final boolean depth;

        JsonError(boolean depth, String message)
        {
            super(message, null, false, false);
            this.depth = depth;
        }
    }

    private final String s;
    private final boolean liberal;
    private int p;

    private XPath31Json(String s, boolean liberal)
    {
        this.s = s;
        this.liberal = liberal;
    }

    // xp3_json_fail
    private JsonError fail(String message)
    {
        // C counts the offset in bytes.
        return new JsonError(false, message + " at offset " + XPath31.utf8Length(s, p));
    }

    /** The character at the position, -1 at the end. */
    private int peek()
    {
        return p < s.length() ? s.charAt(p) : -1;
    }

    private static boolean isDigit(int c)
    {
        return c >= '0' && c <= '9';
    }

    // xp3_json_ws
    private void ws()
    {
        for (;;)
        {
            while (XPath31.isWs(peek())) p++;
            if (!liberal || peek() != '/') return;
            if (s.startsWith("//", p))
            {
                int end = s.indexOf('\n', p);
                p = end < 0 ? s.length() : end;
            }
            else if (s.startsWith("/*", p))
            {
                int end = s.indexOf("*/", p + 2);
                if (end < 0) return; // Not terminated, a syntax error at the comment.
                p = end + 2;
            }
            else return;
        }
    }

    /** The value of the four hexadecimal digits at i, -1 when they are not. */
    // xp3_json_hex4
    static int hex4(String s, int i)
    {
        if (i + 4 > s.length()) return -1;
        int r = 0;
        for (int k = i; k < i + 4; k++)
        {
            int h = XPath31.hexDigit(s.charAt(k));
            if (h < 0) return -1;
            r = r * 16 + h;
        }
        return r;
    }

    /** A string at the quote, its escaped text. */
    // xp3_json_string
    private String string()
    {
        p++;
        int start = p;
        int c;
        while ((c = peek()) >= 0 && c != '"')
        {
            if (c < 0x20 && !liberal) throw fail("a control character must be escaped in a JSON string");
            if (c == '\\')
            {
                if (p + 1 >= s.length())
                {
                    // C stops at the backslash.
                    throw fail("a JSON string is not terminated");
                }
                char e = s.charAt(p + 1);
                if (e == 'u')
                {
                    if (hex4(s, p + 2) < 0) throw fail("\\u must be followed by four hexadecimal digits");
                    p += 6;
                    continue;
                }
                if ("\"\\/bfnrt".indexOf(e) < 0)
                {
                    throw fail("invalid escape \\" + Character.toString(s.codePointAt(p + 1)) + " in a JSON string");
                }
                p += 2;
                continue;
            }
            p++;
        }
        if (c < 0) throw fail("a JSON string is not terminated");
        return s.substring(start, p++);
    }

    // xp3_json_digits
    private boolean digits()
    {
        int start = p;
        while (isDigit(peek())) p++;
        return p > start;
    }

    // xp3_json_number
    private void number(Value v)
    {
        int start = p;
        if (peek() == '-') p++;
        if (peek() == '0') p++;
        else if (!digits()) throw fail("invalid JSON number");
        if (peek() == '.')
        {
            p++;
            if (!digits()) throw fail("a JSON number needs digits after the decimal point");
        }
        if (peek() == 'e' || peek() == 'E')
        {
            p++;
            if (peek() == '+' || peek() == '-') p++;
            if (!digits()) throw fail("a JSON number needs digits in the exponent");
        }
        v.kind = NUMBER;
        v.text = s.substring(start, p);
    }

    // xp3_json_literal
    private boolean literal(String word)
    {
        if (!s.startsWith(word, p)) return false;
        p += word.length();
        return true;
    }

    // xp3_json_container
    private void container(Value v, int depth)
    {
        boolean object = peek() == '{';
        char close = object ? '}' : ']';
        if (depth >= MAX_DEPTH) throw new JsonError(true, "JSON nested deeper than " + MAX_DEPTH + " levels");
        p++;
        v.kind = object ? OBJECT : ARRAY;
        ws();
        if (peek() == close)
        {
            p++;
            return;
        }
        for (;;)
        {
            ws();
            if (liberal && !v.kids.isEmpty() && peek() == close)
            {
                // The comma was after the last member.
                p++;
                return;
            }
            if (object)
            {
                if (peek() != '"') throw fail("expected a string key in a JSON object");
                v.keys.add(string());
                ws();
                if (peek() != ':') throw fail("expected : after a key in a JSON object");
                p++;
            }
            v.kids.add(value(depth + 1));
            ws();
            if (peek() == ',')
            {
                p++;
                continue;
            }
            if (peek() != close) throw fail("expected , or " + close + " in a JSON " + (object ? "object" : "array"));
            p++;
            return;
        }
    }

    // xp3_json_value
    private Value value(int depth)
    {
        ws();
        Value v = new Value();
        int c = peek();
        if (c == '{' || c == '[') container(v, depth);
        else if (c == '"')
        {
            v.kind = STRING;
            v.text = string();
        }
        else if (c == '-' || isDigit(c)) number(v);
        else if (literal("true")) v.kind = TRUE;
        else if (literal("false")) v.kind = FALSE;
        else if (literal("null")) v.kind = NULL;
        else throw fail("expected a JSON value");
        return v;
    }

    /** Parse the JSON text. When liberal is true the text can also have comments, // to the end of the
        line and between slash star and star slash, a comma after the last member of an array or object,
        and control characters, eg newlines, that are not escaped in a string. */
    // xp3_json_parse
    static Value parse(String text, boolean liberal)
    {
        XPath31Json j = new XPath31Json(text, liberal);
        if (j.peek() == 0xFEFF) j.p++;
        Value v = j.value(0);
        j.ws();
        if (j.p < text.length()) throw j.fail("unexpected text after the JSON value");
        return v;
    }

    /** The code point of the character at i of an escaped JSON string. An escaped surrogate pair is one
        escape, a surrogate that is not part of such a pair is an escape of its own code point. */
    // xp3_json_string_char
    static int stringChar(String s, int i)
    {
        if (s.charAt(i) != '\\') return s.codePointAt(i);
        char e = s.charAt(i + 1);
        switch (e)
        {
            case 'b': return 8;
            case 'f': return 12;
            case 'n': return 10;
            case 'r': return 13;
            case 't': return 9;
            case 'u':
            {
                int hi = hex4(s, i + 2);
                int lo = lowSurrogate(s, i, hi);
                return lo < 0 ? hi : Character.toCodePoint((char)hi, (char)lo);
            }
            default: return e;
        }
    }

    private static int lowSurrogate(String s, int i, int hi)
    {
        if (hi < 0xD800 || hi > 0xDBFF || !s.startsWith("\\u", i + 6)) return -1;
        int lo = hex4(s, i + 8);
        return lo >= 0xDC00 && lo <= 0xDFFF ? lo : -1;
    }

    /** The number of chars of the character at i of an escaped JSON string. */
    // xp3_json_string_char
    static int stringCharLength(String s, int i)
    {
        if (s.charAt(i) != '\\') return Character.charCount(s.codePointAt(i));
        if (s.charAt(i + 1) != 'u') return 2;
        return lowSurrogate(s, i, hex4(s, i + 2)) < 0 ? 6 : 12;
    }
}
