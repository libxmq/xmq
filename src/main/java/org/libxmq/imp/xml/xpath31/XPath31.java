/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31DateTime.DateTime;
import org.libxmq.imp.xml.xpath31.XPath31DateTime.Duration;
import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;

/**
 * XPath 3.1 on the native dom, a port of xml_xpath31.c. So far the values: the atomic types
 * and their hierarchy, the items and sequences, the conversion of numbers and strings, the
 * effective boolean value and the casts.
 *
 * <p>As in C a function is named after the C function, xp3_foo_bar becomes fooBar with a
 * comment with the C name. Strings are Java strings, positions and lengths count code points.
 * The errors that C raises with xp3_raise are thrown as {@link XPath31Error}.
 */
public final class XPath31
{
    private XPath31()
    {
    }

    /* The type of an item: a node or one of the built-in atomic types (Xp3Type). An atomic value
       is annotated with its own type, eg an xs:int stays an xs:int, and held in the
       representation of its primitive type. */
    static final int NODE = 0;
    static final int UNTYPED = 1;
    static final int STRING = 2, NORMALIZED_STRING = 3, TOKEN = 4, LANGUAGE = 5, NMTOKEN = 6, NAME = 7;
    static final int NCNAME = 8, ID = 9, IDREF = 10, ENTITY = 11;
    static final int ANYURI = 12;
    static final int BOOLEAN = 13;
    static final int DECIMAL = 14, INTEGER = 15, NON_POSITIVE_INTEGER = 16, NEGATIVE_INTEGER = 17, LONG = 18;
    static final int INT = 19, SHORT = 20, BYTE = 21, NON_NEGATIVE_INTEGER = 22, UNSIGNED_LONG = 23;
    static final int UNSIGNED_INT = 24, UNSIGNED_SHORT = 25, UNSIGNED_BYTE = 26, POSITIVE_INTEGER = 27;
    static final int FLOAT = 28;
    static final int DOUBLE = 29;
    static final int QNAME = 30;
    static final int NOTATION = 31;
    static final int HEX_BINARY = 32;
    static final int BASE64_BINARY = 33;
    static final int DATETIME = 34, DATETIME_STAMP = 35, DATE = 36, TIME = 37, GYEARMONTH = 38, GYEAR = 39;
    static final int GMONTHDAY = 40, GDAY = 41, GMONTH = 42;
    static final int DURATION = 43, YEARMONTH_DURATION = 44, DAYTIME_DURATION = 45;
    // No value has these types, they are used in sequence types and casts.
    static final int ANY_ATOMIC = 46;
    static final int NUMERIC = 47;
    // The function items: functions, maps and arrays.
    static final int FUNCTION = 48;
    static final int MAP = 49;
    static final int ARRAY = 50;
    static final int NUM_TYPES = 51;

    // The whitespace facet of a type.
    static final int WS_PRESERVE = 0;
    static final int WS_REPLACE = 1;
    static final int WS_COLLAPSE = 2;

    /** Xp3TypeInfo. */
    static final class TypeInfo
    {
        final String name;     // The local name in the xs namespace.
        final int parent;      // The type it is derived from, -1 for xs:anyAtomicType.
        final int primitive;   // The primitive type, whose representation the values use.
        final int ws;
        final String min;      // The bounds of an integer type, null for none.
        final String max;

        TypeInfo(String name, int parent, int primitive, int ws, String min, String max)
        {
            this.name = name;
            this.parent = parent;
            this.primitive = primitive;
            this.ws = ws;
            this.min = min;
            this.max = max;
        }
    }

