/*
   YAEP (Yet Another Earley Parser)

   Copyright (c) 1997-2018 Vladimir Makarov <vmakarov@gcc.gnu.org>
   Copyright (c) 2024-2025 Fredrik Öhrström <oehrstroem@gmail.com>

   Permission is hereby granted, free of charge, to any person obtaining a
   copy of this software and associated documentation files (the
   "Software"), to deal in the Software without restriction, including
   without limitation the rights to use, copy, modify, merge, publish,
   distribute, sublicense, and/or sell copies of the Software, and to
   permit persons to whom the Software is furnished to do so, subject to
   the following conditions:

   The above copyright notice and this permission notice shall be included
   in all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
   OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
   IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
   CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
   SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

/* This is interface file of general (working on any context free grammar)
   syntax parser with minimal error recovery and syntax directed translation.
   The algorithm is originated from Earley's algorithm. The algorithm
   is sufficiently fast to be used in serious language processors. */

#ifndef YAEP_H
#define YAEP_H

#include<assert.h>
#include<limits.h>
#include<stdbool.h>
#include<stdlib.h>

#ifndef BUILDING_DIST_XMQ
#include "always.h"
#include "membuffer.h"
#include "xmq.h"
#endif

struct YaepGrammar;
typedef struct YaepGrammar YaepGrammar;

struct YaepParseRun;
typedef struct YaepParseRun YaepParseRun;

struct YaepAltNode;
typedef struct YaepAltNode YaepAltNode;

struct YaepErrorNode;
typedef struct YaepErrorNode YaepErrorNode;

struct YaepAbstractNode;
typedef struct YaepAbstractNode YaepAbstractNode;

struct YaepNilNode;
typedef struct YaepNilNode YaepNilNode;

struct YaepTerminalNode;
typedef struct YaepTerminalNode YaepTerminalNode;

struct YaepTreeNode;
typedef struct YaepTreeNode YaepTreeNode;

/* The following value is reserved to be designation of empty node for
   translation.  It should be positive number which is not intersected
   with symbol numbers. */
#define YAEP_NIL_TRANSLATION_NUMBER       INT_MAX

#define YAEP_NO_MEMORY                     1
#define YAEP_UNDEFINED_OR_BAD_GRAMMAR      2
#define YAEP_DESCRIPTION_SYNTAX_ERROR_CODE 3
#define YAEP_FIXED_NAME_USAGE              4
#define YAEP_REPEATED_TERM_DECL            5
#define YAEP_NEGATIVE_TERM_CODE            6
#define YAEP_REPEATED_TERM_CODE            7
#define YAEP_NO_RULES                      8
#define YAEP_TERM_IN_RULE_LHS              9
#define YAEP_INCORRECT_TRANSLATION         10
#define YAEP_NEGATIVE_COST                 11
#define YAEP_INCORRECT_SYMBOL_NUMBER       12
#define YAEP_REPEATED_SYMBOL_NUMBER        13
#define YAEP_UNACCESSIBLE_NONTERM          14
#define YAEP_NONTERM_DERIVATION            15
#define YAEP_LOOP_NONTERM                  16
#define YAEP_INVALID_TOKEN_CODE            17
#define YAEP_INVALID_EARLEY_SETTING        18

/* What the parser did, reported to YaepParseRun.trace_event when it is set. */
typedef enum
{
    YAEP_TRACE_RULE,  // A rule of the grammar: lhs → rhs.
    YAEP_TRACE_TOKEN, // The parser reads the token at pos.
    YAEP_TRACE_ITEM,  // An Earley item: the dotted rule id over from-to, lhs → matched · expected.
    YAEP_TRACE_TREE,  // A node added to the parse tree: the dotted rule id over from-to, lhs → rhs,
                      // the build step that added it and the step that added its parent.
    YAEP_TRACE_COST,  // The cost of the node added at step, with its children, when choosing by cost.
    YAEP_TRACE_CHOSEN,// The node added at step is in the final tree, below the node added at parent.
} YaepTraceKind;

typedef struct
{
    YaepTraceKind kind;
    int pos;              // TOKEN: the token position.
    int id;               // ITEM, TREE: the dotted rule id.
    int from, to;         // ITEM, TREE: the matched input range.
    const char *state;    // ITEM: predicted, partial, complete or blocked (by a not).
    const char *lhs;      // RULE, ITEM, TREE: the rule name.
    const char *matched;  // RULE, TREE: the rhs. ITEM: the symbols before the dot.
    const char *expected; // ITEM: the symbols after the dot.
    const char *token;    // TOKEN: the token, eg '1' or ω for the end of input.
    int step;             // TREE: the nodes are numbered 1, 2, ... in the order they are added.
    int parent;           // TREE: the step of the parent node, 0 for the root. CHOSEN: the step of the
                          // parent in the final tree, a node can be built for one parent and used by another.
    int cost;             // COST: the cost of the node and its children.
} YaepTraceEvent;

