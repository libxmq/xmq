/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XSLT30_H
#define XML_XSLT30_H

/* The XSLT 3.0 engine, written from the specification (W3C Recommendation 8 June 2017) on
   the XPath 3.1 evaluator of xml_xpath31.h. The parts are

     xml_xslt30_elements.c   the elements and attributes of XSLT 3.0
     xml_xslt30_module.c     reads the stylesheet modules: whitespace, use-when, shadow
                             attributes, static variables, xsl:include and xsl:import
     xml_xslt30_compile.c    makes the instructions and declarations and reports the static
                             errors

   A compiled stylesheet is a list of declarations, each a tree of instructions (Xslt30Instr)
   with the attributes compiled: expressions, value templates, names and choices. It never
   changes. There is no streaming, streamable="yes" is accepted and ignored, and no schema
   awareness (the static errors XTSE1650 and XTSE1660).

   Not done yet: packages that use other packages (xsl:use-package), the rules for patterns
   that the grammar of XPath does not have, and running the stylesheet. */

#ifndef BUILDING_DIST_XMQ
#include"xml_dom.h"
#include"xml_xpath.h"
#include"xml_xpath31.h"
#include"xml_xpath31_format.h"
#endif

#include<setjmp.h>
#include<stdbool.h>
#include<stddef.h>

#define XSLT30_NS "http://www.w3.org/1999/XSL/Transform"

// The elements and attributes ////////////////////////////////////////////////////////////

/** The elements of XSLT 3.0: the enum, the name, the kind, the attributes and the content.

    The attributes are separated by spaces and written name:type, with ! after the type when
    the attribute is required. A type in {} is an attribute value template. The types are
    those of Xslt30ValueKind, or the permitted words separated by |.

    The content is a list of parts, each with ? * or + after it as in a regular expression:
    the name of an element without xsl:, a choice (a|b), seq for a sequence constructor, or
    decls for the declarations of a stylesheet. An empty list is an element that must be
    empty, and text is only text.

    Kinds: I instruction, D declaration, B both, - neither. */
