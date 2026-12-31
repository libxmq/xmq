/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* XPath 3.1, see xml_xpath31.h. The expression is parsed by xp3_parse_expression into a
   parse tree (an XMQDoc whose element names are the productions of the grammar
   library/lang/xpath31.ixml), which is turned into a syntax tree of Xp3Ast nodes, then
   evaluated into a sequence of items. An error jumps out with longjmp.

   The syntax tree is in the memory of the compiled expression (Xp3Expr) and never changes
   after xp3_compile, so it can be evaluated many times. The evaluation context (Xp3Ctx)
   holds what several evaluations share. The memory of an evaluation is a stack of arenas:
   the arena of the context is at the bottom (level 0) and every evaluation (and scope of
   the host) adds one that is freed at its end, when the result has been copied to the arena
   below. Only xp3_enter, xp3_leave, the scopes and xp3_copy_seq know about this. */

#ifndef BUILDING_DIST_XMQ

#include"xml_xpath31.h"
#include"xml_xpath31_parser.h"
#include"xml_xpath31_decimal.h"
#include"xml_xpath31_case.h"
#include"xml_xpath31_normalize.h"
#include"xml_xpath31_collation.h"
#include"xml_xpath31_signatures.h"
#include"xml_xpath31_datetime.h"
#include"xml_xpath31_regex.h"
#include"xml_xpath31_json.h"
#include"xml_xpath31_serialize.h"
#include"xml_parser.h"
#include"json.h"
#include"xmq_internals.h"

#include<ctype.h>
#include<math.h>
#include<setjmp.h>
#include<stdarg.h>
#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#if (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
#include<sys/resource.h>
#endif
#include<time.h>

#endif

#ifdef XML_XPATH31_MODULE

// The arena ///////////////////////////////////////////////////////////////////////////

typedef struct Xp3Block
{
    struct Xp3Block *next;
    size_t used;
    size_t size;
} Xp3Block;

typedef struct Xp3Arena
{
    struct Xp3Arena *below; // The arena that the result is copied to, NULL for the lowest.
    int level;              // 0 for the lowest.
    Xp3Block *blocks;
    size_t next_size;       // The size of the next block, 0 for XP3_BLOCK_SIZE.
} Xp3Arena;

#define XP3_BLOCK_SIZE 65536
// The first block of a compiled expression, the next ones double up to XP3_BLOCK_SIZE.
#define XP3_EXPR_BLOCK_SIZE 2048
// The deepest nesting of the syntax tree and of the evaluation.
#define XP3_MAX_DEPTH 1000
// The largest arity of a function reference, eg concat#1000000.
#define XP3_MAX_ARITY 1000000
// The most items a range expression may create.
#define XP3_MAX_RANGE 10000000

/* The type of an item: a node or one of the built-in atomic types. An atomic value is annotated with its own type, eg an
   xs:int stays an xs:int, and held in the representation of its primitive type. */
typedef enum
{
    XP3_NODE,
    XP3_UNTYPED,
    XP3_STRING, XP3_NORMALIZED_STRING, XP3_TOKEN, XP3_LANGUAGE, XP3_NMTOKEN, XP3_NAME,
    XP3_NCNAME, XP3_ID, XP3_IDREF, XP3_ENTITY,
    XP3_ANYURI,
    XP3_BOOLEAN,
    XP3_DECIMAL, XP3_INTEGER, XP3_NON_POSITIVE_INTEGER, XP3_NEGATIVE_INTEGER, XP3_LONG,
    XP3_INT, XP3_SHORT, XP3_BYTE, XP3_NON_NEGATIVE_INTEGER, XP3_UNSIGNED_LONG,
    XP3_UNSIGNED_INT, XP3_UNSIGNED_SHORT, XP3_UNSIGNED_BYTE, XP3_POSITIVE_INTEGER,
    XP3_FLOAT,
    XP3_DOUBLE,
    XP3_QNAME,
    XP3_NOTATION,
    XP3_HEX_BINARY,
    XP3_BASE64_BINARY,
    XP3_DATETIME, XP3_DATETIME_STAMP, XP3_DATE, XP3_TIME, XP3_GYEARMONTH, XP3_GYEAR,
    XP3_GMONTHDAY, XP3_GDAY, XP3_GMONTH,
    XP3_DURATION, XP3_YEARMONTH_DURATION, XP3_DAYTIME_DURATION,
    // No value has these types, they are used in sequence types and casts.
    XP3_ANY_ATOMIC,
    XP3_NUMERIC,
    // The function items: functions, maps and arrays.
    XP3_FUNCTION,
    XP3_MAP,
    XP3_ARRAY,
    XP3_NUM_TYPES
} Xp3Type;

// The whitespace facet of a type.
#define XP3_WS_PRESERVE 0
#define XP3_WS_REPLACE 1
#define XP3_WS_COLLAPSE 2

typedef struct
{
    const char *name;   // The local name in the xs namespace.
    int parent;         // The type it is derived from, -1 for xs:anyAtomicType.
    int primitive;      // The primitive type, whose representation the values use.
    int ws;
    const char *min;    // The bounds of an integer type, NULL for none.
    const char *max;
} Xp3TypeInfo;

static const Xp3TypeInfo xp3_types[XP3_NUM_TYPES] =
{
    { "node()", -1, XP3_NODE, XP3_WS_PRESERVE, NULL, NULL },
    { "untypedAtomic", XP3_ANY_ATOMIC, XP3_UNTYPED, XP3_WS_PRESERVE, NULL, NULL },
    { "string", XP3_ANY_ATOMIC, XP3_STRING, XP3_WS_PRESERVE, NULL, NULL },
    { "normalizedString", XP3_STRING, XP3_STRING, XP3_WS_REPLACE, NULL, NULL },
    { "token", XP3_NORMALIZED_STRING, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "language", XP3_TOKEN, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "NMTOKEN", XP3_TOKEN, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "Name", XP3_TOKEN, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "NCName", XP3_NAME, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "ID", XP3_NCNAME, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "IDREF", XP3_NCNAME, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "ENTITY", XP3_NCNAME, XP3_STRING, XP3_WS_COLLAPSE, NULL, NULL },
    { "anyURI", XP3_ANY_ATOMIC, XP3_ANYURI, XP3_WS_COLLAPSE, NULL, NULL },
    { "boolean", XP3_ANY_ATOMIC, XP3_BOOLEAN, XP3_WS_COLLAPSE, NULL, NULL },
    { "decimal", XP3_ANY_ATOMIC, XP3_DECIMAL, XP3_WS_COLLAPSE, NULL, NULL },
    { "integer", XP3_DECIMAL, XP3_DECIMAL, XP3_WS_COLLAPSE, NULL, NULL },
    { "nonPositiveInteger", XP3_INTEGER, XP3_DECIMAL, XP3_WS_COLLAPSE, NULL, "0" },
    { "negativeInteger", XP3_NON_POSITIVE_INTEGER, XP3_DECIMAL, XP3_WS_COLLAPSE, NULL, "-1" },
    { "long", XP3_INTEGER, XP3_DECIMAL, XP3_WS_COLLAPSE, "-9223372036854775808", "9223372036854775807" },
    { "int", XP3_LONG, XP3_DECIMAL, XP3_WS_COLLAPSE, "-2147483648", "2147483647" },
    { "short", XP3_INT, XP3_DECIMAL, XP3_WS_COLLAPSE, "-32768", "32767" },
    { "byte", XP3_SHORT, XP3_DECIMAL, XP3_WS_COLLAPSE, "-128", "127" },
    { "nonNegativeInteger", XP3_INTEGER, XP3_DECIMAL, XP3_WS_COLLAPSE, "0", NULL },
    { "unsignedLong", XP3_NON_NEGATIVE_INTEGER, XP3_DECIMAL, XP3_WS_COLLAPSE, "0", "18446744073709551615" },
    { "unsignedInt", XP3_UNSIGNED_LONG, XP3_DECIMAL, XP3_WS_COLLAPSE, "0", "4294967295" },
    { "unsignedShort", XP3_UNSIGNED_INT, XP3_DECIMAL, XP3_WS_COLLAPSE, "0", "65535" },
    { "unsignedByte", XP3_UNSIGNED_SHORT, XP3_DECIMAL, XP3_WS_COLLAPSE, "0", "255" },
    { "positiveInteger", XP3_NON_NEGATIVE_INTEGER, XP3_DECIMAL, XP3_WS_COLLAPSE, "1", NULL },
    { "float", XP3_ANY_ATOMIC, XP3_FLOAT, XP3_WS_COLLAPSE, NULL, NULL },
    { "double", XP3_ANY_ATOMIC, XP3_DOUBLE, XP3_WS_COLLAPSE, NULL, NULL },
    { "QName", XP3_ANY_ATOMIC, XP3_QNAME, XP3_WS_COLLAPSE, NULL, NULL },
    { "NOTATION", XP3_ANY_ATOMIC, XP3_NOTATION, XP3_WS_COLLAPSE, NULL, NULL },
    { "hexBinary", XP3_ANY_ATOMIC, XP3_HEX_BINARY, XP3_WS_COLLAPSE, NULL, NULL },
    { "base64Binary", XP3_ANY_ATOMIC, XP3_BASE64_BINARY, XP3_WS_COLLAPSE, NULL, NULL },
    { "dateTime", XP3_ANY_ATOMIC, XP3_DATETIME, XP3_WS_COLLAPSE, NULL, NULL },
    { "dateTimeStamp", XP3_DATETIME, XP3_DATETIME, XP3_WS_COLLAPSE, NULL, NULL },
    { "date", XP3_ANY_ATOMIC, XP3_DATE, XP3_WS_COLLAPSE, NULL, NULL },
    { "time", XP3_ANY_ATOMIC, XP3_TIME, XP3_WS_COLLAPSE, NULL, NULL },
    { "gYearMonth", XP3_ANY_ATOMIC, XP3_GYEARMONTH, XP3_WS_COLLAPSE, NULL, NULL },
    { "gYear", XP3_ANY_ATOMIC, XP3_GYEAR, XP3_WS_COLLAPSE, NULL, NULL },
    { "gMonthDay", XP3_ANY_ATOMIC, XP3_GMONTHDAY, XP3_WS_COLLAPSE, NULL, NULL },
    { "gDay", XP3_ANY_ATOMIC, XP3_GDAY, XP3_WS_COLLAPSE, NULL, NULL },
    { "gMonth", XP3_ANY_ATOMIC, XP3_GMONTH, XP3_WS_COLLAPSE, NULL, NULL },
    { "duration", XP3_ANY_ATOMIC, XP3_DURATION, XP3_WS_COLLAPSE, NULL, NULL },
    { "yearMonthDuration", XP3_DURATION, XP3_DURATION, XP3_WS_COLLAPSE, NULL, NULL },
    { "dayTimeDuration", XP3_DURATION, XP3_DURATION, XP3_WS_COLLAPSE, NULL, NULL },
    { "anyAtomicType", -1, XP3_ANY_ATOMIC, XP3_WS_PRESERVE, NULL, NULL },
    { "numeric", XP3_ANY_ATOMIC, XP3_NUMERIC, XP3_WS_COLLAPSE, NULL, NULL },
    { "function(*)", -1, XP3_FUNCTION, XP3_WS_PRESERVE, NULL, NULL },
    { "map(*)", -1, XP3_MAP, XP3_WS_PRESERVE, NULL, NULL },
    { "array(*)", -1, XP3_ARRAY, XP3_WS_PRESERVE, NULL, NULL },
};

typedef struct
{
    const char *uri;     // NULL for no namespace.
    const char *prefix;  // NULL for no prefix.
    const char *local;
} Xp3QName;

typedef struct
{
    const unsigned char *bytes;
    size_t len;
} Xp3Binary;

typedef struct
{
    int t; // Xp3Type
    union
    {
        XMQNode *n;
        const char *s;   // The string types, xs:untypedAtomic and xs:anyURI.
        Xp3Dec dec;      // xs:decimal and the integer types.
        double d;        // xs:double, and xs:float rounded to float.
        bool b;
        Xp3QName q;      // xs:QName and xs:NOTATION.
        Xp3Binary bin;   // xs:hexBinary and xs:base64Binary.
        Xp3DateTime dt;  // The date and time types, see xml_xpath31_datetime.h.
        Xp3Duration du;  // The duration types.
        struct Xp3Fn *fn;       // A function.
        struct Xp3Map *map;
        struct Xp3Array *arr;
    } v;
} Xp3Item;

typedef struct
{
    Xp3Item *it;
    size_t n;
    size_t cap;
} Xp3Seq;

/* A map is never changed once it is built: map:put makes a new map that shares most of its
   memory with the old one. The entries are in a trie over the hashes of their keys, with
   XP3_MAP_BITS bits of the hash for every level. The path to a changed entry is copied,
   the other nodes are shared.

   The order of the entries is that of their numbers. They are listed in order (xp3_map_entries)
   the first time that somebody needs it, and the list is kept in the map.

   A map, an array and a function know the level of their arena and their copy in a lower
   one, if any, so that xp3_copy_seq shares what is already low enough and copies an object
   that is used twice once. The nodes and entries of a map do too, so that a map with a
   change is copied without the parts that did not change. */
#define XP3_MAP_BITS 4
// The keys of the nodes at this level have the same hash, their entries are just a list.
#define XP3_MAP_LEVELS (64 / XP3_MAP_BITS)

typedef struct Xp3MapEntry
{
    Xp3Item key;
    Xp3Seq value;
    uint64_t hash;
    uint64_t number;
    int level;
    struct Xp3MapEntry *copy;
} Xp3MapEntry;

// A child of a node: another node or an entry.
typedef struct
{
    struct Xp3MapNode *node;
    Xp3MapEntry *entry;
} Xp3MapSlot;

typedef struct Xp3MapNode
{
    int level;
    uint32_t used;  // A bit for every value of the hash bits that has a slot, the slots are in this order.
    uint32_t num;   // The number of slots.
    const struct Xp3Map *owner; // The map that is building the node and can change it.
    struct Xp3MapNode *copy;
    Xp3MapSlot *slots;
} Xp3MapNode;

#define XP3_MIXED (-1)

typedef struct Xp3Map
{
    Xp3MapNode *root;     // NULL for the empty map.
    size_t n;
    uint64_t next_number; // The number of the next new entry.
    Xp3MapEntry **order;  // The entries in order, NULL until it is needed.
    // What is true for all entries, so that a test of the type does not have to look at them:
    // the type of the keys and of the items in the values, XP3_MIXED when there are several,
    // and the limits of the number of items in a value. They are not updated when an entry is
    // removed or replaced, so a map can be of a type also when they say that it is not.
    int key_type, value_type;
    size_t min_items, max_items;
    int level;
    struct Xp3Map *copy;
} Xp3Map;

typedef struct Xp3Array
{
    Xp3Seq *m;
    size_t n;
    int level;
    struct Xp3Array *copy;
} Xp3Array;

typedef enum
{
    XA_SEQUENCE,  // The comma, kids are concatenated, no kids is ().
    XA_INTEGER,
    XA_DECIMAL,
    XA_DOUBLE,
    XA_STRING,
    XA_CONTEXT,   // .
    XA_OR,
    XA_AND,
    XA_GENERAL_COMP,
    XA_VALUE_COMP,
    XA_NODE_COMP,
    XA_CONCAT,    // ||
    XA_RANGE,     // to
    XA_ARITH,
    XA_UNARY,
    XA_UNION,
    XA_INTERSECT,
    XA_EXCEPT,
    XA_MAP,       // !
    XA_ROOT,      // /
    XA_PATH,      // E1/E2
    XA_STEP,
    XA_FILTER,    // E[p]...
    XA_CALL,
    XA_CAST,      // cast as, and the constructor functions.
    XA_CASTABLE,
    XA_INSTANCE_OF,
    XA_TREAT,
    XA_VAR,       // $name, the value in the slot of the variable.
    XA_HOST_VAR,  // $name of a variable of the host, slot is its id.
    XA_HOST_CALL, // A call of the function host of the host.
    XA_FOR,       // for, kids are the bound sequence and the return expression.
    XA_LET,
    XA_SOME,
    XA_EVERY,
    XA_IF,        // kids are the condition, then and else.
    XA_VALUE,     // A value computed already, the argument of a dynamic call of a built-in function.
    XA_FUNCTION_REF, // f#n, call is the call (or the cast) to copy when it is called.
    XA_INLINE,    // function ($p) { body }, kids[0] is the body.
    XA_DYNAMIC_CALL, // kids[0] is the function, the others the arguments.
    XA_PLACEHOLDER,  // The argument ? of a partial application.
    XA_LOOKUP,    // E?K, kids[0] is E or NULL for the unary ?K, kids[1] K unless a wildcard.
    XA_MAP_CONSTRUCTOR, // map { k: v }, the kids are the keys and values.
    XA_SQUARE_ARRAY,    // [ a, b ], a member per kid.
    XA_CURLY_ARRAY,     // array { E }, a member per item.
    XA_NOT_IMPLEMENTED,
} Xp3AstKind;

typedef enum
{
    XP3_OP_ADD, XP3_OP_SUB, XP3_OP_MUL, XP3_OP_DIV, XP3_OP_IDIV, XP3_OP_MOD,
    XP3_OP_EQ, XP3_OP_NE, XP3_OP_LT, XP3_OP_LE, XP3_OP_GT, XP3_OP_GE,
    XP3_OP_IS, XP3_OP_PRECEDES, XP3_OP_FOLLOWS,
} Xp3Op;

typedef enum
{
    XP3_AXIS_CHILD, XP3_AXIS_DESCENDANT, XP3_AXIS_ATTRIBUTE, XP3_AXIS_SELF,
    XP3_AXIS_DESCENDANT_OR_SELF, XP3_AXIS_FOLLOWING_SIBLING, XP3_AXIS_FOLLOWING,
    XP3_AXIS_PARENT, XP3_AXIS_ANCESTOR, XP3_AXIS_PRECEDING_SIBLING, XP3_AXIS_PRECEDING,
    XP3_AXIS_ANCESTOR_OR_SELF,
} Xp3Axis;

typedef enum
{
    XP3_TEST_NAME,      // uri and local, either may be NULL for a wildcard.
    XP3_TEST_NODE,
    XP3_TEST_TEXT,
    XP3_TEST_COMMENT,
    XP3_TEST_PI,        // local is the target or NULL.
    XP3_TEST_ELEMENT,   // element(name) or element(*), with the name in uri and local.
    XP3_TEST_ATTRIBUTE,
    XP3_TEST_DOCUMENT,
    XP3_TEST_NAMESPACE_NODE,
} Xp3Test;

typedef enum
{
    XP3_FN_NONE = -1, // A function of F&O 3.1 that is not implemented yet.
    XP3_FN_COUNT, XP3_FN_STRING, XP3_FN_STRING_LENGTH, XP3_FN_NUMBER, XP3_FN_BOOLEAN,
    XP3_FN_NOT, XP3_FN_TRUE, XP3_FN_FALSE, XP3_FN_POSITION, XP3_FN_LAST,
    XP3_FN_EMPTY, XP3_FN_EXISTS, XP3_FN_HEAD, XP3_FN_TAIL, XP3_FN_INSERT_BEFORE, XP3_FN_REMOVE,
    XP3_FN_REVERSE, XP3_FN_SUBSEQUENCE, XP3_FN_UNORDERED, XP3_FN_INDEX_OF, XP3_FN_DISTINCT_VALUES,
    XP3_FN_ZERO_OR_ONE, XP3_FN_ONE_OR_MORE, XP3_FN_EXACTLY_ONE, XP3_FN_DATA, XP3_FN_ERROR,
    XP3_FN_DEEP_EQUAL,
    // Strings, xp3_eval_string_function.
    XP3_FN_CODEPOINTS_TO_STRING, XP3_FN_STRING_TO_CODEPOINTS, XP3_FN_COMPARE, XP3_FN_CODEPOINT_EQUAL,
    XP3_FN_CONCAT, XP3_FN_STRING_JOIN, XP3_FN_SUBSTRING, XP3_FN_NORMALIZE_SPACE, XP3_FN_NORMALIZE_UNICODE, XP3_FN_UPPER_CASE,
    XP3_FN_LOWER_CASE, XP3_FN_TRANSLATE, XP3_FN_CONTAINS, XP3_FN_STARTS_WITH, XP3_FN_ENDS_WITH,
    XP3_FN_SUBSTRING_BEFORE, XP3_FN_SUBSTRING_AFTER, XP3_FN_CONTAINS_TOKEN, XP3_FN_ENCODE_FOR_URI,
    XP3_FN_IRI_TO_URI, XP3_FN_ESCAPE_HTML_URI, XP3_FN_COLLATION_KEY, XP3_FN_DEFAULT_COLLATION,
    // Numbers and aggregates, xp3_eval_numeric_function.
    XP3_FN_ABS, XP3_FN_CEILING, XP3_FN_FLOOR, XP3_FN_ROUND, XP3_FN_ROUND_HALF_TO_EVEN,
    XP3_FN_SUM, XP3_FN_AVG, XP3_FN_MIN, XP3_FN_MAX,
    XP3_FN_MATH_PI, XP3_FN_MATH_EXP, XP3_FN_MATH_EXP10, XP3_FN_MATH_LOG, XP3_FN_MATH_LOG10,
    XP3_FN_MATH_POW, XP3_FN_MATH_SQRT, XP3_FN_MATH_SIN, XP3_FN_MATH_COS, XP3_FN_MATH_TAN,
    XP3_FN_MATH_ASIN, XP3_FN_MATH_ACOS, XP3_FN_MATH_ATAN, XP3_FN_MATH_ATAN2,
    // QNames and nodes, xp3_eval_node_function.
    XP3_FN_QNAME, XP3_FN_RESOLVE_QNAME, XP3_FN_PREFIX_FROM_QNAME, XP3_FN_LOCAL_NAME_FROM_QNAME,
    XP3_FN_NAMESPACE_URI_FROM_QNAME, XP3_FN_NAMESPACE_URI_FOR_PREFIX, XP3_FN_IN_SCOPE_PREFIXES,
    XP3_FN_NAME, XP3_FN_LOCAL_NAME, XP3_FN_NAMESPACE_URI, XP3_FN_NODE_NAME, XP3_FN_NILLED,
    XP3_FN_ROOT, XP3_FN_HAS_CHILDREN, XP3_FN_INNERMOST, XP3_FN_OUTERMOST, XP3_FN_PATH, XP3_FN_LANG,
    XP3_FN_GENERATE_ID, XP3_FN_ID, XP3_FN_IDREF, XP3_FN_ELEMENT_WITH_ID, XP3_FN_TRACE,
    // Dates, times and durations, xp3_eval_date_function.
    XP3_FN_DATETIME, XP3_FN_YEARS_FROM_DURATION, XP3_FN_MONTHS_FROM_DURATION, XP3_FN_DAYS_FROM_DURATION,
    XP3_FN_HOURS_FROM_DURATION, XP3_FN_MINUTES_FROM_DURATION, XP3_FN_SECONDS_FROM_DURATION,
    XP3_FN_YEAR_FROM_DATETIME, XP3_FN_MONTH_FROM_DATETIME, XP3_FN_DAY_FROM_DATETIME,
    XP3_FN_HOURS_FROM_DATETIME, XP3_FN_MINUTES_FROM_DATETIME, XP3_FN_SECONDS_FROM_DATETIME,
    XP3_FN_TIMEZONE_FROM_DATETIME, XP3_FN_YEAR_FROM_DATE, XP3_FN_MONTH_FROM_DATE, XP3_FN_DAY_FROM_DATE,
    XP3_FN_TIMEZONE_FROM_DATE, XP3_FN_HOURS_FROM_TIME, XP3_FN_MINUTES_FROM_TIME, XP3_FN_SECONDS_FROM_TIME,
    XP3_FN_TIMEZONE_FROM_TIME, XP3_FN_ADJUST_DATETIME_TO_TIMEZONE, XP3_FN_ADJUST_DATE_TO_TIMEZONE,
    XP3_FN_ADJUST_TIME_TO_TIMEZONE, XP3_FN_CURRENT_DATETIME, XP3_FN_CURRENT_DATE, XP3_FN_CURRENT_TIME,
    XP3_FN_IMPLICIT_TIMEZONE, XP3_FN_PARSE_IETF_DATE,
    // Higher order functions, maps and arrays, xp3_eval_hof_function.
    XP3_FN_FOR_EACH, XP3_FN_FILTER, XP3_FN_FOLD_LEFT, XP3_FN_FOLD_RIGHT, XP3_FN_FOR_EACH_PAIR, XP3_FN_SORT,
    XP3_FN_APPLY, XP3_FN_FUNCTION_LOOKUP, XP3_FN_FUNCTION_NAME, XP3_FN_FUNCTION_ARITY,
    XP3_FN_MAP_MERGE, XP3_FN_MAP_SIZE, XP3_FN_MAP_KEYS, XP3_FN_MAP_CONTAINS, XP3_FN_MAP_GET, XP3_FN_MAP_FIND,
    XP3_FN_MAP_PUT, XP3_FN_MAP_ENTRY, XP3_FN_MAP_REMOVE, XP3_FN_MAP_FOR_EACH,
    XP3_FN_ARRAY_SIZE, XP3_FN_ARRAY_GET, XP3_FN_ARRAY_PUT, XP3_FN_ARRAY_APPEND, XP3_FN_ARRAY_SUBARRAY,
    XP3_FN_ARRAY_REMOVE, XP3_FN_ARRAY_INSERT_BEFORE, XP3_FN_ARRAY_HEAD, XP3_FN_ARRAY_TAIL, XP3_FN_ARRAY_REVERSE,
    XP3_FN_ARRAY_JOIN, XP3_FN_ARRAY_FOR_EACH, XP3_FN_ARRAY_FILTER, XP3_FN_ARRAY_FOLD_LEFT,
    XP3_FN_ARRAY_FOLD_RIGHT, XP3_FN_ARRAY_FOR_EACH_PAIR, XP3_FN_ARRAY_SORT, XP3_FN_ARRAY_FLATTEN,
    // Regular expressions, xp3_eval_regex_function.
    XP3_FN_MATCHES, XP3_FN_REPLACE, XP3_FN_TOKENIZE, XP3_FN_ANALYZE_STRING,
    // Formatting, xp3_eval_format_function.
    XP3_FN_FORMAT_INTEGER, XP3_FN_FORMAT_NUMBER, XP3_FN_FORMAT_DATE, XP3_FN_FORMAT_TIME, XP3_FN_FORMAT_DATETIME,
    // Json and serialization, xp3_eval_json_function.
    XP3_FN_PARSE_JSON, XP3_FN_JSON_DOC, XP3_FN_JSON_TO_XML, XP3_FN_XML_TO_JSON, XP3_FN_SERIALIZE,
    // Documents and the environment, xp3_eval_doc_function.
    XP3_FN_DOC, XP3_FN_DOC_AVAILABLE, XP3_FN_DOCUMENT_URI, XP3_FN_BASE_URI, XP3_FN_STATIC_BASE_URI,
    XP3_FN_RESOLVE_URI, XP3_FN_PARSE_XML, XP3_FN_PARSE_XML_FRAGMENT, XP3_FN_UNPARSED_TEXT,
    XP3_FN_UNPARSED_TEXT_LINES, XP3_FN_UNPARSED_TEXT_AVAILABLE, XP3_FN_TRANSFORM, XP3_FN_COLLECTION, XP3_FN_URI_COLLECTION,
    XP3_FN_ENVIRONMENT_VARIABLE, XP3_FN_AVAILABLE_ENVIRONMENT_VARIABLES, XP3_FN_DEFAULT_LANGUAGE,
    XP3_FN_RANDOM_NUMBER_GENERATOR,
} Xp3Function;

// The kinds of item types of a sequence type.
typedef enum
{
    XP3_ST_ITEM,      // item()
    XP3_ST_ATOMIC,    // An atomic type, or xs:anyAtomicType or xs:numeric.
    XP3_ST_NODE,      // A kind test, held in a step.
    XP3_ST_EMPTY,     // empty-sequence()
    XP3_ST_FUNCTION,  // function(*) or function(...) as T
    XP3_ST_MAP,       // map(*) or map(K, V)
    XP3_ST_ARRAY,     // array(*) or array(T)
} Xp3SeqTypeKind;

typedef struct Xp3SeqType
{
    int kind;              // Xp3SeqTypeKind
    int atomic;            // Xp3Type of XP3_ST_ATOMIC, the key type of a typed map test.
    struct Xp3Ast *test;   // The step of XP3_ST_NODE, on the self axis.
    char occurrence;       // 0 for exactly one, or ? * +.
    // Function, map and array tests: any is function(*), map(*) or array(*). A typed
    // function test has params and the result type ret, a typed map test the value type
    // ret, a typed array test the member type ret.
    bool any;
    struct Xp3SeqType **params;
    size_t num_params;
    struct Xp3SeqType *ret;
} Xp3SeqType;

typedef struct Xp3Ast
{
    int kind; // Xp3AstKind
    int op;   // Xp3Op, the axis of a step or the function of a call.
    struct Xp3Ast **kids;
    size_t num_kids, cap_kids;
    const char *str;      // A string literal, the source of a number, what is not implemented.
    Xp3Dec dec;           // An integer or decimal literal.
    double d;
    int test;             // Xp3Test
    bool wildcard_uri;    // *:local
    bool wildcard_local;  // prefix:* or Q{uri}*
    bool dynamic;         // A call of a function item.
    const char *uri;      // The namespace of a name test, NULL for no namespace.
    const char *local;
    bool never;           // A kind test with a type name that no node of an untyped tree has.
    struct Xp3Ast *element_test; // The element test of document-node(element(...)).
    int type;             // The Xp3Type of a cast.
    bool optional;        // A cast that accepts the empty sequence.
    bool list;            // A cast to the list type local, type is its item type.
    Xp3SeqType *seqtype;  // The sequence type of instance of and treat as.
    size_t slot;          // The variable of XA_VAR, XA_FOR, XA_LET, XA_SOME and XA_EVERY.
    bool captured;        // XA_VAR: slot is in the closure of the inline function.
    Xp3Seq value;         // XA_VALUE
    struct Xp3Ast *call;  // XA_FUNCTION_REF: the call or cast to copy.
    const Xp3HostFunction *host; // XA_HOST_CALL
    size_t arity;         // XA_FUNCTION_REF
    const char *prefix;   // XA_FUNCTION_REF: the prefix of the library, for messages.
    // XA_INLINE: the parameter types (NULL for item()*), the slots of the frame, and the
    // variables of enclosing frames it uses, as expressions in the enclosing frame.
    Xp3SeqType **param_types;
    size_t num_params;
    size_t num_slots;
    struct Xp3Ast **captures;
    size_t num_captures;
    const char **capture_uris, **capture_locals;
    // For patterns: the expression was in parentheses, a step was written without its axis,
    // a kind test has a type name, and no predicate depends on the position.
    bool in_parentheses, abbreviated, has_type_name, any_position;
} Xp3Ast;

// A variable in scope while the expression is built.
typedef struct
{
    const char *uri; // NULL for no namespace.
    const char *local;
} Xp3VarName;

typedef struct
{
    Xp3Item item;
    bool has_item;
    size_t pos;
    size_t size;
} Xp3Focus;

typedef enum
{
    XP3_FI_BUILTIN,      // A function of F&O, def is a call to copy with the arguments.
    XP3_FI_CONSTRUCTOR,  // xs:T#1, def is the cast.
    XP3_FI_HOST,         // A function of the host, def is the XA_HOST_CALL to copy.
    XP3_FI_INLINE,       // def is the XA_INLINE, with its closure.
    XP3_FI_PARTIAL,      // A partial application of base.
    XP3_FI_RANDOM,       // next (arity 0) or permute (arity 1) of fn:random-number-generator.
} Xp3FnKind;

typedef struct Xp3Fn
{
    int kind;            // Xp3FnKind
    size_t arity;
    const char *uri, *prefix, *local; // The name, local is NULL for an anonymous function.
    struct Xp3Ast *def;
    Xp3Focus focus;      // XP3_FI_BUILTIN: the focus where the reference was made.
    const struct Xp3Static *st; // The static context of the expression that made it.
    Xp3Seq *closure;     // XP3_FI_INLINE: the values of the captured variables.
    Xp3Item base;        // XP3_FI_PARTIAL: the function, the arguments with bound[i] given.
    Xp3Seq *args;
    bool *bound;
    size_t num_args;
    uint64_t random_state; // XP3_FI_RANDOM: the state of the generator.
    /** The host where it was made: its calls of host functions go there, also when another
        context calls it, eg a function from the result of fn:transform. */
    const struct Xp3Host *host;
    int level;
    struct Xp3Fn *copy;
} Xp3Fn;

typedef struct Xp3CompiledRegex
{
    const char *pattern, *flags;
    Xp3Regex *re;
} Xp3CompiledRegex;

// A function body while it is built: its variables start at base in the scope.
typedef struct
{
    size_t base;
    struct Xp3Ast *fn;
} Xp3BuildFrame;

/* The static context of an expression, taken from the Xp3Settings it is compiled with. The
   functions that depend on it use the one of the expression they are written in, also when
   a function item is called by another expression. */
typedef struct Xp3Static
{
    const XmlXPathNamespace *namespaces;
    size_t num_namespaces;
    const Xp3NamedDecimalFormat *decimal_formats;
    size_t num_decimal_formats;
    // The static base URI, NULL for none.
    const char *base_uri;
    // The default collation (NULL for the codepoint collation), its URI and the aliases.
    const Xp3Collation *default_collation;
    const char *default_collation_uri;
    const Xp3CollationAlias *collation_aliases;
    size_t num_collation_aliases;
    // The default element/type namespace, NULL for no namespace.
    const char *default_element_namespace;
    // Only xml is predeclared.
    bool no_predeclared;
    // The variables and functions of the host, NULL for none.
    const Xp3Names *names;
} Xp3Static;

/* A compiled expression, or a compiled sequence type (then type is set or, for item()*,
   NULL and there is no ast). */
struct Xp3Expr
{
    Xp3Static st;
    Xp3Arena arena;
    Xp3Ast *ast;
    size_t num_slots; // The variables of the expression itself.
    Xp3SeqType *type;
};

/* A value that the host holds. */
struct Xp3Value
{
    Xp3Seq s;
    int level;
};

/* The building of a syntax tree and the evaluation. The host keeps it for as long as the
   values live, eg a whole transform. xp3_enter sets the fields of one evaluation. */
struct Xp3Ctx
{
    // One evaluation ////////////////////////////////////////////////////////////////////

    jmp_buf *on_error;
    Xp3Error *error;
    Xp3Arena *arena;    // The arena that xp3_alloc uses.
    const Xp3Static *st;
    // The collation of the string comparisons of xp3_compare_atomic, NULL for the codepoint
    // collation. A function with a collation argument sets it around its comparisons only,
    // never while it evaluates an expression.
    const Xp3Collation *collation;
    // The nesting, which continues when the host evaluates an expression in a callback.
    size_t depth;
    Xp3Seq *vars;       // The values of the slots while evaluating.
    Xp3Seq *closure;    // The captured variables of the inline function being evaluated.
    XMQNode *context_doc; // The document of the context node, fn:doc of its URI returns it.

    // Building //////////////////////////////////////////////////////////////////////////

    // The variables in scope while building, the slot of a variable is its index. The
    // scopes nest like a stack, so a slot is free again when its scope ends.
    Xp3VarName *scope;
    size_t num_scope, cap_scope;
    size_t num_slots;   // The most variables in scope at the same time.
    // The inline functions being built, innermost last.
    Xp3BuildFrame *frames;
    size_t num_frames, cap_frames;

    // Shared by all evaluations ////////////////////////////////////////////////////////

    Xp3Arena lasting;   // The arena at level 0.
    Xp3Block *spare;    // A block for the arena of the next evaluation.
    const Xp3Host *host;
    // What xp3_ctx_on_free asked to be done when the context is freed, the last one first.
    struct Xp3OnFree *on_free;
    // The regular expressions compiled so far.
    struct Xp3CompiledRegex *regexes;
    size_t num_regexes, cap_regexes;
    // The nodes made by the evaluation (fn:analyze-string): a document that owns them and
    // the parentless roots.
    XmlDom *constructed;
    XMQNode **roots;
    size_t num_roots, cap_roots;
    // The implicit timezone in minutes east of UTC, and the current dateTime.
    int implicit_tz;
    Xp3DateTime now;
    // The sequence types of the signatures of the built-in functions, parsed when they
    // are needed.
    const char **sig_texts;
    struct Xp3SeqType **sig_types;
    size_t num_sig_types, cap_sig_types;
    // The resources of json-doc, the documents that the evaluations read or made and the
    // parsed JSON texts, which are freed at the end of the evaluation that parsed them.
    const Xp3Resource *resources;
    // fn:transform of the settings.
    const Xp3Value *(*transform)(void *data, Xp3Ctx *c, const Xp3Value *options, const char *base_uri, Xp3Error *error);
    void *transform_data;
    size_t num_resources;
    XMQPermissions *permissions;
    XmlDom **docs;
    size_t num_docs, cap_docs;
    size_t num_trees;        // See xp3_number_tree.
    const char *stack;       // See xp3_ctx_limit_stack, NULL when it was not called.
    size_t max_stack;
    Xp3Error host_error;
    bool dynamic_call;       // See xp3_ctx_dynamic_call.
    struct Xp3JsonDoc **json_docs;
    size_t num_json_docs, cap_json_docs;
    // The documents and collections of the settings, the documents read by fn:doc and
    // fn:collection (owned by docs) and the seed of the random numbers.
    const Xp3Document *documents;
    size_t num_documents;
    const Xp3Collection *collections;
    size_t num_collections;
    Xp3Document *loaded;
    size_t num_loaded, cap_loaded;
    // The documents of fn:parse-xml, which have no document URI, with their base URI.
    Xp3Document *parsed;
    size_t num_parsed, cap_parsed;
    uint64_t random_seed;
    bool has_random_seed;
};

static const XmlXPathNamespace xp3_predeclared[] =
{
    { "xml", "http://www.w3.org/XML/1998/namespace" },
    { "xs", "http://www.w3.org/2001/XMLSchema" },
    { "fn", "http://www.w3.org/2005/xpath-functions" },
    { "math", "http://www.w3.org/2005/xpath-functions/math" },
    { "map", "http://www.w3.org/2005/xpath-functions/map" },
    { "array", "http://www.w3.org/2005/xpath-functions/array" },
    { "err", "http://www.w3.org/2005/xqt-errors" },
};

#define XP3_FN_NS "http://www.w3.org/2005/xpath-functions"
#define XP3_ERR_NS "http://www.w3.org/2005/xqt-errors"
#define XP3_MATH_NS "http://www.w3.org/2005/xpath-functions/math"
#define XP3_CODEPOINT_COLLATION "http://www.w3.org/2005/xpath-functions/collation/codepoint"
#define XP3_XS_NS "http://www.w3.org/2001/XMLSchema"

static void xp3_raise(Xp3Ctx *c, const char *code, const char *fmt, ...)
#ifdef __GNUC__
    __attribute__((format(printf, 3, 4)))
#endif
    ;

/** Copy a message into a buffer of size bytes. The formats cut names and values at a byte (%.60s), so
    a character that is not complete is dropped, and the message is cut before a character. */
static void xp3_copy_message(char *to, size_t size, const char *from)
{
    size_t n = 0;
    while (*from)
    {
        unsigned char ch = (unsigned char)*from;
        size_t len = ch < 0xc0 ? 1 : (ch < 0xe0 ? 2 : (ch < 0xf0 ? 3 : 4));
        size_t have = 1;
        while (have < len && ((unsigned char)from[have] & 0xc0) == 0x80) have++;
        if (have == len)
        {
            if (n + len >= size) break;
            memcpy(to + n, from, len);
            n += len;
        }
        from += have;
    }
    to[n] = 0;
}

static void xp3_raise(Xp3Ctx *c, const char *code, const char *fmt, ...)
{
    snprintf(c->error->code, sizeof(c->error->code), "%s", code);
    char message[2 * sizeof(c->error->message)];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);
    xp3_copy_message(c->error->message, sizeof(c->error->message), message);
    c->error->info = NULL;
    longjmp(*c->on_error, 1);
}

/** Raise the error e of the host or of another evaluation. */
static void xp3_raise_again(Xp3Ctx *c, const Xp3Error *e)
{
    *c->error = *e;
    longjmp(*c->on_error, 1);
}

static void xp3_not_implemented(Xp3Ctx *c, const char *what)
{
    c->error->code[0] = 0;
    c->error->not_implemented = true;
    snprintf(c->error->message, sizeof(c->error->message), "%s", what);
    longjmp(*c->on_error, 1);
}

/** Zeroed memory of the arena, NULL when there is no memory. */
static void *xp3_arena_alloc(Xp3Arena *a, size_t size)
{
    size = (size + 15) & ~(size_t)15;
    Xp3Block *b = a->blocks;
    if (!b || b->used + size > b->size)
    {
        size_t bs = a->next_size ? a->next_size : XP3_BLOCK_SIZE;
        if (bs < XP3_BLOCK_SIZE) a->next_size = 2 * bs;
        if (bs < size) bs = size;
        b = (Xp3Block*)malloc(sizeof(Xp3Block) + 16 + bs);
        if (!b) return NULL;
        b->next = a->blocks;
        b->used = 0;
        b->size = bs;
        a->blocks = b;
    }
    // The data starts 16 bytes after the header, aligned.
    char *data = (char*)b + ((sizeof(Xp3Block) + 15) & ~(size_t)15);
    void *p = data + b->used;
    b->used += size;
    memset(p, 0, size);
    return p;
}

static void *xp3_alloc_in(Xp3Ctx *c, Xp3Arena *a, size_t size)
{
    void *p = xp3_arena_alloc(a, size);
    if (!p) xp3_raise(c, "XPDY0130", "out of memory");
    return p;
}

static void *xp3_alloc(Xp3Ctx *c, size_t size)
{
    return xp3_alloc_in(c, c->arena, size);
}

static void xp3_free_blocks(Xp3Block *b)
{
    while (b)
    {
        Xp3Block *n = b->next;
        free(b);
        b = n;
    }
}

static const char *xp3_strdup_in(Xp3Ctx *c, Xp3Arena *a, const char *s)
{
    size_t n = strlen(s) + 1;
    return (const char*)memcpy(xp3_alloc_in(c, a, n), s, n);
}

static const char *xp3_strndup(Xp3Ctx *c, const char *s, size_t n)
{
    char *r = (char*)xp3_alloc(c, n + 1);
    memcpy(r, s, n);
    r[n] = 0;
    return r;
}

static const char *xp3_strdup(Xp3Ctx *c, const char *s)
{
    return xp3_strndup(c, s, strlen(s));
}

// Sequences ////////////////////////////////////////////////////////////////////////////

static void xp3_seq_push(Xp3Ctx *c, Xp3Seq *s, Xp3Item it)
{
    if (s->n == s->cap)
    {
        size_t cap = s->cap ? s->cap * 2 : 4;
        Xp3Item *a = (Xp3Item*)xp3_alloc(c, cap * sizeof(Xp3Item));
        if (s->n) memcpy(a, s->it, s->n * sizeof(Xp3Item));
        s->it = a;
        s->cap = cap;
    }
    s->it[s->n++] = it;
}

XP3_OUTLINE static void xp3_append(Xp3Ctx *c, Xp3Seq *s, Xp3Seq *t)
{
    for (size_t i = 0; i < t->n; i++) xp3_seq_push(c, s, t->it[i]);
}

static Xp3Seq xp3_empty(void)
{
    Xp3Seq s;
    s.it = NULL;
    s.n = 0;
    s.cap = 0;
    return s;
}

static Xp3Item xp3_node_item(XMQNode *n)
{
    Xp3Item it;
    it.t = XP3_NODE;
    it.v.n = n;
    return it;
}

static Xp3Item xp3_string_item(int type, const char *s)
{
    Xp3Item it;
    it.t = type;
    it.v.s = s;
    return it;
}

static Xp3Item xp3_dec_item(int type, Xp3Dec d)
{
    Xp3Item it;
    it.t = type;
    it.v.dec = d;
    return it;
}

static Xp3Item xp3_integer_item(int64_t i)
{
    return xp3_dec_item(XP3_INTEGER, xp3_dec_from_int64(i));
}

/** An xs:double, or an xs:float that is rounded to float. */
static Xp3Item xp3_double_item(int type, double d)
{
    Xp3Item it;
    it.t = type;
    it.v.d = type == XP3_FLOAT ? (double)(float)d : d;
    return it;
}

static Xp3Item xp3_date_item(int type, Xp3DateTime d)
{
    Xp3Item it;
    it.t = type;
    it.v.dt = d;
    return it;
}

static Xp3Item xp3_duration_item(int type, Xp3Duration d)
{
    Xp3Item it;
    it.t = type;
    it.v.du = d;
    return it;
}

static Xp3Item xp3_boolean_item(bool b)
{
    Xp3Item it;
    it.t = XP3_BOOLEAN;
    it.v.b = b;
    return it;
}

static Xp3Seq xp3_seq1(Xp3Ctx *c, Xp3Item it)
{
    Xp3Seq s = xp3_empty();
    xp3_seq_push(c, &s, it);
    return s;
}

static const char *xp3_type_name(int t)
{
    static const char *names[XP3_NUM_TYPES] =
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
    return t >= 0 && t < XP3_NUM_TYPES ? names[t] : "item()";
}

static int xp3_primitive(int t)
{
    return xp3_types[t].primitive;
}

/** Whether the type t is the type ancestor or derived from it. */
static bool xp3_derives_from(int t, int ancestor)
{
    if (t == XP3_NODE || t >= XP3_FUNCTION) return false;
    if (ancestor == XP3_ANY_ATOMIC) return true;
    if (ancestor == XP3_NUMERIC)
    {
        int p = xp3_primitive(t);
        return p == XP3_DECIMAL || p == XP3_FLOAT || p == XP3_DOUBLE;
    }
    for (; t >= 0 && t != XP3_ANY_ATOMIC; t = xp3_types[t].parent)
    {
        if (t == ancestor) return true;
    }
    return false;
}

/** A function item: a function, a map or an array. */
static bool xp3_is_function_item(int t)
{
    return t >= XP3_FUNCTION;
}

/** "a map", "an array" or "a function item", for messages. */
static const char *xp3_function_item_kind(int t)
{
    return t == XP3_MAP ? "a map" : (t == XP3_ARRAY ? "an array" : "a function item");
}

static bool xp3_is_atomic(int t)
{
    return t != XP3_NODE && !xp3_is_function_item(t);
}

static bool xp3_is_numeric(int t)
{
    return t != XP3_NODE && xp3_derives_from(t, XP3_NUMERIC);
}

/** The types of decimal values: xs:decimal and the integer types. */
static bool xp3_is_decimal(int t)
{
    return t != XP3_NODE && xp3_primitive(t) == XP3_DECIMAL;
}

static bool xp3_is_integer(int t)
{
    return xp3_derives_from(t, XP3_INTEGER);
}

/** xs:string and the types derived from it. */
static bool xp3_is_string(int t)
{
    return t != XP3_NODE && xp3_primitive(t) == XP3_STRING;
}

/** The types that are compared as strings: the string types, xs:anyURI (promoted to
    xs:string) and xs:untypedAtomic. */
static bool xp3_is_stringlike(int t)
{
    return xp3_is_string(t) || t == XP3_ANYURI || t == XP3_UNTYPED;
}

/** The date and time types, the kind of their values in xml_xpath31_datetime.h or -1. */
static int xp3_date_kind(int t)
{
    switch (t == XP3_NODE ? -1 : xp3_primitive(t))
    {
    case XP3_DATETIME: return XP3_DT_DATETIME;
    case XP3_DATE: return XP3_DT_DATE;
    case XP3_TIME: return XP3_DT_TIME;
    case XP3_GYEARMONTH: return XP3_DT_GYEARMONTH;
    case XP3_GYEAR: return XP3_DT_GYEAR;
    case XP3_GMONTHDAY: return XP3_DT_GMONTHDAY;
    case XP3_GDAY: return XP3_DT_GDAY;
    case XP3_GMONTH: return XP3_DT_GMONTH;
    }
    return -1;
}

static bool xp3_is_date(int t)
{
    return xp3_date_kind(t) >= 0;
}

static bool xp3_is_duration(int t)
{
    return t != XP3_NODE && xp3_primitive(t) == XP3_DURATION;
}

static int xp3_duration_kind(int t)
{
    if (t == XP3_YEARMONTH_DURATION) return XP3_DU_YEARMONTH;
    if (t == XP3_DAYTIME_DURATION) return XP3_DU_DAYTIME;
    return XP3_DU_DURATION;
}

/** The value of a numeric item as a double. */
static double xp3_numeric_value(Xp3Item it)
{
    if (xp3_is_decimal(it.t)) return xp3_dec_to_double(it.v.dec);
    return it.v.d;
}

// Nodes ////////////////////////////////////////////////////////////////////////////////

/** Only these nodes are visible to XPath: no dtd, declarations or entity references. */
static bool xp3_is_xdm_node(XMQNode *n)
{
    switch (xml_node_kind(n))
    {
    case XML_DOM_DOCUMENT: case XML_DOM_ELEMENT: case XML_DOM_ATTRIBUTE: case XML_DOM_TEXT:
    case XML_DOM_CDATA: case XML_DOM_COMMENT: case XML_DOM_PI: case XML_DOM_NAMESPACE:
        return true;
    default:
        return false;
    }
}

static bool xp3_has_children(XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_DOCUMENT || k == XML_DOM_ELEMENT;
}

static XMQNode *xp3_first_child(XMQNode *n)
{
    if (!xp3_has_children(n)) return NULL;
    XMQNode *c = xml_node_first_child(n);
    while (c && !xp3_is_xdm_node(c)) c = xml_node_next(c);
    return c;
}

static bool xp3_is_attr_or_ns(XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    return k == XML_DOM_ATTRIBUTE || k == XML_DOM_NAMESPACE;
}

static XMQNode *xp3_next_sibling(XMQNode *n)
{
    if (xp3_is_attr_or_ns(n) || xml_node_kind(n) == XML_DOM_DOCUMENT) return NULL;
    XMQNode *s = xml_node_next(n);
    while (s && !xp3_is_xdm_node(s)) s = xml_node_next(s);
    return s;
}

static XMQNode *xp3_prev_sibling(XMQNode *n)
{
    if (xp3_is_attr_or_ns(n) || xml_node_kind(n) == XML_DOM_DOCUMENT) return NULL;
    XMQNode *s = xml_node_prev(n);
    while (s && !xp3_is_xdm_node(s)) s = xml_node_prev(s);
    return s;
}

static XMQNode *xp3_parent(XMQNode *n)
{
    if (xml_node_kind(n) == XML_DOM_DOCUMENT) return NULL;
    return xml_node_parent(n);
}

/** The next node of the subtree of top in document order, without attributes. */
static XMQNode *xp3_next_in_subtree(XMQNode *top, XMQNode *cur)
{
    XMQNode *ch = xp3_first_child(cur);
    if (ch) return ch;
    while (cur && cur != top)
    {
        XMQNode *s = xp3_next_sibling(cur);
        if (s) return s;
        cur = xp3_parent(cur);
    }
    return NULL;
}

static XMQNode *xp3_root(XMQNode *n)
{
    for (XMQNode *p = xp3_parent(n); p; p = xp3_parent(n)) n = p;
    return n;
}

/* The trees that an evaluation makes or reads are numbered in this order, as a negative line of
   the root node. The number orders nodes of different trees and is a part of fn:generate-id. */

static void xp3_number_tree(Xp3Ctx *c, XMQNode *root)
{
    xml_node_set_line(root, -(int)(++c->num_trees));
}

static int xp3_compare_order(const XMQNode *a, const XMQNode *b)
{
    if (a != b && xml_node_parent(a) != xml_node_parent(b))
    {
        int ra = xml_node_line(xp3_root((XMQNode*)a)), rb = xml_node_line(xp3_root((XMQNode*)b));
        if (ra > 0) ra = 0;
        if (rb > 0) rb = 0;
        if (ra != rb) return ra > rb ? -1 : 1;
    }
    else if (a != b && !xml_node_parent(a))
    {
        int ra = xml_node_line(a), rb = xml_node_line(b);
        if (ra < 0 && rb < 0 && ra != rb) return ra > rb ? -1 : 1;
    }
    return xml_node_compare_order(a, b);
}

static int xp3_cmp_nodes(const void *a, const void *b)
{
    const Xp3Item *x = (const Xp3Item*)a;
    const Xp3Item *y = (const Xp3Item*)b;
    return xp3_compare_order(x->v.n, y->v.n);
}

/** Sort the nodes into document order and remove duplicates. */
static void xp3_sort_nodes(Xp3Seq *s)
{
    if (s->n < 2) return;
    bool sorted = true;
    for (size_t i = 1; i < s->n && sorted; i++)
    {
        if (xp3_compare_order(s->it[i-1].v.n, s->it[i].v.n) >= 0) sorted = false;
    }
    if (sorted) return;
    qsort(s->it, s->n, sizeof(Xp3Item), xp3_cmp_nodes);
    size_t j = 1;
    for (size_t i = 1; i < s->n; i++)
    {
        if (s->it[i].v.n != s->it[j-1].v.n) s->it[j++] = s->it[i];
    }
    s->n = j;
}

static const char *xp3_string_value(Xp3Ctx *c, XMQNode *n)
{
    char *s = xml_node_string_value(n);
    const char *r = xp3_strdup(c, s ? s : "");
    free(s);
    return r;
}

static Xp3Item xp3_atomize_node(Xp3Ctx *c, XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    // The typed value of a comment, processing instruction or namespace node is a string.
    int t = (k == XML_DOM_COMMENT || k == XML_DOM_PI || k == XML_DOM_NAMESPACE) ? XP3_STRING : XP3_UNTYPED;
    return xp3_string_item(t, xp3_string_value(c, n));
}

static void xp3_atomize_into(Xp3Ctx *c, Xp3Seq *r, Xp3Item it)
{
    if (it.t == XP3_NODE) xp3_seq_push(c, r, xp3_atomize_node(c, it.v.n));
    else if (it.t == XP3_ARRAY)
    {
        // An array atomizes to the atomized members.
        for (size_t i = 0; i < it.v.arr->n; i++)
        {
            Xp3Seq m = it.v.arr->m[i];
            for (size_t j = 0; j < m.n; j++) xp3_atomize_into(c, r, m.it[j]);
        }
    }
    else if (xp3_is_function_item(it.t)) xp3_raise(c, "FOTY0013", "%s cannot be atomized", xp3_function_item_kind(it.t));
    else xp3_seq_push(c, r, it);
}

XP3_OUTLINE static Xp3Seq xp3_atomize(Xp3Ctx *c, Xp3Seq s)
{
    bool atomic = true;
    for (size_t i = 0; i < s.n; i++) if (!xp3_is_atomic(s.it[i].t)) atomic = false;
    if (atomic) return s;
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < s.n; i++) xp3_atomize_into(c, &r, s.it[i]);
    return r;
}

// Numbers and strings //////////////////////////////////////////////////////////////////

static bool xp3_is_ws(int ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

/** The string without leading and trailing whitespace (the xs:double lexical form allows it). */
static const char *xp3_trim(Xp3Ctx *c, const char *s)
{
    while (xp3_is_ws((unsigned char)*s)) s++;
    size_t n = strlen(s);
    while (n > 0 && xp3_is_ws((unsigned char)s[n-1])) n--;
    return xp3_strndup(c, s, n);
}

/** Parse the lexical form of xs:double, false when it is not one. */
static bool xp3_parse_double(Xp3Ctx *c, const char *s, double *out)
{
    const char *t = xp3_trim(c, s);
    if (!strcmp(t, "NaN")) { *out = NAN; return true; }
    if (!strcmp(t, "INF") || !strcmp(t, "+INF")) { *out = INFINITY; return true; }
    if (!strcmp(t, "-INF")) { *out = -INFINITY; return true; }
    const char *p = t;
    if (*p == '+' || *p == '-') p++;
    size_t digits = 0;
    while (*p >= '0' && *p <= '9') { p++; digits++; }
    if (*p == '.')
    {
        p++;
        while (*p >= '0' && *p <= '9') { p++; digits++; }
    }
    if (digits == 0) return false;
    if (*p == 'e' || *p == 'E')
    {
        p++;
        if (*p == '+' || *p == '-') p++;
        if (!(*p >= '0' && *p <= '9')) return false;
        while (*p >= '0' && *p <= '9') p++;
    }
    if (*p) return false;
    *out = strtod(t, NULL);
    return true;
}

/** The shortest digits that give back d, as a double or (is_float) as a float, and the
    decimal exponent of the first digit. */
static void xp3_shortest_digits(double d, bool is_float, char *digits, int *exponent)
{
    char buf[64];
    int max_digits = is_float ? 9 : 17;
    for (int p = 1; p <= max_digits; p++)
    {
        snprintf(buf, sizeof(buf), "%.*e", p - 1, d);
        double back = strtod(buf, NULL);
        if (is_float ? (float)back == (float)d : back == d) break;
    }
    // buf is d.ddde[+-]xx
    size_t n = 0;
    const char *q = buf;
    if (*q == '-') q++;
    for (; *q && *q != 'e'; q++) if (*q != '.') digits[n++] = *q;
    while (n > 1 && digits[n-1] == '0') n--;
    digits[n] = 0;
    *exponent = atoi(q + 1);
}

/** Write d in plain decimal notation, no exponent, no trailing zeros. */
static void xp3_plain_decimal(double d, bool is_float, char *out, size_t size)
{
    char digits[32];
    int e;
    xp3_shortest_digits(fabs(d), is_float, digits, &e);
    size_t nd = strlen(digits);
    size_t o = 0;
    char buf[512];
    if (d < 0) buf[o++] = '-';
    if (e < 0)
    {
        buf[o++] = '0';
        buf[o++] = '.';
        for (int i = -1; i > e && o < sizeof(buf) - 40; i--) buf[o++] = '0';
        for (size_t i = 0; i < nd; i++) buf[o++] = digits[i];
    }
    else
    {
        for (int i = 0; i <= e && o < sizeof(buf) - 40; i++) buf[o++] = (size_t)i < nd ? digits[i] : '0';
        if ((size_t)e + 1 < nd)
        {
            buf[o++] = '.';
            for (size_t i = (size_t)e + 1; i < nd; i++) buf[o++] = digits[i];
        }
    }
    buf[o] = 0;
    snprintf(out, size, "%s", buf);
}

/** The canonical form of an xs:double or xs:float: plain from 1e-6 to 1e6, else with an
    exponent. */
static const char *xp3_double_to_string(Xp3Ctx *c, double d, bool is_float)
{
    if (isnan(d)) return "NaN";
    if (isinf(d)) return d > 0 ? "INF" : "-INF";
    if (d == 0) return signbit(d) ? "-0" : "0";
    char out[512];
    double a = fabs(d);
    if (a >= 1e-6 && a < 1e6)
    {
        xp3_plain_decimal(d, is_float, out, sizeof(out));
        return xp3_strdup(c, out);
    }
    // One digit before the point, at least one after, and an exponent.
    char digits[32];
    int e;
    xp3_shortest_digits(a, is_float, digits, &e);
    snprintf(out, sizeof(out), "%s%c.%sE%d", d < 0 ? "-" : "", digits[0], digits[1] ? digits + 1 : "0", e);
    return xp3_strdup(c, out);
}

static const char *xp3_decimal_to_string(Xp3Ctx *c, Xp3Dec d)
{
    char buf[XP3_DEC_STRING_SIZE];
    xp3_dec_to_string(d, buf, sizeof(buf));
    return xp3_strdup(c, buf);
}

static const char *xp3_binary_to_string(Xp3Ctx *c, int t, Xp3Binary b)
{
    static const char hex[] = "0123456789ABCDEF";
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (t == XP3_HEX_BINARY)
    {
        char *s = (char*)xp3_alloc(c, b.len * 2 + 1);
        for (size_t i = 0; i < b.len; i++)
        {
            s[2*i] = hex[b.bytes[i] >> 4];
            s[2*i+1] = hex[b.bytes[i] & 15];
        }
        return s;
    }
    char *s = (char*)xp3_alloc(c, (b.len + 2) / 3 * 4 + 1);
    size_t o = 0;
    for (size_t i = 0; i < b.len; i += 3)
    {
        uint32_t v = (uint32_t)b.bytes[i] << 16;
        if (i + 1 < b.len) v |= (uint32_t)b.bytes[i+1] << 8;
        if (i + 2 < b.len) v |= b.bytes[i+2];
        s[o++] = b64[(v >> 18) & 63];
        s[o++] = b64[(v >> 12) & 63];
        s[o++] = i + 1 < b.len ? b64[(v >> 6) & 63] : '=';
        s[o++] = i + 2 < b.len ? b64[v & 63] : '=';
    }
    return s;
}

/** Cast an item to xs:string, a node gives its string value. */
static const char *xp3_to_string(Xp3Ctx *c, Xp3Item it)
{
    if (it.t == XP3_NODE) return xp3_string_value(c, it.v.n);
    if (xp3_is_function_item(it.t)) xp3_raise(c, "FOTY0014", "%s has no string value", xp3_function_item_kind(it.t));
    switch (xp3_primitive(it.t))
    {
    case XP3_STRING: case XP3_UNTYPED: case XP3_ANYURI: return it.v.s;
    case XP3_DECIMAL: return xp3_decimal_to_string(c, it.v.dec);
    case XP3_FLOAT: return xp3_double_to_string(c, it.v.d, true);
    case XP3_DOUBLE: return xp3_double_to_string(c, it.v.d, false);
    case XP3_BOOLEAN: return it.v.b ? "true" : "false";
    case XP3_QNAME: case XP3_NOTATION:
        if (!it.v.q.prefix) return it.v.q.local;
        {
            size_t pn = strlen(it.v.q.prefix), ln = strlen(it.v.q.local);
            char *s = (char*)xp3_alloc(c, pn + ln + 2);
            memcpy(s, it.v.q.prefix, pn);
            s[pn] = ':';
            memcpy(s + pn + 1, it.v.q.local, ln + 1);
            return s;
        }
    case XP3_HEX_BINARY: case XP3_BASE64_BINARY: return xp3_binary_to_string(c, it.t, it.v.bin);
    case XP3_DURATION:
    {
        char buf[XP3_DT_STRING_SIZE];
        xp3_du_to_string(it.v.du, (Xp3DurationKind)xp3_duration_kind(it.t), buf, sizeof(buf));
        return xp3_strdup(c, buf);
    }
    }
    if (xp3_is_date(it.t))
    {
        char buf[XP3_DT_STRING_SIZE];
        xp3_dt_to_string(&it.v.dt, (Xp3DateKind)xp3_date_kind(it.t), buf, sizeof(buf));
        return xp3_strdup(c, buf);
    }
    return "";
}

static size_t xp3_utf8_length(const char *s)
{
    size_t n = 0;
    for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
    return n;
}

// The effective boolean value ////////////////////////////////////////////////////////

XP3_OUTLINE static bool xp3_ebv(Xp3Ctx *c, Xp3Seq s)
{
    if (s.n == 0) return false;
    if (s.it[0].t == XP3_NODE) return true;
    if (xp3_is_function_item(s.it[0].t)) xp3_raise(c, "FORG0006", "%s has no effective boolean value", xp3_function_item_kind(s.it[0].t));
    if (s.n > 1) xp3_raise(c, "FORG0006", "the effective boolean value of a sequence of %zu atomic values is not defined", s.n);
    Xp3Item it = s.it[0];
    switch (xp3_primitive(it.t))
    {
    case XP3_BOOLEAN: return it.v.b;
    case XP3_STRING: case XP3_UNTYPED: case XP3_ANYURI: return it.v.s[0] != 0;
    case XP3_DECIMAL: return !xp3_dec_is_zero(it.v.dec);
    case XP3_FLOAT: case XP3_DOUBLE: return !isnan(it.v.d) && it.v.d != 0;
    }
    xp3_raise(c, "FORG0006", "%s has no effective boolean value", xp3_type_name(it.t));
    return false;
}

// Casting /////////////////////////////////////////////////////////////////////////////

/** Decode the UTF-8 character at *p and move past it. */
static int xp3_next_char(const char **p)
{
    const unsigned char *s = (const unsigned char*)*p;
    int ch = s[0], n = 1;
    if (ch >= 0xF0) { ch = ((ch & 7) << 18) | ((s[1] & 63) << 12) | ((s[2] & 63) << 6) | (s[3] & 63); n = 4; }
    else if (ch >= 0xE0) { ch = ((ch & 15) << 12) | ((s[1] & 63) << 6) | (s[2] & 63); n = 3; }
    else if (ch >= 0xC0) { ch = ((ch & 31) << 6) | (s[1] & 63); n = 2; }
    *p += n;
    return ch;
}

/** NameStartChar of XML 1.0 fifth edition, without the colon. */
static bool xp3_is_name_start(int ch)
{
    return (ch >= 'A' && ch <= 'Z') || ch == '_' || (ch >= 'a' && ch <= 'z') ||
        (ch >= 0xC0 && ch <= 0xD6) || (ch >= 0xD8 && ch <= 0xF6) || (ch >= 0xF8 && ch <= 0x2FF) ||
        (ch >= 0x370 && ch <= 0x37D) || (ch >= 0x37F && ch <= 0x1FFF) || (ch >= 0x200C && ch <= 0x200D) ||
        (ch >= 0x2070 && ch <= 0x218F) || (ch >= 0x2C00 && ch <= 0x2FEF) || (ch >= 0x3001 && ch <= 0xD7FF) ||
        (ch >= 0xF900 && ch <= 0xFDCF) || (ch >= 0xFDF0 && ch <= 0xFFFD) || (ch >= 0x10000 && ch <= 0xEFFFF);
}

/** NameChar of XML 1.0 fifth edition, without the colon. */
static bool xp3_is_name_char(int ch)
{
    return xp3_is_name_start(ch) || ch == '-' || ch == '.' || (ch >= '0' && ch <= '9') || ch == 0xB7 ||
        (ch >= 0x300 && ch <= 0x36F) || (ch >= 0x203F && ch <= 0x2040);
}

/** Whether s is a Name (colons allowed), an NCName (no colon) or an Nmtoken. */
static bool xp3_is_name(const char *s, bool colons, bool nmtoken)
{
    if (!*s) return false;
    bool first = true;
    while (*s)
    {
        int ch = xp3_next_char(&s);
        bool ok = ch == ':' ? colons : (first && !nmtoken ? xp3_is_name_start(ch) : xp3_is_name_char(ch));
        if (!ok) return false;
        first = false;
    }
    return true;
}

static bool xp3_is_language(const char *s)
{
    // [a-zA-Z]{1,8}(-[a-zA-Z0-9]{1,8})*
    bool first = true;
    for (;;)
    {
        int n = 0;
        while ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (!first && *s >= '0' && *s <= '9'))
        {
            s++;
            n++;
        }
        if (n < 1 || n > 8) return false;
        if (!*s) return true;
        if (*s != '-') return false;
        s++;
        first = false;
    }
}

/** Apply the whitespace facet: replace turns tab, newline and carriage return into spaces,
    collapse also removes leading and trailing spaces and joins runs of them. */
static const char *xp3_whitespace(Xp3Ctx *c, const char *s, int ws)
{
    if (ws == XP3_WS_PRESERVE) return s;
    size_t n = strlen(s);
    char *r = (char*)xp3_alloc(c, n + 1);
    size_t o = 0;
    bool space = false;
    for (size_t i = 0; i < n; i++)
    {
        char ch = s[i];
        if (xp3_is_ws((unsigned char)ch)) ch = ' ';
        if (ws == XP3_WS_COLLAPSE && ch == ' ')
        {
            space = o > 0;
            continue;
        }
        if (space)
        {
            r[o++] = ' ';
            space = false;
        }
        r[o++] = ch;
    }
    r[o] = 0;
    return r;
}

static int xp3_hex_digit(int ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static int xp3_base64_digit(int ch)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}

static bool xp3_parse_hex(Xp3Ctx *c, const char *s, Xp3Binary *out)
{
    size_t n = strlen(s);
    if (n % 2) return false;
    unsigned char *b = (unsigned char*)xp3_alloc(c, n / 2 + 1);
    for (size_t i = 0; i < n; i += 2)
    {
        int h = xp3_hex_digit(s[i]), l = xp3_hex_digit(s[i+1]);
        if (h < 0 || l < 0) return false;
        b[i/2] = (unsigned char)(h * 16 + l);
    }
    out->bytes = b;
    out->len = n / 2;
    return true;
}

/** The base64Binary lexical form of xsd: groups of four characters, spaces allowed between
    the characters, padding only at the end with the unused bits zero. */
static bool xp3_parse_base64(Xp3Ctx *c, const char *s, Xp3Binary *out)
{
    size_t n = strlen(s);
    char *t = (char*)xp3_alloc(c, n + 1);
    size_t k = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (s[i] == ' ') continue;
        t[k++] = s[i];
    }
    if (k % 4) return false;
    size_t pad = 0;
    if (k >= 1 && t[k-1] == '=') pad++;
    if (k >= 2 && t[k-2] == '=') pad++;
    for (size_t i = 0; i < k - pad; i++) if (xp3_base64_digit(t[i]) < 0) return false;
    if (pad == 2 && (xp3_base64_digit(t[k-3]) & 15)) return false;
    if (pad == 1 && (xp3_base64_digit(t[k-2]) & 3)) return false;
    unsigned char *b = (unsigned char*)xp3_alloc(c, k / 4 * 3 + 1);
    size_t o = 0;
    for (size_t i = 0; i < k; i += 4)
    {
        uint32_t v = 0;
        for (size_t j = 0; j < 4; j++) v = (v << 6) | (uint32_t)(t[i+j] == '=' ? 0 : xp3_base64_digit(t[i+j]));
        b[o++] = (unsigned char)(v >> 16);
        if (t[i+2] != '=') b[o++] = (unsigned char)(v >> 8);
        if (t[i+3] != '=') b[o++] = (unsigned char)v;
    }
    out->bytes = b;
    out->len = o;
    return true;
}

/** The number of prefixes that are predeclared, xml is the first. */
static size_t xp3_num_predeclared(Xp3Ctx *c)
{
    return c->st->no_predeclared ? 1 : sizeof(xp3_predeclared) / sizeof(xp3_predeclared[0]);
}

/** The namespace of a prefix, NULL when it is not declared. */
static const char *xp3_find_prefix(Xp3Ctx *c, const char *prefix)
{
    for (size_t i = 0; i < c->st->num_namespaces; i++)
    {
        if (!strcmp(c->st->namespaces[i].prefix, prefix)) return c->st->namespaces[i].uri;
    }
    for (size_t i = 0; i < xp3_num_predeclared(c); i++)
    {
        if (!strcmp(xp3_predeclared[i].prefix, prefix)) return xp3_predeclared[i].uri;
    }
    return NULL;
}

/** The value of an integer double, false when it is beyond 128 bits. */
static bool xp3_dec_from_integral_double(double d, Xp3Dec *out)
{
    double a = fabs(d);
    if (a >= 340282366920938463463374607431768211456.0) return false;
    double hi = floor(a / 18446744073709551616.0);
    double lo = a - hi * 18446744073709551616.0;
    out->coef.hi = (uint64_t)hi;
    out->coef.lo = (uint64_t)lo;
    out->scale = 0;
    out->neg = d < 0 && a != 0;
    return true;
}

/** Check the bounds of an integer type. */
static bool xp3_in_bounds(int t, Xp3Dec v)
{
    Xp3Dec b;
    const Xp3TypeInfo *ti = &xp3_types[t];
    if (ti->min && xp3_dec_parse(ti->min, strlen(ti->min), true, &b) == XP3_DEC_OK && xp3_dec_cmp(v, b) < 0) return false;
    if (ti->max && xp3_dec_parse(ti->max, strlen(ti->max), true, &b) == XP3_DEC_OK && xp3_dec_cmp(v, b) > 0) return false;
    return true;
}

/** Whether the integer type has bounds that fit in 64 bits, so that a larger value is
    out of its range (FORG0001) and not too large for the implementation (FOCA0003). */
static bool xp3_bounded(int t)
{
    return xp3_types[t].min && xp3_types[t].max;
}

/** Check the facets of a type derived from xs:string. */
static bool xp3_string_facets(int t, const char *s)
{
    switch (t)
    {
    case XP3_LANGUAGE: return xp3_is_language(s);
    case XP3_NMTOKEN: return xp3_is_name(s, true, true);
    case XP3_NAME: return xp3_is_name(s, true, false);
    case XP3_NCNAME: case XP3_ID: case XP3_IDREF: case XP3_ENTITY: return xp3_is_name(s, false, false);
    }
    return true;
}

/** Parse the lexical form s of the type t (not xs:numeric). Returns NULL, or the error code. */
static const char *xp3_cast_from_string(Xp3Ctx *c, const char *s, int t, Xp3Item *out)
{
    const char *v = xp3_whitespace(c, s, xp3_types[t].ws);
    out->t = t;
    switch (xp3_primitive(t))
    {
    case XP3_STRING:
        if (!xp3_string_facets(t, v)) return "FORG0001";
        out->v.s = v;
        return NULL;
    case XP3_UNTYPED: case XP3_ANYURI:
        out->v.s = v;
        return NULL;
    case XP3_BOOLEAN:
        if (!strcmp(v, "true") || !strcmp(v, "1")) out->v.b = true;
        else if (!strcmp(v, "false") || !strcmp(v, "0")) out->v.b = false;
        else return "FORG0001";
        return NULL;
    case XP3_DECIMAL:
    {
        bool integer = xp3_is_integer(t);
        Xp3DecStatus st = xp3_dec_parse(v, strlen(v), integer, &out->v.dec);
        if (st == XP3_DEC_SYNTAX) return "FORG0001";
        if (st == XP3_DEC_OVERFLOW) return integer ? (xp3_bounded(t) ? "FORG0001" : "FOCA0003") : "FOCA0001";
        if (!xp3_in_bounds(t, out->v.dec)) return "FORG0001";
        return NULL;
    }
    case XP3_FLOAT: case XP3_DOUBLE:
    {
        double d;
        if (!xp3_parse_double(c, v, &d)) return "FORG0001";
        *out = xp3_double_item(t, d);
        return NULL;
    }
    case XP3_QNAME: case XP3_NOTATION:
    {
        if (!xp3_is_name(v, true, false)) return "FORG0001";
        const char *colon = strchr(v, ':');
        if (colon && (colon == v || strchr(colon + 1, ':') || !colon[1])) return "FORG0001";
        // An unprefixed name is in the default element/type namespace (F&O 3.1 19.2).
        out->v.q.prefix = NULL;
        out->v.q.uri = c->st->default_element_namespace;
        out->v.q.local = v;
        if (colon)
        {
            const char *prefix = xp3_strndup(c, v, (size_t)(colon - v));
            const char *uri = xp3_find_prefix(c, prefix);
            if (!uri) return "FONS0004";
            out->v.q.prefix = prefix;
            out->v.q.uri = uri;
            out->v.q.local = colon + 1;
        }
        return NULL;
    }
    case XP3_HEX_BINARY:
        return xp3_parse_hex(c, v, &out->v.bin) ? NULL : "FORG0001";
    case XP3_BASE64_BINARY:
        return xp3_parse_base64(c, v, &out->v.bin) ? NULL : "FORG0001";
    case XP3_DURATION:
    {
        Xp3DtStatus st = xp3_du_parse(v, (Xp3DurationKind)xp3_duration_kind(t), &out->v.du);
        return st == XP3_DT_OK ? NULL : (st == XP3_DT_RANGE ? "FODT0002" : "FORG0001");
    }
    }
    if (xp3_is_date(t))
    {
        Xp3DtStatus st = xp3_dt_parse(v, (Xp3DateKind)xp3_date_kind(t), &out->v.dt);
        if (st != XP3_DT_OK) return st == XP3_DT_RANGE ? "FODT0001" : "FORG0001";
        if (t == XP3_DATETIME_STAMP && !out->v.dt.has_tz) return "FORG0001";
        return NULL;
    }
    return "XPTY0004";
}

/** Cast an atomic value to the type t, following the casting table of F&O 19.1. Returns
    NULL, or the error code. */
static const char *xp3_cast_atomic(Xp3Ctx *c, Xp3Item in, int t, Xp3Item *out)
{
    if (t == XP3_NUMERIC)
    {
        // A union type: a value of a member type stays, others are cast to the first member
        // that accepts them, xs:double.
        if (xp3_is_numeric(in.t))
        {
            *out = in;
            return NULL;
        }
        t = XP3_DOUBLE;
    }
    if (in.t == t)
    {
        *out = in;
        return NULL;
    }
    int from = xp3_primitive(in.t);
    int to = xp3_primitive(t);
    if (from == XP3_STRING || from == XP3_UNTYPED)
    {
        return xp3_cast_from_string(c, in.v.s, t, out);
    }
    if (to == XP3_STRING || to == XP3_UNTYPED)
    {
        // The canonical form, checked against the facets of the target.
        return xp3_cast_from_string(c, xp3_to_string(c, in), t, out);
    }
    out->t = t;
    switch (to)
    {
    case XP3_ANYURI:
        break;
    case XP3_BOOLEAN:
        if (from == XP3_DECIMAL) out->v.b = !xp3_dec_is_zero(in.v.dec);
        else if (from == XP3_FLOAT || from == XP3_DOUBLE) out->v.b = in.v.d != 0 && !isnan(in.v.d);
        else break;
        return NULL;
    case XP3_DECIMAL:
    {
        bool integer = xp3_is_integer(t);
        Xp3Dec v;
        if (from == XP3_DECIMAL) v = in.v.dec;
        else if (from == XP3_BOOLEAN) v = xp3_dec_from_int64(in.v.b ? 1 : 0);
        else if (from == XP3_FLOAT || from == XP3_DOUBLE)
        {
            if (isnan(in.v.d) || isinf(in.v.d)) return "FOCA0002";
            if (integer)
            {
                if (!xp3_dec_from_integral_double(trunc(in.v.d), &v)) return xp3_bounded(t) ? "FORG0001" : "FOCA0003";
            }
            else if (xp3_dec_from_double(in.v.d, &v) != XP3_DEC_OK) return "FOCA0001";
        }
        else break;
        if (integer && xp3_dec_quantize(v, 0, XP3_ROUND_DOWN, &v) != XP3_DEC_OK) return "FOCA0003";
        if (!xp3_in_bounds(t, v)) return "FORG0001";
        out->v.dec = v;
        return NULL;
    }
    case XP3_FLOAT: case XP3_DOUBLE:
        if (from == XP3_DECIMAL) *out = xp3_double_item(t, xp3_dec_to_double(in.v.dec));
        else if (from == XP3_FLOAT || from == XP3_DOUBLE) *out = xp3_double_item(t, in.v.d);
        else if (from == XP3_BOOLEAN) *out = xp3_double_item(t, in.v.b ? 1 : 0);
        else break;
        return NULL;
    case XP3_QNAME:
        if (from != XP3_QNAME) break;
        out->v.q = in.v.q;
        return NULL;
    case XP3_NOTATION:
        if (from != XP3_NOTATION) break;
        out->v.q = in.v.q;
        return NULL;
    case XP3_HEX_BINARY: case XP3_BASE64_BINARY:
        if (from != XP3_HEX_BINARY && from != XP3_BASE64_BINARY) break;
        out->v.bin = in.v.bin;
        return NULL;
    case XP3_DURATION:
        if (from != XP3_DURATION) break;
        out->v.du = in.v.du;
        if (t == XP3_YEARMONTH_DURATION) out->v.du.seconds = out->v.du.nanos = 0;
        if (t == XP3_DAYTIME_DURATION) out->v.du.months = 0;
        return NULL;
    }
    if (xp3_is_date(t) && xp3_is_date(in.t))
    {
        // A dateTime casts to every date and time type, a date to all except time, the
        // others only to their own type.
        int kf = xp3_date_kind(in.t), kt = xp3_date_kind(t);
        if (kf != kt && kf != XP3_DT_DATETIME && (kf != XP3_DT_DATE || kt == XP3_DT_TIME)) return "XPTY0004";
        out->v.dt = in.v.dt;
        xp3_dt_normalize(&out->v.dt, (Xp3DateKind)kt);
        if (t == XP3_DATETIME_STAMP && !out->v.dt.has_tz) return "FORG0001";
        return NULL;
    }
    return "XPTY0004";
}

/** Cast and raise the error, if any. */
static Xp3Item xp3_cast_or_raise(Xp3Ctx *c, Xp3Item in, int t)
{
    Xp3Item out;
    const char *code = xp3_cast_atomic(c, in, t, &out);
    if (code)
    {
        const char *s = xp3_to_string(c, in);
        if (!strcmp(code, "XPTY0004")) xp3_raise(c, code, "%s cannot be cast to %s", xp3_type_name(in.t), xp3_type_name(t));
        xp3_raise(c, code, "cannot cast %s \"%.100s\" to %s", xp3_type_name(in.t), s, xp3_type_name(t));
    }
    return out;
}

/** Cast an untyped value to xs:double for arithmetic and comparisons, FORG0001 on failure. */
static double xp3_untyped_to_double(Xp3Ctx *c, const char *s)
{
    return xp3_cast_or_raise(c, xp3_string_item(XP3_UNTYPED, s), XP3_DOUBLE).v.d;
}

// Building the syntax tree ////////////////////////////////////////////////////////////

static const char *xp3_elem_text(Xp3Ctx *c, XMQNode *n)
{
    return xp3_string_value(c, n);
}

static bool xp3_named(XMQNode *n, const char *name)
{
    return xml_node_kind(n) == XML_DOM_ELEMENT && !strcmp(xml_node_name(n), name);
}

static XMQNode *xp3_first_element(XMQNode *n)
{
    for (XMQNode *c = xml_node_first_child(n); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) return c;
    }
    return NULL;
}

static XMQNode *xp3_next_element(XMQNode *n)
{
    for (XMQNode *c = xml_node_next(n); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) return c;
    }
    return NULL;
}

static size_t xp3_num_elements(XMQNode *n)
{
    size_t k = 0;
    for (XMQNode *c = xp3_first_element(n); c; c = xp3_next_element(c)) k++;
    return k;
}

static Xp3Ast *xp3_new_ast(Xp3Ctx *c, int kind)
{
    Xp3Ast *a = (Xp3Ast*)xp3_alloc(c, sizeof(Xp3Ast));
    a->kind = kind;
    return a;
}

/** Append a kid, the array doubles (the arena keeps the old one, so a copy per kid would
    use memory quadratic in the number of kids, eg of a long comma list). */
static void xp3_add_kid(Xp3Ctx *c, Xp3Ast *a, Xp3Ast *k)
{
    if (a->num_kids == a->cap_kids)
    {
        size_t cap = a->cap_kids ? 2 * a->cap_kids : 2;
        Xp3Ast **kids = (Xp3Ast**)xp3_alloc(c, cap * sizeof(Xp3Ast*));
        if (a->num_kids) memcpy(kids, a->kids, a->num_kids * sizeof(Xp3Ast*));
        a->kids = kids;
        a->cap_kids = cap;
    }
    a->kids[a->num_kids++] = k;
}

static Xp3Ast *xp3_binary(Xp3Ctx *c, int kind, int op, Xp3Ast *l, Xp3Ast *r)
{
    Xp3Ast *a = xp3_new_ast(c, kind);
    a->op = op;
    xp3_add_kid(c, a, l);
    xp3_add_kid(c, a, r);
    return a;
}

static Xp3Ast *xp3_not_implemented_ast(Xp3Ctx *c, const char *what)
{
    Xp3Ast *a = xp3_new_ast(c, XA_NOT_IMPLEMENTED);
    a->str = what;
    return a;
}

static const char *xp3_lookup_prefix(Xp3Ctx *c, const char *prefix)
{
    for (size_t i = 0; i < c->st->num_namespaces; i++)
    {
        if (!strcmp(c->st->namespaces[i].prefix, prefix)) return c->st->namespaces[i].uri;
    }
    for (size_t i = 0; i < xp3_num_predeclared(c); i++)
    {
        if (!strcmp(xp3_predeclared[i].prefix, prefix)) return xp3_predeclared[i].uri;
    }
    xp3_raise(c, "XPST0081", "the prefix %s is not declared", prefix);
    return NULL;
}

/** Resolve a QName or URIQualifiedName element, an unprefixed name gets default_uri. */
static void xp3_resolve_name(Xp3Ctx *c, XMQNode *n, const char *default_uri, const char **uri, const char **local)
{
    const char *t = xp3_elem_text(c, n);
    if (xp3_named(n, "URIQualifiedName"))
    {
        // Q{uri}local
        const char *end = strchr(t, '}');
        const char *u = xp3_strndup(c, t + 2, (size_t)(end - t - 2));
        *uri = u[0] ? u : NULL;
        *local = end + 1;
        return;
    }
    const char *colon = strchr(t, ':');
    if (colon)
    {
        *uri = xp3_lookup_prefix(c, xp3_strndup(c, t, (size_t)(colon - t)));
        *local = colon + 1;
        return;
    }
    *uri = default_uri;
    *local = t;
}

static Xp3Ast *xp3_build(Xp3Ctx *c, XMQNode *n);

static bool xp3_is_level(XMQNode *n)
{
    static const char *levels[] =
    {
        "XPath", "Expr", "OrExpr", "AndExpr", "ComparisonExpr", "StringConcatExpr", "RangeExpr",
        "AdditiveExpr", "MultiplicativeExpr", "UnionExpr", "IntersectExceptExpr",
        "InstanceofExpr", "TreatExpr", "CastableExpr", "CastExpr", "ArrowExpr", "UnaryExpr",
        "SimpleMapExpr", "PathExpr", "RelativePathExpr", "PostfixExpr",
    };
    const char *name = xml_node_name(n);
    for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); i++)
    {
        if (!strcmp(levels[i], name)) return true;
    }
    return false;
}

/** Build the children of n, which are operands, into a left associative chain of kind. */
static Xp3Ast *xp3_build_chain(Xp3Ctx *c, XMQNode *n, int kind)
{
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *left = xp3_build(c, e);
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        left = xp3_binary(c, kind, 0, left, xp3_build(c, e));
    }
    return left;
}

/** Build operand (op operand)* where op is an op element. */
static Xp3Ast *xp3_build_ops(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *left = xp3_build(c, e);
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        const char *op = xp3_elem_text(c, e);
        XMQNode *r = xp3_next_element(e);
        Xp3Ast *right = xp3_build(c, r);
        if (!strcmp(op, "+")) left = xp3_binary(c, XA_ARITH, XP3_OP_ADD, left, right);
        else if (!strcmp(op, "-")) left = xp3_binary(c, XA_ARITH, XP3_OP_SUB, left, right);
        else if (!strcmp(op, "*")) left = xp3_binary(c, XA_ARITH, XP3_OP_MUL, left, right);
        else if (!strcmp(op, "div")) left = xp3_binary(c, XA_ARITH, XP3_OP_DIV, left, right);
        else if (!strcmp(op, "idiv")) left = xp3_binary(c, XA_ARITH, XP3_OP_IDIV, left, right);
        else if (!strcmp(op, "mod")) left = xp3_binary(c, XA_ARITH, XP3_OP_MOD, left, right);
        else if (!strcmp(op, "intersect")) left = xp3_binary(c, XA_INTERSECT, 0, left, right);
        else left = xp3_binary(c, XA_EXCEPT, 0, left, right);
        e = r;
    }
    return left;
}

// The results of xp3_lookup_type that are not an Xp3Type.
#define XP3_TYPE_UNKNOWN -1
#define XP3_TYPE_NOT_ATOMIC -2  // xs:anyType, xs:untyped, xs:anySimpleType.
#define XP3_TYPE_LIST -3        // xs:NMTOKENS, xs:IDREFS, xs:ENTITIES.

/** The type with the expanded name, or one of the XP3_TYPE_ results. */
static int xp3_lookup_type(const char *uri, const char *local)
{
    if (!uri || strcmp(uri, XP3_XS_NS)) return XP3_TYPE_UNKNOWN;
    for (int t = XP3_NODE + 1; t < XP3_NUM_TYPES; t++)
    {
        if (!strcmp(xp3_types[t].name, local)) return t;
    }
    if (!strcmp(local, "anyType") || !strcmp(local, "untyped") || !strcmp(local, "anySimpleType")) return XP3_TYPE_NOT_ATOMIC;
    if (!strcmp(local, "NMTOKENS") || !strcmp(local, "IDREFS") || !strcmp(local, "ENTITIES")) return XP3_TYPE_LIST;
    return XP3_TYPE_UNKNOWN;
}

/** The item type of the built-in list type xs:local (XP3_TYPE_LIST). */
static int xp3_list_item_type(const char *local)
{
    if (!strcmp(local, "NMTOKENS")) return XP3_NMTOKEN;
    if (!strcmp(local, "IDREFS")) return XP3_IDREF;
    return XP3_ENTITY;
}

static Xp3Ast *xp3_new_step(Xp3Ctx *c, int axis, int test)
{
    Xp3Ast *a = xp3_new_ast(c, XA_STEP);
    a->op = axis;
    a->test = test;
    return a;
}

/** Fill in the test of a step from a NameTest or kind test element. */
static void xp3_build_node_test(Xp3Ctx *c, Xp3Ast *step, XMQNode *t)
{
    const char *name = xml_node_name(t);
    if (!strcmp(name, "NameTest"))
    {
        step->test = XP3_TEST_NAME;
        XMQNode *q = xp3_first_element(t);
        if (xp3_named(q, "Wildcard"))
        {
            XMQNode *w = xp3_first_element(q);
            if (!w)
            {
                step->wildcard_uri = true;
                step->wildcard_local = true;
            }
            else if (xp3_named(w, "prefix"))
            {
                step->uri = xp3_lookup_prefix(c, xp3_elem_text(c, w));
                step->wildcard_local = true;
            }
            else if (xp3_named(w, "local"))
            {
                step->wildcard_uri = true;
                step->local = xp3_elem_text(c, w);
            }
            else
            {
                const char *u = xp3_elem_text(c, w);
                step->uri = u[0] ? u : NULL;
                step->wildcard_local = true;
            }
            return;
        }
        // The default element namespace applies to the names of elements, not attributes.
        xp3_resolve_name(c, q, step->op == XP3_AXIS_ATTRIBUTE ? NULL : c->st->default_element_namespace,
                         &step->uri, &step->local);
        return;
    }
    if (!strcmp(name, "AnyKindTest")) { step->test = XP3_TEST_NODE; return; }
    if (!strcmp(name, "TextTest")) { step->test = XP3_TEST_TEXT; return; }
    if (!strcmp(name, "CommentTest")) { step->test = XP3_TEST_COMMENT; return; }
    if (!strcmp(name, "NamespaceNodeTest")) { step->test = XP3_TEST_NAMESPACE_NODE; return; }
    if (!strcmp(name, "PITest"))
    {
        step->test = XP3_TEST_PI;
        XMQNode *a = xp3_first_element(t);
        if (a) step->local = xp3_trim(c, xp3_elem_text(c, a));
        return;
    }
    if (!strcmp(name, "ElementTest") || !strcmp(name, "AttributeTest"))
    {
        step->test = !strcmp(name, "ElementTest") ? XP3_TEST_ELEMENT : XP3_TEST_ATTRIBUTE;
        XMQNode *a = xp3_first_element(t);
        if (!a || xp3_named(a, "Wildcard"))
        {
            step->wildcard_uri = true;
            step->wildcard_local = true;
        }
        else
        {
            xp3_resolve_name(c, a, step->test == XP3_TEST_ELEMENT ? c->st->default_element_namespace : NULL,
                             &step->uri, &step->local);
        }
        XMQNode *tn = a ? xp3_next_element(a) : NULL;
        if (tn && xp3_named(tn, "TypeName"))
        {
            step->has_type_name = true;
            // Without a schema an element is annotated xs:untyped and an attribute
            // xs:untypedAtomic: the test only matches a type they derive from.
            const char *uri, *local;
            xp3_resolve_name(c, xp3_first_element(tn), c->st->default_element_namespace, &uri, &local);
            bool xs = uri && !strcmp(uri, XP3_XS_NS);
            bool element = step->test == XP3_TEST_ELEMENT;
            bool matches = xs && (!strcmp(local, "anyType") ||
                                  (element ? !strcmp(local, "untyped") :
                                   (!strcmp(local, "untypedAtomic") || !strcmp(local, "anySimpleType") ||
                                    !strcmp(local, "anyAtomicType"))));
            if (!matches)
            {
                int known = xp3_lookup_type(uri, local);
                if (known == XP3_TYPE_UNKNOWN && !(xs && !strcmp(local, "untyped")))
                {
                    xp3_raise(c, "XPST0008", "the type %s is not defined", local);
                }
                step->never = true;
            }
        }
        return;
    }
    if (!strcmp(name, "DocumentTest"))
    {
        step->test = XP3_TEST_DOCUMENT;
        XMQNode *e = xp3_first_element(t);
        if (e)
        {
            step->element_test = xp3_new_step(c, XP3_AXIS_SELF, XP3_TEST_ELEMENT);
            xp3_build_node_test(c, step->element_test, e);
            if (step->element_test->kind == XA_NOT_IMPLEMENTED)
            {
                step->kind = XA_NOT_IMPLEMENTED;
                step->str = step->element_test->str;
            }
        }
        return;
    }
    if (!strcmp(name, "SchemaElementTest") || !strcmp(name, "SchemaAttributeTest"))
    {
        xp3_raise(c, "XPST0008", "%s: there are no schema declarations",
                 !strcmp(name, "SchemaElementTest") ? "schema-element()" : "schema-attribute()");
    }
    step->kind = XA_NOT_IMPLEMENTED;
    step->str = "this node test";
}

static int xp3_axis_from_name(const char *name)
{
    static const char *names[] =
    {
        "child", "descendant", "attribute", "self", "descendant-or-self", "following-sibling",
        "following", "parent", "ancestor", "preceding-sibling", "preceding", "ancestor-or-self",
    };
    for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
    {
        if (!strcmp(names[i], name)) return i;
    }
    return -1;
}

static Xp3Ast *xp3_build_axis_step(Xp3Ctx *c, XMQNode *n)
{
    Xp3Ast *step = xp3_new_step(c, XP3_AXIS_CHILD, XP3_TEST_NODE);
    XMQNode *e = xp3_first_element(n);
    if (xp3_named(e, "ForwardAxis") || xp3_named(e, "ReverseAxis"))
    {
        const char *axis = xp3_trim(c, xp3_elem_text(c, e));
        if (!strcmp(axis, "namespace")) return xp3_not_implemented_ast(c, "the namespace axis");
        step->op = xp3_axis_from_name(axis);
        e = xp3_next_element(e);
        xp3_build_node_test(c, step, e);
    }
    else if (xp3_named(e, "AbbrevReverseStep"))
    {
        step->op = XP3_AXIS_PARENT;
        step->test = XP3_TEST_NODE;
    }
    else
    {
        // AbbrevForwardStep: @ is the attribute axis, so is attribute(), the others child.
        step->abbreviated = true;
        XMQNode *t = xp3_first_element(e);
        if (xp3_named(t, "AbbrevAttribute"))
        {
            step->op = XP3_AXIS_ATTRIBUTE;
            t = xp3_next_element(t);
        }
        else if (xp3_named(t, "AttributeTest"))
        {
            step->op = XP3_AXIS_ATTRIBUTE;
        }
        xp3_build_node_test(c, step, t);
    }
    // The predicates.
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        xp3_add_kid(c, step, xp3_build(c, xp3_first_element(e)));
    }
    return step;
}

static Xp3Ast *xp3_desc_or_self(Xp3Ctx *c)
{
    return xp3_new_step(c, XP3_AXIS_DESCENDANT_OR_SELF, XP3_TEST_NODE);
}

/** E1 op E2, where op is / or //. */
static Xp3Ast *xp3_path(Xp3Ctx *c, Xp3Ast *left, const char *op, Xp3Ast *right)
{
    if (!strcmp(op, "//")) left = xp3_binary(c, XA_PATH, 0, left, xp3_desc_or_self(c));
    return xp3_binary(c, XA_PATH, 0, left, right);
}

static Xp3Ast *xp3_build_relative_path(Xp3Ctx *c, XMQNode *n, Xp3Ast *left, const char *op)
{
    if (!xp3_named(n, "RelativePathExpr"))
    {
        Xp3Ast *r = xp3_build(c, n);
        return left ? xp3_path(c, left, op, r) : r;
    }
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *path = xp3_build(c, e);
    if (left) path = xp3_path(c, left, op, path);
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        const char *sep = xp3_elem_text(c, e);
        e = xp3_next_element(e);
        path = xp3_path(c, path, sep, xp3_build(c, e));
    }
    return path;
}

static Xp3Ast *xp3_build_path(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *e = xp3_first_element(n);
    if (!xp3_named(e, "op")) return xp3_build_relative_path(c, e, NULL, NULL);
    const char *op = xp3_elem_text(c, e);
    Xp3Ast *root = xp3_new_ast(c, XA_ROOT);
    XMQNode *rel = xp3_next_element(e);
    if (!rel) return root;
    return xp3_build_relative_path(c, rel, root, op);
}

/* The functions of F&O 3.1 with their arities: a digit is an allowed number of
   arguments, a digit followed by + that number or more. fn is XP3_FN_NONE for a function
   that is not implemented yet. */
typedef struct
{
    const char *name;
    const char *arities;
    int fn; // Xp3Function
} Xp3FunctionInfo;

static const Xp3FunctionInfo xp3_fn_functions[] =
{
    { "abs", "1", XP3_FN_ABS },
    { "adjust-date-to-timezone", "12", XP3_FN_ADJUST_DATE_TO_TIMEZONE },
    { "adjust-dateTime-to-timezone", "12", XP3_FN_ADJUST_DATETIME_TO_TIMEZONE },
    { "adjust-time-to-timezone", "12", XP3_FN_ADJUST_TIME_TO_TIMEZONE },
    { "analyze-string", "23", XP3_FN_ANALYZE_STRING },
    { "apply", "2", XP3_FN_APPLY },
    { "available-environment-variables", "0", XP3_FN_AVAILABLE_ENVIRONMENT_VARIABLES },
    { "avg", "1", XP3_FN_AVG },
    { "base-uri", "01", XP3_FN_BASE_URI },
    { "boolean", "1", XP3_FN_BOOLEAN },
    { "ceiling", "1", XP3_FN_CEILING },
    { "codepoint-equal", "2", XP3_FN_CODEPOINT_EQUAL },
    { "codepoints-to-string", "1", XP3_FN_CODEPOINTS_TO_STRING },
    { "collation-key", "12", XP3_FN_COLLATION_KEY },
    { "collection", "01", XP3_FN_COLLECTION },
    { "compare", "23", XP3_FN_COMPARE },
    { "concat", "2+", XP3_FN_CONCAT },
    { "contains", "23", XP3_FN_CONTAINS },
    { "contains-token", "23", XP3_FN_CONTAINS_TOKEN },
    { "count", "1", XP3_FN_COUNT },
    { "current-date", "0", XP3_FN_CURRENT_DATE },
    { "current-dateTime", "0", XP3_FN_CURRENT_DATETIME },
    { "current-time", "0", XP3_FN_CURRENT_TIME },
    { "data", "01", XP3_FN_DATA },
    { "dateTime", "2", XP3_FN_DATETIME },
    { "day-from-date", "1", XP3_FN_DAY_FROM_DATE },
    { "day-from-dateTime", "1", XP3_FN_DAY_FROM_DATETIME },
    { "days-from-duration", "1", XP3_FN_DAYS_FROM_DURATION },
    { "deep-equal", "23", XP3_FN_DEEP_EQUAL },
    { "default-collation", "0", XP3_FN_DEFAULT_COLLATION },
    { "default-language", "0", XP3_FN_DEFAULT_LANGUAGE },
    { "distinct-values", "12", XP3_FN_DISTINCT_VALUES },
    { "doc", "1", XP3_FN_DOC },
    { "doc-available", "1", XP3_FN_DOC_AVAILABLE },
    { "document-uri", "01", XP3_FN_DOCUMENT_URI },
    { "element-with-id", "12", XP3_FN_ELEMENT_WITH_ID },
    { "empty", "1", XP3_FN_EMPTY },
    { "encode-for-uri", "1", XP3_FN_ENCODE_FOR_URI },
    { "ends-with", "23", XP3_FN_ENDS_WITH },
    { "environment-variable", "1", XP3_FN_ENVIRONMENT_VARIABLE },
    { "error", "0123", XP3_FN_ERROR },
    { "escape-html-uri", "1", XP3_FN_ESCAPE_HTML_URI },
    { "exactly-one", "1", XP3_FN_EXACTLY_ONE },
    { "exists", "1", XP3_FN_EXISTS },
    { "false", "0", XP3_FN_FALSE },
    { "filter", "2", XP3_FN_FILTER },
    { "floor", "1", XP3_FN_FLOOR },
    { "fold-left", "3", XP3_FN_FOLD_LEFT },
    { "fold-right", "3", XP3_FN_FOLD_RIGHT },
    { "for-each", "2", XP3_FN_FOR_EACH },
    { "for-each-pair", "3", XP3_FN_FOR_EACH_PAIR },
    { "format-date", "25", XP3_FN_FORMAT_DATE },
    { "format-dateTime", "25", XP3_FN_FORMAT_DATETIME },
    { "format-integer", "23", XP3_FN_FORMAT_INTEGER },
    { "format-number", "23", XP3_FN_FORMAT_NUMBER },
    { "format-time", "25", XP3_FN_FORMAT_TIME },
    { "function-arity", "1", XP3_FN_FUNCTION_ARITY },
    { "function-lookup", "2", XP3_FN_FUNCTION_LOOKUP },
    { "function-name", "1", XP3_FN_FUNCTION_NAME },
    { "generate-id", "01", XP3_FN_GENERATE_ID },
    { "has-children", "01", XP3_FN_HAS_CHILDREN },
    { "head", "1", XP3_FN_HEAD },
    { "hours-from-dateTime", "1", XP3_FN_HOURS_FROM_DATETIME },
    { "hours-from-duration", "1", XP3_FN_HOURS_FROM_DURATION },
    { "hours-from-time", "1", XP3_FN_HOURS_FROM_TIME },
    { "id", "12", XP3_FN_ID },
    { "idref", "12", XP3_FN_IDREF },
    { "implicit-timezone", "0", XP3_FN_IMPLICIT_TIMEZONE },
    { "in-scope-prefixes", "1", XP3_FN_IN_SCOPE_PREFIXES },
    { "index-of", "23", XP3_FN_INDEX_OF },
    { "innermost", "1", XP3_FN_INNERMOST },
    { "insert-before", "3", XP3_FN_INSERT_BEFORE },
    { "iri-to-uri", "1", XP3_FN_IRI_TO_URI },
    { "json-doc", "12", XP3_FN_JSON_DOC },
    { "json-to-xml", "12", XP3_FN_JSON_TO_XML },
    { "lang", "12", XP3_FN_LANG },
    { "last", "0", XP3_FN_LAST },
    { "load-xquery-module", "12", XP3_FN_NONE },
    { "local-name", "01", XP3_FN_LOCAL_NAME },
    { "local-name-from-QName", "1", XP3_FN_LOCAL_NAME_FROM_QNAME },
    { "lower-case", "1", XP3_FN_LOWER_CASE },
    { "matches", "23", XP3_FN_MATCHES },
    { "max", "12", XP3_FN_MAX },
    { "min", "12", XP3_FN_MIN },
    { "minutes-from-dateTime", "1", XP3_FN_MINUTES_FROM_DATETIME },
    { "minutes-from-duration", "1", XP3_FN_MINUTES_FROM_DURATION },
    { "minutes-from-time", "1", XP3_FN_MINUTES_FROM_TIME },
    { "month-from-date", "1", XP3_FN_MONTH_FROM_DATE },
    { "month-from-dateTime", "1", XP3_FN_MONTH_FROM_DATETIME },
    { "months-from-duration", "1", XP3_FN_MONTHS_FROM_DURATION },
    { "name", "01", XP3_FN_NAME },
    { "namespace-uri", "01", XP3_FN_NAMESPACE_URI },
    { "namespace-uri-for-prefix", "2", XP3_FN_NAMESPACE_URI_FOR_PREFIX },
    { "namespace-uri-from-QName", "1", XP3_FN_NAMESPACE_URI_FROM_QNAME },
    { "nilled", "01", XP3_FN_NILLED },
    { "node-name", "01", XP3_FN_NODE_NAME },
    { "normalize-space", "01", XP3_FN_NORMALIZE_SPACE },
    { "normalize-unicode", "12", XP3_FN_NORMALIZE_UNICODE },
    { "not", "1", XP3_FN_NOT },
    { "number", "01", XP3_FN_NUMBER },
    { "one-or-more", "1", XP3_FN_ONE_OR_MORE },
    { "outermost", "1", XP3_FN_OUTERMOST },
    { "parse-ietf-date", "1", XP3_FN_PARSE_IETF_DATE },
    { "parse-json", "12", XP3_FN_PARSE_JSON },
    { "parse-xml", "1", XP3_FN_PARSE_XML },
    { "parse-xml-fragment", "1", XP3_FN_PARSE_XML_FRAGMENT },
    { "path", "01", XP3_FN_PATH },
    { "position", "0", XP3_FN_POSITION },
    { "prefix-from-QName", "1", XP3_FN_PREFIX_FROM_QNAME },
    { "QName", "2", XP3_FN_QNAME },
    { "random-number-generator", "01", XP3_FN_RANDOM_NUMBER_GENERATOR },
    { "remove", "2", XP3_FN_REMOVE },
    { "replace", "34", XP3_FN_REPLACE },
    { "resolve-QName", "2", XP3_FN_RESOLVE_QNAME },
    { "resolve-uri", "12", XP3_FN_RESOLVE_URI },
    { "reverse", "1", XP3_FN_REVERSE },
    { "root", "01", XP3_FN_ROOT },
    { "round", "12", XP3_FN_ROUND },
    { "round-half-to-even", "12", XP3_FN_ROUND_HALF_TO_EVEN },
    { "seconds-from-dateTime", "1", XP3_FN_SECONDS_FROM_DATETIME },
    { "seconds-from-duration", "1", XP3_FN_SECONDS_FROM_DURATION },
    { "seconds-from-time", "1", XP3_FN_SECONDS_FROM_TIME },
    { "serialize", "12", XP3_FN_SERIALIZE },
    { "sort", "123", XP3_FN_SORT },
    { "starts-with", "23", XP3_FN_STARTS_WITH },
    { "static-base-uri", "0", XP3_FN_STATIC_BASE_URI },
    { "string", "01", XP3_FN_STRING },
    { "string-join", "12", XP3_FN_STRING_JOIN },
    { "string-length", "01", XP3_FN_STRING_LENGTH },
    { "string-to-codepoints", "1", XP3_FN_STRING_TO_CODEPOINTS },
    { "subsequence", "23", XP3_FN_SUBSEQUENCE },
    { "substring", "23", XP3_FN_SUBSTRING },
    { "substring-after", "23", XP3_FN_SUBSTRING_AFTER },
    { "substring-before", "23", XP3_FN_SUBSTRING_BEFORE },
    { "sum", "12", XP3_FN_SUM },
    { "tail", "1", XP3_FN_TAIL },
    { "timezone-from-date", "1", XP3_FN_TIMEZONE_FROM_DATE },
    { "timezone-from-dateTime", "1", XP3_FN_TIMEZONE_FROM_DATETIME },
    { "timezone-from-time", "1", XP3_FN_TIMEZONE_FROM_TIME },
    { "tokenize", "123", XP3_FN_TOKENIZE },
    { "trace", "12", XP3_FN_TRACE },
    { "transform", "1", XP3_FN_TRANSFORM },
    { "translate", "3", XP3_FN_TRANSLATE },
    { "true", "0", XP3_FN_TRUE },
    { "unordered", "1", XP3_FN_UNORDERED },
    { "unparsed-text", "12", XP3_FN_UNPARSED_TEXT },
    { "unparsed-text-available", "12", XP3_FN_UNPARSED_TEXT_AVAILABLE },
    { "unparsed-text-lines", "12", XP3_FN_UNPARSED_TEXT_LINES },
    { "upper-case", "1", XP3_FN_UPPER_CASE },
    { "uri-collection", "01", XP3_FN_URI_COLLECTION },
    { "xml-to-json", "12", XP3_FN_XML_TO_JSON },
    { "year-from-date", "1", XP3_FN_YEAR_FROM_DATE },
    { "year-from-dateTime", "1", XP3_FN_YEAR_FROM_DATETIME },
    { "years-from-duration", "1", XP3_FN_YEARS_FROM_DURATION },
    { "zero-or-one", "1", XP3_FN_ZERO_OR_ONE },
};

static const Xp3FunctionInfo xp3_math_functions[] =
{
    { "acos", "1", XP3_FN_MATH_ACOS }, { "asin", "1", XP3_FN_MATH_ASIN }, { "atan", "1", XP3_FN_MATH_ATAN },
    { "atan2", "2", XP3_FN_MATH_ATAN2 }, { "cos", "1", XP3_FN_MATH_COS }, { "exp", "1", XP3_FN_MATH_EXP },
    { "exp10", "1", XP3_FN_MATH_EXP10 }, { "log", "1", XP3_FN_MATH_LOG }, { "log10", "1", XP3_FN_MATH_LOG10 },
    { "pi", "0", XP3_FN_MATH_PI }, { "pow", "2", XP3_FN_MATH_POW }, { "sin", "1", XP3_FN_MATH_SIN },
    { "sqrt", "1", XP3_FN_MATH_SQRT }, { "tan", "1", XP3_FN_MATH_TAN },
};

static const Xp3FunctionInfo xp3_map_functions[] =
{
    { "contains", "2", XP3_FN_MAP_CONTAINS }, { "entry", "2", XP3_FN_MAP_ENTRY }, { "find", "2", XP3_FN_MAP_FIND },
    { "for-each", "2", XP3_FN_MAP_FOR_EACH }, { "get", "2", XP3_FN_MAP_GET }, { "keys", "1", XP3_FN_MAP_KEYS },
    { "merge", "12", XP3_FN_MAP_MERGE }, { "put", "3", XP3_FN_MAP_PUT }, { "remove", "2", XP3_FN_MAP_REMOVE },
    { "size", "1", XP3_FN_MAP_SIZE },
};

static const Xp3FunctionInfo xp3_array_functions[] =
{
    { "append", "2", XP3_FN_ARRAY_APPEND }, { "filter", "2", XP3_FN_ARRAY_FILTER }, { "flatten", "1", XP3_FN_ARRAY_FLATTEN },
    { "fold-left", "3", XP3_FN_ARRAY_FOLD_LEFT }, { "fold-right", "3", XP3_FN_ARRAY_FOLD_RIGHT },
    { "for-each", "2", XP3_FN_ARRAY_FOR_EACH }, { "for-each-pair", "3", XP3_FN_ARRAY_FOR_EACH_PAIR },
    { "get", "2", XP3_FN_ARRAY_GET }, { "head", "1", XP3_FN_ARRAY_HEAD }, { "insert-before", "3", XP3_FN_ARRAY_INSERT_BEFORE },
    { "join", "1", XP3_FN_ARRAY_JOIN }, { "put", "3", XP3_FN_ARRAY_PUT }, { "remove", "2", XP3_FN_ARRAY_REMOVE },
    { "reverse", "1", XP3_FN_ARRAY_REVERSE }, { "size", "1", XP3_FN_ARRAY_SIZE }, { "sort", "123", XP3_FN_ARRAY_SORT },
    { "subarray", "23", XP3_FN_ARRAY_SUBARRAY }, { "tail", "1", XP3_FN_ARRAY_TAIL },
};

static const struct
{
    const char *uri;
    const char *prefix;
    const Xp3FunctionInfo *functions;
    size_t num_functions;
} xp3_function_libraries[] =
{
    { XP3_FN_NS, "fn", xp3_fn_functions, sizeof(xp3_fn_functions) / sizeof(xp3_fn_functions[0]) },
    { XP3_MATH_NS, "math", xp3_math_functions,
      sizeof(xp3_math_functions) / sizeof(xp3_math_functions[0]) },
    { "http://www.w3.org/2005/xpath-functions/map", "map", xp3_map_functions,
      sizeof(xp3_map_functions) / sizeof(xp3_map_functions[0]) },
    { "http://www.w3.org/2005/xpath-functions/array", "array", xp3_array_functions,
      sizeof(xp3_array_functions) / sizeof(xp3_array_functions[0]) },
};

static bool xp3_arity_allowed(const char *arities, size_t n)
{
    for (const char *p = arities; *p; p++)
    {
        size_t a = (size_t)(*p - '0');
        if (p[1] == '+')
        {
            if (n >= a) return true;
            p++;
        }
        else if (n == a) return true;
    }
    return false;
}

/** Make the call a call of a function of the host, NULL when it has no such function. */
static Xp3Ast *xp3_host_call(Xp3Ctx *c, Xp3Ast *call)
{
    const Xp3Names *names = c->st->names;
    if (!names || !names->find_function) return NULL;
    const Xp3HostFunction *hf = names->find_function(names->data, call->uri, call->local, call->num_kids);
    if (!hf) return NULL;
    call->kind = XA_HOST_CALL;
    call->host = hf;
    return call;
}

/** Find the function of the call (uri, local and the kids set) in the libraries and then
    the host: returns the call, the cast of a constructor function, or a not implemented
    node. Raises XPST0017 for an unknown function, or, when quiet, returns NULL. */
static Xp3Ast *xp3_resolve_call(Xp3Ctx *c, Xp3Ast *call, bool quiet)
{
    const char *uri = call->uri, *local = call->local;
    for (size_t l = 0; uri && l < sizeof(xp3_function_libraries) / sizeof(xp3_function_libraries[0]); l++)
    {
        if (strcmp(uri, xp3_function_libraries[l].uri)) continue;
        const char *prefix = xp3_function_libraries[l].prefix;
        for (size_t i = 0; i < xp3_function_libraries[l].num_functions; i++)
        {
            const Xp3FunctionInfo *fi = &xp3_function_libraries[l].functions[i];
            if (strcmp(fi->name, local)) continue;
            if (!xp3_arity_allowed(fi->arities, call->num_kids))
            {
                if (xp3_host_call(c, call)) return call;
                if (quiet) return NULL;
                xp3_raise(c, "XPST0017", "%s:%s does not take %zu argument%s", prefix, local, call->num_kids, call->num_kids == 1 ? "" : "s");
            }
            if (fi->fn == XP3_FN_NONE)
            {
                if (xp3_host_call(c, call)) return call;
                char what[200];
                snprintf(what, sizeof(what), "the function %s:%s#%zu", prefix, local, call->num_kids);
                return xp3_not_implemented_ast(c, xp3_strdup(c, what));
            }
            call->op = fi->fn;
            call->prefix = prefix;
            return call;
        }
        if (xp3_host_call(c, call)) return call;
        if (quiet) return NULL;
        xp3_raise(c, "XPST0017", "there is no function %s:%s", prefix, local);
    }
    if (uri && !strcmp(uri, XP3_XS_NS))
    {
        // The constructor function of an atomic or list type, xs:T($arg) is ($arg cast as xs:T?).
        int type = xp3_lookup_type(uri, local);
        bool list = type == XP3_TYPE_LIST;
        if (!list && (type < 0 || type == XP3_ANY_ATOMIC || type == XP3_NOTATION || type > XP3_NUMERIC))
        {
            if (quiet) return NULL;
            xp3_raise(c, "XPST0017", "there is no constructor function xs:%s", local);
        }
        if (call->num_kids != 1)
        {
            if (quiet) return NULL;
            xp3_raise(c, "XPST0017", "xs:%s takes one argument, not %zu", local, call->num_kids);
        }
        Xp3Ast *cast = xp3_new_ast(c, XA_CAST);
        cast->type = list ? xp3_list_item_type(local) : type;
        cast->list = list;
        cast->optional = true;
        cast->prefix = "xs";
        cast->uri = uri;
        cast->local = local;
        xp3_add_kid(c, cast, call->kids[0]);
        return cast;
    }
    if (xp3_host_call(c, call)) return call;
    if (quiet) return NULL;
    xp3_raise(c, "XPST0017", "unknown function Q{%s}%s#%zu", uri ? uri : "", local, call->num_kids);
    return NULL;
}

/** A reference f#arity to a known function, NULL when quiet and there is none. */
static Xp3Ast *xp3_function_ref(Xp3Ctx *c, const char *uri, const char *local, size_t arity, bool quiet)
{
    Xp3Ast *call = xp3_new_ast(c, XA_CALL);
    call->uri = uri;
    call->local = local;
    // The arguments only count here (a call of the reference copies the call with its own
    // arguments), so they share one placeholder.
    call->kids = (Xp3Ast**)xp3_alloc(c, (arity ? arity : 1) * sizeof(Xp3Ast*));
    Xp3Ast *placeholder = xp3_new_ast(c, XA_VALUE);
    for (size_t i = 0; i < arity; i++) call->kids[i] = placeholder;
    call->num_kids = call->cap_kids = arity;
    Xp3Ast *def = xp3_resolve_call(c, call, quiet);
    if (!def || def->kind == XA_NOT_IMPLEMENTED) return def;
    Xp3Ast *ref = xp3_new_ast(c, XA_FUNCTION_REF);
    ref->call = def;
    ref->arity = arity;
    ref->uri = uri;
    ref->local = local;
    ref->prefix = def->prefix;
    return ref;
}

/** A call of the function uri:local, with first as the first argument (of an arrow) if
    not NULL and the arguments of the ArgumentList args. With a placeholder ? it is a
    partial application: a dynamic call of a reference to the function. */
static Xp3Ast *xp3_make_call(Xp3Ctx *c, const char *uri, const char *local, Xp3Ast *first, XMQNode *args)
{
    Xp3Ast *call = xp3_new_ast(c, XA_CALL);
    call->local = local;
    call->uri = uri;
    bool partial = false;
    if (first) xp3_add_kid(c, call, first);
    for (XMQNode *a = xp3_first_element(args); a; a = xp3_next_element(a))
    {
        if (xp3_named(a, "ArgumentPlaceholder"))
        {
            partial = true;
            xp3_add_kid(c, call, xp3_new_ast(c, XA_PLACEHOLDER));
        }
        else xp3_add_kid(c, call, xp3_build(c, a));
    }
    if (!partial) return xp3_resolve_call(c, call, false);
    Xp3Ast *ref = xp3_function_ref(c, uri, local, call->num_kids, false);
    if (ref->kind == XA_NOT_IMPLEMENTED) return ref;
    Xp3Ast *dyn = xp3_new_ast(c, XA_DYNAMIC_CALL);
    xp3_add_kid(c, dyn, ref);
    for (size_t i = 0; i < call->num_kids; i++) xp3_add_kid(c, dyn, call->kids[i]);
    return dyn;
}

static Xp3Ast *xp3_build_call(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *name = xp3_first_element(n);
    const char *uri, *local;
    xp3_resolve_name(c, name, XP3_FN_NS, &uri, &local);
    return xp3_make_call(c, uri, local, NULL, xp3_next_element(name));
}

/** A dynamic call of the function expression fn, with first as the first argument if not
    NULL and the arguments of the ArgumentList args. */
static Xp3Ast *xp3_make_dynamic_call(Xp3Ctx *c, Xp3Ast *fn, Xp3Ast *first, XMQNode *args)
{
    Xp3Ast *dyn = xp3_new_ast(c, XA_DYNAMIC_CALL);
    xp3_add_kid(c, dyn, fn);
    if (first) xp3_add_kid(c, dyn, first);
    for (XMQNode *a = xp3_first_element(args); a; a = xp3_next_element(a))
    {
        xp3_add_kid(c, dyn, xp3_named(a, "ArgumentPlaceholder") ? xp3_new_ast(c, XA_PLACEHOLDER) : xp3_build(c, a));
    }
    return dyn;
}

static bool xp3_same_uri(const char *a, const char *b)
{
    return !strcmp(a ? a : "", b ? b : "");
}

/** Bring a variable into scope, returns its slot. */
static size_t xp3_push_var(Xp3Ctx *c, const char *uri, const char *local)
{
    if (c->num_scope == c->cap_scope)
    {
        size_t cap = c->cap_scope ? c->cap_scope * 2 : 8;
        Xp3VarName *a = (Xp3VarName*)xp3_alloc(c, cap * sizeof(Xp3VarName));
        if (c->num_scope) memcpy(a, c->scope, c->num_scope * sizeof(Xp3VarName));
        c->scope = a;
        c->cap_scope = cap;
    }
    c->scope[c->num_scope].uri = uri;
    c->scope[c->num_scope].local = local;
    c->num_scope++;
    // The slots are counted from the start of the frame of the innermost inline function.
    size_t base = c->num_frames ? c->frames[c->num_frames - 1].base : 0;
    size_t used = c->num_scope - base;
    if (used > c->num_slots) c->num_slots = used;
    return used - 1;
}

/** A reference to the variable as seen from the frame level (0 is the expression, level
    k the k:th inline function). A variable of an enclosing frame is captured: it becomes
    part of the closure of the inline function, evaluated when the function item is made. */
static Xp3Ast *xp3_var_ref(Xp3Ctx *c, const char *uri, const char *local, size_t level)
{
    size_t base = level ? c->frames[level - 1].base : 0;
    size_t top = level < c->num_frames ? c->frames[level].base : c->num_scope;
    for (size_t i = top; i > base; i--)
    {
        if (xp3_same_uri(c->scope[i-1].uri, uri) && !strcmp(c->scope[i-1].local, local))
        {
            Xp3Ast *a = xp3_new_ast(c, XA_VAR);
            a->slot = i - 1 - base;
            return a;
        }
    }
    if (level == 0)
    {
        const Xp3Names *names = c->st->names;
        size_t id = 0;
        if (names && names->find_variable && names->find_variable(names->data, uri, local, &id))
        {
            Xp3Ast *a = xp3_new_ast(c, XA_HOST_VAR);
            a->slot = id;
            return a;
        }
        xp3_raise(c, "XPST0008", "the variable $%s%s%s%s is not declared", uri ? "Q{" : "", uri ? uri : "", uri ? "}" : "", local);
    }
    Xp3Ast *fn = c->frames[level - 1].fn;
    size_t k = 0;
    for (; k < fn->num_captures; k++)
    {
        if (xp3_same_uri(fn->capture_uris[k], uri) && !strcmp(fn->capture_locals[k], local)) break;
    }
    if (k == fn->num_captures)
    {
        Xp3Ast *outer = xp3_var_ref(c, uri, local, level - 1);
        Xp3Ast **captures = (Xp3Ast**)xp3_alloc(c, (k + 1) * sizeof(Xp3Ast*));
        const char **uris = (const char**)xp3_alloc(c, (k + 1) * sizeof(const char*));
        const char **locals = (const char**)xp3_alloc(c, (k + 1) * sizeof(const char*));
        if (k)
        {
            memcpy(captures, fn->captures, k * sizeof(Xp3Ast*));
            memcpy(uris, fn->capture_uris, k * sizeof(const char*));
            memcpy(locals, fn->capture_locals, k * sizeof(const char*));
        }
        captures[k] = outer;
        uris[k] = uri;
        locals[k] = local;
        fn->captures = captures;
        fn->capture_uris = uris;
        fn->capture_locals = locals;
        fn->num_captures = k + 1;
    }
    Xp3Ast *a = xp3_new_ast(c, XA_VAR);
    a->slot = k;
    a->captured = true;
    return a;
}

/** The bindings of for, let, some and every, starting with the binding element b. They
    are followed by the return or satisfies expression. Several bindings nest: for $x in
    A, $y in B return R is for $x in A return for $y in B return R. The expression of a
    binding sees the variables before it, but not its own. */
static Xp3Ast *xp3_build_bindings(Xp3Ctx *c, XMQNode *b, int kind)
{
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the expression nests too deeply");
    XMQNode *name = xp3_first_element(b);
    const char *uri, *local;
    xp3_resolve_name(c, name, NULL, &uri, &local);
    Xp3Ast *a = xp3_new_ast(c, kind);
    xp3_add_kid(c, a, xp3_build(c, xp3_next_element(name)));
    a->slot = xp3_push_var(c, uri, local);
    XMQNode *next = xp3_next_element(b);
    bool more = xp3_named(next, xml_node_name(b));
    xp3_add_kid(c, a, more ? xp3_build_bindings(c, next, kind) : xp3_build(c, next));
    c->num_scope--;
    c->depth--;
    return a;
}

/** The lookup ?K on base (NULL for the unary lookup), k is the KeySpecifier. */
static Xp3Ast *xp3_build_lookup(Xp3Ctx *c, Xp3Ast *base, XMQNode *k)
{
    Xp3Ast *a = xp3_new_ast(c, XA_LOOKUP);
    xp3_add_kid(c, a, base);
    XMQNode *key = xp3_first_element(k);
    if (xp3_named(key, "Wildcard")) a->wildcard_local = true;
    else if (xp3_named(key, "NCName"))
    {
        Xp3Ast *s = xp3_new_ast(c, XA_STRING);
        s->str = xp3_trim(c, xp3_elem_text(c, key));
        xp3_add_kid(c, a, s);
    }
    else xp3_add_kid(c, a, xp3_build(c, key));
    return a;
}

static Xp3Ast *xp3_build_postfix(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *cur = xp3_build(c, e);
    Xp3Ast *filter = NULL; // The filter made by the last predicates, more are added to it.
    for (e = xp3_next_element(e); e; e = xp3_next_element(e))
    {
        if (xp3_named(e, "ArgumentList"))
        {
            cur = xp3_make_dynamic_call(c, cur, NULL, e);
            filter = NULL;
        }
        else if (xp3_named(e, "Lookup"))
        {
            cur = xp3_build_lookup(c, cur, xp3_first_element(e));
            filter = NULL;
        }
        else
        {
            if (!filter)
            {
                filter = xp3_new_ast(c, XA_FILTER);
                xp3_add_kid(c, filter, cur);
                cur = filter;
            }
            xp3_add_kid(c, filter, xp3_build(c, xp3_first_element(e)));
        }
    }
    return cur;
}

/** E => f(args) => $g(args)... */
static Xp3Ast *xp3_build_arrow(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *e = xp3_first_element(n);
    Xp3Ast *cur = xp3_build(c, e);
    for (XMQNode *spec = xp3_next_element(e); spec; spec = xp3_next_element(xp3_next_element(spec)))
    {
        XMQNode *target = xp3_first_element(spec);
        XMQNode *args = xp3_next_element(spec);
        if (xp3_named(target, "VarRef") || xp3_named(target, "ParenthesizedExpr"))
        {
            cur = xp3_make_dynamic_call(c, xp3_build(c, target), cur, args);
        }
        else
        {
            const char *uri, *local;
            xp3_resolve_name(c, target, XP3_FN_NS, &uri, &local);
            cur = xp3_make_call(c, uri, local, cur, args);
        }
    }
    return cur;
}

static Xp3SeqType *xp3_build_seqtype(Xp3Ctx *c, XMQNode *n, const char **later);

/** function ($p as T, ...) as R { body } */
static Xp3Ast *xp3_build_inline(Xp3Ctx *c, XMQNode *n)
{
    Xp3Ast *a = xp3_new_ast(c, XA_INLINE);
    if (c->num_frames == c->cap_frames)
    {
        size_t cap = c->cap_frames ? c->cap_frames * 2 : 4;
        Xp3BuildFrame *fr = (Xp3BuildFrame*)xp3_alloc(c, cap * sizeof(Xp3BuildFrame));
        if (c->num_frames) memcpy(fr, c->frames, c->num_frames * sizeof(Xp3BuildFrame));
        c->frames = fr;
        c->cap_frames = cap;
    }
    size_t base = c->num_scope;
    c->frames[c->num_frames].base = base;
    c->frames[c->num_frames].fn = a;
    c->num_frames++;
    size_t saved_slots = c->num_slots;
    c->num_slots = 0;
    size_t num_params = 0;
    for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e)) if (xp3_named(e, "Param")) num_params++;
    a->param_types = (Xp3SeqType**)xp3_alloc(c, (num_params ? num_params : 1) * sizeof(Xp3SeqType*));
    const char *later = NULL;
    Xp3Ast *body = NULL;
    for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e))
    {
        if (xp3_named(e, "Param"))
        {
            XMQNode *name = xp3_first_element(e);
            const char *uri, *local;
            xp3_resolve_name(c, name, NULL, &uri, &local);
            for (size_t i = base; i < c->num_scope; i++)
            {
                if (xp3_same_uri(c->scope[i].uri, uri) && !strcmp(c->scope[i].local, local))
                {
                    xp3_raise(c, "XQST0039", "the parameter $%s is declared twice", local);
                }
            }
            XMQNode *td = xp3_next_element(name);
            const char *l = NULL;
            a->param_types[a->num_params++] = td ? xp3_build_seqtype(c, xp3_first_element(td), &l) : NULL;
            if (l) later = l;
            xp3_push_var(c, uri, local);
        }
        else if (xp3_named(e, "SequenceType"))
        {
            const char *l = NULL;
            a->seqtype = xp3_build_seqtype(c, e, &l);
            if (l) later = l;
        }
        else if (xp3_named(e, "FunctionBody"))
        {
            XMQNode *b = xp3_first_element(e);
            body = b ? xp3_build(c, b) : xp3_new_ast(c, XA_SEQUENCE);
        }
    }
    xp3_add_kid(c, a, body);
    a->num_slots = c->num_slots;
    c->num_slots = saved_slots;
    c->num_scope = base;
    c->num_frames--;
    if (later) return xp3_not_implemented_ast(c, later);
    return a;
}

static Xp3Ast *xp3_build_number(Xp3Ctx *c, XMQNode *n, const char *name)
{
    const char *t = xp3_trim(c, xp3_elem_text(c, n));
    Xp3Ast *a;
    if (!strcmp(name, "DoubleLiteral"))
    {
        a = xp3_new_ast(c, XA_DOUBLE);
        a->d = strtod(t, NULL);
        a->str = t;
        return a;
    }
    bool integer = !strcmp(name, "IntegerLiteral");
    a = xp3_new_ast(c, integer ? XA_INTEGER : XA_DECIMAL);
    a->str = t;
    if (xp3_dec_parse(t, strlen(t), integer, &a->dec) != XP3_DEC_OK)
    {
        xp3_raise(c, "FOAR0002", "the number %s is too large, the limit is 38 digits", t);
    }
    return a;
}

/** The type of a cast (SingleType) or of an AtomicOrUnionType, raises the static errors. */
static int xp3_build_type_name(Xp3Ctx *c, XMQNode *name, bool cast, const char **later)
{
    const char *uri, *local;
    xp3_resolve_name(c, name, c->st->default_element_namespace, &uri, &local);
    int type = xp3_lookup_type(uri, local);
    *later = NULL;
    // A list type can be the target of a cast (the caller handles it), but it is not an
    // item type of a sequence type.
    if (type == XP3_TYPE_LIST)
    {
        if (cast) return type;
        xp3_raise(c, "XPST0051", "xs:%s is a list type, not an atomic type", local);
    }
    if (cast && (type == XP3_ANY_ATOMIC || type == XP3_NOTATION ||
                 (type == XP3_TYPE_NOT_ATOMIC && !strcmp(local, "anySimpleType"))))
    {
        xp3_raise(c, "XPST0080", "cannot cast to xs:%s", local);
    }
    // An unknown or non atomic type is XQST0052 in a cast (XPath 3.1 3.14.2), XPST0051 in a
    // sequence type.
    if (type < 0) xp3_raise(c, cast ? "XQST0052" : "XPST0051", "%s%s is not an atomic type", uri && !strcmp(uri, XP3_XS_NS) ? "xs:" : "", local);
    return type;
}

/** E cast as T, E castable as T. */
static Xp3Ast *xp3_build_cast(Xp3Ctx *c, XMQNode *n, int kind)
{
    XMQNode *e = xp3_first_element(n);
    XMQNode *single = xp3_next_element(e);
    XMQNode *name = xp3_first_element(single);
    const char *later;
    int type = xp3_build_type_name(c, name, true, &later);
    Xp3Ast *a = xp3_new_ast(c, kind);
    if (type == XP3_TYPE_LIST)
    {
        const char *uri;
        xp3_resolve_name(c, name, c->st->default_element_namespace, &uri, &a->local);
        a->type = xp3_list_item_type(a->local);
        a->list = true;
    }
    else
    {
        a->type = type;
    }
    a->optional = xp3_next_element(name) != NULL;
    xp3_add_kid(c, a, xp3_build(c, e));
    return a;
}

static Xp3SeqType *xp3_build_seqtype(Xp3Ctx *c, XMQNode *n, const char **later)
{
    Xp3SeqType *st = (Xp3SeqType*)xp3_alloc(c, sizeof(Xp3SeqType));
    *later = NULL;
    XMQNode *e = xp3_first_element(n);
    if (xp3_named(e, "EmptySequenceTest"))
    {
        st->kind = XP3_ST_EMPTY;
        return st;
    }
    XMQNode *occ = xp3_next_element(e);
    if (occ && xp3_named(occ, "OccurrenceIndicator")) st->occurrence = xp3_trim(c, xp3_elem_text(c, occ))[0];
    while (xp3_named(e, "ParenthesizedItemType")) e = xp3_first_element(e);
    const char *name = xml_node_name(e);
    if (!strcmp(name, "AnyItemTest"))
    {
        st->kind = XP3_ST_ITEM;
    }
    else if (!strcmp(name, "AtomicOrUnionType"))
    {
        st->kind = XP3_ST_ATOMIC;
        st->atomic = xp3_build_type_name(c, xp3_first_element(e), false, later);
    }
    else if (!strcmp(name, "AnyFunctionTest") || !strcmp(name, "AnyMapTest") || !strcmp(name, "AnyArrayTest"))
    {
        st->kind = name[3] == 'F' ? XP3_ST_FUNCTION : (name[3] == 'M' ? XP3_ST_MAP : XP3_ST_ARRAY);
        st->any = true;
    }
    else if (!strcmp(name, "TypedFunctionTest"))
    {
        st->kind = XP3_ST_FUNCTION;
        size_t num = 0;
        for (XMQNode *t = xp3_first_element(e); t; t = xp3_next_element(t)) num++;
        st->params = (Xp3SeqType**)xp3_alloc(c, num * sizeof(Xp3SeqType*));
        for (XMQNode *t = xp3_first_element(e); t; t = xp3_next_element(t))
        {
            const char *l = NULL;
            Xp3SeqType *pt = xp3_build_seqtype(c, t, &l);
            if (l) *later = l;
            if (xp3_next_element(t)) st->params[st->num_params++] = pt;
            else st->ret = pt;
        }
    }
    else if (!strcmp(name, "TypedMapTest"))
    {
        st->kind = XP3_ST_MAP;
        XMQNode *k = xp3_first_element(e);
        const char *l = NULL;
        st->atomic = xp3_build_type_name(c, xp3_first_element(k), false, &l);
        if (l) *later = l;
        l = NULL;
        st->ret = xp3_build_seqtype(c, xp3_next_element(k), &l);
        if (l) *later = l;
    }
    else if (!strcmp(name, "TypedArrayTest"))
    {
        st->kind = XP3_ST_ARRAY;
        const char *l = NULL;
        st->ret = xp3_build_seqtype(c, xp3_first_element(e), &l);
        if (l) *later = l;
    }
    else
    {
        st->kind = XP3_ST_NODE;
        st->test = xp3_new_step(c, XP3_AXIS_SELF, XP3_TEST_NODE);
        xp3_build_node_test(c, st->test, e);
        if (st->test->kind == XA_NOT_IMPLEMENTED) *later = st->test->str;
    }
    return st;
}

/** E instance of T, E treat as T. */
static Xp3Ast *xp3_build_seqtype_expr(Xp3Ctx *c, XMQNode *n, int kind)
{
    XMQNode *e = xp3_first_element(n);
    const char *later;
    Xp3SeqType *st = xp3_build_seqtype(c, xp3_next_element(e), &later);
    if (later) return xp3_not_implemented_ast(c, later);
    Xp3Ast *a = xp3_new_ast(c, kind);
    a->seqtype = st;
    xp3_add_kid(c, a, xp3_build(c, e));
    return a;
}

static Xp3Ast *xp3_build(Xp3Ctx *c, XMQNode *n)
{
    // Pass the precedence levels that have a single operand and no operator.
    while (xp3_is_level(n) && xp3_num_elements(n) == 1)
    {
        XMQNode *only = xp3_first_element(n);
        if (xp3_named(only, "op")) break;
        n = only;
    }
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the expression nests too deeply");
    Xp3Ast *a = NULL;
    const char *name = xml_node_name(n);
    if (!strcmp(name, "Expr"))
    {
        a = xp3_new_ast(c, XA_SEQUENCE);
        for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e)) xp3_add_kid(c, a, xp3_build(c, e));
    }
    else if (!strcmp(name, "ParenthesizedExpr"))
    {
        XMQNode *e = xp3_first_element(n);
        a = e ? xp3_build(c, e) : xp3_new_ast(c, XA_SEQUENCE);
        a->in_parentheses = true;
    }
    else if (!strcmp(name, "OrExpr")) a = xp3_build_chain(c, n, XA_OR);
    else if (!strcmp(name, "AndExpr")) a = xp3_build_chain(c, n, XA_AND);
    else if (!strcmp(name, "StringConcatExpr")) a = xp3_build_chain(c, n, XA_CONCAT);
    else if (!strcmp(name, "UnionExpr")) a = xp3_build_chain(c, n, XA_UNION);
    else if (!strcmp(name, "SimpleMapExpr")) a = xp3_build_chain(c, n, XA_MAP);
    else if (!strcmp(name, "RangeExpr")) a = xp3_build_chain(c, n, XA_RANGE);
    else if (!strcmp(name, "AdditiveExpr") || !strcmp(name, "MultiplicativeExpr") || !strcmp(name, "IntersectExceptExpr"))
    {
        a = xp3_build_ops(c, n);
    }
    else if (!strcmp(name, "ComparisonExpr"))
    {
        XMQNode *l = xp3_first_element(n);
        XMQNode *op = xp3_next_element(l);
        XMQNode *r = xp3_next_element(op);
        const char *o = xp3_trim(c, xp3_elem_text(c, op));
        int kind = xp3_named(op, "GeneralComp") ? XA_GENERAL_COMP : xp3_named(op, "ValueComp") ? XA_VALUE_COMP : XA_NODE_COMP;
        int code = XP3_OP_EQ;
        if (!strcmp(o, "=") || !strcmp(o, "eq")) code = XP3_OP_EQ;
        else if (!strcmp(o, "!=") || !strcmp(o, "ne")) code = XP3_OP_NE;
        else if (!strcmp(o, "<") || !strcmp(o, "lt")) code = XP3_OP_LT;
        else if (!strcmp(o, "<=") || !strcmp(o, "le")) code = XP3_OP_LE;
        else if (!strcmp(o, ">") || !strcmp(o, "gt")) code = XP3_OP_GT;
        else if (!strcmp(o, ">=") || !strcmp(o, "ge")) code = XP3_OP_GE;
        else if (!strcmp(o, "is")) code = XP3_OP_IS;
        else if (!strcmp(o, "<<")) code = XP3_OP_PRECEDES;
        else if (!strcmp(o, ">>")) code = XP3_OP_FOLLOWS;
        // The left operand first, its static error is the one that is reported.
        Xp3Ast *left = xp3_build(c, l);
        a = xp3_binary(c, kind, code, left, xp3_build(c, r));
    }
    else if (!strcmp(name, "UnaryExpr"))
    {
        bool negate = false;
        XMQNode *e = xp3_first_element(n);
        for (; e && xp3_named(e, "op"); e = xp3_next_element(e))
        {
            if (!strcmp(xp3_trim(c, xp3_elem_text(c, e)), "-")) negate = !negate;
        }
        a = xp3_new_ast(c, XA_UNARY);
        a->op = negate ? XP3_OP_SUB : XP3_OP_ADD;
        xp3_add_kid(c, a, xp3_build(c, e));
    }
    else if (!strcmp(name, "PathExpr")) a = xp3_build_path(c, n);
    else if (!strcmp(name, "RelativePathExpr")) a = xp3_build_relative_path(c, n, NULL, NULL);
    else if (!strcmp(name, "AxisStep")) a = xp3_build_axis_step(c, n);
    else if (!strcmp(name, "PostfixExpr")) a = xp3_build_postfix(c, n);
    else if (!strcmp(name, "IntegerLiteral") || !strcmp(name, "DecimalLiteral") || !strcmp(name, "DoubleLiteral"))
    {
        a = xp3_build_number(c, n, name);
    }
    else if (!strcmp(name, "StringLiteral"))
    {
        a = xp3_new_ast(c, XA_STRING);
        a->str = xp3_elem_text(c, n);
    }
    else if (!strcmp(name, "ContextItemExpr")) a = xp3_new_ast(c, XA_CONTEXT);
    else if (!strcmp(name, "FunctionCall")) a = xp3_build_call(c, n);
    else if (!strcmp(name, "VarRef"))
    {
        const char *uri, *local;
        xp3_resolve_name(c, xp3_first_element(n), NULL, &uri, &local);
        a = xp3_var_ref(c, uri, local, c->num_frames);
    }
    else if (!strcmp(name, "ForExpr")) a = xp3_build_bindings(c, xp3_first_element(n), XA_FOR);
    else if (!strcmp(name, "LetExpr")) a = xp3_build_bindings(c, xp3_first_element(n), XA_LET);
    else if (!strcmp(name, "QuantifiedExpr"))
    {
        XMQNode *q = xp3_first_element(n);
        int kind = !strcmp(xp3_trim(c, xp3_elem_text(c, q)), "some") ? XA_SOME : XA_EVERY;
        a = xp3_build_bindings(c, xp3_next_element(q), kind);
    }
    else if (!strcmp(name, "IfExpr"))
    {
        a = xp3_new_ast(c, XA_IF);
        for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e)) xp3_add_kid(c, a, xp3_build(c, e));
    }
    else if (!strcmp(name, "InstanceofExpr")) a = xp3_build_seqtype_expr(c, n, XA_INSTANCE_OF);
    else if (!strcmp(name, "TreatExpr")) a = xp3_build_seqtype_expr(c, n, XA_TREAT);
    else if (!strcmp(name, "CastableExpr")) a = xp3_build_cast(c, n, XA_CASTABLE);
    else if (!strcmp(name, "CastExpr")) a = xp3_build_cast(c, n, XA_CAST);
    else if (!strcmp(name, "ArrowExpr")) a = xp3_build_arrow(c, n);
    else if (!strcmp(name, "NamedFunctionRef"))
    {
        XMQNode *qn = xp3_first_element(n);
        const char *uri, *local;
        xp3_resolve_name(c, qn, XP3_FN_NS, &uri, &local);
        Xp3Dec d;
        const char *digits = xp3_trim(c, xp3_elem_text(c, xp3_next_element(qn)));
        int64_t arity = 0;
        if (xp3_dec_parse(digits, strlen(digits), true, &d) != XP3_DEC_OK || !xp3_dec_to_int64(d, &arity) || arity > XP3_MAX_ARITY)
        {
            xp3_raise(c, "FOAR0002", "there are no functions of %s arguments", digits);
        }
        a = xp3_function_ref(c, uri, local, (size_t)arity, false);
    }
    else if (!strcmp(name, "InlineFunctionExpr")) a = xp3_build_inline(c, n);
    else if (!strcmp(name, "MapConstructor"))
    {
        a = xp3_new_ast(c, XA_MAP_CONSTRUCTOR);
        for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e))
        {
            XMQNode *k = xp3_first_element(e);
            xp3_add_kid(c, a, xp3_build(c, k));
            xp3_add_kid(c, a, xp3_build(c, xp3_next_element(k)));
        }
    }
    else if (!strcmp(name, "SquareArrayConstructor"))
    {
        a = xp3_new_ast(c, XA_SQUARE_ARRAY);
        for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e)) xp3_add_kid(c, a, xp3_build(c, e));
    }
    else if (!strcmp(name, "CurlyArrayConstructor"))
    {
        a = xp3_new_ast(c, XA_CURLY_ARRAY);
        XMQNode *e = xp3_first_element(n);
        xp3_add_kid(c, a, e ? xp3_build(c, e) : xp3_new_ast(c, XA_SEQUENCE));
    }
    else if (!strcmp(name, "UnaryLookup")) a = xp3_build_lookup(c, NULL, xp3_first_element(n));
    else
    {
        a = xp3_not_implemented_ast(c, xp3_strdup(c, name));
    }
    c->depth--;
    return a;
}

// Evaluation ///////////////////////////////////////////////////////////////////////////

static Xp3Seq xp3_eval(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f);

XP3_OUTLINE static Xp3Item xp3_context_item(Xp3Ctx *c, Xp3Focus *f)
{
    if (!f->has_item) xp3_raise(c, "XPDY0002", "there is no context item");
    return f->item;
}

/** Zero or one atomic value, XPTY0004 for more. */
static bool xp3_atomic_opt(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, const char *what, Xp3Item *out)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a, f));
    if (s.n == 0) return false;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "the %s is a sequence of %zu items, expected at most one", what, s.n);
    *out = s.it[0];
    return true;
}

static const char *xp3_op_name(int op)
{
    switch (op)
    {
    case XP3_OP_ADD: return "+";
    case XP3_OP_SUB: return "-";
    case XP3_OP_MUL: return "*";
    case XP3_OP_DIV: return "div";
    case XP3_OP_IDIV: return "idiv";
    case XP3_OP_MOD: return "mod";
    }
    return "?";
}

/** Prepare an operand of arithmetic: untyped becomes xs:double, others must be numeric. */
static Xp3Item xp3_numeric_operand(Xp3Ctx *c, Xp3Item it, int op)
{
    if (it.t == XP3_UNTYPED) return xp3_double_item(XP3_DOUBLE, xp3_untyped_to_double(c, it.v.s));
    if (!xp3_is_numeric(it.t))
    {
        xp3_raise(c, "XPTY0004", "the operator %s is not defined for %s", xp3_op_name(op), xp3_type_name(it.t));
    }
    return it;
}

/** Arithmetic on two decimals, the result is xs:integer when both are integers (except
    for div) and xs:decimal otherwise. */
static Xp3Item xp3_arith_decimal(Xp3Ctx *c, int op, Xp3Item x, Xp3Item y)
{
    Xp3Dec r;
    Xp3DecStatus st = XP3_DEC_OK;
    bool integers = xp3_is_integer(x.t) && xp3_is_integer(y.t);
    switch (op)
    {
    case XP3_OP_ADD: st = xp3_dec_add(x.v.dec, y.v.dec, &r); break;
    case XP3_OP_SUB: st = xp3_dec_sub(x.v.dec, y.v.dec, &r); break;
    case XP3_OP_MUL: st = xp3_dec_mul(x.v.dec, y.v.dec, &r); break;
    case XP3_OP_DIV: st = xp3_dec_div(x.v.dec, y.v.dec, &r); integers = false; break;
    case XP3_OP_IDIV: st = xp3_dec_idiv(x.v.dec, y.v.dec, &r); integers = true; break;
    case XP3_OP_MOD: st = xp3_dec_mod(x.v.dec, y.v.dec, &r); break;
    }
    if (st == XP3_DEC_DIV_ZERO) xp3_raise(c, "FOAR0001", "%s by zero", op == XP3_OP_MOD ? "modulus" : "division");
    if (st == XP3_DEC_OVERFLOW)
    {
        xp3_raise(c, "FOAR0002", "the result of %s %s %s does not fit in 38 digits",
                  xp3_to_string(c, x), xp3_op_name(op), xp3_to_string(c, y));
    }
    return xp3_dec_item(integers ? XP3_INTEGER : XP3_DECIMAL, r);
}

/** The seconds of a duration as an exact decimal. */
static Xp3Dec xp3_du_to_dec(Xp3Duration d)
{
    bool neg = d.seconds < 0 || d.nanos < 0;
    uint64_t secs = d.seconds < 0 ? (uint64_t)(-(d.seconds + 1)) + 1 : (uint64_t)d.seconds;
    char buf[64];
    snprintf(buf, sizeof(buf), "%s%llu.%09d", neg ? "-" : "", (unsigned long long)secs, d.nanos < 0 ? -d.nanos : d.nanos);
    Xp3Dec r;
    xp3_dec_parse(buf, strlen(buf), false, &r);
    return r;
}

/** A dayTimeDuration of a decimal number of seconds, rounded to nanoseconds. False when it
    does not fit. */
static bool xp3_du_from_dec(Xp3Dec v, Xp3Duration *out)
{
    if (xp3_dec_quantize(v, 9, XP3_ROUND_HALF_EVEN, &v) != XP3_DEC_OK) return false;
    char buf[XP3_DEC_STRING_SIZE];
    xp3_dec_to_string(v, buf, sizeof(buf));
    const char *p = buf;
    bool neg = *p == '-';
    if (neg) p++;
    uint64_t secs = 0;
    for (; *p >= '0' && *p <= '9'; p++)
    {
        if (secs > (UINT64_MAX - 9) / 10) return false;
        secs = secs * 10 + (uint64_t)(*p - '0');
    }
    uint32_t nanos = 0, scale = 100000000;
    if (*p == '.') for (p++; *p >= '0' && *p <= '9'; p++, scale /= 10) nanos += (uint32_t)(*p - '0') * scale;
    return xp3_du_seconds_from_parts(neg, secs, nanos, out);
}

/** A number for the arithmetic on durations as an xs:double, untyped is cast to it. */
static bool xp3_duration_factor(Xp3Ctx *c, Xp3Item it, double *out)
{
    if (it.t == XP3_UNTYPED) it = xp3_double_item(XP3_DOUBLE, xp3_untyped_to_double(c, it.v.s));
    if (!xp3_is_numeric(it.t)) return false;
    *out = xp3_numeric_value(it);
    return true;
}

/** A duration multiplied (or divided when divide) by a number, F&O 10.6.3-10.6.6. */
static Xp3Item xp3_scale_duration(Xp3Ctx *c, Xp3Item du, double factor, bool divide)
{
    if (isnan(factor)) xp3_raise(c, "FOCA0005", "a duration cannot be %s by NaN", divide ? "divided" : "multiplied");
    if (divide && factor == 0) xp3_raise(c, "FODT0002", "a duration divided by zero overflows");
    if (isinf(factor) && !divide) xp3_raise(c, "FODT0002", "a duration multiplied by %s overflows", factor > 0 ? "INF" : "-INF");
    Xp3Duration r;
    memset(&r, 0, sizeof(r));
    if (du.t == XP3_YEARMONTH_DURATION)
    {
        // Rounded to the nearest month, a tie toward +INF.
        double m = divide ? (double)du.v.du.months / factor : (double)du.v.du.months * factor;
        m = floor(m + 0.5);
        if (!(fabs(m) < 9.2e18)) xp3_raise(c, "FODT0002", "the duration overflows");
        r.months = (int64_t)m;
        return xp3_duration_item(XP3_YEARMONTH_DURATION, r);
    }
    // Only a division reaches here with an infinite factor, which makes zero, as does a
    // zero duration.
    if (isinf(factor) || (!du.v.du.seconds && !du.v.du.nanos)) return xp3_duration_item(XP3_DAYTIME_DURATION, r);
    Xp3Dec f, v;
    if (xp3_dec_from_double(factor, &f) != XP3_DEC_OK)
    {
        // A factor too large or too small for a decimal: the result overflows or is zero.
        if ((fabs(factor) >= 1) != divide) xp3_raise(c, "FODT0002", "the duration overflows");
        return xp3_duration_item(XP3_DAYTIME_DURATION, r);
    }
    Xp3DecStatus st = divide ? xp3_dec_div(xp3_du_to_dec(du.v.du), f, &v) : xp3_dec_mul(xp3_du_to_dec(du.v.du), f, &v);
    if (st != XP3_DEC_OK || !xp3_du_from_dec(v, &r)) xp3_raise(c, "FODT0002", "the duration overflows");
    return xp3_duration_item(XP3_DAYTIME_DURATION, r);
}

/** The arithmetic on dates, times and durations, F&O 10.6 and 10.8. */
static Xp3Item xp3_arith_temporal(Xp3Ctx *c, int op, Xp3Item x, Xp3Item y)
{
    int kx = xp3_date_kind(x.t), ky = xp3_date_kind(y.t);
    bool ym_x = x.t == XP3_YEARMONTH_DURATION, ym_y = y.t == XP3_YEARMONTH_DURATION;
    bool dt_x = x.t == XP3_DAYTIME_DURATION, dt_y = y.t == XP3_DAYTIME_DURATION;
    double factor;
    // A duration plus a date is the date plus the duration.
    if (op == XP3_OP_ADD && (ym_x || dt_x) && ky >= 0)
    {
        Xp3Item t = x;
        x = y;
        y = t;
        int k = kx;
        kx = ky;
        ky = k;
        bool b = ym_x;
        ym_x = ym_y;
        ym_y = b;
        b = dt_x;
        dt_x = dt_y;
        dt_y = b;
    }
    bool add_sub = op == XP3_OP_ADD || op == XP3_OP_SUB;
    if (add_sub && (kx == XP3_DT_DATETIME || kx == XP3_DT_DATE || kx == XP3_DT_TIME) && (dt_y || (ym_y && kx != XP3_DT_TIME)))
    {
        Xp3DateTime d = x.v.dt;
        Xp3Duration du = op == XP3_OP_SUB ? xp3_du_neg(y.v.du) : y.v.du;
        Xp3DtStatus st = ym_y ? xp3_dt_add_months(&d, du.months) : xp3_dt_add_seconds(&d, du.seconds, du.nanos);
        if (st != XP3_DT_OK) xp3_raise(c, "FODT0001", "the result of %s %s %s is out of the range of years", xp3_to_string(c, x), xp3_op_name(op), xp3_to_string(c, y));
        // A date or time is added to as a dateTime, then the date or time is taken from it.
        xp3_dt_normalize(&d, (Xp3DateKind)kx);
        return xp3_date_item(xp3_primitive(x.t), d);
    }
    if (op == XP3_OP_SUB && (kx == XP3_DT_DATETIME || kx == XP3_DT_DATE || kx == XP3_DT_TIME) && kx == ky)
    {
        Xp3Duration du;
        xp3_dt_subtract(&x.v.dt, &y.v.dt, c->implicit_tz, &du);
        return xp3_duration_item(XP3_DAYTIME_DURATION, du);
    }
    if (add_sub && ((ym_x && ym_y) || (dt_x && dt_y)))
    {
        Xp3Duration du;
        if (xp3_du_add(x.v.du, op == XP3_OP_SUB ? xp3_du_neg(y.v.du) : y.v.du, &du) != XP3_DT_OK)
        {
            xp3_raise(c, "FODT0002", "the result of %s %s %s overflows", xp3_to_string(c, x), xp3_op_name(op), xp3_to_string(c, y));
        }
        return xp3_duration_item(x.t, du);
    }
    if ((op == XP3_OP_MUL || op == XP3_OP_DIV) && (ym_x || dt_x) && xp3_duration_factor(c, y, &factor))
    {
        return xp3_scale_duration(c, x, factor, op == XP3_OP_DIV);
    }
    if (op == XP3_OP_MUL && (ym_y || dt_y) && xp3_duration_factor(c, x, &factor))
    {
        return xp3_scale_duration(c, y, factor, false);
    }
    if (op == XP3_OP_DIV && ((ym_x && ym_y) || (dt_x && dt_y)))
    {
        Xp3Dec a = ym_x ? xp3_dec_from_int64(x.v.du.months) : xp3_du_to_dec(x.v.du);
        Xp3Dec b = ym_x ? xp3_dec_from_int64(y.v.du.months) : xp3_du_to_dec(y.v.du);
        Xp3Dec r;
        Xp3DecStatus st = xp3_dec_div(a, b, &r);
        if (st == XP3_DEC_DIV_ZERO) xp3_raise(c, "FOAR0001", "division by a zero duration");
        if (st != XP3_DEC_OK) xp3_raise(c, "FOAR0002", "the result of %s div %s does not fit", xp3_to_string(c, x), xp3_to_string(c, y));
        return xp3_dec_item(XP3_DECIMAL, r);
    }
    xp3_raise(c, "XPTY0004", "the operator %s is not defined for %s and %s", xp3_op_name(op), xp3_type_name(x.t), xp3_type_name(y.t));
    return x;
}

static bool xp3_is_temporal(int t)
{
    return xp3_is_date(t) || xp3_is_duration(t);
}

static Xp3Item xp3_arith(Xp3Ctx *c, int op, Xp3Item x, Xp3Item y)
{
    if (xp3_is_temporal(x.t) || xp3_is_temporal(y.t)) return xp3_arith_temporal(c, op, x, y);
    x = xp3_numeric_operand(c, x, op);
    y = xp3_numeric_operand(c, y, op);
    if (xp3_is_decimal(x.t) && xp3_is_decimal(y.t)) return xp3_arith_decimal(c, op, x, y);
    // Promote to xs:double, or to xs:float when neither is a double.
    int t = (xp3_primitive(x.t) == XP3_DOUBLE || xp3_primitive(y.t) == XP3_DOUBLE) ? XP3_DOUBLE : XP3_FLOAT;
    double a = xp3_numeric_value(x), b = xp3_numeric_value(y);
    if (t == XP3_FLOAT)
    {
        a = (float)a;
        b = (float)b;
    }
    switch (op)
    {
    case XP3_OP_ADD: return xp3_double_item(t, a + b);
    case XP3_OP_SUB: return xp3_double_item(t, a - b);
    case XP3_OP_MUL: return xp3_double_item(t, a * b);
    case XP3_OP_DIV: return xp3_double_item(t, a / b);
    case XP3_OP_IDIV:
    {
        if (b == 0) xp3_raise(c, "FOAR0001", "integer division by zero");
        if (isnan(a) || isnan(b) || isinf(a)) xp3_raise(c, "FOAR0002", "idiv of %s", xp3_double_to_string(c, a, false));
        Xp3Dec q;
        if (!xp3_dec_from_integral_double(trunc(t == XP3_FLOAT ? (double)(float)(a / b) : a / b), &q))
        {
            xp3_raise(c, "FOAR0002", "the result of idiv is too large");
        }
        return xp3_dec_item(XP3_INTEGER, q);
    }
    case XP3_OP_MOD: return xp3_double_item(t, fmod(a, b));
    }
    return xp3_integer_item(0);
}

XP3_OUTLINE static Xp3Seq xp3_eval_arith(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    if (!xp3_atomic_opt(c, a->kids[0], f, "left operand", &x)) return xp3_empty();
    if (!xp3_atomic_opt(c, a->kids[1], f, "right operand", &y)) return xp3_empty();
    return xp3_seq1(c, xp3_arith(c, a->op, x, y));
}

XP3_OUTLINE static Xp3Seq xp3_eval_unary(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x;
    if (!xp3_atomic_opt(c, a->kids[0], f, "operand", &x)) return xp3_empty();
    if (x.t == XP3_UNTYPED) x = xp3_double_item(XP3_DOUBLE, xp3_untyped_to_double(c, x.v.s));
    if (!xp3_is_numeric(x.t)) xp3_raise(c, "XPTY0004", "the unary %s is not defined for %s", a->op == XP3_OP_SUB ? "-" : "+", xp3_type_name(x.t));
    // The result has the primitive type, or xs:integer for the integer types.
    int t = xp3_is_integer(x.t) ? XP3_INTEGER : xp3_primitive(x.t);
    if (xp3_is_decimal(x.t))
    {
        return xp3_seq1(c, xp3_dec_item(t, a->op == XP3_OP_ADD ? x.v.dec : xp3_dec_neg(x.v.dec)));
    }
    return xp3_seq1(c, xp3_double_item(t, a->op == XP3_OP_ADD ? x.v.d : -x.v.d));
}

/** Compare two atomic values that have been prepared for comparison, returns -1, 0, 1 or
    2 for unordered (NaN). */
static int xp3_compare_atomic(Xp3Ctx *c, Xp3Item x, Xp3Item y, int op)
{
    // Strings compare by codepoints, which is the byte order of UTF-8, or by the collation.
    if (xp3_is_stringlike(x.t) && xp3_is_stringlike(y.t))
    {
        if (c->collation)
        {
            int r = xp3_collation_compare(c->collation, x.v.s, strlen(x.v.s), y.v.s, strlen(y.v.s));
            if (r == -2) xp3_raise(c, "FOCH0002", "out of memory in the collation%s", "");
            return r;
        }
        int r = strcmp(x.v.s, y.v.s);
        return r < 0 ? -1 : (r > 0 ? 1 : 0);
    }
    if (xp3_is_numeric(x.t) && xp3_is_numeric(y.t))
    {
        if (xp3_is_decimal(x.t) && xp3_is_decimal(y.t)) return xp3_dec_cmp(x.v.dec, y.v.dec);
        double a = xp3_numeric_value(x), b = xp3_numeric_value(y);
        // A decimal compared with a float is promoted to float.
        if (xp3_primitive(x.t) != XP3_DOUBLE && xp3_primitive(y.t) != XP3_DOUBLE)
        {
            a = (float)a;
            b = (float)b;
        }
        if (isnan(a) || isnan(b)) return 2;
        return a < b ? -1 : (a > b ? 1 : 0);
    }
    int px = xp3_primitive(x.t), py = xp3_primitive(y.t);
    if (px == XP3_BOOLEAN && py == XP3_BOOLEAN)
    {
        return x.v.b == y.v.b ? 0 : (x.v.b ? 1 : -1);
    }
    bool ordering = op != XP3_OP_EQ && op != XP3_OP_NE;
    if (px == py && (px == XP3_QNAME || px == XP3_NOTATION) && !ordering)
    {
        // Equal when the namespace and the local name are, the prefix does not count.
        const char *ux = x.v.q.uri ? x.v.q.uri : "", *uy = y.v.q.uri ? y.v.q.uri : "";
        return !strcmp(ux, uy) && !strcmp(x.v.q.local, y.v.q.local) ? 0 : 1;
    }
    if (px == py && (px == XP3_HEX_BINARY || px == XP3_BASE64_BINARY))
    {
        size_t n = x.v.bin.len < y.v.bin.len ? x.v.bin.len : y.v.bin.len;
        int r = n ? memcmp(x.v.bin.bytes, y.v.bin.bytes, n) : 0;
        if (r == 0) r = x.v.bin.len < y.v.bin.len ? -1 : (x.v.bin.len > y.v.bin.len ? 1 : 0);
        return r < 0 ? -1 : (r > 0 ? 1 : 0);
    }
    int kx = xp3_date_kind(x.t);
    if (kx >= 0 && kx == xp3_date_kind(y.t) &&
        (!ordering || kx == XP3_DT_DATETIME || kx == XP3_DT_DATE || kx == XP3_DT_TIME))
    {
        return xp3_dt_compare(&x.v.dt, &y.v.dt, c->implicit_tz);
    }
    if (xp3_is_duration(x.t) && xp3_is_duration(y.t))
    {
        // All durations compare for equality, only two of the same subtype by order.
        if (!ordering) return x.v.du.months == y.v.du.months && !xp3_du_compare_seconds(x.v.du, y.v.du) ? 0 : 1;
        if (x.t == XP3_YEARMONTH_DURATION && y.t == XP3_YEARMONTH_DURATION)
        {
            return x.v.du.months < y.v.du.months ? -1 : (x.v.du.months > y.v.du.months ? 1 : 0);
        }
        if (x.t == XP3_DAYTIME_DURATION && y.t == XP3_DAYTIME_DURATION) return xp3_du_compare_seconds(x.v.du, y.v.du);
    }
    xp3_raise(c, "XPTY0004", "%s and %s cannot be compared%s", xp3_type_name(x.t), xp3_type_name(y.t),
              ordering && (px == py || (xp3_is_duration(x.t) && xp3_is_duration(y.t))) ? " by order" : "");
    return 0;
}

static bool xp3_comparison_holds(int r, int op)
{
    if (r == 2) return op == XP3_OP_NE;
    switch (op)
    {
    case XP3_OP_EQ: return r == 0;
    case XP3_OP_NE: return r != 0;
    case XP3_OP_LT: return r < 0;
    case XP3_OP_LE: return r <= 0;
    case XP3_OP_GT: return r > 0;
    case XP3_OP_GE: return r >= 0;
    }
    return false;
}

XP3_OUTLINE static Xp3Seq xp3_eval_value_comp(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    if (!xp3_atomic_opt(c, a->kids[0], f, "left operand", &x)) return xp3_empty();
    if (!xp3_atomic_opt(c, a->kids[1], f, "right operand", &y)) return xp3_empty();
    // Untyped values are compared as strings.
    if (x.t == XP3_UNTYPED) x.t = XP3_STRING;
    if (y.t == XP3_UNTYPED) y.t = XP3_STRING;
    return xp3_seq1(c, xp3_boolean_item(xp3_comparison_holds(xp3_compare_atomic(c, x, y, a->op), a->op)));
}

/** One pair of a general comparison: an untyped value is compared as a string with a
    string or untyped value, as a double with a number, else cast to the other's type. */
static bool xp3_general_pair(Xp3Ctx *c, Xp3Item x, Xp3Item y, int op)
{
    if (x.t == XP3_UNTYPED && y.t == XP3_UNTYPED)
    {
        x.t = XP3_STRING;
        y.t = XP3_STRING;
    }
    else if (x.t == XP3_UNTYPED || y.t == XP3_UNTYPED)
    {
        Xp3Item *u = x.t == XP3_UNTYPED ? &x : &y;
        Xp3Item other = x.t == XP3_UNTYPED ? y : x;
        if (xp3_is_numeric(other.t)) *u = xp3_double_item(XP3_DOUBLE, xp3_untyped_to_double(c, u->v.s));
        else if (xp3_is_stringlike(other.t)) u->t = XP3_STRING;
        else *u = xp3_cast_or_raise(c, *u, other.t);
    }
    return xp3_comparison_holds(xp3_compare_atomic(c, x, y, op), op);
}

XP3_OUTLINE static Xp3Seq xp3_eval_general_comp(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq l = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
    Xp3Seq r = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
    for (size_t i = 0; i < l.n; i++)
    {
        for (size_t j = 0; j < r.n; j++)
        {
            if (xp3_general_pair(c, l.it[i], r.it[j], a->op)) return xp3_seq1(c, xp3_boolean_item(true));
        }
    }
    return xp3_seq1(c, xp3_boolean_item(false));
}

static bool xp3_single_node(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, XMQNode **out)
{
    Xp3Seq s = xp3_eval(c, a, f);
    if (s.n == 0) return false;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "a node comparison needs a single node, not %zu items", s.n);
    if (s.it[0].t != XP3_NODE) xp3_raise(c, "XPTY0004", "a node comparison needs a node, not %s", xp3_type_name(s.it[0].t));
    *out = s.it[0].v.n;
    return true;
}

XP3_OUTLINE static Xp3Seq xp3_eval_node_comp(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    XMQNode *x, *y;
    if (!xp3_single_node(c, a->kids[0], f, &x)) return xp3_empty();
    if (!xp3_single_node(c, a->kids[1], f, &y)) return xp3_empty();
    int r = xp3_compare_order(x, y);
    bool b = a->op == XP3_OP_IS ? x == y : (a->op == XP3_OP_PRECEDES ? r < 0 : r > 0);
    return xp3_seq1(c, xp3_boolean_item(b));
}

XP3_OUTLINE static Xp3Seq xp3_eval_concat(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    const char *l = xp3_atomic_opt(c, a->kids[0], f, "operand of ||", &x) ? xp3_to_string(c, x) : "";
    const char *r = xp3_atomic_opt(c, a->kids[1], f, "operand of ||", &y) ? xp3_to_string(c, y) : "";
    size_t ln = strlen(l), rn = strlen(r);
    char *s = (char*)xp3_alloc(c, ln + rn + 1);
    memcpy(s, l, ln);
    memcpy(s + ln, r, rn + 1);
    return xp3_seq1(c, xp3_string_item(XP3_STRING, s));
}

static int64_t xp3_range_bound(Xp3Ctx *c, Xp3Item it)
{
    if (it.t == XP3_UNTYPED) it = xp3_cast_or_raise(c, it, XP3_INTEGER);
    if (!xp3_is_integer(it.t)) xp3_raise(c, "XPTY0004", "the operands of to must be xs:integer, not %s", xp3_type_name(it.t));
    int64_t v;
    if (!xp3_dec_to_int64(it.v.dec, &v)) xp3_raise(c, "XPDY0130", "the bound %s of a range is too large", xp3_to_string(c, it));
    return v;
}

XP3_OUTLINE static Xp3Seq xp3_eval_range(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x, y;
    if (!xp3_atomic_opt(c, a->kids[0], f, "left operand of to", &x)) return xp3_empty();
    if (!xp3_atomic_opt(c, a->kids[1], f, "right operand of to", &y)) return xp3_empty();
    int64_t from = xp3_range_bound(c, x), to = xp3_range_bound(c, y);
    Xp3Seq s = xp3_empty();
    if (from > to) return s;
    if ((uint64_t)(to - from) >= XP3_MAX_RANGE) xp3_raise(c, "XPDY0130", "the range %lld to %lld is too large", (long long)from, (long long)to);
    for (int64_t i = from; ; i++)
    {
        xp3_seq_push(c, &s, xp3_integer_item(i));
        if (i == to) break;
    }
    return s;
}

static Xp3Seq xp3_nodes_operand(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, const char *op)
{
    Xp3Seq s = xp3_eval(c, a, f);
    for (size_t i = 0; i < s.n; i++)
    {
        if (s.it[i].t != XP3_NODE) xp3_raise(c, "XPTY0004", "the operands of %s must be nodes, not %s", op, xp3_type_name(s.it[i].t));
    }
    return s;
}

static bool xp3_contains_node(Xp3Seq *s, XMQNode *n)
{
    for (size_t i = 0; i < s->n; i++) if (s->it[i].v.n == n) return true;
    return false;
}

XP3_OUTLINE static Xp3Seq xp3_eval_set_op(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    const char *name = a->kind == XA_UNION ? "union" : (a->kind == XA_INTERSECT ? "intersect" : "except");
    Xp3Seq l = xp3_nodes_operand(c, a->kids[0], f, name);
    Xp3Seq r = xp3_nodes_operand(c, a->kids[1], f, name);
    Xp3Seq s = xp3_empty();
    if (a->kind == XA_UNION)
    {
        xp3_append(c, &s, &l);
        xp3_append(c, &s, &r);
    }
    else
    {
        // Sort a copy, the operand may be the value of a variable.
        Xp3Seq sorted = xp3_empty();
        xp3_append(c, &sorted, &r);
        r = sorted;
        xp3_sort_nodes(&r);
        for (size_t i = 0; i < l.n; i++)
        {
            bool in = xp3_contains_node(&r, l.it[i].v.n);
            if (in == (a->kind == XA_INTERSECT)) xp3_seq_push(c, &s, l.it[i]);
        }
    }
    xp3_sort_nodes(&s);
    return s;
}

/** Evaluate the predicate for each item of s, keep those where it holds. */
static Xp3Seq xp3_apply_predicate(Xp3Ctx *c, Xp3Seq s, Xp3Ast *pred)
{
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < s.n; i++)
    {
        Xp3Focus f;
        f.item = s.it[i];
        f.has_item = true;
        f.pos = i + 1;
        f.size = s.n;
        Xp3Seq v = xp3_eval(c, pred, &f);
        bool keep;
        if (v.n == 1 && xp3_is_decimal(v.it[0].t))
        {
            keep = xp3_dec_cmp(v.it[0].v.dec, xp3_dec_from_uint64((uint64_t)(i + 1))) == 0;
        }
        else if (v.n == 1 && xp3_is_numeric(v.it[0].t))
        {
            keep = v.it[0].v.d == (double)(i + 1);
        }
        else
        {
            keep = xp3_ebv(c, v);
        }
        if (keep) xp3_seq_push(c, &r, s.it[i]);
    }
    return r;
}

static bool xp3_name_matches(Xp3Ast *st, XMQNode *n)
{
    if (!st->wildcard_local && strcmp(st->local, xml_node_name(n))) return false;
    if (st->wildcard_uri) return true;
    const char *uri = xml_node_ns_uri(n);
    if (uri && !uri[0]) uri = NULL;
    if (!st->uri || !st->uri[0]) return uri == NULL;
    return uri && !strcmp(uri, st->uri);
}

static bool xp3_test_matches(Xp3Ast *st, XMQNode *n);

/** document-node(E): a single element child that matches E, and no text children. */
static bool xp3_document_matches(Xp3Ast *element_test, XMQNode *doc)
{
    int elements = 0;
    bool ok = false;
    for (XMQNode *ch = xp3_first_child(doc); ch; ch = xp3_next_sibling(ch))
    {
        XmlNodeKind k = xml_node_kind(ch);
        if (k == XML_DOM_TEXT || k == XML_DOM_CDATA) return false;
        if (k == XML_DOM_ELEMENT)
        {
            elements++;
            ok = xp3_test_matches(element_test, ch);
        }
    }
    return elements == 1 && ok;
}

static bool xp3_test_matches(Xp3Ast *st, XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    if (st->never) return false;
    switch (st->test)
    {
    case XP3_TEST_NODE: return true;
    case XP3_TEST_TEXT: return k == XML_DOM_TEXT || k == XML_DOM_CDATA;
    case XP3_TEST_COMMENT: return k == XML_DOM_COMMENT;
    case XP3_TEST_PI: return k == XML_DOM_PI && (!st->local || !strcmp(st->local, xml_node_name(n)));
    case XP3_TEST_DOCUMENT:
        return k == XML_DOM_DOCUMENT && (!st->element_test || xp3_document_matches(st->element_test, n));
    case XP3_TEST_NAMESPACE_NODE: return k == XML_DOM_NAMESPACE;
    case XP3_TEST_ELEMENT: return k == XML_DOM_ELEMENT && xp3_name_matches(st, n);
    case XP3_TEST_ATTRIBUTE: return k == XML_DOM_ATTRIBUTE && xp3_name_matches(st, n);
    case XP3_TEST_NAME:
        // The principal node kind is attribute on the attribute axis, else element.
        if (k != (st->op == XP3_AXIS_ATTRIBUTE ? XML_DOM_ATTRIBUTE : XML_DOM_ELEMENT)) return false;
        return xp3_name_matches(st, n);
    }
    return false;
}

static void xp3_visit(Xp3Ctx *c, Xp3Ast *st, Xp3Seq *out, XMQNode *n)
{
    if (xp3_test_matches(st, n)) xp3_seq_push(c, out, xp3_node_item(n));
}

static void xp3_visit_subtree(Xp3Ctx *c, Xp3Ast *st, Xp3Seq *out, XMQNode *top, bool self)
{
    if (self) xp3_visit(c, st, out, top);
    if (xp3_is_attr_or_ns(top)) return;
    for (XMQNode *d = xp3_first_child(top); d; d = xp3_next_in_subtree(top, d)) xp3_visit(c, st, out, d);
}

/** The nodes of the subtree of top in reverse document order. */
static void xp3_visit_subtree_reverse(Xp3Ctx *c, Xp3Ast *st, Xp3Seq *out, XMQNode *top)
{
    Xp3Seq tmp = xp3_empty();
    Xp3Ast all = *st;
    all.test = XP3_TEST_NODE;
    xp3_visit_subtree(c, &all, &tmp, top, true);
    for (size_t i = tmp.n; i > 0; i--) xp3_visit(c, st, out, tmp.it[i-1].v.n);
}

/** The nodes of the axis from n in axis order (reverse document order for reverse axes). */
static Xp3Seq xp3_axis(Xp3Ctx *c, Xp3Ast *st, XMQNode *n)
{
    Xp3Seq out = xp3_empty();
    switch (st->op)
    {
    case XP3_AXIS_CHILD:
        for (XMQNode *ch = xp3_first_child(n); ch; ch = xp3_next_sibling(ch)) xp3_visit(c, st, &out, ch);
        break;
    case XP3_AXIS_DESCENDANT:
        xp3_visit_subtree(c, st, &out, n, false);
        break;
    case XP3_AXIS_DESCENDANT_OR_SELF:
        xp3_visit_subtree(c, st, &out, n, true);
        break;
    case XP3_AXIS_SELF:
        xp3_visit(c, st, &out, n);
        break;
    case XP3_AXIS_ATTRIBUTE:
        if (xml_node_kind(n) == XML_DOM_ELEMENT)
        {
            for (XMQAttr *at = xml_node_first_attr(n); at; at = xml_attr_next(at)) xp3_visit(c, st, &out, xml_attr_node(at));
        }
        break;
    case XP3_AXIS_PARENT:
    {
        XMQNode *p = xp3_parent(n);
        if (p) xp3_visit(c, st, &out, p);
        break;
    }
    case XP3_AXIS_ANCESTOR_OR_SELF:
        xp3_visit(c, st, &out, n);
        // Fall through.
    case XP3_AXIS_ANCESTOR:
        for (XMQNode *p = xp3_parent(n); p; p = xp3_parent(p)) xp3_visit(c, st, &out, p);
        break;
    case XP3_AXIS_FOLLOWING_SIBLING:
        for (XMQNode *s = xp3_next_sibling(n); s; s = xp3_next_sibling(s)) xp3_visit(c, st, &out, s);
        break;
    case XP3_AXIS_PRECEDING_SIBLING:
        for (XMQNode *s = xp3_prev_sibling(n); s; s = xp3_prev_sibling(s)) xp3_visit(c, st, &out, s);
        break;
    case XP3_AXIS_FOLLOWING:
    {
        // The children of the element of an attribute follow the attribute.
        XMQNode *cur = n;
        if (xp3_is_attr_or_ns(n))
        {
            cur = xml_node_parent(n);
            if (!cur) break;
            xp3_visit_subtree(c, st, &out, cur, false);
        }
        for (; cur; cur = xp3_parent(cur))
        {
            for (XMQNode *s = xp3_next_sibling(cur); s; s = xp3_next_sibling(s)) xp3_visit_subtree(c, st, &out, s, true);
        }
        break;
    }
    case XP3_AXIS_PRECEDING:
    {
        XMQNode *cur = xp3_is_attr_or_ns(n) ? xml_node_parent(n) : n;
        for (; cur; cur = xp3_parent(cur))
        {
            for (XMQNode *s = xp3_prev_sibling(cur); s; s = xp3_prev_sibling(s)) xp3_visit_subtree_reverse(c, st, &out, s);
        }
        break;
    }
    }
    return out;
}

XP3_OUTLINE static Xp3Seq xp3_eval_step(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item ctx = xp3_context_item(c, f);
    if (ctx.t != XP3_NODE) xp3_raise(c, "XPTY0020", "the context item of an axis step is not a node but %s", xp3_type_name(ctx.t));
    Xp3Seq s = xp3_axis(c, a, ctx.v.n);
    for (size_t i = 0; i < a->num_kids; i++) s = xp3_apply_predicate(c, s, a->kids[i]);
    xp3_sort_nodes(&s);
    return s;
}

XP3_OUTLINE static Xp3Seq xp3_eval_path(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq l = xp3_eval(c, a->kids[0], f);
    Xp3Seq r = xp3_empty();
    bool nodes = false, atomics = false;
    for (size_t i = 0; i < l.n; i++)
    {
        if (l.it[i].t != XP3_NODE) xp3_raise(c, "XPTY0019", "the left side of / is not a node but %s", xp3_type_name(l.it[i].t));
        Xp3Focus g;
        g.item = l.it[i];
        g.has_item = true;
        g.pos = i + 1;
        g.size = l.n;
        Xp3Seq s = xp3_eval(c, a->kids[1], &g);
        for (size_t j = 0; j < s.n; j++)
        {
            if (s.it[j].t == XP3_NODE) nodes = true; else atomics = true;
        }
        xp3_append(c, &r, &s);
    }
    if (nodes && atomics) xp3_raise(c, "XPTY0018", "the result of / mixes nodes and atomic values");
    if (nodes) xp3_sort_nodes(&r);
    return r;
}

XP3_OUTLINE static Xp3Seq xp3_eval_root(Xp3Ctx *c, Xp3Focus *f)
{
    Xp3Item ctx = xp3_context_item(c, f);
    if (ctx.t != XP3_NODE) xp3_raise(c, "XPTY0020", "the context item of / is not a node but %s", xp3_type_name(ctx.t));
    XMQNode *root = xp3_root(ctx.v.n);
    if (xml_node_kind(root) != XML_DOM_DOCUMENT) xp3_raise(c, "XPDY0050", "the root of the context node is not a document node");
    return xp3_seq1(c, xp3_node_item(root));
}

XP3_OUTLINE static Xp3Seq xp3_eval_map(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq l = xp3_eval(c, a->kids[0], f);
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < l.n; i++)
    {
        Xp3Focus g;
        g.item = l.it[i];
        g.has_item = true;
        g.pos = i + 1;
        g.size = l.n;
        Xp3Seq s = xp3_eval(c, a->kids[1], &g);
        xp3_append(c, &r, &s);
    }
    return r;
}

XP3_OUTLINE static Xp3Seq xp3_eval_filter(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq s = xp3_eval(c, a->kids[0], f);
    for (size_t i = 1; i < a->num_kids; i++) s = xp3_apply_predicate(c, s, a->kids[i]);
    return s;
}

/** The argument of a function that takes the context item when the argument is absent. */
/** The prefix of the function of a call, for messages. */
static const char *xp3_fn_prefix(Xp3Ast *a)
{
    return a->prefix ? a->prefix : "fn";
}

static Xp3Seq xp3_arg_or_context(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->num_kids) return xp3_eval(c, a->kids[0], f);
    return xp3_seq1(c, xp3_context_item(c, f));
}

/** Argument i of a function call converted to one xs:integer, as the function conversion
    rules do: atomized, an untyped value cast. */
static Xp3Dec xp3_arg_integer(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[i], f));
    if (s.n != 1) xp3_raise(c, "XPTY0004", "argument %zu of fn:%s is one xs:integer, not %zu items", i + 1, a->local, s.n);
    Xp3Item it = s.it[0];
    if (it.t == XP3_UNTYPED) it = xp3_cast_or_raise(c, it, XP3_INTEGER);
    if (!xp3_is_integer(it.t)) xp3_raise(c, "XPTY0004", "argument %zu of fn:%s is an xs:integer, not %s", i + 1, a->local, xp3_type_name(it.t));
    return it.v.dec;
}

/** An integer position, outside of int64 it is the nearest bound. */
static int64_t xp3_position(Xp3Dec d)
{
    int64_t v;
    if (xp3_dec_to_int64(d, &v)) return v;
    return d.neg ? INT64_MIN : INT64_MAX;
}

/** Argument i converted to xs:double (or xs:double? when optional), false for (). */
static bool xp3_arg_double(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f, bool optional, double *out)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[i], f));
    if (s.n == 0 && optional) return false;
    if (s.n != 1) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is one xs:double, not %zu items", i + 1, xp3_fn_prefix(a), a->local, s.n);
    Xp3Item it = s.it[0];
    if (it.t == XP3_UNTYPED) it = xp3_cast_or_raise(c, it, XP3_DOUBLE);
    if (!xp3_is_numeric(it.t)) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is an xs:double, not %s", i + 1, xp3_fn_prefix(a), a->local, xp3_type_name(it.t));
    *out = xp3_numeric_value(it);
    return true;
}

/** Argument i, when present, names the collation (xml_xpath31_collation.h), else it is the
    default collation. Returns NULL for the codepoint collation. */
static bool xp3_uri_valid(const char *s);
static bool xp3_uri_absolute(const char *s);
static const char *xp3_uri_resolve(Xp3Ctx *c, const char *rel, const char *base);
static void xp3_keep_parsed(Xp3Ctx *c, XMQNode *doc);

/** The collation of the absolute URI, or of the alias of the settings. Returns NULL for the
    codepoint collation and raises FOCH0002 for a collation that is not supported. */
static const Xp3Collation *xp3_find_collation(Xp3Ctx *c, const char *uri)
{
    for (size_t i = 0; i < c->st->num_collation_aliases; i++)
    {
        if (!strcmp(c->st->collation_aliases[i].uri, uri))
        {
            uri = c->st->collation_aliases[i].collation;
            break;
        }
    }
    Xp3Collation *coll = (Xp3Collation*)xp3_alloc(c, sizeof(Xp3Collation));
    char error[512];
    if (!xp3_collation_parse(uri, coll, error, sizeof(error))) xp3_raise(c, "FOCH0002", "%s", error);
    return coll->kind == XP3_COLLATION_KIND_CODEPOINT ? NULL : coll;
}

static const Xp3Collation *xp3_arg_collation(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    if (a->num_kids <= i) return c->st->default_collation;
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[i], f));
    if (s.n != 1 || !xp3_is_stringlike(s.it[0].t)) xp3_raise(c, "XPTY0004", "the collation of fn:%s is not one string", a->local);
    // A relative collation URI is resolved against the static base URI.
    const char *uri = s.it[0].v.s;
    if (!xp3_uri_absolute(uri) && c->st->base_uri && xp3_uri_valid(uri)) uri = xp3_uri_resolve(c, uri, c->st->base_uri);
    return xp3_find_collation(c, uri);
}

/** Find t in s with the collation (NULL for the codepoint collation), see xp3_collation_find. */
static bool xp3_collation_match(Xp3Ctx *c, const Xp3Collation *coll, const char *s, const char *t,
                                Xp3CollationMatch match, size_t *start, size_t *end)
{
    Xp3Collation codepoint;
    if (!coll)
    {
        memset(&codepoint, 0, sizeof(codepoint));
        codepoint.kind = XP3_COLLATION_KIND_CODEPOINT;
        coll = &codepoint;
    }
    bool found = xp3_collation_find(coll, s, strlen(s), t, strlen(t), match, start, end);
    if (!found && coll->kind == XP3_COLLATION_KIND_UCA && *start == SIZE_MAX) xp3_raise(c, "FOCH0002", "out of memory in the collation%s", "");
    return found;
}

/** fn:round of a double, half rounds towards positive infinity. */
static double xp3_round_double(double d)
{
    if (isnan(d) || isinf(d)) return d;
    double r = floor(d);
    return d - r >= 0.5 ? r + 1 : r;
}

/** Whether two atomic values are equal by eq, false when they cannot be compared. An
    untyped value compares as a string. NaN equals NaN when nan_equal, as in
    distinct-values and deep-equal. */
static bool xp3_atomic_equal(Xp3Ctx *c, Xp3Item x, Xp3Item y, bool nan_equal)
{
    if (x.t == XP3_UNTYPED) x.t = XP3_STRING;
    if (y.t == XP3_UNTYPED) y.t = XP3_STRING;
    int px = xp3_primitive(x.t), py = xp3_primitive(y.t);
    bool comparable = (xp3_is_stringlike(x.t) && xp3_is_stringlike(y.t)) ||
        (xp3_is_numeric(x.t) && xp3_is_numeric(y.t)) ||
        (px == py && (px == XP3_BOOLEAN || px == XP3_QNAME || px == XP3_NOTATION ||
                      px == XP3_HEX_BINARY || px == XP3_BASE64_BINARY)) ||
        (xp3_is_date(x.t) && xp3_date_kind(x.t) == xp3_date_kind(y.t)) ||
        (xp3_is_duration(x.t) && xp3_is_duration(y.t));
    if (!comparable) return false;
    int r = xp3_compare_atomic(c, x, y, XP3_OP_EQ);
    if (r == 2) return nan_equal && isnan(xp3_numeric_value(x)) && isnan(xp3_numeric_value(y));
    return r == 0;
}

static bool xp3_deep_equal_nodes(Xp3Ctx *c, XMQNode *x, XMQNode *y);

// Maps and arrays ///////////////////////////////////////////////////////////////////////

static uint64_t xp3_hash_bytes(const void *p, size_t n, uint64_t h)
{
    const unsigned char *b = (const unsigned char*)p;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ULL;
    return h;
}

/** The hash of a map key, the same for keys that are the same key. */
static uint64_t xp3_key_hash(Xp3Item k)
{
    uint64_t h = 14695981039346656037ULL;
    if (xp3_is_stringlike(k.t)) return xp3_hash_bytes(k.v.s, strlen(k.v.s), h);
    if (xp3_is_numeric(k.t))
    {
        double d = xp3_numeric_value(k);
        if (isnan(d)) return 7;
        if (d == 0) d = 0; // -0 is the same key as 0.
        return xp3_hash_bytes(&d, sizeof(d), h);
    }
    if (xp3_is_date(k.t))
    {
        int64_t secs;
        int32_t nanos;
        xp3_dt_timeline(&k.v.dt, 0, &secs, &nanos);
        h = xp3_hash_bytes(&secs, sizeof(secs), h);
        return xp3_hash_bytes(&nanos, sizeof(nanos), h) ^ (uint64_t)k.v.dt.has_tz;
    }
    if (xp3_is_duration(k.t))
    {
        h = xp3_hash_bytes(&k.v.du.months, sizeof(k.v.du.months), h);
        h = xp3_hash_bytes(&k.v.du.seconds, sizeof(k.v.du.seconds), h);
        return xp3_hash_bytes(&k.v.du.nanos, sizeof(k.v.du.nanos), h);
    }
    switch (xp3_primitive(k.t))
    {
    case XP3_BOOLEAN: return k.v.b ? 3 : 5;
    case XP3_QNAME: case XP3_NOTATION:
        if (k.v.q.uri) h = xp3_hash_bytes(k.v.q.uri, strlen(k.v.q.uri), h);
        return xp3_hash_bytes(k.v.q.local, strlen(k.v.q.local), h);
    case XP3_HEX_BINARY: case XP3_BASE64_BINARY:
        return xp3_hash_bytes(k.v.bin.bytes, k.v.bin.len, h);
    }
    return h;
}

/** op:same-key: strings by codepoints, numbers by their exact values (NaN is the same key
    as NaN), dates only when both or neither have a timezone, else like eq. */
static bool xp3_same_key(Xp3Ctx *c, Xp3Item a, Xp3Item b)
{
    if (xp3_is_stringlike(a.t) || xp3_is_stringlike(b.t))
    {
        return xp3_is_stringlike(a.t) && xp3_is_stringlike(b.t) && !strcmp(a.v.s, b.v.s);
    }
    if (xp3_is_numeric(a.t) && xp3_is_numeric(b.t))
    {
        bool da = xp3_is_decimal(a.t), db = xp3_is_decimal(b.t);
        if (da && db) return xp3_dec_cmp(a.v.dec, b.v.dec) == 0;
        if (!da && !db) return (isnan(a.v.d) && isnan(b.v.d)) || a.v.d == b.v.d;
        double d = da ? b.v.d : a.v.d;
        Xp3Dec x;
        if (isnan(d) || isinf(d) || xp3_dec_from_double(d, &x) != XP3_DEC_OK) return false;
        return xp3_dec_cmp(x, da ? a.v.dec : b.v.dec) == 0;
    }
    if (xp3_is_date(a.t) && xp3_is_date(b.t) && a.v.dt.has_tz != b.v.dt.has_tz) return false;
    return xp3_atomic_equal(c, a, b, true);
}

static Xp3Map *xp3_map_new(Xp3Ctx *c)
{
    Xp3Map *m = (Xp3Map*)xp3_alloc(c, sizeof(Xp3Map));
    m->level = c->arena->level;
    return m;
}

/** A map with the entries of m, to be changed with xp3_map_set and xp3_map_drop. */
static Xp3Map *xp3_map_share(Xp3Ctx *c, const Xp3Map *m)
{
    Xp3Map *r = xp3_map_new(c);
    int level = r->level;
    *r = *m;
    r->level = level;
    r->order = NULL;
    r->copy = NULL;
    return r;
}

/** The hash of the key with all bits mixed, the trie uses a few of them at a time. */
static uint64_t xp3_map_hash(Xp3Item key)
{
    uint64_t h = xp3_key_hash(key);
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ULL;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBULL;
    return h ^ (h >> 31);
}

static uint32_t xp3_map_bit(uint64_t hash, int depth)
{
    return 1u << ((hash >> (depth * XP3_MAP_BITS)) & ((1u << XP3_MAP_BITS) - 1));
}

static uint32_t xp3_count_bits(uint32_t v)
{
    uint32_t n = 0;
    for (; v; v &= v - 1) n++;
    return n;
}

/** The entry of the key, or NULL. */
static Xp3MapEntry *xp3_map_find(Xp3Ctx *c, const Xp3Map *m, Xp3Item key)
{
    uint64_t hash = xp3_map_hash(key);
    const Xp3MapNode *node = m->root;
    for (int depth = 0; node && depth < XP3_MAP_LEVELS; depth++)
    {
        uint32_t bit = xp3_map_bit(hash, depth);
        if (!(node->used & bit)) return NULL;
        const Xp3MapSlot *s = &node->slots[xp3_count_bits(node->used & (bit - 1))];
        if (s->entry) return s->entry->hash == hash && xp3_same_key(c, s->entry->key, key) ? s->entry : NULL;
        node = s->node;
    }
    for (uint32_t i = 0; node && i < node->num; i++)
    {
        if (xp3_same_key(c, node->slots[i].entry->key, key)) return node->slots[i].entry;
    }
    return NULL;
}

/** The node, or a copy of it, that the map m that is being built can change. The copy has a
    free slot at gap when gap < SIZE_MAX, or is without the slot skip when skip < SIZE_MAX. */
static Xp3MapNode *xp3_map_own(Xp3Ctx *c, const Xp3Map *m, Xp3MapNode *node, size_t gap, size_t skip)
{
    Xp3MapNode *r = node;
    if (!node || node->owner != m)
    {
        r = (Xp3MapNode*)xp3_alloc(c, sizeof(Xp3MapNode));
        r->level = c->arena->level;
        r->owner = m;
        if (node) r->used = node->used;
    }
    else if (gap == SIZE_MAX && skip == SIZE_MAX) return r;
    uint32_t num = node ? node->num : 0;
    const Xp3MapSlot *from = node ? node->slots : NULL;
    Xp3MapSlot *to = (Xp3MapSlot*)xp3_alloc(c, (num + 1) * sizeof(Xp3MapSlot));
    uint32_t k = 0;
    for (uint32_t i = 0; i < num; i++)
    {
        if (i == gap) k++;
        if (i != skip) to[k++] = from[i];
    }
    if (gap == num) k++;
    r->slots = to;
    r->num = k;
    return r;
}

/** Put the entry into the node (NULL for none) at the depth, returns the node to use instead.
    When the key is there, the new entry gets the number of the old one. */
static Xp3MapNode *xp3_map_insert(Xp3Ctx *c, Xp3Map *m, Xp3MapNode *node, int depth, Xp3MapEntry *e)
{
    uint32_t i = 0;
    if (depth == XP3_MAP_LEVELS)
    {
        while (node && i < node->num && !xp3_same_key(c, node->slots[i].entry->key, e->key)) i++;
        if (!node || i == node->num)
        {
            node = xp3_map_own(c, m, node, i, SIZE_MAX);
            m->n++;
        }
        else
        {
            e->number = node->slots[i].entry->number;
            node = xp3_map_own(c, m, node, SIZE_MAX, SIZE_MAX);
        }
        node->slots[i].entry = e;
        return node;
    }
    uint32_t bit = xp3_map_bit(e->hash, depth);
    if (node) i = xp3_count_bits(node->used & (bit - 1));
    if (!node || !(node->used & bit))
    {
        node = xp3_map_own(c, m, node, i, SIZE_MAX);
        node->used |= bit;
        node->slots[i].entry = e;
        m->n++;
        return node;
    }
    node = xp3_map_own(c, m, node, SIZE_MAX, SIZE_MAX);
    Xp3MapSlot *s = &node->slots[i];
    if (s->node) s->node = xp3_map_insert(c, m, s->node, depth + 1, e);
    else if (s->entry->hash == e->hash && xp3_same_key(c, s->entry->key, e->key))
    {
        e->number = s->entry->number;
        s->entry = e;
    }
    else
    {
        // Both move to a new node, where the old one counts as new.
        Xp3MapNode *kid = xp3_map_insert(c, m, NULL, depth + 1, s->entry);
        m->n--;
        s->entry = NULL;
        s->node = xp3_map_insert(c, m, kid, depth + 1, e);
    }
    return node;
}

/** Remove the key from the node at the depth, returns the node to use instead, NULL when it
    has no more slots. */
static Xp3MapNode *xp3_map_remove(Xp3Ctx *c, Xp3Map *m, Xp3MapNode *node, int depth, uint64_t hash, Xp3Item key)
{
    uint32_t i = 0, bit = 0;
    if (depth == XP3_MAP_LEVELS)
    {
        while (!xp3_same_key(c, node->slots[i].entry->key, key)) i++;
    }
    else
    {
        bit = xp3_map_bit(hash, depth);
        i = xp3_count_bits(node->used & (bit - 1));
        if (node->slots[i].node)
        {
            Xp3MapNode *kid = xp3_map_remove(c, m, node->slots[i].node, depth + 1, hash, key);
            if (kid)
            {
                node = xp3_map_own(c, m, node, SIZE_MAX, SIZE_MAX);
                node->slots[i].node = kid;
                return node;
            }
        }
    }
    if (node->num == 1) return NULL;
    node = xp3_map_own(c, m, node, SIZE_MAX, i);
    node->used &= ~bit;
    return node;
}

/** Add an entry to the map m that is being built. When it has the key, the new key and value
    replace the old ones in the same place, the type of the key may differ, eg 1 and 1.0. */
static void xp3_map_set(Xp3Ctx *c, Xp3Map *m, Xp3Item key, Xp3Seq value)
{
    Xp3MapEntry *e = (Xp3MapEntry*)xp3_alloc(c, sizeof(Xp3MapEntry));
    e->key = key;
    e->value = value;
    e->hash = xp3_map_hash(key);
    e->number = m->next_number++;
    e->level = c->arena->level;
    if (!m->n)
    {
        m->key_type = key.t;
        m->min_items = value.n;
        m->max_items = 0;
    }
    if (value.n && !m->max_items) m->value_type = value.it[0].t;
    if (m->key_type != key.t) m->key_type = XP3_MIXED;
    for (size_t i = 0; i < value.n && m->value_type != XP3_MIXED; i++)
    {
        if (m->value_type != value.it[i].t) m->value_type = XP3_MIXED;
    }
    if (value.n < m->min_items) m->min_items = value.n;
    if (value.n > m->max_items) m->max_items = value.n;
    m->root = xp3_map_insert(c, m, m->root, 0, e);
    m->order = NULL;
}

/** Remove the key, if it is there, from the map m that is being built. */
static void xp3_map_drop(Xp3Ctx *c, Xp3Map *m, Xp3Item key)
{
    if (!xp3_map_find(c, m, key)) return;
    m->root = xp3_map_remove(c, m, m->root, 0, xp3_map_hash(key), key);
    m->n--;
    m->order = NULL;
}

static void xp3_map_collect(const Xp3MapNode *node, Xp3MapEntry **out, size_t *n)
{
    for (uint32_t i = 0; i < node->num; i++)
    {
        if (node->slots[i].node) xp3_map_collect(node->slots[i].node, out, n);
        else out[(*n)++] = node->slots[i].entry;
    }
}

static int xp3_compare_entries(const void *a, const void *b)
{
    uint64_t x = (*(Xp3MapEntry *const*)a)->number, y = (*(Xp3MapEntry *const*)b)->number;
    return x < y ? -1 : x > y;
}

/** The entries of the map in order, m->n of them. */
static Xp3MapEntry **xp3_map_entries(Xp3Ctx *c, Xp3Map *m)
{
    if (m->order || !m->n) return m->order;
    // The list lives as long as the map.
    Xp3Arena *a = c->arena;
    while (a->below && a->level > m->level) a = a->below;
    Xp3MapEntry **order = (Xp3MapEntry**)xp3_alloc_in(c, a, m->n * sizeof(Xp3MapEntry*));
    size_t n = 0;
    xp3_map_collect(m->root, order, &n);
    qsort(order, n, sizeof(Xp3MapEntry*), xp3_compare_entries);
    m->order = order;
    return order;
}

static Xp3Item xp3_map_item(Xp3Map *m)
{
    Xp3Item it;
    it.t = XP3_MAP;
    it.v.map = m;
    return it;
}

static Xp3Array *xp3_array_new(Xp3Ctx *c, size_t n)
{
    Xp3Array *a = (Xp3Array*)xp3_alloc(c, sizeof(Xp3Array));
    a->level = c->arena->level;
    a->n = n;
    a->m = (Xp3Seq*)xp3_alloc(c, (n ? n : 1) * sizeof(Xp3Seq));
    return a;
}

static Xp3Item xp3_array_item(Xp3Array *a)
{
    Xp3Item it;
    it.t = XP3_ARRAY;
    it.v.arr = a;
    return it;
}

/** The next child from n on that counts for deep-equal, comments and processing
    instructions do not. */
static XMQNode *xp3_deep_child(XMQNode *n)
{
    while (n && (xml_node_kind(n) == XML_DOM_COMMENT || xml_node_kind(n) == XML_DOM_PI)) n = xp3_next_sibling(n);
    return n;
}

static bool xp3_deep_equal_children(Xp3Ctx *c, XMQNode *x, XMQNode *y)
{
    XMQNode *a = xp3_deep_child(xp3_first_child(x));
    XMQNode *b = xp3_deep_child(xp3_first_child(y));
    while (a && b)
    {
        if (!xp3_deep_equal_nodes(c, a, b)) return false;
        a = xp3_deep_child(xp3_next_sibling(a));
        b = xp3_deep_child(xp3_next_sibling(b));
    }
    return !a && !b;
}

static bool xp3_same_name(XMQNode *x, XMQNode *y)
{
    // A namespace node for the default namespace has no name.
    const char *nx = xml_node_name(x), *ny = xml_node_name(y);
    return !strcmp(nx ? nx : "", ny ? ny : "") && xp3_same_uri(xml_node_ns_uri(x), xml_node_ns_uri(y));
}

static bool xp3_same_string_value(Xp3Ctx *c, XMQNode *x, XMQNode *y)
{
    const char *sx = xp3_string_value(c, x), *sy = xp3_string_value(c, y);
    if (!strcmp(sx, sy)) return true;
    return c->collation && xp3_atomic_equal(c, xp3_string_item(XP3_STRING, sx), xp3_string_item(XP3_STRING, sy), false);
}

/** deep-equal of two nodes of an untyped tree (F&O 3.1 14.2.1). */
static bool xp3_deep_equal_nodes(Xp3Ctx *c, XMQNode *x, XMQNode *y)
{
    XmlNodeKind kx = xml_node_kind(x), ky = xml_node_kind(y);
    if (kx == XML_DOM_CDATA) kx = XML_DOM_TEXT;
    if (ky == XML_DOM_CDATA) ky = XML_DOM_TEXT;
    if (kx != ky) return false;
    switch (kx)
    {
    case XML_DOM_DOCUMENT:
        return xp3_deep_equal_children(c, x, y);
    case XML_DOM_ELEMENT:
    {
        if (!xp3_same_name(x, y)) return false;
        size_t nx = 0, ny = 0;
        for (XMQAttr *at = xml_node_first_attr(x); at; at = xml_attr_next(at)) nx++;
        for (XMQAttr *at = xml_node_first_attr(y); at; at = xml_attr_next(at)) ny++;
        if (nx != ny) return false;
        for (XMQAttr *at = xml_node_first_attr(x); at; at = xml_attr_next(at))
        {
            XMQNode *ax = xml_attr_node(at);
            XMQAttr *bt = xml_node_first_attr(y);
            while (bt && !xp3_same_name(ax, xml_attr_node(bt))) bt = xml_attr_next(bt);
            if (!bt || !xp3_same_string_value(c, ax, xml_attr_node(bt))) return false;
        }
        return xp3_deep_equal_children(c, x, y);
    }
    case XML_DOM_ATTRIBUTE:
    case XML_DOM_NAMESPACE:
    case XML_DOM_PI:
        return xp3_same_name(x, y) && xp3_same_string_value(c, x, y);
    default:
        return xp3_same_string_value(c, x, y);
    }
}

static bool xp3_deep_equal(Xp3Ctx *c, Xp3Seq x, Xp3Seq y);

static bool xp3_deep_equal_item(Xp3Ctx *c, Xp3Item a, Xp3Item b)
{
    if (a.t == XP3_FUNCTION || b.t == XP3_FUNCTION) xp3_raise(c, "FOTY0015", "deep-equal cannot compare function items");
    if (a.t == XP3_MAP || b.t == XP3_MAP)
    {
        if (a.t != b.t || a.v.map->n != b.v.map->n) return false;
        Xp3MapEntry **es = xp3_map_entries(c, a.v.map);
        for (size_t i = 0; i < a.v.map->n; i++)
        {
            Xp3MapEntry *e = xp3_map_find(c, b.v.map, es[i]->key);
            if (!e || !xp3_deep_equal(c, es[i]->value, e->value)) return false;
        }
        return true;
    }
    if (a.t == XP3_ARRAY || b.t == XP3_ARRAY)
    {
        if (a.t != b.t || a.v.arr->n != b.v.arr->n) return false;
        for (size_t i = 0; i < a.v.arr->n; i++)
        {
            if (!xp3_deep_equal(c, a.v.arr->m[i], b.v.arr->m[i])) return false;
        }
        return true;
    }
    if ((a.t == XP3_NODE) != (b.t == XP3_NODE)) return false;
    return a.t == XP3_NODE ? xp3_deep_equal_nodes(c, a.v.n, b.v.n) : xp3_atomic_equal(c, a, b, true);
}

static bool xp3_deep_equal(Xp3Ctx *c, Xp3Seq x, Xp3Seq y)
{
    if (x.n != y.n) return false;
    for (size_t i = 0; i < x.n; i++)
    {
        if (!xp3_deep_equal_item(c, x.it[i], y.it[i])) return false;
    }
    return true;
}

/** fn:error, the code is the local name of a QName in the err namespace, else the QName. */
static Xp3Value *xp3_copy_value(Xp3Ctx *c, Xp3Arena *to, Xp3Seq s);
static Xp3KeyTable *xp3_table_new(Xp3Ctx *c, Xp3Arena *arena, const Xp3Collation *collation);
static size_t xp3_table_find(Xp3Ctx *c, Xp3KeyTable *t, Xp3Seq s, bool add);

static void xp3_eval_error(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    const char *code = "FOER0000";
    const char *message = "fn:error was called";
    Xp3ErrorInfo *info = (Xp3ErrorInfo*)xp3_alloc_in(c, &c->lasting, sizeof(Xp3ErrorInfo));
    info->uri = XP3_ERR_NS;
    info->prefix = "err";
    info->local = code;
    if (a->num_kids >= 1)
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        if (s.n > 1) xp3_raise(c, "XPTY0004", "the error code of fn:error is one xs:QName, not %zu items", s.n);
        if (s.n == 1)
        {
            if (xp3_primitive(s.it[0].t) != XP3_QNAME) xp3_raise(c, "XPTY0004", "the error code of fn:error is an xs:QName, not %s", xp3_type_name(s.it[0].t));
            Xp3QName q = s.it[0].v.q;
            char buf[300];
            if (q.uri && !strcmp(q.uri, XP3_ERR_NS)) snprintf(buf, sizeof(buf), "%s", q.local);
            else if (q.prefix) snprintf(buf, sizeof(buf), "%s:%s", q.prefix, q.local);
            else if (q.uri && q.uri[0]) snprintf(buf, sizeof(buf), "Q{%s}%s", q.uri, q.local);
            else snprintf(buf, sizeof(buf), "%s", q.local);
            code = xp3_strdup(c, buf);
            info->uri = q.uri && q.uri[0] ? xp3_strdup_in(c, &c->lasting, q.uri) : NULL;
            info->prefix = q.prefix ? xp3_strdup_in(c, &c->lasting, q.prefix) : NULL;
            info->local = xp3_strdup_in(c, &c->lasting, q.local);
        }
    }
    if (a->num_kids >= 2)
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
        if (s.n != 1 || !xp3_is_stringlike(s.it[0].t)) xp3_raise(c, "XPTY0004", "the description of fn:error is not one string");
        message = s.it[0].v.s;
        info->description = xp3_strdup_in(c, &c->lasting, message);
    }
    if (a->num_kids >= 3) info->value = xp3_copy_value(c, &c->lasting, xp3_eval(c, a->kids[2], f));
    Xp3Error e;
    memset(&e, 0, sizeof(e));
    snprintf(e.code, sizeof(e.code), "%s", code);
    xp3_copy_message(e.message, sizeof(e.message), message);
    e.info = info;
    xp3_raise_again(c, &e);
}

static Xp3Seq xp3_eval_sequence_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->op)
    {
    case XP3_FN_EMPTY:
        return xp3_seq1(c, xp3_boolean_item(xp3_eval(c, a->kids[0], f).n == 0));
    case XP3_FN_EXISTS:
        return xp3_seq1(c, xp3_boolean_item(xp3_eval(c, a->kids[0], f).n != 0));
    case XP3_FN_HEAD:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        return s.n ? xp3_seq1(c, s.it[0]) : s;
    }
    case XP3_FN_TAIL:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        Xp3Seq r = xp3_empty();
        for (size_t i = 1; i < s.n; i++) xp3_seq_push(c, &r, s.it[i]);
        return r;
    }
    case XP3_FN_INSERT_BEFORE:
    {
        Xp3Seq target = xp3_eval(c, a->kids[0], f);
        int64_t p = xp3_position(xp3_arg_integer(c, a, 1, f));
        Xp3Seq inserts = xp3_eval(c, a->kids[2], f);
        size_t at = p < 1 ? 0 : ((uint64_t)p > target.n ? target.n : (size_t)(p - 1));
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < at; i++) xp3_seq_push(c, &r, target.it[i]);
        xp3_append(c, &r, &inserts);
        for (size_t i = at; i < target.n; i++) xp3_seq_push(c, &r, target.it[i]);
        return r;
    }
    case XP3_FN_REMOVE:
    {
        Xp3Seq target = xp3_eval(c, a->kids[0], f);
        int64_t p = xp3_position(xp3_arg_integer(c, a, 1, f));
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < target.n; i++)
        {
            if ((int64_t)i + 1 != p) xp3_seq_push(c, &r, target.it[i]);
        }
        return r;
    }
    case XP3_FN_REVERSE:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        Xp3Seq r = xp3_empty();
        for (size_t i = s.n; i > 0; i--) xp3_seq_push(c, &r, s.it[i-1]);
        return r;
    }
    case XP3_FN_SUBSEQUENCE:
    {
        // The items at the positions p with round(start) <= p < round(start) + round(length).
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        double start, length = INFINITY;
        xp3_arg_double(c, a, 1, f, false, &start);
        bool has_length = a->num_kids > 2 && xp3_arg_double(c, a, 2, f, false, &length);
        start = xp3_round_double(start);
        double end = has_length ? start + xp3_round_double(length) : INFINITY;
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < s.n; i++)
        {
            double p = (double)(i + 1);
            if (start <= p && p < end) xp3_seq_push(c, &r, s.it[i]);
        }
        return r;
    }
    case XP3_FN_UNORDERED:
        return xp3_eval(c, a->kids[0], f);
    case XP3_FN_INDEX_OF:
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        Xp3Seq search = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
        if (search.n != 1) xp3_raise(c, "XPTY0004", "argument 2 of fn:index-of is one atomic value, not %zu items", search.n);
        c->collation = xp3_arg_collation(c, a, 2, f);
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < s.n; i++)
        {
            if (xp3_atomic_equal(c, s.it[i], search.it[0], false)) xp3_seq_push(c, &r, xp3_integer_item((int64_t)i + 1));
        }
        c->collation = c->st->default_collation;
        return r;
    }
    case XP3_FN_DISTINCT_VALUES:
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        c->collation = xp3_arg_collation(c, a, 1, f);
        Xp3Seq r = xp3_empty();
        Xp3KeyTable *t = xp3_table_new(c, c->arena, c->collation);
        for (size_t i = 0; i < s.n; i++)
        {
            Xp3Seq one = { &s.it[i], 1, 1 };
            if (xp3_table_find(c, t, one, true) == r.n) xp3_seq_push(c, &r, s.it[i]);
        }
        c->collation = c->st->default_collation;
        return r;
    }
    case XP3_FN_ZERO_OR_ONE:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        if (s.n > 1) xp3_raise(c, "FORG0003", "fn:zero-or-one is called with %zu items", s.n);
        return s;
    }
    case XP3_FN_ONE_OR_MORE:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        if (s.n == 0) xp3_raise(c, "FORG0004", "fn:one-or-more is called with an empty sequence");
        return s;
    }
    case XP3_FN_EXACTLY_ONE:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        if (s.n != 1) xp3_raise(c, "FORG0005", "fn:exactly-one is called with %zu items", s.n);
        return s;
    }
    case XP3_FN_DATA:
        return xp3_atomize(c, xp3_arg_or_context(c, a, f));
    case XP3_FN_ERROR:
        xp3_eval_error(c, a, f);
        break;
    case XP3_FN_DEEP_EQUAL:
    {
        Xp3Seq x = xp3_eval(c, a->kids[0], f);
        Xp3Seq y = xp3_eval(c, a->kids[1], f);
        c->collation = xp3_arg_collation(c, a, 2, f);
        bool r = xp3_deep_equal(c, x, y);
        c->collation = c->st->default_collation;
        return xp3_seq1(c, xp3_boolean_item(r));
    }
    }
    return xp3_empty();
}

// Strings, numbers, aggregates, QNames and nodes /////////////////////////////////////

/** Argument i converted to xs:string?: atomized, an untyped value or xs:anyURI is
    promoted to a string. NULL for the empty sequence. */
static const char *xp3_arg_string_opt(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[i], f));
    if (s.n == 0) return NULL;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is at most one xs:string, not %zu items", i + 1, xp3_fn_prefix(a), a->local, s.n);
    if (!xp3_is_stringlike(s.it[0].t)) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is an xs:string, not %s", i + 1, xp3_fn_prefix(a), a->local, xp3_type_name(s.it[0].t));
    return s.it[0].v.s;
}

/** Argument i as xs:string? where the empty sequence counts as the empty string. */
static const char *xp3_arg_string(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    const char *s = xp3_arg_string_opt(c, a, i, f);
    return s ? s : "";
}

/** Argument i as exactly one xs:string. */
static const char *xp3_arg_string_one(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    const char *s = xp3_arg_string_opt(c, a, i, f);
    if (!s) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is one xs:string, not an empty sequence", i + 1, xp3_fn_prefix(a), a->local);
    return s;
}

/** Argument i, or the context item when the call has no arguments, as node()?. */
static bool xp3_arg_node_opt(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f, XMQNode **out)
{
    Xp3Seq s;
    if (a->num_kids > i) s = xp3_eval(c, a->kids[i], f);
    else
    {
        Xp3Item it = xp3_context_item(c, f);
        if (it.t != XP3_NODE) xp3_raise(c, "XPTY0004", "the context item of fn:%s is not a node", a->local);
        s = xp3_seq1(c, it);
    }
    if (s.n == 0) return false;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "argument %zu of fn:%s is at most one node, not %zu items", i + 1, a->local, s.n);
    if (s.it[0].t != XP3_NODE) xp3_raise(c, "XPTY0004", "argument %zu of fn:%s is a node, not %s", i + 1, a->local, xp3_type_name(s.it[0].t));
    *out = s.it[0].v.n;
    return true;
}

/** Argument i as exactly one element. */
static XMQNode *xp3_arg_element(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    XMQNode *n;
    if (!xp3_arg_node_opt(c, a, i, f, &n) || xml_node_kind(n) != XML_DOM_ELEMENT)
    {
        xp3_raise(c, "XPTY0004", "argument %zu of fn:%s is one element", i + 1, a->local);
    }
    return n;
}

/** A growing string in the arena. */
typedef struct
{
    char *s;
    size_t n, cap;
} Xp3StrBuf;

static void xp3_sb_add(Xp3Ctx *c, Xp3StrBuf *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap)
    {
        size_t cap = b->cap ? b->cap * 2 : 64;
        while (cap < b->n + n + 1) cap *= 2;
        char *t = (char*)xp3_alloc(c, cap);
        if (b->n) memcpy(t, b->s, b->n);
        b->s = t;
        b->cap = cap;
    }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = 0;
}

static void xp3_sb_str(Xp3Ctx *c, Xp3StrBuf *b, const char *s)
{
    xp3_sb_add(c, b, s, strlen(s));
}

static void xp3_canonical(Xp3Ctx *c, Xp3StrBuf *b, Xp3Item it);

static void xp3_sb_char(Xp3Ctx *c, Xp3StrBuf *b, uint32_t ch)
{
    char u[4];
    size_t n;
    if (ch < 0x80) { u[0] = (char)ch; n = 1; }
    else if (ch < 0x800) { u[0] = (char)(0xC0 | (ch >> 6)); u[1] = (char)(0x80 | (ch & 63)); n = 2; }
    else if (ch < 0x10000)
    {
        u[0] = (char)(0xE0 | (ch >> 12)); u[1] = (char)(0x80 | ((ch >> 6) & 63)); u[2] = (char)(0x80 | (ch & 63));
        n = 3;
    }
    else
    {
        u[0] = (char)(0xF0 | (ch >> 18)); u[1] = (char)(0x80 | ((ch >> 12) & 63));
        u[2] = (char)(0x80 | ((ch >> 6) & 63)); u[3] = (char)(0x80 | (ch & 63));
        n = 4;
    }
    xp3_sb_add(c, b, u, n);
}

static const char *xp3_sb_get(Xp3StrBuf *b)
{
    return b->s ? b->s : "";
}

static Xp3Seq xp3_string_result(Xp3Ctx *c, const char *s)
{
    return xp3_seq1(c, xp3_string_item(XP3_STRING, s));
}

static bool xp3_is_xml_char(int64_t ch)
{
    return ch == 0x9 || ch == 0xA || ch == 0xD || (ch >= 0x20 && ch <= 0xD7FF) ||
        (ch >= 0xE000 && ch <= 0xFFFD) || (ch >= 0x10000 && ch <= 0x10FFFF);
}

/** The characters of s as codepoints, in the arena. */
static uint32_t *xp3_codepoints(Xp3Ctx *c, const char *s, size_t *n)
{
    size_t len = xp3_utf8_length(s);
    uint32_t *cps = (uint32_t*)xp3_alloc(c, (len + 1) * sizeof(uint32_t));
    size_t i = 0;
    while (*s) cps[i++] = (uint32_t)xp3_next_char(&s);
    *n = i;
    return cps;
}

static bool xp3_ends_with(const char *s, const char *t)
{
    size_t sn = strlen(s), tn = strlen(t);
    return tn <= sn && !memcmp(s + sn - tn, t, tn);
}

static const char *xp3_normalize_space(Xp3Ctx *c, const char *s)
{
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    bool space = false;
    for (; *s; s++)
    {
        if (xp3_is_ws(*s))
        {
            space = b.n > 0;
            continue;
        }
        if (space) xp3_sb_add(c, &b, " ", 1);
        space = false;
        xp3_sb_add(c, &b, s, 1);
    }
    return xp3_sb_get(&b);
}

/** The normalization form of the name NFC, NFD, NFKC or NFKD, false for another name. */
static bool xp3_normalization_form(const char *name, Xp3NormalizationForm *form)
{
    static const char *names[] = { "NFC", "NFD", "NFKC", "NFKD" };
    static const Xp3NormalizationForm forms[] = { XP3_NFC, XP3_NFD, XP3_NFKC, XP3_NFKD };
    for (size_t i = 0; i < 4; i++)
    {
        if (!strcmp(name, names[i]))
        {
            *form = forms[i];
            return true;
        }
    }
    return false;
}

/** The text s in the normalization form (xml_xpath31_normalize.h). */
static const char *xp3_normalize_text(Xp3Ctx *c, const char *s, Xp3NormalizationForm form)
{
    size_t len;
    char *r = xp3_normalize(s, strlen(s), form, &len);
    if (!r) xp3_raise(c, "FOCH0003", "the text cannot be normalized, it is not UTF-8%s", "");
    const char *copy = xp3_strdup(c, r);
    free(r);
    return copy;
}

/** fn:normalize-unicode: the form is trimmed and upper cased, "" leaves the text as it is.
    FULLY-NORMALIZED is NFC of the text, with a space before a composing character at its start. */
static const char *xp3_normalize_unicode(Xp3Ctx *c, const char *s, const char *form_name)
{
    const char *t = xp3_trim(c, form_name);
    char *upper = (char*)xp3_strdup(c, t);
    for (char *p = upper; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
    if (!upper[0]) return s;
    if (!strcmp(upper, "FULLY-NORMALIZED"))
    {
        const char *next = s;
        if (*s && xp3_normalize_is_composing((uint32_t)xp3_next_char(&next)))
        {
            Xp3StrBuf b = { NULL, 0, 0 };
            xp3_sb_add(c, &b, " ", 1);
            xp3_sb_add(c, &b, s, strlen(s));
            s = xp3_sb_get(&b);
        }
        return xp3_normalize_text(c, s, XP3_NFC);
    }
    Xp3NormalizationForm form;
    if (!xp3_normalization_form(upper, &form))
    {
        xp3_raise(c, "FOCH0003", "the normalization form %s is not supported, only NFC, NFD, NFKC, NFKD and FULLY-NORMALIZED", t);
    }
    return xp3_normalize_text(c, s, form);
}

static const char *xp3_change_case(Xp3Ctx *c, const char *s, bool upper)
{
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    while (*s)
    {
        uint32_t out[3];
        size_t n = upper ? xp3_case_upper((uint32_t)xp3_next_char(&s), out) : xp3_case_lower((uint32_t)xp3_next_char(&s), out);
        for (size_t i = 0; i < n; i++) xp3_sb_char(c, &b, out[i]);
    }
    return xp3_sb_get(&b);
}

static const char *xp3_translate(Xp3Ctx *c, const char *s, const char *map, const char *trans)
{
    size_t nm, nt;
    uint32_t *m = xp3_codepoints(c, map, &nm);
    uint32_t *t = xp3_codepoints(c, trans, &nt);
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    while (*s)
    {
        uint32_t ch = (uint32_t)xp3_next_char(&s);
        size_t i = 0;
        while (i < nm && m[i] != ch) i++;
        if (i == nm) xp3_sb_char(c, &b, ch);
        else if (i < nt) xp3_sb_char(c, &b, t[i]);
    }
    return xp3_sb_get(&b);
}

/** Percent encode the UTF-8 bytes of the characters that keep returns false for. */
static const char *xp3_percent_encode(Xp3Ctx *c, const char *s, bool (*keep)(int ch))
{
    static const char hex[] = "0123456789ABCDEF";
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    for (; *s; s++)
    {
        unsigned char ch = (unsigned char)*s;
        if (ch < 0x80 && keep(ch)) xp3_sb_add(c, &b, s, 1);
        else
        {
            char e[3] = { '%', hex[ch >> 4], hex[ch & 15] };
            xp3_sb_add(c, &b, e, 3);
        }
    }
    return xp3_sb_get(&b);
}

static bool xp3_uri_unreserved(int ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
        ch == '-' || ch == '_' || ch == '.' || ch == '~';
}

static bool xp3_iri_allowed(int ch)
{
    return ch > 0x20 && ch < 0x7F && !strchr("<>\"{}|\\^`", ch);
}

static bool xp3_html_uri_allowed(int ch)
{
    return ch >= 0x20 && ch < 0x7F;
}

/** Whether the whitespace separated tokens of s contain token. */
static bool xp3_has_token(Xp3Ctx *c, const Xp3Collation *coll, const char *s, const char *token, size_t tn)
{
    while (*s)
    {
        while (xp3_is_ws(*s)) s++;
        const char *start = s;
        while (*s && !xp3_is_ws(*s)) s++;
        if (!tn || s == start) continue;
        if (coll)
        {
            int r = xp3_collation_compare(coll, start, (size_t)(s - start), token, tn);
            if (r == -2) xp3_raise(c, "FOCH0002", "out of memory in the collation%s", "");
            if (r == 0) return true;
        }
        else if ((size_t)(s - start) == tn && !memcmp(start, token, tn)) return true;
    }
    return false;
}

/** fn:substring, the characters at the positions p with
    round(start) <= p < round(start) + round(length). */
static const char *xp3_substring(Xp3Ctx *c, const char *s, double start, bool has_length, double length)
{
    double from = xp3_round_double(start);
    double end = has_length ? from + xp3_round_double(length) : INFINITY;
    const char *begin = NULL, *stop = NULL;
    double p = 1;
    const char *q = s;
    while (*q)
    {
        const char *at = q;
        xp3_next_char(&q);
        if (from <= p && p < end)
        {
            if (!begin) begin = at;
            stop = q;
        }
        p++;
    }
    if (!begin) return "";
    return xp3_strndup(c, begin, (size_t)(stop - begin));
}

static Xp3Seq xp3_eval_string_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->op)
    {
    case XP3_FN_CODEPOINTS_TO_STRING:
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        Xp3StrBuf b = { NULL, 0, 0 };
        for (size_t i = 0; i < s.n; i++)
        {
            Xp3Item it = s.it[i];
            if (it.t == XP3_UNTYPED) it = xp3_cast_or_raise(c, it, XP3_INTEGER);
            if (!xp3_is_integer(it.t)) xp3_raise(c, "XPTY0004", "fn:codepoints-to-string takes xs:integer values, not %s", xp3_type_name(it.t));
            int64_t cp;
            if (!xp3_dec_to_int64(it.v.dec, &cp) || !xp3_is_xml_char(cp))
            {
                xp3_raise(c, "FOCH0001", "%s is not the codepoint of an XML character", xp3_to_string(c, it));
            }
            xp3_sb_char(c, &b, (uint32_t)cp);
        }
        return xp3_string_result(c, xp3_sb_get(&b));
    }
    case XP3_FN_STRING_TO_CODEPOINTS:
    {
        const char *s = xp3_arg_string(c, a, 0, f);
        Xp3Seq r = xp3_empty();
        while (*s) xp3_seq_push(c, &r, xp3_integer_item(xp3_next_char(&s)));
        return r;
    }
    case XP3_FN_COMPARE:
    case XP3_FN_CODEPOINT_EQUAL:
    {
        const char *x = xp3_arg_string_opt(c, a, 0, f);
        const char *y = xp3_arg_string_opt(c, a, 1, f);
        const Xp3Collation *coll = a->op == XP3_FN_COMPARE ? xp3_arg_collation(c, a, 2, f) : NULL;
        if (!x || !y) return xp3_empty();
        int r = strcmp(x, y);
        if (a->op == XP3_FN_CODEPOINT_EQUAL) return xp3_seq1(c, xp3_boolean_item(r == 0));
        if (coll)
        {
            r = xp3_collation_compare(coll, x, strlen(x), y, strlen(y));
            if (r == -2) xp3_raise(c, "FOCH0002", "out of memory in the collation%s", "");
        }
        return xp3_seq1(c, xp3_integer_item(r < 0 ? -1 : (r > 0 ? 1 : 0)));
    }
    case XP3_FN_CONCAT:
    {
        Xp3StrBuf b = { NULL, 0, 0 };
        for (size_t i = 0; i < a->num_kids; i++)
        {
            Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[i], f));
            if (s.n > 1) xp3_raise(c, "XPTY0004", "argument %zu of fn:concat is at most one atomic value, not %zu items", i + 1, s.n);
            if (s.n) xp3_sb_str(c, &b, xp3_to_string(c, s.it[0]));
        }
        return xp3_string_result(c, xp3_sb_get(&b));
    }
    case XP3_FN_STRING_JOIN:
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        const char *sep = a->num_kids > 1 ? xp3_arg_string_one(c, a, 1, f) : "";
        Xp3StrBuf b = { NULL, 0, 0 };
        for (size_t i = 0; i < s.n; i++)
        {
            if (i) xp3_sb_str(c, &b, sep);
            xp3_sb_str(c, &b, xp3_to_string(c, s.it[i]));
        }
        return xp3_string_result(c, xp3_sb_get(&b));
    }
    case XP3_FN_SUBSTRING:
    {
        const char *s = xp3_arg_string(c, a, 0, f);
        double start, length = 0;
        xp3_arg_double(c, a, 1, f, false, &start);
        bool has_length = a->num_kids > 2;
        if (has_length) xp3_arg_double(c, a, 2, f, false, &length);
        return xp3_string_result(c, xp3_substring(c, s, start, has_length, length));
    }
    case XP3_FN_NORMALIZE_SPACE:
    {
        const char *s = a->num_kids ? xp3_arg_string(c, a, 0, f) : xp3_to_string(c, xp3_context_item(c, f));
        return xp3_string_result(c, xp3_normalize_space(c, s));
    }
    case XP3_FN_NORMALIZE_UNICODE:
    {
        const char *s = xp3_arg_string(c, a, 0, f);
        const char *form = a->num_kids > 1 ? xp3_arg_string_one(c, a, 1, f) : "NFC";
        return xp3_string_result(c, xp3_normalize_unicode(c, s, form));
    }
    case XP3_FN_UPPER_CASE:
    case XP3_FN_LOWER_CASE:
        return xp3_string_result(c, xp3_change_case(c, xp3_arg_string(c, a, 0, f), a->op == XP3_FN_UPPER_CASE));
    case XP3_FN_TRANSLATE:
    {
        const char *s = xp3_arg_string(c, a, 0, f);
        const char *map = xp3_arg_string_one(c, a, 1, f);
        const char *trans = xp3_arg_string_one(c, a, 2, f);
        return xp3_string_result(c, xp3_translate(c, s, map, trans));
    }
    case XP3_FN_CONTAINS:
    case XP3_FN_STARTS_WITH:
    case XP3_FN_ENDS_WITH:
    {
        const char *s = xp3_arg_string(c, a, 0, f);
        const char *t = xp3_arg_string(c, a, 1, f);
        const Xp3Collation *coll = xp3_arg_collation(c, a, 2, f);
        bool r;
        if (coll)
        {
            size_t start, end;
            Xp3CollationMatch m = a->op == XP3_FN_CONTAINS ? XP3_COLLATION_CONTAINS :
                a->op == XP3_FN_STARTS_WITH ? XP3_COLLATION_STARTS_WITH : XP3_COLLATION_ENDS_WITH;
            r = xp3_collation_match(c, coll, s, t, m, &start, &end);
        }
        else if (a->op == XP3_FN_CONTAINS) r = strstr(s, t) != NULL;
        else if (a->op == XP3_FN_STARTS_WITH) r = !strncmp(s, t, strlen(t));
        else r = xp3_ends_with(s, t);
        return xp3_seq1(c, xp3_boolean_item(r));
    }
    case XP3_FN_SUBSTRING_BEFORE:
    case XP3_FN_SUBSTRING_AFTER:
    {
        const char *s = xp3_arg_string(c, a, 0, f);
        const char *t = xp3_arg_string(c, a, 1, f);
        const Xp3Collation *coll = xp3_arg_collation(c, a, 2, f);
        size_t start, end;
        if (!xp3_collation_match(c, coll, s, t, XP3_COLLATION_CONTAINS, &start, &end)) return xp3_string_result(c, "");
        if (a->op == XP3_FN_SUBSTRING_BEFORE) return xp3_string_result(c, xp3_strndup(c, s, start));
        return xp3_string_result(c, s + end);
    }
    case XP3_FN_CONTAINS_TOKEN:
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        const char *token = xp3_arg_string_one(c, a, 1, f);
        const Xp3Collation *coll = xp3_arg_collation(c, a, 2, f);
        while (xp3_is_ws(*token)) token++;
        size_t tn = strlen(token);
        while (tn && xp3_is_ws(token[tn-1])) tn--;
        bool found = false;
        for (size_t i = 0; i < s.n && !found; i++)
        {
            if (!xp3_is_stringlike(s.it[i].t)) xp3_raise(c, "XPTY0004", "argument 1 of fn:contains-token is xs:string*, not %s", xp3_type_name(s.it[i].t));
            found = xp3_has_token(c, coll, s.it[i].v.s, token, tn);
        }
        return xp3_seq1(c, xp3_boolean_item(found));
    }
    case XP3_FN_ENCODE_FOR_URI:
        return xp3_string_result(c, xp3_percent_encode(c, xp3_arg_string(c, a, 0, f), xp3_uri_unreserved));
    case XP3_FN_IRI_TO_URI:
        return xp3_string_result(c, xp3_percent_encode(c, xp3_arg_string(c, a, 0, f), xp3_iri_allowed));
    case XP3_FN_ESCAPE_HTML_URI:
        return xp3_string_result(c, xp3_percent_encode(c, xp3_arg_string(c, a, 0, f), xp3_html_uri_allowed));
    case XP3_FN_COLLATION_KEY:
    {
        // With the codepoint collation the UTF-8 bytes are a key: their order is the
        // order of the codepoints.
        const char *s = xp3_arg_string_one(c, a, 0, f);
        const Xp3Collation *coll = xp3_arg_collation(c, a, 1, f);
        Xp3Item it;
        it.t = XP3_BASE64_BINARY;
        it.v.bin.bytes = (const unsigned char*)s;
        it.v.bin.len = strlen(s);
        if (coll)
        {
            size_t len;
            unsigned char *key = xp3_collation_key(coll, s, strlen(s), &len);
            if (!key) xp3_raise(c, "FOCH0002", "out of memory in the collation%s", "");
            unsigned char *copy = (unsigned char*)xp3_alloc(c, len ? len : 1);
            memcpy(copy, key, len);
            free(key);
            it.v.bin.bytes = copy;
            it.v.bin.len = len;
        }
        return xp3_seq1(c, it);
    }
    case XP3_FN_DEFAULT_COLLATION:
        return xp3_string_result(c, c->st->default_collation_uri ? c->st->default_collation_uri : XP3_CODEPOINT_COLLATION);
    }
    return xp3_empty();
}

/** Argument i of a numeric function as xs:numeric?: an untyped value becomes xs:double. */
static bool xp3_arg_numeric_opt(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f, Xp3Item *out)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[i], f));
    if (s.n == 0) return false;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is at most one number, not %zu items", i + 1, xp3_fn_prefix(a), a->local, s.n);
    Xp3Item it = s.it[0];
    if (it.t == XP3_UNTYPED) it = xp3_cast_or_raise(c, it, XP3_DOUBLE);
    if (!xp3_is_numeric(it.t)) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is a number, not %s", i + 1, xp3_fn_prefix(a), a->local, xp3_type_name(it.t));
    *out = it;
    return true;
}

/** The type of the result of abs, ceiling, floor and the rounding functions: the
    primitive type, xs:integer for the integer types. */
static int xp3_numeric_result_type(int t)
{
    return xp3_is_integer(t) ? XP3_INTEGER : xp3_primitive(t);
}

/** Round a double to precision digits after the point (before it when negative), with a
    tie rounded toward +INF or to even. The double is converted to the xs:decimal of its
    exact value first, as F&O says, so round-half-to-even(xs:float(0.05), 1) is 0.1 since
    the float is slightly above 0.05. */
static double xp3_round_double_precision(double d, int64_t precision, bool half_even)
{
    if (isnan(d) || isinf(d) || d == 0) return d;
    // An integer double (beyond 2^53 all are) has nothing after the point, a double has no
    // digits beyond 1100 after the point, and none is half of 10^309.
    if (precision >= 0 && fabs(d) >= 9007199254740992.0) return d;
    if (precision > 1100) return d;
    if (precision < -308) return copysign(0.0, d);
    Xp3Dec v, r;
    Xp3Rounding mode = half_even ? XP3_ROUND_HALF_EVEN : XP3_ROUND_HALF_CEILING;
    if (precision <= XP3_DEC_MAX_SCALE && precision >= -37 && fabs(d) < 1e37 &&
        xp3_dec_from_double(d, &v) == XP3_DEC_OK && xp3_dec_quantize(v, (int)precision, mode, &r) == XP3_DEC_OK)
    {
        double back = xp3_dec_to_double(r);
        return back == 0 ? copysign(0.0, d) : back;
    }
    // Beyond the decimals (tiny values with a large precision, huge ones with a negative
    // one): scale with doubles, which may be off in the last digit.
    if (precision > 300) return d;
    double p = pow(10.0, (double)-precision);
    double q = d / p;
    double x = half_even ? nearbyint(q) : floor(q + 0.5);
    if (precision > 0 && fabs(x) < 9007199254740992.0)
    {
        // The nearest double of the decimal digits.
        char buf[64];
        snprintf(buf, sizeof(buf), "%.0fe%d", x, -(int)precision);
        x = strtod(buf, NULL);
    }
    else x *= p;
    return x == 0 ? copysign(0.0, d) : x;
}

static Xp3Seq xp3_eval_round(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item x;
    if (!xp3_arg_numeric_opt(c, a, 0, f, &x)) return xp3_empty();
    int64_t precision = a->num_kids > 1 ? xp3_position(xp3_arg_integer(c, a, 1, f)) : 0;
    bool half_even = a->op == XP3_FN_ROUND_HALF_TO_EVEN;
    int t = xp3_numeric_result_type(x.t);
    if (xp3_is_decimal(x.t))
    {
        if (precision > XP3_DEC_MAX_SCALE) precision = XP3_DEC_MAX_SCALE;
        if (precision < -76) return xp3_seq1(c, xp3_dec_item(t, xp3_dec_from_int64(0)));
        Xp3Dec r;
        if (xp3_dec_quantize(x.v.dec, (int)precision, half_even ? XP3_ROUND_HALF_EVEN : XP3_ROUND_HALF_CEILING, &r) != XP3_DEC_OK)
        {
            xp3_raise(c, "FOAR0002", "the result of fn:%s does not fit in 38 digits", a->local);
        }
        return xp3_seq1(c, xp3_dec_item(t, r));
    }
    double d = x.v.d;
    if (precision == 0 && !half_even)
    {
        double r = xp3_round_double(d);
        return xp3_seq1(c, xp3_double_item(t, r == 0 ? copysign(0.0, d) : r));
    }
    return xp3_seq1(c, xp3_double_item(t, xp3_round_double_precision(d, precision, half_even)));
}

/** Prepare the values of sum, avg, min and max: atomized, untyped values become xs:double. */
static Xp3Seq xp3_aggregate_values(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
    for (size_t i = 0; i < s.n; i++)
    {
        if (s.it[i].t == XP3_UNTYPED) s.it[i] = xp3_cast_or_raise(c, s.it[i], XP3_DOUBLE);
    }
    return s;
}

static Xp3Item xp3_sum(Xp3Ctx *c, Xp3Ast *a, Xp3Seq s)
{
    // Numbers, or yearMonthDurations, or dayTimeDurations.
    int kind = 0;
    for (size_t i = 0; i < s.n; i++)
    {
        int t = s.it[i].t;
        int k = xp3_is_numeric(t) ? 1 : (t == XP3_YEARMONTH_DURATION ? 2 : (t == XP3_DAYTIME_DURATION ? 3 : 0));
        if (!k) xp3_raise(c, "FORG0006", "fn:%s of %s is not defined", a->local, xp3_type_name(t));
        if (i && k != kind) xp3_raise(c, "FORG0006", "fn:%s of %s and %s is not defined", a->local, xp3_type_name(s.it[0].t), xp3_type_name(t));
        kind = k;
    }
    // One item is the result as it is, eg an xs:unsignedShort stays one.
    Xp3Item r = s.it[0];
    for (size_t i = 1; i < s.n; i++) r = xp3_arith(c, XP3_OP_ADD, r, s.it[i]);
    return r;
}

/** The type min and max promote the values to: xs:double or xs:float for numbers that mix
    with them, xs:string for xs:anyURI mixed with strings, else -1 for no promotion. The
    values must be comparable, FORG0006 otherwise. */
static int xp3_minmax_promotion(Xp3Ctx *c, Xp3Ast *a, Xp3Seq s)
{
    int kind = 0;
    bool has_double = false, has_float = false, has_string = false, has_uri = false;
    for (size_t i = 0; i < s.n; i++)
    {
        int t = s.it[i].t;
        int p = xp3_primitive(t);
        // 1 numbers, 2 strings, 3 and 4 the two ordered durations, else the primitive type,
        // which must be ordered.
        int k = xp3_is_numeric(t) ? 1 : (xp3_is_stringlike(t) ? 2 : p + 10);
        if (t == XP3_YEARMONTH_DURATION) k = 3;
        if (t == XP3_DAYTIME_DURATION) k = 4;
        if (k >= 10 && p != XP3_BOOLEAN && p != XP3_HEX_BINARY && p != XP3_BASE64_BINARY &&
            p != XP3_DATETIME && p != XP3_DATE && p != XP3_TIME)
        {
            xp3_raise(c, "FORG0006", "fn:%s of %s is not defined", a->local, xp3_type_name(t));
        }
        if (i && k != kind) xp3_raise(c, "FORG0006", "fn:%s of %s and %s is not defined", a->local, xp3_type_name(s.it[0].t), xp3_type_name(t));
        kind = k;
        if (p == XP3_DOUBLE) has_double = true;
        if (p == XP3_FLOAT) has_float = true;
        if (p == XP3_STRING) has_string = true;
        if (p == XP3_ANYURI) has_uri = true;
    }
    if (kind == 1) return has_double ? XP3_DOUBLE : (has_float ? XP3_FLOAT : -1);
    if (kind == 2 && has_string && has_uri) return XP3_STRING;
    return -1;
}

static Xp3Seq xp3_eval_minmax(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq s = xp3_aggregate_values(c, a, f);
    const Xp3Collation *coll = xp3_arg_collation(c, a, 1, f);
    if (s.n == 0) return s;
    int t = xp3_minmax_promotion(c, a, s);
    bool want_max = a->op == XP3_FN_MAX;
    Xp3Item best = s.it[0];
    for (size_t i = 0; i < s.n; i++)
    {
        Xp3Item it = s.it[i];
        if (t >= 0 && xp3_primitive(it.t) != t) it = xp3_cast_or_raise(c, it, t);
        if (xp3_is_numeric(it.t) && !xp3_is_decimal(it.t) && isnan(it.v.d)) return xp3_seq1(c, it);
        if (i == 0) best = it;
        else
        {
            c->collation = coll;
            int r = xp3_compare_atomic(c, it, best, XP3_OP_LT);
            c->collation = c->st->default_collation;
            if (want_max ? r == 1 : r == -1) best = it;
        }
    }
    return xp3_seq1(c, best);
}

static Xp3Seq xp3_eval_math(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->op == XP3_FN_MATH_PI) return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, 3.141592653589793));
    double x, y = 0;
    if (a->op == XP3_FN_MATH_ATAN2)
    {
        xp3_arg_double(c, a, 0, f, false, &x);
        xp3_arg_double(c, a, 1, f, false, &y);
        return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, atan2(x, y)));
    }
    if (!xp3_arg_double(c, a, 0, f, true, &x)) return xp3_empty();
    double r = 0;
    switch (a->op)
    {
    case XP3_FN_MATH_EXP: r = exp(x); break;
    case XP3_FN_MATH_EXP10: r = pow(10.0, x); break;
    case XP3_FN_MATH_LOG: r = log(x); break;
    case XP3_FN_MATH_LOG10: r = log10(x); break;
    case XP3_FN_MATH_SQRT: r = sqrt(x); break;
    case XP3_FN_MATH_SIN: r = sin(x); break;
    case XP3_FN_MATH_COS: r = cos(x); break;
    case XP3_FN_MATH_TAN: r = tan(x); break;
    case XP3_FN_MATH_ASIN: r = asin(x); break;
    case XP3_FN_MATH_ACOS: r = acos(x); break;
    case XP3_FN_MATH_ATAN: r = atan(x); break;
    case XP3_FN_MATH_POW:
    {
        Xp3Item p;
        if (!xp3_arg_numeric_opt(c, a, 1, f, &p)) xp3_raise(c, "XPTY0004", "the exponent of math:pow is one number, not an empty sequence");
        y = xp3_numeric_value(p);
        // pow(-1, +-INF) is 1 in C and IEEE 754, F&O follows Java and gives 1 too.
        r = pow(x, y);
        break;
    }
    }
    return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, r));
}

static Xp3Seq xp3_eval_numeric_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->op)
    {
    case XP3_FN_ABS:
    case XP3_FN_CEILING:
    case XP3_FN_FLOOR:
    {
        Xp3Item x;
        if (!xp3_arg_numeric_opt(c, a, 0, f, &x)) return xp3_empty();
        int t = xp3_numeric_result_type(x.t);
        if (xp3_is_decimal(x.t))
        {
            Xp3Dec r = x.v.dec;
            if (a->op == XP3_FN_ABS) r = xp3_dec_abs(r);
            else if (xp3_dec_quantize(r, 0, a->op == XP3_FN_CEILING ? XP3_ROUND_CEILING : XP3_ROUND_FLOOR, &r) != XP3_DEC_OK)
            {
                xp3_raise(c, "FOAR0002", "the result of fn:%s does not fit in 38 digits", a->local);
            }
            return xp3_seq1(c, xp3_dec_item(t, r));
        }
        double d = x.v.d;
        d = a->op == XP3_FN_ABS ? fabs(d) : (a->op == XP3_FN_CEILING ? ceil(d) : floor(d));
        return xp3_seq1(c, xp3_double_item(t, d));
    }
    case XP3_FN_ROUND:
    case XP3_FN_ROUND_HALF_TO_EVEN:
        return xp3_eval_round(c, a, f);
    case XP3_FN_SUM:
    {
        Xp3Seq s = xp3_aggregate_values(c, a, f);
        if (s.n == 0)
        {
            if (a->num_kids > 1)
            {
                Xp3Seq zero = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
                if (zero.n > 1) xp3_raise(c, "XPTY0004", "the zero of fn:sum is at most one atomic value, not %zu items", zero.n);
                return zero;
            }
            return xp3_seq1(c, xp3_integer_item(0));
        }
        if (a->num_kids > 1) xp3_eval(c, a->kids[1], f);
        return xp3_seq1(c, xp3_sum(c, a, s));
    }
    case XP3_FN_AVG:
    {
        Xp3Seq s = xp3_aggregate_values(c, a, f);
        if (s.n == 0) return s;
        Xp3Item total = xp3_sum(c, a, s);
        return xp3_seq1(c, xp3_arith(c, XP3_OP_DIV, total, xp3_integer_item((int64_t)s.n)));
    }
    case XP3_FN_MIN:
    case XP3_FN_MAX:
        return xp3_eval_minmax(c, a, f);
    }
    return xp3_eval_math(c, a, f);
}

static Xp3Item xp3_qname_item(Xp3Ctx *c, const char *uri, const char *prefix, const char *local)
{
    Xp3Item it;
    it.t = XP3_QNAME;
    it.v.q.uri = uri && uri[0] ? xp3_strdup(c, uri) : NULL;
    it.v.q.prefix = prefix && prefix[0] ? xp3_strdup(c, prefix) : NULL;
    it.v.q.local = xp3_strdup(c, local);
    return it;
}

/** The namespace of prefix (NULL for the default namespace) in scope on the element,
    NULL when it is not declared. */
static const char *xp3_in_scope_uri(XMQNode *e, const char *prefix)
{
    if (prefix && !strcmp(prefix, "xml")) return "http://www.w3.org/XML/1998/namespace";
    XmlNs *ns = xml_ns_lookup_prefix(e, prefix);
    if (!ns) return NULL;
    const char *uri = xml_ns_uri(ns);
    return uri && uri[0] ? uri : NULL;
}

/** Split a lexical QName into prefix and local, false when it is not one. */
static bool xp3_split_qname(Xp3Ctx *c, const char *s, const char **prefix, const char **local)
{
    if (!xp3_is_name(s, true, false)) return false;
    const char *colon = strchr(s, ':');
    if (colon && (colon == s || strchr(colon + 1, ':') || !colon[1])) return false;
    *prefix = colon ? xp3_strndup(c, s, (size_t)(colon - s)) : NULL;
    *local = colon ? colon + 1 : s;
    return true;
}

/** The lexical name of an element or attribute as written, prefix:local. */
static const char *xp3_node_qname(Xp3Ctx *c, XMQNode *n)
{
    const char *prefix = xml_node_ns_uri(n) ? xml_node_ns_prefix(n) : NULL;
    const char *local = xml_node_name(n);
    if (!prefix || !prefix[0]) return local;
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_str(c, &b, prefix);
    xp3_sb_add(c, &b, ":", 1);
    xp3_sb_str(c, &b, local);
    return xp3_sb_get(&b);
}

static const char *xp3_node_uri(XMQNode *n)
{
    const char *uri = xml_node_ns_uri(n);
    return uri && uri[0] ? uri : NULL;
}

/** The position of n among the preceding siblings that match the same step of fn:path. */
static size_t xp3_path_index(XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    bool text = k == XML_DOM_TEXT || k == XML_DOM_CDATA;
    size_t i = 1;
    for (XMQNode *s = xp3_prev_sibling(n); s; s = xp3_prev_sibling(s))
    {
        XmlNodeKind sk = xml_node_kind(s);
        if (text ? (sk == XML_DOM_TEXT || sk == XML_DOM_CDATA) : sk == k)
        {
            if (k == XML_DOM_TEXT || k == XML_DOM_CDATA || k == XML_DOM_COMMENT) i++;
            else if (k == XML_DOM_PI) i += !strcmp(xml_node_name(s), xml_node_name(n));
            else
            {
                const char *u1 = xp3_node_uri(s), *u2 = xp3_node_uri(n);
                if (!strcmp(xml_node_name(s), xml_node_name(n)) && !strcmp(u1 ? u1 : "", u2 ? u2 : "")) i++;
            }
        }
    }
    return i;
}

static const char *xp3_node_path(Xp3Ctx *c, XMQNode *n)
{
    // The steps from n up to the root, written in reverse order.
    size_t num = 0;
    for (XMQNode *p = n; xp3_parent(p); p = xp3_parent(p)) num++;
    const char **steps = (const char**)xp3_alloc(c, (num + 1) * sizeof(char*));
    size_t i = num;
    XMQNode *p = n;
    for (; xp3_parent(p); p = xp3_parent(p))
    {
        char buf[64];
        Xp3StrBuf b = { NULL, 0, 0 };
        const char *uri = xp3_node_uri(p);
        switch (xml_node_kind(p))
        {
        case XML_DOM_ELEMENT:
            xp3_sb_str(c, &b, "Q{");
            xp3_sb_str(c, &b, uri ? uri : "");
            xp3_sb_str(c, &b, "}");
            xp3_sb_str(c, &b, xml_node_name(p));
            snprintf(buf, sizeof(buf), "[%zu]", xp3_path_index(p));
            xp3_sb_str(c, &b, buf);
            break;
        case XML_DOM_ATTRIBUTE:
            xp3_sb_str(c, &b, "@");
            if (uri)
            {
                xp3_sb_str(c, &b, "Q{");
                xp3_sb_str(c, &b, uri);
                xp3_sb_str(c, &b, "}");
            }
            xp3_sb_str(c, &b, xml_node_name(p));
            break;
        case XML_DOM_TEXT: case XML_DOM_CDATA:
            snprintf(buf, sizeof(buf), "text()[%zu]", xp3_path_index(p));
            xp3_sb_str(c, &b, buf);
            break;
        case XML_DOM_COMMENT:
            snprintf(buf, sizeof(buf), "comment()[%zu]", xp3_path_index(p));
            xp3_sb_str(c, &b, buf);
            break;
        case XML_DOM_PI:
            xp3_sb_str(c, &b, "processing-instruction(");
            xp3_sb_str(c, &b, xml_node_name(p));
            snprintf(buf, sizeof(buf), ")[%zu]", xp3_path_index(p));
            xp3_sb_str(c, &b, buf);
            break;
        case XML_DOM_NAMESPACE:
        {
            const char *prefix = xml_node_name(p);
            if (prefix && prefix[0])
            {
                xp3_sb_str(c, &b, "namespace::");
                xp3_sb_str(c, &b, prefix);
            }
            else xp3_sb_str(c, &b, "namespace::*[Q{http://www.w3.org/2005/xpath-functions}local-name()=\"\"]");
            break;
        }
        default:
            break;
        }
        steps[--i] = xp3_sb_get(&b);
    }
    Xp3StrBuf r = { NULL, 0, 0 };
    if (xml_node_kind(p) != XML_DOM_DOCUMENT) xp3_sb_str(c, &r, "Q{http://www.w3.org/2005/xpath-functions}root()");
    else if (num == 0) xp3_sb_str(c, &r, "/");
    for (size_t j = 0; j < num; j++)
    {
        xp3_sb_str(c, &r, "/");
        xp3_sb_str(c, &r, steps[j]);
    }
    return xp3_sb_get(&r);
}

/** The value of the xml:lang attribute of the element, NULL when it has none. */
static const char *xp3_xml_lang(Xp3Ctx *c, XMQNode *e)
{
    for (XMQAttr *at = xml_node_first_attr(e); at; at = xml_attr_next(at))
    {
        XMQNode *an = xml_attr_node(at);
        const char *uri = xml_node_ns_uri(an);
        if (!strcmp(xml_node_name(an), "lang") && uri && !strcmp(uri, "http://www.w3.org/XML/1998/namespace")) return xp3_string_value(c, an);
        if (!uri && !strcmp(xml_node_name(an), "xml:lang")) return xp3_string_value(c, an);
    }
    return NULL;
}

static bool xp3_lang(Xp3Ctx *c, const char *lang, XMQNode *n)
{
    const char *the_lang = NULL;
    for (XMQNode *p = n; p && !the_lang; p = xp3_parent(p))
    {
        if (xml_node_kind(p) == XML_DOM_ELEMENT) the_lang = xp3_xml_lang(c, p);
    }
    if (!the_lang) return false;
    size_t i;
    for (i = 0; lang[i]; i++)
    {
        int x = (unsigned char)lang[i], y = (unsigned char)the_lang[i];
        if (!y) return false;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return false;
    }
    return the_lang[i] == 0 || the_lang[i] == '-';
}

/** The kind of ID of an attribute: 1 for an ID (xml:id or declared ID in the dtd), 2 for
    IDREF and 3 for IDREFS, as declared in the dtd, else 0. */
static int xp3_id_kind(XMQNode *dtd, XMQNode *e, XMQNode *attr)
{
    const char *name = xml_node_name(attr);
    const char *uri = xml_node_ns_uri(attr);
    if ((!strcmp(name, "id") && uri && !strcmp(uri, "http://www.w3.org/XML/1998/namespace")) ||
        (!uri && !strcmp(name, "xml:id")))
    {
        return 1;
    }
    if (!dtd) return 0;
    const char *ename = xml_node_name(e);
    size_t en = strlen(ename), an = strlen(name);
    for (XMQNode *d = xml_node_first_child(dtd); d; d = xml_node_next(d))
    {
        if (xml_node_kind(d) != XML_DOM_ATTRIBUTE_DECL) continue;
        // The text is "<!ATTLIST element attribute TYPE ...".
        const char *t = xml_node_content(d);
        if (!t || strncmp(t, "<!ATTLIST ", 10)) continue;
        t += 10;
        if (strncmp(t, ename, en) || t[en] != ' ') continue;
        t += en + 1;
        if (strncmp(t, name, an) || t[an] != ' ') continue;
        t += an + 1;
        if (!strncmp(t, "IDREFS", 6) && (t[6] == ' ' || !t[6])) return 3;
        if (!strncmp(t, "IDREF", 5) && (t[5] == ' ' || !t[5])) return 2;
        if (!strncmp(t, "ID", 2) && (t[2] == ' ' || !t[2])) return 1;
        return 0;
    }
    return 0;
}

/** The whitespace separated tokens of the strings of s. */
static Xp3Seq xp3_tokens(Xp3Ctx *c, Xp3Seq s)
{
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < s.n; i++)
    {
        const char *p = s.it[i].v.s;
        while (*p)
        {
            while (xp3_is_ws(*p)) p++;
            const char *start = p;
            while (*p && !xp3_is_ws(*p)) p++;
            if (p > start) xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, xp3_strndup(c, start, (size_t)(p - start))));
        }
    }
    return r;
}

static bool xp3_token_listed(Xp3Seq tokens, const char *s, size_t n)
{
    for (size_t i = 0; i < tokens.n; i++)
    {
        if (strlen(tokens.it[i].v.s) == n && !memcmp(tokens.it[i].v.s, s, n)) return true;
    }
    return false;
}

/** fn:id, fn:element-with-id and fn:idref: the elements with an ID, or the attributes with
    an IDREF, that are in the list of argument 0, in the tree of the node of argument 1. */
static Xp3Seq xp3_eval_id(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq values = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
    for (size_t i = 0; i < values.n; i++)
    {
        if (!xp3_is_stringlike(values.it[i].t)) xp3_raise(c, "XPTY0004", "argument 1 of fn:%s is xs:string*, not %s", a->local, xp3_type_name(values.it[i].t));
    }
    XMQNode *n;
    if (!xp3_arg_node_opt(c, a, 1, f, &n)) xp3_raise(c, "XPTY0004", "argument 2 of fn:%s is one node", a->local);
    XMQNode *root = xp3_root(n);
    if (xml_node_kind(root) != XML_DOM_DOCUMENT) xp3_raise(c, "FODC0001", "the node of fn:%s is not in a document", a->local);
    bool idref = a->op == XP3_FN_IDREF;
    // The argument of fn:idref has one id in each string.
    Xp3Seq tokens = idref ? values : xp3_tokens(c, values);
    XMQNode *dtd = xml_dom_dtd(xml_node_dom(root));
    Xp3Seq r = xp3_empty();
    Xp3Seq found = xp3_empty(); // The ID values found so far, the first element wins.
    for (XMQNode *e = root; e; e = xp3_next_in_subtree(root, e))
    {
        if (xml_node_kind(e) != XML_DOM_ELEMENT) continue;
        bool added = false;
        for (XMQAttr *at = xml_node_first_attr(e); at; at = xml_attr_next(at))
        {
            XMQNode *an = xml_attr_node(at);
            int kind = xp3_id_kind(dtd, e, an);
            if (!kind) continue;
            Xp3Seq v = xp3_tokens(c, xp3_seq1(c, xp3_string_item(XP3_STRING, xp3_string_value(c, an))));
            if (!idref && kind == 1 && v.n == 1)
            {
                const char *id = v.it[0].v.s;
                if (!added && xp3_token_listed(tokens, id, strlen(id)) && !xp3_token_listed(found, id, strlen(id)))
                {
                    xp3_seq_push(c, &r, xp3_node_item(e));
                    added = true;
                }
                xp3_seq_push(c, &found, v.it[0]);
            }
            if (idref && kind >= 2)
            {
                for (size_t i = 0; i < v.n; i++)
                {
                    if (xp3_token_listed(tokens, v.it[i].v.s, strlen(v.it[i].v.s)))
                    {
                        xp3_seq_push(c, &r, xp3_node_item(an));
                        break;
                    }
                }
            }
        }
    }
    return r;
}

/** The index of n in the sorted nodes s, or s.n. */
static size_t xp3_find_node(Xp3Seq s, XMQNode *n)
{
    size_t lo = 0, hi = s.n;
    while (lo < hi)
    {
        size_t mid = (lo + hi) / 2;
        int r = xp3_compare_order(s.it[mid].v.n, n);
        if (r == 0) return mid;
        if (r < 0) lo = mid + 1;
        else hi = mid;
    }
    return s.n;
}

static Xp3Seq xp3_eval_innermost_outermost(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq s = xp3_eval(c, a->kids[0], f);
    Xp3Seq sorted = xp3_empty();
    for (size_t i = 0; i < s.n; i++)
    {
        if (s.it[i].t != XP3_NODE) xp3_raise(c, "XPTY0004", "fn:%s takes nodes, not %s", a->local, xp3_type_name(s.it[i].t));
        xp3_seq_push(c, &sorted, s.it[i]);
    }
    xp3_sort_nodes(&sorted);
    // has_kin[i]: node i has an ancestor (outermost) or a descendant (innermost) in the set.
    bool *has_kin = (bool*)xp3_alloc(c, sorted.n + 1);
    for (size_t i = 0; i < sorted.n; i++)
    {
        for (XMQNode *p = xp3_parent(sorted.it[i].v.n); p; p = xp3_parent(p))
        {
            size_t j = xp3_find_node(sorted, p);
            if (j == sorted.n) continue;
            if (a->op == XP3_FN_OUTERMOST)
            {
                has_kin[i] = true;
                break;
            }
            has_kin[j] = true;
        }
    }
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < sorted.n; i++) if (!has_kin[i]) xp3_seq_push(c, &r, sorted.it[i]);
    return r;
}

/** A name for the node: the number of its tree and its position in document order. */
static const char *xp3_generate_id(Xp3Ctx *c, XMQNode *n)
{
    XMQNode *root = xp3_root(n);
    size_t i = 0;
    for (XMQNode *p = root; p; p = xp3_next_in_subtree(root, p))
    {
        i++;
        if (p == n) break;
        bool found = false;
        if (xml_node_kind(p) == XML_DOM_ELEMENT)
        {
            for (XMQAttr *at = xml_node_first_attr(p); at && !found; at = xml_attr_next(at))
            {
                i++;
                found = xml_attr_node(at) == n;
            }
        }
        if (found) break;
    }
    char buf[64];
    int tree = xml_node_line(root);
    if (tree < 0) snprintf(buf, sizeof(buf), "T%dN%zu", -tree, i);
    else snprintf(buf, sizeof(buf), "N%zu", i);
    return xp3_strdup(c, buf);
}

static Xp3Seq xp3_eval_node_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->op)
    {
    case XP3_FN_QNAME:
    {
        const char *uri = xp3_arg_string(c, a, 0, f);
        const char *lexical = xp3_arg_string_one(c, a, 1, f);
        const char *prefix, *local;
        if (!xp3_split_qname(c, lexical, &prefix, &local)) xp3_raise(c, "FOCA0002", "\"%.100s\" is not a lexical QName", lexical);
        if (prefix && !uri[0]) xp3_raise(c, "FOCA0002", "the QName %.100s has a prefix but no namespace", lexical);
        return xp3_seq1(c, xp3_qname_item(c, uri, prefix, local));
    }
    case XP3_FN_RESOLVE_QNAME:
    {
        const char *lexical = xp3_arg_string_opt(c, a, 0, f);
        XMQNode *e = xp3_arg_element(c, a, 1, f);
        if (!lexical) return xp3_empty();
        const char *prefix, *local;
        if (!xp3_split_qname(c, lexical, &prefix, &local)) xp3_raise(c, "FOCA0002", "\"%.100s\" is not a lexical QName", lexical);
        const char *uri = xp3_in_scope_uri(e, prefix);
        if (prefix && !uri) xp3_raise(c, "FONS0004", "the prefix %s is not declared on the element", prefix);
        return xp3_seq1(c, xp3_qname_item(c, uri, prefix, local));
    }
    case XP3_FN_PREFIX_FROM_QNAME:
    case XP3_FN_LOCAL_NAME_FROM_QNAME:
    case XP3_FN_NAMESPACE_URI_FROM_QNAME:
    {
        Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        if (s.n == 0) return s;
        if (s.n == 1 && s.it[0].t == XP3_UNTYPED) xp3_raise(c, "XPTY0117", "fn:%s takes an xs:QName, an untyped value cannot be converted to one", a->local);
        if (s.n > 1 || xp3_primitive(s.it[0].t) != XP3_QNAME) xp3_raise(c, "XPTY0004", "fn:%s takes one xs:QName", a->local);
        Xp3QName q = s.it[0].v.q;
        if (a->op == XP3_FN_PREFIX_FROM_QNAME) return q.prefix ? xp3_seq1(c, xp3_string_item(XP3_NCNAME, q.prefix)) : xp3_empty();
        if (a->op == XP3_FN_LOCAL_NAME_FROM_QNAME) return xp3_seq1(c, xp3_string_item(XP3_NCNAME, q.local));
        return xp3_seq1(c, xp3_string_item(XP3_ANYURI, q.uri ? q.uri : ""));
    }
    case XP3_FN_NAMESPACE_URI_FOR_PREFIX:
    {
        const char *prefix = xp3_arg_string(c, a, 0, f);
        XMQNode *e = xp3_arg_element(c, a, 1, f);
        const char *uri = xp3_in_scope_uri(e, prefix[0] ? prefix : NULL);
        return uri ? xp3_seq1(c, xp3_string_item(XP3_ANYURI, uri)) : xp3_empty();
    }
    case XP3_FN_IN_SCOPE_PREFIXES:
    {
        // The order is implementation dependent: the declarations from the element up,
        // then xml.
        XMQNode *e = xp3_arg_element(c, a, 0, f);
        Xp3Seq r = xp3_empty();
        Xp3Seq seen = xp3_empty();
        for (XMQNode *p = e; p && xml_node_kind(p) == XML_DOM_ELEMENT; p = xp3_parent(p))
        {
            for (XmlNs *ns = xml_node_first_ns_decl(p); ns; ns = xml_ns_next_decl(ns))
            {
                const char *prefix = xml_ns_prefix(ns);
                if (!prefix) prefix = "";
                if (!strcmp(prefix, "xml") || xp3_token_listed(seen, prefix, strlen(prefix))) continue;
                xp3_seq_push(c, &seen, xp3_string_item(XP3_STRING, prefix));
                const char *uri = xml_ns_uri(ns);
                if (uri && uri[0]) xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, prefix));
            }
        }
        // A namespace of the element name that is not declared, as xmq allows.
        const char *uri = xp3_node_uri(e);
        const char *prefix = uri ? xml_node_ns_prefix(e) : NULL;
        if (!prefix) prefix = "";
        if (uri && !xp3_token_listed(seen, prefix, strlen(prefix))) xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, prefix));
        xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, "xml"));
        return r;
    }
    case XP3_FN_NAME:
    case XP3_FN_LOCAL_NAME:
    case XP3_FN_NAMESPACE_URI:
    case XP3_FN_NODE_NAME:
    {
        XMQNode *n;
        bool has = xp3_arg_node_opt(c, a, 0, f, &n);
        XmlNodeKind k = has ? xml_node_kind(n) : XML_DOM_DOCUMENT;
        bool named = has && (k == XML_DOM_ELEMENT || k == XML_DOM_ATTRIBUTE);
        const char *pi_or_ns = has && (k == XML_DOM_PI || k == XML_DOM_NAMESPACE) ? xml_node_name(n) : NULL;
        if (pi_or_ns && !pi_or_ns[0]) pi_or_ns = NULL;
        switch (a->op)
        {
        case XP3_FN_NAME:
            return xp3_string_result(c, named ? xp3_node_qname(c, n) : (pi_or_ns ? pi_or_ns : ""));
        case XP3_FN_LOCAL_NAME:
            return xp3_string_result(c, named ? xml_node_name(n) : (pi_or_ns ? pi_or_ns : ""));
        case XP3_FN_NAMESPACE_URI:
        {
            const char *uri = named ? xp3_node_uri(n) : NULL;
            return xp3_seq1(c, xp3_string_item(XP3_ANYURI, uri ? uri : ""));
        }
        default:
            if (named) return xp3_seq1(c, xp3_qname_item(c, xp3_node_uri(n), xp3_node_uri(n) ? xml_node_ns_prefix(n) : NULL, xml_node_name(n)));
            if (pi_or_ns) return xp3_seq1(c, xp3_qname_item(c, NULL, NULL, pi_or_ns));
            return xp3_empty();
        }
    }
    case XP3_FN_NILLED:
    {
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 0, f, &n) || xml_node_kind(n) != XML_DOM_ELEMENT) return xp3_empty();
        // Only a validated element can be nilled, select3 sees untyped trees.
        return xp3_seq1(c, xp3_boolean_item(false));
    }
    case XP3_FN_ROOT:
    {
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 0, f, &n)) return xp3_empty();
        return xp3_seq1(c, xp3_node_item(xp3_root(n)));
    }
    case XP3_FN_HAS_CHILDREN:
    {
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 0, f, &n)) return xp3_seq1(c, xp3_boolean_item(false));
        return xp3_seq1(c, xp3_boolean_item(xp3_first_child(n) != NULL));
    }
    case XP3_FN_INNERMOST:
    case XP3_FN_OUTERMOST:
        return xp3_eval_innermost_outermost(c, a, f);
    case XP3_FN_PATH:
    {
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 0, f, &n)) return xp3_empty();
        return xp3_string_result(c, xp3_node_path(c, n));
    }
    case XP3_FN_LANG:
    {
        const char *lang = xp3_arg_string(c, a, 0, f);
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 1, f, &n)) xp3_raise(c, "XPTY0004", "argument 2 of fn:lang is one node");
        return xp3_seq1(c, xp3_boolean_item(xp3_lang(c, lang, n)));
    }
    case XP3_FN_GENERATE_ID:
    {
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 0, f, &n)) return xp3_string_result(c, "");
        return xp3_string_result(c, xp3_generate_id(c, n));
    }
    case XP3_FN_ID:
    case XP3_FN_IDREF:
    case XP3_FN_ELEMENT_WITH_ID:
        return xp3_eval_id(c, a, f);
    case XP3_FN_TRACE:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        const char *label = a->num_kids > 1 ? xp3_arg_string(c, a, 1, f) : "";
        Xp3StrBuf b = { NULL, 0, 0 };
        for (size_t i = 0; i < s.n; i++)
        {
            if (i) xp3_sb_str(c, &b, ", ");
            if (xp3_is_function_item(s.it[i].t)) xp3_canonical(c, &b, s.it[i]);
            else xp3_sb_str(c, &b, s.it[i].t == XP3_NODE ? xp3_node_path(c, s.it[i].v.n) : xp3_to_string(c, s.it[i]));
        }
        fprintf(stderr, "trace: %s%s(%s)\n", label, label[0] ? " " : "", xp3_sb_get(&b));
        return s;
    }
    }
    return xp3_empty();
}

// Dates, times and durations ///////////////////////////////////////////////////////////

/** Zero or one atomic value of the type t (or a type derived from it), untyped is cast to t. */
static bool xp3_arg_typed_opt(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f, int t, Xp3Item *out)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[i], f));
    if (s.n == 0) return false;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is a sequence of %zu items, expected at most one", i + 1, xp3_fn_prefix(a), a->local, s.n);
    Xp3Item it = s.it[0];
    if (it.t == XP3_UNTYPED) it = xp3_cast_or_raise(c, it, t);
    if (!xp3_derives_from(it.t, t))
    {
        xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is %s, expected %s", i + 1, xp3_fn_prefix(a), a->local, xp3_type_name(it.t), xp3_type_name(t));
    }
    *out = it;
    return true;
}

/** Seconds and nanoseconds as an xs:decimal, both with the same sign. */
static Xp3Item xp3_seconds_decimal(int64_t seconds, int32_t nanos)
{
    Xp3Duration d;
    d.months = 0;
    d.seconds = seconds;
    d.nanos = nanos;
    return xp3_dec_item(XP3_DECIMAL, xp3_du_to_dec(d));
}

static Xp3Item xp3_timezone_duration(int tz)
{
    Xp3Duration d;
    memset(&d, 0, sizeof(d));
    d.seconds = (int64_t)tz * 60;
    return xp3_duration_item(XP3_DAYTIME_DURATION, d);
}

/** fn:adjust-dateTime-to-timezone and the date and time variants. */
static Xp3Seq xp3_eval_adjust(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, int t)
{
    Xp3Item it;
    if (!xp3_arg_typed_opt(c, a, 0, f, t, &it)) return xp3_empty();
    bool has_tz = true;
    int tz = c->implicit_tz;
    if (a->num_kids > 1)
    {
        Xp3Item d;
        has_tz = xp3_arg_typed_opt(c, a, 1, f, XP3_DAYTIME_DURATION, &d);
        if (has_tz)
        {
            if (d.v.du.nanos || d.v.du.seconds % 60 || d.v.du.seconds < -14 * 3600 || d.v.du.seconds > 14 * 3600)
            {
                xp3_raise(c, "FODT0003", "%s is not a valid timezone", xp3_to_string(c, d));
            }
            tz = (int)(d.v.du.seconds / 60);
        }
    }
    Xp3DateTime dt = it.v.dt;
    if (xp3_dt_adjust(&dt, has_tz, tz) != XP3_DT_OK) xp3_raise(c, "FODT0001", "the adjusted %s is out of the range of years", xp3_type_name(t));
    xp3_dt_normalize(&dt, (Xp3DateKind)xp3_date_kind(t));
    return xp3_seq1(c, xp3_date_item(t, dt));
}

/** fn:dateTime($date, $time). */
static Xp3Seq xp3_eval_date_time(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item d, t;
    bool has_d = xp3_arg_typed_opt(c, a, 0, f, XP3_DATE, &d);
    bool has_t = xp3_arg_typed_opt(c, a, 1, f, XP3_TIME, &t);
    if (!has_d || !has_t) return xp3_empty();
    Xp3DateTime r = d.v.dt;
    r.hour = t.v.dt.hour;
    r.minute = t.v.dt.minute;
    r.second = t.v.dt.second;
    r.nanos = t.v.dt.nanos;
    if (t.v.dt.has_tz)
    {
        if (r.has_tz && r.tz != t.v.dt.tz) xp3_raise(c, "FORG0008", "the date and the time have different timezones");
        r.has_tz = true;
        r.tz = t.v.dt.tz;
    }
    return xp3_seq1(c, xp3_date_item(XP3_DATETIME, r));
}

static Xp3Seq xp3_eval_date_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Item it;
    int op = a->op;
    switch (op)
    {
    case XP3_FN_DATETIME:
        return xp3_eval_date_time(c, a, f);
    case XP3_FN_YEARS_FROM_DURATION: case XP3_FN_MONTHS_FROM_DURATION: case XP3_FN_DAYS_FROM_DURATION:
    case XP3_FN_HOURS_FROM_DURATION: case XP3_FN_MINUTES_FROM_DURATION: case XP3_FN_SECONDS_FROM_DURATION:
    {
        if (!xp3_arg_typed_opt(c, a, 0, f, XP3_DURATION, &it)) return xp3_empty();
        Xp3Duration d = it.v.du;
        // The components keep the sign of the duration.
        switch (op)
        {
        case XP3_FN_YEARS_FROM_DURATION: return xp3_seq1(c, xp3_integer_item(d.months / 12));
        case XP3_FN_MONTHS_FROM_DURATION: return xp3_seq1(c, xp3_integer_item(d.months % 12));
        case XP3_FN_DAYS_FROM_DURATION: return xp3_seq1(c, xp3_integer_item(d.seconds / 86400));
        case XP3_FN_HOURS_FROM_DURATION: return xp3_seq1(c, xp3_integer_item(d.seconds / 3600 % 24));
        case XP3_FN_MINUTES_FROM_DURATION: return xp3_seq1(c, xp3_integer_item(d.seconds / 60 % 60));
        }
        return xp3_seq1(c, xp3_seconds_decimal(d.seconds % 60, d.nanos));
    }
    case XP3_FN_YEAR_FROM_DATETIME: case XP3_FN_MONTH_FROM_DATETIME: case XP3_FN_DAY_FROM_DATETIME:
    case XP3_FN_HOURS_FROM_DATETIME: case XP3_FN_MINUTES_FROM_DATETIME: case XP3_FN_SECONDS_FROM_DATETIME:
    case XP3_FN_TIMEZONE_FROM_DATETIME: case XP3_FN_YEAR_FROM_DATE: case XP3_FN_MONTH_FROM_DATE:
    case XP3_FN_DAY_FROM_DATE: case XP3_FN_TIMEZONE_FROM_DATE: case XP3_FN_HOURS_FROM_TIME:
    case XP3_FN_MINUTES_FROM_TIME: case XP3_FN_SECONDS_FROM_TIME: case XP3_FN_TIMEZONE_FROM_TIME:
    {
        int t = op <= XP3_FN_TIMEZONE_FROM_DATETIME ? XP3_DATETIME : (op <= XP3_FN_TIMEZONE_FROM_DATE ? XP3_DATE : XP3_TIME);
        if (!xp3_arg_typed_opt(c, a, 0, f, t, &it)) return xp3_empty();
        Xp3DateTime d = it.v.dt;
        switch (op)
        {
        case XP3_FN_YEAR_FROM_DATETIME: case XP3_FN_YEAR_FROM_DATE: return xp3_seq1(c, xp3_integer_item(d.year));
        case XP3_FN_MONTH_FROM_DATETIME: case XP3_FN_MONTH_FROM_DATE: return xp3_seq1(c, xp3_integer_item(d.month));
        case XP3_FN_DAY_FROM_DATETIME: case XP3_FN_DAY_FROM_DATE: return xp3_seq1(c, xp3_integer_item(d.day));
        case XP3_FN_HOURS_FROM_DATETIME: case XP3_FN_HOURS_FROM_TIME: return xp3_seq1(c, xp3_integer_item(d.hour));
        case XP3_FN_MINUTES_FROM_DATETIME: case XP3_FN_MINUTES_FROM_TIME: return xp3_seq1(c, xp3_integer_item(d.minute));
        case XP3_FN_SECONDS_FROM_DATETIME: case XP3_FN_SECONDS_FROM_TIME: return xp3_seq1(c, xp3_seconds_decimal(d.second, (int32_t)d.nanos));
        }
        if (!d.has_tz) return xp3_empty();
        return xp3_seq1(c, xp3_timezone_duration(d.tz));
    }
    case XP3_FN_ADJUST_DATETIME_TO_TIMEZONE:
        return xp3_eval_adjust(c, a, f, XP3_DATETIME);
    case XP3_FN_ADJUST_DATE_TO_TIMEZONE:
        return xp3_eval_adjust(c, a, f, XP3_DATE);
    case XP3_FN_ADJUST_TIME_TO_TIMEZONE:
        return xp3_eval_adjust(c, a, f, XP3_TIME);
    case XP3_FN_CURRENT_DATETIME:
        return xp3_seq1(c, xp3_date_item(XP3_DATETIME_STAMP, c->now));
    case XP3_FN_CURRENT_DATE: case XP3_FN_CURRENT_TIME:
    {
        Xp3DateTime d = c->now;
        xp3_dt_normalize(&d, op == XP3_FN_CURRENT_DATE ? XP3_DT_DATE : XP3_DT_TIME);
        return xp3_seq1(c, xp3_date_item(op == XP3_FN_CURRENT_DATE ? XP3_DATE : XP3_TIME, d));
    }
    case XP3_FN_IMPLICIT_TIMEZONE:
        return xp3_seq1(c, xp3_timezone_duration(c->implicit_tz));
    case XP3_FN_PARSE_IETF_DATE:
    {
        const char *s = xp3_arg_string_opt(c, a, 0, f);
        if (!s) return xp3_empty();
        Xp3DateTime d;
        if (xp3_dt_parse_ietf(s, &d) != XP3_DT_OK) xp3_raise(c, "FORG0010", "\"%.100s\" is not a valid IETF date", s);
        return xp3_seq1(c, xp3_date_item(XP3_DATETIME, d));
    }
    }
    return xp3_empty();
}

// Function items ////////////////////////////////////////////////////////////////////////

static size_t xp3_function_arity(Xp3Item fi)
{
    return fi.t == XP3_FUNCTION ? fi.v.fn->arity : 1;
}

static Xp3Fn *xp3_new_fn(Xp3Ctx *c)
{
    Xp3Fn *fn = (Xp3Fn*)xp3_alloc(c, sizeof(Xp3Fn));
    fn->level = c->arena->level;
    fn->st = c->st;
    fn->host = c->host;
    return fn;
}

static Xp3Item xp3_function_item(Xp3Fn *fn)
{
    Xp3Item it;
    it.t = XP3_FUNCTION;
    it.v.fn = fn;
    return it;
}

static Xp3SeqType *xp3_new_seqtype(Xp3Ctx *c, int kind, int atomic, char occurrence)
{
    Xp3SeqType *st = (Xp3SeqType*)xp3_alloc(c, sizeof(Xp3SeqType));
    st->kind = kind;
    st->atomic = atomic;
    st->occurrence = occurrence;
    return st;
}

static bool xp3_occurrence_allows(char occurrence, size_t n)
{
    switch (occurrence)
    {
    case 0: return n == 1;
    case '?': return n <= 1;
    case '+': return n >= 1;
    }
    return true;
}

/** Whether every sequence that the occurrence a allows is allowed by b. */
static bool xp3_occurrence_subtype(char a, char b)
{
    if (b == '*' || a == b) return true;
    if (b == '?') return a == 0;
    if (b == '+') return a == 0;
    return false;
}

static bool xp3_seqtype_subtype(Xp3Ctx *c, Xp3SeqType *a, Xp3SeqType *b);

/** Find the first element named name in the tree below n, depth first. */
static XMQNode *xp3_find_element(XMQNode *n, const char *name)
{
    for (XMQNode *e = xp3_first_element(n); e; e = xp3_next_element(e))
    {
        if (xp3_named(e, name)) return e;
        XMQNode *found = xp3_find_element(e, name);
        if (found) return found;
    }
    return NULL;
}

/** The sequence type of the text of a signature (xml_xpath31_signatures.h), parsed with
    the grammar of the expressions the first time. */
static Xp3SeqType *xp3_signature_type(Xp3Ctx *c, const char *text)
{
    for (size_t i = 0; i < c->num_sig_types; i++) if (!strcmp(c->sig_texts[i], text)) return c->sig_types[i];
    // The result type none of fn:error is not a type of XPath 3.1 (it comes from the
    // Formal Semantics), it is item()* (NULL) as in Saxon.
    if (!strcmp(text, "none")) return NULL;
    size_t len = strlen(text) + 32;
    char *expr = (char*)xp3_alloc(c, len);
    snprintf(expr, len, "() instance of %s", text);
    XMQDoc *tree = xmq_new_doc();
    Xp3SyntaxError se;
    XMQNode *seqtype = NULL;
    if (xp3_parse_expression(tree, expr, NULL, &se))
    {
        seqtype = xp3_find_element(xml_dom_root_element(xmq_get_dom(tree)), "SequenceType");
    }
    if (!seqtype)
    {
        xmqFreeDoc(tree);
        xp3_raise(c, "XPST0003", "the signature type %s cannot be parsed", text);
    }
    // All evaluations use the type, so it does not depend on the static context of this one.
    Xp3Static plain;
    memset(&plain, 0, sizeof(plain));
    const Xp3Static *st_before = c->st;
    Xp3Arena *arena_before = c->arena;
    c->st = &plain;
    c->arena = &c->lasting;
    const char *later = NULL;
    Xp3SeqType *st = xp3_build_seqtype(c, seqtype, &later);
    c->st = st_before;
    c->arena = arena_before;
    xmqFreeDoc(tree);
    if (later) xp3_not_implemented(c, later);
    if (c->num_sig_types == c->cap_sig_types)
    {
        size_t cap = c->cap_sig_types ? 2 * c->cap_sig_types : 16;
        const char **texts = (const char**)xp3_alloc_in(c, &c->lasting, cap * sizeof(const char*));
        Xp3SeqType **types = (Xp3SeqType**)xp3_alloc_in(c, &c->lasting, cap * sizeof(Xp3SeqType*));
        if (c->num_sig_types)
        {
            memcpy(texts, c->sig_texts, c->num_sig_types * sizeof(const char*));
            memcpy(types, c->sig_types, c->num_sig_types * sizeof(Xp3SeqType*));
        }
        c->sig_texts = texts;
        c->sig_types = types;
        c->cap_sig_types = cap;
    }
    c->sig_texts[c->num_sig_types] = text;
    c->sig_types[c->num_sig_types++] = st;
    return st;
}

static Xp3SeqType *xp3_host_param_type(const Xp3HostFunction *hf, size_t i)
{
    return hf->param_types && hf->param_types[i] ? hf->param_types[i]->type : NULL;
}

/** The signature of a function item as parameter types and the result type, NULL for
    item()*. Built-in functions have the signatures of F&O 3.1 (xml_xpath31_signatures.h). */
static void xp3_signature(Xp3Ctx *c, Xp3Item fi, Xp3SeqType ***params, Xp3SeqType **ret)
{
    Xp3Fn *fn = fi.v.fn;
    switch (fn->kind)
    {
    case XP3_FI_INLINE:
        *params = fn->def->param_types;
        *ret = fn->def->seqtype;
        return;
    case XP3_FI_BUILTIN:
    {
        const Xp3Signature *sig = fn->prefix && fn->local ? xp3_signature_lookup(fn->prefix, fn->local, fn->arity) : NULL;
        if (!sig) break;
        *params = (Xp3SeqType**)xp3_alloc(c, (fn->arity ? fn->arity : 1) * sizeof(Xp3SeqType*));
        for (size_t i = 0; i < fn->arity; i++)
        {
            // A variadic function (fn:concat) repeats its last parameter.
            (*params)[i] = xp3_signature_type(c, sig->params[i < sig->arity ? i : sig->arity - 1]);
        }
        *ret = xp3_signature_type(c, sig->ret);
        return;
    }
    case XP3_FI_HOST:
    {
        const Xp3HostFunction *hf = fn->def->host;
        *params = (Xp3SeqType**)xp3_alloc(c, (fn->arity ? fn->arity : 1) * sizeof(Xp3SeqType*));
        for (size_t i = 0; i < fn->arity; i++) (*params)[i] = xp3_host_param_type(hf, i);
        *ret = hf->result_type ? hf->result_type->type : NULL;
        return;
    }
    case XP3_FI_CONSTRUCTOR:
        *params = (Xp3SeqType**)xp3_alloc(c, sizeof(Xp3SeqType*));
        (*params)[0] = xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_ANY_ATOMIC, '?');
        // xs:NMTOKENS#1 and the other list constructors return a sequence of the item type.
        *ret = xp3_new_seqtype(c, XP3_ST_ATOMIC, fn->def->type, fn->def->list ? '*' : '?');
        return;
    case XP3_FI_PARTIAL:
    {
        Xp3SeqType **base_params, *base_ret;
        xp3_signature(c, fn->base, &base_params, &base_ret);
        *params = (Xp3SeqType**)xp3_alloc(c, (fn->arity ? fn->arity : 1) * sizeof(Xp3SeqType*));
        size_t j = 0;
        for (size_t i = 0; i < fn->num_args; i++) if (!fn->bound[i]) (*params)[j++] = base_params[i];
        *ret = base_ret;
        return;
    }
    case XP3_FI_RANDOM:
        // next is function() as map(xs:string, item()), permute function(item()*) as item()*.
        *params = (Xp3SeqType**)xp3_alloc(c, sizeof(Xp3SeqType*));
        (*params)[0] = NULL;
        *ret = NULL;
        if (!fn->arity)
        {
            *ret = xp3_new_seqtype(c, XP3_ST_MAP, XP3_STRING, 0);
            (*ret)->ret = xp3_new_seqtype(c, XP3_ST_ITEM, 0, 0);
        }
        return;
    }
    char what[200];
    snprintf(what, sizeof(what), "the signature of %s:%s#%zu", fn->prefix ? fn->prefix : "fn", fn->local, fn->arity);
    xp3_not_implemented(c, xp3_strdup(c, what));
}

static bool xp3_item_matches(Xp3Ctx *c, Xp3SeqType *st, Xp3Item it);
static bool xp3_seq_matches(Xp3Ctx *c, Xp3SeqType *st, Xp3Seq s);

static bool xp3_map_node_matches(Xp3Ctx *c, int key, Xp3SeqType *value, const Xp3MapNode *node)
{
    for (uint32_t i = 0; i < node->num; i++)
    {
        const Xp3MapSlot *s = &node->slots[i];
        if (s->node ? !xp3_map_node_matches(c, key, value, s->node)
                    : !xp3_derives_from(s->entry->key.t, key) || !xp3_seq_matches(c, value, s->entry->value)) return false;
    }
    return true;
}

/** Whether the keys of the map have the atomic type and the values the sequence type. A map
    that grows by one entry at a time is often tested for each of them, so this only looks at
    the entries when what the map knows about them does not answer it. */
static bool xp3_map_matches(Xp3Ctx *c, int key, Xp3SeqType *value, const Xp3Map *m)
{
    if (!m->n) return true;
    bool keys = m->key_type != XP3_MIXED && xp3_derives_from(m->key_type, key);
    bool items = value->kind == XP3_ST_ITEM || !m->max_items;
    int t = m->value_type;
    if (!items && t != XP3_MIXED)
    {
        items = (value->kind == XP3_ST_ATOMIC && xp3_is_atomic(t) && xp3_derives_from(t, value->atomic)) ||
                (value->kind == XP3_ST_NODE && t == XP3_NODE && value->test->test == XP3_TEST_NODE) ||
                (value->kind == XP3_ST_MAP && t == XP3_MAP && value->any) ||
                (value->kind == XP3_ST_ARRAY && t == XP3_ARRAY && value->any);
    }
    if (keys && items && xp3_occurrence_allows(value->occurrence, m->min_items) &&
        xp3_occurrence_allows(value->occurrence, m->max_items)) return true;
    return xp3_map_node_matches(c, key, value, m->root);
}

/** Whether the item matches a typed function test. A map is a function of one atomic
    value that gives the value of the key or the empty sequence, an array one of an
    integer that gives a member. */
static bool xp3_function_matches(Xp3Ctx *c, Xp3SeqType *st, Xp3Item it)
{
    if (xp3_function_arity(it) != st->num_params) return false;
    if (it.t == XP3_MAP || it.t == XP3_ARRAY)
    {
        bool map = it.t == XP3_MAP;
        Xp3SeqType *key = xp3_new_seqtype(c, XP3_ST_ATOMIC, map ? XP3_ANY_ATOMIC : XP3_INTEGER, 0);
        if (!xp3_seqtype_subtype(c, st->params[0], key)) return false;
        if (map && !xp3_occurrence_allows(st->ret->occurrence, 0) && st->ret->kind != XP3_ST_EMPTY) return false;
        if (map) return xp3_map_matches(c, XP3_ANY_ATOMIC, st->ret, it.v.map);
        for (size_t i = 0; i < it.v.arr->n; i++) if (!xp3_seq_matches(c, st->ret, it.v.arr->m[i])) return false;
        return true;
    }
    Xp3SeqType **params, *ret;
    xp3_signature(c, it, &params, &ret);
    for (size_t i = 0; i < st->num_params; i++)
    {
        // A parameter of the function must accept every value of the parameter of the test.
        if (params[i] && !xp3_seqtype_subtype(c, st->params[i], params[i])) return false;
    }
    if (!ret) return st->ret->kind == XP3_ST_ITEM && st->ret->occurrence == '*';
    return xp3_seqtype_subtype(c, ret, st->ret);
}

static bool xp3_item_matches(Xp3Ctx *c, Xp3SeqType *st, Xp3Item it)
{
    switch (st->kind)
    {
    case XP3_ST_ITEM: return true;
    case XP3_ST_ATOMIC: return xp3_is_atomic(it.t) && xp3_derives_from(it.t, st->atomic);
    case XP3_ST_NODE: return it.t == XP3_NODE && xp3_test_matches(st->test, it.v.n);
    case XP3_ST_FUNCTION:
        if (!xp3_is_function_item(it.t)) return false;
        return st->any || xp3_function_matches(c, st, it);
    case XP3_ST_MAP:
        return it.t == XP3_MAP && (st->any || xp3_map_matches(c, st->atomic, st->ret, it.v.map));
    case XP3_ST_ARRAY:
        if (it.t != XP3_ARRAY) return false;
        if (st->any) return true;
        for (size_t i = 0; i < it.v.arr->n; i++) if (!xp3_seq_matches(c, st->ret, it.v.arr->m[i])) return false;
        return true;
    }
    return false;
}

XP3_OUTLINE static bool xp3_seq_matches(Xp3Ctx *c, Xp3SeqType *st, Xp3Seq s)
{
    if (st->kind == XP3_ST_EMPTY) return s.n == 0;
    if (!xp3_occurrence_allows(st->occurrence, s.n)) return false;
    for (size_t i = 0; i < s.n; i++) if (!xp3_item_matches(c, st, s.it[i])) return false;
    return true;
}

/** Whether the item type of a is the same as or derived from the one of b. */
static bool xp3_itemtype_subtype(Xp3Ctx *c, Xp3SeqType *a, Xp3SeqType *b)
{
    switch (b->kind)
    {
    case XP3_ST_ITEM: return true;
    case XP3_ST_ATOMIC:
        return a->kind == XP3_ST_ATOMIC && (a->atomic == b->atomic || b->atomic == XP3_ANY_ATOMIC ||
                                            (a->atomic < XP3_ANY_ATOMIC && xp3_derives_from(a->atomic, b->atomic)));
    case XP3_ST_NODE:
        if (a->kind != XP3_ST_NODE) return false;
        if (b->test->test == XP3_TEST_NODE) return true;
        if (a->test->test != b->test->test || (b->test->has_type_name && !a->test->has_type_name)) return false;
        if (b->test->wildcard_local && b->test->wildcard_uri) return true;
        return a->test->wildcard_local == b->test->wildcard_local && xp3_same_uri(a->test->local, b->test->local) && xp3_same_uri(a->test->uri, b->test->uri);
    case XP3_ST_FUNCTION:
        if (a->kind != XP3_ST_FUNCTION && a->kind != XP3_ST_MAP && a->kind != XP3_ST_ARRAY) return false;
        if (b->any) return true;
        if (b->num_params != 1 && a->kind != XP3_ST_FUNCTION) return false;
        if (a->kind == XP3_ST_FUNCTION)
        {
            if (a->any || a->num_params != b->num_params) return false;
            for (size_t i = 0; i < b->num_params; i++) if (!xp3_seqtype_subtype(c, b->params[i], a->params[i])) return false;
            return xp3_seqtype_subtype(c, a->ret, b->ret);
        }
        {
            // map(K, V) is a function(xs:anyAtomicType) as V?, array(T) a function(xs:integer) as T.
            bool map = a->kind == XP3_ST_MAP;
            Xp3SeqType *key = xp3_new_seqtype(c, XP3_ST_ATOMIC, map ? XP3_ANY_ATOMIC : XP3_INTEGER, 0);
            if (!xp3_seqtype_subtype(c, b->params[0], key)) return false;
            Xp3SeqType *val = a->any ? xp3_new_seqtype(c, XP3_ST_ITEM, 0, '*') : a->ret;
            if (map && !a->any)
            {
                Xp3SeqType *opt = (Xp3SeqType*)xp3_alloc(c, sizeof(Xp3SeqType));
                *opt = *val;
                if (opt->occurrence == 0) opt->occurrence = '?';
                else if (opt->occurrence == '+') opt->occurrence = '*';
                val = opt;
            }
            return xp3_seqtype_subtype(c, val, b->ret);
        }
    case XP3_ST_MAP:
        if (a->kind != XP3_ST_MAP) return false;
        if (b->any) return true;
        return !a->any && (a->atomic == b->atomic || xp3_derives_from(a->atomic, b->atomic)) && xp3_seqtype_subtype(c, a->ret, b->ret);
    case XP3_ST_ARRAY:
        if (a->kind != XP3_ST_ARRAY) return false;
        if (b->any) return true;
        return !a->any && xp3_seqtype_subtype(c, a->ret, b->ret);
    }
    return false;
}

static bool xp3_seqtype_subtype(Xp3Ctx *c, Xp3SeqType *a, Xp3SeqType *b)
{
    if (!b) return true;
    if (!a) return b->kind == XP3_ST_ITEM && b->occurrence == '*';
    if (a->kind == XP3_ST_EMPTY) return b->kind == XP3_ST_EMPTY || b->occurrence == '?' || b->occurrence == '*';
    if (b->kind == XP3_ST_EMPTY) return false;
    return xp3_occurrence_subtype(a->occurrence, b->occurrence) && xp3_itemtype_subtype(c, a, b);
}

/** The function conversion rules (XPath 3.1 3.1.5.2): atomization, untyped values cast to
    the expected atomic type, numeric and URI promotion; a function only needs the arity of
    a typed function test. XPTY0004 when the value does not match. */
XP3_OUTLINE static Xp3Seq xp3_coerce(Xp3Ctx *c, Xp3Seq s, Xp3SeqType *st, const char *what)
{
    if (!st) return s;
    if (st->kind == XP3_ST_ATOMIC)
    {
        s = xp3_atomize(c, s);
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < s.n; i++)
        {
            Xp3Item it = s.it[i];
            int t = st->atomic;
            if (it.t == XP3_UNTYPED && t != XP3_ANY_ATOMIC && t != XP3_UNTYPED)
            {
                it = xp3_cast_or_raise(c, it, t == XP3_NUMERIC ? XP3_DOUBLE : t);
            }
            else if (xp3_is_numeric(it.t) && !xp3_derives_from(it.t, t) &&
                     (t == XP3_DOUBLE || (t == XP3_FLOAT && xp3_is_decimal(it.t))))
            {
                it = xp3_double_item(t, xp3_numeric_value(it));
            }
            else if (it.t == XP3_ANYURI && t == XP3_STRING) it.t = XP3_STRING;
            xp3_seq_push(c, &r, it);
        }
        s = r;
    }
    bool ok = st->kind == XP3_ST_EMPTY ? s.n == 0 : xp3_occurrence_allows(st->occurrence, s.n);
    for (size_t i = 0; ok && i < s.n; i++)
    {
        if (st->kind == XP3_ST_FUNCTION && !st->any)
        {
            ok = xp3_is_function_item(s.it[i].t) && xp3_function_arity(s.it[i]) == st->num_params;
        }
        else ok = xp3_item_matches(c, st, s.it[i]);
    }
    if (!ok)
    {
        if (s.n == 1) xp3_raise(c, "XPTY0004", "the %s is %s, which does not match the declared type", what, xp3_type_name(s.it[0].t));
        xp3_raise(c, "XPTY0004", "the %s is a sequence of %zu items, which does not match the declared type", what, s.n);
    }
    return s;
}

static Xp3Seq xp3_call_function(Xp3Ctx *c, Xp3Item fi, Xp3Seq *args, size_t n);
static Xp3Seq xp3_random_call(Xp3Ctx *c, Xp3Fn *fn, Xp3Seq *args);

/** The single atomic key of a lookup or a map function. */
static Xp3Item xp3_single_key(Xp3Ctx *c, Xp3Seq s, const char *what)
{
    s = xp3_atomize(c, s);
    if (s.n != 1) xp3_raise(c, "XPTY0004", "the %s is a sequence of %zu items, not one atomic value", what, s.n);
    return s.it[0];
}

/** The member at the position of an array, FOAY0001 when it is out of bounds. */
static Xp3Seq xp3_array_member(Xp3Ctx *c, Xp3Array *a, Xp3Item pos)
{
    if (pos.t == XP3_UNTYPED) pos = xp3_cast_or_raise(c, pos, XP3_INTEGER);
    if (!xp3_is_integer(pos.t)) xp3_raise(c, "XPTY0004", "an array position is an xs:integer, not %s", xp3_type_name(pos.t));
    int64_t p = xp3_position(pos.v.dec);
    if (p < 1 || (uint64_t)p > a->n) xp3_raise(c, "FOAY0001", "the array of size %zu has no member %s", a->n, xp3_to_string(c, pos));
    Xp3Seq m = a->m[p - 1];
    m.cap = m.n;
    return m;
}

static Xp3Seq xp3_call_function(Xp3Ctx *c, Xp3Item fi, Xp3Seq *args, size_t n)
{
    if (!xp3_is_function_item(fi.t)) xp3_raise(c, "XPTY0004", "%s is not a function", xp3_type_name(fi.t));
    size_t arity = xp3_function_arity(fi);
    if (n != arity) xp3_raise(c, "XPTY0004", "the function takes %zu argument%s, not %zu", arity, arity == 1 ? "" : "s", n);
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the function calls nest too deeply");
    Xp3Seq r = xp3_empty();
    if (fi.t == XP3_MAP)
    {
        Xp3MapEntry *e = xp3_map_find(c, fi.v.map, xp3_single_key(c, args[0], "key"));
        if (e)
        {
            r = e->value;
            r.cap = r.n;
        }
    }
    else if (fi.t == XP3_ARRAY)
    {
        r = xp3_array_member(c, fi.v.arr, xp3_single_key(c, args[0], "position"));
    }
    else
    {
        Xp3Fn *fn = fi.v.fn;
        const Xp3Static *st_before = c->st;
        const Xp3Host *host_before = c->host;
        c->st = fn->st;
        if (fn->host) c->host = fn->host;
        c->collation = c->st->default_collation;
        switch (fn->kind)
        {
        case XP3_FI_BUILTIN:
        case XP3_FI_CONSTRUCTOR:
        case XP3_FI_HOST:
        {
            // A copy of the call with the values as arguments, in the focus of the reference.
            Xp3Ast call = *fn->def;
            call.dynamic = true;
            call.kids = (Xp3Ast**)xp3_alloc(c, (n ? n : 1) * sizeof(Xp3Ast*));
            call.cap_kids = n;
            for (size_t i = 0; i < n; i++)
            {
                call.kids[i] = xp3_new_ast(c, XA_VALUE);
                call.kids[i]->value = args[i];
            }
            Xp3Focus focus = fn->focus;
            r = xp3_eval(c, &call, &focus);
            break;
        }
        case XP3_FI_INLINE:
        {
            Xp3Ast *d = fn->def;
            Xp3Seq *frame = (Xp3Seq*)xp3_alloc(c, (d->num_slots ? d->num_slots : 1) * sizeof(Xp3Seq));
            for (size_t i = 0; i < n; i++) frame[i] = xp3_coerce(c, args[i], d->param_types[i], "argument");
            Xp3Seq *saved_vars = c->vars, *saved_closure = c->closure;
            c->vars = frame;
            c->closure = fn->closure;
            // The body has no focus.
            Xp3Focus none;
            memset(&none, 0, sizeof(none));
            r = xp3_eval(c, d->kids[0], &none);
            c->vars = saved_vars;
            c->closure = saved_closure;
            r = xp3_coerce(c, r, d->seqtype, "result of the function");
            break;
        }
        case XP3_FI_PARTIAL:
        {
            Xp3Seq *all = (Xp3Seq*)xp3_alloc(c, (fn->num_args ? fn->num_args : 1) * sizeof(Xp3Seq));
            size_t j = 0;
            for (size_t i = 0; i < fn->num_args; i++) all[i] = fn->bound[i] ? fn->args[i] : args[j++];
            r = xp3_call_function(c, fn->base, all, fn->num_args);
            break;
        }
        case XP3_FI_RANDOM:
            r = xp3_random_call(c, fn, args);
            break;
        }
        c->st = st_before;
        c->host = host_before;
        c->collation = c->st->default_collation;
    }
    c->depth--;
    return r;
}

static Xp3Seq xp3_call1(Xp3Ctx *c, Xp3Item fi, Xp3Seq a)
{
    return xp3_call_function(c, fi, &a, 1);
}

static Xp3Seq xp3_call2(Xp3Ctx *c, Xp3Item fi, Xp3Seq a, Xp3Seq b)
{
    Xp3Seq args[2] = { a, b };
    return xp3_call_function(c, fi, args, 2);
}

/** function ($p) { body }: a function item with the values of the captured variables. */
XP3_OUTLINE static Xp3Seq xp3_eval_inline(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Fn *fn = xp3_new_fn(c);
    fn->kind = XP3_FI_INLINE;
    fn->arity = a->num_params;
    fn->def = a;
    fn->closure = (Xp3Seq*)xp3_alloc(c, (a->num_captures ? a->num_captures : 1) * sizeof(Xp3Seq));
    for (size_t k = 0; k < a->num_captures; k++) fn->closure[k] = xp3_eval(c, a->captures[k], f);
    return xp3_seq1(c, xp3_function_item(fn));
}

/** A function item of a built-in or constructor function, def is the call or cast. */
XP3_OUTLINE static Xp3Item xp3_builtin_item(Xp3Ctx *c, Xp3Ast *def, size_t arity, const char *uri, const char *prefix, const char *local, Xp3Focus *f)
{
    Xp3Fn *fn = xp3_new_fn(c);
    fn->kind = def->kind == XA_CAST ? XP3_FI_CONSTRUCTOR : def->kind == XA_HOST_CALL ? XP3_FI_HOST : XP3_FI_BUILTIN;
    fn->arity = arity;
    fn->def = def;
    fn->uri = uri;
    fn->prefix = prefix;
    fn->local = local;
    // A context dependent function, eg fn:position#0, uses the focus of the reference.
    fn->focus = *f;
    return xp3_function_item(fn);
}

XP3_OUTLINE static Xp3Seq xp3_eval_dynamic_call(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq fs = xp3_eval(c, a->kids[0], f);
    if (fs.n != 1 || !xp3_is_function_item(fs.it[0].t))
    {
        xp3_raise(c, "XPTY0004", "a dynamic call needs one function item, not %s", fs.n == 1 ? xp3_type_name(fs.it[0].t) : "a sequence");
    }
    Xp3Item fi = fs.it[0];
    size_t n = a->num_kids - 1;
    Xp3Seq *args = (Xp3Seq*)xp3_alloc(c, (n ? n : 1) * sizeof(Xp3Seq));
    bool *bound = (bool*)xp3_alloc(c, (n ? n : 1) * sizeof(bool));
    size_t holes = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (a->kids[i + 1]->kind == XA_PLACEHOLDER) holes++;
        else
        {
            args[i] = xp3_eval(c, a->kids[i + 1], f);
            bound[i] = true;
        }
    }
    if (!holes) return xp3_call_function(c, fi, args, n);
    // A partial application: a function of the arguments that are placeholders.
    if (xp3_function_arity(fi) != n) xp3_raise(c, "XPTY0004", "the function takes %zu arguments, not %zu", xp3_function_arity(fi), n);
    Xp3Fn *fn = xp3_new_fn(c);
    fn->kind = XP3_FI_PARTIAL;
    fn->arity = holes;
    fn->base = fi;
    fn->args = args;
    fn->bound = bound;
    fn->num_args = n;
    return xp3_seq1(c, xp3_function_item(fn));
}

/** E?K and ?K: the values of keys in maps, members of arrays. */
XP3_OUTLINE static Xp3Seq xp3_eval_lookup(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq base = a->kids[0] ? xp3_eval(c, a->kids[0], f) : xp3_seq1(c, xp3_context_item(c, f));
    Xp3Seq keys = xp3_empty();
    if (!a->wildcard_local) keys = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
    Xp3Seq r = xp3_empty();
    for (size_t i = 0; i < base.n; i++)
    {
        Xp3Item it = base.it[i];
        if (it.t == XP3_MAP)
        {
            Xp3Map *m = it.v.map;
            if (a->wildcard_local)
            {
                Xp3MapEntry **es = xp3_map_entries(c, m);
                for (size_t e = 0; e < m->n; e++) xp3_append(c, &r, &es[e]->value);
                continue;
            }
            for (size_t k = 0; k < keys.n; k++)
            {
                Xp3MapEntry *e = xp3_map_find(c, m, keys.it[k]);
                if (e) xp3_append(c, &r, &e->value);
            }
        }
        else if (it.t == XP3_ARRAY)
        {
            Xp3Array *arr = it.v.arr;
            if (a->wildcard_local)
            {
                for (size_t m = 0; m < arr->n; m++) xp3_append(c, &r, &arr->m[m]);
                continue;
            }
            for (size_t k = 0; k < keys.n; k++)
            {
                if (!xp3_is_integer(keys.it[k].t)) xp3_raise(c, "XPTY0004", "an array is looked up with an xs:integer, not %s", xp3_type_name(keys.it[k].t));
                Xp3Seq m = xp3_array_member(c, arr, keys.it[k]);
                xp3_append(c, &r, &m);
            }
        }
        else xp3_raise(c, "XPTY0004", "the lookup operator ? needs a map or an array, not %s", xp3_type_name(it.t));
    }
    return r;
}

XP3_OUTLINE static Xp3Seq xp3_eval_map_constructor(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Map *m = xp3_map_new(c);
    for (size_t i = 0; i + 1 < a->num_kids; i += 2)
    {
        Xp3Item key = xp3_single_key(c, xp3_eval(c, a->kids[i], f), "key of a map constructor");
        if (xp3_map_find(c, m, key)) xp3_raise(c, "XQDY0137", "the key %s occurs twice in the map constructor", xp3_to_string(c, key));
        xp3_map_set(c, m, key, xp3_eval(c, a->kids[i + 1], f));
    }
    return xp3_seq1(c, xp3_map_item(m));
}

XP3_OUTLINE static Xp3Seq xp3_eval_array_constructor(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->kind == XA_SQUARE_ARRAY)
    {
        Xp3Array *arr = xp3_array_new(c, a->num_kids);
        for (size_t i = 0; i < a->num_kids; i++) arr->m[i] = xp3_eval(c, a->kids[i], f);
        return xp3_seq1(c, xp3_array_item(arr));
    }
    Xp3Seq s = xp3_eval(c, a->kids[0], f);
    Xp3Array *arr = xp3_array_new(c, s.n);
    for (size_t i = 0; i < s.n; i++) arr->m[i] = xp3_seq1(c, s.it[i]);
    return xp3_seq1(c, xp3_array_item(arr));
}

// Higher order functions, maps and arrays ///////////////////////////////////////////////

/** A single function item of the arity (SIZE_MAX for any). */
static Xp3Item xp3_arg_function(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f, size_t arity)
{
    Xp3Seq s = xp3_eval(c, a->kids[i], f);
    if (s.n != 1 || !xp3_is_function_item(s.it[0].t))
    {
        xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is not a function item", i + 1, xp3_fn_prefix(a), a->local);
    }
    if (arity != SIZE_MAX && xp3_function_arity(s.it[0]) != arity)
    {
        xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is a function of %zu arguments, not %zu", i + 1, xp3_fn_prefix(a), a->local, xp3_function_arity(s.it[0]), arity);
    }
    return s.it[0];
}

static Xp3Map *xp3_arg_map(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    Xp3Seq s = xp3_eval(c, a->kids[i], f);
    if (s.n != 1 || s.it[0].t != XP3_MAP) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is not a map", i + 1, xp3_fn_prefix(a), a->local);
    return s.it[0].v.map;
}

static Xp3Array *xp3_arg_array(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f)
{
    Xp3Seq s = xp3_eval(c, a->kids[i], f);
    if (s.n != 1 || s.it[0].t != XP3_ARRAY) xp3_raise(c, "XPTY0004", "argument %zu of %s:%s is not an array", i + 1, xp3_fn_prefix(a), a->local);
    return s.it[0].v.arr;
}

/** The result of a predicate function of filter: a single xs:boolean. */
static bool xp3_predicate_result(Xp3Ctx *c, Xp3Seq r)
{
    Xp3SeqType *t = xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_BOOLEAN, 0);
    return xp3_coerce(c, r, t, "result of the predicate").it[0].v.b;
}

/** Compare two sort keys as fn:sort does: item by item, NaN before other values, a shorter
    sequence before a longer one that starts with it. */
static int xp3_sort_compare(Xp3Ctx *c, Xp3Seq x, Xp3Seq y)
{
    size_t n = x.n < y.n ? x.n : y.n;
    for (size_t i = 0; i < n; i++)
    {
        Xp3Item a = x.it[i], b = y.it[i];
        if (a.t == XP3_UNTYPED) a.t = XP3_STRING;
        if (b.t == XP3_UNTYPED) b.t = XP3_STRING;
        bool nan_a = xp3_is_numeric(a.t) && !xp3_is_decimal(a.t) && isnan(a.v.d);
        bool nan_b = xp3_is_numeric(b.t) && !xp3_is_decimal(b.t) && isnan(b.v.d);
        if (nan_a || nan_b)
        {
            if (nan_a && nan_b) continue;
            if (!xp3_is_numeric(a.t) || !xp3_is_numeric(b.t)) xp3_raise(c, "XPTY0004", "%s and %s cannot be compared", xp3_type_name(a.t), xp3_type_name(b.t));
            return nan_a ? -1 : 1;
        }
        int r = xp3_compare_atomic(c, a, b, XP3_OP_LT);
        if (r) return r;
    }
    return x.n < y.n ? -1 : (x.n > y.n ? 1 : 0);
}

/** A stable merge sort of the items by their keys. */
static void xp3_sort_by_keys(Xp3Ctx *c, size_t *order, Xp3Seq *keys, size_t n)
{
    size_t *tmp = (size_t*)xp3_alloc(c, (n ? n : 1) * sizeof(size_t));
    for (size_t width = 1; width < n; width *= 2)
    {
        for (size_t lo = 0; lo < n; lo += 2 * width)
        {
            size_t mid = lo + width < n ? lo + width : n;
            size_t hi = lo + 2 * width < n ? lo + 2 * width : n;
            size_t i = lo, j = mid, k = lo;
            while (i < mid && j < hi)
            {
                tmp[k++] = xp3_sort_compare(c, keys[order[j]], keys[order[i]]) < 0 ? order[j++] : order[i++];
            }
            while (i < mid) tmp[k++] = order[i++];
            while (j < hi) tmp[k++] = order[j++];
        }
        memcpy(order, tmp, n * sizeof(size_t));
    }
}

/** fn:sort and array:sort: the order of the n values by their keys. */
static size_t *xp3_sort_order(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, Xp3Seq *values, size_t n)
{
    // The collation is xs:string?, the empty sequence is the default collation.
    const Xp3Collation *coll = c->st->default_collation;
    if (a->num_kids > 1 && xp3_eval(c, a->kids[1], f).n) coll = xp3_arg_collation(c, a, 1, f);
    bool has_key = a->num_kids > 2;
    Xp3Item key = has_key ? xp3_arg_function(c, a, 2, f, 1) : xp3_boolean_item(false);
    Xp3Seq *keys = (Xp3Seq*)xp3_alloc(c, (n ? n : 1) * sizeof(Xp3Seq));
    size_t *order = (size_t*)xp3_alloc(c, (n ? n : 1) * sizeof(size_t));
    for (size_t i = 0; i < n; i++)
    {
        keys[i] = xp3_atomize(c, has_key ? xp3_call1(c, key, values[i]) : values[i]);
        order[i] = i;
    }
    c->collation = coll;
    xp3_sort_by_keys(c, order, keys, n);
    c->collation = c->st->default_collation;
    return order;
}

/** The value of the duplicates option of map:merge. */
static int xp3_merge_duplicates(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->num_kids < 2) return 0;
    Xp3Map *opts = xp3_arg_map(c, a, 1, f);
    Xp3MapEntry *e = xp3_map_find(c, opts, xp3_string_item(XP3_STRING, "duplicates"));
    if (!e) return 0;
    Xp3Seq v = xp3_atomize(c, e->value);
    static const char *names[] = { "use-first", "use-last", "use-any", "combine", "reject" };
    if (v.n == 1 && xp3_is_stringlike(v.it[0].t))
    {
        for (int i = 0; i < 5; i++) if (!strcmp(v.it[0].v.s, names[i])) return i;
    }
    xp3_raise(c, "FOJS0005", "the duplicates option of map:merge is not one of use-first, use-last, use-any, combine or reject");
    return 0;
}

/** One map with the entries of all the maps, dup is the option duplicates. */
static Xp3Map *xp3_merge_maps(Xp3Ctx *c, Xp3Seq maps, int dup)
{
    if (!maps.n) return xp3_map_new(c);
    // The others are added to the first one.
    Xp3Map *r = xp3_map_share(c, maps.it[0].v.map);
    for (size_t i = 1; i < maps.n; i++)
    {
        Xp3Map *m = maps.it[i].v.map;
        Xp3MapEntry **es = xp3_map_entries(c, m);
        for (size_t j = 0; j < m->n; j++)
        {
            Xp3MapEntry *e = xp3_map_find(c, r, es[j]->key);
            // With use-last the last key replaces the first, its type may differ, eg 3 and 3.0e0.
            if (!e || dup == 1) xp3_map_set(c, r, es[j]->key, es[j]->value);
            else if (dup == 4) xp3_raise(c, "FOJS0003", "the key %s occurs twice in map:merge", xp3_to_string(c, es[j]->key));
            else if (dup == 3)
            {
                Xp3Seq v = e->value;
                v.cap = v.n;
                xp3_append(c, &v, &es[j]->value);
                xp3_map_set(c, r, e->key, v);
            }
        }
    }
    return r;
}

/** map:find: the values of the key in all maps within the items, also in arrays. */
static void xp3_map_find_all(Xp3Ctx *c, Xp3Seq s, Xp3Item key, Xp3Array *out, size_t *cap)
{
    for (size_t i = 0; i < s.n; i++)
    {
        Xp3Item it = s.it[i];
        if (it.t == XP3_MAP)
        {
            Xp3MapEntry *e = xp3_map_find(c, it.v.map, key);
            if (e)
            {
                if (out->n == *cap)
                {
                    *cap *= 2;
                    Xp3Seq *m = (Xp3Seq*)xp3_alloc(c, *cap * sizeof(Xp3Seq));
                    memcpy(m, out->m, out->n * sizeof(Xp3Seq));
                    out->m = m;
                }
                out->m[out->n++] = e->value;
            }
            Xp3MapEntry **es = xp3_map_entries(c, it.v.map);
            for (size_t j = 0; j < it.v.map->n; j++) xp3_map_find_all(c, es[j]->value, key, out, cap);
        }
        else if (it.t == XP3_ARRAY)
        {
            for (size_t j = 0; j < it.v.arr->n; j++) xp3_map_find_all(c, it.v.arr->m[j], key, out, cap);
        }
    }
}

static void xp3_flatten(Xp3Ctx *c, Xp3Seq s, Xp3Seq *out)
{
    for (size_t i = 0; i < s.n; i++)
    {
        if (s.it[i].t == XP3_ARRAY)
        {
            for (size_t j = 0; j < s.it[i].v.arr->n; j++) xp3_flatten(c, s.it[i].v.arr->m[j], out);
        }
        else xp3_seq_push(c, out, s.it[i]);
    }
}

/** A position argument of an array function, FOAY0001 unless 1 <= p <= max. */
static size_t xp3_arg_array_position(Xp3Ctx *c, Xp3Ast *a, size_t i, Xp3Focus *f, size_t max)
{
    Xp3Dec d = xp3_arg_integer(c, a, i, f);
    int64_t p = xp3_position(d);
    if (p < 1 || (uint64_t)p > max) xp3_raise(c, "FOAY0001", "the position %s is out of the bounds 1 to %zu", xp3_decimal_to_string(c, d), max);
    return (size_t)p;
}

static Xp3Seq xp3_eval_array_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->op == XP3_FN_ARRAY_JOIN)
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        size_t n = 0;
        for (size_t i = 0; i < s.n; i++)
        {
            if (s.it[i].t != XP3_ARRAY) xp3_raise(c, "XPTY0004", "array:join takes arrays, not %s", xp3_type_name(s.it[i].t));
            n += s.it[i].v.arr->n;
        }
        Xp3Array *r = xp3_array_new(c, n);
        n = 0;
        for (size_t i = 0; i < s.n; i++) for (size_t j = 0; j < s.it[i].v.arr->n; j++) r->m[n++] = s.it[i].v.arr->m[j];
        return xp3_seq1(c, xp3_array_item(r));
    }
    if (a->op == XP3_FN_ARRAY_FLATTEN)
    {
        Xp3Seq r = xp3_empty();
        xp3_flatten(c, xp3_eval(c, a->kids[0], f), &r);
        return r;
    }
    Xp3Array *arr = xp3_arg_array(c, a, 0, f);
    switch (a->op)
    {
    case XP3_FN_ARRAY_SIZE:
        return xp3_seq1(c, xp3_integer_item((int64_t)arr->n));
    case XP3_FN_ARRAY_GET:
    {
        Xp3Seq m = arr->m[xp3_arg_array_position(c, a, 1, f, arr->n) - 1];
        m.cap = m.n;
        return m;
    }
    case XP3_FN_ARRAY_PUT:
    {
        size_t p = xp3_arg_array_position(c, a, 1, f, arr->n);
        Xp3Array *r = xp3_array_new(c, arr->n);
        memcpy(r->m, arr->m, arr->n * sizeof(Xp3Seq));
        r->m[p - 1] = xp3_eval(c, a->kids[2], f);
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_APPEND:
    case XP3_FN_ARRAY_INSERT_BEFORE:
    {
        size_t p = a->op == XP3_FN_ARRAY_APPEND ? arr->n + 1 : xp3_arg_array_position(c, a, 1, f, arr->n + 1);
        Xp3Seq member = xp3_eval(c, a->kids[a->op == XP3_FN_ARRAY_APPEND ? 1 : 2], f);
        Xp3Array *r = xp3_array_new(c, arr->n + 1);
        memcpy(r->m, arr->m, (p - 1) * sizeof(Xp3Seq));
        r->m[p - 1] = member;
        memcpy(r->m + p, arr->m + p - 1, (arr->n - p + 1) * sizeof(Xp3Seq));
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_SUBARRAY:
    {
        int64_t start = xp3_position(xp3_arg_integer(c, a, 1, f));
        if (start < 1 || (uint64_t)start > arr->n + 1) xp3_raise(c, "FOAY0001", "the start %lld of array:subarray is out of the bounds 1 to %zu", (long long)start, arr->n + 1);
        int64_t len = (int64_t)arr->n - start + 1;
        if (a->num_kids > 2)
        {
            len = xp3_position(xp3_arg_integer(c, a, 2, f));
            if (len < 0) xp3_raise(c, "FOAY0002", "the length of array:subarray is negative%s", "");
            if ((uint64_t)len > arr->n - (uint64_t)start + 1) xp3_raise(c, "FOAY0001", "array:subarray ends beyond the size %zu", arr->n);
        }
        Xp3Array *r = xp3_array_new(c, (size_t)len);
        memcpy(r->m, arr->m + start - 1, (size_t)len * sizeof(Xp3Seq));
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_REMOVE:
    {
        Xp3Seq ps = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
        bool *drop = (bool*)xp3_alloc(c, (arr->n ? arr->n : 1) * sizeof(bool));
        for (size_t i = 0; i < ps.n; i++)
        {
            Xp3Item p = ps.it[i];
            if (p.t == XP3_UNTYPED) p = xp3_cast_or_raise(c, p, XP3_INTEGER);
            if (!xp3_is_integer(p.t)) xp3_raise(c, "XPTY0004", "the positions of array:remove are xs:integer, not %s", xp3_type_name(p.t));
            int64_t v = xp3_position(p.v.dec);
            if (v < 1 || (uint64_t)v > arr->n) xp3_raise(c, "FOAY0001", "the position %s is out of the bounds 1 to %zu", xp3_to_string(c, p), arr->n);
            drop[v - 1] = true;
        }
        Xp3Array *r = xp3_array_new(c, arr->n);
        r->n = 0;
        for (size_t i = 0; i < arr->n; i++) if (!drop[i]) r->m[r->n++] = arr->m[i];
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_HEAD:
    case XP3_FN_ARRAY_TAIL:
    {
        if (!arr->n) xp3_raise(c, "FOAY0001", "array:%s of an empty array", a->local);
        if (a->op == XP3_FN_ARRAY_HEAD)
        {
            Xp3Seq m = arr->m[0];
            m.cap = m.n;
            return m;
        }
        Xp3Array *r = xp3_array_new(c, arr->n - 1);
        memcpy(r->m, arr->m + 1, (arr->n - 1) * sizeof(Xp3Seq));
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_REVERSE:
    {
        Xp3Array *r = xp3_array_new(c, arr->n);
        for (size_t i = 0; i < arr->n; i++) r->m[i] = arr->m[arr->n - 1 - i];
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_FOR_EACH:
    case XP3_FN_ARRAY_FILTER:
    {
        Xp3Item fn = xp3_arg_function(c, a, 1, f, 1);
        Xp3Array *r = xp3_array_new(c, arr->n);
        r->n = 0;
        for (size_t i = 0; i < arr->n; i++)
        {
            Xp3Seq v = xp3_call1(c, fn, arr->m[i]);
            if (a->op == XP3_FN_ARRAY_FOR_EACH) r->m[r->n++] = v;
            else if (xp3_predicate_result(c, v)) r->m[r->n++] = arr->m[i];
        }
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_FOLD_LEFT:
    case XP3_FN_ARRAY_FOLD_RIGHT:
    {
        Xp3Seq acc = xp3_eval(c, a->kids[1], f);
        Xp3Item fn = xp3_arg_function(c, a, 2, f, 2);
        for (size_t i = 0; i < arr->n; i++)
        {
            if (a->op == XP3_FN_ARRAY_FOLD_LEFT) acc = xp3_call2(c, fn, acc, arr->m[i]);
            else acc = xp3_call2(c, fn, arr->m[arr->n - 1 - i], acc);
        }
        return acc;
    }
    case XP3_FN_ARRAY_FOR_EACH_PAIR:
    {
        Xp3Array *other = xp3_arg_array(c, a, 1, f);
        Xp3Item fn = xp3_arg_function(c, a, 2, f, 2);
        size_t n = arr->n < other->n ? arr->n : other->n;
        Xp3Array *r = xp3_array_new(c, n);
        for (size_t i = 0; i < n; i++) r->m[i] = xp3_call2(c, fn, arr->m[i], other->m[i]);
        return xp3_seq1(c, xp3_array_item(r));
    }
    case XP3_FN_ARRAY_SORT:
    {
        size_t *order = xp3_sort_order(c, a, f, arr->m, arr->n);
        Xp3Array *r = xp3_array_new(c, arr->n);
        for (size_t i = 0; i < arr->n; i++) r->m[i] = arr->m[order[i]];
        return xp3_seq1(c, xp3_array_item(r));
    }
    }
    return xp3_empty();
}

static Xp3Seq xp3_eval_map_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->op)
    {
    case XP3_FN_MAP_MERGE:
    {
        Xp3Seq maps = xp3_eval(c, a->kids[0], f);
        int dup = xp3_merge_duplicates(c, a, f);
        for (size_t i = 0; i < maps.n; i++)
        {
            if (maps.it[i].t != XP3_MAP) xp3_raise(c, "XPTY0004", "map:merge takes maps, not %s", xp3_type_name(maps.it[i].t));
        }
        return xp3_seq1(c, xp3_map_item(xp3_merge_maps(c, maps, dup)));
    }
    case XP3_FN_MAP_ENTRY:
    {
        Xp3Map *r = xp3_map_new(c);
        Xp3Item key = xp3_single_key(c, xp3_eval(c, a->kids[0], f), "key");
        xp3_map_set(c, r, key, xp3_eval(c, a->kids[1], f));
        return xp3_seq1(c, xp3_map_item(r));
    }
    case XP3_FN_MAP_FIND:
    {
        Xp3Seq input = xp3_eval(c, a->kids[0], f);
        Xp3Item key = xp3_single_key(c, xp3_eval(c, a->kids[1], f), "key");
        size_t cap = 4;
        Xp3Array *r = xp3_array_new(c, cap);
        r->n = 0;
        xp3_map_find_all(c, input, key, r, &cap);
        return xp3_seq1(c, xp3_array_item(r));
    }
    }
    Xp3Map *m = xp3_arg_map(c, a, 0, f);
    switch (a->op)
    {
    case XP3_FN_MAP_SIZE:
        return xp3_seq1(c, xp3_integer_item((int64_t)m->n));
    case XP3_FN_MAP_KEYS:
    {
        Xp3Seq r = xp3_empty();
        Xp3MapEntry **es = xp3_map_entries(c, m);
        for (size_t i = 0; i < m->n; i++) xp3_seq_push(c, &r, es[i]->key);
        return r;
    }
    case XP3_FN_MAP_CONTAINS:
    case XP3_FN_MAP_GET:
    {
        Xp3MapEntry *e = xp3_map_find(c, m, xp3_single_key(c, xp3_eval(c, a->kids[1], f), "key"));
        if (a->op == XP3_FN_MAP_CONTAINS) return xp3_seq1(c, xp3_boolean_item(e != NULL));
        if (!e) return xp3_empty();
        Xp3Seq v = e->value;
        v.cap = v.n;
        return v;
    }
    case XP3_FN_MAP_PUT:
    {
        Xp3Item key = xp3_single_key(c, xp3_eval(c, a->kids[1], f), "key");
        Xp3Seq value = xp3_eval(c, a->kids[2], f);
        Xp3Map *r = xp3_map_share(c, m);
        xp3_map_set(c, r, key, value);
        return xp3_seq1(c, xp3_map_item(r));
    }
    case XP3_FN_MAP_REMOVE:
    {
        Xp3Seq keys = xp3_atomize(c, xp3_eval(c, a->kids[1], f));
        Xp3Map *r = xp3_map_share(c, m);
        for (size_t k = 0; k < keys.n; k++) xp3_map_drop(c, r, keys.it[k]);
        return xp3_seq1(c, xp3_map_item(r));
    }
    case XP3_FN_MAP_FOR_EACH:
    {
        Xp3Item fn = xp3_arg_function(c, a, 1, f, 2);
        Xp3Seq r = xp3_empty();
        Xp3MapEntry **es = xp3_map_entries(c, m);
        for (size_t i = 0; i < m->n; i++)
        {
            Xp3Seq v = xp3_call2(c, fn, xp3_seq1(c, es[i]->key), es[i]->value);
            xp3_append(c, &r, &v);
        }
        return r;
    }
    }
    return xp3_empty();
}

static Xp3Seq xp3_eval_hof_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->op >= XP3_FN_ARRAY_SIZE) return xp3_eval_array_function(c, a, f);
    if (a->op >= XP3_FN_MAP_MERGE) return xp3_eval_map_function(c, a, f);
    switch (a->op)
    {
    case XP3_FN_FOR_EACH:
    case XP3_FN_FILTER:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        Xp3Item fn = xp3_arg_function(c, a, 1, f, 1);
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < s.n; i++)
        {
            Xp3Seq v = xp3_call1(c, fn, xp3_seq1(c, s.it[i]));
            if (a->op == XP3_FN_FOR_EACH) xp3_append(c, &r, &v);
            else if (xp3_predicate_result(c, v)) xp3_seq_push(c, &r, s.it[i]);
        }
        return r;
    }
    case XP3_FN_FOLD_LEFT:
    case XP3_FN_FOLD_RIGHT:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        Xp3Seq acc = xp3_eval(c, a->kids[1], f);
        Xp3Item fn = xp3_arg_function(c, a, 2, f, 2);
        for (size_t i = 0; i < s.n; i++)
        {
            if (a->op == XP3_FN_FOLD_LEFT) acc = xp3_call2(c, fn, acc, xp3_seq1(c, s.it[i]));
            else acc = xp3_call2(c, fn, xp3_seq1(c, s.it[s.n - 1 - i]), acc);
        }
        return acc;
    }
    case XP3_FN_FOR_EACH_PAIR:
    {
        Xp3Seq x = xp3_eval(c, a->kids[0], f);
        Xp3Seq y = xp3_eval(c, a->kids[1], f);
        Xp3Item fn = xp3_arg_function(c, a, 2, f, 2);
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < x.n && i < y.n; i++)
        {
            Xp3Seq v = xp3_call2(c, fn, xp3_seq1(c, x.it[i]), xp3_seq1(c, y.it[i]));
            xp3_append(c, &r, &v);
        }
        return r;
    }
    case XP3_FN_SORT:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        Xp3Seq *values = (Xp3Seq*)xp3_alloc(c, (s.n ? s.n : 1) * sizeof(Xp3Seq));
        for (size_t i = 0; i < s.n; i++) values[i] = xp3_seq1(c, s.it[i]);
        size_t *order = xp3_sort_order(c, a, f, values, s.n);
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < s.n; i++) xp3_seq_push(c, &r, s.it[order[i]]);
        return r;
    }
    case XP3_FN_APPLY:
    {
        Xp3Item fn = xp3_arg_function(c, a, 0, f, SIZE_MAX);
        Xp3Array *args = xp3_arg_array(c, a, 1, f);
        if (xp3_function_arity(fn) != args->n)
        {
            xp3_raise(c, "FOAP0001", "fn:apply of a function of %zu arguments with an array of %zu members", xp3_function_arity(fn), args->n);
        }
        return xp3_call_function(c, fn, args->m, args->n);
    }
    case XP3_FN_FUNCTION_LOOKUP:
    {
        Xp3Seq q = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
        if (q.n != 1 || q.it[0].t != XP3_QNAME) xp3_raise(c, "XPTY0004", "argument 1 of fn:function-lookup is one xs:QName%s", "");
        int64_t arity = xp3_position(xp3_arg_integer(c, a, 1, f));
        if (arity < 0 || arity > XP3_MAX_ARITY) return xp3_empty();
        Xp3Ast *ref = xp3_function_ref(c, q.it[0].v.q.uri, q.it[0].v.q.local, (size_t)arity, true);
        if (!ref) return xp3_empty();
        if (ref->kind == XA_NOT_IMPLEMENTED) xp3_not_implemented(c, ref->str);
        return xp3_seq1(c, xp3_builtin_item(c, ref->call, ref->arity, ref->uri, ref->prefix, ref->local, f));
    }
    case XP3_FN_FUNCTION_NAME:
    case XP3_FN_FUNCTION_ARITY:
    {
        Xp3Item fn = xp3_arg_function(c, a, 0, f, SIZE_MAX);
        if (a->op == XP3_FN_FUNCTION_ARITY) return xp3_seq1(c, xp3_integer_item((int64_t)xp3_function_arity(fn)));
        if (fn.t != XP3_FUNCTION || !fn.v.fn->local) return xp3_empty();
        return xp3_seq1(c, xp3_qname_item(c, fn.v.fn->uri, fn.v.fn->prefix, fn.v.fn->local));
    }
    }
    return xp3_empty();
}

// Regular expressions ///////////////////////////////////////////////////////////////////

/** The compiled expression of the pattern and flags, compiled once per context. Raises
    FORX0001 for invalid flags and FORX0002 for an invalid expression. */
static Xp3Regex *xp3_regex(Xp3Ctx *c, const char *pattern, const char *flags)
{
    for (size_t i = 0; i < c->num_regexes; i++)
    {
        if (!strcmp(c->regexes[i].pattern, pattern) && !strcmp(c->regexes[i].flags, flags)) return c->regexes[i].re;
    }
    Xp3RegexStatus status;
    char msg[256];
    Xp3Regex *re = xp3_regex_compile(pattern, flags, 0, &status, msg, sizeof(msg));
    if (!re)
    {
        if (status == XP3_RE_BAD_FLAGS) xp3_raise(c, "FORX0001", "%s", msg);
        if (status == XP3_RE_LIMIT) xp3_raise(c, "XPDY0130", "%s", msg);
        if (status == XP3_RE_MEMORY) xp3_raise(c, "XPDY0130", "out of memory");
        xp3_raise(c, "FORX0002", "invalid regular expression \"%s\": %s", pattern, msg);
    }
    if (c->num_regexes == c->cap_regexes)
    {
        size_t cap = c->cap_regexes ? c->cap_regexes * 2 : 8;
        Xp3CompiledRegex *r = (Xp3CompiledRegex*)realloc(c->regexes, cap * sizeof(Xp3CompiledRegex));
        if (!r)
        {
            xp3_regex_free(re);
            xp3_raise(c, "XPDY0130", "out of memory");
        }
        c->regexes = r;
        c->cap_regexes = cap;
    }
    c->regexes[c->num_regexes].pattern = xp3_strdup_in(c, &c->lasting, pattern);
    c->regexes[c->num_regexes].flags = xp3_strdup_in(c, &c->lasting, flags);
    c->regexes[c->num_regexes].re = re;
    c->num_regexes++;
    return re;
}

/** The bytes of the UTF-8 character at s. */
static size_t xp3_utf8_char_length(const char *s)
{
    size_t n = 1;
    while (s[n] && ((unsigned char)s[n] & 0xC0) == 0x80) n++;
    return n;
}

static void xp3_free_regexes(Xp3Ctx *c)
{
    for (size_t i = 0; i < c->num_regexes; i++) xp3_regex_free(c->regexes[i].re);
    free(c->regexes);
    c->regexes = NULL;
    c->num_regexes = c->cap_regexes = 0;
}

/** The next match at or after start, false when there is none; groups has room for the groups. */
static bool xp3_regex_next(Xp3Ctx *c, Xp3Regex *re, const char *s, size_t len, size_t start, long *groups)
{
    Xp3RegexStatus status;
    int r = xp3_regex_search(re, s, len, start, groups, &status);
    if (r < 0)
    {
        if (status == XP3_RE_MEMORY) xp3_raise(c, "XPDY0130", "out of memory");
        xp3_raise(c, "XPDY0130", "the regular expression needs more than %d steps of backtracking", XP3_RE_MAX_STEPS);
    }
    return r == 1;
}

/** FORX0003 when the expression matches the empty string, for replace, tokenize and
    analyze-string. */
static void xp3_regex_not_empty(Xp3Ctx *c, Xp3Ast *a, Xp3Regex *re, const char *pattern)
{
    Xp3RegexStatus status;
    if (xp3_regex_matches_empty(re, &status)) xp3_raise(c, "FORX0003", "the regular expression \"%s\" of fn:%s matches the empty string", pattern, a->local);
    if (status != XP3_RE_OK) xp3_raise(c, "XPDY0130", "the regular expression needs too many steps of backtracking");
}

static long *xp3_regex_groups(Xp3Ctx *c, Xp3Regex *re)
{
    return (long*)xp3_alloc(c, 2 * (xp3_regex_num_groups(re) + 1) * sizeof(long));
}

/** Append the replacement of fn:replace for the match in groups: $N is group N, \$ and \\
    are $ and \. FORX0004 for any other $ or \. With literal (the flag q) as is. */
static void xp3_append_replacement(Xp3Ctx *c, Xp3StrBuf *b, const char *repl, bool literal, const char *s, long *groups, size_t num_groups)
{
    if (literal)
    {
        xp3_sb_str(c, b, repl);
        return;
    }
    for (const char *p = repl; *p; p++)
    {
        if (*p == '\\')
        {
            if (p[1] != '\\' && p[1] != '$') xp3_raise(c, "FORX0004", "in the replacement string \\ must be followed by \\ or $%s", "");
            xp3_sb_add(c, b, ++p, 1);
        }
        else if (*p == '$')
        {
            if (!(p[1] >= '0' && p[1] <= '9')) xp3_raise(c, "FORX0004", "in the replacement string $ must be followed by a digit%s", "");
            // The digits after $ form N, while N is above both the groups and 9 the last
            // digit is taken as a character.
            const char *d = p + 1;
            size_t nd = 0;
            while (d[nd] >= '0' && d[nd] <= '9') nd++;
            size_t used = nd;
            for (;;)
            {
                unsigned long n = 0;
                bool big = false;
                for (size_t i = 0; i < used; i++)
                {
                    n = n * 10 + (unsigned long)(d[i] - '0');
                    if (n > 1000000) big = true;
                }
                if (big || (n > num_groups && n > 9 && used > 1))
                {
                    used--;
                    continue;
                }
                if (n <= num_groups && groups[2 * n] >= 0) xp3_sb_add(c, b, s + groups[2 * n], (size_t)(groups[2 * n + 1] - groups[2 * n]));
                break;
            }
            p += used;
        }
        else xp3_sb_add(c, b, p, 1);
    }
}

/** The document that holds the nodes made by the evaluation (fn:analyze-string). */
static XmlDom *xp3_constructed_dom(Xp3Ctx *c)
{
    if (!c->constructed)
    {
        c->constructed = xml_dom_new();
        if (!c->constructed) xp3_raise(c, "XPDY0130", "out of memory");
    }
    return c->constructed;
}

/** Keep a parentless node made by the evaluation, it is freed with the context or the result. */
static void xp3_keep_root(Xp3Ctx *c, XMQNode *n)
{
    if (c->num_roots == c->cap_roots)
    {
        size_t cap = c->cap_roots ? c->cap_roots * 2 : 8;
        XMQNode **r = (XMQNode**)realloc(c->roots, cap * sizeof(XMQNode*));
        if (!r)
        {
            xml_node_free(n);
            xp3_raise(c, "XPDY0130", "out of memory");
        }
        c->roots = r;
        c->cap_roots = cap;
    }
    c->roots[c->num_roots++] = n;
    xp3_number_tree(c, n);
}

static void xp3_free_constructed(XMQNode **roots, size_t num_roots, XmlDom *dom, XmlDom **docs, size_t num_docs)
{
    for (size_t i = 0; i < num_roots; i++) xml_node_free(roots[i]);
    free(roots);
    if (dom) xml_dom_free(dom);
    for (size_t i = 0; i < num_docs; i++) xml_dom_free(docs[i]);
    free(docs);
}

static void xp3_append_text(XmlDom *dom, XMQNode *parent, const char *s, long from, long to)
{
    if (to > from) xml_node_append_child(parent, xml_node_new_text_len(dom, s + from, (size_t)(to - from)));
}

/** The content of a fn:match or fn:group from..to, with the groups inside the group
    parent as fn:group elements. A group outside the range (the last iteration of an
    enclosing repetition did not include it) is left out. */
static void xp3_append_groups(Xp3Ctx *c, Xp3Regex *re, XmlNs *ns, XMQNode *parent, const char *s, long *groups,
                              long from, long to, size_t parent_group)
{
    XmlDom *dom = c->constructed;
    long at = from;
    size_t num = xp3_regex_num_groups(re);
    for (size_t g = parent_group + 1; g <= num; g++)
    {
        if (xp3_regex_group_parent(re, g) != parent_group) continue;
        long gs = groups[2 * g], ge = groups[2 * g + 1];
        if (gs < 0 || gs < at || ge > to) continue;
        xp3_append_text(dom, parent, s, at, gs);
        XMQNode *e = xml_node_new_element(dom, "group", ns);
        xml_node_append_child(parent, e);
        char nr[32];
        snprintf(nr, sizeof(nr), "%zu", g);
        xml_node_append_attr(e, "nr", NULL, nr);
        xp3_append_groups(c, re, ns, e, s, groups, gs, ge, g);
        at = ge;
    }
    xp3_append_text(dom, parent, s, at, to);
}

static Xp3Seq xp3_eval_regex_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->op == XP3_FN_TOKENIZE && a->num_kids == 1)
    {
        // tokenize($input) is tokenize(normalize-space($input), ' ').
        Xp3Seq r = xp3_empty();
        const char *in = xp3_arg_string(c, a, 0, f);
        const char *p = in;
        while (*p)
        {
            while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
            const char *start = p;
            while (*p && !(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
            if (p > start) xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, xp3_strndup(c, start, (size_t)(p - start))));
        }
        return r;
    }
    const char *input = xp3_arg_string(c, a, 0, f);
    const char *pattern = xp3_arg_string_one(c, a, 1, f);
    size_t flags_arg = a->op == XP3_FN_REPLACE ? 3 : 2;
    const char *flags = a->num_kids > flags_arg ? xp3_arg_string_one(c, a, flags_arg, f) : "";
    const char *replacement = a->op == XP3_FN_REPLACE ? xp3_arg_string_one(c, a, 2, f) : NULL;
    Xp3Regex *re = xp3_regex(c, pattern, flags);
    size_t len = strlen(input);
    long *groups = xp3_regex_groups(c, re);
    switch (a->op)
    {
    case XP3_FN_MATCHES:
        return xp3_seq1(c, xp3_boolean_item(xp3_regex_next(c, re, input, len, 0, groups)));
    case XP3_FN_REPLACE:
    {
        xp3_regex_not_empty(c, a, re, pattern);
        bool literal = strchr(flags, 'q') != NULL;
        Xp3StrBuf b = { NULL, 0, 0 };
        xp3_sb_add(c, &b, "", 0);
        size_t at = 0;
        while (at <= len && xp3_regex_next(c, re, input, len, at, groups))
        {
            xp3_sb_add(c, &b, input + at, (size_t)groups[0] - at);
            xp3_append_replacement(c, &b, replacement, literal, input, groups, xp3_regex_num_groups(re));
            at = (size_t)groups[1];
            if (groups[1] == groups[0])
            {
                // An empty match in context, eg $ with the flag m, the next character is kept.
                if (at >= len) break;
                size_t n = xp3_utf8_char_length(input + at);
                xp3_sb_add(c, &b, input + at, n);
                at += n;
            }
        }
        if (at < len) xp3_sb_add(c, &b, input + at, len - at);
        return xp3_seq1(c, xp3_string_item(XP3_STRING, b.s));
    }
    case XP3_FN_TOKENIZE:
    {
        xp3_regex_not_empty(c, a, re, pattern);
        Xp3Seq r = xp3_empty();
        if (!len) return r;
        size_t at = 0, from = 0;
        while (at <= len && xp3_regex_next(c, re, input, len, at, groups))
        {
            if (groups[1] == groups[0])
            {
                if ((size_t)groups[1] >= len) break;
                at = (size_t)groups[1] + xp3_utf8_char_length(input + groups[1]);
                continue;
            }
            xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, xp3_strndup(c, input + from, (size_t)groups[0] - from)));
            at = from = (size_t)groups[1];
        }
        xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, xp3_strndup(c, input + from, len - from)));
        return r;
    }
    case XP3_FN_ANALYZE_STRING:
    {
        xp3_regex_not_empty(c, a, re, pattern);
        XmlDom *dom = xp3_constructed_dom(c);
        XMQNode *root = xml_node_new_element(dom, "analyze-string-result", NULL);
        xp3_keep_root(c, root);
        XmlNs *ns = xml_ns_declare(root, NULL, XP3_FN_NS);
        xml_node_set_ns(root, ns);
        size_t at = 0;
        long from = 0;
        while (at <= len && xp3_regex_next(c, re, input, len, at, groups))
        {
            if (groups[1] == groups[0])
            {
                if ((size_t)groups[1] >= len) break;
                at = (size_t)groups[1] + xp3_utf8_char_length(input + groups[1]);
                continue;
            }
            if (groups[0] > from)
            {
                XMQNode *nm = xml_node_new_element(dom, "non-match", ns);
                xml_node_append_child(root, nm);
                xp3_append_text(dom, nm, input, from, groups[0]);
            }
            XMQNode *m = xml_node_new_element(dom, "match", ns);
            xml_node_append_child(root, m);
            xp3_append_groups(c, re, ns, m, input, groups, groups[0], groups[1], 0);
            at = (size_t)groups[1];
            from = groups[1];
        }
        if ((size_t)from < len)
        {
            XMQNode *nm = xml_node_new_element(dom, "non-match", ns);
            xml_node_append_child(root, nm);
            xp3_append_text(dom, nm, input, from, (long)len);
        }
        return xp3_seq1(c, xp3_node_item(root));
    }
    }
    return xp3_empty();
}

/** Resolve an EQName or lexical QName given as a string at run time (the decimal format
    name of format-number, the calendar of the date formatting), false when it is not one
    or its prefix is not declared. An unprefixed name is in no namespace. */
static bool xp3_resolve_runtime_qname(Xp3Ctx *c, const char *s, const char **uri, const char **local)
{
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == ' ' || s[n-1] == '\t' || s[n-1] == '\n' || s[n-1] == '\r')) n--;
    const char *t = xp3_strndup(c, s, n);
    if (t[0] == 'Q' && t[1] == '{')
    {
        const char *close = strchr(t, '}');
        if (!close || !xp3_is_name(close + 1, false, false)) return false;
        *uri = xp3_strndup(c, t + 2, (size_t)(close - t - 2));
        *local = close + 1;
        return true;
    }
    const char *prefix;
    if (!xp3_split_qname(c, t, &prefix, local)) return false;
    *uri = NULL;
    if (!prefix) return true;
    for (size_t i = 0; i < c->st->num_namespaces; i++)
    {
        if (!strcmp(c->st->namespaces[i].prefix, prefix))
        {
            *uri = c->st->namespaces[i].uri;
            return true;
        }
    }
    for (size_t i = 0; i < xp3_num_predeclared(c); i++)
    {
        if (!strcmp(xp3_predeclared[i].prefix, prefix))
        {
            *uri = xp3_predeclared[i].uri;
            return true;
        }
    }
    return false;
}

/** The result of a function of xml_xpath31_format: the string, or the error with code
    for an invalid picture. */
static Xp3Seq xp3_format_result(Xp3Ctx *c, char *r, Xp3FmtStatus st, const char *picture_code, const char *error)
{
    if (!r)
    {
        if (st == XP3_FMT_MEMORY) xp3_raise(c, "XPDY0130", "out of memory");
        xp3_raise(c, st == XP3_FMT_COMPONENT ? "FOFD1350" : picture_code, "%s", error);
    }
    const char *s = xp3_strdup(c, r);
    free(r);
    return xp3_seq1(c, xp3_string_item(XP3_STRING, s));
}

static Xp3Seq xp3_eval_format_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    char error[512];
    error[0] = 0;
    Xp3FmtStatus st;
    Xp3Item it;
    switch (a->op)
    {
    case XP3_FN_FORMAT_INTEGER:
    {
        bool has = xp3_arg_typed_opt(c, a, 0, f, XP3_INTEGER, &it);
        const char *picture = xp3_arg_string_one(c, a, 1, f);
        if (a->num_kids > 2) xp3_arg_string_opt(c, a, 2, f);
        // The picture is checked also for an empty sequence.
        char *r = xp3_format_integer(has ? it.v.dec : xp3_dec_from_int64(0), picture, &st, error, sizeof(error));
        if (r && !has)
        {
            free(r);
            return xp3_seq1(c, xp3_string_item(XP3_STRING, ""));
        }
        return xp3_format_result(c, r, st, "FODF1310", error);
    }
    case XP3_FN_FORMAT_NUMBER:
    {
        Xp3FmtNumber num;
        memset(&num, 0, sizeof(num));
        if (!xp3_arg_numeric_opt(c, a, 0, f, &it)) num.d = NAN;
        else if (it.t == XP3_DOUBLE || it.t == XP3_FLOAT)
        {
            num.d = it.v.d;
            num.is_float = it.t == XP3_FLOAT;
        }
        else
        {
            num.is_dec = true;
            num.dec = it.v.dec;
        }
        const char *picture = xp3_arg_string_one(c, a, 1, f);
        const char *name = a->num_kids > 2 ? xp3_arg_string_opt(c, a, 2, f) : NULL;
        Xp3DecimalFormat df;
        xp3_decimal_format_default(&df);
        const char *uri = NULL, *local = NULL;
        if (name && !xp3_resolve_runtime_qname(c, name, &uri, &local))
        {
            xp3_raise(c, "FODF1280", "the decimal format name \"%s\" is not a QName with a declared prefix", name);
        }
        bool found = !local;
        for (size_t i = 0; i < c->st->num_decimal_formats; i++)
        {
            const Xp3NamedDecimalFormat *d = &c->st->decimal_formats[i];
            bool unnamed = !d->local;
            if ((!local && unnamed) || (local && !unnamed && !strcmp(d->local, local) && xp3_same_uri(d->uri, uri)))
            {
                df = d->format;
                found = true;
            }
        }
        if (!found) xp3_raise(c, "FODF1280", "there is no decimal format named %s", name);
        char *r = xp3_format_number(num, picture, &df, &st, error, sizeof(error));
        return xp3_format_result(c, r, st, "FODF1310", error);
    }
    case XP3_FN_FORMAT_DATE: case XP3_FN_FORMAT_TIME: case XP3_FN_FORMAT_DATETIME:
    {
        int t = a->op == XP3_FN_FORMAT_DATE ? XP3_DATE : a->op == XP3_FN_FORMAT_TIME ? XP3_TIME : XP3_DATETIME;
        bool has = xp3_arg_typed_opt(c, a, 0, f, t, &it);
        const char *picture = xp3_arg_string_one(c, a, 1, f);
        const char *language = NULL, *calendar = NULL;
        if (a->num_kids > 2)
        {
            language = xp3_arg_string_opt(c, a, 2, f);
            const char *cal = xp3_arg_string_opt(c, a, 3, f);
            xp3_arg_string_opt(c, a, 4, f);
            if (cal)
            {
                const char *uri, *local;
                if (!xp3_resolve_runtime_qname(c, cal, &uri, &local))
                {
                    xp3_raise(c, "FOFD1340", "the calendar \"%s\" is not a QName with a declared prefix", cal);
                }
                calendar = uri && uri[0] ? "" : local;
            }
        }
        if (!has) return xp3_empty();
        char *r = xp3_format_date(&it.v.dt, (Xp3DateKind)xp3_date_kind(t), picture, language, calendar, &st, error, sizeof(error));
        return xp3_format_result(c, r, st, "FOFD1340", error);
    }
    }
    return xp3_empty();
}

// Json and serialization /////////////////////////////////////////////////////////////////

#define XP3_OUTPUT_NS "http://www.w3.org/2010/xslt-xquery-serialization"

static bool xp3_is_ws_string(const char *s)
{
    for (; *s; s++) if (!xp3_is_ws((unsigned char)*s)) return false;
    return true;
}

/** Decode the UTF-8 character at s (n bytes left): its length, 0 when it is not valid. */
static size_t xp3_utf8_decode(const unsigned char *s, size_t n, uint32_t *cp)
{
    unsigned char c0 = s[0];
    size_t len;
    uint32_t v, min;
    if (c0 < 0x80) { *cp = c0; return 1; }
    else if (c0 >= 0xC2 && c0 < 0xE0) { len = 2; v = c0 & 0x1F; min = 0x80; }
    else if (c0 >= 0xE0 && c0 < 0xF0) { len = 3; v = c0 & 0x0F; min = 0x800; }
    else if (c0 >= 0xF0 && c0 < 0xF5) { len = 4; v = c0 & 0x07; min = 0x10000; }
    else return 0;
    if (n < len) return 0;
    for (size_t i = 1; i < len; i++)
    {
        if ((s[i] & 0xC0) != 0x80) return 0;
        v = (v << 6) | (s[i] & 0x3F);
    }
    if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return 0;
    *cp = v;
    return len;
}

/** The value of an option in the options map, NULL when the map does not have it. */
static Xp3Seq *xp3_option(Xp3Ctx *c, Xp3Map *m, const char *name)
{
    if (!m) return NULL;
    Xp3MapEntry *e = xp3_map_find(c, m, xp3_string_item(XP3_STRING, name));
    return e ? &e->value : NULL;
}

static const char *xp3_option_what(Xp3Ctx *c, const char *name, const char *fn)
{
    char w[128];
    snprintf(w, sizeof(w), "option %s of fn:%s", name, fn);
    return xp3_strdup(c, w);
}

/** An option of type xs:boolean, or xs:boolean? when optional (the empty sequence gives the
    default). */
static bool xp3_option_boolean(Xp3Ctx *c, Xp3Map *m, const char *name, bool optional, bool def, const char *fn)
{
    Xp3Seq *v = xp3_option(c, m, name);
    if (!v) return def;
    Xp3Seq s = xp3_coerce(c, *v, xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_BOOLEAN, optional ? '?' : 0), xp3_option_what(c, name, fn));
    return s.n ? s.it[0].v.b : def;
}

/** An option of type xs:string, or xs:string? when optional, NULL when it is not given. */
static const char *xp3_option_string(Xp3Ctx *c, Xp3Map *m, const char *name, bool optional, const char *fn)
{
    Xp3Seq *v = xp3_option(c, m, name);
    if (!v) return NULL;
    Xp3Seq s = xp3_coerce(c, *v, xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_STRING, optional ? '?' : 0), xp3_option_what(c, name, fn));
    return s.n ? s.it[0].v.s : NULL;
}

// What to do with the duplicate keys of a JSON object.
#define XP3_DUP_REJECT 0
#define XP3_DUP_USE_FIRST 1
#define XP3_DUP_USE_LAST 2
#define XP3_DUP_RETAIN 3

typedef struct
{
    bool liberal;
    bool escape;
    bool has_fallback;
    Xp3Item fallback;
    int duplicates;
} Xp3JsonOptions;

/** The options of parse-json and json-doc, or of json-to-xml, in argument i. */
static void xp3_json_options(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, size_t i, Xp3JsonOptions *o)
{
    bool to_xml = a->op == XP3_FN_JSON_TO_XML;
    const char *fn = a->local;
    Xp3Map *m = a->num_kids > i ? xp3_arg_map(c, a, i, f) : NULL;
    memset(o, 0, sizeof(*o));
    o->liberal = xp3_option_boolean(c, m, "liberal", false, false, fn);
    o->escape = xp3_option_boolean(c, m, "escape", false, false, fn);
    bool validate = to_xml && xp3_option_boolean(c, m, "validate", false, false, fn);
    const char *dup = xp3_option_string(c, m, "duplicates", false, fn);
    o->duplicates = to_xml ? (validate ? XP3_DUP_REJECT : XP3_DUP_RETAIN) : XP3_DUP_USE_FIRST;
    if (dup)
    {
        if (!strcmp(dup, "reject")) o->duplicates = XP3_DUP_REJECT;
        else if (!strcmp(dup, "use-first")) o->duplicates = XP3_DUP_USE_FIRST;
        else if (!to_xml && !strcmp(dup, "use-last")) o->duplicates = XP3_DUP_USE_LAST;
        else if (to_xml && !strcmp(dup, "retain") && !validate) o->duplicates = XP3_DUP_RETAIN;
        else xp3_raise(c, "FOJS0005", "\"%s\" is not a valid value of the option duplicates of fn:%s", dup, fn);
    }
    Xp3Seq *fb = xp3_option(c, m, "fallback");
    if (fb)
    {
        Xp3SeqType *st = xp3_new_seqtype(c, XP3_ST_FUNCTION, 0, 0);
        st->num_params = 1;
        Xp3Seq s = xp3_coerce(c, *fb, st, xp3_option_what(c, "fallback", fn));
        if (o->escape) xp3_raise(c, "FOJS0005", "fn:%s cannot have both the option fallback and escape true()", fn);
        o->has_fallback = true;
        o->fallback = s.it[0];
    }
    if (validate) xp3_raise(c, "FOJS0004", "fn:json-to-xml cannot validate, XPath 3.1 in xmq is not schema aware%s", "");
}

/** The text of a JSON string token: the escapes decoded, or with the option escape the
    special characters escaped. A character that is not an XML character goes to the
    fallback function, or becomes U+FFFD. */
static const char *xp3_json_text(Xp3Ctx *c, const char *raw, size_t len, const Xp3JsonOptions *o)
{
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    const char *end = raw + len;
    for (const char *p = raw; p < end; )
    {
        uint32_t cp;
        bool esc;
        size_t n = xp3_json_string_char(p, end, &cp, &esc);
        bool xml_ok = xp3_is_xml_char(cp);
        if (o->escape)
        {
            if (cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || !xml_ok || cp == '\\')
            {
                const char *two = cp == 8 ? "\\b" : cp == 12 ? "\\f" : cp == 10 ? "\\n" : cp == 13 ? "\\r" :
                    cp == 9 ? "\\t" : cp == '\\' ? "\\\\" : NULL;
                char six[16];
                if (!two)
                {
                    snprintf(six, sizeof(six), "\\u%04X", (unsigned)cp);
                    two = six;
                }
                xp3_sb_str(c, &b, two);
            }
            else xp3_sb_char(c, &b, cp);
        }
        else if (xml_ok) xp3_sb_char(c, &b, cp);
        else if (o->has_fallback)
        {
            Xp3Seq r = xp3_call1(c, o->fallback, xp3_seq1(c, xp3_string_item(XP3_STRING, xp3_strndup(c, p, n))));
            r = xp3_coerce(c, r, xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_STRING, 0), "result of the fallback function");
            xp3_sb_str(c, &b, r.it[0].v.s);
        }
        else xp3_sb_char(c, &b, 0xFFFD);
        p += n;
    }
    return b.s;
}

static double xp3_json_number_value(Xp3Ctx *c, const Xp3JsonValue *v)
{
    double d = 0;
    xp3_parse_double(c, xp3_strndup(c, v->text, v->len), &d);
    return d;
}

/** parse-json: a JSON value as an XDM value. */
static Xp3Seq xp3_json_to_xdm(Xp3Ctx *c, const Xp3JsonValue *v, const Xp3JsonOptions *o)
{
    switch (v->kind)
    {
    case XP3_JSON_OBJECT:
    {
        Xp3Map *m = xp3_map_new(c);
        for (size_t i = 0; i < v->num_kids; i++)
        {
            Xp3Item key = xp3_string_item(XP3_STRING, xp3_json_text(c, v->keys[i], v->key_lens[i], o));
            if (xp3_map_find(c, m, key))
            {
                if (o->duplicates == XP3_DUP_REJECT) xp3_raise(c, "FOJS0003", "the JSON object has the key \"%s\" twice", key.v.s);
                if (o->duplicates == XP3_DUP_USE_FIRST) continue;
            }
            xp3_map_set(c, m, key, xp3_json_to_xdm(c, v->kids[i], o));
        }
        return xp3_seq1(c, xp3_map_item(m));
    }
    case XP3_JSON_ARRAY:
    {
        Xp3Array *arr = xp3_array_new(c, v->num_kids);
        for (size_t i = 0; i < v->num_kids; i++) arr->m[i] = xp3_json_to_xdm(c, v->kids[i], o);
        return xp3_seq1(c, xp3_array_item(arr));
    }
    case XP3_JSON_STRING:
        return xp3_seq1(c, xp3_string_item(XP3_STRING, xp3_json_text(c, v->text, v->len, o)));
    case XP3_JSON_NUMBER:
        return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, xp3_json_number_value(c, v)));
    case XP3_JSON_TRUE:
    case XP3_JSON_FALSE:
        return xp3_seq1(c, xp3_boolean_item(v->kind == XP3_JSON_TRUE));
    default:
        return xp3_empty();
    }
}

/** Parse a JSON text, FOJS0001 when it is not one. The document is freed by the caller. */
static Xp3JsonDoc *xp3_json_parse_or_raise(Xp3Ctx *c, const char *text, size_t len, bool liberal, const char *fn)
{
    char error[256];
    Xp3JsonStatus st;
    Xp3JsonDoc *doc = xp3_json_parse(text, len, liberal, &st, error, sizeof(error));
    if (!doc)
    {
        if (st == XP3_JSON_MEMORY) xp3_raise(c, "XPDY0130", "out of memory");
        xp3_raise(c, st == XP3_JSON_DEPTH ? "XPDY0130" : "FOJS0001", "fn:%s: %s", fn, error);
    }
    return doc;
}

/** Keep a parsed JSON text until the end of the evaluation. */
static void xp3_keep_json(Xp3Ctx *c, Xp3JsonDoc *doc)
{
    if (c->num_json_docs == c->cap_json_docs)
    {
        size_t cap = c->cap_json_docs ? c->cap_json_docs * 2 : 4;
        Xp3JsonDoc **d = (Xp3JsonDoc**)realloc(c->json_docs, cap * sizeof(Xp3JsonDoc*));
        if (!d)
        {
            xp3_json_free(doc);
            xp3_raise(c, "XPDY0130", "out of memory");
        }
        c->json_docs = d;
        c->cap_json_docs = cap;
    }
    c->json_docs[c->num_json_docs++] = doc;
}

/** Free the JSON texts parsed after the first keep ones. */
static void xp3_free_json_docs(Xp3Ctx *c, size_t keep)
{
    while (c->num_json_docs > keep) xp3_json_free(c->json_docs[--c->num_json_docs]);
}

/** Keep a document made by the evaluation (fn:json-to-xml), it is freed with the context or the result. */
static void xp3_keep_doc(Xp3Ctx *c, XmlDom *dom)
{
    if (c->num_docs == c->cap_docs)
    {
        size_t cap = c->cap_docs ? c->cap_docs * 2 : 4;
        XmlDom **d = (XmlDom**)realloc(c->docs, cap * sizeof(XmlDom*));
        if (!d)
        {
            xml_dom_free(dom);
            xp3_raise(c, "XPDY0130", "out of memory");
        }
        c->docs = d;
        c->cap_docs = cap;
    }
    c->docs[c->num_docs++] = dom;
    xp3_number_tree(c, xml_dom_document(dom));
}

/** json-to-xml: the element of a JSON value. */
static XMQNode *xp3_json_element(Xp3Ctx *c, XmlDom *dom, XmlNs *ns, const Xp3JsonValue *v, const Xp3JsonOptions *o)
{
    static const char *names[] = { "map", "array", "string", "number", "boolean", "boolean", "null" };
    XMQNode *e = xml_node_new_element(dom, names[v->kind], ns);
    if (!e) xp3_raise(c, "XPDY0130", "out of memory");
    if (!ns)
    {
        // The outermost element declares the fn namespace as the default namespace.
        xml_dom_set_root_element(dom, e);
        ns = xml_ns_declare(e, NULL, XP3_FN_NS);
        xml_node_set_ns(e, ns);
    }
    switch (v->kind)
    {
    case XP3_JSON_OBJECT:
    {
        Xp3Map *seen = xp3_map_new(c);
        for (size_t i = 0; i < v->num_kids; i++)
        {
            const char *key = xp3_json_text(c, v->keys[i], v->key_lens[i], o);
            Xp3Item k = xp3_string_item(XP3_STRING, key);
            if (xp3_map_find(c, seen, k))
            {
                if (o->duplicates == XP3_DUP_REJECT) xp3_raise(c, "FOJS0003", "the JSON object has the key \"%s\" twice", key);
                if (o->duplicates == XP3_DUP_USE_FIRST) continue;
            }
            else xp3_map_set(c, seen, k, xp3_empty());
            XMQNode *kid = xp3_json_element(c, dom, ns, v->kids[i], o);
            xml_node_append_child(e, kid);
            xml_node_append_attr(kid, "key", NULL, key);
            if (o->escape && strchr(key, '\\')) xml_node_append_attr(kid, "escaped-key", NULL, "true");
        }
        break;
    }
    case XP3_JSON_ARRAY:
        for (size_t i = 0; i < v->num_kids; i++) xml_node_append_child(e, xp3_json_element(c, dom, ns, v->kids[i], o));
        break;
    case XP3_JSON_STRING:
    {
        const char *s = xp3_json_text(c, v->text, v->len, o);
        if (s[0]) xml_node_append_child(e, xml_node_new_text(dom, s));
        if (o->escape && strchr(s, '\\')) xml_node_append_attr(e, "escaped", NULL, "true");
        break;
    }
    case XP3_JSON_NUMBER:
        xml_node_append_child(e, xml_node_new_text_len(dom, v->text, v->len));
        break;
    case XP3_JSON_TRUE: case XP3_JSON_FALSE:
        xml_node_append_child(e, xml_node_new_text(dom, v->kind == XP3_JSON_TRUE ? "true" : "false"));
        break;
    default:
        break;
    }
    return e;
}

/** A file that is not permitted (D166). */
#define XP3_REFUSED "the %s \"%s\" cannot be read without --permit-reading-files"

/** Read the resource of json-doc as UTF-8 text: a resource of the settings, or a file
    given as a relative path or a file: URI. The encoding is UTF-8, or UTF-16 or UTF-32
    with a byte order mark. A character that is not an XML character is replaced by its
    JSON escape. FOUT1170 when it cannot be read, FOUT1190 when it cannot be decoded. */
static const char *xp3_read_resource(Xp3Ctx *c, const char *href, size_t *out_len)
{
    if (strchr(href, '#')) xp3_raise(c, "FOUT1170", "the URI \"%s\" has a fragment identifier", href);
    for (const char *p = href; *p; p++)
    {
        if (*p == '%' && !(isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])))
        {
            xp3_raise(c, "FOUT1170", "\"%s\" is not a valid URI", href);
        }
    }
    const char *file = NULL;
    for (size_t i = 0; i < c->num_resources; i++)
    {
        if (!strcmp(c->resources[i].uri, href)) file = c->resources[i].file;
    }
    if (!file)
    {
        const char *colon = strchr(href, ':');
        const char *slash = strchr(href, '/');
        bool scheme = colon && (!slash || colon < slash) && colon > href;
        if (!scheme) file = href;
        else if (!strncmp(href, "file://", 7)) file = href + 7;
        else if (!strncmp(href, "file:", 5)) file = href + 5;
        else xp3_raise(c, "FOUT1170", "the resource \"%s\" cannot be read, only local files can be read", href);
        if (!file[0]) xp3_raise(c, "FOUT1170", "the resource \"%s\" cannot be read", href);
    }
    if (!xmq_permits_reading(c->permissions, XMQ_READ_DOCUMENT, file)) xp3_raise(c, "FOUT1170", XP3_REFUSED, "resource", href);
    FILE *in = fopen(file, "rb");
    if (!in) xp3_raise(c, "FOUT1170", "the resource \"%s\" cannot be read", href);
    Xp3StrBuf raw = { NULL, 0, 0 };
    xp3_sb_add(c, &raw, "", 0);
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) xp3_sb_add(c, &raw, buf, n);
    bool err = ferror(in);
    fclose(in);
    if (err) xp3_raise(c, "FOUT1170", "the resource \"%s\" cannot be read", href);
    const unsigned char *s = (const unsigned char*)raw.s;
    size_t len = raw.n;
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    size_t i = 0;
    int unit = 1;
    bool big = false;
    if (len >= 4 && !memcmp(s, "\x00\x00\xFE\xFF", 4)) { unit = 4; big = true; i = 4; }
    else if (len >= 4 && !memcmp(s, "\xFF\xFE\x00\x00", 4)) { unit = 4; i = 4; }
    else if (len >= 2 && !memcmp(s, "\xFE\xFF", 2)) { unit = 2; big = true; i = 2; }
    else if (len >= 2 && !memcmp(s, "\xFF\xFE", 2)) { unit = 2; i = 2; }
    else if (len >= 3 && !memcmp(s, "\xEF\xBB\xBF", 3)) i = 3;
    while (i < len)
    {
        uint32_t cp;
        if (unit == 4)
        {
            if (len - i < 4) xp3_raise(c, "FOUT1190", "the resource \"%s\" is not valid UTF-32", href);
            cp = big ? ((uint32_t)s[i] << 24 | (uint32_t)s[i+1] << 16 | (uint32_t)s[i+2] << 8 | s[i+3])
                     : ((uint32_t)s[i+3] << 24 | (uint32_t)s[i+2] << 16 | (uint32_t)s[i+1] << 8 | s[i]);
            i += 4;
        }
        else if (unit == 2)
        {
            if (len - i < 2) xp3_raise(c, "FOUT1190", "the resource \"%s\" is not valid UTF-16", href);
            cp = big ? ((uint32_t)s[i] << 8 | s[i+1]) : ((uint32_t)s[i+1] << 8 | s[i]);
            i += 2;
            if (cp >= 0xD800 && cp <= 0xDBFF && len - i >= 2)
            {
                uint32_t lo = big ? ((uint32_t)s[i] << 8 | s[i+1]) : ((uint32_t)s[i+1] << 8 | s[i]);
                if (lo >= 0xDC00 && lo <= 0xDFFF)
                {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    i += 2;
                }
            }
        }
        else
        {
            size_t k = xp3_utf8_decode(s + i, len - i, &cp);
            if (!k) xp3_raise(c, "FOUT1190", "the resource \"%s\" is not valid UTF-8", href);
            i += k;
        }
        if (cp > 0x10FFFF) xp3_raise(c, "FOUT1190", "the resource \"%s\" cannot be decoded", href);
        if (!xp3_is_xml_char(cp) && cp <= 0xFFFF)
        {
            char e[16];
            snprintf(e, sizeof(e), "\\u%04X", (unsigned)cp);
            xp3_sb_str(c, &b, e);
        }
        else xp3_sb_char(c, &b, cp);
    }
    *out_len = b.n;
    return b.s;
}

// xml-to-json //////////////////////////////////////////////////////////////////////////

static const char *xp3_json_kinds[] = { "map", "array", "string", "number", "boolean", "null", NULL };

static int xp3_json_kind_of(XMQNode *e)
{
    const char *uri = xml_node_ns_uri(e);
    if (xml_node_kind(e) != XML_DOM_ELEMENT || !uri || strcmp(uri, XP3_FN_NS)) return -1;
    for (int i = 0; xp3_json_kinds[i]; i++) if (!strcmp(xml_node_name(e), xp3_json_kinds[i])) return i;
    return -1;
}

/** An xs:boolean in the lexical space, whitespace collapsed: 1 true, 0 false, -1 invalid. */
static int xp3_xsd_boolean(Xp3Ctx *c, const char *s)
{
    const char *t = xp3_trim(c, s);
    if (!strcmp(t, "true") || !strcmp(t, "1")) return 1;
    if (!strcmp(t, "false") || !strcmp(t, "0")) return 0;
    return -1;
}

/** Check the JSON escapes of an escaped string or key, FOJS0007 for an invalid one. Returns
    the text with the escapes decoded, for comparing keys. */
static const char *xp3_check_escapes(Xp3Ctx *c, const char *s)
{
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    const char *end = s + strlen(s);
    for (const char *p = s; p < end; )
    {
        if (*p == '\\')
        {
            char e = p[1];
            bool ok = e && strchr("\"\\/bfnrtu", e);
            if (e == 'u')
            {
                for (int k = 2; k < 6 && ok; k++) ok = isxdigit((unsigned char)p[k]) != 0;
            }
            if (!ok) xp3_raise(c, "FOJS0007", "the escaped string \"%s\" has an invalid JSON escape", s);
        }
        uint32_t cp;
        bool esc;
        size_t n = xp3_json_string_char(p, end, &cp, &esc);
        // \u0000 would end the string, it becomes a number that no character has.
        xp3_sb_char(c, &b, cp ? cp : 0x1FFFFF);
        p += n;
    }
    return b.s;
}

/** Append a string of xml-to-json in quotes: escaped means that its JSON escapes are kept. */
static void xp3_json_quote_x2j(Xp3Ctx *c, Xp3StrBuf *b, const char *s, bool escaped)
{
    xp3_sb_str(c, b, "\"");
    for (const char *p = s; *p; )
    {
        if (escaped && *p == '\\')
        {
            size_t n = p[1] == 'u' ? 6 : 2;
            xp3_sb_add(c, b, p, n);
            p += n;
            continue;
        }
        const char *q = p;
        int cp = xp3_next_char(&p);
        switch (cp)
        {
        case '"': xp3_sb_str(c, b, "\\\""); break;
        case '\\': xp3_sb_str(c, b, "\\\\"); break;
        case 8: xp3_sb_str(c, b, "\\b"); break;
        case 12: xp3_sb_str(c, b, "\\f"); break;
        case 10: xp3_sb_str(c, b, "\\n"); break;
        case 13: xp3_sb_str(c, b, "\\r"); break;
        case 9: xp3_sb_str(c, b, "\\t"); break;
        case '/':
            // The solidus is escaped also in an unescaped string (F&O bug 29665).
            xp3_sb_str(c, b, "\\/");
            break;
        default:
            if ((cp >= 1 && cp <= 31) || (cp >= 127 && cp <= 159))
            {
                char u[16];
                snprintf(u, sizeof(u), "\\u%04X", (unsigned)cp);
                xp3_sb_str(c, b, u);
            }
            else xp3_sb_add(c, b, q, (size_t)(p - q));
        }
    }
    xp3_sb_str(c, b, "\"");
}

/** The text content of a string, number, boolean or null element: no element children
    (FOJS0006), comments and processing instructions are skipped. */
static const char *xp3_x2j_text(Xp3Ctx *c, XMQNode *e)
{
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    for (XMQNode *k = xp3_first_child(e); k; k = xp3_next_sibling(k))
    {
        XmlNodeKind kind = xml_node_kind(k);
        if (kind == XML_DOM_ELEMENT) xp3_raise(c, "FOJS0006", "the %s element of fn:xml-to-json cannot have element children", xml_node_name(e));
        if (kind == XML_DOM_TEXT || kind == XML_DOM_CDATA) xp3_sb_str(c, &b, xp3_string_value(c, k));
    }
    return b.s;
}

static void xp3_x2j(Xp3Ctx *c, Xp3StrBuf *b, XMQNode *e, int parent, size_t depth)
{
    if (depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the input of fn:xml-to-json is nested deeper than %d levels", XP3_MAX_DEPTH);
    int kind = xp3_json_kind_of(e);
    if (kind < 0)
    {
        xp3_raise(c, "FOJS0006", "the element %s is not an element of the XML representation of JSON", xml_node_name(e));
    }
    const char *name = xml_node_name(e);
    // The attributes: key and escaped-key in a map (or on the outermost element), escaped on
    // a string, no others in no namespace or the fn namespace.
    bool escaped = false;
    for (XMQAttr *at = xml_node_first_attr(e); at; at = xml_attr_next(at))
    {
        XMQNode *an = xml_attr_node(at);
        const char *auri = xml_node_ns_uri(an);
        const char *aname = xml_node_name(an);
        if (auri && auri[0] && strcmp(auri, XP3_FN_NS)) continue;
        bool ok = false;
        if (!auri || !auri[0])
        {
            if (!strcmp(aname, "key")) ok = parent != 2;
            else if (!strcmp(aname, "escaped-key")) ok = parent != 2 && xp3_xsd_boolean(c, xp3_string_value(c, an)) >= 0;
            else if (!strcmp(aname, "escaped") && kind == 2)
            {
                int v = xp3_xsd_boolean(c, xp3_string_value(c, an));
                ok = v >= 0;
                escaped = v == 1;
            }
        }
        if (!ok) xp3_raise(c, "FOJS0006", "the attribute %s is not allowed on the %s element of fn:xml-to-json", aname, name);
    }
    if (parent == 1 && !xml_node_get_attr(e, "key", NULL))
    {
        xp3_raise(c, "FOJS0006", "the %s element in a map of fn:xml-to-json needs a key attribute", name);
    }
    if (kind == 0 || kind == 1)
    {
        xp3_sb_str(c, b, kind == 0 ? "{" : "[");
        Xp3Map *keys = kind == 0 ? xp3_map_new(c) : NULL;
        bool first = true;
        for (XMQNode *k = xp3_first_child(e); k; k = xp3_next_sibling(k))
        {
            XmlNodeKind nk = xml_node_kind(k);
            if (nk == XML_DOM_COMMENT || nk == XML_DOM_PI) continue;
            if (nk == XML_DOM_TEXT || nk == XML_DOM_CDATA)
            {
                if (!xp3_is_ws_string(xp3_string_value(c, k))) xp3_raise(c, "FOJS0006", "the %s element of fn:xml-to-json cannot contain text", name);
                continue;
            }
            if (!first) xp3_sb_str(c, b, ",");
            first = false;
            if (kind == 0)
            {
                XMQAttr *ka = xml_node_get_attr(k, "key", NULL);
                const char *key = ka ? xp3_string_value(c, xml_attr_node(ka)) : "";
                XMQAttr *ea = xml_node_get_attr(k, "escaped-key", NULL);
                bool key_escaped = ea && xp3_xsd_boolean(c, xp3_string_value(c, xml_attr_node(ea))) == 1;
                const char *normal = key_escaped ? xp3_check_escapes(c, key) : key;
                Xp3Item nk_item = xp3_string_item(XP3_STRING, normal);
                if (xp3_map_find(c, keys, nk_item))
                {
                    xp3_raise(c, "FOJS0006", "the map of fn:xml-to-json has the key \"%s\" twice", key);
                }
                xp3_map_set(c, keys, nk_item, xp3_empty());
                xp3_json_quote_x2j(c, b, key, key_escaped);
                xp3_sb_str(c, b, ":");
            }
            xp3_x2j(c, b, k, kind == 0 ? 1 : 2, depth + 1);
        }
        xp3_sb_str(c, b, kind == 0 ? "}" : "]");
        return;
    }
    const char *text = xp3_x2j_text(c, e);
    switch (kind)
    {
    case 2:
        if (escaped) xp3_check_escapes(c, text);
        xp3_json_quote_x2j(c, b, text, escaped);
        break;
    case 3:
    {
        double d;
        if (!xp3_parse_double(c, xp3_trim(c, text), &d) || isinf(d) || isnan(d))
        {
            xp3_raise(c, "FOJS0006", "the number element of fn:xml-to-json holds \"%s\", which is not a finite xs:double", text);
        }
        xp3_sb_str(c, b, xp3_double_to_string(c, d, false));
        break;
    }
    case 4:
    {
        int v = xp3_xsd_boolean(c, text);
        if (v < 0) xp3_raise(c, "FOJS0006", "the boolean element of fn:xml-to-json holds \"%s\", which is not an xs:boolean", text);
        xp3_sb_str(c, b, v ? "true" : "false");
        break;
    }
    default:
        for (XMQNode *k = xp3_first_child(e); k; k = xp3_next_sibling(k))
        {
            XmlNodeKind nk = xml_node_kind(k);
            if (nk != XML_DOM_COMMENT && nk != XML_DOM_PI) xp3_raise(c, "FOJS0006", "the null element of fn:xml-to-json must be empty%s", "");
        }
        xp3_sb_str(c, b, "null");
    }
}

// serialize ////////////////////////////////////////////////////////////////////////////

// The methods after those of xml_xpath31_serialize.
#define XP3_SER_JSON 10
#define XP3_SER_ADAPTIVE 11

typedef struct
{
    Xp3SerParams ser;
    int method;                 // Xp3SerMethod, XP3_SER_JSON or XP3_SER_ADAPTIVE.
    const char *item_separator; // NULL when absent.
    bool allow_duplicate_names;
    int json_node_method;       // Xp3SerMethod
} Xp3SerOptions;

static const char *xp3_ser_param_names[] =
{
    "allow-duplicate-names", "byte-order-mark", "cdata-section-elements", "doctype-public",
    "doctype-system", "encoding", "escape-uri-attributes", "html-version", "include-content-type",
    "indent", "item-separator", "json-node-output-method", "media-type", "method",
    "normalization-form", "omit-xml-declaration", "standalone", "suppress-indentation",
    "undeclare-prefixes", "use-character-maps", "version", NULL
};

static bool xp3_ser_param_known(const char *name)
{
    for (size_t i = 0; xp3_ser_param_names[i]; i++) if (!strcmp(name, xp3_ser_param_names[i])) return true;
    return false;
}

/** The method of a method or json-node-output-method parameter, -1 when unknown. */
static int xp3_ser_method_named(const char *name, bool json_node)
{
    static const char *names[] = { "xml", "xhtml", "html", "text" };
    for (int i = 0; i < 4; i++) if (!strcmp(name, names[i])) return i;
    if (!json_node && !strcmp(name, "json")) return XP3_SER_JSON;
    if (!json_node && !strcmp(name, "adaptive")) return XP3_SER_ADAPTIVE;
    return -1;
}

/** Set a parameter from the map of fn:serialize. */
static void xp3_ser_param_from_map(Xp3Ctx *c, Xp3SerOptions *o, Xp3Map *m, const char *name)
{
    Xp3SerParams *p = &o->ser;
    const char *fn = "serialize";
    Xp3Seq *v = xp3_option(c, m, name);
    if (!v) return;
    const char *what = xp3_option_what(c, name, fn);
    if (!strcmp(name, "allow-duplicate-names")) o->allow_duplicate_names = xp3_option_boolean(c, m, name, true, false, fn);
    else if (!strcmp(name, "byte-order-mark")) p->byte_order_mark = xp3_option_boolean(c, m, name, true, false, fn);
    else if (!strcmp(name, "escape-uri-attributes")) p->escape_uri_attributes = xp3_option_boolean(c, m, name, true, true, fn);
    else if (!strcmp(name, "include-content-type")) p->include_content_type = xp3_option_boolean(c, m, name, true, true, fn);
    else if (!strcmp(name, "indent")) p->indent = xp3_option_boolean(c, m, name, true, false, fn);
    else if (!strcmp(name, "omit-xml-declaration")) p->omit_xml_declaration = xp3_option_boolean(c, m, name, true, true, fn);
    else if (!strcmp(name, "undeclare-prefixes")) p->undeclare_prefixes = xp3_option_boolean(c, m, name, true, false, fn);
    else if (!strcmp(name, "standalone"))
    {
        Xp3Seq s = xp3_coerce(c, *v, xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_BOOLEAN, '?'), what);
        p->standalone = s.n ? (s.it[0].v.b ? 1 : 0) : -1;
    }
    else if (!strcmp(name, "doctype-public") || !strcmp(name, "doctype-system"))
    {
        const char *s = xp3_option_string(c, m, name, true, fn);
        if (s && !s[0]) s = NULL;
        if (name[8] == 'p') p->doctype_public = s;
        else p->doctype_system = s;
    }
    else if (!strcmp(name, "encoding")) { const char *s = xp3_option_string(c, m, name, true, fn); if (s) p->encoding = s; }
    else if (!strcmp(name, "media-type")) p->media_type = xp3_option_string(c, m, name, true, fn);
    else if (!strcmp(name, "normalization-form")) p->normalization_form = xp3_option_string(c, m, name, true, fn);
    else if (!strcmp(name, "version")) { const char *s = xp3_option_string(c, m, name, true, fn); if (s) p->version = s; }
    else if (!strcmp(name, "item-separator")) o->item_separator = xp3_option_string(c, m, name, true, fn);
    else if (!strcmp(name, "html-version"))
    {
        Xp3Seq s = xp3_coerce(c, *v, xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_DECIMAL, '?'), what);
        if (s.n) p->html_version = xp3_numeric_value(s.it[0]);
    }
    else if (!strcmp(name, "method") || !strcmp(name, "json-node-output-method"))
    {
        bool json_node = name[0] == 'j';
        Xp3Seq s = xp3_atomize(c, *v);
        if (s.n == 0) return;
        if (s.n > 1) xp3_raise(c, "XPTY0004", "the %s is a sequence of %zu items", what, s.n);
        Xp3Item it = s.it[0];
        int method = -1;
        if (it.t == XP3_QNAME)
        {
            xp3_raise(c, "SEPM0016", "the %s Q{%s}%s is not a supported serialization method", what, it.v.q.uri ? it.v.q.uri : "", it.v.q.local);
        }
        if (!xp3_is_stringlike(it.t)) xp3_raise(c, "XPTY0004", "the %s is an xs:string or xs:QName, not %s", what, xp3_type_name(it.t));
        method = xp3_ser_method_named(it.v.s, json_node);
        if (method < 0) xp3_raise(c, "SEPM0016", "\"%s\" is not a valid %s", it.v.s, what);
        if (json_node) o->json_node_method = method;
        else o->method = method;
    }
    else if (!strcmp(name, "cdata-section-elements") || !strcmp(name, "suppress-indentation"))
    {
        Xp3Seq s = xp3_coerce(c, *v, xp3_new_seqtype(c, XP3_ST_ATOMIC, XP3_QNAME, '*'), what);
        Xp3SerName *names = (Xp3SerName*)xp3_alloc(c, (s.n ? s.n : 1) * sizeof(Xp3SerName));
        for (size_t i = 0; i < s.n; i++)
        {
            names[i].uri = s.it[i].v.q.uri;
            names[i].local = s.it[i].v.q.local;
        }
        if (name[0] == 'c') { p->cdata = names; p->num_cdata = s.n; }
        else { p->suppress = names; p->num_suppress = s.n; }
    }
    else if (!strcmp(name, "use-character-maps"))
    {
        if (v->n == 0) return;
        if (v->n > 1 || v->it[0].t != XP3_MAP) xp3_raise(c, "XPTY0004", "the %s is a map(xs:string, xs:string)", what);
        Xp3Map *cm = v->it[0].v.map;
        Xp3SerCharMap *maps = (Xp3SerCharMap*)xp3_alloc(c, (cm->n ? cm->n : 1) * sizeof(Xp3SerCharMap));
        Xp3MapEntry **es = xp3_map_entries(c, cm);
        for (size_t i = 0; i < cm->n; i++)
        {
            Xp3Item k = es[i]->key;
            Xp3Seq val = es[i]->value;
            if (!xp3_derives_from(k.t, XP3_STRING)) xp3_raise(c, "XPTY0004", "a key of the %s is %s, not an xs:string", what, xp3_type_name(k.t));
            if (val.n != 1 || !xp3_derives_from(val.it[0].t, XP3_STRING))
            {
                xp3_raise(c, "XPTY0004", "the value of \"%s\" in the %s is not one xs:string", k.v.s, what);
            }
            if (xp3_utf8_length(k.v.s) != 1) xp3_raise(c, "SEPM0016", "the key \"%s\" of the %s is not one character", k.v.s, what);
            const char *kp = k.v.s;
            maps[i].ch = (uint32_t)xp3_next_char(&kp);
            maps[i].str = val.it[0].v.s;
        }
        p->maps = maps;
        p->num_maps = cm->n;
    }
}

/** A yes-no value of a serialization-parameters element: 1, 0, or -1 when invalid. */
static int xp3_ser_yes_no(Xp3Ctx *c, const char *s)
{
    const char *t = xp3_trim(c, s);
    if (!strcmp(t, "yes") || !strcmp(t, "true") || !strcmp(t, "1")) return 1;
    if (!strcmp(t, "no") || !strcmp(t, "false") || !strcmp(t, "0")) return 0;
    return -1;
}

/** Resolve a QName of a value attribute with the namespaces of the element e; with
    use_default an unprefixed name is in the default namespace. */
static bool xp3_ser_resolve_qname(Xp3Ctx *c, XMQNode *e, const char *s, bool use_default, Xp3SerName *out)
{
    const char *colon = strchr(s, ':');
    const char *prefix = colon ? xp3_strndup(c, s, (size_t)(colon - s)) : NULL;
    const char *local = colon ? colon + 1 : s;
    if (!xp3_is_name(local, false, false) || (prefix && !xp3_is_name(prefix, false, false))) return false;
    out->local = local;
    out->uri = NULL;
    if (prefix || use_default)
    {
        XmlNs *ns = xml_ns_lookup_prefix(e, prefix);
        if (prefix && (!ns || !xml_ns_uri(ns) || !xml_ns_uri(ns)[0])) return false;
        if (ns && xml_ns_uri(ns) && xml_ns_uri(ns)[0]) out->uri = xml_ns_uri(ns);
    }
    return true;
}

/** The value attribute of a parameter element, the only attribute in no namespace it may
    have, and no element children (SEPM0017). */
static const char *xp3_ser_param_value(Xp3Ctx *c, XMQNode *e, const char *name)
{
    const char *value = NULL;
    for (XMQAttr *at = xml_node_first_attr(e); at; at = xml_attr_next(at))
    {
        XMQNode *an = xml_attr_node(at);
        const char *uri = xml_node_ns_uri(an);
        if (uri && uri[0]) continue;
        if (strcmp(xml_node_name(an), "value")) xp3_raise(c, "SEPM0017", "the parameter element %s has the attribute %s", name, xml_node_name(an));
        value = xp3_string_value(c, an);
    }
    for (XMQNode *k = xp3_first_child(e); k; k = xp3_next_sibling(k))
    {
        if (xml_node_kind(k) == XML_DOM_ELEMENT) xp3_raise(c, "SEPM0017", "the parameter element %s has an element child", name);
    }
    if (!value) xp3_raise(c, "SEPM0017", "the parameter element %s has no value attribute", name);
    return value;
}

static void xp3_ser_character_maps(Xp3Ctx *c, Xp3SerOptions *o, XMQNode *e)
{
    for (XMQAttr *at = xml_node_first_attr(e); at; at = xml_attr_next(at))
    {
        const char *uri = xml_node_ns_uri(xml_attr_node(at));
        if (!uri || !uri[0]) xp3_raise(c, "SEPM0017", "the use-character-maps element cannot have the attribute %s", xml_attr_name(at));
    }
    size_t n = 0;
    for (XMQNode *k = xp3_first_child(e); k; k = xp3_next_sibling(k)) if (xml_node_kind(k) == XML_DOM_ELEMENT) n++;
    Xp3SerCharMap *maps = (Xp3SerCharMap*)xp3_alloc(c, (n ? n : 1) * sizeof(Xp3SerCharMap));
    size_t num = 0;
    for (XMQNode *k = xp3_first_child(e); k; k = xp3_next_sibling(k))
    {
        XmlNodeKind kind = xml_node_kind(k);
        if (kind == XML_DOM_TEXT || kind == XML_DOM_CDATA)
        {
            if (!xp3_is_ws_string(xp3_string_value(c, k))) xp3_raise(c, "SEPM0017", "the use-character-maps element contains text%s", "");
            continue;
        }
        if (kind != XML_DOM_ELEMENT) continue;
        const char *uri = xml_node_ns_uri(k);
        if (!uri || strcmp(uri, XP3_OUTPUT_NS) || strcmp(xml_node_name(k), "character-map"))
        {
            xp3_raise(c, "SEPM0017", "the use-character-maps element cannot contain the element %s", xml_node_name(k));
        }
        const char *ch = NULL, *str = NULL;
        for (XMQAttr *at = xml_node_first_attr(k); at; at = xml_attr_next(at))
        {
            XMQNode *an = xml_attr_node(at);
            const char *auri = xml_node_ns_uri(an);
            if (auri && auri[0]) continue;
            if (!strcmp(xml_node_name(an), "character")) ch = xp3_string_value(c, an);
            else if (!strcmp(xml_node_name(an), "map-string")) str = xp3_string_value(c, an);
            else xp3_raise(c, "SEPM0017", "the character-map element cannot have the attribute %s", xml_node_name(an));
        }
        if (!ch || !str || xp3_utf8_length(ch) != 1) xp3_raise(c, "SEPM0017", "a character-map element needs a character of one character and a map-string%s", "");
        const char *cp = ch;
        uint32_t code = (uint32_t)xp3_next_char(&cp);
        for (size_t i = 0; i < num; i++)
        {
            if (maps[i].ch == code) xp3_raise(c, "SEPM0018", "the character \"%s\" has two character maps", ch);
        }
        maps[num].ch = code;
        maps[num].str = str;
        num++;
    }
    o->ser.maps = maps;
    o->ser.num_maps = num;
}

/** Set the parameters from an output:serialization-parameters element (Serialization 3.1
    section 3.1): SEPM0017 for an element that is not valid, SEPM0019 for a parameter given
    twice. */
static void xp3_ser_params_from_element(Xp3Ctx *c, Xp3SerOptions *o, XMQNode *root)
{
    Xp3SerParams *p = &o->ser;
    for (XMQAttr *at = xml_node_first_attr(root); at; at = xml_attr_next(at))
    {
        const char *uri = xml_node_ns_uri(xml_attr_node(at));
        if (!uri || !uri[0]) xp3_raise(c, "SEPM0017", "the serialization-parameters element cannot have the attribute %s", xml_attr_name(at));
    }
    for (XMQNode *e = xp3_first_child(root); e; e = xp3_next_sibling(e))
    {
        XmlNodeKind kind = xml_node_kind(e);
        if (kind == XML_DOM_TEXT || kind == XML_DOM_CDATA)
        {
            if (!xp3_is_ws_string(xp3_string_value(c, e))) xp3_raise(c, "SEPM0017", "the serialization-parameters element contains text%s", "");
            continue;
        }
        if (kind != XML_DOM_ELEMENT) continue;
        const char *uri = xml_node_ns_uri(e);
        const char *name = xml_node_name(e);
        for (XMQNode *prev = xp3_first_child(root); prev != e; prev = xp3_next_sibling(prev))
        {
            if (xml_node_kind(prev) != XML_DOM_ELEMENT || strcmp(xml_node_name(prev), name)) continue;
            const char *pu = xml_node_ns_uri(prev);
            if (xp3_same_uri(pu && pu[0] ? pu : NULL, uri && uri[0] ? uri : NULL))
            {
                xp3_raise(c, "SEPM0019", "the serialization parameter %s is given twice", name);
            }
        }
        if (!uri || !uri[0]) xp3_raise(c, "SEPM0017", "the serialization parameter %s is in no namespace", name);
        if (strcmp(uri, XP3_OUTPUT_NS)) continue;
        if (!xp3_ser_param_known(name)) xp3_raise(c, "SEPM0017", "there is no serialization parameter %s", name);
        if (!strcmp(name, "use-character-maps"))
        {
            xp3_ser_character_maps(c, o, e);
            continue;
        }
        const char *value = xp3_ser_param_value(c, e, name);
        int yn = xp3_ser_yes_no(c, value);
        bool yes_no = true;
        if (!strcmp(name, "allow-duplicate-names")) o->allow_duplicate_names = yn == 1;
        else if (!strcmp(name, "byte-order-mark")) p->byte_order_mark = yn == 1;
        else if (!strcmp(name, "escape-uri-attributes")) p->escape_uri_attributes = yn == 1;
        else if (!strcmp(name, "include-content-type")) p->include_content_type = yn == 1;
        else if (!strcmp(name, "indent")) p->indent = yn == 1;
        else if (!strcmp(name, "omit-xml-declaration")) p->omit_xml_declaration = yn == 1;
        else if (!strcmp(name, "undeclare-prefixes")) p->undeclare_prefixes = yn == 1;
        else
        {
            yes_no = false;
            if (!strcmp(name, "standalone"))
            {
                if (!strcmp(xp3_trim(c, value), "omit")) p->standalone = -1;
                else if (yn < 0) xp3_raise(c, "SEPM0017", "\"%s\" is not a valid value of standalone", value);
                else p->standalone = yn;
            }
            else if (!strcmp(name, "doctype-public")) p->doctype_public = value[0] ? value : NULL;
            else if (!strcmp(name, "doctype-system")) p->doctype_system = value[0] ? value : NULL;
            else if (!strcmp(name, "encoding")) p->encoding = xp3_trim(c, value);
            else if (!strcmp(name, "media-type")) p->media_type = value;
            else if (!strcmp(name, "normalization-form")) p->normalization_form = xp3_trim(c, value);
            else if (!strcmp(name, "version")) p->version = value;
            else if (!strcmp(name, "item-separator")) o->item_separator = value;
            else if (!strcmp(name, "html-version"))
            {
                Xp3Item d;
                if (xp3_cast_atomic(c, xp3_string_item(XP3_STRING, value), XP3_DECIMAL, &d))
                {
                    xp3_raise(c, "SEPM0017", "\"%s\" is not a valid html-version", value);
                }
                p->html_version = xp3_numeric_value(d);
            }
            else if (!strcmp(name, "method") || !strcmp(name, "json-node-output-method"))
            {
                bool json_node = name[0] == 'j';
                const char *t = xp3_trim(c, value);
                Xp3SerName q;
                if (strchr(t, ':'))
                {
                    if (!xp3_ser_resolve_qname(c, e, t, false, &q)) xp3_raise(c, "SEPM0017", "\"%s\" is not a valid %s", value, name);
                    xp3_raise(c, "SEPM0016", "the %s %s is not a supported serialization method", name, t);
                }
                int method = xp3_ser_method_named(t, json_node);
                if (method < 0) xp3_raise(c, "SEPM0017", "\"%s\" is not a valid %s", value, name);
                if (json_node) o->json_node_method = method;
                else o->method = method;
            }
            else if (!strcmp(name, "cdata-section-elements") || !strcmp(name, "suppress-indentation"))
            {
                Xp3Seq tokens = xp3_tokens(c, xp3_seq1(c, xp3_string_item(XP3_STRING, value)));
                Xp3SerName *names = (Xp3SerName*)xp3_alloc(c, (tokens.n ? tokens.n : 1) * sizeof(Xp3SerName));
                for (size_t i = 0; i < tokens.n; i++)
                {
                    if (!xp3_ser_resolve_qname(c, e, tokens.it[i].v.s, true, &names[i]))
                    {
                        xp3_raise(c, "SEPM0017", "\"%s\" is not a valid QName of %s", tokens.it[i].v.s, name);
                    }
                }
                if (name[0] == 'c') { p->cdata = names; p->num_cdata = tokens.n; }
                else { p->suppress = names; p->num_suppress = tokens.n; }
            }
        }
        if (yes_no && yn < 0) xp3_raise(c, "SEPM0017", "\"%s\" is not a valid value of %s", value, name);
    }
}

/** The parameters of fn:serialize: argument 1 is an output:serialization-parameters
    element, a map, or empty. */
static void xp3_ser_options(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f, Xp3SerOptions *o)
{
    memset(o, 0, sizeof(*o));
    xp3_ser_defaults(&o->ser);
    o->method = XP3_SER_XML;
    o->json_node_method = XP3_SER_XML;
    if (a->num_kids < 2) return;
    Xp3Seq s = xp3_eval(c, a->kids[1], f);
    if (s.n == 0) return;
    if (s.n > 1) xp3_raise(c, "XPTY0004", "the parameters of fn:serialize are one element or map, not %zu items", s.n);
    Xp3Item it = s.it[0];
    if (it.t == XP3_MAP)
    {
        for (size_t i = 0; xp3_ser_param_names[i]; i++) xp3_ser_param_from_map(c, o, it.v.map, xp3_ser_param_names[i]);
        return;
    }
    if (it.t == XP3_NODE && xml_node_kind(it.v.n) == XML_DOM_ELEMENT && !strcmp(xml_node_name(it.v.n), "serialization-parameters") &&
        xml_node_ns_uri(it.v.n) && !strcmp(xml_node_ns_uri(it.v.n), XP3_OUTPUT_NS))
    {
        xp3_ser_params_from_element(c, o, it.v.n);
        return;
    }
    xp3_raise(c, "XPTY0004", "the parameters of fn:serialize are an output:serialization-parameters element or a map, not %s",
              it.t == XP3_NODE ? "this node" : xp3_type_name(it.t));
}

/** Serialize nodes and strings with the xml, xhtml, html or text method. */
static const char *xp3_ser_run(Xp3Ctx *c, const Xp3SerParams *p, const Xp3SerItem *items, size_t n)
{
    char code[16], error[512];
    char *r = xp3_ser_serialize(p, items, n, code, error, sizeof(error));
    if (!r) xp3_raise(c, code, "%s", error);
    const char *s = xp3_strdup(c, r);
    free(r);
    return s;
}

/** Append s with the character maps applied, as the text method writes it. */
static void xp3_ser_mapped(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerParams *p, const char *s)
{
    for (const char *q = s; *q; )
    {
        const char *start = q;
        int cp = xp3_next_char(&q);
        const char *m = xp3_ser_char_map(p, (uint32_t)cp);
        if (m) xp3_sb_str(c, b, m);
        else xp3_sb_add(c, b, start, (size_t)(q - start));
    }
}

/** A string of the json method: the character maps, then the JSON escapes. A character
    that the encoding cannot represent is escaped too. */
static void xp3_ser_json_string(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerParams *p, const char *s, uint32_t max_cp)
{
    xp3_sb_str(c, b, "\"");
    for (const char *q = s; *q; )
    {
        const char *start = q;
        uint32_t cp = (uint32_t)xp3_next_char(&q);
        const char *m = xp3_ser_char_map(p, cp);
        const char *esc = cp == '"' ? "\\\"" : cp == '\\' ? "\\\\" : cp == '/' ? "\\/" : cp == 8 ? "\\b" : cp == 12 ? "\\f" :
            cp == 10 ? "\\n" : cp == 13 ? "\\r" : cp == 9 ? "\\t" : NULL;
        char u[16];
        if (m) xp3_sb_str(c, b, m);
        else if (esc) xp3_sb_str(c, b, esc);
        else if ((cp >= 1 && cp <= 31) || (cp >= 127 && cp <= 159) || cp > max_cp)
        {
            if (cp > 0xFFFF) snprintf(u, sizeof(u), "\\u%04X\\u%04X", (unsigned)(0xD800 + ((cp - 0x10000) >> 10)), (unsigned)(0xDC00 + ((cp - 0x10000) & 0x3FF)));
            else snprintf(u, sizeof(u), "\\u%04X", (unsigned)cp);
            xp3_sb_str(c, b, u);
        }
        else xp3_sb_add(c, b, start, (size_t)(q - start));
    }
    xp3_sb_str(c, b, "\"");
}

static void xp3_ser_json_value(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerOptions *o, Xp3Seq s, size_t level, uint32_t max_cp);

static void xp3_ser_json_newline(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerOptions *o, size_t level)
{
    if (!o->ser.indent) return;
    xp3_sb_str(c, b, "\n");
    for (size_t i = 0; i < level; i++) xp3_sb_str(c, b, "  ");
}

static void xp3_ser_json_item(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerOptions *o, Xp3Item it, size_t level, uint32_t max_cp)
{
    if (level > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the value of fn:serialize is nested deeper than %d levels", XP3_MAX_DEPTH);
    if (it.t == XP3_MAP)
    {
        Xp3Map *m = it.v.map;
        Xp3Map *names = xp3_map_new(c);
        Xp3MapEntry **es = xp3_map_entries(c, m);
        xp3_sb_str(c, b, "{");
        for (size_t i = 0; i < m->n; i++)
        {
            const char *key = xp3_to_string(c, es[i]->key);
            Xp3Item k = xp3_string_item(XP3_STRING, key);
            if (xp3_map_find(c, names, k) && !o->allow_duplicate_names)
            {
                xp3_raise(c, "SERE0022", "two keys of the map have the string value \"%s\"", key);
            }
            xp3_map_set(c, names, k, xp3_empty());
            if (i) xp3_sb_str(c, b, ",");
            xp3_ser_json_newline(c, b, o, level + 1);
            xp3_ser_json_string(c, b, &o->ser, key, max_cp);
            xp3_sb_str(c, b, o->ser.indent ? ": " : ":");
            xp3_ser_json_value(c, b, o, es[i]->value, level + 1, max_cp);
        }
        if (m->n) xp3_ser_json_newline(c, b, o, level);
        xp3_sb_str(c, b, "}");
    }
    else if (it.t == XP3_ARRAY)
    {
        Xp3Array *arr = it.v.arr;
        xp3_sb_str(c, b, "[");
        for (size_t i = 0; i < arr->n; i++)
        {
            if (i) xp3_sb_str(c, b, ",");
            xp3_ser_json_newline(c, b, o, level + 1);
            xp3_ser_json_value(c, b, o, arr->m[i], level + 1, max_cp);
        }
        if (arr->n) xp3_ser_json_newline(c, b, o, level);
        xp3_sb_str(c, b, "]");
    }
    else if (it.t == XP3_FUNCTION) xp3_raise(c, "SERE0021", "the json method cannot serialize a function%s", "");
    else if (it.t == XP3_NODE)
    {
        if (xp3_is_attr_or_ns(it.v.n)) xp3_raise(c, "SENR0001", "an attribute or namespace node cannot be serialized%s", "");
        Xp3SerParams np;
        xp3_ser_defaults(&np);
        np.method = o->json_node_method;
        Xp3SerItem item = { it.v.n, NULL };
        xp3_ser_json_string(c, b, &o->ser, xp3_ser_run(c, &np, &item, 1), max_cp);
    }
    else if (it.t == XP3_BOOLEAN) xp3_sb_str(c, b, it.v.b ? "true" : "false");
    else if (xp3_is_numeric(it.t))
    {
        if ((it.t == XP3_DOUBLE || it.t == XP3_FLOAT) && (isnan(it.v.d) || isinf(it.v.d)))
        {
            xp3_raise(c, "SERE0020", "the json method cannot serialize the number %s", xp3_to_string(c, it));
        }
        xp3_sb_str(c, b, xp3_to_string(c, it));
    }
    else xp3_ser_json_string(c, b, &o->ser, xp3_to_string(c, it), max_cp);
}

static void xp3_ser_json_value(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerOptions *o, Xp3Seq s, size_t level, uint32_t max_cp)
{
    if (s.n == 0) xp3_sb_str(c, b, "null");
    else if (s.n > 1) xp3_raise(c, "SERE0023", "the json method cannot serialize a sequence of %zu items", s.n);
    else xp3_ser_json_item(c, b, o, s.it[0], level, max_cp);
}

static void xp3_ser_adaptive_seq(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerOptions *o, Xp3Seq s);

static void xp3_ser_adaptive_item(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerOptions *o, Xp3Item it)
{
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the value of fn:serialize is nested deeper than %d levels", XP3_MAX_DEPTH);
    const Xp3SerParams *p = &o->ser;
    if (it.t == XP3_NODE)
    {
        XMQNode *n = it.v.n;
        if (xml_node_kind(n) == XML_DOM_ATTRIBUTE)
        {
            Xp3StrBuf t = { NULL, 0, 0 };
            xp3_sb_str(c, &t, xp3_node_qname(c, n));
            xp3_sb_str(c, &t, "=\"");
            for (const char *q = xp3_string_value(c, n); *q; q++)
            {
                if (*q == '"') xp3_sb_str(c, &t, "&quot;");
                else if (*q == '&') xp3_sb_str(c, &t, "&amp;");
                else if (*q == '<') xp3_sb_str(c, &t, "&lt;");
                else xp3_sb_add(c, &t, q, 1);
            }
            xp3_sb_str(c, &t, "\"");
            xp3_ser_mapped(c, b, p, t.s);
        }
        else if (xml_node_kind(n) == XML_DOM_NAMESPACE)
        {
            const char *prefix = xml_node_name(n);
            xp3_sb_str(c, b, prefix && prefix[0] ? "xmlns:" : "xmlns");
            if (prefix && prefix[0]) xp3_sb_str(c, b, prefix);
            xp3_sb_str(c, b, "=\"");
            xp3_sb_str(c, b, xp3_string_value(c, n));
            xp3_sb_str(c, b, "\"");
        }
        else
        {
            Xp3SerParams np = *p;
            np.method = XP3_SER_XML;
            np.byte_order_mark = false;
            Xp3SerItem item = { n, NULL };
            xp3_sb_str(c, b, xp3_ser_run(c, &np, &item, 1));
        }
    }
    else if (it.t == XP3_ARRAY)
    {
        xp3_sb_str(c, b, "[");
        for (size_t i = 0; i < it.v.arr->n; i++)
        {
            if (i) xp3_sb_str(c, b, ",");
            xp3_ser_adaptive_seq(c, b, o, it.v.arr->m[i]);
        }
        xp3_sb_str(c, b, "]");
    }
    else if (it.t == XP3_MAP)
    {
        xp3_sb_str(c, b, "map{");
        Xp3MapEntry **es = xp3_map_entries(c, it.v.map);
        for (size_t i = 0; i < it.v.map->n; i++)
        {
            if (i) xp3_sb_str(c, b, ",");
            xp3_ser_adaptive_item(c, b, o, es[i]->key);
            xp3_sb_str(c, b, ":");
            xp3_ser_adaptive_seq(c, b, o, es[i]->value);
        }
        xp3_sb_str(c, b, "}");
    }
    else if (it.t == XP3_FUNCTION)
    {
        Xp3Fn *fn = it.v.fn;
        static const struct { const char *uri, *prefix; } known[] =
        {
            { XP3_FN_NS, "fn" }, { XP3_MATH_NS, "math" }, { "http://www.w3.org/2005/xpath-functions/map", "map" },
            { "http://www.w3.org/2005/xpath-functions/array", "array" }, { XP3_XS_NS, "xs" },
        };
        if (!fn->local) xp3_sb_str(c, b, "(anonymous-function)");
        else
        {
            const char *prefix = NULL;
            for (size_t i = 0; i < sizeof(known) / sizeof(known[0]) && fn->uri; i++) if (!strcmp(fn->uri, known[i].uri)) prefix = known[i].prefix;
            if (prefix)
            {
                xp3_sb_str(c, b, prefix);
                xp3_sb_str(c, b, ":");
            }
            else
            {
                xp3_sb_str(c, b, "Q{");
                xp3_sb_str(c, b, fn->uri ? fn->uri : "");
                xp3_sb_str(c, b, "}");
            }
            xp3_sb_str(c, b, fn->local);
        }
        char ar[32];
        snprintf(ar, sizeof(ar), "#%zu", fn->arity);
        xp3_sb_str(c, b, ar);
    }
    else
    {
        Xp3StrBuf t = { NULL, 0, 0 };
        xp3_sb_add(c, &t, "", 0);
        if (it.t == XP3_BOOLEAN) xp3_sb_str(c, &t, it.v.b ? "true()" : "false()");
        else if (xp3_is_stringlike(it.t))
        {
            xp3_sb_str(c, &t, "\"");
            for (const char *q = it.v.s; *q; q++)
            {
                if (*q == '"') xp3_sb_str(c, &t, "\"\"");
                else xp3_sb_add(c, &t, q, 1);
            }
            xp3_sb_str(c, &t, "\"");
        }
        else if (xp3_is_decimal(it.t)) xp3_sb_str(c, &t, xp3_to_string(c, it));
        else if (it.t == XP3_DOUBLE)
        {
            Xp3DecimalFormat df;
            xp3_decimal_format_default(&df);
            df.infinity = "INF";
            Xp3FmtNumber num;
            memset(&num, 0, sizeof(num));
            num.d = it.v.d;
            Xp3FmtStatus st;
            char error[256];
            char *r = xp3_format_number(num, "0.0##########################e0", &df, &st, error, sizeof(error));
            if (!r) xp3_raise(c, "XPDY0130", "out of memory");
            xp3_sb_str(c, &t, r);
            free(r);
        }
        else if (it.t == XP3_QNAME || it.t == XP3_NOTATION)
        {
            xp3_sb_str(c, &t, "Q{");
            xp3_sb_str(c, &t, it.v.q.uri ? it.v.q.uri : "");
            xp3_sb_str(c, &t, "}");
            xp3_sb_str(c, &t, it.v.q.local);
        }
        else
        {
            xp3_sb_str(c, &t, xp3_type_name(xp3_primitive(it.t)));
            xp3_sb_str(c, &t, "(\"");
            xp3_sb_str(c, &t, xp3_to_string(c, it));
            xp3_sb_str(c, &t, "\")");
        }
        xp3_ser_mapped(c, b, p, t.s);
    }
    c->depth--;
}

static void xp3_ser_adaptive_seq(Xp3Ctx *c, Xp3StrBuf *b, const Xp3SerOptions *o, Xp3Seq s)
{
    if (s.n == 1)
    {
        xp3_ser_adaptive_item(c, b, o, s.it[0]);
        return;
    }
    xp3_sb_str(c, b, "(");
    for (size_t i = 0; i < s.n; i++)
    {
        if (i) xp3_sb_str(c, b, ",");
        xp3_ser_adaptive_item(c, b, o, s.it[i]);
    }
    xp3_sb_str(c, b, ")");
}

static const char *xp3_normalized(Xp3Ctx *c, const char *s, const Xp3SerParams *p)
{
    Xp3NormalizationForm form;
    return p->normalization_form && xp3_normalization_form(p->normalization_form, &form) ? xp3_normalize_text(c, s, form) : s;
}

/** fn:serialize of the sequence s. */
static const char *xp3_serialize_seq(Xp3Ctx *c, Xp3Seq s, Xp3SerOptions *o)
{
    if (o->method == XP3_SER_JSON || o->method == XP3_SER_ADAPTIVE)
    {
        Xp3SerParams check = o->ser;
        check.method = XP3_SER_TEXT;
        char code[16], error[256];
        if (!xp3_ser_check(&check, code, error, sizeof(error))) xp3_raise(c, code, "%s", error);
        Xp3StrBuf b = { NULL, 0, 0 };
        xp3_sb_add(c, &b, "", 0);
        if (o->method == XP3_SER_JSON)
        {
            if (o->ser.byte_order_mark && xp3_ser_encoding_max(o->ser.encoding) == 0x10FFFF) xp3_sb_str(c, &b, "\xEF\xBB\xBF");
            xp3_ser_json_value(c, &b, o, s, 0, xp3_ser_encoding_max(o->ser.encoding));
        }
        else
        {
            const char *sep = o->item_separator ? o->item_separator : "\n";
            for (size_t i = 0; i < s.n; i++)
            {
                if (i) xp3_sb_str(c, &b, sep);
                xp3_ser_adaptive_item(c, &b, o, s.it[i]);
            }
        }
        return xp3_normalized(c, b.s, &o->ser);
    }
    // Sequence normalization: arrays flattened, atomic values as strings, joined with a
    // space or separated by the item separator.
    Xp3Seq flat = xp3_empty();
    xp3_flatten(c, s, &flat);
    o->ser.method = o->method;
    Xp3SerItem *items = (Xp3SerItem*)xp3_alloc(c, (2 * flat.n + 1) * sizeof(Xp3SerItem));
    size_t n = 0;
    if (flat.n == 0) items[n++].text = "";
    bool prev_string = false;
    for (size_t i = 0; i < flat.n; i++)
    {
        Xp3Item it = flat.it[i];
        if (it.t != XP3_NODE && xp3_is_function_item(it.t))
        {
            static const char *methods[] = { "xml", "xhtml", "html", "text" };
            xp3_raise(c, "SENR0001", "%s cannot be serialized with the %s method", xp3_function_item_kind(it.t), methods[o->method]);
        }
        if (it.t == XP3_NODE && xp3_is_attr_or_ns(it.v.n)) xp3_raise(c, "SENR0001", "an attribute or namespace node cannot be serialized%s", "");
        bool is_string = it.t != XP3_NODE;
        if (i > 0)
        {
            if (o->item_separator) items[n++].text = o->item_separator;
            else if (is_string && prev_string) items[n++].text = " ";
        }
        if (is_string) items[n++].text = xp3_to_string(c, it);
        else items[n++].node = it.v.n;
        prev_string = is_string;
    }
    return xp3_ser_run(c, &o->ser, items, n);
}

static Xp3Seq xp3_eval_json_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->op)
    {
    case XP3_FN_PARSE_JSON: case XP3_FN_JSON_DOC: case XP3_FN_JSON_TO_XML:
    {
        const char *arg = xp3_arg_string_opt(c, a, 0, f);
        Xp3JsonOptions o;
        xp3_json_options(c, a, f, 1, &o);
        if (!arg) return xp3_empty();
        size_t len = strlen(arg);
        if (a->op == XP3_FN_JSON_DOC) arg = xp3_read_resource(c, arg, &len);
        Xp3JsonDoc *doc = xp3_json_parse_or_raise(c, arg, len, o.liberal, a->local);
        // The parsed text is freed at the end of the evaluation, also after an error.
        xp3_keep_json(c, doc);
        if (a->op != XP3_FN_JSON_TO_XML) return xp3_json_to_xdm(c, xp3_json_root(doc), &o);
        XmlDom *dom = xml_dom_new();
        if (!dom) xp3_raise(c, "XPDY0130", "out of memory");
        xp3_keep_doc(c, dom);
        xp3_keep_parsed(c, xml_dom_document(dom));
        xp3_json_element(c, dom, NULL, xp3_json_root(doc), &o);
        return xp3_seq1(c, xp3_node_item(xml_dom_document(dom)));
    }
    case XP3_FN_XML_TO_JSON:
    {
        XMQNode *n;
        bool has = xp3_arg_node_opt(c, a, 0, f, &n);
        Xp3Map *m = a->num_kids > 1 ? xp3_arg_map(c, a, 1, f) : NULL;
        xp3_option_boolean(c, m, "indent", false, false, "xml-to-json");
        if (!has) return xp3_empty();
        if (xml_node_kind(n) == XML_DOM_DOCUMENT)
        {
            XMQNode *only = NULL;
            for (XMQNode *k = xp3_first_child(n); k; k = xp3_next_sibling(k))
            {
                XmlNodeKind kind = xml_node_kind(k);
                if (kind == XML_DOM_TEXT || kind == XML_DOM_CDATA || (kind == XML_DOM_ELEMENT && only))
                {
                    xp3_raise(c, "FOJS0006", "the document of fn:xml-to-json must have one element and no text%s", "");
                }
                if (kind == XML_DOM_ELEMENT) only = k;
            }
            if (!only) xp3_raise(c, "FOJS0006", "the document of fn:xml-to-json has no element%s", "");
            n = only;
        }
        if (xml_node_kind(n) != XML_DOM_ELEMENT) xp3_raise(c, "FOJS0006", "the input of fn:xml-to-json is not a document or element node%s", "");
        Xp3StrBuf b = { NULL, 0, 0 };
        xp3_sb_add(c, &b, "", 0);
        xp3_x2j(c, &b, n, 0, 0);
        return xp3_seq1(c, xp3_string_item(XP3_STRING, b.s));
    }
    case XP3_FN_SERIALIZE:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        Xp3SerOptions o;
        xp3_ser_options(c, a, f, &o);
        return xp3_seq1(c, xp3_string_item(XP3_STRING, xp3_serialize_seq(c, s, &o)));
    }
    }
    return xp3_empty();
}

// Documents and the environment ////////////////////////////////////////////////////////

/** The parts of a URI reference (RFC 3986 section 3), NULL when a part is absent. */
typedef struct
{
    const char *scheme, *authority, *path, *query, *fragment;
} Xp3Uri;

/** Split s into its parts (RFC 3986 appendix B). The path is never NULL. */
static void xp3_uri_split(Xp3Ctx *c, const char *s, Xp3Uri *u)
{
    memset(u, 0, sizeof(*u));
    const char *p = s;
    const char *q = p;
    if (isalpha((unsigned char)*q))
    {
        while (isalnum((unsigned char)*q) || *q == '+' || *q == '-' || *q == '.') q++;
        if (*q == ':')
        {
            u->scheme = xp3_strndup(c, p, (size_t)(q - p));
            p = q + 1;
        }
    }
    if (p[0] == '/' && p[1] == '/')
    {
        p += 2;
        size_t n = strcspn(p, "/?#");
        u->authority = xp3_strndup(c, p, n);
        p += n;
    }
    size_t n = strcspn(p, "?#");
    u->path = xp3_strndup(c, p, n);
    p += n;
    if (*p == '?')
    {
        p++;
        n = strcspn(p, "#");
        u->query = xp3_strndup(c, p, n);
        p += n;
    }
    if (*p == '#') u->fragment = xp3_strdup(c, p + 1);
}

/** Whether s is a URI reference: no spaces or control characters, no invalid %
    escape, a scheme that starts with a letter. */
static bool xp3_uri_valid(const char *s)
{
    for (const char *p = s; *p; p++)
    {
        unsigned char ch = (unsigned char)*p;
        if (ch <= ' ' || ch == 0x7F || ch == '<' || ch == '>' || ch == '"' || ch == '{' || ch == '}' || ch == '|' ||
            ch == '\\' || ch == '^' || ch == '`')
        {
            return false;
        }
        if (ch == '%' && !(isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2]))) return false;
    }
    const char *colon = strchr(s, ':');
    const char *end = s + strcspn(s, "/?#");
    if (colon && colon < end)
    {
        if (colon == s || !isalpha((unsigned char)s[0])) return false;
        for (const char *p = s; p < colon; p++)
        {
            if (!isalnum((unsigned char)*p) && *p != '+' && *p != '-' && *p != '.') return false;
        }
    }
    return strchr(s, '#') == strrchr(s, '#');
}

static bool xp3_uri_absolute(const char *s)
{
    const char *colon = strchr(s, ':');
    return colon && colon > s && colon < s + strcspn(s, "/?#") && isalpha((unsigned char)s[0]);
}

/** Remove the dot segments of a path (RFC 3986 section 5.2.4). */
static const char *xp3_uri_remove_dots(Xp3Ctx *c, const char *in)
{
    size_t n = strlen(in);
    char *out = (char*)xp3_alloc(c, n + 1);
    size_t o = 0;
    const char *p = in;
    while (*p)
    {
        if (!strncmp(p, "../", 3)) p += 3;
        else if (!strncmp(p, "./", 2)) p += 2;
        else if (!strncmp(p, "/./", 3)) p += 2;
        else if (!strcmp(p, "/.")) { p += 1; out[o++] = '/'; break; }
        else if (!strncmp(p, "/../", 4) || !strcmp(p, "/.."))
        {
            bool last = !p[3];
            p += 3;
            while (o > 0 && out[o - 1] != '/') o--;
            if (o > 0) o--;
            if (last) { out[o++] = '/'; break; }
        }
        else if (!strcmp(p, ".") || !strcmp(p, "..")) break;
        else
        {
            if (*p == '/') out[o++] = *p++;
            while (*p && *p != '/') out[o++] = *p++;
        }
    }
    out[o] = 0;
    return out;
}

static const char *xp3_uri_join(Xp3Ctx *c, const Xp3Uri *u)
{
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    if (u->scheme) { xp3_sb_str(c, &b, u->scheme); xp3_sb_str(c, &b, ":"); }
    if (u->authority) { xp3_sb_str(c, &b, "//"); xp3_sb_str(c, &b, u->authority); }
    xp3_sb_str(c, &b, u->path);
    if (u->query) { xp3_sb_str(c, &b, "?"); xp3_sb_str(c, &b, u->query); }
    if (u->fragment) { xp3_sb_str(c, &b, "#"); xp3_sb_str(c, &b, u->fragment); }
    return b.s;
}

/** Resolve the reference rel against the absolute URI base (RFC 3986 section 5.2.2). */
static const char *xp3_uri_resolve(Xp3Ctx *c, const char *rel, const char *base)
{
    Xp3Uri r, b, t;
    xp3_uri_split(c, rel, &r);
    xp3_uri_split(c, base, &b);
    memset(&t, 0, sizeof(t));
    if (r.scheme)
    {
        t = r;
        t.path = xp3_uri_remove_dots(c, r.path);
    }
    else
    {
        if (r.authority)
        {
            t.authority = r.authority;
            t.path = xp3_uri_remove_dots(c, r.path);
            t.query = r.query;
        }
        else
        {
            if (!r.path[0])
            {
                t.path = b.path;
                t.query = r.query ? r.query : b.query;
            }
            else
            {
                if (r.path[0] == '/') t.path = xp3_uri_remove_dots(c, r.path);
                else
                {
                    // Merge (section 5.2.3).
                    Xp3StrBuf m = { NULL, 0, 0 };
                    xp3_sb_add(c, &m, "", 0);
                    if (b.authority && !b.path[0]) xp3_sb_str(c, &m, "/");
                    else
                    {
                        const char *slash = strrchr(b.path, '/');
                        if (slash) xp3_sb_add(c, &m, b.path, (size_t)(slash - b.path) + 1);
                    }
                    xp3_sb_str(c, &m, r.path);
                    t.path = xp3_uri_remove_dots(c, m.s);
                }
                t.query = r.query;
            }
            t.authority = b.authority;
        }
        t.scheme = b.scheme;
    }
    t.fragment = r.fragment;
    return xp3_uri_join(c, &t);
}

/** The URI href made absolute with the static base URI, href itself when it is absolute
    or there is no base URI. */
static const char *xp3_absolute_uri(Xp3Ctx *c, const char *href)
{
    if (xp3_uri_absolute(href) || !c->st || !c->st->base_uri) return href;
    return xp3_uri_resolve(c, href, c->st->base_uri);
}

/** The local file of an absolute URI (or a relative path when there is no base URI): a
    resource of the settings, a file: URI or a path. NULL when it cannot be read. */
static const char *xp3_uri_file(Xp3Ctx *c, const char *href, const char *uri)
{
    for (size_t i = 0; i < c->num_resources; i++)
    {
        if (!strcmp(c->resources[i].uri, uri) || !strcmp(c->resources[i].uri, href)) return c->resources[i].file;
    }
    const char *path;
    if (!xp3_uri_absolute(uri)) path = uri;
    else if (!strncmp(uri, "file://localhost/", 17)) path = uri + 16;
    else if (!strncmp(uri, "file:///", 8)) path = uri + 7;
    else if (!strncmp(uri, "file:/", 6) && uri[6] != '/') path = uri + 5;
    else return NULL;
    size_t n = strcspn(path, "?#");
    if (!n) return NULL;
    // The %XX escapes become bytes.
    char *file = (char*)xp3_alloc(c, n + 1);
    size_t o = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (path[i] == '%' && i + 2 < n && isxdigit((unsigned char)path[i+1]) && isxdigit((unsigned char)path[i+2]))
        {
            char hex[3] = { path[i+1], path[i+2], 0 };
            file[o++] = (char)strtol(hex, NULL, 16);
            i += 2;
        }
        else file[o++] = path[i];
    }
    file[o] = 0;
    return file;
}

/** The bytes of a file in the arena, NULL when it cannot be read. */
static const char *xp3_read_file(Xp3Ctx *c, const char *file, size_t *out_len)
{
    FILE *in = fopen(file, "rb");
    if (!in) return NULL;
    Xp3StrBuf raw = { NULL, 0, 0 };
    xp3_sb_add(c, &raw, "", 0);
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) xp3_sb_add(c, &raw, buf, n);
    bool err = ferror(in);
    fclose(in);
    if (err) return NULL;
    *out_len = raw.n;
    return raw.s;
}

/** Keeps the first namespace error of the xml parser, which recovers from them. */
static void xp3_parse_message(void *user_data, const char *message)
{
    char *first = (char*)user_data;
    if (first[0] || !strstr(message, "namespace error") || strstr(message, "is not a valid URI")) return;
    // The message without the line of the source and the ^ below it.
    const char *m = strstr(message, "namespace error");
    size_t n = strcspn(m, "\n");
    snprintf(first, 200, "%.*s", (int)n, m);
}

/** Normalize the whitespace of the xml:id attributes, as XDM 3.1 asks (the xml:id processing). */
static void xp3_normalize_xml_ids(Xp3Ctx *c, XmlDom *dom)
{
    XMQNode *n = xml_dom_document(dom);
    while (n)
    {
        for (XMQAttr *a = xml_node_kind(n) == XML_DOM_ELEMENT ? xml_node_first_attr(n) : NULL; a; a = xml_attr_next(a))
        {
            XMQNode *attr = xml_attr_node(a);
            const char *uri = xml_node_ns_uri(attr);
            if (strcmp(xml_node_name(attr), "id") || !uri || strcmp(uri, "http://www.w3.org/XML/1998/namespace")) continue;
            char *value = xml_node_string_value(attr);
            const char *normalized = xp3_normalize_space(c, value);
            if (strcmp(value, normalized)) xml_node_set_content(attr, normalized);
            free(value);
        }
        XMQNode *next = xml_node_first_child(n);
        while (!next && n)
        {
            next = xml_node_next(n);
            if (!next) n = xml_node_parent(n);
        }
        n = next;
    }
}

/** Parse an xml text into a document that is freed with the result, NULL with the
    message of the parser in error. A namespace error is an error. The internal entities
    are expanded. */
static XmlDom *xp3_parse_xml_text(Xp3Ctx *c, const char *text, size_t len, char *error, size_t error_size)
{
    XmlParseSettings ps;
    xml_parse_settings_default(&ps);
    ps.no_cdata = true;
    char ns_error[200] = "";
    ps.message_callback = xp3_parse_message;
    ps.message_user_data = ns_error;
    XmlParseError pe;
    memset(&pe, 0, sizeof(pe));
    XmlDom *dom = xml_parse_buffer(text, text + len, &ps, &pe);
    if (dom && !ns_error[0] && !xml_expand_entities(dom, NULL, NULL, len, &ps, &pe))
    {
        xml_dom_free(dom);
        dom = NULL;
    }
    if (!dom || ns_error[0])
    {
        const char *m = ns_error[0] ? ns_error : pe.short_message ? pe.short_message : "the text is not well-formed xml";
        snprintf(error, error_size, "%s", m);
        size_t n = strlen(error);
        while (n && (error[n - 1] == '\n' || error[n - 1] == ' ')) error[--n] = 0;
        xml_parse_error_free(&pe);
        if (dom) xml_dom_free(dom);
        return NULL;
    }
    xml_parse_error_free(&pe);
    xp3_normalize_xml_ids(c, dom);
    xp3_keep_doc(c, dom);
    return dom;
}

/** Whether the URIs are the same, a file can be written with file:// before its path or without. */
static bool xp3_same_file(const char *a, const char *b)
{
    if (!strncmp(a, "file:///", 8)) a += 7;
    if (!strncmp(b, "file:///", 8)) b += 7;
    return !strcmp(a, b);
}

/** The document of an absolute URI: a document of the settings, one read before (so
    that doc($u) is doc($u)), or the file read and parsed now. NULL with an error code
    and message when it cannot be read. */
static XMQNode *xp3_load_doc(Xp3Ctx *c, const char *href, const char *uri, const char *file, const char **code, char *msg, size_t msg_size)
{
    for (size_t i = 0; i < c->num_documents; i++)
    {
        if (!strcmp(c->documents[i].uri, uri) || !strcmp(c->documents[i].uri, href)) return c->documents[i].document;
    }
    const void *space = c->host && c->host->space ? c->host->space(c->host->data) : NULL;
    for (size_t i = 0; i < c->num_loaded; i++)
    {
        if (xp3_same_file(c->loaded[i].uri, uri) && c->loaded[i].space == space) return c->loaded[i].document;
    }
    if (c->context_doc && !space)
    {
        const char *url = xml_dom_url(xml_node_dom(c->context_doc));
        if (url && url[0] && (!strcmp(url, href) || !strcmp(xp3_absolute_uri(c, url), uri))) return c->context_doc;
    }
    *code = "FODC0002";
    XmlDom *dom = NULL;
    if (c->host && c->host->load && xmq_permissions_uses_loader(c->permissions, uri))
    {
        // The host reads every document, also those that are not files.
        dom = c->host->load(c->host->data, uri);
        if (!dom)
        {
            snprintf(msg, msg_size, "the document \"%s\" cannot be read", href);
            return NULL;
        }
        xp3_keep_doc(c, dom);
    }
    else
    {
        if (!file) file = xp3_uri_file(c, href, uri);
        if (!file)
        {
            snprintf(msg, msg_size, "the document \"%s\" cannot be read, only local files can be read", href);
            return NULL;
        }
        if (!xmq_permits_reading(c->permissions, XMQ_READ_DOCUMENT, file))
        {
            snprintf(msg, msg_size, XP3_REFUSED, "document", href);
            return NULL;
        }
        size_t len;
        const char *text = xp3_read_file(c, file, &len);
        if (!text)
        {
            snprintf(msg, msg_size, "the document \"%s\" cannot be read", href);
            return NULL;
        }
        char error[200];
        dom = xp3_parse_xml_text(c, text, len, error, sizeof(error));
        if (!dom)
        {
            snprintf(msg, msg_size, "the document \"%s\" is not well-formed: %s", href, error);
            return NULL;
        }
    }
    xml_dom_set_url(dom, uri);
    if (c->num_loaded == c->cap_loaded)
    {
        size_t cap = c->cap_loaded ? c->cap_loaded * 2 : 4;
        Xp3Document *d = (Xp3Document*)xp3_alloc_in(c, &c->lasting, cap * sizeof(Xp3Document));
        if (c->num_loaded) memcpy(d, c->loaded, c->num_loaded * sizeof(Xp3Document));
        c->loaded = d;
        c->cap_loaded = cap;
    }
    c->loaded[c->num_loaded].uri = xp3_strdup_in(c, &c->lasting, uri);
    c->loaded[c->num_loaded].document = xml_dom_document(dom);
    c->loaded[c->num_loaded].space = space;
    c->num_loaded++;
    if (c->host && c->host->loaded) c->host->loaded(c->host->data, xml_dom_document(dom), space);
    return xml_dom_document(dom);
}

/** fn:doc and fn:doc-available: the document, NULL with an error code and message. */
static XMQNode *xp3_doc(Xp3Ctx *c, const char *href, const char **code, char *msg, size_t msg_size)
{
    if (!xp3_uri_valid(href))
    {
        *code = "FODC0005";
        snprintf(msg, msg_size, "\"%s\" is not a valid URI", href);
        return NULL;
    }
    if (strchr(href, '#'))
    {
        *code = "FODC0005";
        snprintf(msg, msg_size, "the URI \"%s\" of fn:doc has a fragment identifier", href);
        return NULL;
    }
    return xp3_load_doc(c, href, xp3_absolute_uri(c, href), NULL, code, msg, msg_size);
}

/** A name of an encoding of fn:unparsed-text: 1 UTF-8, 2 UTF-16 (big endian without a byte
    order mark), 3 UTF-16LE, 4 UTF-16BE, 5 ISO-8859-1, 6 US-ASCII, 0 unknown. */
static int xp3_text_encoding(const char *name)
{
    static const char *names[] = { "utf-8", "utf-16", "utf-16le", "utf-16be", "iso-8859-1", "us-ascii" };
    for (int i = 0; i < 6; i++)
    {
        size_t n = strlen(names[i]);
        bool same = strlen(name) == n;
        for (size_t k = 0; same && k < n; k++) same = tolower((unsigned char)name[k]) == names[i][k];
        if (same) return i + 1;
    }
    if (!strcmp(name, "utf8") || !strcmp(name, "UTF8")) return 1;
    if (!strcmp(name, "latin1") || !strcmp(name, "ISO_8859-1") || !strcmp(name, "iso_8859-1")) return 5;
    if (!strcmp(name, "ascii") || !strcmp(name, "ASCII")) return 6;
    return 0;
}

/** fn:unparsed-text: the text of the resource href, NULL with an error code and message. */
static const char *xp3_unparsed_text(Xp3Ctx *c, const char *href, const char *encoding, const char **code, char *msg, size_t msg_size)
{
    *code = "FOUT1170";
    if (!xp3_uri_valid(href))
    {
        snprintf(msg, msg_size, "\"%s\" is not a valid URI", href);
        return NULL;
    }
    if (strchr(href, '#'))
    {
        snprintf(msg, msg_size, "the URI \"%s\" of fn:unparsed-text has a fragment identifier", href);
        return NULL;
    }
    const char *uri = xp3_absolute_uri(c, href);
    if (!xp3_uri_absolute(uri) && c->st->base_uri)
    {
        snprintf(msg, msg_size, "the URI \"%s\" cannot be made absolute", href);
        return NULL;
    }
    const char *file = xp3_uri_file(c, href, uri);
    if (file && !xmq_permits_reading(c->permissions, XMQ_READ_DOCUMENT, file))
    {
        snprintf(msg, msg_size, XP3_REFUSED, "resource", href);
        return NULL;
    }
    size_t len = 0;
    const char *raw = file ? xp3_read_file(c, file, &len) : NULL;
    if (!raw)
    {
        snprintf(msg, msg_size, file ? "the resource \"%s\" cannot be read" : "the resource \"%s\" cannot be read, only local files can be read", href);
        return NULL;
    }
    const unsigned char *s = (const unsigned char*)raw;
    *code = "FOUT1190";
    size_t i = 0;
    int enc = 1;
    if (len >= 3 && !memcmp(s, "\xEF\xBB\xBF", 3)) { enc = 1; i = 3; }
    else if (len >= 2 && !memcmp(s, "\xFE\xFF", 2)) { enc = 4; i = 2; }
    else if (len >= 2 && !memcmp(s, "\xFF\xFE", 2)) { enc = 3; i = 2; }
    else if (encoding)
    {
        enc = xp3_text_encoding(encoding);
        if (!enc)
        {
            snprintf(msg, msg_size, "the encoding \"%s\" is not supported", encoding);
            return NULL;
        }
        if (enc == 2) enc = 4;
    }
    else if (len >= 2 && s[0] == 0 && s[1]) enc = 4;
    else if (len >= 2 && s[0] && !s[1]) enc = 3;
    else if (len > 5 && !memcmp(s, "<?xml", 5))
    {
        // An xml text without a byte order mark: the encoding of its declaration, when
        // select3 knows it.
        const char *end = (const char*)memchr(s, '>', len < 200 ? len : 200);
        const char *e = end ? strstr(xp3_strndup(c, raw, (size_t)(end - raw)), "encoding") : NULL;
        if (e)
        {
            e += 8;
            while (xp3_is_ws((unsigned char)*e) || *e == '=') e++;
            if (*e == '"' || *e == '\'')
            {
                const char *close = strchr(e + 1, *e);
                int k = close ? xp3_text_encoding(xp3_strndup(c, e + 1, (size_t)(close - e - 1))) : 0;
                if (k == 1 || k == 5 || k == 6) enc = k;
            }
        }
    }
    if (enc == 2) enc = 4;
    Xp3StrBuf b = { NULL, 0, 0 };
    xp3_sb_add(c, &b, "", 0);
    while (i < len)
    {
        uint32_t cp;
        if (enc == 3 || enc == 4)
        {
            if (len - i < 2) break;
            cp = enc == 4 ? ((uint32_t)s[i] << 8 | s[i+1]) : ((uint32_t)s[i+1] << 8 | s[i]);
            i += 2;
            if (cp >= 0xD800 && cp <= 0xDBFF && len - i >= 2)
            {
                uint32_t lo = enc == 4 ? ((uint32_t)s[i] << 8 | s[i+1]) : ((uint32_t)s[i+1] << 8 | s[i]);
                if (lo >= 0xDC00 && lo <= 0xDFFF)
                {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    i += 2;
                }
            }
        }
        else if (enc == 5 || enc == 6)
        {
            cp = s[i++];
            if (enc == 6 && cp >= 0x80) cp = 0xFFFFFFFF;
        }
        else
        {
            size_t k = xp3_utf8_decode(s + i, len - i, &cp);
            if (!k) cp = 0xFFFFFFFF, k = 1;
            i += k;
        }
        if (cp == 0xFFFFFFFF)
        {
            snprintf(msg, msg_size, "the resource \"%s\" cannot be decoded", href);
            return NULL;
        }
        if (!xp3_is_xml_char(cp))
        {
            snprintf(msg, msg_size, "the resource \"%s\" has the character #x%X that is not allowed in xml", href, (unsigned)cp);
            return NULL;
        }
        xp3_sb_char(c, &b, cp);
    }
    if (i < len)
    {
        snprintf(msg, msg_size, "the resource \"%s\" cannot be decoded", href);
        return NULL;
    }
    return b.s;
}

/** A document of fn:parse-xml: its base URI is the static base URI. */
static void xp3_keep_parsed(Xp3Ctx *c, XMQNode *doc)
{
    if (c->num_parsed == c->cap_parsed)
    {
        size_t cap = c->cap_parsed ? c->cap_parsed * 2 : 4;
        Xp3Document *d = (Xp3Document*)xp3_alloc_in(c, &c->lasting, cap * sizeof(Xp3Document));
        if (c->num_parsed) memcpy(d, c->parsed, c->num_parsed * sizeof(Xp3Document));
        c->parsed = d;
        c->cap_parsed = cap;
    }
    c->parsed[c->num_parsed].uri = c->st->base_uri;
    c->parsed[c->num_parsed].document = doc;
    c->num_parsed++;
}

/** The base URI of a node (XDM 3.1 section 5.2), NULL when it has none. */
static const char *xp3_node_base_uri(Xp3Ctx *c, XMQNode *n)
{
    switch (xml_node_kind(n))
    {
    case XML_DOM_DOCUMENT:
    {
        for (size_t i = 0; i < c->num_parsed; i++) if (c->parsed[i].document == n) return c->parsed[i].uri;
        const char *url = xml_dom_url(xml_node_dom(n));
        // A document that a host made has its base URI as user data, it has no document URI.
        if (!url || !url[0]) return c->host ? (const char*)xml_node_user_data(n) : NULL;
        return xp3_absolute_uri(c, url);
    }
    case XML_DOM_ELEMENT:
    {
        XMQNode *parent = xp3_parent(n);
        const char *base = parent ? xp3_node_base_uri(c, parent) : NULL;
        if (!parent && xml_node_dom(n) == c->constructed) base = (const char*)xml_node_user_data(n);
        XMQAttr *attr = xml_node_get_attr(n, "base", "http://www.w3.org/XML/1998/namespace");
        if (!attr) return base;
        const char *v = xp3_string_value(c, xml_attr_node(attr));
        if (xp3_uri_absolute(v)) return v;
        if (!base) return v[0] ? v : NULL;
        return xp3_uri_resolve(c, v, base);
    }
    case XML_DOM_NAMESPACE:
        return NULL;
    default:
    {
        XMQNode *parent = xp3_parent(n);
        return parent ? xp3_node_base_uri(c, parent) : NULL;
    }
    }
}

/** The item of a node as xs:anyURI?. */
static Xp3Seq xp3_uri_result(Xp3Ctx *c, const char *uri)
{
    return uri ? xp3_seq1(c, xp3_string_item(XP3_ANYURI, uri)) : xp3_empty();
}

/** The collection with the URI (resolved), FODC0002 when there is none. */
static const Xp3Collection *xp3_find_collection(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    const char *href = a->num_kids ? xp3_arg_string_opt(c, a, 0, f) : NULL;
    if (href && !xp3_uri_valid(href)) xp3_raise(c, "FODC0004", "\"%s\" is not a valid URI", href);
    const char *uri = href ? xp3_absolute_uri(c, href) : "";
    for (size_t i = 0; i < c->num_collections; i++)
    {
        const char *u = c->collections[i].uri ? c->collections[i].uri : "";
        if (!strcmp(u, uri) || (href && !strcmp(u, href))) return &c->collections[i];
    }
    if (!href) xp3_raise(c, "FODC0002", "there is no default collection%s", "");
    xp3_raise(c, "FODC0002", "there is no collection \"%s\"", href);
    return NULL;
}

// Random numbers (fn:random-number-generator) with splitmix64.

static uint64_t xp3_splitmix(uint64_t *state)
{
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/** The map of a generator with the state: number, next and permute. */
static Xp3Seq xp3_random_generator(Xp3Ctx *c, uint64_t state)
{
    uint64_t s = state;
    double number = (double)(xp3_splitmix(&s) >> 11) * (1.0 / 9007199254740992.0);
    Xp3Map *m = xp3_map_new(c);
    xp3_map_set(c, m, xp3_string_item(XP3_STRING, "number"), xp3_seq1(c, xp3_double_item(XP3_DOUBLE, number)));
    for (size_t arity = 0; arity < 2; arity++)
    {
        Xp3Fn *fn = xp3_new_fn(c);
        fn->kind = XP3_FI_RANDOM;
        fn->arity = arity;
        fn->random_state = s;
        xp3_map_set(c, m, xp3_string_item(XP3_STRING, arity ? "permute" : "next"), xp3_seq1(c, xp3_function_item(fn)));
    }
    return xp3_seq1(c, xp3_map_item(m));
}

/** A call of the next or permute function of a generator. */
static Xp3Seq xp3_random_call(Xp3Ctx *c, Xp3Fn *fn, Xp3Seq *args)
{
    uint64_t s = fn->random_state;
    if (!fn->arity) return xp3_random_generator(c, xp3_splitmix(&s));
    Xp3Seq in = args[0];
    Xp3Seq r = xp3_empty();
    r.it = (Xp3Item*)xp3_alloc(c, (in.n ? in.n : 1) * sizeof(Xp3Item));
    r.n = r.cap = in.n;
    if (in.n) memcpy(r.it, in.it, in.n * sizeof(Xp3Item));
    // Fisher-Yates with a stream of its own.
    s ^= 0xD1B54A32D192ED03ULL;
    for (size_t i = r.n; i > 1; i--)
    {
        size_t j = (size_t)(xp3_splitmix(&s) % i);
        Xp3Item t = r.it[i - 1];
        r.it[i - 1] = r.it[j];
        r.it[j] = t;
    }
    return r;
}

static uint64_t xp3_fnv1a(const char *s, uint64_t h)
{
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 0x100000001B3ULL;
    return h;
}

#ifdef _WIN32
#define XP3_ENVIRON _environ
#else
extern char **environ;
#define XP3_ENVIRON environ
#endif

XP3_OUTLINE static Xp3Seq xp3_from_host(Xp3Ctx *c, const Xp3Value *v, const Xp3Error *e);
static Xp3Value *xp3_to_host(Xp3Ctx *c, Xp3Seq s);

static int xp3_compare_item_strings(const void *a, const void *b)
{
    return strcmp(((const Xp3Item*)a)->v.s, ((const Xp3Item*)b)->v.s);
}

static Xp3Seq xp3_eval_doc_function(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    char msg[300];
    const char *code = NULL;
    switch (a->op)
    {
    case XP3_FN_DOC:
    {
        const char *href = xp3_arg_string_opt(c, a, 0, f);
        if (!href) return xp3_empty();
        XMQNode *d = xp3_doc(c, href, &code, msg, sizeof(msg));
        if (!d) xp3_raise(c, code, "%s", msg);
        return xp3_seq1(c, xp3_node_item(d));
    }
    case XP3_FN_DOC_AVAILABLE:
    {
        const char *href = xp3_arg_string_opt(c, a, 0, f);
        if (!href) return xp3_seq1(c, xp3_boolean_item(false));
        XMQNode *d = xp3_doc(c, href, &code, msg, sizeof(msg));
        return xp3_seq1(c, xp3_boolean_item(d != NULL));
    }
    case XP3_FN_DOCUMENT_URI:
    {
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 0, f, &n) || xml_node_kind(n) != XML_DOM_DOCUMENT) return xp3_empty();
        const char *url = xml_dom_url(xml_node_dom(n));
        if (!url || !url[0]) return xp3_empty();
        const char *uri = xp3_absolute_uri(c, url);
        return xp3_uri_absolute(uri) ? xp3_uri_result(c, uri) : xp3_empty();
    }
    case XP3_FN_BASE_URI:
    {
        XMQNode *n;
        if (!xp3_arg_node_opt(c, a, 0, f, &n)) return xp3_empty();
        return xp3_uri_result(c, xp3_node_base_uri(c, n));
    }
    case XP3_FN_STATIC_BASE_URI:
        return xp3_uri_result(c, c->st->base_uri);
    case XP3_FN_RESOLVE_URI:
    {
        const char *rel = xp3_arg_string_opt(c, a, 0, f);
        const char *base = a->num_kids > 1 ? xp3_arg_string_one(c, a, 1, f) : c->st->base_uri;
        if (!rel) return xp3_empty();
        if (!xp3_uri_valid(rel)) xp3_raise(c, "FORG0002", "\"%s\" is not a valid URI", rel);
        if (xp3_uri_absolute(rel)) return xp3_uri_result(c, rel);
        if (!base) xp3_raise(c, "FONS0005", "there is no base URI to resolve \"%s\" against", rel);
        if (!xp3_uri_valid(base) || !xp3_uri_absolute(base)) xp3_raise(c, "FORG0002", "the base URI \"%s\" is not an absolute URI", base);
        if (strchr(base, '#')) xp3_raise(c, "FORG0002", "the base URI \"%s\" has a fragment identifier", base);
        return xp3_uri_result(c, xp3_uri_resolve(c, rel, base));
    }
    case XP3_FN_PARSE_XML:
    case XP3_FN_PARSE_XML_FRAGMENT:
    {
        const char *text = xp3_arg_string_opt(c, a, 0, f);
        if (!text) return xp3_empty();
        char error[200];
        if (a->op == XP3_FN_PARSE_XML)
        {
            XmlDom *dom = xp3_parse_xml_text(c, text, strlen(text), error, sizeof(error));
            if (!dom) xp3_raise(c, "FODC0006", "the text of fn:parse-xml is not well-formed: %s", error);
            xp3_keep_parsed(c, xml_dom_document(dom));
            return xp3_seq1(c, xp3_node_item(xml_dom_document(dom)));
        }
        // An external parsed entity: an optional text declaration, then content. It is
        // parsed as the content of an element, whose children move to the document.
        const char *p = text;
        if (!strncmp(p, "<?xml", 5) && (xp3_is_ws((unsigned char)p[5])))
        {
            const char *end = strstr(p, "?>");
            if (!end) xp3_raise(c, "FODC0006", "the text declaration of fn:parse-xml-fragment is not closed%s", "");
            // A text declaration has an optional version and a required encoding, no standalone.
            const char *decl = xp3_strndup(c, p, (size_t)(end - p));
            if (!strstr(decl, "encoding") || strstr(decl, "standalone"))
            {
                xp3_raise(c, "FODC0006", "the text declaration of fn:parse-xml-fragment is not valid%s", "");
            }
            p = end + 2;
        }
        Xp3StrBuf b = { NULL, 0, 0 };
        xp3_sb_str(c, &b, "<xp3-fragment>");
        xp3_sb_str(c, &b, p);
        xp3_sb_str(c, &b, "</xp3-fragment>");
        XmlDom *dom = xp3_parse_xml_text(c, b.s, b.n, error, sizeof(error));
        if (!dom) xp3_raise(c, "FODC0006", "the text of fn:parse-xml-fragment is not well-formed: %s", error);
        XMQNode *doc = xml_dom_document(dom);
        XMQNode *w = xml_dom_root_element(dom);
        xml_node_unlink(w);
        while (xml_node_first_child(w)) xml_node_append_child(doc, xml_node_first_child(w));
        xml_node_free(w);
        xp3_keep_parsed(c, doc);
        return xp3_seq1(c, xp3_node_item(doc));
    }
    case XP3_FN_UNPARSED_TEXT:
    case XP3_FN_UNPARSED_TEXT_LINES:
    case XP3_FN_UNPARSED_TEXT_AVAILABLE:
    {
        const char *href = xp3_arg_string_opt(c, a, 0, f);
        const char *encoding = a->num_kids > 1 ? xp3_arg_string_one(c, a, 1, f) : NULL;
        if (!href) return a->op == XP3_FN_UNPARSED_TEXT_AVAILABLE ? xp3_seq1(c, xp3_boolean_item(false)) : xp3_empty();
        const char *text = xp3_unparsed_text(c, href, encoding, &code, msg, sizeof(msg));
        if (a->op == XP3_FN_UNPARSED_TEXT_AVAILABLE) return xp3_seq1(c, xp3_boolean_item(text != NULL));
        if (!text) xp3_raise(c, code, "%s", msg);
        if (a->op == XP3_FN_UNPARSED_TEXT) return xp3_string_result(c, text);
        // The lines end at a newline, a carriage return or both, the last may be empty.
        Xp3Seq r = xp3_empty();
        const char *s = text;
        while (*s)
        {
            size_t n = strcspn(s, "\r\n");
            xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, xp3_strndup(c, s, n)));
            s += n;
            if (s[0] == '\r' && s[1] == '\n') s += 2;
            else if (*s) s++;
        }
        return r;
    }
    case XP3_FN_TRANSFORM:
    {
        Xp3Seq options = xp3_eval(c, a->kids[0], f);
        if (options.n != 1 || options.it[0].t != XP3_MAP) xp3_raise(c, "XPTY0004", "the options of fn:transform are not a map%s", "");
        if (!c->transform) xp3_raise(c, "FOXT0004", "fn:transform is not available here%s", "");
        Xp3Error *e = &c->host_error;
        memset(e, 0, sizeof(*e));
        // The transformation evaluates expressions in contexts of its own.
        size_t depth = c->depth;
        const char *stack = c->stack;
        if (!stack) xp3_ctx_limit_stack(c);
        const Xp3Value *v = c->transform(c->transform_data, c, xp3_to_host(c, options), c->st->base_uri, e);
        c->depth = depth;
        c->stack = stack;
        return xp3_from_host(c, v, e);
    }
    case XP3_FN_COLLECTION:
    case XP3_FN_URI_COLLECTION:
    {
        const Xp3Collection *col = xp3_find_collection(c, a, f);
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < col->num_items; i++)
        {
            const Xp3Resource *it = &col->items[i];
            const char *uri = it->uri ? it->uri : it->file;
            if (a->op == XP3_FN_URI_COLLECTION)
            {
                xp3_seq_push(c, &r, xp3_string_item(XP3_ANYURI, uri));
                continue;
            }
            XMQNode *d = xp3_load_doc(c, uri, uri, it->file, &code, msg, sizeof(msg));
            if (!d) xp3_raise(c, code, "%s", msg);
            xp3_seq_push(c, &r, xp3_node_item(d));
        }
        return r;
    }
    case XP3_FN_ENVIRONMENT_VARIABLE:
    {
        const char *name = xp3_arg_string_one(c, a, 0, f);
        if (!xmq_permits_env_var(c->permissions, name))
        {
            fprintf(stderr, "xmq: the environment variable %s cannot be read without --permit-env-var=%s\n", name, name);
            return xp3_empty();
        }
        const char *v = getenv(name);
        return v ? xp3_string_result(c, v) : xp3_empty();
    }
    case XP3_FN_AVAILABLE_ENVIRONMENT_VARIABLES:
    {
        Xp3Seq r = xp3_empty();
        for (char **e = XP3_ENVIRON; e && *e; e++)
        {
            const char *eq = strchr(*e, '=');
            if (!eq || eq == *e) continue;
            const char *name = xp3_strndup(c, *e, (size_t)(eq - *e));
            if (xmq_permits_env_var(c->permissions, name)) xp3_seq_push(c, &r, xp3_string_item(XP3_STRING, name));
        }
        // Sorted, the order of the environment means nothing.
        if (r.n) qsort(r.it, r.n, sizeof(Xp3Item), xp3_compare_item_strings);
        return r;
    }
    case XP3_FN_DEFAULT_LANGUAGE:
        return xp3_seq1(c, xp3_string_item(XP3_LANGUAGE, "en"));
    case XP3_FN_RANDOM_NUMBER_GENERATOR:
    {
        uint64_t seed;
        Xp3Item it;
        if (a->num_kids && xp3_atomic_opt(c, a->kids[0], f, "seed of fn:random-number-generator", &it))
        {
            seed = xp3_fnv1a(xp3_to_string(c, it), 0xCBF29CE484222325ULL);
        }
        else
        {
            // Without a seed the generator is the same during an evaluation.
            if (!c->has_random_seed)
            {
                c->random_seed = (uint64_t)time(NULL) ^ ((uint64_t)clock() << 32) ^ (uint64_t)(uintptr_t)c;
                c->has_random_seed = true;
            }
            seed = c->random_seed;
        }
        return xp3_random_generator(c, seed);
    }
    }
    return xp3_empty();
}

#undef XP3_ENVIRON

#undef XP3_DUP_REJECT
#undef XP3_DUP_USE_FIRST
#undef XP3_DUP_USE_LAST
#undef XP3_DUP_RETAIN
#undef XP3_SER_JSON
#undef XP3_SER_ADAPTIVE

XP3_OUTLINE static Xp3Seq xp3_eval_call(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (a->op >= XP3_FN_DOC) return xp3_eval_doc_function(c, a, f);
    if (a->op >= XP3_FN_PARSE_JSON) return xp3_eval_json_function(c, a, f);
    if (a->op >= XP3_FN_FORMAT_INTEGER) return xp3_eval_format_function(c, a, f);
    if (a->op >= XP3_FN_MATCHES) return xp3_eval_regex_function(c, a, f);
    if (a->op >= XP3_FN_FOR_EACH) return xp3_eval_hof_function(c, a, f);
    if (a->op >= XP3_FN_DATETIME) return xp3_eval_date_function(c, a, f);
    if (a->op >= XP3_FN_QNAME) return xp3_eval_node_function(c, a, f);
    if (a->op >= XP3_FN_ABS) return xp3_eval_numeric_function(c, a, f);
    if (a->op >= XP3_FN_CODEPOINTS_TO_STRING) return xp3_eval_string_function(c, a, f);
    if (a->op >= XP3_FN_EMPTY) return xp3_eval_sequence_function(c, a, f);
    switch (a->op)
    {
    case XP3_FN_COUNT:
        return xp3_seq1(c, xp3_integer_item((int64_t)xp3_eval(c, a->kids[0], f).n));
    case XP3_FN_STRING:
    {
        Xp3Seq s = xp3_arg_or_context(c, a, f);
        if (s.n == 0) return xp3_seq1(c, xp3_string_item(XP3_STRING, ""));
        if (s.n > 1) xp3_raise(c, "XPTY0004", "fn:string takes at most one item, not %zu", s.n);
        return xp3_seq1(c, xp3_string_item(XP3_STRING, xp3_to_string(c, s.it[0])));
    }
    case XP3_FN_STRING_LENGTH:
    {
        Xp3Seq s = a->num_kids ? xp3_atomize(c, xp3_eval(c, a->kids[0], f)) : xp3_seq1(c, xp3_context_item(c, f));
        if (s.n == 0) return xp3_seq1(c, xp3_integer_item(0));
        if (s.n > 1) xp3_raise(c, "XPTY0004", "fn:string-length takes at most one item, not %zu", s.n);
        Xp3Item it = s.it[0];
        if (a->num_kids && !xp3_is_stringlike(it.t))
        {
            xp3_raise(c, "XPTY0004", "fn:string-length takes a string, not %s", xp3_type_name(it.t));
        }
        return xp3_seq1(c, xp3_integer_item((int64_t)xp3_utf8_length(xp3_to_string(c, it))));
    }
    case XP3_FN_NUMBER:
    {
        Xp3Seq s = xp3_atomize(c, xp3_arg_or_context(c, a, f));
        if (s.n == 0) return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, NAN));
        if (s.n > 1) xp3_raise(c, "XPTY0004", "fn:number takes at most one item, not %zu", s.n);
        // A value that cannot be cast to xs:double gives NaN.
        Xp3Item d;
        if (xp3_cast_atomic(c, s.it[0], XP3_DOUBLE, &d)) d = xp3_double_item(XP3_DOUBLE, NAN);
        return xp3_seq1(c, d);
    }
    case XP3_FN_BOOLEAN:
        return xp3_seq1(c, xp3_boolean_item(xp3_ebv(c, xp3_eval(c, a->kids[0], f))));
    case XP3_FN_NOT:
        return xp3_seq1(c, xp3_boolean_item(!xp3_ebv(c, xp3_eval(c, a->kids[0], f))));
    case XP3_FN_TRUE:
        return xp3_seq1(c, xp3_boolean_item(true));
    case XP3_FN_FALSE:
        return xp3_seq1(c, xp3_boolean_item(false));
    case XP3_FN_POSITION:
        xp3_context_item(c, f);
        return xp3_seq1(c, xp3_integer_item((int64_t)f->pos));
    case XP3_FN_LAST:
        xp3_context_item(c, f);
        if (!f->size) xp3_raise(c, "XPDY0002", "last() is not known here%s", "");
        return xp3_seq1(c, xp3_integer_item((int64_t)f->size));
    }
    return xp3_empty();
}

/** Cast the atomic value it to the list type of the cast a (XPath 3.1 3.14.2): a string or
    untyped value is split at whitespace and every token is cast to the item type, at least
    one token (the list types have minLength 1). Returns NULL, or the error code (XPTY0004
    for another type, FORG0001 for an invalid value). */
static const char *xp3_cast_list(Xp3Ctx *c, Xp3Item it, Xp3Ast *a, Xp3Seq *out)
{
    if (!xp3_is_string(it.t) && it.t != XP3_UNTYPED) return "XPTY0004";
    Xp3Seq r = xp3_empty();
    const char *p = xp3_to_string(c, it);
    for (;;)
    {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
        char *token = (char*)xp3_alloc(c, (size_t)(p - start) + 1);
        memcpy(token, start, (size_t)(p - start));
        token[p - start] = 0;
        Xp3Item v;
        if (xp3_cast_atomic(c, xp3_string_item(XP3_STRING, token), a->type, &v)) return "FORG0001";
        Xp3Seq one = xp3_seq1(c, v);
        xp3_append(c, &r, &one);
    }
    if (!r.n) return "FORG0001";
    *out = r;
    return NULL;
}

XP3_OUTLINE static Xp3Seq xp3_eval_cast(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
    if (s.n == 0)
    {
        if (a->optional) return s;
        xp3_raise(c, "XPTY0004", "an empty sequence cannot be cast to %s", xp3_type_name(a->type));
    }
    if (s.n > 1) xp3_raise(c, "XPTY0004", "a sequence of %zu items cannot be cast to %s", s.n, xp3_type_name(a->type));
    if (a->list)
    {
        Xp3Seq r;
        const char *err = xp3_cast_list(c, s.it[0], a, &r);
        if (err && !strcmp(err, "FORG0001")) xp3_raise(c, err, "\"%s\" is not a valid xs:%s", xp3_to_string(c, s.it[0]), a->local);
        if (err) xp3_raise(c, err, "%s cannot be cast to xs:%s", xp3_type_name(s.it[0].t), a->local);
        return r;
    }
    return xp3_seq1(c, xp3_cast_or_raise(c, s.it[0], a->type));
}

XP3_OUTLINE static Xp3Seq xp3_eval_castable(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    Xp3Seq s = xp3_atomize(c, xp3_eval(c, a->kids[0], f));
    bool ok;
    if (s.n == 0) ok = a->optional;
    else if (s.n > 1) ok = false;
    else if (a->list)
    {
        Xp3Seq r;
        ok = xp3_cast_list(c, s.it[0], a, &r) == NULL;
    }
    else
    {
        Xp3Item out;
        ok = xp3_cast_atomic(c, s.it[0], a->type, &out) == NULL;
    }
    return xp3_seq1(c, xp3_boolean_item(ok));
}

/** The value v of a callback of the host, or its error e when v is NULL. */
XP3_OUTLINE static Xp3Seq xp3_from_host(Xp3Ctx *c, const Xp3Value *v, const Xp3Error *e)
{
    if (!v) xp3_raise_again(c, e);
    // A capacity of n makes a push onto the sequence copy the items first.
    Xp3Seq s = v->s;
    s.cap = s.n;
    return s;
}

static Xp3Seq xp3_eval_host_var(Xp3Ctx *c, Xp3Ast *a)
{
    if (!c->host || !c->host->variable) xp3_raise(c, "XPDY0002", "the variable has no value%s", "");
    Xp3Error e;
    memset(&e, 0, sizeof(e));
    const Xp3Value *v = c->host->variable(c->host->data, a->slot, &e);
    return xp3_from_host(c, v, &e);
}

/** A value for the host that lives as long as this evaluation. */
static Xp3Value *xp3_to_host(Xp3Ctx *c, Xp3Seq s)
{
    Xp3Value *v = (Xp3Value*)xp3_alloc(c, sizeof(Xp3Value));
    v->s = s;
    v->level = c->arena->level;
    return v;
}

XP3_OUTLINE static Xp3Seq xp3_eval_host_call(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (!c->host || !c->host->call) xp3_raise(c, "XPDY0002", "the function %s cannot be called here", a->local);
    const Xp3HostFunction *hf = a->host;
    const Xp3Value **args = (const Xp3Value**)xp3_alloc(c, (a->num_kids ? a->num_kids : 1) * sizeof(Xp3Value*));
    for (size_t i = 0; i < a->num_kids; i++)
    {
        args[i] = xp3_to_host(c, xp3_coerce(c, xp3_eval(c, a->kids[i], f), xp3_host_param_type(hf, i), "argument"));
    }
    Xp3ContextItem focus;
    memset(&focus, 0, sizeof(focus));
    if (f->has_item)
    {
        focus.value = xp3_to_host(c, xp3_seq1(c, f->item));
        focus.pos = f->pos;
        focus.size = f->size;
    }
    // One for all calls, it is used before the next one.
    Xp3Error *e = &c->host_error;
    memset(e, 0, sizeof(*e));
    // The stack limits the nesting of the calls, an expression in one starts from zero.
    const char *stack = c->stack;
    if (!stack) xp3_ctx_limit_stack(c);
    size_t depth = c->depth;
    c->depth = 0;
    c->dynamic_call = a->dynamic;
    const Xp3Value *v = c->host->call(c->host->data, hf->id, args, a->num_kids, &focus, e);
    c->depth = depth;
    c->stack = stack;
    return xp3_coerce(c, xp3_from_host(c, v, e), hf->result_type ? hf->result_type->type : NULL, "result of the function");
}

XP3_OUTLINE static Xp3Seq xp3_boolean_seq(Xp3Ctx *c, bool b)
{
    return xp3_seq1(c, xp3_boolean_item(b));
}

/** An expression that gives one item and evaluates no other. */
XP3_OUTLINE static Xp3Seq xp3_eval_one(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    switch (a->kind)
    {
    case XA_INTEGER: return xp3_seq1(c, xp3_dec_item(XP3_INTEGER, a->dec));
    case XA_DECIMAL: return xp3_seq1(c, xp3_dec_item(XP3_DECIMAL, a->dec));
    case XA_DOUBLE: return xp3_seq1(c, xp3_double_item(XP3_DOUBLE, a->d));
    case XA_STRING: return xp3_seq1(c, xp3_string_item(XP3_STRING, a->str));
    case XA_FUNCTION_REF:
        return xp3_seq1(c, xp3_builtin_item(c, a->call, a->arity, a->uri, a->prefix, a->local, f));
    default: return xp3_seq1(c, xp3_context_item(c, f));
    }
}

static Xp3Seq xp3_eval_kind(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    // The branches of if and the body of let do not nest, recursive functions end with them.
    for (;;)
    {
        if (a->kind == XA_IF) a = a->kids[xp3_ebv(c, xp3_eval(c, a->kids[0], f)) ? 1 : 2];
        else if (a->kind == XA_LET)
        {
            c->vars[a->slot] = xp3_eval(c, a->kids[0], f);
            a = a->kids[1];
        }
        else break;
    }
    switch (a->kind)
    {
    case XA_SEQUENCE:
    {
        if (a->num_kids == 1) return xp3_eval(c, a->kids[0], f);
        Xp3Seq s = xp3_empty();
        for (size_t i = 0; i < a->num_kids; i++)
        {
            Xp3Seq k = xp3_eval(c, a->kids[i], f);
            xp3_append(c, &s, &k);
        }
        return s;
    }
    case XA_INTEGER: case XA_DECIMAL: case XA_DOUBLE: case XA_STRING: case XA_CONTEXT: case XA_FUNCTION_REF:
        return xp3_eval_one(c, a, f);
    case XA_OR:
        if (xp3_ebv(c, xp3_eval(c, a->kids[0], f))) return xp3_boolean_seq(c, true);
        return xp3_boolean_seq(c, xp3_ebv(c, xp3_eval(c, a->kids[1], f)));
    case XA_AND:
        if (!xp3_ebv(c, xp3_eval(c, a->kids[0], f))) return xp3_boolean_seq(c, false);
        return xp3_boolean_seq(c, xp3_ebv(c, xp3_eval(c, a->kids[1], f)));
    case XA_GENERAL_COMP: return xp3_eval_general_comp(c, a, f);
    case XA_VALUE_COMP: return xp3_eval_value_comp(c, a, f);
    case XA_NODE_COMP: return xp3_eval_node_comp(c, a, f);
    case XA_CONCAT: return xp3_eval_concat(c, a, f);
    case XA_RANGE: return xp3_eval_range(c, a, f);
    case XA_ARITH: return xp3_eval_arith(c, a, f);
    case XA_UNARY: return xp3_eval_unary(c, a, f);
    case XA_UNION: case XA_INTERSECT: case XA_EXCEPT: return xp3_eval_set_op(c, a, f);
    case XA_MAP: return xp3_eval_map(c, a, f);
    case XA_ROOT: return xp3_eval_root(c, f);
    case XA_PATH: return xp3_eval_path(c, a, f);
    case XA_STEP: return xp3_eval_step(c, a, f);
    case XA_FILTER: return xp3_eval_filter(c, a, f);
    case XA_CALL: return xp3_eval_call(c, a, f);
    case XA_CAST: return xp3_eval_cast(c, a, f);
    case XA_CASTABLE: return xp3_eval_castable(c, a, f);
    case XA_INSTANCE_OF: return xp3_boolean_seq(c, xp3_seq_matches(c, a->seqtype, xp3_eval(c, a->kids[0], f)));
    case XA_TREAT:
    {
        Xp3Seq s = xp3_eval(c, a->kids[0], f);
        if (!xp3_seq_matches(c, a->seqtype, s)) xp3_raise(c, "XPDY0050", "the value does not match the sequence type of treat as");
        return s;
    }
    case XA_VAR:
    {
        // A capacity of n makes a push onto the result copy the items first.
        Xp3Seq s = a->captured ? c->closure[a->slot] : c->vars[a->slot];
        s.cap = s.n;
        return s;
    }
    case XA_HOST_VAR: return xp3_eval_host_var(c, a);
    case XA_HOST_CALL: return xp3_eval_host_call(c, a, f);
    case XA_FOR:
    {
        Xp3Seq in = xp3_eval(c, a->kids[0], f);
        Xp3Seq r = xp3_empty();
        for (size_t i = 0; i < in.n; i++)
        {
            c->vars[a->slot] = xp3_seq1(c, in.it[i]);
            Xp3Seq s = xp3_eval(c, a->kids[1], f);
            xp3_append(c, &r, &s);
        }
        return r;
    }
    case XA_SOME:
    case XA_EVERY:
    {
        bool some = a->kind == XA_SOME;
        Xp3Seq in = xp3_eval(c, a->kids[0], f);
        for (size_t i = 0; i < in.n; i++)
        {
            c->vars[a->slot] = xp3_seq1(c, in.it[i]);
            if (xp3_ebv(c, xp3_eval(c, a->kids[1], f)) == some) return xp3_boolean_seq(c, some);
        }
        return xp3_boolean_seq(c, !some);
    }
    case XA_IF: case XA_LET: break;
    case XA_VALUE:
    {
        Xp3Seq s = a->value;
        s.cap = s.n;
        return s;
    }
    case XA_INLINE: return xp3_eval_inline(c, a, f);
    case XA_DYNAMIC_CALL: return xp3_eval_dynamic_call(c, a, f);
    case XA_LOOKUP: return xp3_eval_lookup(c, a, f);
    case XA_MAP_CONSTRUCTOR: return xp3_eval_map_constructor(c, a, f);
    case XA_SQUARE_ARRAY: case XA_CURLY_ARRAY: return xp3_eval_array_constructor(c, a, f);
    case XA_PLACEHOLDER: break;
    case XA_NOT_IMPLEMENTED: xp3_not_implemented(c, a->str);
    }
    return xp3_empty();
}

static Xp3Seq xp3_eval(Xp3Ctx *c, Xp3Ast *a, Xp3Focus *f)
{
    if (++c->depth > XP3_MAX_DEPTH || (c->stack && !xp3_ctx_has_stack(c))) xp3_raise(c, "XPDY0130", "the evaluation nests too deeply");
    Xp3Seq s = xp3_eval_kind(c, a, f);
    c->depth--;
    return s;
}

// The result ///////////////////////////////////////////////////////////////////////////

static void xp3_result_json_value(Xp3Ctx *c, XmlDom *dom, XMQNode *e, Xp3Seq v);

/** Fill the element e with the single item it in the json mapping of xmq (maps_as_elements). */
static void xp3_result_json_item(Xp3Ctx *c, XmlDom *dom, XMQNode *e, Xp3Item it)
{
    if (it.t == XP3_MAP)
    {
        Xp3Map *m = it.v.map;
        Xp3MapEntry **es = xp3_map_entries(c, m);
        for (size_t i = 0; i < m->n; i++)
        {
            const char *key = xp3_to_string(c, es[i]->key);
            // Like the json reader: a key that is an NCName (but not _) names the element.
            bool plain = strcmp(key, "_") && xp3_is_name(key, false, false);
            XMQNode *k = xml_node_new_element(dom, plain ? key : "_", NULL);
            if (!plain) xml_node_set_attr(k, "_", NULL, key);
            xml_node_append_child(e, k);
            xp3_result_json_value(c, dom, k, es[i]->value);
        }
        return;
    }
    if (it.t == XP3_ARRAY)
    {
        Xp3Array *a = it.v.arr;
        xml_node_set_attr(e, "A", NULL, "");
        for (size_t i = 0; i < a->n; i++)
        {
            XMQNode *m = xml_node_new_element(dom, "_", NULL);
            xml_node_append_child(e, m);
            xp3_result_json_value(c, dom, m, a->m[i]);
        }
        return;
    }
    if (xp3_is_function_item(it.t)) xp3_raise(c, "SERE0021", "a function item has no json form in the result%s", "");
    if (it.t == XP3_NODE && (xml_node_kind(it.v.n) == XML_DOM_ELEMENT || xml_node_kind(it.v.n) == XML_DOM_DOCUMENT))
    {
        if (xml_node_kind(it.v.n) == XML_DOM_ELEMENT)
        {
            xml_node_append_child(e, xml_node_copy(dom, it.v.n, true));
        }
        else
        {
            for (XMQNode *k = xml_node_first_child(it.v.n); k; k = xml_node_next(k))
            {
                xml_node_append_child(e, xml_node_copy(dom, k, true));
            }
        }
        return;
    }
    const char *text = it.t == XP3_NODE ? xp3_string_value(c, it.v.n) : xp3_to_string(c, it);
    bool literal = it.t == XP3_BOOLEAN || (xp3_is_numeric(it.t) && json_is_number(text));
    if (!literal && (json_is_number(text) || json_is_keyword(text))) xml_node_set_attr(e, "S", NULL, "");
    xml_node_append_child(e, xml_node_new_text(dom, text));
}

/** Fill the element e with the value v: null for the empty sequence, an array for several items. */
static void xp3_result_json_value(Xp3Ctx *c, XmlDom *dom, XMQNode *e, Xp3Seq v)
{
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the result nests too deeply%s", "");
    if (v.n == 0)
    {
        xml_node_append_child(e, xml_node_new_text(dom, "null"));
    }
    else if (v.n == 1)
    {
        xp3_result_json_item(c, dom, e, v.it[0]);
    }
    else
    {
        xml_node_set_attr(e, "A", NULL, "");
        for (size_t i = 0; i < v.n; i++)
        {
            XMQNode *m = xml_node_new_element(dom, "_", NULL);
            xml_node_append_child(e, m);
            xp3_result_json_item(c, dom, m, v.it[i]);
        }
    }
    c->depth--;
}

typedef struct
{
    XMQNode *node;
    char *string;
    const char *type;
} Xp3ResultItem;

struct Xp3Result
{
    Xp3ResultItem *items;
    size_t size;
    // Why a map or an array has no element.
    bool has_element_error;
    Xp3Error element_error;
    // The nodes made by the evaluation, see Xp3Ctx.
    XmlDom *constructed;
    XMQNode **roots;
    size_t num_roots;
    XmlDom **docs;
    size_t num_docs;
    // What the context was to do when it was freed: the result can have nodes of fn:transform.
    struct Xp3OnFree *on_free;
};

/** The implicit timezone of the environment and the current dateTime. */
static void xp3_init_clock(Xp3Ctx *c)
{
    time_t now = time(NULL);
    struct tm local, utc;
    struct tm *p = localtime(&now);
    if (p) local = *p;
    p = p ? gmtime(&now) : NULL;
    c->implicit_tz = 0;
    if (p)
    {
        utc = *p;
        Xp3DateTime l, u;
        memset(&l, 0, sizeof(l));
        memset(&u, 0, sizeof(u));
        l.year = local.tm_year + 1900;
        l.month = (uint8_t)(local.tm_mon + 1);
        l.day = (uint8_t)local.tm_mday;
        l.hour = (uint8_t)local.tm_hour;
        l.minute = (uint8_t)local.tm_min;
        l.second = (uint8_t)(local.tm_sec > 59 ? 59 : local.tm_sec);
        u.year = utc.tm_year + 1900;
        u.month = (uint8_t)(utc.tm_mon + 1);
        u.day = (uint8_t)utc.tm_mday;
        u.hour = (uint8_t)utc.tm_hour;
        u.minute = (uint8_t)utc.tm_min;
        u.second = l.second;
        Xp3Duration d;
        xp3_dt_subtract(&l, &u, 0, &d);
        // Whole minutes within the range of timezones.
        if (d.seconds >= -14 * 3600 && d.seconds <= 14 * 3600) c->implicit_tz = (int)(d.seconds / 60);
    }
    if (xp3_dt_from_timeline((int64_t)now, 0, true, c->implicit_tz, &c->now) != XP3_DT_OK)
    {
        xp3_dt_parse("1970-01-01T00:00:00Z", XP3_DT_DATETIME, &c->now);
    }
}

static char *xp3_heap_strdup(const char *s)
{
    size_t n = strlen(s);
    char *r = (char*)malloc(n + 1);
    if (r) memcpy(r, s, n + 1);
    return r;
}

/** The canonical text of a function item, to compare results in the tests: an atomic
    value is xs:type "value", a node node PATH, a map map{KEY:(V, ...), ...} with the
    entries ordered by the text of the key, an array [(M, ...), ...], and a function
    function Q{uri}local#arity, or function anonymous#arity. */

static void xp3_canonical_seq(Xp3Ctx *c, Xp3StrBuf *b, Xp3Seq s)
{
    xp3_sb_str(c, b, "(");
    for (size_t i = 0; i < s.n; i++)
    {
        if (i) xp3_sb_str(c, b, ", ");
        xp3_canonical(c, b, s.it[i]);
    }
    xp3_sb_str(c, b, ")");
}

static int xp3_compare_cstr(const void *a, const void *b)
{
    return strcmp(*(const char *const*)a, *(const char *const*)b);
}

static void xp3_canonical(Xp3Ctx *c, Xp3StrBuf *b, Xp3Item it)
{
    if (it.t == XP3_NODE)
    {
        xp3_sb_str(c, b, "node ");
        xp3_sb_str(c, b, xp3_node_path(c, it.v.n));
    }
    else if (it.t == XP3_MAP)
    {
        Xp3Map *m = it.v.map;
        Xp3MapEntry **es = xp3_map_entries(c, m);
        const char **entries = (const char**)xp3_alloc(c, (m->n ? m->n : 1) * sizeof(const char*));
        for (size_t i = 0; i < m->n; i++)
        {
            Xp3StrBuf e = { NULL, 0, 0 };
            xp3_canonical(c, &e, es[i]->key);
            xp3_sb_str(c, &e, ":");
            xp3_canonical_seq(c, &e, es[i]->value);
            entries[i] = e.s;
        }
        qsort(entries, m->n, sizeof(const char*), xp3_compare_cstr);
        xp3_sb_str(c, b, "map{");
        for (size_t i = 0; i < m->n; i++)
        {
            if (i) xp3_sb_str(c, b, ", ");
            xp3_sb_str(c, b, entries[i]);
        }
        xp3_sb_str(c, b, "}");
    }
    else if (it.t == XP3_ARRAY)
    {
        xp3_sb_str(c, b, "[");
        for (size_t i = 0; i < it.v.arr->n; i++)
        {
            if (i) xp3_sb_str(c, b, ", ");
            xp3_canonical_seq(c, b, it.v.arr->m[i]);
        }
        xp3_sb_str(c, b, "]");
    }
    else if (it.t == XP3_FUNCTION)
    {
        Xp3Fn *fn = it.v.fn;
        char arity[32];
        snprintf(arity, sizeof(arity), "#%zu", fn->arity);
        xp3_sb_str(c, b, "function ");
        if (fn->local)
        {
            xp3_sb_str(c, b, "Q{");
            xp3_sb_str(c, b, fn->uri ? fn->uri : "");
            xp3_sb_str(c, b, "}");
            xp3_sb_str(c, b, fn->local);
        }
        else xp3_sb_str(c, b, "anonymous");
        xp3_sb_str(c, b, arity);
    }
    else
    {
        xp3_sb_str(c, b, xp3_type_name(it.t));
        xp3_sb_str(c, b, " \"");
        for (const char *p = xp3_to_string(c, it); *p; p++)
        {
            if (*p == '"' || *p == '\\') xp3_sb_add(c, b, "\\", 1);
            if (*p == '\n') xp3_sb_str(c, b, "\\n");
            else xp3_sb_add(c, b, p, 1);
        }
        xp3_sb_str(c, b, "\"");
    }
}

/** The checks of the decimal formats of the static context (XQuery 3.1 4.10). */
static void xp3_check_decimal_formats(Xp3Ctx *c)
{
    for (size_t i = 0; i < c->st->num_decimal_formats; i++)
    {
        const Xp3NamedDecimalFormat *d = &c->st->decimal_formats[i];
        const char *name = d->local ? d->local : "(unnamed)";
        for (size_t k = 0; k < i; k++)
        {
            const Xp3NamedDecimalFormat *o = &c->st->decimal_formats[k];
            if ((!d->local && !o->local) || (d->local && o->local && !strcmp(d->local, o->local) && xp3_same_uri(d->uri, o->uri)))
            {
                xp3_raise(c, "XQST0111", "the decimal format %s is declared twice", name);
            }
        }
        const Xp3DecimalFormat *df = &d->format;
        if (xp3_digit_zero(df->zero_digit) != df->zero_digit)
        {
            xp3_raise(c, "XQST0097", "the zero-digit of the decimal format %s is not a zero digit", name);
        }
        uint32_t chars[] =
        {
            df->decimal_separator, df->grouping_separator, df->exponent_separator, df->percent,
            df->per_mille, df->digit, df->pattern_separator,
        };
        size_t n = sizeof(chars) / sizeof(chars[0]);
        for (size_t a = 0; a < n; a++)
        {
            bool clash = chars[a] >= df->zero_digit && chars[a] <= df->zero_digit + 9;
            for (size_t b = a + 1; b < n && !clash; b++) clash = chars[a] == chars[b];
            if (clash) xp3_raise(c, "XQST0098", "two properties of the decimal format %s have the same character", name);
        }
    }
}

// The compiled expression ///////////////////////////////////////////////////////////////

static void xp3_set_static(Xp3Static *st, const Xp3Settings *settings)
{
    memset(st, 0, sizeof(*st));
    if (!settings) return;
    st->namespaces = settings->namespaces;
    st->num_namespaces = settings->num_namespaces;
    st->decimal_formats = settings->decimal_formats;
    st->num_decimal_formats = settings->num_decimal_formats;
    st->base_uri = settings->base_uri;
    st->default_collation_uri = settings->default_collation;
    st->collation_aliases = settings->collation_aliases;
    st->num_collation_aliases = settings->num_collation_aliases;
    const char *den = settings->default_element_namespace;
    st->default_element_namespace = den && den[0] ? den : NULL;
    st->no_predeclared = settings->no_predeclared;
    st->names = settings->names;
}

static void xp3_syntax_error(Xp3Error *error, const Xp3SyntaxError *se)
{
    snprintf(error->code, sizeof(error->code), "XPST0003");
    xp3_copy_message(error->message, sizeof(error->message), se->message);
    error->has_position = true;
    error->line = se->line;
    error->col = se->col;
}

/** Build the parse tree, an expression or (when type) the sequence type of "() instance of T". */
static Xp3Expr *xp3_compile_tree(XMQDoc *tree, bool type, const Xp3Settings *settings, Xp3Error *error)
{
    Xp3Expr *e = (Xp3Expr*)calloc(1, sizeof(Xp3Expr));
    if (!e)
    {
        snprintf(error->code, sizeof(error->code), "XPDY0130");
        snprintf(error->message, sizeof(error->message), "out of memory");
        return NULL;
    }
    e->arena.next_size = XP3_EXPR_BLOCK_SIZE;
    xp3_set_static(&e->st, settings);

    Xp3Ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    Xp3Ctx *c = &ctx;
    jmp_buf here;
    c->on_error = &here;
    c->error = error;
    c->arena = &e->arena;
    c->st = &e->st;
    if (setjmp(here))
    {
        xp3_expr_free(e);
        return NULL;
    }
    xp3_check_decimal_formats(c);
    if (e->st.default_collation_uri) e->st.default_collation = xp3_find_collation(c, e->st.default_collation_uri);
    XMQNode *root = xml_dom_root_element(xmq_get_dom(tree));
    if (!type)
    {
        e->ast = xp3_build(c, root);
        e->num_slots = c->num_slots;
        return e;
    }
    // The text is one sequence type when the whole expression is the instance of.
    while (!xp3_named(root, "InstanceofExpr") && xp3_num_elements(root) == 1) root = xp3_first_element(root);
    if (!xp3_named(root, "InstanceofExpr")) xp3_raise(c, "XPST0003", "the text is not a sequence type%s", "");
    const char *later = NULL;
    e->type = xp3_build_seqtype(c, xp3_next_element(xp3_first_element(root)), &later);
    if (later) xp3_not_implemented(c, later);
    return e;
}

Xp3Expr *xp3_compile(const char *expr, const Xp3Settings *settings, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    memset(error, 0, sizeof(*error));

    Xp3SyntaxError se;
    Xp3Expr *e = NULL;
    XMQDoc *tree = xmq_new_doc();
    if (xp3_parse_expression(tree, expr, NULL, &se)) e = xp3_compile_tree(tree, false, settings, error);
    else xp3_syntax_error(error, &se);
    // The syntax tree has copies of the names and texts.
    xmqFreeDoc(tree);
    return e;
}

Xp3Expr *xp3_compile_type(const char *type, const Xp3Settings *settings, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    memset(error, 0, sizeof(*error));

    static const char before[] = "() instance of ";
    size_t n = strlen(before), tn = strlen(type);
    char *expr = (char*)malloc(n + tn + 1);
    if (!expr)
    {
        snprintf(error->code, sizeof(error->code), "XPDY0130");
        snprintf(error->message, sizeof(error->message), "out of memory");
        return NULL;
    }
    memcpy(expr, before, n);
    memcpy(expr + n, type, tn + 1);
    Xp3SyntaxError se;
    Xp3Expr *e = NULL;
    XMQDoc *tree = xmq_new_doc();
    if (xp3_parse_expression(tree, expr, NULL, &se)) e = xp3_compile_tree(tree, true, settings, error);
    else
    {
        xp3_syntax_error(error, &se);
        if (error->line == 1 && error->col > n) error->col -= n;
    }
    xmqFreeDoc(tree);
    free(expr);
    return e;
}

void xp3_expr_free(Xp3Expr *e)
{
    if (!e) return;
    xp3_free_blocks(e->arena.blocks);
    free(e);
}

// The arenas of an evaluation ///////////////////////////////////////////////////////////

/* What xp3_enter changes in the context. The caller does setjmp(here) after xp3_enter. */
typedef struct
{
    jmp_buf here;
    Xp3Arena temp;
    // The fields of the context before.
    jmp_buf *on_error;
    Xp3Error *error;
    Xp3Arena *arena;
    const Xp3Static *st;
    const Xp3Host *host;
    const Xp3Collation *collation;
    size_t depth;
    Xp3Seq *vars;
    Xp3Seq *closure;
    XMQNode *context_doc;
    size_t num_json_docs;
} Xp3Entry;

/** Start an evaluation that raises its errors to en->here: it has an arena of its own and
    the static context st. */
static void xp3_enter(Xp3Ctx *c, Xp3Entry *en, const Xp3Static *st, Xp3Error *error)
{
    memset(error, 0, sizeof(*error));
    en->on_error = c->on_error;
    en->error = c->error;
    en->arena = c->arena;
    en->st = c->st;
    en->host = c->host;
    en->collation = c->collation;
    en->depth = c->depth;
    en->vars = c->vars;
    en->closure = c->closure;
    en->context_doc = c->context_doc;
    en->num_json_docs = c->num_json_docs;

    memset(&en->temp, 0, sizeof(en->temp));
    en->temp.below = c->arena;
    en->temp.level = c->arena->level + 1;
    if (c->spare)
    {
        en->temp.blocks = c->spare;
        c->spare = NULL;
    }
    c->on_error = &en->here;
    c->error = error;
    c->arena = &en->temp;
    c->st = st;
    c->collation = st ? st->default_collation : NULL;
    c->closure = NULL;
}

/** Free the blocks of an arena that is no longer used, but keep one for the next evaluation. */
static void xp3_release(Xp3Ctx *c, Xp3Arena *a)
{
    Xp3Block *b = a->blocks;
    a->blocks = NULL;
    while (b)
    {
        Xp3Block *n = b->next;
        if (!c->spare && b->size == XP3_BLOCK_SIZE)
        {
            b->next = NULL;
            b->used = 0;
            c->spare = b;
        }
        else free(b);
        b = n;
    }
}

/** End an evaluation, also after an error. */
static void xp3_leave(Xp3Ctx *c, Xp3Entry *en)
{
    // The scopes that the host left open when a callback failed.
    while (c->arena->level > en->temp.level)
    {
        Xp3Arena *a = c->arena;
        c->arena = a->below;
        xp3_release(c, a);
        free(a);
    }
    xp3_free_json_docs(c, en->num_json_docs);
    xp3_release(c, &en->temp);
    c->on_error = en->on_error;
    c->error = en->error;
    c->arena = en->arena;
    c->st = en->st;
    c->host = en->host;
    c->collation = en->collation;
    c->depth = en->depth;
    c->vars = en->vars;
    c->closure = en->closure;
    c->context_doc = en->context_doc;
}

/* A map, array or function whose content is still to be copied. */
typedef struct Xp3CopyWork
{
    struct Xp3CopyWork *next;
    Xp3Item from, to;
} Xp3CopyWork;

static void xp3_copy_later(Xp3Ctx *c, Xp3CopyWork **work, Xp3Item from, Xp3Item to)
{
    Xp3CopyWork *w = (Xp3CopyWork*)xp3_alloc(c, sizeof(Xp3CopyWork));
    w->from = from;
    w->to = to;
    w->next = *work;
    *work = w;
}

static const char *xp3_copy_string(Xp3Ctx *c, Xp3Arena *to, const char *s)
{
    return s ? xp3_strdup_in(c, to, s) : NULL;
}

/** Copy the item to the arena. A map, an array or a function that is there or lower already
    is shared. */
static Xp3Item xp3_copy_item(Xp3Ctx *c, Xp3Arena *to, Xp3CopyWork **work, Xp3Item it)
{
    Xp3Item r = it;
    if (it.t == XP3_NODE) return r;
    if (it.t == XP3_MAP)
    {
        Xp3Map *m = it.v.map;
        if (m->level <= to->level) return r;
        if (!m->copy || m->copy->level > to->level)
        {
            m->copy = (Xp3Map*)xp3_alloc_in(c, to, sizeof(Xp3Map));
            m->copy->level = to->level;
            xp3_copy_later(c, work, it, xp3_map_item(m->copy));
        }
        return xp3_map_item(m->copy);
    }
    if (it.t == XP3_ARRAY)
    {
        Xp3Array *a = it.v.arr;
        if (a->level <= to->level) return r;
        if (!a->copy || a->copy->level > to->level)
        {
            a->copy = (Xp3Array*)xp3_alloc_in(c, to, sizeof(Xp3Array));
            a->copy->level = to->level;
            xp3_copy_later(c, work, it, xp3_array_item(a->copy));
        }
        return xp3_array_item(a->copy);
    }
    if (it.t == XP3_FUNCTION)
    {
        Xp3Fn *fn = it.v.fn;
        if (fn->level <= to->level) return r;
        if (!fn->copy || fn->copy->level > to->level)
        {
            fn->copy = (Xp3Fn*)xp3_alloc_in(c, to, sizeof(Xp3Fn));
            fn->copy->level = to->level;
            xp3_copy_later(c, work, it, xp3_function_item(fn->copy));
        }
        return xp3_function_item(fn->copy);
    }
    int p = xp3_primitive(it.t);
    if (xp3_is_stringlike(it.t)) r.v.s = xp3_copy_string(c, to, it.v.s);
    else if (p == XP3_QNAME || p == XP3_NOTATION)
    {
        r.v.q.uri = xp3_copy_string(c, to, it.v.q.uri);
        r.v.q.prefix = xp3_copy_string(c, to, it.v.q.prefix);
        r.v.q.local = xp3_copy_string(c, to, it.v.q.local);
    }
    else if (p == XP3_HEX_BINARY || p == XP3_BASE64_BINARY)
    {
        unsigned char *bytes = (unsigned char*)xp3_alloc_in(c, to, it.v.bin.len + 1);
        if (it.v.bin.len) memcpy(bytes, it.v.bin.bytes, it.v.bin.len);
        r.v.bin.bytes = bytes;
    }
    return r;
}

static Xp3Seq xp3_copy_items(Xp3Ctx *c, Xp3Arena *to, Xp3CopyWork **work, Xp3Seq s)
{
    Xp3Seq r = xp3_empty();
    if (!s.n) return r;
    r.it = (Xp3Item*)xp3_alloc_in(c, to, s.n * sizeof(Xp3Item));
    r.n = r.cap = s.n;
    for (size_t i = 0; i < s.n; i++) r.it[i] = xp3_copy_item(c, to, work, s.it[i]);
    return r;
}

static Xp3Seq *xp3_copy_seqs(Xp3Ctx *c, Xp3Arena *to, Xp3CopyWork **work, const Xp3Seq *s, size_t n)
{
    Xp3Seq *r = (Xp3Seq*)xp3_alloc_in(c, to, (n ? n : 1) * sizeof(Xp3Seq));
    for (size_t i = 0; i < n; i++) r[i] = xp3_copy_items(c, to, work, s[i]);
    return r;
}

/** The node in the arena, the nodes and entries that are there or lower already are shared. */
static Xp3MapNode *xp3_copy_map_node(Xp3Ctx *c, Xp3Arena *to, Xp3CopyWork **work, Xp3MapNode *node)
{
    if (node->level <= to->level) return node;
    if (node->copy && node->copy->level <= to->level) return node->copy;
    Xp3MapNode *r = (Xp3MapNode*)xp3_alloc_in(c, to, sizeof(Xp3MapNode));
    r->level = to->level;
    r->used = node->used;
    r->num = node->num;
    r->slots = (Xp3MapSlot*)xp3_alloc_in(c, to, node->num * sizeof(Xp3MapSlot));
    for (uint32_t i = 0; i < node->num; i++)
    {
        Xp3MapEntry *e = node->slots[i].entry;
        if (!e)
        {
            r->slots[i].node = xp3_copy_map_node(c, to, work, node->slots[i].node);
            continue;
        }
        if (e->level > to->level && (!e->copy || e->copy->level > to->level))
        {
            Xp3MapEntry *n = (Xp3MapEntry*)xp3_alloc_in(c, to, sizeof(Xp3MapEntry));
            n->key = xp3_copy_item(c, to, work, e->key);
            n->value = xp3_copy_items(c, to, work, e->value);
            n->hash = e->hash;
            n->number = e->number;
            n->level = to->level;
            e->copy = n;
        }
        r->slots[i].entry = e->level > to->level ? e->copy : e;
    }
    node->copy = r;
    return r;
}

static void xp3_copy_fn(Xp3Ctx *c, Xp3Arena *to, Xp3CopyWork **work, const Xp3Fn *from, Xp3Fn *r)
{
    int level = r->level;
    *r = *from;
    r->level = level;
    r->copy = NULL;
    r->uri = xp3_copy_string(c, to, from->uri);
    r->prefix = xp3_copy_string(c, to, from->prefix);
    r->local = xp3_copy_string(c, to, from->local);
    if (from->focus.has_item) r->focus.item = xp3_copy_item(c, to, work, from->focus.item);
    switch (from->kind)
    {
    case XP3_FI_BUILTIN:
    case XP3_FI_CONSTRUCTOR:
    case XP3_FI_HOST:
        // The call can be made by fn:function-lookup in the arena of the evaluation. A call
        // of the function has its own arguments, so those of the call are not used.
        r->def = (Xp3Ast*)xp3_alloc_in(c, to, sizeof(Xp3Ast));
        *r->def = *from->def;
        r->def->uri = xp3_copy_string(c, to, from->def->uri);
        r->def->local = xp3_copy_string(c, to, from->def->local);
        r->def->kids = NULL;
        break;
    case XP3_FI_INLINE:
        // The function itself is in the compiled expression.
        r->closure = xp3_copy_seqs(c, to, work, from->closure, from->def->num_captures);
        break;
    case XP3_FI_PARTIAL:
        r->base = xp3_copy_item(c, to, work, from->base);
        r->args = xp3_copy_seqs(c, to, work, from->args, from->num_args);
        r->bound = (bool*)xp3_alloc_in(c, to, (from->num_args ? from->num_args : 1) * sizeof(bool));
        memcpy(r->bound, from->bound, from->num_args * sizeof(bool));
        break;
    case XP3_FI_RANDOM:
        break;
    }
}

/** Copy the sequence to a lower arena. A work list instead of recursion: the nesting of the
    maps, arrays and functions has no limit. */
static Xp3Seq xp3_copy_seq(Xp3Ctx *c, Xp3Arena *to, Xp3Seq s)
{
    Xp3CopyWork *work = NULL;
    Xp3Seq r = xp3_copy_items(c, to, &work, s);
    while (work)
    {
        Xp3CopyWork *w = work;
        work = w->next;
        if (w->from.t == XP3_MAP)
        {
            const Xp3Map *m = w->from.v.map;
            Xp3Map *n = w->to.v.map;
            n->n = m->n;
            n->next_number = m->next_number;
            n->key_type = m->key_type;
            n->value_type = m->value_type;
            n->min_items = m->min_items;
            n->max_items = m->max_items;
            n->root = m->root ? xp3_copy_map_node(c, to, &work, m->root) : NULL;
        }
        else if (w->from.t == XP3_ARRAY)
        {
            w->to.v.arr->n = w->from.v.arr->n;
            w->to.v.arr->m = xp3_copy_seqs(c, to, &work, w->from.v.arr->m, w->from.v.arr->n);
        }
        else xp3_copy_fn(c, to, &work, w->from.v.fn, w->to.v.fn);
    }
    return r;
}

static Xp3Value *xp3_copy_value(Xp3Ctx *c, Xp3Arena *to, Xp3Seq s)
{
    Xp3Value *v = (Xp3Value*)xp3_alloc_in(c, to, sizeof(Xp3Value));
    v->s = xp3_copy_seq(c, to, s);
    v->level = to->level;
    return v;
}

/** Copy the value to the arena, which is below the current one or the lowest. */
static const Xp3Value *xp3_copy_down(Xp3Ctx *c, Xp3Arena *to, const Xp3Value *v, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    const Xp3Value *r = xp3_copy_value(c, to, v->s);
    xp3_leave(c, &en);
    return r;
}

// The context ///////////////////////////////////////////////////////////////////////////

Xp3Ctx *xp3_ctx_new(const Xp3Settings *settings, const Xp3Host *host)
{
    Xp3Ctx *c = (Xp3Ctx*)calloc(1, sizeof(Xp3Ctx));
    if (!c) return NULL;
    c->arena = &c->lasting;
    c->host = host;
    if (settings)
    {
        c->resources = settings->resources;
        c->num_resources = settings->num_resources;
        c->permissions = settings->permissions;
        c->transform = settings->transform;
        c->transform_data = settings->transform_data;
        c->documents = settings->documents;
        c->num_documents = settings->num_documents;
        c->collections = settings->collections;
        c->num_collections = settings->num_collections;
        c->has_random_seed = settings->random_seed != NULL;
        if (settings->random_seed) c->random_seed = *settings->random_seed;
    }
    xp3_init_clock(c);
    return c;
}

XMQPermissions *xp3_ctx_permissions(const Xp3Ctx *c)
{
    return c->permissions;
}

typedef struct Xp3OnFree
{
    void (*fn)(void *data);
    void *data;
    struct Xp3OnFree *next;
} Xp3OnFree;

bool xp3_ctx_on_free(Xp3Ctx *c, void (*fn)(void *data), void *data)
{
    Xp3OnFree *f = (Xp3OnFree*)malloc(sizeof(Xp3OnFree));
    if (!f) return false;
    f->fn = fn;
    f->data = data;
    f->next = c->on_free;
    c->on_free = f;
    return true;
}

static void xp3_run_on_free(Xp3OnFree **list)
{
    while (*list)
    {
        Xp3OnFree *f = *list;
        *list = f->next;
        f->fn(f->data);
        free(f);
    }
}

void xp3_ctx_free(Xp3Ctx *c)
{
    if (!c) return;
    // Before the memory of the context, a value can still be used by them.
    xp3_run_on_free(&c->on_free);
    while (c->arena != &c->lasting) xp3_scope_leave(c, NULL, NULL);
    xp3_free_regexes(c);
    xp3_free_constructed(c->roots, c->num_roots, c->constructed, c->docs, c->num_docs);
    xp3_free_json_docs(c, 0);
    free(c->json_docs);
    xp3_free_blocks(c->spare);
    xp3_free_blocks(c->lasting.blocks);
    free(c);
}

bool xp3_scope_enter(Xp3Ctx *c)
{
    Xp3Arena *a = (Xp3Arena*)calloc(1, sizeof(Xp3Arena));
    if (!a) return false;
    a->below = c->arena;
    a->level = c->arena->level + 1;
    if (c->spare)
    {
        a->blocks = c->spare;
        c->spare = NULL;
    }
    c->arena = a;
    return true;
}

/** An address in the current frame, also when the sanitizers move the variables to the heap. */
static const char *xp3_stack_position(void)
{
#if defined(__GNUC__) || defined(__clang__)
    return (const char*)__builtin_frame_address(0);
#else
    volatile char here = 0;
    return (const char*)&here;
#endif
}

void xp3_ctx_limit_stack(Xp3Ctx *c)
{
    size_t size = 1024 * 1024;
#if defined(__unix__) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
    size = 8 * size;
#endif
#if (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
    struct rlimit limit;
    if (getrlimit(RLIMIT_STACK, &limit) == 0 && limit.rlim_cur != RLIM_INFINITY) size = (size_t)limit.rlim_cur;
#endif
    c->stack = xp3_stack_position();
    c->max_stack = size / 8 * 7;
}

void xp3_ctx_share_stack(Xp3Ctx *c, const Xp3Ctx *other)
{
    c->stack = other->stack;
    c->max_stack = other->max_stack;
}

bool xp3_ctx_has_stack(const Xp3Ctx *c)
{
    // The addresses are compared as integers: they point into different stack frames, and
    // comparing or subtracting such pointers is undefined (asan pointer-compare reports it).
    uintptr_t here = (uintptr_t)xp3_stack_position();
    uintptr_t start = (uintptr_t)c->stack;
    return !c->stack || (size_t)(here < start ? start - here : here - start) < c->max_stack;
}

bool xp3_ctx_dynamic_call(const Xp3Ctx *c)
{
    return c->dynamic_call;
}

bool xp3_ctx_in_inline_function(const Xp3Ctx *c)
{
    return c->closure != NULL;
}

const Xp3Value *xp3_value_in_order(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    Xp3Seq s = xp3_empty();
    for (size_t i = 0; i < v->s.n; i++) xp3_seq_push(c, &s, v->s.it[i]);
    xp3_sort_nodes(&s);
    const Xp3Value *r = xp3_copy_value(c, en.temp.below, s);
    xp3_leave(c, &en);
    return r;
}

size_t xp3_scope_level(const Xp3Ctx *c)
{
    return c->arena->level;
}

const Xp3Value *xp3_scope_leave(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error)
{
    Xp3Arena *a = c->arena;
    if (v && v->level >= a->level) v = xp3_copy_down(c, a->below, v, error);
    c->arena = a->below;
    xp3_release(c, a);
    free(a);
    return v;
}

/** Evaluate the expression in the arena of the evaluation. */
static Xp3Seq xp3_eval_expr(Xp3Ctx *c, const Xp3Expr *e, const Xp3ContextItem *context)
{
    if (e->num_slots) c->vars = (Xp3Seq*)xp3_alloc(c, e->num_slots * sizeof(Xp3Seq));
    Xp3Focus f;
    memset(&f, 0, sizeof(f));
    c->context_doc = NULL;
    if (context && context->value)
    {
        f.item = context->value->s.it[context->index];
        f.has_item = true;
        f.pos = context->pos;
        f.size = context->size;
        if (f.item.t == XP3_NODE)
        {
            XMQNode *root = xp3_root(f.item.v.n);
            if (xml_node_kind(root) == XML_DOM_DOCUMENT) c->context_doc = root;
        }
    }
    return xp3_eval(c, e->ast, &f);
}

const Xp3Value *xp3_run(Xp3Ctx *c, const Xp3Expr *e, const Xp3ContextItem *context, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    if (e->ast->kind == XA_HOST_VAR && c->host && c->host->variable)
    {
        // The value of a variable is used as it is, not copied.
        memset(error, 0, sizeof(*error));
        return c->host->variable(c->host->data, e->ast->slot, error);
    }
    Xp3Entry en;
    xp3_enter(c, &en, &e->st, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    const Xp3Value *v = xp3_copy_value(c, en.temp.below, xp3_eval_expr(c, e, context));
    xp3_leave(c, &en);
    return v;
}

bool xp3_run_boolean(Xp3Ctx *c, const Xp3Expr *e, const Xp3ContextItem *context, bool *result, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, &e->st, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    *result = xp3_ebv(c, xp3_eval_expr(c, e, context));
    xp3_leave(c, &en);
    return true;
}

// Patterns //////////////////////////////////////////////////////////////////////////////

/* A pattern (XSLT 3.0, 5.5.2) is an expression of a restricted form. A node n matches when
   some ancestor x of n, or n itself, has n in the value of the expression with x as the
   context. A path is matched from right to left: the last step must select n, and then the
   rest must match the parent of n (or an ancestor for the descendant axes). Only a step with
   a predicate that can depend on the position is evaluated from the parent. */

static void xp3_bad_pattern(Xp3Ctx *c, const char *what)
{
    xp3_raise(c, "XTSE0340", "%s is not allowed in a pattern", what);
}

/** Whether the value of the predicate can depend on position() or last(), or be a number. */
static bool xp3_uses_position(const Xp3Ast *a)
{
    if (!a) return false;
    if (a->kind == XA_CALL && (a->op == XP3_FN_POSITION || a->op == XP3_FN_LAST)) return true;
    // A function item can be one of them.
    if (a->kind == XA_FUNCTION_REF || a->kind == XA_DYNAMIC_CALL) return true;
    if (a->kind == XA_CALL && a->op == XP3_FN_FUNCTION_LOOKUP) return true;
    for (size_t i = 0; i < a->num_kids; i++) if (xp3_uses_position(a->kids[i])) return true;
    for (size_t i = 0; i < a->num_captures; i++) if (xp3_uses_position(a->captures[i])) return true;
    return false;
}

static bool xp3_is_boolean_predicate(const Xp3Ast *a)
{
    switch (a->kind)
    {
    case XA_OR: case XA_AND: case XA_GENERAL_COMP: case XA_VALUE_COMP: case XA_NODE_COMP: case XA_STEP:
    case XA_UNION: case XA_INTERSECT: case XA_EXCEPT: case XA_ROOT: case XA_STRING: case XA_CASTABLE:
    case XA_INSTANCE_OF: case XA_SOME: case XA_EVERY:
        return !xp3_uses_position(a);
    case XA_PATH:
        // The last part of a path can be any expression, eg a/count(b).
        return a->kids[1]->kind == XA_STEP && !xp3_uses_position(a);
    case XA_CALL:
        switch (a->op)
        {
        case XP3_FN_BOOLEAN: case XP3_FN_NOT: case XP3_FN_TRUE: case XP3_FN_FALSE: case XP3_FN_EMPTY:
        case XP3_FN_EXISTS: case XP3_FN_CONTAINS: case XP3_FN_STARTS_WITH: case XP3_FN_ENDS_WITH:
        case XP3_FN_MATCHES: case XP3_FN_DEEP_EQUAL: case XP3_FN_HAS_CHILDREN: case XP3_FN_LANG:
            return !xp3_uses_position(a);
        }
        return false;
    }
    return false;
}

static void xp3_mark_predicates(Xp3Ast *a, size_t first)
{
    a->any_position = true;
    for (size_t i = first; i < a->num_kids; i++) if (!xp3_is_boolean_predicate(a->kids[i])) a->any_position = false;
}

static void xp3_check_pattern(Xp3Ctx *c, Xp3Ast *a, bool first);

static void xp3_check_pattern_function(Xp3Ctx *c, Xp3Ast *a)
{
    bool ok;
    if (a->kind == XA_HOST_CALL) ok = !strcmp(a->local, "key") && a->uri && !strcmp(a->uri, XP3_FN_NS);
    else if (a->op == XP3_FN_ROOT) ok = a->num_kids == 0;
    else ok = a->op == XP3_FN_DOC || a->op == XP3_FN_ID || a->op == XP3_FN_ELEMENT_WITH_ID;
    if (!ok) xp3_raise(c, "XTSE0340", "the function %s cannot begin a pattern", a->local ? a->local : "");
    for (size_t i = 0; i < a->num_kids; i++)
    {
        int k = a->kids[i]->kind;
        bool literal = k == XA_STRING || k == XA_INTEGER || k == XA_DECIMAL || k == XA_DOUBLE;
        if ((!literal && k != XA_HOST_VAR) || a->kids[i]->in_parentheses) xp3_bad_pattern(c, "an argument that is not a variable or a literal");
    }
}

/** Check the form of a pattern that selects nodes. first is false to the right of a slash. */
static void xp3_check_pattern(Xp3Ctx *c, Xp3Ast *a, bool first)
{
    switch (a->kind)
    {
    case XA_UNION: case XA_INTERSECT: case XA_EXCEPT:
        if (!first && !a->in_parentheses) xp3_bad_pattern(c, "this operator");
        // Every operand is a path of its own.
        for (size_t i = 0; i < a->num_kids; i++) xp3_check_pattern(c, a->kids[i], true);
        return;
    case XA_PATH:
        if (!first && !a->in_parentheses) xp3_bad_pattern(c, "this path");
        xp3_check_pattern(c, a->kids[0], true);
        xp3_check_pattern(c, a->kids[1], false);
        return;
    case XA_ROOT:
        if (!first) xp3_bad_pattern(c, "a / here");
        return;
    case XA_STEP:
        if (a->op != XP3_AXIS_CHILD && a->op != XP3_AXIS_DESCENDANT && a->op != XP3_AXIS_ATTRIBUTE &&
            a->op != XP3_AXIS_SELF && a->op != XP3_AXIS_DESCENDANT_OR_SELF) xp3_bad_pattern(c, "this axis");
        // document-node() is a test of the node itself.
        if (first && a->abbreviated && a->test == XP3_TEST_DOCUMENT) a->op = XP3_AXIS_SELF;
        xp3_mark_predicates(a, 0);
        return;
    case XA_FILTER:
    {
        Xp3Ast *e = a->kids[0];
        xp3_mark_predicates(a, 1);
        if (e->in_parentheses) xp3_check_pattern(c, e, first);
        else if (first && (e->kind == XA_CALL || e->kind == XA_HOST_CALL)) xp3_check_pattern_function(c, e);
        else if (!first || e->kind != XA_HOST_VAR) xp3_bad_pattern(c, "this expression with a predicate");
        return;
    }
    case XA_HOST_VAR:
        if (!first) xp3_bad_pattern(c, "a variable after a /");
        if (a->in_parentheses) xp3_bad_pattern(c, "a variable in parentheses");
        return;
    case XA_CALL: case XA_HOST_CALL:
        if (!first || a->in_parentheses) xp3_bad_pattern(c, "a function call here");
        xp3_check_pattern_function(c, a);
        return;
    case XA_CONTEXT:
        xp3_bad_pattern(c, "the context item . as a part");
        return;
    case XA_NOT_IMPLEMENTED:
        xp3_not_implemented(c, a->str);
    }
    xp3_bad_pattern(c, "this expression");
}

static bool xp3_is_item_pattern(const Xp3Ast *a)
{
    return !a->in_parentheses && (a->kind == XA_CONTEXT || (a->kind == XA_FILTER && a->kids[0]->kind == XA_CONTEXT && !a->kids[0]->in_parentheses));
}

Xp3Expr *xp3_compile_pattern(const char *pattern, const Xp3Settings *settings, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Expr *e = xp3_compile(pattern, settings, error);
    if (!e) return NULL;
    Xp3Ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    Xp3Ctx *c = &ctx;
    jmp_buf here;
    c->on_error = &here;
    c->error = error;
    c->arena = &e->arena;
    c->st = &e->st;
    if (setjmp(here))
    {
        xp3_expr_free(e);
        return NULL;
    }
    if (!xp3_is_item_pattern(e->ast)) xp3_check_pattern(c, e->ast, true);
    return e;
}

static bool xp3_is_split(const Xp3Ast *a)
{
    return a->kind == XA_UNION;
}

/** A chain of unions is nested to the left or is one node with many kids. */
static size_t xp3_count_alternatives(const Xp3Ast *a)
{
    if (!xp3_is_split(a)) return 1;
    size_t n = 0;
    for (size_t i = 0; i < a->num_kids; i++) n += xp3_count_alternatives(a->kids[i]);
    return n;
}

static Xp3Ast *xp3_alternative(Xp3Ast *a, size_t i)
{
    while (xp3_is_split(a))
    {
        size_t k = 0;
        for (size_t n = xp3_count_alternatives(a->kids[k]); i >= n; n = xp3_count_alternatives(a->kids[k]))
        {
            i -= n;
            k++;
        }
        a = a->kids[k];
    }
    return a;
}

size_t xp3_pattern_size(const Xp3Expr *p)
{
    return xp3_count_alternatives(p->ast);
}

double xp3_pattern_priority(const Xp3Expr *p, size_t i)
{
    const Xp3Ast *a = xp3_alternative(p->ast, i);
    if (xp3_is_item_pattern(a)) return a->kind == XA_CONTEXT ? -1 : 1;
    while ((a->kind == XA_INTERSECT || a->kind == XA_EXCEPT) && !a->in_parentheses) a = a->kids[0];
    if (a->in_parentheses) return 0.5;
    if (a->kind == XA_ROOT) return -0.5;
    if (a->kind != XA_STEP || a->num_kids) return 0.5;
    if (a->test == XP3_TEST_DOCUMENT && a->element_test) a = a->element_test;
    switch (a->test)
    {
    case XP3_TEST_NAME:
        if (a->wildcard_uri && a->wildcard_local) return -0.5;
        return a->wildcard_uri || a->wildcard_local ? -0.25 : 0;
    case XP3_TEST_ELEMENT: case XP3_TEST_ATTRIBUTE:
        if (a->wildcard_local) return a->has_type_name ? 0 : -0.5;
        return a->has_type_name ? 0.25 : 0;
    case XP3_TEST_PI:
        return a->local ? 0 : -0.5;
    }
    return -0.5;
}

static bool xp3_has_node(Xp3Seq s, XMQNode *n)
{
    for (size_t i = 0; i < s.n; i++) if (s.it[i].t == XP3_NODE && s.it[i].v.n == n) return true;
    return false;
}

static Xp3Focus xp3_single_focus(Xp3Item it)
{
    Xp3Focus f;
    f.item = it;
    f.has_item = true;
    f.pos = f.size = 1;
    return f;
}

/** Whether the item is kept by the predicates from kid number first when it is alone. */
static bool xp3_passes(Xp3Ctx *c, Xp3Ast *a, size_t first, Xp3Item it)
{
    Xp3Seq s = xp3_seq1(c, it);
    for (size_t i = first; i < a->num_kids && s.n; i++) s = xp3_apply_predicate(c, s, a->kids[i]);
    return s.n > 0;
}

/** Whether a node of this kind can be on the axis of the step. */
static bool xp3_on_axis(const Xp3Ast *a, XMQNode *n)
{
    XmlNodeKind k = xml_node_kind(n);
    if (a->op == XP3_AXIS_ATTRIBUTE) return k == XML_DOM_ATTRIBUTE;
    if (a->op == XP3_AXIS_CHILD || a->op == XP3_AXIS_DESCENDANT) return !xp3_is_attr_or_ns(n) && k != XML_DOM_DOCUMENT;
    return true;
}

static bool xp3_pattern_matches(Xp3Ctx *c, Xp3Ast *a, XMQNode *n);

/** The step selects n from the node x, or from some node when x is NULL. */
static bool xp3_step_selects(Xp3Ctx *c, Xp3Ast *a, XMQNode *x, XMQNode *n)
{
    if (!a->num_kids) return true;
    if (a->any_position) return xp3_passes(c, a, 0, xp3_node_item(n));
    Xp3Focus f = xp3_single_focus(xp3_node_item(x));
    return xp3_has_node(xp3_eval_step(c, a, &f), n);
}

/** Whether left matches some node x, or is NULL, and the step a selects n from x. */
static bool xp3_matches_step(Xp3Ctx *c, Xp3Ast *left, Xp3Ast *a, XMQNode *n)
{
    if (!xp3_on_axis(a, n) || !xp3_test_matches(a, n)) return false;
    XMQNode *p = xp3_parent(n);
    switch (a->op)
    {
    case XP3_AXIS_CHILD: case XP3_AXIS_ATTRIBUTE:
        // A node without a parent matches the first step as if it had one.
        if (!p) return !left && xp3_passes(c, a, 0, xp3_node_item(n));
        return (!left || xp3_pattern_matches(c, left, p)) && xp3_step_selects(c, a, p, n);
    case XP3_AXIS_SELF:
        return (!left || xp3_pattern_matches(c, left, n)) && xp3_passes(c, a, 0, xp3_node_item(n));
    }
    if (a->op == XP3_AXIS_DESCENDANT_OR_SELF) p = n;
    // Without predicates any ancestor will do.
    if (!left && !a->num_kids) return p != NULL;
    for (; p; p = xp3_parent(p)) if ((!left || xp3_pattern_matches(c, left, p)) && xp3_step_selects(c, a, p, n)) return true;
    return false;
}

/** Whether the pattern has a / that needs a document node. */
static bool xp3_uses_root(const Xp3Ast *a)
{
    if (a->kind == XA_ROOT) return true;
    for (size_t i = 0; i < a->num_kids; i++) if (xp3_uses_root(a->kids[i])) return true;
    return false;
}

/** Whether the pattern a selects n, see the top of this section. */
static bool xp3_pattern_matches(Xp3Ctx *c, Xp3Ast *a, XMQNode *n)
{
    if (++c->depth > XP3_MAX_DEPTH) xp3_raise(c, "XPDY0130", "the pattern is nested too deep%s", "");
    bool r = false;
    Xp3Focus f = xp3_single_focus(xp3_node_item(n));
    switch (a->kind)
    {
    case XA_UNION:
        for (size_t i = 0; i < a->num_kids && !r; i++) r = xp3_pattern_matches(c, a->kids[i], n);
        break;
    case XA_ROOT:
        r = xml_node_kind(n) == XML_DOM_DOCUMENT;
        break;
    case XA_STEP:
        r = xp3_matches_step(c, NULL, a, n);
        break;
    case XA_PATH:
        if (a->kids[1]->kind == XA_STEP && !a->kids[1]->in_parentheses) r = xp3_matches_step(c, a->kids[0], a->kids[1], n);
        else for (XMQNode *x = n; x && !r; x = xp3_parent(x))
        {
            Xp3Focus g = xp3_single_focus(xp3_node_item(x));
            r = xp3_pattern_matches(c, a->kids[0], x) && xp3_has_node(xp3_eval(c, a->kids[1], &g), n);
        }
        break;
    case XA_FILTER:
        if (a->kids[0]->kind == XA_CALL || a->kids[0]->kind == XA_HOST_CALL || a->kids[0]->kind == XA_HOST_VAR)
        {
            r = xp3_has_node(xp3_eval(c, a, &f), n);
            break;
        }
        if (a->any_position || !xp3_parent(n))
        {
            r = xp3_pattern_matches(c, a->kids[0], n) && xp3_passes(c, a, 1, xp3_node_item(n));
            break;
        }
        for (XMQNode *x = n; x && !r; x = xp3_parent(x))
        {
            Xp3Focus g = xp3_single_focus(xp3_node_item(x));
            r = xp3_has_node(xp3_eval(c, a, &g), n);
        }
        break;
    case XA_INTERSECT: case XA_EXCEPT:
        if (!xp3_parent(n))
        {
            r = xp3_pattern_matches(c, a->kids[0], n) && xp3_pattern_matches(c, a->kids[1], n) == (a->kind == XA_INTERSECT);
            break;
        }
        for (XMQNode *x = n; x && !r; x = xp3_parent(x))
        {
            if (xml_node_kind(xp3_root(x)) != XML_DOM_DOCUMENT && xp3_uses_root(a)) break;
            Xp3Focus g = xp3_single_focus(xp3_node_item(x));
            r = xp3_has_node(xp3_eval(c, a, &g), n);
        }
        if (!r && xml_node_kind(xp3_root(n)) != XML_DOM_DOCUMENT && xp3_uses_root(a))
        {
            r = xp3_pattern_matches(c, a->kids[0], n) && xp3_pattern_matches(c, a->kids[1], n) == (a->kind == XA_INTERSECT);
        }
        break;
    case XA_CALL:
        // root(), and the functions that select nodes.
        if (a->op == XP3_FN_ROOT)
        {
            r = !xp3_parent(n);
            break;
        }
        // Fall through.
    default:
        r = xp3_has_node(xp3_eval(c, a, &f), n);
    }
    c->depth--;
    return r;
}

/** Whether the test of the last step excludes the node, a quick check before an evaluation. */
static bool xp3_cannot_match(const Xp3Ast *a, XMQNode *n)
{
    if (a->kind == XA_PATH) a = a->kids[1];
    if (a->kind == XA_ROOT) return xml_node_kind(n) != XML_DOM_DOCUMENT;
    return a->kind == XA_STEP && (!xp3_on_axis(a, n) || !xp3_test_matches((Xp3Ast*)a, n));
}

const char *xp3_pattern_name(const Xp3Expr *p, size_t i)
{
    const Xp3Ast *a = xp3_alternative(p->ast, i);
    if (xp3_is_item_pattern(a)) return NULL;
    while (a->kind == XA_PATH && !a->in_parentheses) a = a->kids[1];
    if (a->kind != XA_STEP || a->in_parentheses || a->never) return NULL;
    if (a->test != XP3_TEST_NAME && a->test != XP3_TEST_ELEMENT && a->test != XP3_TEST_ATTRIBUTE) return NULL;
    return a->wildcard_local ? NULL : a->local;
}

bool xp3_pattern_excludes(const Xp3Expr *p, XMQNode *n)
{
    for (size_t i = 0; i < xp3_count_alternatives(p->ast); i++)
    {
        const Xp3Ast *a = xp3_alternative(p->ast, i);
        if (xp3_is_item_pattern(a) || !xp3_cannot_match(a, n)) return false;
    }
    return true;
}

bool xp3_pattern_match(Xp3Ctx *c, const Xp3Expr *p, size_t i, const Xp3Value *v, size_t index, bool *matches, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Ast *a = xp3_alternative(p->ast, i);
    Xp3Item it = v->s.it[index];
    bool any_item = xp3_is_item_pattern(a);
    *matches = any_item && a->kind == XA_CONTEXT;
    if (*matches || (!any_item && (it.t != XP3_NODE || xp3_cannot_match(a, it.v.n)))) return true;
    Xp3Entry en;
    xp3_enter(c, &en, &p->st, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    if (p->num_slots) c->vars = (Xp3Seq*)xp3_alloc(c, p->num_slots * sizeof(Xp3Seq));
    c->context_doc = NULL;
    if (it.t == XP3_NODE)
    {
        XMQNode *root = xp3_root(it.v.n);
        if (xml_node_kind(root) == XML_DOM_DOCUMENT) c->context_doc = root;
    }
    *matches = any_item ? xp3_passes(c, a, 1, it) : xp3_pattern_matches(c, a, it.v.n);
    xp3_leave(c, &en);
    return true;
}

// The values of the host ////////////////////////////////////////////////////////////////

const Xp3Value *xp3_value_keep(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error)
{
    return v->level == 0 ? v : xp3_copy_down(c, &c->lasting, v, error);
}

const Xp3Value *xp3_value_outer(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error)
{
    Xp3Arena *below = c->arena->below;
    return !below || v->level <= below->level ? v : xp3_copy_down(c, below, v, error);
}

const Xp3Value *xp3_value_convert(Xp3Ctx *c, const Xp3Value *v, const Xp3Expr *type, const char *what, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, &type->st, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    Xp3Seq s = xp3_coerce(c, v->s, type->type, what);
    // A value that only had to be checked is used as it is.
    const Xp3Value *r = s.it == v->s.it && s.n == v->s.n ? v : xp3_copy_value(c, en.temp.below, s);
    xp3_leave(c, &en);
    return r;
}

bool xp3_value_instance(Xp3Ctx *c, const Xp3Value *v, const Xp3Expr *type)
{
    Xp3Error error;
    Xp3Entry en;
    xp3_enter(c, &en, &type->st, &error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    bool r = xp3_seq_matches(c, type->type, v->s);
    xp3_leave(c, &en);
    return r;
}

void xp3_ctx_number_after(Xp3Ctx *c, const Xp3Ctx *other)
{
    if (other) c->num_trees = other->num_trees;
}

const Xp3Value *xp3_value_atomize(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    const Xp3Value *r = xp3_copy_value(c, en.temp.below, xp3_atomize(c, v->s));
    xp3_leave(c, &en);
    return r;
}

const Xp3Value *xp3_value_flatten(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    Xp3Seq flat = xp3_empty();
    xp3_flatten(c, v->s, &flat);
    const Xp3Value *r = xp3_copy_value(c, en.temp.below, flat);
    xp3_leave(c, &en);
    return r;
}

/** The key as it is compared: text, a number, or an atomic value of any type. */
static Xp3Seq xp3_sort_key(Xp3Ctx *c, const Xp3Value *v, const Xp3SortKey *key)
{
    Xp3Seq s = xp3_atomize(c, v->s);
    if (s.n > 1) xp3_raise(c, "XTTE1020", "a sort key has %zu items", s.n);
    if (!s.n || key->kind == XP3_SORT_ANY) return s;
    if (key->kind == XP3_SORT_TEXT) return xp3_seq1(c, xp3_string_item(XP3_STRING, xp3_to_string(c, s.it[0])));
    // A text that is not a number is NaN.
    Xp3Item r;
    if (xp3_cast_atomic(c, s.it[0], XP3_DOUBLE, &r)) r = xp3_double_item(XP3_DOUBLE, NAN);
    return xp3_seq1(c, r);
}

/** Compare the keys at a and b, one by one until they differ. */
static int xp3_compare_keys(Xp3Ctx *c, const Xp3SortKey *keys, const Xp3Collation **collations, size_t num_keys, const Xp3Seq *a, const Xp3Seq *b)
{
    int r = 0;
    for (size_t k = 0; k < num_keys && !r; k++)
    {
        c->collation = collations[k];
        r = xp3_sort_compare(c, a[k], b[k]);
        if (keys[k].descending) r = -r;
    }
    return r;
}

bool xp3_sort_values(Xp3Ctx *c, const Xp3SortKey *keys, size_t num_keys, const Xp3Value *const *values, size_t n,
                     size_t *order, bool *same, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    static Xp3Static no_static;
    c->st = &no_static;
    const Xp3Collation **collations = (const Xp3Collation**)xp3_alloc(c, (num_keys ? num_keys : 1) * sizeof(Xp3Collation*));
    for (size_t k = 0; k < num_keys; k++) collations[k] = keys[k].collation ? xp3_find_collation(c, keys[k].collation) : NULL;
    Xp3Seq *s = (Xp3Seq*)xp3_alloc(c, (n * num_keys + 1) * sizeof(Xp3Seq));
    for (size_t i = 0; i < n; i++) for (size_t k = 0; k < num_keys; k++) s[i * num_keys + k] = xp3_sort_key(c, values[i * num_keys + k], &keys[k]);
    size_t *from = (size_t*)xp3_alloc(c, (n ? n : 1) * sizeof(size_t));
    size_t *to = (size_t*)xp3_alloc(c, (n ? n : 1) * sizeof(size_t));
    for (size_t i = 0; i < n; i++) from[i] = i;
    // A stable merge sort from the bottom.
    for (size_t width = 1; width < n; width *= 2)
    {
        for (size_t lo = 0; lo < n; lo += 2 * width)
        {
            size_t mid = lo + width < n ? lo + width : n, hi = lo + 2 * width < n ? lo + 2 * width : n;
            size_t i = lo, j = mid, o = lo;
            while (i < mid && j < hi)
            {
                int r = xp3_compare_keys(c, keys, collations, num_keys, &s[from[i] * num_keys], &s[from[j] * num_keys]);
                to[o++] = r <= 0 ? from[i++] : from[j++];
            }
            while (i < mid) to[o++] = from[i++];
            while (j < hi) to[o++] = from[j++];
        }
        size_t *swap = from;
        from = to;
        to = swap;
    }
    if (n) memcpy(order, from, n * sizeof(size_t));
    for (size_t i = 0; same && i < n; i++)
    {
        same[i] = i && !xp3_compare_keys(c, keys, collations, num_keys, &s[from[i - 1] * num_keys], &s[from[i] * num_keys]);
    }
    xp3_leave(c, &en);
    return true;
}

const Xp3Value *xp3_map_entry(Xp3Ctx *c, const Xp3Value *key, const Xp3Value *value, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    Xp3Map *m = xp3_map_new(c);
    xp3_map_set(c, m, xp3_single_key(c, key->s, "key"), value->s);
    const Xp3Value *r = xp3_copy_value(c, en.temp.below, xp3_seq1(c, xp3_map_item(m)));
    xp3_leave(c, &en);
    return r;
}

const Xp3Value *xp3_map_join(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    for (size_t i = 0; i < v->s.n; i++) if (v->s.it[i].t != XP3_MAP) xp3_raise(c, "XPTY0004", "item %zu is not a map but %s", i + 1, xp3_type_name(v->s.it[i].t));
    const Xp3Value *r = xp3_copy_value(c, en.temp.below, xp3_seq1(c, xp3_map_item(xp3_merge_maps(c, v->s, 4))));
    xp3_leave(c, &en);
    return r;
}

size_t xp3_value_map_size(const Xp3Value *v, size_t i)
{
    return v->s.it[i].t == XP3_MAP ? v->s.it[i].v.map->n : SIZE_MAX;
}

const Xp3Value *xp3_value_call(Xp3Ctx *c, const Xp3Value *f, const Xp3Value *const *args, size_t num_args, Xp3Error *error)
{
    // The call has the static context of the function, around it an empty one.
    Xp3Static none;
    memset(&none, 0, sizeof(none));
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, &none, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    if (f->s.n != 1) xp3_raise(c, "XPTY0004", "a call needs one function item, not %zu items", f->s.n);
    Xp3Seq *a = (Xp3Seq*)xp3_alloc(c, (num_args ? num_args : 1) * sizeof(Xp3Seq));
    for (size_t i = 0; i < num_args; i++)
    {
        a[i] = args[i]->s;
        a[i].cap = a[i].n;
    }
    const Xp3Value *r = xp3_copy_value(c, en.temp.below, xp3_call_function(c, f->s.it[0], a, num_args));
    xp3_leave(c, &en);
    return r;
}

size_t xp3_value_array_size(const Xp3Value *v, size_t i)
{
    return v->s.it[i].t == XP3_ARRAY ? v->s.it[i].v.arr->n : SIZE_MAX;
}

const Xp3Value *xp3_value_array_member(Xp3Ctx *c, const Xp3Value *v, size_t i, size_t k, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    const Xp3Value *r = xp3_copy_value(c, en.temp.below, v->s.it[i].v.arr->m[k]);
    xp3_leave(c, &en);
    return r;
}

bool xp3_value_map_entry(Xp3Ctx *c, const Xp3Value *v, size_t i, size_t k, const Xp3Value **key, const Xp3Value **value, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    Xp3Map *m = v->s.it[i].v.map;
    Xp3MapEntry **es = xp3_map_entries(c, m);
    *key = xp3_copy_value(c, en.temp.below, xp3_seq1(c, es[k]->key));
    *value = xp3_copy_value(c, en.temp.below, es[k]->value);
    xp3_leave(c, &en);
    return true;
}

/* A table of key values. The keys are hashed so that those which are equal have the same hash. An
   xs:decimal that is compared with an xs:float is cast to it, so with a float among the keys all
   numbers are hashed as floats. */

typedef struct
{
    Xp3Seq s;
    size_t next;       // The next key in the bucket, SIZE_MAX at the end.
    uint64_t hash;
} Xp3TableKey;

struct Xp3KeyTable
{
    Xp3Arena *arena;
    const Xp3Collation *collation;
    bool has_float;
    Xp3TableKey *keys;
    size_t n, cap;
    size_t *buckets;   // As many as cap.
};

static uint64_t xp3_table_hash(Xp3Ctx *c, const Xp3KeyTable *t, Xp3Seq s)
{
    uint64_t h = s.n;
    for (size_t i = 0; i < s.n; i++)
    {
        Xp3Item k = s.it[i];
        uint64_t one;
        if (xp3_is_stringlike(k.t) && t->collation)
        {
            size_t len = 0;
            unsigned char *key = xp3_collation_key(t->collation, k.v.s, strlen(k.v.s), &len);
            if (!key) xp3_raise(c, "FOCH0002", "out of memory in the collation");
            one = xp3_hash_bytes(key, len, 14695981039346656037ULL);
            free(key);
        }
        else if (xp3_is_numeric(k.t))
        {
            double d = xp3_numeric_value(k);
            if (t->has_float) d = (float)d;
            one = xp3_key_hash(xp3_double_item(XP3_DOUBLE, d));
        }
        else if (xp3_is_date(k.t))
        {
            // A date without a timezone has the implicit one.
            int64_t secs;
            int32_t nanos;
            xp3_dt_timeline(&k.v.dt, c->implicit_tz, &secs, &nanos);
            one = (uint64_t)secs * 31 + (uint64_t)nanos;
        }
        else one = xp3_key_hash(k);
        h = h * 1099511628211ULL + one;
    }
    // The buckets are chosen by the low bits.
    return h ^ h >> 29;
}

static void xp3_table_rehash(Xp3Ctx *c, Xp3KeyTable *t, size_t cap)
{
    if (cap != t->cap)
    {
        Xp3TableKey *keys = (Xp3TableKey*)xp3_alloc_in(c, t->arena, cap * sizeof(Xp3TableKey));
        if (t->n) memcpy(keys, t->keys, t->n * sizeof(Xp3TableKey));
        t->buckets = (size_t*)xp3_alloc_in(c, t->arena, cap * sizeof(size_t));
        t->keys = keys;
        t->cap = cap;
    }
    for (size_t i = 0; i < cap; i++) t->buckets[i] = SIZE_MAX;
    for (size_t i = 0; i < t->n; i++)
    {
        size_t *bucket = &t->buckets[t->keys[i].hash & (cap - 1)];
        t->keys[i].next = *bucket;
        *bucket = i;
    }
}

static Xp3KeyTable *xp3_table_new(Xp3Ctx *c, Xp3Arena *arena, const Xp3Collation *collation)
{
    Xp3KeyTable *t = (Xp3KeyTable*)xp3_alloc_in(c, arena, sizeof(Xp3KeyTable));
    t->arena = arena;
    if (collation)
    {
        Xp3Collation *own = (Xp3Collation*)xp3_alloc_in(c, arena, sizeof(Xp3Collation));
        *own = *collation;
        t->collation = own;
    }
    xp3_table_rehash(c, t, 16);
    return t;
}

/** The number of the key, SIZE_MAX when it is not there and not added. */
static size_t xp3_table_find(Xp3Ctx *c, Xp3KeyTable *t, Xp3Seq s, bool add)
{
    for (size_t i = 0; i < s.n && !t->has_float; i++)
    {
        if (!xp3_is_numeric(s.it[i].t) || xp3_primitive(s.it[i].t) != XP3_FLOAT) continue;
        t->has_float = true;
        for (size_t k = 0; k < t->n; k++) t->keys[k].hash = xp3_table_hash(c, t, t->keys[k].s);
        xp3_table_rehash(c, t, t->cap);
    }
    uint64_t hash = xp3_table_hash(c, t, s);
    size_t number = SIZE_MAX;
    // With several that are equal, eg a float and two decimals, it is the first one.
    for (size_t k = t->buckets[hash & (t->cap - 1)]; k != SIZE_MAX; k = t->keys[k].next)
    {
        if (t->keys[k].hash == hash && k < number && xp3_deep_equal(c, t->keys[k].s, s)) number = k;
    }
    if (number != SIZE_MAX || !add) return number;
    if (t->n == t->cap) xp3_table_rehash(c, t, 2 * t->cap);
    Xp3TableKey *k = &t->keys[t->n];
    k->s = xp3_copy_seq(c, t->arena, s);
    k->hash = hash;
    size_t *bucket = &t->buckets[hash & (t->cap - 1)];
    k->next = *bucket;
    *bucket = t->n;
    return t->n++;
}

Xp3KeyTable *xp3_keys_new(Xp3Ctx *c, const char *collation, bool lasting, Xp3Error *error)
{
    Xp3Arena *arena = lasting ? &c->lasting : c->arena;
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    static Xp3Static no_static;
    c->st = &no_static;
    Xp3KeyTable *t = xp3_table_new(c, arena, collation ? xp3_find_collation(c, collation) : NULL);
    xp3_leave(c, &en);
    return t;
}

bool xp3_keys_find(Xp3Ctx *c, Xp3KeyTable *t, const Xp3Value *v, size_t first, size_t n, bool add, size_t *number, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    *number = SIZE_MAX;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    c->collation = t->collation;
    Xp3Seq s = v->s;
    // An empty key has no items, and no pointer to them.
    if (s.it) s.it += first;
    s.n = n;
    *number = xp3_table_find(c, t, s, add);
    xp3_leave(c, &en);
    return true;
}

Xp3Regex *xp3_ctx_regex(Xp3Ctx *c, const char *pattern, const char *flags, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    Xp3Regex *re = xp3_regex(c, pattern, flags);
    xp3_leave(c, &en);
    return re;
}

bool xp3_value_rounded(Xp3Ctx *c, const Xp3Value *v, size_t i, Xp3Dec *out)
{
    Xp3Error error;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, &error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    Xp3Item it = v->s.it[i], d;
    bool ok = xp3_is_numeric(it.t) || !xp3_cast_atomic(c, it, XP3_DOUBLE, &d);
    if (ok && xp3_is_numeric(it.t)) d = it;
    if (ok && xp3_is_decimal(d.t)) ok = xp3_dec_quantize(d.v.dec, 0, XP3_ROUND_HALF_CEILING, out) == XP3_DEC_OK;
    else if (ok)
    {
        double x = xp3_numeric_value(d);
        ok = !isnan(x) && !isinf(x) && xp3_dec_from_double(xp3_round_double(x), out) == XP3_DEC_OK;
    }
    xp3_leave(c, &en);
    return ok;
}

const char *xp3_ctx_base_uri(Xp3Ctx *c, XMQNode *n, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    const char *uri = xp3_node_base_uri(c, n);
    char *copy = NULL;
    if (uri)
    {
        copy = (char*)xp3_arena_alloc(en.temp.below, strlen(uri) + 1);
        if (!copy) xp3_raise(c, "XPDY0130", "out of memory");
        strcpy(copy, uri);
    }
    xp3_leave(c, &en);
    return copy;
}

bool xp3_value_identical(Xp3Ctx *c, const Xp3Value *a, const Xp3Value *b)
{
    if (a->s.n != b->s.n) return false;
    for (size_t i = 0; i < a->s.n; i++)
    {
        Xp3Item x = a->s.it[i], y = b->s.it[i];
        if (x.t != y.t) return false;
        if (x.t == XP3_NODE ? x.v.n != y.v.n : xp3_is_function_item(x.t) || !xp3_same_key(c, x, y)) return false;
    }
    return true;
}

uint64_t xp3_value_hash(const Xp3Value *v)
{
    uint64_t h = v->s.n;
    for (size_t i = 0; i < v->s.n && i < 100; i++)
    {
        Xp3Item x = v->s.it[i];
        if (x.t != XP3_NODE && !xp3_is_function_item(x.t)) h = h * 31 + xp3_key_hash(x);
    }
    return h;
}

void *xp3_ctx_alloc(Xp3Ctx *c, size_t size)
{
    void *p = xp3_arena_alloc(c->arena, size);
    if (p) memset(p, 0, size);
    return p;
}

void *xp3_ctx_alloc_outer(Xp3Ctx *c, size_t size)
{
    void *p = xp3_arena_alloc(c->arena->below ? c->arena->below : c->arena, size);
    if (p) memset(p, 0, size);
    return p;
}

XmlDom *xp3_ctx_dom(Xp3Ctx *c)
{
    if (!c->constructed) c->constructed = xml_dom_new();
    return c->constructed;
}

bool xp3_ctx_own(Xp3Ctx *c, XMQNode *root)
{
    if (c->num_roots == c->cap_roots)
    {
        size_t cap = c->cap_roots ? c->cap_roots * 2 : 16;
        XMQNode **roots = (XMQNode**)realloc(c->roots, cap * sizeof(XMQNode*));
        if (!roots) return false;
        c->roots = roots;
        c->cap_roots = cap;
    }
    c->roots[c->num_roots++] = root;
    xp3_number_tree(c, root);
    return true;
}

bool xp3_ctx_own_document(Xp3Ctx *c, XmlDom *dom)
{
    if (c->num_docs == c->cap_docs)
    {
        size_t cap = c->cap_docs ? c->cap_docs * 2 : 16;
        XmlDom **docs = (XmlDom**)realloc(c->docs, cap * sizeof(XmlDom*));
        if (!docs) return false;
        c->docs = docs;
        c->cap_docs = cap;
    }
    c->docs[c->num_docs++] = dom;
    xp3_number_tree(c, xml_dom_document(dom));
    return true;
}

XmlDom *xp3_ctx_release_document(Xp3Ctx *c, const XMQNode *document)
{
    for (size_t i = c->num_docs; i-- > 0;)
    {
        if (xml_dom_document(c->docs[i]) != document) continue;
        XmlDom *dom = c->docs[i];
        memmove(&c->docs[i], &c->docs[i + 1], (c->num_docs - i - 1) * sizeof(XmlDom*));
        c->num_docs--;
        return dom;
    }
    return NULL;
}

XMQNode *xp3_ctx_document(Xp3Ctx *c, const char *href, const char *base_uri, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    Xp3Static st;
    memset(&st, 0, sizeof(st));
    st.base_uri = base_uri;
    c->st = &st;
    const char *code = NULL;
    char msg[300];
    XMQNode *doc = xp3_doc(c, href, &code, msg, sizeof(msg));
    if (!doc) xp3_raise(c, code, "%s", msg);
    xp3_leave(c, &en);
    return doc;
}

Xp3Value *xp3_value_new(Xp3Ctx *c)
{
    Xp3Value *v = (Xp3Value*)xp3_arena_alloc(c->arena, sizeof(Xp3Value));
    if (v) v->level = c->arena->level;
    return v;
}

static bool xp3_value_add(Xp3Ctx *c, Xp3Value *v, Xp3Item it)
{
    if (v->s.n == v->s.cap)
    {
        size_t cap = v->s.cap ? v->s.cap * 2 : 1;
        Xp3Item *a = (Xp3Item*)xp3_arena_alloc(c->arena, cap * sizeof(Xp3Item));
        if (!a) return false;
        if (v->s.n) memcpy(a, v->s.it, v->s.n * sizeof(Xp3Item));
        v->s.it = a;
        v->s.cap = cap;
    }
    v->s.it[v->s.n++] = it;
    return true;
}

static bool xp3_value_add_text(Xp3Ctx *c, Xp3Value *v, int type, const char *s)
{
    size_t n = strlen(s) + 1;
    char *t = (char*)xp3_arena_alloc(c->arena, n);
    if (!t) return false;
    memcpy(t, s, n);
    return xp3_value_add(c, v, xp3_string_item(type, t));
}

bool xp3_value_add_node(Xp3Ctx *c, Xp3Value *v, XMQNode *n)
{
    return xp3_value_add(c, v, xp3_node_item(n));
}

bool xp3_value_add_string(Xp3Ctx *c, Xp3Value *v, const char *s)
{
    return xp3_value_add_text(c, v, XP3_STRING, s);
}

bool xp3_value_add_untyped(Xp3Ctx *c, Xp3Value *v, const char *s)
{
    return xp3_value_add_text(c, v, XP3_UNTYPED, s);
}

bool xp3_value_add_uri(Xp3Ctx *c, Xp3Value *v, const char *uri)
{
    return xp3_value_add_text(c, v, XP3_ANYURI, uri);
}

bool xp3_value_add_qname(Xp3Ctx *c, Xp3Value *v, const char *uri, const char *prefix, const char *local)
{
    const char *s[3] = { uri && *uri ? uri : NULL, prefix && *prefix ? prefix : NULL, local };
    for (int i = 0; i < 3; i++)
    {
        if (!s[i]) continue;
        char *copy = (char*)xp3_arena_alloc(c->arena, strlen(s[i]) + 1);
        if (!copy) return false;
        s[i] = strcpy(copy, s[i]);
    }
    Xp3Item it;
    memset(&it, 0, sizeof(it));
    it.t = XP3_QNAME;
    it.v.q.uri = s[0];
    it.v.q.prefix = s[1];
    it.v.q.local = s[2];
    return xp3_value_add(c, v, it);
}

bool xp3_value_add_integer(Xp3Ctx *c, Xp3Value *v, int64_t i)
{
    return xp3_value_add(c, v, xp3_integer_item(i));
}

bool xp3_value_add_double(Xp3Ctx *c, Xp3Value *v, double d)
{
    return xp3_value_add(c, v, xp3_double_item(XP3_DOUBLE, d));
}

bool xp3_value_add_boolean(Xp3Ctx *c, Xp3Value *v, bool b)
{
    return xp3_value_add(c, v, xp3_boolean_item(b));
}

bool xp3_value_add_item(Xp3Ctx *c, Xp3Value *v, const Xp3Value *from, size_t i)
{
    return xp3_value_add(c, v, from->s.it[i]);
}

size_t xp3_value_size(const Xp3Value *v)
{
    return v->s.n;
}

XMQNode *xp3_value_node(const Xp3Value *v, size_t i)
{
    return i < v->s.n && v->s.it[i].t == XP3_NODE ? v->s.it[i].v.n : NULL;
}

const char *xp3_value_type(const Xp3Value *v, size_t i)
{
    return i < v->s.n ? xp3_type_name(v->s.it[i].t) : NULL;
}

bool xp3_value_qname(const Xp3Value *v, size_t i, const char **uri, const char **local)
{
    if (i >= v->s.n || v->s.it[i].t != XP3_QNAME) return false;
    *uri = v->s.it[i].v.q.uri;
    *local = v->s.it[i].v.q.local;
    return true;
}

char *xp3_value_string(Xp3Ctx *c, const Xp3Value *v, size_t i, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return NULL;
    }
    char *s = xp3_heap_strdup(xp3_to_string(c, v->s.it[i]));
    if (!s) xp3_raise(c, "XPDY0130", "out of memory");
    xp3_leave(c, &en);
    return s;
}

char *xp3_value_serialize(Xp3Ctx *c, const Xp3Value *v, const char *params, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Expr *e = xp3_compile(params, NULL, error);
    if (!e) return NULL;
    Xp3Entry en;
    xp3_enter(c, &en, &e->st, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        xp3_expr_free(e);
        return NULL;
    }
    Xp3Seq map = xp3_eval_expr(c, e, NULL);
    if (map.n != 1 || map.it[0].t != XP3_MAP) xp3_raise(c, "XPTY0004", "the serialization parameters are not a map%s", "");
    Xp3SerOptions o;
    memset(&o, 0, sizeof(o));
    xp3_ser_defaults(&o.ser);
    o.method = XP3_SER_XML;
    o.json_node_method = XP3_SER_XML;
    for (size_t i = 0; xp3_ser_param_names[i]; i++) xp3_ser_param_from_map(c, &o, map.it[0].v.map, xp3_ser_param_names[i]);
    char *s = xp3_heap_strdup(xp3_serialize_seq(c, v->s, &o));
    if (!s) xp3_raise(c, "XPDY0130", "out of memory");
    xp3_leave(c, &en);
    xp3_expr_free(e);
    return s;
}

bool xp3_ctx_check_parameters(Xp3Ctx *c, XMQNode *element, Xp3Error *error)
{
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    const char *uri = xml_node_ns_uri(element);
    if (strcmp(xml_node_name(element), "serialization-parameters") || !uri || strcmp(uri, XP3_OUTPUT_NS))
    {
        xp3_raise(c, "SEPM0017", "the element %s is not output:serialization-parameters", xml_node_name(element));
    }
    Xp3SerOptions o;
    memset(&o, 0, sizeof(o));
    xp3_ser_defaults(&o.ser);
    xp3_ser_params_from_element(c, &o, element);
    xp3_leave(c, &en);
    return true;
}

bool xp3_ctx_has_read(const Xp3Ctx *c, const char *uri)
{
    for (size_t i = 0; i < c->num_loaded; i++) if (xp3_same_file(c->loaded[i].uri, uri)) return true;
    return false;
}

// One evaluation of a text //////////////////////////////////////////////////////////////

/** Fill in the items of the result with the nodes and the texts of the atomic values and the functions, and
    of the maps and arrays when they do not become elements. False and the error when it fails. */
static bool xp3_result_items(Xp3Ctx *c, Xp3Result *result, Xp3Seq s, bool maps_as_elements, Xp3Error *error)
{
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    result->items = (Xp3ResultItem*)calloc(s.n ? s.n : 1, sizeof(Xp3ResultItem));
    if (!result->items) xp3_raise(c, "XPDY0130", "out of memory");
    for (size_t i = 0; i < s.n; i++)
    {
        Xp3ResultItem *ri = &result->items[i];
        ri->type = xp3_type_name(s.it[i].t);
        if (s.it[i].t == XP3_NODE) ri->node = s.it[i].v.n;
        else if (!maps_as_elements || (s.it[i].t != XP3_MAP && s.it[i].t != XP3_ARRAY))
        {
            const char *str;
            if (xp3_is_function_item(s.it[i].t))
            {
                Xp3StrBuf b = { NULL, 0, 0 };
                xp3_canonical(c, &b, s.it[i]);
                str = b.s;
            }
            else str = xp3_to_string(c, s.it[i]);
            ri->string = xp3_heap_strdup(str);
            if (!ri->string) xp3_raise(c, "XPDY0130", "out of memory");
        }
        result->size = i + 1;
    }
    xp3_leave(c, &en);
    return true;
}

/** Make the elements of the maps and arrays (maps_as_elements). False and the error when one of them
    cannot be an element. */
static bool xp3_result_elements(Xp3Ctx *c, Xp3Result *result, Xp3Seq s, Xp3Error *error)
{
    Xp3Entry en;
    xp3_enter(c, &en, NULL, error);
    if (setjmp(en.here))
    {
        xp3_leave(c, &en);
        return false;
    }
    for (size_t i = 0; i < s.n; i++)
    {
        if (s.it[i].t != XP3_MAP && s.it[i].t != XP3_ARRAY) continue;
        XmlDom *dom = xml_dom_new();
        xp3_keep_doc(c, dom);
        XMQNode *e = xml_node_new_element(dom, "_", NULL);
        xml_node_append_child(xml_dom_document(dom), e);
        xp3_result_json_item(c, dom, e, s.it[i]);
        result->items[i].node = e;
    }
    xp3_leave(c, &en);
    return true;
}

/** The result of the value, which takes over the nodes made by the evaluation. With
    keep_element_error a map that cannot be an element does not fail, the result has the error. */
static Xp3Result *xp3_make_result(Xp3Ctx *c, const Xp3Value *v, bool maps_as_elements, bool keep_element_error, Xp3Error *error)
{
    Xp3Result *result = (Xp3Result*)calloc(1, sizeof(Xp3Result));
    if (!result)
    {
        snprintf(error->code, sizeof(error->code), "XPDY0130");
        snprintf(error->message, sizeof(error->message), "out of memory");
        return NULL;
    }
    bool ok = xp3_result_items(c, result, v->s, maps_as_elements, error);
    if (ok && maps_as_elements && !xp3_result_elements(c, result, v->s, keep_element_error ? &result->element_error : error))
    {
        result->has_element_error = true;
        // The information about the error is freed with the context.
        result->element_error.info = NULL;
        ok = keep_element_error;
    }
    if (!ok)
    {
        xp3_result_free(result);
        return NULL;
    }
    result->constructed = c->constructed;
    result->roots = c->roots;
    result->num_roots = c->num_roots;
    result->docs = c->docs;
    result->num_docs = c->num_docs;
    c->constructed = NULL;
    c->roots = NULL;
    c->num_roots = c->cap_roots = 0;
    c->docs = NULL;
    c->num_docs = c->cap_docs = 0;
    return result;
}

/* The external variables of Xp3Settings, the id of a variable is its index. */
typedef struct
{
    const Xp3Settings *settings;
    const Xp3Value **values;
} Xp3Externals;

static bool xp3_external_find(void *data, const char *uri, const char *local, size_t *id)
{
    const Xp3Settings *s = ((const Xp3Externals*)data)->settings;
    for (size_t i = s->num_variables; i > 0; i--)
    {
        const Xp3Variable *v = &s->variables[i - 1];
        if (xp3_same_uri(v->uri, uri) && !strcmp(v->local, local))
        {
            *id = i - 1;
            return true;
        }
    }
    return false;
}

static const Xp3Value *xp3_external_value(void *data, size_t id, Xp3Error *error)
{
    (void)error;
    return ((const Xp3Externals*)data)->values[id];
}

/** The value of the external variable, expr is set to its compiled expression. */
static const Xp3Value *xp3_external_eval(Xp3Ctx *c, const Xp3Variable *var, const Xp3Settings *settings, Xp3Expr **expr, Xp3Error *error)
{
    if (var->node)
    {
        Xp3Value *v = xp3_value_new(c);
        if (v && xp3_value_add_node(c, v, var->node)) return v;
        snprintf(error->code, sizeof(error->code), "XPDY0130");
        snprintf(error->message, sizeof(error->message), "out of memory");
        return NULL;
    }
    *expr = xp3_compile(var->select, settings, error);
    if (*expr) return xp3_run(c, *expr, NULL, error);
    if (error->has_position)
    {
        char message[sizeof(error->message)];
        snprintf(message, sizeof(message), "%s", error->message);
        snprintf(error->message, sizeof(error->message), "the value of the variable $%.60s: %.160s", var->local, message);
        error->has_position = false;
        error->line = error->col = 0;
    }
    return NULL;
}

struct Xp3Query
{
    Xp3Externals ext;   // Finds the variables when the expression is compiled, has no values.
    Xp3Names names;
    Xp3Settings with;   // The settings with the names of the variables, which expr refers to.
    Xp3Expr *expr;
};

Xp3Query *xp3_query_new(const char *expr, const Xp3Settings *settings, Xp3Error *error)
{
    memset(error, 0, sizeof(*error));
    Xp3Query *q = (Xp3Query*)calloc(1, sizeof(Xp3Query));
    if (!q)
    {
        snprintf(error->code, sizeof(error->code), "XPDY0130");
        snprintf(error->message, sizeof(error->message), "out of memory");
        return NULL;
    }
    q->ext.settings = settings;
    q->names.data = &q->ext;
    q->names.find_variable = xp3_external_find;
    q->with = *settings;
    q->with.names = &q->names;
    q->expr = xp3_compile(expr, &q->with, error);
    error->info = NULL;
    if (q->expr) return q;
    free(q);
    return NULL;
}

void xp3_query_free(Xp3Query *q)
{
    if (!q) return;
    xp3_expr_free(q->expr);
    free(q);
}

/** Evaluate the query, see xp3_make_result. */
static Xp3Result *xp3_query_eval(const Xp3Query *q, XMQNode *context, bool keep_element_error, Xp3Error *error)
{
    memset(error, 0, sizeof(*error));
    const Xp3Settings *settings = q->ext.settings;
    size_t num = settings->num_variables;
    Xp3Externals ext = { settings, (const Xp3Value**)calloc(num + 1, sizeof(Xp3Value*)) };
    Xp3Expr **exprs = (Xp3Expr**)calloc(num + 1, sizeof(Xp3Expr*));
    Xp3Host host = { &ext, xp3_external_value, NULL, NULL, NULL, NULL };
    // The expressions of the variables see no variables.
    Xp3Settings alone = *settings;
    alone.names = NULL;
    Xp3Ctx *c = xp3_ctx_new(settings, &host);
    Xp3Result *result = NULL;
    if (!ext.values || !exprs || !c)
    {
        snprintf(error->code, sizeof(error->code), "XPDY0130");
        snprintf(error->message, sizeof(error->message), "out of memory");
    }
    else
    {
        bool ok = true;
        for (size_t i = 0; ok && i < num; i++)
        {
            ext.values[i] = xp3_external_eval(c, &settings->variables[i], &alone, &exprs[i], error);
            ok = ext.values[i] != NULL;
        }
        Xp3ContextItem at;
        memset(&at, 0, sizeof(at));
        if (ok && context)
        {
            Xp3Value *v = xp3_value_new(c);
            if (v && xp3_value_add_node(c, v, context)) at.value = v;
            at.pos = at.size = 1;
        }
        const Xp3Value *v = ok ? xp3_run(c, q->expr, &at, error) : NULL;
        if (v) result = xp3_make_result(c, v, settings->maps_as_elements, keep_element_error, error);
    }
    if (result)
    {
        result->on_free = c->on_free;
        c->on_free = NULL;
    }
    if (exprs) for (size_t i = 0; i < num; i++) xp3_expr_free(exprs[i]);
    error->info = NULL;
    xp3_ctx_free(c);
    free(exprs);
    free((void*)ext.values);
    return result;
}

Xp3Result *xp3_query_run(const Xp3Query *q, XMQNode *context, Xp3Error *error)
{
    return xp3_query_eval(q, context, true, error);
}

Xp3Result *xp3_evaluate(const char *expr, XMQNode *context, const Xp3Settings *settings, Xp3Error *error)
{
    Xp3Error dummy;
    if (!error) error = &dummy;
    Xp3Settings none;
    memset(&none, 0, sizeof(none));
    if (!settings) settings = &none;
    Xp3Query *q = xp3_query_new(expr, settings, error);
    if (!q) return NULL;
    Xp3Result *result = xp3_query_eval(q, context, false, error);
    xp3_query_free(q);
    return result;
}

const Xp3Error *xp3_result_element_error(const Xp3Result *r)
{
    return r && r->has_element_error ? &r->element_error : NULL;
}

size_t xp3_result_size(const Xp3Result *r)
{
    return r ? r->size : 0;
}

XMQNode *xp3_result_node(const Xp3Result *r, size_t i)
{
    return i < r->size ? r->items[i].node : NULL;
}

const char *xp3_result_string(const Xp3Result *r, size_t i)
{
    return i < r->size ? r->items[i].string : NULL;
}

const char *xp3_result_type(const Xp3Result *r, size_t i)
{
    return i < r->size ? r->items[i].type : NULL;
}

void xp3_result_free(Xp3Result *r)
{
    if (!r) return;
    for (size_t i = 0; i < r->size; i++) free(r->items[i].string);
    free(r->items);
    xp3_free_constructed(r->roots, r->num_roots, r->constructed, r->docs, r->num_docs);
    xp3_run_on_free(&r->on_free);
    free(r);
}

#undef XP3_OUTPUT_NS
#undef XP3_BLOCK_SIZE
#undef XP3_EXPR_BLOCK_SIZE
#undef XP3_MAX_DEPTH
#undef XP3_MAX_ARITY
#undef XP3_MAX_RANGE
#undef XP3_MAP_BITS
#undef XP3_MAP_LEVELS
#undef XP3_FN_NS
#undef XP3_ERR_NS
#undef XP3_MATH_NS
#undef XP3_CODEPOINT_COLLATION
#undef XP3_XS_NS
#undef XP3_WS_PRESERVE
#undef XP3_WS_REPLACE
#undef XP3_WS_COLLAPSE
#undef XP3_TYPE_UNKNOWN
#undef XP3_TYPE_NOT_ATOMIC
#undef XP3_TYPE_LIST

#endif // XML_XPATH31_MODULE
