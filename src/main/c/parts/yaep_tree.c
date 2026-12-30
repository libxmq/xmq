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

#ifndef BUILDING_DIST_XMQ

#include <stdbool.h>
#include "yaep_cspc.h"
#include "yaep_print.h"
#include "yaep_structs.h"
#include "yaep_tree.h"
#include "yaep_util.h"

#endif

#ifdef YAEP_TREE_MODULE

static unsigned parse_state_hash(hash_table_entry_t s)
{
    YaepParseTreeBuildState*state =((YaepParseTreeBuildState*) s);

    /* The table contains only states with dot at the end of rule. */
    assert(state->dot_j == state->rule->rhs_len);
    return((((jauquet_prime_mod32* hash_shift +
             (unsigned)(size_t) state->rule)* hash_shift +
             state->from_i)* hash_shift + state->state_set_k)* hash_shift + state->loop_context);
}

static bool parse_state_eq(hash_table_entry_t s1, hash_table_entry_t s2)
{
    YaepParseTreeBuildState*state1 =((YaepParseTreeBuildState*) s1);
    YaepParseTreeBuildState*state2 =((YaepParseTreeBuildState*) s2);

    /* The table contains only states with dot at the end of rule.*/
    assert(state1->dot_j == state1->rule->rhs_len
            && state2->dot_j == state2->rule->rhs_len);
    return(state1->rule == state2->rule && state1->from_i == state2->from_i
            && state1->state_set_k == state2->state_set_k
            && state1->loop_context == state2->loop_context);
}

/* About splits.

   A split is one way to divide the same text between the symbols of one alternative. With

       s = 'c', s, s | .

   and the input ccc, the first alternative reads a c, then the two s share the remaining cc:
   nothing and cc, c and c, or cc and nothing. These are three splits of the same alternative, only
   the border between the two s moves. An s over cc has two splits of its own, so ccc has 2+1+2 = 5
   parses. The other kind of ambiguity is when different alternatives match the same text.

   A priority can not choose between splits, since they are the same alternative. A cost can, it is
   the sum of everything inside. A controlled ambiguity (=*) keeps the cheapest split of each
   alternative. When nothing decides the splits are tied, and the parse is ambiguous.

   The grammar above is a bad one, s = 'c'*. matches the same with a single parse. Here nothing in the
   text shows where the first s ends, and there are 14 parses of cccc and 42 of ccccc. It is only
   the smallest grammar that has the problem. The same mistake in real grammars:

       a = ws, 'x', ws. s = a, a.      The spaces between two a. Have ws only at the end of each token.
       s = word+. word = [L]+.         Is abc one word, two or three? Use word = [L]+, ![L].
       e = e, '+', e | [Nd].           1+2+3 is (1+2)+3 or 1+(2+3). Use e = e, '+', t | t. t = [Nd].

   So a tied split is usually a sign that the grammar should be fixed, and ixml:state="ambiguous"
   tells so. The exception is a text that really is ambiguous, where all the readings are wanted, or
   where a cost chooses between them.

   All splits must be found here anyway: any grammar is allowed, --ixml-all-parses promises all the
   parses, and with a split missing a cost could choose the wrong tree without any warning. */

/* A rule translated over a span of the input: the original node and its copies, one for each split
   of the input among the symbols of the rule. Only used when all parses are built. */
typedef struct YaepSplits
{
    YaepRule *rule;
    // The original node, the head of the next_copy list.
    YaepTreeNode *first;
    // Another parent has reused the translation, it got the splits that were known then.
    bool reused;
    // A split was found after that, so there are parents that lack it.
    bool late;
    // The last list of alternatives the splits were completed in, see add_late_splits.
    int stamp;
} YaepSplits;

/* Zeroed memory for a node or a node name of the parse tree, yaepFreeTree frees it. */
static void *tree_alloc(size_t size)
{
    void *result = calloc(1, size);
    if (result == NULL) exit(1);
    return result;
}

/* The following function initializes work with parser states.*/
static void parse_state_init(YaepParseState *ps)
{
    ps->free_parse_state = NULL;
    OS_CREATE(ps->parse_state_os, ps->run.grammar->alloc, 0);
    if (!ps->run.one_parse_p)
    {
        ps->map_rule_orig_statesetind_to_internalstate =
            create_hash_table(ps->run.grammar->alloc, ps->input_len* 2,
                              (hash_table_hash_function)parse_state_hash,
                              (hash_table_eq_function)parse_state_eq);
    }
}

/* The following function returns new parser state.*/
static YaepParseTreeBuildState *parse_state_alloc(YaepParseState *ps)
{
    YaepParseTreeBuildState*result;

    if (ps->free_parse_state == NULL)
    {
        OS_TOP_EXPAND(ps->parse_state_os, sizeof(YaepParseTreeBuildState));
        result =(YaepParseTreeBuildState*) OS_TOP_BEGIN(ps->parse_state_os);
        OS_TOP_FINISH(ps->parse_state_os);
    }
    else
    {
        result = ps->free_parse_state;
        ps->free_parse_state =(YaepParseTreeBuildState*) ps->free_parse_state->rule;
    }
    return result;
}

/* The following function frees STATE.*/
static void parse_state_free(YaepParseState *ps, YaepParseTreeBuildState*state)
{
    state->rule = (YaepRule*)ps->free_parse_state;
    ps->free_parse_state = state;
}

/* The following function searches for state in the table with the
   same characteristics as "state".  If found, then it returns a pointer
   to the state in the table.  Otherwise the function makes copy of
  *STATE, inserts into the table and returns pointer to copied state.
   In the last case, the function also sets up*NEW_P.*/
static YaepParseTreeBuildState *parse_state_insert(YaepParseState *ps, YaepParseTreeBuildState *state, bool *new_p)
{
    YaepParseTreeBuildState **entry = (YaepParseTreeBuildState**)find_hash_table_entry(
        ps->map_rule_orig_statesetind_to_internalstate,
        state,
        true);

    *new_p = false;

    if (*entry != NULL)
    {
        return *entry;
    }

    *new_p = true;

    /* We make copy because state_set_k can be changed in further processing state. */
    *entry = parse_state_alloc(ps);
    **entry = *state;

    return *entry;
}

static void free_parse_state(YaepParseState *ps)
{
    if (!ps->run.one_parse_p)
    {
        delete_hash_table(ps->map_rule_orig_statesetind_to_internalstate);
    }
    OS_DELETE(ps->parse_state_os);
}

/* The following function places translation NODE into *PLACE and
   creates alternative nodes if it is necessary. */
static void place_translation(YaepParseState *ps, YaepTreeNode **place, YaepTreeNode *node)
{
    YaepTreeNode *alt, *next_alt;

    assert(place != NULL);
    if (*place == NULL)
    {
        *place = node;
        return;
    }
    /* The translation is a DAG and the same (memoized) translation can be
       reached through several derivation paths that differ only in hidden
       bookkeeping. Alternatives referring to the same node are the same
       parse, adding it again would report a false ambiguity. */
    if (*place == node) return;
    if ((*place)->type == YAEP_ALT)
    {
        for (YaepTreeNode *a = *place; a != NULL; a = a->val.alt.next)
        {
            if (a->val.alt.node == node) return;
        }
    }
    /* We need an alternative.*/

    ps->n_parse_alt_nodes++;

    alt =(YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode));
    alt->type = YAEP_ALT;
    alt->val.alt.node = node;
    alt->val.alt.pruned = false;
    alt->val.alt.packed = (*place)->type == YAEP_ALT && (*place)->val.alt.packed;
    if ((*place)->type == YAEP_ALT)
    {
        alt->val.alt.next =*place;
    }
    else
    {
        /* We need alternative node for the 1st
           alternative too.*/
        ps->n_parse_alt_nodes++;
        next_alt = alt->val.alt.next = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode));
        next_alt->type = YAEP_ALT;
        next_alt->val.alt.node =*place;
        next_alt->val.alt.next = NULL;
        next_alt->val.alt.packed = false;
        next_alt->val.alt.pruned = false;
    }
   *place = alt;
}

/* A copy of the node of a rule, for another split of the input. Sets *late if the translation has
   already been reused by a parent, which then lacks this split. */
