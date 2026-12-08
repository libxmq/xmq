/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_H
#define XML_XPATH31_H

/* XPath 3.1 on the native dom (xml_dom.h), used by the command select3.

   The expression is parsed by the generated parser of xml_xpath31_parser.h and turned into
   a syntax tree, which is evaluated on the context node. This is a first subset:

   - Items are nodes and atomic values of the built-in types. xs:decimal and xs:integer are
     exact with at most 38 digits (xml_xpath31_decimal.h), xs:float and xs:double follow
     IEEE 754, the date, time and duration values are those of xml_xpath31_datetime.h. The
     implicit timezone is the local timezone of the environment (TZ).
   - Expressions: the comma, (), paths with all axes except namespace, the name and kind
     tests, predicates, the simple map !, || , to, arithmetic, and, or, the general, value
     and node comparisons, union, intersect and except, cast as, castable as, instance of,
     treat as, the constructor functions of the xs namespace (casts to the list types
     xs:NMTOKENS, xs:IDREFS and xs:ENTITIES give a sequence), variables, for, let, some,
     every and if; inline functions with closures, named function references, dynamic
     calls, partial application, the arrow =>, map and array constructors and the lookup
     ?, and the function, map and array sequence types.
   - Functions: count, string, string-length, number, boolean, not, true, false,
     position, last; the sequence functions empty, exists, head, tail, insert-before,
     remove, reverse, subsequence, unordered, index-of, distinct-values, zero-or-one,
     one-or-more, exactly-one, data, error and deep-equal; the string functions
     (upper-case and lower-case use the tables of xml_xpath31_case.h),
     with matches, replace, tokenize and analyze-string (xml_xpath31_regex.h) and
     normalize-unicode without FULLY-NORMALIZED (xml_xpath31_normalize.h); abs, ceiling, floor, round, round-half-to-even, sum, avg,
     min, max and math:*; the QName functions; name, local-name, namespace-uri,
     node-name, nilled, root, has-children, innermost, outermost, path, lang,
     generate-id, id, idref, element-with-id and trace (which writes to stderr); dateTime,
     the component functions of dates, times and durations, adjust-*-to-timezone,
     current-dateTime, current-date, current-time, implicit-timezone and
     parse-ietf-date; for-each, filter, fold-left, fold-right, for-each-pair, sort, apply,
     function-lookup, function-name, function-arity, map:* and array:*; format-number,
     format-integer, format-date, format-time and format-dateTime in English
     (xml_xpath31_format.h); parse-json, json-doc, json-to-xml and xml-to-json
     (xml_xpath31_json.h), serialize with every method (xml_xpath31_serialize.h); doc,
     doc-available, document-uri, base-uri, static-base-uri, resolve-uri, parse-xml,
     parse-xml-fragment, unparsed-text, unparsed-text-lines, unparsed-text-available,
     collection, uri-collection, environment-variable, available-environment-variables,
     default-language and random-number-generator. External variables, decimal formats,
     the static base URI, the resources, documents and collections come in
     Xp3Settings; the documents read only local files. The built-in functions have the
     signatures of F&O 3.1 (xml_xpath31_signatures.h). The collations are the codepoint,
     the HTML ASCII case insensitive and the UCA collation (xml_xpath31_collation.h). A map,
     an array or a function in the result has the type map(*), array(*) or function(*) and
     a canonical text (xp3_result_string).

   Everything else is parsed and raises "not implemented" (Xp3Error.not_implemented) when
   it is evaluated, a function that F&O 3.1 does not define is the error XPST0017. Errors
   carry the code of the specification, eg XPTY0004. */

#ifndef BUILDING_DIST_XMQ
#include"xml_dom.h"
#include"xml_xpath.h"
#include"xml_xpath31_format.h"
#endif

#include<stdbool.h>
#include<stddef.h>

/** An error of an XPath 3.1 expression. */
typedef struct Xp3Error
{
    /** The error code of the specification, eg XPST0003 or XPTY0004, "" when not_implemented. */
    char code[16];
    char message[256];
    /** The expression uses a part of XPath 3.1 that is not implemented yet. */
    bool not_implemented;
    /** A syntax error (XPST0003) has a position, line and col start at 1. */
    bool has_position;
    size_t line, col;
} Xp3Error;

/** An external variable: $Q{uri}local is bound to the node when it is not NULL, else to
    the value of the expression select, which is evaluated without a context item (and
    sees no other variables). */
typedef struct Xp3Variable
{
    const char *uri;     // NULL for no namespace.
    const char *local;
    const char *select;
    XMQNode *node;
} Xp3Variable;

