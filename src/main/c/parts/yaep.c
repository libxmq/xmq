/*
   YAEP (Yet Another Earley Parser)

   Copyright (c) 1997-2018 Vladimir Makarov <vmakarov@gcc.gnu.org>
   Copyright (c) 2024-2026 Fredrik Öhrström <oehrstroem@gmail.com>

   Permission is hereby granted, free of charge, to any person obtaining a
   copy of this software and associated documentation files(the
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

/* 1997-2018 Vladimir Makarov
   This file implements parsing of any context free grammar with minimal
   error recovery and syntax directed translation.  The parser is based
   on Earley's algorithm from 1968. The implementation is sufficiently
   fast to be used in serious language processors.

   2024-2025 Fredrik Öhrström
   Heavily refactored to fit ixml use case, removed global variables, restructured
   code, commented and renamed variables and structures, added ixml charset
   matching and the not operator.

   Terminology:

   Input tokens: The content to be parsed stored as an array of symbols
                 (with user supplied attributes attached that can be user fetched later).
                 The tokens can be lexer symbols or unicode characters (ixml).
                 An offset into the input tokens array is always denoted with the suffix _i.
                 E.g. input[tok_i] (current input token being scanned), from_i, to_i, state_set_i etc.
                 An offset inside the rhs of a rule is denoted with the suffix _j.

   Rule: A grammar rule: S →  NP VP

   Dotted Rule: A rule with a dot: S →  NP 🞄 VP
                The dot symbolizes how far the rule has been matched against input.
                The dot_j starts at zero which means nothing has been matched.
                A dotted rule is started if the dot_j > 0, ie it has matched something.

   Earley Item: Every input token input[tok_i] gets a state set that stores Early items (aka chart entries).
                An early item: [from_i, to_i, S →  NP 🞄 VP]
                The item maps a token range with a partial (or fully completed) dotted rule.
                Since to_i == tok_i we do not need to actually store to_i, its implicit from the state set.
                Instead we store the match_length (== to_i - from_i).

                The matched lengths are stored in a separate array and are not needed for
                parsing/recognition but are required when building the parse tree.

                Because of the separate array, there is no need not have an Earley Item structure
                in this implementation. Instead we store dotted rules and match_lengths arrays.

   StateSetCore: The part of a state set that can be shared between StateSets.
                 This is where we store the dotted rules, the dotted_rule_lenghts,
                 and the scanned terminal that created this core.
                 Again, the dotted_rule_lengths are only used to build the final parse tree
                 after at least one valid parse has been found.
                 The StateSetCores can be reused a lot.

   StateSet: For each input token, we build a state set with all possible Earley items.
             started (some match) and not-yet-started (no match yet). Theses items
             come from the scan/complete/predict algorithm.

             A started dotted_rule stores the matched length in number of tokens as matched_length.

             We compress the StateSet with an immutable StateSetCore and a separate
             array of matched_lengths corresponding to the dotted rules inside the state set core.
*/

#ifndef BUILDING_DIST_XMQ

#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "yaep_allocate.h"
#include "yaep_cspc.h"
#include "yaep_hashtab.h"
#include "yaep_vlobject.h"
#include "yaep_objstack.h"
#include "yaep.h"
#include "yaep_structs.h"
#include "yaep_util.h"
#include "yaep_tree.h"
#include "yaep_print.h"
#include "yaep_symbols.h"
#include "yaep_terminal_bitset.h"
#include "xmq.h"
#include "always.h"
#include "text.h"
#include "membuffer.h"

#endif

#ifdef YAEP_MODULE

// Declarations ///////////////////////////////////////////////////

static bool blocked_by_lookahead(YaepParseState *ps, YaepDottedRule *dotted_rule, YaepSymbol *symb, int n, const char *info);

static bool not_checks_match(YaepParseState *ps, YaepStateSetCore *core);
static void check_predicted_dotted_rules(YaepParseState *ps, YaepStateSet *set, YaepVect *predictions, int lookahead_term_id, int local_lookahead_level);
static void check_leading_dotted_rules(YaepParseState *ps, YaepStateSet *set, int lookahead_term_id, int local_lookahead_level);
static bool has_lookahead(YaepParseState *ps, YaepSymbol *symb, int n);
static bool has_lookahead_in_input(YaepParseState *ps, YaepSymbol *symb, int n);
static bool nullable_here(YaepParseState *ps, YaepSymbol *symb, int n);
static int default_read_token(YaepParseRun *ps, void **attr);
static bool error_recovery(YaepParseState *ps, int *start, int *stop);
static void error_recovery_init(YaepParseState *ps);
static void free_error_recovery(YaepParseState *ps);
static size_t memusage(YaepParseState *ps);
static void read_input(YaepParseState *ps);
static void set_add_dotted_rule_with_matched_length(YaepParseState *ps, YaepDottedRule *dotted_rule, int matched_length, const char *why);
static void set_add_dotted_rule_no_match_yet(YaepParseState *ps, YaepDottedRule *dotted_rule, const char *why);
static void set_add_dotted_rule_with_parent(YaepParseState *ps, YaepDottedRule *dotted_rule, int parent_dotted_rule_id, const char *why);
static bool convert_leading_dotted_rules_into_new_set(YaepParseState *ps);
static void prepare_for_leading_dotted_rules(YaepParseState *ps);
static void verbose_stats(YaepParseState *ps);
static void print_progress(YaepParseState *ps, bool final);
static void yaep_error(YaepParseState *ps, int code, const char*format, ...);

// Implementations ////////////////////////////////////////////////////////////////////

/* Initialize work with rules and returns pointer to rules storage. */
static YaepRuleStorage *rulestorage_create(YaepGrammar *grammar)
{
    void *mem;
    YaepRuleStorage *result;

    mem = yaep_malloc(grammar->alloc, sizeof(YaepRuleStorage));
    result = (YaepRuleStorage*)mem;
    OS_CREATE(result->rules_os, grammar->alloc, 0);
    result->first_rule = result->current_rule = NULL;
    result->num_rules = result->n_rhs_lens = 0;

    return result;
}

/* Create new rule with LHS empty rhs. */
static YaepRule *rule_new_start(YaepParseState *ps, YaepSymbol *lhs, const char *anode, int anode_cost)
{
    YaepRule *rule;
    YaepSymbol *empty;

    assert(!lhs->is_terminal);

    OS_TOP_EXPAND(ps->run.grammar->rulestorage_ptr->rules_os, sizeof(YaepRule));
    rule =(YaepRule*) OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
    OS_TOP_FINISH(ps->run.grammar->rulestorage_ptr->rules_os);
    rule->lhs = lhs;
    rule->mark = 0;
    rule->contains_not_operator = false;
    if (anode == NULL)
    {
        rule->anode = NULL;
        rule->anode_cost = 0;
    }
    else
    {
        OS_TOP_ADD_STRING(ps->run.grammar->rulestorage_ptr->rules_os, anode);
        rule->anode =(char*) OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
        OS_TOP_FINISH(ps->run.grammar->rulestorage_ptr->rules_os);
        rule->anode_cost = anode_cost;
    }
    rule->trans_len = 0;
    rule->mark = 0;
    rule->marks = NULL;
    rule->aliases = NULL;
    rule->order = NULL;
    rule->next = NULL;
    if (ps->run.grammar->rulestorage_ptr->current_rule != NULL)
    {
        ps->run.grammar->rulestorage_ptr->current_rule->next = rule;
    }
    rule->lhs_next = lhs->u.nonterminal.rules;
    lhs->u.nonterminal.rules = rule;
    rule->rhs_len = 0;
    empty = NULL;
    OS_TOP_ADD_MEMORY(ps->run.grammar->rulestorage_ptr->rules_os, &empty, sizeof(YaepSymbol*));
    rule->rhs =(YaepSymbol**) OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
    ps->run.grammar->rulestorage_ptr->current_rule = rule;
    if (ps->run.grammar->rulestorage_ptr->first_rule == NULL)
    {
        ps->run.grammar->rulestorage_ptr->first_rule = rule;
    }
    rule->rule_start_offset = ps->run.grammar->rulestorage_ptr->n_rhs_lens + ps->run.grammar->rulestorage_ptr->num_rules;
    rule->num = ps->run.grammar->rulestorage_ptr->num_rules++;

    return rule;
}

/* Add SYMB at the end of current rule rhs. */
static void rule_new_symb_add(YaepParseState *ps, YaepSymbol *symb)
{
    YaepSymbol *ignore = NULL;

    OS_TOP_ADD_MEMORY(ps->run.grammar->rulestorage_ptr->rules_os, &ignore, sizeof(YaepSymbol*));

    YaepRule *r = ps->run.grammar->rulestorage_ptr->current_rule;
    r->rhs = (YaepSymbol**)OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
    r->rhs[ps->run.grammar->rulestorage_ptr->current_rule->rhs_len] = symb;
    r->rhs_len++;
    r->contains_not_operator |= symb->is_not_operator;
    ps->run.grammar->rulestorage_ptr->n_rhs_lens++;
}

/* The function should be called at end of forming each rule.  It
   creates and initializes dotted_rule cache.*/
static void rule_new_stop(YaepParseState *ps)
{
    int i;

    OS_TOP_FINISH(ps->run.grammar->rulestorage_ptr->rules_os);
    OS_TOP_EXPAND(ps->run.grammar->rulestorage_ptr->rules_os, ps->run.grammar->rulestorage_ptr->current_rule->rhs_len* sizeof(int));
    ps->run.grammar->rulestorage_ptr->current_rule->order = (int*)OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
    OS_TOP_FINISH(ps->run.grammar->rulestorage_ptr->rules_os);
    for(i = 0; i < ps->run.grammar->rulestorage_ptr->current_rule->rhs_len; i++)
    {
        ps->run.grammar->rulestorage_ptr->current_rule->order[i] = -1;
    }

    OS_TOP_EXPAND(ps->run.grammar->rulestorage_ptr->rules_os, ps->run.grammar->rulestorage_ptr->current_rule->rhs_len* sizeof(char));
    ps->run.grammar->rulestorage_ptr->current_rule->marks = (char*)OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
    memset(ps->run.grammar->rulestorage_ptr->current_rule->marks, 0, ps->run.grammar->rulestorage_ptr->current_rule->rhs_len* sizeof(char));
    OS_TOP_FINISH(ps->run.grammar->rulestorage_ptr->rules_os);

    OS_TOP_EXPAND(ps->run.grammar->rulestorage_ptr->rules_os, ps->run.grammar->rulestorage_ptr->current_rule->rhs_len* sizeof(const char*));
    ps->run.grammar->rulestorage_ptr->current_rule->aliases = (const char**)OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
    for (i = 0; i < ps->run.grammar->rulestorage_ptr->current_rule->rhs_len; i++)
    {
        ps->run.grammar->rulestorage_ptr->current_rule->aliases[i] = NULL;
    }
    OS_TOP_FINISH(ps->run.grammar->rulestorage_ptr->rules_os);

    /*
    if (ps->run.grammar->rulestorage_ptr->current_rule->contains_not_operator)
        fprintf(stderr, "NOT inside %s\n", ps->run.grammar->rulestorage_ptr->current_rule->lhs->hr);
    */
}

/* The following function frees memory for rules.*/
static void rulestorage_clear(YaepRuleStorage *rules)
{
    if (rules == NULL) return;

    OS_EMPTY(rules->rules_os);
    rules->first_rule = rules->current_rule = NULL;
    rules->num_rules = rules->n_rhs_lens = 0;
}

static void rulestorage_free(YaepGrammar *grammar, YaepRuleStorage *rules)
{
    if (rules == NULL) return;

    OS_DELETE(rules->rules_os);
    yaep_free(grammar->alloc, rules);
    rules = NULL;
}

static void create_input(YaepParseState *ps)
{
    VLO_CREATE(ps->input_vlo, ps->run.grammar->alloc, NUM_INITIAL_YAEP_TOKENS * sizeof(YaepInputToken));
    ps->input_len = 0;
}

/* Add input token with CODE and attribute at the end of input tokens array.*/
static void tok_add(YaepParseState *ps, int code, void *attr)
{
    YaepInputToken tok;

    tok.attr = attr;
    tok.symb = symb_find_by_code(ps, code);
    if (tok.symb == NULL)
    {
        yaep_error(ps, YAEP_INVALID_TOKEN_CODE, "syntax error at offset %d '%c'", ps->input_len, code);
    }
    VLO_ADD_MEMORY(ps->input_vlo, &tok, sizeof(YaepInputToken));
    ps->input = (YaepInputToken*)VLO_BEGIN(ps->input_vlo);
    ps->input_len++;
}

static void free_input(YaepParseState *ps)
{
    VLO_DELETE(ps->input_vlo);
}

static void init_dotted_rules(YaepParseState *ps)
{
    ps->num_all_dotted_rules = 0;
    OS_CREATE(ps->dotted_rules_os, ps->run.grammar->alloc, 0);
    VLO_CREATE(ps->dotted_rules_table_vlo, ps->run.grammar->alloc, 4096);
    ps->dotted_rules_table = (YaepDottedRule***)VLO_BEGIN(ps->dotted_rules_table_vlo);
}

/* The following function sets up lookahead of dotted_rule SIT.  The
   function returns true if the dotted_rule tail may derive empty
   string.*/
static bool may_be_empty_for_lookahead(YaepSymbol *symb);

static bool dotted_rule_calculate_lookahead(YaepParseState *ps, YaepDottedRule *dotted_rule)
{
    YaepSymbol *symb, **symb_ptr;
    bool found_not = false;

    if (ps->run.grammar->lookahead_level == 0)
    {
        dotted_rule->lookahead = NULL;
    }
    else
    {
        dotted_rule->lookahead = terminal_bitset_create(ps);
        terminal_bitset_clear(ps, dotted_rule->lookahead);
    }

    if (dotted_rule->rule->lhs->is_not_operator) return false;

    // Point to the first symbol after the dot.
    symb_ptr = &dotted_rule->rule->rhs[dotted_rule->dot_j];
    while ((symb = *symb_ptr) != NULL)
    {
        if (ps->run.grammar->lookahead_level != 0)
        {
            if (symb->is_terminal)
            {
                terminal_bitset_up(ps, dotted_rule->lookahead, symb->u.terminal.term_id);
            }
            else
            {
                terminal_bitset_or(ps, dotted_rule->lookahead, symb->u.nonterminal.first);
            }
        }
        // Stop collecting lookahead at a symbol that cannot be empty. A not operator, or a
        // symbol that is empty only through not operators, may be empty, but the tail is
        // then not known to be empty.
        if (!may_be_empty_for_lookahead(symb)) break;
        if (!symb->empty_p) found_not = true;
        symb_ptr++;
    }

    if (symb == NULL)
    {
        // We reached the end of the tail and all were potentially empty.
        if (ps->run.grammar->lookahead_level == 1)
        {
            terminal_bitset_or(ps, dotted_rule->lookahead, dotted_rule->rule->lhs->u.nonterminal.follow);
        }
        else if (ps->run.grammar->lookahead_level != 0)
        {
            terminal_bitset_or(ps, dotted_rule->lookahead, terminal_bitset_from_table(ps, dotted_rule->dyn_lookahead_context));
        }
        if (found_not) return false;
        return true;
    }
    return false;
}

/* The following function returns dotted_rules with given
   characteristics.  Remember that dotted_rules are stored in one
   exemplar. */
static YaepDottedRule *create_dotted_rule(YaepParseState *ps, YaepRule *rule, int dot_j, int dyn_lookahead_context)
{
    YaepDottedRule *dotted_rule;
    YaepDottedRule ***dyn_lookahead_context_dotted_rules_table_ptr;

    assert(dyn_lookahead_context >= 0);
    dyn_lookahead_context_dotted_rules_table_ptr = ps->dotted_rules_table + dyn_lookahead_context;

    if ((char*) dyn_lookahead_context_dotted_rules_table_ptr >= (char*) VLO_BOUND(ps->dotted_rules_table_vlo))
    {
        YaepDottedRule***bound,***ptr;
        int i, diff;

        assert((ps->run.grammar->lookahead_level <= 1 && dyn_lookahead_context == 0) || (ps->run.grammar->lookahead_level > 1 && dyn_lookahead_context >= 0));
        diff = (char*) dyn_lookahead_context_dotted_rules_table_ptr -(char*) VLO_BOUND(ps->dotted_rules_table_vlo);
        diff += sizeof(YaepDottedRule**);
        if (ps->run.grammar->lookahead_level > 1 && diff == sizeof(YaepDottedRule**))
        {
            diff *= 10;
        }
        VLO_EXPAND(ps->dotted_rules_table_vlo, diff);
        ps->dotted_rules_table =(YaepDottedRule***) VLO_BEGIN(ps->dotted_rules_table_vlo);
        bound =(YaepDottedRule***) VLO_BOUND(ps->dotted_rules_table_vlo);
        dyn_lookahead_context_dotted_rules_table_ptr = ps->dotted_rules_table + dyn_lookahead_context;
        ptr = bound - diff / sizeof(YaepDottedRule**);

        while (ptr < bound)
        {
            OS_TOP_EXPAND(ps->dotted_rules_os,
                          (ps->run.grammar->rulestorage_ptr->n_rhs_lens + ps->run.grammar->rulestorage_ptr->num_rules)
                          *sizeof(YaepDottedRule*));

            *ptr = (YaepDottedRule**)OS_TOP_BEGIN(ps->dotted_rules_os);
            OS_TOP_FINISH(ps->dotted_rules_os);

            for(i = 0; i < ps->run.grammar->rulestorage_ptr->n_rhs_lens + ps->run.grammar->rulestorage_ptr->num_rules; i++)
            {
                (*ptr)[i] = NULL;
            }
            ptr++;
        }
    }

    if ((dotted_rule = (*dyn_lookahead_context_dotted_rules_table_ptr)[rule->rule_start_offset + dot_j]) != NULL)
    {
        return dotted_rule;
    }
    OS_TOP_EXPAND(ps->dotted_rules_os, sizeof(YaepDottedRule));
    dotted_rule =(YaepDottedRule*) OS_TOP_BEGIN(ps->dotted_rules_os);
    OS_TOP_FINISH(ps->dotted_rules_os);
    ps->num_all_dotted_rules++;
    dotted_rule->rule = rule;
    dotted_rule->dot_j = dot_j;
    dotted_rule->id = ps->num_all_dotted_rules;
    dotted_rule->dyn_lookahead_context = dyn_lookahead_context;
    dotted_rule->empty_tail_p = dotted_rule_calculate_lookahead(ps, dotted_rule);

    (*dyn_lookahead_context_dotted_rules_table_ptr)[rule->rule_start_offset + dot_j] = dotted_rule;

    assert(dotted_rule->lookahead);
    return dotted_rule;
}


/* Return hash of sequence of NUM_DOTTED_RULES dotted_rules in array DOTTED_RULES. */
static unsigned dotted_rules_hash(int num_dotted_rules, YaepDottedRule **dotted_rules)
{
    int n, i;
    unsigned result;

    result = jauquet_prime_mod32;
    for(i = 0; i < num_dotted_rules; i++)
    {
        n = dotted_rules[i]->id;
        result = result* hash_shift + n;
    }
    return result;
}

static void free_dotted_rules(YaepParseState *ps)
{
    VLO_DELETE(ps->dotted_rules_table_vlo);
    OS_DELETE(ps->dotted_rules_os);
}

static unsigned stateset_core_hash(hash_table_entry_t s_entry)
{
    YaepStateSet *s = (YaepStateSet*)s_entry;
    return s->core->hash;
}

static bool stateset_core_eq(hash_table_entry_t s1_entry, hash_table_entry_t s2_entry)
{
    YaepStateSet *s1 = (YaepStateSet*)s1_entry;
    YaepStateSet *s2 = (YaepStateSet*)s2_entry;
    YaepDottedRule **dotted_rule_ptr1, **dotted_rule_ptr2, **dotted_rule_bound1;
    YaepStateSetCore*set_core1 = s1->core;
    YaepStateSetCore*set_core2 = s2->core;

    if (set_core1->num_started_dotted_rules != set_core2->num_started_dotted_rules)
    {
        return false;
    }
    dotted_rule_ptr1 = set_core1->dotted_rules;
    dotted_rule_bound1 = dotted_rule_ptr1 + set_core1->num_started_dotted_rules;
    dotted_rule_ptr2 = set_core2->dotted_rules;
    while(dotted_rule_ptr1 < dotted_rule_bound1)
    {
        if (*dotted_rule_ptr1++ !=*dotted_rule_ptr2++)
        {
            return false;
        }
    }
    return true;
}

static unsigned matched_lengths_hash(hash_table_entry_t s_entry)
{
    YaepStateSet *s = (YaepStateSet*)s_entry;
    return s->matched_lengths_hash;
}

/* Compare all the matched_lengths stored in the two state sets. */
static bool matched_lengths_eq(hash_table_entry_t s1_entry, hash_table_entry_t s2_entry)
{
    YaepStateSet *s1 = (YaepStateSet*)s1_entry;
    YaepStateSet *s2 = (YaepStateSet*)s2_entry;
    int *i = s1->matched_lengths;
    int *j = s2->matched_lengths;
    int num_matched_lengths = s1->core->num_started_dotted_rules;

    if (num_matched_lengths != s2->core->num_started_dotted_rules)
    {
        return false;
    }

    int *bound = i + num_matched_lengths;
    while (i < bound)
    {
        if (*i++ != *j++)
        {
            return false;
        }
    }
    return true;
}