static YaepTreeNode *copy_anode(YaepParseState *ps,
                                YaepTreeNode **place,
                                YaepTreeNode *anode,
                                YaepRule *rule,
                                int rhs_offset,
                                bool *late)
{
    YaepTreeNode*node;
    int i;

    node = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode) + sizeof(YaepTreeNode*) * (rule->trans_len + 1));
   *node =*anode;
    node->val.anode.children = ((YaepTreeNode**)((char*) node + sizeof(YaepTreeNode)));
    for(i = 0; i <= rule->trans_len; i++)
    {
        node->val.anode.children[i] = anode->val.anode.children[i];
    }
    node->val.anode.children[rhs_offset] = NULL;
    // Link the copy to the original, so that a parent that reuses the translation
    // of the original (parse_state_insert) also gets this alternative.
    node->val.anode.next_copy = anode->val.anode.next_copy;
    anode->val.anode.next_copy = node;
    node->val.anode.next_variant = NULL;
    YaepSplits *splits = node->val.anode.splits;
    if (splits != NULL && splits->reused) splits->late = *late = true;
    place_translation(ps, place, node);

    return node;
}


/* The completed dotted rule at index i of the completions of symb in the set at
   state_set_k, if it is a translation of symb at pos_j of the rule that started at
   from_i: the set at its origin predicted it from the rule. Returns NULL if not.
   *out_from_i is the origin of the completed dotted rule. */
static YaepDottedRule *tree_candidate(YaepParseState *ps, YaepStateSet *set, int state_set_k,
                                      YaepCoreSymbToPredComps *core_symb_to_predcomps, int i,
                                      YaepSymbol *symb, YaepRule *rule, int pos_j, int from_i,
                                      int *out_from_i)
{
    YaepStateSetCore *set_core = set->core;
    int rule_index_in_core = core_symb_to_predcomps->completions.ids[i];
    YaepDottedRule *dotted_rule = set_core->dotted_rules[rule_index_in_core];
    int dotted_rule_from_i;
    if (rule_index_in_core < set_core->num_started_dotted_rules)
    {
        // The state_set_k is the position of the state set, ie the to_i of the Earley item.
        // Now subtract the matched length from this to_i to get the from_i
        // which is the origin.
        dotted_rule_from_i = state_set_k - set->matched_lengths[rule_index_in_core];
    } else
    if (rule_index_in_core < set_core->num_all_matched_lengths)
    {
        // A not-yet-started noninitial item: it was made in this set by moving the dot of
        // a started item, its parent, over nonterminals that match the empty input. It
        // starts where its parent starts, so it has the parent's matched length.
        dotted_rule_from_i = state_set_k - set->matched_lengths[set_core->to_parent_rule_index[rule_index_in_core]];
    } else
    {
        dotted_rule_from_i = state_set_k;
    }

    YaepStateSet *check_set = ps->state_sets[dotted_rule_from_i];
    YaepStateSetCore *check_set_core = check_set->core;
    YaepCoreSymbToPredComps *check_core_symb_to_predcomps = core_symb_to_predcomps_find(ps, check_set_core, symb);
    assert(check_core_symb_to_predcomps != NULL);
    bool found = false;
    for (int j = 0; j < check_core_symb_to_predcomps->predictions.len; j++)
    {
        int rule_index_in_check_core = check_core_symb_to_predcomps->predictions.ids[j];
        YaepDottedRule *check_dotted_rule = check_set->core->dotted_rules[rule_index_in_check_core];
        if (check_dotted_rule->rule != rule || check_dotted_rule->dot_j != pos_j)
        {
            continue;
        }
        int check_dotted_rule_from_i = dotted_rule_from_i;
        if (rule_index_in_check_core < check_set_core->num_all_matched_lengths)
        {
            if (rule_index_in_check_core < check_set_core->num_started_dotted_rules)
            {
                check_dotted_rule_from_i = dotted_rule_from_i - check_set->matched_lengths[rule_index_in_check_core];
            } else
            {
                check_dotted_rule_from_i = (dotted_rule_from_i
                                - check_set->matched_lengths[check_set_core->to_parent_rule_index[rule_index_in_check_core]]);
            }
        }
        if (check_dotted_rule_from_i == from_i)
        {
            found = true;
            break;
        }
    }
    *out_from_i = dotted_rule_from_i;
    return found ? dotted_rule : NULL;
}

/* Returns true if the state, or a state it is built for, processes the rule over from_i..to_i,
   ie choosing the rule again would go round a loop of the grammar. The build stack also has
   the other alternatives of the states (when several parses are kept), they do not count. */
static bool rule_is_being_built(YaepParseTreeBuildState *state, YaepParseTreeBuildState *root,
                                YaepRule *rule, int from_i, int to_i)
{
    for (; state != root; state = state->parent_anode_state)
    {
        if (state->rule == rule && state->from_i == from_i && state->to_i == to_i) return true;
    }
    return false;
}

/* The cost of going round the loop once more, when rule_is_being_built found the rule: the sum
   of the costs of the rules from the state up to the state that processes the rule, since a tree
   that goes round the loop again repeats all of them. */
static int loop_cost(YaepParseTreeBuildState *state, YaepParseTreeBuildState *root,
                     YaepRule *rule, int from_i, int to_i)
{
    int cost = 0;
    for (; state != root; state = state->parent_anode_state)
    {
        cost += state->rule->anode_cost;
        if (state->rule == rule && state->from_i == from_i && state->to_i == to_i) break;
    }
    return cost;
}

#define MAX_LOOP_CONTEXT 16

/* A set of rules, sorted by address. */
typedef struct
{
    int num;
    YaepRule *rules[MAX_LOOP_CONTEXT];
} YaepLoopContext;

/* The tree builder works top-down from the start rule. A state is a rule over a span of the
   input with a dot that moves from the end of the rule to its start: each step looks at the
   symbol before the dot, a terminal is placed directly, a nonterminal pushes a state for each
   candidate rule that matched it there. The current state is always the top of the stack. */
typedef struct
{
    YaepParseState *ps;
    // The states being built, YaepParseTreeBuildState*.
    vlo_t stack;
    // The states of the current nonterminal step, one per origin of the candidates (all parses).
    vlo_t orig_states;
    // The sets of rules found by loop_context, YaepLoopContext (all parses).
    vlo_t loop_contexts;
    // The terminal node of every input position, shared by the parses (all parses).
    YaepTreeNode **term_nodes;
    YaepTreeNode *empty_node;
    bool *ambiguous_p;
    // A rule could only be built by going round a loop, the result has dead nodes.
    bool dead_end;
    // Some splits were found after their translation had been reused, see add_late_splits.
    bool late_splits;
    // The root state and node, the result tree is the only child of the root node.
    YaepParseTreeBuildState root_state;
    YaepTreeNode root_anode;
} YaepTreeBuilder;

/* A rule that matched the nonterminal before the dot, and its origin. */
typedef struct
{
    YaepDottedRule *dotted_rule;
    int from_i;
} YaepTreeCandidate;

/* Walks the completions of a nonterminal that are candidates for the current step. */
typedef struct
{
    YaepStateSet *set;
    YaepCoreSymbToPredComps *cspc;
    // The end and the origin of the state when the step started.
    int k, from_i;
    int i;
    int best_empty;
    // A candidate was skipped since it goes round a loop.
    bool loop_skipped;
} YaepCandidateIterator;

/* Are all parses kept (with ALT nodes) at this state, or only the first one? */
static bool keep_all_parses(YaepTreeBuilder *tb, YaepParseTreeBuildState *state)
{
    (void)state;
    return !tb->ps->run.one_parse_p;
}

static YaepParseTreeBuildState *top_state(YaepTreeBuilder *tb)
{
    return ((YaepParseTreeBuildState**)VLO_BOUND(tb->stack))[-1];
}

static bool stack_empty(YaepTreeBuilder *tb)
{
    return VLO_LENGTH(tb->stack) == 0;
}

/* Push a new (uninitialized) state, it becomes the current state. */
static YaepParseTreeBuildState *push_state(YaepTreeBuilder *tb)
{
    YaepParseTreeBuildState *state = parse_state_alloc(tb->ps);
    VLO_EXPAND(tb->stack, sizeof(YaepParseTreeBuildState*));
    ((YaepParseTreeBuildState**)VLO_BOUND(tb->stack))[-1] = state;
    return state;
}

/* Pop and free the current state. */
static void pop_state(YaepTreeBuilder *tb)
{
    YaepParseTreeBuildState *state = top_state(tb);
    VLO_SHORTEN(tb->stack, sizeof(YaepParseTreeBuildState*));
    parse_state_free(tb->ps, state);
}

