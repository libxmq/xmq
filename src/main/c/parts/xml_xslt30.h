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
     xml_xslt30_tree.c       makes the nodes of the results: the rules for sequences that become
                             content, and for namespaces
     xml_xslt30_run.c        runs a stylesheet: template rules, variables, instructions, sorting
     xml_xslt30_output.c     serializes a result with xsl:output and xsl:character-map

   A compiled stylesheet is a list of declarations, each a tree of instructions (Xslt30Instr)
   with the attributes compiled: expressions, value templates, names and choices. It never
   changes. There is no streaming, streamable="yes" is accepted and ignored, and no schema
   awareness (the static errors XTSE1650 and XTSE1660).

   Not done yet: packages that use other packages (xsl:use-package), the rules for patterns
   that the grammar of XPath does not have, and many instructions, which are then the error "not
   implemented". */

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
/** The id of a function of XSLT that is looked up by fn:function-lookup in the target expression
    of xsl:evaluate, a call is the error XTDE3160. */
#define XSLT30_UNAVAILABLE_FUNCTION (XSLT30_FIRST_FUNCTION - 1)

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

/** The visibility of a component, in the order of the words of the attribute visibility. */
typedef enum Xslt30Visibility
{
    XSLT30_VIS_PUBLIC,
    XSLT30_VIS_PRIVATE,
    XSLT30_VIS_FINAL,
    XSLT30_VIS_ABSTRACT,
    XSLT30_VIS_HIDDEN,
} Xslt30Visibility;

/** A name of xsl:expose or xsl:accept, an element with several names gives several. */
typedef struct Xslt30Expose
{
    int kind;                      // An Xslt30ComponentKind, -1 for *.
    const char *uri, *local;       // * for any, uri is "" for no namespace.
    long arity;                    // Of name#arity, else -1.
    int rank;                      // 3 for a name, 2 for prefix:* or *:local, 1 for *.
    Xslt30Visibility visibility;
    const XMQNode *node;
    bool used;                     // It matches a component.
    struct Xslt30Expose *next;
} Xslt30Expose;

/** A package: the principal one, or one that another package uses. A package that is used twice
    is read twice, its components are bound differently in each use. */
typedef struct Xslt30Package
{
    const char *name;              // NULL for an unnamed package.
    const char *version;           // The package-version, 1 when it has none.
    struct Xslt30Package *user;    // The package with the xsl:use-package, NULL for the principal one.
    const XMQNode *use;            // The xsl:use-package element in the user.
    struct Xslt30Package *first_used, *next_used;  // The packages that it uses, in order.
    const void *level;             // The stylesheet level of the principal module.
    bool is_explicit;              // xsl:package, else xsl:stylesheet or a simplified stylesheet.
    bool declared_modes;
    Xslt30Name default_mode;
    Xp3NamedDecimalFormat *formats;
    size_t num_formats;
    Xslt30Expose *exposes;         // Of the package, in the order of the stylesheet.
    Xslt30Expose *accepts;         // Of the xsl:use-package in the user.
    Xp3Names names;                // The functions and variables that its expressions see.
    struct Xslt30Stylesheet *s;
    void *compiler;                // While it is compiled.
    struct Xslt30Package *next;    // All packages, a used package comes after its user.
} Xslt30Package;

/** What an element inherits: the static context of its expressions and its version. */
typedef struct Xslt30Static
{
    Xslt30Package *package;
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
    /** The components that the names of use-attribute-sets are bound to. */
    const struct Xslt30Component **targets;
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
    /** The mode of xsl:apply-templates, NULL for #current. */
    const struct Xslt30Mode *mode;
    bool is_conditional;   // It has a child xsl:on-empty or xsl:on-non-empty.
    /** An xsl:call-template that is the last thing its template does: the template that runs
        it calls the target in a loop, so a recursion does not use the stack. */
    bool is_tail;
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
    Xslt30Package *package;    // The package that declares it.
    Xslt30Visibility visibility;   // In that package.
    /** A component in xsl:override: the used package with the component that it overrides, and
        that component, which xsl:original refers to. */
    const Xslt30Package *overrides;
    const struct Xslt30Component *original;
    size_t global;             // The index in globals of a variable.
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
    const Xslt30Package *package;
    struct Xslt30Merged *next;
} Xslt30Merged;

/** A template rule. A template without a priority is a rule for every alternative of its pattern. */
typedef struct Xslt30Rule
{
    Xslt30Component *component;
    const Xp3Expr *pattern;
    size_t alternative, num_alternatives;  // The first alternative and how many.
    double priority;
} Xslt30Rule;