static unsigned stateset_core_matched_lengths_hash(hash_table_entry_t s_entry)
{
    YaepStateSet *s = (YaepStateSet*)s_entry;
    return stateset_core_hash(s) * hash_shift + matched_lengths_hash(s);
}

static bool stateset_core_matched_lengths_eq(hash_table_entry_t s1_entry, hash_table_entry_t s2_entry)
{
    YaepStateSet *s1 = (YaepStateSet*)s1_entry;
    YaepStateSet *s2 = (YaepStateSet*)s2_entry;
    YaepStateSetCore *set_core1 = s1->core;
    YaepStateSetCore *set_core2 = s2->core;
    int*matched_lengths1 = s1->matched_lengths;
    int*matched_lengths2 = s2->matched_lengths;

    return set_core1 == set_core2 && matched_lengths1 == matched_lengths2;
}

static unsigned stateset_term_lookahead_hash(hash_table_entry_t s_entry)
{
    YaepStateSetTermLookAhead *s = (YaepStateSetTermLookAhead*)s_entry;
    YaepStateSet *set = s->set;
    YaepSymbol *term = s->term;
    int lookahead_term = s->lookahead_term;

    return ((stateset_core_matched_lengths_hash(set)* hash_shift + term->u.terminal.term_id)* hash_shift + lookahead_term);
}

static bool stateset_term_lookahead_eq(hash_table_entry_t s1_entry, hash_table_entry_t s2_entry)
{
    YaepStateSetTermLookAhead *s1 = (YaepStateSetTermLookAhead*)s1_entry;
    YaepStateSetTermLookAhead *s2 = (YaepStateSetTermLookAhead*)s2_entry;
    YaepStateSet *set1 = s1->set;
    YaepStateSet *set2 = s2->set;
    YaepSymbol *term1 = s1->term;
    YaepSymbol *term2 = s2->term;
    int lookahead1 = s1->lookahead_term;
    int lookahead2 = s2->lookahead_term;

    return set1 == set2 && term1 == term2 && lookahead1 == lookahead2;
}

/* Initiate the set of pairs(sit, dist). */
static void dotted_rule_matched_length_set_init(YaepParseState *ps)
{
    VLO_CREATE(ps->dotted_rule_matched_length_vec_vlo, ps->run.grammar->alloc, 8192);
    ps->dotted_rule_matched_length_vec_generation = 0;
}

/* The clear the set we only need to increment the generation.
   The test for set membership compares with the active generation.
   Thus all previously stored memberships are immediatly invalidated
   through the increment below. Thus clearing the set! */
static void clear_dotted_rule_matched_length_set(YaepParseState *ps)
{
    ps->dotted_rule_matched_length_vec_generation++;
}

/* Insert pair(DOTTED_RULE, DIST) into the ps->dotted_rule_matched_length_vec_vlo.
   Each dotted_rule has a unique id incrementally counted from 0 to the most recent dotted_rule added.
   This id is used as in index into the vector, the vector storing vlo objects.
   Each vlo object maintains a memory region used for an integer array of matched_lengths.

   If such pair exists return true (was false), otherwise return false. (was true). */
static bool dotted_rule_matched_length_test_and_set(YaepParseState *ps, YaepDottedRule *dotted_rule, int dist)
{
    int i, len, id;
    vlo_t *dist_vlo;

    id = dotted_rule->id;

    // Expand the vector to accommodate a new dotted_rule.
    len = VLO_LENGTH(ps->dotted_rule_matched_length_vec_vlo)/sizeof(vlo_t);
    if (len <= id)
    {
        VLO_EXPAND(ps->dotted_rule_matched_length_vec_vlo,(id + 1 - len)* sizeof(vlo_t));
        for(i = len; i <= id; i++)
        {
            // For each new slot in the vector, initialize a new vlo, to be used for matched_lengths.
            VLO_CREATE(((vlo_t*) VLO_BEGIN(ps->dotted_rule_matched_length_vec_vlo))[i], ps->run.grammar->alloc, 64);
        }
    }

    // Now fetch the vlo for this id, which is either an existing vlo or a freshly initialized vlo.
    // The vlo stores an array of integersCheck if the vlo is big enough for this matched_length?
    dist_vlo = &((vlo_t*)VLO_BEGIN(ps->dotted_rule_matched_length_vec_vlo))[id];
    len = VLO_LENGTH(*dist_vlo) / sizeof(int);
    if (len <= dist)
    {
        VLO_EXPAND(*dist_vlo,(dist + 1 - len)* sizeof(int));
        for(i = len; i <= dist; i++)
        {
           ((int*) VLO_BEGIN(*dist_vlo))[i] = 0;
        }
    }
    int *generation = (int*)VLO_BEGIN(*dist_vlo) + dist;
    if (*generation == ps->dotted_rule_matched_length_vec_generation)
    {
        // The pair was already inserted! We know this since we found the current generation in this slot.
        // Remember that we clear the set by incrementing the current generation.
        return true;
    }
    // The pair did not exist in the set. (Since the generation number did not match.)
    // Insert this pair my marking the vec[id][dist] with the current generation.
    *generation = ps->dotted_rule_matched_length_vec_generation;
    return false;
}

static void free_dotted_rule_matched_length_sets(YaepParseState *ps)
{
    int i, len = VLO_LENGTH(ps->dotted_rule_matched_length_vec_vlo) / sizeof(vlo_t);

    for(i = 0; i < len; i++)
    {
        VLO_DELETE(((vlo_t*) VLO_BEGIN(ps->dotted_rule_matched_length_vec_vlo))[i]);
    }
    VLO_DELETE(ps->dotted_rule_matched_length_vec_vlo);
}

/* Initialize work with sets for parsing input with N_INPUT tokens.*/
static void set_init(YaepParseState *ps, int n_input)
{
    int n = n_input >> 3;

    OS_CREATE(ps->set_cores_os, ps->run.grammar->alloc, 0);
    OS_CREATE(ps->set_dotted_rules_os, ps->run.grammar->alloc, 2048);
    OS_CREATE(ps->set_parent_dotted_rule_ids_os, ps->run.grammar->alloc, 2048);
    OS_CREATE(ps->set_matched_lengths_os, ps->run.grammar->alloc, 2048);
    OS_CREATE(ps->sets_os, ps->run.grammar->alloc, 0);
    OS_CREATE(ps->set_term_lookahead_os, ps->run.grammar->alloc, 0);
    OS_CREATE(ps->set_not_checks_os, ps->run.grammar->alloc, 0);
    ps->recording_not_checks = false;
    ps->not_check_made = false;
    ps->recorded_not_checks = NULL;
    ps->num_recorded_not_checks = ps->recorded_not_checks_size = 0;

    ps->cache_stateset_cores = create_hash_table(ps->run.grammar->alloc, 2000,
                                                 stateset_core_hash,
                                                 stateset_core_eq);

    ps->cache_stateset_matched_lengths = create_hash_table(ps->run.grammar->alloc, n < 20000 ? 20000 : n,
                                                           matched_lengths_hash,
                                                           matched_lengths_eq);

    ps->cache_stateset_core_matched_lengths = create_hash_table(ps->run.grammar->alloc, n < 20000 ? 20000 : n,
                                                                stateset_core_matched_lengths_hash,
                                                                stateset_core_matched_lengths_eq);

    // The goto cache, not created with -goto in XMQ_EARLEY_SETTINGS.
    ps->cache_stateset_term_lookahead = NULL;
    if (ps->use_goto)
    {
        ps->cache_stateset_term_lookahead = create_hash_table(ps->run.grammar->alloc, n < 30000 ? 30000 : n,
                                                              stateset_term_lookahead_hash,
                                                              stateset_term_lookahead_eq);
    }

    ps->num_set_cores = ps->num_set_core_start_dotted_rules= 0;
    ps->num_set_matched_lengths = ps->num_set_matched_lengths_len = ps->num_parent_dotted_rule_ids = 0;
    ps->num_sets_total = ps->num_dotted_rules_total= 0;
    ps->num_set_term_lookahead = 0;
    dotted_rule_matched_length_set_init(ps);
}

static void debug_step(YaepParseState *ps, YaepDottedRule *dotted_rule, int matched_length, int parent_id)
{
    trace_item(ps, dotted_rule, matched_length, false);
    if (!ps->run.debug) return;

    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "@%d ", ps->tok_i);

    print_dotted_rule(mb, ps, ps->state_set_k+1, dotted_rule, matched_length, parent_id);

    debug_mb("ixml.pa.step=", mb);
    free_membuffer_and_free_content(mb);

}

static void debug_step_blocked(YaepParseState *ps, YaepDottedRule *dotted_rule, int matched_length, int parent_id)
{
    trace_item(ps, dotted_rule, matched_length, true);
    if (!ps->run.debug) return;

    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "@%d ", ps->tok_i);

    print_dotted_rule_blocked(mb, ps, ps->state_set_k+1, dotted_rule, matched_length, parent_id);

    debug_mb("ixml.pa.step=", mb);
    free_membuffer_and_free_content(mb);
}

static void append_dotted_rule_no_core_yet(YaepParseState *ps, YaepDottedRule *dotted_rule)
{
    assert(!ps->new_core);

    OS_TOP_EXPAND(ps->set_dotted_rules_os, sizeof(YaepDottedRule*));
    ps->new_dotted_rules = (YaepDottedRule**) OS_TOP_BEGIN(ps->set_dotted_rules_os);
    ps->new_dotted_rules[ps->new_num_leading_dotted_rules] = dotted_rule;
}

static void append_dotted_rule_to_core(YaepParseState *ps, YaepDottedRule *dotted_rule)
{
    assert(ps->new_core);

    OS_TOP_EXPAND(ps->set_dotted_rules_os, sizeof(YaepDottedRule*));
    ps->new_core->dotted_rules = (YaepDottedRule**)OS_TOP_BEGIN(ps->set_dotted_rules_os);
    ps->new_core->dotted_rules[ps->new_core->num_dotted_rules++] = dotted_rule;

    // cache ptr
    ps->new_dotted_rules = ps->new_core->dotted_rules;
}

static void append_matched_length_no_core_yet(YaepParseState *ps, int matched_length)
{
    assert(!ps->new_core);

    OS_TOP_EXPAND(ps->set_matched_lengths_os, sizeof(int));
    ps->new_matched_lengths = (int*)OS_TOP_BEGIN(ps->set_matched_lengths_os);
    ps->new_matched_lengths[ps->new_num_leading_dotted_rules] = matched_length;
}

/*
  start SIT = the leading dotted rules added first in a cycle.
     no core yet, no set yet.
     duplicates are not tested, do not add those!
     set_add_dotted_rule_with_matched_length

  non-start initial = new dotted rule with zero matched length (no parent)
     core yes, set yes
     duplicates are ignored
     set_add_dotted_rule_no_match_yet

  non-start non-initial = new dotted rule with parent pointer.
     core yes, set yes
     duplicates are ignored
     set_add_dotted_rule_with_parent

 */

/* Add start SIT with distance DIST at the end of the situation array
   of the set being formed.
   set_new_add_start_sit (struct sit *sit, int dist)
*/
static void set_add_dotted_rule_with_matched_length(YaepParseState *ps, YaepDottedRule *dotted_rule, int matched_length, const char *why)
{
    assert(!ps->new_set_ready_p);
    assert(!ps->new_set);
    assert(!ps->new_core);

    append_dotted_rule_no_core_yet(ps, dotted_rule);
    append_matched_length_no_core_yet(ps, matched_length);

    ps->new_num_leading_dotted_rules++;
    ps->stats.leading_added++;

    yaep_trace(ps, "%s add leading d%d len %d", why, dotted_rule->id, matched_length);
    debug_step(ps, dotted_rule, matched_length, -1);
}

/* Add non-start (initial) SIT with zero distance at the end of the
   situation array of the set being formed.  If this is non-start
   situation and there is already the same pair (situation, zero
   distance), we do not add it.
   set_new_add_initial_sit (struct sit *sit)
*/
static void set_add_dotted_rule_no_match_yet(YaepParseState *ps, YaepDottedRule *dotted_rule, const char *why)
{
    assert(ps->new_set_ready_p);
    assert(ps->new_set);
    assert(ps->new_core);

    /* When we add not-yet-started dotted_rules we need to have pairs
       (dotted_rule, the corresponding matched_length) without duplicates
       because we also form core_symb_to_predcomps at that time. */
    for (int i = ps->new_num_leading_dotted_rules; i < ps->new_core->num_dotted_rules; i++)
    {
        ps->stats.duplicate_scan_steps++;
        // Check if already added.
        if (ps->new_dotted_rules[i] == dotted_rule) {
            //yaep_trace(ps, "skip d%", dotted_rule->id);
            ps->stats.predicted_duplicates++;
            return;
        }
    }
    /* Remember we do not store matched_length for not-yet-started dotted_rules. */
    append_dotted_rule_to_core(ps, dotted_rule);
    ps->stats.predicted_added++;

    yaep_trace(ps, "%s add d%d to c%d", why, dotted_rule->id, ps->new_core->id);
    debug_step(ps, dotted_rule, 0, -1);
}

/* Add a not-yet-started noninitial dotted rule to the end of the dotted rules of the set
   being formed. It was made in this set by moving the dot of a started dotted rule, its
   parent (parent_rule_index), over nonterminals that match the empty input. So it starts
   where its parent starts: its matched length is not stored, it is the parent's matched
   length (see to_parent_rule_index). If the pair (dotted rule, parent) is already in the
   set it is not added again.
*/
static void set_add_dotted_rule_with_parent(YaepParseState *ps,
                                            YaepDottedRule *dotted_rule,
                                            int parent_rule_index,
                                            const char *why)
{
    assert(ps->new_set_ready_p);
    assert(ps->new_set);
    assert(ps->new_core);

    /* When we add predicted dotted_rules we need to have pairs
       (dotted_rule + parent_dotted_rule_id) without duplicates
       because we also form core_symb_to_predcomps at that time. */
    for (int rule_index_in_core = ps->new_num_leading_dotted_rules;
         rule_index_in_core < ps->new_core->num_dotted_rules;
         rule_index_in_core++)
    {
        ps->stats.duplicate_scan_steps++;
        if (ps->new_dotted_rules[rule_index_in_core] == dotted_rule &&
            ps->new_core->to_parent_rule_index[rule_index_in_core] == parent_rule_index)
        {
            // The dotted_rule + parent dotted rule already exists.
            ps->stats.parent_duplicates++;
            yaep_trace(ps, "reusing d%d with parent rule index %d", dotted_rule->id, parent_rule_index);
            return;
        }
    }

    // Increase the object stack storing dotted_rules, with the size of a new dotted_rule.
    OS_TOP_EXPAND(ps->set_dotted_rules_os, sizeof(YaepDottedRule*));
    ps->new_dotted_rules = ps->new_core->dotted_rules = (YaepDottedRule**)OS_TOP_BEGIN(ps->set_dotted_rules_os);

    // Increase the parent index vector with another int: the index of the parent, a
    // started dotted rule, whose matched length this dotted rule has.
    OS_TOP_EXPAND(ps->set_parent_dotted_rule_ids_os, sizeof(int));
    ps->new_core->to_parent_rule_index = (int*)OS_TOP_BEGIN(ps->set_parent_dotted_rule_ids_os) - ps->new_num_leading_dotted_rules;

    // Store dotted_rule into new dotted_rules.
    ps->new_dotted_rules[ps->new_core->num_dotted_rules++] = dotted_rule;
    // Store the parent index, the matched length of the new dotted rule is
    // matched_lengths[to_parent_rule_index[index]].
    ps->new_core->to_parent_rule_index[ps->new_core->num_all_matched_lengths++] = parent_rule_index;
    ps->num_parent_dotted_rule_ids++;
    ps->stats.parent_added++;

    int matched_length = ps->new_set->matched_lengths[parent_rule_index];

    yaep_trace(ps, "%s add d%d with parent index %d to c%d", why, dotted_rule->id, parent_rule_index, ps->new_core->id);
    debug_step(ps, dotted_rule, matched_length, parent_rule_index);
}

/* Set up hash of matched_lengths of set S. */
static void setup_set_matched_lengths_hash(hash_table_entry_t s)
{
    YaepStateSet *set = (YaepStateSet*)s;

    int num_matched_lengths = set->core->num_started_dotted_rules;
    unsigned result = jauquet_prime_mod32;

    int *i = set->matched_lengths;
    if (num_matched_lengths == 0 || i == NULL)
    {
        set->matched_lengths_hash = 0;
        return;
    }

    int *stop = i + num_matched_lengths;

    while (i < stop)
    {
        result = result*hash_shift + *i++;
    }
    set->matched_lengths_hash = result;
}

/* Set up hash of core of set S. */
static void setup_stateset_core_hash(YaepStateSet *s)
{
    s->core->hash = dotted_rules_hash(s->core->num_started_dotted_rules, s->core->dotted_rules);
}

static void prepare_for_leading_dotted_rules(YaepParseState *ps)
{
    ps->new_set = NULL;
    ps->new_core = NULL;
    ps->new_set_ready_p = false;
    ps->new_dotted_rules = NULL;
    ps->new_matched_lengths = NULL;
    ps->new_num_leading_dotted_rules = 0;

    yaep_trace(ps, "start collecting leading rules");
}

/* The new set should contain only start dotted_rules.
   Sort dotted_rules, remove duplicates and insert set into the set table.
   Returns true if a new core was allocated. False if an old core was reused. */
static bool convert_leading_dotted_rules_into_new_set(YaepParseState *ps)
{
    bool added;

    assert(!ps->new_set_ready_p);

    OS_TOP_EXPAND(ps->sets_os, sizeof(YaepStateSet));
    ps->new_set = (YaepStateSet*)OS_TOP_BEGIN(ps->sets_os);
    ps->new_set->matched_lengths = ps->new_matched_lengths;
    ps->new_set->id = ps->num_sets_total;

    yaep_trace(ps, "convert leading rules into s%d", ps->new_set->id);

    OS_TOP_EXPAND(ps->set_cores_os, sizeof(YaepStateSetCore));
    ps->new_set->core = ps->new_core = (YaepStateSetCore*) OS_TOP_BEGIN(ps->set_cores_os);
    ps->new_core->num_started_dotted_rules = ps->new_num_leading_dotted_rules;
    ps->new_core->dotted_rules = ps->new_dotted_rules;
    ps->new_core->not_checks = NULL;
    ps->new_core->num_not_checks = 0;
    ps->new_core->next_variant = NULL;

#ifdef USE_SET_HASH_TABLE
    // Lookup matched_lengths from cache table.
    setup_set_matched_lengths_hash(ps->new_set);
    YaepStateSet **sm = (YaepStateSet**)find_hash_table_entry(ps->cache_stateset_matched_lengths, ps->new_set, true);
    if (*sm != NULL)
    {
        // The matched lengths already existed use the cache.
        ps->stats.matched_lengths_reused++;
        ps->new_matched_lengths = ps->new_set->matched_lengths = (*sm)->matched_lengths;
        OS_TOP_NULLIFY(ps->set_matched_lengths_os);

        if (xmq_trace_enabled_)
        {
            MemBuffer *mb = new_membuffer();
            print_matched_lenghts(mb, ps->new_set);
            membuffer_append_null(mb);
            yaep_trace(ps, "re-using matched lengths %s", mb->buffer_);
            free_membuffer_and_free_content(mb);
        }
    }
    else
    {
        // This is a new set of matched lengths.
        OS_TOP_FINISH(ps->set_matched_lengths_os);
        *sm = ps->new_set;
        ps->num_set_matched_lengths++;
        ps->num_set_matched_lengths_len += ps->new_num_leading_dotted_rules;

        if (xmq_trace_enabled_)
        {
            MemBuffer *mb = new_membuffer();
            print_matched_lenghts(mb, ps->new_set);
            membuffer_append_null(mb);
            yaep_trace(ps, "new matched lengths (%s)", mb->buffer_);
            free_membuffer_and_free_content(mb);
        }
    }
#else
    OS_TOP_FINISH(ps->set_matched_lengths_os);
    ps->num_set_matched_lengths++;
    ps->num_set_matched_lengths_len += ps->new_num_leading_dotted_rules;
#endif

    /* Insert set core into table.*/
    setup_stateset_core_hash(ps->new_set);
    /* We look for a core with an identical list of started dotted rules (pointer equivalence).
       With -cores in XMQ_EARLEY_SETTINGS every set gets a core of its own. */
    YaepStateSet **sc = NULL;
    if (ps->use_cores)
    {
        sc = (YaepStateSet**)find_hash_table_entry(ps->cache_stateset_cores, ps->new_set, true);
        ps->stats.core_lookups++;
    }
    // A core with these started dotted rules can be reused if the not operator checks
    // made when it was expanded give the same results here. The variants of the core,
    // with other results of the checks, are tried in turn.
    YaepStateSetCore *reuse = NULL;
    if (sc != NULL && *sc != NULL)
    {
        for (YaepStateSetCore *c = (*sc)->core; c != NULL; c = c->next_variant)
        {
            ps->stats.core_variants_compared++;
            if (not_checks_match(ps, c))
            {
                reuse = c;
                break;
            }
        }
    }
    bool reuse_core = reuse != NULL;
    if (reuse_core)
    {
        // The core already existed, drop the core allocation.
        // Point to the old core instead.
        OS_TOP_NULLIFY(ps->set_cores_os);
        ps->stats.cores_reused++;
        ps->new_set->core = ps->new_core = reuse;
        ps->new_dotted_rules = ps->new_core->dotted_rules;

        OS_TOP_NULLIFY(ps->set_dotted_rules_os);
        added = false;

        if (xmq_trace_enabled_)
        {
            MemBuffer *mb = new_membuffer();
            print_core(mb, (*sc)->core);
            membuffer_append_null(mb);
            yaep_trace(ps, "re-using %s", mb->buffer_);
            free_membuffer_and_free_content(mb);
        }
    }
    else
    {
        OS_TOP_FINISH(ps->set_cores_os);
        ps->new_core->id = ps->num_set_cores++;
        ps->stats.cores_new++;
        ps->new_core->num_dotted_rules = ps->new_num_leading_dotted_rules;
        ps->new_core->num_all_matched_lengths = ps->new_num_leading_dotted_rules;
        ps->new_core->to_parent_rule_index = NULL;
        if (sc == NULL)
        {
            // Cores are not shared, the core is not entered in the table.
        }
        else if (*sc == NULL)
        {
            *sc = ps->new_set;
        }
        else
        {
            // Another variant, its not operator checks are recorded when it is expanded.
            ps->stats.core_variants_new++;
            ps->new_core->next_variant = (*sc)->core->next_variant;
            (*sc)->core->next_variant = ps->new_core;
        }
        ps->num_set_core_start_dotted_rules += ps->new_num_leading_dotted_rules;
        added = true;

        if (xmq_trace_enabled_)
        {
            MemBuffer *mb = new_membuffer();
            print_core(mb, ps->new_set->core);
            membuffer_append_null(mb);
            yaep_trace(ps, "new %s", mb->buffer_);
            free_membuffer_and_free_content(mb);
        }
    }

#ifdef USE_SET_HASH_TABLE
    /* Insert set into table.*/
    YaepStateSet **scm = (YaepStateSet**)find_hash_table_entry(ps->cache_stateset_core_matched_lengths, ps->new_set, true);
    if (*scm == NULL)
    {
       *scm = ps->new_set;
        ps->num_sets_total++;
        ps->num_dotted_rules_total += ps->new_num_leading_dotted_rules;
        OS_TOP_FINISH(ps->sets_os);
        yaep_trace(ps, "new s%d", ps->new_set->id);
    }
    else
    {
        ps->new_set = *scm;
        ps->stats.sets_reused++;
        OS_TOP_NULLIFY(ps->sets_os);
        yaep_trace(ps, "re-using s%d", ps->new_set->id);
    }
#else
    OS_TOP_FINISH(ps->sets_os);
#endif

    ps->new_set_ready_p = true;
    return added;
}