/* Push the state of a candidate rule over from_i..state_set_k, with the dot at the end. */
static YaepParseTreeBuildState *push_rule_state(YaepTreeBuilder *tb, YaepTreeCandidate *cand, int state_set_k)
{
    YaepParseTreeBuildState *state = push_state(tb);
    state->rule = cand->dotted_rule->rule;
    state->dotted_rule = cand->dotted_rule;
    state->dot_j = cand->dotted_rule->dot_j;
    state->from_i = cand->from_i;
    state->state_set_k = state_set_k;
    state->to_i = state_set_k;
    state->loop_context = 0;
    return state;
}

/* The place of the translation of the symbol at rhs_offset of the rule of the state. A state
   without a node of its own (a rule without an abstract node) places it in its parent. */
static YaepTreeNode **child_place(YaepParseTreeBuildState *state, int rhs_offset)
{
    if (state->anode != NULL) return state->anode->val.anode.children + rhs_offset;
    return state->parent_anode_state->anode->val.anode.children + state->parent_rhs_offset;
}

/* Does the symbol at rhs_offset of the rule of the state get a translation? */
static bool wants_translation(YaepParseTreeBuildState *state, int rhs_offset)
{
    return state->parent_anode_state->anode != NULL && rhs_offset >= 0;
}

static void place_empty(YaepTreeBuilder *tb, YaepTreeNode **place)
{
    place_translation(tb->ps, place, tb->empty_node);
    tb->empty_node->val.nil.used = 1;
}

static void builder_init(YaepTreeBuilder *tb, YaepParseState *ps, YaepTreeNode *empty_node, bool *ambiguous_p)
{
    tb->ps = ps;
    tb->empty_node = empty_node;
    tb->ambiguous_p = ambiguous_p;
    tb->dead_end = false;
    tb->late_splits = false;
    tb->term_nodes = NULL;
    VLO_CREATE(tb->stack, ps->run.grammar->alloc, 10000);
    if (!ps->run.one_parse_p)
    {
        // The terminal nodes are shared by the parses.
        size_t size = ps->input_len * sizeof(YaepTreeNode*);
        tb->term_nodes = (YaepTreeNode**)yaep_malloc(ps->run.grammar->alloc, size);
        memset(tb->term_nodes, 0, size);
        VLO_CREATE(tb->orig_states, ps->run.grammar->alloc, 0);
        VLO_CREATE(tb->loop_contexts, ps->run.grammar->alloc, 0);
    }
}

static void builder_free(YaepTreeBuilder *tb)
{
    VLO_DELETE(tb->stack);
    if (!tb->ps->run.one_parse_p)
    {
        VLO_DELETE(tb->orig_states);
        VLO_DELETE(tb->loop_contexts);
        yaep_free(tb->ps->run.grammar->alloc, tb->term_nodes);
    }
}

/* Push the state of the start rule, its translation becomes *result. */
static void push_start_state(YaepTreeBuilder *tb, YaepTreeNode **result, YaepDottedRule *dotted_rule)
{
    YaepParseState *ps = tb->ps;
    // The root abstract node points to the result tree pointer.
    tb->root_anode.val.anode.children = result;
    // The root state points to the root abstract node.
    tb->root_state.anode = &tb->root_anode;
    tb->root_state.trace_step = 0;

    YaepTreeCandidate start = { dotted_rule, 0 };
    YaepParseTreeBuildState *state = push_rule_state(tb, &start, ps->tok_i);
    state->parent_anode_state = &tb->root_state;
    state->parent_rhs_offset = 0;
    state->anode = NULL;

    trace_tree_step(ps, state);
}

/* All symbols of the rule of the state are done, pop it. */
static void finish_state(YaepTreeBuilder *tb, YaepParseTreeBuildState *state)
{
    YaepRule *rule = state->rule;
    YaepTreeNode *anode = state->anode;
    YaepTreeNode *parent_anode = state->parent_anode_state->anode;
    int parent_rhs_offset = state->parent_rhs_offset;

    pop_state(tb);

    if (parent_anode != NULL && rule->trans_len == 0 && anode == NULL)
    {
        // The rule translates to nothing, the parent gets the empty node.
        place_empty(tb, parent_anode->val.anode.children + parent_rhs_offset);
    }
    else if (anode != NULL)
    {
        /* Change NULLs into empty nodes.  We can not make it
           the first time because when building several parses
           the NULL means flag of absence of translations(see
           function `place_translation'). */
        for (int i = 0; i < rule->trans_len; i++)
        {
            if (anode->val.anode.children[i] == NULL)
            {
                anode->val.anode.children[i] = tb->empty_node;
                tb->empty_node->val.nil.used = 1;
            }
        }
    }
}

/* The terminal node for the input at position k, matched by symb at pos_j of rule. */
static YaepTreeNode *term_node(YaepTreeBuilder *tb, YaepParseTreeBuildState *state, YaepSymbol *symb, YaepRule *rule, int pos_j, int k)
{
    YaepParseState *ps = tb->ps;
    char mark = rule->marks ? rule->marks[pos_j] : 0;
    YaepTreeNode *node;
    if (keep_all_parses(tb, state) && (node = tb->term_nodes[k]) != NULL && node->val.terminal.mark == mark)
    {
        // Reuse the existing terminal node, it has the same ixml mark. A rule that
        // deletes the terminal (-'x') and a rule that keeps it can both use the same
        // input position, eg alternatives with different costs, then they need
        // different nodes, otherwise the chosen tree can lose (or get) the text.
        return node;
    }
    ps->n_parse_term_nodes++;
    node = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode));
    node->type = YAEP_TERM;
    // A class terminal (eg the ixml charset [L]) gets the code of the input terminal it scanned.
    node->val.terminal.code = symb->u.terminal.is_class ? ps->input[k].symb->u.terminal.code : symb->u.terminal.code;
    // Copy the ixml mark from the rhs position on to the terminal.
    node->val.terminal.mark = mark;
    if (keep_all_parses(tb, state) && tb->term_nodes[k] == NULL)
    {
        tb->term_nodes[k] = node;
    }
    return node;
}

/* The symbol before the dot is a terminal: it matched the input just before state_set_k. */
static void step_terminal(YaepTreeBuilder *tb, YaepParseTreeBuildState *state, int pos_j, YaepSymbol *symb)
{
    // The input terminal is symb, or a member of symb when symb is a class.
    int k = state->state_set_k - 1;
    int rhs_offset = state->rule->order[pos_j];
    if (wants_translation(state, rhs_offset))
    {
        YaepTreeNode *node = term_node(tb, state, symb, state->rule, pos_j, k);
        place_translation(tb->ps, child_place(state, rhs_offset), node);
    }
    if (pos_j != 0)
    {
        state->state_set_k = k;
    }
}

/* A nonterminal on a loop, eg A: B. B: A; ., can go round the loop over the empty
   input. Then the rule that derives the empty input in the fewest steps is used,
   it can not lead back (a greedy choice could lead into a loop where every rule is
   already being built). The parse is ambiguous anyway (loop_ambiguous_p), other
   nonterminals keep the first candidate and the detection of ambiguity. It is not used
   when all parses, or all alternatives of a controlled ambiguity, are kept.
   Returns the index of that completion, or -1. */
static int best_empty_candidate(YaepTreeBuilder *tb, YaepParseTreeBuildState *state, int pos_j, YaepSymbol *symb,
                                YaepStateSet *set, YaepCoreSymbToPredComps *cspc)
{
    YaepParseState *ps = tb->ps;
    int best_empty = -1;
    if (!symb->u.nonterminal.loop_p || symb->u.nonterminal.packed_p || keep_all_parses(tb, state)) return -1;

    int best_height = INT_MAX;
    for (int i = 0; i < cspc->completions.len; i++)
    {
        int from = 0;
        YaepDottedRule *d = tree_candidate(ps, set, state->state_set_k, cspc, i, symb, state->rule, pos_j,
                                           state->from_i, &from);
        if (d == NULL || from != state->state_set_k) continue;
        if (d->rule->empty_height < best_height)
        {
            best_height = d->rule->empty_height;
            best_empty = i;
        }
    }
    return best_empty;
}

/* The next candidate for the nonterminal symb at pos_j of the rule of the state. Returns
   false when there are no more. */