struct YaepParseRun
{
    void *user_data; // Points to user supplied data, useful inside the callbacked read_token and syntax_error.
    const char *buffer_start; // Points to first token.
    const char *buffer_stop; // Points to address after last token.
    const char *buffer_i; // Points to the next token to read.
    // If read_token is NULL then use the built in read_token that uses buffer start,stop and i.
    int (*read_token)(YaepParseRun *pr, void **attr);
    // If syntax_error is NULL then use the built in stderr error message printer.
    void (*syntax_error)(YaepParseRun *pr,
                         int err_tok_num,
                         void *err_tok_attr,
                         int start_ignored_tok_num,
                         void *start_ignored_tok_attr,
                         int start_recovered_tok_num,
                         void *start_recovered_tok_attr);
    // If parse_alloc is NULL then use the built in allocator (malloc).
    void *(*parse_alloc)(int nmemb);
    // If parse_free is NULL then use the built in free (free).
    void (*parse_free)(void *mem);
    // The resulting DOM tree is stored here.
    YaepTreeNode *root;
    // A parse failure is stored here.
    XMQDoc *failure;
    // Set to true if the parse was ambigious.
    bool ambiguous_p;
    // Set to true if the parse faild.
    bool failed_p;

    // We are parsing with this grammar.
    YaepGrammar *grammar;

    bool verbose;
    bool debug;
    bool trace;

    // If trace_event is not NULL, it is called with every rule, token, Earley item
    // and tree step of the parse, eg to record the parse (xmq --traceixml=file).
    void (*trace_event)(YaepParseRun *pr, YaepTraceEvent *e);
    void *trace_data;
    // If at_end is not NULL, it is called when the whole input has been read, before the
    // end of the input is, eg to find with yaepExpectedSymbols what could follow the
    // input (xmq --complete).
    void (*at_end)(YaepParseRun *pr);
    void *at_end_data;

    // This object continues with more data inside the implementation....
    // Do not allocate this object yourself, use yaepNewParseRun and yaepFreeParseRun instead.
};

/* The following describes the type of parse tree node. */
enum YaepTreeNodeType
{
    YAEP_NIL,
    YAEP_ERROR,
    YAEP_TERM,
    YAEP_ANODE,
    YAEP_ALT,
    /* _yaep_VISITED is not part of the interface and for internal use only */
    _yaep_VISITED = 0x80,
    /* _yaep_MAX is not part of the interface and is just here to ensure a
       logical OR of _yaep_VISITED with the other enum values does not produce
       an out-of-range enum */
    _yaep_MAX = 0xFF,
};
typedef enum YaepTreeNodeType YaepTreeNodeType;

/* The following node exists in one example. See comment to read_rule. */
struct YaepNilNode
{
    /* Whether this node has been used in the parse tree. */
    int used;
};

/* The following node exists in one example.  It is used as
   translation of pseudo terminal `error'. */
struct YaepErrorNode
{
    /* Whether this node has been used in the parse tree. */
    int used;
};

/* The following structure describes terminal node. */
struct YaepTerminalNode
{
    /* The terminal code. */
    int code;
    /* The IXML mark. */
    char mark;
    /* The terminal attributes. */
    void *attr;
};

/* The following structure describes abstract node. */
struct YaepAbstractNode
{
    /* The abstract node name. */
    const char *name;
    /* The ixml mark. */
    char mark;
    /* The following value is cost of the node plus costs of all
       children if the cost flag is set up.  Otherwise, the value is cost
       of the abstract node itself. */
    int cost;
    /* References for nodes for which the abstract node refers.  The end
       marker of the array is value NULL. */
    YaepTreeNode **children;
    /* The build step that added the node (YAEP_TRACE_TREE). */
    int trace_step;
    /* The copies of the node, one for each other split of its input among the
       symbols of its rule (copy_anode), the original is the head of the list. */
    YaepTreeNode *next_copy;
};

/* The following structure is not part of the interface and for internal use only */
struct _YaepAnodeName
{
    /* Allocated abstract node name. */
    char * name;
};
typedef struct _YaepAnodeName _YaepAnodeName;

/* The following structure describes alternatives in the parse tree.
   Which are presents only for ambiguous grammar. */
struct YaepAltNode
{
  /* The node (all node types but alternative) for this alternative. */
  YaepTreeNode *node;

  /* The next alternative. */
  YaepTreeNode *next;
};

/* The following structure describes generalized node of the parse tree. */
struct YaepTreeNode
{
  /* The type of node. */
  YaepTreeNodeType type;