/* The following function finishes work with set being formed.*/
static void set_new_core_stop(YaepParseState *ps)
{
    OS_TOP_FINISH(ps->set_dotted_rules_os);
    OS_TOP_FINISH(ps->set_parent_dotted_rule_ids_os);
}

static void free_sets(YaepParseState *ps)
{
    free_dotted_rule_matched_length_sets(ps);
    if (ps->cache_stateset_term_lookahead != NULL)
    {
        delete_hash_table(ps->cache_stateset_term_lookahead);
        ps->cache_stateset_term_lookahead = NULL;
    }
    delete_hash_table(ps->cache_stateset_core_matched_lengths);
    delete_hash_table(ps->cache_stateset_matched_lengths);
    delete_hash_table(ps->cache_stateset_cores);
    OS_DELETE(ps->set_term_lookahead_os);
    OS_DELETE(ps->set_not_checks_os);
    free(ps->recorded_not_checks);
    ps->recorded_not_checks = NULL;
    ps->num_recorded_not_checks = ps->recorded_not_checks_size = 0;
    OS_DELETE(ps->sets_os);
    OS_DELETE(ps->set_parent_dotted_rule_ids_os);
    OS_DELETE(ps->set_dotted_rules_os);
    OS_DELETE(ps->set_matched_lengths_os);
    OS_DELETE(ps->set_cores_os);
}

/* Initialize work with the parser list.*/
static void pl_init(YaepParseState *ps)
{
    ps->state_sets = NULL;
}

/* The following function creates Earley's parser list.*/
static void allocate_state_sets(YaepParseState *ps)
{
    /* Because of error recovery we may have sets 2 times more than tokens.*/
    void *mem = yaep_malloc(ps->run.grammar->alloc, sizeof(YaepStateSet*)*(ps->input_len + 1)* 2);
    ps->state_sets = (YaepStateSet**)mem;
    ps->state_set_k = -1;
}

static void free_state_sets(YaepParseState *ps)
{
    if (ps->state_sets != NULL)
    {
        yaep_free(ps->run.grammar->alloc, ps->state_sets);
        ps->state_sets = NULL;
    }
}

static void verbose_stats(YaepParseState *ps)
{
    size_t size = memusage(ps);
    char *siz = humanReadableTwoDecimals(size);
    verbose("ixml=", "@%d/%d #sets=%d #cores=%d #dotted_rules=%d #matched_lengths=%d mem=%s",
            ps->tok_i,
            ps->input_len,
            ps->num_sets_total,
            ps->num_set_cores,
            ps->num_dotted_rules_total,
            ps->num_set_matched_lengths,
            siz
        );
    free(siz);
}
/* Print a progress line on stderr, at most a few times per second.
   The line is overwritten using \r and a final newline is printed when FINAL is true. */
static void print_progress(YaepParseState *ps, bool final)
{
    static clock_t last = 0;
    if (!final)
    {
        // Only look at the clock every 256 tokens.
        if (ps->tok_i % 256 != 0) return;
        clock_t now = clock();
        if (last != 0 && now - last < CLOCKS_PER_SEC / 5) return;
        last = now;
    }
    else
    {
        last = 0;
    }
    size_t size = memusage(ps);
    char *siz = humanReadableTwoDecimals(size);
    fprintf(stderr, "\rixml %d/%d #drules=%d #cores=%d mem=%s\033[K%s",
            ps->tok_i,
            ps->input_len,
            ps->num_dotted_rules_total,
            ps->num_set_cores,
            siz,
            final ? "\n" : "");
    fflush(stderr);
    free(siz);
}

/* The following function stores error CODE and MESSAGE.  The function
   makes long jump after that.  So the function is designed to process
   only one error.*/
static void yaep_error(YaepParseState *ps, int code, const char*format, ...)
{
    va_list arguments;

    ps->run.grammar->error_code = code;
    va_start(arguments, format);
    // Bounded, a longer message is cut (error_message has room for the terminating zero).
    vsnprintf(ps->run.grammar->error_message, sizeof(ps->run.grammar->error_message), format, arguments);
    va_end(arguments);
    assert(strlen(ps->run.grammar->error_message) <= YAEP_MAX_ERROR_MESSAGE_LENGTH);
    longjmp(ps->error_longjump_buff, code);
}

/* The following function processes allocation errors. */
static void error_func_for_allocate(void *ps)
{
   yaep_error((YaepParseState*)ps, YAEP_NO_MEMORY, "no memory");
}

YaepGrammar *yaepNewGrammar()
{
    YaepAllocator *allocator;

    allocator = yaep_alloc_new(NULL, NULL, NULL, NULL);
    if (allocator == NULL)
    {
        return NULL;
    }
    YaepGrammar *grammar = (YaepGrammar*)yaep_malloc(allocator, sizeof(*grammar));

    if (grammar == NULL)
    {
        yaep_alloc_del(allocator);
        return NULL;
    }
    grammar->alloc = allocator;
    yaep_alloc_seterr(allocator, error_func_for_allocate,
                      yaep_alloc_getuserptr(allocator));

    grammar->undefined_p = true;
    grammar->error_code = 0;
   *grammar->error_message = '\0';
    grammar->lookahead_level = 1;
    grammar->one_parse_p = true;
    grammar->cost_p = false;
    grammar->loops_p = false;
    grammar->error_recovery_p = false;
    grammar->recovery_token_matches = DEFAULT_RECOVERY_TOKEN_MATCHES;
    grammar->symbs_ptr = symbolstorage_create(grammar);
    grammar->term_sets_ptr = termsetstorage_create(grammar);
    grammar->rulestorage_ptr = rulestorage_create(grammar);
    return grammar;
}

YaepParseRun *yaepNewParseRun(YaepGrammar *g)
{
    YaepParseState *ps = (YaepParseState*)calloc(1, sizeof(YaepParseState));
    PARSE_INIT_MAGIC(ps);

    ps->run.grammar = g;

    return (YaepParseRun*)ps;
}

void yaepResetParseRun(YaepParseRun *pr)
{
    YaepParseState *ps = (YaepParseState*)pr;
    PARSE_INIT_MAGIC(ps);

    if (ps->run.failure)
    {
        xmqFreeDoc(ps->run.failure);
        ps->run.failure = NULL;
    }
    ps->run.failed_p = false;
    ps->run.ambiguous_p = false;
}

void yaepFreeParseRun(YaepParseRun *pr)
{
    YaepParseState *ps = (YaepParseState*)pr;

    assert(CAN_FREE_STATE_MAGIC(ps));
    PARSE_FREE_MAGIC(ps);

    if (ps->run.failure)
    {
        xmqFreeDoc(ps->run.failure);
        ps->run.failure = NULL;
        ps->run.failed_p = false;
    }
    ps->run.ambiguous_p = false;

    free(ps);
}

void yaepSetUserData(YaepGrammar *g, void *data)
{
    g->user_data = data;
}

void *yaepGetUserData(YaepGrammar *g)
{
    return g->user_data;
}

/* The following function makes grammar empty.*/
static void yaep_empty_grammar(YaepParseState *ps,YaepGrammar *grammar)
{
    if (grammar != NULL)
    {
        rulestorage_clear(grammar->rulestorage_ptr);
        terminal_bitset_empty(grammar->term_sets_ptr);
        symb_empty(ps, grammar->symbs_ptr);
    }
}

/* The function returns the last occurred error code for given grammar. */
int
yaep_error_code(YaepGrammar*g)
{
    assert(g != NULL);
    return g->error_code;
}

/* The function returns message are always contains error message
   corresponding to the last occurred error code.*/
const char*
yaep_error_message(YaepGrammar*g)
{
    assert(g != NULL);
    return g->error_message;
}

/* Can the symbol match the empty string, for the FIRST, FOLLOW and lookahead sets?
   Also true for a not operator and for a symbol that is empty only when its not
   operators do not block (not_empty_p, eg c = !'x'), the sets must include what
   follows them. */
static bool may_be_empty_for_lookahead(YaepSymbol *symb)
{
    return symb->empty_p || symb->is_not_operator || (!symb->is_terminal && symb->not_empty_p);
}

/* The following function creates sets FIRST and FOLLOW for all
   grammar nonterminals.*/
static void create_first_follow_sets(YaepParseState *ps)
{
    YaepSymbol *symb, **rhs, *rhs_symb, *next_rhs_symb;
    YaepRule *rule;
    int i, j, k, rhs_len;
    bool changed_p, first_continue_p;

    for (i = 0; (symb = nonterm_get(ps, i)) != NULL; i++)
    {
        symb->u.nonterminal.first = terminal_bitset_create(ps);
        terminal_bitset_clear(ps, symb->u.nonterminal.first);

        symb->u.nonterminal.follow = terminal_bitset_create(ps);
        terminal_bitset_clear(ps, symb->u.nonterminal.follow);
    }

    do
    {
        changed_p = false;
        for(i = 0;(symb = nonterm_get(ps, i)) != NULL; i++)
        {
            for (rule = symb->u.nonterminal.rules;
                 rule != NULL;
                 rule = rule->lhs_next)
            {
                first_continue_p = true;
                rhs = rule->rhs;
                rhs_len = rule->rhs_len;
                for(j = 0; j < rhs_len; j++)
                {
                    rhs_symb = rhs[j];
                    if (rhs_symb->is_terminal)
                    {
                        if (first_continue_p)
                        {
                            changed_p |= terminal_bitset_up(ps, symb->u.nonterminal.first,
                                                            rhs_symb->u.terminal.term_id);
                        }
                    }
                    else
                    {
                        if (first_continue_p)
                        {
                            changed_p |= terminal_bitset_or(ps,
                                                            symb->u.nonterminal.first,
                                                            rhs_symb->u.nonterminal.first);
                        }
                        for(k = j + 1; k < rhs_len; k++)
                        {
                            next_rhs_symb = rhs[k];
                            if (next_rhs_symb->is_terminal)
                            {
                                changed_p
                                    |= terminal_bitset_up(ps, rhs_symb->u.nonterminal.follow,
                                                   next_rhs_symb->u.terminal.term_id);
                            }
                            else
                            {
                                changed_p
                                    |= terminal_bitset_or(ps, rhs_symb->u.nonterminal.follow,
                                                   next_rhs_symb->u.nonterminal.first);
                            }
                            if (!may_be_empty_for_lookahead(next_rhs_symb))
                            {
                                break;
                            }
                        }
                        if (k == rhs_len)
                        {
                            changed_p |= terminal_bitset_or(ps, rhs_symb->u.nonterminal.follow,
                                                     symb->u.nonterminal.follow);
                        }
                    }
                    if (!may_be_empty_for_lookahead(rhs_symb))
                    {
                        first_continue_p = false;
                    }
                }
            }
        }
    }
    while (changed_p);
}

/* The following function sets up flags empty_p, access_p and
   derivation_p for all grammar symbols.*/
static void set_empty_access_derives(YaepParseState *ps)
{
    bool empty_changed_p, derivation_changed_p, accessibility_change_p;

    for (int i = 0; ; i++)
    {
        YaepSymbol *symb = symb_get(ps, i);
        if (!symb) break;
        symb->empty_p = false;
        symb->not_empty_p = false;
        symb->not_empty_visiting = false;
        symb->derivation_p = (symb->is_terminal ? true : false);
        symb->access_p = false;
    }

    ps->run.grammar->axiom->access_p = 1;
    do
    {
        empty_changed_p = derivation_changed_p = accessibility_change_p = false;
        for (int i = 0; ; i++)
        {
            YaepSymbol *symb = nonterm_get(ps, i);
            if (!symb) break;

            for (YaepRule *rule = symb->u.nonterminal.rules; rule != NULL; rule = rule->lhs_next)
            {
                bool empty_p = true;
                bool not_empty_p = true;
                bool derivation_p = true;

                if (rule->lhs->is_not_operator)
                {
                    empty_p = 0;
                }

                for (int j = 0; j < rule->rhs_len; j++)
                {
                    YaepSymbol *rhs_symb = rule->rhs[j];
                    if (symb->access_p)
                    {
                        accessibility_change_p |= rhs_symb->access_p ^ 1;
                        rhs_symb->access_p = 1;
                    }
                    // A not rule forbids emptiness since it must always be checked against the input.
                    if (rhs_symb->is_not_operator)
                    {
                        empty_p = 0;
                    }
                    empty_p &= rhs_symb->empty_p;
                    not_empty_p &= rhs_symb->empty_p || rhs_symb->is_not_operator || rhs_symb->not_empty_p;
                    derivation_p &= rhs_symb->derivation_p;
                }
                if (not_empty_p && !rule->lhs->is_not_operator && !symb->not_empty_p)
                {
                    empty_changed_p = true;
                    symb->not_empty_p = true;
                }
                if (empty_p)
                {
                    empty_changed_p |= symb->empty_p ^ empty_p;
                    symb->empty_p = empty_p;
                }
                if (derivation_p)
                {
                    derivation_changed_p |= symb->derivation_p ^ derivation_p;
                    symb->derivation_p = derivation_p;
                }
            }
        }
    }
    while(empty_changed_p || derivation_changed_p || accessibility_change_p);

}

/* The following function sets up flags loop_p for nonterminals. */
static void set_loop_p(YaepParseState *ps)
{
    YaepSymbol*symb,*lhs;
    YaepRule*rule;
    int i, j, k;
    bool loop_p, changed_p;
    /* Initialize accoding to minimal criteria: There is a rule in which
       the nonterminal stands and all the rest symbols can derive empty
       strings.*/
    for(rule = ps->run.grammar->rulestorage_ptr->first_rule; rule != NULL; rule = rule->next)
        for(i = 0; i < rule->rhs_len; i++)
            if (!(symb = rule->rhs[i])->is_terminal)
            {
                for(j = 0; j < rule->rhs_len; j++)
                    if (i == j)
                        continue;
                    else if (!rule->rhs[j]->empty_p)
                        break;
                if (j >= rule->rhs_len)
                    symb->u.nonterminal.loop_p = true;
            }
    /* Major cycle: Check looped nonterminal that there is a rule with
       the nonterminal in lhs with a looped nonterminal in rhs and all
       the rest rhs symbols deriving empty string.*/
    do
    {
        changed_p = false;
        for(i = 0;(lhs = nonterm_get(ps, i)) != NULL; i++)
            if (lhs->u.nonterminal.loop_p)
            {
                loop_p = false;
                for(rule = lhs->u.nonterminal.rules;
                     rule != NULL; rule = rule->lhs_next)
                    for(j = 0; j < rule->rhs_len; j++)
                        if (!(symb = rule->rhs[j])->is_terminal && symb->u.nonterminal.loop_p)
                        {
                            for(k = 0; k < rule->rhs_len; k++)
                                if (j == k)
                                    continue;
                                else if (!rule->rhs[k]->empty_p)
                                    break;
                            if (k >= rule->rhs_len)
                                loop_p = true;
                        }
                if (!loop_p)
                    changed_p = true;
                lhs->u.nonterminal.loop_p = loop_p;
            }
    }
    while(changed_p);
}

/* For a grammar with loops: the fewest derivation steps for every rule and nonterminal
   to derive the empty string. A rule with an empty rhs takes 1 step, a rule of nonterminals
   that derive the empty string takes 1 more than its highest. The tree over the empty
   input is built with the lowest rules, so it can not go round a loop. */
static void set_empty_heights(YaepParseState *ps)
{
    YaepRule *rule;
    YaepSymbol *symb;
    for (rule = ps->run.grammar->rulestorage_ptr->first_rule; rule != NULL; rule = rule->next)
    {
        rule->empty_height = INT_MAX;
    }
    for (int i = 0; (symb = nonterm_get(ps, i)) != NULL; i++)
    {
        symb->u.nonterminal.empty_height = INT_MAX;
    }
    bool changed = true;
    while (changed)
    {
        changed = false;
        for (rule = ps->run.grammar->rulestorage_ptr->first_rule; rule != NULL; rule = rule->next)
        {
            int height = 1;
            bool empty = true;
            for (int j = 0; j < rule->rhs_len && empty; j++)
            {
                YaepSymbol *s = rule->rhs[j];
                if (s->is_terminal || s->u.nonterminal.empty_height == INT_MAX) empty = false;
                else if (s->u.nonterminal.empty_height + 1 > height) height = s->u.nonterminal.empty_height + 1;
            }
            if (!empty || height >= rule->empty_height) continue;
            rule->empty_height = height;
            if (height < rule->lhs->u.nonterminal.empty_height) rule->lhs->u.nonterminal.empty_height = height;
            changed = true;
        }
    }
}

/* The following function evaluates different sets and flags for
   grammar and checks the grammar on correctness.*/
static void check_grammar(YaepParseState *ps, int strict_p)
{
    YaepSymbol*symb;
    int i;

    set_empty_access_derives(ps);
    set_loop_p(ps);
    if (ps->run.grammar->loops_p) set_empty_heights(ps);
    if (strict_p)
    {
        for(i = 0;(symb = nonterm_get(ps, i)) != NULL; i++)
        {
            if (!symb->derivation_p)
            {
                yaep_error(ps, YAEP_NONTERM_DERIVATION,
                     "nonterm `%s' does not derive any term string", symb->repr);
            }
            else if (!symb->access_p)
            {
                yaep_error(ps,
                           YAEP_UNACCESSIBLE_NONTERM,
                           "nonterm `%s' is not accessible from axiom",
                           symb->repr);
            }
        }
    }
    else if (!ps->run.grammar->axiom->derivation_p)
    {
        yaep_error(ps, YAEP_NONTERM_DERIVATION,
                   "nonterm `%s' does not derive any term string",
                   ps->run.grammar->axiom->repr);
    }
    for(i = 0;(symb = nonterm_get(ps, i)) != NULL && !ps->run.grammar->loops_p; i++)
    {
        if (symb->u.nonterminal.loop_p)
        {
            yaep_error(ps, YAEP_LOOP_NONTERM,
                 "nonterm `%s' can derive only itself(grammar with loops)",
                 symb->repr);
        }
    }
    /* We should have correct flags empty_p here.*/
    create_first_follow_sets(ps);
}

/* The following are names of additional symbols.  Don't use them in
   grammars.*/
#define AXIOM_NAME "$"
#define END_MARKER_NAME "ω"
// The pseudo terminal of the yacc style error recovery. It starts with %, so it can
// not clash with an ixml rule name, eg a rule named error.
#define TERM_ERROR_NAME "%error"

/* It should be negative.*/
#define END_MARKER_CODE -1
#define TERM_ERROR_CODE -2

/* Find the classes of every terminal that is not itself a class, and the match bitset of
   every terminal: the terminal and its classes. The classes of a terminal are those that
   class_has_code says it is a member of. */