static bool next_candidate(YaepTreeBuilder *tb, YaepParseTreeBuildState *state, int pos_j, YaepSymbol *symb,
                           YaepCandidateIterator *it, YaepTreeCandidate *cand)
{
    YaepParseState *ps = tb->ps;
    int k = it->k;
    while (it->i < it->cspc->completions.len)
    {
        int i = it->i++;
        int from_i;
        YaepDottedRule *dotted_rule = tree_candidate(ps, it->set, k, it->cspc, i, symb, state->rule, pos_j,
                                                     it->from_i, &from_i);
        if (dotted_rule == NULL) continue;
        if (it->best_empty >= 0 && from_i == k && i != it->best_empty)
        {
            // Over the empty input use the rule that derives it in the fewest steps.
            ps->loop_ambiguous_p = true;
            continue;
        }
        if (dotted_rule->rule->lhs->u.nonterminal.loop_p &&
            rule_is_being_built(state, &tb->root_state, dotted_rule->rule, from_i, k))
        {
            // A nonterminal that derives itself without consuming input: the
            // input has infinitely many trees. Do not repeat a rule over the same
            // input that is already being built, that is going round the loop.
            // With costs, a loop that costs more than 0 is never the cheapest tree,
            // so it does not make the parse ambiguous (D127).
            if (!ps->run.cost_p || loop_cost(state, &tb->root_state, dotted_rule->rule, from_i, k) == 0)
            {
                ps->loop_ambiguous_p = true;
            }
            it->loop_skipped = true;
            continue;
        }
        cand->dotted_rule = dotted_rule;
        cand->from_i = from_i;
        return true;
    }
    return false;
}

/* A further candidate was found for the same nonterminal: the parse is ambiguous here.
   Returns true if the candidate is translated too (all parses are kept). */
static bool report_ambiguity(YaepTreeBuilder *tb, YaepParseTreeBuildState *state, int n_candidates)
{
    debug("ixml.bt.info=", "n_candidates=%d -> ambiguous=true", n_candidates);
    *tb->ambiguous_p = true;
    return keep_all_parses(tb, state);
}

/* The state that continues with the symbols before the nonterminal when the candidate starts
   at from_i. The first candidate moves the state itself to from_i. A later candidate with
   another origin splits the input differently, it gets a copy of the state (and of its node),
   with the same origin it shares the state of the earlier candidate. */
static YaepParseTreeBuildState *state_for_origin(YaepTreeBuilder *tb, YaepParseTreeBuildState *orig_state,
                                                 int rhs_offset, int from_i, int n_candidates)
{
    if (n_candidates == 0) return orig_state;
    assert(keep_all_parses(tb, orig_state));
    if (n_candidates == 1)
    {
        VLO_EXPAND(tb->orig_states, sizeof(YaepParseTreeBuildState*));
        ((YaepParseTreeBuildState**)VLO_BOUND(tb->orig_states))[-1] = orig_state;
    }
    YaepParseTreeBuildState **states = (YaepParseTreeBuildState**)VLO_BEGIN(tb->orig_states);
    for (int j = VLO_LENGTH(tb->orig_states) / sizeof(YaepParseTreeBuildState*) - 1; j >= 0; j--)
    {
        // [A -> x., n] & [A -> y., n]
        if (states[j]->state_set_k == from_i) return states[j];
    }
    // [A -> x., n] & [A -> y., m] where n != m: a state of its own.
    YaepParseTreeBuildState *state = push_state(tb);
    *state = *orig_state;
    state->state_set_k = from_i;
    if (orig_state->anode != NULL)
    {
        YaepTreeNode *parent_anode = orig_state->parent_anode_state->anode;
        state->anode = copy_anode(tb->ps, parent_anode->val.anode.children + orig_state->parent_rhs_offset,
                                  orig_state->anode, orig_state->rule, rhs_offset, &tb->late_splits);
    }
    VLO_EXPAND(tb->orig_states, sizeof(YaepParseTreeBuildState*));
    ((YaepParseTreeBuildState**)VLO_BOUND(tb->orig_states))[-1] = state;
    return state;
}

/* The mark of the translation of child_rule at pos_j of rule: the mark of the rhs position
   (-x ^x @x) overrides the mark of the rule. */
static char anode_mark(YaepRule *rule, int pos_j, YaepRule *child_rule)
{
    if (rule->marks && rule->marks[pos_j]) return rule->marks[pos_j];
    return child_rule->mark;
}

/* A new abstract node for the rule of the child state, placed at pos_j of rule. */
static YaepTreeNode *new_anode(YaepTreeBuilder *tb, YaepParseTreeBuildState *child, YaepParseTreeBuildState *table_state,
                               YaepParseTreeBuildState *curr, YaepRule *rule, int pos_j, int rhs_offset)
{
    YaepParseState *ps = tb->ps;
    YaepRule *child_rule = child->rule;
    ps->n_parse_abstract_nodes++;
    YaepTreeNode *node = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode) + sizeof(YaepTreeNode*) * (child_rule->trans_len + 1));
    node->type = YAEP_ANODE;
    child->anode = node;
    if (table_state != NULL)
    {
        table_state->anode = node;
        OS_TOP_EXPAND(ps->parse_state_os, sizeof(YaepSplits));
        YaepSplits *splits = (YaepSplits*)OS_TOP_BEGIN(ps->parse_state_os);
        OS_TOP_FINISH(ps->parse_state_os);
        memset(splits, 0, sizeof(*splits));
        splits->rule = child_rule;
        splits->first = node;
        node->val.anode.splits = splits;
    }
    if (rule->aliases && rule->aliases[pos_j])
    {
        // IXML Use the rhs alias as name, e.g. @a>b.
        // The tree owns its node names (they are freed with it)
        // so allocate a copy of the alias for this node.
        const char *alias = rule->aliases[pos_j];
        char *name = (char*)tree_alloc(strlen(alias) + 1);
        strcpy(name, alias);
        node->val.anode.name = name;
    }
    else
    {
        if (child_rule->caller_anode == NULL)
        {
            child_rule->caller_anode = (char*)tree_alloc(strlen(child_rule->anode) + 1);
            strcpy(child_rule->caller_anode, child_rule->anode);
        }
        node->val.anode.name = child_rule->caller_anode;
    }
    node->val.anode.cost = child_rule->anode_cost;
    node->val.anode.prio = child_rule->prio;
    node->val.anode.position = child_rule->position;
    node->val.anode.next_copy = NULL;
    // IXML Copy the rule name mark to the generated abstract node, or the mark of the rhs position.
    node->val.anode.mark = anode_mark(rule, pos_j, child_rule);
    node->val.anode.children = (YaepTreeNode**)((char*)node + sizeof(YaepTreeNode));
    for (int k = 0; k <= child_rule->trans_len; k++)
    {
        node->val.anode.children[k] = NULL;
    }
    if (curr->anode == NULL)
    {
        child->parent_anode_state = curr->parent_anode_state;
        child->parent_rhs_offset = curr->parent_rhs_offset;
    }
    else
    {
        child->parent_anode_state = curr;
        child->parent_rhs_offset = rhs_offset;
    }
    trace_tree_step(ps, child);
    node->val.anode.trace_step = child->trace_step;
    if (table_state != NULL)
    {
        table_state->trace_step = child->trace_step;
    }
    return node;
}

static bool has_mark_and_name(YaepTreeNode *node, char mark, const char *name)
{
    return node->val.anode.mark == mark &&
        (!name || !node->val.anode.name || !strcmp(node->val.anode.name, name));
}

/* The node with this mark and name: the node itself, or a copy sharing its children. There is only
   one copy for each mark and name, so place_translation sees when it is placed again. */
static YaepTreeNode *variant_for_mark(YaepParseState *ps, YaepTreeNode *node, YaepRule *child_rule, char mark, const char *name)
{
    for (YaepTreeNode *v = node; v != NULL; v = v->val.anode.next_variant)
    {
        if (has_mark_and_name(v, mark, name)) return v;
    }
    ps->n_parse_abstract_nodes++;
    // Room for the children, they are copied when the tree is built.
    YaepTreeNode *copy = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode) + sizeof(YaepTreeNode*) * (child_rule->trans_len + 1));
    *copy = *node; // Until then the children array is shared, it is filled in place.
    copy->val.anode.next_copy = NULL;
    node->val.anode.next_variant = copy; // The copy got the rest of the list from the node.
    if (ps->anode_copies_n == ps->anode_copies_cap)
    {
        ps->anode_copies_cap = ps->anode_copies_cap ? 2*ps->anode_copies_cap : 64;
        ps->anode_copies = (YaepTreeNode**)realloc(ps->anode_copies, ps->anode_copies_cap * sizeof(YaepTreeNode*));
        assert(ps->anode_copies);
    }
    ps->anode_copies[ps->anode_copies_n++] = copy;
    copy->val.anode.mark = mark;
    if (name && strcmp(node->val.anode.name, name))
    {
        char *n = (char*)tree_alloc(strlen(name) + 1);
        strcpy(n, name);
        copy->val.anode.name = n;
    }
    return copy;
}