/** The numbers of the rules of a mode, in order, that can match a node with the local name. */
typedef struct Xslt30RuleName
{
    const char *name;
    const size_t *rules;
    size_t num;
} Xslt30RuleName;

/** The rules of a mode by the local name that their nodes must have, so that a node is only
    tested against the rules that can match it. */
typedef struct Xslt30RuleIndex
{
    Xslt30RuleName *names;     // An open hash table, size is a power of two.
    size_t size;
    const size_t *other;       // The rules that do not need a name.
    size_t num_other;
} Xslt30RuleIndex;

/** The rules of a mode, the one to prefer first. */
typedef struct Xslt30Mode
{
    Xslt30Name name;           // local is #unnamed, or #all for the modes that are only referred to.
    const Xslt30Merged *decl;  // NULL when it is not declared.
    const Xslt30Package *package;
    Xslt30Visibility visibility;
    /** The mode of a used package that it adds template rules to: its rules come after these. */
    const struct Xslt30Mode *base;
    const Xslt30Package *overrides;
    Xslt30Rule *rules;
    size_t num_rules;
    Xslt30RuleIndex index;
    struct Xslt30Mode *next;
} Xslt30Mode;

typedef struct Xslt30Alias
{
    const char *from, *to;     // Namespace names, "" for none.
    const char *prefix;        // The result prefix, "" for the default namespace.
    int precedence;
    const Xslt30Package *package;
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
    Xslt30Mode *modes;
    Xp3NamedDecimalFormat *formats;
    size_t num_formats;
    Xp3HostFunction *system_functions;
    Xslt30Alias *aliases;
    Xslt30Name default_mode;   // Of the principal module.
    bool is_package;           // Without visibility a component is private.
    Xslt30Package *top;        // The principal package.
} Xslt30Stylesheet;

typedef struct Xslt30Error
{
    char code[16];             // Eg XTSE0010, "" when not_implemented.
    char message[512];
    bool not_implemented;
    char uri[512];             // The module, "" when it is not known,
    int line;                  // and the line, 0 when it is not known.
    /** For xsl:catch, NULL for the caller of xml_xslt30_run. See Xp3Error. */
    const Xp3ErrorInfo *info;
    bool is_global;            // Of the evaluation of a global variable, xsl:try does not catch it.
} Xslt30Error;

