/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_H
#define XML_XPATH31_H

/* XPath 3.1 on the native dom (xml_dom.h), used by the command select3.

   xp3_evaluate evaluates the text of an expression once. A host that evaluates expressions
   many times, eg a stylesheet, compiles them (xp3_compile) and runs them in an evaluation
   context (Xp3Ctx), see "Compiled expressions" below.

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
     normalize-unicode (xml_xpath31_normalize.h); abs, ceiling, floor, round, round-half-to-even, sum, avg,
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
#include"permissions.h"
#include"xml_dom.h"
#include"xml_xpath.h"
#include"xml_xpath31_format.h"
#endif

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

// The functions that evaluate one kind of expression are not inlined in the recursive one,
// whose frame would then have the buffers of them all.
#if defined(__GNUC__) || defined(__clang__)
#define XP3_OUTLINE __attribute__((noinline))
#else
#define XP3_OUTLINE
#endif

/** An error of an XPath 3.1 expression. */
struct Xp3Value;

/** What fn:error, or a host, says about an error besides the code and the message. */
typedef struct Xp3ErrorInfo
{
    const char *uri, *prefix, *local;  // The name of the code, uri is NULL for no namespace.
    const char *description;           // All of it, NULL for none.
    const struct Xp3Value *value;      // The error object, NULL for none.
} Xp3ErrorInfo;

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
    /** NULL when the code is in the namespace of err and the message says all. It lives as long as
        the context, xp3_evaluate and xp3_compile never set it. */
    const Xp3ErrorInfo *info;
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
    const void *space;   // The whitespace rules it was read with, see Xp3Host.space.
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

struct Xp3Names;

/** Zero the settings with memset before filling in the parts that are used. A compiled
    expression uses the namespaces, the decimal formats, the base URI, the collations, the
    default element namespace, no_predeclared and the names. A context uses the resources, the documents and
    the collections. Only xp3_evaluate uses the variables and maps_as_elements. */
struct Xp3Ctx;
struct Xp3Value;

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
    /** The seed of fn:random-number-generator() without a seed, NULL for a new one in every
        evaluation. */
    const uint64_t *random_seed;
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
    /** Only the prefix xml is predeclared, as in a stylesheet. */
    bool no_predeclared;
    /** The files and environment variables that can be read, NULL for all (permissions.h). */
    XMQPermissions *permissions;
    /** The variables and functions of the host, NULL for none, not used by xp3_evaluate. */
    const struct Xp3Names *names;
    /** fn:transform: run the transformation of the options (a map, item 0 of options) and return
        the map of its results, made in c. The static base URI is that of the call. NULL and the
        error when it fails. Without it fn:transform is the error FOXT0004. */
    const struct Xp3Value *(*transform)(void *data, struct Xp3Ctx *c, const struct Xp3Value *options, const char *base_uri,
                                        struct Xp3Error *error);
    void *transform_data;
} Xp3Settings;

typedef struct Xp3Result Xp3Result;

/**
   Evaluate the expression with the context node as context item (NULL for no context
   item). Returns the result sequence, or NULL and fills in error.
*/
Xp3Result *xp3_evaluate(const char *expr, XMQNode *context, const Xp3Settings *settings, Xp3Error *error);

/** An expression compiled once and evaluated many times, with the variables of the settings. The
    settings must live as long. Between the evaluations a variable can get another value, and
    variables can be added at the end, but the parts that a compiled expression uses must not change. */
typedef struct Xp3Query Xp3Query;

/** Compile the expression, or return NULL and fill in error. */
Xp3Query *xp3_query_new(const char *expr, const Xp3Settings *settings, Xp3Error *error);
/** Evaluate it, like xp3_evaluate, but a map or an array that cannot be an element (maps_as_elements) is
    not an error: it has neither a node nor a string, see xp3_result_element_error. */
Xp3Result *xp3_query_run(const Xp3Query *q, XMQNode *context, Xp3Error *error);
void xp3_query_free(Xp3Query *q);
/** Why a map or an array of the result has no element, or NULL when they all have one. */
const Xp3Error *xp3_result_element_error(const Xp3Result *r);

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

