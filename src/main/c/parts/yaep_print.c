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

#include "membuffer.h"
#include "yaep_print.h"
#include "yaep_structs.h"
#include "yaep_util.h"
#include "yaep_symbols.h"
#include "yaep_terminal_bitset.h"
#include "yaep_tree.h"

#endif

#ifdef YAEP_PRINT_MODULE

void print_core(MemBuffer*mb, YaepStateSetCore *c)
{
    membuffer_printf(mb, "c%d{", c->id);

    for (int i = 0; i < c->num_started_dotted_rules; ++i)
    {
        if (i > 0) membuffer_append_char(mb, ' ');

        // num_started_dotted_rules;
        YaepDottedRule *dotted_rule = c->dotted_rules[i];
        membuffer_printf(mb, "d%d", dotted_rule->id);
    }
    membuffer_printf(mb, "}");
}

/* The following function prints RULE with its translation(if TRANS_P) to file F.*/
void rule_print(MemBuffer *mb, YaepParseState *ps, YaepRule *rule, bool trans_p)
{
    int i;

    if (rule->mark != 0
        && rule->mark != ' '
        && rule->mark != '-'
        && rule->mark != '@'
        && rule->mark != '^')
    {
        membuffer_append(mb, "\n(yaep) internal error bad rule: ");
        print_symbol(mb, rule->lhs, false);
        debug_mb("ixml=", mb);
        free_membuffer_and_free_content(mb);
        assert(false);
    }

    char m = rule->mark;
    if (m >= 32 && m < 127)
    {
        membuffer_append_char(mb, m);
    }
    print_symbol(mb, rule->lhs, false);
    if (strcmp(rule->lhs->repr, rule->anode))
    {
        membuffer_append_char(mb, '(');
        membuffer_append(mb, rule->anode);
        membuffer_append_char(mb, ')');
    }
    membuffer_append(mb, " → ");
    int cost = rule->anode_cost;
    while (cost > 0)
    {
        membuffer_append_char(mb, '<');
        cost--;
    }
    for (i = 0; i < rule->rhs_len; i++)
    {
        char m = rule->marks[i];
        if (m >= 32 && m < 127)
        {
            membuffer_append_char(mb, m);
        }
        else
        {
            if (!m) membuffer_append(mb, "  ");
            else    assert(false);
        }
        print_symbol(mb, rule->rhs[i], false);
    }
    /*
      if (false && trans_p)
      {
      fprintf(f, "      | ");
      if (rule->anode != NULL)
      {
      fprintf(f, "%s(", rule->anode);
      }
      for(i = 0; i < rule->trans_len; i++)
      {
      for(j = 0; j < rule->rhs_len; j++)
      {
      if (rule->order[j] == i)
      {
      fprintf(f, " %d:", j);
      // TODO symbol_print(f, rule->rhs[j], false);
      break;
      }
      }
      if (j >= rule->rhs_len)
      {
      fprintf(f, " nil");
      }
      }
      if (rule->anode != NULL)
      {
      fprintf(f, " )");
      }
    */
}

/* The following function prints RULE to file F with dot in position pos.
   Pos == 0 means that the dot is all the way to the left in the starting position.
   Pos == rhs_len means that the whole rule has been matched. */
void print_rule_with_dot(MemBuffer *mb, YaepParseState *ps, YaepRule *rule, int dot_j)
{
    assert(dot_j >= 0 && dot_j <= rule->rhs_len);

    print_symbol(mb, rule->lhs, false);
    membuffer_append(mb, " → ");
    for(int j = 0; j < rule->rhs_len; j++)
    {
        membuffer_append(mb, j == dot_j ? " · " : " ");
        print_symbol(mb, rule->rhs[j], false);
    }

    /*
    if (rule->rhs_len == dot_j && rule->rhs_len == 0)
    {
        membuffer_append(mb, " ε");
        }*/
}

