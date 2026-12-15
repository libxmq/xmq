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
    return(((jauquet_prime_mod32* hash_shift +
             (unsigned)(size_t) state->rule)* hash_shift +
             state->from_i)* hash_shift + state->state_set_k);
}

static bool parse_state_eq(hash_table_entry_t s1, hash_table_entry_t s2)
{
    YaepParseTreeBuildState*state1 =((YaepParseTreeBuildState*) s1);
    YaepParseTreeBuildState*state2 =((YaepParseTreeBuildState*) s2);

    /* The table contains only states with dot at the end of rule.*/
    assert(state1->dot_j == state1->rule->rhs_len
            && state2->dot_j == state2->rule->rhs_len);
    return(state1->rule == state2->rule && state1->from_i == state2->from_i
            && state1->state_set_k == state2->state_set_k);
}

/* The following function initializes work with parser states.*/
static void parse_state_init(YaepParseState *ps)
{
    ps->free_parse_state = NULL;
    OS_CREATE(ps->parse_state_os, ps->run.grammar->alloc, 0);
    if (!ps->run.grammar->one_parse_p)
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
    if (!ps->run.grammar->one_parse_p)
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

    alt =(YaepTreeNode*)(*ps->run.parse_alloc)(sizeof(YaepTreeNode));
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
        next_alt = alt->val.alt.next
            =((YaepTreeNode*)
              (*ps->run.parse_alloc)(sizeof(YaepTreeNode)));
        next_alt->type = YAEP_ALT;
        next_alt->val.alt.node =*place;
        next_alt->val.alt.next = NULL;
        next_alt->val.alt.packed = false;
        next_alt->val.alt.pruned = false;
    }
   *place = alt;
}

static YaepTreeNode *copy_anode(YaepParseState *ps,
                                YaepTreeNode **place,
                                YaepTreeNode *anode,
                                YaepRule *rule,
                                int rhs_offset)
{
    YaepTreeNode*node;
    int i;

    node = ((YaepTreeNode*)(*ps->run.parse_alloc)(sizeof(YaepTreeNode)
                                              + sizeof(YaepTreeNode*)
                                              *(rule->trans_len + 1)));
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
                                      int *out_from_i, bool trace)
{
    YaepStateSetCore *set_core = set->core;
    int rule_index_in_core = core_symb_to_predcomps->completions.ids[i];
    YaepDottedRule *dotted_rule = set_core->dotted_rules[rule_index_in_core];
    int dotted_rule_from_i;
    if (rule_index_in_core < set_core->num_started_dotted_rules)
    {
        // The state_set_k is the tok_i for which the state set was created.
        // Ie, it is the to_i inside the Earley item.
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
    if (trace && ps->run.debug)
    {
        MemBuffer *mb = new_membuffer();
        membuffer_printf(mb, "trying (s%d,d%d) [%d-%d]  cspc%d check_cspc%d  ",
                         state_set_k,
                         dotted_rule->id,
                         dotted_rule_from_i,
                         state_set_k,
                         core_symb_to_predcomps->id,
                         check_core_symb_to_predcomps->id);
        print_rule(mb, ps, dotted_rule->rule);
        debug_mb("ixml.bt.info=", mb);
        free_membuffer_and_free_content(mb);
    }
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

/* The debug lines of the tree builder (--debug). */
static void debug_tree_rule(YaepParseState *ps, const char *key, MemBuffer *mb, YaepRule *rule)
{
    print_rule(mb, ps, rule);
    debug_mb(key, mb);
    free_membuffer_and_free_content(mb);
}

static void debug_adding(YaepParseState *ps, YaepParseTreeBuildState *state)
{
    if (!ps->run.debug) return;
    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "adding (d%d,%d-%d) ", state->dotted_rule->id, state->from_i, state->state_set_k);
    debug_tree_rule(ps, "ixml.bt.step=", mb, state->rule);
}

static void debug_push(YaepParseState *ps, YaepParseTreeBuildState *state)
{
    if (!ps->run.debug || state->dot_j != state->rule->rhs_len) return;
    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "push (s%d,d%d) [%d-%d]    ", state->state_set_k, state->dotted_rule->id, state->from_i, state->state_set_k);
    debug_tree_rule(ps, "ixml.bt.info=", mb, state->rule);
}