  /* The node itself. */
  union
  {
    YaepNilNode nil;
    YaepErrorNode error;
    YaepTerminalNode terminal;
    YaepAbstractNode anode;
    YaepAltNode alt;
    _YaepAnodeName _anode_name; /* Internal use only */
  } val;
};

/* The following function creates an empty grammar. */
extern YaepGrammar *yaepNewGrammar();

/* The following function creates a parse run that uses the specified grammar.
   Each concurrent parse using the shared grammar needs a run to store the
   parse progress/state. */
extern YaepParseRun *yaepNewParseRun(YaepGrammar *g);

/* Reset the parse run for a new parse using yaep/ixml. */
extern void yaepResetParseRun(YaepParseRun *pr);

/* Set a pointer to a user structure that is available when callbacks are invoked,
   such as read_token when parsing. */
extern void yaepSetUserData(YaepGrammar *g, void *data);

/* Get the user data pointer from the grammar. */
extern void *yaepGetUserData(YaepGrammar *g);

/* The function returns the last occurred error code for given grammar. */
extern int yaep_error_code(YaepGrammar *g);

/* The function returns message are always contains error message
   corresponding to the last occurred error code. */
extern const char *yaep_error_message(YaepGrammar *g);

/* The following function reads terminals/rules into grammar G and
   checks it depending on STRICT_P.  It returns zero if it is all ok.
   Otherwise, the function returns error code occurred (its code will
   be in yaep_error_code and message in yaep_error_message).

   READ_TERMINAL is function for reading terminals.  This function is
   called before function read_rule.  The function should return the
   name and the code of the next terminal.  If all terminals have been
   read the function returns NULL.  The return code should be
   nonnegative.  If *IS_CLASS is set the terminal is a class terminal,
   eg the ixml charset [L], that is never an input token: a rule that
   refers to it is scanned when the input terminal is a member, which
   CLASS_HAS_CODE (the class name and the code of a terminal) decides.
   CLASS_HAS_CODE can be NULL when there are no class terminals.

   READ_RULE is function called to read the next rule.  This function
   is called after function read_terminal.  The function should return
   the name of LHS rule and array of names of symbols in RHS of the
   rule (the array end marker should be NULL).  If all rules have been
   read the function returns NULL.  All symbol with name which was not
   provided the previous function are considered to be nonterminal.
   The function also returns translation given by abstract node name
   and its fields which will be translation of symbols (with indexes
   given in array *TRANSL) in the RHS of the rule.  All indexes in
   TRANSL should be different (so the translation of a symbol can not
   be represented twice).  The end marker of the array should be a
   negative value.  There is a reserved value of the translation
   symbol number denoting empty node.  It is value defined by macro
   YAEP_NIL_TRANSLATION_NUMBER.  If *TRANSL is NULL or contains only
   the end marker, translations of the rule will be nil node.  If
   ABS_NODE is NULL, abstract node is not created.  In this case
   *TRANSL should be NULL or contain at most one element which means
   that the translation of the rule will be nil node or the
   translation of the symbol in RHS given by the single array element.
   The cost of the abstract node if given is passed through
   ANODE_COST. */
extern int yaep_read_grammar(YaepParseRun *ps,
                             YaepGrammar *g,
                             int strict_p,
                             const char *(*read_terminal) (YaepParseRun *pr,
                                                           YaepGrammar *g,
                                                           int *code,
                                                           bool *is_class),
                             const char *(*read_rule) (YaepParseRun *pr,
                                                       YaepGrammar *g,
                                                       const char ***rhs,
                                                       const char **abs_node,
                                                       int *anode_cost,
                                                       int **transl,
                                                       char *mark,
                                                       char **marks,
                                                       const char ***aliases),
                             bool (*class_has_code) (YaepParseRun *pr,
                                                     YaepGrammar *g,
                                                     const char *class_name,
                                                     int code));

/* The following functions set up different parameters which affect
   parser work.  The functions return the previous parameter value.

   o lookahead_level means usage of static (if 1) or dynamic (2)
     lookahead to decrease size of sets.  Static lookaheads gives the
     best results with the point of space and speed, dynamic ones does
     slightly worse, and no usage of lookaheads does the worst.  The
     default value is 1.

   o one_parse_flag means building only one parse tree.  For
     unambiguous grammar the flag does not affect the result.  The
     default value is 1.

   o cost_flag means usage costs to build tree (trees if
     one_parse_flag is not set up) with minimal cost.  For unambiguous
     grammar the flag does not affect the result.  The default value
     is 0.

   o error_recovery_flag means making error recovery if syntax error
     occurred.  Otherwise, syntax error results in finishing parsing
     (although syntax_error is called once).  The default value is 1.

   o recovery_match means how much subsequent tokens should be
     successfully shifted to finish error recovery.  The default value is 3. */