/* The rule over this span has been translated before (it is in the sharing table). Returns
   the node to place; the other copies of the translation are placed here as alternatives. */
static YaepTreeNode *reuse_translation(YaepTreeBuilder *tb, YaepParseTreeBuildState *table_state, YaepRule *rule, int pos_j,
                                       YaepTreeNode **place)
{
    YaepRule *child_rule = table_state->rule;
    // The translation is shared by every parent that uses this rule over the
    // same input, but the ixml mark (-x ^x @x) and the alias (x>y) belong to
    // the parent's rhs position. When they differ from the node's, use a copy
    // with the same children, otherwise eg a cheaper alternative that uses x
    // gets the -x of a more expensive alternative that was built first.
    char want_mark = anode_mark(rule, pos_j, child_rule);
    const char *want_name = (rule->aliases && rule->aliases[pos_j]) ? rule->aliases[pos_j] : child_rule->anode;
    YaepTreeNode *node = NULL;
    // The translation is the original node and its copies, one for each split
    // of the input among the symbols of the rule, eg x* over 1;1; is both
    // x(1;1;) and x(1;) x(1;). They are all alternatives here too, otherwise
    // this parent only gets the first split, even if another one costs less.
    // The translation can still wait on the stack to be built, then add_late_splits
    // adds the splits that are found later.
    table_state->anode->val.anode.splits->reused = true;
    for (YaepTreeNode *v = table_state->anode; v != NULL; v = v->val.anode.next_copy)
    {
        node = variant_for_mark(tb->ps, v, child_rule, want_mark, want_name);
        // The last one is placed by the caller, like a new translation.
        if (v->val.anode.next_copy != NULL) place_translation(tb->ps, place, node);
    }
    return node;
}

/* Mark the alternatives (if there are several) of a controlled ambiguity. */
static void mark_packed(YaepTreeNode *node)
{
    for (; node != NULL && node->type == YAEP_ALT; node = node->val.alt.next) node->val.alt.packed = true;
}

/* A rule can not contain itself over the same input, so what a nonterminal on a loop can be
   translated to depends on the rules that are being built over the same input. The translation
   can only be shared where this is the same set of rules.
   Returns the number of the set, 0 if it is empty, or -1 if it is too large to be shared. */
static int loop_context(YaepTreeBuilder *tb, YaepParseTreeBuildState *child, YaepParseTreeBuildState *curr)
{
    if (!child->rule->lhs->u.nonterminal.loop_p) return 0;

    YaepLoopContext c;
    memset(&c, 0, sizeof(c));
    for (YaepParseTreeBuildState *s = curr; s != &tb->root_state; s = s->parent_anode_state)
    {
        if (s->from_i != child->from_i || s->to_i != child->to_i) continue;
        if (!s->rule->lhs->u.nonterminal.loop_p) continue;
        if (c.num == MAX_LOOP_CONTEXT) return -1;
        int i = c.num++;
        for (; i > 0 && (size_t)c.rules[i-1] > (size_t)s->rule; i--) c.rules[i] = c.rules[i-1];
        c.rules[i] = s->rule;
    }
    if (c.num == 0) return 0;

    YaepLoopContext *contexts = (YaepLoopContext*)VLO_BEGIN(tb->loop_contexts);
    int n = VLO_LENGTH(tb->loop_contexts) / sizeof(YaepLoopContext);
    for (int i = 0; i < n; i++)
    {
        if (!memcmp(&contexts[i], &c, sizeof(c))) return i+1;
    }
    VLO_ADD_MEMORY(tb->loop_contexts, &c, sizeof(c));
    return n+1;
}

/* The candidate rule has an abstract node: push its state and place its node, a new one, or the
   one built before for the same rule over the same span (all parses). */
static void translate_node_candidate(YaepTreeBuilder *tb, YaepParseTreeBuildState *curr, YaepTreeCandidate *cand,
                                     int pos_j, int rhs_offset, int k)
{
    YaepParseState *ps = tb->ps;
    YaepRule *rule = curr->rule;
    YaepParseTreeBuildState *child = push_rule_state(tb, cand, k);
    YaepParseTreeBuildState *table_state = NULL;
    bool new_p = true;
    if (keep_all_parses(tb, curr) && (child->loop_context = loop_context(tb, child, curr)) >= 0)
    {
        table_state = parse_state_insert(ps, child, &new_p);
    }
    YaepTreeNode *node;
    if (new_p)
    {
        node = new_anode(tb, child, table_state, curr, rule, pos_j, rhs_offset);
    }
    else
    {
        // We already have the translation. The state was pushed above, pop it before
        // freeing it, otherwise the freed state (with rule overwritten by the free list)
        // is processed.
        pop_state(tb);
        assert(table_state->anode != NULL);
        node = reuse_translation(tb, table_state, rule, pos_j, child_place(curr, rhs_offset));
    }
    place_translation(ps, child_place(curr, rhs_offset), node);
    if (cand->dotted_rule->rule->lhs->u.nonterminal.packed_p) mark_packed(*child_place(curr, rhs_offset));
}

/* Translate one candidate for the nonterminal at pos_j of the rule of curr. */
static void translate_candidate(YaepTreeBuilder *tb, YaepParseTreeBuildState *curr, YaepTreeCandidate *cand,
                                int pos_j, int rhs_offset, int k)
{
    YaepDottedRule *dotted_rule = cand->dotted_rule;
    if (dotted_rule->rule->anode != NULL)
    {
        translate_node_candidate(tb, curr, cand, pos_j, rhs_offset, k);
    }
    else if (dotted_rule->dot_j != 0)
    {
        // A rule without an abstract node passes the translation of its symbols to the node
        // of the parent. Add a state to get them.
        YaepParseTreeBuildState *child = push_rule_state(tb, cand, k);
        child->parent_anode_state = curr->anode == NULL ? curr->parent_anode_state : curr;
        assert(child->parent_anode_state);
        child->parent_rhs_offset = curr->anode == NULL ? curr->parent_rhs_offset : rhs_offset;
        child->anode = NULL;
    }
    else
    {
        // An empty rule produces no abstract node, place the empty node.
        place_empty(tb, child_place(curr, rhs_offset));
    }
}

/* Is there already a translation with the rule at place? */
static bool has_translation_of(YaepTreeNode *node, YaepRule *rule)
{
    for (; node != NULL; node = node->type == YAEP_ALT ? node->val.alt.next : NULL)
    {
        YaepTreeNode *n = node->type == YAEP_ALT ? node->val.alt.node : node;
        if (n->type == YAEP_ANODE && n->val.anode.position == rule->position) return true;
    }
    return false;
}

/* The symbol before the dot is a nonterminal: find the rules that matched it, ending at
   state_set_k, and push a state for each (only the first unless all parses are kept).
   A controlled ambiguity (packed_p) always keeps the rules that match the same input as the
   first one. A rule with another origin is a split of the rule around it, not of the symbol. */
static void step_nonterminal(YaepTreeBuilder *tb, YaepParseTreeBuildState *state, int pos_j, YaepSymbol *symb)
{
    YaepParseState *ps = tb->ps;
    int k = state->state_set_k;
    int rhs_offset = state->rule->order[pos_j];
    YaepCandidateIterator it;
    it.set = ps->state_sets[k];
    it.cspc = core_symb_to_predcomps_find(ps, it.set->core, symb);
    if (!it.cspc) return;
    assert(it.cspc->completions.len != 0);
    it.k = k;
    it.from_i = state->from_i;
    it.i = 0;
    it.loop_skipped = false;
    it.best_empty = best_empty_candidate(tb, state, pos_j, symb, it.set, it.cspc);

    // The state is the top of the stack now, the states pushed below are above it.
    YaepParseTreeBuildState *orig_state = state;
    if (keep_all_parses(tb, state))
    {
        VLO_NULLIFY(tb->orig_states);
    }
    bool packed = symb->u.nonterminal.packed_p;
    int n_candidates = 0;
    YaepTreeCandidate cand;
    while (next_candidate(tb, orig_state, pos_j, symb, &it, &cand))
    {
        // The same rule again, eg when an empty symbol can be in two places, is also a split.
        bool expected = packed && n_candidates != 0 && cand.from_i == orig_state->state_set_k &&
            (!wants_translation(orig_state, rhs_offset) ||
             !has_translation_of(*child_place(orig_state, rhs_offset), cand.dotted_rule->rule));
        if (n_candidates != 0 && !expected && !report_ambiguity(tb, orig_state, n_candidates))
        {
            if (packed) continue;
            break;
        }
        if (n_candidates == 0)
        {
            orig_state->state_set_k = cand.from_i;
        }
        if (wants_translation(orig_state, rhs_offset))
        {
            YaepParseTreeBuildState *curr = orig_state;
            if (keep_all_parses(tb, orig_state))
            {
                curr = state_for_origin(tb, orig_state, rhs_offset, cand.from_i, n_candidates);
            }
            translate_candidate(tb, curr, &cand, pos_j, rhs_offset, k);
        }
        n_candidates++;
    }
    if (n_candidates == 0 && it.loop_skipped)
    {
        // Every candidate goes round a loop. This rule can not be used here, place a dead
        // node, prune_alternatives drops the alternatives that contain one.
        YaepTreeNode *dead = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode));
        dead->type = YAEP_NIL;
        dead->val.nil.used = 1;
        dead->val.nil.dead = true;
        place_translation(ps, child_place(state, rhs_offset), dead);
        tb->dead_end = true;
        state->dot_j = 0; // Skip the symbols before this one.
        return;
    }
    if (n_candidates == 0 && symb->not_empty_p)
    {
        // The symbol derives the empty string here through not operators that did not
        // block, eg ws = [' ']*, ![' ']. The parser then moves the dot over it without a
        // completion of the symbol at this position (complete not empty), so only its
        // completions that started earlier are found, and none of them fit. Take it as
        // empty, like a symbol without any completions in this set.
        return;
    }
    /* We should have a parse.*/
    assert(n_candidates != 0 && (packed || keep_all_parses(tb, orig_state) || n_candidates == 1));
}