void print_rule(MemBuffer *mb, YaepParseState *ps, YaepRule *rule)
{
    int i;

    print_symbol(mb, rule->lhs, false);
    membuffer_append(mb, " → ");
    for(i = 0; i < rule->rhs_len; i++)
    {
        membuffer_append_char(mb, ' ');
        print_symbol(mb, rule->rhs[i], false);
    }
}

/* The following function prints the dotted_rule. */
void print_dotted_rule(MemBuffer *mb,
                       YaepParseState *ps,
                       int set_k, // The state set of the item, the position where it ends.
                       YaepDottedRule *dotted_rule,
                       int matched_length,
                       int parent_id)
{
    char buf[256];

    assert(matched_length >= 0);

    int from = set_k-matched_length;
    int to = set_k;

    snprintf(buf, 256, "(d%d,%d-%d) ", dotted_rule->id, from, to);
    membuffer_append(mb, buf);

    if (matched_length == 0)
    {
        if (dotted_rule->rule->rhs_len == dotted_rule->dot_j)
        {
            snprintf(buf, 256, "full/%d ", ps->input_len);
        }
        else
        {
            snprintf(buf, 256, "none/%d ", ps->input_len);
        }
    }
    else if (matched_length > 0)
    {
        if (dotted_rule->rule->rhs_len == dotted_rule->dot_j)
        {
            snprintf(buf, 256, "full/%d ", ps->input_len);
        }
        else
        {
            snprintf(buf, 256, "part/%d ", ps->input_len);
        }
    }

    membuffer_append(mb, buf);

    print_rule_with_dot(mb, ps, dotted_rule->rule, dotted_rule->dot_j);
}

/* The following function prints the dotted_rule blocked by a not operator. */
void print_dotted_rule_blocked(MemBuffer *mb,
                               YaepParseState *ps,
                               int set_k, // The state set of the item, the position where it ends.
                               YaepDottedRule *dotted_rule,
                               int matched_length,
                               int parent_id)
{
    char buf[256];

    assert(matched_length >= 0);

    int from = set_k-matched_length;
    int to = set_k;

    snprintf(buf, 256, "(d%d,%d-%d) ", dotted_rule->id, from, to);
    membuffer_append(mb, buf);

    snprintf(buf, 256, "block/%d ", ps->input_len);
    membuffer_append(mb, buf);

    print_rule_with_dot(mb, ps, dotted_rule->rule, dotted_rule->dot_j);
}

void print_matched_lenghts(MemBuffer *mb, YaepStateSet *s)
{
    for (int i = 0; i < s->core->num_started_dotted_rules; ++i)
    {
        if (i > 0) membuffer_append_char(mb, ' ');
        membuffer_printf(mb, "%d(d%d)", s->matched_lengths[i], s->core->dotted_rules[i]->id);
    }
}

/* The following function prints the state set with all its dotted_rules and their
   matched_lengths into MB. FROM_I is the position of the set. */
void print_state_set(MemBuffer *mb,
                     YaepParseState *ps,
                     YaepStateSet *state_set,
                     int from_i)
{
    StateVars vars;
    fetch_state_vars(ps, state_set, &vars);

    membuffer_printf(mb, "@%d summary s%dc%d", ps->tok_i, vars.state_id, vars.core_id);

    int dotted_rule_id = 0;
    for(; dotted_rule_id < vars.num_dotted_rules; dotted_rule_id++)
    {
        int matched_length = find_matched_length(ps, state_set, &vars, dotted_rule_id);
        membuffer_append(mb, "\n");
        print_dotted_rule(mb, ps, from_i, vars.dotted_rules[dotted_rule_id], matched_length, -1);
    }
}

/* The following function prints symbol SYMB to file F.  Terminal is
   printed with its code if CODE_P. */
void print_symbol(MemBuffer *mb, YaepSymbol *symb, bool code_p)
{
    if (symb->is_terminal)
    {
        membuffer_append(mb, symb->hr);
        return;
    }
    membuffer_append(mb, symb->repr);
    if (code_p && symb->is_terminal)
    {
        membuffer_printf(mb, "(%d)", symb->u.terminal.code);
    }
}