static void debug_pop(YaepParseState *ps, YaepParseTreeBuildState *state)
{
    if (!ps->run.debug) return;
    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "pop ");
    debug_tree_rule(ps, "ixml.bt.info=", mb, state->rule);
}

static void debug_add_origin(YaepParseState *ps, int from_i, YaepParseTreeBuildState *state)
{
    if (!ps->run.debug) return;
    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "* (f%d,d%d) add1 modified dotted_rule=", from_i, state->dotted_rule->id);
    print_rule_with_dot(mb, ps, state->rule, state->dot_j);
    membuffer_printf(mb, " state->from_i=%d", state->from_i);
    debug_mb("ixml.bt.c=", mb);
    free_membuffer_and_free_content(mb);
}

static void debug_found_translation(YaepParseState *ps, int state_set_k, YaepDottedRule *dotted_rule, int from_i)
{
    if (!ps->run.debug) return;
    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "* found prev. translation: state_set_k = %d, dotted_rule = ", state_set_k);
    print_dotted_rule(mb, ps, -1, dotted_rule, -1, -1);
    membuffer_printf(mb, ", %d\n", from_i);
    debug_mb("ixml.bt.info=", mb);
    free_membuffer_and_free_content(mb);
}

static void debug_add_passthrough(YaepParseState *ps, int state_set_k, int from_i, YaepRule *rule)
{
    if (!ps->run.debug) return;
    MemBuffer *mb = new_membuffer();
    membuffer_printf(mb, "* add3   state_set_k=%d   dotted_rule_from_i=%d    ", state_set_k, from_i);
    debug_tree_rule(ps, "ixml.bt.info=", mb, rule);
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
    // The terminal node of every input position, shared by the parses (all parses).
    YaepTreeNode **term_nodes;
    YaepTreeNode *empty_node;
    bool *ambiguous_p;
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
} YaepCandidateIterator;

/* Are all parses kept (with ALT nodes) at this state, or only the first one? */
static bool keep_all_parses(YaepTreeBuilder *tb, YaepParseTreeBuildState *state)
{
    (void)state;
    return !tb->ps->run.grammar->one_parse_p;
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
    tb->term_nodes = NULL;
    VLO_CREATE(tb->stack, ps->run.grammar->alloc, 10000);
    if (!ps->run.grammar->one_parse_p)
    {
        // The terminal nodes are shared by the parses.
        size_t size = ps->input_len * sizeof(YaepTreeNode*);
        tb->term_nodes = (YaepTreeNode**)yaep_malloc(ps->run.grammar->alloc, size);
        memset(tb->term_nodes, 0, size);
        VLO_CREATE(tb->orig_states, ps->run.grammar->alloc, 0);
    }
}