#define XSLT30_ELEMENTS \
    X(ACCEPT, "accept", '-', "component:template|function|attribute-set|variable|mode|*! names:tokens! visibility:public|private|final|abstract|hidden!", "") \
    X(ACCUMULATOR, "accumulator", 'D', "name:qname! initial-value:expr! as:type streamable:bool", "accumulator-rule+") \
    X(ACCUMULATOR_RULE, "accumulator-rule", '-', "match:pattern! phase:start|end select:expr", "seq") \
    X(ANALYZE_STRING, "analyze-string", 'I', "select:expr! regex:{string}! flags:{string}", "matching-substring? non-matching-substring? fallback*") \
    X(APPLY_IMPORTS, "apply-imports", 'I', "", "with-param*") \
    X(APPLY_TEMPLATES, "apply-templates", 'I', "select:expr mode:mode", "(sort|with-param)*") \
    X(ASSERT, "assert", 'I', "test:expr! select:expr error-code:{qname}", "seq") \
    X(ATTRIBUTE, "attribute", 'I', "name:{qname}! namespace:{uri} select:expr separator:{string} type:schematype validation:validation", "seq") \
    X(ATTRIBUTE_SET, "attribute-set", 'D', "name:qname! use-attribute-sets:qnames visibility:public|private|final|abstract streamable:bool", "attribute*") \
    X(BREAK, "break", 'I', "select:expr", "seq") \
    X(CALL_TEMPLATE, "call-template", 'I', "name:qname!", "with-param*") \
    X(CATCH, "catch", '-', "errors:nametests select:expr", "seq") \
    X(CHARACTER_MAP, "character-map", 'D', "name:qname! use-character-maps:qnames", "output-character*") \
    X(CHOOSE, "choose", 'I', "", "when+ otherwise?") \
    X(COMMENT, "comment", 'I', "select:expr", "seq") \
    X(CONTEXT_ITEM, "context-item", '-', "as:itemtype use:required|optional|absent", "") \
    X(COPY, "copy", 'I', "select:expr copy-namespaces:bool inherit-namespaces:bool use-attribute-sets:qnames type:schematype validation:validation", "seq") \
    X(COPY_OF, "copy-of", 'I', "select:expr! copy-accumulators:bool copy-namespaces:bool type:schematype validation:validation", "") \
    X(DECIMAL_FORMAT, "decimal-format", 'D', "name:qname decimal-separator:char grouping-separator:char infinity:string minus-sign:char exponent-separator:char NaN:string percent:char per-mille:char zero-digit:char digit:char pattern-separator:char", "") \
    X(DOCUMENT, "document", 'I', "validation:validation type:schematype", "seq") \
    X(ELEMENT, "element", 'I', "name:{qname}! namespace:{uri} inherit-namespaces:bool use-attribute-sets:qnames type:schematype validation:validation", "seq") \
    X(EVALUATE, "evaluate", 'I', "xpath:expr! as:type base-uri:{uri} with-params:expr context-item:expr namespace-context:expr schema-aware:{bool}", "(with-param|fallback)*") \
    X(EXPOSE, "expose", '-', "component:template|function|attribute-set|variable|mode|*! names:tokens! visibility:public|private|final|abstract!", "") \
    X(FALLBACK, "fallback", 'I', "", "seq") \
    X(FOR_EACH, "for-each", 'I', "select:expr!", "sort* seq") \
    X(FOR_EACH_GROUP, "for-each-group", 'I', "select:expr! group-by:expr group-adjacent:expr group-starting-with:pattern group-ending-with:pattern composite:bool collation:{uri}", "sort* seq") \
    X(FORK, "fork", 'I', "", "(sequence|for-each-group|fallback)*") \
    X(FUNCTION, "function", 'D', "name:qname! as:type visibility:public|private|final|abstract streamability:string override-extension-function:bool override:bool new-each-time:maybe cache:bool", "param* seq") \
    X(GLOBAL_CONTEXT_ITEM, "global-context-item", 'D', "as:itemtype use:required|optional|absent", "") \
    X(IF, "if", 'I', "test:expr!", "seq") \
    X(IMPORT, "import", 'D', "href:uri!", "") \
    X(IMPORT_SCHEMA, "import-schema", 'D', "namespace:uri schema-location:uri", "any") \
    X(INCLUDE, "include", 'D', "href:uri!", "") \
    X(ITERATE, "iterate", 'I', "select:expr!", "param* on-completion? seq") \
    X(KEY, "key", 'D', "name:qname! match:pattern! use:expr composite:bool collation:uri", "seq") \
    X(MAP, "map", 'I', "", "seq") \
    X(MAP_ENTRY, "map-entry", 'I', "key:expr! select:expr", "seq") \
    X(MATCHING_SUBSTRING, "matching-substring", '-', "", "seq") \
    X(MERGE, "merge", 'I', "", "merge-source+ merge-action fallback*") \
    X(MERGE_ACTION, "merge-action", '-', "", "seq") \
    X(MERGE_KEY, "merge-key", '-', "select:expr lang:{language} order:{ascending|descending} collation:{uri} case-order:{upper-first|lower-first} data-type:{string}", "seq") \
    X(MERGE_SOURCE, "merge-source", '-', "name:ncname for-each-item:expr for-each-source:expr select:expr! streamable:bool use-accumulators:accumulators sort-before-merge:bool validation:validation type:schematype", "merge-key+") \
    X(MESSAGE, "message", 'I', "select:expr terminate:{bool} error-code:{qname}", "seq") \
    X(MODE, "mode", 'D', "name:qname streamable:bool use-accumulators:accumulators on-no-match:deep-copy|shallow-copy|deep-skip|shallow-skip|text-only-copy|fail on-multiple-match:use-last|fail warning-on-no-match:bool warning-on-multiple-match:bool typed:typed visibility:public|private|final", "") \
    X(NAMESPACE, "namespace", 'I', "name:{string}! select:expr", "seq") \
    X(NAMESPACE_ALIAS, "namespace-alias", 'D', "stylesheet-prefix:prefix! result-prefix:prefix!", "") \
    X(NEXT_ITERATION, "next-iteration", 'I', "", "with-param*") \
    X(NEXT_MATCH, "next-match", 'I', "", "(with-param|fallback)*") \
    X(NON_MATCHING_SUBSTRING, "non-matching-substring", '-', "", "seq") \
    X(NUMBER, "number", 'I', "value:expr select:expr level:single|multiple|any count:pattern from:pattern format:{string} lang:{language} letter-value:{alphabetic|traditional} ordinal:{string} start-at:{integers} grouping-separator:{string} grouping-size:{string}", "") \
    X(ON_COMPLETION, "on-completion", '-', "select:expr", "seq") \
    X(ON_EMPTY, "on-empty", 'I', "select:expr", "seq") \
    X(ON_NON_EMPTY, "on-non-empty", 'I', "select:expr", "seq") \
    X(OTHERWISE, "otherwise", '-', "", "seq") \
    X(OUTPUT, "output", 'D', "name:qname method:method allow-duplicate-names:bool build-tree:bool byte-order-mark:bool cdata-section-elements:qnames doctype-public:string doctype-system:string encoding:string escape-uri-attributes:bool html-version:decimal include-content-type:bool indent:bool item-separator:string json-node-output-method:method media-type:string normalization-form:string omit-xml-declaration:bool parameter-document:uri standalone:boolomit suppress-indentation:qnames undeclare-prefixes:bool use-character-maps:qnames version:token", "") \
    X(OUTPUT_CHARACTER, "output-character", '-', "character:char! string:string!", "") \
    X(OVERRIDE, "override", '-', "", "(template|function|variable|param|attribute-set)*") \
    X(PACKAGE, "package", '-', "id:string name:uri package-version:version input-type-annotations:preserve|strip|unspecified declared-modes:bool", "decls") \
    X(PARAM, "param", 'D', "name:qname! select:expr as:type required:bool tunnel:bool static:bool", "seq") \
    X(PERFORM_SORT, "perform-sort", 'I', "select:expr", "sort+ seq") \
    X(PRESERVE_SPACE, "preserve-space", 'D', "elements:nametests!", "") \
    X(PROCESSING_INSTRUCTION, "processing-instruction", 'I', "name:{string}! select:expr", "seq") \
    X(RESULT_DOCUMENT, "result-document", 'I', "format:{qname} href:{uri} validation:validation type:schematype method:{method} allow-duplicate-names:{bool} build-tree:{bool} byte-order-mark:{bool} cdata-section-elements:{qnames} doctype-public:{string} doctype-system:{string} encoding:{string} escape-uri-attributes:{bool} html-version:{decimal} include-content-type:{bool} indent:{bool} item-separator:{string} json-node-output-method:{method} media-type:{string} normalization-form:{string} omit-xml-declaration:{bool} parameter-document:{uri} standalone:{boolomit} suppress-indentation:{qnames} undeclare-prefixes:{bool} use-character-maps:qnames output-version:{token}", "seq") \
    X(SEQUENCE, "sequence", 'I', "select:expr", "seq") \
    X(SORT, "sort", '-', "select:expr lang:{language} order:{ascending|descending} collation:{uri} stable:{bool} case-order:{upper-first|lower-first} data-type:{string}", "seq") \
    X(SOURCE_DOCUMENT, "source-document", 'I', "href:{uri}! streamable:bool use-accumulators:accumulators validation:validation type:schematype", "seq") \
    X(STRIP_SPACE, "strip-space", 'D', "elements:nametests!", "") \
    X(STYLESHEET, "stylesheet", '-', "id:string input-type-annotations:preserve|strip|unspecified", "decls") \
    X(TEMPLATE, "template", 'D', "match:pattern name:qname priority:decimal mode:modes as:type visibility:public|private|final|abstract", "context-item? param* seq") \
    X(TEXT, "text", 'I', "disable-output-escaping:bool", "text") \
    X(TRANSFORM, "transform", '-', "id:string input-type-annotations:preserve|strip|unspecified", "decls") \
    X(TRY, "try", 'I', "select:expr rollback-output:bool", "seq catch (catch|fallback)*") \
    X(USE_PACKAGE, "use-package", 'D', "name:uri! package-version:string", "(accept|override)*") \
    X(VALUE_OF, "value-of", 'I', "select:expr separator:{string} disable-output-escaping:bool", "seq") \
    X(VARIABLE, "variable", 'B', "name:qname! select:expr as:type static:bool visibility:public|private|final|abstract", "seq") \
    X(WHEN, "when", '-', "test:expr!", "seq") \
    X(WHERE_POPULATED, "where-populated", 'I', "", "seq") \
    X(WITH_PARAM, "with-param", '-', "name:qname! select:expr as:type tunnel:bool", "seq")