/* Build the translation of the start rule into *result. */
static void run_builder(YaepTreeBuilder *tb, YaepTreeNode **result, YaepDottedRule *start)
{
    push_start_state(tb, result, start);
    while (!stack_empty(tb))
    {
        YaepParseTreeBuildState *state = top_state(tb);
        int pos_j = --state->dot_j;
        if (pos_j < 0)
        {
            finish_state(tb, state);
            continue;
        }
        YaepSymbol *symb = state->rule->rhs[pos_j];
        if (symb->is_terminal) step_terminal(tb, state, pos_j, symb);
        else step_nonterminal(tb, state, pos_j, symb);
    }
}

/* The hash of the memory reference. */
static unsigned reserv_mem_hash(hash_table_entry_t m)
{
    return (size_t)m;
}

/* The equity of the memory reference. */
static bool reserv_mem_eq(hash_table_entry_t m1, hash_table_entry_t m2)
{
    return m1 == m2;
}

/* A growing array of nodes or frames, the translation can be as deep as the input is long. */
static void *prune_grow(void *array, size_t *cap, size_t size)
{
    *cap = *cap ? *cap * 2 : 256;
    void *more = realloc(array, *cap * size);
    if (more == NULL) exit(1);
    return more;
}

/* Add the splits that are missing in the list of alternatives (or the single node) at place, and
   that were found after the translation was reused there. They are added last in the list, not
   first as place_translation does: the copies of a parent share the list, by its first element. */
static void complete_alternatives(YaepParseState *ps, YaepTreeNode **place, int stamp)
{
    YaepTreeNode *last = NULL;
    for (YaepTreeNode *a = *place; a != NULL; a = a->type == YAEP_ALT ? a->val.alt.next : NULL)
    {
        YaepTreeNode *n = a->type == YAEP_ALT ? a->val.alt.node : a;
        if (n->type == YAEP_ANODE) n->val.anode.stamp = stamp;
        last = a;
    }
    // The loop also goes through the added alternatives, but their splits are complete then.
    for (YaepTreeNode *a = *place; a != NULL; a = a->type == YAEP_ALT ? a->val.alt.next : NULL)
    {
        YaepTreeNode *n = a->type == YAEP_ALT ? a->val.alt.node : a;
        if (n->type != YAEP_ANODE) continue;
        YaepSplits *splits = n->val.anode.splits;
        if (splits == NULL || !splits->late || splits->stamp == stamp) continue;
        splits->stamp = stamp;
        bool packed = splits->rule->lhs->u.nonterminal.packed_p;
        for (YaepTreeNode *v = splits->first; v != NULL; v = v->val.anode.next_copy)
        {
            YaepTreeNode *node = variant_for_mark(ps, v, splits->rule, n->val.anode.mark, n->val.anode.name);
            if (node->val.anode.stamp == stamp) continue;
            node->val.anode.stamp = stamp;
            if (last->type != YAEP_ALT)
            {
                // The first alternative needs an alternative node too.
                YaepTreeNode *first = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode));
                first->type = YAEP_ALT;
                first->val.alt.node = last;
                first->val.alt.packed = packed;
                ps->n_parse_alt_nodes++;
                *place = a = last = first;
            }
            YaepTreeNode *alt = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode));
            alt->type = YAEP_ALT;
            alt->val.alt.node = node;
            alt->val.alt.packed = last->val.alt.packed;
            ps->n_parse_alt_nodes++;
            last->val.alt.next = alt;
            last = alt;
        }
    }
}

/* A translation can be reused by a parent before all its splits are known: it is in the table from
   when its state is pushed, but the states above it on the stack are built first. The parent got the
   splits known then, and its copies got the same. Go through the whole translation and add the rest. */
static void add_late_splits(YaepParseState *ps, YaepTreeNode **result)
{
    hash_table_t visited = create_hash_table(ps->run.grammar->alloc, ps->input_len* 4 + 16,
                                             (hash_table_hash_function)reserv_mem_hash,
                                             (hash_table_eq_function)reserv_mem_eq);
    int stamp = 0;
    // The arrays of children to go through, the translation is as deep as the input is long.
    YaepTreeNode ***stack = NULL;
    size_t n = 0, cap = 0;
    YaepTreeNode *root[2] = { *result, NULL };
    stack = (YaepTreeNode***)prune_grow(stack, &cap, sizeof(*stack));
    stack[n++] = root;
    while (n > 0)
    {
        for (YaepTreeNode **place = stack[--n]; *place != NULL; place++)
        {
            if ((*place)->type == YAEP_ALT)
            {
                // Several copies of a node can have the same list.
                hash_table_entry_t *entry = find_hash_table_entry(visited, *place, true);
                if (*entry != NULL) continue;
                *entry = (hash_table_entry_t)*place;
            }
            complete_alternatives(ps, place, ++stamp);
            for (YaepTreeNode *a = *place; a != NULL; a = a->type == YAEP_ALT ? a->val.alt.next : NULL)
            {
                YaepTreeNode *node = a->type == YAEP_ALT ? a->val.alt.node : a;
                if (node->type != YAEP_ANODE) continue;
                // A variant shares the children of its node.
                YaepTreeNode **children = node->val.anode.children;
                hash_table_entry_t *entry = find_hash_table_entry(visited, children, true);
                if (*entry != NULL) continue;
                *entry = (hash_table_entry_t)children;
                if (n == cap) stack = (YaepTreeNode***)prune_grow(stack, &cap, sizeof(*stack));
                stack[n++] = children;
            }
        }
    }
    *result = root[0];
    free(stack);
    delete_hash_table(visited);
}

/* The children of the originals are complete now, give each copy its own children. */
static void give_copies_own_children(YaepParseState *ps)
{
    for (size_t c = 0; c < ps->anode_copies_n; ++c)
    {
        YaepTreeNode *copy = ps->anode_copies[c];
        YaepTreeNode **own = (YaepTreeNode**)((char*)copy + sizeof(YaepTreeNode));
        YaepTreeNode **shared = copy->val.anode.children;
        size_t i = 0;
        while ((own[i] = shared[i]) != NULL) i++;
        copy->val.anode.children = own;
    }
    free(ps->anode_copies);
    ps->anode_copies = NULL;
    ps->anode_copies_n = ps->anode_copies_cap = 0;
}

static YaepTreeNode *prune_to_minimal(YaepParseState *ps, YaepTreeNode *node, int *cost);

/* The cost of a node that contains a dead node, see step_nonterminal. */
#define DEAD_COST (INT_MAX-1)

/* Is there another alternative in the list node that is the same rule as alt, with its input
   split in another way (and cheaper, if cheaper is true)? */
static bool has_other_split(YaepTreeNode *node, YaepTreeNode *alt, bool cheaper)
{
    YaepAbstractNode *a = &alt->val.alt.node->val.anode;
    for (; node != NULL; node = node->val.alt.next)
    {
        YaepAbstractNode *b = &node->val.alt.node->val.anode;
        // A visited node has the cost -cost-1, so a cheaper one has a higher number.
        if (a != b && a->position == b->position && (!cheaper || b->cost > a->cost)) return true;
    }
    return false;
}