static void set_terminal_classes(YaepParseState *ps, bool (*class_has_code)(YaepParseRun*,YaepGrammar*,const char*,int))
{
    YaepSymbol *symb, *c;
    int num_classes = 0;
    for (int i = 0; (symb = term_get(ps, i)) != NULL; i++)
    {
        if (symb->u.terminal.is_class) num_classes++;
    }
    ps->run.grammar->max_terminal_classes = 0;
    for (int i = 0; (symb = term_get(ps, i)) != NULL; i++)
    {
        symb->u.terminal.classes = NULL;
        symb->u.terminal.num_classes = 0;
        symb->u.terminal.match = terminal_bitset_create(ps);
        terminal_bitset_clear(ps, symb->u.terminal.match);
        terminal_bitset_up(ps, symb->u.terminal.match, symb->u.terminal.term_id);
        // A class is never an input token, the end marker and the error token belong to no class.
        if (symb->u.terminal.is_class || num_classes == 0 || class_has_code == NULL || symb->u.terminal.code < 0) continue;
        int n = 0;
        for (int j = 0; (c = term_get(ps, j)) != NULL; j++)
        {
            if (!c->u.terminal.is_class) continue;
            if (!class_has_code((YaepParseRun*)ps, ps->run.grammar, c->repr, symb->u.terminal.code)) continue;
            OS_TOP_ADD_MEMORY(ps->run.grammar->symbs_ptr->symbs_os, &c, sizeof(YaepSymbol*));
            terminal_bitset_up(ps, symb->u.terminal.match, c->u.terminal.term_id);
            n++;
        }
        symb->u.terminal.classes = (YaepSymbol**)OS_TOP_BEGIN(ps->run.grammar->symbs_ptr->symbs_os);
        OS_TOP_FINISH(ps->run.grammar->symbs_ptr->symbs_os);
        symb->u.terminal.num_classes = n;
        if (n > ps->run.grammar->max_terminal_classes) ps->run.grammar->max_terminal_classes = n;
    }
}

int yaep_read_grammar(YaepParseRun *pr,
                      YaepGrammar *g,
                      int strict_p,
                      const char*(*read_terminal)(YaepParseRun*pr,YaepGrammar*g,int*code,bool*is_class),
                      const char*(*read_rule)(YaepParseRun*pr,YaepGrammar*g,const char***rhs,
                                              const char**abs_node,
                                              int*anode_cost, int**transl, char*mark, char**marks,
                                              const char***aliases),
                      bool (*class_has_code)(YaepParseRun*pr,YaepGrammar*g,const char*class_name,int code))
{
    const char*name,*lhs,**rhs,*anode;
    YaepSymbol*symb, *start;
    YaepRule*rule;
    int anode_cost;
    int*transl;
    char mark;
    char*marks;
    const char**aliases;
    int i, el, code;

    assert(g != NULL);
    YaepParseState *ps = (YaepParseState*)pr;

    if ((code = setjmp(ps->error_longjump_buff)) != 0)
    {
        return code;
    }
    if (!ps->run.grammar->undefined_p)
    {
        yaep_empty_grammar(ps, ps->run.grammar);
    }
    bool is_class = false;
    while((name =(*read_terminal)(pr, pr->grammar, &code, &is_class)) != NULL)
    {
        if (code < 0)
        {
            yaep_error(ps, YAEP_NEGATIVE_TERM_CODE,
                        "term `%s' has negative code", name);
        }
        symb = symb_find_by_repr(ps, name);
        if (symb != NULL)
        {
            yaep_error(ps, YAEP_REPEATED_TERM_DECL,
                        "repeated declaration of term `%s'", name);
        }
        if (symb_find_by_code(ps, code) != NULL)
        {
            yaep_error(ps, YAEP_REPEATED_TERM_CODE,
                        "repeated code %d in term `%s'", code, name);
        }
        symb = symb_add_terminal(ps, name, code);
        symb->u.terminal.is_class = is_class;
        is_class = false;
    }

    /* Adding error symbol.*/
    if (symb_find_by_repr(ps, TERM_ERROR_NAME) != NULL)
    {
        yaep_error(ps, YAEP_FIXED_NAME_USAGE, "do not use fixed name `%s'", TERM_ERROR_NAME);
    }

    if (symb_find_by_code(ps, TERM_ERROR_CODE) != NULL) abort();

    ps->run.grammar->term_error = symb_add_terminal(ps, TERM_ERROR_NAME, TERM_ERROR_CODE);
    ps->run.grammar->term_error_id = ps->run.grammar->term_error->u.terminal.term_id;
    ps->run.grammar->axiom = ps->run.grammar->end_marker = NULL;

    for (;;)
    {
        lhs = (*read_rule)(pr, pr->grammar, &rhs, &anode, &anode_cost, &transl, &mark, &marks, &aliases);
        if (lhs == NULL) break;

        symb = symb_find_by_repr(ps, lhs);
        if (symb == NULL)
        {
            symb = symb_add_nonterm(ps, lhs);
        }
        else if (symb->is_terminal)
        {
            yaep_error(ps, YAEP_TERM_IN_RULE_LHS,
                        "term `%s' in the left hand side of rule", lhs);
        }
        if (anode == NULL && transl != NULL &&*transl >= 0 && transl[1] >= 0)
        {
            yaep_error(ps, YAEP_INCORRECT_TRANSLATION,
                        "rule for `%s' has incorrect translation", lhs);
        }
        if (anode != NULL && anode_cost < 0)
        {
            yaep_error(ps, YAEP_NEGATIVE_COST,
                        "translation for `%s' has negative cost", lhs);
        }
        if (ps->run.grammar->axiom == NULL)
        {
            /* We made this here becuase we want that the start rule has number 0.*/
            /* Add axiom and end marker.*/
            start = symb;
            ps->run.grammar->axiom = symb_find_by_repr(ps, AXIOM_NAME);
            if (ps->run.grammar->axiom != NULL)
            {
                yaep_error(ps, YAEP_FIXED_NAME_USAGE, "do not use fixed name `%s'", AXIOM_NAME);
            }
            ps->run.grammar->axiom = symb_add_nonterm(ps, AXIOM_NAME);
            ps->run.grammar->end_marker = symb_find_by_repr(ps, END_MARKER_NAME);
            if (ps->run.grammar->end_marker != NULL)
            {
                yaep_error(ps, YAEP_FIXED_NAME_USAGE, "do not use fixed name `%s'", END_MARKER_NAME);
            }
            if (symb_find_by_code(ps, END_MARKER_CODE) != NULL) abort();
            ps->run.grammar->end_marker = symb_add_terminal(ps, END_MARKER_NAME, END_MARKER_CODE);

            /* Add rules for start*/
            rule = rule_new_start(ps, ps->run.grammar->axiom, NULL, 0);
            rule_new_symb_add(ps, symb);
            rule_new_symb_add(ps, ps->run.grammar->end_marker);
            rule_new_stop(ps);
            rule->order[0] = 0;
            rule->trans_len = 1;
        }
        rule = rule_new_start(ps, symb, anode,(anode != NULL ? anode_cost : 0));
        size_t rhs_len = 0;
        while(*rhs != NULL)
        {
            rhs_len++;
            symb = symb_find_by_repr(ps, *rhs);
            if (symb == NULL)
            {
                symb = symb_add_nonterm(ps, *rhs);
            }
            rule_new_symb_add(ps, symb);
            rhs++;
        }
        rule_new_stop(ps);
        // IXML
        rule->mark = mark;
        memcpy(rule->marks, marks, rhs_len);
        for (size_t a = 0; aliases != NULL && a < rhs_len; ++a)
        {
            if (aliases[a] == NULL) continue;
            // Copy the alias into the grammar storage, the caller owns the passed string.
            OS_TOP_ADD_STRING(ps->run.grammar->rulestorage_ptr->rules_os, aliases[a]);
            rule->aliases[a] = (const char*)OS_TOP_BEGIN(ps->run.grammar->rulestorage_ptr->rules_os);
            OS_TOP_FINISH(ps->run.grammar->rulestorage_ptr->rules_os);
        }

        if (transl != NULL)
        {
            for(i = 0;(el = transl[i]) >= 0; i++)
            {
                if (el >= rule->rhs_len)
                {
                    if (el != YAEP_NIL_TRANSLATION_NUMBER)
                    {
                        yaep_error(ps, YAEP_INCORRECT_SYMBOL_NUMBER,
                                   "translation symbol number %d in rule for `%s' is out of range",
                                   el, lhs);
                    }
                    else
                    {
                        rule->trans_len++;
                    }
                }
                else if (rule->order[el] >= 0)
                {
                    yaep_error(ps, YAEP_REPEATED_SYMBOL_NUMBER,
                               "repeated translation symbol number %d in rule for `%s'",
                               el, lhs);
                }
                else
                {
                    rule->order[el] = i;
                    rule->trans_len++;
                }
                assert(i < rule->rhs_len || transl[i] < 0);
            }
        }
    }

    if (ps->run.grammar->axiom == NULL)
    {
        yaep_error(ps, YAEP_NO_RULES, "grammar does not contains rules");
    }

    assert(start != NULL);

    /* Adding axiom : error $eof if it is neccessary.*/
    for(rule = start->u.nonterminal.rules; rule != NULL; rule = rule->lhs_next)
    {
        if (rule->rhs[0] == ps->run.grammar->term_error) break;
    }

    if (rule == NULL)
    {
        rule = rule_new_start(ps, ps->run.grammar->axiom, NULL, 0);
        rule_new_symb_add(ps, ps->run.grammar->term_error);
        rule_new_symb_add(ps, ps->run.grammar->end_marker);
        rule_new_stop(ps);
        rule->trans_len = 0;
        rule->mark = 0;
    }

    check_grammar(ps, strict_p);

    symb_finish_adding_terms(ps);
    set_terminal_classes(ps, class_has_code);

    // Report the rules to the trace (xmq --traceixml=file).
    for(rule = ps->run.grammar->rulestorage_ptr->first_rule; rule != NULL; rule = rule->next)
    {
        if (rule->lhs->repr[0] != '$') trace_rule(ps, rule);
    }

    if (ps->run.verbose)
    {
        /* Print rules.*/
        for(rule = ps->run.grammar->rulestorage_ptr->first_rule; rule != NULL; rule = rule->next)
        {
            if (rule->lhs->repr[0] != '$')
            {
                MemBuffer *mb = new_membuffer();
                rule_print(mb, ps, rule, true);
                debug_mb("ixml.gr=", mb);
                free_membuffer_and_free_content(mb);
            }
        }
        /* Print symbol sets with lookahead.*/
        if (ps->run.debug)
        {
            for(i = 0;(symb = nonterm_get(ps, i)) != NULL; i++)
            {
                MemBuffer *mb = new_membuffer();
                membuffer_printf(mb, "%s%s%s%s%s\n",
                                 symb->repr,
                                 (symb->empty_p ? " CAN_BECOME_EMPTY" : ""),
                                 (symb->is_not_operator ? " NOT_OP" : ""),
                                 (symb->access_p ? "" : " OUPS_NOT_REACHABLE"),
                                 (symb->derivation_p ? "" : " OUPS_NO_TEXT"));
                membuffer_append(mb, "  1st: ");
                print_terminal_bitset(mb, ps, symb->u.nonterminal.first);
                membuffer_append(mb, "\n  2nd: ");
                print_terminal_bitset(mb, ps, symb->u.nonterminal.follow);
                debug_mb("ixml.nt=", mb);
                free_membuffer_and_free_content(mb);
            }
        }
    }

    ps->run.grammar->undefined_p = false;
    return 0;
}

/* The following functions set up parameter which affect parser work
   and return the previous parameter value.*/
int yaep_set_lookahead_level(YaepGrammar *grammar, int level)
{
    int old;

    assert(grammar != NULL);
    old = grammar->lookahead_level;
    grammar->lookahead_level =(level < 0 ? 0 : level > 2 ? 2 : level);
    return old;
}

bool yaep_set_one_parse_flag(YaepGrammar *grammar, bool flag)
{
    assert(grammar != NULL);
    bool old = grammar->one_parse_p;
    grammar->one_parse_p = flag;
    return old;
}

bool yaep_set_cost_flag(YaepGrammar *grammar, bool flag)
{
    assert(grammar != NULL);
    bool old = grammar->cost_p;
    grammar->cost_p = flag;
    return old;
}

bool yaep_set_loops_flag(YaepGrammar *grammar, bool flag)
{
    assert(grammar != NULL);
    bool old = grammar->loops_p;
    grammar->loops_p = flag;
    return old;
}

bool yaep_set_error_recovery_flag(YaepGrammar *grammar, bool flag)
{
    assert(grammar != NULL);
    bool old = grammar->error_recovery_p;
    grammar->error_recovery_p = flag;
    return old;
}

int yaep_set_recovery_match(YaepGrammar *grammar, int n_input)
{
    int old;

    assert(grammar != NULL);
    old = grammar->recovery_token_matches;
    grammar->recovery_token_matches = n_input;
    return old;
}

/* Read the environment variable XMQ_EARLEY_SETTINGS, which turns optimizations of the
   parser on (+name) or off (-name), to measure what they bring, eg
   XMQ_EARLEY_SETTINGS="-goto +lookahead". The settings are separated by spaces or commas,
   a later setting overrides an earlier one. An unknown setting is an error.
   cores:     share the state set cores between sets with the same started dotted rules (default on).
   goto:      jump to the set built before from the same set with the same token and next token,
              instead of building it again (default off). In ixml grammars a set repeats only where
              short constructions repeat at the same distances back (19-23% hits on c.ixml and
              ixml.ixml, 0-2% on long tokens), the time it saves is about what its lookups cost,
              and its cache takes a third of the parser memory. Without cores no set repeats.
   lookahead: after a scan or a completion, drop the new dotted rule when the next token is not
              in its lookahead bitset, ie the rule cannot be completed here (default off).
   stats:     print the statistics of every parse on stderr, see print_earley_stats (default off). */
static void read_earley_settings(YaepParseState *ps)
{
    ps->use_cores = true;
    ps->use_goto = false;
    ps->use_lookahead = false;
    ps->use_stats = false;
    memset(&ps->stats, 0, sizeof(ps->stats));
    ps->stats.t_start = clock();

    const char *settings = getenv("XMQ_EARLEY_SETTINGS");
    if (settings == NULL) return;

    const char *i = settings;
    while (*i)
    {
        if (*i == ' ' || *i == ',')
        {
            i++;
            continue;
        }
        const char *start = i;
        while (*i && *i != ' ' && *i != ',') i++;
        size_t len = i - start;
        bool on = *start == '+';
        bool sign = *start == '+' || *start == '-';
        const char *name = start + 1;
        size_t name_len = len - 1;

        if (sign && name_len == 5 && !strncmp(name, "cores", 5))
        {
            ps->use_cores = on;
        }
        else if (sign && name_len == 4 && !strncmp(name, "goto", 4))
        {
            ps->use_goto = on;
        }
        else if (sign && name_len == 9 && !strncmp(name, "lookahead", 9))
        {
            ps->use_lookahead = on;
        }
        else if (sign && name_len == 5 && !strncmp(name, "stats", 5))
        {
            ps->use_stats = on;
        }
        else
        {
            yaep_error(ps, YAEP_INVALID_EARLEY_SETTING,
                       "XMQ_EARLEY_SETTINGS: unknown setting \"%.*s\", expected +cores, -cores, +goto, -goto, +lookahead, -lookahead, +stats or -stats",
                       (int)len, start);
        }
    }
}

static void yaep_parse_init(YaepParseState *ps, int n_input)
{
    YaepRule*rule;

    init_dotted_rules(ps);
    set_init(ps, n_input);
    core_symb_to_predcomps_init(ps);
#ifdef USE_CORE_SYMB_HASH_TABLE
    {
        int i;
        YaepSymbol*symb;

        for(i = 0;(symb = symb_get(ps, i)) != NULL; i++)
        {
            symb->cached_core_symb_to_predcomps = NULL;
        }
    }
#endif
    for(rule = ps->run.grammar->rulestorage_ptr->first_rule; rule != NULL; rule = rule->next)
    {
        rule->caller_anode = NULL;
    }
    ps->scan_cspcs_size = 1 + ps->run.grammar->max_terminal_classes;
    ps->scan_cspcs = (YaepCoreSymbToPredComps**)malloc(ps->scan_cspcs_size*sizeof(YaepCoreSymbToPredComps*));
    assert(ps->scan_cspcs);
}

static void free_inside_parse_state(YaepParseState *ps)
{
    free(ps->scan_cspcs);
    ps->scan_cspcs = NULL;
    ps->scan_cspcs_size = 0;
    free_core_symb_to_vect_lookup(ps);
    free_sets(ps);
    free_dotted_rules(ps);
}

static size_t memusage(YaepParseState *ps)
{
    size_t sum = 0;

    // Grammar...

    // Symbols, the memory usage for the symbols is static during the parse.
    sum += objstack_memusage(&ps->run.grammar->symbs_ptr->symbs_os);
    sum += vlo_memusage(&ps->run.grammar->symbs_ptr->symbs_vlo);
    sum += vlo_memusage(&ps->run.grammar->symbs_ptr->terminals_vlo);
    sum += vlo_memusage(&ps->run.grammar->symbs_ptr->nonterminals_vlo);
    sum += hash_table_memusage(ps->run.grammar->symbs_ptr->map_repr_to_symb);
    sum += hash_table_memusage(ps->run.grammar->symbs_ptr->map_code_to_symb);

    // Rules, the memory usage is static during the parse.
    sum += objstack_memusage(&ps->run.grammar->rulestorage_ptr->rules_os);

    // Terminal bitsets static.
    sum += objstack_memusage(&ps->run.grammar->term_sets_ptr->terminal_bitset_os);
    sum += vlo_memusage(&ps->run.grammar->term_sets_ptr->terminal_bitset_vlo);
    sum += hash_table_memusage(ps->run.grammar->term_sets_ptr->map_terminal_bitset_to_id);

    // Parse state, increasing during parse.

    sum += objstack_memusage(&ps->set_cores_os);
    sum += objstack_memusage(&ps->set_dotted_rules_os);
    sum += objstack_memusage(&ps->set_parent_dotted_rule_ids_os);
    sum += objstack_memusage(&ps->set_matched_lengths_os);
    sum += objstack_memusage(&ps->sets_os);
    sum += objstack_memusage(&ps->set_term_lookahead_os);
    sum += objstack_memusage(&ps->set_not_checks_os);

    sum += hash_table_memusage(ps->cache_stateset_cores);
    sum += hash_table_memusage(ps->cache_stateset_matched_lengths);
    sum += hash_table_memusage(ps->cache_stateset_core_matched_lengths);
    sum += hash_table_memusage(ps->cache_stateset_term_lookahead);

    sum += vlo_memusage(&ps->dotted_rules_table_vlo);
    sum += objstack_memusage(&ps->dotted_rules_os);
    sum += vlo_memusage(&ps->dotted_rule_matched_length_vec_vlo);
    sum += objstack_memusage(&ps->core_symb_to_predcomps_os);
    sum += vlo_memusage(&ps->new_core_symb_to_predcomps_vlo);
    sum += objstack_memusage(&ps->vect_ids_os);

#ifdef USE_CORE_SYMB_HASH_TABLE
    sum += hash_table_memusage(ps->map_core_symb_to_predcomps);
#else
    sum += vlo_memusage(&ps->core_symb_table_vlo);
    sum += objstack_memusage(&ps->core_symb_tab_rows);
#endif

    sum += hash_table_memusage(ps->map_transition_to_coresymbvect);
    sum += hash_table_memusage(ps->map_reduce_to_coresymbvect);
    sum += objstack_memusage(&ps->recovery_state_tail_sets);
    sum += vlo_memusage(&ps->original_state_set_tail_stack);
    sum += vlo_memusage(&ps->vlo_array);
    sum += hash_table_memusage(ps->set_of_reserved_memory);
    sum += vlo_memusage(&ps->tnodes_vlo);
    sum += hash_table_memusage(ps->map_node_to_visit);
    sum += objstack_memusage(&ps->node_visits_os);
    sum += vlo_memusage(&ps->recovery_state_stack);
    sum += objstack_memusage(&ps->parse_state_os);
    sum += hash_table_memusage(ps->map_rule_orig_statesetind_to_internalstate);

    return sum;
}

/* The following function reads all input tokens.*/
static void read_input(YaepParseState *ps)
{
    int code;
    void *attr;

    while((code = ps->run.read_token((YaepParseRun*)ps, &attr)) >= 0)
    {
        tok_add(ps, code, attr);
    }

    tok_add(ps, END_MARKER_CODE, NULL);
}

/* Add predicted (derived) not yet started dotted_rules which is formed from
   given start dotted_rule DOTTED_RULE with matched_length DIST by reducing symbol
   which can derivate empty string and which is placed after dot in
   given dotted_rule. */