typedef enum Xslt30Op
{
#define X(op, name, kind, attrs, content) XSLT30_##op,
    XSLT30_ELEMENTS
#undef X
    XSLT30_NUM_ELEMENTS,
    /** A literal result element. */
    XSLT30_LITERAL_ELEMENT = XSLT30_NUM_ELEMENTS,
    /** A text node of the stylesheet, also a text value template. */
    XSLT30_LITERAL_TEXT,
    /** An extension instruction, or an element of a later version of XSLT: run the
        xsl:fallback children. */
    XSLT30_UNKNOWN,
} Xslt30Op;

typedef struct Xslt30Element
{
    const char *name;
    char kind;
    const char *attrs;
    const char *content;
} Xslt30Element;

/** The element of XSLT 3.0 with the local name, -1 when there is none. */
int xml_xslt30_find_element(const char *local);
const Xslt30Element *xml_xslt30_element(int op);

/** The types of the attributes. */
typedef enum Xslt30ValueKind
{
    XSLT30_V_STRING,
    XSLT30_V_WORD,         // One of the words of the table, word is its number.
    XSLT30_V_BOOL,         // yes true 1 or no false 0, word is 1 or 0.
    XSLT30_V_MAYBE,        // Also maybe, 2.
    XSLT30_V_BOOLOMIT,     // Also omit, 2.
    XSLT30_V_TYPED,        // Also strict 2, lax 3, unspecified 4.
    XSLT30_V_EXPR,
    XSLT30_V_PATTERN,
    XSLT30_V_TYPE,         // A sequence type.
    XSLT30_V_ITEMTYPE,
    XSLT30_V_QNAME,
    XSLT30_V_QNAMES,
    XSLT30_V_NCNAME,
    XSLT30_V_MODE,         // A name, #default, #unnamed or #current.
    XSLT30_V_MODES,        // Names, #default, #unnamed or #all.
    XSLT30_V_METHOD,       // xml, html ... or a name with a namespace.
    XSLT30_V_PREFIX,       // A prefix or #default.
    XSLT30_V_TOKEN,
    XSLT30_V_TOKENS,
    XSLT30_V_NAMETESTS,    // a:b, *, a:*, *:b or Q{uri}*, the uri or local of the name is then *.
    XSLT30_V_ACCUMULATORS, // Names, or #all.
    XSLT30_V_VERSION,      // The version of a package.
    XSLT30_V_INTEGERS,
    XSLT30_V_LANGUAGE,
    XSLT30_V_CHAR,
    XSLT30_V_DECIMAL,
    XSLT30_V_URI,
    XSLT30_V_SCHEMATYPE,   // Only for a schema aware processor.
    XSLT30_V_VALIDATION,
} Xslt30ValueKind;