static void builder_free(YaepTreeBuilder *tb)
{
    VLO_DELETE(tb->stack);
    if (!tb->ps->run.grammar->one_parse_p)
    {
        VLO_DELETE(tb->orig_states);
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
    ps->trace_tree_steps = 0;

    // Again is state_set_k always == tok_i ????
    assert(ps->state_set_k == ps->tok_i);

    YaepTreeCandidate start = { dotted_rule, 0 };
    YaepParseTreeBuildState *state = push_rule_state(tb, &start, ps->state_set_k);
    state->parent_anode_state = &tb->root_state;
    state->parent_rhs_offset = 0;
    state->anode = NULL;

    trace_tree_step(ps, state);
    debug_adding(ps, state);
}

/* All symbols of the rule of the state are done, pop it. */
static void finish_state(YaepTreeBuilder *tb, YaepParseTreeBuildState *state)
{
    YaepRule *rule = state->rule;
    YaepTreeNode *anode = state->anode;
    YaepTreeNode *parent_anode = state->parent_anode_state->anode;
    int parent_rhs_offset = state->parent_rhs_offset;

    debug_pop(tb->ps, state);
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
    node = (YaepTreeNode*)(*ps->run.parse_alloc)(sizeof(YaepTreeNode));
    node->type = YAEP_TERM;
    // A class terminal (eg the ixml charset [L]) gets the code of the input terminal it scanned.
    node->val.terminal.code = symb->u.terminal.is_class ? ps->input[k].symb->u.terminal.code : symb->u.terminal.code;
    // Copy the ixml mark from the rhs position on to the terminal.
    node->val.terminal.mark = mark;
    // Copy any attr from input token to parsed terminal.
    node->val.terminal.attr = ps->input[k].attr;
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
   nonterminals keep the first candidate and the detection of ambiguity.
   Returns the index of that completion, or -1. */
static int best_empty_candidate(YaepTreeBuilder *tb, YaepParseTreeBuildState *state, int pos_j, YaepSymbol *symb,
                                YaepStateSet *set, YaepCoreSymbToPredComps *cspc)
{
    YaepParseState *ps = tb->ps;
    int best_empty = -1;
    if (!ps->run.grammar->loops_p || !symb->u.nonterminal.loop_p) return -1;

    int best_height = INT_MAX;
    for (int i = 0; i < cspc->completions.len; i++)
    {
        int from = 0;
        YaepDottedRule *d = tree_candidate(ps, set, state->state_set_k, cspc, i, symb, state->rule, pos_j,
                                           state->from_i, &from, false);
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
                                                     it->from_i, &from_i, true);
        if (dotted_rule == NULL) continue;
        if (it->best_empty >= 0 && from_i == k && i != it->best_empty)
        {
            // Over the empty input use the rule that derives it in the fewest steps.
            continue;
        }
        if (dotted_rule->rule->lhs->u.nonterminal.loop_p)
        {
            // A nonterminal that can derive itself without consuming input: the
            // input has infinitely many trees. Do not repeat a rule over the same
            // input that is already being built, that is going round the loop.
            if (rule_is_being_built(state, &tb->root_state, dotted_rule->rule, from_i, k)) continue;
            ps->loop_ambiguous_p = true;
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
                                  orig_state->anode, orig_state->rule, rhs_offset);
    }
    VLO_EXPAND(tb->orig_states, sizeof(YaepParseTreeBuildState*));
    ((YaepParseTreeBuildState**)VLO_BOUND(tb->orig_states))[-1] = state;
    debug_add_origin(tb->ps, from_i, state);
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
    YaepTreeNode *node = (YaepTreeNode*)(*ps->run.parse_alloc)(sizeof(YaepTreeNode) + sizeof(YaepTreeNode*) * (child_rule->trans_len + 1));
    node->type = YAEP_ANODE;
    child->anode = node;
    if (table_state != NULL)
    {
        table_state->anode = node;
    }
    if (rule->aliases && rule->aliases[pos_j])
    {
        // IXML Use the rhs alias as name, e.g. @a>b.
        // The tree owns its node names (they are freed with parse_free)
        // so allocate a copy of the alias for this node.
        const char *alias = rule->aliases[pos_j];
        char *name = (char*)(*ps->run.parse_alloc)(strlen(alias) + 1);
        strcpy(name, alias);
        node->val.anode.name = name;
    }
    else
    {
        if (child_rule->caller_anode == NULL)
        {
            child_rule->caller_anode = (char*)(*ps->run.parse_alloc)(strlen(child_rule->anode) + 1);
            strcpy(child_rule->caller_anode, child_rule->anode);
        }
        node->val.anode.name = child_rule->caller_anode;
    }
    node->val.anode.cost = child_rule->anode_cost;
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
    debug_adding(ps, child);
    return node;
}

/* A copy of node with another mark (and name), sharing its children. */
static YaepTreeNode *copy_for_mark(YaepTreeBuilder *tb, YaepTreeNode *node, YaepRule *child_rule, char mark, const char *name)
{
    YaepParseState *ps = tb->ps;
    ps->n_parse_abstract_nodes++;
    // Room for the children, they are copied when the tree is built.
    YaepTreeNode *copy = (YaepTreeNode*)(*ps->run.parse_alloc)(sizeof(YaepTreeNode) + sizeof(YaepTreeNode*) * (child_rule->trans_len + 1));
    *copy = *node; // Until then the children array is shared, it is filled in place.
    copy->val.anode.next_copy = NULL;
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
        char *n = (char*)(*ps->run.parse_alloc)(strlen(name) + 1);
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
    const char *want_name = (rule->aliases && rule->aliases[pos_j]) ? rule->aliases[pos_j] : child_rule->caller_anode;
    YaepTreeNode *node = NULL;
    // The translation is the original node and its copies, one for each split
    // of the input among the symbols of the rule, eg x* over 1;1; is both
    // x(1;1;) and x(1;) x(1;). They are all alternatives here too, otherwise
    // this parent only gets the first split, even if another one costs less.
    for (YaepTreeNode *v = table_state->anode; v != NULL; v = v->val.anode.next_copy)
    {
        node = v;
        if (node->val.anode.mark != want_mark ||
            (want_name && node->val.anode.name && strcmp(node->val.anode.name, want_name)))
        {
            node = copy_for_mark(tb, node, child_rule, want_mark, want_name);
        }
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
    if (keep_all_parses(tb, curr))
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
        debug_found_translation(ps, k, cand->dotted_rule, cand->from_i);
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
        debug_add_passthrough(tb->ps, k, cand->from_i, dotted_rule->rule);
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
        debug_push(tb->ps, state);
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

static YaepTreeNode *prune_to_minimal(YaepParseState *ps, YaepTreeNode *node, int *cost);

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
    return node->type == YAEP_ANODE ? -node->val.anode.cost - 1 : 0;
}

/* Keep the cheapest alternatives, only the first one when one parse is wanted. A controlled
   ambiguity keeps all its alternatives, whatever they cost, but only the cheapest split of
   each. Its cost is the cost of the cheapest alternative. The list is compacted in place and
   pruned once, since several parents (eg copies with another mark) can refer to it. */
static YaepTreeNode *prune_alternatives(YaepParseState *ps, YaepTreeNode *node, int *cost)
{
    bool packed = node->val.alt.packed;
    bool pruned = node->val.alt.pruned;
    int min_cost = INT_MAX;
    for (YaepTreeNode *alt = node; alt != NULL; alt = alt->val.alt.next)
    {
        if (!pruned)
        {
            if (ps->run.parse_free != NULL)
            {
                VLO_ADD_MEMORY(ps->tnodes_vlo, &alt, sizeof(alt));
            }
            alt->val.alt.node = prune_to_minimal(ps, alt->val.alt.node, cost);
        }
        int c = pruned_cost(alt->val.alt.node);
        if (c < min_cost) min_cost = c;
    }
    *cost = min_cost;
    if (!pruned)
    {
        node->val.alt.pruned = true;
        YaepTreeNode *last = NULL;
        for (YaepTreeNode *alt = node; alt != NULL; alt = alt->val.alt.next)
        {
            YaepTreeNode *n = alt->val.alt.node;
            if (packed ? has_other_split(node, alt, true) : pruned_cost(n) != min_cost) continue;
            if (!packed && last != NULL && ps->run.grammar->one_parse_p) break;
            last = last == NULL ? node : last->val.alt.next;
            last->val.alt.node = n;
        }
        last->val.alt.next = NULL;
    }
    return node->val.alt.next == NULL ? node->val.alt.node : node;
}

/* The following function sets up minimal cost for each abstract node.
   The function returns minimal translation corresponding to NODE.
   The function also collects references to memory which can be
   freed. Remeber that the translation is DAG, altenatives form lists
   (alt node may not refer for another alternative). */
static YaepTreeNode *prune_to_minimal(YaepParseState *ps, YaepTreeNode *node, int *cost)
{
    YaepTreeNode *child;
    int i;

    assert(node != NULL);
    switch(node->type)
    {
    case YAEP_NIL:
    case YAEP_TERM:
        if (ps->run.parse_free != NULL)
        {
            VLO_ADD_MEMORY(ps->tnodes_vlo, &node, sizeof(node));
        }
       *cost = 0;
        return node;
    case YAEP_ANODE:
        if (node->val.anode.cost >= 0)
        {
            if (ps->run.parse_free != NULL)
            {
                VLO_ADD_MEMORY(ps->tnodes_vlo, &node, sizeof(node));
            }
            for (i = 0; (child = node->val.anode.children[i]) != NULL; i++)
            {
                node->val.anode.children[i] = prune_to_minimal(ps, child, cost);
                node->val.anode.cost += *cost;
            }
           *cost = node->val.anode.cost;
            trace_tree_cost(ps, node->val.anode.trace_step, *cost);
            node->val.anode.cost = -node->val.anode.cost - 1;        /* flag of visit*/
        }
        else
        {
            // The translation is a DAG, so this node has already been visited
            // through another parent. Return its already computed cost,
            // otherwise the caller would use a stale cost from a previous sibling.
            *cost = -node->val.anode.cost - 1;
        }
        return node;
    case YAEP_ALT:
        return prune_alternatives(ps, node, cost);
    default:
        assert(false);
    }
   *cost = 0;
    return NULL;
}

/* The following function traverses the translation collecting
   reference to memory which may not be freed.*/
static void traverse_pruned_translation(YaepParseState *ps, YaepTreeNode *node, bool *ambiguous_p)
{
    YaepTreeNode*child;
    hash_table_entry_t*entry;
    int i;

next:
    assert(node != NULL);
    if (ps->run.parse_free != NULL && *(entry = find_hash_table_entry(ps->set_of_reserved_memory, node, true)) == NULL)
    {
       *entry = (hash_table_entry_t)node;
    }
    switch(node->type)
    {
    case YAEP_NIL:
    case YAEP_TERM:
        break;
    case YAEP_ANODE:
        if (ps->run.parse_free != NULL && *(entry = find_hash_table_entry(ps->set_of_reserved_memory,
                                                                      node->val.anode.name,
                                                                      true)) == NULL)
        {
            *entry =(hash_table_entry_t) node->val.anode.name;
        }
        for(i = 0;(child = node->val.anode.children[i]) != NULL; i++)
        {
            traverse_pruned_translation(ps, child, ambiguous_p);
        }
        // FIXME Is this assert needed? What is its purpose?
        // assert(node->val.anode.cost < 0);
        node->val.anode.cost = -node->val.anode.cost - 1;
        break;
    case YAEP_ALT:
        // An alt node remaining after pruning means that several parses had the same minimal cost,
        // or that it is a controlled ambiguity.
        if (!node->val.alt.packed || has_other_split(node->val.alt.next, node, false)) *ambiguous_p = true;
        traverse_pruned_translation(ps, node->val.alt.node, ambiguous_p);
        if ((node = node->val.alt.next) != NULL)
            goto next;
        break;
    default:
        assert(false);
    }

    return;
}

/* The function finds and returns a minimal cost parse(s). */
static YaepTreeNode *find_minimal_translation(YaepParseState *ps, YaepTreeNode *root, bool *ambiguous_p)
{
    YaepTreeNode**node_ptr;
    int cost;

    if (ps->run.parse_free != NULL)
    {
        ps->set_of_reserved_memory = create_hash_table(ps->run.grammar->alloc, ps->input_len* 4,
                                                       (hash_table_hash_function)reserv_mem_hash,
                                                       (hash_table_eq_function)reserv_mem_eq);

        VLO_CREATE(ps->tnodes_vlo, ps->run.grammar->alloc, ps->input_len* 4* sizeof(void*));
    }
    root = prune_to_minimal(ps, root, &cost);

    *ambiguous_p = false;
    traverse_pruned_translation(ps, root, ambiguous_p);

    if (ps->run.parse_free != NULL)
    {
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
                    (*ps->run.parse_free)((void*)n->val.anode.name);
                }
            }
            (*ps->run.parse_free)(n);
        }
        delete_hash_table(freed);
        VLO_DELETE(ps->tnodes_vlo);
        delete_hash_table(ps->set_of_reserved_memory);
    }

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