static void complete_empty_nonterminals_in_rule(YaepParseState *ps,
                                                YaepDottedRule *dotted_rule,
                                                int dotted_rule_parent_id,
                                                bool only_nots)
{
    YaepRule *rule = dotted_rule->rule;
    int dyn_lookahead_context = dotted_rule->dyn_lookahead_context;

    for(int j = dotted_rule->dot_j; ; ++j)
    {
        if (!rule->rhs[j]) break;
        if (rule->rhs[j]->empty_p)
        {
            if (!only_nots)
            {
                YaepDottedRule *new_dotted_rule = create_dotted_rule(ps, rule, j+1, dyn_lookahead_context);
                set_add_dotted_rule_with_parent(ps, new_dotted_rule, dotted_rule_parent_id, "complete empty");
            }
        }
        else if (rule->rhs[j]->is_not_operator)
        {
            if (blocked_by_lookahead(ps, dotted_rule, rule->rhs[j], 1-only_nots, "lookahead1"))
            {
                break;
            }
            else
            {
                YaepDottedRule *new_dotted_rule = create_dotted_rule(ps, rule, j+1, dyn_lookahead_context);
                set_add_dotted_rule_with_parent(ps, new_dotted_rule, dotted_rule_parent_id, "complete lookahead ok pre");
            }
        }
        else if (rule->rhs[j]->not_empty_p && nullable_here(ps, rule->rhs[j], 1-only_nots))
        {
            // A nonterminal that derives the empty string through not operators
            // that do not block here, e.g. G = 'a' | !'x'.
            YaepDottedRule *new_dotted_rule = create_dotted_rule(ps, rule, j+1, dyn_lookahead_context);
            set_add_dotted_rule_with_parent(ps, new_dotted_rule, dotted_rule_parent_id, "complete not empty");
        }
        else
        {
            break;
        }
    }
}

static int mmin(int a, int b)
{
    if (a <= b) return a;
    return b;
}

static bool blocked_by_lookahead(YaepParseState *ps, YaepDottedRule *dotted_rule, YaepSymbol *symb, int n, const char *info)
{
    // Some empty rules encode a purpose in their names.
    // We have +"howdy" which becomes a rule |+howdy for insertions and
    // we have !"chapter" which becaomes a rule |!Schapter for not lookups if strings.
    // we have !!"chapter" which becomes a rule |?Schapter for required lookups if strings.
    // and ![L] which becomes |!CL for charsets
    // and ![Ls;'_-'] which becomes |![Ls;'_-']
    // and !#41 which becomes |!SA

    if (!symb) return false;
    if (!symb->is_not_operator) return false;

    // The rule is a NOT lookup rule that can potentially block the completion of this empty rule if the matching lookahead exists.
    bool is_blocked = has_lookahead(ps, symb, n);

    if (ps->run.debug)
    {
        MemBuffer *mb = new_membuffer();
        int tok_i = ps->tok_i+n;
        membuffer_printf(mb, "@%d NOT operator %s ", ps->tok_i, symb->repr);
        membuffer_printf(mb, "%s", info);
        if (is_blocked)
        {
            membuffer_printf(mb, " blocked: ");
        }
        else
        {
            membuffer_printf(mb, " ok ");
        }
        int to = mmin(ps->input_len, tok_i+strlen(symb->repr));
        for (int i = tok_i; i < to; ++i)
        {
            membuffer_printf(mb, "%s ", ps->input[i].symb->hr);
        }
        membuffer_append_null(mb);

        yaep_trace(ps, mb->buffer_);
        debug_step_blocked(ps, dotted_rule, 0, 0);

        free_membuffer_and_free_content(mb);
    }


    return is_blocked;
}

/** Match the rule (or terminal) s of a not operator !name at input position p.
    Each alternative of the rule is a fixed sequence of characters (ixml.c
    checks this), a charset (a class terminal) matches one character that is a member.
    Returns the position after the first alternative that matches or -1. */
static int match_not_rule(YaepParseState *ps, YaepSymbol *s, int p, int depth)
{
    if (depth > 64 || p >= ps->input_len) return -1;
    YaepSymbol *next = ps->input[p].symb;
    if (!strcmp(next->hr, "$eof")) return -1;
    if (s->is_terminal && s->u.terminal.is_class)
    {
        return terminal_bitset_test(ps, next->u.terminal.match, s->u.terminal.term_id) ? p+1 : -1;
    }
    if (s->is_terminal) return next->u.terminal.code == s->u.terminal.code ? p+1 : -1;
    for (YaepRule *r = s->u.nonterminal.rules; r != NULL; r = r->lhs_next)
    {
        int q = p;
        for (int j = 0; j < r->rhs_len && q >= 0; ++j) q = match_not_rule(ps, r->rhs[j], q, depth+1);
        if (q >= 0) return q;
    }
    return -1;
}

/* Does the not operator symb match the input n tokens after the current token?
   While a new core is expanded the checks are recorded, see YaepNotCheck. */
static bool has_lookahead(YaepParseState *ps, YaepSymbol *symb, int n)
{
    bool matched = has_lookahead_in_input(ps, symb, n);
    if (!ps->recording_not_checks) return matched;
    for (int i = 0; i < ps->num_recorded_not_checks; i++)
    {
        YaepNotCheck *c = &ps->recorded_not_checks[i];
        if (c->symb == symb && c->n == n) return matched;
    }
    if (ps->num_recorded_not_checks == ps->recorded_not_checks_size)
    {
        ps->recorded_not_checks_size = ps->recorded_not_checks_size ? 2*ps->recorded_not_checks_size : 16;
        ps->recorded_not_checks = (YaepNotCheck*)realloc(ps->recorded_not_checks,
                                                         ps->recorded_not_checks_size*sizeof(YaepNotCheck));
        assert(ps->recorded_not_checks);
    }
    YaepNotCheck *c = &ps->recorded_not_checks[ps->num_recorded_not_checks++];
    c->symb = symb;
    c->n = n;
    c->matched = matched;
    return matched;
}

/* Do the not operator checks of the core give the same results at the current position? */
static bool not_checks_match(YaepParseState *ps, YaepStateSetCore *core)
{
    for (int i = 0; i < core->num_not_checks; i++)
    {
        YaepNotCheck *c = &core->not_checks[i];
        if (has_lookahead_in_input(ps, c->symb, c->n) != c->matched) return false;
    }
    return true;
}

static bool has_lookahead_in_input(YaepParseState *ps, YaepSymbol *symb, int n)
{
    ps->not_check_made = true;
    ps->stats.not_checks++;
    assert(symb->repr[0]== '|');
    assert(symb->repr[1]== '!');
    // A string |!S..., a charset |![...], an exclusion charset |!~[...] or
    // a rule |!Nname that matches exactly one character (checked by ixml.c).
    assert(symb->repr[2]== 'S' || symb->repr[2]== '[' || symb->repr[2]== '~' || symb->repr[2]== 'N');

    int p = ps->tok_i+n;

    // End of buffer immediately returns no lookahead match.
    if (p >= ps->input_len) return false;
    // The last token is $eof returs no lookahead match.
    if (!strcmp(ps->input[p].symb->hr, "$eof")) return false;

    char type = symb->repr[2];
    if (type == 'S')
    {
        // Start scanning utf8 characters after the S: |!S...
        const char *u = symb->repr+3;
        const char *stop = symb->repr+strlen(symb->repr);
        for (int i = p; i < ps->input_len && u < stop; ++i)
        {
            YaepSymbol *next = ps->input[i].symb;
            if (!strcmp(next->hr, "$eof")) return false;
            int unc = 0;
            size_t len = 0;
            bool ok = decode_utf8(u, stop, &unc, &len);
            if (!ok)
            {
                fprintf(stderr, "Illegal utf8 encoding in not lookahead >%s<\n", symb->repr);
                exit(1);
            }
            if (next->u.terminal.code != unc)
            {
                // There is a mismatch between the lookahead and the actual content.
                // We can stop early and report failed lookahead.
                return false;
            }
            // Jump to the next character in the lookahead string.
            u += len;
        }
        // All characters matched the lookahead!
        return true;
    }

    // Charset lookahead (a class terminal), or a rule of one character or a fixed sequence.
    YaepSymbol *ys = symb_find_by_repr(ps, symb->repr + (type == 'N' ? 3 : 2));
    if (!ys) return false;
    return match_not_rule(ps, ys, p, 0) >= 0;
}

/* Can the symbol derive the empty string at the current position, given that the
   not operators it contains are tested against the input n tokens ahead?
   E.g. G = 'a' | !'x'. can be empty unless the next token is x. */
static bool nullable_here(YaepParseState *ps, YaepSymbol *symb, int n)
{
    if (symb->empty_p) return true;
    if (symb->is_not_operator) return !has_lookahead(ps, symb, n);
    if (symb->is_terminal || !symb->not_empty_p || symb->not_empty_visiting) return false;
    symb->not_empty_visiting = true;
    bool ok = false;
    for (YaepRule *r = symb->u.nonterminal.rules; r != NULL && !ok; r = r->lhs_next)
    {
        ok = true;
        for (int j = 0; j < r->rhs_len && ok; j++)
        {
            ok = nullable_here(ps, r->rhs[j], n);
        }
    }
    symb->not_empty_visiting = false;
    return ok;
}

/* The following function adds the rest(predicted not-yet-started) dotted_rules to the
   new set and and forms triples(set_core, symbol, indexes) for
   further fast search of start dotted_rules from given core by
   transition on given symbol(see comment for abstract data `core_symb_to_predcomps'). */
static void expand_new_set(YaepParseState *ps)
{
    YaepSymbol *symb;
    YaepCoreSymbToPredComps *core_symb_to_predcomps;

    // Record the not operator checks, the expansion depends on the input only through them.
    ps->recording_not_checks = true;
    ps->num_recorded_not_checks = 0;

    /* Look for dotted rules that can be progressed because the next non-terminal
       can be empty. I.e. we can complete the E immediately.
       S = E, 'a'.
       E = .
    */
    for (int leading_rule_index = 0;
         leading_rule_index < ps->new_num_leading_dotted_rules;
         leading_rule_index++)
    {
        YaepDottedRule *dotted_rule = ps->new_dotted_rules[leading_rule_index];
        complete_empty_nonterminals_in_rule(ps,
                                            dotted_rule,
                                            leading_rule_index,
                                            false);
    }

    for (int rule_index_in_core = 0;
         rule_index_in_core < ps->new_core->num_dotted_rules;
         rule_index_in_core++)
    {
        YaepDottedRule *dotted_rule = ps->new_dotted_rules[rule_index_in_core];

        // Check that there is a symbol after the dot!
        if (dotted_rule->dot_j < dotted_rule->rule->rhs_len)
        {
            // Yes.
            symb = dotted_rule->rule->rhs[dotted_rule->dot_j];
            core_symb_to_predcomps = core_symb_to_predcomps_find(ps, ps->new_core, symb);

            if (core_symb_to_predcomps)
            {
                //yaep_trace(ps, "re-using cspc%d[c%d %s]", core_symb_to_predcomps->id, ps->new_core->id, symb->hr);
            }
            else
            {
                // No vector found for this core+symb combo.
                // Add a new vector.
                core_symb_to_predcomps = core_symb_to_predcomps_new(ps, ps->new_core, symb);
                yaep_trace(ps, "new cspc%d [c%d %s]", core_symb_to_predcomps->id, ps->new_core->id, symb->hr);

                if (!symb->is_terminal)
                {
                    for (YaepRule *r = symb->u.nonterminal.rules; r != NULL; r = r->lhs_next)
                    {
                        YaepDottedRule *new_dotted_rule = create_dotted_rule(ps, r, 0, 0);
                        char buf[128];
                        snprintf(buf, 128, "d%d@%d predicts %s", dotted_rule->id, dotted_rule->dot_j, r->lhs->hr);
                        set_add_dotted_rule_no_match_yet(ps, new_dotted_rule, buf);
                    }
                }
            }
            // Add a prediction to the core+symb lookup that points to this dotted rule.
            // I.e. when we reach a certain symbol within this core, the we just find
            // a vector using the core+symb lookup. This vector stores all predicted dotted_rules
            // that should be added for further parsing.
            core_symb_to_predcomps_add_predict(ps, core_symb_to_predcomps, rule_index_in_core);

            // The non-terminal can be empty and this is a not-yet added dotted_rule.
            if (symb->empty_p && rule_index_in_core >= ps->new_core->num_all_matched_lengths)
            {
                int first = 1; //ps->new_set->id == 0 ? 0 : 1;
                if (!blocked_by_lookahead(ps, dotted_rule, dotted_rule->rule->rhs[dotted_rule->dot_j], first, "lookahead2a"))
                {
                    YaepDottedRule *nnnew_dotted_rule = create_dotted_rule(ps,
                                                                           dotted_rule->rule,
                                                                           dotted_rule->dot_j+1,
                                                                           0);
                    //  "complete_empty_rule_gurka");
                    // Add new rule to be handled in next loop iteration.
                    yaep_trace(ps, "complete empty rule %s", dotted_rule->rule->lhs->hr);
                    set_add_dotted_rule_no_match_yet(ps, nnnew_dotted_rule, "complete empty rule");
                }
            }
            if (symb->is_not_operator && rule_index_in_core >= ps->new_core->num_all_matched_lengths)
            {
                int first = ps->new_set->id == 0 ? 0 : 1;
                if (!blocked_by_lookahead(ps, dotted_rule, dotted_rule->rule->rhs[dotted_rule->dot_j], first, "lookahead2b"))
                {
                    YaepDottedRule *new_dotted_rule = create_dotted_rule(ps,
                                                                         dotted_rule->rule,
                                                                         dotted_rule->dot_j+1,
                                                                         0);
                    //"complete_lookahead_ok");
                    yaep_trace(ps, "complete lookahead ok");
                    set_add_dotted_rule_no_match_yet(ps, new_dotted_rule, "complete lookahead ok");
                }
            }
            if (!symb->empty_p && symb->not_empty_p && rule_index_in_core >= ps->new_core->num_all_matched_lengths)
            {
                int first = ps->new_set->id == 0 ? 0 : 1;
                if (nullable_here(ps, symb, first))
                {
                    YaepDottedRule *new_dotted_rule = create_dotted_rule(ps,
                                                                         dotted_rule->rule,
                                                                         dotted_rule->dot_j+1,
                                                                         0);
                    yaep_trace(ps, "complete not empty");
                    set_add_dotted_rule_no_match_yet(ps, new_dotted_rule, "complete not empty");
                }
            }
        }
    }

    for (int rule_index_in_core = 0;
         rule_index_in_core < ps->new_core->num_dotted_rules;
         rule_index_in_core++)
    {
        YaepDottedRule *dotted_rule = ps->new_dotted_rules[rule_index_in_core];

        // Is this dotted_rule complete? I.e. the dot is at its rightmost position?
        if (dotted_rule->dot_j != dotted_rule->rule->rhs_len) continue;

        // Yes, all rhs elements have been completed/scanned.
        symb = dotted_rule->rule->lhs;

        core_symb_to_predcomps = core_symb_to_predcomps_find(ps, ps->new_core, symb);
        if (core_symb_to_predcomps == NULL)
        {
            core_symb_to_predcomps = core_symb_to_predcomps_new(ps, ps->new_core, symb);
            yaep_trace(ps, "new cspc%d [c%d %s]", core_symb_to_predcomps->id, ps->new_core->id, symb->hr);
        }
        core_symb_to_predcomps_add_complete(ps, core_symb_to_predcomps, rule_index_in_core);
    }

    if (ps->run.grammar->lookahead_level > 1)
    {
        YaepDottedRule *new_dotted_rule, *shifted_dotted_rule;
        terminal_bitset_t *dyn_lookahead_context_set;
        int dyn_lookahead_context, j;
        bool changed_p;

        /* Now we have incorrect initial dotted_rules because their dyn_lookahead_context is not correct. */
        dyn_lookahead_context_set = terminal_bitset_create(ps);
        do
        {
            changed_p = false;
            for(int new_rule_index_in_core = ps->new_core->num_all_matched_lengths;
                new_rule_index_in_core < ps->new_core->num_dotted_rules;
                new_rule_index_in_core++)
            {
                terminal_bitset_clear(ps, dyn_lookahead_context_set);
                new_dotted_rule = ps->new_dotted_rules[new_rule_index_in_core];

                core_symb_to_predcomps = core_symb_to_predcomps_find(ps, ps->new_core, new_dotted_rule->rule->lhs);

                for (j = 0; j < core_symb_to_predcomps->predictions.len; j++)
                {
                    int rule_index_in_core = core_symb_to_predcomps->predictions.ids[j];
                    YaepDottedRule *dotted_rule = ps->new_dotted_rules[rule_index_in_core];
                    shifted_dotted_rule = create_dotted_rule(ps,
                                                             dotted_rule->rule,
                                                             dotted_rule->dot_j+1,
                                                             dotted_rule->dyn_lookahead_context);
                    //                                                             "expand_enss3");
                    terminal_bitset_or(ps, dyn_lookahead_context_set, shifted_dotted_rule->lookahead);
                }
                dyn_lookahead_context = terminal_bitset_insert(ps, dyn_lookahead_context_set);
                if (dyn_lookahead_context >= 0)
                {
                    dyn_lookahead_context_set = terminal_bitset_create(ps);
                }
                else
                {
                    dyn_lookahead_context = -dyn_lookahead_context - 1;
                }
                YaepDottedRule *dotted_rule = create_dotted_rule(ps,
                                                                 new_dotted_rule->rule,
                                                                 new_dotted_rule->dot_j,
                                                                 dyn_lookahead_context);
                // "expand_enss4");

                if (dotted_rule != new_dotted_rule)
                {
                    ps->new_dotted_rules[new_rule_index_in_core] = dotted_rule;
                    changed_p = true;
                }
            }
        }
        while(changed_p);
    }

    ps->recording_not_checks = false;
    if (ps->num_recorded_not_checks > 0)
    {
        OS_TOP_ADD_MEMORY(ps->set_not_checks_os, ps->recorded_not_checks,
                          ps->num_recorded_not_checks*sizeof(YaepNotCheck));
        ps->new_core->not_checks = (YaepNotCheck*)OS_TOP_BEGIN(ps->set_not_checks_os);
        ps->new_core->num_not_checks = ps->num_recorded_not_checks;
        OS_TOP_FINISH(ps->set_not_checks_os);
    }

    set_new_core_stop(ps);
    core_symb_to_predcomps_new_all_stop(ps);
}

static void build_start_set(YaepParseState *ps)
{
    int dyn_lookahead_context = 0;

    prepare_for_leading_dotted_rules(ps);

    if (ps->run.grammar->lookahead_level > 1)
    {
        terminal_bitset_t *empty_dyn_lookahead_context_set = terminal_bitset_create(ps);
        terminal_bitset_clear(ps, empty_dyn_lookahead_context_set);
        dyn_lookahead_context = terminal_bitset_insert(ps, empty_dyn_lookahead_context_set);

        /* Empty dyn_lookahead_context in the table has always number zero. */
        assert(dyn_lookahead_context == 0);
    }

    for (YaepRule *rule = ps->run.grammar->axiom->u.nonterminal.rules; rule != NULL; rule = rule->lhs_next)
    {
        YaepDottedRule *new_dotted_rule = create_dotted_rule(ps, rule, 0, dyn_lookahead_context);
        set_add_dotted_rule_with_matched_length(ps, new_dotted_rule, 0, "axiom");
    }

    bool core_added = convert_leading_dotted_rules_into_new_set(ps);
    assert(core_added);

    expand_new_set(ps);
    ps->state_sets[0] = ps->new_set;
}

static int lookup_matched_length(YaepParseState *ps, YaepStateSet *set, int rule_index_in_core)
{
    if (rule_index_in_core >= set->core->num_all_matched_lengths)
    {
        return 0;
    }
    if (rule_index_in_core < set->core->num_started_dotted_rules)
    {
        return set->matched_lengths[rule_index_in_core];
    }
    return set->matched_lengths[set->core->to_parent_rule_index[rule_index_in_core]];
}

static void trace_lookahead_predicts_no_match(YaepParseState *ps, int lookahead_term_id, YaepDottedRule *new_dotted_rule, const  char *info)
{
    MemBuffer *mb = new_membuffer();
    YaepSymbol *symb = symb_find_by_term_id(ps, lookahead_term_id);
    const char *hr = symb ? symb->hr : "?";
    membuffer_printf(mb, "look bitset %s (%d) %s blocked by ", info, lookahead_term_id, hr);
    print_dotted_rule(mb, ps, ps->state_set_k+1, new_dotted_rule, 0, 0);
    membuffer_append(mb, "\n");
}

void try_eat_token(const char *why, YaepParseState *ps, YaepStateSet *set,
                   YaepDottedRule *dotted_rule, int rule_index_in_core,
                   int lookahead_term_id, int local_lookahead_level,
                   int add_matched_length);

void try_eat_token(const char *why, YaepParseState *ps, YaepStateSet *set,
                   YaepDottedRule *dotted_rule, int rule_index_in_core,
                   int lookahead_term_id, int local_lookahead_level,
                   int add_matched_length)
{
    YaepDottedRule *new_dotted_rule = create_dotted_rule(ps,
                                                         dotted_rule->rule, dotted_rule->dot_j + 1,
                                                         dotted_rule->dyn_lookahead_context);
    if (add_matched_length == 1) ps->stats.scans++;
    else ps->stats.completions++;
    if (ps->use_lookahead && local_lookahead_level != 0 &&
        !terminal_bitset_intersects(ps, new_dotted_rule->lookahead, term_get(ps, lookahead_term_id)->u.terminal.match) &&
        !terminal_bitset_test(ps, new_dotted_rule->lookahead, ps->run.grammar->term_error_id))
    {
        // Lookahead predicted no-match. Stop here.
        ps->stats.lookahead_dropped++;
        return;
    }

    int matched_length = lookup_matched_length(ps, set, rule_index_in_core);
    matched_length += add_matched_length;

    // This combo dotted_rule + matched_length did not already exist, lets add it.
    // But first test if there is a not lookahead that blocks....
    if (!blocked_by_lookahead(ps, new_dotted_rule, new_dotted_rule->rule->rhs[new_dotted_rule->dot_j], 1, why))
    {
        if (!dotted_rule_matched_length_test_and_set(ps, new_dotted_rule, matched_length))
        {
            set_add_dotted_rule_with_matched_length(ps, new_dotted_rule, matched_length, why);
        }
        else
        {
            ps->stats.leading_duplicates++;
        }
    }
}