/** Host functions with a smaller id are those of XSLT, from here the id is the position of
    the xsl:function plus this. */
#define XSLT30_FIRST_FUNCTION 1000

/** The type of an attribute in the table. */
typedef struct Xslt30AttrType
{
    Xslt30ValueKind kind;
    bool is_template;      // An attribute value template.
    bool required;
    const char *words;     // The permitted words of XSLT30_V_WORD, separated by |.
    size_t words_len;
} Xslt30AttrType;

/** Find the attribute of the element, false when it has no such attribute. */
bool xml_xslt30_find_attr(const Xslt30Element *e, const char *name, Xslt30AttrType *type);
/** The next required attribute of the element, p starts as e->attrs. False at the end. */
bool xml_xslt30_next_required(const char **p, char *name, size_t size);
/** Whether the attribute can be on every element of XSLT (without a namespace) and every
    literal result element (in the namespace of XSLT). */
bool xml_xslt30_is_standard_attr(const char *name);

// The compiled stylesheet ////////////////////////////////////////////////////////////////

typedef struct Xslt30Arena
{
    void *blocks;
    size_t used, size;
} Xslt30Arena;

typedef struct Xslt30Name
{
    const char *uri;       // NULL for no namespace.
    const char *local;     // For a mode also #unnamed, #current and #all.
} Xslt30Name;