/** The value of a static parameter, an expression without a context item. */
typedef struct Xslt30StaticParam
{
    const char *uri, *local;   // uri is NULL for no namespace.
    const char *select;
    /** The value, in place of select when it is not NULL (fn:transform). It must live as long as
        the stylesheet. */
    const Xp3Value *value;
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
    /** The packages that xsl:use-package can use, the caller owns them. */
    XmlDom *const *packages;
    size_t num_packages;
    /** The files that can be read, NULL for all (permissions.h). */
    XMQPermissions *permissions;
    size_t transform_depth;            // The number of calls of fn:transform around the compile.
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
    const Xslt30Package *overrides;       // Of a declaration in xsl:override.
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
    Xslt30Package *package;               // The package that is being read.
    /** The static expressions are being evaluated: only the static variables and functions. */
    bool is_static;
    const Xslt30Static *static_st;        // Of the static expression.
    const XMQNode *where;                 // The element of the static expression.
    Xp3Host host;
    const char *pattern_error;            // A function that patterns must not call was found.
    bool in_pattern;
    const char *original_code;            // The expression refers to an xsl:original that is not there, or NULL,
    const char *original_message;         // it is raised when the expression has been compiled.
    const char *name_code;                // The error of an invalid name, NULL for XTSE0020.
    const Xslt30Instr *at;                // The position of an error without a node.
    Xslt30Local *scope;
    Xslt30Component *component;           // The declaration that is being compiled.
    Xp3Settings *plain;                   // Settings where xs, fn... are predeclared.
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
/** A lexical QName or Q{uri}local given as a string to a function. Returns false and fills in the
    error with the code when it is not a name or the prefix is not declared. */
bool xml_xslt30_runtime_name(Xslt30Compiler *c, const char *s, const char *default_uri, const char *code,
                             Xslt30Name *name, Xp3Error *error);
/** Whether a stylesheet must not use the namespace for the names of its declarations. */
bool xml_xslt30_is_reserved(const char *uri);
bool xml_xslt30_same_name(Xslt30Name a, Xslt30Name b);
/** The namespace of the prefix, NULL when it is not declared. */
const char *xml_xslt30_prefix(const Xslt30Static *st, const char *prefix);
/** Compile an expression and keep it in the stylesheet. */
Xp3Expr *xml_xslt30_expr(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text, bool type);
Xp3Expr *xml_xslt30_pattern(Xslt30Compiler *c, const XMQNode *node, const Xslt30Static *st, const char *text);
/** The code point at s, which is moved after it. The text is valid UTF-8. */
uint32_t xml_xslt30_next_char(const char **s);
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

// Packages ///////////////////////////////////////////////////////////////////////////////

/** Whether the text is a version of a package. */
bool xml_xslt30_is_version(const char *s);
/** The package in the settings that xsl:use-package uses: the highest version that matches.
    Raises XTSE3000 when there is none. */
XmlDom *xml_xslt30_find_package(Xslt30Compiler *c, const XMQNode *use, const char **name, const char **version);
/** Whether an xsl:expose of the package matches the component. */
bool xml_xslt30_is_exposed(const Xslt30Package *p, Xslt30ComponentKind kind, Xslt30Name name, size_t arity);
/** The names of the xsl:accept in the xsl:use-package. */
Xslt30Expose *xml_xslt30_read_accepts(Xslt30Compiler *c, const XMQNode *use);
/** Read xsl:expose and xsl:accept and set the visibility of the components, and the components
    that the components of xsl:override override. */
void xml_xslt30_visibilities(Xslt30Compiler *c);
/** The checks of xsl:expose, xsl:accept and xsl:override after the modes are made. */
void xml_xslt30_check_packages(Xslt30Compiler *c);
/** The component that the package sees, own or accepted, and its visibility there. */
const Xslt30Component *xml_xslt30_seen(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30ComponentKind kind, Xslt30Name name, size_t arity, Xslt30Visibility *vis);
const Xslt30Mode *xml_xslt30_seen_mode(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30Name name, Xslt30Visibility *vis);
/** The component that a reference in the package from is bound to, NULL when there is none. */
const Xslt30Component *xml_xslt30_bind(const Xslt30Stylesheet *s, const Xslt30Package *from, Xslt30ComponentKind kind, Xslt30Name name, size_t arity);
/** The mode that a reference in the package from is bound to. A mode that is not declared is
    the mode #all of the package. */
const Xslt30Mode *xml_xslt30_bind_mode(const Xslt30Stylesheet *s, const Xslt30Package *from, Xslt30Name name);
/** Whether the package declares the mode or accepts it from a used package. */
bool xml_xslt30_is_declared_mode(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30Name name);
/** The mode of the used package that a template rule in xsl:override adds rules to, and the
    visibility that the package of the template gives it. */
/** The numbers of the rules of the mode that can match a node with the local name, in order. */
const size_t *xml_xslt30_named_rules(const Xslt30Mode *m, const char *name, size_t *num);
const Xslt30Mode *xml_xslt30_overridden_mode(Xslt30Compiler *c, const Xslt30Component *k, Xslt30Name name, Xslt30Visibility *vis);
/** The visibility of a mode of its package. */
Xslt30Visibility xml_xslt30_mode_visibility(Xslt30Compiler *c, const Xslt30Mode *m);
/** The component that xsl:original refers to in the component that is being compiled, or NULL and the error. */
const Xslt30Component *xml_xslt30_original(const Xslt30Compiler *c, Xslt30ComponentKind kind, const char **code, const char **message);
/** Set the callbacks that expressions use to find variables and functions. */
void xml_xslt30_set_names(Xslt30Compiler *c);
/** Replace the callbacks with one for fn:function-lookup when the stylesheet runs. */
void xml_xslt30_finish_names(Xslt30Compiler *c);
/** The function of XSLT with the id (below XSLT30_FIRST_FUNCTION), and its name. */
const char *xml_xslt30_function_name(size_t id);
/** Call one that only depends on the static context, c->static_st. found is false for another. */
const Xp3Value *xml_xslt30_static_call(Xslt30Compiler *c, size_t id, const Xp3Value *const *args, size_t num_args, bool *found, Xp3Error *error);

// Running a stylesheet ///////////////////////////////////////////////////////////////////

/** A value that the caller gives, an expression without a context item. */
typedef struct Xslt30Param
{
    const char *uri, *local;   // uri is NULL for no namespace.
    const char *select;
    /** The value, in place of select when it is not NULL (fn:transform). */
    const Xp3Value *value;
    /** A document as the value, in place of select and value when it is not NULL. It is not changed,
        the stylesheet sees a copy when it strips whitespace. Only for the parameters of the stylesheet. */
    XMQNode *document;
    bool tunnel;
} Xslt30Param;

/** How to run the stylesheet. Zero it with memset before filling in the parts that are used.
    Without a template, a mode or a function it starts with the document in the default mode, or
    when there is none with the template xsl:initial-template. */
typedef struct Xslt30Start
{
    /** The source document (or another node), NULL for none. It is not changed. */
    XMQNode *source;
    const char *select;                // The global context item in the source, NULL for the source.
    const char *match_select;          // The items for the initial mode, NULL for the source.
    const char *mode_uri, *mode;       // The mode can also be #default and #unnamed.
    const char *template_uri, *template_name;
    const char *function_uri, *function;
    const char *const *args;           // Expressions, the arguments of the function.
    size_t num_args;
    const Xslt30Param *params;         // Of the stylesheet,
    size_t num_params;
    const Xslt30Param *template_params;   // and of the initial template or the initial mode.
    size_t num_template_params;
    /** The result is the sequence as it is, not a document. */
    bool raw;
    const char *base_output_uri;
    /** The namespaces of the expressions above, and the documents that fn:doc can read. */
    Xp3Settings xpath;
    /** The content of an xsl:message as xml. */
    void (*on_message)(void *user_data, const char *xml, bool terminate);
    void (*on_warning)(void *user_data, const char *text);
    void *user_data;
    bool assertions;                   // xsl:assert is evaluated.
    /** Reads the documents of fn:doc, document() and fn:collection in place of the files, NULL
        when it cannot. The run takes over the document. NULL reads the files. */
    XmlDom *(*loader)(void *user_data, const char *uri);
    void *loader_user_data;
    /** Values in place of the expressions above, for fn:transform: the global context item, the
        items for the initial mode (used when has_match_value is set, also when empty) and the
        arguments of the initial function. They must live as long as the run. */
    const Xp3Value *global_value;
    const Xp3Value *match_value;
    bool has_match_value;
    const Xp3Value *const *arg_values;
    /** How fn:transform compiles a stylesheet: the modules, the packages and the collations. NULL
        for the defaults (files, no packages). */
    const struct Xslt30Settings *compile;
    /** The number of calls of fn:transform around the run, and the context of the innermost one. */
    size_t transform_depth;
    const Xp3Ctx *caller;
} Xslt30Start;

/** The data of Xp3Settings.transform: how fn:transform compiles a stylesheet (NULL for the
    defaults) and starts it (NULL for no messages and files for the documents). */
typedef struct Xslt30Transformer
{
    const Xslt30Settings *settings;
    const Xslt30Start *start;
} Xslt30Transformer;

/** fn:transform, the function of Xp3Settings.transform with an Xslt30Transformer as data. The
    stylesheet and its run are freed with the context c. */
const Xp3Value *xml_xslt30_fn_transform(void *data, Xp3Ctx *c, const Xp3Value *options, const char *base_uri, Xp3Error *error);
/** The package with the name and the highest version in the range among the packages, NULL when
    there is none. bad_range is set when the range is not a range of versions. */
XmlDom *xml_xslt30_package_by_name(XmlDom *const *packages, size_t num, const char *name, const char *range, bool *bad_range);
/** Read the module of a file: URI as xml or xmq, NULL and a message when it cannot. */
XmlDom *xml_xslt30_load_file(const char *uri, XMQPermissions *permissions, XmqReadKind kind, char *message, size_t size);

typedef struct Xslt30Run Xslt30Run;
struct Xslt30Call;

/** Run the stylesheet, which can be used by several runs at the same time. Returns NULL and fills
    in the error. The result lives until the run is freed, the stylesheet must live as long. */
Xslt30Run *xml_xslt30_run(const Xslt30Stylesheet *s, const Xslt30Start *start, Xslt30Error *error);
void xml_xslt30_run_free(Xslt30Run *r);
/** The principal result, one document node unless the result is raw or the output has
    build-tree="no". */
const Xp3Value *xml_xslt30_result(const Xslt30Run *r);
Xp3Ctx *xml_xslt30_ctx(const Xslt30Run *r);

/** A result: the principal one, or one of xsl:result-document. */
typedef struct Xslt30Result
{
    const char *uri;           // Absolute when the base output URI is, NULL for that one when it is absent.
    const Xp3Value *value;
    const Xslt30Merged *output;    // Its serialization parameters, NULL when there are none.
    const Xslt30Instr *at;     // The xsl:result-document, NULL for the result of the initial template.
    const struct Xslt30Result *next;
} Xslt30Result;

/** The results, the principal one is first and the others are in the order they were started. An
    xsl:result-document without href gives the principal result, when there is no other. */
const Xslt30Result *xml_xslt30_results(const Xslt30Run *r);
/** The output method: xml, html, xhtml, text, json or adaptive. Without a method in the stylesheet
    it depends on the result. */
const char *xml_xslt30_method(const Xslt30Result *result);
/** The encoding that the result is to be written with. */
const char *xml_xslt30_encoding(const Xslt30Result *result);
/** The serialization parameters as the text of a map for fn:serialize, to be freed by the caller, or
    NULL and the error. */
char *xml_xslt30_options(const Xslt30Run *r, const Xslt30Result *result, Xslt30Error *error);
/** The result as text (UTF-8), to be freed by the caller, or NULL and the error. */
char *xml_xslt30_serialize(Xslt30Run *r, const Xslt30Result *result, Xslt30Error *error);
/** The same for a copy of the result, with the text from xml_xslt30_options. */
char *xml_xslt30_serialize_document(const char *options, XMQNode *document, Xslt30Error *error);
/** The serialized text in the encoding, to be freed by the caller. UTF-16 and UTF-32 without a byte
    order in the name begin with a byte order mark and are little endian. */
char *xml_xslt30_encode(const char *text, const char *encoding, size_t *len);

// Shared by the parts that run a stylesheet //////////////////////////////////////////////

/** A parameter given to a template. */
typedef struct Xslt30Arg
{
    Xslt30Name name;
    const Xp3Value *value;
    bool tunnel;
    struct Xslt30Arg *next;
} Xslt30Arg;

/** Where the results of instructions go: into the content of a node, or at the end of a sequence. */
typedef struct Xslt30Out
{
    XMQNode *parent;           // An element or a document node, NULL for a sequence.
    Xp3Value *seq;
    bool after_atomic;         // The last item was an atomic value, the next one gets a space before it.
    bool no_inherit;           // The children do not inherit the namespaces of the parent.
    bool is_final;             // A part of the final result, where output escaping can be disabled.
} Xslt30Out;

/** The dynamic context. It is copied to save and restore it. */
typedef struct Xslt30State
{
    Xp3ContextItem focus;      // value is NULL when there is no context item.
    const Xp3Value **slots;    // The values of the local variables.
    const Xslt30Mode *mode;    // The current mode,
    const Xslt30Rule *rule;    // and the current template rule, NULL for none.
    const Xslt30Arg *tunnel;
    size_t depth;              // The nesting of templates, functions and variables.
    bool no_output_uri;        // The current output URI is absent.
    bool is_temporary;         // In a variable, a parameter or a sort key. See XSLT30_IS_TEMPORARY.
    const char *output_uri;    // Of the xsl:result-document around, NULL for the base output URI.
    const Xp3Value *group, *group_key;   // Of xsl:for-each-group, NULL when they are absent.
    const Xp3Value *captured;  // The strings of regex-group(0), regex-group(1)...
    const struct Xslt30MergeGroup *merge;   // Of xsl:merge-action, NULL when it is absent.
    struct Xslt30Iteration *iteration;      // Of the xsl:iterate around.
    bool copy_accumulators;    // The copies being made are added to Xslt30Run.copied.
} Xslt30State;

/** The temporary output state, where xsl:result-document is an error. */
#define XSLT30_IS_TEMPORARY(d) ((d).is_temporary || (d).no_output_uri)

/** A table from pointers to pointers, for what is known about the nodes. Its order is never used. */
typedef struct Xslt30Table
{
    const void **keys;
    const void **values;
    size_t n, size;
} Xslt30Table;

struct Xslt30Run
{
    const Xslt30Stylesheet *s;
    const Xslt30Start *start;
    /** For the functions shared with the compiler: the memory, the errors and the position. */
    Xslt30Compiler c;
    Xslt30Stylesheet own;      // The memory of c.
    Xslt30Error error;
    Xp3Error xp_error;         // Of the last expression, here and not in every frame of the stack.
    Xslt30Error inner;         // The error of a callback with its position, until it is raised again.
    Xp3Ctx *ctx;
    Xp3Settings settings;
    Xp3Host host;
    Xslt30State d;
    Xp3ContextItem current;    // The context item of the whole expression, for current().
    Xp3ContextItem global;     // The global context item.
    const Xp3Value **globals;
    bool *evaluating;          // The global variables that are being evaluated.
    XMQNode *tail;             // The last text node that text was added to,
    size_t tail_len, tail_cap; // the length of its text and the size of the memory.
    const char *last_base;     // The last base URI given to a copy.
    /** The calls of the functions that are remembered, by their hash. */
    struct Xslt30Call **calls;
    size_t num_calls, num_buckets;
    struct Xslt30KeyIndex *indexes;   // The nodes of fn:key by their key values, for every document.
    struct Xslt30Count *counts;       // The numbers of the nodes that xsl:number has numbered,
    size_t num_counts, size_counts;   // a hash table.
    const char *name_text;            // The last name given to fn:key or an accumulator function,
    const Xslt30Static *name_st;      // where it was,
    Xslt30Name name;                  // and what it means.
    Xslt30Table trees;                // The accumulators of a tree, by its root.
    Xslt30Table copied;               // A copied node with the node whose accumulators it has.
    Xslt30Table applicable;           // A document with its attribute use-accumulators.
    bool has_accumulators;
    struct Xslt30Reading *readings;   // The documents of xsl:source-document and xsl:merge-source.
    const Xp3Expr *string_type;       // xs:string? and
    const Xp3Expr *strings_type;      // xs:string*, when they have been used.
    Xslt30Result *results;            // While it runs those of xsl:result-document, the last one first.
    struct Xslt30Evaluated *evaluated; // The target expressions of xsl:evaluate that are compiled.
    // The tail call that the running template is to make next (Xslt30Instr.is_tail), with its
    // arguments and the dynamic context to call it in.
    const struct Xslt30Component *tail_target;
    const struct Xslt30Arg *tail_args;
    const Xslt30Instr *tail_at;
    Xslt30State tail_state;
    Xslt30Transformer transformer;     // The data of fn:transform.
};

/** A result that is being made. */
typedef struct Xslt30Building
{
    Xslt30Out out;             // Where to add its content.
    Xslt30Out all;
    bool build_tree;
    const char *separator;     // The item separator, NULL when it is absent.
} Xslt30Building;

/** Make a result: add its content to b->out between open and close, which gives its value. */
void xml_xslt30_open_result(Xslt30Run *r, const Xslt30Merged *output, bool raw, Xslt30Building *b);
const Xp3Value *xml_xslt30_close_result(Xslt30Run *r, Xslt30Building *b);
/** The parameters of the unnamed xsl:output, with those of its parameter-document. */
const Xslt30Merged *xml_xslt30_principal_output(Xslt30Run *r);
void xml_xslt30_result_document(Xslt30Run *r, const Xslt30Instr *i);
/** Put the principal result first and the others in their order, when the transform is done. */
void xml_xslt30_finish_results(Xslt30Run *r, const Xslt30Merged *output, const Xp3Value *v);

/** The state when an error is caught. */
typedef struct Xslt30Saved
{
    jmp_buf jump;
    Xslt30State d;
    Xp3ContextItem current;
    const Xslt30Instr *at;
    size_t level;
} Xslt30Saved;

/** Save the state before setjmp(r->c.jump), and go back to it after an error and without one. */
void xml_xslt30_save(Xslt30Run *r, Xslt30Saved *s);
void xml_xslt30_restore(Xslt30Run *r, const Xslt30Saved *s);

/** Memory that lives as long as the current scope of the evaluator. */
void *xml_xslt30_temp(Xslt30Run *r, size_t size);
/** Raise an error at the current instruction. */
#define XSLT30_FAIL(r, ...) xml_xslt30_raise(&(r)->c, NULL, __VA_ARGS__)

/** Raise the error of the evaluator. An error from a callback keeps its position. */
void xml_xslt30_rethrow(Xslt30Run *r, const Xp3Error *e);
/** Evaluate the expression in the current focus. */
const Xp3Value *xml_xslt30_eval(Xslt30Run *r, const Xp3Expr *e);
/** The values made from here on live until xml_xslt30_leave, which gives v to the scope around. */
void xml_xslt30_enter(Xslt30Run *r);
const Xp3Value *xml_xslt30_leave(Xslt30Run *r, const Xp3Value *v);
Xp3Value *xml_xslt30_new_value(Xslt30Run *r);
/** The string of an attribute that can be a value template, absent when there is no attribute. */
const char *xml_xslt30_avt(Xslt30Run *r, const Xslt30Instr *i, const char *name, const char *absent);
/** The same without spaces around it. */
const char *xml_xslt30_avt_word(Xslt30Run *r, const Xslt30Instr *i, const char *name, const char *absent);
bool xml_xslt30_avt_bool(Xslt30Run *r, const Xslt30Instr *i, const char *name, bool absent);
/** Start with the variables of another declaration. */
void xml_xslt30_new_frame(Xslt30Run *r, const Xslt30Component *k);
/** Convert the value to the type of the attribute as, which can be NULL. A value that does not
    match is the error code. */
const Xp3Value *xml_xslt30_convert(Xslt30Run *r, const Xp3Value *v, const Xslt30Attr *as, const char *what, const char *code);
/** Evaluate the xsl:with-param children. Tunnel parameters are put in front of those in tunnel. */
const Xslt30Arg *xml_xslt30_args(Xslt30Run *r, const Xslt30Instr *i, const Xslt30Arg **tunnel);
/** Give the parameters their values from the arguments, or their defaults. */
void xml_xslt30_bind_params(Xslt30Run *r, const Xslt30Instr *decl, const Xslt30Arg *args);
/** The name in the string argument of a function, else the error code. */
Xslt30Name xml_xslt30_called_name(Xslt30Run *r, const Xp3Value *v, const char *code);
/** There is no current group, grouping key, captured string and merge group. */
void xml_xslt30_no_group(Xslt30Run *r);
void xml_xslt30_instruction(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
/** Run the instructions, beginning with first. */
void xml_xslt30_sequence(Xslt30Run *r, const Xslt30Instr *first, Xslt30Out *o);
/** The value of the attribute select, or the sequence of the content. */
const Xp3Value *xml_xslt30_select_or_content(Xslt30Run *r, const Xslt30Instr *i);
/** The sequence that the content of the instruction gives. */
const Xp3Value *xml_xslt30_content(Xslt30Run *r, const Xslt30Instr *i);
/** Whether the context item matches one of n alternatives of the pattern of the element at. */
bool xml_xslt30_matches(Xslt30Run *r, const Xp3Expr *pattern, size_t first, size_t n, const Xslt30Instr *at);
/** The attribute lang, "" when there is none. */
const char *xml_xslt30_language(Xslt30Run *r, const Xslt30Instr *i);
/** The collation of the attribute collation, or the default one, NULL for the codepoint collation.
    One that is not supported is the error code. */
const char *xml_xslt30_collation(Xslt30Run *r, const Xslt30Instr *i, const char *code);
/** The value converted to xs:string*, or to xs:string? when many is false. */
const Xp3Value *xml_xslt30_strings(Xslt30Run *r, const Xp3Value *v, bool many, const char *what);
/** How the xsl:sort or xsl:merge-key orders its keys. */
void xml_xslt30_sort_key(Xslt30Run *r, const Xslt30Instr *i, Xp3SortKey *key);
/** The value of the xsl:sort or xsl:merge-key for the context item, which is item x of v. */
const Xp3Value *xml_xslt30_sort_value(Xslt30Run *r, const Xslt30Instr *i, const Xp3Value *v, size_t x);
/** The atomized value, with strings instead of the untyped values. */
const Xp3Value *xml_xslt30_key_value(Xslt30Run *r, const Xp3Value *from);
/** The order that the xsl:sort children give the items of the value, NULL when there are none. Item
    i can be the first one of groups[i], else groups is NULL. */
const size_t *xml_xslt30_sort_order(Xslt30Run *r, const Xslt30Instr *i, const Xp3Value *v, const Xp3Value *const *groups,
                                    const Xp3Value *const *group_keys);

void xml_xslt30_for_each_group(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
void xml_xslt30_analyze_string(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
/** The nodes of fn:key below top, or in the whole document of the node when has_top is false. */
const Xp3Value *xml_xslt30_key(Xslt30Run *r, const Xp3Value *name, const Xp3Value *value, const XMQNode *node, bool has_top);
void xml_xslt30_number(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);

void xml_xslt30_iterate(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
void xml_xslt30_break(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
void xml_xslt30_next_iteration(Xslt30Run *r, const Xslt30Instr *i);
void xml_xslt30_try(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
void xml_xslt30_evaluate(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
/** The run frees the expression at its end, false (and the expression is freed) when there is no memory. */
bool xml_xslt30_own_expr(Xslt30Run *r, Xp3Expr *e);
/** The functions that the target expression of xsl:evaluate can call: the stylesheet functions of
    the package that are public or final, not those of XSLT. */
const Xp3HostFunction *xml_xslt30_evaluate_function(const Xslt30Package *package, const char *uri, const char *local, size_t arity, bool compiling);
void xml_xslt30_where_populated(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
/** The content of an element with xsl:on-empty or xsl:on-non-empty. */
void xml_xslt30_conditional(Xslt30Run *r, const Xslt30Instr *first, Xslt30Out *o);
void xml_xslt30_map(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
void xml_xslt30_map_entry(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
void xml_xslt30_source_document(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
/** A copy of the document, with the same URI. */
XMQNode *xml_xslt30_copy_document(Xslt30Run *r, const XMQNode *document);
/** The document of the uri, with the accumulators of the attribute use-accumulators of i. */
XMQNode *xml_xslt30_read_source(Xslt30Run *r, const Xslt30Instr *i, const char *uri);

void xml_xslt30_merge(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o);
/** The items of the current merge group, name is NULL for those of all sources. */
const Xp3Value *xml_xslt30_merge_group(Xslt30Run *r, const Xp3Value *name);
const Xp3Value *xml_xslt30_merge_key(Xslt30Run *r);

const void *xml_xslt30_table_find(const Xslt30Table *t, const void *key);
void xml_xslt30_table_set(Xslt30Run *r, Xslt30Table *t, const void *key, const void *value);
/** The attribute use-accumulators when there is none. */
extern const Xslt30Attr xml_xslt30_no_accumulators;
/** accumulator-before() or accumulator-after() of the context item. */
const Xp3Value *xml_xslt30_accumulator(Xslt30Run *r, const Xp3Value *name, bool after, const Xp3ContextItem *context);

/** Content of the parent, or for NULL the end of the sequence. */
Xslt30Out xml_xslt30_out(XMQNode *parent, Xp3Value *seq);
/** Add an item of a sequence. */
void xml_xslt30_add_item(Xslt30Run *r, Xslt30Out *o, const Xp3Value *v, size_t i);
void xml_xslt30_add_value(Xslt30Run *r, Xslt30Out *o, const Xp3Value *v);
void xml_xslt30_add_text(Xslt30Run *r, Xslt30Out *o, const char *text);
/** Text of disable-output-escaping="yes", in the final result it is written as it is. */
void xml_xslt30_add_raw_text(Xslt30Run *r, Xslt30Out *o, const char *text);
void xml_xslt30_add_comment(Xslt30Run *r, Xslt30Out *o, const char *text);
void xml_xslt30_add_pi(Xslt30Run *r, Xslt30Out *o, const char *target, const char *text);
/** Add an element, its content is made by adding to the new output. */
Xslt30Out xml_xslt30_add_element(Xslt30Run *r, Xslt30Out *o, const char *prefix, Xslt30Name name);
Xslt30Out xml_xslt30_add_document(Xslt30Run *r, Xslt30Out *o);
/** The document of a result that is a tree made by the run, which the caller now owns, as if
    it were copied: a text that is not escaped is named textnoenc. NULL when the result is not
    such a tree, then it must be copied. */
XmlDom *xml_xslt30_take_result(Xslt30Run *r, const Xslt30Result *result);
void xml_xslt30_add_attribute(Xslt30Run *r, Xslt30Out *o, const char *prefix, Xslt30Name name, const char *value);
/** Add a namespace node, prefix is "" for the default namespace. */
void xml_xslt30_add_namespace(Xslt30Run *r, Xslt30Out *o, const char *prefix, const char *uri);
/** Declare a namespace that a literal or copied element has, when it is not in scope. */
void xml_xslt30_declare(XMQNode *element, const char *prefix, const char *uri);
/** Declare the namespaces in scope for the element from on the element to. */
void xml_xslt30_copy_namespaces(XMQNode *to, const XMQNode *from);
/** The new node has the base URI of the source, when it has no parent. */
void xml_xslt30_copy_base(Xslt30Run *r, XMQNode *to, const XMQNode *from);
/** The copy in a copy of the node and its ancestors, without the siblings of any of them. */
XMQNode *xml_xslt30_snapshot(Xslt30Run *r, const XMQNode *node);
/** Add a deep copy of the node. */
void xml_xslt30_add_copy(Xslt30Run *r, Xslt30Out *o, const XMQNode *node, bool copy_namespaces);
/** The string of a sequence as the content of a text node or an attribute, in temporary memory. */
const char *xml_xslt30_join(Xslt30Run *r, const Xp3Value *v, const char *separator);

#if !defined(XMQ_NO_XPATH31) && !defined(XMQ_NO_LIBXSLT)
#ifndef XMQ_NO_XSLT30
#define XML_XSLT30_MODULE
// Every part has its own name, which the script that builds dist/xmq.c looks for.
#define XML_XSLT30_ELEMENTS_MODULE
#define XML_XSLT30_MODULE_MODULE
#define XML_XSLT30_COMPILE_MODULE
#define XML_XSLT30_TREE_MODULE
#define XML_XSLT30_RUN_MODULE
#define XML_XSLT30_OUTPUT_MODULE
#define XML_XSLT30_GROUP_MODULE
#define XML_XSLT30_NUMBER_MODULE
#define XML_XSLT30_CONTROL_MODULE
#define XML_XSLT30_MERGE_MODULE
#define XML_XSLT30_ACCUMULATOR_MODULE
#define XML_XSLT30_PACKAGE_MODULE
#define XML_XSLT30_TRANSFORM_MODULE
#endif
#endif

#endif // XML_XSLT30_H