// The symbols rhs[from_j] to rhs[to_j-1] of the rule as text, eg "S '+' M". Free it.
static char *symbols_text(YaepRule *rule, int from_j, int to_j)
{
    MemBuffer *mb = new_membuffer();
    for (int j = from_j; j < to_j; j++)
    {
        if (j > from_j) membuffer_append_char(mb, ' ');
        print_symbol(mb, rule->rhs[j], false);
    }
    membuffer_append_null(mb);
    return free_membuffer_but_return_trimmed_content(mb);
}

void trace_item(YaepParseState *ps, YaepDottedRule *dotted_rule, int matched_length, bool blocked)
{
    if (!ps->run.trace_event) return;

    YaepRule *rule = dotted_rule->rule;
    bool complete = rule->rhs_len == dotted_rule->dot_j;

    YaepTraceEvent e;
    memset(&e, 0, sizeof(e));
    e.kind = YAEP_TRACE_ITEM;
    e.id = dotted_rule->id;
    // The item belongs to the state set being built, state_set_k+1 (0 for the start set,
    // when state_set_k is -1): it ends there and starts matched_length tokens earlier.
    // The same input range as print_dotted_rule.
    e.from = ps->state_set_k+1-matched_length;
    e.to = ps->state_set_k+1;
    e.state = blocked ? "blocked" : complete ? "complete" : matched_length == 0 ? "predicted" : "partial";
    e.lhs = rule->lhs->repr;
    char *matched = symbols_text(rule, 0, dotted_rule->dot_j);
    char *expected = symbols_text(rule, dotted_rule->dot_j, rule->rhs_len);
    e.matched = matched;
    e.expected = expected;
    ps->run.trace_event(&ps->run, &e);
    free(matched);
    free(expected);
}

void trace_rule(YaepParseState *ps, YaepRule *rule)
{
    if (!ps->run.trace_event) return;

    YaepTraceEvent e;
    memset(&e, 0, sizeof(e));
    e.kind = YAEP_TRACE_RULE;
    e.lhs = rule->lhs->repr;
    char *rhs = symbols_text(rule, 0, rule->rhs_len);
    e.matched = rhs;
    ps->run.trace_event(&ps->run, &e);
    free(rhs);
}

/* The abstract node of state is added to the tree, number it with the next build step. */
void trace_tree_step(YaepParseState *ps, YaepParseTreeBuildState *state)
{
    state->trace_step = ++ps->trace_tree_steps;
    if (!ps->run.trace_event) return;

    YaepRule *rule = state->dotted_rule->rule;
    YaepTraceEvent e;
    memset(&e, 0, sizeof(e));
    e.kind = YAEP_TRACE_TREE;
    e.id = state->dotted_rule->id;
    e.from = state->from_i;
    e.to = state->state_set_k;
    e.step = state->trace_step;
    e.parent = state->parent_anode_state ? state->parent_anode_state->trace_step : 0;
    e.lhs = rule->lhs->repr;
    char *rhs = symbols_text(rule, 0, rule->rhs_len);
    e.matched = rhs;
    ps->run.trace_event(&ps->run, &e);
    free(rhs);
}

/* The node added at step costs cost, with its children. */
void trace_tree_cost(YaepParseState *ps, int step, int cost)
{
    if (!ps->run.trace_event || step == 0) return;

    YaepTraceEvent e;
    memset(&e, 0, sizeof(e));
    e.kind = YAEP_TRACE_COST;
    e.step = step;
    e.cost = cost;
    ps->run.trace_event(&ps->run, &e);
}

/* The node added at step is in the final tree, below the node added at parent. */
void trace_tree_chosen(YaepParseState *ps, int step, int parent)
{
    if (!ps->run.trace_event || step == 0) return;

    YaepTraceEvent e;
    memset(&e, 0, sizeof(e));
    e.kind = YAEP_TRACE_CHOSEN;
    e.step = step;
    e.parent = parent;
    ps->run.trace_event(&ps->run, &e);
}

#endif