/** What an element inherits: the static context of its expressions and its version. */
typedef struct Xslt30Static
{
    Xp3Settings xpath;     // Also the namespaces without the default namespace.
    const char *default_ns;        // xmlns="...", NULL for none.
    Xslt30Name default_mode;
    double version;
    bool expand_text;
    /** Namespaces that literal result elements do not copy, and those of extension elements. */
    const char **excluded, **extensions;
    size_t num_excluded, num_extensions;
} Xslt30Static;

/** A part of a value template: fixed text, or an expression when expr is not NULL. */
typedef struct Xslt30Part
{
    const char *text;
    Xp3Expr *expr;
} Xslt30Part;

typedef struct Xslt30Attr
{
    const char *name;
    Xslt30Name qname;      // For an attribute of a literal result element.
    Xslt30ValueKind kind;
    const char *text;      // The value, without spaces around it except for a string.
    int word;
    Xp3Expr *expr;         // XSLT30_V_EXPR, _PATTERN, _TYPE and _ITEMTYPE.
    const Xslt30Part *parts;   // A template with expressions, else NULL.
    size_t num_parts;
    const Xslt30Name *names;   // Of the kinds with names, for _METHOD when it has a namespace.
    size_t num_names;
    struct Xslt30Attr *next;
} Xslt30Attr;

struct Xslt30Component;

/** An element of the stylesheet. */
typedef struct Xslt30Instr
{
    Xslt30Op op;
    Xslt30Attr *attrs;
    struct Xslt30Instr *parent, *first, *last, *next;
    const Xslt30Static *st;
    const char *uri;       // The module,
    int line;              // and the line.
    Xslt30Name name;       // The name of a literal result element, a variable or a parameter.
    const char *prefix;    // Of the literal result element.
    const char *text;      // XSLT30_LITERAL_TEXT and xsl:text without expressions,
    const Xslt30Part *parts;   // and with them.
    size_t num_parts;
    /** A literal result element: the namespaces it copies, prefix "" for the default one. */
    const XmlXPathNamespace *namespaces;
    size_t num_namespaces;
    /** The slot in the frame of a local variable or parameter, for xsl:catch the first of the
        six of $err:code, description, value, module, line-number and column-number, for
        xsl:accumulator-rule $value. */
    size_t slot;
    /** The template of xsl:call-template. */
    struct Xslt30Component *target;
} Xslt30Instr;

typedef enum Xslt30ComponentKind
{
    XSLT30_C_TEMPLATE,
    XSLT30_C_FUNCTION,
    XSLT30_C_VARIABLE,         // Also parameters.
    XSLT30_C_ATTRIBUTE_SET,
    XSLT30_C_KEY,
    XSLT30_C_ACCUMULATOR,
    XSLT30_C_CHARACTER_MAP,
    XSLT30_C_MODE,
    XSLT30_C_OUTPUT,
    XSLT30_C_DECIMAL_FORMAT,
    XSLT30_C_OTHER,            // xsl:strip-space, xsl:namespace-alias...
} Xslt30ComponentKind;

/** A declaration. */
typedef struct Xslt30Component
{
    Xslt30ComponentKind kind;
    Xslt30Name name;           // local is NULL when it has no name.
    size_t arity;              // Of a function.
    /** A higher precedence wins. The modules that the level of this declaration imports have the
        precedences from first_precedence up to precedence. */
    int precedence, first_precedence;
    size_t position;           // In the order of the stylesheet tree, from 0.
    bool overridden;           // There is a declaration with the same name and higher precedence.
    XMQNode *node;
    Xslt30Instr *decl;
    size_t num_slots;          // The size of the frame of the local variables.
    const Xp3Value *value;     // Of a static variable.
    Xp3HostFunction function;  // Of a function.
    struct Xslt30Component *next;
} Xslt30Component;

/** A mode, a decimal format or an output definition: the attributes of all declarations merged. */
typedef struct Xslt30Merged
{
    Xslt30ComponentKind kind;  // Mode, output or decimal format.
    Xslt30Name name;           // local is NULL for the unnamed one.
    Xslt30Attr *attrs;
    struct Xslt30Merged *next;
} Xslt30Merged;