void check_predicted_dotted_rules(YaepParseState *ps,
                                  YaepStateSet *set,
                                  YaepVect *predictions,
                                  int lookahead_term_id,
                                  int local_lookahead_level)
{
    for (int i = 0; i < predictions->len; i++)
    {
        int rule_index_in_core = predictions->ids[i];
        YaepDottedRule *dotted_rule = set->core->dotted_rules[rule_index_in_core];
        try_eat_token("scan", ps, set, dotted_rule, rule_index_in_core, lookahead_term_id, local_lookahead_level, 1);
    }
}

void check_leading_dotted_rules(YaepParseState *ps, YaepStateSet *set, int lookahead_term_id, int local_lookahead_level)
{
    for (int i = 0; i < ps->new_num_leading_dotted_rules; i++)
    {
        YaepDottedRule *new_dotted_rule = ps->new_dotted_rules[i];
        bool completed = new_dotted_rule->empty_tail_p;

        if (!completed)
        {
            // The tail can contain not operators mixed with symbols that can derive
            // the empty string, e.g. ID = 'x' . 'y'*, !'z'. Since the empty symbols
            // consume nothing, all not operators test the same next token.
            // The rule is completed if we reach the end of the rule and no not operator blocks.
            bool found_not = false;
            YaepSymbol **symb_ptr = &new_dotted_rule->rule->rhs[new_dotted_rule->dot_j];
            YaepSymbol *sym;
            for (; (sym = *symb_ptr) != NULL; symb_ptr++)
            {
                if (sym->is_not_operator)
                {
                    found_not = true;
                    if (blocked_by_lookahead(ps, new_dotted_rule, sym, 1, "lookaheadbanan")) break;
                }
                else if (sym->not_empty_p && !sym->empty_p)
                {
                    found_not = true;
                    if (!nullable_here(ps, sym, 1)) break;
                }
                else if (!sym->empty_p)
                {
                    break;
                }
            }
            if (found_not && sym == NULL) completed = true;
        }

        // Note that empty_tail_p is both true if you reached the end of the rule
        // and if the rule can derive the empty string from the dot.
        if (completed)
        {
            /* All tail in new sitiation may derivate empty string so
               make reduce and add new dotted_rules. */
            int new_matched_length = ps->new_matched_lengths[i];
            int place = ps->state_set_k + 1 - new_matched_length;
            YaepStateSet *prev_set = ps->state_sets[place];
            YaepCoreSymbToPredComps *prev_core_symb_to_predcomps = core_symb_to_predcomps_find(ps, prev_set->core, new_dotted_rule->rule->lhs);
            if (prev_core_symb_to_predcomps == NULL)
            {
                assert(new_dotted_rule->rule->lhs == ps->run.grammar->axiom);
                continue;
            }
            for (int j = 0; j < prev_core_symb_to_predcomps->predictions.len; j++)
            {
                int rule_index_in_core = prev_core_symb_to_predcomps->predictions.ids[j];
                YaepDottedRule *dotted_rule = prev_set->core->dotted_rules[rule_index_in_core];
                try_eat_token("complete", ps, prev_set, dotted_rule, rule_index_in_core, lookahead_term_id, local_lookahead_level, new_matched_length);
            }
        }
    }
}

/* The following function predicts a new state set by shifting dotted_rules
   of SET given in CORE_SYMB_TO_PREDCOMPS with given lookahead terminal number.
   If the number is negative, we ignore lookahead at all. */
static void complete_and_predict_new_state_set(YaepParseState *ps,
                                               YaepStateSet *set,
                                               YaepCoreSymbToPredComps **scan_cspcs,
                                               int num_scan_cspcs,
                                               YaepSymbol *THE_TERMINAL,
                                               YaepSymbol *NEXT_TERMINAL)
{
    int lookahead_term_id = NEXT_TERMINAL?NEXT_TERMINAL->u.terminal.term_id:-1;
    int local_lookahead_level = (lookahead_term_id < 0 ? 0 : ps->run.grammar->lookahead_level);

    prepare_for_leading_dotted_rules(ps);

    clear_dotted_rule_matched_length_set(ps);

    // Scan the dotted rules waiting for the terminal and those waiting for its classes.
    // A dotted rule waits for one symbol, so the vectors have no dotted rule in common.
    for (int i = 0; i < num_scan_cspcs; i++)
    {
        check_predicted_dotted_rules(ps, set, &scan_cspcs[i]->predictions, lookahead_term_id, local_lookahead_level);
    }
    check_leading_dotted_rules(ps, set, lookahead_term_id, local_lookahead_level);

    bool core_added = convert_leading_dotted_rules_into_new_set(ps);

    if (core_added)
    {
        expand_new_set(ps);
        // The error token of the error recovery is scanned without an input terminal.
        ps->new_core->term = THE_TERMINAL != NULL ? THE_TERMINAL : scan_cspcs[0]->symb;
    }
}

/* Find the core+symbol vectors of the dotted rules in CORE that scan the input terminal
   TERM: those waiting for TERM itself and those waiting for one of its classes. They are
   stored in ps->scan_cspcs, the function returns how many there are. */
static int find_scan_cspcs(YaepParseState *ps, YaepStateSetCore *core, YaepSymbol *term)
{
    int n = 0;
    YaepCoreSymbToPredComps *c = core_symb_to_predcomps_find(ps, core, term);
    if (c != NULL) ps->scan_cspcs[n++] = c;
    for (int i = 0; i < term->u.terminal.num_classes; i++)
    {
        ps->stats.class_lookups++;
        c = core_symb_to_predcomps_find(ps, core, term->u.terminal.classes[i]);
        if (c == NULL) continue;
        ps->stats.class_hits++;
        assert(n < ps->scan_cspcs_size);
        ps->scan_cspcs[n++] = c;
    }
    return n;
}

/* This page contains error recovery code.  This code finds minimal
   cost error recovery.  The cost of error recovery is number of
   tokens ignored by error recovery.  The error recovery is successful
   when we match at least RECOVERY_TOKEN_MATCHES tokens.*/

/* The following function may be called if you know that state set has
   original sets upto LAST element(including it).  Such call can
   decrease number of restored sets.*/
static void set_original_set_bound(YaepParseState *ps, int last)
{
    assert(last >= 0 && last <= ps->recovery_start_set_k
            && ps->original_last_state_set_el <= ps->recovery_start_set_k);
    ps->original_last_state_set_el = last;
}

/* The following function guarantees that original state set tail sets
   starting with state_set_k(including the state) is saved.  The function
   should be called after any decreasing state_set_k with subsequent
   writing to state set [state_set_k]. */
static void save_original_sets(YaepParseState *ps)
{
    int length, curr_pl;

    assert(ps->state_set_k >= 0 && ps->original_last_state_set_el <= ps->recovery_start_set_k);
    length = VLO_LENGTH(ps->original_state_set_tail_stack) / sizeof(YaepStateSet*);

    for(curr_pl = ps->recovery_start_set_k - length; curr_pl >= ps->state_set_k; curr_pl--)
    {
        VLO_ADD_MEMORY(ps->original_state_set_tail_stack, &ps->state_sets[curr_pl],
                        sizeof(YaepStateSet*));

        if (ps->run.debug)
        {
            fprintf(stderr, "++++Save original set=%d\n", curr_pl);
            /*print_state_set(ps,
                            stderr,
                            ps->state_sets[curr_pl],
                            curr_pl);*/
            fprintf(stderr, "\n");
        }

    }
    ps->original_last_state_set_el = ps->state_set_k - 1;
}

/* If it is necessary, the following function restores original pl
   part with states in range [0, last_state_set_el]. */
static void restore_original_sets(YaepParseState *ps, int last_state_set_el)
{
    assert(last_state_set_el <= ps->recovery_start_set_k
            && ps->original_last_state_set_el <= ps->recovery_start_set_k);
    if (ps->original_last_state_set_el >= last_state_set_el)
    {
        ps->original_last_state_set_el = last_state_set_el;
        return;
    }
    for(;;)
    {
        ps->original_last_state_set_el++;
        ps->state_sets[ps->original_last_state_set_el]
            =((YaepStateSet**) VLO_BEGIN(ps->original_state_set_tail_stack))
            [ps->recovery_start_set_k - ps->original_last_state_set_el];

        if (ps->run.debug)
        {
            fprintf(stderr, "++++++Restore original set=%d\n", ps->original_last_state_set_el);
            /*print_state_set(ps, stderr, ps->state_sets[ps->original_last_state_set_el], ps->original_last_state_set_el);*/
            fprintf(stderr, "\n");
        }

        if (ps->original_last_state_set_el >= last_state_set_el)
            break;
    }
}

/* The following function looking backward in state set starting with element
   START_STATE_SET_EL and returns state set element which refers set with dotted_rule
   containing `. error'.  START_STATE_SET_EL should be non negative.
   Remember that zero state set set contains `.error' because we added such
   rule if it is necessary.  The function returns number of terminals
  (not taking error into account) on path(result, start_state_set_set].*/
static int find_error_state_set_set(YaepParseState *ps, int start_state_set_set, int*cost)
{
    int curr_pl;

    assert(start_state_set_set >= 0);
   *cost = 0;
    for(curr_pl = start_state_set_set; curr_pl >= 0; curr_pl--)
        if (core_symb_to_predcomps_find(ps, ps->state_sets[curr_pl]->core, ps->run.grammar->term_error) != NULL)
            break;
        else if (ps->state_sets[curr_pl]->core->term != ps->run.grammar->term_error)
           (*cost)++;
    assert(curr_pl >= 0);
    return curr_pl;
}

/* The following function creates and returns new error recovery state
   with charcteristics(LAST_ORIGINAL_STATE_SET_EL, BACKWARD_MOVE_COST,
   state_set_k, tok_i). */
static YaepRecoveryState new_recovery_state(YaepParseState *ps, int last_original_state_set_el, int backward_move_cost)
{
    YaepRecoveryState state;
    int i;

    assert(backward_move_cost >= 0);

    if (ps->run.debug)
    {
        fprintf(stderr, "++++Creating recovery state: original set=%d, tok=%d, ",
                last_original_state_set_el, ps->tok_i);
        // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
        fprintf(stderr, "\n");
    }

    state.last_original_state_set_el = last_original_state_set_el;
    state.state_set_tail_length = ps->state_set_k - last_original_state_set_el;
    assert(state.state_set_tail_length >= 0);
    for(i = last_original_state_set_el + 1; i <= ps->state_set_k; i++)
    {
        OS_TOP_ADD_MEMORY(ps->recovery_state_tail_sets, &ps->state_sets[i], sizeof(ps->state_sets[i]));

        if (ps->run.debug)
        {
            fprintf(stderr, "++++++Saving set=%d\n", i);
            /*print_state_set(ps, stderr, ps->state_sets[i], i);*/
            fprintf(stderr, "\n");
        }

    }
    state.state_set_tail =(YaepStateSet**) OS_TOP_BEGIN(ps->recovery_state_tail_sets);
    OS_TOP_FINISH(ps->recovery_state_tail_sets);
    state.start_tok = ps->tok_i;
    state.backward_move_cost = backward_move_cost;
    return state;
}

/* The following function creates new error recovery state and pushes
   it on the states stack top. */
static void push_recovery_state(YaepParseState *ps, int last_original_state_set_el, int backward_move_cost)
{
    YaepRecoveryState state;

    state = new_recovery_state(ps, last_original_state_set_el, backward_move_cost);

    if (ps->run.debug)
    {
        fprintf(stderr, "++++Push recovery state: original set=%d, tok=%d, ",
                 last_original_state_set_el, ps->tok_i);
        // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
        fprintf(stderr, "\n");
    }

    VLO_ADD_MEMORY(ps->recovery_state_stack, &state, sizeof(state));
}

/* The following function sets up parser state(pl, state_set_k, ps->tok_i)
   according to error recovery STATE. */
static void set_recovery_state(YaepParseState *ps, YaepRecoveryState*state)
{
    int i;

    ps->tok_i = state->start_tok;
    restore_original_sets(ps, state->last_original_state_set_el);
    ps->state_set_k = state->last_original_state_set_el;

    if (ps->run.debug)
    {
        fprintf(stderr, "++++Set recovery state: set=%d, tok=%d, ",
                 ps->state_set_k, ps->tok_i);
        // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
        fprintf(stderr, "\n");
    }

    for(i = 0; i < state->state_set_tail_length; i++)
    {
        ps->state_sets[++ps->state_set_k] = state->state_set_tail[i];

        if (ps->run.debug)
        {
            fprintf(stderr, "++++++Add saved set=%d\n", ps->state_set_k);
            /*print_state_set(ps, stderr, ps->state_sets[ps->state_set_k], ps->state_set_k);*/
            fprintf(stderr, "\n");
        }

    }
}

/* The following function pops the top error recovery state from
   states stack.  The current parser state will be setup according to
   the state. */
static YaepRecoveryState pop_recovery_state(YaepParseState *ps)
{
    YaepRecoveryState *state;

    state = &((YaepRecoveryState*) VLO_BOUND(ps->recovery_state_stack))[-1];
    VLO_SHORTEN(ps->recovery_state_stack, sizeof(YaepRecoveryState));

    if (ps->run.debug)
        fprintf(stderr, "++++Pop error recovery state\n");

    set_recovery_state(ps, state);
    return*state;
}

/* Return true if goto set SET from parsing list PLACE can be used as
   the next set.  The criterium is that all origin sets of start
   dotted_rules are the same as from PLACE. */
static bool can_transition_to_set(YaepParseState *ps, YaepStateSet*set, int place)
{
    int i, dist;
    int*matched_lengths = set->matched_lengths;

    for(i = set->core->num_started_dotted_rules - 1; i >= 0; i--)
    {
        if ((dist = matched_lengths[i]) <= 1)
            continue;
        /* Sets at origins of dotted_rules with matched_length one are supposed
           to be the same. */
        if (ps->state_sets[ps->state_set_k + 1 - dist] != ps->state_sets[place + 1 - dist])
            return false;
    }
    return true;
}

static int try_to_recover(YaepParseState *ps)
{
    int saved_tok_i, start, stop;

    /* Error recovery.  We do not check transition vector
       because for terminal transition vector is never NULL
       and reduce is always NULL. */

    saved_tok_i = ps->tok_i;
    start = stop = -1;
    if (ps->run.grammar->error_recovery_p)
    {
        fprintf(stderr, "Attempting error recovery...\n");
        // The recovery finds the tokens to ignore. The parse can not continue from
        // the recovered state, since the parse expects the state set index to be
        // the token index, the parse stops here with a syntax error.
        if (!error_recovery(ps, &start, &stop)) start = stop = -1;
    }
    ps->run.failed_p = true;
    ps->run.syntax_error(
        (YaepParseRun*)ps,
        saved_tok_i,
        ps->input[saved_tok_i].attr,
        start,
        start >= 0 ? ps->input[start].attr : NULL,
        stop,
        stop >= 0 ? ps->input[stop].attr : NULL);
    return 2;
}

static YaepStateSetTermLookAhead *lookup_cached_set_term_lookahead(YaepParseState *ps,
                                                                   YaepSymbol *THE_TERMINAL,
                                                                   YaepSymbol *NEXT_TERMINAL,
                                                                   YaepStateSet *set)
{
    OS_TOP_EXPAND(ps->set_term_lookahead_os, sizeof(YaepStateSetTermLookAhead));

    YaepStateSetTermLookAhead *new_set_term_lookahead = (YaepStateSetTermLookAhead*)OS_TOP_BEGIN(ps->set_term_lookahead_os);
    new_set_term_lookahead->set = set;
    new_set_term_lookahead->term = THE_TERMINAL;
    new_set_term_lookahead->lookahead_term = NEXT_TERMINAL?NEXT_TERMINAL->u.terminal.term_id:-1;

    memset(new_set_term_lookahead->result, 0, MAX_CACHED_GOTO_RESULTS*sizeof(new_set_term_lookahead->result[0]));

    new_set_term_lookahead->curr = 0;
    // We write into the hashtable using the entry point! Yay!
    // I.e. there is no write hash table entry function.....
    YaepStateSetTermLookAhead **stlg = (YaepStateSetTermLookAhead**)find_hash_table_entry(ps->cache_stateset_term_lookahead, new_set_term_lookahead, true);
    ps->stats.goto_lookups++;

    if (*stlg != NULL)
    {
        YaepStateSet *s;
        ps->stats.goto_entries_found++;
        // Stale unless one of the cached sets fits here, see the hit below.
        ps->stats.goto_stale++;

        OS_TOP_NULLIFY(ps->set_term_lookahead_os);
        for(int i = 0; i < MAX_CACHED_GOTO_RESULTS; i++)
        {
            s = (*stlg)->result[i];
            if (s == NULL) break;
            if (can_transition_to_set(ps, s, (*stlg)->place[i]))
            {
                ps->new_set = s;
                ps->n_goto_successes++;
                ps->stats.goto_hits++;
                ps->stats.goto_stale--;
                if (xmq_trace_enabled_)
                {
                    YaepSymbol *lookahead_symb = symb_find_by_term_id(ps, new_set_term_lookahead->lookahead_term);
                    const char *losymb = "";
                    if (lookahead_symb) losymb = lookahead_symb->hr;

                    yaep_trace(ps, "found stlg [s%d %s %s] -> s%d",
                               new_set_term_lookahead->set->id,
                               new_set_term_lookahead->term->hr,
                               losymb,
                               ps->new_set->id);
                }
                break;
            }
        }
    }
    else
    {
        OS_TOP_FINISH(ps->set_term_lookahead_os);
        // Write the new_set_term_lookahead triplet into the hash table.
        *stlg = new_set_term_lookahead;
        ps->num_set_term_lookahead++;

        /*
        if (xmq_trace_enabled_)
        {
            YaepSymbol *lookahead_symb = symb_find_by_term_id(ps, new_set_term_lookahead->lookahead_term);
            const char *losymb = "";
            if (lookahead_symb && lookahead_symb->hr) losymb = lookahead_symb->hr;
            yaep_trace(ps, "create stlg [s%d %s %s]",
                       new_set_term_lookahead->set->id,
                       new_set_term_lookahead->term->hr,
                       losymb);
                       }*/
    }

    return *stlg;
}

/* Save(set, term, lookahead) -> new_set in the table. */
static void save_cached_set(YaepParseState *ps, YaepStateSetTermLookAhead *entry, YaepSymbol *NEXT_TERMINAL)
{
    int i = entry->curr;
    entry->result[i] = ps->new_set;
    entry->place[i] = ps->state_set_k;
    entry->lookahead_term = NEXT_TERMINAL ? NEXT_TERMINAL->u.terminal.term_id : -1;
    entry->curr = (i + 1) % MAX_CACHED_GOTO_RESULTS;

    if (xmq_trace_enabled_)
    {
        YaepSymbol *lookahead_symb = symb_find_by_term_id(ps, entry->lookahead_term);
        const char *losymb = "";
        if (lookahead_symb) losymb = lookahead_symb->hr;
        yaep_trace(ps, "store stlg [s%d %s %s] -> s%d",
                   entry->set->id,
                   entry->term->hr,
                   losymb,
                   ps->new_set->id);
    }
}