/* The cost of a node that has been visited by prune_to_minimal. */
static int pruned_cost(YaepTreeNode *node)
{
    if (node->type == YAEP_NIL && node->val.nil.dead) return DEAD_COST;
    return node->type == YAEP_ANODE ? -node->val.anode.cost - 1 : 0;
}

/* Is the pruned node a better than the pruned node b? A dead node is the worst. Then the rule with
   the highest priority is the best, and among those the cheapest. */
static bool is_better(YaepTreeNode *a, YaepTreeNode *b)
{
    int cost_a = pruned_cost(a), cost_b = pruned_cost(b);
    int prio_a = a->type == YAEP_ANODE ? a->val.anode.prio : 0;
    int prio_b = b->type == YAEP_ANODE ? b->val.anode.prio : 0;
    if ((cost_a == DEAD_COST) != (cost_b == DEAD_COST)) return cost_b == DEAD_COST;
    if (prio_a != prio_b) return prio_a > prio_b;
    return cost_a < cost_b;
}

/* Keep the best alternatives of the list node, whose alternatives have been pruned, only
   the first one when one parse is wanted. A controlled ambiguity keeps all its alternatives,
   whatever they cost, but only the cheapest split of each. Its cost is the cost of the cheapest
   alternative. The list is compacted in place and pruned once (was_pruned is then true), since
   several parents (eg copies with another mark) can refer to it. */
static YaepTreeNode *prune_alternatives(YaepParseState *ps, YaepTreeNode *node, bool was_pruned, int *cost)
{
    bool packed = node->val.alt.packed;
    YaepTreeNode *best = node->val.alt.node;
    for (YaepTreeNode *alt = node->val.alt.next; alt != NULL; alt = alt->val.alt.next)
    {
        if (is_better(alt->val.alt.node, best)) best = alt->val.alt.node;
    }
    int min_cost = pruned_cost(best);
    *cost = min_cost;
    if (!was_pruned)
    {
        node->val.alt.pruned = true;
        YaepTreeNode *last = NULL;
        for (YaepTreeNode *alt = node; alt != NULL; alt = alt->val.alt.next)
        {
            YaepTreeNode *n = alt->val.alt.node;
            if (pruned_cost(n) == DEAD_COST && min_cost != DEAD_COST) continue;
            if (packed ? has_other_split(node, alt, true) : is_better(best, n)) continue;
            if (!packed && last != NULL && ps->run.one_parse_p) break;
            last = last == NULL ? node : last->val.alt.next;
            last->val.alt.node = n;
        }
        last->val.alt.next = NULL;
    }
    return node->val.alt.next == NULL ? node->val.alt.node : node;
}

/* A node that prune_to_minimal is pruning: an abstract node and the child being pruned, or a
   list of alternatives and the alternative being pruned. */
typedef struct YaepPruneFrame
{
    YaepTreeNode *node;
    YaepTreeNode *alt;
    int i;
} YaepPruneFrame;

/* The following function sets up minimal cost for each abstract node.
   The function returns minimal translation corresponding to NODE.
   The function also collects references to memory which can be
   freed. Remeber that the translation is DAG, altenatives form lists
   (alt node may not refer for another alternative). The translation is
   walked with a stack of its own, since it is as deep as the input is long. */
static YaepTreeNode *prune_to_minimal(YaepParseState *ps, YaepTreeNode *node, int *cost)
{
    YaepPruneFrame *stack = NULL;
    size_t n = 0, cap = 0;
    YaepTreeNode *result;
    int result_cost;

    for (;;)
    {
        // Descend into node: a leaf, or a node visited before, gives its result at once,
        // otherwise its frame is pushed and its first child (or alternative) is next.
        assert(node != NULL);
        bool descend = false;
        switch(node->type)
        {
        case YAEP_NIL:
        case YAEP_TERM:
            VLO_ADD_MEMORY(ps->tnodes_vlo, &node, sizeof(node));
            result = node;
            result_cost = node->type == YAEP_NIL && node->val.nil.dead ? DEAD_COST : 0;
            break;
        case YAEP_ANODE:
            if (node->val.anode.cost >= 0)
            {
                VLO_ADD_MEMORY(ps->tnodes_vlo, &node, sizeof(node));
                if (n == cap) stack = (YaepPruneFrame*)prune_grow(stack, &cap, sizeof(*stack));
                stack[n++] = (YaepPruneFrame){ node, NULL, 0 };
                descend = true;
            }
            else
            {
                // The translation is a DAG, so this node has already been visited
                // through another parent. Return its already computed cost,
                // otherwise the caller would use a stale cost from a previous sibling.
                result = node;
                result_cost = -node->val.anode.cost - 1;
            }
            break;
        case YAEP_ALT:
            if (node->val.alt.pruned)
            {
                result = prune_alternatives(ps, node, true, &result_cost);
            }
            else
            {
                if (n == cap) stack = (YaepPruneFrame*)prune_grow(stack, &cap, sizeof(*stack));
                stack[n++] = (YaepPruneFrame){ node, node, 0 };
                VLO_ADD_MEMORY(ps->tnodes_vlo, &node, sizeof(node));
                node = node->val.alt.node;
                continue;
            }
            break;
        default:
            assert(false);
            result = NULL;
            result_cost = 0;
        }
        // Hand the result up to the frames until one of them has another child to descend into.
        for (;;)
        {
            if (!descend)
            {
                if (n == 0)
                {
                    free(stack);
                    *cost = result_cost;
                    return result;
                }
                YaepPruneFrame *f = &stack[n-1];
                if (f->node->type == YAEP_ANODE)
                {
                    YaepTreeNode *a = f->node;
                    a->val.anode.children[f->i++] = result;
                    if (result_cost == DEAD_COST || a->val.anode.cost == DEAD_COST) a->val.anode.cost = DEAD_COST;
                    else a->val.anode.cost += result_cost;
                }
                else
                {
                    f->alt->val.alt.node = result;
                    f->alt = f->alt->val.alt.next;
                    if (f->alt != NULL)
                    {
                        VLO_ADD_MEMORY(ps->tnodes_vlo, &f->alt, sizeof(f->alt));
                        node = f->alt->val.alt.node;
                        break;
                    }
                    result = prune_alternatives(ps, f->node, false, &result_cost);
                    n--;
                    continue;
                }
            }
            descend = false;
            YaepPruneFrame *f = &stack[n-1];
            YaepTreeNode *a = f->node;
            if (a->val.anode.children[f->i] != NULL)
            {
                node = a->val.anode.children[f->i];
                break;
            }
            result = a;
            result_cost = a->val.anode.cost;
            trace_tree_cost(ps, a->val.anode.trace_step, result_cost);
            a->val.anode.cost = -a->val.anode.cost - 1;        /* flag of visit*/
            n--;
        }
    }
}

/* The following function traverses the translation collecting
   reference to memory which may not be freed. The translation is a DAG: a node reached again
   through another parent has been traversed already, with all of its children and the rest of
   its alternatives. Traversing it again would take exponential time and flip the visit flag of
   its cost back. It is walked with a stack of its own, since it is as deep as the input is long. */
static void traverse_pruned_translation(YaepParseState *ps, YaepTreeNode *root, bool *ambiguous_p)
{
    YaepTreeNode **stack = NULL;
    size_t n = 0, cap = 0;
    hash_table_entry_t *entry;

    stack = (YaepTreeNode**)prune_grow(stack, &cap, sizeof(*stack));
    stack[n++] = root;
    while (n > 0)
    {
        YaepTreeNode *node = stack[--n];
        assert(node != NULL);
        if (*(entry = find_hash_table_entry(ps->set_of_reserved_memory, node, true)) != NULL) continue;
        *entry = (hash_table_entry_t)node;
        switch(node->type)
        {
        case YAEP_NIL:
        case YAEP_TERM:
            break;
        case YAEP_ANODE:
            if (*(entry = find_hash_table_entry(ps->set_of_reserved_memory, node->val.anode.name, true)) == NULL)
            {
                *entry = (hash_table_entry_t)node->val.anode.name;
            }
            for (int i = 0; node->val.anode.children[i] != NULL; i++)
            {
                if (n == cap) stack = (YaepTreeNode**)prune_grow(stack, &cap, sizeof(*stack));
                stack[n++] = node->val.anode.children[i];
            }
            // FIXME Is this assert needed? What is its purpose?
            node->val.anode.cost = -node->val.anode.cost - 1;
            break;
        case YAEP_ALT:
            // An alt node remaining after pruning means that several parses had the same minimal cost,
            // or that it is a controlled ambiguity.
            if (!node->val.alt.packed || has_other_split(node->val.alt.next, node, false)) *ambiguous_p = true;
            if (n + 2 > cap) stack = (YaepTreeNode**)prune_grow(stack, &cap, sizeof(*stack));
            stack[n++] = node->val.alt.node;
            if (node->val.alt.next != NULL) stack[n++] = node->val.alt.next;
            break;
        default:
            assert(false);
        }
    }
    free(stack);
}