YaepTreeNode *build_parse_tree(YaepParseState *ps, bool *ambiguous_p)
{
    ps->loop_ambiguous_p = false;
    yaep_debug(ps, "build_parse_tree()");

    // The result pointer points to the final parse tree.
    YaepTreeNode *result;

    ps->n_parse_term_nodes = ps->n_parse_abstract_nodes = ps->n_parse_alt_nodes = 0;

    // Pick the final state set, where we completed the axiom $.
    YaepStateSet *set = ps->state_sets[ps->state_set_k];
    assert(ps->run.grammar->axiom != NULL);

    /* We have only one start dotted_rule: "$ : <start symb> eof .". */
    YaepDottedRule *dotted_rule = (set->core->dotted_rules != NULL ? set->core->dotted_rules[0] : NULL);

    if (dotted_rule == NULL
        || set->matched_lengths[0] != ps->state_set_k
        || dotted_rule->rule->lhs != ps->run.grammar->axiom || dotted_rule->dot_j != dotted_rule->rule->rhs_len)
    {
        // The parse did not reach the end of the input with the start rule.
        return NULL;
    }
    bool saved_one_parse_p = ps->run.grammar->one_parse_p;
    if (ps->run.grammar->cost_p)
    {
        /* We need all parses to choose the minimal one. */
        ps->run.grammar->one_parse_p = false;
    }

    parse_state_init(ps);

    // The result tree starts empty.
    result = NULL;

    /* Create the empty node:*/
    YaepTreeNode *empty_node = ((YaepTreeNode*)(*ps->run.parse_alloc)(sizeof(YaepTreeNode)));
    empty_node->type = YAEP_NIL;
    empty_node->val.nil.used = 0;

    verbose("ixml=", "building tree");

    YaepTreeBuilder tb;
    builder_init(&tb, ps, empty_node, ambiguous_p);
    run_builder(&tb, &result, dotted_rule);
    builder_free(&tb);

    give_copies_own_children(ps);

    free_parse_state(ps);
    ps->run.grammar->one_parse_p = saved_one_parse_p;
    if (ps->run.grammar->cost_p && *ambiguous_p)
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
        // The start rule $ (step 1) has no abstract node, it is always used, as the root.
        trace_tree_chosen(ps, 1, 0);
        hash_table_t visited = create_hash_table(ps->run.grammar->alloc, ps->input_len* 4 + 16,
                                                 (hash_table_hash_function)reserv_mem_hash,
                                                 (hash_table_eq_function)reserv_mem_eq);
        trace_chosen_nodes(ps, result, 1, visited);
        delete_hash_table(visited);
    }
    /* Free the empty node if it has not been used*/
    if (ps->run.parse_free != NULL)
    {
        if (!empty_node->val.nil.used)
        {
            ps->run.parse_free(empty_node);
        }
    }

    // Building one parse gives alternatives only for controlled ambiguities.
    assert(result != NULL);

    return result;
}