static void perform_parse(YaepParseState *ps)
{
    yaep_debug(ps, "perform_parse()");
    error_recovery_init(ps);
    // The not operators of the start set look at the input from tok_i, which must
    // be 0 also when the parse run is reused, eg for the %error recovery pass.
    ps->tok_i = 0;
    build_start_set(ps);

    if (ps->run.trace)
    {
        MemBuffer *mb = new_membuffer();
        print_state_set(mb, ps, ps->new_set, 0);
        debug_mb("ixml.pa.state=", mb);
        free_membuffer_and_free_content(mb);
    }

    ps->tok_i = 0;
    ps->state_set_k = 0;

    for(; ps->tok_i < ps->input_len; ps->tok_i++)
    {
        // This assert is TODO! Theoretically the state_set_k could be less than tok_i
        // assuming a state set has been reused.
        // So far I have not seen that, so assume state_set_k == tok_i == index of input char.
        assert(ps->tok_i == ps->state_set_k);

        YaepSymbol *THE_TERMINAL = ps->input[ps->tok_i].symb;
        YaepSymbol *NEXT_TERMINAL = NULL;

        if (ps->run.grammar->lookahead_level != 0 && ps->tok_i < ps->input_len-1)
        {
            NEXT_TERMINAL = ps->input[ps->tok_i + 1].symb;
        }

        assert(ps->tok_i == ps->state_set_k);

        if (xmq_verbose_enabled_ && ps->tok_i % 100000 == 0)
        {
            verbose_stats(ps);
        }
        if (xmq_progress_enabled_)
        {
            print_progress(ps, false);
        }
        debug("ixml.pa.token=", "@%d %s", ps->tok_i, THE_TERMINAL->hr);
        if (ps->run.trace_event)
        {
            YaepTraceEvent e;
            memset(&e, 0, sizeof(e));
            e.kind = YAEP_TRACE_TOKEN;
            e.pos = ps->tok_i;
            e.token = THE_TERMINAL->hr;
            ps->run.trace_event(&ps->run, &e);
        }
        if (NEXT_TERMINAL && xmq_trace_enabled_)
        {
            yaep_view(ps, "READ %s next %s", THE_TERMINAL->hr, NEXT_TERMINAL->hr);
        }
        else
        {
            yaep_view(ps, "READ %s", THE_TERMINAL->hr);
        }

        if (THE_TERMINAL == ps->run.grammar->end_marker && ps->run.at_end)
        {
            // The whole input has been read, the last set has what could follow it.
            ps->run.at_end((YaepParseRun*)ps);
        }

        YaepStateSet *set = ps->state_sets[ps->state_set_k];
        ps->new_set = NULL;

#ifdef USE_SET_HASH_TABLE
        // This command also adds the set to the hashtable if it does not already exist.
        // As a side effect it writes into ps->new_set. Not with -goto in XMQ_EARLEY_SETTINGS.
        YaepStateSetTermLookAhead *entry = NULL;
        if (ps->use_goto)
        {
            entry = lookup_cached_set_term_lookahead(ps, THE_TERMINAL, NEXT_TERMINAL, set);
        }
#endif

        if (ps->new_set == NULL)
        {
            int num_scan_cspcs = find_scan_cspcs(ps, set->core, THE_TERMINAL);

            if (num_scan_cspcs == 0)
            {
                int c = try_to_recover(ps);
                if (c == 1)
                {
                    continue;
                }
                else if (c == 2)
                {
                    break;
                }
            }

            /*
            if (ps->run.debug)
            {
                MemBuffer *mb = new_membuffer();
                membuffer_printf(mb, "input[%d]=", ps->tok_i);
                print_symbol(mb, THE_TERMINAL, true);
                membuffer_printf(mb, " s%d core%d -> csl%d", set->id, set->core->id, core_symb_to_predcomps->id);
                debug_mb("ixml.pa.scan=", mb);
                free_membuffer_and_free_content(mb);
                }*/

            // Do the actual predict/complete cycle.
            ps->not_check_made = false;
            complete_and_predict_new_state_set(ps, set, ps->scan_cspcs, num_scan_cspcs, THE_TERMINAL, NEXT_TERMINAL);

#ifdef USE_SET_HASH_TABLE
            // A set that depended on a not operator can not be reused for the same
            // (set, term, lookahead) at another position, the not operator can look
            // further than the lookahead.
            if (entry != NULL && !ps->not_check_made)
            {
                save_cached_set(ps, entry, NEXT_TERMINAL);
                ps->stats.goto_stored++;
            }
            else if (entry != NULL)
            {
                ps->stats.goto_not_stored++;
            }
#endif
        }

        ps->state_set_k++;
        ps->state_sets[ps->state_set_k] = ps->new_set;

        if (ps->run.trace)
        {
            MemBuffer *mb = new_membuffer();
            print_state_set(mb, ps, ps->new_set, ps->state_set_k);
            debug_mb("ixml.pa.state=", mb);
            free_membuffer_and_free_content(mb);
        }
    }
    free_error_recovery(ps);

    verbose_stats(ps);
    if (xmq_progress_enabled_)
    {
        print_progress(ps, true);
    }
}



static void *parse_alloc_default(int nmemb)
{
    void *result;

    assert(nmemb > 0);

    result = calloc(1, nmemb);
    if (result == NULL)
    {
        exit(1);
    }

    return result;
}

static void parse_free_default(void *mem)
{
    free(mem);
}

/* Record the memory of every part of the parser and the state of every hash table, for +stats.
   Called at the end of the parse, before the tree is built, while the sets still exist. */
/* Count a run of len positions in its bucket: 1, 2, 3-4, 5-8, 9-16, 17-32, 33-64, 65+. */
static void stats_count_run(long long *runs, long long *positions, int len)
{
    int b = 0;
    while (b < YAEP_STATS_RUN_BUCKETS-1 && len > (1 << b)) b++;
    runs[b]++;
    positions[b] += len;
}

static void snapshot_earley_stats(YaepParseState *ps)
{
    YaepEarleyStats *st = &ps->stats;
    st->num_parts = 0;
    st->num_tables = 0;

#define STATS_PART(name, bytes) do { if (st->num_parts < YAEP_STATS_MAX_PARTS) { st->part_name[st->num_parts] = name; st->part_bytes[st->num_parts++] = (bytes); } } while (0)
#define STATS_TABLE(name, t) do { if ((t) != NULL && st->num_tables < YAEP_STATS_MAX_PARTS) { int n_ = st->num_tables++; st->table_name[n_] = name; \
            st->table_elements[n_] = hash_table_elements_number(t); st->table_size[n_] = hash_table_size(t); \
            st->table_bytes[n_] = hash_table_memusage(t); st->table_searches[n_] = get_searches(t); \
            st->table_collisions[n_] = get_collisions(t); } } while (0)

    YaepGrammar *g = ps->run.grammar;
    STATS_PART("grammar.symbols", objstack_memusage(&g->symbs_ptr->symbs_os) + vlo_memusage(&g->symbs_ptr->symbs_vlo)
               + vlo_memusage(&g->symbs_ptr->terminals_vlo) + vlo_memusage(&g->symbs_ptr->nonterminals_vlo));
    STATS_PART("grammar.rules", objstack_memusage(&g->rulestorage_ptr->rules_os));
    STATS_PART("grammar.terminal_bitsets", objstack_memusage(&g->term_sets_ptr->terminal_bitset_os)
               + vlo_memusage(&g->term_sets_ptr->terminal_bitset_vlo));
    STATS_PART("input", vlo_memusage(&ps->input_vlo));
    STATS_PART("set_cores", objstack_memusage(&ps->set_cores_os));
    STATS_PART("set_dotted_rules", objstack_memusage(&ps->set_dotted_rules_os));
    STATS_PART("set_parent_dotted_rule_ids", objstack_memusage(&ps->set_parent_dotted_rule_ids_os));
    STATS_PART("set_matched_lengths", objstack_memusage(&ps->set_matched_lengths_os));
    STATS_PART("sets", objstack_memusage(&ps->sets_os));
    STATS_PART("set_term_lookahead (goto)", objstack_memusage(&ps->set_term_lookahead_os));
    STATS_PART("set_not_checks", objstack_memusage(&ps->set_not_checks_os));
    STATS_PART("dotted_rules", objstack_memusage(&ps->dotted_rules_os));
    STATS_PART("dotted_rules_table", vlo_memusage(&ps->dotted_rules_table_vlo));
    STATS_PART("dotted_rule_matched_length_vec", vlo_memusage(&ps->dotted_rule_matched_length_vec_vlo));
    STATS_PART("core_symb_to_predcomps", objstack_memusage(&ps->core_symb_to_predcomps_os)
               + vlo_memusage(&ps->new_core_symb_to_predcomps_vlo));
    STATS_PART("vect_ids", objstack_memusage(&ps->vect_ids_os));
#ifndef USE_CORE_SYMB_HASH_TABLE
    STATS_PART("core_symb_table", vlo_memusage(&ps->core_symb_table_vlo) + objstack_memusage(&ps->core_symb_tab_rows));
#endif
    STATS_PART("state_sets", (size_t)(ps->input_len + 1) * sizeof(YaepStateSet*));
    STATS_PART("error_recovery", objstack_memusage(&ps->recovery_state_tail_sets)
               + vlo_memusage(&ps->original_state_set_tail_stack) + vlo_memusage(&ps->recovery_state_stack));

    STATS_TABLE("grammar.map_repr_to_symb", g->symbs_ptr->map_repr_to_symb);
    STATS_TABLE("grammar.map_code_to_symb", g->symbs_ptr->map_code_to_symb);
    STATS_TABLE("grammar.map_terminal_bitset_to_id", g->term_sets_ptr->map_terminal_bitset_to_id);
    STATS_TABLE("cache_stateset_cores", ps->cache_stateset_cores);
    STATS_TABLE("cache_stateset_matched_lengths", ps->cache_stateset_matched_lengths);
    STATS_TABLE("cache_stateset_core_matched_lengths", ps->cache_stateset_core_matched_lengths);
    STATS_TABLE("cache_stateset_term_lookahead (goto)", ps->cache_stateset_term_lookahead);
#ifdef USE_CORE_SYMB_HASH_TABLE
    STATS_TABLE("map_core_symb_to_predcomps", ps->map_core_symb_to_predcomps);
#endif
    STATS_TABLE("map_transition_to_coresymbvect", ps->map_transition_to_coresymbvect);
    STATS_TABLE("map_reduce_to_coresymbvect", ps->map_reduce_to_coresymbvect);

#undef STATS_PART
#undef STATS_TABLE

    // The dotted rules of the sets over all positions, and the runs of positions that repeat
    // the core (and the origins, or the shape) of the set before them.
    int run[YAEP_STATS_RUN_KINDS] = { 0, 0, 0 };
    for (int k = 0; k <= ps->state_set_k && k <= ps->input_len; k++)
    {
        YaepStateSet *set = ps->state_sets[k];
        if (set == NULL) continue;
        int n = set->core->num_dotted_rules;
        st->all_dotted_rules += n;
        st->all_started_dotted_rules += set->core->num_started_dotted_rules;
        if (n > st->max_set_dotted_rules)
        {
            st->max_set_dotted_rules = n;
            st->max_set_position = k;
        }
        YaepStateSet *prev = k > 0 ? ps->state_sets[k-1] : NULL;
        bool same[YAEP_STATS_RUN_KINDS];
        same[0] = same[1] = same[2] = prev != NULL && prev->core == set->core;
        for (int i = 0; same[0] && i < set->core->num_started_dotted_rules; i++)
        {
            int now = set->matched_lengths[i], before = prev->matched_lengths[i];
            if (now != before + 1) same[1] = false;
            if (now != before + 1 && now != before) same[2] = false;
        }
        bool last = k == ps->state_set_k || k == ps->input_len;
        for (int r = 0; r < YAEP_STATS_RUN_KINDS; r++)
        {
            if (same[r])
            {
                run[r]++;
                st->run_positions_total[r]++;
                st->run_dotted_rules[r] += n;
            }
            if (run[r] > 0 && (!same[r] || last))
            {
                stats_count_run(st->runs[r], st->run_positions[r], run[r]);
                if (run[r] > st->longest_run[r]) st->longest_run[r] = run[r];
                run[r] = 0;
            }
        }
    }
}

/* The percentage a of b, 0 when b is 0. */
static double stats_pct(long long a, long long b)
{
    return b ? 100.0 * (double)a / (double)b : 0.0;
}

/* Print the statistics of the parse on stderr (+stats in XMQ_EARLEY_SETTINGS). Every line starts
   with "earley " and is made of name=value pairs, the memory is in bytes and the times are CPU seconds. */
static void print_earley_stats(YaepParseState *ps)
{
    YaepEarleyStats *st = &ps->stats;
    YaepGrammar *g = ps->run.grammar;
    FILE *f = stderr;
    double cps = (double)CLOCKS_PER_SEC;

    fprintf(f, "earley settings: %scores %sgoto %slookahead\n",
            ps->use_cores ? "+" : "-", ps->use_goto ? "+" : "-", ps->use_lookahead ? "+" : "-");
    fprintf(f, "earley input: tokens=%d positions_parsed=%d result=%s ambiguous=%s\n",
            ps->input_len, ps->state_set_k, ps->run.failed_p ? "failed" : "ok", ps->run.ambiguous_p ? "yes" : "no");
    fprintf(f, "earley grammar: terminals=%d nonterminals=%d rules=%d rhs_lengths=%d terminal_bitsets=%d bitset_bytes=%d lookahead_level=%d\n",
            g->symbs_ptr->num_terminals, g->symbs_ptr->num_nonterminals,
            g->rulestorage_ptr->num_rules, g->rulestorage_ptr->n_rhs_lens,
            g->term_sets_ptr->n_term_sets, g->term_sets_ptr->n_term_sets_size, g->lookahead_level);
    fprintf(f, "earley time: input=%.3fs parse=%.3fs tree=%.3fs total=%.3fs\n",
            (st->t_input - st->t_start) / cps, (st->t_parse - st->t_input) / cps,
            (st->t_tree - st->t_parse) / cps, (st->t_tree - st->t_start) / cps);
    fprintf(f, "earley sets: unique=%d reused=%lld all_dotted_rules=%lld started=%lld avg_per_position=%.1f max=%d at=%d\n",
            ps->num_sets_total, st->sets_reused, st->all_dotted_rules, st->all_started_dotted_rules,
            ps->input_len ? (double)st->all_dotted_rules / (ps->input_len + 1) : 0.0,
            st->max_set_dotted_rules, st->max_set_position);
    fprintf(f, "earley cores: lookups=%lld reused=%lld (%.1f%%) new=%lld new_variants=%lld variants_compared=%lld start_dotted_rules=%d\n",
            st->core_lookups, st->cores_reused, stats_pct(st->cores_reused, st->core_lookups), st->cores_new,
            st->core_variants_new, st->core_variants_compared, ps->num_set_core_start_dotted_rules);
    fprintf(f, "earley matched_lengths: unique=%d total_length=%d reused=%lld\n",
            ps->num_set_matched_lengths, ps->num_set_matched_lengths_len, st->matched_lengths_reused);
    fprintf(f, "earley goto: lookups=%lld entries_found=%lld hits=%lld (%.1f%%) stale=%lld stored=%lld not_stored_not_check=%lld\n",
            st->goto_lookups, st->goto_entries_found, st->goto_hits, stats_pct(st->goto_hits, st->goto_lookups),
            st->goto_stale, st->goto_stored, st->goto_not_stored);
    fprintf(f, "earley dotted_rules: unique=%d leading_added=%lld leading_duplicates=%lld predicted_added=%lld predicted_duplicates=%lld parent_added=%lld parent_duplicates=%lld duplicate_scan_steps=%lld\n",
            ps->num_all_dotted_rules, st->leading_added, st->leading_duplicates, st->predicted_added,
            st->predicted_duplicates, st->parent_added, st->parent_duplicates, st->duplicate_scan_steps);
    fprintf(f, "earley steps: scans=%lld completions=%lld lookahead_dropped=%lld not_checks=%lld\n",
            st->scans, st->completions, st->lookahead_dropped, st->not_checks);
    for (int r = 0; r < YAEP_STATS_RUN_KINDS; r++)
    {
        const char *kinds[YAEP_STATS_RUN_KINDS] = { "same_core", "same_origin", "same_shape" };
        fprintf(f, "earley runs: %s positions=%lld (%.1f%%) dotted_rules=%lld (%.1f%%) longest=%d runs(len:count/positions)=",
                kinds[r], st->run_positions_total[r], stats_pct(st->run_positions_total[r], ps->input_len),
                st->run_dotted_rules[r], stats_pct(st->run_dotted_rules[r], st->all_dotted_rules), st->longest_run[r]);
        const char *names[YAEP_STATS_RUN_BUCKETS] = { "1", "2", "3-4", "5-8", "9-16", "17-32", "33-64", "65+" };
        for (int b = 0; b < YAEP_STATS_RUN_BUCKETS; b++)
        {
            fprintf(f, "%s%s:%lld/%lld", b ? " " : "", names[b], st->runs[r][b], st->run_positions[r][b]);
        }
        fprintf(f, "\n");
    }
    fprintf(f, "earley classes: max_per_terminal=%d lookups=%lld hits=%lld (%.1f%%)\n",
            g->max_terminal_classes, st->class_lookups, st->class_hits, stats_pct(st->class_hits, st->class_lookups));
    fprintf(f, "earley cspc: pairs=%d vector_lengths=%d lookups=%lld hits=%lld (%.1f%%) transition_vects=%d length=%d reduce_vects=%d length=%d\n",
            ps->n_core_symb_pairs, ps->n_core_symb_to_predcomps_len, st->cspc_lookups, st->cspc_hits,
            stats_pct(st->cspc_hits, st->cspc_lookups), ps->n_transition_vects, ps->n_transition_vect_len,
            ps->n_reduce_vects, ps->n_reduce_vect_len);
    fprintf(f, "earley tree: term_nodes=%d abstract_nodes=%d alt_nodes=%d\n",
            ps->n_parse_term_nodes, ps->n_parse_abstract_nodes, ps->n_parse_alt_nodes);
    size_t total = 0;
    for (int i = 0; i < st->num_parts; i++)
    {
        fprintf(f, "earley memory: %s=%zu\n", st->part_name[i], st->part_bytes[i]);
        total += st->part_bytes[i];
    }
    for (int i = 0; i < st->num_tables; i++)
    {
        fprintf(f, "earley table: %s elements=%zu size=%zu bytes=%zu searches=%lld collisions=%lld (%.1f%%)\n",
                st->table_name[i], st->table_elements[i], st->table_size[i], st->table_bytes[i],
                st->table_searches[i], st->table_collisions[i], stats_pct(st->table_collisions[i], st->table_searches[i]));
        total += st->table_bytes[i];
    }
    fprintf(f, "earley memory: total=%zu\n", total);
}

static void print_statistics(YaepParseState *ps, bool *ambiguous_p, int table_searches, int table_collisions)
{
    if (ps->run.debug)
    {
        yaep_debug(ps, "print_statistics()");
        yaep_trace(ps, "symbs_os=%zu", objstack_memusage(&ps->run.grammar->symbs_ptr->symbs_os));

        yaep_trace(ps, "input_len=%d #s=%d #dotted_rules=%d",
                   ps->input_len,
                   ps->num_sets_total,
                   ps->num_dotted_rules_total);

        yaep_trace(ps, "#terminals=%d #nonterms=%d %s",
                   ps->run.grammar->symbs_ptr->num_terminals,
                   ps->run.grammar->symbs_ptr->num_nonterminals,
                   *ambiguous_p ? "AMBIGUOUS " : "");

        yaep_trace(ps, "#terminals=%d #nonterms=%d %s",
                   ps->run.grammar->symbs_ptr->num_terminals,
                   ps->run.grammar->symbs_ptr->num_nonterminals,
                   *ambiguous_p ? "AMBIGUOUS " : "");
        yaep_trace(ps, "#rules=%d lengths=%d",
                 ps->run.grammar->rulestorage_ptr->num_rules,
                 ps->run.grammar->rulestorage_ptr->n_rhs_lens);
        yaep_trace(ps,  "#tokens=%d  #unique_dotted_rules=%d",
                   ps->input_len, ps->num_all_dotted_rules);
        yaep_trace(ps, "#terminal_sets=%d size=%d",
                 ps->run.grammar->term_sets_ptr->n_term_sets, ps->run.grammar->term_sets_ptr->n_term_sets_size);
        yaep_trace(ps, "#cores=%d #their start dotted_rules=%d",
                 ps->num_set_cores, ps->num_set_core_start_dotted_rules);
        yaep_trace(ps, "#parent indexes for some non start dotted_rules = %d",
                 ps->num_parent_dotted_rule_ids);
        yaep_trace(ps, "#unique set dist. vects = %d, their length = %d",
                 ps->num_set_matched_lengths, ps->num_set_matched_lengths_len);
        yaep_trace(ps, "#stl=%d goto_successes=%d",
                ps->num_set_term_lookahead, ps->n_goto_successes);
        yaep_trace(ps, "#cspc=%d cspc_vector_lengths=%d",
                 ps->n_core_symb_pairs, ps->n_core_symb_to_predcomps_len);
        yaep_trace(ps, "#unique transition vectors = %d, their length = %d",
                ps->n_transition_vects, ps->n_transition_vect_len);
        yaep_trace(ps, "#unique reduce vectors = %d, their length = %d",
                 ps->n_reduce_vects, ps->n_reduce_vect_len);
        yaep_trace(ps, "#term nodes = %d, #abstract nodes = %d",
                 ps->n_parse_term_nodes, ps->n_parse_abstract_nodes);
        yaep_trace(ps, "#alternative nodes = %d, #all nodes = %d",
                 ps->n_parse_alt_nodes,
                 ps->n_parse_term_nodes + ps->n_parse_abstract_nodes
                 + ps->n_parse_alt_nodes);
        if (table_searches == 0) table_searches++;
        yaep_trace(ps, "#table collisions = %.2g%%(%d out of %d)",
                 table_collisions* 100.0 / table_searches,
                 table_collisions, table_searches);
    }
}
/* The following function parses input according read grammar.
   ONE_PARSE_FLAG means build only one parse tree.  For unambiguous
   grammar the flag does not affect the result.  LA_LEVEL means usage
   of statik(if 1) or dynamic(2) lookahead to decrease size of sets.
   Static lookaheads gives the best results with the point of space
   and speed, dynamic ones does sligthly worse, and no usage of
   lookaheds does the worst.  D_LEVEL says what debugging information
   to output(it works only if we compiled without defined macro
   NO_YAEP_DEBUG_PRINT).  The function returns the error code(which
   will be also in error_code).  The function sets up
   *AMBIGUOUS_P if we found that the grammer is ambigous.
   (It works even we asked only one parse tree without alternatives.) */