/* Compiled expressions //////////////////////////////////////////////////////////////////

   A compiled expression never changes, so it can be used by several contexts. An Xp3Ctx
   holds what the evaluations share: the current time, the documents read, the nodes made,
   the compiled regular expressions and the memory of the values. One thread uses a context
   at a time.

   A value (Xp3Value) is a sequence of any items, also maps, arrays and functions. It is
   freed with the scope it was made in: a scope begins with xp3_scope_enter and ends with
   xp3_scope_leave, outside of all scopes a value lives as long as the context. The call of
   a callback of the host is a scope too, which ends with the evaluation that made the call.
   The expressions that made the functions in a value must live as long as the value. */

typedef struct Xp3Expr Xp3Expr;
typedef struct Xp3Ctx Xp3Ctx;
typedef struct Xp3Value Xp3Value;

/** A function of the host. The arguments and the result are converted to the types with the
    function conversion rules, a value that does not match is the error XPTY0004. It must
    live as long as the expressions that use it. */
typedef struct Xp3HostFunction
{
    /** The id that Xp3Host.call gets. */
    size_t id;
    /** The types of the parameters (xp3_compile_type), one for every argument. NULL is item()*,
        for all of them or for one. */
    const Xp3Expr *const *param_types;
    /** The type of the result, NULL for item()*. */
    const Xp3Expr *result_type;
} Xp3HostFunction;

/** The variables and functions that the host adds to the static context of an expression.
    The functions may be NULL. */
typedef struct Xp3Names
{
    void *data;
    /** Find the variable, uri is NULL for no namespace. Sets the id that Xp3Host.variable gets. */
    bool (*find_variable)(void *data, const char *uri, const char *local, size_t *id);
    /** Find the function, or return NULL. It is called for the functions that are not built in,
        also by fn:function-lookup during an evaluation. */
    const Xp3HostFunction *(*find_function)(void *data, const char *uri, const char *local, size_t arity);
} Xp3Names;

/** The context item of an evaluation, or of a call of a function of the host. */
typedef struct Xp3ContextItem
{
    /** The context item is item number index of the value, NULL for no context item. */
    const Xp3Value *value;
    size_t index;
    /** position() and last(), size is 0 when last() is absent. */
    size_t pos, size;
} Xp3ContextItem;

/** The values of the variables and the calls of the functions of Xp3Names. A callback may run
    other expressions in the same context. It returns NULL and fills in the error when it
    fails, and the evaluation fails with that error. */
typedef struct Xp3Host
{
    void *data;
    const Xp3Value *(*variable)(void *data, size_t id, Xp3Error *error);
    const Xp3Value *(*call)(void *data, size_t id, const Xp3Value *const *args, size_t num_args,
                            const Xp3ContextItem *context, Xp3Error *error);
    /** A document was read by fn:doc, the host may change it, eg strip its whitespace with the
        rules space. NULL when it is not needed. */
    void (*loaded)(void *data, XMQNode *document, const void *space);
    /** The whitespace rules (of the package) that fn:doc reads a document with now. A document
        is read once for each rules, NULL when there are no rules or when it is not needed. */
    const void *(*space)(void *data);
    /** Read the document of the absolute uri for fn:doc and the documents of fn:collection, in
        place of the file. NULL when it cannot be read. The context takes over the document. NULL
        when the files are read. */
    XmlDom *(*load)(void *data, const char *uri);
} Xp3Host;

/** Compile the expression. The compiled expression refers to the settings, which must live
    as long. Returns NULL and fills in error (which may be NULL). */
Xp3Expr *xp3_compile(const char *expr, const Xp3Settings *settings, Xp3Error *error);
/** Compile a sequence type, eg element(a)*, for xp3_value_convert and Xp3HostFunction. */
Xp3Expr *xp3_compile_type(const char *type, const Xp3Settings *settings, Xp3Error *error);
/** Compile a pattern of XSLT 3.0. A text that is an expression but not a pattern is the error
    XTSE0340. */
