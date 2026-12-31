/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.function.IntPredicate;

import org.libxmq.imp.Env;
import org.libxmq.imp.JsonParser;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlEntityExpander;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlParseException;
import org.libxmq.imp.xml.XmlParser;
import org.libxmq.imp.xml.xpath31.XPath31DateTime.DateTime;
import org.libxmq.imp.xml.xpath31.XPath31DateTime.Duration;
import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;
import org.libxmq.imp.xml.xpath31.XPath31Format.DecimalFormat;

/**
 * XPath 3.1 on the native dom, a port of xml_xpath31.c. So far the values (the atomic types
 * and their hierarchy, the items and sequences, the conversion of numbers and strings, the
 * effective boolean value and the casts), the compiler, from the text of an expression to
 * its syntax tree with the static errors, and the evaluation of paths, operators and control,
 * functions as values, maps and arrays, and the functions of sequences, strings, numbers, nodes and dates.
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
    public static final class Item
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
        Object f;        // The function items: an XMap, the members of an array or a Fn.

        Item(int t)
        {
            this.t = t;
        }

        XMap map()
        {
            return (XMap)f;
        }

        Seq[] members()
        {
            return (Seq[])f;
        }

        Fn fn()
        {
            return (Fn)f;
        }
    }

    /** A sequence of items (Xp3Seq). */
    public static final class Seq
    {
        final List<Item> it;

        public Seq()
        {
            it = new ArrayList<>();
        }

        Seq(List<Item> it)
        {
            this.it = it;
        }

        public int n()
        {
            return it.size();
        }

        Item get(int i)
        {
            return it.get(i);
        }
    }

    /** The integers of a range, made when they are used. So 1 to 10000000 needs no memory. */
    private static final class RangeList extends java.util.AbstractList<Item> implements java.util.RandomAccess
    {
        private final long from;
        private final int size;

        RangeList(long from, int size)
        {
            this.from = from;
            this.size = size;
        }

        @Override
        public Item get(int i)
        {
            java.util.Objects.checkIndex(i, size);
            return integerItem(from + i);
        }

        @Override
        public int size()
        {
            return size;
        }
    }

    /** The static context of an expression (Xp3Static), taken from the settings it is compiled with. */
    static final class Static
    {
        // Prefix and uri pairs that may be used in addition to the predeclared ones.
        String[][] namespaces = new String[0][];
        // The default element/type namespace, null for no namespace.
        String defaultElementNamespace;
        // Only xml is predeclared.
        boolean noPredeclared;
        List<NamedDecimalFormat> decimalFormats = new ArrayList<>();
        // The static base URI, null for none.
        String baseUri;
        // The default collation (null for the codepoint collation), its URI and the aliases.
        XPath31Collation defaultCollation;
        String defaultCollationUri;
        String[][] collationAliases = new String[0][];
        // The variables and functions of the host, null for none.
        Names names;
    }

    // Xp3AstKind, the same numbers as in C.
    static final int XA_SEQUENCE = 0; // The comma, kids are concatenated, no kids is ().
    static final int XA_INTEGER = 1;
    static final int XA_DECIMAL = 2;
    static final int XA_DOUBLE = 3;
    static final int XA_STRING = 4;
    static final int XA_CONTEXT = 5; // .
    static final int XA_OR = 6;
    static final int XA_AND = 7;
    static final int XA_GENERAL_COMP = 8;
    static final int XA_VALUE_COMP = 9;
    static final int XA_NODE_COMP = 10;
    static final int XA_CONCAT = 11; // ||
    static final int XA_RANGE = 12; // to
    static final int XA_ARITH = 13;
    static final int XA_UNARY = 14;
    static final int XA_UNION = 15;
    static final int XA_INTERSECT = 16;
    static final int XA_EXCEPT = 17;
    static final int XA_MAP = 18; // !
    static final int XA_ROOT = 19; // /
    static final int XA_PATH = 20; // E1/E2
    static final int XA_STEP = 21;
    static final int XA_FILTER = 22; // E[p]...
    static final int XA_CALL = 23;
    static final int XA_CAST = 24; // cast as, and the constructor functions.
    static final int XA_CASTABLE = 25;
    static final int XA_INSTANCE_OF = 26;
    static final int XA_TREAT = 27;
    static final int XA_VAR = 28; // $name, the value in the slot of the variable.
    static final int XA_HOST_VAR = 29; // $name of a variable of the host, slot is its id.
    static final int XA_HOST_CALL = 30; // A call of the function host of the host.
    static final int XA_FOR = 31; // for, kids are the bound sequence and the return expression.
    static final int XA_LET = 32;
    static final int XA_SOME = 33;
    static final int XA_EVERY = 34;
    static final int XA_IF = 35; // kids are the condition, then and else.
    static final int XA_VALUE = 36; // A value computed already, the argument of a dynamic call of a built-in function.
    static final int XA_FUNCTION_REF = 37; // f#n, call is the call (or the cast) to copy when it is called.
    static final int XA_INLINE = 38; // function ($p) { body }, kids[0] is the body.
    static final int XA_DYNAMIC_CALL = 39; // kids[0] is the function, the others the arguments.
    static final int XA_PLACEHOLDER = 40; // The argument ? of a partial application.
    static final int XA_LOOKUP = 41; // E?K, kids[0] is E or NULL for the unary ?K, kids[1] K unless a wildcard.
    static final int XA_MAP_CONSTRUCTOR = 42; // map { k: v }, the kids are the keys and values.
    static final int XA_SQUARE_ARRAY = 43; // [ a, b ], a member per kid.
    static final int XA_CURLY_ARRAY = 44; // array { E }, a member per item.
    static final int XA_NOT_IMPLEMENTED = 45;

    // Xp3Op, the same numbers as in C.
    static final int OP_ADD = 0, OP_SUB = 1, OP_MUL = 2, OP_DIV = 3, OP_IDIV = 4, OP_MOD = 5;
    static final int OP_EQ = 6, OP_NE = 7, OP_LT = 8, OP_LE = 9, OP_GT = 10, OP_GE = 11;
    static final int OP_IS = 12, OP_PRECEDES = 13, OP_FOLLOWS = 14;

    // Xp3Axis, the same numbers as in C.
    static final int AXIS_CHILD = 0, AXIS_DESCENDANT = 1, AXIS_ATTRIBUTE = 2, AXIS_SELF = 3;
    static final int AXIS_DESCENDANT_OR_SELF = 4, AXIS_FOLLOWING_SIBLING = 5, AXIS_FOLLOWING = 6;
    static final int AXIS_PARENT = 7, AXIS_ANCESTOR = 8, AXIS_PRECEDING_SIBLING = 9, AXIS_PRECEDING = 10;
    static final int AXIS_ANCESTOR_OR_SELF = 11;

    // Xp3Test, the same numbers as in C.
    static final int TEST_NAME = 0; // uri and local, either may be NULL for a wildcard.
    static final int TEST_NODE = 1;
    static final int TEST_TEXT = 2;
    static final int TEST_COMMENT = 3;
    static final int TEST_PI = 4; // local is the target or NULL.
    static final int TEST_ELEMENT = 5; // element(name) or element(*), with the name in uri and local.
    static final int TEST_ATTRIBUTE = 6;
    static final int TEST_DOCUMENT = 7;
    static final int TEST_NAMESPACE_NODE = 8;

    // Xp3Function, the same numbers as in C.
    static final int FN_NONE = -1; // A function of F&O 3.1 that is not implemented yet.
    static final int FN_COUNT = 0, FN_STRING = 1, FN_STRING_LENGTH = 2, FN_NUMBER = 3, FN_BOOLEAN = 4;
    static final int FN_NOT = 5, FN_TRUE = 6, FN_FALSE = 7, FN_POSITION = 8, FN_LAST = 9;
    static final int FN_EMPTY = 10, FN_EXISTS = 11, FN_HEAD = 12, FN_TAIL = 13, FN_INSERT_BEFORE = 14;
    static final int FN_REMOVE = 15;
    static final int FN_REVERSE = 16, FN_SUBSEQUENCE = 17, FN_UNORDERED = 18, FN_INDEX_OF = 19;
    static final int FN_DISTINCT_VALUES = 20;
    static final int FN_ZERO_OR_ONE = 21, FN_ONE_OR_MORE = 22, FN_EXACTLY_ONE = 23, FN_DATA = 24, FN_ERROR = 25;
    static final int FN_DEEP_EQUAL = 26;
    // Strings, xp3_eval_string_function.
    static final int FN_CODEPOINTS_TO_STRING = 27, FN_STRING_TO_CODEPOINTS = 28, FN_COMPARE = 29;
    static final int FN_CODEPOINT_EQUAL = 30;
    static final int FN_CONCAT = 31, FN_STRING_JOIN = 32, FN_SUBSTRING = 33, FN_NORMALIZE_SPACE = 34;
    static final int FN_NORMALIZE_UNICODE = 35, FN_UPPER_CASE = 36;
    static final int FN_LOWER_CASE = 37, FN_TRANSLATE = 38, FN_CONTAINS = 39, FN_STARTS_WITH = 40;
    static final int FN_ENDS_WITH = 41;
    static final int FN_SUBSTRING_BEFORE = 42, FN_SUBSTRING_AFTER = 43, FN_CONTAINS_TOKEN = 44;
    static final int FN_ENCODE_FOR_URI = 45;
    static final int FN_IRI_TO_URI = 46, FN_ESCAPE_HTML_URI = 47, FN_COLLATION_KEY = 48;
    static final int FN_DEFAULT_COLLATION = 49;
    // Numbers and aggregates, xp3_eval_numeric_function.
    static final int FN_ABS = 50, FN_CEILING = 51, FN_FLOOR = 52, FN_ROUND = 53, FN_ROUND_HALF_TO_EVEN = 54;
    static final int FN_SUM = 55, FN_AVG = 56, FN_MIN = 57, FN_MAX = 58;
    static final int FN_MATH_PI = 59, FN_MATH_EXP = 60, FN_MATH_EXP10 = 61, FN_MATH_LOG = 62, FN_MATH_LOG10 = 63;
    static final int FN_MATH_POW = 64, FN_MATH_SQRT = 65, FN_MATH_SIN = 66, FN_MATH_COS = 67, FN_MATH_TAN = 68;
    static final int FN_MATH_ASIN = 69, FN_MATH_ACOS = 70, FN_MATH_ATAN = 71, FN_MATH_ATAN2 = 72;
    // QNames and nodes, xp3_eval_node_function.
    static final int FN_QNAME = 73, FN_RESOLVE_QNAME = 74, FN_PREFIX_FROM_QNAME = 75;
    static final int FN_LOCAL_NAME_FROM_QNAME = 76;
    static final int FN_NAMESPACE_URI_FROM_QNAME = 77, FN_NAMESPACE_URI_FOR_PREFIX = 78;
    static final int FN_IN_SCOPE_PREFIXES = 79;
    static final int FN_NAME = 80, FN_LOCAL_NAME = 81, FN_NAMESPACE_URI = 82, FN_NODE_NAME = 83, FN_NILLED = 84;
    static final int FN_ROOT = 85, FN_HAS_CHILDREN = 86, FN_INNERMOST = 87, FN_OUTERMOST = 88, FN_PATH = 89;
    static final int FN_LANG = 90;
    static final int FN_GENERATE_ID = 91, FN_ID = 92, FN_IDREF = 93, FN_ELEMENT_WITH_ID = 94, FN_TRACE = 95;
    // Dates, times and durations, xp3_eval_date_function.
    static final int FN_DATETIME = 96, FN_YEARS_FROM_DURATION = 97, FN_MONTHS_FROM_DURATION = 98;
    static final int FN_DAYS_FROM_DURATION = 99;
    static final int FN_HOURS_FROM_DURATION = 100, FN_MINUTES_FROM_DURATION = 101;
    static final int FN_SECONDS_FROM_DURATION = 102;
    static final int FN_YEAR_FROM_DATETIME = 103, FN_MONTH_FROM_DATETIME = 104, FN_DAY_FROM_DATETIME = 105;
    static final int FN_HOURS_FROM_DATETIME = 106, FN_MINUTES_FROM_DATETIME = 107;
    static final int FN_SECONDS_FROM_DATETIME = 108;
    static final int FN_TIMEZONE_FROM_DATETIME = 109, FN_YEAR_FROM_DATE = 110, FN_MONTH_FROM_DATE = 111;
    static final int FN_DAY_FROM_DATE = 112;
    static final int FN_TIMEZONE_FROM_DATE = 113, FN_HOURS_FROM_TIME = 114, FN_MINUTES_FROM_TIME = 115;
    static final int FN_SECONDS_FROM_TIME = 116;
    static final int FN_TIMEZONE_FROM_TIME = 117, FN_ADJUST_DATETIME_TO_TIMEZONE = 118;
    static final int FN_ADJUST_DATE_TO_TIMEZONE = 119;
    static final int FN_ADJUST_TIME_TO_TIMEZONE = 120, FN_CURRENT_DATETIME = 121, FN_CURRENT_DATE = 122;
    static final int FN_CURRENT_TIME = 123;
    static final int FN_IMPLICIT_TIMEZONE = 124, FN_PARSE_IETF_DATE = 125;
    // Higher order functions, maps and arrays, xp3_eval_hof_function.
    static final int FN_FOR_EACH = 126, FN_FILTER = 127, FN_FOLD_LEFT = 128, FN_FOLD_RIGHT = 129;
    static final int FN_FOR_EACH_PAIR = 130, FN_SORT = 131;
    static final int FN_APPLY = 132, FN_FUNCTION_LOOKUP = 133, FN_FUNCTION_NAME = 134, FN_FUNCTION_ARITY = 135;
    static final int FN_MAP_MERGE = 136, FN_MAP_SIZE = 137, FN_MAP_KEYS = 138, FN_MAP_CONTAINS = 139;
    static final int FN_MAP_GET = 140, FN_MAP_FIND = 141;
    static final int FN_MAP_PUT = 142, FN_MAP_ENTRY = 143, FN_MAP_REMOVE = 144, FN_MAP_FOR_EACH = 145;
    static final int FN_ARRAY_SIZE = 146, FN_ARRAY_GET = 147, FN_ARRAY_PUT = 148, FN_ARRAY_APPEND = 149;
    static final int FN_ARRAY_SUBARRAY = 150;
    static final int FN_ARRAY_REMOVE = 151, FN_ARRAY_INSERT_BEFORE = 152, FN_ARRAY_HEAD = 153;
    static final int FN_ARRAY_TAIL = 154, FN_ARRAY_REVERSE = 155;
    static final int FN_ARRAY_JOIN = 156, FN_ARRAY_FOR_EACH = 157, FN_ARRAY_FILTER = 158;
    static final int FN_ARRAY_FOLD_LEFT = 159;
    static final int FN_ARRAY_FOLD_RIGHT = 160, FN_ARRAY_FOR_EACH_PAIR = 161, FN_ARRAY_SORT = 162;
    static final int FN_ARRAY_FLATTEN = 163;
    // Regular expressions, xp3_eval_regex_function.
    static final int FN_MATCHES = 164, FN_REPLACE = 165, FN_TOKENIZE = 166, FN_ANALYZE_STRING = 167;
    // Formatting, xp3_eval_format_function.
    static final int FN_FORMAT_INTEGER = 168, FN_FORMAT_NUMBER = 169, FN_FORMAT_DATE = 170, FN_FORMAT_TIME = 171;
    static final int FN_FORMAT_DATETIME = 172;
    // Json and serialization, xp3_eval_json_function.
    static final int FN_PARSE_JSON = 173, FN_JSON_DOC = 174, FN_JSON_TO_XML = 175, FN_XML_TO_JSON = 176;
    static final int FN_SERIALIZE = 177;
    // Documents and the environment, xp3_eval_doc_function.
    static final int FN_DOC = 178, FN_DOC_AVAILABLE = 179, FN_DOCUMENT_URI = 180, FN_BASE_URI = 181;
    static final int FN_STATIC_BASE_URI = 182;
    static final int FN_RESOLVE_URI = 183, FN_PARSE_XML = 184, FN_PARSE_XML_FRAGMENT = 185;
    static final int FN_UNPARSED_TEXT = 186;
    static final int FN_UNPARSED_TEXT_LINES = 187, FN_UNPARSED_TEXT_AVAILABLE = 188, FN_TRANSFORM = 189;
    static final int FN_COLLECTION = 190, FN_URI_COLLECTION = 191;
    static final int FN_ENVIRONMENT_VARIABLE = 192, FN_AVAILABLE_ENVIRONMENT_VARIABLES = 193;
    static final int FN_DEFAULT_LANGUAGE = 194;
    static final int FN_RANDOM_NUMBER_GENERATOR = 195;

    // Xp3SeqTypeKind, the same numbers as in C.
    static final int ST_ITEM = 0; // item()
    static final int ST_ATOMIC = 1; // An atomic type, or xs:anyAtomicType or xs:numeric.
    static final int ST_NODE = 2; // A kind test, held in a step.
    static final int ST_EMPTY = 3; // empty-sequence()
    static final int ST_FUNCTION = 4; // function(*) or function(...) as T
    static final int ST_MAP = 5; // map(*) or map(K, V)
    static final int ST_ARRAY = 6; // array(*) or array(T)

    // Xp3FunctionInfo: the name, the arities (a digit is an allowed number of arguments, a digit followed
    // by + that number or more) and the function.
    private static final class FunctionInfo
    {
        final String name;
        final String arities;
        final int fn;

        FunctionInfo(String name, String arities, int fn)
        {
            this.name = name;
            this.arities = arities;
            this.fn = fn;
        }
    }

    private static FunctionInfo f(String name, String arities, int fn)
    {
        return new FunctionInfo(name, arities, fn);
    }

    // xp3_fn_functions
    private static final FunctionInfo[] FN_FUNCTIONS =
    {
        f("abs", "1", FN_ABS),
        f("adjust-date-to-timezone", "12", FN_ADJUST_DATE_TO_TIMEZONE),
        f("adjust-dateTime-to-timezone", "12", FN_ADJUST_DATETIME_TO_TIMEZONE),
        f("adjust-time-to-timezone", "12", FN_ADJUST_TIME_TO_TIMEZONE),
        f("analyze-string", "23", FN_ANALYZE_STRING),
        f("apply", "2", FN_APPLY),
        f("available-environment-variables", "0", FN_AVAILABLE_ENVIRONMENT_VARIABLES),
        f("avg", "1", FN_AVG),
        f("base-uri", "01", FN_BASE_URI),
        f("boolean", "1", FN_BOOLEAN),
        f("ceiling", "1", FN_CEILING),
        f("codepoint-equal", "2", FN_CODEPOINT_EQUAL),
        f("codepoints-to-string", "1", FN_CODEPOINTS_TO_STRING),
        f("collation-key", "12", FN_COLLATION_KEY),
        f("collection", "01", FN_COLLECTION),
        f("compare", "23", FN_COMPARE),
        f("concat", "2+", FN_CONCAT),
        f("contains", "23", FN_CONTAINS),
        f("contains-token", "23", FN_CONTAINS_TOKEN),
        f("count", "1", FN_COUNT),
        f("current-date", "0", FN_CURRENT_DATE),
        f("current-dateTime", "0", FN_CURRENT_DATETIME),
        f("current-time", "0", FN_CURRENT_TIME),
        f("data", "01", FN_DATA),
        f("dateTime", "2", FN_DATETIME),
        f("day-from-date", "1", FN_DAY_FROM_DATE),
        f("day-from-dateTime", "1", FN_DAY_FROM_DATETIME),
        f("days-from-duration", "1", FN_DAYS_FROM_DURATION),
        f("deep-equal", "23", FN_DEEP_EQUAL),
        f("default-collation", "0", FN_DEFAULT_COLLATION),
        f("default-language", "0", FN_DEFAULT_LANGUAGE),
        f("distinct-values", "12", FN_DISTINCT_VALUES),
        f("doc", "1", FN_DOC),
        f("doc-available", "1", FN_DOC_AVAILABLE),
        f("document-uri", "01", FN_DOCUMENT_URI),
        f("element-with-id", "12", FN_ELEMENT_WITH_ID),
        f("empty", "1", FN_EMPTY),
        f("encode-for-uri", "1", FN_ENCODE_FOR_URI),
        f("ends-with", "23", FN_ENDS_WITH),
        f("environment-variable", "1", FN_ENVIRONMENT_VARIABLE),
        f("error", "0123", FN_ERROR),
        f("escape-html-uri", "1", FN_ESCAPE_HTML_URI),
        f("exactly-one", "1", FN_EXACTLY_ONE),
        f("exists", "1", FN_EXISTS),
        f("false", "0", FN_FALSE),
        f("filter", "2", FN_FILTER),
        f("floor", "1", FN_FLOOR),
        f("fold-left", "3", FN_FOLD_LEFT),
        f("fold-right", "3", FN_FOLD_RIGHT),
        f("for-each", "2", FN_FOR_EACH),
        f("for-each-pair", "3", FN_FOR_EACH_PAIR),
        f("format-date", "25", FN_FORMAT_DATE),
        f("format-dateTime", "25", FN_FORMAT_DATETIME),
        f("format-integer", "23", FN_FORMAT_INTEGER),
        f("format-number", "23", FN_FORMAT_NUMBER),
        f("format-time", "25", FN_FORMAT_TIME),
        f("function-arity", "1", FN_FUNCTION_ARITY),
        f("function-lookup", "2", FN_FUNCTION_LOOKUP),
        f("function-name", "1", FN_FUNCTION_NAME),
        f("generate-id", "01", FN_GENERATE_ID),
        f("has-children", "01", FN_HAS_CHILDREN),
        f("head", "1", FN_HEAD),
        f("hours-from-dateTime", "1", FN_HOURS_FROM_DATETIME),
        f("hours-from-duration", "1", FN_HOURS_FROM_DURATION),
        f("hours-from-time", "1", FN_HOURS_FROM_TIME),
        f("id", "12", FN_ID),
        f("idref", "12", FN_IDREF),
        f("implicit-timezone", "0", FN_IMPLICIT_TIMEZONE),
        f("in-scope-prefixes", "1", FN_IN_SCOPE_PREFIXES),
        f("index-of", "23", FN_INDEX_OF),
        f("innermost", "1", FN_INNERMOST),
        f("insert-before", "3", FN_INSERT_BEFORE),
        f("iri-to-uri", "1", FN_IRI_TO_URI),
        f("json-doc", "12", FN_JSON_DOC),
        f("json-to-xml", "12", FN_JSON_TO_XML),
        f("lang", "12", FN_LANG),
        f("last", "0", FN_LAST),
        f("load-xquery-module", "12", FN_NONE),
        f("local-name", "01", FN_LOCAL_NAME),
        f("local-name-from-QName", "1", FN_LOCAL_NAME_FROM_QNAME),
        f("lower-case", "1", FN_LOWER_CASE),
        f("matches", "23", FN_MATCHES),
        f("max", "12", FN_MAX),
        f("min", "12", FN_MIN),
        f("minutes-from-dateTime", "1", FN_MINUTES_FROM_DATETIME),
        f("minutes-from-duration", "1", FN_MINUTES_FROM_DURATION),
        f("minutes-from-time", "1", FN_MINUTES_FROM_TIME),
        f("month-from-date", "1", FN_MONTH_FROM_DATE),
        f("month-from-dateTime", "1", FN_MONTH_FROM_DATETIME),
        f("months-from-duration", "1", FN_MONTHS_FROM_DURATION),
        f("name", "01", FN_NAME),
        f("namespace-uri", "01", FN_NAMESPACE_URI),
        f("namespace-uri-for-prefix", "2", FN_NAMESPACE_URI_FOR_PREFIX),
        f("namespace-uri-from-QName", "1", FN_NAMESPACE_URI_FROM_QNAME),
        f("nilled", "01", FN_NILLED),
        f("node-name", "01", FN_NODE_NAME),
        f("normalize-space", "01", FN_NORMALIZE_SPACE),
        f("normalize-unicode", "12", FN_NORMALIZE_UNICODE),
        f("not", "1", FN_NOT),
        f("number", "01", FN_NUMBER),
        f("one-or-more", "1", FN_ONE_OR_MORE),
        f("outermost", "1", FN_OUTERMOST),
        f("parse-ietf-date", "1", FN_PARSE_IETF_DATE),
        f("parse-json", "12", FN_PARSE_JSON),
        f("parse-xml", "1", FN_PARSE_XML),
        f("parse-xml-fragment", "1", FN_PARSE_XML_FRAGMENT),
        f("path", "01", FN_PATH),
        f("position", "0", FN_POSITION),
        f("prefix-from-QName", "1", FN_PREFIX_FROM_QNAME),
        f("QName", "2", FN_QNAME),
        f("random-number-generator", "01", FN_RANDOM_NUMBER_GENERATOR),
        f("remove", "2", FN_REMOVE),
        f("replace", "34", FN_REPLACE),
        f("resolve-QName", "2", FN_RESOLVE_QNAME),
        f("resolve-uri", "12", FN_RESOLVE_URI),
        f("reverse", "1", FN_REVERSE),
        f("root", "01", FN_ROOT),
        f("round", "12", FN_ROUND),
        f("round-half-to-even", "12", FN_ROUND_HALF_TO_EVEN),
        f("seconds-from-dateTime", "1", FN_SECONDS_FROM_DATETIME),
        f("seconds-from-duration", "1", FN_SECONDS_FROM_DURATION),
        f("seconds-from-time", "1", FN_SECONDS_FROM_TIME),
        f("serialize", "12", FN_SERIALIZE),
        f("sort", "123", FN_SORT),
        f("starts-with", "23", FN_STARTS_WITH),
        f("static-base-uri", "0", FN_STATIC_BASE_URI),
        f("string", "01", FN_STRING),
        f("string-join", "12", FN_STRING_JOIN),
        f("string-length", "01", FN_STRING_LENGTH),
        f("string-to-codepoints", "1", FN_STRING_TO_CODEPOINTS),
        f("subsequence", "23", FN_SUBSEQUENCE),
        f("substring", "23", FN_SUBSTRING),
        f("substring-after", "23", FN_SUBSTRING_AFTER),
        f("substring-before", "23", FN_SUBSTRING_BEFORE),
        f("sum", "12", FN_SUM),
        f("tail", "1", FN_TAIL),
        f("timezone-from-date", "1", FN_TIMEZONE_FROM_DATE),
        f("timezone-from-dateTime", "1", FN_TIMEZONE_FROM_DATETIME),
        f("timezone-from-time", "1", FN_TIMEZONE_FROM_TIME),
        f("tokenize", "123", FN_TOKENIZE),
        f("trace", "12", FN_TRACE),
        f("transform", "1", FN_TRANSFORM),
        f("translate", "3", FN_TRANSLATE),
        f("true", "0", FN_TRUE),
        f("unordered", "1", FN_UNORDERED),
        f("unparsed-text", "12", FN_UNPARSED_TEXT),
        f("unparsed-text-available", "12", FN_UNPARSED_TEXT_AVAILABLE),
        f("unparsed-text-lines", "12", FN_UNPARSED_TEXT_LINES),
        f("upper-case", "1", FN_UPPER_CASE),
        f("uri-collection", "01", FN_URI_COLLECTION),
        f("xml-to-json", "12", FN_XML_TO_JSON),
        f("year-from-date", "1", FN_YEAR_FROM_DATE),
        f("year-from-dateTime", "1", FN_YEAR_FROM_DATETIME),
        f("years-from-duration", "1", FN_YEARS_FROM_DURATION),
        f("zero-or-one", "1", FN_ZERO_OR_ONE),
    };

    // xp3_math_functions
    private static final FunctionInfo[] MATH_FUNCTIONS =
    {
        f("acos", "1", FN_MATH_ACOS),
        f("asin", "1", FN_MATH_ASIN),
        f("atan", "1", FN_MATH_ATAN),
        f("atan2", "2", FN_MATH_ATAN2),
        f("cos", "1", FN_MATH_COS),
        f("exp", "1", FN_MATH_EXP),
        f("exp10", "1", FN_MATH_EXP10),
        f("log", "1", FN_MATH_LOG),
        f("log10", "1", FN_MATH_LOG10),
        f("pi", "0", FN_MATH_PI),
        f("pow", "2", FN_MATH_POW),
        f("sin", "1", FN_MATH_SIN),
        f("sqrt", "1", FN_MATH_SQRT),
        f("tan", "1", FN_MATH_TAN),
    };

    // xp3_map_functions
    private static final FunctionInfo[] MAP_FUNCTIONS =
    {
        f("contains", "2", FN_MAP_CONTAINS),
        f("entry", "2", FN_MAP_ENTRY),
        f("find", "2", FN_MAP_FIND),
        f("for-each", "2", FN_MAP_FOR_EACH),
        f("get", "2", FN_MAP_GET),
        f("keys", "1", FN_MAP_KEYS),
        f("merge", "12", FN_MAP_MERGE),
        f("put", "3", FN_MAP_PUT),
        f("remove", "2", FN_MAP_REMOVE),
        f("size", "1", FN_MAP_SIZE),
    };

    // xp3_array_functions
    private static final FunctionInfo[] ARRAY_FUNCTIONS =
    {
        f("append", "2", FN_ARRAY_APPEND),
        f("filter", "2", FN_ARRAY_FILTER),
        f("flatten", "1", FN_ARRAY_FLATTEN),
        f("fold-left", "3", FN_ARRAY_FOLD_LEFT),
        f("fold-right", "3", FN_ARRAY_FOLD_RIGHT),
        f("for-each", "2", FN_ARRAY_FOR_EACH),
        f("for-each-pair", "3", FN_ARRAY_FOR_EACH_PAIR),
        f("get", "2", FN_ARRAY_GET),
        f("head", "1", FN_ARRAY_HEAD),
        f("insert-before", "3", FN_ARRAY_INSERT_BEFORE),
        f("join", "1", FN_ARRAY_JOIN),
        f("put", "3", FN_ARRAY_PUT),
        f("remove", "2", FN_ARRAY_REMOVE),
        f("reverse", "1", FN_ARRAY_REVERSE),
        f("size", "1", FN_ARRAY_SIZE),
        f("sort", "123", FN_ARRAY_SORT),
        f("subarray", "23", FN_ARRAY_SUBARRAY),
        f("tail", "1", FN_ARRAY_TAIL),
    };

    // The deepest nesting of the syntax tree and of the evaluation.
    static final int MAX_DEPTH = 1000;
    // The largest arity of a function reference, eg concat#1000000.
    static final int MAX_ARITY = 1000000;
    // The most items of a range.
    static final long MAX_RANGE = 10000000;

    static final String FN_NS = "http://www.w3.org/2005/xpath-functions";
    static final String ERR_NS = "http://www.w3.org/2005/xqt-errors";
    static final String MATH_NS = "http://www.w3.org/2005/xpath-functions/math";
    static final String MAP_NS = "http://www.w3.org/2005/xpath-functions/map";
    static final String ARRAY_NS = "http://www.w3.org/2005/xpath-functions/array";
    static final String XS_NS = "http://www.w3.org/2001/XMLSchema";

    // The settings ///////////////////////////////////////////////////////////////////////////

    /** An external variable (Xp3Variable): its value is the node when it is not null, else the
        value of the expression select, which sees no other variables and has no context item. */
    public static final class Variable
    {
        public String uri;     // null for no namespace.
        public String local;
        public String select;
        public XmlNode node;
    }

    /** A decimal format of the static context (Xp3NamedDecimalFormat), local null for the unnamed one. */
    public static final class NamedDecimalFormat
    {
        public String uri;
        public String local;
        public DecimalFormat format = new DecimalFormat();
    }

    /** A resource (Xp3Resource): the URI uri is read from the local file. */
    public static final class Resource
    {
        public String uri;
        public String file;
    }

    /** A document (Xp3Document) that fn:doc returns for the URI uri. */
    public static final class Document
    {
        public String uri;
        public XmlNode document;
        // The whitespace rules of the host that it was read with, null for none.
        Object space;
    }

    /** A collection (Xp3Collection), the uri is "" for the default collection. */
    public static final class Collection
    {
        public String uri;
        final List<Resource> items = new ArrayList<>();
    }

    /** What an expression is compiled and evaluated with (Xp3Settings). */
    public static final class Settings
    {
        /** Prefix and uri pairs that may be used in addition to the predeclared ones. */
        public String[][] namespaces = new String[0][];
        final List<Variable> variables = new ArrayList<>();
        /** The decimal formats, a compiled expression keeps the list. */
        public List<NamedDecimalFormat> decimalFormats = new ArrayList<>();
        final List<Resource> resources = new ArrayList<>();
        final List<Document> documents = new ArrayList<>();
        final List<Collection> collections = new ArrayList<>();
        /** The static base URI, an absolute URI, or null for none. */
        public String baseUri;
        /** The default collation, an absolute collation URI (or an alias), null for the codepoint collation. */
        public String defaultCollation;
        /** Pairs of a collation URI of the host and the collation URI that it means. */
        public String[][] collationAliases = new String[0][];
        /** The default element/type namespace, null or "" for no namespace. */
        public String defaultElementNamespace;
        /** Only the prefix xml is predeclared, as in a stylesheet. */
        public boolean noPredeclared;
        /** The variables and functions of the host, null for none. */
        public Names names;
        /** The current time in milliseconds since 1970, null for the clock. */
        public Long now;
        /** The seed of fn:random-number-generator() without a seed, null for a new one in every evaluation. */
        public Long randomSeed;
        /** fn:transform, null when it is not available (FOXT0004). */
        public Transform transform;
        /** The files and environment variables that can be read, null for all. */
        public FilePermissions permissions;

        /** The URI is read from the local file. */
        public void addResource(String uri, String file)
        {
            resources.add(resource(uri, file));
        }

        /** Add an empty collection, uri is "" for the default one. */
        public void addCollection(String uri)
        {
            Collection c = new Collection();
            c.uri = uri;
            collections.add(c);
        }

        /** Add a resource to the collection that was added last. */
        public void addCollectionItem(String uri, String file)
        {
            collections.get(collections.size() - 1).items.add(resource(uri, file));
        }

        private static Resource resource(String uri, String file)
        {
            Resource r = new Resource();
            r.uri = uri;
            r.file = file;
            return r;
        }

        /** A copy that can be changed. The list of the decimal formats is shared. */
        public Settings copy()
        {
            Settings s = new Settings();
            s.namespaces = namespaces;
            s.variables.addAll(variables);
            s.decimalFormats = decimalFormats;
            s.resources.addAll(resources);
            s.documents.addAll(documents);
            s.collections.addAll(collections);
            s.baseUri = baseUri;
            s.defaultCollation = defaultCollation;
            s.collationAliases = collationAliases;
            s.defaultElementNamespace = defaultElementNamespace;
            s.noPredeclared = noPredeclared;
            s.names = names;
            s.now = now;
            s.randomSeed = randomSeed;
            s.transform = transform;
            s.permissions = permissions;
            return s;
        }
    }

    /** The function fn:transform of the settings. */
    public interface Transform
    {
        /** Run the transformation of the options (one map) and return the map of its results, made in
            c. The static base URI is that of the call. */
        Seq transform(Ctx c, Seq options, String baseUri);
    }

    /** A function of the host (Xp3HostFunction). The arguments and the result are converted to the
        types with the function conversion rules, a value that does not match is the error XPTY0004. */
    public static final class HostFunction
    {
        /** The id that the host gets when it is called. */
        public int id;
        /** The types of the parameters (compileType), null is item()*, for all of them or for one. */
        public Expr[] paramTypes;
        /** The type of the result, null for item()*. */
        public Expr resultType;
    }

    /** The variables and functions that the host adds to the static context (Xp3Names). */
    public interface Names
    {
        /** The id of the variable, uri is null for no namespace, -1 when there is none. */
        int findVariable(String uri, String local);

        /** The function, or null. It is called for the functions that are not built in. */
        HostFunction findFunction(String uri, String local, int arity);
    }

    /** The values of the variables and the calls of the functions of Names (Xp3Host). A callback may
        run other expressions in the same context. When it throws an XPath31Error the evaluation
        fails with that error. */
    public interface Host
    {
        /** The value of the variable with the id of Names.findVariable. */
        Seq variable(int id);

        /** Call the function with the id, item is null in a context without a context item. */
        Seq call(int id, Seq[] args, Focus context);

        /** A document was read by fn:doc, the host may change it, eg strip its whitespace with the
            rules space. */
        default void loaded(XmlNode document, Object space)
        {
        }

        /** The whitespace rules (of the package) that fn:doc reads a document with now. A document is
            read once for each rules, null when there are no rules. */
        default Object space()
        {
            return null;
        }

        /** Whether the host reads the documents of fn:doc and fn:collection, in place of the files. */
        default boolean loads()
        {
            return false;
        }

        /** Read the document of the absolute uri, null when it cannot be read. */
        default XmlDocument load(String uri)
        {
            return null;
        }
    }

    // Maps, arrays and functions as values /////////////////////////////////////////////////

    // A map is never changed once it is built: map:put makes a new map that shares most of its
    // memory with the old one. The entries are in a trie over the hashes of their keys, with
    // MAP_BITS bits of the hash for every level. The path to a changed entry is copied, the
    // other nodes are shared.
    //
    // The order of the entries is that of their numbers. They are listed in order (mapEntries)
    // the first time that somebody needs it, and the list is kept in the map.
    static final int MAP_BITS = 4;
    // The keys of the nodes at this level have the same hash, their entries are just a list.
    static final int MAP_LEVELS = 64 / MAP_BITS;

    /** An entry of a map (Xp3MapEntry). */
    static final class MapEntry
    {
        Item key;
        Seq value;
        long hash;
        long number;
    }

    /** A node of the trie (Xp3MapNode). */
    private static final class MapNode
    {
        int used;                     // A bit for every value of the hash bits that has a slot, the slots are in this order.
        Object[] slots = NO_SLOTS;    // Each is a MapNode or a MapEntry.
        XMap owner;                   // The map that is building the node and can change it.
    }

    private static final Object[] NO_SLOTS = new Object[0];

    // Several types.
    static final int MIXED = -1;

    /** A map (Xp3Map). */
    static final class XMap
    {
        private MapNode root;         // null for the empty map.
        int n;
        private long nextNumber;      // The number of the next new entry.
        private MapEntry[] order;     // The entries in order, null until it is needed.
        // What is true for all entries, so that a test of the type does not have to look at them:
        // the type of the keys and of the items in the values, MIXED when there are several,
        // and the limits of the number of items in a value. They are not updated when an entry is
        // removed or replaced, so a map can be of a type also when they say that it is not.
        int keyType, valueType;
        int minItems, maxItems;
    }

    // Xp3FnKind
    static final int FI_BUILTIN = 0;      // A function of F&O, def is the call.
    static final int FI_CONSTRUCTOR = 1;  // xs:T#1, def is the cast.
    static final int FI_INLINE = 2;       // def is the inline function expression.
    static final int FI_PARTIAL = 3;      // base with some of its arguments.
    static final int FI_RANDOM = 4;       // next (arity 0) or permute (arity 1) of fn:random-number-generator.
    static final int FI_HOST = 5;         // A function of the host, def is the call.

    /** A function item (Xp3Fn). */
    static final class Fn
    {
        int kind;
        int arity;
        Ast def;
        String uri, prefix, local;    // local is null for an anonymous function.
        Seq[] closure;                // The captured variables of an inline function.
        Focus focus;                  // The focus of the reference to a built-in function.
        Item base;                    // The function of a partial application, with its arguments,
        Seq[] args;                   // null for those that the new function takes.
        Static st;                    // The static context where the item was made,
        Host host;                    // and its host.
        long randomState;             // FI_RANDOM: the state of the generator.
    }

    // The syntax tree //////////////////////////////////////////////////////////////////////////

    /** A sequence type (Xp3SeqType). */
    static final class SeqType
    {
        int kind;            // ST_ITEM...
        int atomic;          // The type of ST_ATOMIC, the key type of a typed map test.
        Ast test;            // The step of ST_NODE, on the self axis.
        char occurrence;     // 0 for exactly one, or ? * +.
        // Function, map and array tests: any is function(*), map(*) or array(*). A typed
        // function test has params and the result type ret, a typed map test the value type
        // ret, a typed array test the member type ret.
        boolean any;
        final List<SeqType> params = new ArrayList<>();
        SeqType ret;
    }

    /** A node of the syntax tree (Xp3Ast). */
    static final class Ast
    {
        int kind;             // XA_SEQUENCE...
        int op;               // OP_ADD..., the axis of a step or the function of a call.
        final List<Ast> kids = new ArrayList<>(2);
        String str;           // A string literal, the source of a number, what is not implemented.
        Dec dec;              // An integer or decimal literal.
        double d;
        int test;             // TEST_NAME...
        boolean wildcardUri;    // *:local
        boolean wildcardLocal;  // prefix:* or Q{uri}*
        String uri;           // The namespace of a name test, null for no namespace.
        String local;
        boolean never;        // A kind test with a type name that no node of an untyped tree has.
        Ast elementTest;      // The element test of document-node(element(...)).
        int type;             // The type of a cast.
        boolean optional;     // A cast that accepts the empty sequence.
        boolean list;         // A cast to the list type local, type is its item type.
        SeqType seqtype;      // The sequence type of instance of and treat as.
        int slot;             // The variable of XA_VAR, XA_FOR, XA_LET, XA_SOME and XA_EVERY.
        boolean captured;     // XA_VAR: slot is in the closure of the inline function.
        Ast call;             // XA_FUNCTION_REF: the call or cast to copy.
        HostFunction host;    // XA_HOST_CALL
        boolean dynamic;      // XA_HOST_CALL: a call through a function item.
        int arity;            // XA_FUNCTION_REF
        String prefix;        // The prefix of the library of a call, for messages.
        // XA_INLINE: the parameter types (null for item()*), the slots of the frame, and the
        // variables of enclosing frames it uses, as expressions in the enclosing frame.
        List<SeqType> paramTypes;
        int numSlots;
        List<Ast> captures;
        List<VarName> captureNames;
        // For patterns: the expression was in parentheses, a step was written without its axis,
        // a kind test has a type name, and no predicate can depend on the position.
        boolean inParentheses, abbreviated, hasTypeName, anyPosition;
        Seq value;            // XA_VALUE

        Ast(int kind)
        {
            this.kind = kind;
        }

        /** A copy of a call or a cast without its arguments. */
        Ast copyCall()
        {
            Ast a = new Ast(kind);
            a.op = op;
            a.uri = uri;
            a.local = local;
            a.prefix = prefix;
            a.type = type;
            a.optional = optional;
            a.list = list;
            a.host = host;
            return a;
        }
    }

    /** The name of a variable (Xp3VarName), uri is null for no namespace. */
    static final class VarName
    {
        final String uri;
        final String local;

        VarName(String uri, String local)
        {
            this.uri = uri;
            this.local = local;
        }

        boolean is(String uri, String local)
        {
            return sameUri(this.uri, uri) && this.local.equals(local);
        }
    }

    /** A compiled expression, or a compiled sequence type (Xp3Expr), then type is set and there is no ast. */
    public static final class Expr
    {
        Static st;
        Ast ast;
        int numSlots;   // The variables of the expression itself.
        SeqType type;
    }

    /** A function body while it is built (Xp3BuildFrame): its variables start at base in the scope. */
    private static final class BuildFrame
    {
        final int base;
        final Ast fn;

        BuildFrame(int base, Ast fn)
        {
            this.base = base;
            this.fn = fn;
        }
    }

    /** The building of a syntax tree and the evaluation (Xp3Ctx). The host keeps it for as long as
        the values live, eg a whole transform. XPath31Host.enter sets the fields of one evaluation. */
    public static final class Ctx
    {
        Static st;
        int depth;
        // The variables in scope while building, the slot of a variable is its index. The
        // scopes nest like a stack, so a slot is free again when its scope ends.
        final List<VarName> scope = new ArrayList<>();
        int numSlots;   // The most variables in scope at the same time.
        // The inline functions being built, innermost last.
        final List<BuildFrame> frames = new ArrayList<>();
        // The values of the slots, and of the captured variables of the inline function, while
        // evaluating. The values are never changed after they are made, so they can be shared.
        Seq[] vars;
        Seq[] closure;
        // The values of the variables and the functions of the host, null for none.
        Host host;
        boolean dynamicCall;   // See XPath31Host.dynamicCall.
        // The collation of the comparisons of strings, null for the codepoint collation.
        XPath31Collation collation;
        // The implicit timezone in minutes east of UTC, and the current dateTime.
        int implicitTz;
        final DateTime now = new DateTime();
        int numTrees;   // See numberTree.
        // The compiled regular expressions, by the flags, a newline and the pattern.
        final Map<String, XPath31Regex> regexes = new HashMap<>();
        // The document that holds the nodes made by the evaluation (fn:analyze-string).
        XmlDocument constructed;
        // The resources, documents and collections of the settings.
        Settings settings = new Settings();
        // The documents that fn:doc and fn:collection have read.
        final List<Document> loaded = new ArrayList<>();
        // The documents of fn:parse-xml and fn:json-to-xml, with their base URI.
        final Map<XmlNode, String> parsed = new IdentityHashMap<>();
        // The document of the context node, fn:doc of its URI returns it.
        XmlNode contextDoc;
        Long randomSeed;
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

    /** The longest prefix of s that has at most max bytes in UTF-8, as C cuts a message:
        a character that does not fit is dropped (xp3_copy_message). */
    public static String cutBytes(String s, int max)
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

    static Item qnameItem(int type, QName q)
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
        Seq s = new Seq(new ArrayList<>(1));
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

    /** Only these nodes are visible to XPath: no dtd, declarations or entity references. */
    // xp3_is_xdm_node
    static boolean isXdmNode(XmlNode n)
    {
        switch (XmlDomApi.nodeKind(n))
        {
            case XmlDomApi.DOCUMENT:
            case XmlDomApi.ELEMENT:
            case XmlDomApi.ATTRIBUTE:
            case XmlDomApi.TEXT:
            case XmlDomApi.CDATA:
            case XmlDomApi.COMMENT:
            case XmlDomApi.PI:
            case XmlDomApi.NAMESPACE:
                return true;
            default:
                return false;
        }
    }

    // xp3_has_children
    static boolean hasChildren(XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        return k == XmlDomApi.DOCUMENT || k == XmlDomApi.ELEMENT;
    }

    // xp3_first_child
    static XmlNode firstChild(XmlNode n)
    {
        if (!hasChildren(n)) return null;
        XmlNode c = XmlDomApi.nodeFirstChild(n);
        while (c != null && !isXdmNode(c)) c = XmlDomApi.nodeNext(c);
        return c;
    }

    // xp3_is_attr_or_ns
    static boolean isAttrOrNs(XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        return k == XmlDomApi.ATTRIBUTE || k == XmlDomApi.NAMESPACE;
    }

    // xp3_next_sibling
    static XmlNode nextSibling(XmlNode n)
    {
        if (isAttrOrNs(n) || XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT) return null;
        XmlNode s = XmlDomApi.nodeNext(n);
        while (s != null && !isXdmNode(s)) s = XmlDomApi.nodeNext(s);
        return s;
    }

    // xp3_prev_sibling
    static XmlNode prevSibling(XmlNode n)
    {
        if (isAttrOrNs(n) || XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT) return null;
        XmlNode s = XmlDomApi.nodePrev(n);
        while (s != null && !isXdmNode(s)) s = XmlDomApi.nodePrev(s);
        return s;
    }

    // xp3_parent
    static XmlNode parent(XmlNode n)
    {
        if (XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT) return null;
        return XmlDomApi.nodeParent(n);
    }

    /** The next node of the subtree of top in document order, without attributes. */
    // xp3_next_in_subtree
    static XmlNode nextInSubtree(XmlNode top, XmlNode cur)
    {
        XmlNode ch = firstChild(cur);
        if (ch != null) return ch;
        while (cur != null && cur != top)
        {
            XmlNode s = nextSibling(cur);
            if (s != null) return s;
            cur = parent(cur);
        }
        return null;
    }

    // xp3_root
    static XmlNode root(XmlNode n)
    {
        for (XmlNode p = parent(n); p != null; p = parent(n)) n = p;
        return n;
    }

    // The trees that an evaluation makes or reads are numbered in this order, as a negative line
    // of the root node. The number orders nodes of different trees and is a part of fn:generate-id.

    // xp3_number_tree
    static void numberTree(Ctx c, XmlNode root)
    {
        XmlDomApi.nodeSetLine(root, -(++c.numTrees));
    }

    // xp3_compare_order
    static int compareOrder(XmlNode a, XmlNode b)
    {
        if (a != b && XmlDomApi.nodeParent(a) != XmlDomApi.nodeParent(b))
        {
            int ra = Math.min(XmlDomApi.nodeLine(root(a)), 0), rb = Math.min(XmlDomApi.nodeLine(root(b)), 0);
            if (ra != rb) return ra > rb ? -1 : 1;
        }
        else if (a != b && XmlDomApi.nodeParent(a) == null)
        {
            int ra = XmlDomApi.nodeLine(a), rb = XmlDomApi.nodeLine(b);
            if (ra < 0 && rb < 0 && ra != rb) return ra > rb ? -1 : 1;
        }
        return XmlDomApi.nodeCompareOrder(a, b);
    }

    /** Sort the nodes into document order and remove duplicates. */
    // xp3_sort_nodes
    static void sortNodes(Seq s)
    {
        List<Item> it = s.it;
        if (it.size() < 2) return;
        boolean sorted = true;
        for (int i = 1; i < it.size() && sorted; i++)
        {
            if (compareOrder(it.get(i - 1).n, it.get(i).n) >= 0) sorted = false;
        }
        if (sorted) return;
        it.sort((x, y) -> compareOrder(x.n, y.n));
        int j = 1;
        for (int i = 1; i < it.size(); i++)
        {
            if (it.get(i).n != it.get(j - 1).n) it.set(j++, it.get(i));
        }
        it.subList(j, it.size()).clear();
    }

    // xp3_atomize_node
    static Item atomizeNode(XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        // The typed value of a comment, processing instruction or namespace node is a string.
        boolean string = k == XmlDomApi.COMMENT || k == XmlDomApi.PI || k == XmlDomApi.NAMESPACE;
        return stringItem(string ? STRING : UNTYPED, stringValue(n));
    }

    // xp3_atomize_into
    private static void atomizeInto(Seq r, Item it)
    {
        if (it.t == NODE) r.it.add(atomizeNode(it.n));
        else if (it.t == ARRAY)
        {
            // An array atomizes to the atomized members.
            for (Seq m : it.members()) for (Item k : m.it) atomizeInto(r, k);
        }
        else if (isFunctionItem(it.t)) throw raise("FOTY0013", functionItemKind(it.t) + " cannot be atomized");
        else r.it.add(it);
    }

    // xp3_atomize
    static Seq atomize(Seq s)
    {
        boolean atomic = true;
        for (Item it : s.it) if (!isAtomic(it.t)) atomic = false;
        if (atomic) return s;
        Seq r = new Seq();
        for (Item it : s.it) atomizeInto(r, it);
        return r;
    }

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

    // Building the syntax tree ////////////////////////////////////////////////////////////

    // xp3_not_implemented
    static XPath31Error notImplemented(String what)
    {
        throw new XPath31Error("", what, true);
    }

    // xp3_elem_text
    private static String elemText(XmlNode n)
    {
        return stringValue(n);
    }

    // xp3_named
    private static boolean named(XmlNode n, String name)
    {
        return XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT && XmlDomApi.nodeName(n).equals(name);
    }

    // xp3_first_element
    private static XmlNode firstElement(XmlNode n)
    {
        for (XmlNode c = XmlDomApi.nodeFirstChild(n); c != null; c = XmlDomApi.nodeNext(c))
        {
            if (XmlDomApi.nodeKind(c) == XmlDomApi.ELEMENT) return c;
        }
        return null;
    }

    // xp3_next_element
    private static XmlNode nextElement(XmlNode n)
    {
        for (XmlNode c = XmlDomApi.nodeNext(n); c != null; c = XmlDomApi.nodeNext(c))
        {
            if (XmlDomApi.nodeKind(c) == XmlDomApi.ELEMENT) return c;
        }
        return null;
    }

    // xp3_num_elements
    private static int numElements(XmlNode n)
    {
        int k = 0;
        for (XmlNode c = firstElement(n); c != null; c = nextElement(c)) k++;
        return k;
    }

    // xp3_binary
    private static Ast binary(int kind, int op, Ast l, Ast r)
    {
        Ast a = new Ast(kind);
        a.op = op;
        a.kids.add(l);
        a.kids.add(r);
        return a;
    }

    // xp3_not_implemented_ast
    private static Ast notImplementedAst(String what)
    {
        Ast a = new Ast(XA_NOT_IMPLEMENTED);
        a.str = what;
        return a;
    }

    // xp3_lookup_prefix
    private static String lookupPrefix(Ctx c, String prefix)
    {
        String uri = findPrefix(c.st, prefix);
        if (uri == null) throw raise("XPST0081", "the prefix " + prefix + " is not declared");
        return uri;
    }

    /** Resolve a QName or URIQualifiedName element, an unprefixed name gets default_uri. */
    // xp3_resolve_name
    private static VarName resolveName(Ctx c, XmlNode n, String defaultUri)
    {
        String t = elemText(n);
        if (named(n, "URIQualifiedName"))
        {
            // Q{uri}local
            int end = t.indexOf('}');
            String u = t.substring(2, end);
            return new VarName(u.isEmpty() ? null : u, t.substring(end + 1));
        }
        int colon = t.indexOf(':');
        if (colon >= 0) return new VarName(lookupPrefix(c, t.substring(0, colon)), t.substring(colon + 1));
        return new VarName(defaultUri, t);
    }

    private static final Set<String> LEVELS = new HashSet<>(Arrays.asList(
        "XPath", "Expr", "OrExpr", "AndExpr", "ComparisonExpr", "StringConcatExpr", "RangeExpr",
        "AdditiveExpr", "MultiplicativeExpr", "UnionExpr", "IntersectExceptExpr",
        "InstanceofExpr", "TreatExpr", "CastableExpr", "CastExpr", "ArrowExpr", "UnaryExpr",
        "SimpleMapExpr", "PathExpr", "RelativePathExpr", "PostfixExpr"));

    // xp3_is_level
    private static boolean isLevel(XmlNode n)
    {
        return LEVELS.contains(XmlDomApi.nodeName(n));
    }

    /** Build the children of n, which are operands, into a left associative chain of kind. */
    // xp3_build_chain
    private static Ast buildChain(Ctx c, XmlNode n, int kind)
    {
        XmlNode e = firstElement(n);
        Ast left = build(c, e);
        for (e = nextElement(e); e != null; e = nextElement(e))
        {
            left = binary(kind, 0, left, build(c, e));
        }
        return left;
    }

    /** Build operand (op operand)* where op is an op element. */
    // xp3_build_ops
    private static Ast buildOps(Ctx c, XmlNode n)
    {
        XmlNode e = firstElement(n);
        Ast left = build(c, e);
        for (e = nextElement(e); e != null; e = nextElement(e))
        {
            String op = elemText(e);
            XmlNode r = nextElement(e);
            Ast right = build(c, r);
            switch (op)
            {
                case "+": left = binary(XA_ARITH, OP_ADD, left, right); break;
                case "-": left = binary(XA_ARITH, OP_SUB, left, right); break;
                case "*": left = binary(XA_ARITH, OP_MUL, left, right); break;
                case "div": left = binary(XA_ARITH, OP_DIV, left, right); break;
                case "idiv": left = binary(XA_ARITH, OP_IDIV, left, right); break;
                case "mod": left = binary(XA_ARITH, OP_MOD, left, right); break;
                case "intersect": left = binary(XA_INTERSECT, 0, left, right); break;
                default: left = binary(XA_EXCEPT, 0, left, right); break;
            }
            e = r;
        }
        return left;
    }

    // The results of lookupType that are not a type.
    static final int TYPE_UNKNOWN = -1;
    static final int TYPE_NOT_ATOMIC = -2;  // xs:anyType, xs:untyped, xs:anySimpleType.
    static final int TYPE_LIST = -3;        // xs:NMTOKENS, xs:IDREFS, xs:ENTITIES.

    /** The type with the expanded name, or one of the TYPE_ results. */
    // xp3_lookup_type
    static int lookupType(String uri, String local)
    {
        if (uri == null || !uri.equals(XS_NS)) return TYPE_UNKNOWN;
        for (int t = NODE + 1; t < NUM_TYPES; t++)
        {
            if (TYPES[t].name.equals(local)) return t;
        }
        if (local.equals("anyType") || local.equals("untyped") || local.equals("anySimpleType")) return TYPE_NOT_ATOMIC;
        if (local.equals("NMTOKENS") || local.equals("IDREFS") || local.equals("ENTITIES")) return TYPE_LIST;
        return TYPE_UNKNOWN;
    }

    /** The item type of the built-in list type xs:local (TYPE_LIST). */
    // xp3_list_item_type
    private static int listItemType(String local)
    {
        if (local.equals("NMTOKENS")) return NMTOKEN;
        if (local.equals("IDREFS")) return IDREF;
        return ENTITY;
    }

    // xp3_new_step
    private static Ast newStep(int axis, int test)
    {
        Ast a = new Ast(XA_STEP);
        a.op = axis;
        a.test = test;
        return a;
    }

    private static void setName(Ast a, VarName name)
    {
        a.uri = name.uri;
        a.local = name.local;
    }

    /** Fill in the test of a step from a NameTest or kind test element. */
    // xp3_build_node_test
    private static void buildNodeTest(Ctx c, Ast step, XmlNode t)
    {
        String name = XmlDomApi.nodeName(t);
        if (name.equals("NameTest"))
        {
            step.test = TEST_NAME;
            XmlNode q = firstElement(t);
            if (named(q, "Wildcard"))
            {
                XmlNode w = firstElement(q);
                if (w == null)
                {
                    step.wildcardUri = true;
                    step.wildcardLocal = true;
                }
                else if (named(w, "prefix"))
                {
                    step.uri = lookupPrefix(c, elemText(w));
                    step.wildcardLocal = true;
                }
                else if (named(w, "local"))
                {
                    step.wildcardUri = true;
                    step.local = elemText(w);
                }
                else
                {
                    String u = elemText(w);
                    step.uri = u.isEmpty() ? null : u;
                    step.wildcardLocal = true;
                }
                return;
            }
            // The default element namespace applies to the names of elements, not attributes.
            setName(step, resolveName(c, q, step.op == AXIS_ATTRIBUTE ? null : c.st.defaultElementNamespace));
            return;
        }
        if (name.equals("AnyKindTest")) { step.test = TEST_NODE; return; }
        if (name.equals("TextTest")) { step.test = TEST_TEXT; return; }
        if (name.equals("CommentTest")) { step.test = TEST_COMMENT; return; }
        if (name.equals("NamespaceNodeTest")) { step.test = TEST_NAMESPACE_NODE; return; }
        if (name.equals("PITest"))
        {
            step.test = TEST_PI;
            XmlNode a = firstElement(t);
            if (a != null) step.local = trim(elemText(a));
            return;
        }
        if (name.equals("ElementTest") || name.equals("AttributeTest"))
        {
            boolean element = name.equals("ElementTest");
            step.test = element ? TEST_ELEMENT : TEST_ATTRIBUTE;
            XmlNode a = firstElement(t);
            if (a == null || named(a, "Wildcard"))
            {
                step.wildcardUri = true;
                step.wildcardLocal = true;
            }
            else
            {
                setName(step, resolveName(c, a, element ? c.st.defaultElementNamespace : null));
            }
            XmlNode tn = a != null ? nextElement(a) : null;
            if (tn != null && named(tn, "TypeName"))
            {
                step.hasTypeName = true;
                // Without a schema an element is annotated xs:untyped and an attribute
                // xs:untypedAtomic: the test only matches a type they derive from.
                VarName type = resolveName(c, firstElement(tn), c.st.defaultElementNamespace);
                String local = type.local;
                boolean xs = XS_NS.equals(type.uri);
                boolean matches = xs && (local.equals("anyType") ||
                                         (element ? local.equals("untyped") :
                                          (local.equals("untypedAtomic") || local.equals("anySimpleType") ||
                                           local.equals("anyAtomicType"))));
                if (!matches)
                {
                    int known = lookupType(type.uri, local);
                    if (known == TYPE_UNKNOWN && !(xs && local.equals("untyped")))
                    {
                        throw raise("XPST0008", "the type " + local + " is not defined");
                    }
                    step.never = true;
                }
            }
            return;
        }
        if (name.equals("DocumentTest"))
        {
            step.test = TEST_DOCUMENT;
            XmlNode e = firstElement(t);
            if (e != null)
            {
                step.elementTest = newStep(AXIS_SELF, TEST_ELEMENT);
                buildNodeTest(c, step.elementTest, e);
                if (step.elementTest.kind == XA_NOT_IMPLEMENTED)
                {
                    step.kind = XA_NOT_IMPLEMENTED;
                    step.str = step.elementTest.str;
                }
            }
            return;
        }
        if (name.equals("SchemaElementTest") || name.equals("SchemaAttributeTest"))
        {
            throw raise("XPST0008", (name.equals("SchemaElementTest") ? "schema-element()" : "schema-attribute()") +
                        ": there are no schema declarations");
        }
        step.kind = XA_NOT_IMPLEMENTED;
        step.str = "this node test";
    }

    private static final List<String> AXES = Arrays.asList(
        "child", "descendant", "attribute", "self", "descendant-or-self", "following-sibling",
        "following", "parent", "ancestor", "preceding-sibling", "preceding", "ancestor-or-self");

    // xp3_build_axis_step
    private static Ast buildAxisStep(Ctx c, XmlNode n)
    {
        Ast step = newStep(AXIS_CHILD, TEST_NODE);
        XmlNode e = firstElement(n);
        if (named(e, "ForwardAxis") || named(e, "ReverseAxis"))
        {
            String axis = trim(elemText(e));
            if (axis.equals("namespace")) return notImplementedAst("the namespace axis");
            step.op = AXES.indexOf(axis);
            e = nextElement(e);
            buildNodeTest(c, step, e);
        }
        else if (named(e, "AbbrevReverseStep"))
        {
            step.op = AXIS_PARENT;
            step.test = TEST_NODE;
        }
        else
        {
            // AbbrevForwardStep: @ is the attribute axis, so is attribute(), the others child.
            step.abbreviated = true;
            XmlNode t = firstElement(e);
            if (named(t, "AbbrevAttribute"))
            {
                step.op = AXIS_ATTRIBUTE;
                t = nextElement(t);
            }
            else if (named(t, "AttributeTest"))
            {
                step.op = AXIS_ATTRIBUTE;
            }
            buildNodeTest(c, step, t);
        }
        // The predicates.
        for (e = nextElement(e); e != null; e = nextElement(e))
        {
            step.kids.add(build(c, firstElement(e)));
        }
        return step;
    }

    /** E1 op E2, where op is / or //. */
    // xp3_path
    private static Ast path(Ast left, String op, Ast right)
    {
        if (op.equals("//")) left = binary(XA_PATH, 0, left, newStep(AXIS_DESCENDANT_OR_SELF, TEST_NODE));
        return binary(XA_PATH, 0, left, right);
    }

    // xp3_build_relative_path
    private static Ast buildRelativePath(Ctx c, XmlNode n, Ast left, String op)
    {
        if (!named(n, "RelativePathExpr"))
        {
            Ast r = build(c, n);
            return left != null ? path(left, op, r) : r;
        }
        XmlNode e = firstElement(n);
        Ast path = build(c, e);
        if (left != null) path = path(left, op, path);
        for (e = nextElement(e); e != null; e = nextElement(e))
        {
            String sep = elemText(e);
            e = nextElement(e);
            path = path(path, sep, build(c, e));
        }
        return path;
    }

    // xp3_build_path
    private static Ast buildPath(Ctx c, XmlNode n)
    {
        XmlNode e = firstElement(n);
        if (!named(e, "op")) return buildRelativePath(c, e, null, null);
        String op = elemText(e);
        Ast root = new Ast(XA_ROOT);
        XmlNode rel = nextElement(e);
        if (rel == null) return root;
        return buildRelativePath(c, rel, root, op);
    }

    // xp3_arity_allowed
    private static boolean arityAllowed(String arities, int n)
    {
        for (int i = 0; i < arities.length(); i++)
        {
            int a = arities.charAt(i) - '0';
            if (i + 1 < arities.length() && arities.charAt(i + 1) == '+')
            {
                if (n >= a) return true;
                i++;
            }
            else if (n == a) return true;
        }
        return false;
    }

    /** Make the call a call of a function of the host, null when it has no such function. */
    // xp3_host_call
    private static Ast hostCall(Ctx c, Ast call, int arity)
    {
        if (c.st.names == null) return null;
        HostFunction hf = c.st.names.findFunction(call.uri, call.local, arity);
        if (hf == null) return null;
        call.kind = XA_HOST_CALL;
        call.host = hf;
        return call;
    }

    private static final Object[][] FUNCTION_LIBRARIES =
    {
        { FN_NS, "fn", FN_FUNCTIONS },
        { MATH_NS, "math", MATH_FUNCTIONS },
        { MAP_NS, "map", MAP_FUNCTIONS },
        { ARRAY_NS, "array", ARRAY_FUNCTIONS },
    };

    /** Find the function of the call (uri, local and the kids set) in the libraries and then
        the host: returns the call, the cast of a constructor function, or a not implemented
        node. Raises XPST0017 for an unknown function, or, when quiet, returns null. The kids of
        a function reference are not set, only their number, arity, counts. */
    // xp3_resolve_call
    private static Ast resolveCall(Ctx c, Ast call, int arity, boolean quiet)
    {
        String uri = call.uri, local = call.local;
        for (Object[] library : FUNCTION_LIBRARIES)
        {
            if (!library[0].equals(uri)) continue;
            String prefix = (String)library[1];
            for (FunctionInfo fi : (FunctionInfo[])library[2])
            {
                if (!fi.name.equals(local)) continue;
                if (!arityAllowed(fi.arities, arity))
                {
                    if (hostCall(c, call, arity) != null) return call;
                    if (quiet) return null;
                    throw raise("XPST0017", prefix + ":" + local + " does not take " + arity + " argument" + (arity == 1 ? "" : "s"));
                }
                if (fi.fn == FN_NONE)
                {
                    if (hostCall(c, call, arity) != null) return call;
                    return notImplementedAst("the function " + prefix + ":" + local + "#" + arity);
                }
                call.op = fi.fn;
                call.prefix = prefix;
                return call;
            }
            if (hostCall(c, call, arity) != null) return call;
            if (quiet) return null;
            throw raise("XPST0017", "there is no function " + prefix + ":" + local);
        }
        if (XS_NS.equals(uri))
        {
            // The constructor function of an atomic or list type, xs:T($arg) is ($arg cast as xs:T?).
            int type = lookupType(uri, local);
            boolean list = type == TYPE_LIST;
            if (!list && (type < 0 || type == ANY_ATOMIC || type == NOTATION || type > NUMERIC))
            {
                if (quiet) return null;
                throw raise("XPST0017", "there is no constructor function xs:" + local);
            }
            if (arity != 1)
            {
                if (quiet) return null;
                throw raise("XPST0017", "xs:" + local + " takes one argument, not " + arity);
            }
            Ast cast = new Ast(XA_CAST);
            cast.type = list ? listItemType(local) : type;
            cast.list = list;
            cast.optional = true;
            cast.prefix = "xs";
            cast.uri = uri;
            cast.local = local;
            if (!call.kids.isEmpty()) cast.kids.add(call.kids.get(0));
            return cast;
        }
        if (hostCall(c, call, arity) != null) return call;
        if (quiet) return null;
        throw raise("XPST0017", "unknown function Q{" + (uri != null ? uri : "") + "}" + local + "#" + arity);
    }

    /** A reference f#arity to a known function, null when quiet and there is none. */
    // xp3_function_ref
    private static Ast functionRef(Ctx c, String uri, String local, int arity, boolean quiet)
    {
        Ast call = new Ast(XA_CALL);
        call.uri = uri;
        call.local = local;
        // A call of the reference copies the call with its own arguments. C fills the kids with a
        // placeholder, here there are none.
        Ast def = resolveCall(c, call, arity, quiet);
        if (def == null || def.kind == XA_NOT_IMPLEMENTED) return def;
        Ast ref = new Ast(XA_FUNCTION_REF);
        ref.call = def;
        ref.arity = arity;
        ref.uri = uri;
        ref.local = local;
        ref.prefix = def.prefix;
        return ref;
    }

    /** A call of the function uri:local, with first as the first argument (of an arrow) if
        not null and the arguments of the ArgumentList args. With a placeholder ? it is a
        partial application: a dynamic call of a reference to the function. */
    // xp3_make_call
    private static Ast makeCall(Ctx c, VarName name, Ast first, XmlNode args)
    {
        Ast call = new Ast(XA_CALL);
        setName(call, name);
        boolean partial = false;
        if (first != null) call.kids.add(first);
        for (XmlNode a = firstElement(args); a != null; a = nextElement(a))
        {
            if (named(a, "ArgumentPlaceholder"))
            {
                partial = true;
                call.kids.add(new Ast(XA_PLACEHOLDER));
            }
            else call.kids.add(build(c, a));
        }
        if (!partial) return resolveCall(c, call, call.kids.size(), false);
        Ast ref = functionRef(c, name.uri, name.local, call.kids.size(), false);
        if (ref.kind == XA_NOT_IMPLEMENTED) return ref;
        Ast dyn = new Ast(XA_DYNAMIC_CALL);
        dyn.kids.add(ref);
        dyn.kids.addAll(call.kids);
        return dyn;
    }

    // xp3_build_call
    private static Ast buildCall(Ctx c, XmlNode n)
    {
        XmlNode name = firstElement(n);
        return makeCall(c, resolveName(c, name, FN_NS), null, nextElement(name));
    }

    /** A dynamic call of the function expression fn, with first as the first argument if not
        null and the arguments of the ArgumentList args. */
    // xp3_make_dynamic_call
    private static Ast makeDynamicCall(Ctx c, Ast fn, Ast first, XmlNode args)
    {
        Ast dyn = new Ast(XA_DYNAMIC_CALL);
        dyn.kids.add(fn);
        if (first != null) dyn.kids.add(first);
        for (XmlNode a = firstElement(args); a != null; a = nextElement(a))
        {
            dyn.kids.add(named(a, "ArgumentPlaceholder") ? new Ast(XA_PLACEHOLDER) : build(c, a));
        }
        return dyn;
    }

    // xp3_same_uri
    static boolean sameUri(String a, String b)
    {
        return (a != null ? a : "").equals(b != null ? b : "");
    }

    /** Bring a variable into scope, returns its slot. */
    // xp3_push_var
    private static int pushVar(Ctx c, VarName name)
    {
        c.scope.add(name);
        // The slots are counted from the start of the frame of the innermost inline function.
        int base = c.frames.isEmpty() ? 0 : c.frames.get(c.frames.size() - 1).base;
        int used = c.scope.size() - base;
        if (used > c.numSlots) c.numSlots = used;
        return used - 1;
    }

    /** A reference to the variable as seen from the frame level (0 is the expression, level
        k the k:th inline function). A variable of an enclosing frame is captured: it becomes
        part of the closure of the inline function, evaluated when the function item is made. */
    // xp3_var_ref
    private static Ast varRef(Ctx c, VarName name, int level)
    {
        int base = level > 0 ? c.frames.get(level - 1).base : 0;
        int top = level < c.frames.size() ? c.frames.get(level).base : c.scope.size();
        for (int i = top; i > base; i--)
        {
            if (c.scope.get(i - 1).is(name.uri, name.local))
            {
                Ast a = new Ast(XA_VAR);
                a.slot = i - 1 - base;
                return a;
            }
        }
        if (level == 0)
        {
            int id = c.st.names != null ? c.st.names.findVariable(name.uri, name.local) : -1;
            if (id >= 0)
            {
                Ast a = new Ast(XA_HOST_VAR);
                a.slot = id;
                return a;
            }
            throw raise("XPST0008", "the variable $" + (name.uri != null ? "Q{" + name.uri + "}" : "") + name.local + " is not declared");
        }
        Ast fn = c.frames.get(level - 1).fn;
        int k = 0;
        for (; k < fn.captures.size(); k++)
        {
            if (fn.captureNames.get(k).is(name.uri, name.local)) break;
        }
        if (k == fn.captures.size())
        {
            fn.captures.add(varRef(c, name, level - 1));
            fn.captureNames.add(name);
        }
        Ast a = new Ast(XA_VAR);
        a.slot = k;
        a.captured = true;
        return a;
    }

    // C counts the nesting in the same places, with the same limit.
    private static void deeper(Ctx c)
    {
        if (++c.depth > MAX_DEPTH) throw raise("XPDY0130", "the expression nests too deeply");
    }

    /** The bindings of for, let, some and every, starting with the binding element b. They
        are followed by the return or satisfies expression. Several bindings nest: for $x in
        A, $y in B return R is for $x in A return for $y in B return R. The expression of a
        binding sees the variables before it, but not its own. */
    // xp3_build_bindings
    private static Ast buildBindings(Ctx c, XmlNode b, int kind)
    {
        deeper(c);
        XmlNode name = firstElement(b);
        VarName var = resolveName(c, name, null);
        Ast a = new Ast(kind);
        a.kids.add(build(c, nextElement(name)));
        a.slot = pushVar(c, var);
        XmlNode next = nextElement(b);
        boolean more = named(next, XmlDomApi.nodeName(b));
        a.kids.add(more ? buildBindings(c, next, kind) : build(c, next));
        c.scope.remove(c.scope.size() - 1);
        c.depth--;
        return a;
    }

    /** The lookup ?K on base (null for the unary lookup), k is the KeySpecifier. */
    // xp3_build_lookup
    private static Ast buildLookup(Ctx c, Ast base, XmlNode k)
    {
        Ast a = new Ast(XA_LOOKUP);
        a.kids.add(base);
        XmlNode key = firstElement(k);
        if (named(key, "Wildcard")) a.wildcardLocal = true;
        else if (named(key, "NCName"))
        {
            Ast s = new Ast(XA_STRING);
            s.str = trim(elemText(key));
            a.kids.add(s);
        }
        else a.kids.add(build(c, key));
        return a;
    }

    // xp3_build_postfix
    private static Ast buildPostfix(Ctx c, XmlNode n)
    {
        XmlNode e = firstElement(n);
        Ast cur = build(c, e);
        Ast filter = null; // The filter made by the last predicates, more are added to it.
        for (e = nextElement(e); e != null; e = nextElement(e))
        {
            if (named(e, "ArgumentList"))
            {
                cur = makeDynamicCall(c, cur, null, e);
                filter = null;
            }
            else if (named(e, "Lookup"))
            {
                cur = buildLookup(c, cur, firstElement(e));
                filter = null;
            }
            else
            {
                if (filter == null)
                {
                    filter = new Ast(XA_FILTER);
                    filter.kids.add(cur);
                    cur = filter;
                }
                filter.kids.add(build(c, firstElement(e)));
            }
        }
        return cur;
    }

    /** E =&gt; f(args) =&gt; $g(args)... */
    // xp3_build_arrow
    private static Ast buildArrow(Ctx c, XmlNode n)
    {
        XmlNode e = firstElement(n);
        Ast cur = build(c, e);
        for (XmlNode spec = nextElement(e); spec != null; spec = nextElement(nextElement(spec)))
        {
            XmlNode target = firstElement(spec);
            XmlNode args = nextElement(spec);
            if (named(target, "VarRef") || named(target, "ParenthesizedExpr"))
            {
                cur = makeDynamicCall(c, build(c, target), cur, args);
            }
            else
            {
                cur = makeCall(c, resolveName(c, target, FN_NS), cur, args);
            }
        }
        return cur;
    }

    /** function ($p as T, ...) as R { body } */
    // xp3_build_inline
    private static Ast buildInline(Ctx c, XmlNode n)
    {
        Ast a = new Ast(XA_INLINE);
        a.paramTypes = new ArrayList<>();
        a.captures = new ArrayList<>();
        a.captureNames = new ArrayList<>();
        int base = c.scope.size();
        c.frames.add(new BuildFrame(base, a));
        int savedSlots = c.numSlots;
        c.numSlots = 0;
        String later = null;
        String[] l = new String[1];
        Ast body = null;
        for (XmlNode e = firstElement(n); e != null; e = nextElement(e))
        {
            if (named(e, "Param"))
            {
                XmlNode name = firstElement(e);
                VarName var = resolveName(c, name, null);
                for (int i = base; i < c.scope.size(); i++)
                {
                    if (c.scope.get(i).is(var.uri, var.local))
                    {
                        throw raise("XQST0039", "the parameter $" + var.local + " is declared twice");
                    }
                }
                XmlNode td = nextElement(name);
                l[0] = null;
                a.paramTypes.add(td != null ? buildSeqtype(c, firstElement(td), l) : null);
                if (l[0] != null) later = l[0];
                pushVar(c, var);
            }
            else if (named(e, "SequenceType"))
            {
                a.seqtype = buildSeqtype(c, e, l);
                if (l[0] != null) later = l[0];
            }
            else if (named(e, "FunctionBody"))
            {
                XmlNode b = firstElement(e);
                body = b != null ? build(c, b) : new Ast(XA_SEQUENCE);
            }
        }
        a.kids.add(body);
        a.numSlots = c.numSlots;
        c.numSlots = savedSlots;
        while (c.scope.size() > base) c.scope.remove(c.scope.size() - 1);
        c.frames.remove(c.frames.size() - 1);
        if (later != null) return notImplementedAst(later);
        return a;
    }

    // xp3_build_number
    private static Ast buildNumber(XmlNode n, String name)
    {
        String t = trim(elemText(n));
        Ast a;
        if (name.equals("DoubleLiteral"))
        {
            a = new Ast(XA_DOUBLE);
            a.d = Double.parseDouble(t);
            a.str = t;
            return a;
        }
        boolean integer = name.equals("IntegerLiteral");
        a = new Ast(integer ? XA_INTEGER : XA_DECIMAL);
        a.str = t;
        Dec[] dec = new Dec[1];
        if (XPath31Decimal.parse(t, integer, dec) != XPath31Decimal.DEC_OK)
        {
            throw raise("FOAR0002", "the number " + t + " is too large, the limit is 38 digits");
        }
        a.dec = dec[0];
        return a;
    }

    /** The type of a cast (SingleType) or of an AtomicOrUnionType, raises the static errors. */
    // xp3_build_type_name
    private static int buildTypeName(Ctx c, XmlNode name, boolean cast)
    {
        VarName q = resolveName(c, name, c.st.defaultElementNamespace);
        int type = lookupType(q.uri, q.local);
        // A list type can be the target of a cast (the caller handles it), but it is not an
        // item type of a sequence type.
        if (type == TYPE_LIST)
        {
            if (cast) return type;
            throw raise("XPST0051", "xs:" + q.local + " is a list type, not an atomic type");
        }
        if (cast && (type == ANY_ATOMIC || type == NOTATION ||
                     (type == TYPE_NOT_ATOMIC && q.local.equals("anySimpleType"))))
        {
            throw raise("XPST0080", "cannot cast to xs:" + q.local);
        }
        // An unknown or non atomic type is XQST0052 in a cast (XPath 3.1 3.14.2), XPST0051 in a
        // sequence type.
        if (type < 0) throw raise(cast ? "XQST0052" : "XPST0051", (XS_NS.equals(q.uri) ? "xs:" : "") + q.local + " is not an atomic type");
        return type;
    }

    /** E cast as T, E castable as T. */
    // xp3_build_cast
    private static Ast buildCast(Ctx c, XmlNode n, int kind)
    {
        XmlNode e = firstElement(n);
        XmlNode single = nextElement(e);
        XmlNode name = firstElement(single);
        int type = buildTypeName(c, name, true);
        Ast a = new Ast(kind);
        if (type == TYPE_LIST)
        {
            a.local = resolveName(c, name, c.st.defaultElementNamespace).local;
            a.type = listItemType(a.local);
            a.list = true;
        }
        else
        {
            a.type = type;
        }
        a.optional = nextElement(name) != null;
        a.kids.add(build(c, e));
        return a;
    }

    /** Build the sequence type, later[0] is set to what is not implemented in it, or null. */
    // xp3_build_seqtype
    private static SeqType buildSeqtype(Ctx c, XmlNode n, String[] later)
    {
        SeqType st = new SeqType();
        later[0] = null;
        XmlNode e = firstElement(n);
        if (named(e, "EmptySequenceTest"))
        {
            st.kind = ST_EMPTY;
            return st;
        }
        XmlNode occ = nextElement(e);
        if (occ != null && named(occ, "OccurrenceIndicator")) st.occurrence = trim(elemText(occ)).charAt(0);
        while (named(e, "ParenthesizedItemType")) e = firstElement(e);
        String[] l = new String[1];
        switch (XmlDomApi.nodeName(e))
        {
            case "AnyItemTest":
                st.kind = ST_ITEM;
                break;
            case "AtomicOrUnionType":
                st.kind = ST_ATOMIC;
                st.atomic = buildTypeName(c, firstElement(e), false);
                break;
            case "AnyFunctionTest":
                st.kind = ST_FUNCTION;
                st.any = true;
                break;
            case "AnyMapTest":
                st.kind = ST_MAP;
                st.any = true;
                break;
            case "AnyArrayTest":
                st.kind = ST_ARRAY;
                st.any = true;
                break;
            case "TypedFunctionTest":
                st.kind = ST_FUNCTION;
                for (XmlNode t = firstElement(e); t != null; t = nextElement(t))
                {
                    SeqType pt = buildSeqtype(c, t, l);
                    if (l[0] != null) later[0] = l[0];
                    if (nextElement(t) != null) st.params.add(pt);
                    else st.ret = pt;
                }
                break;
            case "TypedMapTest":
            {
                st.kind = ST_MAP;
                XmlNode k = firstElement(e);
                st.atomic = buildTypeName(c, firstElement(k), false);
                st.ret = buildSeqtype(c, nextElement(k), l);
                if (l[0] != null) later[0] = l[0];
                break;
            }
            case "TypedArrayTest":
                st.kind = ST_ARRAY;
                st.ret = buildSeqtype(c, firstElement(e), l);
                if (l[0] != null) later[0] = l[0];
                break;
            default:
                st.kind = ST_NODE;
                st.test = newStep(AXIS_SELF, TEST_NODE);
                buildNodeTest(c, st.test, e);
                if (st.test.kind == XA_NOT_IMPLEMENTED) later[0] = st.test.str;
                break;
        }
        return st;
    }

    /** E instance of T, E treat as T. */
    // xp3_build_seqtype_expr
    private static Ast buildSeqtypeExpr(Ctx c, XmlNode n, int kind)
    {
        XmlNode e = firstElement(n);
        String[] later = new String[1];
        SeqType st = buildSeqtype(c, nextElement(e), later);
        if (later[0] != null) return notImplementedAst(later[0]);
        Ast a = new Ast(kind);
        a.seqtype = st;
        a.kids.add(build(c, e));
        return a;
    }

    /** A node of the kind with every child element of n as a kid. */
    private static Ast buildKids(Ctx c, XmlNode n, int kind)
    {
        Ast a = new Ast(kind);
        for (XmlNode e = firstElement(n); e != null; e = nextElement(e)) a.kids.add(build(c, e));
        return a;
    }

    private static Ast buildComparison(Ctx c, XmlNode n)
    {
        XmlNode l = firstElement(n);
        XmlNode op = nextElement(l);
        XmlNode r = nextElement(op);
        int kind = named(op, "GeneralComp") ? XA_GENERAL_COMP : named(op, "ValueComp") ? XA_VALUE_COMP : XA_NODE_COMP;
        int code = OP_EQ;
        switch (trim(elemText(op)))
        {
            case "!=": case "ne": code = OP_NE; break;
            case "<": case "lt": code = OP_LT; break;
            case "<=": case "le": code = OP_LE; break;
            case ">": case "gt": code = OP_GT; break;
            case ">=": case "ge": code = OP_GE; break;
            case "is": code = OP_IS; break;
            case "<<": code = OP_PRECEDES; break;
            case ">>": code = OP_FOLLOWS; break;
            default: break;
        }
        // The left operand first, its static error is the one that is reported.
        Ast left = build(c, l);
        return binary(kind, code, left, build(c, r));
    }

    private static Ast buildUnary(Ctx c, XmlNode n)
    {
        boolean negate = false;
        XmlNode e = firstElement(n);
        for (; e != null && named(e, "op"); e = nextElement(e))
        {
            if (trim(elemText(e)).equals("-")) negate = !negate;
        }
        Ast a = new Ast(XA_UNARY);
        a.op = negate ? OP_SUB : OP_ADD;
        a.kids.add(build(c, e));
        return a;
    }

    private static Ast buildNamedFunctionRef(Ctx c, XmlNode n)
    {
        XmlNode qn = firstElement(n);
        VarName q = resolveName(c, qn, FN_NS);
        String digits = trim(elemText(nextElement(qn)));
        Dec[] d = new Dec[1];
        Long arity = XPath31Decimal.parse(digits, true, d) == XPath31Decimal.DEC_OK ? XPath31Decimal.toInt64(d[0]) : null;
        if (arity == null || arity > MAX_ARITY)
        {
            throw raise("FOAR0002", "there are no functions of " + digits + " arguments");
        }
        return functionRef(c, q.uri, q.local, arity.intValue(), false);
    }

    // xp3_build
    private static Ast build(Ctx c, XmlNode n)
    {
        // Pass the precedence levels that have a single operand and no operator.
        while (isLevel(n) && numElements(n) == 1)
        {
            XmlNode only = firstElement(n);
            if (named(only, "op")) break;
            n = only;
        }
        deeper(c);
        Ast a;
        String name = XmlDomApi.nodeName(n);
        switch (name)
        {
            case "Expr": a = buildKids(c, n, XA_SEQUENCE); break;
            case "ParenthesizedExpr":
            {
                XmlNode e = firstElement(n);
                a = e != null ? build(c, e) : new Ast(XA_SEQUENCE);
                a.inParentheses = true;
                break;
            }
            case "OrExpr": a = buildChain(c, n, XA_OR); break;
            case "AndExpr": a = buildChain(c, n, XA_AND); break;
            case "StringConcatExpr": a = buildChain(c, n, XA_CONCAT); break;
            case "UnionExpr": a = buildChain(c, n, XA_UNION); break;
            case "SimpleMapExpr": a = buildChain(c, n, XA_MAP); break;
            case "RangeExpr": a = buildChain(c, n, XA_RANGE); break;
            case "AdditiveExpr":
            case "MultiplicativeExpr":
            case "IntersectExceptExpr": a = buildOps(c, n); break;
            case "ComparisonExpr": a = buildComparison(c, n); break;
            case "UnaryExpr": a = buildUnary(c, n); break;
            case "PathExpr": a = buildPath(c, n); break;
            case "RelativePathExpr": a = buildRelativePath(c, n, null, null); break;
            case "AxisStep": a = buildAxisStep(c, n); break;
            case "PostfixExpr": a = buildPostfix(c, n); break;
            case "IntegerLiteral":
            case "DecimalLiteral":
            case "DoubleLiteral": a = buildNumber(n, name); break;
            case "StringLiteral":
                a = new Ast(XA_STRING);
                a.str = elemText(n);
                break;
            case "ContextItemExpr": a = new Ast(XA_CONTEXT); break;
            case "FunctionCall": a = buildCall(c, n); break;
            case "VarRef": a = varRef(c, resolveName(c, firstElement(n), null), c.frames.size()); break;
            case "ForExpr": a = buildBindings(c, firstElement(n), XA_FOR); break;
            case "LetExpr": a = buildBindings(c, firstElement(n), XA_LET); break;
            case "QuantifiedExpr":
            {
                XmlNode q = firstElement(n);
                a = buildBindings(c, nextElement(q), trim(elemText(q)).equals("some") ? XA_SOME : XA_EVERY);
                break;
            }
            case "IfExpr": a = buildKids(c, n, XA_IF); break;
            case "InstanceofExpr": a = buildSeqtypeExpr(c, n, XA_INSTANCE_OF); break;
            case "TreatExpr": a = buildSeqtypeExpr(c, n, XA_TREAT); break;
            case "CastableExpr": a = buildCast(c, n, XA_CASTABLE); break;
            case "CastExpr": a = buildCast(c, n, XA_CAST); break;
            case "ArrowExpr": a = buildArrow(c, n); break;
            case "NamedFunctionRef": a = buildNamedFunctionRef(c, n); break;
            case "InlineFunctionExpr": a = buildInline(c, n); break;
            case "MapConstructor":
                a = new Ast(XA_MAP_CONSTRUCTOR);
                for (XmlNode e = firstElement(n); e != null; e = nextElement(e))
                {
                    XmlNode k = firstElement(e);
                    a.kids.add(build(c, k));
                    a.kids.add(build(c, nextElement(k)));
                }
                break;
            case "SquareArrayConstructor": a = buildKids(c, n, XA_SQUARE_ARRAY); break;
            case "CurlyArrayConstructor":
            {
                a = new Ast(XA_CURLY_ARRAY);
                XmlNode e = firstElement(n);
                a.kids.add(e != null ? build(c, e) : new Ast(XA_SEQUENCE));
                break;
            }
            case "UnaryLookup": a = buildLookup(c, null, firstElement(n)); break;
            default: a = notImplementedAst(name); break;
        }
        c.depth--;
        return a;
    }

    // The compiled expression ///////////////////////////////////////////////////////////////

    // xp3_find_collation, null for the codepoint collation.
    static XPath31Collation findCollation(Static st, String uri)
    {
        for (String[] alias : st.collationAliases)
        {
            if (alias[0].equals(uri))
            {
                uri = alias[1];
                break;
            }
        }
        XPath31Collation coll = XPath31Collation.parse(uri);
        return coll.kind == XPath31Collation.KIND_CODEPOINT ? null : coll;
    }

    /** The checks of the decimal formats of the static context (XQuery 3.1 4.10). */
    // xp3_check_decimal_formats
    private static void checkDecimalFormats(Static st)
    {
        for (int i = 0; i < st.decimalFormats.size(); i++)
        {
            NamedDecimalFormat d = st.decimalFormats.get(i);
            String name = d.local != null ? d.local : "(unnamed)";
            for (int k = 0; k < i; k++)
            {
                NamedDecimalFormat o = st.decimalFormats.get(k);
                if ((d.local == null && o.local == null) || (d.local != null && d.local.equals(o.local) && sameUri(d.uri, o.uri)))
                {
                    throw raise("XQST0111", "the decimal format " + name + " is declared twice");
                }
            }
            DecimalFormat df = d.format;
            if (XPath31Format.digitZero(df.zeroDigit) != df.zeroDigit)
            {
                throw raise("XQST0097", "the zero-digit of the decimal format " + name + " is not a zero digit");
            }
            int[] chars =
            {
                df.decimalSeparator, df.groupingSeparator, df.exponentSeparator, df.percent,
                df.perMille, df.digit, df.patternSeparator,
            };
            for (int a = 0; a < chars.length; a++)
            {
                boolean clash = chars[a] >= df.zeroDigit && chars[a] <= df.zeroDigit + 9;
                for (int b = a + 1; b < chars.length && !clash; b++) clash = chars[a] == chars[b];
                if (clash) throw raise("XQST0098", "two properties of the decimal format " + name + " have the same character");
            }
        }
    }

    // xp3_set_static
    private static Static setStatic(Settings settings)
    {
        Static st = new Static();
        if (settings == null) return st;
        st.namespaces = settings.namespaces;
        st.decimalFormats = settings.decimalFormats;
        st.baseUri = settings.baseUri;
        st.defaultCollationUri = settings.defaultCollation;
        st.collationAliases = settings.collationAliases;
        String den = settings.defaultElementNamespace;
        st.defaultElementNamespace = den != null && !den.isEmpty() ? den : null;
        st.noPredeclared = settings.noPredeclared;
        st.names = settings.names;
        return st;
    }

    /** Build the parse tree, an expression or (when type) the sequence type of "() instance of T". */
    // xp3_compile_tree
    private static Expr compileTree(XmlDocument tree, boolean type, Settings settings)
    {
        Expr e = new Expr();
        e.st = setStatic(settings);
        Ctx c = new Ctx();
        c.st = e.st;
        checkDecimalFormats(e.st);
        if (e.st.defaultCollationUri != null) e.st.defaultCollation = findCollation(e.st, e.st.defaultCollationUri);
        XmlNode root = XmlDomApi.domRootElement(tree);
        try
        {
            if (!type)
            {
                e.ast = build(c, root);
                e.numSlots = c.numSlots;
                return e;
            }
            // The text is one sequence type when the whole expression is the instance of.
            while (!named(root, "InstanceofExpr") && numElements(root) == 1) root = firstElement(root);
            if (!named(root, "InstanceofExpr")) throw raise("XPST0003", "the text is not a sequence type");
            String[] later = new String[1];
            e.type = buildSeqtype(c, nextElement(firstElement(root)), later);
            if (later[0] != null) throw notImplemented(later[0]);
            return e;
        }
        catch (StackOverflowError s)
        {
            // The stack of the thread is smaller than what the limit needs.
            throw raise("XPDY0130", "the expression nests too deeply");
        }
    }

    /** Compile the expression, throws XPath31Error. */
    // xp3_compile
    public static Expr compile(String expr, Settings settings)
    {
        XmlDocument tree;
        try
        {
            tree = XPath31Parser.parse(expr);
        }
        catch (XPath31Parser.ParseError p)
        {
            throw new XPath31Error("XPST0003", p.getMessage(), false, p.line, p.col);
        }
        return compileTree(tree, false, settings);
    }

    /** Compile a sequence type, eg element(a)*. */
    // xp3_compile_type
    public static Expr compileType(String type, Settings settings)
    {
        String before = "() instance of ";
        XmlDocument tree;
        try
        {
            tree = XPath31Parser.parse(before + type);
        }
        catch (XPath31Parser.ParseError p)
        {
            int col = p.line == 1 && p.col > before.length() ? p.col - before.length() : p.col;
            throw new XPath31Error("XPST0003", p.getMessage(), false, p.line, col);
        }
        return compileTree(tree, true, settings);
    }

    // Evaluation ///////////////////////////////////////////////////////////////////////////

    /** The context item with its position (Xp3Focus), item is null for none. */
    public static final class Focus
    {
        public final Item item;
        /** position() and last(), size is 0 when last() is absent. */
        public final long pos, size;

        public Focus(Item item, long pos, long size)
        {
            this.item = item;
            this.pos = pos;
            this.size = size;
        }
    }

    // xp3_context_item
    static Item contextItem(Focus f)
    {
        if (f.item == null) throw raise("XPDY0002", "there is no context item");
        return f.item;
    }

    /** Zero (null) or one atomic value, XPTY0004 for more. */
    // xp3_atomic_opt
    private static Item atomicOpt(Ctx c, Ast a, Focus f, String what)
    {
        Seq s = atomize(eval(c, a, f));
        if (s.n() == 0) return null;
        if (s.n() > 1) throw raise("XPTY0004", "the " + what + " is a sequence of " + s.n() + " items, expected at most one");
        return s.get(0);
    }

    // xp3_op_name
    private static String opName(int op)
    {
        switch (op)
        {
            case OP_ADD: return "+";
            case OP_SUB: return "-";
            case OP_MUL: return "*";
            case OP_DIV: return "div";
            case OP_IDIV: return "idiv";
            case OP_MOD: return "mod";
            default: return "?";
        }
    }

    /** Prepare an operand of arithmetic: untyped becomes xs:double, others must be numeric. */
    // xp3_numeric_operand
    private static Item numericOperand(Ctx c, Item it, int op)
    {
        if (it.t == UNTYPED) return doubleItem(DOUBLE, untypedToDouble(c.st, it.s));
        if (!isNumeric(it.t)) throw raise("XPTY0004", "the operator " + opName(op) + " is not defined for " + typeName(it.t));
        return it;
    }

    /** Arithmetic on two decimals, the result is xs:integer when both are integers (except
        for div) and xs:decimal otherwise. */
    // xp3_arith_decimal
    private static Item arithDecimal(int op, Item x, Item y)
    {
        Dec[] r = new Dec[1];
        int st = XPath31Decimal.DEC_OK;
        boolean integers = isInteger(x.t) && isInteger(y.t);
        switch (op)
        {
            case OP_ADD: st = XPath31Decimal.add(x.dec, y.dec, r); break;
            case OP_SUB: st = XPath31Decimal.sub(x.dec, y.dec, r); break;
            case OP_MUL: st = XPath31Decimal.mul(x.dec, y.dec, r); break;
            case OP_DIV: st = XPath31Decimal.div(x.dec, y.dec, r); integers = false; break;
            case OP_IDIV: st = XPath31Decimal.idiv(x.dec, y.dec, r); integers = true; break;
            case OP_MOD: st = XPath31Decimal.mod(x.dec, y.dec, r); break;
            default: break;
        }
        if (st == XPath31Decimal.DEC_DIV_ZERO) throw raise("FOAR0001", (op == OP_MOD ? "modulus" : "division") + " by zero");
        if (st == XPath31Decimal.DEC_OVERFLOW)
        {
            throw raise("FOAR0002", "the result of " + toString(x) + " " + opName(op) + " " + toString(y) + " does not fit in 38 digits");
        }
        return decItem(integers ? INTEGER : DECIMAL, r[0]);
    }

    /** The seconds of a duration as an exact decimal. */
    // xp3_du_to_dec
    static Dec duToDec(Duration d)
    {
        boolean neg = d.seconds < 0 || d.nanos < 0;
        String secs = Long.toUnsignedString(d.seconds < 0 ? -d.seconds : d.seconds);
        String nanos = Integer.toString(Math.abs(d.nanos));
        Dec[] r = new Dec[1];
        XPath31Decimal.parse((neg ? "-" : "") + secs + "." + "000000000".substring(nanos.length()) + nanos, false, r);
        return r[0];
    }

    /** A dayTimeDuration of a decimal number of seconds, rounded to nanoseconds. Null when it
        does not fit. */
    // xp3_du_from_dec
    static Duration duFromDec(Dec v)
    {
        Dec[] q = new Dec[1];
        if (XPath31Decimal.quantize(v, 9, XPath31Decimal.ROUND_HALF_EVEN, q) != XPath31Decimal.DEC_OK) return null;
        String s = XPath31Decimal.toString(q[0]);
        boolean neg = s.startsWith("-");
        if (neg) s = s.substring(1);
        int dot = s.indexOf('.');
        String fraction = dot < 0 ? "" : s.substring(dot + 1);
        long secs;
        try
        {
            secs = Long.parseLong(dot < 0 ? s : s.substring(0, dot));
        }
        catch (NumberFormatException e)
        {
            return null;
        }
        return XPath31DateTime.duSecondsFromParts(neg, secs, Integer.parseInt((fraction + "000000000").substring(0, 9)));
    }

    /** A number for the arithmetic on durations as an xs:double, untyped is cast to it, null for others. */
    // xp3_duration_factor
    private static Double durationFactor(Ctx c, Item it)
    {
        if (it.t == UNTYPED) return untypedToDouble(c.st, it.s);
        return isNumeric(it.t) ? numericValue(it) : null;
    }

    /** A duration multiplied (or divided when divide) by a number, F&amp;O 10.6.3-10.6.6. */
    // xp3_scale_duration
    private static Item scaleDuration(Item du, double factor, boolean divide)
    {
        if (Double.isNaN(factor)) throw raise("FOCA0005", "a duration cannot be " + (divide ? "divided" : "multiplied") + " by NaN");
        if (divide && factor == 0) throw raise("FODT0002", "a duration divided by zero overflows");
        boolean infinite = Double.isInfinite(factor);
        if (infinite && !divide) throw raise("FODT0002", "a duration multiplied by " + (factor > 0 ? "INF" : "-INF") + " overflows");
        if (du.t == YEARMONTH_DURATION)
        {
            // Rounded to the nearest month, a tie toward +INF.
            double m = divide ? (double)du.du.months / factor : (double)du.du.months * factor;
            m = Math.floor(m + 0.5);
            if (!(Math.abs(m) < 9.2e18)) throw raise("FODT0002", "the duration overflows");
            return durationItem(YEARMONTH_DURATION, new Duration((long)m, 0, 0));
        }
        // Only a division reaches here with an infinite factor, which makes zero, as does a
        // zero duration.
        if (infinite || (du.du.seconds == 0 && du.du.nanos == 0)) return durationItem(DAYTIME_DURATION, new Duration());
        Dec[] f = new Dec[1], v = new Dec[1];
        if (XPath31Decimal.fromDouble(factor, f) != XPath31Decimal.DEC_OK)
        {
            // A factor too large or too small for a decimal: the result overflows or is zero.
            if ((Math.abs(factor) >= 1) != divide) throw raise("FODT0002", "the duration overflows");
            return durationItem(DAYTIME_DURATION, new Duration());
        }
        int st = divide ? XPath31Decimal.div(duToDec(du.du), f[0], v) : XPath31Decimal.mul(duToDec(du.du), f[0], v);
        Duration r = st == XPath31Decimal.DEC_OK ? duFromDec(v[0]) : null;
        if (r == null) throw raise("FODT0002", "the duration overflows");
        return durationItem(DAYTIME_DURATION, r);
    }

    private static boolean isDateOrTime(int kind)
    {
        return kind == XPath31DateTime.DT_DATETIME || kind == XPath31DateTime.DT_DATE || kind == XPath31DateTime.DT_TIME;
    }

    /** The arithmetic on dates, times and durations, F&amp;O 10.6 and 10.8. */
    // xp3_arith_temporal
    private static Item arithTemporal(Ctx c, int op, Item x, Item y)
    {
        int ky = dateKind(y.t);
        // A duration plus a date is the date plus the duration.
        if (op == OP_ADD && (x.t == YEARMONTH_DURATION || x.t == DAYTIME_DURATION) && ky >= 0)
        {
            Item t = x;
            x = y;
            y = t;
        }
        int kx = dateKind(x.t);
        ky = dateKind(y.t);
        boolean ymX = x.t == YEARMONTH_DURATION, ymY = y.t == YEARMONTH_DURATION;
        boolean dtX = x.t == DAYTIME_DURATION, dtY = y.t == DAYTIME_DURATION;
        boolean addSub = op == OP_ADD || op == OP_SUB;
        if (addSub && isDateOrTime(kx) && (dtY || (ymY && kx != XPath31DateTime.DT_TIME)))
        {
            DateTime d = x.dt.copy();
            Duration du = op == OP_SUB ? XPath31DateTime.duNeg(y.du) : y.du;
            int st = ymY ? XPath31DateTime.addMonths(d, du.months) : XPath31DateTime.addSeconds(d, du.seconds, du.nanos);
            if (st != XPath31DateTime.DT_OK)
            {
                throw raise("FODT0001", "the result of " + toString(x) + " " + opName(op) + " " + toString(y) + " is out of the range of years");
            }
            // A date or time is added to as a dateTime, then the date or time is taken from it.
            XPath31DateTime.normalize(d, kx);
            return dateItem(primitive(x.t), d);
        }
        if (op == OP_SUB && isDateOrTime(kx) && kx == ky)
        {
            return durationItem(DAYTIME_DURATION, XPath31DateTime.subtract(x.dt, y.dt, c.implicitTz));
        }
        if (addSub && ((ymX && ymY) || (dtX && dtY)))
        {
            Duration du = XPath31DateTime.duAdd(x.du, op == OP_SUB ? XPath31DateTime.duNeg(y.du) : y.du);
            if (du == null) throw raise("FODT0002", "the result of " + toString(x) + " " + opName(op) + " " + toString(y) + " overflows");
            return durationItem(x.t, du);
        }
        if ((op == OP_MUL || op == OP_DIV) && (ymX || dtX))
        {
            Double factor = durationFactor(c, y);
            if (factor != null) return scaleDuration(x, factor, op == OP_DIV);
        }
        if (op == OP_MUL && (ymY || dtY))
        {
            Double factor = durationFactor(c, x);
            if (factor != null) return scaleDuration(y, factor, false);
        }
        if (op == OP_DIV && ((ymX && ymY) || (dtX && dtY)))
        {
            Dec a = ymX ? XPath31Decimal.fromInt64(x.du.months) : duToDec(x.du);
            Dec b = ymX ? XPath31Decimal.fromInt64(y.du.months) : duToDec(y.du);
            Dec[] r = new Dec[1];
            int st = XPath31Decimal.div(a, b, r);
            if (st == XPath31Decimal.DEC_DIV_ZERO) throw raise("FOAR0001", "division by a zero duration");
            if (st != XPath31Decimal.DEC_OK) throw raise("FOAR0002", "the result of " + toString(x) + " div " + toString(y) + " does not fit");
            return decItem(DECIMAL, r[0]);
        }
        throw raise("XPTY0004", "the operator " + opName(op) + " is not defined for " + typeName(x.t) + " and " + typeName(y.t));
    }

    // xp3_is_temporal
    private static boolean isTemporal(int t)
    {
        return isDate(t) || isDuration(t);
    }

    // xp3_arith
    static Item arith(Ctx c, int op, Item x, Item y)
    {
        if (isTemporal(x.t) || isTemporal(y.t)) return arithTemporal(c, op, x, y);
        x = numericOperand(c, x, op);
        y = numericOperand(c, y, op);
        if (isDecimal(x.t) && isDecimal(y.t)) return arithDecimal(op, x, y);
        // Promote to xs:double, or to xs:float when neither is a double.
        int t = primitive(x.t) == DOUBLE || primitive(y.t) == DOUBLE ? DOUBLE : FLOAT;
        double a = numericValue(x), b = numericValue(y);
        if (t == FLOAT)
        {
            a = (float)a;
            b = (float)b;
        }
        switch (op)
        {
            case OP_ADD: return doubleItem(t, a + b);
            case OP_SUB: return doubleItem(t, a - b);
            case OP_MUL: return doubleItem(t, a * b);
            case OP_DIV: return doubleItem(t, a / b);
            case OP_IDIV:
            {
                if (b == 0) throw raise("FOAR0001", "integer division by zero");
                if (Double.isNaN(a) || Double.isNaN(b) || Double.isInfinite(a)) throw raise("FOAR0002", "idiv of " + doubleToString(a, false));
                double d = t == FLOAT ? (float)(a / b) : a / b;
                Dec q = decFromIntegralDouble(d < 0 ? Math.ceil(d) : Math.floor(d));
                if (q == null) throw raise("FOAR0002", "the result of idiv is too large");
                return decItem(INTEGER, q);
            }
            case OP_MOD: return doubleItem(t, a % b);
            default: return integerItem(0);
        }
    }

    // xp3_eval_arith
    private static Seq evalArith(Ctx c, Ast a, Focus f)
    {
        Item x = atomicOpt(c, a.kids.get(0), f, "left operand");
        if (x == null) return new Seq();
        Item y = atomicOpt(c, a.kids.get(1), f, "right operand");
        if (y == null) return new Seq();
        return seq1(arith(c, a.op, x, y));
    }

    // xp3_eval_unary
    private static Seq evalUnary(Ctx c, Ast a, Focus f)
    {
        Item x = atomicOpt(c, a.kids.get(0), f, "operand");
        if (x == null) return new Seq();
        if (x.t == UNTYPED) x = doubleItem(DOUBLE, untypedToDouble(c.st, x.s));
        if (!isNumeric(x.t)) throw raise("XPTY0004", "the unary " + (a.op == OP_SUB ? "-" : "+") + " is not defined for " + typeName(x.t));
        // The result has the primitive type, or xs:integer for the integer types.
        int t = isInteger(x.t) ? INTEGER : primitive(x.t);
        if (isDecimal(x.t)) return seq1(decItem(t, a.op == OP_ADD ? x.dec : XPath31Decimal.neg(x.dec)));
        return seq1(doubleItem(t, a.op == OP_ADD ? x.d : -x.d));
    }

    /** Compare by code points, the byte order of UTF-8: -1, 0 or 1. */
    static int compareCodePoints(String x, String y)
    {
        int n = Math.min(x.length(), y.length());
        for (int i = 0; i < n; i++)
        {
            char a = x.charAt(i), b = y.charAt(i);
            if (a == b) continue;
            // A surrogate stands for a code point above all the other characters.
            boolean sa = Character.isSurrogate(a), sb = Character.isSurrogate(b);
            if (sa != sb) return sa ? 1 : -1;
            return a < b ? -1 : 1;
        }
        return Integer.compare(x.length(), y.length());
    }

    /** Compare two atomic values that have been prepared for comparison, returns -1, 0, 1 or
        2 for unordered (NaN). */
    // xp3_compare_atomic
    static int compareAtomic(Ctx c, Item x, Item y, int op)
    {
        // Strings compare by codepoints, or by the collation.
        if (isStringlike(x.t) && isStringlike(y.t))
        {
            return c.collation != null ? c.collation.compare(x.s, y.s) : compareCodePoints(x.s, y.s);
        }
        if (isNumeric(x.t) && isNumeric(y.t))
        {
            if (isDecimal(x.t) && isDecimal(y.t)) return XPath31Decimal.cmp(x.dec, y.dec);
            double a = numericValue(x), b = numericValue(y);
            // A decimal compared with a float is promoted to float.
            if (primitive(x.t) != DOUBLE && primitive(y.t) != DOUBLE)
            {
                a = (float)a;
                b = (float)b;
            }
            if (Double.isNaN(a) || Double.isNaN(b)) return 2;
            return a < b ? -1 : (a > b ? 1 : 0);
        }
        int px = primitive(x.t), py = primitive(y.t);
        if (px == BOOLEAN && py == BOOLEAN) return x.b == y.b ? 0 : (x.b ? 1 : -1);
        boolean ordering = op != OP_EQ && op != OP_NE;
        if (px == py && (px == QNAME || px == NOTATION) && !ordering)
        {
            // Equal when the namespace and the local name are, the prefix does not count.
            return sameUri(x.q.uri, y.q.uri) && x.q.local.equals(y.q.local) ? 0 : 1;
        }
        if (px == py && (px == HEX_BINARY || px == BASE64_BINARY))
        {
            return Integer.signum(Arrays.compareUnsigned(x.bin, y.bin));
        }
        int kx = dateKind(x.t);
        if (kx >= 0 && kx == dateKind(y.t) && (!ordering || isDateOrTime(kx)))
        {
            return XPath31DateTime.compare(x.dt, y.dt, c.implicitTz);
        }
        boolean durations = isDuration(x.t) && isDuration(y.t);
        if (durations)
        {
            // All durations compare for equality, only two of the same subtype by order.
            if (!ordering) return x.du.months == y.du.months && XPath31DateTime.duCompareSeconds(x.du, y.du) == 0 ? 0 : 1;
            if (x.t == YEARMONTH_DURATION && y.t == YEARMONTH_DURATION) return Long.compare(x.du.months, y.du.months);
            if (x.t == DAYTIME_DURATION && y.t == DAYTIME_DURATION) return XPath31DateTime.duCompareSeconds(x.du, y.du);
        }
        throw raise("XPTY0004", typeName(x.t) + " and " + typeName(y.t) + " cannot be compared" +
                    (ordering && (px == py || durations) ? " by order" : ""));
    }

    // xp3_comparison_holds
    static boolean comparisonHolds(int r, int op)
    {
        if (r == 2) return op == OP_NE;
        switch (op)
        {
            case OP_EQ: return r == 0;
            case OP_NE: return r != 0;
            case OP_LT: return r < 0;
            case OP_LE: return r <= 0;
            case OP_GT: return r > 0;
            case OP_GE: return r >= 0;
            default: return false;
        }
    }

    /** An untyped value as a string, others as they are. */
    static Item untypedAsString(Item it)
    {
        return it.t == UNTYPED ? stringItem(STRING, it.s) : it;
    }

    // xp3_eval_value_comp
    private static Seq evalValueComp(Ctx c, Ast a, Focus f)
    {
        Item x = atomicOpt(c, a.kids.get(0), f, "left operand");
        if (x == null) return new Seq();
        Item y = atomicOpt(c, a.kids.get(1), f, "right operand");
        if (y == null) return new Seq();
        return seq1(booleanItem(comparisonHolds(compareAtomic(c, untypedAsString(x), untypedAsString(y), a.op), a.op)));
    }

    /** The untyped value u of a general comparison, prepared to be compared with other. */
    private static Item untypedLike(Ctx c, Item u, Item other)
    {
        if (isNumeric(other.t)) return doubleItem(DOUBLE, untypedToDouble(c.st, u.s));
        if (isStringlike(other.t)) return untypedAsString(u);
        return castOrRaise(c.st, u, other.t);
    }

    /** One pair of a general comparison: an untyped value is compared as a string with a
        string or untyped value, as a double with a number, else cast to the other's type. */
    // xp3_general_pair
    private static boolean generalPair(Ctx c, Item x, Item y, int op)
    {
        if (x.t == UNTYPED && y.t == UNTYPED)
        {
            x = untypedAsString(x);
            y = untypedAsString(y);
        }
        else if (x.t == UNTYPED) x = untypedLike(c, x, y);
        else if (y.t == UNTYPED) y = untypedLike(c, y, x);
        return comparisonHolds(compareAtomic(c, x, y, op), op);
    }

    // xp3_eval_general_comp
    private static Seq evalGeneralComp(Ctx c, Ast a, Focus f)
    {
        Seq l = atomize(eval(c, a.kids.get(0), f));
        Seq r = atomize(eval(c, a.kids.get(1), f));
        for (Item x : l.it)
        {
            for (Item y : r.it)
            {
                if (generalPair(c, x, y, a.op)) return seq1(booleanItem(true));
            }
        }
        return seq1(booleanItem(false));
    }

    /** The node of an operand of a node comparison, null for the empty sequence. */
    // xp3_single_node
    private static XmlNode singleNode(Ctx c, Ast a, Focus f)
    {
        Seq s = eval(c, a, f);
        if (s.n() == 0) return null;
        if (s.n() > 1) throw raise("XPTY0004", "a node comparison needs a single node, not " + s.n() + " items");
        if (s.get(0).t != NODE) throw raise("XPTY0004", "a node comparison needs a node, not " + typeName(s.get(0).t));
        return s.get(0).n;
    }

    // xp3_eval_node_comp
    private static Seq evalNodeComp(Ctx c, Ast a, Focus f)
    {
        XmlNode x = singleNode(c, a.kids.get(0), f);
        if (x == null) return new Seq();
        XmlNode y = singleNode(c, a.kids.get(1), f);
        if (y == null) return new Seq();
        int r = compareOrder(x, y);
        return seq1(booleanItem(a.op == OP_IS ? x == y : (a.op == OP_PRECEDES ? r < 0 : r > 0)));
    }

    // xp3_eval_concat
    private static Seq evalConcat(Ctx c, Ast a, Focus f)
    {
        Item x = atomicOpt(c, a.kids.get(0), f, "operand of ||");
        String l = x != null ? toString(x) : "";
        Item y = atomicOpt(c, a.kids.get(1), f, "operand of ||");
        return seq1(stringItem(STRING, y != null ? l + toString(y) : l));
    }

    // xp3_range_bound
    private static long rangeBound(Ctx c, Item it)
    {
        if (it.t == UNTYPED) it = castOrRaise(c.st, it, INTEGER);
        if (!isInteger(it.t)) throw raise("XPTY0004", "the operands of to must be xs:integer, not " + typeName(it.t));
        Long v = XPath31Decimal.toInt64(it.dec);
        if (v == null) throw raise("XPDY0130", "the bound " + toString(it) + " of a range is too large");
        return v;
    }

    // xp3_eval_range
    private static Seq evalRange(Ctx c, Ast a, Focus f)
    {
        Item x = atomicOpt(c, a.kids.get(0), f, "left operand of to");
        if (x == null) return new Seq();
        Item y = atomicOpt(c, a.kids.get(1), f, "right operand of to");
        if (y == null) return new Seq();
        long from = rangeBound(c, x), to = rangeBound(c, y);
        if (from > to) return new Seq();
        // The difference is unsigned.
        if (Long.compareUnsigned(to - from, MAX_RANGE) >= 0) throw raise("XPDY0130", "the range " + from + " to " + to + " is too large");
        return new Seq(new RangeList(from, (int)(to - from) + 1));
    }

    // xp3_nodes_operand
    private static Seq nodesOperand(Ctx c, Ast a, Focus f, String op)
    {
        Seq s = eval(c, a, f);
        for (Item it : s.it)
        {
            if (it.t != NODE) throw raise("XPTY0004", "the operands of " + op + " must be nodes, not " + typeName(it.t));
        }
        return s;
    }

    // xp3_eval_set_op
    private static Seq evalSetOp(Ctx c, Ast a, Focus f)
    {
        String name = a.kind == XA_UNION ? "union" : (a.kind == XA_INTERSECT ? "intersect" : "except");
        Seq l = nodesOperand(c, a.kids.get(0), f, name);
        Seq r = nodesOperand(c, a.kids.get(1), f, name);
        Seq s = new Seq();
        if (a.kind == XA_UNION)
        {
            s.it.addAll(l.it);
            s.it.addAll(r.it);
        }
        else
        {
            // Nodes are the same when they are the same object.
            Set<XmlNode> in = Collections.newSetFromMap(new IdentityHashMap<>());
            for (Item it : r.it) in.add(it.n);
            for (Item it : l.it) if (in.contains(it.n) == (a.kind == XA_INTERSECT)) s.it.add(it);
        }
        sortNodes(s);
        return s;
    }

    /** Evaluate the predicate for each item of s, keep those where it holds. */
    // xp3_apply_predicate
    static Seq applyPredicate(Ctx c, Seq s, Ast pred)
    {
        Seq r = new Seq();
        for (int i = 0; i < s.n(); i++)
        {
            Seq v = eval(c, pred, new Focus(s.get(i), i + 1, s.n()));
            boolean keep;
            if (v.n() == 1 && isDecimal(v.get(0).t)) keep = XPath31Decimal.cmp(v.get(0).dec, XPath31Decimal.fromUint64(i + 1)) == 0;
            else if (v.n() == 1 && isNumeric(v.get(0).t)) keep = v.get(0).d == i + 1;
            else keep = ebv(v);
            if (keep) r.it.add(s.get(i));
        }
        return r;
    }

    // xp3_name_matches
    private static boolean nameMatches(Ast st, XmlNode n)
    {
        if (!st.wildcardLocal && !st.local.equals(XmlDomApi.nodeName(n))) return false;
        return st.wildcardUri || sameUri(st.uri, XmlDomApi.nodeNsUri(n));
    }

    /** document-node(E): a single element child that matches E, and no text children. */
    // xp3_document_matches
    private static boolean documentMatches(Ast elementTest, XmlNode doc)
    {
        int elements = 0;
        boolean ok = false;
        for (XmlNode ch = firstChild(doc); ch != null; ch = nextSibling(ch))
        {
            int k = XmlDomApi.nodeKind(ch);
            if (k == XmlDomApi.TEXT || k == XmlDomApi.CDATA) return false;
            if (k == XmlDomApi.ELEMENT)
            {
                elements++;
                ok = testMatches(elementTest, ch);
            }
        }
        return elements == 1 && ok;
    }

    // xp3_test_matches
    static boolean testMatches(Ast st, XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        if (st.never) return false;
        switch (st.test)
        {
            case TEST_NODE: return true;
            case TEST_TEXT: return k == XmlDomApi.TEXT || k == XmlDomApi.CDATA;
            case TEST_COMMENT: return k == XmlDomApi.COMMENT;
            case TEST_PI: return k == XmlDomApi.PI && (st.local == null || st.local.equals(XmlDomApi.nodeName(n)));
            case TEST_DOCUMENT: return k == XmlDomApi.DOCUMENT && (st.elementTest == null || documentMatches(st.elementTest, n));
            case TEST_NAMESPACE_NODE: return k == XmlDomApi.NAMESPACE;
            case TEST_ELEMENT: return k == XmlDomApi.ELEMENT && nameMatches(st, n);
            case TEST_ATTRIBUTE: return k == XmlDomApi.ATTRIBUTE && nameMatches(st, n);
            case TEST_NAME:
                // The principal node kind is attribute on the attribute axis, else element.
                return k == (st.op == AXIS_ATTRIBUTE ? XmlDomApi.ATTRIBUTE : XmlDomApi.ELEMENT) && nameMatches(st, n);
            default: return false;
        }
    }

    // xp3_visit
    private static void visit(Ast st, Seq out, XmlNode n)
    {
        if (testMatches(st, n)) out.it.add(nodeItem(n));
    }

    // xp3_visit_subtree
    private static void visitSubtree(Ast st, Seq out, XmlNode top, boolean self)
    {
        if (self) visit(st, out, top);
        if (isAttrOrNs(top)) return;
        for (XmlNode d = firstChild(top); d != null; d = nextInSubtree(top, d)) visit(st, out, d);
    }

    /** The nodes of the subtree of top in reverse document order. */
    // xp3_visit_subtree_reverse
    private static void visitSubtreeReverse(Ast st, Seq out, XmlNode top)
    {
        Seq tmp = new Seq();
        visitSubtree(st, tmp, top, true);
        for (int i = tmp.n() - 1; i >= 0; i--) out.it.add(tmp.get(i));
    }

    /** The nodes of the axis from n in axis order (reverse document order for reverse axes). */
    // xp3_axis
    private static Seq axis(Ast st, XmlNode n)
    {
        Seq out = new Seq();
        switch (st.op)
        {
            case AXIS_CHILD:
                for (XmlNode ch = firstChild(n); ch != null; ch = nextSibling(ch)) visit(st, out, ch);
                break;
            case AXIS_DESCENDANT:
                visitSubtree(st, out, n, false);
                break;
            case AXIS_DESCENDANT_OR_SELF:
                visitSubtree(st, out, n, true);
                break;
            case AXIS_SELF:
                visit(st, out, n);
                break;
            case AXIS_ATTRIBUTE:
                if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT)
                {
                    for (XmlAttr at : XmlDomApi.nodeAttrs(n)) visit(st, out, XmlDomApi.attrNode(at));
                }
                break;
            case AXIS_PARENT:
            {
                XmlNode p = parent(n);
                if (p != null) visit(st, out, p);
                break;
            }
            case AXIS_ANCESTOR_OR_SELF:
            case AXIS_ANCESTOR:
                if (st.op == AXIS_ANCESTOR_OR_SELF) visit(st, out, n);
                for (XmlNode p = parent(n); p != null; p = parent(p)) visit(st, out, p);
                break;
            case AXIS_FOLLOWING_SIBLING:
                for (XmlNode s = nextSibling(n); s != null; s = nextSibling(s)) visit(st, out, s);
                break;
            case AXIS_PRECEDING_SIBLING:
                for (XmlNode s = prevSibling(n); s != null; s = prevSibling(s)) visit(st, out, s);
                break;
            case AXIS_FOLLOWING:
            {
                // The children of the element of an attribute follow the attribute.
                XmlNode cur = n;
                if (isAttrOrNs(n))
                {
                    cur = XmlDomApi.nodeParent(n);
                    if (cur == null) break;
                    visitSubtree(st, out, cur, false);
                }
                for (; cur != null; cur = parent(cur))
                {
                    for (XmlNode s = nextSibling(cur); s != null; s = nextSibling(s)) visitSubtree(st, out, s, true);
                }
                break;
            }
            case AXIS_PRECEDING:
                for (XmlNode cur = isAttrOrNs(n) ? XmlDomApi.nodeParent(n) : n; cur != null; cur = parent(cur))
                {
                    for (XmlNode s = prevSibling(cur); s != null; s = prevSibling(s)) visitSubtreeReverse(st, out, s);
                }
                break;
            default:
                break;
        }
        return out;
    }

    // xp3_eval_step
    static Seq evalStep(Ctx c, Ast a, Focus f)
    {
        Item ctx = contextItem(f);
        if (ctx.t != NODE) throw raise("XPTY0020", "the context item of an axis step is not a node but " + typeName(ctx.t));
        Seq s = axis(a, ctx.n);
        for (Ast p : a.kids) s = applyPredicate(c, s, p);
        sortNodes(s);
        return s;
    }

    // xp3_eval_path
    private static Seq evalPath(Ctx c, Ast a, Focus f)
    {
        Seq l = eval(c, a.kids.get(0), f);
        Seq r = new Seq();
        boolean nodes = false, atomics = false;
        for (int i = 0; i < l.n(); i++)
        {
            Item it = l.get(i);
            if (it.t != NODE) throw raise("XPTY0019", "the left side of / is not a node but " + typeName(it.t));
            Seq s = eval(c, a.kids.get(1), new Focus(it, i + 1, l.n()));
            for (Item k : s.it)
            {
                if (k.t == NODE) nodes = true;
                else atomics = true;
            }
            r.it.addAll(s.it);
        }
        if (nodes && atomics) throw raise("XPTY0018", "the result of / mixes nodes and atomic values");
        if (nodes) sortNodes(r);
        return r;
    }

    // xp3_eval_root
    private static Seq evalRoot(Focus f)
    {
        Item ctx = contextItem(f);
        if (ctx.t != NODE) throw raise("XPTY0020", "the context item of / is not a node but " + typeName(ctx.t));
        XmlNode root = root(ctx.n);
        if (XmlDomApi.nodeKind(root) != XmlDomApi.DOCUMENT) throw raise("XPDY0050", "the root of the context node is not a document node");
        return seq1(nodeItem(root));
    }

    // xp3_eval_map
    private static Seq evalMap(Ctx c, Ast a, Focus f)
    {
        Seq l = eval(c, a.kids.get(0), f);
        Seq r = new Seq();
        for (int i = 0; i < l.n(); i++) r.it.addAll(eval(c, a.kids.get(1), new Focus(l.get(i), i + 1, l.n())).it);
        return r;
    }

    // xp3_eval_filter
    private static Seq evalFilter(Ctx c, Ast a, Focus f)
    {
        Seq s = eval(c, a.kids.get(0), f);
        for (int i = 1; i < a.kids.size(); i++) s = applyPredicate(c, s, a.kids.get(i));
        return s;
    }

    // Maps and arrays ///////////////////////////////////////////////////////////////////////

    /** Whether two atomic values are equal by eq, false when they cannot be compared. An
        untyped value compares as a string. NaN equals NaN when nanEqual, as in
        distinct-values and deep-equal. */
    // xp3_atomic_equal
    static boolean atomicEqual(Ctx c, Item x, Item y, boolean nanEqual)
    {
        x = untypedAsString(x);
        y = untypedAsString(y);
        int px = primitive(x.t), py = primitive(y.t);
        boolean comparable = (isStringlike(x.t) && isStringlike(y.t)) ||
            (isNumeric(x.t) && isNumeric(y.t)) ||
            (px == py && (px == BOOLEAN || px == QNAME || px == NOTATION || px == HEX_BINARY || px == BASE64_BINARY)) ||
            (isDate(x.t) && dateKind(x.t) == dateKind(y.t)) ||
            (isDuration(x.t) && isDuration(y.t));
        if (!comparable) return false;
        int r = compareAtomic(c, x, y, OP_EQ);
        if (r == 2) return nanEqual && Double.isNaN(numericValue(x)) && Double.isNaN(numericValue(y));
        return r == 0;
    }

    private static long hashLong(long v, long h)
    {
        for (int i = 0; i < 64; i += 8) h = (h ^ (v >>> i & 0xff)) * 1099511628211L;
        return h;
    }

    private static long hashString(String s, long h)
    {
        for (int i = 0; i < s.length(); i++) h = (h ^ s.charAt(i)) * 1099511628211L;
        return h;
    }

    /** The hash of a map key, the same for keys that are the same key. */
    // xp3_key_hash
    static long keyHash(Item k)
    {
        long h = 0xcbf29ce484222325L;
        if (isStringlike(k.t)) return hashString(k.s, h);
        if (isNumeric(k.t))
        {
            double d = numericValue(k);
            if (Double.isNaN(d)) return 7;
            if (d == 0) d = 0.0; // -0 is the same key as 0.
            return hashLong(Double.doubleToLongBits(d), h);
        }
        if (isDate(k.t))
        {
            h = hashLong(XPath31DateTime.timeline(k.dt, 0), h);
            return hashLong(k.dt.nanos, h) ^ (k.dt.hasTz ? 1 : 0);
        }
        if (isDuration(k.t)) return hashLong(k.du.nanos, hashLong(k.du.seconds, hashLong(k.du.months, h)));
        switch (primitive(k.t))
        {
            case BOOLEAN: return k.b ? 3 : 5;
            case QNAME:
            case NOTATION:
                if (k.q.uri != null) h = hashString(k.q.uri, h);
                return hashString(k.q.local, h);
            case HEX_BINARY:
            case BASE64_BINARY:
                for (byte b : k.bin) h = (h ^ (b & 0xff)) * 1099511628211L;
                return h;
            default: return h;
        }
    }

    /** op:same-key: strings by codepoints, numbers by their exact values (NaN is the same key
        as NaN), dates only when both or neither have a timezone, else like eq. */
    // xp3_same_key
    static boolean sameKey(Ctx c, Item a, Item b)
    {
        if (isStringlike(a.t) || isStringlike(b.t)) return isStringlike(a.t) && isStringlike(b.t) && a.s.equals(b.s);
        if (isNumeric(a.t) && isNumeric(b.t))
        {
            boolean da = isDecimal(a.t), db = isDecimal(b.t);
            if (da && db) return XPath31Decimal.cmp(a.dec, b.dec) == 0;
            if (!da && !db) return (Double.isNaN(a.d) && Double.isNaN(b.d)) || a.d == b.d;
            double d = da ? b.d : a.d;
            Dec[] x = new Dec[1];
            if (Double.isNaN(d) || Double.isInfinite(d) || XPath31Decimal.fromDouble(d, x) != XPath31Decimal.DEC_OK) return false;
            return XPath31Decimal.cmp(x[0], da ? a.dec : b.dec) == 0;
        }
        if (isDate(a.t) && isDate(b.t) && a.dt.hasTz != b.dt.hasTz) return false;
        return atomicEqual(c, a, b, true);
    }

    /** A map with the entries of m, to be changed with mapSet and mapDrop. */
    // xp3_map_share
    static XMap mapShare(XMap m)
    {
        XMap r = new XMap();
        r.root = m.root;
        r.n = m.n;
        r.nextNumber = m.nextNumber;
        r.keyType = m.keyType;
        r.valueType = m.valueType;
        r.minItems = m.minItems;
        r.maxItems = m.maxItems;
        return r;
    }

    /** The hash of the key with all bits mixed, the trie uses a few of them at a time. */
    // xp3_map_hash
    private static long mapHash(Item key)
    {
        long h = keyHash(key);
        h = (h ^ (h >>> 30)) * 0xBF58476D1CE4E5B9L;
        h = (h ^ (h >>> 27)) * 0x94D049BB133111EBL;
        return h ^ (h >>> 31);
    }

    // xp3_map_bit
    private static int mapBit(long hash, int depth)
    {
        return 1 << ((int)(hash >>> (depth * MAP_BITS)) & ((1 << MAP_BITS) - 1));
    }

    /** The entry of the key, or null. */
    // xp3_map_find
    static MapEntry mapFind(Ctx c, XMap m, Item key)
    {
        long hash = mapHash(key);
        MapNode node = m.root;
        for (int depth = 0; node != null && depth < MAP_LEVELS; depth++)
        {
            int bit = mapBit(hash, depth);
            if ((node.used & bit) == 0) return null;
            Object s = node.slots[Integer.bitCount(node.used & (bit - 1))];
            if (s instanceof MapEntry e) return e.hash == hash && sameKey(c, e.key, key) ? e : null;
            node = (MapNode)s;
        }
        if (node == null) return null;
        for (Object s : node.slots) if (sameKey(c, ((MapEntry)s).key, key)) return (MapEntry)s;
        return null;
    }

    /** The node, or a copy of it, that the map m that is being built can change. It gets a
        free slot at gap, or is without the slot skip, when they are not -1. */
    // xp3_map_own
    private static MapNode mapOwn(XMap m, MapNode node, int gap, int skip)
    {
        MapNode r = node;
        if (node == null || node.owner != m)
        {
            r = new MapNode();
            r.owner = m;
            if (node != null) r.used = node.used;
        }
        else if (gap < 0 && skip < 0) return r;
        Object[] from = node != null ? node.slots : NO_SLOTS;
        Object[] to = new Object[from.length + (gap >= 0 ? 1 : 0) - (skip >= 0 ? 1 : 0)];
        int k = 0;
        for (int i = 0; i < from.length; i++)
        {
            if (i == gap) k++;
            if (i != skip) to[k++] = from[i];
        }
        r.slots = to;
        return r;
    }

    /** Put the entry into the node (null for none) at the depth, returns the node to use instead.
        When the key is there, the new entry gets the number of the old one. */
    // xp3_map_insert
    private static MapNode mapInsert(Ctx c, XMap m, MapNode node, int depth, MapEntry e)
    {
        int i = 0;
        if (depth == MAP_LEVELS)
        {
            int num = node != null ? node.slots.length : 0;
            while (i < num && !sameKey(c, ((MapEntry)node.slots[i]).key, e.key)) i++;
            if (i == num)
            {
                node = mapOwn(m, node, i, -1);
                m.n++;
            }
            else
            {
                e.number = ((MapEntry)node.slots[i]).number;
                node = mapOwn(m, node, -1, -1);
            }
            node.slots[i] = e;
            return node;
        }
        int bit = mapBit(e.hash, depth);
        if (node != null) i = Integer.bitCount(node.used & (bit - 1));
        if (node == null || (node.used & bit) == 0)
        {
            node = mapOwn(m, node, i, -1);
            node.used |= bit;
            node.slots[i] = e;
            m.n++;
            return node;
        }
        node = mapOwn(m, node, -1, -1);
        if (node.slots[i] instanceof MapNode kid) node.slots[i] = mapInsert(c, m, kid, depth + 1, e);
        else
        {
            MapEntry old = (MapEntry)node.slots[i];
            if (old.hash == e.hash && sameKey(c, old.key, e.key))
            {
                e.number = old.number;
                node.slots[i] = e;
            }
            else
            {
                // Both move to a new node, where the old one counts as new.
                MapNode kid = mapInsert(c, m, null, depth + 1, old);
                m.n--;
                node.slots[i] = mapInsert(c, m, kid, depth + 1, e);
            }
        }
        return node;
    }

    /** Remove the key from the node at the depth, returns the node to use instead, null when it
        has no more slots. */
    // xp3_map_remove
    private static MapNode mapRemove(Ctx c, XMap m, MapNode node, int depth, long hash, Item key)
    {
        int i = 0, bit = 0;
        if (depth == MAP_LEVELS)
        {
            while (!sameKey(c, ((MapEntry)node.slots[i]).key, key)) i++;
        }
        else
        {
            bit = mapBit(hash, depth);
            i = Integer.bitCount(node.used & (bit - 1));
            if (node.slots[i] instanceof MapNode n)
            {
                MapNode kid = mapRemove(c, m, n, depth + 1, hash, key);
                if (kid != null)
                {
                    node = mapOwn(m, node, -1, -1);
                    node.slots[i] = kid;
                    return node;
                }
            }
        }
        if (node.slots.length == 1) return null;
        node = mapOwn(m, node, -1, i);
        node.used &= ~bit;
        return node;
    }

    /** Add an entry to the map m that is being built. When it has the key, the new key and value
        replace the old ones in the same place, the type of the key may differ, eg 1 and 1.0. */
    // xp3_map_set
    static void mapSet(Ctx c, XMap m, Item key, Seq value)
    {
        MapEntry e = new MapEntry();
        e.key = key;
        e.value = value;
        e.hash = mapHash(key);
        e.number = m.nextNumber++;
        int n = value.n();
        if (m.n == 0)
        {
            m.keyType = key.t;
            m.minItems = n;
            m.maxItems = 0;
        }
        if (n > 0 && m.maxItems == 0) m.valueType = value.get(0).t;
        if (m.keyType != key.t) m.keyType = MIXED;
        for (int i = 0; i < n && m.valueType != MIXED; i++)
        {
            if (m.valueType != value.get(i).t) m.valueType = MIXED;
        }
        m.minItems = Math.min(m.minItems, n);
        m.maxItems = Math.max(m.maxItems, n);
        m.root = mapInsert(c, m, m.root, 0, e);
        m.order = null;
    }

    /** Remove the key, if it is there, from the map m that is being built. */
    // xp3_map_drop
    static void mapDrop(Ctx c, XMap m, Item key)
    {
        if (mapFind(c, m, key) == null) return;
        m.root = mapRemove(c, m, m.root, 0, mapHash(key), key);
        m.n--;
        m.order = null;
    }

    // xp3_map_collect
    private static int mapCollect(MapNode node, MapEntry[] out, int n)
    {
        for (Object s : node.slots)
        {
            if (s instanceof MapNode k) n = mapCollect(k, out, n);
            else out[n++] = (MapEntry)s;
        }
        return n;
    }

    /** The entries of the map in order, m.n of them. */
    // xp3_map_entries
    static MapEntry[] mapEntries(XMap m)
    {
        if (m.order == null)
        {
            MapEntry[] order = new MapEntry[m.n];
            if (m.n > 0) mapCollect(m.root, order, 0);
            Arrays.sort(order, (x, y) -> Long.compare(x.number, y.number));
            m.order = order;
        }
        return m.order;
    }

    // xp3_map_item
    static Item mapItem(XMap m)
    {
        Item it = new Item(MAP);
        it.f = m;
        return it;
    }

    // xp3_array_item, the array is never changed after this.
    static Item arrayItem(Seq[] members)
    {
        Item it = new Item(ARRAY);
        it.f = members;
        return it;
    }

    // URI references ///////////////////////////////////////////////////////////////////////

    private static boolean isAlpha(char ch)
    {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    }

    // The index of the first of the characters in s from start, or the length.
    private static int span(String s, int start, String chars)
    {
        int i = start;
        while (i < s.length() && chars.indexOf(s.charAt(i)) < 0) i++;
        return i;
    }

    /** The parts of a URI reference (RFC 3986 section 3 and appendix B), null when a part is
        absent, the path is never null (Xp3Uri). */
    private static final class Uri
    {
        String scheme, authority, path, query, fragment;

        Uri()
        {
        }

        // xp3_uri_split
        Uri(String s)
        {
            int p = 0, q = 0;
            if (!s.isEmpty() && isAlpha(s.charAt(0)))
            {
                while (q < s.length() && (isAlpha(s.charAt(q)) || isDigit(s.charAt(q)) || "+-.".indexOf(s.charAt(q)) >= 0)) q++;
                if (q < s.length() && s.charAt(q) == ':')
                {
                    scheme = s.substring(0, q);
                    p = q + 1;
                }
            }
            if (s.startsWith("//", p))
            {
                q = span(s, p + 2, "/?#");
                authority = s.substring(p + 2, q);
                p = q;
            }
            q = span(s, p, "?#");
            path = s.substring(p, q);
            p = q;
            if (s.startsWith("?", p))
            {
                q = span(s, p + 1, "#");
                query = s.substring(p + 1, q);
                p = q;
            }
            if (s.startsWith("#", p)) fragment = s.substring(p + 1);
        }

        // xp3_uri_join
        @Override
        public String toString()
        {
            return (scheme != null ? scheme + ":" : "") + (authority != null ? "//" + authority : "") + path +
                (query != null ? "?" + query : "") + (fragment != null ? "#" + fragment : "");
        }
    }

    /** Whether s is a URI reference: no spaces or control characters, no invalid %
        escape, a scheme that starts with a letter. */
    // xp3_uri_valid
    static boolean uriValid(String s)
    {
        for (int i = 0; i < s.length(); i++)
        {
            char ch = s.charAt(i);
            if (ch <= ' ' || ch == 0x7F || "<>\"{}|\\^`".indexOf(ch) >= 0) return false;
            if (ch == '%' && !(i + 2 < s.length() && hexDigit(s.charAt(i + 1)) >= 0 && hexDigit(s.charAt(i + 2)) >= 0)) return false;
        }
        int colon = s.indexOf(':');
        if (colon >= 0 && colon < span(s, 0, "/?#"))
        {
            if (colon == 0 || !isAlpha(s.charAt(0))) return false;
            for (int i = 0; i < colon; i++)
            {
                char ch = s.charAt(i);
                if (!isAlpha(ch) && !isDigit(ch) && ch != '+' && ch != '-' && ch != '.') return false;
            }
        }
        return s.indexOf('#') == s.lastIndexOf('#');
    }

    // xp3_uri_absolute
    static boolean uriAbsolute(String s)
    {
        int colon = s.indexOf(':');
        return colon > 0 && colon < span(s, 0, "/?#") && isAlpha(s.charAt(0));
    }

    /** Remove the dot segments of a path (RFC 3986 section 5.2.4). */
    // xp3_uri_remove_dots
    private static String uriRemoveDots(String in)
    {
        StringBuilder out = new StringBuilder();
        int p = 0;
        while (p < in.length())
        {
            String rest = in.substring(p);
            if (rest.startsWith("../")) p += 3;
            else if (rest.startsWith("./") || rest.startsWith("/./")) p += 2;
            else if (rest.equals("/."))
            {
                out.append('/');
                break;
            }
            else if (rest.startsWith("/../") || rest.equals("/.."))
            {
                p += 3;
                out.setLength(Math.max(out.lastIndexOf("/"), 0));
                if (rest.length() == 3)
                {
                    out.append('/');
                    break;
                }
            }
            else if (rest.equals(".") || rest.equals("..")) break;
            else
            {
                int end = span(in, p + (in.charAt(p) == '/' ? 1 : 0), "/");
                out.append(in, p, end);
                p = end;
            }
        }
        return out.toString();
    }

    /** Resolve the reference rel against the absolute URI base (RFC 3986 section 5.2.2). */
    // xp3_uri_resolve
    static String uriResolve(String rel, String base)
    {
        Uri r = new Uri(rel), b = new Uri(base), t = new Uri();
        t.fragment = r.fragment;
        t.query = r.query;
        if (r.scheme != null || r.authority != null)
        {
            t.scheme = r.scheme != null ? r.scheme : b.scheme;
            t.authority = r.authority;
            t.path = uriRemoveDots(r.path);
            return t.toString();
        }
        t.scheme = b.scheme;
        t.authority = b.authority;
        if (r.path.isEmpty())
        {
            t.path = b.path;
            if (r.query == null) t.query = b.query;
        }
        else if (r.path.charAt(0) == '/') t.path = uriRemoveDots(r.path);
        // Merge (section 5.2.3).
        else if (b.authority != null && b.path.isEmpty()) t.path = uriRemoveDots("/" + r.path);
        else t.path = uriRemoveDots(b.path.substring(0, b.path.lastIndexOf('/') + 1) + r.path);
        return t.toString();
    }

    // Function items ////////////////////////////////////////////////////////////////////////

    // xp3_function_arity
    static int functionArity(Item fi)
    {
        return fi.t == FUNCTION ? fi.fn().arity : 1;
    }

    // xp3_new_fn
    private static Fn newFn(Ctx c, int kind, int arity)
    {
        Fn fn = new Fn();
        fn.kind = kind;
        fn.arity = arity;
        fn.st = c.st;
        fn.host = c.host;
        return fn;
    }

    // xp3_function_item
    private static Item functionItem(Fn fn)
    {
        Item it = new Item(FUNCTION);
        it.f = fn;
        return it;
    }

    // xp3_new_seqtype
    static SeqType newSeqtype(int kind, int atomic, char occurrence)
    {
        SeqType st = new SeqType();
        st.kind = kind;
        st.atomic = atomic;
        st.occurrence = occurrence;
        return st;
    }

    // xp3_occurrence_allows
    static boolean occurrenceAllows(char occurrence, int n)
    {
        switch (occurrence)
        {
            case '?': return n <= 1;
            case '*': return true;
            case '+': return n >= 1;
            default: return n == 1;
        }
    }

    /** Whether every sequence that the occurrence a allows is allowed by b. */
    // xp3_occurrence_subtype
    private static boolean occurrenceSubtype(char a, char b)
    {
        return b == '*' || a == b || ((b == '?' || b == '+') && a == 0);
    }

    // The types of the signatures do not depend on an evaluation and are never changed, so all share them.
    private static final Map<String, SeqType> SIGNATURE_TYPES = new ConcurrentHashMap<>();

    /** The sequence type of the text of a signature (XPath31Signatures), parsed with the
        grammar of the expressions the first time. */
    // xp3_signature_type
    private static SeqType signatureType(String text)
    {
        // The result type none of fn:error is not a type of XPath 3.1 (it comes from the
        // Formal Semantics), it is item()* (null) as in Saxon.
        if (text.equals("none")) return null;
        SeqType t = SIGNATURE_TYPES.get(text);
        if (t == null)
        {
            t = compileType(text, null).type;
            SIGNATURE_TYPES.put(text, t);
        }
        return t;
    }

    // xp3_host_param_type
    private static SeqType hostParamType(HostFunction hf, int i)
    {
        return hf.paramTypes != null && hf.paramTypes[i] != null ? hf.paramTypes[i].type : null;
    }

    /** The parameter types and last the result type of a function item, null for item()*. Built-in
        functions have the signatures of F&amp;O 3.1 (XPath31Signatures). */
    // xp3_signature
    private static SeqType[] signature(Item fi)
    {
        Fn fn = fi.fn();
        SeqType[] r = new SeqType[fn.arity + 1];
        switch (fn.kind)
        {
            case FI_INLINE:
                for (int i = 0; i < fn.arity; i++) r[i] = fn.def.paramTypes.get(i);
                r[fn.arity] = fn.def.seqtype;
                return r;
            case FI_BUILTIN:
            {
                XPath31Signatures.Signature sig = XPath31Signatures.lookup(fn.prefix, fn.local, fn.arity);
                if (sig == null) throw notImplemented("the signature of " + fn.prefix + ":" + fn.local + "#" + fn.arity);
                // A variadic function (fn:concat) repeats its last parameter.
                for (int i = 0; i < fn.arity; i++) r[i] = signatureType(sig.params[Math.min(i, sig.arity - 1)]);
                r[fn.arity] = signatureType(sig.ret);
                return r;
            }
            case FI_HOST:
                for (int i = 0; i < fn.arity; i++) r[i] = hostParamType(fn.def.host, i);
                r[fn.arity] = fn.def.host.resultType != null ? fn.def.host.resultType.type : null;
                return r;
            case FI_CONSTRUCTOR:
                r[0] = newSeqtype(ST_ATOMIC, ANY_ATOMIC, '?');
                // xs:NMTOKENS#1 and the other list constructors return a sequence of the item type.
                r[1] = newSeqtype(ST_ATOMIC, fn.def.type, fn.def.list ? '*' : '?');
                return r;
            case FI_RANDOM:
                // next is function() as map(xs:string, item()), permute function(item()*) as item()*.
                if (fn.arity == 0)
                {
                    r[0] = newSeqtype(ST_MAP, STRING, (char)0);
                    r[0].ret = newSeqtype(ST_ITEM, 0, (char)0);
                }
                return r;
            default:
            {
                SeqType[] base = signature(fn.base);
                int j = 0;
                for (int i = 0; i < fn.args.length; i++) if (fn.args[i] == null) r[j++] = base[i];
                r[j] = base[base.length - 1];
                return r;
            }
        }
    }

    // xp3_map_node_matches
    private static boolean mapNodeMatches(Ctx c, int key, SeqType value, MapNode node)
    {
        for (Object s : node.slots)
        {
            if (s instanceof MapNode k)
            {
                if (!mapNodeMatches(c, key, value, k)) return false;
            }
            else
            {
                MapEntry e = (MapEntry)s;
                if (!derivesFrom(e.key.t, key) || !seqMatches(c, value, e.value)) return false;
            }
        }
        return true;
    }

    /** Whether the keys of the map have the atomic type and the values the sequence type. A map
        that grows by one entry at a time is often tested for each of them, so this only looks at
        the entries when what the map knows about them does not answer it. */
    // xp3_map_matches
    private static boolean mapMatches(Ctx c, int key, SeqType value, XMap m)
    {
        if (m.n == 0) return true;
        boolean keys = m.keyType != MIXED && derivesFrom(m.keyType, key);
        boolean items = value.kind == ST_ITEM || m.maxItems == 0;
        int t = m.valueType;
        if (!items && t != MIXED)
        {
            items = (value.kind == ST_ATOMIC && isAtomic(t) && derivesFrom(t, value.atomic)) ||
                (value.kind == ST_NODE && t == NODE && value.test.test == TEST_NODE) ||
                (value.kind == ST_MAP && t == MAP && value.any) ||
                (value.kind == ST_ARRAY && t == ARRAY && value.any);
        }
        if (keys && items && occurrenceAllows(value.occurrence, m.minItems) && occurrenceAllows(value.occurrence, m.maxItems)) return true;
        return mapNodeMatches(c, key, value, m.root);
    }

    private static boolean membersMatch(Ctx c, SeqType st, Seq[] members)
    {
        for (Seq m : members) if (!seqMatches(c, st, m)) return false;
        return true;
    }

    /** Whether the item matches a typed function test. A map is a function of one atomic
        value that gives the value of the key or the empty sequence, an array one of an
        integer that gives a member. */
    // xp3_function_matches
    private static boolean functionMatches(Ctx c, SeqType st, Item it)
    {
        if (functionArity(it) != st.params.size()) return false;
        if (it.t == MAP || it.t == ARRAY)
        {
            boolean map = it.t == MAP;
            SeqType key = newSeqtype(ST_ATOMIC, map ? ANY_ATOMIC : INTEGER, (char)0);
            if (!seqtypeSubtype(st.params.get(0), key)) return false;
            if (map && !occurrenceAllows(st.ret.occurrence, 0) && st.ret.kind != ST_EMPTY) return false;
            return map ? mapMatches(c, ANY_ATOMIC, st.ret, it.map()) : membersMatch(c, st.ret, it.members());
        }
        SeqType[] sig = signature(it);
        for (int i = 0; i < st.params.size(); i++)
        {
            // A parameter of the function must accept every value of the parameter of the test.
            if (sig[i] != null && !seqtypeSubtype(st.params.get(i), sig[i])) return false;
        }
        SeqType ret = sig[sig.length - 1];
        if (ret == null) return st.ret.kind == ST_ITEM && st.ret.occurrence == '*';
        return seqtypeSubtype(ret, st.ret);
    }

    // xp3_item_matches
    static boolean itemMatches(Ctx c, SeqType st, Item it)
    {
        switch (st.kind)
        {
            case ST_ITEM: return true;
            case ST_ATOMIC: return isAtomic(it.t) && derivesFrom(it.t, st.atomic);
            case ST_NODE: return it.t == NODE && testMatches(st.test, it.n);
            case ST_FUNCTION: return isFunctionItem(it.t) && (st.any || functionMatches(c, st, it));
            case ST_MAP: return it.t == MAP && (st.any || mapMatches(c, st.atomic, st.ret, it.map()));
            case ST_ARRAY: return it.t == ARRAY && (st.any || membersMatch(c, st.ret, it.members()));
            default: return false;
        }
    }

    // xp3_seq_matches
    static boolean seqMatches(Ctx c, SeqType st, Seq s)
    {
        if (st.kind == ST_EMPTY) return s.n() == 0;
        if (!occurrenceAllows(st.occurrence, s.n())) return false;
        for (Item it : s.it) if (!itemMatches(c, st, it)) return false;
        return true;
    }

    /** Whether the item type of a is the same as or derived from the one of b. */
    // xp3_itemtype_subtype
    private static boolean itemtypeSubtype(SeqType a, SeqType b)
    {
        switch (b.kind)
        {
            case ST_ITEM: return true;
            case ST_ATOMIC:
                return a.kind == ST_ATOMIC && (a.atomic == b.atomic || b.atomic == ANY_ATOMIC ||
                                               (a.atomic < ANY_ATOMIC && derivesFrom(a.atomic, b.atomic)));
            case ST_NODE:
                if (a.kind != ST_NODE) return false;
                if (b.test.test == TEST_NODE) return true;
                if (a.test.test != b.test.test || (b.test.hasTypeName && !a.test.hasTypeName)) return false;
                if (b.test.wildcardLocal && b.test.wildcardUri) return true;
                return a.test.wildcardLocal == b.test.wildcardLocal && sameUri(a.test.local, b.test.local) && sameUri(a.test.uri, b.test.uri);
            case ST_FUNCTION:
            {
                if (a.kind != ST_FUNCTION && a.kind != ST_MAP && a.kind != ST_ARRAY) return false;
                if (b.any) return true;
                if (a.kind == ST_FUNCTION)
                {
                    if (a.any || a.params.size() != b.params.size()) return false;
                    for (int i = 0; i < b.params.size(); i++) if (!seqtypeSubtype(b.params.get(i), a.params.get(i))) return false;
                    return seqtypeSubtype(a.ret, b.ret);
                }
                if (b.params.size() != 1) return false;
                // map(K, V) is a function(xs:anyAtomicType) as V?, array(T) a function(xs:integer) as T.
                boolean map = a.kind == ST_MAP;
                if (!seqtypeSubtype(b.params.get(0), newSeqtype(ST_ATOMIC, map ? ANY_ATOMIC : INTEGER, (char)0))) return false;
                SeqType val = a.any ? newSeqtype(ST_ITEM, 0, '*') : a.ret;
                if (map && !a.any)
                {
                    SeqType opt = newSeqtype(val.kind, val.atomic, val.occurrence);
                    opt.test = val.test;
                    opt.any = val.any;
                    opt.params.addAll(val.params);
                    opt.ret = val.ret;
                    if (opt.occurrence == 0) opt.occurrence = '?';
                    else if (opt.occurrence == '+') opt.occurrence = '*';
                    val = opt;
                }
                return seqtypeSubtype(val, b.ret);
            }
            case ST_MAP:
                if (a.kind != ST_MAP) return false;
                if (b.any) return true;
                return !a.any && (a.atomic == b.atomic || derivesFrom(a.atomic, b.atomic)) && seqtypeSubtype(a.ret, b.ret);
            case ST_ARRAY:
                if (a.kind != ST_ARRAY) return false;
                return b.any || (!a.any && seqtypeSubtype(a.ret, b.ret));
            default: return false;
        }
    }

    // xp3_seqtype_subtype
    private static boolean seqtypeSubtype(SeqType a, SeqType b)
    {
        if (b == null) return true;
        if (a == null) return b.kind == ST_ITEM && b.occurrence == '*';
        if (a.kind == ST_EMPTY) return b.kind == ST_EMPTY || b.occurrence == '?' || b.occurrence == '*';
        if (b.kind == ST_EMPTY) return false;
        return occurrenceSubtype(a.occurrence, b.occurrence) && itemtypeSubtype(a, b);
    }

    /** The function conversion rules (XPath 3.1 3.1.5.2): atomization, untyped values cast to
        the expected atomic type, numeric and URI promotion; a function only needs the arity of
        a typed function test. XPTY0004 when the value does not match. */
    // xp3_coerce
    static Seq coerce(Ctx c, Seq s, SeqType st, String what)
    {
        if (st == null) return s;
        if (st.kind == ST_ATOMIC)
        {
            s = atomize(s);
            Seq r = new Seq();
            int t = st.atomic;
            for (Item it : s.it)
            {
                if (it.t == UNTYPED && t != ANY_ATOMIC && t != UNTYPED) it = castOrRaise(c.st, it, t == NUMERIC ? DOUBLE : t);
                else if (isNumeric(it.t) && !derivesFrom(it.t, t) && (t == DOUBLE || (t == FLOAT && isDecimal(it.t))))
                {
                    it = doubleItem(t, numericValue(it));
                }
                else if (it.t == ANYURI && t == STRING) it = stringItem(STRING, it.s);
                r.it.add(it);
            }
            s = r;
        }
        boolean ok = st.kind == ST_EMPTY ? s.n() == 0 : occurrenceAllows(st.occurrence, s.n());
        for (int i = 0; ok && i < s.n(); i++)
        {
            Item it = s.get(i);
            if (st.kind == ST_FUNCTION && !st.any) ok = isFunctionItem(it.t) && functionArity(it) == st.params.size();
            else ok = itemMatches(c, st, it);
        }
        if (!ok)
        {
            if (s.n() == 1) throw raise("XPTY0004", "the " + what + " is " + typeName(s.get(0).t) + ", which does not match the declared type");
            throw raise("XPTY0004", "the " + what + " is a sequence of " + s.n() + " items, which does not match the declared type");
        }
        return s;
    }

    /** The single atomic key of a lookup or a map function. */
    // xp3_single_key
    static Item singleKey(Seq s, String what)
    {
        s = atomize(s);
        if (s.n() != 1) throw raise("XPTY0004", "the " + what + " is a sequence of " + s.n() + " items, not one atomic value");
        return s.get(0);
    }

    /** The member at the position of an array, FOAY0001 when it is out of bounds. */
    // xp3_array_member
    private static Seq arrayMember(Ctx c, Seq[] a, Item pos)
    {
        if (pos.t == UNTYPED) pos = castOrRaise(c.st, pos, INTEGER);
        if (!isInteger(pos.t)) throw raise("XPTY0004", "an array position is an xs:integer, not " + typeName(pos.t));
        long p = position(pos.dec);
        if (p < 1 || p > a.length) throw raise("FOAY0001", "the array of size " + a.length + " has no member " + toString(pos));
        return a[(int)p - 1];
    }

    // xp3_call_function
    static Seq callFunction(Ctx c, Item fi, Seq... args)
    {
        if (!isFunctionItem(fi.t)) throw raise("XPTY0004", typeName(fi.t) + " is not a function");
        int arity = functionArity(fi);
        int n = args.length;
        if (n != arity) throw raise("XPTY0004", "the function takes " + arity + " argument" + (arity == 1 ? "" : "s") + ", not " + n);
        if (++c.depth > MAX_DEPTH) throw raise("XPDY0130", "the function calls nest too deeply");
        Seq r;
        if (fi.t == MAP)
        {
            MapEntry e = mapFind(c, fi.map(), singleKey(args[0], "key"));
            r = e != null ? e.value : new Seq();
        }
        else if (fi.t == ARRAY) r = arrayMember(c, fi.members(), singleKey(args[0], "position"));
        else
        {
            // An error ends the whole evaluation, so the context is only put back after a value.
            Fn fn = fi.fn();
            Static before = c.st;
            Host hostBefore = c.host;
            c.st = fn.st;
            if (fn.host != null) c.host = fn.host;
            c.collation = c.st.defaultCollation;
            switch (fn.kind)
            {
                case FI_INLINE:
                {
                    Ast d = fn.def;
                    Seq[] frame = new Seq[Math.max(d.numSlots, n)];
                    for (int i = 0; i < n; i++) frame[i] = coerce(c, args[i], d.paramTypes.get(i), "argument");
                    Seq[] savedVars = c.vars, savedClosure = c.closure;
                    c.vars = frame;
                    c.closure = fn.closure;
                    // The body has no focus.
                    r = eval(c, d.kids.get(0), new Focus(null, 0, 0));
                    c.vars = savedVars;
                    c.closure = savedClosure;
                    r = coerce(c, r, d.seqtype, "result of the function");
                    break;
                }
                case FI_PARTIAL:
                {
                    Seq[] all = new Seq[fn.args.length];
                    int j = 0;
                    for (int i = 0; i < all.length; i++) all[i] = fn.args[i] != null ? fn.args[i] : args[j++];
                    r = callFunction(c, fn.base, all);
                    break;
                }
                case FI_RANDOM:
                    r = randomCall(c, fn, args);
                    break;
                default:
                {
                    // A copy of the call with the values as arguments, in the focus of the reference.
                    Ast call = fn.def.copyCall();
                    call.dynamic = true;
                    for (Seq v : args)
                    {
                        Ast k = new Ast(XA_VALUE);
                        k.value = v;
                        call.kids.add(k);
                    }
                    r = eval(c, call, fn.focus);
                    break;
                }
            }
            c.st = before;
            c.host = hostBefore;
            c.collation = c.st.defaultCollation;
        }
        c.depth--;
        return r;
    }

    /** function ($p) { body }: a function item with the values of the captured variables. */
    // xp3_eval_inline
    private static Seq evalInline(Ctx c, Ast a, Focus f)
    {
        Fn fn = newFn(c, FI_INLINE, a.paramTypes.size());
        fn.def = a;
        fn.closure = new Seq[a.captures.size()];
        for (int k = 0; k < fn.closure.length; k++) fn.closure[k] = eval(c, a.captures.get(k), f);
        return seq1(functionItem(fn));
    }

    /** A function item of a built-in or constructor function, ref is the function reference. */
    // xp3_builtin_item
    private static Item builtinItem(Ctx c, Ast ref, Focus f)
    {
        Fn fn = newFn(c, ref.call.kind == XA_CAST ? FI_CONSTRUCTOR : ref.call.kind == XA_HOST_CALL ? FI_HOST : FI_BUILTIN, ref.arity);
        fn.def = ref.call;
        fn.uri = ref.uri;
        fn.prefix = ref.prefix;
        fn.local = ref.local;
        // A context dependent function, eg fn:position#0, uses the focus of the reference.
        fn.focus = f;
        return functionItem(fn);
    }

    // xp3_eval_dynamic_call
    private static Seq evalDynamicCall(Ctx c, Ast a, Focus f)
    {
        Seq fs = eval(c, a.kids.get(0), f);
        if (fs.n() != 1 || !isFunctionItem(fs.get(0).t))
        {
            throw raise("XPTY0004", "a dynamic call needs one function item, not " + (fs.n() == 1 ? typeName(fs.get(0).t) : "a sequence"));
        }
        Item fi = fs.get(0);
        int n = a.kids.size() - 1;
        Seq[] args = new Seq[n];
        int holes = 0;
        for (int i = 0; i < n; i++)
        {
            Ast k = a.kids.get(i + 1);
            if (k.kind == XA_PLACEHOLDER) holes++;
            else args[i] = eval(c, k, f);
        }
        if (holes == 0) return callFunction(c, fi, args);
        // A partial application: a function of the arguments that are placeholders.
        if (functionArity(fi) != n) throw raise("XPTY0004", "the function takes " + functionArity(fi) + " arguments, not " + n);
        Fn fn = newFn(c, FI_PARTIAL, holes);
        fn.base = fi;
        fn.args = args;
        return seq1(functionItem(fn));
    }

    /** E?K and ?K: the values of keys in maps, members of arrays. */
    // xp3_eval_lookup
    private static Seq evalLookup(Ctx c, Ast a, Focus f)
    {
        Seq base = a.kids.get(0) != null ? eval(c, a.kids.get(0), f) : seq1(contextItem(f));
        Seq keys = a.wildcardLocal ? new Seq() : atomize(eval(c, a.kids.get(1), f));
        Seq r = new Seq();
        for (Item it : base.it)
        {
            if (it.t == MAP)
            {
                if (a.wildcardLocal) for (MapEntry e : mapEntries(it.map())) r.it.addAll(e.value.it);
                for (Item k : keys.it)
                {
                    MapEntry e = mapFind(c, it.map(), k);
                    if (e != null) r.it.addAll(e.value.it);
                }
            }
            else if (it.t == ARRAY)
            {
                if (a.wildcardLocal) for (Seq m : it.members()) r.it.addAll(m.it);
                for (Item k : keys.it)
                {
                    if (!isInteger(k.t)) throw raise("XPTY0004", "an array is looked up with an xs:integer, not " + typeName(k.t));
                    r.it.addAll(arrayMember(c, it.members(), k).it);
                }
            }
            else throw raise("XPTY0004", "the lookup operator ? needs a map or an array, not " + typeName(it.t));
        }
        return r;
    }

    // xp3_eval_map_constructor
    private static Seq evalMapConstructor(Ctx c, Ast a, Focus f)
    {
        XMap m = new XMap();
        for (int i = 0; i + 1 < a.kids.size(); i += 2)
        {
            Item key = singleKey(eval(c, a.kids.get(i), f), "key of a map constructor");
            if (mapFind(c, m, key) != null) throw raise("XQDY0137", "the key " + toString(key) + " occurs twice in the map constructor");
            mapSet(c, m, key, eval(c, a.kids.get(i + 1), f));
        }
        return seq1(mapItem(m));
    }

    // xp3_eval_array_constructor
    private static Seq evalArrayConstructor(Ctx c, Ast a, Focus f)
    {
        Seq[] m;
        if (a.kind == XA_SQUARE_ARRAY)
        {
            m = new Seq[a.kids.size()];
            for (int i = 0; i < m.length; i++) m[i] = eval(c, a.kids.get(i), f);
        }
        else
        {
            Seq s = eval(c, a.kids.get(0), f);
            m = new Seq[s.n()];
            for (int i = 0; i < m.length; i++) m[i] = seq1(s.get(i));
        }
        return seq1(arrayItem(m));
    }

    // Arguments of functions ////////////////////////////////////////////////////////////////

    /** Argument i of a function call converted to one xs:integer, as the function conversion
        rules do: atomized, an untyped value cast. */
    // xp3_arg_integer
    static Dec argInteger(Ctx c, Ast a, int i, Focus f)
    {
        Seq s = atomize(eval(c, a.kids.get(i), f));
        if (s.n() != 1) throw raise("XPTY0004", "argument " + (i + 1) + " of fn:" + a.local + " is one xs:integer, not " + s.n() + " items");
        Item it = s.get(0);
        if (it.t == UNTYPED) it = castOrRaise(c.st, it, INTEGER);
        if (!isInteger(it.t)) throw raise("XPTY0004", "argument " + (i + 1) + " of fn:" + a.local + " is an xs:integer, not " + typeName(it.t));
        return it.dec;
    }

    /** An integer position, outside of int64 it is the nearest bound. */
    // xp3_position
    static long position(Dec d)
    {
        Long v = XPath31Decimal.toInt64(d);
        if (v != null) return v;
        return d.neg ? Long.MIN_VALUE : Long.MAX_VALUE;
    }

    /** Argument i, when present, names the collation, else it is the default collation. Returns
        null for the codepoint collation. */
    // xp3_arg_collation
    static XPath31Collation argCollation(Ctx c, Ast a, int i, Focus f)
    {
        if (a.kids.size() <= i) return c.st.defaultCollation;
        Seq s = atomize(eval(c, a.kids.get(i), f));
        if (s.n() != 1 || !isStringlike(s.get(0).t)) throw raise("XPTY0004", "the collation of fn:" + a.local + " is not one string");
        // A relative collation URI is resolved against the static base URI.
        String uri = s.get(0).s;
        if (!uriAbsolute(uri) && c.st.baseUri != null && uriValid(uri)) uri = uriResolve(uri, c.st.baseUri);
        return findCollation(c.st, uri);
    }

    private static String argName(Ast a, int i)
    {
        return "argument " + (i + 1) + " of " + a.prefix + ":" + a.local;
    }

    /** A single function item of the arity (-1 for any). */
    // xp3_arg_function
    private static Item argFunction(Ctx c, Ast a, int i, Focus f, int arity)
    {
        Seq s = eval(c, a.kids.get(i), f);
        if (s.n() != 1 || !isFunctionItem(s.get(0).t)) throw raise("XPTY0004", argName(a, i) + " is not a function item");
        int n = functionArity(s.get(0));
        if (arity >= 0 && n != arity) throw raise("XPTY0004", argName(a, i) + " is a function of " + n + " arguments, not " + arity);
        return s.get(0);
    }

    // xp3_arg_map
    static XMap argMap(Ctx c, Ast a, int i, Focus f)
    {
        Seq s = eval(c, a.kids.get(i), f);
        if (s.n() != 1 || s.get(0).t != MAP) throw raise("XPTY0004", argName(a, i) + " is not a map");
        return s.get(0).map();
    }

    // xp3_arg_array
    static Seq[] argArray(Ctx c, Ast a, int i, Focus f)
    {
        Seq s = eval(c, a.kids.get(i), f);
        if (s.n() != 1 || s.get(0).t != ARRAY) throw raise("XPTY0004", argName(a, i) + " is not an array");
        return s.get(0).members();
    }

    // Higher order functions, maps and arrays ///////////////////////////////////////////////

    private static final SeqType ONE_BOOLEAN = newSeqtype(ST_ATOMIC, BOOLEAN, (char)0);

    /** The result of a predicate function of filter: a single xs:boolean. */
    // xp3_predicate_result
    private static boolean predicateResult(Ctx c, Seq r)
    {
        return coerce(c, r, ONE_BOOLEAN, "result of the predicate").get(0).b;
    }

    /** Compare two sort keys as fn:sort does: item by item, NaN before other values, a shorter
        sequence before a longer one that starts with it. */
    // xp3_sort_compare
    static int sortCompare(Ctx c, Seq x, Seq y)
    {
        int n = Math.min(x.n(), y.n());
        for (int i = 0; i < n; i++)
        {
            Item a = untypedAsString(x.get(i)), b = untypedAsString(y.get(i));
            boolean nanA = isNumeric(a.t) && !isDecimal(a.t) && Double.isNaN(a.d);
            boolean nanB = isNumeric(b.t) && !isDecimal(b.t) && Double.isNaN(b.d);
            if (nanA || nanB)
            {
                if (nanA && nanB) continue;
                if (!isNumeric(a.t) || !isNumeric(b.t)) throw raise("XPTY0004", typeName(a.t) + " and " + typeName(b.t) + " cannot be compared");
                return nanA ? -1 : 1;
            }
            int r = compareAtomic(c, a, b, OP_LT);
            if (r != 0) return r;
        }
        return Integer.compare(x.n(), y.n());
    }

    /** A stable merge sort of the items by their keys. The same as in C, since two keys that cannot
        be compared are an error only when they are compared. */
    // xp3_sort_by_keys
    private static void sortByKeys(Ctx c, int[] order, Seq[] keys)
    {
        int n = order.length;
        int[] tmp = new int[n];
        for (long width = 1; width < n; width *= 2)
        {
            for (long lo = 0; lo < n; lo += 2 * width)
            {
                int mid = (int)Math.min(lo + width, n), hi = (int)Math.min(lo + 2 * width, n);
                int i = (int)lo, j = mid, k = i;
                while (i < mid && j < hi) tmp[k++] = sortCompare(c, keys[order[j]], keys[order[i]]) < 0 ? order[j++] : order[i++];
                while (i < mid) tmp[k++] = order[i++];
                while (j < hi) tmp[k++] = order[j++];
            }
            System.arraycopy(tmp, 0, order, 0, n);
        }
    }

    /** fn:sort and array:sort: the order of the values by their keys. */
    // xp3_sort_order
    private static int[] sortOrder(Ctx c, Ast a, Focus f, Seq[] values)
    {
        // The collation is xs:string?, the empty sequence is the default collation.
        XPath31Collation coll = c.st.defaultCollation;
        if (a.kids.size() > 1 && eval(c, a.kids.get(1), f).n() > 0) coll = argCollation(c, a, 1, f);
        Item key = a.kids.size() > 2 ? argFunction(c, a, 2, f, 1) : null;
        Seq[] keys = new Seq[values.length];
        int[] order = new int[values.length];
        for (int i = 0; i < keys.length; i++)
        {
            keys[i] = atomize(key != null ? callFunction(c, key, values[i]) : values[i]);
            order[i] = i;
        }
        c.collation = coll;
        sortByKeys(c, order, keys);
        c.collation = c.st.defaultCollation;
        return order;
    }

    private static final List<String> DUPLICATES = Arrays.asList("use-first", "use-last", "use-any", "combine", "reject");

    /** The value of the duplicates option of map:merge. */
    // xp3_merge_duplicates
    private static int mergeDuplicates(Ctx c, Ast a, Focus f)
    {
        if (a.kids.size() < 2) return 0;
        MapEntry e = mapFind(c, argMap(c, a, 1, f), stringItem(STRING, "duplicates"));
        if (e == null) return 0;
        Seq v = atomize(e.value);
        int i = v.n() == 1 && isStringlike(v.get(0).t) ? DUPLICATES.indexOf(v.get(0).s) : -1;
        if (i < 0) throw raise("FOJS0005", "the duplicates option of map:merge is not one of use-first, use-last, use-any, combine or reject");
        return i;
    }

    /** One map with the entries of all the maps, dup is the option duplicates. */
    // xp3_merge_maps
    static XMap mergeMaps(Ctx c, Seq maps, int dup)
    {
        if (maps.n() == 0) return new XMap();
        // The others are added to the first one.
        XMap r = mapShare(maps.get(0).map());
        for (int i = 1; i < maps.n(); i++)
        {
            for (MapEntry n : mapEntries(maps.get(i).map()))
            {
                MapEntry e = mapFind(c, r, n.key);
                // With use-last the last key replaces the first, its type may differ, eg 3 and 3.0e0.
                if (e == null || dup == 1) mapSet(c, r, n.key, n.value);
                else if (dup == 4) throw raise("FOJS0003", "the key " + toString(n.key) + " occurs twice in map:merge");
                else if (dup == 3)
                {
                    Seq v = new Seq();
                    v.it.addAll(e.value.it);
                    v.it.addAll(n.value.it);
                    mapSet(c, r, e.key, v);
                }
            }
        }
        return r;
    }

    /** map:find: the values of the key in all maps within the items, also in arrays. */
    // xp3_map_find_all
    private static void mapFindAll(Ctx c, Seq s, Item key, List<Seq> out)
    {
        for (Item it : s.it)
        {
            if (it.t == MAP)
            {
                MapEntry found = mapFind(c, it.map(), key);
                if (found != null) out.add(found.value);
                for (MapEntry e : mapEntries(it.map())) mapFindAll(c, e.value, key, out);
            }
            else if (it.t == ARRAY)
            {
                for (Seq m : it.members()) mapFindAll(c, m, key, out);
            }
        }
    }

    // xp3_flatten
    static void flatten(Seq s, Seq out)
    {
        for (Item it : s.it)
        {
            if (it.t == ARRAY) for (Seq m : it.members()) flatten(m, out);
            else out.it.add(it);
        }
    }

    /** A position argument of an array function, FOAY0001 unless 1 &lt;= p &lt;= max. */
    // xp3_arg_array_position
    private static int argArrayPosition(Ctx c, Ast a, int i, Focus f, int max)
    {
        Dec d = argInteger(c, a, i, f);
        long p = position(d);
        if (p < 1 || p > max) throw raise("FOAY0001", "the position " + decimalToString(d) + " is out of the bounds 1 to " + max);
        return (int)p;
    }

    private static Seq arraySeq(List<Seq> members)
    {
        return seq1(arrayItem(members.toArray(new Seq[0])));
    }

    // xp3_eval_array_function
    private static Seq evalArrayFunction(Ctx c, Ast a, Focus f)
    {
        List<Seq> r = new ArrayList<>();
        if (a.op == FN_ARRAY_JOIN)
        {
            Seq s = eval(c, a.kids.get(0), f);
            for (Item it : s.it)
            {
                if (it.t != ARRAY) throw raise("XPTY0004", "array:join takes arrays, not " + typeName(it.t));
                Collections.addAll(r, it.members());
            }
            return arraySeq(r);
        }
        if (a.op == FN_ARRAY_FLATTEN)
        {
            Seq out = new Seq();
            flatten(eval(c, a.kids.get(0), f), out);
            return out;
        }
        Seq[] arr = argArray(c, a, 0, f);
        int n = arr.length;
        switch (a.op)
        {
            case FN_ARRAY_SIZE:
                return seq1(integerItem(n));
            case FN_ARRAY_GET:
                return arr[argArrayPosition(c, a, 1, f, n) - 1];
            case FN_ARRAY_PUT:
            {
                int p = argArrayPosition(c, a, 1, f, n);
                Seq[] m = arr.clone();
                m[p - 1] = eval(c, a.kids.get(2), f);
                return seq1(arrayItem(m));
            }
            case FN_ARRAY_APPEND:
            case FN_ARRAY_INSERT_BEFORE:
            {
                boolean append = a.op == FN_ARRAY_APPEND;
                int p = append ? n + 1 : argArrayPosition(c, a, 1, f, n + 1);
                Seq[] m = new Seq[n + 1];
                m[p - 1] = eval(c, a.kids.get(append ? 1 : 2), f);
                System.arraycopy(arr, 0, m, 0, p - 1);
                System.arraycopy(arr, p - 1, m, p, n - p + 1);
                return seq1(arrayItem(m));
            }
            case FN_ARRAY_SUBARRAY:
            {
                long start = position(argInteger(c, a, 1, f));
                if (start < 1 || start > n + 1L)
                {
                    throw raise("FOAY0001", "the start " + start + " of array:subarray is out of the bounds 1 to " + (n + 1L));
                }
                long len = n - start + 1;
                if (a.kids.size() > 2)
                {
                    len = position(argInteger(c, a, 2, f));
                    if (len < 0) throw raise("FOAY0002", "the length of array:subarray is negative");
                    if (len > n - start + 1) throw raise("FOAY0001", "array:subarray ends beyond the size " + n);
                }
                return seq1(arrayItem(Arrays.copyOfRange(arr, (int)start - 1, (int)(start - 1 + len))));
            }
            case FN_ARRAY_REMOVE:
            {
                boolean[] drop = new boolean[n];
                for (Item p : atomize(eval(c, a.kids.get(1), f)).it)
                {
                    if (p.t == UNTYPED) p = castOrRaise(c.st, p, INTEGER);
                    if (!isInteger(p.t)) throw raise("XPTY0004", "the positions of array:remove are xs:integer, not " + typeName(p.t));
                    long v = position(p.dec);
                    if (v < 1 || v > n) throw raise("FOAY0001", "the position " + toString(p) + " is out of the bounds 1 to " + n);
                    drop[(int)v - 1] = true;
                }
                for (int i = 0; i < n; i++) if (!drop[i]) r.add(arr[i]);
                return arraySeq(r);
            }
            case FN_ARRAY_HEAD:
            case FN_ARRAY_TAIL:
                if (n == 0) throw raise("FOAY0001", "array:" + a.local + " of an empty array");
                return a.op == FN_ARRAY_HEAD ? arr[0] : seq1(arrayItem(Arrays.copyOfRange(arr, 1, n)));
            case FN_ARRAY_REVERSE:
                for (int i = n - 1; i >= 0; i--) r.add(arr[i]);
                return arraySeq(r);
            case FN_ARRAY_FOR_EACH:
            case FN_ARRAY_FILTER:
            {
                Item fn = argFunction(c, a, 1, f, 1);
                for (Seq m : arr)
                {
                    Seq v = callFunction(c, fn, m);
                    if (a.op == FN_ARRAY_FOR_EACH) r.add(v);
                    else if (predicateResult(c, v)) r.add(m);
                }
                return arraySeq(r);
            }
            case FN_ARRAY_FOLD_LEFT:
            case FN_ARRAY_FOLD_RIGHT:
            {
                Seq acc = eval(c, a.kids.get(1), f);
                Item fn = argFunction(c, a, 2, f, 2);
                for (int i = 0; i < n; i++)
                {
                    if (a.op == FN_ARRAY_FOLD_LEFT) acc = callFunction(c, fn, acc, arr[i]);
                    else acc = callFunction(c, fn, arr[n - 1 - i], acc);
                }
                return acc;
            }
            case FN_ARRAY_FOR_EACH_PAIR:
            {
                Seq[] other = argArray(c, a, 1, f);
                Item fn = argFunction(c, a, 2, f, 2);
                for (int i = 0; i < n && i < other.length; i++) r.add(callFunction(c, fn, arr[i], other[i]));
                return arraySeq(r);
            }
            default: // FN_ARRAY_SORT
                for (int i : sortOrder(c, a, f, arr)) r.add(arr[i]);
                return arraySeq(r);
        }
    }

    // xp3_eval_map_function
    private static Seq evalMapFunction(Ctx c, Ast a, Focus f)
    {
        if (a.op == FN_MAP_MERGE)
        {
            Seq maps = eval(c, a.kids.get(0), f);
            int dup = mergeDuplicates(c, a, f);
            for (Item it : maps.it) if (it.t != MAP) throw raise("XPTY0004", "map:merge takes maps, not " + typeName(it.t));
            return seq1(mapItem(mergeMaps(c, maps, dup)));
        }
        if (a.op == FN_MAP_ENTRY)
        {
            XMap r = new XMap();
            Item key = singleKey(eval(c, a.kids.get(0), f), "key");
            mapSet(c, r, key, eval(c, a.kids.get(1), f));
            return seq1(mapItem(r));
        }
        if (a.op == FN_MAP_FIND)
        {
            Seq input = eval(c, a.kids.get(0), f);
            Item key = singleKey(eval(c, a.kids.get(1), f), "key");
            List<Seq> r = new ArrayList<>();
            mapFindAll(c, input, key, r);
            return arraySeq(r);
        }
        XMap m = argMap(c, a, 0, f);
        switch (a.op)
        {
            case FN_MAP_SIZE:
                return seq1(integerItem(m.n));
            case FN_MAP_KEYS:
            {
                Seq r = new Seq();
                for (MapEntry e : mapEntries(m)) r.it.add(e.key);
                return r;
            }
            case FN_MAP_CONTAINS:
            case FN_MAP_GET:
            {
                MapEntry e = mapFind(c, m, singleKey(eval(c, a.kids.get(1), f), "key"));
                if (a.op == FN_MAP_CONTAINS) return seq1(booleanItem(e != null));
                return e != null ? e.value : new Seq();
            }
            case FN_MAP_PUT:
            {
                Item key = singleKey(eval(c, a.kids.get(1), f), "key");
                Seq value = eval(c, a.kids.get(2), f);
                XMap r = mapShare(m);
                mapSet(c, r, key, value);
                return seq1(mapItem(r));
            }
            case FN_MAP_REMOVE:
            {
                Seq keys = atomize(eval(c, a.kids.get(1), f));
                XMap r = mapShare(m);
                for (Item k : keys.it) mapDrop(c, r, k);
                return seq1(mapItem(r));
            }
            default: // FN_MAP_FOR_EACH
            {
                Item fn = argFunction(c, a, 1, f, 2);
                Seq r = new Seq();
                for (MapEntry e : mapEntries(m)) r.it.addAll(callFunction(c, fn, seq1(e.key), e.value).it);
                return r;
            }
        }
    }

    // xp3_eval_hof_function
    private static Seq evalHofFunction(Ctx c, Ast a, Focus f)
    {
        if (a.op >= FN_ARRAY_SIZE) return evalArrayFunction(c, a, f);
        if (a.op >= FN_MAP_MERGE) return evalMapFunction(c, a, f);
        switch (a.op)
        {
            case FN_FOR_EACH:
            case FN_FILTER:
            {
                Seq s = eval(c, a.kids.get(0), f);
                Item fn = argFunction(c, a, 1, f, 1);
                Seq r = new Seq();
                for (Item it : s.it)
                {
                    Seq v = callFunction(c, fn, seq1(it));
                    if (a.op == FN_FOR_EACH) r.it.addAll(v.it);
                    else if (predicateResult(c, v)) r.it.add(it);
                }
                return r;
            }
            case FN_FOLD_LEFT:
            case FN_FOLD_RIGHT:
            {
                Seq s = eval(c, a.kids.get(0), f);
                Seq acc = eval(c, a.kids.get(1), f);
                Item fn = argFunction(c, a, 2, f, 2);
                for (int i = 0; i < s.n(); i++)
                {
                    if (a.op == FN_FOLD_LEFT) acc = callFunction(c, fn, acc, seq1(s.get(i)));
                    else acc = callFunction(c, fn, seq1(s.get(s.n() - 1 - i)), acc);
                }
                return acc;
            }
            case FN_FOR_EACH_PAIR:
            {
                Seq x = eval(c, a.kids.get(0), f);
                Seq y = eval(c, a.kids.get(1), f);
                Item fn = argFunction(c, a, 2, f, 2);
                Seq r = new Seq();
                for (int i = 0; i < x.n() && i < y.n(); i++) r.it.addAll(callFunction(c, fn, seq1(x.get(i)), seq1(y.get(i))).it);
                return r;
            }
            case FN_SORT:
            {
                Seq s = eval(c, a.kids.get(0), f);
                Seq[] values = new Seq[s.n()];
                for (int i = 0; i < values.length; i++) values[i] = seq1(s.get(i));
                Seq r = new Seq();
                for (int i : sortOrder(c, a, f, values)) r.it.add(s.get(i));
                return r;
            }
            case FN_APPLY:
            {
                Item fn = argFunction(c, a, 0, f, -1);
                Seq[] args = argArray(c, a, 1, f);
                if (functionArity(fn) != args.length)
                {
                    throw raise("FOAP0001", "fn:apply of a function of " + functionArity(fn) + " arguments with an array of " + args.length + " members");
                }
                return callFunction(c, fn, args);
            }
            case FN_FUNCTION_LOOKUP:
            {
                Seq q = atomize(eval(c, a.kids.get(0), f));
                if (q.n() != 1 || q.get(0).t != QNAME) throw raise("XPTY0004", "argument 1 of fn:function-lookup is one xs:QName");
                long arity = position(argInteger(c, a, 1, f));
                if (arity < 0 || arity > MAX_ARITY) return new Seq();
                Ast ref = functionRef(c, q.get(0).q.uri, q.get(0).q.local, (int)arity, true);
                if (ref == null) return new Seq();
                if (ref.kind == XA_NOT_IMPLEMENTED) throw notImplemented(ref.str);
                return seq1(builtinItem(c, ref, f));
            }
            default: // FN_FUNCTION_NAME, FN_FUNCTION_ARITY
            {
                Item fn = argFunction(c, a, 0, f, -1);
                if (a.op == FN_FUNCTION_ARITY) return seq1(integerItem(functionArity(fn)));
                if (fn.t != FUNCTION || fn.fn().local == null) return new Seq();
                return seq1(qnameItem(QNAME, new QName(fn.fn().uri, fn.fn().prefix, fn.fn().local)));
            }
        }
    }

    // Deep equal and the sequence functions ////////////////////////////////////////////////

    /** The next child from n on that counts for deep-equal, comments and processing
        instructions do not. */
    // xp3_deep_child
    private static XmlNode deepChild(XmlNode n)
    {
        while (n != null && (XmlDomApi.nodeKind(n) == XmlDomApi.COMMENT || XmlDomApi.nodeKind(n) == XmlDomApi.PI)) n = nextSibling(n);
        return n;
    }

    // xp3_deep_equal_children
    private static boolean deepEqualChildren(Ctx c, XmlNode x, XmlNode y)
    {
        XmlNode a = deepChild(firstChild(x));
        XmlNode b = deepChild(firstChild(y));
        while (a != null && b != null)
        {
            if (!deepEqualNodes(c, a, b)) return false;
            a = deepChild(nextSibling(a));
            b = deepChild(nextSibling(b));
        }
        return a == null && b == null;
    }

    // xp3_same_name
    private static boolean sameName(XmlNode x, XmlNode y)
    {
        // A namespace node for the default namespace has no name.
        return sameUri(XmlDomApi.nodeName(x), XmlDomApi.nodeName(y)) && sameUri(XmlDomApi.nodeNsUri(x), XmlDomApi.nodeNsUri(y));
    }

    // xp3_same_string_value
    private static boolean sameStringValue(Ctx c, XmlNode x, XmlNode y)
    {
        String sx = stringValue(x), sy = stringValue(y);
        if (sx.equals(sy)) return true;
        return c.collation != null && atomicEqual(c, stringItem(STRING, sx), stringItem(STRING, sy), false);
    }

    /** deep-equal of two nodes of an untyped tree (F&amp;O 3.1 14.2.1). */
    // xp3_deep_equal_nodes
    private static boolean deepEqualNodes(Ctx c, XmlNode x, XmlNode y)
    {
        int kx = XmlDomApi.nodeKind(x), ky = XmlDomApi.nodeKind(y);
        if (kx == XmlDomApi.CDATA) kx = XmlDomApi.TEXT;
        if (ky == XmlDomApi.CDATA) ky = XmlDomApi.TEXT;
        if (kx != ky) return false;
        switch (kx)
        {
            case XmlDomApi.DOCUMENT:
                return deepEqualChildren(c, x, y);
            case XmlDomApi.ELEMENT:
            {
                if (!sameName(x, y)) return false;
                List<XmlAttr> as = XmlDomApi.nodeAttrs(x), bs = XmlDomApi.nodeAttrs(y);
                if (as.size() != bs.size()) return false;
                for (XmlAttr at : as)
                {
                    XmlNode ax = XmlDomApi.attrNode(at), other = null;
                    for (XmlAttr bt : bs)
                    {
                        if (!sameName(ax, XmlDomApi.attrNode(bt))) continue;
                        other = XmlDomApi.attrNode(bt);
                        break;
                    }
                    if (other == null || !sameStringValue(c, ax, other)) return false;
                }
                return deepEqualChildren(c, x, y);
            }
            case XmlDomApi.ATTRIBUTE:
            case XmlDomApi.NAMESPACE:
            case XmlDomApi.PI:
                return sameName(x, y) && sameStringValue(c, x, y);
            default:
                return sameStringValue(c, x, y);
        }
    }

    // xp3_deep_equal_item
    private static boolean deepEqualItem(Ctx c, Item a, Item b)
    {
        if (a.t == FUNCTION || b.t == FUNCTION) throw raise("FOTY0015", "deep-equal cannot compare function items");
        if (a.t == MAP || b.t == MAP)
        {
            if (a.t != b.t || a.map().n != b.map().n) return false;
            for (MapEntry x : mapEntries(a.map()))
            {
                MapEntry y = mapFind(c, b.map(), x.key);
                if (y == null || !deepEqual(c, x.value, y.value)) return false;
            }
            return true;
        }
        if (a.t == ARRAY || b.t == ARRAY)
        {
            if (a.t != b.t || a.members().length != b.members().length) return false;
            for (int i = 0; i < a.members().length; i++) if (!deepEqual(c, a.members()[i], b.members()[i])) return false;
            return true;
        }
        if ((a.t == NODE) != (b.t == NODE)) return false;
        return a.t == NODE ? deepEqualNodes(c, a.n, b.n) : atomicEqual(c, a, b, true);
    }

    // xp3_deep_equal
    static boolean deepEqual(Ctx c, Seq x, Seq y)
    {
        if (x.n() != y.n()) return false;
        for (int i = 0; i < x.n(); i++) if (!deepEqualItem(c, x.get(i), y.get(i))) return false;
        return true;
    }

    /** A table of key values (Xp3KeyTable). The keys are hashed so that those which are equal have
        the same hash. An xs:decimal that is compared with an xs:float is cast to it, so with a float
        among the keys all numbers are hashed as floats. */
    public static final class KeyTable
    {
        private boolean hasFloat;
        final XPath31Collation collation;   // null for the codepoint collation, find uses that of the context.
        private final List<Seq> keys = new ArrayList<>();
        private final Map<Long, List<Integer>> numbers = new HashMap<>(); // The numbers of the keys with a hash, in order.

        // xp3_table_new
        KeyTable(XPath31Collation collation)
        {
            this.collation = collation;
        }

        // xp3_table_hash
        private long hash(Ctx c, Seq s)
        {
            long h = s.n();
            for (Item k : s.it)
            {
                long one;
                if (isStringlike(k.t) && c.collation != null) one = Arrays.hashCode(c.collation.key(k.s));
                else if (isNumeric(k.t))
                {
                    double d = numericValue(k);
                    one = keyHash(doubleItem(DOUBLE, hasFloat ? (float)d : d));
                }
                // A date without a timezone has the implicit one.
                else if (isDate(k.t)) one = XPath31DateTime.timeline(k.dt, c.implicitTz) * 31 + k.dt.nanos;
                else one = keyHash(k);
                h = h * 1099511628211L + one;
            }
            return h;
        }

        /** The number of the key, -1 when it is not there and not added. */
        // xp3_table_find
        int find(Ctx c, Seq s, boolean add)
        {
            for (Item it : s.it)
            {
                if (hasFloat || !isNumeric(it.t) || primitive(it.t) != FLOAT) continue;
                hasFloat = true;
                numbers.clear();
                for (int i = 0; i < keys.size(); i++) numbers.computeIfAbsent(hash(c, keys.get(i)), h -> new ArrayList<>()).add(i);
            }
            long hash = hash(c, s);
            List<Integer> same = numbers.get(hash);
            // With several that are equal, eg a float and two decimals, it is the first one.
            if (same != null) for (int i : same) if (deepEqual(c, keys.get(i), s)) return i;
            if (!add) return -1;
            if (same == null) numbers.put(hash, same = new ArrayList<>());
            same.add(keys.size());
            keys.add(s);
            return keys.size() - 1;
        }
    }

    /** fn:error, the code is the local name of a QName in the err namespace, else the QName. */
    // xp3_eval_error
    private static XPath31Error evalError(Ctx c, Ast a, Focus f)
    {
        String code = "FOER0000";
        String message = "fn:error was called";
        XPath31Error.Info info = new XPath31Error.Info();
        info.uri = ERR_NS;
        info.prefix = "err";
        info.local = code;
        if (a.kids.size() >= 1)
        {
            Seq s = atomize(eval(c, a.kids.get(0), f));
            if (s.n() > 1) throw raise("XPTY0004", "the error code of fn:error is one xs:QName, not " + s.n() + " items");
            if (s.n() == 1)
            {
                if (primitive(s.get(0).t) != QNAME) throw raise("XPTY0004", "the error code of fn:error is an xs:QName, not " + typeName(s.get(0).t));
                QName q = s.get(0).q;
                if (ERR_NS.equals(q.uri)) code = q.local;
                else if (q.prefix != null) code = q.prefix + ":" + q.local;
                else if (q.uri != null && !q.uri.isEmpty()) code = "Q{" + q.uri + "}" + q.local;
                else code = q.local;
                info.uri = q.uri != null && !q.uri.isEmpty() ? q.uri : null;
                info.prefix = q.prefix;
                info.local = q.local;
            }
        }
        if (a.kids.size() >= 2)
        {
            Seq s = atomize(eval(c, a.kids.get(1), f));
            if (s.n() != 1 || !isStringlike(s.get(0).t)) throw raise("XPTY0004", "the description of fn:error is not one string");
            message = s.get(0).s;
            info.description = message;
        }
        if (a.kids.size() >= 3) info.value = eval(c, a.kids.get(2), f);
        // The code has room for 15 bytes in C.
        return new XPath31Error(cutBytes(code, 15), message, info);
    }

    // xp3_eval_sequence_function
    private static Seq evalSequenceFunction(Ctx c, Ast a, Focus f)
    {
        switch (a.op)
        {
            case FN_EMPTY: return seq1(booleanItem(eval(c, a.kids.get(0), f).n() == 0));
            case FN_EXISTS: return seq1(booleanItem(eval(c, a.kids.get(0), f).n() != 0));
            case FN_DATA: return atomize(argOrContext(c, a, f));
            case FN_ERROR: throw evalError(c, a, f);
            case FN_INDEX_OF:
            {
                Seq s = atomize(eval(c, a.kids.get(0), f));
                Seq search = atomize(eval(c, a.kids.get(1), f));
                if (search.n() != 1) throw raise("XPTY0004", "argument 2 of fn:index-of is one atomic value, not " + search.n() + " items");
                c.collation = argCollation(c, a, 2, f);
                Seq r = new Seq();
                for (int i = 0; i < s.n(); i++) if (atomicEqual(c, s.get(i), search.get(0), false)) r.it.add(integerItem(i + 1));
                c.collation = c.st.defaultCollation;
                return r;
            }
            case FN_DISTINCT_VALUES:
            {
                Seq s = atomize(eval(c, a.kids.get(0), f));
                c.collation = argCollation(c, a, 1, f);
                Seq r = new Seq();
                KeyTable t = new KeyTable(c.collation);
                for (Item it : s.it) if (t.find(c, seq1(it), true) == r.n()) r.it.add(it);
                c.collation = c.st.defaultCollation;
                return r;
            }
            default: break;
        }
        Seq s = eval(c, a.kids.get(0), f);
        int n = s.n();
        Seq r = new Seq();
        switch (a.op)
        {
            case FN_HEAD: return n > 0 ? seq1(s.get(0)) : s;
            case FN_TAIL:
                if (n > 1) r.it.addAll(s.it.subList(1, n));
                return r;
            case FN_INSERT_BEFORE:
            {
                long p = position(argInteger(c, a, 1, f));
                Seq inserts = eval(c, a.kids.get(2), f);
                int at = p < 1 ? 0 : (p > n ? n : (int)(p - 1));
                r.it.addAll(s.it.subList(0, at));
                r.it.addAll(inserts.it);
                r.it.addAll(s.it.subList(at, n));
                return r;
            }
            case FN_REMOVE:
            {
                long p = position(argInteger(c, a, 1, f));
                for (int i = 0; i < n; i++) if (i + 1 != p) r.it.add(s.get(i));
                return r;
            }
            case FN_REVERSE:
                for (int i = n; i > 0; i--) r.it.add(s.get(i - 1));
                return r;
            case FN_SUBSEQUENCE:
            {
                // The items at the positions p with round(start) <= p < round(start) + round(length).
                double start = roundDouble(argDouble(c, a, 1, f, false));
                double end = a.kids.size() > 2 ? start + roundDouble(argDouble(c, a, 2, f, false)) : Double.POSITIVE_INFINITY;
                for (int i = 0; i < n; i++) if (start <= i + 1 && i + 1 < end) r.it.add(s.get(i));
                return r;
            }
            case FN_ZERO_OR_ONE:
                if (n > 1) throw raise("FORG0003", "fn:zero-or-one is called with " + n + " items");
                return s;
            case FN_ONE_OR_MORE:
                if (n == 0) throw raise("FORG0004", "fn:one-or-more is called with an empty sequence");
                return s;
            case FN_EXACTLY_ONE:
                if (n != 1) throw raise("FORG0005", "fn:exactly-one is called with " + n + " items");
                return s;
            case FN_DEEP_EQUAL:
            {
                Seq y = eval(c, a.kids.get(1), f);
                c.collation = argCollation(c, a, 2, f);
                boolean same = deepEqual(c, s, y);
                c.collation = c.st.defaultCollation;
                return seq1(booleanItem(same));
            }
            default: // FN_UNORDERED
                return s;
        }
    }

    // Strings, numbers, aggregates, QNames and nodes ///////////////////////////////////////

    /** Argument i converted to xs:string?: atomized, an untyped value or xs:anyURI is
        promoted to a string. null for the empty sequence. */
    // xp3_arg_string_opt
    static String argStringOpt(Ctx c, Ast a, int i, Focus f)
    {
        Seq s = atomize(eval(c, a.kids.get(i), f));
        if (s.n() == 0) return null;
        if (s.n() > 1) throw raise("XPTY0004", argName(a, i) + " is at most one xs:string, not " + s.n() + " items");
        if (!isStringlike(s.get(0).t)) throw raise("XPTY0004", argName(a, i) + " is an xs:string, not " + typeName(s.get(0).t));
        return s.get(0).s;
    }

    /** Argument i as xs:string? where the empty sequence counts as the empty string. */
    // xp3_arg_string
    static String argString(Ctx c, Ast a, int i, Focus f)
    {
        String s = argStringOpt(c, a, i, f);
        return s != null ? s : "";
    }

    /** Argument i as exactly one xs:string. */
    // xp3_arg_string_one
    static String argStringOne(Ctx c, Ast a, int i, Focus f)
    {
        String s = argStringOpt(c, a, i, f);
        if (s == null) throw raise("XPTY0004", argName(a, i) + " is one xs:string, not an empty sequence");
        return s;
    }

    /** Argument i converted to xs:double (or xs:double? when optional), null for (). */
    // xp3_arg_double
    static Double argDouble(Ctx c, Ast a, int i, Focus f, boolean optional)
    {
        Seq s = atomize(eval(c, a.kids.get(i), f));
        if (s.n() == 0 && optional) return null;
        if (s.n() != 1) throw raise("XPTY0004", argName(a, i) + " is one xs:double, not " + s.n() + " items");
        Item it = s.get(0);
        if (it.t == UNTYPED) it = castOrRaise(c.st, it, DOUBLE);
        if (!isNumeric(it.t)) throw raise("XPTY0004", argName(a, i) + " is an xs:double, not " + typeName(it.t));
        return numericValue(it);
    }

    /** Round to the nearest integer, a tie toward +INF. */
    // xp3_round_double
    static double roundDouble(double d)
    {
        if (Double.isNaN(d) || Double.isInfinite(d)) return d;
        double r = Math.floor(d);
        return d - r >= 0.5 ? r + 1 : r;
    }

    /** Argument i, or the context item when the call has no arguments, as node()?, null for (). */
    // xp3_arg_node_opt
    static XmlNode argNodeOpt(Ctx c, Ast a, int i, Focus f)
    {
        Seq s;
        if (a.kids.size() > i) s = eval(c, a.kids.get(i), f);
        else
        {
            Item it = contextItem(f);
            if (it.t != NODE) throw raise("XPTY0004", "the context item of fn:" + a.local + " is not a node");
            s = seq1(it);
        }
        if (s.n() == 0) return null;
        if (s.n() > 1) throw raise("XPTY0004", "argument " + (i + 1) + " of fn:" + a.local + " is at most one node, not " + s.n() + " items");
        if (s.get(0).t != NODE) throw raise("XPTY0004", "argument " + (i + 1) + " of fn:" + a.local + " is a node, not " + typeName(s.get(0).t));
        return s.get(0).n;
    }

    /** Argument i as exactly one element. */
    // xp3_arg_element
    private static XmlNode argElement(Ctx c, Ast a, int i, Focus f)
    {
        XmlNode n = argNodeOpt(c, a, i, f);
        if (n == null || XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT)
        {
            throw raise("XPTY0004", "argument " + (i + 1) + " of fn:" + a.local + " is one element");
        }
        return n;
    }

    // xp3_string_result
    static Seq stringResult(String s)
    {
        return seq1(stringItem(STRING, s));
    }

    // xp3_is_xml_char
    static boolean isXmlChar(long ch)
    {
        return ch == 0x9 || ch == 0xA || ch == 0xD || (ch >= 0x20 && ch <= 0xD7FF) ||
            (ch >= 0xE000 && ch <= 0xFFFD) || (ch >= 0x10000 && ch <= 0x10FFFF);
    }

    // xp3_normalize_space
    private static String normalizeSpace(String s)
    {
        StringBuilder b = new StringBuilder();
        boolean space = false;
        for (int i = 0; i < s.length(); i++)
        {
            char ch = s.charAt(i);
            if (isWs(ch))
            {
                space = b.length() > 0;
                continue;
            }
            if (space) b.append(' ');
            space = false;
            b.append(ch);
        }
        return b.toString();
    }

    // xp3_translate
    private static String translate(String s, String map, String trans)
    {
        int[] m = map.codePoints().toArray(), t = trans.codePoints().toArray();
        StringBuilder b = new StringBuilder();
        for (int p = 0; p < s.length(); p = s.offsetByCodePoints(p, 1))
        {
            int ch = s.codePointAt(p);
            int i = 0;
            while (i < m.length && m[i] != ch) i++;
            if (i == m.length) b.appendCodePoint(ch);
            else if (i < t.length) b.appendCodePoint(t[i]);
        }
        return b.toString();
    }

    /** Percent encode the UTF-8 bytes of the characters that keep is false for. */
    // xp3_percent_encode
    private static String percentEncode(String s, IntPredicate keep)
    {
        StringBuilder b = new StringBuilder();
        for (byte x : utf8(s))
        {
            if (x >= 0 && keep.test(x)) b.append((char)x);
            else b.append('%').append(HEX.charAt(x >> 4 & 15)).append(HEX.charAt(x & 15));
        }
        return b.toString();
    }

    // xp3_uri_unreserved
    private static boolean uriUnreserved(int ch)
    {
        return isAlpha((char)ch) || isDigit((char)ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~';
    }

    // xp3_iri_allowed
    private static boolean iriAllowed(int ch)
    {
        return ch > 0x20 && ch < 0x7F && "<>\"{}|\\^`".indexOf(ch) < 0;
    }

    // xp3_html_uri_allowed
    private static boolean htmlUriAllowed(int ch)
    {
        return ch >= 0x20 && ch < 0x7F;
    }

    /** The normalization forms, by their numbers in XPath31Normalize. */
    // xp3_normalization_form
    static final List<String> NORMALIZATION_FORMS = Arrays.asList("NFC", "NFD", "NFKC", "NFKD");

    /** fn:normalize-unicode: the form is trimmed and upper cased, "" leaves the text as it is.
        FULLY-NORMALIZED is NFC of the text, with a space before a composing character at its start. */
    // xp3_normalize_unicode
    private static String normalizeUnicode(String s, String formName)
    {
        String t = trim(formName);
        StringBuilder b = new StringBuilder(t);
        for (int i = 0; i < b.length(); i++) if (b.charAt(i) >= 'a' && b.charAt(i) <= 'z') b.setCharAt(i, (char)(b.charAt(i) - 32));
        String upper = b.toString();
        if (upper.isEmpty()) return s;
        if (upper.equals("FULLY-NORMALIZED"))
        {
            if (!s.isEmpty() && XPath31Normalize.isComposing(s.codePointAt(0))) s = " " + s;
            return XPath31Normalize.normalize(s, XPath31Normalize.NFC);
        }
        int form = NORMALIZATION_FORMS.indexOf(upper);
        if (form < 0)
        {
            throw raise("FOCH0003", "the normalization form " + t + " is not supported, only NFC, NFD, NFKC, NFKD and FULLY-NORMALIZED");
        }
        return XPath31Normalize.normalize(s, form);
    }

    // xp3_change_case
    private static String changeCase(String s, boolean upper)
    {
        StringBuilder b = new StringBuilder(s.length());
        s.codePoints().forEach(cp -> XPath31Case.append(b, cp, upper));
        return b.toString();
    }

    /** Whether the whitespace separated tokens of s contain token. */
    // xp3_has_token
    private static boolean hasToken(XPath31Collation coll, String s, String token)
    {
        if (token.isEmpty()) return false;
        List<String> tokens = tokens(s);
        if (coll == null) return tokens.contains(token);
        for (String t : tokens) if (coll.compare(t, token) == 0) return true;
        return false;
    }

    /** fn:substring, the characters at the positions p with
        round(start) &lt;= p &lt; round(start) + round(length), length is null for all. */
    // xp3_substring
    private static String substring(String s, double start, Double length)
    {
        double from = roundDouble(start);
        double end = length != null ? from + roundDouble(length) : Double.POSITIVE_INFINITY;
        int begin = -1, stop = -1;
        double p = 1;
        for (int q = 0; q < s.length(); p++)
        {
            int at = q;
            q = s.offsetByCodePoints(q, 1);
            if (from <= p && p < end)
            {
                if (begin < 0) begin = at;
                stop = q;
            }
        }
        return begin < 0 ? "" : s.substring(begin, stop);
    }

    // xp3_eval_string_function
    private static Seq evalStringFunction(Ctx c, Ast a, Focus f)
    {
        int n = a.kids.size();
        switch (a.op)
        {
            case FN_CODEPOINTS_TO_STRING:
            {
                StringBuilder b = new StringBuilder();
                for (Item it : atomize(eval(c, a.kids.get(0), f)).it)
                {
                    if (it.t == UNTYPED) it = castOrRaise(c.st, it, INTEGER);
                    if (!isInteger(it.t)) throw raise("XPTY0004", "fn:codepoints-to-string takes xs:integer values, not " + typeName(it.t));
                    Long cp = XPath31Decimal.toInt64(it.dec);
                    if (cp == null || !isXmlChar(cp)) throw raise("FOCH0001", toString(it) + " is not the codepoint of an XML character");
                    b.appendCodePoint((int)(long)cp);
                }
                return stringResult(b.toString());
            }
            case FN_STRING_TO_CODEPOINTS:
            {
                Seq r = new Seq();
                argString(c, a, 0, f).codePoints().forEach(ch -> r.it.add(integerItem(ch)));
                return r;
            }
            case FN_COMPARE:
            case FN_CODEPOINT_EQUAL:
            {
                String x = argStringOpt(c, a, 0, f);
                String y = argStringOpt(c, a, 1, f);
                XPath31Collation coll = a.op == FN_COMPARE ? argCollation(c, a, 2, f) : null;
                if (x == null || y == null) return new Seq();
                if (a.op == FN_CODEPOINT_EQUAL) return seq1(booleanItem(x.equals(y)));
                return seq1(integerItem(coll != null ? coll.compare(x, y) : Integer.signum(compareCodePoints(x, y))));
            }
            case FN_CONCAT:
            {
                StringBuilder b = new StringBuilder();
                for (int i = 0; i < n; i++)
                {
                    Seq s = atomize(eval(c, a.kids.get(i), f));
                    if (s.n() > 1) throw raise("XPTY0004", "argument " + (i + 1) + " of fn:concat is at most one atomic value, not " + s.n() + " items");
                    if (s.n() == 1) b.append(toString(s.get(0)));
                }
                return stringResult(b.toString());
            }
            case FN_STRING_JOIN:
            {
                Seq s = atomize(eval(c, a.kids.get(0), f));
                String sep = n > 1 ? argStringOne(c, a, 1, f) : "";
                StringBuilder b = new StringBuilder();
                for (int i = 0; i < s.n(); i++) b.append(i > 0 ? sep : "").append(toString(s.get(i)));
                return stringResult(b.toString());
            }
            case FN_SUBSTRING:
            {
                String s = argString(c, a, 0, f);
                double start = argDouble(c, a, 1, f, false);
                return stringResult(substring(s, start, n > 2 ? argDouble(c, a, 2, f, false) : null));
            }
            case FN_NORMALIZE_SPACE:
                return stringResult(normalizeSpace(n > 0 ? argString(c, a, 0, f) : toString(contextItem(f))));
            case FN_NORMALIZE_UNICODE:
            {
                String s = argString(c, a, 0, f);
                return stringResult(normalizeUnicode(s, n > 1 ? argStringOne(c, a, 1, f) : "NFC"));
            }
            case FN_UPPER_CASE:
            case FN_LOWER_CASE:
                return stringResult(changeCase(argString(c, a, 0, f), a.op == FN_UPPER_CASE));
            case FN_TRANSLATE:
            {
                String s = argString(c, a, 0, f);
                String map = argStringOne(c, a, 1, f);
                String trans = argStringOne(c, a, 2, f);
                return stringResult(translate(s, map, trans));
            }
            case FN_CONTAINS:
            case FN_STARTS_WITH:
            case FN_ENDS_WITH:
            case FN_SUBSTRING_BEFORE:
            case FN_SUBSTRING_AFTER:
            {
                String s = argString(c, a, 0, f);
                String t = argString(c, a, 1, f);
                XPath31Collation coll = argCollation(c, a, 2, f);
                if (coll != null)
                {
                    int match = a.op == FN_STARTS_WITH ? XPath31Collation.STARTS_WITH :
                        a.op == FN_ENDS_WITH ? XPath31Collation.ENDS_WITH : XPath31Collation.CONTAINS;
                    int[] m = coll.find(s, t, match);
                    if (a.op == FN_SUBSTRING_BEFORE) return stringResult(m == null ? "" : s.substring(0, m[0]));
                    if (a.op == FN_SUBSTRING_AFTER) return stringResult(m == null ? "" : s.substring(m[1]));
                    return seq1(booleanItem(m != null));
                }
                int at = s.indexOf(t);
                switch (a.op)
                {
                    case FN_CONTAINS: return seq1(booleanItem(at >= 0));
                    case FN_STARTS_WITH: return seq1(booleanItem(s.startsWith(t)));
                    case FN_ENDS_WITH: return seq1(booleanItem(s.endsWith(t)));
                    default: break;
                }
                if (at < 0) return stringResult("");
                return stringResult(a.op == FN_SUBSTRING_BEFORE ? s.substring(0, at) : s.substring(at + t.length()));
            }
            case FN_CONTAINS_TOKEN:
            {
                Seq s = atomize(eval(c, a.kids.get(0), f));
                String token = trim(argStringOne(c, a, 1, f));
                XPath31Collation coll = argCollation(c, a, 2, f);
                boolean found = false;
                for (int i = 0; i < s.n() && !found; i++)
                {
                    if (!isStringlike(s.get(i).t)) throw raise("XPTY0004", "argument 1 of fn:contains-token is xs:string*, not " + typeName(s.get(i).t));
                    found = hasToken(coll, s.get(i).s, token);
                }
                return seq1(booleanItem(found));
            }
            case FN_ENCODE_FOR_URI: return stringResult(percentEncode(argString(c, a, 0, f), XPath31::uriUnreserved));
            case FN_IRI_TO_URI: return stringResult(percentEncode(argString(c, a, 0, f), XPath31::iriAllowed));
            case FN_ESCAPE_HTML_URI: return stringResult(percentEncode(argString(c, a, 0, f), XPath31::htmlUriAllowed));
            case FN_COLLATION_KEY:
            {
                // With the codepoint collation the UTF-8 bytes are a key: their order is the
                // order of the codepoints.
                String s = argStringOne(c, a, 0, f);
                XPath31Collation coll = argCollation(c, a, 1, f);
                return seq1(binaryItem(BASE64_BINARY, coll != null ? coll.key(s) : utf8(s)));
            }
            default: // FN_DEFAULT_COLLATION
                return stringResult(c.st.defaultCollationUri != null ? c.st.defaultCollationUri : FN_NS + "/collation/codepoint");
        }
    }

    /** Argument i of a numeric function as xs:numeric?: an untyped value becomes xs:double, null for (). */
    // xp3_arg_numeric_opt
    private static Item argNumericOpt(Ctx c, Ast a, int i, Focus f)
    {
        Seq s = atomize(eval(c, a.kids.get(i), f));
        if (s.n() == 0) return null;
        if (s.n() > 1) throw raise("XPTY0004", argName(a, i) + " is at most one number, not " + s.n() + " items");
        Item it = s.get(0);
        if (it.t == UNTYPED) it = castOrRaise(c.st, it, DOUBLE);
        if (!isNumeric(it.t)) throw raise("XPTY0004", argName(a, i) + " is a number, not " + typeName(it.t));
        return it;
    }

    /** The type of the result of abs, ceiling, floor and the rounding functions: the
        primitive type, xs:integer for the integer types. */
    // xp3_numeric_result_type
    private static int numericResultType(int t)
    {
        return isInteger(t) ? INTEGER : primitive(t);
    }

    /** Round a double to precision digits after the point (before it when negative), with a
        tie rounded toward +INF or to even. The double is converted to the xs:decimal of its
        exact value first, as F&amp;O says, so round-half-to-even(xs:float(0.05), 1) is 0.1 since
        the float is slightly above 0.05. */
    // xp3_round_double_precision
    static double roundDoublePrecision(double d, long precision, boolean halfEven)
    {
        if (Double.isNaN(d) || Double.isInfinite(d) || d == 0) return d;
        // An integer double (beyond 2^53 all are) has nothing after the point, a double has no
        // digits beyond 1100 after the point, and none is half of 10^309.
        if (precision >= 0 && Math.abs(d) >= 9007199254740992.0) return d;
        if (precision > 1100) return d;
        if (precision < -308) return Math.copySign(0.0, d);
        Dec[] v = new Dec[1];
        int mode = halfEven ? XPath31Decimal.ROUND_HALF_EVEN : XPath31Decimal.ROUND_HALF_CEILING;
        if (precision <= XPath31Decimal.DEC_MAX_SCALE && precision >= -37 && Math.abs(d) < 1e37 &&
            XPath31Decimal.fromDouble(d, v) == XPath31Decimal.DEC_OK &&
            XPath31Decimal.quantize(v[0], (int)precision, mode, v) == XPath31Decimal.DEC_OK)
        {
            double back = XPath31Decimal.toDouble(v[0]);
            return back == 0 ? Math.copySign(0.0, d) : back;
        }
        // Beyond the decimals (tiny values with a large precision, huge ones with a negative
        // one): scale with doubles, which may be off in the last digit.
        if (precision > 300) return d;
        double p = Double.parseDouble("1e" + -precision);
        double q = d / p;
        double x = halfEven ? Math.rint(q) : Math.floor(q + 0.5);
        // The nearest double of the decimal digits.
        if (precision > 0 && Math.abs(x) < 9007199254740992.0) x = Double.parseDouble((long)x + "e" + -precision);
        else x *= p;
        return x == 0 ? Math.copySign(0.0, d) : x;
    }

    // xp3_eval_round
    private static Seq evalRound(Ctx c, Ast a, Focus f)
    {
        Item x = argNumericOpt(c, a, 0, f);
        if (x == null) return new Seq();
        long precision = a.kids.size() > 1 ? position(argInteger(c, a, 1, f)) : 0;
        boolean halfEven = a.op == FN_ROUND_HALF_TO_EVEN;
        int t = numericResultType(x.t);
        if (isDecimal(x.t))
        {
            precision = Math.min(precision, XPath31Decimal.DEC_MAX_SCALE);
            if (precision < -76) return seq1(decItem(t, XPath31Decimal.fromInt64(0)));
            return seq1(decItem(t, quantize(a, x.dec, (int)precision, halfEven ? XPath31Decimal.ROUND_HALF_EVEN : XPath31Decimal.ROUND_HALF_CEILING)));
        }
        double d = x.d;
        if (precision == 0 && !halfEven)
        {
            double r = roundDouble(d);
            return seq1(doubleItem(t, r == 0 ? Math.copySign(0.0, d) : r));
        }
        return seq1(doubleItem(t, roundDoublePrecision(d, precision, halfEven)));
    }

    private static Dec quantize(Ast a, Dec d, int scale, int mode)
    {
        Dec[] r = new Dec[1];
        if (XPath31Decimal.quantize(d, scale, mode, r) != XPath31Decimal.DEC_OK)
        {
            throw raise("FOAR0002", "the result of fn:" + a.local + " does not fit in 38 digits");
        }
        return r[0];
    }

    /** Prepare the values of sum, avg, min and max: atomized, untyped values become xs:double. */
    // xp3_aggregate_values
    private static Seq aggregateValues(Ctx c, Ast a, Focus f)
    {
        Seq r = new Seq();
        for (Item it : atomize(eval(c, a.kids.get(0), f)).it) r.it.add(it.t == UNTYPED ? castOrRaise(c.st, it, DOUBLE) : it);
        return r;
    }

    // xp3_sum
    private static Item sum(Ctx c, Ast a, Seq s)
    {
        // Numbers, or yearMonthDurations, or dayTimeDurations.
        int kind = 0;
        for (int i = 0; i < s.n(); i++)
        {
            int t = s.get(i).t;
            int k = isNumeric(t) ? 1 : (t == YEARMONTH_DURATION ? 2 : (t == DAYTIME_DURATION ? 3 : 0));
            if (k == 0) throw raise("FORG0006", "fn:" + a.local + " of " + typeName(t) + " is not defined");
            if (i > 0 && k != kind) throw notDefinedFor(a, s, t);
            kind = k;
        }
        // One item is the result as it is, eg an xs:unsignedShort stays one.
        Item r = s.get(0);
        for (int i = 1; i < s.n(); i++) r = arith(c, OP_ADD, r, s.get(i));
        return r;
    }

    private static XPath31Error notDefinedFor(Ast a, Seq s, int t)
    {
        return raise("FORG0006", "fn:" + a.local + " of " + typeName(s.get(0).t) + " and " + typeName(t) + " is not defined");
    }

    /** The type min and max promote the values to: xs:double or xs:float for numbers that mix
        with them, xs:string for xs:anyURI mixed with strings, else -1 for no promotion. The
        values must be comparable, FORG0006 otherwise. */
    // xp3_minmax_promotion
    private static int minmaxPromotion(Ast a, Seq s)
    {
        int kind = 0;
        boolean hasDouble = false, hasFloat = false, hasString = false, hasUri = false;
        for (int i = 0; i < s.n(); i++)
        {
            int t = s.get(i).t;
            int p = primitive(t);
            // 1 numbers, 2 strings, 3 and 4 the two ordered durations, else the primitive type,
            // which must be ordered.
            int k = isNumeric(t) ? 1 : (isStringlike(t) ? 2 : p + 10);
            if (t == YEARMONTH_DURATION) k = 3;
            if (t == DAYTIME_DURATION) k = 4;
            if (k >= 10 && p != BOOLEAN && p != HEX_BINARY && p != BASE64_BINARY && p != DATETIME && p != DATE && p != TIME)
            {
                throw raise("FORG0006", "fn:" + a.local + " of " + typeName(t) + " is not defined");
            }
            if (i > 0 && k != kind) throw notDefinedFor(a, s, t);
            kind = k;
            if (p == DOUBLE) hasDouble = true;
            if (p == FLOAT) hasFloat = true;
            if (p == STRING) hasString = true;
            if (p == ANYURI) hasUri = true;
        }
        if (kind == 1) return hasDouble ? DOUBLE : (hasFloat ? FLOAT : -1);
        if (kind == 2 && hasString && hasUri) return STRING;
        return -1;
    }

    // xp3_eval_minmax
    private static Seq evalMinmax(Ctx c, Ast a, Focus f)
    {
        Seq s = aggregateValues(c, a, f);
        XPath31Collation coll = argCollation(c, a, 1, f);
        if (s.n() == 0) return s;
        int t = minmaxPromotion(a, s);
        boolean wantMax = a.op == FN_MAX;
        Item best = null;
        for (Item it : s.it)
        {
            if (t >= 0 && primitive(it.t) != t) it = castOrRaise(c.st, it, t);
            if (isNumeric(it.t) && !isDecimal(it.t) && Double.isNaN(it.d)) return seq1(it);
            if (best == null) best = it;
            else
            {
                c.collation = coll;
                int r = compareAtomic(c, it, best, OP_LT);
                c.collation = c.st.defaultCollation;
                if (wantMax ? r == 1 : r == -1) best = it;
            }
        }
        return seq1(best);
    }

    /** pow of C: 1 to any power is 1, and so is -1 to an infinite one, which Java says is NaN. */
    static double pow(double x, double y)
    {
        return x == 1 || (x == -1 && Double.isInfinite(y)) ? 1 : Math.pow(x, y);
    }

    // The results of C and Java can differ in the last digit, neither rounds all of them correctly.
    // These are the ones that differ the least from glibc, log10 of StrictMath and the others of Math.

    // xp3_eval_math
    private static Seq evalMath(Ctx c, Ast a, Focus f)
    {
        if (a.op == FN_MATH_PI) return seq1(doubleItem(DOUBLE, Math.PI));
        if (a.op == FN_MATH_ATAN2)
        {
            double y = argDouble(c, a, 0, f, false);
            return seq1(doubleItem(DOUBLE, Math.atan2(y, argDouble(c, a, 1, f, false))));
        }
        Double arg = argDouble(c, a, 0, f, true);
        if (arg == null) return new Seq();
        double x = arg, r;
        switch (a.op)
        {
            case FN_MATH_EXP: r = Math.exp(x); break;
            case FN_MATH_EXP10: r = pow(10.0, x); break;
            case FN_MATH_LOG: r = Math.log(x); break;
            case FN_MATH_LOG10: r = StrictMath.log10(x); break;
            case FN_MATH_SQRT: r = Math.sqrt(x); break;
            case FN_MATH_SIN: r = Math.sin(x); break;
            case FN_MATH_COS: r = Math.cos(x); break;
            case FN_MATH_TAN: r = Math.tan(x); break;
            case FN_MATH_ASIN: r = Math.asin(x); break;
            case FN_MATH_ACOS: r = Math.acos(x); break;
            case FN_MATH_ATAN: r = Math.atan(x); break;
            default: // FN_MATH_POW
            {
                Item p = argNumericOpt(c, a, 1, f);
                if (p == null) throw raise("XPTY0004", "the exponent of math:pow is one number, not an empty sequence");
                r = pow(x, numericValue(p));
                break;
            }
        }
        return seq1(doubleItem(DOUBLE, r));
    }

    // xp3_eval_numeric_function
    private static Seq evalNumericFunction(Ctx c, Ast a, Focus f)
    {
        switch (a.op)
        {
            case FN_ABS:
            case FN_CEILING:
            case FN_FLOOR:
            {
                Item x = argNumericOpt(c, a, 0, f);
                if (x == null) return new Seq();
                int t = numericResultType(x.t);
                if (isDecimal(x.t))
                {
                    if (a.op == FN_ABS) return seq1(decItem(t, XPath31Decimal.abs(x.dec)));
                    return seq1(decItem(t, quantize(a, x.dec, 0, a.op == FN_CEILING ? XPath31Decimal.ROUND_CEILING : XPath31Decimal.ROUND_FLOOR)));
                }
                return seq1(doubleItem(t, a.op == FN_ABS ? Math.abs(x.d) : (a.op == FN_CEILING ? Math.ceil(x.d) : Math.floor(x.d))));
            }
            case FN_ROUND:
            case FN_ROUND_HALF_TO_EVEN:
                return evalRound(c, a, f);
            case FN_SUM:
            {
                Seq s = aggregateValues(c, a, f);
                if (s.n() == 0)
                {
                    if (a.kids.size() < 2) return seq1(integerItem(0));
                    Seq zero = atomize(eval(c, a.kids.get(1), f));
                    if (zero.n() > 1) throw raise("XPTY0004", "the zero of fn:sum is at most one atomic value, not " + zero.n() + " items");
                    return zero;
                }
                if (a.kids.size() > 1) eval(c, a.kids.get(1), f);
                return seq1(sum(c, a, s));
            }
            case FN_AVG:
            {
                Seq s = aggregateValues(c, a, f);
                if (s.n() == 0) return s;
                return seq1(arith(c, OP_DIV, sum(c, a, s), integerItem(s.n())));
            }
            case FN_MIN:
            case FN_MAX:
                return evalMinmax(c, a, f);
            default:
                return evalMath(c, a, f);
        }
    }

    private static final String XML_NS = "http://www.w3.org/XML/1998/namespace";

    // xp3_qname_item
    private static Seq qnameResult(String uri, String prefix, String local)
    {
        return seq1(qnameItem(QNAME, new QName(uri != null && !uri.isEmpty() ? uri : null, prefix != null && !prefix.isEmpty() ? prefix : null, local)));
    }

    /** The namespace of prefix (null for the default namespace) in scope on the element,
        null when it is not declared. */
    // xp3_in_scope_uri
    static String inScopeUri(XmlNode e, String prefix)
    {
        if ("xml".equals(prefix)) return XML_NS;
        XmlNs ns = XmlDomApi.nsLookupPrefix(e, prefix);
        String uri = ns != null ? XmlDomApi.nsHref(ns) : null;
        return uri != null && !uri.isEmpty() ? uri : null;
    }

    /** Split a lexical QName into prefix (null for none) and local, null when it is not one. */
    // xp3_split_qname
    static String[] splitQname(String s)
    {
        if (!isName(s, true, false)) return null;
        int colon = s.indexOf(':');
        if (colon < 0) return new String[] { null, s };
        if (colon == 0 || s.indexOf(':', colon + 1) >= 0 || colon + 1 == s.length()) return null;
        return new String[] { s.substring(0, colon), s.substring(colon + 1) };
    }

    private static String[] argQname(String lexical)
    {
        String[] q = splitQname(lexical);
        if (q == null) throw raise("FOCA0002", "\"" + cutBytes(lexical, 100) + "\" is not a lexical QName");
        return q;
    }

    /** The lexical name of an element or attribute as written, prefix:local. */
    // xp3_node_qname
    static String nodeQname(XmlNode n)
    {
        String prefix = XmlDomApi.nodeNsUri(n) != null ? XmlDomApi.nodeNsPrefix(n) : null;
        String local = XmlDomApi.nodeName(n);
        return prefix == null || prefix.isEmpty() ? local : prefix + ":" + local;
    }

    /** The value of the xml:lang attribute of the element, null when it has none. */
    // xp3_xml_lang
    private static String xmlLang(XmlNode e)
    {
        for (XmlAttr at : XmlDomApi.nodeAttrs(e))
        {
            XmlNode an = XmlDomApi.attrNode(at);
            if (isXmlName(an, "lang")) return stringValue(an);
        }
        return null;
    }

    // An attribute xml:name, also when the prefix is only a part of the name.
    private static boolean isXmlName(XmlNode attr, String name)
    {
        String uri = XmlDomApi.nodeNsUri(attr);
        return uri == null ? XmlDomApi.nodeName(attr).equals("xml:" + name) : uri.equals(XML_NS) && XmlDomApi.nodeName(attr).equals(name);
    }

    private static char asciiUpper(char ch)
    {
        return ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : ch;
    }

    // xp3_lang
    private static boolean lang(String lang, XmlNode n)
    {
        String theLang = null;
        for (XmlNode p = n; p != null && theLang == null; p = parent(p))
        {
            if (XmlDomApi.nodeKind(p) == XmlDomApi.ELEMENT) theLang = xmlLang(p);
        }
        if (theLang == null || theLang.length() < lang.length()) return false;
        for (int i = 0; i < lang.length(); i++) if (asciiUpper(lang.charAt(i)) != asciiUpper(theLang.charAt(i))) return false;
        return theLang.length() == lang.length() || theLang.charAt(lang.length()) == '-';
    }

    /** The kind of ID of an attribute: 1 for an ID (xml:id or declared ID in the dtd), 2 for
        IDREF and 3 for IDREFS, as declared in the dtd, else 0. */
    // xp3_id_kind
    private static int idKind(XmlNode dtd, XmlNode e, XmlNode attr)
    {
        if (isXmlName(attr, "id")) return 1;
        if (dtd == null) return 0;
        // The text is "<!ATTLIST element attribute TYPE ...".
        String start = "<!ATTLIST " + XmlDomApi.nodeName(e) + " " + XmlDomApi.nodeName(attr) + " ";
        for (XmlNode d = XmlDomApi.nodeFirstChild(dtd); d != null; d = XmlDomApi.nodeNext(d))
        {
            if (XmlDomApi.nodeKind(d) != XmlDomApi.ATTRIBUTE_DECL) continue;
            String t = XmlDomApi.nodeContent(d);
            if (t == null || !t.startsWith(start)) continue;
            int end = t.indexOf(' ', start.length());
            switch (t.substring(start.length(), end < 0 ? t.length() : end))
            {
                case "ID": return 1;
                case "IDREF": return 2;
                case "IDREFS": return 3;
                default: return 0;
            }
        }
        return 0;
    }

    /** The whitespace separated tokens of the string. */
    // xp3_tokens
    private static List<String> tokens(String s)
    {
        List<String> r = new ArrayList<>();
        int p = 0;
        while (p < s.length())
        {
            while (p < s.length() && isWs(s.charAt(p))) p++;
            int start = p;
            while (p < s.length() && !isWs(s.charAt(p))) p++;
            if (p > start) r.add(s.substring(start, p));
        }
        return r;
    }

    /** fn:id, fn:element-with-id and fn:idref: the elements with an ID, or the attributes with
        an IDREF, that are in the list of argument 0, in the tree of the node of argument 1. */
    // xp3_eval_id
    private static Seq evalId(Ctx c, Ast a, Focus f)
    {
        boolean idref = a.op == FN_IDREF;
        List<String> tokens = new ArrayList<>();
        for (Item it : atomize(eval(c, a.kids.get(0), f)).it)
        {
            if (!isStringlike(it.t)) throw raise("XPTY0004", "argument 1 of fn:" + a.local + " is xs:string*, not " + typeName(it.t));
            // The argument of fn:idref has one id in each string.
            if (idref) tokens.add(it.s);
            else tokens.addAll(tokens(it.s));
        }
        XmlNode n = argNodeOpt(c, a, 1, f);
        if (n == null) throw raise("XPTY0004", "argument 2 of fn:" + a.local + " is one node");
        XmlNode root = root(n);
        if (XmlDomApi.nodeKind(root) != XmlDomApi.DOCUMENT) throw raise("FODC0001", "the node of fn:" + a.local + " is not in a document");
        XmlNode dtd = XmlDomApi.domDtd(XmlDomApi.nodeDom(root));
        Seq r = new Seq();
        Set<String> found = new HashSet<>(); // The ID values found so far, the first element wins.
        for (XmlNode e = root; e != null; e = nextInSubtree(root, e))
        {
            if (XmlDomApi.nodeKind(e) != XmlDomApi.ELEMENT) continue;
            boolean added = false;
            for (XmlAttr at : XmlDomApi.nodeAttrs(e))
            {
                XmlNode an = XmlDomApi.attrNode(at);
                int kind = idKind(dtd, e, an);
                if (kind == 0) continue;
                List<String> v = tokens(stringValue(an));
                if (!idref && kind == 1 && v.size() == 1)
                {
                    if (!added && tokens.contains(v.get(0)) && !found.contains(v.get(0)))
                    {
                        r.it.add(nodeItem(e));
                        added = true;
                    }
                    found.add(v.get(0));
                }
                if (idref && kind >= 2 && !Collections.disjoint(v, tokens)) r.it.add(nodeItem(an));
            }
        }
        return r;
    }

    /** The index of n in the sorted nodes s, or -1. */
    // xp3_find_node
    private static int findNode(Seq s, XmlNode n)
    {
        int lo = 0, hi = s.n();
        while (lo < hi)
        {
            int mid = (lo + hi) >>> 1;
            int r = compareOrder(s.get(mid).n, n);
            if (r == 0) return mid;
            if (r < 0) lo = mid + 1;
            else hi = mid;
        }
        return -1;
    }

    // xp3_eval_innermost_outermost
    private static Seq evalInnermostOutermost(Ctx c, Ast a, Focus f)
    {
        Seq sorted = new Seq();
        for (Item it : eval(c, a.kids.get(0), f).it)
        {
            if (it.t != NODE) throw raise("XPTY0004", "fn:" + a.local + " takes nodes, not " + typeName(it.t));
            sorted.it.add(it);
        }
        sortNodes(sorted);
        // hasKin[i]: node i has an ancestor (outermost) or a descendant (innermost) in the set.
        boolean[] hasKin = new boolean[sorted.n()];
        for (int i = 0; i < hasKin.length; i++)
        {
            for (XmlNode p = parent(sorted.get(i).n); p != null; p = parent(p))
            {
                int j = findNode(sorted, p);
                if (j < 0) continue;
                if (a.op == FN_OUTERMOST)
                {
                    hasKin[i] = true;
                    break;
                }
                hasKin[j] = true;
            }
        }
        Seq r = new Seq();
        for (int i = 0; i < hasKin.length; i++) if (!hasKin[i]) r.it.add(sorted.get(i));
        return r;
    }

    /** A name for the node: the number of its tree and its position in document order. */
    // xp3_generate_id
    private static String generateId(XmlNode n)
    {
        XmlNode root = root(n);
        int i = 0;
        for (XmlNode p = root; p != null; p = nextInSubtree(root, p))
        {
            i++;
            if (p == n) break;
            boolean found = false;
            if (XmlDomApi.nodeKind(p) == XmlDomApi.ELEMENT)
            {
                for (XmlAttr at : XmlDomApi.nodeAttrs(p))
                {
                    i++;
                    found = XmlDomApi.attrNode(at) == n;
                    if (found) break;
                }
            }
            if (found) break;
        }
        int tree = XmlDomApi.nodeLine(root);
        return (tree < 0 ? "T" + -tree : "") + "N" + i;
    }

    // xp3_eval_node_function
    private static Seq evalNodeFunction(Ctx c, Ast a, Focus f)
    {
        XmlNode n;
        switch (a.op)
        {
            case FN_QNAME:
            {
                String uri = argString(c, a, 0, f);
                String lexical = argStringOne(c, a, 1, f);
                String[] q = argQname(lexical);
                if (q[0] != null && uri.isEmpty()) throw raise("FOCA0002", "the QName " + cutBytes(lexical, 100) + " has a prefix but no namespace");
                return qnameResult(uri, q[0], q[1]);
            }
            case FN_RESOLVE_QNAME:
            {
                String lexical = argStringOpt(c, a, 0, f);
                XmlNode e = argElement(c, a, 1, f);
                if (lexical == null) return new Seq();
                String[] q = argQname(lexical);
                String uri = inScopeUri(e, q[0]);
                if (q[0] != null && uri == null) throw raise("FONS0004", "the prefix " + q[0] + " is not declared on the element");
                return qnameResult(uri, q[0], q[1]);
            }
            case FN_PREFIX_FROM_QNAME:
            case FN_LOCAL_NAME_FROM_QNAME:
            case FN_NAMESPACE_URI_FROM_QNAME:
            {
                Seq s = atomize(eval(c, a.kids.get(0), f));
                if (s.n() == 0) return s;
                if (s.n() == 1 && s.get(0).t == UNTYPED)
                {
                    throw raise("XPTY0117", "fn:" + a.local + " takes an xs:QName, an untyped value cannot be converted to one");
                }
                if (s.n() > 1 || primitive(s.get(0).t) != QNAME) throw raise("XPTY0004", "fn:" + a.local + " takes one xs:QName");
                QName q = s.get(0).q;
                if (a.op == FN_PREFIX_FROM_QNAME) return q.prefix != null ? seq1(stringItem(NCNAME, q.prefix)) : new Seq();
                if (a.op == FN_LOCAL_NAME_FROM_QNAME) return seq1(stringItem(NCNAME, q.local));
                return seq1(stringItem(ANYURI, q.uri != null ? q.uri : ""));
            }
            case FN_NAMESPACE_URI_FOR_PREFIX:
            {
                String prefix = argString(c, a, 0, f);
                XmlNode e = argElement(c, a, 1, f);
                String uri = inScopeUri(e, prefix.isEmpty() ? null : prefix);
                return uri != null ? seq1(stringItem(ANYURI, uri)) : new Seq();
            }
            case FN_IN_SCOPE_PREFIXES:
            {
                // The order is implementation dependent: the declarations from the element up,
                // then xml.
                XmlNode e = argElement(c, a, 0, f);
                Seq r = new Seq();
                Set<String> seen = new HashSet<>();
                for (XmlNode p = e; p != null && XmlDomApi.nodeKind(p) == XmlDomApi.ELEMENT; p = parent(p))
                {
                    for (XmlNs ns : XmlDomApi.nodeNsDecls(p))
                    {
                        String prefix = XmlDomApi.nsPrefix(ns) != null ? XmlDomApi.nsPrefix(ns) : "";
                        if (prefix.equals("xml") || !seen.add(prefix)) continue;
                        String uri = XmlDomApi.nsHref(ns);
                        if (uri != null && !uri.isEmpty()) r.it.add(stringItem(STRING, prefix));
                    }
                }
                // A namespace of the element name that is not declared, as xmq allows.
                String uri = nodeUri(e);
                String prefix = uri != null ? XmlDomApi.nodeNsPrefix(e) : null;
                if (prefix == null) prefix = "";
                if (uri != null && !seen.contains(prefix)) r.it.add(stringItem(STRING, prefix));
                r.it.add(stringItem(STRING, "xml"));
                return r;
            }
            case FN_NAME:
            case FN_LOCAL_NAME:
            case FN_NAMESPACE_URI:
            case FN_NODE_NAME:
            {
                n = argNodeOpt(c, a, 0, f);
                int k = n != null ? XmlDomApi.nodeKind(n) : XmlDomApi.DOCUMENT;
                boolean named = k == XmlDomApi.ELEMENT || k == XmlDomApi.ATTRIBUTE;
                String name = named || k == XmlDomApi.PI || k == XmlDomApi.NAMESPACE ? XmlDomApi.nodeName(n) : null;
                if (name == null) name = "";
                if (a.op == FN_NAME) return stringResult(named ? nodeQname(n) : name);
                if (a.op == FN_LOCAL_NAME) return stringResult(name);
                String uri = named ? nodeUri(n) : null;
                if (a.op == FN_NAMESPACE_URI) return seq1(stringItem(ANYURI, uri != null ? uri : ""));
                return name.isEmpty() ? new Seq() : qnameResult(uri, uri != null ? XmlDomApi.nodeNsPrefix(n) : null, name);
            }
            case FN_NILLED:
                n = argNodeOpt(c, a, 0, f);
                if (n == null || XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) return new Seq();
                // Only a validated element can be nilled, select3 sees untyped trees.
                return seq1(booleanItem(false));
            case FN_ROOT:
                n = argNodeOpt(c, a, 0, f);
                return n != null ? seq1(nodeItem(root(n))) : new Seq();
            case FN_HAS_CHILDREN:
                n = argNodeOpt(c, a, 0, f);
                return seq1(booleanItem(n != null && firstChild(n) != null));
            case FN_INNERMOST:
            case FN_OUTERMOST:
                return evalInnermostOutermost(c, a, f);
            case FN_PATH:
                n = argNodeOpt(c, a, 0, f);
                return n != null ? stringResult(nodePath(n)) : new Seq();
            case FN_LANG:
            {
                String lang = argString(c, a, 0, f);
                n = argNodeOpt(c, a, 1, f);
                if (n == null) throw raise("XPTY0004", "argument 2 of fn:lang is one node");
                return seq1(booleanItem(lang(lang, n)));
            }
            case FN_GENERATE_ID:
                n = argNodeOpt(c, a, 0, f);
                return stringResult(n != null ? generateId(n) : "");
            case FN_ID:
            case FN_IDREF:
            case FN_ELEMENT_WITH_ID:
                return evalId(c, a, f);
            default: // FN_TRACE
            {
                Seq s = eval(c, a.kids.get(0), f);
                String label = a.kids.size() > 1 ? argString(c, a, 1, f) : "";
                StringBuilder b = new StringBuilder("trace: ").append(label).append(label.isEmpty() ? "(" : " (");
                for (int i = 0; i < s.n(); i++)
                {
                    b.append(i > 0 ? ", " : "").append(s.get(i).t == NODE ? nodePath(s.get(i).n) : resultString(s.get(i)));
                }
                byte[] out = utf8(b.append(")\n").toString());
                System.err.write(out, 0, out.length);
                System.err.flush();
                return s;
            }
        }
    }

    // Dates, times and durations ////////////////////////////////////////////////////////////

    /** Zero or one atomic value of the type t (or a type derived from it), untyped is cast to t, null for (). */
    // xp3_arg_typed_opt
    static Item argTypedOpt(Ctx c, Ast a, int i, Focus f, int t)
    {
        Seq s = atomize(eval(c, a.kids.get(i), f));
        if (s.n() == 0) return null;
        if (s.n() > 1) throw raise("XPTY0004", argName(a, i) + " is a sequence of " + s.n() + " items, expected at most one");
        Item it = s.get(0);
        if (it.t == UNTYPED) it = castOrRaise(c.st, it, t);
        if (!derivesFrom(it.t, t)) throw raise("XPTY0004", argName(a, i) + " is " + typeName(it.t) + ", expected " + typeName(t));
        return it;
    }

    /** Seconds and nanoseconds as an xs:decimal, both with the same sign. */
    // xp3_seconds_decimal
    private static Item secondsDecimal(long seconds, int nanos)
    {
        return decItem(DECIMAL, duToDec(new Duration(0, seconds, nanos)));
    }

    // xp3_timezone_duration
    private static Item timezoneDuration(int tz)
    {
        return durationItem(DAYTIME_DURATION, new Duration(0, tz * 60L, 0));
    }

    /** fn:adjust-dateTime-to-timezone and the date and time variants. */
    // xp3_eval_adjust
    private static Seq evalAdjust(Ctx c, Ast a, Focus f, int t)
    {
        Item it = argTypedOpt(c, a, 0, f, t);
        if (it == null) return new Seq();
        boolean hasTz = true;
        int tz = c.implicitTz;
        if (a.kids.size() > 1)
        {
            Item d = argTypedOpt(c, a, 1, f, DAYTIME_DURATION);
            hasTz = d != null;
            if (hasTz)
            {
                if (d.du.nanos != 0 || d.du.seconds % 60 != 0 || d.du.seconds < -14 * 3600 || d.du.seconds > 14 * 3600)
                {
                    throw raise("FODT0003", toString(d) + " is not a valid timezone");
                }
                tz = (int)(d.du.seconds / 60);
            }
        }
        DateTime dt = it.dt.copy();
        if (XPath31DateTime.adjust(dt, hasTz, tz) != XPath31DateTime.DT_OK)
        {
            throw raise("FODT0001", "the adjusted " + typeName(t) + " is out of the range of years");
        }
        XPath31DateTime.normalize(dt, dateKind(t));
        return seq1(dateItem(t, dt));
    }

    /** fn:dateTime($date, $time). */
    // xp3_eval_date_time
    private static Seq evalDateTime(Ctx c, Ast a, Focus f)
    {
        Item d = argTypedOpt(c, a, 0, f, DATE);
        Item t = argTypedOpt(c, a, 1, f, TIME);
        if (d == null || t == null) return new Seq();
        DateTime r = d.dt.copy();
        r.hour = t.dt.hour;
        r.minute = t.dt.minute;
        r.second = t.dt.second;
        r.nanos = t.dt.nanos;
        if (t.dt.hasTz)
        {
            if (r.hasTz && r.tz != t.dt.tz) throw raise("FORG0008", "the date and the time have different timezones");
            r.hasTz = true;
            r.tz = t.dt.tz;
        }
        return seq1(dateItem(DATETIME, r));
    }

    // xp3_eval_date_function
    private static Seq evalDateFunction(Ctx c, Ast a, Focus f)
    {
        int op = a.op;
        if (op >= FN_YEARS_FROM_DURATION && op <= FN_SECONDS_FROM_DURATION)
        {
            Item it = argTypedOpt(c, a, 0, f, DURATION);
            if (it == null) return new Seq();
            Duration d = it.du;
            // The components keep the sign of the duration.
            switch (op)
            {
                case FN_YEARS_FROM_DURATION: return seq1(integerItem(d.months / 12));
                case FN_MONTHS_FROM_DURATION: return seq1(integerItem(d.months % 12));
                case FN_DAYS_FROM_DURATION: return seq1(integerItem(d.seconds / 86400));
                case FN_HOURS_FROM_DURATION: return seq1(integerItem(d.seconds / 3600 % 24));
                case FN_MINUTES_FROM_DURATION: return seq1(integerItem(d.seconds / 60 % 60));
                default: return seq1(secondsDecimal(d.seconds % 60, d.nanos));
            }
        }
        if (op >= FN_YEAR_FROM_DATETIME && op <= FN_TIMEZONE_FROM_TIME)
        {
            int t = op <= FN_TIMEZONE_FROM_DATETIME ? DATETIME : (op <= FN_TIMEZONE_FROM_DATE ? DATE : TIME);
            Item it = argTypedOpt(c, a, 0, f, t);
            if (it == null) return new Seq();
            DateTime d = it.dt;
            switch (op)
            {
                case FN_YEAR_FROM_DATETIME: case FN_YEAR_FROM_DATE: return seq1(integerItem(d.year));
                case FN_MONTH_FROM_DATETIME: case FN_MONTH_FROM_DATE: return seq1(integerItem(d.month));
                case FN_DAY_FROM_DATETIME: case FN_DAY_FROM_DATE: return seq1(integerItem(d.day));
                case FN_HOURS_FROM_DATETIME: case FN_HOURS_FROM_TIME: return seq1(integerItem(d.hour));
                case FN_MINUTES_FROM_DATETIME: case FN_MINUTES_FROM_TIME: return seq1(integerItem(d.minute));
                case FN_SECONDS_FROM_DATETIME: case FN_SECONDS_FROM_TIME: return seq1(secondsDecimal(d.second, d.nanos));
                default: return d.hasTz ? seq1(timezoneDuration(d.tz)) : new Seq();
            }
        }
        switch (op)
        {
            case FN_DATETIME: return evalDateTime(c, a, f);
            case FN_ADJUST_DATETIME_TO_TIMEZONE: return evalAdjust(c, a, f, DATETIME);
            case FN_ADJUST_DATE_TO_TIMEZONE: return evalAdjust(c, a, f, DATE);
            case FN_ADJUST_TIME_TO_TIMEZONE: return evalAdjust(c, a, f, TIME);
            case FN_CURRENT_DATETIME: return seq1(dateItem(DATETIME_STAMP, c.now.copy()));
            case FN_CURRENT_DATE:
            case FN_CURRENT_TIME:
            {
                boolean date = op == FN_CURRENT_DATE;
                DateTime d = c.now.copy();
                XPath31DateTime.normalize(d, date ? XPath31DateTime.DT_DATE : XPath31DateTime.DT_TIME);
                return seq1(dateItem(date ? DATE : TIME, d));
            }
            case FN_IMPLICIT_TIMEZONE: return seq1(timezoneDuration(c.implicitTz));
            default: // FN_PARSE_IETF_DATE
            {
                String s = argStringOpt(c, a, 0, f);
                if (s == null) return new Seq();
                DateTime d = new DateTime();
                if (XPath31DateTime.parseIetf(s, d) != XPath31DateTime.DT_OK)
                {
                    throw raise("FORG0010", "\"" + cutBytes(s, 100) + "\" is not a valid IETF date");
                }
                return seq1(dateItem(DATETIME, d));
            }
        }
    }

    // The path of a node (fn:path) //////////////////////////////////////////////////////////

    // xp3_node_uri
    static String nodeUri(XmlNode n)
    {
        String uri = XmlDomApi.nodeNsUri(n);
        return uri != null && !uri.isEmpty() ? uri : null;
    }

    /** The position of n among the preceding siblings that match the same step of fn:path. */
    // xp3_path_index
    private static int pathIndex(XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        boolean text = k == XmlDomApi.TEXT || k == XmlDomApi.CDATA;
        int i = 1;
        for (XmlNode s = prevSibling(n); s != null; s = prevSibling(s))
        {
            int sk = XmlDomApi.nodeKind(s);
            if (text ? sk != XmlDomApi.TEXT && sk != XmlDomApi.CDATA : sk != k) continue;
            if (text || k == XmlDomApi.COMMENT) i++;
            else if (XmlDomApi.nodeName(s).equals(XmlDomApi.nodeName(n)) && (k == XmlDomApi.PI || sameUri(nodeUri(s), nodeUri(n)))) i++;
        }
        return i;
    }

    // xp3_node_path
    static String nodePath(XmlNode n)
    {
        // The steps from n up to the root.
        String steps = "";
        XmlNode p = n;
        for (; parent(p) != null; p = parent(p))
        {
            String uri = nodeUri(p), name = XmlDomApi.nodeName(p), step = "";
            switch (XmlDomApi.nodeKind(p))
            {
                case XmlDomApi.ELEMENT: step = "Q{" + (uri != null ? uri : "") + "}" + name + "[" + pathIndex(p) + "]"; break;
                case XmlDomApi.ATTRIBUTE: step = "@" + (uri != null ? "Q{" + uri + "}" : "") + name; break;
                case XmlDomApi.TEXT:
                case XmlDomApi.CDATA: step = "text()[" + pathIndex(p) + "]"; break;
                case XmlDomApi.COMMENT: step = "comment()[" + pathIndex(p) + "]"; break;
                case XmlDomApi.PI: step = "processing-instruction(" + name + ")[" + pathIndex(p) + "]"; break;
                case XmlDomApi.NAMESPACE:
                    step = name != null && !name.isEmpty() ? "namespace::" + name : "namespace::*[Q{" + FN_NS + "}local-name()=\"\"]";
                    break;
                default: break;
            }
            steps = "/" + step + steps;
        }
        if (XmlDomApi.nodeKind(p) != XmlDomApi.DOCUMENT) return "Q{" + FN_NS + "}root()" + steps;
        return steps.isEmpty() ? "/" : steps;
    }

    // The canonical text of a function item, to compare results in the tests: an atomic
    // value is xs:type "value", a node node PATH, a map map{KEY:(V, ...), ...} with the
    // entries ordered by the text of the key, an array [(M, ...), ...], and a function
    // function Q{uri}local#arity, or function anonymous#arity.

    // xp3_canonical_seq
    static String canonicalSeq(Seq s)
    {
        StringBuilder b = new StringBuilder("(");
        for (int i = 0; i < s.n(); i++) b.append(i > 0 ? ", " : "").append(canonical(s.get(i)));
        return b.append(')').toString();
    }

    // xp3_canonical
    static String canonical(Item it)
    {
        if (it.t == NODE) return "node " + nodePath(it.n);
        if (it.t == MAP)
        {
            List<String> entries = new ArrayList<>();
            for (MapEntry e : mapEntries(it.map())) entries.add(canonical(e.key) + ":" + canonicalSeq(e.value));
            entries.sort(XPath31::compareCodePoints);
            return "map{" + String.join(", ", entries) + "}";
        }
        if (it.t == ARRAY)
        {
            List<String> members = new ArrayList<>();
            for (Seq m : it.members()) members.add(canonicalSeq(m));
            return "[" + String.join(", ", members) + "]";
        }
        if (it.t == FUNCTION)
        {
            Fn fn = it.fn();
            String name = fn.local != null ? "Q{" + (fn.uri != null ? fn.uri : "") + "}" + fn.local : "anonymous";
            return "function " + name + "#" + fn.arity;
        }
        return typeName(it.t) + " \"" + toString(it).replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n") + "\"";
    }

    /** The text of an item of the result, a function item as its canonical text. */
    // xp3_make_result
    static String resultString(Item it)
    {
        return isFunctionItem(it.t) ? canonical(it) : toString(it);
    }

    // Regular expressions //////////////////////////////////////////////////////////////////

    /** The compiled expression of the pattern and flags, compiled once per context. Raises
        FORX0001 for invalid flags and FORX0002 for an invalid expression. */
    // xp3_regex
    static XPath31Regex regex(Ctx c, String pattern, String flags)
    {
        String key = flags + "\n" + pattern;
        XPath31Regex re = c.regexes.get(key);
        if (re != null) return re;
        try
        {
            re = new XPath31Regex(pattern, flags, 0);
        }
        catch (XPath31Regex.RegexError e)
        {
            if (e.status == XPath31Regex.BAD_FLAGS) throw raise("FORX0001", e.getMessage());
            if (e.status == XPath31Regex.LIMIT) throw raise("XPDY0130", e.getMessage());
            throw raise("FORX0002", "invalid regular expression \"" + pattern + "\": " + e.getMessage());
        }
        c.regexes.put(key, re);
        return re;
    }

    /** The groups of the next match at or after start, null when there is none. */
    // xp3_regex_next
    static int[] regexNext(XPath31Regex re, String s, int start)
    {
        try
        {
            return re.search(s, start);
        }
        catch (XPath31Regex.RegexError e)
        {
            if (e.status == XPath31Regex.MEMORY) throw raise("XPDY0130", "out of memory");
            throw raise("XPDY0130", "the regular expression needs more than " + XPath31Regex.MAX_STEPS + " steps of backtracking");
        }
    }

    /** FORX0003 when the expression matches the empty string, for replace, tokenize and
        analyze-string. */
    // xp3_regex_not_empty
    private static void regexNotEmpty(Ast a, XPath31Regex re, String pattern)
    {
        boolean empty;
        try
        {
            empty = re.matchesEmpty();
        }
        catch (XPath31Regex.RegexError e)
        {
            throw raise("XPDY0130", "the regular expression needs too many steps of backtracking");
        }
        if (empty) throw raise("FORX0003", "the regular expression \"" + pattern + "\" of fn:" + a.local + " matches the empty string");
    }

    /** Append the replacement of fn:replace for the match in groups: $N is group N, \$ and \\
        are $ and \. FORX0004 for any other $ or \. With literal (the flag q) as is. */
    // xp3_append_replacement
    private static void appendReplacement(StringBuilder b, String repl, boolean literal, String s, int[] groups, int numGroups)
    {
        if (literal)
        {
            b.append(repl);
            return;
        }
        int len = repl.length();
        for (int p = 0; p < len; p++)
        {
            char ch = repl.charAt(p);
            char next = p + 1 < len ? repl.charAt(p + 1) : 0;
            if (ch == '\\')
            {
                if (next != '\\' && next != '$') throw raise("FORX0004", "in the replacement string \\ must be followed by \\ or $");
                b.append(next);
                p++;
            }
            else if (ch == '$')
            {
                if (!isDigit(next)) throw raise("FORX0004", "in the replacement string $ must be followed by a digit");
                // The digits after $ form N, while N is above both the groups and 9 the last
                // digit is taken as a character.
                int d = p + 1;
                int used = 0;
                while (d + used < len && isDigit(repl.charAt(d + used))) used++;
                for (;;)
                {
                    long n = 0;
                    boolean big = false;
                    for (int i = 0; i < used && !big; i++)
                    {
                        n = n * 10 + (repl.charAt(d + i) - '0');
                        big = n > 1000000;
                    }
                    if (big || (n > numGroups && n > 9 && used > 1))
                    {
                        used--;
                        continue;
                    }
                    if (n <= numGroups && groups[2 * (int)n] >= 0) b.append(s, groups[2 * (int)n], groups[2 * (int)n + 1]);
                    break;
                }
                p += used;
            }
            else b.append(ch);
        }
    }

    // xp3_append_text
    private static void appendText(XmlDocument dom, XmlNode parent, String s, int from, int to)
    {
        if (to > from) XmlDomApi.nodeAppendChild(parent, XmlDomApi.nodeNewText(dom, s.substring(from, to)));
    }

    /** The content of a fn:match or fn:group from..to, with the groups inside the group
        parent as fn:group elements. A group outside the range (the last iteration of an
        enclosing repetition did not include it) is left out. */
    // xp3_append_groups
    private static void appendGroups(Ctx c, XPath31Regex re, XmlNs ns, XmlNode parent, String s, int[] groups, int from, int to, int parentGroup)
    {
        XmlDocument dom = c.constructed;
        int at = from;
        for (int g = parentGroup + 1; g <= re.numGroups(); g++)
        {
            if (re.groupParent(g) != parentGroup) continue;
            int gs = groups[2 * g], ge = groups[2 * g + 1];
            if (gs < 0 || gs < at || ge > to) continue;
            appendText(dom, parent, s, at, gs);
            XmlNode e = XmlDomApi.nodeNewElement(dom, "group", ns);
            XmlDomApi.nodeAppendChild(parent, e);
            XmlDomApi.nodeAppendAttr(e, "nr", null, Integer.toString(g));
            appendGroups(c, re, ns, e, s, groups, gs, ge, g);
            at = ge;
        }
        appendText(dom, parent, s, at, to);
    }

    // xp3_eval_regex_function
    private static Seq evalRegexFunction(Ctx c, Ast a, Focus f)
    {
        if (a.op == FN_TOKENIZE && a.kids.size() == 1)
        {
            // tokenize($input) is tokenize(normalize-space($input), ' ').
            Seq r = new Seq();
            for (String t : tokens(argString(c, a, 0, f))) r.it.add(stringItem(STRING, t));
            return r;
        }
        String input = argString(c, a, 0, f);
        String pattern = argStringOne(c, a, 1, f);
        int flagsArg = a.op == FN_REPLACE ? 3 : 2;
        String flags = a.kids.size() > flagsArg ? argStringOne(c, a, flagsArg, f) : "";
        String replacement = a.op == FN_REPLACE ? argStringOne(c, a, 2, f) : null;
        XPath31Regex re = regex(c, pattern, flags);
        int len = input.length();
        if (a.op == FN_MATCHES) return seq1(booleanItem(regexNext(re, input, 0) != null));
        regexNotEmpty(a, re, pattern);
        int at = 0, from = 0;
        int[] groups;
        switch (a.op)
        {
            case FN_REPLACE:
            {
                boolean literal = flags.indexOf('q') >= 0;
                StringBuilder b = new StringBuilder();
                while (at <= len && (groups = regexNext(re, input, at)) != null)
                {
                    b.append(input, at, groups[0]);
                    appendReplacement(b, replacement, literal, input, groups, re.numGroups());
                    at = groups[1];
                    if (groups[1] == groups[0])
                    {
                        // An empty match in context, eg $ with the flag m, the next character is kept.
                        if (at >= len) break;
                        int ch = input.codePointAt(at);
                        b.appendCodePoint(ch);
                        at += Character.charCount(ch);
                    }
                }
                return stringResult(b.append(input, Math.min(at, len), len).toString());
            }
            case FN_TOKENIZE:
            {
                Seq r = new Seq();
                if (len == 0) return r;
                while (at <= len && (groups = regexNext(re, input, at)) != null)
                {
                    if (groups[1] == groups[0])
                    {
                        if (groups[1] >= len) break;
                        at = groups[1] + Character.charCount(input.codePointAt(groups[1]));
                        continue;
                    }
                    r.it.add(stringItem(STRING, input.substring(from, groups[0])));
                    at = from = groups[1];
                }
                r.it.add(stringItem(STRING, input.substring(from)));
                return r;
            }
            default: // FN_ANALYZE_STRING
            {
                if (c.constructed == null) c.constructed = XmlDomApi.domNew();
                XmlDocument dom = c.constructed;
                XmlNode root = XmlDomApi.nodeNewElement(dom, "analyze-string-result", null);
                numberTree(c, root);
                XmlNs ns = XmlDomApi.nsDeclare(root, null, FN_NS);
                XmlDomApi.nodeSetNs(root, ns);
                while (at <= len && (groups = regexNext(re, input, at)) != null)
                {
                    if (groups[1] == groups[0])
                    {
                        if (groups[1] >= len) break;
                        at = groups[1] + Character.charCount(input.codePointAt(groups[1]));
                        continue;
                    }
                    if (groups[0] > from) appendNonMatch(dom, root, ns, input, from, groups[0]);
                    XmlNode m = XmlDomApi.nodeNewElement(dom, "match", ns);
                    XmlDomApi.nodeAppendChild(root, m);
                    appendGroups(c, re, ns, m, input, groups, groups[0], groups[1], 0);
                    at = from = groups[1];
                }
                if (from < len) appendNonMatch(dom, root, ns, input, from, len);
                return seq1(nodeItem(root));
            }
        }
    }

    private static void appendNonMatch(XmlDocument dom, XmlNode root, XmlNs ns, String s, int from, int to)
    {
        XmlNode nm = XmlDomApi.nodeNewElement(dom, "non-match", ns);
        XmlDomApi.nodeAppendChild(root, nm);
        appendText(dom, nm, s, from, to);
    }

    // Formatting ////////////////////////////////////////////////////////////////////////////

    /** Resolve an EQName or lexical QName given as a string at run time (the decimal format
        name of format-number, the calendar of the date formatting) to { uri, local }, null when
        it is not one or its prefix is not declared. An unprefixed name is in no namespace. */
    // xp3_resolve_runtime_qname
    private static String[] resolveRuntimeQname(Ctx c, String s)
    {
        String t = trim(s);
        if (t.startsWith("Q{"))
        {
            int close = t.indexOf('}');
            if (close < 0 || !isName(t.substring(close + 1), false, false)) return null;
            return new String[] { t.substring(2, close), t.substring(close + 1) };
        }
        String[] q = splitQname(t);
        if (q == null) return null;
        if (q[0] == null) return new String[] { null, q[1] };
        String uri = null;
        boolean found = false;
        for (String[] ns : c.st.namespaces)
        {
            if (found || !ns[0].equals(q[0])) continue;
            uri = ns[1];
            found = true;
        }
        for (int i = 0; i < numPredeclared(c.st) && !found; i++)
        {
            if (!PREDECLARED[i][0].equals(q[0])) continue;
            uri = PREDECLARED[i][1];
            found = true;
        }
        return found ? new String[] { uri, q[1] } : null;
    }

    // xp3_eval_format_function
    private static Seq evalFormatFunction(Ctx c, Ast a, Focus f)
    {
        int n = a.kids.size();
        switch (a.op)
        {
            case FN_FORMAT_INTEGER:
            {
                Item it = argTypedOpt(c, a, 0, f, INTEGER);
                String picture = argStringOne(c, a, 1, f);
                if (n > 2) argStringOpt(c, a, 2, f);
                // The picture is checked also for an empty sequence.
                String r = XPath31Format.formatInteger(it != null ? it.dec : XPath31Decimal.fromInt64(0), picture);
                return stringResult(it != null ? r : "");
            }
            case FN_FORMAT_NUMBER:
            {
                Item it = argNumericOpt(c, a, 0, f);
                String picture = argStringOne(c, a, 1, f);
                String name = n > 2 ? argStringOpt(c, a, 2, f) : null;
                String[] q = name != null ? resolveRuntimeQname(c, name) : null;
                if (name != null && q == null)
                {
                    throw raise("FODF1280", "the decimal format name \"" + name + "\" is not a QName with a declared prefix");
                }
                DecimalFormat df = q == null ? new DecimalFormat() : null;
                for (NamedDecimalFormat d : c.st.decimalFormats)
                {
                    if (q == null ? d.local == null : d.local != null && d.local.equals(q[1]) && sameUri(d.uri, q[0])) df = d.format;
                }
                if (df == null) throw raise("FODF1280", "there is no decimal format named " + name);
                boolean isDouble = it == null || it.t == DOUBLE || it.t == FLOAT;
                return stringResult(XPath31Format.formatNumber(isDouble ? null : it.dec, it == null ? Double.NaN : it.d,
                                                               it != null && it.t == FLOAT, picture, df));
            }
            default: // FN_FORMAT_DATE, FN_FORMAT_TIME, FN_FORMAT_DATETIME
            {
                int t = a.op == FN_FORMAT_DATE ? DATE : a.op == FN_FORMAT_TIME ? TIME : DATETIME;
                Item it = argTypedOpt(c, a, 0, f, t);
                String picture = argStringOne(c, a, 1, f);
                String language = null, calendar = null;
                if (n > 2)
                {
                    language = argStringOpt(c, a, 2, f);
                    String cal = argStringOpt(c, a, 3, f);
                    argStringOpt(c, a, 4, f);
                    if (cal != null)
                    {
                        String[] q = resolveRuntimeQname(c, cal);
                        if (q == null) throw raise("FOFD1340", "the calendar \"" + cal + "\" is not a QName with a declared prefix");
                        calendar = q[0] != null && !q[0].isEmpty() ? "" : q[1];
                    }
                }
                if (it == null) return new Seq();
                return stringResult(XPath31Format.formatDate(it.dt, dateKind(t), picture, language, calendar));
            }
        }
    }

    // Json //////////////////////////////////////////////////////////////////////////////////

    /** The number of bytes in UTF-8 of the first end chars of s. */
    static int utf8Length(String s, int end)
    {
        int n = 0;
        for (int i = 0; i < end; i++)
        {
            char c = s.charAt(i);
            // A surrogate pair is 4 bytes.
            n += c < 0x80 ? 1 : (c < 0x800 || Character.isSurrogate(c) ? 2 : 3);
        }
        return n;
    }

    /** The value of an option in the options map, null when the map (that can be null) does not have it. */
    // xp3_option
    private static Seq option(Ctx c, XMap m, String name)
    {
        MapEntry e = m != null ? mapFind(c, m, stringItem(STRING, name)) : null;
        return e != null ? e.value : null;
    }

    // xp3_option_what
    private static String optionWhat(String name, String fn)
    {
        return cutBytes("option " + name + " of fn:" + fn, 127);
    }

    /** An option of type xs:boolean, or xs:boolean? when optional (the empty sequence gives the
        default). */
    // xp3_option_boolean
    static boolean optionBoolean(Ctx c, XMap m, String name, boolean optional, boolean def, String fn)
    {
        Seq v = option(c, m, name);
        if (v == null) return def;
        Seq s = coerce(c, v, newSeqtype(ST_ATOMIC, BOOLEAN, optional ? '?' : 0), optionWhat(name, fn));
        return s.n() > 0 ? s.get(0).b : def;
    }

    /** An option of type xs:string, or xs:string? when optional, null when it is not given. */
    // xp3_option_string
    static String optionString(Ctx c, XMap m, String name, boolean optional, String fn)
    {
        Seq v = option(c, m, name);
        if (v == null) return null;
        Seq s = coerce(c, v, newSeqtype(ST_ATOMIC, STRING, optional ? '?' : 0), optionWhat(name, fn));
        return s.n() > 0 ? s.get(0).s : null;
    }

    // What to do with the duplicate keys of a JSON object.
    private static final int DUP_REJECT = 0, DUP_USE_FIRST = 1, DUP_USE_LAST = 2, DUP_RETAIN = 3;

    /** Xp3JsonOptions. */
    private static final class JsonOptions
    {
        boolean liberal;
        boolean escape;
        Item fallback;   // null for none.
        int duplicates;
    }

    /** The options of parse-json and json-doc, or of json-to-xml, in argument i. */
    // xp3_json_options
    private static JsonOptions jsonOptions(Ctx c, Ast a, Focus f, int i)
    {
        boolean toXml = a.op == FN_JSON_TO_XML;
        String fn = a.local;
        XMap m = a.kids.size() > i ? argMap(c, a, i, f) : null;
        JsonOptions o = new JsonOptions();
        o.liberal = optionBoolean(c, m, "liberal", false, false, fn);
        o.escape = optionBoolean(c, m, "escape", false, false, fn);
        boolean validate = toXml && optionBoolean(c, m, "validate", false, false, fn);
        String dup = optionString(c, m, "duplicates", false, fn);
        o.duplicates = toXml ? (validate ? DUP_REJECT : DUP_RETAIN) : DUP_USE_FIRST;
        if (dup != null)
        {
            if (dup.equals("reject")) o.duplicates = DUP_REJECT;
            else if (dup.equals("use-first")) o.duplicates = DUP_USE_FIRST;
            else if (!toXml && dup.equals("use-last")) o.duplicates = DUP_USE_LAST;
            else if (toXml && dup.equals("retain") && !validate) o.duplicates = DUP_RETAIN;
            else throw raise("FOJS0005", "\"" + dup + "\" is not a valid value of the option duplicates of fn:" + fn);
        }
        Seq fb = option(c, m, "fallback");
        if (fb != null)
        {
            SeqType st = newSeqtype(ST_FUNCTION, 0, (char)0);
            st.params.add(null);
            Seq s = coerce(c, fb, st, optionWhat("fallback", fn));
            if (o.escape) throw raise("FOJS0005", "fn:" + fn + " cannot have both the option fallback and escape true()");
            o.fallback = s.get(0);
        }
        if (validate) throw raise("FOJS0004", "fn:json-to-xml cannot validate, XPath 3.1 in xmq is not schema aware");
        return o;
    }

    /** The text of a JSON string token: the escapes decoded, or with the option escape the
        special characters escaped. A character that is not an XML character goes to the
        fallback function, or becomes U+FFFD. */
    // xp3_json_text
    private static String jsonText(Ctx c, String raw, JsonOptions o)
    {
        StringBuilder b = new StringBuilder();
        int n;
        for (int p = 0; p < raw.length(); p += n)
        {
            int cp = XPath31Json.stringChar(raw, p);
            n = XPath31Json.stringCharLength(raw, p);
            boolean xmlOk = isXmlChar(cp);
            if (o.escape)
            {
                if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || !xmlOk || cp == '\\')
                {
                    int two = "\b\f\n\r\t\\".indexOf(cp);
                    if (two >= 0) b.append('\\').append("bfnrt\\".charAt(two));
                    else b.append(String.format("\\u%04X", cp));
                }
                else b.appendCodePoint(cp);
            }
            else if (xmlOk) b.appendCodePoint(cp);
            else if (o.fallback != null)
            {
                Seq r = callFunction(c, o.fallback, stringResult(raw.substring(p, p + n)));
                r = coerce(c, r, newSeqtype(ST_ATOMIC, STRING, (char)0), "result of the fallback function");
                b.append(r.get(0).s);
            }
            else b.append('\uFFFD');
        }
        return b.toString();
    }

    /** parse-json: a JSON value as an XDM value. */
    // xp3_json_to_xdm
    private static Seq jsonToXdm(Ctx c, XPath31Json.Value v, JsonOptions o)
    {
        switch (v.kind)
        {
            case XPath31Json.OBJECT:
            {
                XMap m = new XMap();
                for (int i = 0; i < v.kids.size(); i++)
                {
                    Item key = stringItem(STRING, jsonText(c, v.keys.get(i), o));
                    if (mapFind(c, m, key) != null)
                    {
                        if (o.duplicates == DUP_REJECT) throw raise("FOJS0003", "the JSON object has the key \"" + key.s + "\" twice");
                        if (o.duplicates == DUP_USE_FIRST) continue;
                    }
                    mapSet(c, m, key, jsonToXdm(c, v.kids.get(i), o));
                }
                return seq1(mapItem(m));
            }
            case XPath31Json.ARRAY:
            {
                Seq[] members = new Seq[v.kids.size()];
                for (int i = 0; i < members.length; i++) members[i] = jsonToXdm(c, v.kids.get(i), o);
                return seq1(arrayItem(members));
            }
            case XPath31Json.STRING: return stringResult(jsonText(c, v.text, o));
            case XPath31Json.NUMBER: return seq1(doubleItem(DOUBLE, parseDouble(v.text)));
            case XPath31Json.TRUE:
            case XPath31Json.FALSE: return seq1(booleanItem(v.kind == XPath31Json.TRUE));
            default: return new Seq();
        }
    }

    /** Keep a document made by the evaluation. */
    // xp3_keep_doc
    private static void keepDoc(Ctx c, XmlDocument dom)
    {
        numberTree(c, XmlDomApi.domDocument(dom));
    }

    private static final String[] JSON_NAMES = { "map", "array", "string", "number", "boolean", "boolean", "null" };

    /** json-to-xml: the element of a JSON value. */
    // xp3_json_element
    private static XmlNode jsonElement(Ctx c, XmlDocument dom, XmlNs ns, XPath31Json.Value v, JsonOptions o)
    {
        XmlNode e = XmlDomApi.nodeNewElement(dom, JSON_NAMES[v.kind], ns);
        if (ns == null)
        {
            // The outermost element declares the fn namespace as the default namespace.
            XmlDomApi.domSetRootElement(dom, e);
            ns = XmlDomApi.nsDeclare(e, null, FN_NS);
            XmlDomApi.nodeSetNs(e, ns);
        }
        switch (v.kind)
        {
            case XPath31Json.OBJECT:
            {
                Set<String> seen = new HashSet<>();
                for (int i = 0; i < v.kids.size(); i++)
                {
                    String key = jsonText(c, v.keys.get(i), o);
                    if (!seen.add(key))
                    {
                        if (o.duplicates == DUP_REJECT) throw raise("FOJS0003", "the JSON object has the key \"" + key + "\" twice");
                        if (o.duplicates == DUP_USE_FIRST) continue;
                    }
                    XmlNode kid = jsonElement(c, dom, ns, v.kids.get(i), o);
                    XmlDomApi.nodeAppendChild(e, kid);
                    XmlDomApi.nodeAppendAttr(kid, "key", null, key);
                    if (o.escape && key.indexOf('\\') >= 0) XmlDomApi.nodeAppendAttr(kid, "escaped-key", null, "true");
                }
                break;
            }
            case XPath31Json.ARRAY:
                for (XPath31Json.Value kid : v.kids) XmlDomApi.nodeAppendChild(e, jsonElement(c, dom, ns, kid, o));
                break;
            case XPath31Json.STRING:
            {
                String s = jsonText(c, v.text, o);
                if (!s.isEmpty()) XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeNewText(dom, s));
                if (o.escape && s.indexOf('\\') >= 0) XmlDomApi.nodeAppendAttr(e, "escaped", null, "true");
                break;
            }
            case XPath31Json.NUMBER:
                XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeNewText(dom, v.text));
                break;
            case XPath31Json.TRUE:
            case XPath31Json.FALSE:
                XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeNewText(dom, v.kind == XPath31Json.TRUE ? "true" : "false"));
                break;
            default:
                break;
        }
        return e;
    }

    /** The bytes of a file as characters, with its byte order mark removed (Xp3 reads them in two places). */
    private static final class Decoder
    {
        // The encodings, xp3_text_encoding.
        static final int UTF8 = 1, UTF16LE = 3, UTF16BE = 4, LATIN1 = 5, ASCII = 6, UTF32LE = 7, UTF32BE = 8;
        static final long INVALID = -1; // Not a valid character.
        static final long PARTIAL = -2; // The bytes end inside a code unit.

        final byte[] s;
        int i;

        Decoder(byte[] s)
        {
            this.s = s;
        }

        boolean starts(int... bytes)
        {
            if (s.length < bytes.length) return false;
            for (int k = 0; k < bytes.length; k++) if ((s[k] & 255) != bytes[k]) return false;
            return true;
        }

        private int unit16(boolean big)
        {
            return big ? (s[i] & 255) << 8 | (s[i + 1] & 255) : (s[i + 1] & 255) << 8 | (s[i] & 255);
        }

        /** The next character of the encoding, a number above 0x10FFFF is possible in UTF-32. */
        long next(int enc)
        {
            int left = s.length - i;
            switch (enc)
            {
                case UTF32LE:
                case UTF32BE:
                {
                    if (left < 4) return PARTIAL;
                    long v = 0;
                    for (int k = 0; k < 4; k++) v = v << 8 | (s[i + (enc == UTF32BE ? k : 3 - k)] & 255);
                    i += 4;
                    return v;
                }
                case UTF16LE:
                case UTF16BE:
                {
                    if (left < 2) return PARTIAL;
                    int hi = unit16(enc == UTF16BE);
                    i += 2;
                    if (hi < 0xD800 || hi > 0xDBFF || left < 4) return hi;
                    int lo = unit16(enc == UTF16BE);
                    if (lo < 0xDC00 || lo > 0xDFFF) return hi;
                    i += 2;
                    return Character.toCodePoint((char)hi, (char)lo);
                }
                case LATIN1: return s[i++] & 255;
                case ASCII: return s[i] >= 0 ? s[i++] : INVALID;
                default: return nextUtf8(left);
            }
        }

        // xp3_utf8_decode
        private long nextUtf8(int left)
        {
            int c0 = s[i] & 255;
            int len, v, min;
            if (c0 < 0x80)
            {
                i++;
                return c0;
            }
            if (c0 >= 0xC2 && c0 < 0xE0) { len = 2; v = c0 & 0x1F; min = 0x80; }
            else if (c0 >= 0xE0 && c0 < 0xF0) { len = 3; v = c0 & 0x0F; min = 0x800; }
            else if (c0 >= 0xF0 && c0 < 0xF5) { len = 4; v = c0 & 0x07; min = 0x10000; }
            else return INVALID;
            if (left < len) return INVALID;
            for (int k = 1; k < len; k++)
            {
                if ((s[i + k] & 0xC0) != 0x80) return INVALID;
                v = v << 6 | (s[i + k] & 0x3F);
            }
            if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return INVALID;
            i += len;
            return v;
        }
    }

    /** Read the resource of json-doc: a resource of the settings, or a file given as a relative path
        or a file: URI. The encoding is UTF-8, or UTF-16 or UTF-32 with a byte order mark. A
        character that is not an XML character is replaced by its JSON escape. FOUT1170 when it
        cannot be read, FOUT1190 when it cannot be decoded. */
    // xp3_read_resource
    private static String readResource(Ctx c, String href)
    {
        if (href.indexOf('#') >= 0) throw raise("FOUT1170", "the URI \"" + href + "\" has a fragment identifier");
        for (int i = 0; i < href.length(); i++)
        {
            if (href.charAt(i) == '%' && !(i + 2 < href.length() && hexDigit(href.charAt(i + 1)) >= 0 && hexDigit(href.charAt(i + 2)) >= 0))
            {
                throw raise("FOUT1170", "\"" + href + "\" is not a valid URI");
            }
        }
        String file = null;
        for (Resource r : c.settings.resources) if (r.uri.equals(href)) file = r.file;
        if (file == null)
        {
            int colon = href.indexOf(':'), slash = href.indexOf('/');
            boolean scheme = colon > 0 && (slash < 0 || colon < slash);
            if (!scheme) file = href;
            else if (href.startsWith("file://")) file = href.substring(7);
            else if (href.startsWith("file:")) file = href.substring(5);
            else throw raise("FOUT1170", "the resource \"" + href + "\" cannot be read, only local files can be read");
        }
        permitReading(c, "resource", href, file);
        byte[] raw = file.isEmpty() ? null : readFile(file);
        if (raw == null) throw raise("FOUT1170", "the resource \"" + href + "\" cannot be read");
        Decoder d = new Decoder(raw);
        int enc = Decoder.UTF8;
        String name = "UTF-8";
        if (d.starts(0, 0, 0xFE, 0xFF)) { enc = Decoder.UTF32BE; d.i = 4; name = "UTF-32"; }
        else if (d.starts(0xFF, 0xFE, 0, 0)) { enc = Decoder.UTF32LE; d.i = 4; name = "UTF-32"; }
        else if (d.starts(0xFE, 0xFF)) { enc = Decoder.UTF16BE; d.i = 2; name = "UTF-16"; }
        else if (d.starts(0xFF, 0xFE)) { enc = Decoder.UTF16LE; d.i = 2; name = "UTF-16"; }
        else if (d.starts(0xEF, 0xBB, 0xBF)) d.i = 3;
        StringBuilder b = new StringBuilder();
        while (d.i < raw.length)
        {
            long cp = d.next(enc);
            if (cp < 0) throw raise("FOUT1190", "the resource \"" + href + "\" is not valid " + name);
            if (cp > 0x10FFFF) throw raise("FOUT1190", "the resource \"" + href + "\" cannot be decoded");
            if (!isXmlChar(cp) && cp <= 0xFFFF) b.append(String.format("\\u%04X", cp));
            else b.appendCodePoint((int)cp);
        }
        return b.toString();
    }

    // xml-to-json //////////////////////////////////////////////////////////////////////////

    private static final List<String> JSON_KINDS = Arrays.asList("map", "array", "string", "number", "boolean", "null");

    // xp3_json_kind_of
    private static int jsonKindOf(XmlNode e)
    {
        if (XmlDomApi.nodeKind(e) != XmlDomApi.ELEMENT || !FN_NS.equals(XmlDomApi.nodeNsUri(e))) return -1;
        return JSON_KINDS.indexOf(XmlDomApi.nodeName(e));
    }

    /** An xs:boolean in the lexical space, whitespace collapsed: 1 true, 0 false, -1 invalid. */
    // xp3_xsd_boolean
    private static int xsdBoolean(String s)
    {
        String t = trim(s);
        if (t.equals("true") || t.equals("1")) return 1;
        if (t.equals("false") || t.equals("0")) return 0;
        return -1;
    }

    /** Check the JSON escapes of an escaped string or key, FOJS0007 for an invalid one. Returns
        the text with the escapes decoded, for comparing keys. */
    // xp3_check_escapes
    private static String checkEscapes(String s)
    {
        StringBuilder b = new StringBuilder();
        for (int p = 0; p < s.length(); p += XPath31Json.stringCharLength(s, p))
        {
            if (s.charAt(p) == '\\')
            {
                char e = p + 1 < s.length() ? s.charAt(p + 1) : 0;
                boolean ok = "\"\\/bfnrtu".indexOf(e) >= 0 && (e != 'u' || XPath31Json.hex4(s, p + 2) >= 0);
                if (!ok) throw raise("FOJS0007", "the escaped string \"" + s + "\" has an invalid JSON escape");
            }
            b.appendCodePoint(XPath31Json.stringChar(s, p));
        }
        return b.toString();
    }

    /** Append a string of xml-to-json in quotes: escaped means that its JSON escapes are kept. */
    // xp3_json_quote_x2j
    private static void jsonQuoteX2j(StringBuilder b, String s, boolean escaped)
    {
        b.append('"');
        for (int p = 0; p < s.length(); p++)
        {
            char ch = s.charAt(p);
            if (escaped && ch == '\\')
            {
                int n = s.charAt(p + 1) == 'u' ? 6 : 2;
                b.append(s, p, p + n);
                p += n - 1;
                continue;
            }
            // The solidus is escaped also in an unescaped string (F&O bug 29665).
            int two = "\"\\\b\f\n\r\t/".indexOf(ch);
            if (two >= 0) b.append('\\').append("\"\\bfnrt/".charAt(two));
            else if (ch <= 31 || (ch >= 127 && ch <= 159)) b.append(String.format("\\u%04X", (int)ch));
            else b.append(ch);
        }
        b.append('"');
    }

    private static boolean isText(XmlNode n)
    {
        return XmlDomApi.nodeKind(n) == XmlDomApi.TEXT || XmlDomApi.nodeKind(n) == XmlDomApi.CDATA;
    }

    private static boolean isCommentOrPi(XmlNode n)
    {
        return XmlDomApi.nodeKind(n) == XmlDomApi.COMMENT || XmlDomApi.nodeKind(n) == XmlDomApi.PI;
    }

    /** The text content of a string, number, boolean or null element: no element children
        (FOJS0006), comments and processing instructions are skipped. */
    // xp3_x2j_text
    private static String x2jText(XmlNode e)
    {
        StringBuilder b = new StringBuilder();
        for (XmlNode k = firstChild(e); k != null; k = nextSibling(k))
        {
            if (XmlDomApi.nodeKind(k) == XmlDomApi.ELEMENT)
            {
                throw raise("FOJS0006", "the " + XmlDomApi.nodeName(e) + " element of fn:xml-to-json cannot have element children");
            }
            if (isText(k)) b.append(stringValue(k));
        }
        return b.toString();
    }

    private static String attrValue(XmlNode e, String name)
    {
        XmlAttr at = XmlDomApi.nodeKind(e) == XmlDomApi.ELEMENT ? XmlDomApi.nodeGetAttr(e, name, null) : null;
        return at != null ? stringValue(XmlDomApi.attrNode(at)) : null;
    }

    // xp3_x2j
    private static void x2j(Ctx c, StringBuilder b, XmlNode e, int parent, int depth)
    {
        if (depth > MAX_DEPTH) throw raise("XPDY0130", "the input of fn:xml-to-json is nested deeper than " + MAX_DEPTH + " levels");
        int kind = jsonKindOf(e);
        String name = XmlDomApi.nodeName(e);
        if (kind < 0) throw raise("FOJS0006", "the element " + name + " is not an element of the XML representation of JSON");
        // The attributes: key and escaped-key in a map (or on the outermost element), escaped on
        // a string, no others in no namespace or the fn namespace.
        boolean escaped = false;
        for (XmlAttr at = XmlDomApi.nodeFirstAttr(e); at != null; at = XmlDomApi.attrNext(at))
        {
            XmlNode an = XmlDomApi.attrNode(at);
            String auri = XmlDomApi.nodeNsUri(an);
            String aname = XmlDomApi.nodeName(an);
            boolean noUri = auri == null || auri.isEmpty();
            if (!noUri && !auri.equals(FN_NS)) continue;
            boolean ok = false;
            if (noUri)
            {
                if (aname.equals("key")) ok = parent != 2;
                else if (aname.equals("escaped-key")) ok = parent != 2 && xsdBoolean(stringValue(an)) >= 0;
                else if (aname.equals("escaped") && kind == 2)
                {
                    int v = xsdBoolean(stringValue(an));
                    ok = v >= 0;
                    escaped = v == 1;
                }
            }
            if (!ok) throw raise("FOJS0006", "the attribute " + aname + " is not allowed on the " + name + " element of fn:xml-to-json");
        }
        if (parent == 1 && attrValue(e, "key") == null)
        {
            throw raise("FOJS0006", "the " + name + " element in a map of fn:xml-to-json needs a key attribute");
        }
        if (kind == 0 || kind == 1)
        {
            b.append(kind == 0 ? '{' : '[');
            Set<String> keys = new HashSet<>();
            boolean first = true;
            for (XmlNode k = firstChild(e); k != null; k = nextSibling(k))
            {
                if (isCommentOrPi(k)) continue;
                if (isText(k))
                {
                    if (!trim(stringValue(k)).isEmpty()) throw raise("FOJS0006", "the " + name + " element of fn:xml-to-json cannot contain text");
                    continue;
                }
                if (!first) b.append(',');
                first = false;
                if (kind == 0)
                {
                    String key = attrValue(k, "key");
                    if (key == null) key = "";
                    String ea = attrValue(k, "escaped-key");
                    boolean keyEscaped = ea != null && xsdBoolean(ea) == 1;
                    if (!keys.add(keyEscaped ? checkEscapes(key) : key))
                    {
                        throw raise("FOJS0006", "the map of fn:xml-to-json has the key \"" + key + "\" twice");
                    }
                    jsonQuoteX2j(b, key, keyEscaped);
                    b.append(':');
                }
                x2j(c, b, k, kind == 0 ? 1 : 2, depth + 1);
            }
            b.append(kind == 0 ? '}' : ']');
            return;
        }
        String text = x2jText(e);
        switch (kind)
        {
            case 2:
                if (escaped) checkEscapes(text);
                jsonQuoteX2j(b, text, escaped);
                break;
            case 3:
            {
                Double d = parseDouble(text);
                if (d == null || d.isInfinite() || d.isNaN())
                {
                    throw raise("FOJS0006", "the number element of fn:xml-to-json holds \"" + text + "\", which is not a finite xs:double");
                }
                b.append(doubleToString(d, false));
                break;
            }
            case 4:
            {
                int v = xsdBoolean(text);
                if (v < 0) throw raise("FOJS0006", "the boolean element of fn:xml-to-json holds \"" + text + "\", which is not an xs:boolean");
                b.append(v == 1 ? "true" : "false");
                break;
            }
            default:
                for (XmlNode k = firstChild(e); k != null; k = nextSibling(k))
                {
                    if (!isCommentOrPi(k)) throw raise("FOJS0006", "the null element of fn:xml-to-json must be empty");
                }
                b.append("null");
        }
    }

    // serialize ////////////////////////////////////////////////////////////////////////////

    static final String OUTPUT_NS = "http://www.w3.org/2010/xslt-xquery-serialization";

    // The methods after those of XPath31Serialize.
    private static final int SER_JSON = 10, SER_ADAPTIVE = 11;

    /** Xp3SerOptions. */
    static final class SerOptions
    {
        final XPath31Serialize.Params ser = new XPath31Serialize.Params();
        int method = XPath31Serialize.XML;         // A method of XPath31Serialize, SER_JSON or SER_ADAPTIVE.
        String itemSeparator;                      // null when absent.
        boolean allowDuplicateNames;
        int jsonNodeMethod = XPath31Serialize.XML; // A method of XPath31Serialize.
    }

    // xp3_ser_param_names
    static final List<String> SER_PARAM_NAMES = Arrays.asList(
        "allow-duplicate-names", "byte-order-mark", "cdata-section-elements", "doctype-public",
        "doctype-system", "encoding", "escape-uri-attributes", "html-version", "include-content-type",
        "indent", "item-separator", "json-node-output-method", "media-type", "method",
        "normalization-form", "omit-xml-declaration", "standalone", "suppress-indentation",
        "undeclare-prefixes", "use-character-maps", "version");

    private static final List<String> SER_METHODS = Arrays.asList("xml", "xhtml", "html", "text");

    /** The method of a method or json-node-output-method parameter, -1 when unknown. */
    // xp3_ser_method_named
    private static int serMethodNamed(String name, boolean jsonNode)
    {
        if (!jsonNode && name.equals("json")) return SER_JSON;
        if (!jsonNode && name.equals("adaptive")) return SER_ADAPTIVE;
        return SER_METHODS.indexOf(name);
    }

    /** Set a parameter from the map of fn:serialize. */
    // xp3_ser_param_from_map
    static void serParamFromMap(Ctx c, SerOptions o, XMap m, String name)
    {
        XPath31Serialize.Params p = o.ser;
        String fn = "serialize";
        Seq v = option(c, m, name);
        if (v == null) return;
        String what = optionWhat(name, fn);
        switch (name)
        {
            case "allow-duplicate-names": o.allowDuplicateNames = optionBoolean(c, m, name, true, false, fn); break;
            case "byte-order-mark": p.byteOrderMark = optionBoolean(c, m, name, true, false, fn); break;
            case "escape-uri-attributes": p.escapeUriAttributes = optionBoolean(c, m, name, true, true, fn); break;
            case "include-content-type": p.includeContentType = optionBoolean(c, m, name, true, true, fn); break;
            case "indent": p.indent = optionBoolean(c, m, name, true, false, fn); break;
            case "omit-xml-declaration": p.omitXmlDeclaration = optionBoolean(c, m, name, true, true, fn); break;
            case "undeclare-prefixes": p.undeclarePrefixes = optionBoolean(c, m, name, true, false, fn); break;
            case "standalone":
            {
                Seq s = coerce(c, v, newSeqtype(ST_ATOMIC, BOOLEAN, '?'), what);
                p.standalone = s.n() > 0 ? (s.get(0).b ? 1 : 0) : -1;
                break;
            }
            case "doctype-public":
            case "doctype-system":
            {
                String s = optionString(c, m, name, true, fn);
                if (s != null && s.isEmpty()) s = null;
                if (name.equals("doctype-public")) p.doctypePublic = s;
                else p.doctypeSystem = s;
                break;
            }
            case "encoding":
            {
                String s = optionString(c, m, name, true, fn);
                if (s != null) p.encoding = s;
                break;
            }
            case "media-type": p.mediaType = optionString(c, m, name, true, fn); break;
            case "normalization-form": p.normalizationForm = optionString(c, m, name, true, fn); break;
            case "version":
            {
                String s = optionString(c, m, name, true, fn);
                if (s != null) p.version = s;
                break;
            }
            case "item-separator": o.itemSeparator = optionString(c, m, name, true, fn); break;
            case "html-version":
            {
                Seq s = coerce(c, v, newSeqtype(ST_ATOMIC, DECIMAL, '?'), what);
                if (s.n() > 0) p.htmlVersion = numericValue(s.get(0));
                break;
            }
            case "method":
            case "json-node-output-method":
            {
                boolean jsonNode = name.charAt(0) == 'j';
                Seq s = atomize(v);
                if (s.n() == 0) return;
                if (s.n() > 1) throw raise("XPTY0004", "the " + what + " is a sequence of " + s.n() + " items");
                Item it = s.get(0);
                if (it.t == QNAME)
                {
                    throw raise("SEPM0016", "the " + what + " Q{" + (it.q.uri != null ? it.q.uri : "") + "}" + it.q.local + " is not a supported serialization method");
                }
                if (!isStringlike(it.t)) throw raise("XPTY0004", "the " + what + " is an xs:string or xs:QName, not " + typeName(it.t));
                int method = serMethodNamed(it.s, jsonNode);
                if (method < 0) throw raise("SEPM0016", "\"" + it.s + "\" is not a valid " + what);
                if (jsonNode) o.jsonNodeMethod = method;
                else o.method = method;
                break;
            }
            case "cdata-section-elements":
            case "suppress-indentation":
            {
                List<XPath31Serialize.Name> names = new ArrayList<>();
                for (Item it : coerce(c, v, newSeqtype(ST_ATOMIC, QNAME, '*'), what).it) names.add(new XPath31Serialize.Name(it.q.uri, it.q.local));
                if (name.charAt(0) == 'c') p.cdata = names;
                else p.suppress = names;
                break;
            }
            default: // use-character-maps
            {
                if (v.n() == 0) return;
                if (v.n() > 1 || v.get(0).t != MAP) throw raise("XPTY0004", "the " + what + " is a map(xs:string, xs:string)");
                List<XPath31Serialize.CharMap> maps = new ArrayList<>();
                for (MapEntry e : mapEntries(v.get(0).map()))
                {
                    if (!derivesFrom(e.key.t, STRING)) throw raise("XPTY0004", "a key of the " + what + " is " + typeName(e.key.t) + ", not an xs:string");
                    if (e.value.n() != 1 || !derivesFrom(e.value.get(0).t, STRING))
                    {
                        throw raise("XPTY0004", "the value of \"" + e.key.s + "\" in the " + what + " is not one xs:string");
                    }
                    if (utf8Length(e.key.s) != 1) throw raise("SEPM0016", "the key \"" + e.key.s + "\" of the " + what + " is not one character");
                    maps.add(new XPath31Serialize.CharMap(e.key.s.codePointAt(0), e.value.get(0).s));
                }
                p.maps = maps;
            }
        }
    }

    /** Resolve a QName of a value attribute with the namespaces of the element e; with
        useDefault an unprefixed name is in the default namespace. null when it is not one. */
    // xp3_ser_resolve_qname
    private static XPath31Serialize.Name serResolveQname(XmlNode e, String s, boolean useDefault)
    {
        int colon = s.indexOf(':');
        String prefix = colon >= 0 ? s.substring(0, colon) : null;
        String local = s.substring(colon + 1);
        if (!isName(local, false, false) || (prefix != null && !isName(prefix, false, false))) return null;
        if (prefix == null && !useDefault) return new XPath31Serialize.Name(null, local);
        XmlNs ns = XmlDomApi.nsLookupPrefix(e, prefix);
        String uri = ns != null ? XmlDomApi.nsHref(ns) : null;
        if (uri != null && uri.isEmpty()) uri = null;
        return prefix != null && uri == null ? null : new XPath31Serialize.Name(uri, local);
    }

    private static boolean hasUri(XmlNode n)
    {
        String uri = XmlDomApi.nodeNsUri(n);
        return uri != null && !uri.isEmpty();
    }

    /** The value attribute of a parameter element, the only attribute in no namespace it may
        have, and no element children (SEPM0017). */
    // xp3_ser_param_value
    private static String serParamValue(XmlNode e, String name)
    {
        String value = null;
        for (XmlAttr at : XmlDomApi.nodeAttrs(e))
        {
            XmlNode an = XmlDomApi.attrNode(at);
            if (hasUri(an)) continue;
            if (!XmlDomApi.nodeName(an).equals("value"))
            {
                throw raise("SEPM0017", "the parameter element " + name + " has the attribute " + XmlDomApi.nodeName(an));
            }
            value = stringValue(an);
        }
        for (XmlNode k = firstChild(e); k != null; k = nextSibling(k))
        {
            if (XmlDomApi.nodeKind(k) == XmlDomApi.ELEMENT) throw raise("SEPM0017", "the parameter element " + name + " has an element child");
        }
        if (value == null) throw raise("SEPM0017", "the parameter element " + name + " has no value attribute");
        return value;
    }

    /** The element children of a parameter element, that cannot have text or attributes in no namespace. */
    private static List<XmlNode> serElements(XmlNode e, String name)
    {
        for (XmlAttr at : XmlDomApi.nodeAttrs(e))
        {
            if (!hasUri(XmlDomApi.attrNode(at))) throw raise("SEPM0017", "the " + name + " element cannot have the attribute " + XmlDomApi.attrName(at));
        }
        List<XmlNode> r = new ArrayList<>();
        for (XmlNode k = firstChild(e); k != null; k = nextSibling(k)) if (XmlDomApi.nodeKind(k) == XmlDomApi.ELEMENT || isText(k)) r.add(k);
        return r;
    }

    private static boolean serIsText(XmlNode k, String name)
    {
        if (!isText(k)) return false;
        if (!trim(stringValue(k)).isEmpty()) throw raise("SEPM0017", "the " + name + " element contains text");
        return true;
    }

    // xp3_ser_character_maps
    private static void serCharacterMaps(SerOptions o, XmlNode e)
    {
        List<XPath31Serialize.CharMap> maps = new ArrayList<>();
        for (XmlNode k : serElements(e, "use-character-maps"))
        {
            if (serIsText(k, "use-character-maps")) continue;
            if (!OUTPUT_NS.equals(XmlDomApi.nodeNsUri(k)) || !XmlDomApi.nodeName(k).equals("character-map"))
            {
                throw raise("SEPM0017", "the use-character-maps element cannot contain the element " + XmlDomApi.nodeName(k));
            }
            String ch = null, str = null;
            for (XmlAttr at : XmlDomApi.nodeAttrs(k))
            {
                XmlNode an = XmlDomApi.attrNode(at);
                if (hasUri(an)) continue;
                if (XmlDomApi.nodeName(an).equals("character")) ch = stringValue(an);
                else if (XmlDomApi.nodeName(an).equals("map-string")) str = stringValue(an);
                else throw raise("SEPM0017", "the character-map element cannot have the attribute " + XmlDomApi.nodeName(an));
            }
            if (ch == null || str == null || utf8Length(ch) != 1)
            {
                throw raise("SEPM0017", "a character-map element needs a character of one character and a map-string");
            }
            for (XPath31Serialize.CharMap m : maps)
            {
                if (m.ch == ch.codePointAt(0)) throw raise("SEPM0018", "the character \"" + ch + "\" has two character maps");
            }
            maps.add(new XPath31Serialize.CharMap(ch.codePointAt(0), str));
        }
        o.ser.maps = maps;
    }

    /** Set the parameters from an output:serialization-parameters element (Serialization 3.1
        section 3.1): SEPM0017 for an element that is not valid, SEPM0019 for a parameter given
        twice. */
    // xp3_ser_params_from_element
    static void serParamsFromElement(Ctx c, SerOptions o, XmlNode root)
    {
        Set<List<String>> seen = new HashSet<>();
        for (XmlNode e : serElements(root, "serialization-parameters"))
        {
            if (serIsText(e, "serialization-parameters")) continue;
            String name = XmlDomApi.nodeName(e);
            if (!seen.add(Arrays.asList(hasUri(e) ? XmlDomApi.nodeNsUri(e) : "", name)))
            {
                throw raise("SEPM0019", "the serialization parameter " + name + " is given twice");
            }
            if (!hasUri(e)) throw raise("SEPM0017", "the serialization parameter " + name + " is in no namespace");
            if (!XmlDomApi.nodeNsUri(e).equals(OUTPUT_NS)) continue;
            if (!SER_PARAM_NAMES.contains(name)) throw raise("SEPM0017", "there is no serialization parameter " + name);
            if (name.equals("use-character-maps")) serCharacterMaps(o, e);
            else serParamFromElement(c, o, e, name, serParamValue(e, name));
        }
    }

    // xp3_ser_params_from_element, one parameter with a value.
    private static void serParamFromElement(Ctx c, SerOptions o, XmlNode e, String name, String value)
    {
        XPath31Serialize.Params p = o.ser;
        String t = trim(value);
        // xp3_ser_yes_no
        boolean yes = t.equals("yes") || t.equals("true") || t.equals("1");
        boolean valid = yes || t.equals("no") || t.equals("false") || t.equals("0");
        switch (name)
        {
            case "allow-duplicate-names": o.allowDuplicateNames = yes; break;
            case "byte-order-mark": p.byteOrderMark = yes; break;
            case "escape-uri-attributes": p.escapeUriAttributes = yes; break;
            case "include-content-type": p.includeContentType = yes; break;
            case "indent": p.indent = yes; break;
            case "omit-xml-declaration": p.omitXmlDeclaration = yes; break;
            case "undeclare-prefixes": p.undeclarePrefixes = yes; break;
            case "standalone":
                if (t.equals("omit"))
                {
                    p.standalone = -1;
                    return;
                }
                p.standalone = yes ? 1 : 0;
                break;
            case "doctype-public": p.doctypePublic = value.isEmpty() ? null : value; return;
            case "doctype-system": p.doctypeSystem = value.isEmpty() ? null : value; return;
            case "encoding": p.encoding = t; return;
            case "media-type": p.mediaType = value; return;
            case "normalization-form": p.normalizationForm = t; return;
            case "version": p.version = value; return;
            case "item-separator": o.itemSeparator = value; return;
            case "html-version":
            {
                Item[] d = new Item[1];
                if (castAtomic(c.st, stringItem(STRING, value), DECIMAL, d) != null)
                {
                    throw raise("SEPM0017", "\"" + value + "\" is not a valid html-version");
                }
                p.htmlVersion = numericValue(d[0]);
                return;
            }
            case "method":
            case "json-node-output-method":
            {
                boolean jsonNode = name.charAt(0) == 'j';
                if (t.indexOf(':') >= 0)
                {
                    if (serResolveQname(e, t, false) == null) throw raise("SEPM0017", "\"" + value + "\" is not a valid " + name);
                    throw raise("SEPM0016", "the " + name + " " + t + " is not a supported serialization method");
                }
                int method = serMethodNamed(t, jsonNode);
                if (method < 0) throw raise("SEPM0017", "\"" + value + "\" is not a valid " + name);
                if (jsonNode) o.jsonNodeMethod = method;
                else o.method = method;
                return;
            }
            default: // cdata-section-elements, suppress-indentation
            {
                List<XPath31Serialize.Name> names = new ArrayList<>();
                for (String token : tokens(value))
                {
                    XPath31Serialize.Name q = serResolveQname(e, token, true);
                    if (q == null) throw raise("SEPM0017", "\"" + token + "\" is not a valid QName of " + name);
                    names.add(q);
                }
                if (name.charAt(0) == 'c') p.cdata = names;
                else p.suppress = names;
                return;
            }
        }
        if (!valid) throw raise("SEPM0017", "\"" + value + "\" is not a valid value of " + name);
    }

    /** The parameters of fn:serialize: argument 1 is an output:serialization-parameters
        element, a map, or empty. */
    // xp3_ser_options
    private static SerOptions serOptions(Ctx c, Ast a, Focus f)
    {
        SerOptions o = new SerOptions();
        Seq s = a.kids.size() < 2 ? new Seq() : eval(c, a.kids.get(1), f);
        if (s.n() == 0) return o;
        if (s.n() > 1) throw raise("XPTY0004", "the parameters of fn:serialize are one element or map, not " + s.n() + " items");
        Item it = s.get(0);
        if (it.t == MAP)
        {
            for (String name : SER_PARAM_NAMES) serParamFromMap(c, o, it.map(), name);
            return o;
        }
        if (it.t == NODE && XmlDomApi.nodeKind(it.n) == XmlDomApi.ELEMENT && XmlDomApi.nodeName(it.n).equals("serialization-parameters") &&
            OUTPUT_NS.equals(XmlDomApi.nodeNsUri(it.n)))
        {
            serParamsFromElement(c, o, it.n);
            return o;
        }
        throw raise("XPTY0004", "the parameters of fn:serialize are an output:serialization-parameters element or a map, not " +
                    (it.t == NODE ? "this node" : typeName(it.t)));
    }

    /** s with the character maps applied, as the text method writes it. */
    // xp3_ser_mapped
    private static String serMapped(XPath31Serialize.Params p, String s)
    {
        if (p.maps.isEmpty()) return s;
        StringBuilder b = new StringBuilder();
        s.codePoints().forEach(cp ->
        {
            String m = p.charMap(cp);
            if (m != null) b.append(m);
            else b.appendCodePoint(cp);
        });
        return b.toString();
    }

    /** A string of the json method: the character maps, then the JSON escapes. A character
        that the encoding cannot represent is escaped too. */
    // xp3_ser_json_string
    private static void serJsonString(StringBuilder b, XPath31Serialize.Params p, String s, int maxCp)
    {
        b.append('"');
        for (int i = 0; i < s.length(); )
        {
            int cp = s.codePointAt(i);
            i += Character.charCount(cp);
            String m = p.charMap(cp);
            int two = "\"\\/\b\f\n\r\t".indexOf(cp);
            if (m != null) b.append(m);
            else if (two >= 0) b.append('\\').append("\"\\/bfnrt".charAt(two));
            else if (cp <= 31 || (cp >= 127 && cp <= 159) || cp > maxCp)
            {
                for (char ch : Character.toChars(cp)) b.append(String.format("\\u%04X", (int)ch));
            }
            else b.appendCodePoint(cp);
        }
        b.append('"');
    }

    // xp3_ser_json_newline
    private static void serJsonNewline(StringBuilder b, SerOptions o, int level)
    {
        if (!o.ser.indent) return;
        b.append('\n');
        for (int i = 0; i < level; i++) b.append("  ");
    }

    // xp3_ser_json_item
    private static void serJsonItem(StringBuilder b, SerOptions o, Item it, int level, int maxCp)
    {
        if (level > MAX_DEPTH) throw raise("XPDY0130", "the value of fn:serialize is nested deeper than " + MAX_DEPTH + " levels");
        if (it.t == MAP)
        {
            Set<String> names = new HashSet<>();
            b.append('{');
            for (MapEntry e : mapEntries(it.map()))
            {
                String key = toString(e.key);
                if (names.contains(key) && !o.allowDuplicateNames) throw raise("SERE0022", "two keys of the map have the string value \"" + key + "\"");
                if (!names.isEmpty()) b.append(',');
                names.add(key);
                serJsonNewline(b, o, level + 1);
                serJsonString(b, o.ser, key, maxCp);
                b.append(o.ser.indent ? ": " : ":");
                serJsonValue(b, o, e.value, level + 1, maxCp);
            }
            if (!names.isEmpty()) serJsonNewline(b, o, level);
            b.append('}');
        }
        else if (it.t == ARRAY)
        {
            Seq[] members = it.members();
            b.append('[');
            for (int i = 0; i < members.length; i++)
            {
                if (i > 0) b.append(',');
                serJsonNewline(b, o, level + 1);
                serJsonValue(b, o, members[i], level + 1, maxCp);
            }
            if (members.length > 0) serJsonNewline(b, o, level);
            b.append(']');
        }
        else if (it.t == FUNCTION) throw raise("SERE0021", "the json method cannot serialize a function");
        else if (it.t == NODE)
        {
            if (isAttrOrNs(it.n)) throw raise("SENR0001", "an attribute or namespace node cannot be serialized");
            XPath31Serialize.Params np = new XPath31Serialize.Params();
            np.method = o.jsonNodeMethod;
            serJsonString(b, o.ser, XPath31Serialize.serialize(np, List.of(it.n)), maxCp);
        }
        else if (it.t == BOOLEAN) b.append(it.b);
        else if (isNumeric(it.t))
        {
            if ((it.t == DOUBLE || it.t == FLOAT) && (Double.isNaN(it.d) || Double.isInfinite(it.d)))
            {
                throw raise("SERE0020", "the json method cannot serialize the number " + toString(it));
            }
            b.append(toString(it));
        }
        else serJsonString(b, o.ser, toString(it), maxCp);
    }

    // xp3_ser_json_value
    private static void serJsonValue(StringBuilder b, SerOptions o, Seq s, int level, int maxCp)
    {
        if (s.n() == 0) b.append("null");
        else if (s.n() > 1) throw raise("SERE0023", "the json method cannot serialize a sequence of " + s.n() + " items");
        else serJsonItem(b, o, s.get(0), level, maxCp);
    }

    private static final Map<String, String> SER_KNOWN = Map.of(FN_NS, "fn", MATH_NS, "math", MAP_NS, "map", ARRAY_NS, "array", XS_NS, "xs");

    // xp3_ser_adaptive_item
    private static void serAdaptiveItem(Ctx c, StringBuilder b, SerOptions o, Item it)
    {
        if (++c.depth > MAX_DEPTH) throw raise("XPDY0130", "the value of fn:serialize is nested deeper than " + MAX_DEPTH + " levels");
        XPath31Serialize.Params p = o.ser;
        if (it.t == NODE) b.append(serAdaptiveNode(p, it.n));
        else if (it.t == ARRAY)
        {
            Seq[] members = it.members();
            b.append('[');
            for (int i = 0; i < members.length; i++)
            {
                if (i > 0) b.append(',');
                serAdaptiveSeq(c, b, o, members[i]);
            }
            b.append(']');
        }
        else if (it.t == MAP)
        {
            b.append("map{");
            boolean first = true;
            for (MapEntry e : mapEntries(it.map()))
            {
                if (!first) b.append(',');
                first = false;
                serAdaptiveItem(c, b, o, e.key);
                b.append(':');
                serAdaptiveSeq(c, b, o, e.value);
            }
            b.append('}');
        }
        else if (it.t == FUNCTION)
        {
            Fn fn = it.fn();
            if (fn.local == null) b.append("(anonymous-function)");
            else
            {
                String prefix = fn.uri != null ? SER_KNOWN.get(fn.uri) : null;
                if (prefix != null) b.append(prefix).append(':');
                else b.append("Q{").append(fn.uri != null ? fn.uri : "").append('}');
                b.append(fn.local);
            }
            b.append('#').append(fn.arity);
        }
        else b.append(serMapped(p, serAdaptiveAtomic(it)));
        c.depth--;
    }

    private static String serAdaptiveNode(XPath31Serialize.Params p, XmlNode n)
    {
        if (XmlDomApi.nodeKind(n) == XmlDomApi.ATTRIBUTE)
        {
            String v = stringValue(n).replace("&", "&amp;").replace("\"", "&quot;").replace("<", "&lt;");
            return serMapped(p, nodeQname(n) + "=\"" + v + "\"");
        }
        if (XmlDomApi.nodeKind(n) == XmlDomApi.NAMESPACE)
        {
            String prefix = XmlDomApi.nodeName(n);
            return (prefix != null && !prefix.isEmpty() ? "xmlns:" + prefix : "xmlns") + "=\"" + stringValue(n) + "\"";
        }
        XPath31Serialize.Params np = p.copy();
        np.method = XPath31Serialize.XML;
        np.byteOrderMark = false;
        return XPath31Serialize.serialize(np, List.of(n));
    }

    private static String serAdaptiveAtomic(Item it)
    {
        if (it.t == BOOLEAN) return it.b ? "true()" : "false()";
        if (isStringlike(it.t)) return "\"" + it.s.replace("\"", "\"\"") + "\"";
        if (isDecimal(it.t)) return toString(it);
        if (it.t == DOUBLE)
        {
            DecimalFormat df = new DecimalFormat();
            df.infinity = "INF";
            return XPath31Format.formatNumber(null, it.d, false, "0.0##########################e0", df);
        }
        if (it.t == QNAME || it.t == NOTATION) return "Q{" + (it.q.uri != null ? it.q.uri : "") + "}" + it.q.local;
        return typeName(primitive(it.t)) + "(\"" + toString(it) + "\")";
    }

    // xp3_ser_adaptive_seq
    private static void serAdaptiveSeq(Ctx c, StringBuilder b, SerOptions o, Seq s)
    {
        if (s.n() == 1)
        {
            serAdaptiveItem(c, b, o, s.get(0));
            return;
        }
        b.append('(');
        for (int i = 0; i < s.n(); i++)
        {
            if (i > 0) b.append(',');
            serAdaptiveItem(c, b, o, s.get(i));
        }
        b.append(')');
    }

    /** fn:serialize of the sequence s. */
    // xp3_serialize_seq
    static String serializeSeq(Ctx c, Seq s, SerOptions o)
    {
        if (o.method == SER_JSON || o.method == SER_ADAPTIVE)
        {
            XPath31Serialize.Params check = o.ser.copy();
            check.method = XPath31Serialize.TEXT;
            XPath31Serialize.check(check);
            StringBuilder b = new StringBuilder();
            if (o.method == SER_JSON)
            {
                int maxCp = XPath31Serialize.encodingMax(o.ser.encoding);
                if (o.ser.byteOrderMark && maxCp == 0x10FFFF) b.append('\uFEFF');
                serJsonValue(b, o, s, 0, maxCp);
            }
            else
            {
                for (int i = 0; i < s.n(); i++)
                {
                    if (i > 0) b.append(o.itemSeparator != null ? o.itemSeparator : "\n");
                    serAdaptiveItem(c, b, o, s.get(i));
                }
            }
            // xp3_normalized
            int form = NORMALIZATION_FORMS.indexOf(o.ser.normalizationForm);
            return form >= 0 ? XPath31Normalize.normalize(b.toString(), form) : b.toString();
        }
        // Sequence normalization: arrays flattened, atomic values as strings, joined with a
        // space or separated by the item separator.
        Seq flat = new Seq();
        flatten(s, flat);
        o.ser.method = o.method;
        List<Object> items = new ArrayList<>();
        boolean prevString = false;
        for (Item it : flat.it)
        {
            if (isFunctionItem(it.t)) throw raise("SENR0001", functionItemKind(it.t) + " cannot be serialized with the " + SER_METHODS.get(o.method) + " method");
            boolean isString = it.t != NODE;
            if (!isString && isAttrOrNs(it.n)) throw raise("SENR0001", "an attribute or namespace node cannot be serialized");
            if (!items.isEmpty())
            {
                if (o.itemSeparator != null) items.add(o.itemSeparator);
                else if (isString && prevString) items.add(" ");
            }
            items.add(isString ? toString(it) : it.n);
            prevString = isString;
        }
        return XPath31Serialize.serialize(o.ser, items);
    }

    // xp3_eval_json_function
    private static Seq evalJsonFunction(Ctx c, Ast a, Focus f)
    {
        switch (a.op)
        {
            case FN_PARSE_JSON:
            case FN_JSON_DOC:
            case FN_JSON_TO_XML:
            {
                String arg = argStringOpt(c, a, 0, f);
                JsonOptions o = jsonOptions(c, a, f, 1);
                if (arg == null) return new Seq();
                if (a.op == FN_JSON_DOC) arg = readResource(c, arg);
                XPath31Json.Value v;
                try
                {
                    v = XPath31Json.parse(arg, o.liberal);
                }
                catch (XPath31Json.JsonError e)
                {
                    throw raise(e.depth ? "XPDY0130" : "FOJS0001", "fn:" + a.local + ": " + e.getMessage());
                }
                if (a.op != FN_JSON_TO_XML) return jsonToXdm(c, v, o);
                XmlDocument dom = XmlDomApi.domNew();
                keepDoc(c, dom);
                keepParsed(c, dom);
                jsonElement(c, dom, null, v, o);
                return seq1(nodeItem(XmlDomApi.domDocument(dom)));
            }
            case FN_XML_TO_JSON:
            {
                XmlNode n = argNodeOpt(c, a, 0, f);
                XMap m = a.kids.size() > 1 ? argMap(c, a, 1, f) : null;
                optionBoolean(c, m, "indent", false, false, "xml-to-json");
                if (n == null) return new Seq();
                if (XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT)
                {
                    XmlNode only = null;
                    for (XmlNode k = firstChild(n); k != null; k = nextSibling(k))
                    {
                        boolean element = XmlDomApi.nodeKind(k) == XmlDomApi.ELEMENT;
                        if (isText(k) || (element && only != null))
                        {
                            throw raise("FOJS0006", "the document of fn:xml-to-json must have one element and no text");
                        }
                        if (element) only = k;
                    }
                    if (only == null) throw raise("FOJS0006", "the document of fn:xml-to-json has no element");
                    n = only;
                }
                if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) throw raise("FOJS0006", "the input of fn:xml-to-json is not a document or element node");
                StringBuilder b = new StringBuilder();
                x2j(c, b, n, 0, 0);
                return stringResult(b.toString());
            }
            default: // FN_SERIALIZE
            {
                Seq s = eval(c, a.kids.get(0), f);
                return stringResult(serializeSeq(c, s, serOptions(c, a, f)));
            }
        }
    }

    // Documents and the environment ////////////////////////////////////////////////////////

    /** The URI href made absolute with the static base URI, href itself when it is absolute
        or there is no base URI. */
    // xp3_absolute_uri
    private static String absoluteUri(Ctx c, String href)
    {
        return uriAbsolute(href) || c.st.baseUri == null ? href : uriResolve(href, c.st.baseUri);
    }

    /** The local file of an absolute URI (or a relative path when there is no base URI): a
        resource of the settings, a file: URI or a path. null when it cannot be read. */
    // xp3_uri_file
    private static String uriFile(Ctx c, String href, String uri)
    {
        for (Resource r : c.settings.resources) if (r.uri.equals(uri) || r.uri.equals(href)) return r.file;
        String path;
        if (!uriAbsolute(uri)) path = uri;
        else if (uri.startsWith("file://localhost/")) path = uri.substring(16);
        else if (uri.startsWith("file:///")) path = uri.substring(7);
        else if (uri.startsWith("file:/") && !uri.startsWith("file://")) path = uri.substring(5);
        else return null;
        path = path.substring(0, span(path, 0, "?#"));
        if (path.isEmpty()) return null;
        // The %XX escapes become bytes.
        byte[] in = utf8(path);
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        for (int i = 0; i < in.length; i++)
        {
            int hi = in[i] == '%' && i + 2 < in.length ? hexDigit(in[i + 1] & 255) : -1;
            int lo = hi >= 0 ? hexDigit(in[i + 2] & 255) : -1;
            if (lo >= 0)
            {
                out.write(hi << 4 | lo);
                i += 2;
            }
            else out.write(in[i]);
        }
        // C ends the path at a zero byte.
        String file = out.toString(StandardCharsets.UTF_8);
        return file.indexOf(0) >= 0 ? file.substring(0, file.indexOf(0)) : file;
    }

    /** Raise when the file of the document or resource href is not permitted (XP3_REFUSED). */
    private static void permitReading(Ctx c, String what, String href, String file)
    {
        if (FilePermissions.permitsReading(c.settings.permissions, FilePermissions.Kind.DOCUMENT, file)) return;
        throw raise(what.equals("document") ? "FODC0002" : "FOUT1170", "the " + what + " \"" + href + "\" cannot be read without --permit-reading-files");
    }

    /** The bytes of a file, null when it cannot be read. */
    // xp3_read_file
    private static byte[] readFile(String file)
    {
        try
        {
            return java.nio.file.Files.readAllBytes(java.nio.file.Paths.get(file));
        }
        catch (java.io.IOException | java.nio.file.InvalidPathException e)
        {
            return null;
        }
    }

    /** Normalize the whitespace of the xml:id attributes, as XDM 3.1 asks (the xml:id processing). */
    // xp3_normalize_xml_ids
    private static void normalizeXmlIds(XmlDocument dom)
    {
        XmlNode n = XmlDomApi.domDocument(dom);
        while (n != null)
        {
            for (XmlAttr a = XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT ? XmlDomApi.nodeFirstAttr(n) : null; a != null; a = XmlDomApi.attrNext(a))
            {
                XmlNode attr = XmlDomApi.attrNode(a);
                if (!XmlDomApi.nodeName(attr).equals("id") || !XML_NS.equals(XmlDomApi.nodeNsUri(attr))) continue;
                String value = stringValue(attr);
                String normalized = normalizeSpace(value);
                if (!value.equals(normalized)) XmlDomApi.nodeSetContent(attr, normalized);
            }
            XmlNode next = XmlDomApi.nodeFirstChild(n);
            while (next == null && n != null)
            {
                next = XmlDomApi.nodeNext(n);
                if (next == null) n = XmlDomApi.nodeParent(n);
            }
            n = next;
        }
    }

    /** The text is not well-formed xml. */
    private static final class NotWellFormed extends Exception
    {
        private static final long serialVersionUID = 1L;

        NotWellFormed(String message)
        {
            super(message, null, false, false);
        }
    }

    /** Parse an xml text into a document. A namespace error, that the parser recovers from, is an
        error too. The internal entities are expanded. */
    // xp3_parse_xml_text
    private static XmlDocument parseXmlText(Ctx c, byte[] text) throws NotWellFormed
    {
        String[] nsError = new String[1];
        // Keeps the first namespace error, without the line of the source and the ^ below it.
        // xp3_parse_message
        java.util.function.Consumer<String> messages = message ->
        {
            int at = message.indexOf("namespace error");
            if (nsError[0] != null || at < 0 || message.contains("is not a valid URI")) return;
            nsError[0] = message.substring(at, span(message, at, "\n"));
        };
        XmlDocument dom = null;
        String error = null;
        try
        {
            dom = XmlParser.parse(text, null, XmlParser.NOCDATA, messages);
            // Not the name of the source in the messages.
            XmlDomApi.domSetUrl(dom, null);
            if (nsError[0] == null) XmlEntityExpander.expand(dom, null, text.length, XmlParser.NOCDATA, null, messages);
        }
        catch (XmlParseException e)
        {
            error = e.error;
        }
        if (nsError[0] != null) error = nsError[0];
        if (error != null)
        {
            error = cutBytes(error, 199);
            int n = error.length();
            while (n > 0 && (error.charAt(n - 1) == '\n' || error.charAt(n - 1) == ' ')) n--;
            throw new NotWellFormed(error.substring(0, n));
        }
        normalizeXmlIds(dom);
        keepDoc(c, dom);
        return dom;
    }

    /** Whether the URIs are the same, a file can be written with file:// before its path or without. */
    // xp3_same_file
    static boolean sameFile(String a, String b)
    {
        if (a.startsWith("file:///")) a = a.substring(7);
        if (b.startsWith("file:///")) b = b.substring(7);
        return a.equals(b);
    }

    /** The document of an absolute URI: a document of the settings, one read before (so
        that doc($u) is doc($u)), or the file read and parsed now. Raises when it cannot be read. */
    // xp3_load_doc
    private static XmlNode loadDoc(Ctx c, String href, String uri, String file)
    {
        for (Document d : c.settings.documents) if (d.uri.equals(uri) || d.uri.equals(href)) return d.document;
        Object space = c.host != null ? c.host.space() : null;
        for (Document d : c.loaded) if (sameFile(d.uri, uri) && d.space == space) return d.document;
        if (c.contextDoc != null && space == null)
        {
            String url = XmlDomApi.domUrl(XmlDomApi.nodeDom(c.contextDoc));
            if (url != null && !url.isEmpty() && (url.equals(href) || absoluteUri(c, url).equals(uri))) return c.contextDoc;
        }
        XmlDocument dom;
        if (c.host != null && c.host.loads() && FilePermissions.usesLoader(c.settings.permissions, uri))
        {
            // The host reads every document, also those that are not files.
            dom = c.host.load(uri);
            if (dom == null) throw raise("FODC0002", "the document \"" + href + "\" cannot be read");
            keepDoc(c, dom);
        }
        else
        {
            if (file == null) file = uriFile(c, href, uri);
            if (file == null) throw raise("FODC0002", "the document \"" + href + "\" cannot be read, only local files can be read");
            permitReading(c, "document", href, file);
            byte[] text = readFile(file);
            if (text == null) throw raise("FODC0002", "the document \"" + href + "\" cannot be read");
            try
            {
                dom = parseXmlText(c, text);
            }
            catch (NotWellFormed e)
            {
                throw raise("FODC0002", "the document \"" + href + "\" is not well-formed: " + e.getMessage());
            }
        }
        XmlDomApi.domSetUrl(dom, uri);
        Document d = new Document();
        d.uri = uri;
        d.document = XmlDomApi.domDocument(dom);
        d.space = space;
        c.loaded.add(d);
        if (c.host != null) c.host.loaded(d.document, space);
        return d.document;
    }

    /** fn:doc and fn:doc-available: the document. */
    // xp3_doc
    static XmlNode doc(Ctx c, String href)
    {
        if (!uriValid(href)) throw raise("FODC0005", "\"" + href + "\" is not a valid URI");
        if (href.indexOf('#') >= 0) throw raise("FODC0005", "the URI \"" + href + "\" of fn:doc has a fragment identifier");
        return loadDoc(c, href, absoluteUri(c, href), null);
    }

    private static final List<String> ENCODINGS = Arrays.asList("utf-8", "utf-16", "utf-16le", "utf-16be", "iso-8859-1", "us-ascii");

    /** A name of an encoding of fn:unparsed-text, an encoding of Decoder (UTF-16 is big endian without a
        byte order mark), 0 for an unknown one. */
    // xp3_text_encoding
    private static int textEncoding(String name)
    {
        StringBuilder lower = new StringBuilder(name);
        for (int i = 0; i < name.length(); i++) if (name.charAt(i) >= 'A' && name.charAt(i) <= 'Z') lower.setCharAt(i, (char)(name.charAt(i) + 32));
        int i = ENCODINGS.indexOf(lower.toString());
        if (i >= 0) return i == 1 ? Decoder.UTF16BE : i + 1;
        switch (name)
        {
            case "utf8": case "UTF8": return Decoder.UTF8;
            case "latin1": case "ISO_8859-1": case "iso_8859-1": return Decoder.LATIN1;
            case "ascii": case "ASCII": return Decoder.ASCII;
            default: return 0;
        }
    }

    /** The encoding of the xml declaration that the text starts with, when select3 knows it, else 0. */
    private static int declaredEncoding(byte[] s)
    {
        String t = new String(s, 0, Math.min(s.length, 200), StandardCharsets.ISO_8859_1);
        int end = t.indexOf('>');
        if (end < 0) return 0;
        t = t.substring(0, end);
        if (t.indexOf(0) >= 0) t = t.substring(0, t.indexOf(0));
        int e = t.indexOf("encoding");
        if (e < 0) return 0;
        e += 8;
        while (e < t.length() && (isWs(t.charAt(e)) || t.charAt(e) == '=')) e++;
        if (e == t.length() || (t.charAt(e) != '"' && t.charAt(e) != '\'')) return 0;
        int close = t.indexOf(t.charAt(e), e + 1);
        int k = close >= 0 ? textEncoding(t.substring(e + 1, close)) : 0;
        return k == Decoder.UTF8 || k == Decoder.LATIN1 || k == Decoder.ASCII ? k : 0;
    }

    /** fn:unparsed-text: the text of the resource href. */
    // xp3_unparsed_text
    private static String unparsedText(Ctx c, String href, String encoding)
    {
        if (!uriValid(href)) throw raise("FOUT1170", "\"" + href + "\" is not a valid URI");
        if (href.indexOf('#') >= 0) throw raise("FOUT1170", "the URI \"" + href + "\" of fn:unparsed-text has a fragment identifier");
        String uri = absoluteUri(c, href);
        if (!uriAbsolute(uri) && c.st.baseUri != null) throw raise("FOUT1170", "the URI \"" + href + "\" cannot be made absolute");
        String file = uriFile(c, href, uri);
        if (file != null) permitReading(c, "resource", href, file);
        byte[] s = file != null ? readFile(file) : null;
        if (s == null)
        {
            throw raise("FOUT1170", "the resource \"" + href + "\" cannot be read" + (file != null ? "" : ", only local files can be read"));
        }
        Decoder d = new Decoder(s);
        int enc = Decoder.UTF8;
        if (d.starts(0xEF, 0xBB, 0xBF)) d.i = 3;
        else if (d.starts(0xFE, 0xFF)) { enc = Decoder.UTF16BE; d.i = 2; }
        else if (d.starts(0xFF, 0xFE)) { enc = Decoder.UTF16LE; d.i = 2; }
        else if (encoding != null)
        {
            enc = textEncoding(encoding);
            if (enc == 0) throw raise("FOUT1190", "the encoding \"" + encoding + "\" is not supported");
        }
        else if (s.length >= 2 && s[0] == 0 && s[1] != 0) enc = Decoder.UTF16BE;
        else if (s.length >= 2 && s[0] != 0 && s[1] == 0) enc = Decoder.UTF16LE;
        else if (d.starts('<', '?', 'x', 'm', 'l') && s.length > 5)
        {
            int k = declaredEncoding(s);
            if (k != 0) enc = k;
        }
        StringBuilder b = new StringBuilder();
        while (d.i < s.length)
        {
            long cp = d.next(enc);
            if (cp < 0) throw raise("FOUT1190", "the resource \"" + href + "\" cannot be decoded");
            if (!isXmlChar(cp))
            {
                throw raise("FOUT1190", "the resource \"" + href + "\" has the character #x" + Long.toHexString(cp).toUpperCase(java.util.Locale.ROOT) +
                            " that is not allowed in xml");
            }
            b.appendCodePoint((int)cp);
        }
        return b.toString();
    }

    /** A document of fn:parse-xml: its base URI is the static base URI. */
    // xp3_keep_parsed
    private static void keepParsed(Ctx c, XmlDocument dom)
    {
        c.parsed.put(XmlDomApi.domDocument(dom), c.st.baseUri);
    }

    /** The base URI of a node (XDM 3.1 section 5.2), null when it has none. */
    // xp3_node_base_uri
    static String nodeBaseUri(Ctx c, XmlNode n)
    {
        if (XmlDomApi.nodeKind(n) == XmlDomApi.NAMESPACE) return null;
        // The xml:base attributes that are relative, from the node and up to an absolute one or the document.
        List<String> relative = new ArrayList<>();
        String base = null;
        for (; n != null && base == null; n = XmlDomApi.nodeParent(n))
        {
            if (XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT)
            {
                if (c.parsed.containsKey(n)) base = c.parsed.get(n);
                else
                {
                    String url = XmlDomApi.domUrl(XmlDomApi.nodeDom(n));
                    // A document that a host made has its base URI as user data, it has no document URI.
                    if (url != null && !url.isEmpty()) base = absoluteUri(c, url);
                    else if (c.host != null && XmlDomApi.nodeUserData(n) instanceof String made) base = made;
                }
                break;
            }
            if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) continue;
            XmlAttr attr = XmlDomApi.nodeGetAttr(n, "base", XML_NS);
            String v = attr != null ? stringValue(XmlDomApi.attrNode(attr)) : null;
            if (v != null && uriAbsolute(v)) base = v;
            else
            {
                if (v != null) relative.add(v);
                // An element without a parent that a host made.
                if (XmlDomApi.nodeParent(n) == null && XmlDomApi.nodeDom(n) == c.constructed &&
                    XmlDomApi.nodeUserData(n) instanceof String made) base = made;
            }
        }
        for (int i = relative.size() - 1; i >= 0; i--)
        {
            String v = relative.get(i);
            if (base != null) base = uriResolve(v, base);
            else if (!v.isEmpty()) base = v;
        }
        return base;
    }

    /** The URI as xs:anyURI?. */
    // xp3_uri_result
    private static Seq uriResult(String uri)
    {
        return uri != null ? seq1(stringItem(ANYURI, uri)) : new Seq();
    }

    /** The collection with the URI (resolved), FODC0002 when there is none. */
    // xp3_find_collection
    private static Collection findCollection(Ctx c, Ast a, Focus f)
    {
        String href = a.kids.isEmpty() ? null : argStringOpt(c, a, 0, f);
        if (href != null && !uriValid(href)) throw raise("FODC0004", "\"" + href + "\" is not a valid URI");
        String uri = href != null ? absoluteUri(c, href) : "";
        for (Collection col : c.settings.collections) if (col.uri.equals(uri) || col.uri.equals(href)) return col;
        if (href == null) throw raise("FODC0002", "there is no default collection");
        throw raise("FODC0002", "there is no collection \"" + href + "\"");
    }

    // Random numbers (fn:random-number-generator) with splitmix64: the state after n numbers is
    // the first state + n * SPLITMIX.

    private static final long SPLITMIX = 0x9E3779B97F4A7C15L;

    /** The number of the state. */
    // xp3_splitmix
    private static long splitmix(long z)
    {
        z = (z ^ (z >>> 30)) * 0xBF58476D1CE4E5B9L;
        z = (z ^ (z >>> 27)) * 0x94D049BB133111EBL;
        return z ^ (z >>> 31);
    }

    /** The map of a generator with the state: number, next and permute. */
    // xp3_random_generator
    private static Seq randomGenerator(Ctx c, long state)
    {
        long s = state + SPLITMIX;
        double number = (double)(splitmix(s) >>> 11) * (1.0 / 9007199254740992.0);
        XMap m = new XMap();
        mapSet(c, m, stringItem(STRING, "number"), seq1(doubleItem(DOUBLE, number)));
        for (int arity = 0; arity < 2; arity++)
        {
            Fn fn = newFn(c, FI_RANDOM, arity);
            fn.randomState = s;
            mapSet(c, m, stringItem(STRING, arity == 1 ? "permute" : "next"), seq1(functionItem(fn)));
        }
        return seq1(mapItem(m));
    }

    /** A call of the next or permute function of a generator. */
    // xp3_random_call
    private static Seq randomCall(Ctx c, Fn fn, Seq[] args)
    {
        long s = fn.randomState;
        if (fn.arity == 0) return randomGenerator(c, splitmix(s + SPLITMIX));
        Seq r = new Seq();
        r.it.addAll(args[0].it);
        // Fisher-Yates with a stream of its own.
        s ^= 0xD1B54A32D192ED03L;
        for (int i = r.n(); i > 1; i--)
        {
            s += SPLITMIX;
            Collections.swap(r.it, i - 1, (int)Long.remainderUnsigned(splitmix(s), i));
        }
        return r;
    }

    // xp3_fnv1a
    private static long fnv1a(String s, long h)
    {
        for (byte b : utf8(s)) h = (h ^ (b & 255)) * 0x100000001B3L;
        return h;
    }

    // xp3_eval_doc_function
    private static Seq evalDocFunction(Ctx c, Ast a, Focus f)
    {
        switch (a.op)
        {
            case FN_DOC:
            {
                String href = argStringOpt(c, a, 0, f);
                return href != null ? seq1(nodeItem(doc(c, href))) : new Seq();
            }
            case FN_DOC_AVAILABLE:
            {
                String href = argStringOpt(c, a, 0, f);
                if (href == null) return seq1(booleanItem(false));
                try
                {
                    doc(c, href);
                    return seq1(booleanItem(true));
                }
                catch (XPath31Error e)
                {
                    return seq1(booleanItem(false));
                }
            }
            case FN_DOCUMENT_URI:
            {
                XmlNode n = argNodeOpt(c, a, 0, f);
                if (n == null || XmlDomApi.nodeKind(n) != XmlDomApi.DOCUMENT) return new Seq();
                String url = XmlDomApi.domUrl(XmlDomApi.nodeDom(n));
                if (url == null || url.isEmpty()) return new Seq();
                String uri = absoluteUri(c, url);
                return uriResult(uriAbsolute(uri) ? uri : null);
            }
            case FN_BASE_URI:
            {
                XmlNode n = argNodeOpt(c, a, 0, f);
                return uriResult(n != null ? nodeBaseUri(c, n) : null);
            }
            case FN_STATIC_BASE_URI: return uriResult(c.st.baseUri);
            case FN_RESOLVE_URI:
            {
                String rel = argStringOpt(c, a, 0, f);
                String base = a.kids.size() > 1 ? argStringOne(c, a, 1, f) : c.st.baseUri;
                if (rel == null) return new Seq();
                if (!uriValid(rel)) throw raise("FORG0002", "\"" + rel + "\" is not a valid URI");
                if (uriAbsolute(rel)) return uriResult(rel);
                if (base == null) throw raise("FONS0005", "there is no base URI to resolve \"" + rel + "\" against");
                if (!uriValid(base) || !uriAbsolute(base)) throw raise("FORG0002", "the base URI \"" + base + "\" is not an absolute URI");
                if (base.indexOf('#') >= 0) throw raise("FORG0002", "the base URI \"" + base + "\" has a fragment identifier");
                return uriResult(uriResolve(rel, base));
            }
            case FN_PARSE_XML:
            case FN_PARSE_XML_FRAGMENT:
            {
                String text = argStringOpt(c, a, 0, f);
                return text != null ? seq1(nodeItem(a.op == FN_PARSE_XML ? parseXml(c, text) : parseXmlFragment(c, text))) : new Seq();
            }
            case FN_UNPARSED_TEXT:
            case FN_UNPARSED_TEXT_LINES:
            case FN_UNPARSED_TEXT_AVAILABLE:
            {
                boolean available = a.op == FN_UNPARSED_TEXT_AVAILABLE;
                String href = argStringOpt(c, a, 0, f);
                String encoding = a.kids.size() > 1 ? argStringOne(c, a, 1, f) : null;
                if (href == null) return available ? seq1(booleanItem(false)) : new Seq();
                String text;
                try
                {
                    text = unparsedText(c, href, encoding);
                }
                catch (XPath31Error e)
                {
                    if (available) return seq1(booleanItem(false));
                    throw e;
                }
                if (available) return seq1(booleanItem(true));
                if (a.op == FN_UNPARSED_TEXT) return stringResult(text);
                // The lines end at a newline, a carriage return or both, the last may be empty.
                Seq r = new Seq();
                for (int s = 0; s < text.length(); )
                {
                    int end = span(text, s, "\r\n");
                    r.it.add(stringItem(STRING, text.substring(s, end)));
                    s = text.startsWith("\r\n", end) ? end + 2 : end + 1;
                }
                return r;
            }
            case FN_TRANSFORM:
            {
                Seq options = eval(c, a.kids.get(0), f);
                if (options.n() != 1 || options.get(0).t != MAP) throw raise("XPTY0004", "the options of fn:transform are not a map");
                if (c.settings.transform == null) throw raise("FOXT0004", "fn:transform is not available here");
                // The transformation evaluates expressions in contexts of its own.
                int depth = c.depth;
                Seq r = c.settings.transform.transform(c, options, c.st.baseUri);
                c.depth = depth;
                return r;
            }
            case FN_COLLECTION:
            case FN_URI_COLLECTION:
            {
                Seq r = new Seq();
                for (Resource it : findCollection(c, a, f).items)
                {
                    String uri = it.uri != null ? it.uri : it.file;
                    r.it.add(a.op == FN_URI_COLLECTION ? stringItem(ANYURI, uri) : nodeItem(loadDoc(c, uri, uri, it.file)));
                }
                return r;
            }
            case FN_ENVIRONMENT_VARIABLE:
            {
                String name = argStringOne(c, a, 0, f);
                if (!FilePermissions.permitsEnvVar(c.settings.permissions, name))
                {
                    System.err.print("xmq: the environment variable " + name + " cannot be read without --permit-env-var=" + name + "\n");
                    return new Seq();
                }
                String v = Env.get(name);
                return v != null ? stringResult(v) : new Seq();
            }
            case FN_AVAILABLE_ENVIRONMENT_VARIABLES:
            {
                Seq r = new Seq();
                for (String name : Env.all().keySet())
                {
                    if (FilePermissions.permitsEnvVar(c.settings.permissions, name)) r.it.add(stringItem(STRING, name));
                }
                // Sorted, the order of the environment means nothing.
                r.it.sort((x, y) -> compareCodePoints(x.s, y.s));
                return r;
            }
            case FN_DEFAULT_LANGUAGE: return seq1(stringItem(LANGUAGE, "en"));
            default: // FN_RANDOM_NUMBER_GENERATOR
            {
                Item it = a.kids.isEmpty() ? null : atomicOpt(c, a.kids.get(0), f, "seed of fn:random-number-generator");
                if (it != null) return randomGenerator(c, fnv1a(toString(it), 0xCBF29CE484222325L));
                // Without a seed the generator is the same during an evaluation.
                if (c.randomSeed == null) c.randomSeed = System.nanoTime() ^ System.currentTimeMillis() << 20;
                return randomGenerator(c, c.randomSeed);
            }
        }
    }

    // xp3_eval_doc_function, XP3_FN_PARSE_XML
    private static XmlNode parseXml(Ctx c, String text)
    {
        try
        {
            XmlDocument dom = parseXmlText(c, utf8(text));
            keepParsed(c, dom);
            return XmlDomApi.domDocument(dom);
        }
        catch (NotWellFormed e)
        {
            throw raise("FODC0006", "the text of fn:parse-xml is not well-formed: " + e.getMessage());
        }
    }

    // xp3_eval_doc_function, XP3_FN_PARSE_XML_FRAGMENT
    private static XmlNode parseXmlFragment(Ctx c, String text)
    {
        // An external parsed entity: an optional text declaration, then content. It is
        // parsed as the content of an element, whose children move to the document.
        if (text.startsWith("<?xml") && text.length() > 5 && isWs(text.charAt(5)))
        {
            int end = text.indexOf("?>");
            if (end < 0) throw raise("FODC0006", "the text declaration of fn:parse-xml-fragment is not closed");
            // A text declaration has an optional version and a required encoding, no standalone.
            String decl = text.substring(0, end);
            if (!decl.contains("encoding") || decl.contains("standalone"))
            {
                throw raise("FODC0006", "the text declaration of fn:parse-xml-fragment is not valid");
            }
            text = text.substring(end + 2);
        }
        XmlDocument dom;
        try
        {
            dom = parseXmlText(c, utf8("<xp3-fragment>" + text + "</xp3-fragment>"));
        }
        catch (NotWellFormed e)
        {
            throw raise("FODC0006", "the text of fn:parse-xml-fragment is not well-formed: " + e.getMessage());
        }
        XmlNode doc = XmlDomApi.domDocument(dom);
        XmlNode w = XmlDomApi.domRootElement(dom);
        XmlDomApi.nodeUnlink(w);
        for (XmlNode k; (k = XmlDomApi.nodeFirstChild(w)) != null; ) XmlDomApi.nodeAppendChild(doc, k);
        keepParsed(c, dom);
        return doc;
    }

    // Function calls ///////////////////////////////////////////////////////////////////////

    /** The argument of a function that takes the context item when the argument is absent. */
    // xp3_arg_or_context
    static Seq argOrContext(Ctx c, Ast a, Focus f)
    {
        if (!a.kids.isEmpty()) return eval(c, a.kids.get(0), f);
        return seq1(contextItem(f));
    }

    // xp3_eval_call
    private static Seq evalCall(Ctx c, Ast a, Focus f)
    {
        if (a.op >= FN_DOC) return evalDocFunction(c, a, f);
        if (a.op >= FN_PARSE_JSON) return evalJsonFunction(c, a, f);
        if (a.op >= FN_FORMAT_INTEGER) return evalFormatFunction(c, a, f);
        if (a.op >= FN_MATCHES) return evalRegexFunction(c, a, f);
        if (a.op >= FN_FOR_EACH) return evalHofFunction(c, a, f);
        if (a.op >= FN_DATETIME) return evalDateFunction(c, a, f);
        if (a.op >= FN_QNAME) return evalNodeFunction(c, a, f);
        if (a.op >= FN_ABS) return evalNumericFunction(c, a, f);
        if (a.op >= FN_CODEPOINTS_TO_STRING) return evalStringFunction(c, a, f);
        if (a.op >= FN_EMPTY) return evalSequenceFunction(c, a, f);
        switch (a.op)
        {
            case FN_COUNT:
                return seq1(integerItem(eval(c, a.kids.get(0), f).n()));
            case FN_STRING:
            {
                Seq s = argOrContext(c, a, f);
                if (s.n() == 0) return seq1(stringItem(STRING, ""));
                if (s.n() > 1) throw raise("XPTY0004", "fn:string takes at most one item, not " + s.n());
                return seq1(stringItem(STRING, toString(s.get(0))));
            }
            case FN_STRING_LENGTH:
            {
                boolean arg = !a.kids.isEmpty();
                Seq s = arg ? atomize(eval(c, a.kids.get(0), f)) : seq1(contextItem(f));
                if (s.n() == 0) return seq1(integerItem(0));
                if (s.n() > 1) throw raise("XPTY0004", "fn:string-length takes at most one item, not " + s.n());
                Item it = s.get(0);
                if (arg && !isStringlike(it.t)) throw raise("XPTY0004", "fn:string-length takes a string, not " + typeName(it.t));
                return seq1(integerItem(utf8Length(toString(it))));
            }
            case FN_NUMBER:
            {
                Seq s = atomize(argOrContext(c, a, f));
                if (s.n() == 0) return seq1(doubleItem(DOUBLE, Double.NaN));
                if (s.n() > 1) throw raise("XPTY0004", "fn:number takes at most one item, not " + s.n());
                // A value that cannot be cast to xs:double gives NaN.
                Item[] d = new Item[1];
                if (castAtomic(c.st, s.get(0), DOUBLE, d) != null) d[0] = doubleItem(DOUBLE, Double.NaN);
                return seq1(d[0]);
            }
            case FN_BOOLEAN:
                return seq1(booleanItem(ebv(eval(c, a.kids.get(0), f))));
            case FN_NOT:
                return seq1(booleanItem(!ebv(eval(c, a.kids.get(0), f))));
            case FN_TRUE:
                return seq1(booleanItem(true));
            case FN_FALSE:
                return seq1(booleanItem(false));
            case FN_POSITION:
                contextItem(f);
                return seq1(integerItem(f.pos));
            case FN_LAST:
                contextItem(f);
                if (f.size == 0) throw raise("XPDY0002", "last() is not known here");
                return seq1(integerItem(f.size));
            default:
                return new Seq();
        }
    }

    // Casts ////////////////////////////////////////////////////////////////////////////////

    /** Cast the atomic value it to the list type of the cast a (XPath 3.1 3.14.2): a string or
        untyped value is split at whitespace and every token is cast to the item type, at least
        one token (the list types have minLength 1). Returns null, or the error code (XPTY0004
        for another type, FORG0001 for an invalid value). */
    // xp3_cast_list
    private static String castList(Ctx c, Item it, Ast a, Seq out)
    {
        if (!isString(it.t) && it.t != UNTYPED) return "XPTY0004";
        String s = toString(it);
        int p = 0;
        for (;;)
        {
            while (p < s.length() && isWs(s.charAt(p))) p++;
            if (p == s.length()) break;
            int start = p;
            while (p < s.length() && !isWs(s.charAt(p))) p++;
            Item[] v = new Item[1];
            if (castAtomic(c.st, stringItem(STRING, s.substring(start, p)), a.type, v) != null) return "FORG0001";
            out.it.add(v[0]);
        }
        return out.n() == 0 ? "FORG0001" : null;
    }

    // xp3_eval_cast
    private static Seq evalCast(Ctx c, Ast a, Focus f)
    {
        Seq s = atomize(eval(c, a.kids.get(0), f));
        if (s.n() == 0)
        {
            if (a.optional) return s;
            throw raise("XPTY0004", "an empty sequence cannot be cast to " + typeName(a.type));
        }
        if (s.n() > 1) throw raise("XPTY0004", "a sequence of " + s.n() + " items cannot be cast to " + typeName(a.type));
        Item it = s.get(0);
        if (!a.list) return seq1(castOrRaise(c.st, it, a.type));
        Seq r = new Seq();
        String err = castList(c, it, a, r);
        if (err == null) return r;
        if (err.equals("FORG0001")) throw raise(err, "\"" + toString(it) + "\" is not a valid xs:" + a.local);
        throw raise(err, typeName(it.t) + " cannot be cast to xs:" + a.local);
    }

    // xp3_eval_castable
    private static Seq evalCastable(Ctx c, Ast a, Focus f)
    {
        Seq s = atomize(eval(c, a.kids.get(0), f));
        boolean ok;
        if (s.n() == 0) ok = a.optional;
        else if (s.n() > 1) ok = false;
        else if (a.list) ok = castList(c, s.get(0), a, new Seq()) == null;
        else ok = castAtomic(c.st, s.get(0), a.type, new Item[1]) == null;
        return seq1(booleanItem(ok));
    }

    // xp3_eval_host_var
    private static Seq evalHostVar(Ctx c, Ast a)
    {
        if (c.host == null) throw raise("XPDY0002", "the variable has no value");
        return c.host.variable(a.slot);
    }

    // xp3_eval_host_call
    private static Seq evalHostCall(Ctx c, Ast a, Focus f)
    {
        if (c.host == null) throw raise("XPDY0002", "the function " + a.local + " cannot be called here");
        HostFunction hf = a.host;
        Seq[] args = new Seq[a.kids.size()];
        for (int i = 0; i < args.length; i++) args[i] = coerce(c, eval(c, a.kids.get(i), f), hostParamType(hf, i), "argument");
        // The stack limits the nesting of the calls, an expression in one starts from zero.
        int depth = c.depth;
        c.depth = 0;
        c.dynamicCall = a.dynamic;
        Seq r = c.host.call(hf.id, args, f);
        c.depth = depth;
        return coerce(c, r, hf.resultType != null ? hf.resultType.type : null, "result of the function");
    }

    // xp3_eval_kind
    private static Seq evalKind(Ctx c, Ast a, Focus f)
    {
        // The branches of if and the body of let do not nest, recursive functions end with them.
        for (;;)
        {
            if (a.kind == XA_IF) a = a.kids.get(ebv(eval(c, a.kids.get(0), f)) ? 1 : 2);
            else if (a.kind == XA_LET)
            {
                c.vars[a.slot] = eval(c, a.kids.get(0), f);
                a = a.kids.get(1);
            }
            else break;
        }
        switch (a.kind)
        {
            case XA_SEQUENCE:
            {
                if (a.kids.size() == 1) return eval(c, a.kids.get(0), f);
                Seq s = new Seq();
                for (Ast k : a.kids) s.it.addAll(eval(c, k, f).it);
                return s;
            }
            case XA_INTEGER: return seq1(decItem(INTEGER, a.dec));
            case XA_DECIMAL: return seq1(decItem(DECIMAL, a.dec));
            case XA_DOUBLE: return seq1(doubleItem(DOUBLE, a.d));
            case XA_STRING: return seq1(stringItem(STRING, a.str));
            case XA_CONTEXT: return seq1(contextItem(f));
            case XA_FUNCTION_REF: return seq1(builtinItem(c, a, f));
            case XA_OR: return seq1(booleanItem(ebv(eval(c, a.kids.get(0), f)) || ebv(eval(c, a.kids.get(1), f))));
            case XA_AND: return seq1(booleanItem(ebv(eval(c, a.kids.get(0), f)) && ebv(eval(c, a.kids.get(1), f))));
            case XA_GENERAL_COMP: return evalGeneralComp(c, a, f);
            case XA_VALUE_COMP: return evalValueComp(c, a, f);
            case XA_NODE_COMP: return evalNodeComp(c, a, f);
            case XA_CONCAT: return evalConcat(c, a, f);
            case XA_RANGE: return evalRange(c, a, f);
            case XA_ARITH: return evalArith(c, a, f);
            case XA_UNARY: return evalUnary(c, a, f);
            case XA_UNION:
            case XA_INTERSECT:
            case XA_EXCEPT: return evalSetOp(c, a, f);
            case XA_MAP: return evalMap(c, a, f);
            case XA_ROOT: return evalRoot(f);
            case XA_PATH: return evalPath(c, a, f);
            case XA_STEP: return evalStep(c, a, f);
            case XA_FILTER: return evalFilter(c, a, f);
            case XA_CALL: return evalCall(c, a, f);
            case XA_CAST: return evalCast(c, a, f);
            case XA_CASTABLE: return evalCastable(c, a, f);
            case XA_INSTANCE_OF: return seq1(booleanItem(seqMatches(c, a.seqtype, eval(c, a.kids.get(0), f))));
            case XA_TREAT:
            {
                Seq s = eval(c, a.kids.get(0), f);
                if (!seqMatches(c, a.seqtype, s)) throw raise("XPDY0050", "the value does not match the sequence type of treat as");
                return s;
            }
            // A value is never changed after it is made, so the variables share it.
            case XA_VAR: return a.captured ? c.closure[a.slot] : c.vars[a.slot];
            case XA_HOST_VAR: return evalHostVar(c, a);
            case XA_HOST_CALL: return evalHostCall(c, a, f);
            case XA_FOR:
            {
                Seq r = new Seq();
                for (Item it : eval(c, a.kids.get(0), f).it)
                {
                    c.vars[a.slot] = seq1(it);
                    r.it.addAll(eval(c, a.kids.get(1), f).it);
                }
                return r;
            }
            case XA_SOME:
            case XA_EVERY:
            {
                boolean some = a.kind == XA_SOME;
                for (Item it : eval(c, a.kids.get(0), f).it)
                {
                    c.vars[a.slot] = seq1(it);
                    if (ebv(eval(c, a.kids.get(1), f)) == some) return seq1(booleanItem(some));
                }
                return seq1(booleanItem(!some));
            }
            case XA_VALUE: return a.value;
            case XA_INLINE: return evalInline(c, a, f);
            case XA_DYNAMIC_CALL: return evalDynamicCall(c, a, f);
            case XA_LOOKUP: return evalLookup(c, a, f);
            case XA_MAP_CONSTRUCTOR: return evalMapConstructor(c, a, f);
            case XA_SQUARE_ARRAY:
            case XA_CURLY_ARRAY: return evalArrayConstructor(c, a, f);
            case XA_NOT_IMPLEMENTED: throw notImplemented(a.str);
            default: return new Seq();
        }
    }

    // xp3_eval
    static Seq eval(Ctx c, Ast a, Focus f)
    {
        if (++c.depth > MAX_DEPTH) throw raise("XPDY0130", "the evaluation nests too deeply");
        Seq s = evalKind(c, a, f);
        c.depth--;
        return s;
    }

    // xp3_init_clock
    static void initClock(Ctx c, Settings settings)
    {
        long now = settings.now != null ? settings.now : System.currentTimeMillis();
        int tz = Env.timeZone().getOffset(now) / 60000;
        // Within the range of timezones.
        c.implicitTz = Math.abs(tz) <= 14 * 60 ? tz : 0;
        XPath31DateTime.fromTimeline(Math.floorDiv(now, 1000L), 0, true, c.implicitTz, c.now);
    }

    // One evaluation of a text //////////////////////////////////////////////////////////////

    /** The external variables of the settings (Xp3Externals), the id of a variable is its index. */
    private static final class Externals implements Names, Host
    {
        private final Settings settings;
        private Seq[] values;

        Externals(Settings settings)
        {
            this.settings = settings;
        }

        // xp3_external_find
        @Override
        public int findVariable(String uri, String local)
        {
            for (int i = settings.variables.size() - 1; i >= 0; i--)
            {
                Variable v = settings.variables.get(i);
                if (sameUri(v.uri, uri) && v.local.equals(local)) return i;
            }
            return -1;
        }

        @Override
        public HostFunction findFunction(String uri, String local, int arity)
        {
            return null;
        }

        // xp3_external_value
        @Override
        public Seq variable(int id)
        {
            return values[id];
        }

        @Override
        public Seq call(int id, Seq[] args, Focus context)
        {
            return null;
        }
    }

    /** Compile the expression with the external variables of the settings in scope, as evaluate does. */
    static Expr compileWithVariables(String expr, Settings settings)
    {
        Names before = settings.names;
        settings.names = new Externals(settings);
        try
        {
            return compile(expr, settings);
        }
        finally
        {
            settings.names = before;
        }
    }

    /** The value of the external variable, its expression sees no variables and has no context item. */
    // xp3_external_eval
    private static Seq externalEval(Ctx c, Variable var, Settings settings)
    {
        if (var.node != null) return seq1(nodeItem(var.node));
        Names before = settings.names;
        settings.names = null;
        try
        {
            return XPath31Host.run(c, compile(var.select, settings), null);
        }
        catch (XPath31Error e)
        {
            if (e.line == 0) throw e;
            throw raise(e.code, "the value of the variable $" + cutBytes(var.local, 60) + ": " + cutBytes(e.text, 160));
        }
        finally
        {
            settings.names = before;
        }
    }

    /** Evaluate the expression with the context node as context item (null for none). What is not
        ported yet raises an error that is notImplemented. */
    // xp3_evaluate
    static Seq evaluate(String expr, XmlNode context, Settings settings)
    {
        if (settings == null) settings = new Settings();
        return evaluate(new Ctx(), compileWithVariables(expr, settings), context, settings);
    }

    /** Evaluate the compiled expression (compileWithVariables) and make the items of its result, a map or an
        array is an element in the json mapping of xmq with maps_as_elements. When one of them cannot be an
        element it has neither a node nor a string, and the result has the error. */
    // xp3_query_run
    static XPath31Query.Result evaluateResult(Expr expr, XmlNode context, Settings settings, boolean mapsAsElements)
    {
        try
        {
            return makeResult(expr, context, settings, mapsAsElements);
        }
        catch (OutOfMemoryError e)
        {
            // The values of the evaluation are garbage now, so there is memory for the message.
            throw raise("XPDY0130", "out of memory");
        }
        catch (StackOverflowError e)
        {
            // The stack of the thread is smaller than what the limit needs.
            throw raise("XPDY0130", "the result nests too deeply");
        }
    }

    // xp3_make_result
    private static XPath31Query.Result makeResult(Expr expr, XmlNode context, Settings settings, boolean mapsAsElements)
    {
        Ctx c = new Ctx();
        Seq s = evaluate(c, expr, context, settings);
        List<XPath31Query.Item> items = new ArrayList<>();
        XPath31Error elementError = null;
        for (Item it : s.it)
        {
            XmlNode node = it.t == NODE ? it.n : null;
            boolean element = mapsAsElements && (it.t == MAP || it.t == ARRAY);
            if (element && elementError == null)
            {
                try
                {
                    node = resultElement(c, it);
                }
                catch (XPath31Error e)
                {
                    elementError = e;
                }
            }
            items.add(new XPath31Query.Item(node, node == null && !element ? resultString(it) : null, typeName(it.t)));
        }
        return new XPath31Query.Result(items, elementError);
    }

    /** The element of the map or the array it. */
    // xp3_result_elements
    private static XmlNode resultElement(Ctx c, Item it)
    {
        c.depth = 0;
        XmlDocument dom = XmlDomApi.domNew();
        XmlNode e = XmlDomApi.nodeNewElement(dom, "_", null);
        XmlDomApi.nodeAppendChild(XmlDomApi.domDocument(dom), e);
        resultJsonItem(c, dom, e, it);
        return e;
    }

    /** Fill the element e with the single item it in the json mapping of xmq (maps_as_elements). */
    // xp3_result_json_item
    private static void resultJsonItem(Ctx c, XmlDocument dom, XmlNode e, Item it)
    {
        if (it.t == MAP)
        {
            for (MapEntry entry : mapEntries(it.map()))
            {
                String key = toString(entry.key);
                // Like the json reader: a key that is an NCName (but not _) names the element.
                boolean plain = !key.equals("_") && isName(key, false, false);
                XmlNode k = XmlDomApi.nodeNewElement(dom, plain ? key : "_", null);
                if (!plain) XmlDomApi.nodeSetAttr(k, "_", null, key);
                XmlDomApi.nodeAppendChild(e, k);
                resultJsonValue(c, dom, k, entry.value);
            }
            return;
        }
        if (it.t == ARRAY)
        {
            XmlDomApi.nodeSetAttr(e, "A", null, "");
            for (Seq member : it.members())
            {
                XmlNode m = XmlDomApi.nodeNewElement(dom, "_", null);
                XmlDomApi.nodeAppendChild(e, m);
                resultJsonValue(c, dom, m, member);
            }
            return;
        }
        if (isFunctionItem(it.t)) throw raise("SERE0021", "a function item has no json form in the result");
        if (it.t == NODE && XmlDomApi.nodeKind(it.n) == XmlDomApi.ELEMENT)
        {
            XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeCopy(dom, it.n, true));
            return;
        }
        if (it.t == NODE && XmlDomApi.nodeKind(it.n) == XmlDomApi.DOCUMENT)
        {
            for (XmlNode k = XmlDomApi.nodeFirstChild(it.n); k != null; k = XmlDomApi.nodeNext(k))
            {
                XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeCopy(dom, k, true));
            }
            return;
        }
        String text = it.t == NODE ? stringValue(it.n) : toString(it);
        boolean number = JsonParser.is_number(text);
        boolean literal = it.t == BOOLEAN || (isNumeric(it.t) && number);
        if (!literal && (number || JsonParser.is_keyword(text))) XmlDomApi.nodeSetAttr(e, "S", null, "");
        XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeNewText(dom, text));
    }

    /** Fill the element e with the value v: null for the empty sequence, an array for several items. */
    // xp3_result_json_value
    private static void resultJsonValue(Ctx c, XmlDocument dom, XmlNode e, Seq v)
    {
        if (++c.depth > MAX_DEPTH) throw raise("XPDY0130", "the result nests too deeply");
        if (v.n() == 0) XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeNewText(dom, "null"));
        else if (v.n() == 1) resultJsonItem(c, dom, e, v.get(0));
        else
        {
            XmlDomApi.nodeSetAttr(e, "A", null, "");
            for (Item it : v.it)
            {
                XmlNode m = XmlDomApi.nodeNewElement(dom, "_", null);
                XmlDomApi.nodeAppendChild(e, m);
                resultJsonItem(c, dom, m, it);
            }
        }
        c.depth--;
    }

    // xp3_query_eval
    private static Seq evaluate(Ctx c, Expr e, XmlNode context, Settings settings)
    {
        Externals ext = new Externals(settings);
        XPath31Host.setUp(c, settings, ext);
        ext.values = new Seq[settings.variables.size()];
        for (int i = 0; i < ext.values.length; i++) ext.values[i] = externalEval(c, settings.variables.get(i), settings);
        return XPath31Host.run(c, e, context != null ? new Focus(nodeItem(context), 1, 1) : null);
    }
}