void yaepExpectedSymbols(YaepParseRun *pr,
                         void (*cb)(void *data, YaepExpectedKind kind, const char *lhs, const char *symbol, int code,
                                    const int *rest, int rest_len),
                         void *data)
{
    YaepParseState *ps = (YaepParseState*)pr;
    if (ps->state_sets == NULL || ps->state_set_k < 0) return;
    YaepStateSet *set = ps->state_sets[ps->state_set_k];
    if (set == NULL) return;

    YaepStateSetCore *core = set->core;
    for (int i = 0; i < core->num_dotted_rules; i++)
    {
        YaepDottedRule *dotted_rule = core->dotted_rules[i];
        YaepRule *rule = dotted_rule->rule;
        if (dotted_rule->dot_j >= rule->rhs_len) continue;
        YaepSymbol *symbol = rule->rhs[dotted_rule->dot_j];
        // The error recovery rule $ : error ω is not part of the grammar.
        if (symbol == ps->run.grammar->term_error) continue;
        int rest_len = rule->rhs_len - dotted_rule->dot_j;
        int *rest = (int*)malloc(rest_len * sizeof(int));
        for (int j = 0; j < rest_len; j++)
        {
            YaepSymbol *s = rule->rhs[dotted_rule->dot_j + j];
            rest[j] = (s->is_terminal && !s->u.terminal.is_class && s != ps->run.grammar->end_marker) ? s->u.terminal.code : -1;
        }
        if (symbol == ps->run.grammar->end_marker)
        {
            cb(data, YAEP_EXPECTED_END, rule->lhs->repr, symbol->repr, 0, rest, rest_len);
        }
        else if (symbol->is_terminal && symbol->u.terminal.is_class)
        {
            cb(data, YAEP_EXPECTED_CLASS, rule->lhs->repr, symbol->repr, 0, rest, rest_len);
        }
        else if (symbol->is_terminal)
        {
            cb(data, YAEP_EXPECTED_TERMINAL, rule->lhs->repr, symbol->repr, symbol->u.terminal.code, rest, rest_len);
        }
        else
        {
            cb(data, YAEP_EXPECTED_NONTERMINAL, rule->lhs->repr, symbol->repr, 0, rest, rest_len);
        }
        free(rest);
    }
}

int yaepParse(YaepParseRun *pr, YaepGrammar *g)
{
    YaepParseState *ps = (YaepParseState*)pr;

    assert(CAN_PARSE_STATE_MAGIC(ps));
    PARSE_START_MAGIC(ps);

    ps->run.grammar = g;
    YaepTreeNode **root = &ps->run.root;
    bool *ambiguous_p = &ps->run.ambiguous_p;

    int code;
    bool tok_init_p, parse_init_p;

    /* Set up parse allocation*/
    if (ps->run.parse_alloc == NULL)
    {
        if (ps->run.parse_free != NULL)
        {
            /* Cannot allocate memory with a null function*/
            return YAEP_NO_MEMORY;
        }
        /* Set up defaults*/
        ps->run.parse_alloc = parse_alloc_default;
        ps->run.parse_free = parse_free_default;
    }

    assert(ps->run.grammar != NULL);
    *root = NULL;
    *ambiguous_p = false;
    pl_init(ps);
    tok_init_p = parse_init_p = false;

    if (!ps->run.read_token) ps->run.read_token = default_read_token;

    if ((code = setjmp(ps->error_longjump_buff)) != 0)
    {
        free_state_sets(ps);
        if (parse_init_p)
        {
            free_inside_parse_state(ps);
        }
        if (tok_init_p)
        {
            free_input(ps);
        }
        return code;
    }
    if (g->undefined_p)
    {
        yaep_error(ps, YAEP_UNDEFINED_OR_BAD_GRAMMAR, "undefined or bad grammar");
    }
    ps->n_goto_successes = 0;
    read_earley_settings(ps);
    create_input(ps);
    tok_init_p = true;
    read_input(ps);
    ps->stats.t_input = clock();
    yaep_parse_init(ps, ps->input_len);
    parse_init_p = true;
    allocate_state_sets(ps);

    int table_collisions_init = get_all_collisions();
    int table_searches_init = get_all_searches();

    // Perform a parse.
    perform_parse(ps);
    ps->stats.t_parse = clock();
    if (ps->use_stats) snapshot_earley_stats(ps);

    // Reconstruct a parse tree from the state sets.
    *root = build_parse_tree(ps, ambiguous_p);
    ps->stats.t_tree = clock();
    if (ps->use_stats) print_earley_stats(ps);

    int table_collisions = get_all_collisions() - table_collisions_init;
    int table_searches = get_all_searches() - table_searches_init;

    print_statistics(ps, ambiguous_p, table_searches, table_collisions);

    free_state_sets(ps);
    free_inside_parse_state(ps);
    free_input(ps);
    verbose("ixml=", "done parse");

    PARSE_STOP_MAGIC(ps);

    return pr->failed_p;
}

/* The following function frees memory allocated for the grammar.*/
void yaepFreeGrammar(YaepParseRun *pr, YaepGrammar *g)
{
    YaepParseState *ps = (YaepParseState*)pr;

    YaepAllocator *allocator;

    if (g != NULL)
    {
        allocator = g->alloc;
        free_state_sets(ps);
        rulestorage_free(g, g->rulestorage_ptr);
        termsetstorage_free(g, g->term_sets_ptr);
        symbolstorage_free(ps, g->symbs_ptr);
        yaep_free(allocator, g);
        yaep_alloc_del(allocator);
    }
}

// The parse tree can be as deep as the input is long, it is walked using an explicit
// stack, not recursion, so that a deeply nested input does not exhaust the stack.
typedef struct
{
    YaepTreeNode **nodes;
    size_t size;
    size_t capacity;
} YaepTreeNodeStack;

static void tree_stack_push(YaepTreeNodeStack *s, YaepTreeNode *node)
{
    if (s->size == s->capacity)
    {
        s->capacity = s->capacity ? s->capacity*2 : 256;
        s->nodes = (YaepTreeNode**)realloc(s->nodes, s->capacity*sizeof(YaepTreeNode*));
        assert(s->nodes);
    }
    s->nodes[s->size++] = node;
}

/* Mark the node as visited and push it, a visited node is pushed only once. */
static void free_tree_reduce_push(YaepTreeNodeStack *s, YaepTreeNode *node)
{
    assert((node->type & _yaep_VISITED) == 0);
    node->type =(YaepTreeNodeType)(node->type | _yaep_VISITED);
    tree_stack_push(s, node);
}

/* Reduce the DAG to a tree: every node is reached from one place only,
   all other references to it are cleared. */
static void free_tree_reduce(YaepTreeNode *root)
{
    YaepTreeNodeStack stack = { NULL, 0, 0 };
    YaepTreeNode **childp;
    size_t numChildren, pos, freePos;

    assert(root != NULL);
    free_tree_reduce_push(&stack, root);

    while (stack.size > 0)
    {
        YaepTreeNode *node = stack.nodes[--stack.size];
        YaepTreeNodeType type = (YaepTreeNodeType)(node->type & ~_yaep_VISITED);

        switch(type)
        {
        case YAEP_NIL:
        case YAEP_ERROR:
        case YAEP_TERM:
            break;

        case YAEP_ANODE:
            if (node->val.anode.name[0] == '\0')
            {
                /* We have already seen the node name*/
                node->val.anode.name = NULL;
            }
            else
            {
                /* Mark the node name as seen*/
                node->val._anode_name.name[0] = '\0';
            }
            for(numChildren = 0, childp = node->val.anode.children;
                *childp != NULL; ++numChildren, ++childp)
            {
                if ((*childp)->type & _yaep_VISITED)
                {
                    *childp = NULL;
                }
                else
                {
                    free_tree_reduce_push(&stack, *childp);
                }
            }
            /* Compactify children array*/
            for(freePos = 0, pos = 0; pos != numChildren; ++pos)
            {
                if (node->val.anode.children[pos] != NULL)
                {
                    if (freePos < pos)
                    {
                        node->val.anode.children[freePos] =
                            node->val.anode.children[pos];
                        node->val.anode.children[pos] = NULL;
                    }
                    ++freePos;
                }
            }
            break;

        case YAEP_ALT:
            if (node->val.alt.node->type & _yaep_VISITED)
            {
                node->val.alt.node = NULL;
            }
            else
            {
                free_tree_reduce_push(&stack, node->val.alt.node);
            }
            if (node->val.alt.next != NULL)
            {
                if (node->val.alt.next->type & _yaep_VISITED)
                {
                    /* The rest of the alternatives is reached from the visited alternative.*/
                    assert(node->val.alt.next->type ==(YAEP_ALT | _yaep_VISITED));
                    node->val.alt.next = NULL;
                }
                else
                {
                    free_tree_reduce_push(&stack, node->val.alt.next);
                }
            }
            break;

        default:
            assert("This should not happen" == NULL);
        }
    }
    free(stack.nodes);
}

static void free_tree_sweep(YaepTreeNode *root,
                            void(*parse_free)(void*),
                            void(*termcb)(YaepTerminalNode*))
{
    YaepTreeNodeStack stack = { NULL, 0, 0 };
    YaepTreeNode **childp;

    if (root != NULL) tree_stack_push(&stack, root);

    while (stack.size > 0)
    {
        YaepTreeNode *node = stack.nodes[--stack.size];

        assert(node->type & _yaep_VISITED);
        YaepTreeNodeType type =(YaepTreeNodeType)(node->type & ~_yaep_VISITED);

        switch(type)
        {
        case YAEP_NIL:
        case YAEP_ERROR:
            break;

        case YAEP_TERM:
            if (termcb != NULL)
            {
                termcb(&node->val.terminal);
            }
            break;

        case YAEP_ANODE:
        {
            parse_free(node->val._anode_name.name);
            size_t n = 0;
            for(childp = node->val.anode.children;*childp != NULL; ++childp) n++;
            /* Pushed in reverse, the children are freed in order.*/
            while (n > 0) tree_stack_push(&stack, node->val.anode.children[--n]);
            break;
        }
        case YAEP_ALT:
            if (node->val.alt.next != NULL) tree_stack_push(&stack, node->val.alt.next);
            if (node->val.alt.node != NULL) tree_stack_push(&stack, node->val.alt.node);
            break;

        default:
            assert("This should not happen" == NULL);
        }

        parse_free(node);
    }
    free(stack.nodes);
}

void yaepFreeTree(YaepTreeNode *root, void (*parse_free)(void*), void (*termcb)(YaepTerminalNode*))
{
    if (root == NULL)
    {
        return;
    }
    if (parse_free == NULL)
    {
        parse_free = parse_free_default;
    }

    /* Since the parse tree is actually a DAG, we must carefully avoid
     double free errors. Therefore, we walk the parse tree twice.
     On the first walk, we reduce the DAG to an actual tree.
     On the second walk, we recursively free the tree nodes. */
    free_tree_reduce(root);
    free_tree_sweep(root, parse_free, termcb);
}

static int default_read_token(YaepParseRun *ps, void **attr)
{
    *attr = NULL;
    if (ps->buffer_i >= ps->buffer_stop) return -1;

    int uc = 0;
    size_t len = 0;
    // Broken utf8 gives the code 1 which is not a token of the grammar, that is
    // reported as an error by yaep, instead of exiting.
    decode_utf8(ps->buffer_i, ps->buffer_stop, &uc, &len);
    ps->buffer_i += len;

    return uc;
}

/* The following function is major function of syntax error recovery.
   It searches for minimal cost error recovery.  The function returns
   in the parameter number of start token which is ignored and number
   of the first token which is not ignored.  If the number of ignored
   tokens is zero,*START will be equal to*STOP and number of token
   on which the error occurred. The original state sets are restored
   afterwards. If no recovery was found, false is returned.*/
static bool error_recovery(YaepParseState *ps, int *start, int *stop)
{
    bool found = false;
    YaepStateSet*set;
    YaepCoreSymbToPredComps*core_symb_to_predcomps;
    YaepRecoveryState state;
    int best_cost, cost, num_matched_input;
    int back_to_frontier_move_cost, backward_move_cost;


    if (ps->run.verbose)
        fprintf(stderr, "\n++Error recovery start\n");

   *stop =*start = -1;
    OS_CREATE(ps->recovery_state_tail_sets, ps->run.grammar->alloc, 0);
    VLO_NULLIFY(ps->original_state_set_tail_stack);
    VLO_NULLIFY(ps->recovery_state_stack);
    ps->recovery_start_set_k = ps->state_set_k;
    ps->recovery_start_tok_i = ps->tok_i;
    /* Initialize error recovery state stack.*/
    ps->state_set_k = ps->back_state_set_frontier = find_error_state_set_set(ps, ps->state_set_k, &backward_move_cost);
    back_to_frontier_move_cost = backward_move_cost;
    save_original_sets(ps);
    push_recovery_state(ps, ps->back_state_set_frontier, backward_move_cost);
    best_cost = 2* ps->input_len;
    while(VLO_LENGTH(ps->recovery_state_stack) > 0)
    {
        state = pop_recovery_state(ps);
        cost = state.backward_move_cost;
        assert(cost >= 0);
        /* Advance back frontier.*/
        if (ps->back_state_set_frontier > 0)
        {
            int saved_state_set_k = ps->state_set_k;
            int saved_tok_i = ps->tok_i;

            /* Advance back frontier.*/
            ps->state_set_k = find_error_state_set_set(ps, ps->back_state_set_frontier - 1,
                                         &backward_move_cost);

            if (ps->run.debug)
                fprintf(stderr, "++++Advance back frontier: old=%d, new=%d\n",
                         ps->back_state_set_frontier, ps->state_set_k);

            if (best_cost >= back_to_frontier_move_cost + backward_move_cost)
            {
                ps->back_state_set_frontier = ps->state_set_k;
                ps->tok_i = ps->recovery_start_tok_i;
                save_original_sets(ps);
                back_to_frontier_move_cost += backward_move_cost;
                push_recovery_state(ps, ps->back_state_set_frontier,
                                    back_to_frontier_move_cost);
                set_original_set_bound(ps, state.last_original_state_set_el);
                ps->tok_i = saved_tok_i;
            }
            ps->state_set_k = saved_state_set_k;
        }
        /* Advance head frontier.*/
        if (best_cost >= cost + 1)
        {
            ps->tok_i++;
            if (ps->tok_i < ps->input_len)
            {

                if (ps->run.debug)
                {
                    fprintf(stderr,
                             "++++Advance head frontier(one pos): tok=%d, ",
                             ps->tok_i);
                    // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
                    fprintf(stderr, "\n");

                }
                push_recovery_state(ps, state.last_original_state_set_el, cost + 1);
            }
            ps->tok_i--;
        }
        set = ps->state_sets[ps->state_set_k];

        if (ps->run.debug)
        {
            fprintf(stderr, "++++Trying set=%d, tok=%d, ", ps->state_set_k, ps->tok_i);
            // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
            fprintf(stderr, "\n");
        }

        /* Shift error:*/
        core_symb_to_predcomps = core_symb_to_predcomps_find(ps, set->core, ps->run.grammar->term_error);
        assert(core_symb_to_predcomps != NULL);

        if (ps->run.debug)
            fprintf(stderr, "++++Making error shift in set=%d\n", ps->state_set_k);

        complete_and_predict_new_state_set(ps, set, &core_symb_to_predcomps, 1, NULL, NULL);
        ps->state_sets[++ps->state_set_k] = ps->new_set;

        if (ps->run.debug)
        {
            fprintf(stderr, "++Trying new set=%d\n", ps->state_set_k);
            // print_state_set(ps, stderr, ps->new_set, ps->state_set_k, ps->run.debug, ps->run.debug);
            fprintf(stderr, "\n");
        }

        /* Search the first right token.*/
        int num_scan_cspcs = 0;
        while(ps->tok_i < ps->input_len)
        {
            num_scan_cspcs = find_scan_cspcs(ps, ps->new_core, ps->input[ps->tok_i].symb);
            if (num_scan_cspcs > 0)
                break;

            if (ps->run.debug)
            {
                fprintf(stderr, "++++++Skipping=%d ", ps->tok_i);
                // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
                fprintf(stderr, "\n");
            }

            cost++;
            ps->tok_i++;
            if (cost >= best_cost)
            {
                /* This state is worse.  Reject it.*/
                break;
            }
        }
        if (cost >= best_cost)
        {

            if (ps->run.debug)
            {
                fprintf(stderr, "++++Too many ignored tokens %d(already worse recovery)\n", cost);
            }

            /* This state is worse.  Reject it.*/
            continue;
        }
        if (ps->tok_i >= ps->input_len)
        {

            if (ps->run.debug)
            {
                fprintf(stderr, "++++We achieved EOF without matching -- reject this state\n");
            }

            /* Go to the next recovery state.  To guarantee that state set does
               not grows to much we don't push secondary error recovery
               states without matching in primary error recovery state.
               So we can say that state set length at most twice length of
               tokens array.*/
            continue;
        }

        /* Shift the found token.*/
        YaepSymbol *NEXT_TERMINAL = NULL;
        if (ps->tok_i + 1 < ps->input_len)
        {
            NEXT_TERMINAL = ps->input[ps->tok_i + 1].symb;
        }
        complete_and_predict_new_state_set(ps, ps->new_set, ps->scan_cspcs, num_scan_cspcs, ps->input[ps->tok_i].symb, NEXT_TERMINAL);
        ps->state_sets[++ps->state_set_k] = ps->new_set;

        if (ps->run.debug)
        {
            fprintf(stderr, "++++++++Building new set=%d\n", ps->state_set_k);
            if (ps->run.debug)
            {
                // print_state_set(ps, stderr, ps->new_set, ps->state_set_k, ps->run.debug, ps->run.debug);
            }
        }

        num_matched_input = 0;
        for(;;)
        {

            if (ps->run.debug)
            {
                fprintf(stderr, "++++++Matching=%d ", ps->tok_i);
                // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
                fprintf(stderr, "\n");
            }

            num_matched_input++;
            if (num_matched_input >= ps->run.grammar->recovery_token_matches)
            {
                break;
            }
            ps->tok_i++;
            if (ps->tok_i >= ps->input_len)
            {
                break;
            }
            /* Push secondary recovery state(with error in set).*/
            if (core_symb_to_predcomps_find(ps, ps->new_core, ps->run.grammar->term_error) != NULL)
            {
                if (ps->run.debug)
                {
                    fprintf(stderr, "++++Found secondary state: original set=%d, tok=%d, ",
                            state.last_original_state_set_el, ps->tok_i);
                    // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
                    fprintf(stderr, "\n");
                }

                push_recovery_state(ps, state.last_original_state_set_el, cost);
            }
            int num_scan_cspcs = find_scan_cspcs(ps, ps->new_core, ps->input[ps->tok_i].symb);
            if (num_scan_cspcs == 0)
            {
                break;
            }
            YaepSymbol *NEXT_TERMINAL = NULL;
            if (ps->tok_i + 1 < ps->input_len)
            {
                NEXT_TERMINAL = ps->input[ps->tok_i + 1].symb;
            }
            complete_and_predict_new_state_set(ps, ps->new_set, ps->scan_cspcs, num_scan_cspcs, ps->input[ps->tok_i].symb, NEXT_TERMINAL);
            ps->state_sets[++ps->state_set_k] = ps->new_set;
        }
        if (num_matched_input >= ps->run.grammar->recovery_token_matches || ps->tok_i >= ps->input_len)
        {
            /* We found an error recovery.  Compare costs.*/
            if (best_cost > cost)
            {

                if (ps->run.debug)
                {
                    fprintf(stderr, "++++Ignore %d tokens(the best recovery now): Save it:\n", cost);
                }
                best_cost = cost;
                found = true;
                if (ps->tok_i == ps->input_len)
                {
                    ps->tok_i--;
                }
               *start = ps->recovery_start_tok_i - state.backward_move_cost;
               *stop = *start + cost;
            }
            else if (ps->run.debug)
            {
                fprintf(stderr, "++++Ignore %d tokens(worse recovery)\n", cost);
            }
        }
        else if (cost < best_cost && ps->run.debug)
            fprintf(stderr, "++++No %d matched tokens  -- reject this state\n",
                     ps->run.grammar->recovery_token_matches);

    }

    if (ps->run.debug)
        fprintf(stderr, "\n++Finishing error recovery: Restore original state\n");

    // The best recovery found, if any, is only reported, restore the original state.
    restore_original_sets(ps, ps->recovery_start_set_k);
    ps->state_set_k = ps->recovery_start_set_k;
    ps->tok_i = ps->recovery_start_tok_i;

    if (ps->run.debug)
    {
        fprintf(stderr, "\n++Error recovery end: curr token %d=", ps->tok_i);
        // TODO symbol_print(stderr, ps->input[ps->tok_i].symb, true);
        fprintf(stderr, ", Current set=%d:\n", ps->state_set_k);
        if (ps->run.debug)
        {
            /*print_state_set(ps, stderr, ps->state_sets[ps->state_set_k],
              ps->state_set_k, ps->run.debug, ps->run.debug);*/
        }
    }

    OS_DELETE(ps->recovery_state_tail_sets);
    return found;
}

/* Initialize work with error recovery.*/
static void error_recovery_init(YaepParseState *ps)
{
    VLO_CREATE(ps->original_state_set_tail_stack, ps->run.grammar->alloc, 4096);
    VLO_CREATE(ps->recovery_state_stack, ps->run.grammar->alloc, 4096);
}

/* Finalize work with error recovery.*/
static void free_error_recovery(YaepParseState *ps)
{
    VLO_DELETE(ps->recovery_state_stack);
    VLO_DELETE(ps->original_state_set_tail_stack);
}

#endif // YAEP_MODULE