    // xp3_types
    static final TypeInfo[] TYPES =
    {
        new TypeInfo("node()", -1, NODE, WS_PRESERVE, null, null),
        new TypeInfo("untypedAtomic", ANY_ATOMIC, UNTYPED, WS_PRESERVE, null, null),
        new TypeInfo("string", ANY_ATOMIC, STRING, WS_PRESERVE, null, null),
        new TypeInfo("normalizedString", STRING, STRING, WS_REPLACE, null, null),
        new TypeInfo("token", NORMALIZED_STRING, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("language", TOKEN, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("NMTOKEN", TOKEN, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("Name", TOKEN, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("NCName", NAME, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("ID", NCNAME, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("IDREF", NCNAME, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("ENTITY", NCNAME, STRING, WS_COLLAPSE, null, null),
        new TypeInfo("anyURI", ANY_ATOMIC, ANYURI, WS_COLLAPSE, null, null),
        new TypeInfo("boolean", ANY_ATOMIC, BOOLEAN, WS_COLLAPSE, null, null),
        new TypeInfo("decimal", ANY_ATOMIC, DECIMAL, WS_COLLAPSE, null, null),
        new TypeInfo("integer", DECIMAL, DECIMAL, WS_COLLAPSE, null, null),
        new TypeInfo("nonPositiveInteger", INTEGER, DECIMAL, WS_COLLAPSE, null, "0"),
        new TypeInfo("negativeInteger", NON_POSITIVE_INTEGER, DECIMAL, WS_COLLAPSE, null, "-1"),
        new TypeInfo("long", INTEGER, DECIMAL, WS_COLLAPSE, "-9223372036854775808", "9223372036854775807"),
        new TypeInfo("int", LONG, DECIMAL, WS_COLLAPSE, "-2147483648", "2147483647"),
        new TypeInfo("short", INT, DECIMAL, WS_COLLAPSE, "-32768", "32767"),
        new TypeInfo("byte", SHORT, DECIMAL, WS_COLLAPSE, "-128", "127"),
        new TypeInfo("nonNegativeInteger", INTEGER, DECIMAL, WS_COLLAPSE, "0", null),
        new TypeInfo("unsignedLong", NON_NEGATIVE_INTEGER, DECIMAL, WS_COLLAPSE, "0", "18446744073709551615"),
        new TypeInfo("unsignedInt", UNSIGNED_LONG, DECIMAL, WS_COLLAPSE, "0", "4294967295"),
        new TypeInfo("unsignedShort", UNSIGNED_INT, DECIMAL, WS_COLLAPSE, "0", "65535"),
        new TypeInfo("unsignedByte", UNSIGNED_SHORT, DECIMAL, WS_COLLAPSE, "0", "255"),
        new TypeInfo("positiveInteger", NON_NEGATIVE_INTEGER, DECIMAL, WS_COLLAPSE, "1", null),
        new TypeInfo("float", ANY_ATOMIC, FLOAT, WS_COLLAPSE, null, null),
        new TypeInfo("double", ANY_ATOMIC, DOUBLE, WS_COLLAPSE, null, null),
        new TypeInfo("QName", ANY_ATOMIC, QNAME, WS_COLLAPSE, null, null),
        new TypeInfo("NOTATION", ANY_ATOMIC, NOTATION, WS_COLLAPSE, null, null),
        new TypeInfo("hexBinary", ANY_ATOMIC, HEX_BINARY, WS_COLLAPSE, null, null),
        new TypeInfo("base64Binary", ANY_ATOMIC, BASE64_BINARY, WS_COLLAPSE, null, null),
        new TypeInfo("dateTime", ANY_ATOMIC, DATETIME, WS_COLLAPSE, null, null),
        new TypeInfo("dateTimeStamp", DATETIME, DATETIME, WS_COLLAPSE, null, null),
        new TypeInfo("date", ANY_ATOMIC, DATE, WS_COLLAPSE, null, null),
        new TypeInfo("time", ANY_ATOMIC, TIME, WS_COLLAPSE, null, null),
        new TypeInfo("gYearMonth", ANY_ATOMIC, GYEARMONTH, WS_COLLAPSE, null, null),
        new TypeInfo("gYear", ANY_ATOMIC, GYEAR, WS_COLLAPSE, null, null),
        new TypeInfo("gMonthDay", ANY_ATOMIC, GMONTHDAY, WS_COLLAPSE, null, null),
        new TypeInfo("gDay", ANY_ATOMIC, GDAY, WS_COLLAPSE, null, null),
        new TypeInfo("gMonth", ANY_ATOMIC, GMONTH, WS_COLLAPSE, null, null),
        new TypeInfo("duration", ANY_ATOMIC, DURATION, WS_COLLAPSE, null, null),
        new TypeInfo("yearMonthDuration", DURATION, DURATION, WS_COLLAPSE, null, null),
        new TypeInfo("dayTimeDuration", DURATION, DURATION, WS_COLLAPSE, null, null),
        new TypeInfo("anyAtomicType", -1, ANY_ATOMIC, WS_PRESERVE, null, null),
        new TypeInfo("numeric", ANY_ATOMIC, NUMERIC, WS_COLLAPSE, null, null),
        new TypeInfo("function(*)", -1, FUNCTION, WS_PRESERVE, null, null),
        new TypeInfo("map(*)", -1, MAP, WS_PRESERVE, null, null),
        new TypeInfo("array(*)", -1, ARRAY, WS_PRESERVE, null, null),
    };

    /** Xp3QName. */
    static final class QName
    {
        final String uri;     // null for no namespace.
        final String prefix;  // null for no prefix.
        final String local;

        QName(String uri, String prefix, String local)
        {
            this.uri = uri;
            this.prefix = prefix;
            this.local = local;
        }
    }

    /** An item (Xp3Item): a node, an atomic value or a function item. The field of the
        representation of its primitive type is set. */
    static final class Item
    {
        final int t;
        XmlNode n;
        String s;        // The string types, xs:untypedAtomic and xs:anyURI.
        Dec dec;         // xs:decimal and the integer types.
        double d;        // xs:double, and xs:float rounded to float.
        boolean b;
        QName q;         // xs:QName and xs:NOTATION.
        byte[] bin;      // xs:hexBinary and xs:base64Binary.
        DateTime dt;     // The date and time types.
        Duration du;     // The duration types.

        Item(int t)
        {
            this.t = t;
        }
    }

    /** A sequence of items (Xp3Seq). */
    static final class Seq
    {
        final List<Item> it = new ArrayList<>();

        int n()
        {
            return it.size();
        }

        Item get(int i)
        {
            return it.get(i);
        }
    }

    /** The parts of the static context that the values use (Xp3Static), the evaluator adds the rest. */
    static final class Static
    {
        // Prefix and uri pairs that may be used in addition to the predeclared ones.
        String[][] namespaces = new String[0][];
        // The default element/type namespace, null for no namespace.
        String defaultElementNamespace;
        // Only xml is predeclared.
        boolean noPredeclared;
    }

    // xp3_predeclared
    static final String[][] PREDECLARED =
    {
        { "xml", "http://www.w3.org/XML/1998/namespace" },
        { "xs", "http://www.w3.org/2001/XMLSchema" },
        { "fn", "http://www.w3.org/2005/xpath-functions" },
        { "math", "http://www.w3.org/2005/xpath-functions/math" },
        { "map", "http://www.w3.org/2005/xpath-functions/map" },
        { "array", "http://www.w3.org/2005/xpath-functions/array" },
        { "err", "http://www.w3.org/2005/xqt-errors" },
    };

    // Errors ////////////////////////////////////////////////////////////////////////////////

    /** The longest prefix of s that has at most max bytes in UTF-8. C cuts its buffers at a byte,
        also inside a character, Java at the character before. */
    static String cutBytes(String s, int max)
    {
        if (s.length() * 3 <= max) return s;
        int bytes = 0;
        for (int i = 0; i < s.length(); )
        {
            int cp = s.codePointAt(i);
            int n = cp < 0x80 ? 1 : (cp < 0x800 ? 2 : (cp < 0x10000 ? 3 : 4));
            if (bytes + n > max) return s.substring(0, i);
            bytes += n;
            i += Character.charCount(cp);
        }
        return s;
    }

    // xp3_raise
    static XPath31Error raise(String code, String message)
    {
        throw new XPath31Error(code, message);
    }

    // Sequences ////////////////////////////////////////////////////////////////////////////

    // xp3_node_item
    static Item nodeItem(XmlNode n)
    {
        Item it = new Item(NODE);
        it.n = n;
        return it;
    }

    // xp3_string_item
    static Item stringItem(int type, String s)
    {
        Item it = new Item(type);
        it.s = s;
        return it;
    }

    // xp3_dec_item
    static Item decItem(int type, Dec d)
    {
        Item it = new Item(type);
        it.dec = d;
        return it;
    }

    // xp3_integer_item
    static Item integerItem(long i)
    {
        return decItem(INTEGER, XPath31Decimal.fromInt64(i));
    }

    /** An xs:double, or an xs:float that is rounded to float. */
    // xp3_double_item
    static Item doubleItem(int type, double d)
    {
        Item it = new Item(type);
        it.d = type == FLOAT ? (double)(float)d : d;
        return it;
    }

    // xp3_date_item
    static Item dateItem(int type, DateTime d)
    {
        Item it = new Item(type);
        it.dt = d;
        return it;
    }

    // xp3_duration_item
    static Item durationItem(int type, Duration d)
    {
        Item it = new Item(type);
        it.du = d;
        return it;
    }

    // xp3_boolean_item
    static Item booleanItem(boolean b)
    {
        Item it = new Item(BOOLEAN);
        it.b = b;
        return it;
    }

    private static Item qnameItem(int type, QName q)
    {
        Item it = new Item(type);
        it.q = q;
        return it;
    }

    private static Item binaryItem(int type, byte[] bin)
    {
        Item it = new Item(type);
        it.bin = bin;
        return it;
    }

    // xp3_seq1
    static Seq seq1(Item it)
    {
        Seq s = new Seq();
        s.it.add(it);
        return s;
    }

    private static final String[] TYPE_NAMES =
    {
        "node()", "xs:untypedAtomic", "xs:string", "xs:normalizedString", "xs:token",
        "xs:language", "xs:NMTOKEN", "xs:Name", "xs:NCName", "xs:ID", "xs:IDREF",
        "xs:ENTITY", "xs:anyURI", "xs:boolean", "xs:decimal", "xs:integer",
        "xs:nonPositiveInteger", "xs:negativeInteger", "xs:long", "xs:int", "xs:short",
        "xs:byte", "xs:nonNegativeInteger", "xs:unsignedLong", "xs:unsignedInt",
        "xs:unsignedShort", "xs:unsignedByte", "xs:positiveInteger", "xs:float",
        "xs:double", "xs:QName", "xs:NOTATION", "xs:hexBinary", "xs:base64Binary",
        "xs:dateTime", "xs:dateTimeStamp", "xs:date", "xs:time", "xs:gYearMonth", "xs:gYear",
        "xs:gMonthDay", "xs:gDay", "xs:gMonth", "xs:duration", "xs:yearMonthDuration",
        "xs:dayTimeDuration", "xs:anyAtomicType", "xs:numeric", "function(*)", "map(*)",
        "array(*)",
    };

    // xp3_type_name
    static String typeName(int t)
    {
        return TYPE_NAMES[t];
    }

    // xp3_primitive
    static int primitive(int t)
    {
        return TYPES[t].primitive;
    }

    /** Whether the type t is the type ancestor or derived from it. */
    // xp3_derives_from
    static boolean derivesFrom(int t, int ancestor)
    {
        if (t == NODE || t >= FUNCTION) return false;
        if (ancestor == ANY_ATOMIC) return true;
        if (ancestor == NUMERIC)
        {
            int p = primitive(t);
            return p == DECIMAL || p == FLOAT || p == DOUBLE;
        }
        for (; t >= 0 && t != ANY_ATOMIC; t = TYPES[t].parent)
        {
            if (t == ancestor) return true;
        }
        return false;
    }

    /** A function item: a function, a map or an array. */
    // xp3_is_function_item
    static boolean isFunctionItem(int t)
    {
        return t >= FUNCTION;
    }

    /** "a map", "an array" or "a function item", for messages. */
    // xp3_function_item_kind
    static String functionItemKind(int t)
    {
        return t == MAP ? "a map" : (t == ARRAY ? "an array" : "a function item");
    }

    // xp3_is_atomic
    static boolean isAtomic(int t)
    {
        return t != NODE && !isFunctionItem(t);
    }

    // xp3_is_numeric
    static boolean isNumeric(int t)
    {
        return t != NODE && derivesFrom(t, NUMERIC);
    }

    /** The types of decimal values: xs:decimal and the integer types. */
    // xp3_is_decimal
    static boolean isDecimal(int t)
    {
        return t != NODE && primitive(t) == DECIMAL;
    }

    // xp3_is_integer
    static boolean isInteger(int t)
    {
        return derivesFrom(t, INTEGER);
    }

    /** xs:string and the types derived from it. */
    // xp3_is_string
    static boolean isString(int t)
    {
        return t != NODE && primitive(t) == STRING;
    }

    /** The types that are compared as strings: the string types, xs:anyURI (promoted to
        xs:string) and xs:untypedAtomic. */
    // xp3_is_stringlike
    static boolean isStringlike(int t)
    {
        return isString(t) || t == ANYURI || t == UNTYPED;
    }

    /** The date and time types, the kind of their values in XPath31DateTime or -1. */
    // xp3_date_kind
    static int dateKind(int t)
    {
        switch (t == NODE ? -1 : primitive(t))
        {
        case DATETIME: return XPath31DateTime.DT_DATETIME;
        case DATE: return XPath31DateTime.DT_DATE;
        case TIME: return XPath31DateTime.DT_TIME;
        case GYEARMONTH: return XPath31DateTime.DT_GYEARMONTH;
        case GYEAR: return XPath31DateTime.DT_GYEAR;
        case GMONTHDAY: return XPath31DateTime.DT_GMONTHDAY;
        case GDAY: return XPath31DateTime.DT_GDAY;
        case GMONTH: return XPath31DateTime.DT_GMONTH;
        default: return -1;
        }
    }

    // xp3_is_date
    static boolean isDate(int t)
    {
        return dateKind(t) >= 0;
    }

    // xp3_is_duration
    static boolean isDuration(int t)
    {
        return t != NODE && primitive(t) == DURATION;
    }

    // xp3_duration_kind
    static int durationKind(int t)
    {
        if (t == YEARMONTH_DURATION) return XPath31DateTime.DU_YEARMONTH;
        if (t == DAYTIME_DURATION) return XPath31DateTime.DU_DAYTIME;
        return XPath31DateTime.DU_DURATION;
    }

    /** The value of a numeric item as a double. */
    // xp3_numeric_value
    static double numericValue(Item it)
    {
        if (isDecimal(it.t)) return XPath31Decimal.toDouble(it.dec);
        return it.d;
    }

    // Nodes ////////////////////////////////////////////////////////////////////////////////

    // xp3_string_value
    static String stringValue(XmlNode n)
    {
        String s = XmlDomApi.nodeStringValue(n);
        return s != null ? s : "";
    }

    // Numbers and strings //////////////////////////////////////////////////////////////////

    // xp3_is_ws
    static boolean isWs(int ch)
    {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
    }

    /** The string without leading and trailing whitespace (the xs:double lexical form allows it). */
    // xp3_trim
    static String trim(String s)
    {
        int i = 0, n = s.length();
        while (i < n && isWs(s.charAt(i))) i++;
        while (n > i && isWs(s.charAt(n - 1))) n--;
        return s.substring(i, n);
    }

    private static boolean isDigit(char ch)
    {
        return ch >= '0' && ch <= '9';
    }

    /** Parse the lexical form of xs:double, null when it is not one. */
    // xp3_parse_double
    static Double parseDouble(String s)
    {
        String t = trim(s);
        if (t.equals("NaN")) return Double.NaN;
        if (t.equals("INF") || t.equals("+INF")) return Double.POSITIVE_INFINITY;
        if (t.equals("-INF")) return Double.NEGATIVE_INFINITY;
        int p = 0, n = t.length();
        if (p < n && (t.charAt(p) == '+' || t.charAt(p) == '-')) p++;
        int digits = 0;
        while (p < n && isDigit(t.charAt(p)))
        {
            p++;
            digits++;
        }
        if (p < n && t.charAt(p) == '.')
        {
            p++;
            while (p < n && isDigit(t.charAt(p)))
            {
                p++;
                digits++;
            }
        }
        if (digits == 0) return null;
        if (p < n && (t.charAt(p) == 'e' || t.charAt(p) == 'E'))
        {
            p++;
            if (p < n && (t.charAt(p) == '+' || t.charAt(p) == '-')) p++;
            if (!(p < n && isDigit(t.charAt(p)))) return null;
            while (p < n && isDigit(t.charAt(p))) p++;
        }
        if (p < n) return null;
        return Double.parseDouble(t);
    }

    /** The shortest digits that give back d (&gt; 0), as a double or (isFloat) as a float, and
        the decimal exponent of the first digit: { digits, exponent }. */
    // xp3_shortest_digits
    static String[] shortestDigits(double d, boolean isFloat)
    {
        int maxDigits = isFloat ? 9 : 17;
        String[] e = null;
        for (int p = 1; p <= maxDigits; p++)
        {
            e = XPath31Decimal.printfE(d, p);
            // The text that printf wrote, d.ddde+xx, read back by strtod.
            String text = e[0].charAt(0) + (p > 1 ? "." + e[0].substring(1) : "") + "e" + e[1];
            double back = Double.parseDouble(text);
            if (isFloat ? (float)back == (float)d : back == d) break;
        }
        String digits = e[0];
        int n = digits.length();
        while (n > 1 && digits.charAt(n - 1) == '0') n--;
        return new String[] { digits.substring(0, n), e[1] };
    }

    /** Write d in plain decimal notation, no exponent, no trailing zeros. */
    // xp3_plain_decimal
    static String plainDecimal(double d, boolean isFloat)
    {
        String[] sd = shortestDigits(Math.abs(d), isFloat);
        String digits = sd[0];
        int e = Integer.parseInt(sd[1]);
        int nd = digits.length();
        StringBuilder buf = new StringBuilder();
        if (d < 0) buf.append('-');
        if (e < 0)
        {
            buf.append("0.");
            for (int i = -1; i > e; i--) buf.append('0');
            buf.append(digits);
        }
        else
        {
            for (int i = 0; i <= e; i++) buf.append(i < nd ? digits.charAt(i) : '0');
            if (e + 1 < nd)
            {
                buf.append('.');
                buf.append(digits, e + 1, nd);
            }
        }
        return buf.toString();
    }

    /** The canonical form of an xs:double or xs:float: plain from 1e-6 to 1e6, else with an
        exponent. */
    // xp3_double_to_string
    static String doubleToString(double d, boolean isFloat)
    {
        if (Double.isNaN(d)) return "NaN";
        if (Double.isInfinite(d)) return d > 0 ? "INF" : "-INF";
        if (d == 0) return (Double.doubleToRawLongBits(d) < 0) ? "-0" : "0";
        double a = Math.abs(d);
        if (a >= 1e-6 && a < 1e6)
        {
            return plainDecimal(d, isFloat);
        }
        // One digit before the point, at least one after, and an exponent.
        String[] sd = shortestDigits(a, isFloat);
        String digits = sd[0];
        return (d < 0 ? "-" : "") + digits.charAt(0) + "." + (digits.length() > 1 ? digits.substring(1) : "0") + "E" + Integer.parseInt(sd[1]);
    }

    // xp3_decimal_to_string
    static String decimalToString(Dec d)
    {
        return XPath31Decimal.toString(d);
    }

    private static final String HEX = "0123456789ABCDEF";
    private static final String B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    // xp3_binary_to_string
    static String binaryToString(int t, byte[] b)
    {
        StringBuilder s = new StringBuilder();
        if (t == HEX_BINARY)
        {
            for (byte x : b)
            {
                s.append(HEX.charAt((x >> 4) & 15));
                s.append(HEX.charAt(x & 15));
            }
            return s.toString();
        }
        for (int i = 0; i < b.length; i += 3)
        {
            int v = (b[i] & 255) << 16;
            if (i + 1 < b.length) v |= (b[i + 1] & 255) << 8;
            if (i + 2 < b.length) v |= b[i + 2] & 255;
            s.append(B64.charAt((v >> 18) & 63));
            s.append(B64.charAt((v >> 12) & 63));
            s.append(i + 1 < b.length ? B64.charAt((v >> 6) & 63) : '=');
            s.append(i + 2 < b.length ? B64.charAt(v & 63) : '=');
        }
        return s.toString();
    }

    /** Cast an item to xs:string, a node gives its string value. */
    // xp3_to_string
    static String toString(Item it)
    {
        if (it.t == NODE) return stringValue(it.n);
        if (isFunctionItem(it.t)) throw raise("FOTY0014", functionItemKind(it.t) + " has no string value");
        switch (primitive(it.t))
        {
        case STRING: case UNTYPED: case ANYURI: return it.s;
        case DECIMAL: return decimalToString(it.dec);
        case FLOAT: return doubleToString(it.d, true);
        case DOUBLE: return doubleToString(it.d, false);
        case BOOLEAN: return it.b ? "true" : "false";
        case QNAME: case NOTATION:
            if (it.q.prefix == null) return it.q.local;
            return it.q.prefix + ":" + it.q.local;
        case HEX_BINARY: case BASE64_BINARY: return binaryToString(it.t, it.bin);
        case DURATION:
            return XPath31DateTime.duToString(it.du, durationKind(it.t));
        default:
            break;
        }
        if (isDate(it.t))
        {
            return XPath31DateTime.toString(it.dt, dateKind(it.t));
        }
        return "";
    }

    // xp3_utf8_length, the number of characters (code points).
    static int utf8Length(String s)
    {
        return s.codePointCount(0, s.length());
    }

    // The effective boolean value ////////////////////////////////////////////////////////

    // xp3_ebv
    static boolean ebv(Seq s)
    {
        if (s.n() == 0) return false;
        if (s.get(0).t == NODE) return true;
        if (isFunctionItem(s.get(0).t)) throw raise("FORG0006", functionItemKind(s.get(0).t) + " has no effective boolean value");
        if (s.n() > 1) throw raise("FORG0006", "the effective boolean value of a sequence of " + s.n() + " atomic values is not defined");
        Item it = s.get(0);
        switch (primitive(it.t))
        {
        case BOOLEAN: return it.b;
        case STRING: case UNTYPED: case ANYURI: return !it.s.isEmpty();
        case DECIMAL: return !XPath31Decimal.isZero(it.dec);
        case FLOAT: case DOUBLE: return !Double.isNaN(it.d) && it.d != 0;
        default: break;
        }
        throw raise("FORG0006", typeName(it.t) + " has no effective boolean value");
    }

    // Casting /////////////////////////////////////////////////////////////////////////////

    /** NameStartChar of XML 1.0 fifth edition, without the colon. */
    // xp3_is_name_start
    static boolean isNameStart(int ch)
    {
        return (ch >= 'A' && ch <= 'Z') || ch == '_' || (ch >= 'a' && ch <= 'z') ||
            (ch >= 0xC0 && ch <= 0xD6) || (ch >= 0xD8 && ch <= 0xF6) || (ch >= 0xF8 && ch <= 0x2FF) ||
            (ch >= 0x370 && ch <= 0x37D) || (ch >= 0x37F && ch <= 0x1FFF) || (ch >= 0x200C && ch <= 0x200D) ||
            (ch >= 0x2070 && ch <= 0x218F) || (ch >= 0x2C00 && ch <= 0x2FEF) || (ch >= 0x3001 && ch <= 0xD7FF) ||
            (ch >= 0xF900 && ch <= 0xFDCF) || (ch >= 0xFDF0 && ch <= 0xFFFD) || (ch >= 0x10000 && ch <= 0xEFFFF);
    }

    /** NameChar of XML 1.0 fifth edition, without the colon. */
    // xp3_is_name_char
    static boolean isNameChar(int ch)
    {
        return isNameStart(ch) || ch == '-' || ch == '.' || (ch >= '0' && ch <= '9') || ch == 0xB7 ||
            (ch >= 0x300 && ch <= 0x36F) || (ch >= 0x203F && ch <= 0x2040);
    }

    /** Whether s is a Name (colons allowed), an NCName (no colon) or an Nmtoken. */
    // xp3_is_name
    static boolean isName(String s, boolean colons, boolean nmtoken)
    {
        if (s.isEmpty()) return false;
        boolean first = true;
        for (int i = 0; i < s.length(); )
        {
            int ch = s.codePointAt(i);
            i += Character.charCount(ch);
            boolean ok = ch == ':' ? colons : (first && !nmtoken ? isNameStart(ch) : isNameChar(ch));
            if (!ok) return false;
            first = false;
        }
        return true;
    }

    // xp3_is_language
    static boolean isLanguage(String s)
    {
        // [a-zA-Z]{1,8}(-[a-zA-Z0-9]{1,8})*
        boolean first = true;
        int i = 0, len = s.length();
        for (;;)
        {
            int n = 0;
            while (i < len)
            {
                char c = s.charAt(i);
                if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (!first && c >= '0' && c <= '9'))) break;
                i++;
                n++;
            }
            if (n < 1 || n > 8) return false;
            if (i == len) return true;
            if (s.charAt(i) != '-') return false;
            i++;
            first = false;
        }
    }

    /** Apply the whitespace facet: replace turns tab, newline and carriage return into spaces,
        collapse also removes leading and trailing spaces and joins runs of them. */
    // xp3_whitespace
    static String whitespace(String s, int ws)
    {
        if (ws == WS_PRESERVE) return s;
        StringBuilder r = new StringBuilder();
        boolean space = false;
        for (int i = 0; i < s.length(); i++)
        {
            char ch = s.charAt(i);
            if (isWs(ch)) ch = ' ';
            if (ws == WS_COLLAPSE && ch == ' ')
            {
                space = r.length() > 0;
                continue;
            }
            if (space)
            {
                r.append(' ');
                space = false;
            }
            r.append(ch);
        }
        return r.toString();
    }

    // xp3_hex_digit
    static int hexDigit(int ch)
    {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    }

    // xp3_base64_digit
    static int base64Digit(int ch)
    {
        if (ch >= 'A' && ch <= 'Z') return ch - 'A';
        if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
        if (ch >= '0' && ch <= '9') return ch - '0' + 52;
        if (ch == '+') return 62;
        if (ch == '/') return 63;
        return -1;
    }

    /** The bytes of a string as C sees them, UTF-8. */
    private static byte[] utf8(String s)
    {
        return s.getBytes(StandardCharsets.UTF_8);
    }

    // xp3_parse_hex, null when it is not hexBinary.
    static byte[] parseHex(String str)
    {
        byte[] s = utf8(str);
        int n = s.length;
        if (n % 2 != 0) return null;
        byte[] b = new byte[n / 2];
        for (int i = 0; i < n; i += 2)
        {
            int h = hexDigit(s[i] & 255), l = hexDigit(s[i + 1] & 255);
            if (h < 0 || l < 0) return null;
            b[i / 2] = (byte)(h * 16 + l);
        }
        return b;
    }

    /** The base64Binary lexical form of xsd: groups of four characters, spaces allowed between
        the characters, padding only at the end with the unused bits zero. null when it is not one. */
    // xp3_parse_base64
    static byte[] parseBase64(String str)
    {
        byte[] s = utf8(str);
        int n = s.length;
        byte[] t = new byte[n];
        int k = 0;
        for (int i = 0; i < n; i++)
        {
            if (s[i] == ' ') continue;
            t[k++] = s[i];
        }
        if (k % 4 != 0) return null;
        int pad = 0;
        if (k >= 1 && t[k - 1] == '=') pad++;
        if (k >= 2 && t[k - 2] == '=') pad++;
        for (int i = 0; i < k - pad; i++) if (base64Digit(t[i] & 255) < 0) return null;
        if (pad == 2 && (base64Digit(t[k - 3] & 255) & 15) != 0) return null;
        if (pad == 1 && (base64Digit(t[k - 2] & 255) & 3) != 0) return null;
        byte[] b = new byte[k / 4 * 3];
        int o = 0;
        for (int i = 0; i < k; i += 4)
        {
            int v = 0;
            for (int j = 0; j < 4; j++) v = (v << 6) | (t[i + j] == '=' ? 0 : base64Digit(t[i + j] & 255));
            b[o++] = (byte)(v >> 16);
            if (t[i + 2] != '=') b[o++] = (byte)(v >> 8);
            if (t[i + 3] != '=') b[o++] = (byte)v;
        }
        return java.util.Arrays.copyOf(b, o);
    }

    /** The number of prefixes that are predeclared, xml is the first. */
    // xp3_num_predeclared
    static int numPredeclared(Static st)
    {
        return st.noPredeclared ? 1 : PREDECLARED.length;
    }

    /** The namespace of a prefix, null when it is not declared. */
    // xp3_find_prefix
    static String findPrefix(Static st, String prefix)
    {
        for (String[] ns : st.namespaces)
        {
            if (ns[0].equals(prefix)) return ns[1];
        }
        for (int i = 0; i < numPredeclared(st); i++)
        {
            if (PREDECLARED[i][0].equals(prefix)) return PREDECLARED[i][1];
        }
        return null;
    }

    private static final double TWO64 = 18446744073709551616.0;

    /** The value of an integer double, null when it is beyond 128 bits. */
    // xp3_dec_from_integral_double
    static Dec decFromIntegralDouble(double d)
    {
        double a = Math.abs(d);
        if (a >= 340282366920938463463374607431768211456.0) return null;
        double hi = Math.floor(a / TWO64);
        double lo = a - hi * TWO64;
        return new Dec(toUint64(hi), toUint64(lo), 0, d < 0 && a != 0);
    }

    /** (uint64_t)v of C for 0 &lt;= v &lt; 2^64. */
    private static long toUint64(double v)
    {
        if (v < 9223372036854775808.0) return (long)v;
        return (long)(v - 9223372036854775808.0) ^ Long.MIN_VALUE;
    }

    private static Dec parseBound(String s)
    {
        Dec[] b = new Dec[1];
        return XPath31Decimal.parse(s, true, b) == XPath31Decimal.DEC_OK ? b[0] : null;
    }

    /** Check the bounds of an integer type. */
    // xp3_in_bounds
    static boolean inBounds(int t, Dec v)
    {
        TypeInfo ti = TYPES[t];
        Dec b;
        if (ti.min != null && (b = parseBound(ti.min)) != null && XPath31Decimal.cmp(v, b) < 0) return false;
        if (ti.max != null && (b = parseBound(ti.max)) != null && XPath31Decimal.cmp(v, b) > 0) return false;
        return true;
    }

    /** Whether the integer type has bounds that fit in 64 bits, so that a larger value is
        out of its range (FORG0001) and not too large for the implementation (FOCA0003). */
    // xp3_bounded
    static boolean bounded(int t)
    {
        return TYPES[t].min != null && TYPES[t].max != null;
    }

    /** Check the facets of a type derived from xs:string. */
    // xp3_string_facets
    static boolean stringFacets(int t, String s)
    {
        switch (t)
        {
        case LANGUAGE: return isLanguage(s);
        case NMTOKEN: return isName(s, true, true);
        case NAME: return isName(s, true, false);
        case NCNAME: case ID: case IDREF: case ENTITY: return isName(s, false, false);
        default: return true;
        }
    }

    /** Parse the lexical form s of the type t (not xs:numeric). Returns null and the item in
        out[0], or the error code. */
    // xp3_cast_from_string
    static String castFromString(Static st, String s, int t, Item[] out)
    {
        String v = whitespace(s, TYPES[t].ws);
        switch (primitive(t))
        {
        case STRING:
            if (!stringFacets(t, v)) return "FORG0001";
            out[0] = stringItem(t, v);
            return null;
        case UNTYPED: case ANYURI:
            out[0] = stringItem(t, v);
            return null;
        case BOOLEAN:
            if (v.equals("true") || v.equals("1")) out[0] = booleanItem(true);
            else if (v.equals("false") || v.equals("0")) out[0] = booleanItem(false);
            else return "FORG0001";
            return null;
        case DECIMAL:
        {
            boolean integer = isInteger(t);
            Dec[] d = new Dec[1];
            int status = XPath31Decimal.parse(v, integer, d);
            if (status == XPath31Decimal.DEC_SYNTAX) return "FORG0001";
            if (status == XPath31Decimal.DEC_OVERFLOW) return integer ? (bounded(t) ? "FORG0001" : "FOCA0003") : "FOCA0001";
            if (!inBounds(t, d[0])) return "FORG0001";
            out[0] = decItem(t, d[0]);
            return null;
        }
        case FLOAT: case DOUBLE:
        {
            Double d = parseDouble(v);
            if (d == null) return "FORG0001";
            out[0] = doubleItem(t, d);
            return null;
        }
        case QNAME: case NOTATION:
        {
            if (!isName(v, true, false)) return "FORG0001";
            int colon = v.indexOf(':');
            if (colon >= 0 && (colon == 0 || v.indexOf(':', colon + 1) >= 0 || colon + 1 == v.length())) return "FORG0001";
            // An unprefixed name is in the default element/type namespace (F&O 3.1 19.2).
            if (colon < 0)
            {
                out[0] = qnameItem(t, new QName(st.defaultElementNamespace, null, v));
                return null;
            }
            String prefix = v.substring(0, colon);
            String uri = findPrefix(st, prefix);
            if (uri == null) return "FONS0004";
            out[0] = qnameItem(t, new QName(uri, prefix, v.substring(colon + 1)));
            return null;
        }
        case HEX_BINARY:
        {
            byte[] b = parseHex(v);
            if (b == null) return "FORG0001";
            out[0] = binaryItem(t, b);
            return null;
        }
        case BASE64_BINARY:
        {
            byte[] b = parseBase64(v);
            if (b == null) return "FORG0001";
            out[0] = binaryItem(t, b);
            return null;
        }
        case DURATION:
        {
            Duration du = new Duration();
            int status = XPath31DateTime.duParse(v, durationKind(t), du);
            if (status != XPath31DateTime.DT_OK) return status == XPath31DateTime.DT_RANGE ? "FODT0002" : "FORG0001";
            out[0] = durationItem(t, du);
            return null;
        }
        default:
            break;
        }
        if (isDate(t))
        {
            DateTime dt = new DateTime();
            int status = XPath31DateTime.parse(v, dateKind(t), dt);
            if (status != XPath31DateTime.DT_OK) return status == XPath31DateTime.DT_RANGE ? "FODT0001" : "FORG0001";
            if (t == DATETIME_STAMP && !dt.hasTz) return "FORG0001";
            out[0] = dateItem(t, dt);
            return null;
        }
        return "XPTY0004";
    }

    /** Cast an atomic value to the type t, following the casting table of F&amp;O 19.1. Returns
        null and the item in out[0], or the error code. */
    // xp3_cast_atomic
    static String castAtomic(Static st, Item in, int t, Item[] out)
    {
        if (t == NUMERIC)
        {
            // A union type: a value of a member type stays, others are cast to the first member
            // that accepts them, xs:double.
            if (isNumeric(in.t))
            {
                out[0] = in;
                return null;
            }
            t = DOUBLE;
        }
        if (in.t == t)
        {
            out[0] = in;
            return null;
        }
        int from = primitive(in.t);
        int to = primitive(t);
        if (from == STRING || from == UNTYPED)
        {
            return castFromString(st, in.s, t, out);
        }
        if (to == STRING || to == UNTYPED)
        {
            // The canonical form, checked against the facets of the target.
            return castFromString(st, toString(in), t, out);
        }
        switch (to)
        {
        case ANYURI:
            break;
        case BOOLEAN:
            if (from == DECIMAL) out[0] = booleanItem(!XPath31Decimal.isZero(in.dec));
            else if (from == FLOAT || from == DOUBLE) out[0] = booleanItem(in.d != 0 && !Double.isNaN(in.d));
            else break;
            return null;
        case DECIMAL:
        {
            boolean integer = isInteger(t);
            Dec v;
            if (from == DECIMAL) v = in.dec;
            else if (from == BOOLEAN) v = XPath31Decimal.fromInt64(in.b ? 1 : 0);
            else if (from == FLOAT || from == DOUBLE)
            {
                if (Double.isNaN(in.d) || Double.isInfinite(in.d)) return "FOCA0002";
                if (integer)
                {
                    // trunc
                    double tr = in.d < 0 ? Math.ceil(in.d) : Math.floor(in.d);
                    v = decFromIntegralDouble(tr);
                    if (v == null) return bounded(t) ? "FORG0001" : "FOCA0003";
                }
                else
                {
                    Dec[] r = new Dec[1];
                    if (XPath31Decimal.fromDouble(in.d, r) != XPath31Decimal.DEC_OK) return "FOCA0001";
                    v = r[0];
                }
            }
            else break;
            if (integer)
            {
                Dec[] r = new Dec[1];
                if (XPath31Decimal.quantize(v, 0, XPath31Decimal.ROUND_DOWN, r) != XPath31Decimal.DEC_OK) return "FOCA0003";
                v = r[0];
            }
            if (!inBounds(t, v)) return "FORG0001";
            out[0] = decItem(t, v);
            return null;
        }
        case FLOAT: case DOUBLE:
            if (from == DECIMAL) out[0] = doubleItem(t, XPath31Decimal.toDouble(in.dec));
            else if (from == FLOAT || from == DOUBLE) out[0] = doubleItem(t, in.d);
            else if (from == BOOLEAN) out[0] = doubleItem(t, in.b ? 1 : 0);
            else break;
            return null;
        case QNAME:
            if (from != QNAME) break;
            out[0] = qnameItem(t, in.q);
            return null;
        case NOTATION:
            if (from != NOTATION) break;
            out[0] = qnameItem(t, in.q);
            return null;
        case HEX_BINARY: case BASE64_BINARY:
            if (from != HEX_BINARY && from != BASE64_BINARY) break;
            out[0] = binaryItem(t, in.bin);
            return null;
        case DURATION:
        {
            if (from != DURATION) break;
            Duration du = in.du.copy();
            if (t == YEARMONTH_DURATION)
            {
                du.seconds = 0;
                du.nanos = 0;
            }
            if (t == DAYTIME_DURATION) du.months = 0;
            out[0] = durationItem(t, du);
            return null;
        }
        default:
            break;
        }
        if (isDate(t) && isDate(in.t))
        {
            // A dateTime casts to every date and time type, a date to all except time, the
            // others only to their own type.
            int kf = dateKind(in.t), kt = dateKind(t);
            if (kf != kt && kf != XPath31DateTime.DT_DATETIME && (kf != XPath31DateTime.DT_DATE || kt == XPath31DateTime.DT_TIME)) return "XPTY0004";
            DateTime dt = in.dt.copy();
            XPath31DateTime.normalize(dt, kt);
            if (t == DATETIME_STAMP && !dt.hasTz) return "FORG0001";
            out[0] = dateItem(t, dt);
            return null;
        }
        return "XPTY0004";
    }

    /** Cast and raise the error, if any. */
    // xp3_cast_or_raise
    static Item castOrRaise(Static st, Item in, int t)
    {
        Item[] out = new Item[1];
        String code = castAtomic(st, in, t, out);
        if (code != null)
        {
            String s = toString(in);
            if (code.equals("XPTY0004")) throw raise(code, typeName(in.t) + " cannot be cast to " + typeName(t));
            throw raise(code, "cannot cast " + typeName(in.t) + " \"" + cutBytes(s, 100) + "\" to " + typeName(t));
        }
        return out[0];
    }

    /** Cast an untyped value to xs:double for arithmetic and comparisons, FORG0001 on failure. */
    // xp3_untyped_to_double
    static double untypedToDouble(Static st, String s)
    {
        return castOrRaise(st, stringItem(UNTYPED, s), DOUBLE).d;
    }
}