/** A decimal format of the static context for fn:format-number, local NULL for the
    unnamed one (it replaces the default). */
typedef struct Xp3NamedDecimalFormat
{
    const char *uri;
    const char *local;
    Xp3DecimalFormat format;
} Xp3NamedDecimalFormat;

/** A resource of fn:json-doc, fn:doc and fn:unparsed-text: the URI uri is read from the
    local file. */
typedef struct Xp3Resource
{
    const char *uri;
    const char *file;
} Xp3Resource;

/** A document that fn:doc returns for the URI uri, eg the context document, so that both
    are the same node. */
typedef struct Xp3Document
{
    const char *uri;
    XMQNode *document;
} Xp3Document;

/** A collection of fn:collection and fn:uri-collection: the documents read from the
    files of the resources (in order), their document URI is the uri of the resource. The
    uri of the collection is "" for the default collection. */
typedef struct Xp3Collection
{
    const char *uri;
    const Xp3Resource *items;
    size_t num_items;
} Xp3Collection;

/** A collation URI that the host defines as another collation URI that select3 supports,
    eg the caseblind collation of the QT3 catalog as the UCA collation with strength=secondary. */
typedef struct Xp3CollationAlias
{
    const char *uri;
    const char *collation;
} Xp3CollationAlias;

/** Zero the settings with memset before filling in the parts that are used. */
typedef struct Xp3Settings
{
    /** Prefixes that may be used in addition to the predeclared xml, xs, fn, math, map,
        array and err. */
    const XmlXPathNamespace *namespaces;
    size_t num_namespaces;
    const Xp3Variable *variables;
    size_t num_variables;
    /** Two formats with the same name are the error XQST0111, two properties with the
        same character XQST0098, a zero-digit that is not the zero of a digit family XQST0097. */
    const Xp3NamedDecimalFormat *decimal_formats;
    size_t num_decimal_formats;
    /** The resources that fn:json-doc, fn:doc and fn:unparsed-text read instead of the
        URI. Other URIs are read as a file: URI (or a relative path from the current
        directory when there is no base URI). */
    const Xp3Resource *resources;
    size_t num_resources;
    const Xp3Document *documents;
    size_t num_documents;
    const Xp3Collection *collections;
    size_t num_collections;
    /** The static base URI, an absolute URI, or NULL for none. Relative URIs of fn:doc,
        fn:unparsed-text, fn:json-doc and fn:resolve-uri are resolved against it. */
    const char *base_uri;
    /** A map or an array in the result becomes an element in the json mapping of xmq (D17,
        D19): a map is the element _ with one element per key (named by the key, or
        _(_=key) when the key is not an NCName or is _), an array _(A) with a _
        per member. A value is text (a string that looks like a json number, true, false or
        null gets the attribute S), the empty sequence null, several items an array, an
        element node a copy. A function item in it is the error SERE0021. xp3_result_node
        returns the element, xp3_result_type still map(*) or array(*). */
    bool maps_as_elements;
    /** The default collation of the static context, an absolute collation URI (or an alias),
        NULL for the codepoint collation. It is used by the functions called without a
        collation, by the value and general comparisons of strings and by
        fn:default-collation. A collation that select3 does not support is FOCH0002. */
    const char *default_collation;
    const Xp3CollationAlias *collation_aliases;
    size_t num_collation_aliases;
    /** The default element/type namespace of the static context, NULL or "" for no
        namespace. Unprefixed element names (not attribute names) and type names, and
        unprefixed strings cast to xs:QName, are in it. */
    const char *default_element_namespace;
} Xp3Settings;

typedef struct Xp3Result Xp3Result;

/**
   Evaluate the expression with the context node as context item (NULL for no context
   item). Returns the result sequence, or NULL and fills in error.
*/
Xp3Result *xp3_evaluate(const char *expr, XMQNode *context, const Xp3Settings *settings, Xp3Error *error);

size_t xp3_result_size(const Xp3Result *r);
/** The node of item i, or NULL when the item is an atomic value. */
XMQNode *xp3_result_node(const Xp3Result *r, size_t i);
/** The atomic value of item i cast to xs:string, or NULL when the item is a node. For a
    map, an array or a function, a canonical text of it that the tests compare, eg
    map{xs:string "a":(xs:integer "1")}. */
const char *xp3_result_string(const Xp3Result *r, size_t i);
/** The type of item i, eg xs:integer, node() for a node, map(*), array(*) or function(*). */
const char *xp3_result_type(const Xp3Result *r, size_t i);
void xp3_result_free(Xp3Result *r);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_MODULE
#endif

#endif // XML_XPATH31_H