/* The function finds and returns a minimal cost parse(s). */
static YaepTreeNode *find_minimal_translation(YaepParseState *ps, YaepTreeNode *root, bool *ambiguous_p)
{
    YaepTreeNode**node_ptr;
    int cost;

    ps->set_of_reserved_memory = create_hash_table(ps->run.grammar->alloc, ps->input_len* 4,
                                                   (hash_table_hash_function)reserv_mem_hash,
                                                   (hash_table_eq_function)reserv_mem_eq);

    VLO_CREATE(ps->tnodes_vlo, ps->run.grammar->alloc, ps->input_len* 4* sizeof(void*));
    root = prune_to_minimal(ps, root, &cost);

    *ambiguous_p = false;
    traverse_pruned_translation(ps, root, ambiguous_p);

    // Free the nodes (and node names) that are not part of the minimal translation.
    // The translation is a DAG: shared nodes (eg the empty node or terminals) are
    // recorded once per visit and node names are shared between nodes, so remember
    // what has been freed to free everything exactly once.
    hash_table_t freed = create_hash_table(ps->run.grammar->alloc, ps->input_len* 4,
                                           (hash_table_hash_function)reserv_mem_hash,
                                           (hash_table_eq_function)reserv_mem_eq);
    for(node_ptr = (YaepTreeNode**)VLO_BEGIN(ps->tnodes_vlo);
        node_ptr <(YaepTreeNode**)VLO_BOUND(ps->tnodes_vlo);
        node_ptr++)
    {
        YaepTreeNode *n = *node_ptr;
        if (*find_hash_table_entry(ps->set_of_reserved_memory, n, true) != NULL) continue;
        hash_table_entry_t *fe = find_hash_table_entry(freed, n, true);
        if (*fe != NULL) continue;
        *fe = (hash_table_entry_t)n;
        if (n->type == YAEP_ANODE && n->val.anode.name != NULL &&
            *find_hash_table_entry(ps->set_of_reserved_memory, n->val.anode.name, true) == NULL)
        {
            hash_table_entry_t *ne = find_hash_table_entry(freed, n->val.anode.name, true);
            if (*ne == NULL)
            {
                *ne = (hash_table_entry_t)n->val.anode.name;
                free((void*)n->val.anode.name);
            }
        }
        free(n);
    }
    delete_hash_table(freed);
    VLO_DELETE(ps->tnodes_vlo);
    delete_hash_table(ps->set_of_reserved_memory);

    return root;
}

/* Report the nodes of the final tree (YAEP_TRACE_CHOSEN), node is below the node
   added at parent. The tree is a DAG, visited remembers the nodes already reported. */
static void trace_chosen_nodes(YaepParseState *ps, YaepTreeNode *node, int parent, hash_table_t visited)
{
    for (; node != NULL; node = node->type == YAEP_ALT ? node->val.alt.next : NULL)
    {
        YaepTreeNode *n = node->type == YAEP_ALT ? node->val.alt.node : node;
        if (n->type != YAEP_ANODE) continue;
        hash_table_entry_t *entry = find_hash_table_entry(visited, n, true);
        if (*entry != NULL) continue;
        *entry = (hash_table_entry_t)n;
        trace_tree_chosen(ps, n->val.anode.trace_step, parent);
        YaepTreeNode *child;
        for (int i = 0; (child = n->val.anode.children[i]) != NULL; i++)
        {
            trace_chosen_nodes(ps, child, n->val.anode.trace_step, visited);
        }
    }
}

/* Build the tree, or all of them when one_parse_p is not set. Sets *dead_end if it contains dead
   nodes, see step_nonterminal, and *first_step to the trace step of the start rule. */
static YaepTreeNode *build_tree(YaepParseState *ps, YaepDottedRule *dotted_rule, bool *ambiguous_p,
                                bool *dead_end, int *first_step)
{
    parse_state_init(ps);

    // The result tree starts empty.
    YaepTreeNode *result = NULL;

    /* Create the empty node:*/
    YaepTreeNode *empty_node = (YaepTreeNode*)tree_alloc(sizeof(YaepTreeNode));
    empty_node->type = YAEP_NIL;
    empty_node->val.nil.used = 0;

    *first_step = ps->trace_tree_steps+1;

    YaepTreeBuilder tb;
    builder_init(&tb, ps, empty_node, ambiguous_p);
    run_builder(&tb, &result, dotted_rule);
    *dead_end = tb.dead_end;
    if (tb.late_splits) add_late_splits(ps, &result);
    builder_free(&tb);

    give_copies_own_children(ps);

    free_parse_state(ps);

    /* Free the empty node if it has not been used*/
    if (!empty_node->val.nil.used)
    {
        free(empty_node);
    }
    return result;
}

YaepTreeNode *build_parse_tree(YaepParseState *ps, bool *ambiguous_p)
{
    ps->loop_ambiguous_p = false;

    // The result pointer points to the final parse tree.
    YaepTreeNode *result;

    ps->n_parse_term_nodes = ps->n_parse_abstract_nodes = ps->n_parse_alt_nodes = 0;

    // Pick the final state set, where we completed the axiom $.
    YaepStateSet *set = ps->state_sets[ps->tok_i];
    assert(ps->run.grammar->axiom != NULL);

    /* We have only one start dotted_rule: "$ : <start symb> eof .". */
    YaepDottedRule *dotted_rule = (set->core->dotted_rules != NULL ? set->core->dotted_rules[0] : NULL);

    if (dotted_rule == NULL
        || set->matched_lengths[0] != ps->tok_i
        || dotted_rule->rule->lhs != ps->run.grammar->axiom || dotted_rule->dot_j != dotted_rule->rule->rhs_len)
    {
        // The parse did not reach the end of the input with the start rule.
        return NULL;
    }
    bool saved_one_parse_p = ps->run.one_parse_p;
    if (ps->run.cost_p)
    {
        /* We need all parses to choose the minimal one. */
        ps->run.one_parse_p = false;
    }

    verbose("ixml=", "building tree");

    ps->trace_tree_steps = 0;
    bool dead_end;
    int first_step;
    result = build_tree(ps, dotted_rule, ambiguous_p, &dead_end, &first_step);
    if (dead_end && ps->run.one_parse_p)
    {
        // The first candidates led into a loop of the grammar. Build all parses instead and
        // take one that does not.
        yaepFreeTree(result);
        for (YaepRule *r = ps->run.grammar->rulestorage_ptr->first_rule; r != NULL; r = r->next)
        {
            r->caller_anode = NULL; // Freed with the tree.
        }
        ps->run.one_parse_p = false;
        result = build_tree(ps, dotted_rule, ambiguous_p, &dead_end, &first_step);
    }
    ps->run.one_parse_p = saved_one_parse_p;
    if (dead_end || (ps->run.cost_p && *ambiguous_p))
    {
        /* We can not build minimal tree during building parsing list
           because we have not the translation yet. We can not make it
           during parsing because the abstract nodes are created before
           their children. */
        // The parse is only ambiguous if several parses remain after selecting the minimal cost.
        result = find_minimal_translation(ps, result, ambiguous_p);
    }
    // A tree using a nonterminal that can derive itself is one of infinitely many.
    if (ps->loop_ambiguous_p) *ambiguous_p = true;
    if (ps->run.trace_event && result != NULL)
    {
        // The start rule $ (the first step) has no abstract node, it is always used, as the root.
        trace_tree_chosen(ps, first_step, 0);
        hash_table_t visited = create_hash_table(ps->run.grammar->alloc, ps->input_len* 4 + 16,
                                                 (hash_table_hash_function)reserv_mem_hash,
                                                 (hash_table_eq_function)reserv_mem_eq);
        trace_chosen_nodes(ps, result, first_step, visited);
        delete_hash_table(visited);
    }
    // Building one parse gives alternatives only for controlled ambiguities.
    assert(result != NULL);

    return result;
}

#undef DEAD_COST
#undef MAX_LOOP_CONTEXT

#endif