/* Hash of translation visit node.*/
unsigned trans_visit_node_hash(hash_table_entry_t n)
{
    return(size_t)((YaepTreeNodeVisit*) n)->node;
}

/* Equality of translation visit nodes.*/
bool trans_visit_node_eq(hash_table_entry_t n1, hash_table_entry_t n2)
{
    return(((YaepTreeNodeVisit*) n1)->node == ((YaepTreeNodeVisit*) n2)->node);
}

/* The following function returns the positive order number of node with number NUM.*/
int canon_node_id(int id)
{
    return (id < 0 ? -id-1 : id);
}

/* The following function checks presence translation visit node with
   given NODE in the table and if it is not present in the table, the
   function creates the translation visit node and inserts it into
   the table.*/
YaepTreeNodeVisit *visit_node(YaepParseState *ps, YaepTreeNode*node)
{
    YaepTreeNodeVisit trans_visit_node;
    hash_table_entry_t*entry;

    trans_visit_node.node = node;
    entry = find_hash_table_entry(ps->map_node_to_visit,
                                   &trans_visit_node, true);

    if (*entry == NULL)
    {
        /* If it is the new node, we did not visit it yet.*/
        trans_visit_node.num = -1 - ps->num_nodes_visits;
        ps->num_nodes_visits++;
        OS_TOP_ADD_MEMORY(ps->node_visits_os,
                           &trans_visit_node, sizeof(trans_visit_node));
       *entry =(hash_table_entry_t) OS_TOP_BEGIN(ps->node_visits_os);
        OS_TOP_FINISH(ps->node_visits_os);
    }
    return(YaepTreeNodeVisit*)*entry;
}

#endif