typedef struct Xslt30Alias
{
    const char *from, *to;     // Namespace names, "" for none.
    const char *prefix;        // The result prefix, "" for the default namespace.
    int precedence;
    struct Xslt30Alias *next;
} Xslt30Alias;

typedef struct Xslt30Stylesheet
{
    Xslt30Arena arena;
    XmlDom **doms;             // The modules.
    size_t num_doms;
    Xp3Expr **exprs;           // All expressions, to free them.
    size_t num_exprs, cap_exprs;
    Xp3Ctx *ctx;               // Of the static expressions, it has the values of the static variables.
    Xp3Names names;
    Xslt30Component *first, *last;
    size_t num_components;
    Xslt30Component **globals; // The global variables, see XSLT30_IS_GLOBAL.
    size_t num_globals, cap_globals;
    Xslt30Merged *merged;
    Xslt30Alias *aliases;
    Xslt30Name default_mode;   // Of the principal module.
} Xslt30Stylesheet;

typedef struct Xslt30Error
{
    char code[16];             // Eg XTSE0010, "" when not_implemented.
    char message[512];
    bool not_implemented;
    char uri[512];             // The module, "" when it is not known,
    int line;                  // and the line, 0 when it is not known.
} Xslt30Error;

/** The value of a static parameter, an expression without a context item. */
typedef struct Xslt30StaticParam
{
    const char *uri, *local;   // uri is NULL for no namespace.
    const char *select;
} Xslt30StaticParam;

/** Zero the settings with memset before filling in the parts that are used. */
typedef struct Xslt30Settings
{
    /** Read a module, or return NULL. The caller owns the document. NULL for local files. */
    XmlDom *(*loader)(void *user_data, const char *uri);
    void *loader_user_data;
    const Xslt30StaticParam *static_params;
    size_t num_static_params;
    const Xp3CollationAlias *collation_aliases;
    size_t num_collation_aliases;
} Xslt30Settings;

/** Compile the stylesheet, the document node of dom is an xsl:stylesheet, an xsl:package or a
    simplified stylesheet. The document is not changed and not used afterwards. Returns NULL and
    fills in the error. */
Xslt30Stylesheet *xml_xslt30_compile(XmlDom *dom, const Xslt30Settings *settings, Xslt30Error *error);
void xml_xslt30_free(Xslt30Stylesheet *s);

/** The id of a variable in an expression: a slot of the frame, or a number in globals. */
#define XSLT30_IS_GLOBAL(id) ((id) & 1)
#define XSLT30_ID_INDEX(id) ((id) >> 1)

/** The attribute of the instruction, NULL when it does not have it. */
const Xslt30Attr *xml_xslt30_attr(const Xslt30Instr *i, const char *name);

// Shared by the parts of the compiler ////////////////////////////////////////////////////

/** A local variable in scope. */
typedef struct Xslt30Local
{
    Xslt30Name name;
    size_t slot;
    struct Xslt30Local *outer;
} Xslt30Local;

/** A module that is being read. */
typedef struct Xslt30Module
{
    const char *uri;
    const struct Xslt30Module *parent;
} Xslt30Module;

/** A stylesheet level: a module and those it includes. */
typedef struct Xslt30Level
{
    int first_precedence, precedence;     // precedence is 0 until the level has been read.
    struct Xslt30Level *parent;
} Xslt30Level;

/** A top level element that was read, in the order of the stylesheet tree. */
typedef struct Xslt30Declaration
{
    XMQNode *node;
    const Xslt30Level *level;
    bool is_root;                         // The outermost element of a module.
    Xslt30Component *component;           // Of a static variable, else NULL.
    struct Xslt30Declaration *next;
} Xslt30Declaration;

/** The function of XSLT that an expression can call. */
typedef struct Xslt30SystemFunction Xslt30SystemFunction;

