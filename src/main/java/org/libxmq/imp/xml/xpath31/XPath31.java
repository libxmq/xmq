/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Set;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31DateTime.DateTime;
import org.libxmq.imp.xml.xpath31.XPath31DateTime.Duration;
import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;
import org.libxmq.imp.xml.xpath31.XPath31Format.DecimalFormat;

/**
 * XPath 3.1 on the native dom, a port of xml_xpath31.c. So far the values (the atomic types
 * and their hierarchy, the items and sequences, the conversion of numbers and strings, the
 * effective boolean value and the casts), the compiler, from the text of an expression to
 * its syntax tree with the static errors, and the evaluation of paths, operators and control.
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
    static final String MATH_NS = "http://www.w3.org/2005/xpath-functions/math";
    static final String MAP_NS = "http://www.w3.org/2005/xpath-functions/map";
    static final String ARRAY_NS = "http://www.w3.org/2005/xpath-functions/array";
    static final String XS_NS = "http://www.w3.org/2001/XMLSchema";

    // The settings ///////////////////////////////////////////////////////////////////////////

    /** An external variable (Xp3Variable): its value is the node when it is not null, else the
        value of the expression select, which sees no other variables and has no context item. */
    static final class Variable
    {
        String uri;     // null for no namespace.
        String local;
        String select;
        XmlNode node;
    }

    /** A decimal format of the static context (Xp3NamedDecimalFormat), local null for the unnamed one. */
    static final class NamedDecimalFormat
    {
        String uri;
        String local;
        DecimalFormat format = new DecimalFormat();
    }

    /** A resource (Xp3Resource): the URI uri is read from the local file. */
    static final class Resource
    {
        String uri;
        String file;
    }

    /** A collection (Xp3Collection), the uri is "" for the default collection. */
    static final class Collection
    {
        String uri;
        final List<Resource> items = new ArrayList<>();
    }

    /** What an expression is compiled and evaluated with (Xp3Settings). */
    static final class Settings
    {
        /** Prefix and uri pairs that may be used in addition to the predeclared ones. */
        String[][] namespaces = new String[0][];
        final List<Variable> variables = new ArrayList<>();
        final List<NamedDecimalFormat> decimalFormats = new ArrayList<>();
        final List<Resource> resources = new ArrayList<>();
        final List<Collection> collections = new ArrayList<>();
        /** The static base URI, an absolute URI, or null for none. */
        String baseUri;
        /** The default collation, an absolute collation URI (or an alias), null for the codepoint collation. */
        String defaultCollation;
        /** Pairs of a collation URI of the host and the collation URI that it means. */
        String[][] collationAliases = new String[0][];
        /** The default element/type namespace, null or "" for no namespace. */
        String defaultElementNamespace;
        /** Only the prefix xml is predeclared, as in a stylesheet. */
        boolean noPredeclared;
        /** The variables and functions of the host, null for none. */
        Names names;
    }

    /** A function of the host (Xp3HostFunction). */
    static final class HostFunction
    {
        /** The id that the host gets when it is called. */
        int id;
        /** The types of the parameters (compileType), null is item()*, for all of them or for one. */
        Expr[] paramTypes;
        /** The type of the result, null for item()*. */
        Expr resultType;
    }

    /** The variables and functions that the host adds to the static context (Xp3Names). */
    interface Names
    {
        /** The id of the variable, uri is null for no namespace, -1 when there is none. */
        int findVariable(String uri, String local);

        /** The function, or null. It is called for the functions that are not built in. */
        HostFunction findFunction(String uri, String local, int arity);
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
        int arity;            // XA_FUNCTION_REF
        String prefix;        // The prefix of the library of a call, for messages.
        // XA_INLINE: the parameter types (null for item()*), the slots of the frame, and the
        // variables of enclosing frames it uses, as expressions in the enclosing frame.
        List<SeqType> paramTypes;
        int numSlots;
        List<Ast> captures;
        List<VarName> captureNames;
        // For patterns: the expression was in parentheses, a step was written without its axis
        // and a kind test has a type name.
        boolean inParentheses, abbreviated, hasTypeName;

        Ast(int kind)
        {
            this.kind = kind;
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
    static final class Expr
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

    /** The building of a syntax tree and the evaluation (Xp3Ctx). */
    static final class Ctx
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
        // The values of the external variables of the settings.
        Seq[] externals;
        // The collation of the comparisons of strings, null for the codepoint collation.
        XPath31Collation collation;
        // The implicit timezone in minutes east of UTC, and the current dateTime.
        int implicitTz;
        final DateTime now = new DateTime();
        int numTrees;   // See numberTree.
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
        else if (it.t == ARRAY) throw notImplemented("arrays");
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
    static Expr compile(String expr, Settings settings)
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
    static Expr compileType(String type, Settings settings)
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
    static final class Focus
    {
        final Item item;
        final long pos, size;

        Focus(Item item, long pos, long size)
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
            if (c.collation != null) throw notImplemented("the comparison with a collation");
            return compareCodePoints(x.s, y.s);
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
        Seq s = new Seq();
        if (from > to) return s;
        // The difference is unsigned.
        if (Long.compareUnsigned(to - from, MAX_RANGE) >= 0) throw raise("XPDY0130", "the range " + from + " to " + to + " is too large");
        for (long i = from; ; i++)
        {
            s.it.add(integerItem(i));
            if (i == to) break;
        }
        return s;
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
    private static Seq applyPredicate(Ctx c, Seq s, Ast pred)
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
    private static Seq evalStep(Ctx c, Ast a, Focus f)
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

    // Sequence types ///////////////////////////////////////////////////////////////////////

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

    // xp3_item_matches
    static boolean itemMatches(Ctx c, SeqType st, Item it)
    {
        switch (st.kind)
        {
            case ST_ITEM: return true;
            case ST_ATOMIC: return isAtomic(it.t) && derivesFrom(it.t, st.atomic);
            case ST_NODE: return it.t == NODE && testMatches(st.test, it.n);
            case ST_FUNCTION:
                if (!isFunctionItem(it.t)) return false;
                break;
            case ST_MAP:
                if (it.t != MAP) return false;
                break;
            case ST_ARRAY:
                if (it.t != ARRAY) return false;
                break;
            default: return false;
        }
        if (st.any) return true;
        throw notImplemented("the test of a function type");
    }

    // xp3_seq_matches
    static boolean seqMatches(Ctx c, SeqType st, Seq s)
    {
        if (st.kind == ST_EMPTY) return s.n() == 0;
        if (!occurrenceAllows(st.occurrence, s.n())) return false;
        for (Item it : s.it) if (!itemMatches(c, st, it)) return false;
        return true;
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
                throw notImplemented("the function " + a.prefix + ":" + a.local + "#" + a.kids.size());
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
            case XA_FUNCTION_REF: throw notImplemented("a named function reference");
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
            case XA_HOST_VAR: return c.externals[a.slot];
            case XA_HOST_CALL: throw notImplemented("the functions of the host");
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
            case XA_INLINE: throw notImplemented("an inline function");
            case XA_DYNAMIC_CALL: throw notImplemented("a dynamic function call");
            case XA_LOOKUP: throw notImplemented("a lookup");
            case XA_MAP_CONSTRUCTOR: throw notImplemented("a map constructor");
            case XA_SQUARE_ARRAY:
            case XA_CURLY_ARRAY: throw notImplemented("an array constructor");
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
    private static void initClock(Ctx c)
    {
        long now = System.currentTimeMillis();
        int tz = java.util.TimeZone.getDefault().getOffset(now) / 60000;
        // Within the range of timezones.
        c.implicitTz = Math.abs(tz) <= 14 * 60 ? tz : 0;
        XPath31DateTime.fromTimeline(Math.floorDiv(now, 1000L), 0, true, c.implicitTz, c.now);
    }

    /** Evaluate the compiled expression with the context node, or without a context item when it is null. */
    // xp3_run
    private static Seq run(Ctx c, Expr e, XmlNode context)
    {
        c.st = e.st;
        c.collation = e.st.defaultCollation;
        c.depth = 0;
        c.vars = new Seq[e.numSlots];
        c.closure = null;
        try
        {
            return eval(c, e.ast, context != null ? new Focus(nodeItem(context), 1, 1) : new Focus(null, 0, 0));
        }
        catch (StackOverflowError s)
        {
            // The stack of the thread is smaller than what the limit needs.
            throw raise("XPDY0130", "the evaluation nests too deeply");
        }
    }

    // One evaluation of a text //////////////////////////////////////////////////////////////

    /** The external variables of the settings (Xp3Externals), the id of a variable is its index. */
    private static final class Externals implements Names
    {
        private final Settings settings;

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
            return run(c, compile(var.select, settings), null);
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
        Expr e = compileWithVariables(expr, settings);
        Ctx c = new Ctx();
        initClock(c);
        c.externals = new Seq[settings.variables.size()];
        for (int i = 0; i < c.externals.length; i++) c.externals[i] = externalEval(c, settings.variables.get(i), settings);
        return run(c, e, context);
    }
}
