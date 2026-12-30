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
   syntax parser with syntax directed translation.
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


struct YaepAbstractNode;
typedef struct YaepAbstractNode YaepAbstractNode;

struct YaepNilNode;
typedef struct YaepNilNode YaepNilNode;

struct YaepTerminalNode;
typedef struct YaepTerminalNode YaepTerminalNode;

struct YaepTreeNode;
typedef struct YaepTreeNode YaepTreeNode;

#define YAEP_NO_MEMORY                     1
#define YAEP_UNDEFINED_OR_BAD_GRAMMAR      2
#define YAEP_DESCRIPTION_SYNTAX_ERROR_CODE 3
#define YAEP_FIXED_NAME_USAGE              4
#define YAEP_REPEATED_TERM_DECL            5
#define YAEP_NEGATIVE_TERM_CODE            6
#define YAEP_REPEATED_TERM_CODE            7
#define YAEP_NO_RULES                      8
#define YAEP_TERM_IN_RULE_LHS              9
#define YAEP_NONTERM_DERIVATION            15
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
    void *user_data; // Points to user supplied data, useful inside the callbacks.
    const char *buffer_start; // The input, every utf8 character is a token.
    const char *buffer_stop; // Points to address after last token.
    // Build only one parse tree. If the grammar is ambiguous it is any of them, except that
    // the alternatives of a controlled ambiguity (=* in ixml) are kept. Otherwise build all.
    bool one_parse_p;
    // Build the tree with the minimal cost, or all of them when one_parse_p is not set.
    bool cost_p;
    // Called once when the parse fails, with the number of the token where it failed.
    // It must be set.
    void (*syntax_error)(YaepParseRun *pr, int err_tok_num);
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

/* The empty node, the translation of nothing. */
struct YaepNilNode
{
    /* Whether this node has been used in the parse tree. */
    int used;
    /* Internal: what contains this node could only be built by going round a loop of the grammar. */
    bool dead;
};

/* The following structure describes terminal node. */
struct YaepTerminalNode
{
    /* The terminal code. */
    int code;
    /* The IXML mark. */
    char mark;
};

struct YaepSplits;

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
    /* The priority of its rule, the alternative with the highest is chosen. */
    int prio;
    /* The position, from 1, of its rule among the rules with the same left hand side. */
    int position;
    /* The build step that added the node (YAEP_TRACE_TREE). */
    int trace_step;
    /* Internal: the last list of alternatives it was seen in, see add_late_splits. */
    int stamp;
    /* The copies of the node, one for each other split of its input among the
       symbols of its rule (copy_anode), the original is the head of the list. */
    YaepTreeNode *next_copy;
    /* Internal: the copies of the node with another mark or name (variant_for_mark). */
    YaepTreeNode *next_variant;
    /* Internal: what the original and its copies share, only valid while the tree is built. */
    struct YaepSplits *splits;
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

  /* The alternatives are of a controlled ambiguity (packed, =* in ixml). */
  bool packed;
  /* The list starting here has been pruned to the cheapest alternatives. */
  bool pruned;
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

/* The function returns the last occurred error code for given grammar. */
extern int yaep_error_code(YaepGrammar *g);

/* The function returns message are always contains error message
   corresponding to the last occurred error code. */
extern const char *yaep_error_message(YaepGrammar *g);

/* A grammar is given to yaep with these calls, in this order:

     yaep_grammar_start   empties the grammar of the run
     yaep_add_terminal    for every terminal
     yaep_add_rule        for every rule, the first one is the start rule
     yaep_grammar_done    checks the grammar, it can now be used by yaepParse

   Each of them returns zero if it is all ok, otherwise an error code (also in
   yaep_error_code, with a message in yaep_error_message), then the grammar can not be used.
   The strings are copied. */
extern int yaep_grammar_start(YaepParseRun *pr);

/* Add a terminal with its nonnegative code. If IS_CLASS is set the terminal is a class
   terminal, eg the ixml charset [L], that is never an input token: a rule that refers to it
   is scanned when the input terminal is a member, see yaep_grammar_done. */
extern int yaep_add_terminal(YaepParseRun *pr, const char *name, int code, bool is_class);

/* Add a rule for the nonterminal LHS. RHS has the names of its RHS_LEN symbols, those that
   are not terminals are nonterminals. The translation of the rule is a node with the name
   NODE_NAME, the cost COST and the priority PRIO, its children are the translations of the rhs symbols.
   MARK is the ixml mark of the node, MARKS and ALIASES (NULL if it has none) are those of
   each rhs symbol. PACKED is true when the LHS is a controlled ambiguity (=* in ixml): all
   its parses over the same input are kept as alternatives, also when only one parse is built. */
extern int yaep_add_rule(YaepParseRun *pr,
                         const char *lhs,
                         size_t rhs_len,
                         const char **rhs,
                         const char *marks,
                         const char **aliases,
                         const char *node_name,
                         char mark,
                         int cost,
                         int prio,
                         bool packed);

/* CLASS_HAS_CODE decides if the code of a terminal is a member of a class terminal.
   The grammar can have loops, a nonterminal that derives itself without consuming input. */
extern int yaep_grammar_done(YaepParseRun *pr,
                             bool (*class_has_code)(YaepParseRun *pr,
                                                    const char *class_name,
                                                    int code));

/* The following function parses input according read grammar.  The
   function returns the error code (which will be also in
   yaep_error_code).  If the code is zero, the function will also
   The *root will be NULL only if a syntax error occurred).  The function sets up *AMBIGOUS_P if we
   found that the grammar is ambiguous (it works even we asked only one
   parse tree without alternatives).

   The run's syntax_error is called when the input does not match the grammar, with the
   number of the token where the parse stopped. The tree is freed with yaepFreeTree. */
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
   If ROOT is a null pointer, no operation is performed. */
extern void yaepFreeTree(YaepTreeNode *root);

#ifndef XMQ_NO_IXML
#define YAEP_MODULE
#endif

#endif