Xp3Expr *xp3_compile_pattern(const char *pattern, const Xp3Settings *settings, Xp3Error *error);
void xp3_expr_free(Xp3Expr *e);

/** A context, host may be NULL. The settings and the host must live as long as the context. */
Xp3Ctx *xp3_ctx_new(const Xp3Settings *settings, const Xp3Host *host);
void xp3_ctx_free(Xp3Ctx *c);
/** The permissions of the settings of the context. */
XMQPermissions *xp3_ctx_permissions(const Xp3Ctx *c);

/** Evaluate the expression, context may be NULL. Returns NULL and fills in error (which may be
    NULL). */
const Xp3Value *xp3_run(Xp3Ctx *c, const Xp3Expr *e, const Xp3ContextItem *context, Xp3Error *error);
/** Evaluate the effective boolean value of the expression, returns false on an error. */
bool xp3_run_boolean(Xp3Ctx *c, const Xp3Expr *e, const Xp3ContextItem *context, bool *result, Xp3Error *error);

/** The number of alternatives of the pattern, a | b has two, and the default priority of one. */
size_t xp3_pattern_size(const Xp3Expr *p);
double xp3_pattern_priority(const Xp3Expr *p, size_t i);
/** Whether a quick check of the last step shows that the node does not match any alternative. */
bool xp3_pattern_excludes(const Xp3Expr *p, XMQNode *n);
/** The local name that a node must have to match alternative i, when its last step tests an
    element or attribute name, else NULL. An index of template rules uses it. */
const char *xp3_pattern_name(const Xp3Expr *p, size_t i);
/** Whether item index of the value matches the alternative i. Returns false and fills in error
    when the evaluation of a predicate fails. */
bool xp3_pattern_match(Xp3Ctx *c, const Xp3Expr *p, size_t i, const Xp3Value *v, size_t index, bool *matches, Xp3Error *error);

/** Begin a scope: the values made from now on are freed by the xp3_scope_leave that matches. */
bool xp3_scope_enter(Xp3Ctx *c);
/** The nesting of scopes, to leave those that are open after an error. */
size_t xp3_scope_level(const Xp3Ctx *c);
/** End the scope. The value v (may be NULL) is moved to the scope around it. */
const Xp3Value *xp3_scope_leave(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error);
/** The same value, for as long as the context lives. */
const Xp3Value *xp3_value_keep(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error);
/** The same value in the scope around the current one. */
const Xp3Value *xp3_value_outer(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error);
/** Convert the value to the type with the function conversion rules. Returns NULL and the error
    XPTY0004 for a value that does not match, the message begins with "the " and what. */
const Xp3Value *xp3_value_convert(Xp3Ctx *c, const Xp3Value *v, const Xp3Expr *type, const char *what, Xp3Error *error);

/** The atomized value. */
const Xp3Value *xp3_value_atomize(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error);

/** The value with the members of the arrays instead of the arrays. */
const Xp3Value *xp3_value_flatten(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error);

typedef enum Xp3SortKind
{
    XP3_SORT_ANY,      // The atomic values as they are, untyped as a string.
    XP3_SORT_TEXT,
    XP3_SORT_NUMBER,
} Xp3SortKind;

typedef struct Xp3SortKey
{
    Xp3SortKind kind;
    bool descending;
    const char *collation; // An absolute URI, NULL for the codepoint collation.
} Xp3SortKey;

/** The stable order of n things by their keys, values[i * num_keys + k] is key k of number i.
    A key of more than one item is the error XTTE1020. When same is not NULL, same[i] is set to
    whether number order[i] has the same keys as number order[i - 1]. */
bool xp3_sort_values(Xp3Ctx *c, const Xp3SortKey *keys, size_t num_keys, const Xp3Value *const *values, size_t n,
                     size_t *order, bool *same, Xp3Error *error);

/** The map with one entry, the key is one atomic value. */
const Xp3Value *xp3_map_entry(Xp3Ctx *c, const Xp3Value *key, const Xp3Value *value, Xp3Error *error);
/** One map with the entries of all the maps in v, FOJS0003 when a key occurs twice and XPTY0004
    for an item that is not a map. */