typedef struct Xslt30Compiler
{
    Xslt30Stylesheet *s;
    const Xslt30Settings *settings;
    Xslt30Error *error;
    jmp_buf jump;
    int last_precedence;
    Xslt30Declaration *first, *last;
    bool is_package;
    bool declared_modes;
    /** The static expressions are being evaluated: only the static variables and functions. */
    bool is_static;
    const Xslt30Static *static_st;        // Of the static expression.
    const XMQNode *where;                 // The element of the static expression.
    Xp3Host host;
    const char *pattern_error;            // A function that patterns must not call was found.
    bool in_pattern;
    const char *name_code;                // The error of an invalid name, NULL for XTSE0020.
    const Xslt30Instr *at;                // The position of an error without a node.
    Xslt30Local *scope;
    Xslt30Component *component;           // The declaration that is being compiled.
    Xp3Settings *plain;                   // Settings where xs, fn... are predeclared.
    Xp3HostFunction *system_functions;
    const Xp3Expr **types;                // The types of the system functions, when they are used.
} Xslt30Compiler;

void *xml_xslt30_alloc(Xslt30Compiler *c, size_t size);
const char *xml_xslt30_strndup(Xslt30Compiler *c, const char *s, size_t n);
const char *xml_xslt30_strdup(Xslt30Compiler *c, const char *s);
/** Stop with a static error at the node (may be NULL). */
void xml_xslt30_raise(Xslt30Compiler *c, const XMQNode *node, const char *code, const char *format, ...)
#ifdef __GNUC__
    __attribute__((noreturn, format(printf, 4, 5)))
#endif
    ;
void xml_xslt30_raise_error(Xslt30Compiler *c, const XMQNode *node, const Xp3Error *e)
#ifdef __GNUC__
    __attribute__((noreturn))
#endif
    ;
bool xml_xslt30_is_xsl(const XMQNode *node);
bool xml_xslt30_is_element(const XMQNode *node, const char *local);
/** The value of the attribute in the arena, NULL when there is none. */
const char *xml_xslt30_dom_attr(Xslt30Compiler *c, const XMQNode *node, const char *name, const char *uri);
/** The next token separated by whitespace in the arena, NULL at the end. */
const char *xml_xslt30_token(Xslt30Compiler *c, const char **p);
const char *xml_xslt30_trim(Xslt30Compiler *c, const char *s);
/** yes true 1 gives 1, no false 0 gives 0, others -1. */
int xml_xslt30_bool(const char *s);
/** Whether the n bytes are an NCName. */
bool xml_xslt30_is_ncname(const char *s, size_t n);
/** The name of a lexical QName or Q{uri}local, an unprefixed name has no namespace. */
Xslt30Name xml_xslt30_name(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *s);
/** Whether a stylesheet must not use the namespace for the names of its declarations. */
bool xml_xslt30_is_reserved(const char *uri);
bool xml_xslt30_same_name(Xslt30Name a, Xslt30Name b);
/** The namespace of the prefix, NULL when it is not declared. */
const char *xml_xslt30_prefix(const Xslt30Static *st, const char *prefix);
/** Compile an expression and keep it in the stylesheet. */
Xp3Expr *xml_xslt30_expr(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text, bool type);
/** Split and compile a value template. Returns the number of parts. */
size_t xml_xslt30_template(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text, const Xslt30Part **parts);
/** The static context of the element, made from the one of its parent. */
const Xslt30Static *xml_xslt30_static(Xslt30Compiler *c, XMQNode *node, const Xslt30Static *parent);
/** Read the stylesheet and the modules it includes and imports into the list of declarations. */
void xml_xslt30_read_modules(Xslt30Compiler *c, XmlDom *dom);
/** Whether the uri is a collation that is supported. */
bool xml_xslt30_is_collation(Xslt30Compiler *c, const char *uri);
/** Make the uri absolute with the base. */
const char *xml_xslt30_resolve(Xslt30Compiler *c, const XMQNode *node, const char *uri, const char *base);
/** Add a global variable, its id is made from its number. */
void xml_xslt30_add_global(Xslt30Compiler *c, Xslt30Component *g);
/** Set the callbacks that expressions use to find variables and functions. */
void xml_xslt30_set_names(Xslt30Compiler *c);

#ifndef XMQ_NO_XPATH31
#ifndef XMQ_NO_XSLT30
#define XML_XSLT30_MODULE
// Every part has its own name, which the script that builds dist/xmq.c looks for.
#define XML_XSLT30_ELEMENTS_MODULE
#define XML_XSLT30_MODULE_MODULE
#define XML_XSLT30_COMPILE_MODULE
#endif
#endif

#endif // XML_XSLT30_H