extern int yaep_set_lookahead_level(YaepGrammar *grammar, int level);
extern bool yaep_set_one_parse_flag(YaepGrammar *grammar, bool flag);
extern bool yaep_set_cost_flag(YaepGrammar *grammar, bool flag);
extern bool yaep_set_error_recovery_flag(YaepGrammar *grammar, bool flag);
/* Allow a grammar with loops, a nonterminal that derives itself without consuming input.
   Set it before yaep_read_grammar. */
extern bool yaep_set_loops_flag(YaepGrammar *grammar, bool flag);
extern int yaep_set_recovery_match(YaepGrammar *grammar, int n_toks);

/* The following function parses input according read grammar.  The
   function returns the error code (which will be also in
   yaep_error_code).  If the code is zero, the function will also
   The *root will be NULL only if syntax error was occurred and error
   recovery was switched off).  The function sets up *AMBIGOUS_P if we
   found that the grammar is ambiguous (it works even we asked only one
   parse tree without alternatives).

   The function READ_TOKEN provides input tokens.  It returns code the
   next input token and its attribute.  If the function returns
   negative value we've read all tokens.

   Function SYNTAX_ERROR prints error message about syntax error
   which occurred on token with number ERR_TOK_NUM and attribute
   ERR_TOK_ATTR.  The following four parameters describes made error
   recovery which ignored tokens starting with token given by 3rd and
   4th parameters.  The first token which was not ignored is described
   by the last parameters.  If the number of ignored tokens is zero,
   the all parameters describes the same token.  If the error recovery
   is not made (see comments for function
   `yaep_set_error_recovery_flag'), the third and fifth parameters
   will be negative and forth and sixth parameters will be NULL.

   Function PARSE_ALLOC is used by YAEP to allocate memory
   for parse tree representation.  After calling yaep_fin we free
   all memory allocated by yaep parser.  At this point it is
   convenient to free all memory but parse tree.  Therefore we require
   the following function. If PARSE_ALLOC is a null pointer, then
   PARSE_FREE must also be a null pointer. In this case, YAEP will
   handle the memory management. Otherwise, the caller will be responsible to
   allocate and free memory for parse tree representation.  But the
   caller should not free the memory until yaep_fin is called.  The
   function may be called even during reading the grammar not only
   during the parsing.  Function PARSE_FREE is used by the parser to
   free memory allocated by PARSE_ALLOC. If PARSE_ALLOC is not NULL
   but PARSE_FREE is, the memory is not freed. In this case, the
   returned parse tree should also not be freed with yaep_free_tree(). */
extern int yaepParse(YaepParseRun *ps, YaepGrammar *g);

/* What yaepExpectedSymbols reports. */
typedef enum
{
    YAEP_EXPECTED_TERMINAL,    // A terminal, code is its code.
    YAEP_EXPECTED_NONTERMINAL, // A nonterminal.
    YAEP_EXPECTED_CLASS,       // A class terminal, eg an ixml charset.
    YAEP_EXPECTED_END          // The end of the input.
} YaepExpectedKind;

/* Call this from the syntax_error callback: cb is called for every symbol right after the
   dot of an item in the last state set, ie what the parser could have read instead of the
   failing token. lhs is the rule of the item. rest has the codes of the rhs symbols from the
   dot to the end of the rule, -1 for a nonterminal, rest_len of them. */
extern void yaepExpectedSymbols(YaepParseRun *pr,
                                void (*cb)(void *data, YaepExpectedKind kind, const char *lhs, const char *symbol, int code,
                                           const int *rest, int rest_len),
                                void *data);

/* The following function frees memory allocated for the parse state. */
extern void yaepFreeParseRun(YaepParseRun *ps);

/* The following function frees memory allocated for the grammar. */
extern void yaepFreeGrammar(YaepParseRun *ps, YaepGrammar *g);

/* The following function frees memory allocated for the parse tree.
   It must not be called until after yaep_free_grammar() has been called.
   ROOT must be the root of the parse tree as returned by yaep_parse().
   If ROOT is a null pointer, no operation is performed.
   Otherwise, the argument passed for PARSE_FREE must be the same as passed for
   the parameter of the same name in yaep_parse() (but do not call this
   function with PARSE_FREE a null pointer if you called yaep_parse()
   with PARSE_ALLOC not a null pointer).
   Otherwise, if TERMCB is not a null pointer, it will be called
   exactly once for each term node in the parse tree.
   The TERMCB callback can be used by the caller
   to free the term attributes. The term node itself must not be freed. */
extern void yaepFreeTree(YaepTreeNode *root,
                         void (*parse_free)(void*),
                         void (*termcb)(YaepTerminalNode *termial));

#ifndef XMQ_NO_IXML
#define YAEP_MODULE
#endif

#endif