const Xp3Value *xp3_map_join(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error);
/** The number of entries of the map that is item i, or SIZE_MAX when it is not a map. */
size_t xp3_value_map_size(const Xp3Value *v, size_t i);
/** Call the function item f (item 0) with the arguments. Returns NULL and the error when it fails. */
const Xp3Value *xp3_value_call(Xp3Ctx *c, const Xp3Value *f, const Xp3Value *const *args, size_t num_args, Xp3Error *error);
/** The number of members of the array that is item i, or SIZE_MAX when it is not an array. */
size_t xp3_value_array_size(const Xp3Value *v, size_t i);
/** Member k (from 0) of the array that is item i. */
const Xp3Value *xp3_value_array_member(Xp3Ctx *c, const Xp3Value *v, size_t i, size_t k, Xp3Error *error);
/** The key and the value of entry k, in the order of the map, of the map that is item i. */
bool xp3_value_map_entry(Xp3Ctx *c, const Xp3Value *v, size_t i, size_t k, const Xp3Value **key, const Xp3Value **value, Xp3Error *error);

/** Numbers for the key values of xsl:for-each-group and xsl:key, 0 for the first one added. Two
    keys are the same when fn:deep-equal says so with the collation, an untyped value is a string. */
typedef struct Xp3KeyTable Xp3KeyTable;
/** A table that lives as long as the current scope, or as the context when lasting is set. The
    collation is an absolute URI, NULL for the codepoint collation. */
Xp3KeyTable *xp3_keys_new(Xp3Ctx *c, const char *collation, bool lasting, Xp3Error *error);
/** Find the key, the n items of the atomized value from number first. Sets number to SIZE_MAX
    when there is none, or adds it. Returns false and fills in error when it fails. */
bool xp3_keys_find(Xp3Ctx *c, Xp3KeyTable *t, const Xp3Value *v, size_t first, size_t n, bool add, size_t *number, Xp3Error *error);

/** The compiled regular expression, which lives as long as the context. Returns NULL and the
    error FORX0001 for the flags or FORX0002 for the pattern. */
struct Xp3Regex *xp3_ctx_regex(Xp3Ctx *c, const char *pattern, const char *flags, Xp3Error *error);

/** Call fn(data) when the context is freed, before its memory is freed. The calls are made in
    the reverse order. False when there is no memory. */
bool xp3_ctx_on_free(Xp3Ctx *c, void (*fn)(void *data), void *data);

/** The document that new nodes without a parent are made in, they live as long as the context
    when xp3_ctx_own has been called for them. */
XmlDom *xp3_ctx_dom(Xp3Ctx *c);
bool xp3_ctx_own(Xp3Ctx *c, XMQNode *root);
/** The context frees the document. */
bool xp3_ctx_own_document(Xp3Ctx *c, XmlDom *dom);
/** Give the caller the document that the context owns (xp3_ctx_own_document) with this
    document node, NULL when it does not own it. */
XmlDom *xp3_ctx_release_document(Xp3Ctx *c, const XMQNode *document);
/** The document node that fn:doc gives for the URI. */
XMQNode *xp3_ctx_document(Xp3Ctx *c, const char *href, const char *base_uri, Xp3Error *error);
/** Whether fn:doc or the function above has read the document of the absolute URI. */
bool xp3_ctx_has_read(const Xp3Ctx *c, const char *uri);
/** Check an output:serialization-parameters element, false and the error when it is not valid. */
bool xp3_ctx_check_parameters(Xp3Ctx *c, XMQNode *element, Xp3Error *error);

/** The value as text as fn:serialize writes it, to be freed by the caller. The parameters are an
    expression that gives a map, and it sees the predeclared prefixes. */
char *xp3_value_serialize(Xp3Ctx *c, const Xp3Value *v, const char *params, Xp3Error *error);

/** The base URI of a node, NULL for none. It lives as long as the current scope. */
const char *xp3_ctx_base_uri(Xp3Ctx *c, XMQNode *n, Xp3Error *error);
bool xp3_value_add_uri(Xp3Ctx *c, Xp3Value *v, const char *uri);
bool xp3_value_add_qname(Xp3Ctx *c, Xp3Value *v, const char *uri, const char *prefix, const char *local);
/** Whether the values have the same items: the same nodes, and atomic values of the same type
    that are equal. Functions, maps and arrays are never the same. */
bool xp3_value_identical(Xp3Ctx *c, const Xp3Value *a, const Xp3Value *b);
uint64_t xp3_value_hash(const Xp3Value *v);

/** Limit the nesting by the stack that is used from here on to seven eighths of its size. The
    calls of host functions do it themselves, a host that nests in other ways too begins with it. */
void xp3_ctx_limit_stack(Xp3Ctx *c);
/** The same, but the stack that is used is that since the limit of the other context began. */
void xp3_ctx_share_stack(Xp3Ctx *c, const Xp3Ctx *other);
bool xp3_ctx_has_stack(const Xp3Ctx *c);
/** Whether the host function being called was called through a function item, the context
    item is then the one where the item was made. */
bool xp3_ctx_dynamic_call(const Xp3Ctx *c);
/** Whether the host function being called was called in the body of an inline function. */
bool xp3_ctx_in_inline_function(const Xp3Ctx *c);
/** The nodes in document order without duplicates. */
const Xp3Value *xp3_value_in_order(Xp3Ctx *c, const Xp3Value *v, Xp3Error *error);
/** Whether the value matches the type as it is, without a conversion. */
bool xp3_value_instance(Xp3Ctx *c, const Xp3Value *v, const Xp3Expr *type);
/** The nodes made in c come after those of the other context in document order, and they get
    other ids of fn:generate-id. */
void xp3_ctx_number_after(Xp3Ctx *c, const Xp3Ctx *other);

/** Memory that lives as long as the current scope, zeroed. NULL when there is none. */
void *xp3_ctx_alloc(Xp3Ctx *c, size_t size);
/** Zeroed memory in the scope around the current one, as xp3_value_outer. */
void *xp3_ctx_alloc_outer(Xp3Ctx *c, size_t size);

/** An empty value, add items to it before it is used, in the scope it was made in. They
    return NULL or false when there is no memory. */
Xp3Value *xp3_value_new(Xp3Ctx *c);
bool xp3_value_add_node(Xp3Ctx *c, Xp3Value *v, XMQNode *n);
bool xp3_value_add_string(Xp3Ctx *c, Xp3Value *v, const char *s);
bool xp3_value_add_untyped(Xp3Ctx *c, Xp3Value *v, const char *s);
bool xp3_value_add_integer(Xp3Ctx *c, Xp3Value *v, int64_t i);
bool xp3_value_add_double(Xp3Ctx *c, Xp3Value *v, double d);
bool xp3_value_add_boolean(Xp3Ctx *c, Xp3Value *v, bool b);
/** Add item i of another value of the same scope, or of a scope around it. */
bool xp3_value_add_item(Xp3Ctx *c, Xp3Value *v, const Xp3Value *from, size_t i);

size_t xp3_value_size(const Xp3Value *v);
/** The node of item i, NULL when it is not a node. */
XMQNode *xp3_value_node(const Xp3Value *v, size_t i);
/** The type of item i as in xp3_result_type. */
const char *xp3_value_type(const Xp3Value *v, size_t i);
/** The name in item i when it is an xs:QName, else false. The uri is NULL for no namespace. */
bool xp3_value_qname(const Xp3Value *v, size_t i, const char **uri, const char **local);
/** The string value of item i, to be freed by the caller. A map, an array or a function has
    none (FOTY0014). */
char *xp3_value_string(Xp3Ctx *c, const Xp3Value *v, size_t i, Xp3Error *error);
/** The atomic item i as a number rounded to an integer as fn:round does, false when it is not a
    number, or not a finite one. */
bool xp3_value_rounded(Xp3Ctx *c, const Xp3Value *v, size_t i, Xp3Dec *out);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_MODULE
#endif

#endif // XML_XPATH31_H
