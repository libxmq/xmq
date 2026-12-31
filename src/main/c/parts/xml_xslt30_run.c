/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#include"xml_uri.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<limits.h>

#ifdef XML_XSLT30_RUN_MODULE

#define XSLT30_NS "http://www.w3.org/1999/XSL/Transform"
#define X30_ERR_NS "http://www.w3.org/2005/xqt-errors"
// The deepest nesting of templates, functions and variables.
#define X30_MAX_CALLS 2500

/* The memory of a value is a scope of the evaluator. A template or an iteration whose result is
   added to a node has a scope of its own, since the result is copied. When the result is a
   sequence the values must live as long as it, so there is no new scope. */


// Expressions ////////////////////////////////////////////////////////////////////////////

/** Raise the error of the evaluator. An error from a callback keeps its position. */
void xml_xslt30_rethrow(Xslt30Run *r, const Xp3Error *e)
{
    Xslt30Error *in = &r->inner;
    if ((in->code[0] || in->not_implemented) && !strcmp(in->code, e->code) && !strncmp(in->message, e->message, sizeof(e->message) - 1))
    {
        *r->c.error = *in;
        memset(in, 0, sizeof(*in));
        longjmp(r->c.jump, 1);
    }
    xml_xslt30_raise_error(&r->c, NULL, e);
}

void xml_xslt30_save(Xslt30Run *r, Xslt30Saved *s)
{
    memcpy(&s->jump, &r->c.jump, sizeof(jmp_buf));
    s->d = r->d;
    s->current = r->current;
    s->at = r->c.at;
    s->level = xp3_scope_level(r->ctx);
}

void xml_xslt30_restore(Xslt30Run *r, const Xslt30Saved *s)
{
    memcpy(&r->c.jump, &s->jump, sizeof(jmp_buf));
    r->d = s->d;
    r->current = s->current;
    r->c.at = s->at;
    while (xp3_scope_level(r->ctx) > s->level) xp3_scope_leave(r->ctx, NULL, NULL);
}

const Xp3Value *xml_xslt30_eval(Xslt30Run *r, const Xp3Expr *e)
{
    Xp3Error *error = &r->xp_error;
    Xp3ContextItem before = r->current;
    r->current = r->d.focus;
    const Xp3Value *v = xp3_run(r->ctx, e, &r->d.focus, error);
    if (!v) xml_xslt30_rethrow(r, error);
    r->current = before;
    return v;
}

static bool x30_test(Xslt30Run *r, const Xp3Expr *e)
{
    Xp3Error *error = &r->xp_error;
    Xp3ContextItem before = r->current;
    r->current = r->d.focus;
    bool b = false;
    if (!xp3_run_boolean(r->ctx, e, &r->d.focus, &b, error)) xml_xslt30_rethrow(r, error);
    r->current = before;
    return b;
}

void xml_xslt30_enter(Xslt30Run *r)
{
    if (!xp3_scope_enter(r->ctx)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
}

const Xp3Value *xml_xslt30_leave(Xslt30Run *r, const Xp3Value *v)
{
    Xp3Error *error = &r->xp_error;
    const Xp3Value *w = xp3_scope_leave(r->ctx, v, error);
    if (v && !w) xml_xslt30_rethrow(r, error);
    return w;
}

Xp3Value *xml_xslt30_new_value(Xslt30Run *r)
{
    Xp3Value *v = xp3_value_new(r->ctx);
    if (!v) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    return v;
}

/** The same value, for as long as the run lives. */
static const Xp3Value *x30_keep(Xslt30Run *r, const Xp3Value *v)
{
    Xp3Error error;
    const Xp3Value *kept = xp3_value_keep(r->ctx, v, &error);
    if (!kept) xml_xslt30_rethrow(r, &error);
    return kept;
}

static const Xp3Value *x30_string(Xslt30Run *r, const char *s)
{
    Xp3Value *v = xml_xslt30_new_value(r);
    if (!xp3_value_add_string(r->ctx, v, s)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    return v;
}

/** Convert the value to the type of the attribute as, which can be NULL. A value that does not
    match is the error code. */
const Xp3Value *xml_xslt30_convert(Xslt30Run *r, const Xp3Value *v, const Xslt30Attr *as, const char *what, const char *code)
{
    if (!as) return v;
    Xp3Error *error = &r->xp_error;
    const Xp3Value *w = xp3_value_convert(r->ctx, v, as->expr, what, error);
    if (w) return w;
    // Also an untyped value that is not in the lexical space of the type has the wrong type.
    if (!strcmp(error->code, "XPTY0004") || !strcmp(error->code, "FORG0001")) snprintf(error->code, sizeof(error->code), "%s", code);
    xml_xslt30_rethrow(r, error);
    return NULL;
}

static const char *x30_parts(Xslt30Run *r, const Xslt30Part *parts, size_t n)
{
    size_t len = 0;
    const char **s = (const char**)xml_xslt30_temp(r, (n + 1) * sizeof(char*));
    for (size_t i = 0; i < n; i++)
    {
        s[i] = parts[i].expr ? xml_xslt30_join(r, xml_xslt30_eval(r, parts[i].expr), " ") : parts[i].text;
        len += strlen(s[i]);
    }
    char *out = (char*)xml_xslt30_temp(r, len + 1), *p = out;
    for (size_t i = 0; i < n; i++)
    {
        size_t k = strlen(s[i]);
        memcpy(p, s[i], k);
        p += k;
    }
    return out;
}

/** The string of an attribute that can be a value template, absent when there is no attribute. */
const char *xml_xslt30_avt(Xslt30Run *r, const Xslt30Instr *i, const char *name, const char *absent)
{
    const Xslt30Attr *a = xml_xslt30_attr(i, name);
    if (!a) return absent;
    return a->parts ? x30_parts(r, a->parts, a->num_parts) : a->text;
}

const char *xml_xslt30_avt_word(Xslt30Run *r, const Xslt30Instr *i, const char *name, const char *absent)
{
    const char *s = xml_xslt30_avt(r, i, name, absent);
    return s ? xml_xslt30_trim(&r->c, s) : NULL;
}

bool xml_xslt30_avt_bool(Xslt30Run *r, const Xslt30Instr *i, const char *name, bool absent)
{
    const char *s = xml_xslt30_avt_word(r, i, name, absent ? "yes" : "no");
    int b = xml_xslt30_bool(s);
    if (b < 0) XSLT30_FAIL(r, "XTDE0030", "the value \"%.100s\" of the attribute %s is not yes or no", s, name);
    return b;
}

static int x30_word(const Xslt30Attr *attrs, const char *name, int absent)
{
    // The attributes of a literal result element have a qname, those of xsl: there do not.
    while (attrs && (attrs->qname.local || strcmp(attrs->name, name))) attrs = attrs->next;
    return attrs ? attrs->word : absent;
}

/** The default mode of the package. */
static const Xslt30Mode *x30_default_mode(const Xslt30Run *r, const Xslt30Package *p)
{
    return xml_xslt30_bind_mode(r->s, p, p->default_mode);
}

// Variables and parameters ///////////////////////////////////////////////////////////////

static bool x30_has_content(const Xslt30Instr *i)
{
    for (const Xslt30Instr *n = i->first; n; n = n->next)
    {
        if (n->op != XSLT30_SORT && n->op != XSLT30_FALLBACK && n->op != XSLT30_PARAM) return true;
    }
    return false;
}

/** The sequence that the content of the instruction gives. */
const Xp3Value *xml_xslt30_content(Xslt30Run *r, const Xslt30Instr *i)
{
    Xslt30Out o = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
    xml_xslt30_sequence(r, i->first, &o);
    return o.seq;
}

/** The value of the attribute select, or the sequence of the content. */
const Xp3Value *xml_xslt30_select_or_content(Xslt30Run *r, const Xslt30Instr *i)
{
    const Xslt30Attr *select = xml_xslt30_attr(i, "select");
    return select ? xml_xslt30_eval(r, select->expr) : xml_xslt30_content(r, i);
}

static const Xp3Value *x30_document_param(Xslt30Run *r, XMQNode *document);

/** The value of a variable, or the default value of a parameter. */
static const Xp3Value *x30_variable_value(Xslt30Run *r, const Xslt30Instr *i, const char *code)
{
    const Xslt30Attr *select = xml_xslt30_attr(i, "select"), *as = xml_xslt30_attr(i, "as");
    const Xp3Value *v;
    bool was_temporary = r->d.is_temporary;
    r->d.is_temporary = true;
    xml_xslt30_enter(r);
    if (select) v = xml_xslt30_eval(r, select->expr);
    else if (as) v = xml_xslt30_content(r, i);
    else if (!x30_has_content(i)) v = x30_string(r, "");
    else
    {
        // The content makes a document.
        Xslt30Out o = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
        Xslt30Out doc = xml_xslt30_add_document(r, &o);
        xml_xslt30_sequence(r, i->first, &doc);
        v = o.seq;
    }
    char what[200];
    snprintf(what, sizeof(what), "value of %s %.150s", i->op == XSLT30_VARIABLE ? "the variable" : "the parameter", i->name.local);
    r->c.at = i;
    v = xml_xslt30_leave(r, xml_xslt30_convert(r, v, as, what, code));
    r->d.is_temporary = was_temporary;
    return v;
}

static bool x30_allows_nothing(Xslt30Run *r, const Xslt30Attr *as)
{
    return !as || xp3_value_convert(r->ctx, xml_xslt30_new_value(r), as->expr, "value", NULL);
}

static void x30_check_depth(Xslt30Run *r)
{
    if (++r->d.depth > X30_MAX_CALLS || !xp3_ctx_has_stack(r->ctx)) XSLT30_FAIL(r, "XPDY0130", "the templates and functions are nested too deep (%zu)", r->d.depth);
}

/** Start with the variables of another declaration. */
void xml_xslt30_new_frame(Xslt30Run *r, const Xslt30Component *k)
{
    x30_check_depth(r);
    r->d.slots = (const Xp3Value**)xml_xslt30_temp(r, (k->num_slots + 1) * sizeof(Xp3Value*));
}

static const Xslt30Arg *x30_find_arg(const Xslt30Arg *a, Xslt30Name name)
{
    while (a && !xml_xslt30_same_name(a->name, name)) a = a->next;
    return a;
}

/** Evaluate the xsl:with-param children. Tunnel parameters are put in front of those in tunnel. */
const Xslt30Arg *xml_xslt30_args(Xslt30Run *r, const Xslt30Instr *i, const Xslt30Arg **tunnel)
{
    const Xslt30Arg *args = NULL;
    for (const Xslt30Instr *p = i->first; p; p = p->next)
    {
        if (p->op != XSLT30_WITH_PARAM) continue;
        r->c.at = p;
        Xslt30Arg *a = (Xslt30Arg*)xml_xslt30_temp(r, sizeof(Xslt30Arg));
        a->name = p->name;
        a->value = x30_variable_value(r, p, i->op == XSLT30_EVALUATE ? "XTTE0590" : "XTTE0570");
        a->tunnel = x30_word(p->attrs, "tunnel", 0) == 1;
        a->next = a->tunnel ? (Xslt30Arg*)*tunnel : (Xslt30Arg*)args;
        if (a->tunnel) *tunnel = a;
        else args = a;
    }
    r->c.at = i;
    return args;
}

/** Give the parameters their values from the arguments, or their defaults. */
void xml_xslt30_bind_params(Xslt30Run *r, const Xslt30Instr *decl, const Xslt30Arg *args)
{
    for (const Xslt30Instr *p = decl->first; p; p = p->next)
    {
        if (p->op != XSLT30_PARAM) continue;
        bool tunnel = x30_word(p->attrs, "tunnel", 0) == 1;
        const Xslt30Arg *a = x30_find_arg(tunnel ? r->d.tunnel : args, p->name);
        const Xslt30Attr *as = xml_xslt30_attr(p, "as");
        r->c.at = p;
        if (a)
        {
            char what[200];
            snprintf(what, sizeof(what), "value of the parameter %.150s", p->name.local);
            r->d.slots[p->slot] = xml_xslt30_convert(r, a->value, as, what, "XTTE0590");
            continue;
        }
        bool has_default = xml_xslt30_attr(p, "select") || x30_has_content(p);
        if (x30_word(p->attrs, "required", 0) == 1 || (!has_default && !x30_allows_nothing(r, as)))
        {
            XSLT30_FAIL(r, "XTDE0700", "the template is called without the parameter %s", p->name.local);
        }
        r->d.slots[p->slot] = !has_default && as ? xml_xslt30_new_value(r) : x30_variable_value(r, p, "XTTE0590");
    }
}

/** A global variable or parameter, evaluated when it is used for the first time. */
static const Xp3Value *x30_global(Xslt30Run *r, size_t index)
{
    if (r->globals[index]) return r->globals[index];
    const Xslt30Component *g = r->s->globals[index];
    if (g->value) return r->globals[index] = g->value;
    if (r->evaluating[index]) XSLT30_FAIL(r, "XTDE0640", "the global variable %s needs its own value", g->name.local);
    Xslt30State before = r->d;
    const Xslt30Instr *at = r->c.at;
    memset(&r->d, 0, sizeof(r->d));
    r->d.depth = before.depth;
    if (g->package == r->s->top) r->d.focus = r->global;
    r->d.mode = x30_default_mode(r, g->package);
    r->d.no_output_uri = true;
    r->c.at = g->decl;
    if (g->visibility == XSLT30_VIS_ABSTRACT) XSLT30_FAIL(r, "XTDE3052", "the variable %s is abstract", g->name.local);
    r->evaluating[index] = true;
    xml_xslt30_enter(r);
    xml_xslt30_new_frame(r, g);
    const Xp3Value *v = NULL;
    const Xslt30Instr *d = g->decl;
    const Xslt30Attr *as = xml_xslt30_attr(d, "as");
    for (size_t i = 0; d->op == XSLT30_PARAM && i < r->start->num_params && !v; i++)
    {
        const Xslt30Param *p = &r->start->params[i];
        Xslt30Name name = { p->uri && *p->uri ? p->uri : NULL, p->local };
        if (!xml_xslt30_same_name(name, g->name)) continue;
        Xslt30Static st;
        memset(&st, 0, sizeof(st));
        st.xpath = r->start->xpath;
        memset(&r->d.focus, 0, sizeof(r->d.focus));
        const Xp3Value *given = p->document ? x30_document_param(r, p->document) : p->value ? p->value : xml_xslt30_eval(r, xml_xslt30_expr(&r->c, NULL, &st, p->select, false));
        v = xml_xslt30_convert(r, given, as, "value of the parameter", "XTTE0590");
    }
    if (!v)
    {
        bool has_default = xml_xslt30_attr(d, "select") || x30_has_content(d);
        if (d->op == XSLT30_PARAM && !has_default && !x30_allows_nothing(r, as))
        {
            XSLT30_FAIL(r, "XTDE0700", "the parameter %s has no value", d->name.local);
        }
        v = !has_default && as ? xml_xslt30_new_value(r) : x30_variable_value(r, d, d->op == XSLT30_PARAM ? "XTTE0590" : "XTTE0570");
    }
    Xp3Error error;
    v = xp3_value_keep(r->ctx, v, &error);
    if (!v) xml_xslt30_rethrow(r, &error);
    xml_xslt30_leave(r, NULL);
    r->evaluating[index] = false;
    r->globals[index] = v;
    r->d = before;
    r->c.at = at;
    return v;
}

// Template rules /////////////////////////////////////////////////////////////////////////

bool xml_xslt30_matches(Xslt30Run *r, const Xp3Expr *pattern, size_t first, size_t n, const Xslt30Instr *at)
{
    r->current = r->d.focus;
    for (size_t i = first; i < first + n; i++)
    {
        Xp3Error error;
        bool matches = false;
        if (!xp3_pattern_match(r->ctx, pattern, i, r->d.focus.value, r->d.focus.index, &matches, &error))
        {
            // An error in a predicate means no match, except for one that stops the transform.
            if (error.not_implemented || !strcmp(error.code, "XTDE0640") || !strcmp(error.code, "XTDE0000") || !strcmp(error.code, "XTMM9000"))
            {
                r->c.at = at;
                xml_xslt30_rethrow(r, &error);
            }
            memset(&r->inner, 0, sizeof(r->inner));
        }
        if (matches) return true;
    }
    return false;
}

static bool x30_rule_matches(Xslt30Run *r, const Xslt30Rule *rule)
{
    return xml_xslt30_matches(r, rule->pattern, rule->alternative, rule->num_alternatives, rule->component->decl);
}

void xml_xslt30_no_group(Xslt30Run *r)
{
    r->d.group = NULL;
    r->d.group_key = NULL;
    r->d.captured = NULL;
    r->d.merge = NULL;
}

/** The first rule for the context item from rule number i of the mode with a precedence from low
    up to high, or NULL. The precedences only apply to the rules of the package only, the rules
    of others are not used, unless only is NULL. */
static const Xslt30Rule *x30_find_rule(Xslt30Run *r, const Xslt30Mode *mode, size_t i, int low, int high, const Xslt30Package *only)
{
    const Xslt30State d = r->d;
    Xp3ContextItem before = r->current;
    const Xslt30Rule *found = NULL;
    r->d.no_output_uri = true;
    xml_xslt30_no_group(r);
    // Only the rules that can match a node of its name are tried: the rules for the name and the
    // others merged, in order.
    const size_t *named = NULL, *other = NULL;
    size_t num_named = 0, num_other = 0, a = 0, b = 0;
    bool indexed = mode->index.size != 0;
    if (indexed)
    {
        const XMQNode *n = r->d.focus.value ? xp3_value_node(r->d.focus.value, r->d.focus.index) : NULL;
        XmlNodeKind k = n ? xml_node_kind(n) : XML_DOM_TEXT;
        if (n && (k == XML_DOM_ELEMENT || k == XML_DOM_ATTRIBUTE)) named = xml_xslt30_named_rules(mode, xml_node_name(n), &num_named);
        other = mode->index.other;
        num_other = mode->index.num_other;
        while (a < num_named && named[a] < i) a++;
        while (b < num_other && other[b] < i) b++;
    }
    // The variables in a pattern are the global ones.
    while (!found)
    {
        if (indexed)
        {
            if (a < num_named && (b >= num_other || named[a] < other[b])) i = named[a++];
            else if (b < num_other) i = other[b++];
            else break;
        }
        else if (i >= mode->num_rules) break;
        const Xslt30Rule *rule = &mode->rules[i++];
        if (only && rule->component->package != only) continue;
        if (rule->component->precedence >= low && rule->component->precedence <= high && x30_rule_matches(r, rule)) found = rule;
    }
    if (found) i = (size_t)(found - mode->rules) + 1;
    bool fail = mode->decl && x30_word(mode->decl->attrs, "on-multiple-match", 0) == 1;
    bool warn = mode->decl && r->start->on_warning && x30_word(mode->decl->attrs, "warning-on-multiple-match", 0) == 1;
    if (found && (fail || warn))
    {
        for (; i < mode->num_rules; i++)
        {
            const Xslt30Rule *rule = &mode->rules[i];
            if (rule->component->precedence != found->component->precedence || rule->priority != found->priority) break;
            if (rule->component == found->component || !x30_rule_matches(r, rule)) continue;
            if (fail) XSLT30_FAIL(r, "XTDE0540", "two template rules match with the same priority");
            r->start->on_warning(r->start->user_data, "two template rules match with the same priority");
            break;
        }
    }
    r->d = d;
    r->current = before;
    return found;
}

static void x30_run_one_template(Xslt30Run *r, const Xslt30Component *k, const Xslt30Arg *args, Xslt30Out *o);

/** A copy of the arguments up to stop in the scope around the current one. */
static const Xslt30Arg *x30_outer_args(Xslt30Run *r, const Xslt30Arg *a, const Xslt30Arg *stop)
{
    if (a == stop) return stop;
    Xslt30Arg *copy = (Xslt30Arg*)xp3_ctx_alloc_outer(r->ctx, sizeof(Xslt30Arg));
    if (!copy) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    *copy = *a;
    copy->value = xp3_value_outer(r->ctx, a->value, &r->xp_error);
    if (!copy->value) xml_xslt30_rethrow(r, &r->xp_error);
    copy->next = (Xslt30Arg*)x30_outer_args(r, a->next, stop);
    return copy;
}

/** Run the template in the current focus, and the templates that it calls last (tail calls). */
static void x30_run_template(Xslt30Run *r, const Xslt30Component *k, const Xslt30Arg *args, Xslt30Out *o)
{
    Xslt30State before = r->d;
    const Xslt30Instr *at = r->c.at;
    for (;;)
    {
        const Xslt30Arg *tunnel = r->d.tunnel;
        x30_run_one_template(r, k, args, o);
        if (!r->tail_target) break;
        // The arguments are made in the scope of the template, which ends now.
        const Xslt30Component *next = r->tail_target;
        Xslt30State d = r->tail_state;
        args = r->tail_args;
        r->c.at = r->tail_at;
        r->tail_target = NULL;
        if (o->parent)
        {
            args = x30_outer_args(r, args, NULL);
            d.tunnel = x30_outer_args(r, d.tunnel, tunnel);
            xml_xslt30_leave(r, NULL);
        }
        // The same depth, the new template replaces the one that called it.
        d.depth = before.depth;
        r->d = d;
        k = next;
    }
    r->d = before;
    r->c.at = at;
}

static void x30_run_one_template(Xslt30Run *r, const Xslt30Component *k, const Xslt30Arg *args, Xslt30Out *o)
{
    if (k->visibility == XSLT30_VIS_ABSTRACT) XSLT30_FAIL(r, "XTDE3052", "the template %s is abstract", k->name.local);
    const Xslt30Instr *decl = k->decl, *at = r->c.at;
    const Xslt30Attr *as = xml_xslt30_attr(decl, "as");
    Xslt30State before = r->d;
    if (o->parent) xml_xslt30_enter(r);
    xml_xslt30_new_frame(r, k);
    for (const Xslt30Instr *i = decl->first; i; i = i->next)
    {
        if (i->op != XSLT30_CONTEXT_ITEM) continue;
        r->c.at = i;
        int use = x30_word(i->attrs, "use", 1);
        if (use == 2) memset(&r->d.focus, 0, sizeof(r->d.focus));
        else if (use == 0 && !r->d.focus.value) XSLT30_FAIL(r, "XTTE3090", "the template needs a context item");
        const Xslt30Attr *type = xml_xslt30_attr(i, "as");
        if (!type || !r->d.focus.value) continue;
        Xp3Value *one = xml_xslt30_new_value(r);
        xp3_value_add_item(r->ctx, one, r->d.focus.value, r->d.focus.index);
        if (!xp3_value_instance(r->ctx, one, type->expr)) XSLT30_FAIL(r, "XTTE0590", "the context item does not have the type %s", type->text);
    }
    xml_xslt30_bind_params(r, decl, args);
    if (as)
    {
        Xslt30Out all = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
        all.is_final = o->is_final;
        xml_xslt30_sequence(r, decl->first, &all);
        const Xp3Value *v = all.seq;
        r->c.at = decl;
        xml_xslt30_add_value(r, o, xml_xslt30_convert(r, v, as, "result of the template", "XTTE0505"));
    }
    else xml_xslt30_sequence(r, decl->first, o);
    // With a tail call x30_run_template ends the scope, after it has copied the arguments.
    if (o->parent && !r->tail_target) xml_xslt30_leave(r, NULL);
    r->d = before;
    r->c.at = at;
}

static void x30_apply(Xslt30Run *r, const Xp3Value *v, const Xslt30Mode *mode, const Xslt30Arg *args, Xslt30Out *o);

/** The nodes that the axis child (or attribute) gives for the context node. */
static const Xp3Value *x30_nodes(Xslt30Run *r, XMQNode *n, bool attributes)
{
    Xp3Value *v = xml_xslt30_new_value(r);
    if (attributes)
    {
        XMQAttr *a = xml_node_kind(n) == XML_DOM_ELEMENT ? xml_node_first_attr(n) : NULL;
        for (; a; a = xml_attr_next(a)) xp3_value_add_node(r->ctx, v, xml_attr_node(a));
        return v;
    }
    XmlNodeKind k = xml_node_kind(n);
    if (k != XML_DOM_ELEMENT && k != XML_DOM_DOCUMENT) return v;
    for (XMQNode *ch = xml_node_first_child(n); ch; ch = xml_node_next(ch))
    {
        k = xml_node_kind(ch);
        if (k == XML_DOM_ELEMENT || k == XML_DOM_TEXT || k == XML_DOM_CDATA || k == XML_DOM_COMMENT || k == XML_DOM_PI) xp3_value_add_node(r->ctx, v, ch);
    }
    return v;
}

/** The built-in template rule of the mode for the context item. */
static void x30_built_in(Xslt30Run *r, const Xslt30Mode *mode, const Xslt30Arg *args, Xslt30Out *o)
{
    enum { DEEP_COPY, SHALLOW_COPY, DEEP_SKIP, SHALLOW_SKIP, TEXT_ONLY_COPY, FAIL };
    int rule = mode->decl ? x30_word(mode->decl->attrs, "on-no-match", TEXT_ONLY_COPY) : TEXT_ONLY_COPY;
    const Xp3Value *v = r->d.focus.value;
    size_t index = r->d.focus.index;
    XMQNode *n = xp3_value_node(v, index);
    XmlNodeKind k = n ? xml_node_kind(n) : XML_DOM_TEXT;
    bool is_parent = n && (k == XML_DOM_ELEMENT || k == XML_DOM_DOCUMENT);
    const char *type = xp3_value_type(v, index);
    r->d.rule = NULL;
    if (rule == FAIL) XSLT30_FAIL(r, "XTDE0555", "no template rule matches %s%s", n ? "the node " : type, n && xml_node_name(n) ? xml_node_name(n) : "");
    if (rule == DEEP_COPY || (rule == SHALLOW_COPY && !is_parent))
    {
        if (n) xml_xslt30_add_copy(r, o, n, true);
        else xml_xslt30_add_item(r, o, v, index);
        return;
    }
    if (rule == SHALLOW_COPY)
    {
        Xslt30Out in = *o;
        if (k == XML_DOM_ELEMENT)
        {
            Xslt30Name name = { xml_node_ns_uri(n), xml_node_name(n) };
            in = xml_xslt30_add_element(r, o, xml_node_ns_prefix(n), name);
            xml_xslt30_copy_namespaces(in.parent, n);
        }
        else if (!o->parent) in = xml_xslt30_add_document(r, o);
        if (in.parent != o->parent) xml_xslt30_copy_base(r, in.parent, n);
        x30_apply(r, x30_nodes(r, n, true), mode, args, &in);
        x30_apply(r, x30_nodes(r, n, false), mode, args, &in);
        if (k == XML_DOM_DOCUMENT && o->parent) *o = in;
        return;
    }
    if (!n && !strcmp(type, "array(*)") && rule != DEEP_SKIP)
    {
        Xp3Value *one = xml_xslt30_new_value(r);
        xp3_value_add_item(r->ctx, one, v, index);
        Xp3Error error;
        const Xp3Value *members = xp3_value_flatten(r->ctx, one, &error);
        if (!members) xml_xslt30_rethrow(r, &error);
        x30_apply(r, members, mode, args, o);
        return;
    }
    if (is_parent && (rule != DEEP_SKIP || k == XML_DOM_DOCUMENT))
    {
        if (rule == SHALLOW_SKIP) x30_apply(r, x30_nodes(r, n, true), mode, args, o);
        x30_apply(r, x30_nodes(r, n, false), mode, args, o);
        return;
    }
    if (rule != TEXT_ONLY_COPY || (n && (k == XML_DOM_COMMENT || k == XML_DOM_PI || k == XML_DOM_NAMESPACE))) return;
    if (!n && (!strcmp(type, "map(*)") || !strcmp(type, "function(*)"))) return;
    Xp3Value *one = xml_xslt30_new_value(r);
    xp3_value_add_item(r->ctx, one, v, index);
    xml_xslt30_add_text(r, o, xml_xslt30_join(r, one, ""));
}

/** Apply the rule, or the built-in one, to the context item. */
static void x30_apply_rule(Xslt30Run *r, const Xslt30Mode *mode, const Xslt30Rule *rule, const Xslt30Arg *args, Xslt30Out *o)
{
    r->d.mode = mode;
    r->d.rule = rule;
    if (rule)
    {
        x30_run_template(r, rule->component, args, o);
        return;
    }
    x30_check_depth(r);
    if (r->start->on_warning && mode->decl && x30_word(mode->decl->attrs, "warning-on-no-match", 0) == 1) r->start->on_warning(r->start->user_data, "no template rule matches");
    if (o->parent) xml_xslt30_enter(r);
    x30_built_in(r, mode, args, o);
    if (o->parent) xml_xslt30_leave(r, NULL);
}

/** Apply templates to all items of the value. */
static void x30_apply(Xslt30Run *r, const Xp3Value *v, const Xslt30Mode *mode, const Xslt30Arg *args, Xslt30Out *o)
{
    Xslt30State before = r->d;
    size_t n = xp3_value_size(v);
    for (size_t i = 0; i < n; i++)
    {
        Xp3ContextItem focus = { v, i, i + 1, n };
        r->d.focus = focus;
        x30_apply_rule(r, mode, x30_find_rule(r, mode, 0, 0, INT_MAX, NULL), args, o);
        r->d = before;
    }
}

// Sorting ////////////////////////////////////////////////////////////////////////////////

const char *xml_xslt30_collation(Xslt30Run *r, const Xslt30Instr *i, const char *code)
{
    const char *uri = xml_xslt30_avt_word(r, i, "collation", "");
    if (!*uri) uri = i->st->xpath.default_collation;
    else
    {
        char *out = NULL;
        const char *base = i->st->xpath.base_uri;
        if (xml_uri_build_safe(uri, base && *base ? base : NULL, &out) || !out) out = NULL;
        else uri = xml_xslt30_strdup(&r->c, out);
        free(out);
    }
    if (!uri) return NULL;
    for (size_t k = 0; k < i->st->xpath.num_collation_aliases; k++)
    {
        if (!strcmp(i->st->xpath.collation_aliases[k].uri, uri)) return i->st->xpath.collation_aliases[k].collation;
    }
    if (!xml_xslt30_is_collation(&r->c, uri)) XSLT30_FAIL(r, code, "the collation \"%.200s\" is not supported", uri);
    return uri;
}

const char *xml_xslt30_language(Xslt30Run *r, const Xslt30Instr *i)
{
    const char *lang = xml_xslt30_avt_word(r, i, "lang", "");
    size_t part = 0;
    for (const char *p = lang; *p; p++)
    {
        bool letter = (*p | 32) >= 'a' && (*p | 32) <= 'z', digit = *p >= '0' && *p <= '9';
        if (*p == '-' && part && p[1]) part = 0;
        else if ((!letter && !(digit && memchr(lang, '-', (size_t)(p - lang)))) || ++part > 8) XSLT30_FAIL(r, "XTDE0030", "\"%.100s\" is not a language", lang);
    }
    return lang;
}

/** The collation of an xsl:sort, for its attributes collation, lang and case-order. */
static const char *x30_sort_collation(Xslt30Run *r, const Xslt30Instr *sort)
{
    if (xml_xslt30_attr(sort, "collation")) return xml_xslt30_collation(r, sort, "XTDE1035");
    const char *lang = xml_xslt30_language(r, sort), *order = xml_xslt30_avt_word(r, sort, "case-order", "");
    if (*order && strcmp(order, "upper-first") && strcmp(order, "lower-first")) XSLT30_FAIL(r, "XTDE0030", "the case-order \"%.100s\" is not upper-first or lower-first", order);
    if (!*lang && !*order) return xml_xslt30_collation(r, sort, "XTDE1035");
    char *s = (char*)xml_xslt30_temp(r, strlen(lang) + 150);
    sprintf(s, "http://www.w3.org/2013/collation/UCA?fallback=yes%s%s%s", *lang ? ";lang=" : "", lang,
            !*order ? "" : *order == 'u' ? ";caseFirst=upper" : ";caseFirst=lower");
    return s;
}

void xml_xslt30_sort_key(Xslt30Run *r, const Xslt30Instr *i, Xp3SortKey *key)
{
    r->c.at = i;
    const char *type = xml_xslt30_avt_word(r, i, "data-type", ""), *dir = xml_xslt30_avt_word(r, i, "order", "ascending");
    key->kind = !strcmp(type, "text") ? XP3_SORT_TEXT : !strcmp(type, "number") ? XP3_SORT_NUMBER : XP3_SORT_ANY;
    if (key->kind == XP3_SORT_ANY && *type && !strchr(type, ':')) XSLT30_FAIL(r, "XTDE0030", "the data-type \"%.100s\" is not text or number", type);
    key->descending = !strcmp(dir, "descending");
    if (!key->descending && strcmp(dir, "ascending")) XSLT30_FAIL(r, "XTDE0030", "the order \"%.100s\" is not ascending or descending", dir);
    if (xml_xslt30_attr(i, "stable")) xml_xslt30_avt_bool(r, i, "stable", true);
    key->collation = x30_sort_collation(r, i);
}

const Xp3Value *xml_xslt30_sort_value(Xslt30Run *r, const Xslt30Instr *i, const Xp3Value *v, size_t x)
{
    r->c.at = i;
    if (xml_xslt30_attr(i, "select") || i->first)
    {
        bool was_temporary = r->d.is_temporary;
        r->d.is_temporary = true;
        const Xp3Value *key = xml_xslt30_select_or_content(r, i);
        r->d.is_temporary = was_temporary;
        return key;
    }
    Xp3Value *one = xml_xslt30_new_value(r);
    xp3_value_add_item(r->ctx, one, v, x);
    return one;
}

const size_t *xml_xslt30_sort_order(Xslt30Run *r, const Xslt30Instr *i, const Xp3Value *v, const Xp3Value *const *groups,
                                    const Xp3Value *const *group_keys)
{
    size_t num = 0, n = xp3_value_size(v);
    for (const Xslt30Instr *s = i->first; s; s = s->next) num += s->op == XSLT30_SORT;
    if (!num) return NULL;
    Xp3SortKey *keys = (Xp3SortKey*)xml_xslt30_temp(r, num * sizeof(Xp3SortKey));
    const Xp3Value **values = (const Xp3Value**)xml_xslt30_temp(r, (n * num + 1) * sizeof(Xp3Value*));
    size_t *order = (size_t*)xml_xslt30_temp(r, (n + 1) * sizeof(size_t));
    size_t k = 0;
    for (const Xslt30Instr *s = i->first; s; s = s->next)
    {
        if (s->op != XSLT30_SORT) continue;
        xml_xslt30_sort_key(r, s, &keys[k]);
        k++;
    }
    Xslt30State before = r->d;
    r->d.rule = NULL;
    for (size_t x = 0; x < n; x++)
    {
        Xp3ContextItem focus = { v, x, x + 1, n };
        r->d.focus = focus;
        if (groups)
        {
            r->d.group = groups[x];
            r->d.group_key = group_keys[x];
        }
        k = 0;
        for (const Xslt30Instr *s = i->first; s; s = s->next)
        {
            if (s->op == XSLT30_SORT) values[x * num + k++] = xml_xslt30_sort_value(r, s, v, x);
        }
    }
    r->d = before;
    Xp3Error error;
    if (!xp3_sort_values(r->ctx, keys, num, values, n, order, NULL, &error))
    {
        if (!strcmp(error.code, "XPTY0004")) snprintf(error.code, sizeof(error.code), "XTDE1030");
        xml_xslt30_rethrow(r, &error);
    }
    r->c.at = i;
    return order;
}

/** The value in the order of the xsl:sort children of the instruction. */
static const Xp3Value *x30_sorted(Xslt30Run *r, const Xslt30Instr *i, const Xp3Value *v)
{
    const size_t *order = xml_xslt30_sort_order(r, i, v, NULL, NULL);
    if (!order) return v;
    Xp3Value *out = xml_xslt30_new_value(r);
    for (size_t x = 0; x < xp3_value_size(v); x++) xp3_value_add_item(r->ctx, out, v, order[x]);
    return out;
}

// Instructions that make nodes ///////////////////////////////////////////////////////////

/** The name that the attribute name of xsl:element or xsl:attribute gives, with its prefix. */
static Xslt30Name x30_made_name(Xslt30Run *r, const Xslt30Instr *i, bool is_element, const char **prefix)
{
    const char *s = xml_xslt30_avt_word(r, i, "name", ""), *ns = xml_xslt30_avt_word(r, i, "namespace", NULL);
    const char *what = is_element ? "element" : "attribute";
    const char *colon = strchr(s, ':'), *local = colon ? colon + 1 : s;
    size_t n = colon ? (size_t)(colon - s) : 0;
    if (!xml_xslt30_is_ncname(local, strlen(local)) || (colon && !xml_xslt30_is_ncname(s, n)))
    {
        XSLT30_FAIL(r, is_element ? "XTDE0820" : "XTDE0850", "\"%.200s\" is not a name for an %s", s, what);
    }
    Xslt30Name name = { NULL, local };
    char *p = (char*)xml_xslt30_temp(r, n + 1);
    memcpy(p, s, n);
    *prefix = p;
    if (!is_element && !colon && !strcmp(local, "xmlns") && (!ns || !*ns)) XSLT30_FAIL(r, "XTDE0855", "an attribute cannot have the name xmlns");
    if (ns)
    {
        bool reserved = !strcmp(ns, "http://www.w3.org/2000/xmlns/") || (!strcmp(p, "xml") != !strcmp(ns, XML_DOM_XML_NAMESPACE) && *ns && *p);
        char *uri = NULL;
        if (reserved || xml_uri_build_safe(ns, NULL, &uri))
        {
            free(uri);
            XSLT30_FAIL(r, is_element ? "XTDE0835" : "XTDE0865", "the namespace \"%.200s\" cannot be used", ns);
        }
        free(uri);
        name.uri = *ns ? ns : NULL;
        if (!name.uri) *prefix = "";
    }
    else if (colon)
    {
        name.uri = xml_xslt30_prefix(i->st, p);
        if (!name.uri) XSLT30_FAIL(r, is_element ? "XTDE0830" : "XTDE0860", "the prefix %s is not declared", p);
    }
    else if (is_element) name.uri = i->st->default_ns;
    return name;
}

/** The attribute sets that are being added, to find a circle. */
typedef struct X30SetChain
{
    const Xslt30Component *set;
    const struct X30SetChain *outer;
} X30SetChain;

/** Add the attributes of the attribute sets that the attribute names. */
static void x30_attribute_sets(Xslt30Run *r, const Xslt30Attr *sets, Xslt30Out *o, const X30SetChain *chain)
{
    for (size_t n = 0; sets && sets->targets && n < sets->num_names; n++)
    {
        // The sets with the same name in the package are merged, a higher precedence comes later and replaces.
        const Xslt30Component *t = sets->targets[n];
        if (!t) continue;
        if (t->visibility == XSLT30_VIS_ABSTRACT) XSLT30_FAIL(r, "XTDE3052", "the attribute set %s is abstract", t->name.local);
        for (const X30SetChain *h = chain; h; h = h->outer) if (h->set == t) XSLT30_FAIL(r, "XTDE0640", "the attribute set %s uses itself", t->name.local);
        X30SetChain inner = { t, chain };
        int last = -1;
        for (;;)
        {
            int next = -1;
            for (const Xslt30Component *k = r->s->first; k; k = k->next)
            {
                bool same = k->kind == XSLT30_C_ATTRIBUTE_SET && k->package == t->package && xml_xslt30_same_name(k->name, t->name);
                if (same && k->precedence > last && (next < 0 || k->precedence < next)) next = k->precedence;
            }
            if (next < 0) break;
            for (const Xslt30Component *k = r->s->first; k; k = k->next)
            {
                if (k->kind != XSLT30_C_ATTRIBUTE_SET || k->precedence != next || k->package != t->package || !xml_xslt30_same_name(k->name, t->name)) continue;
                Xslt30State before = r->d;
                xml_xslt30_new_frame(r, k);
                r->d.tunnel = NULL;
                r->d.merge = NULL;
                x30_attribute_sets(r, xml_xslt30_attr(k->decl, "use-attribute-sets"), o, &inner);
                xml_xslt30_sequence(r, k->decl->first, o);
                r->d = before;
            }
            last = next;
        }
    }
}

static void x30_run_literal_element(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    Xslt30Out in = xml_xslt30_add_element(r, o, i->prefix, i->name);
    in.no_inherit = x30_word(i->attrs, "inherit-namespaces", 1) == 0;
    for (size_t n = 0; n < i->num_namespaces; n++) xml_xslt30_declare(in.parent, i->namespaces[n].prefix, i->namespaces[n].uri);
    for (const Xslt30Attr *a = i->attrs; a; a = a->next)
    {
        if (!a->qname.local && !strcmp(a->name, "use-attribute-sets")) x30_attribute_sets(r, a, &in, NULL);
    }
    r->c.at = i;
    for (const Xslt30Attr *a = i->attrs; a; a = a->next)
    {
        if (!a->qname.local) continue;
        const char *colon = strchr(a->name, ':');
        char *prefix = (char*)xml_xslt30_temp(r, strlen(a->name) + 1);
        if (colon) memcpy(prefix, a->name, (size_t)(colon - a->name));
        xml_xslt30_add_attribute(r, &in, prefix, a->qname, a->parts ? x30_parts(r, a->parts, a->num_parts) : a->text);
    }
    xml_xslt30_sequence(r, i->first, &in);
}

/** The string of the attribute select or the content, for a text, an attribute, a comment... */
static const char *x30_string_content(Xslt30Run *r, const Xslt30Instr *i)
{
    const Xslt30Attr *select = xml_xslt30_attr(i, "select");
    bool spaced = select || (i->op != XSLT30_ATTRIBUTE && i->op != XSLT30_VALUE_OF);
    const char *separator = xml_xslt30_avt(r, i, "separator", spaced ? " " : "");
    const Xp3Value *v = xml_xslt30_select_or_content(r, i);
    r->c.at = i;
    return xml_xslt30_join(r, v, separator);
}

static void x30_copy(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xslt30Attr *select = xml_xslt30_attr(i, "select");
    Xslt30State before = r->d;
    if (select)
    {
        const Xp3Value *v = xml_xslt30_eval(r, select->expr);
        if (xp3_value_size(v) > 1) XSLT30_FAIL(r, "XTTE3180", "xsl:copy has %zu items to copy", xp3_value_size(v));
        if (!xp3_value_size(v)) return;
        Xp3ContextItem focus = { v, 0, 1, 1 };
        r->d.focus = focus;
        r->d.rule = NULL;
    }
    if (!r->d.focus.value) XSLT30_FAIL(r, "XTTE0945", "xsl:copy has no context item to copy");
    XMQNode *n = xp3_value_node(r->d.focus.value, r->d.focus.index);
    if (!n) xml_xslt30_add_item(r, o, r->d.focus.value, r->d.focus.index);
    else if (xml_node_kind(n) == XML_DOM_ELEMENT)
    {
        Xslt30Name name = { xml_node_ns_uri(n), xml_node_name(n) };
        Xslt30Out in = xml_xslt30_add_element(r, o, xml_node_ns_prefix(n), name);
        in.no_inherit = x30_word(i->attrs, "inherit-namespaces", 1) == 0;
        xml_xslt30_copy_base(r, in.parent, n);
        if (x30_word(i->attrs, "copy-namespaces", 1)) xml_xslt30_copy_namespaces(in.parent, n);
        x30_attribute_sets(r, xml_xslt30_attr(i, "use-attribute-sets"), &in, NULL);
        xml_xslt30_sequence(r, i->first, &in);
    }
    else if (xml_node_kind(n) == XML_DOM_DOCUMENT)
    {
        // In content the children of the document replace it.
        Xslt30Out all = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
        Xslt30Out in = xml_xslt30_add_document(r, &all);
        xml_xslt30_copy_base(r, in.parent, n);
        xml_xslt30_sequence(r, i->first, &in);
        xml_xslt30_add_value(r, o, all.seq);
    }
    else xml_xslt30_add_copy(r, o, n, true);
    r->d = before;
}

/** The document with the content of an xsl:message. An error in it does not stop the transform. */
static const Xp3Value *x30_message_content(Xslt30Run *r, const Xslt30Instr *i)
{
    Xslt30Out all = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
    Xslt30Out doc = xml_xslt30_add_document(r, &all);
    Xslt30Saved saved;
    xml_xslt30_save(r, &saved);
    if (setjmp(r->c.jump) == 0)
    {
        const Xslt30Attr *select = xml_xslt30_attr(i, "select");
        if (select) xml_xslt30_add_value(r, &doc, xml_xslt30_eval(r, select->expr));
        xml_xslt30_sequence(r, i->first, &doc);
        xml_xslt30_restore(r, &saved);
        return all.seq;
    }
    xml_xslt30_restore(r, &saved);
    if (r->c.error->not_implemented || !strcmp(r->c.error->code, "XTMM9000")) longjmp(r->c.jump, 1);
    xml_xslt30_add_text(r, &doc, "the content of the message has an error: ");
    xml_xslt30_add_text(r, &doc, r->c.error->message);
    memset(r->c.error, 0, sizeof(*r->c.error));
    return all.seq;
}

static void x30_message(Xslt30Run *r, const Xslt30Instr *i, bool is_assert)
{
    const Xp3Value *content = x30_message_content(r, i);
    r->c.at = i;
    bool terminate = is_assert || xml_xslt30_avt_bool(r, i, "terminate", false);
    Xslt30Name code = { X30_ERR_NS, is_assert ? "XTMM9001" : "XTMM9000" };
    const char *name = xml_xslt30_avt_word(r, i, "error-code", NULL), *prefix = "err";
    Xslt30Name given;
    Xp3Error ignored;
    r->c.static_st = i->st;
    // A name that is not valid is ignored.
    if (name && xml_xslt30_runtime_name(&r->c, name, NULL, "", &given, &ignored))
    {
        code = given;
        const char *colon = strncmp(name, "Q{", 2) ? strchr(name, ':') : NULL;
        prefix = colon ? xml_xslt30_strndup(&r->c, name, (size_t)(colon - name)) : NULL;
    }
    const char *text = xml_xslt30_join(r, content, "");
    if (r->start->on_message)
    {
        Xp3Error error;
        static const char options[] = "map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() }";
        char *xml = xp3_value_serialize(r->ctx, content, options, &error);
        if (!xml) xml_xslt30_rethrow(r, &error);
        const char *copy = xml_xslt30_strdup(&r->c, xml);
        free(xml);
        r->start->on_message(r->start->user_data, copy, terminate);
    }
    if (!terminate) return;
    Xp3ErrorInfo *info = (Xp3ErrorInfo*)xml_xslt30_alloc(&r->c, sizeof(Xp3ErrorInfo));
    info->uri = code.uri;
    info->prefix = prefix;
    info->local = code.local;
    info->value = x30_keep(r, content);
    info->description = *text ? xml_xslt30_strdup(&r->c, text) : is_assert ? "the assertion is false" : "xsl:message stopped the transform";
    Xp3Error error;
    memset(&error, 0, sizeof(error));
    snprintf(error.code, sizeof(error.code), "%.15s", code.local);
    snprintf(error.message, sizeof(error.message), "%.250s", info->description);
    error.info = info;
    xml_xslt30_raise_error(&r->c, NULL, &error);
}

// Instructions ///////////////////////////////////////////////////////////////////////////

static void x30_for_each(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xp3Value *v = x30_sorted(r, i, xml_xslt30_eval(r, xml_xslt30_attr(i, "select")->expr));
    Xslt30State before = r->d;
    size_t n = xp3_value_size(v);
    r->d.rule = NULL;
    for (size_t k = 0; k < n; k++)
    {
        Xp3ContextItem focus = { v, k, k + 1, n };
        r->d.focus = focus;
        if (o->parent) xml_xslt30_enter(r);
        xml_xslt30_sequence(r, i->first, o);
        if (o->parent) xml_xslt30_leave(r, NULL);
    }
    r->d = before;
}

/** Whether the instruction is in a part of the stylesheet that is declared to be streamable. */
static bool x30_is_streamed(const Xslt30Run *r, const Xslt30Instr *i)
{
    const Xslt30Instr *root = i;
    for (const Xslt30Instr *p = i; p; p = p->parent)
    {
        root = p;
        if (p->op == XSLT30_SOURCE_DOCUMENT && x30_word(p->attrs, "streamable", 0) == 1) return true;
    }
    const Xslt30Merged *mode = r->d.mode ? r->d.mode->decl : NULL;
    return r->d.rule && r->d.rule->component->decl == root && mode && x30_word(mode->attrs, "streamable", 0) == 1;
}

/** The instruction is about to run a template: there is no current merge group in it, and in
    streamed parts of the stylesheet no current group. */
static void x30_before_template(Xslt30Run *r, const Xslt30Instr *i)
{
    r->d.merge = NULL;
    if (!(r->d.group || r->d.group_key) || !x30_is_streamed(r, i)) return;
    r->d.group = NULL;
    r->d.group_key = NULL;
}

static void x30_apply_templates(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xslt30Attr *select = xml_xslt30_attr(i, "select"), *a = xml_xslt30_attr(i, "mode");
    const Xp3Value *v;
    if (select) v = xml_xslt30_eval(r, select->expr);
    else
    {
        XMQNode *n = r->d.focus.value ? xp3_value_node(r->d.focus.value, r->d.focus.index) : NULL;
        if (!n) XSLT30_FAIL(r, r->d.focus.value ? "XTTE0510" : "XTTE0510", "xsl:apply-templates without select needs a context node");
        v = x30_nodes(r, n, false);
    }
    (void)a;
    const Xslt30Mode *mode = i->mode ? i->mode : r->d.mode;
    v = x30_sorted(r, i, v);
    Xslt30State before = r->d;
    const Xslt30Arg *args = xml_xslt30_args(r, i, &r->d.tunnel);
    x30_before_template(r, i);
    x30_apply(r, v, mode, args, o);
    r->d = before;
}

/** xsl:next-match and xsl:apply-imports. */
static void x30_next_match(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    const Xslt30Rule *rule = r->d.rule;
    if (!rule || !r->d.focus.value) XSLT30_FAIL(r, "XTDE0560", "there is no current template rule");
    Xslt30State before = r->d;
    const Xslt30Mode *mode = r->d.mode;
    const Xslt30Arg *args = xml_xslt30_args(r, i, &r->d.tunnel);
    x30_before_template(r, i);
    const Xslt30Rule *next;
    int high = rule->component->precedence;
    // The rules after it have a lower precedence or are in a used package.
    if (i->op == XSLT30_NEXT_MATCH) next = x30_find_rule(r, mode, (size_t)(rule - mode->rules) + 1, 0, INT_MAX, NULL);
    else next = x30_find_rule(r, mode, 0, rule->component->first_precedence, high - 1, rule->component->package);
    x30_apply_rule(r, mode, next, args, o);
    r->d = before;
}

static void x30_instruction(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    if (i->st->version < 2.0) XSLT30_FAIL(r, "XTDE0160", "XSLT %.1f in a stylesheet of a later version is not supported", i->st->version);
    const Xslt30Attr *select = xml_xslt30_attr(i, "select");
    r->c.at = i;
    switch (i->op)
    {
    case XSLT30_LITERAL_TEXT: case XSLT30_TEXT: case XSLT30_VALUE_OF:
    {
        const char *s = i->op == XSLT30_VALUE_OF ? x30_string_content(r, i) : i->parts ? x30_parts(r, i->parts, i->num_parts) : i->text;
        if (x30_word(i->attrs, "disable-output-escaping", 0) == 1) xml_xslt30_add_raw_text(r, o, s);
        else xml_xslt30_add_text(r, o, s);
        return;
    }
    case XSLT30_LITERAL_ELEMENT:
        x30_run_literal_element(r, i, o);
        return;
    case XSLT30_UNKNOWN:
        if (!i->first) XSLT30_FAIL(r, "XTDE1450", "the extension instruction %s is not available", i->name.local);
        for (const Xslt30Instr *f = i->first; f; f = f->next) xml_xslt30_sequence(r, f->first, o);
        return;
    case XSLT30_SEQUENCE: case XSLT30_ON_EMPTY: case XSLT30_ON_NON_EMPTY:
        if (select) xml_xslt30_add_value(r, o, xml_xslt30_eval(r, select->expr));
        else xml_xslt30_sequence(r, i->first, o);
        return;
    case XSLT30_VARIABLE:
        r->d.slots[i->slot] = x30_variable_value(r, i, "XTTE0570");
        return;
    case XSLT30_IF:
        if (x30_test(r, xml_xslt30_attr(i, "test")->expr)) xml_xslt30_sequence(r, i->first, o);
        return;
    case XSLT30_CHOOSE:
        for (const Xslt30Instr *w = i->first; w; w = w->next)
        {
            r->c.at = w;
            if (w->op == XSLT30_WHEN && !x30_test(r, xml_xslt30_attr(w, "test")->expr)) continue;
            xml_xslt30_sequence(r, w->first, o);
            return;
        }
        return;
    case XSLT30_FOR_EACH:
        x30_for_each(r, i, o);
        return;
    case XSLT30_FOR_EACH_GROUP:
        xml_xslt30_for_each_group(r, i, o);
        return;
    case XSLT30_ANALYZE_STRING:
        xml_xslt30_analyze_string(r, i, o);
        return;
    case XSLT30_NUMBER:
        xml_xslt30_number(r, i, o);
        return;
    case XSLT30_ITERATE:
        xml_xslt30_iterate(r, i, o);
        return;
    case XSLT30_BREAK:
        xml_xslt30_break(r, i, o);
        return;
    case XSLT30_NEXT_ITERATION:
        xml_xslt30_next_iteration(r, i);
        return;
    case XSLT30_TRY:
        xml_xslt30_try(r, i, o);
        return;
    case XSLT30_WHERE_POPULATED:
        xml_xslt30_where_populated(r, i, o);
        return;
    case XSLT30_MAP:
        xml_xslt30_map(r, i, o);
        return;
    case XSLT30_MAP_ENTRY:
        xml_xslt30_map_entry(r, i, o);
        return;
    case XSLT30_SOURCE_DOCUMENT:
        xml_xslt30_source_document(r, i, o);
        return;
    case XSLT30_RESULT_DOCUMENT:
        xml_xslt30_result_document(r, i);
        return;
    case XSLT30_MERGE:
        xml_xslt30_merge(r, i, o);
        return;
    case XSLT30_EVALUATE:
        xml_xslt30_evaluate(r, i, o);
        return;
    case XSLT30_FORK:
        // The branches run one after the other.
        xml_xslt30_sequence(r, i->first, o);
        return;
    case XSLT30_PERFORM_SORT:
        xml_xslt30_add_value(r, o, x30_sorted(r, i, xml_xslt30_select_or_content(r, i)));
        return;
    case XSLT30_APPLY_TEMPLATES:
        x30_apply_templates(r, i, o);
        return;
    case XSLT30_CALL_TEMPLATE:
    {
        Xslt30State before = r->d;
        const Xslt30Arg *args = xml_xslt30_args(r, i, &r->d.tunnel);
        x30_before_template(r, i);
        if (i->is_tail)
        {
            // The template that runs this instruction makes the call, with this dynamic context.
            r->tail_target = i->target;
            r->tail_args = args;
            r->tail_at = i;
            r->tail_state = r->d;
            r->d = before;
            return;
        }
        x30_run_template(r, i->target, args, o);
        r->d = before;
        return;
    }
    case XSLT30_NEXT_MATCH: case XSLT30_APPLY_IMPORTS:
        x30_next_match(r, i, o);
        return;
    case XSLT30_ELEMENT:
    {
        const char *prefix;
        Xslt30Name name = x30_made_name(r, i, true, &prefix);
        Xslt30Out in = xml_xslt30_add_element(r, o, prefix, name);
        in.no_inherit = x30_word(i->attrs, "inherit-namespaces", 1) == 0;
        x30_attribute_sets(r, xml_xslt30_attr(i, "use-attribute-sets"), &in, NULL);
        xml_xslt30_sequence(r, i->first, &in);
        return;
    }
    case XSLT30_ATTRIBUTE:
    {
        const char *prefix;
        Xslt30Name name = x30_made_name(r, i, false, &prefix);
        xml_xslt30_add_attribute(r, o, prefix, name, x30_string_content(r, i));
        return;
    }
    case XSLT30_NAMESPACE:
    {
        const char *prefix = xml_xslt30_avt_word(r, i, "name", ""), *uri = x30_string_content(r, i);
        if (*prefix && !xml_xslt30_is_ncname(prefix, strlen(prefix))) XSLT30_FAIL(r, "XTDE0920", "\"%.200s\" is not a prefix", prefix);
        if (!strcmp(prefix, "xmlns")) XSLT30_FAIL(r, "XTDE0920", "the prefix xmlns cannot be declared");
        if (!strcmp(prefix, "xml") != !strcmp(uri, XML_DOM_XML_NAMESPACE)) XSLT30_FAIL(r, "XTDE0925", "only the prefix xml can have its namespace");
        if (!*uri) XSLT30_FAIL(r, "XTDE0930", "the namespace of the prefix \"%s\" is empty", prefix);
        if (!strcmp(uri, "http://www.w3.org/2000/xmlns/") ) XSLT30_FAIL(r, "XTDE0905", "the namespace %s cannot be declared", uri);
        xml_xslt30_add_namespace(r, o, prefix, uri);
        return;
    }
    case XSLT30_COMMENT:
        xml_xslt30_add_comment(r, o, x30_string_content(r, i));
        return;
    case XSLT30_PROCESSING_INSTRUCTION:
    {
        const char *name = xml_xslt30_avt_word(r, i, "name", "");
        bool is_xml = (name[0] | 32) == 'x' && (name[1] | 32) == 'm' && (name[2] | 32) == 'l' && !name[3];
        if (!xml_xslt30_is_ncname(name, strlen(name)) || is_xml) XSLT30_FAIL(r, "XTDE0890", "\"%.200s\" is not a name for a processing instruction", name);
        xml_xslt30_add_pi(r, o, name, x30_string_content(r, i));
        return;
    }
    case XSLT30_DOCUMENT:
    {
        Xslt30Out all = xml_xslt30_out(NULL, xml_xslt30_new_value(r));
        Xslt30Out in = xml_xslt30_add_document(r, &all);
        xml_xslt30_sequence(r, i->first, &in);
        xml_xslt30_add_value(r, o, all.seq);
        return;
    }
    case XSLT30_COPY:
        x30_copy(r, i, o);
        return;
    case XSLT30_COPY_OF:
    {
        const Xp3Value *v = xml_xslt30_eval(r, select->expr);
        bool copy_namespaces = x30_word(i->attrs, "copy-namespaces", 1) == 1, before = r->d.copy_accumulators;
        r->d.copy_accumulators = r->has_accumulators && x30_word(i->attrs, "copy-accumulators", 0) == 1;
        for (size_t k = 0; k < xp3_value_size(v); k++)
        {
            const XMQNode *n = xp3_value_node(v, k);
            if (n) xml_xslt30_add_copy(r, o, n, copy_namespaces);
            else xml_xslt30_add_item(r, o, v, k);
        }
        r->d.copy_accumulators = before;
        return;
    }
    case XSLT30_MESSAGE:
        x30_message(r, i, false);
        return;
    case XSLT30_ASSERT:
        if (r->start->assertions && !x30_test(r, xml_xslt30_attr(i, "test")->expr)) x30_message(r, i, true);
        return;
    case XSLT30_PARAM: case XSLT30_SORT: case XSLT30_WITH_PARAM: case XSLT30_CONTEXT_ITEM: case XSLT30_FALLBACK:
    case XSLT30_CATCH: case XSLT30_ON_COMPLETION:
        // These belong to the instruction around them.
        return;
    default:
        XSLT30_FAIL(r, "", "xsl:%s", xml_xslt30_element(i->op)->name);
    }
}

void xml_xslt30_instruction(Xslt30Run *r, const Xslt30Instr *i, Xslt30Out *o)
{
    x30_instruction(r, i, o);
}

void xml_xslt30_sequence(Xslt30Run *r, const Xslt30Instr *first, Xslt30Out *o)
{
    if (first && first->parent && first->parent->is_conditional) xml_xslt30_conditional(r, first, o);
    else for (const Xslt30Instr *i = first; i; i = i->next) x30_instruction(r, i, o);
}

// Functions //////////////////////////////////////////////////////////////////////////////

/** Call an xsl:function. */
XP3_OUTLINE static const Xp3Value *x30_call_function(Xslt30Run *r, const Xslt30Component *k, const Xp3Value *const *args, size_t num_args)
{
    if (k->visibility == XSLT30_VIS_ABSTRACT) XSLT30_FAIL(r, "XTDE3052", "the function %s is abstract", k->name.local);
    memset(&r->d.focus, 0, sizeof(r->d.focus));
    r->d.mode = x30_default_mode(r, k->package);
    r->d.rule = NULL;
    r->d.tunnel = NULL;
    r->d.no_output_uri = true;
    xml_xslt30_no_group(r);
    xml_xslt30_enter(r);
    xml_xslt30_new_frame(r, k);
    size_t n = 0;
    for (const Xslt30Instr *p = k->decl->first; p && n < num_args; p = p->next) if (p->op == XSLT30_PARAM) r->d.slots[p->slot] = args[n++];
    const Xp3Value *v = xml_xslt30_content(r, k->decl);
    r->c.at = k->decl;
    return xml_xslt30_leave(r, xml_xslt30_convert(r, v, xml_xslt30_attr(k->decl, "as"), "result of the function", "XTTE0780"));
}

/** A call of a function with new-each-time="no" or cache="yes", and its result. */
typedef struct Xslt30Call
{
    const Xslt30Component *function;
    const Xp3Value **args;
    const Xp3Value *result;
    uint64_t hash;
    struct Xslt30Call *next;
} Xslt30Call;

XP3_OUTLINE static const Xp3Value *x30_call_remembered(Xslt30Run *r, const Xslt30Component *k, const Xp3Value *const *args, size_t num_args)
{
    uint64_t hash = k->position;
    for (size_t i = 0; i < num_args; i++) hash = hash * 31 + xp3_value_hash(args[i]);
    for (const Xslt30Call *a = r->num_buckets ? r->calls[hash % r->num_buckets] : NULL; a; a = a->next)
    {
        bool same = a->hash == hash && a->function == k;
        for (size_t i = 0; i < num_args && same; i++) same = xp3_value_identical(r->ctx, a->args[i], args[i]);
        if (same) return a->result;
    }
    const Xp3Value *v = x30_call_function(r, k, args, num_args);
    if (r->num_calls >= r->num_buckets)
    {
        size_t n = r->num_buckets ? 2 * r->num_buckets : 64;
        Xslt30Call **buckets = (Xslt30Call**)calloc(n, sizeof(Xslt30Call*));
        if (!buckets) XSLT30_FAIL(r, "XTDE0000", "out of memory");
        for (size_t i = 0; i < r->num_buckets; i++)
        {
            for (Xslt30Call *a = r->calls[i], *next; a; a = next)
            {
                next = a->next;
                a->next = buckets[a->hash % n];
                buckets[a->hash % n] = a;
            }
        }
        free(r->calls);
        r->calls = buckets;
        r->num_buckets = n;
    }
    Xslt30Call *a = (Xslt30Call*)xml_xslt30_alloc(&r->c, sizeof(Xslt30Call));
    a->function = k;
    a->args = (const Xp3Value**)xml_xslt30_alloc(&r->c, (num_args + 1) * sizeof(Xp3Value*));
    for (size_t i = 0; i < num_args; i++) a->args[i] = x30_keep(r, args[i]);
    a->result = x30_keep(r, v);
    a->hash = hash;
    a->next = r->calls[hash % r->num_buckets];
    r->calls[hash % r->num_buckets] = a;
    r->num_calls++;
    return a->result;
}

/** Evaluate an expression of the caller with the node as context item, or NULL for none. */
static const Xp3Value *x30_given(Xslt30Run *r, const char *expr, const Xp3Value *context)
{
    Xslt30Static st;
    memset(&st, 0, sizeof(st));
    st.xpath = r->start->xpath;
    Xp3ContextItem before = r->d.focus, focus = { context, 0, 1, 1 };
    r->d.focus = focus;
    const Xp3Value *v = xml_xslt30_eval(r, xml_xslt30_expr(&r->c, NULL, &st, expr, false));
    r->d.focus = before;
    return v;
}

/** The node of fn:document for one uri, which can end with the id of an element. */
static void x30_document(Xslt30Run *r, const char *uri, const char *base, Xp3Value *out)
{
    // Spaces are allowed, as in other processors.
    char *href = (char*)malloc(3 * strlen(uri) + 1);
    if (href)
    {
        char *to = href;
        for (const char *p = uri; *p; p++)
        {
            if (*p == ' ') to = strcpy(to, "%20") + 3;
            else *to++ = *p;
        }
        *to = 0;
    }
    char *hash = href ? strchr(href, '#') : NULL;
    if (hash) *hash = 0;
    const char *file = href ? xml_xslt30_strdup(&r->c, href) : "";
    const char *id = hash ? xml_xslt30_strdup(&r->c, hash + 1) : NULL;
    free(href);
    if (!base || !*base)
    {
        if (!*file) XSLT30_FAIL(r, "XTDE1162", "the uri \"%.200s\" is relative and there is no base uri", uri);
    }
    Xp3Error error;
    XMQNode *doc = xp3_ctx_document(r->ctx, *file ? file : base, base, &error);
    if (!doc) xml_xslt30_rethrow(r, &error);
    if (!id)
    {
        xp3_value_add_node(r->ctx, out, doc);
        return;
    }
    if (!xml_xslt30_is_ncname(id, strlen(id))) XSLT30_FAIL(r, "XTDE1160", "the fragment of the uri \"%.200s\" is not an id", uri);
    char *find = (char*)xml_xslt30_alloc(&r->c, strlen(id) + 10);
    sprintf(find, "id('%s')", id);
    Xp3Value *context = xml_xslt30_new_value(r);
    xp3_value_add_node(r->ctx, context, doc);
    const Xp3Value *found = x30_given(r, find, context);
    for (size_t i = 0; i < xp3_value_size(found); i++) xp3_value_add_item(r->ctx, out, found, i);
}

/** A function of XSLT itself. */
XP3_OUTLINE static const Xp3Value *x30_call_system(Xslt30Run *r, size_t id, const Xp3Value *const *args, size_t num_args)
{
    const char *name = xml_xslt30_function_name(id);
    static Xslt30Static none;
    bool found = false;
    Xp3Error error;
    memset(&error, 0, sizeof(error));
    r->c.static_st = r->c.at ? r->c.at->st : &none;
    const Xp3Value *v = xml_xslt30_static_call(&r->c, id, args, num_args, &found, &error);
    if (found)
    {
        if (!v) xml_xslt30_rethrow(r, &error);
        return v;
    }
    Xp3Value *out = xml_xslt30_new_value(r);
    if (!strcmp(name, "current"))
    {
        if (!r->current.value) XSLT30_FAIL(r, "XTDE1360", "current() is called without a context item");
        xp3_value_add_item(r->ctx, out, r->current.value, r->current.index);
        return out;
    }
    if (!strcmp(name, "current-group"))
    {
        if (!r->d.group) XSLT30_FAIL(r, "XTDE1061", "current-group() is called outside of xsl:for-each-group");
        return r->d.group;
    }
    if (!strcmp(name, "current-grouping-key"))
    {
        if (!r->d.group_key) XSLT30_FAIL(r, "XTDE1071", "there is no current-grouping-key()");
        return r->d.group_key;
    }
    if (!strcmp(name, "regex-group"))
    {
        Xp3Dec d;
        int64_t n;
        bool ok = r->d.captured && xp3_value_rounded(r->ctx, args[0], 0, &d) && xp3_dec_to_int64(d, &n) && n >= 0;
        if (ok && (uint64_t)n < xp3_value_size(r->d.captured)) xp3_value_add_item(r->ctx, out, r->d.captured, (size_t)n);
        else xp3_value_add_string(r->ctx, out, "");
        return out;
    }
    if (!strcmp(name, "key"))
    {
        const Xp3Value *top = num_args > 2 ? args[2] : r->current.value;
        const XMQNode *node = top ? xp3_value_node(top, num_args > 2 ? 0 : r->current.index) : NULL;
        return xml_xslt30_key(r, args[0], args[1], node, num_args > 2);
    }
    if (!strcmp(name, "copy-of") || !strcmp(name, "snapshot"))
    {
        bool snapshot = name[0] == 's';
        const Xp3Value *from = num_args ? args[0] : r->current.value;
        if (!from) XSLT30_FAIL(r, "XPDY0002", "%s() is called without a context item", name);
        Xslt30Out o = xml_xslt30_out(NULL, out);
        bool before = r->d.copy_accumulators;
        r->d.copy_accumulators = r->has_accumulators;
        for (size_t i = num_args ? 0 : r->current.index; i < (num_args ? xp3_value_size(from) : r->current.index + 1); i++)
        {
            const XMQNode *n = xp3_value_node(from, i);
            if (n && snapshot) xp3_value_add_node(r->ctx, out, xml_xslt30_snapshot(r, n));
            else if (n) xml_xslt30_add_copy(r, &o, n, true);
            else xml_xslt30_add_item(r, &o, from, i);
        }
        r->d.copy_accumulators = before;
        return out;
    }
    if (!strncmp(name, "accumulator-", 12)) return xml_xslt30_accumulator(r, args[0], name[12] == 'a', &r->current);
    if (!strcmp(name, "current-merge-group")) return xml_xslt30_merge_group(r, num_args ? args[0] : NULL);
    if (!strcmp(name, "current-merge-key")) return xml_xslt30_merge_key(r);
    if (!strcmp(name, "stream-available"))
    {
        if (xp3_value_size(args[0]))
        {
            char *uri = xp3_value_string(r->ctx, args[0], 0, &error);
            if (!uri) xml_xslt30_rethrow(r, &error);
            found = xp3_ctx_document(r->ctx, uri, r->c.static_st->xpath.base_uri, &error) != NULL;
            free(uri);
            if (!found && !strcmp(error.code, "FODC0005")) xml_xslt30_rethrow(r, &error);
        }
        xp3_value_add_boolean(r->ctx, out, found);
        return out;
    }
    if (!strcmp(name, "current-output-uri"))
    {
        const char *uri = r->d.output_uri ? r->d.output_uri : r->start->base_output_uri;
        if (uri && !r->d.no_output_uri) xp3_value_add_uri(r->ctx, out, uri);
        return out;
    }
    if (!strcmp(name, "document"))
    {
        const char *given = NULL;
        if (num_args > 1)
        {
            const XMQNode *n = xp3_value_node(args[1], 0);
            while (n && xml_node_parent(n)) n = xml_node_parent(n);
            given = n ? xml_dom_url(xml_node_dom(n)) : NULL;
        }
        for (size_t i = 0; i < xp3_value_size(args[0]); i++)
        {
            const XMQNode *n = xp3_value_node(args[0], i);
            const char *base = num_args > 1 ? given : n ? xml_dom_url(xml_node_dom(n)) : r->c.static_st->xpath.base_uri;
            Xp3Value *one = xml_xslt30_new_value(r);
            xp3_value_add_item(r->ctx, one, args[0], i);
            const Xp3Value *uris = xp3_value_atomize(r->ctx, one, &error);
            if (!uris) xml_xslt30_rethrow(r, &error);
            for (size_t k = 0; k < xp3_value_size(uris); k++)
            {
                char *s = xp3_value_string(r->ctx, uris, k, &error);
                if (!s) xml_xslt30_rethrow(r, &error);
                const char *uri = xml_xslt30_strdup(&r->c, s);
                free(s);
                x30_document(r, uri, base, out);
            }
        }
        const Xp3Value *sorted = xp3_value_in_order(r->ctx, out, &error);
        if (!sorted) xml_xslt30_rethrow(r, &error);
        return sorted;
    }
    XSLT30_FAIL(r, "", "the function %s", name);
    return NULL;
}

/* The callbacks of the evaluator. An error must not pass through the evaluator with longjmp, so
   it is caught here, the state is restored, and it is raised again after the evaluation. */

XP3_OUTLINE static void x30_caught(Xslt30Run *r, Xp3Error *error)
{
    memset(error, 0, sizeof(*error));
    r->inner = *r->c.error;
    memcpy(error->code, r->inner.code, sizeof(error->code));
    snprintf(error->message, sizeof(error->message), "%.*s", (int)sizeof(error->message) - 1, r->inner.message);
    error->not_implemented = r->inner.not_implemented;
    error->info = r->inner.info;
}

static const Xp3Value *x30_on_variable(void *data, size_t id, Xp3Error *error)
{
    Xslt30Run *r = (Xslt30Run*)data;
    size_t index = XSLT30_ID_INDEX(id);
    if (!XSLT30_IS_GLOBAL(id)) return r->d.slots[index];
    if (r->globals[index]) return r->globals[index];
    Xslt30Saved saved;
    xml_xslt30_save(r, &saved);
    const Xp3Value *v = NULL;
    if (setjmp(r->c.jump) == 0) v = x30_global(r, index);
    else
    {
        r->c.error->is_global = true;
        x30_caught(r, error);
    }
    xml_xslt30_restore(r, &saved);
    if (!v) r->evaluating[index] = false;
    return v;
}

static const Xp3Value *x30_on_call(void *data, size_t id, const Xp3Value *const *args, size_t num_args,
                                   const Xp3ContextItem *context, Xp3Error *error)
{
    Xslt30Run *r = (Xslt30Run*)data;
    Xslt30Saved saved;
    xml_xslt30_save(r, &saved);
    struct Xslt30KeyIndex *indexes = r->indexes;
    const Xp3Value *volatile v = NULL;
    if (setjmp(r->c.jump) == 0)
    {
        if (id >= XSLT30_FIRST_FUNCTION)
        {
            const Xslt30Component *k = r->s->first;
            while (k->position != id - XSLT30_FIRST_FUNCTION) k = k->next;
            bool remember = x30_word(k->decl->attrs, "cache", 0) == 1 || x30_word(k->decl->attrs, "new-each-time", 1) == 0;
            v = remember ? x30_call_remembered(r, k, args, num_args) : x30_call_function(r, k, args, num_args);
        }
        else
        {
            if (id == XSLT30_UNAVAILABLE_FUNCTION) XSLT30_FAIL(r, "XTDE3160", "the functions of XSLT cannot be called in xsl:evaluate");
            // copy-of() and snapshot() take the context item of the call itself.
            bool dynamic = xp3_ctx_dynamic_call(r->ctx);
            if (dynamic || xp3_ctx_in_inline_function(r->ctx))
            {
                r->d.no_output_uri = true;
                xml_xslt30_no_group(r);
            }
            // current() has no context item in the call of a function item.
            if (strcmp(xml_xslt30_function_name(id), "current")) r->current = *context;
            else if (dynamic) memset(&r->current, 0, sizeof(r->current));
            v = x30_call_system(r, id, args, num_args);
        }
    }
    else
    {
        // An index that was being built is not complete.
        r->indexes = indexes;
        x30_caught(r, error);
    }
    xml_xslt30_restore(r, &saved);
    return v;
}

// Whitespace in the source ///////////////////////////////////////////////////////////////

/** Whether the package has xsl:strip-space. */
static bool x30_strips_space(const Xslt30Stylesheet *s, const Xslt30Package *p)
{
    for (const Xslt30Component *k = s->first; k; k = k->next) if (k->decl->op == XSLT30_STRIP_SPACE && k->package == p) return true;
    return false;
}

/** Whether xsl:strip-space of the package says that the space in the element is dropped. */
static bool x30_is_stripped(const Xslt30Stylesheet *s, const Xslt30Package *p, const XMQNode *e)
{
    const char *uri = xml_node_ns_uri(e) ? xml_node_ns_uri(e) : "", *local = xml_node_name(e);
    int precedence = -1, specific = -1;
    bool strip = false;
    for (const Xslt30Component *k = s->first; k; k = k->next)
    {
        if ((k->decl->op != XSLT30_STRIP_SPACE && k->decl->op != XSLT30_PRESERVE_SPACE) || k->package != p) continue;
        const Xslt30Attr *a = xml_xslt30_attr(k->decl, "elements");
        for (size_t i = 0; i < a->num_names; i++)
        {
            const char *u = a->names[i].uri ? a->names[i].uri : "", *l = a->names[i].local;
            bool any_uri = !strcmp(u, "*"), any_local = !strcmp(l, "*");
            if ((!any_uri && strcmp(u, uri)) || (!any_local && strcmp(l, local))) continue;
            int how = any_uri && any_local ? 0 : any_uri || any_local ? 1 : 2;
            if (k->precedence < precedence || (k->precedence == precedence && how < specific)) continue;
            precedence = k->precedence;
            specific = how;
            strip = k->decl->op == XSLT30_STRIP_SPACE;
        }
    }
    return strip;
}

/** Drop the text nodes with only whitespace in the elements of xsl:strip-space of the package. */
static void x30_strip_source(const Xslt30Stylesheet *s, const Xslt30Package *p, XMQNode *node, bool preserve)
{
    bool strip = false;
    if (xml_node_kind(node) == XML_DOM_ELEMENT)
    {
        XMQAttr *a = xml_node_get_attr(node, "space", XML_DOM_XML_NAMESPACE);
        const char *space = a ? xml_attr_simple_value(a) : NULL;
        if (space && !strcmp(space, "preserve")) preserve = true;
        if (space && !strcmp(space, "default")) preserve = false;
        strip = !preserve && x30_is_stripped(s, p, node);
    }
    for (XMQNode *n = xml_node_first_child(node), *next; n; n = next)
    {
        next = xml_node_next(n);
        if (xml_node_kind(n) == XML_DOM_ELEMENT) x30_strip_source(s, p, n, preserve);
        else if (strip && xml_node_is_text(n))
        {
            const char *t = xml_node_content(n);
            if (!t || !t[strspn(t, " \t\r\n")]) xml_node_free(n);
        }
    }
}

/** The key of a library package without xsl:strip-space when the top package has it. */
static const char x30_no_space = 0;

/** The whitespace rules that fn:doc, fn:document and fn:collection read with: those of the
    package of the instruction (4.3). NULL for the rules of the top package, which are also those
    of the source document. */
static const void *x30_on_space(void *data)
{
    const Xslt30Run *r = (const Xslt30Run*)data;
    const Xslt30Package *p = r->c.at && r->c.at->st ? r->c.at->st->package : NULL;
    if (!p || p == r->s->top) return NULL;
    if (x30_strips_space(r->s, p)) return p;
    return x30_strips_space(r->s, r->s->top) ? &x30_no_space : NULL;
}

static XmlDom *x30_on_load(void *data, const char *uri)
{
    const Xslt30Run *r = (const Xslt30Run*)data;
    return r->start->loader(r->start->loader_user_data, uri);
}

static void x30_on_loaded(void *data, XMQNode *document, const void *space)
{
    const Xslt30Run *r = (const Xslt30Run*)data;
    if (space == &x30_no_space) return;
    const Xslt30Package *p = space ? (const Xslt30Package*)space : r->s->top;
    if (x30_strips_space(r->s, p)) x30_strip_source(r->s, p, document, false);
}

XMQNode *xml_xslt30_copy_document(Xslt30Run *r, const XMQNode *document)
{
    XmlDom *dom = xml_dom_new();
    if (!dom || !xp3_ctx_own_document(r->ctx, dom)) XSLT30_FAIL(r, "XTDE0000", "out of memory");
    xml_dom_set_url(dom, xml_dom_url(xml_node_dom(document)));
    for (XMQNode *n = xml_node_first_child(document); n; n = xml_node_next(n)) xml_node_append_child(xml_dom_document(dom), xml_node_copy(dom, n, true));
    return xml_dom_document(dom);
}

/** The source, or a copy of its document with the whitespace stripped. */
static XMQNode *x30_source(Xslt30Run *r, XMQNode *source)
{
    if (!source || !x30_strips_space(r->s, r->s->top)) return source;
    XMQNode *root = source;
    while (xml_node_parent(root)) root = xml_node_parent(root);
    if (root != source || xml_node_kind(root) != XML_DOM_DOCUMENT) return source;
    XMQNode *copy = xml_xslt30_copy_document(r, source);
    x30_strip_source(r->s, r->s->top, copy, false);
    return copy;
}

/** The value of a parameter that is a document. */
static const Xp3Value *x30_document_param(Xslt30Run *r, XMQNode *document)
{
    Xp3Value *v = xml_xslt30_new_value(r);
    xp3_value_add_node(r->ctx, v, x30_source(r, document));
    return v;
}

// The start //////////////////////////////////////////////////////////////////////////////

static const Xslt30Arg *x30_given_params(Xslt30Run *r, bool tunnel)
{
    const Xslt30Arg *args = NULL;
    for (size_t i = 0; i < r->start->num_template_params; i++)
    {
        const Xslt30Param *p = &r->start->template_params[i];
        if (p->tunnel != tunnel) continue;
        Xslt30Arg *a = (Xslt30Arg*)xml_xslt30_temp(r, sizeof(Xslt30Arg));
        a->name.uri = p->uri && *p->uri ? p->uri : NULL;
        a->name.local = p->local;
        a->value = p->value ? p->value : x30_given(r, p->select, NULL);
        a->tunnel = tunnel;
        a->next = (Xslt30Arg*)args;
        args = a;
    }
    return args;
}

static void x30_check_global_context(Xslt30Run *r)
{
    for (const Xslt30Component *k = r->s->first; k; k = k->next)
    {
        if (k->decl->op != XSLT30_GLOBAL_CONTEXT_ITEM) continue;
        r->c.at = k->decl;
        int use = x30_word(k->decl->attrs, "use", 1);
        const Xslt30Attr *as = xml_xslt30_attr(k->decl, "as");
        // Only the principal package has the global context item.
        if (k->package != r->s->top)
        {
            if (use == 0) XSLT30_FAIL(r, "XTTE0590", "a used package cannot require a global context item");
            continue;
        }
        if (use == 0 && !r->global.value) XSLT30_FAIL(r, "XTDE3086", "the stylesheet needs a global context item");
        if (as && r->global.value && use != 2 && !xp3_value_instance(r->ctx, r->global.value, as->expr)) XSLT30_FAIL(r, "XTTE0590", "the global context item does not have the type %s", as->text);
        if (use == 2) memset(&r->global, 0, sizeof(r->global));
    }
    r->c.at = NULL;
}

/** Whether the transform can start with a component of the visibility. */
static bool x30_is_visible(Xslt30Visibility v)
{
    return v == XSLT30_VIS_PUBLIC || v == XSLT30_VIS_FINAL;
}

static const Xslt30Mode *x30_initial_mode(Xslt30Run *r)
{
    const char *given = r->start->mode;
    Xslt30Name name = { r->start->mode_uri && *r->start->mode_uri ? r->start->mode_uri : NULL, given };
    if (!given || !strcmp(given, "#default")) name = r->s->default_mode;
    const Xslt30Mode *m = xml_xslt30_bind_mode(r->s, r->s->top, name);
    if (!name.local || !strcmp(name.local, "#unnamed") || xml_xslt30_same_name(name, r->s->default_mode)) return m;
    Xslt30Visibility v = XSLT30_VIS_PRIVATE;
    const Xslt30Mode *seen = xml_xslt30_seen_mode(r->s, r->s->top, name, &v);
    if (!seen) XSLT30_FAIL(r, "XTDE0045", "there is no mode %s", name.local);
    // A mode that is only used in the principal package can start the transform, unless xsl:expose says otherwise.
    bool implicit = !seen->decl && seen->package == r->s->top && !xml_xslt30_is_exposed(r->s->top, XSLT30_C_MODE, name, 0);
    if (!implicit && !x30_is_visible(v)) XSLT30_FAIL(r, "XTDE0045", "the mode %s is not public", name.local);
    return m;
}

static void x30_start(Xslt30Run *r)
{
    const Xslt30Start *start = r->start;
    Xp3Error error;
    if (start->source)
    {
        Xp3Value *v = xml_xslt30_new_value(r);
        xp3_value_add_node(r->ctx, v, x30_source(r, start->source));
        Xp3ContextItem global = { v, 0, 1, 1 };
        r->global = global;
        if (start->select)
        {
            const Xp3Value *s = x30_given(r, start->select, v);
            global.value = s;
            // A text node that xsl:strip-space removed is not there.
            if (xp3_value_size(s)) r->global = global;
            else memset(&r->global, 0, sizeof(r->global));
        }
    }
    if (start->global_value)
    {
        Xp3ContextItem global = { start->global_value, 0, 1, 1 };
        if (xp3_value_size(start->global_value) == 1) r->global = global;
        else memset(&r->global, 0, sizeof(r->global));
    }
    const Xp3Value *selection = r->global.value;
    x30_check_global_context(r);
    for (size_t i = 0; i < r->s->num_globals; i++)
    {
        const Xslt30Component *g = r->s->globals[i];
        if (g->overridden || g->value || g->decl->op != XSLT30_PARAM || x30_word(g->decl->attrs, "required", 0) != 1) continue;
        // A parameter that a used package overrides is not used.
        if (xml_xslt30_bind(r->s, g->package, XSLT30_C_VARIABLE, g->name, 0) != g) continue;
        bool given = false;
        for (size_t k = 0; k < start->num_params && !given; k++)
        {
            Xslt30Name name = { start->params[k].uri && *start->params[k].uri ? start->params[k].uri : NULL, start->params[k].local };
            given = xml_xslt30_same_name(name, g->name);
        }
        r->c.at = g->decl;
        if (!given) XSLT30_FAIL(r, "XTDE0050", "the parameter %s has no value", g->name.local);
    }
    r->c.at = NULL;
    if (start->has_match_value) selection = start->match_value;
    else if (start->match_select) selection = x30_given(r, start->match_select, r->global.value);

    const Xslt30Merged *output = start->raw ? NULL : xml_xslt30_principal_output(r);
    Xslt30Building b;
    xml_xslt30_open_result(r, output, start->raw, &b);
    Xslt30Out *o = &b.out;

    r->d.tunnel = x30_given_params(r, true);
    const Xslt30Arg *args = x30_given_params(r, false);
    r->d.mode = x30_default_mode(r, r->s->top);
    r->d.focus = r->global;
    if (start->function)
    {
        const Xp3Value **values = (const Xp3Value**)xml_xslt30_temp(r, (start->num_args + 1) * sizeof(Xp3Value*));
        Xslt30Name name = { start->function_uri && *start->function_uri ? start->function_uri : NULL, start->function };
        Xslt30Visibility v = XSLT30_VIS_PRIVATE;
        const Xslt30Component *k = xml_xslt30_seen(r->s, r->s->top, XSLT30_C_FUNCTION, name, start->num_args, &v);
        if (!k) XSLT30_FAIL(r, "XTDE0041", "there is no function %s with %zu parameters", name.local, start->num_args);
        if (!x30_is_visible(v)) XSLT30_FAIL(r, "XTDE0041", "the function %s is not public", name.local);
        for (size_t i = 0; i < start->num_args; i++)
        {
            const Xp3Value *v = start->arg_values ? start->arg_values[i] : x30_given(r, start->args[i], NULL);
            const Xp3Expr *type = k->function.param_types[i];
            values[i] = type ? xp3_value_convert(r->ctx, v, type, "argument", &error) : v;
            if (!values[i]) xml_xslt30_rethrow(r, &error);
        }
        xml_xslt30_add_value(r, o, x30_call_function(r, k, values, start->num_args));
    }
    else if (start->template_name || (!start->mode && !selection))
    {
        static const Xslt30Name initial = { XSLT30_NS, "initial-template" };
        Xslt30Name name = { start->template_uri && *start->template_uri ? start->template_uri : NULL, start->template_name };
        if (!start->template_name) name = initial;
        Xslt30Visibility v = XSLT30_VIS_PRIVATE;
        const Xslt30Component *k = xml_xslt30_seen(r->s, r->s->top, XSLT30_C_TEMPLATE, name, 0, &v);
        if (!k) XSLT30_FAIL(r, "XTDE0040", "there is no template %s", name.local);
        if (!x30_is_visible(v)) XSLT30_FAIL(r, "XTDE0040", "the template %s is not public", name.local);
        x30_run_template(r, k, args, o);
    }
    else
    {
        if (!selection) XSLT30_FAIL(r, "XTDE0044", "there is nothing to apply the initial mode to");
        const Xslt30Mode *mode = x30_initial_mode(r);
        // Only the accumulators that the mode names apply to the documents it starts with.
        const Xslt30Attr *use = mode->decl ? mode->decl->attrs : NULL;
        while (use && strcmp(use->name, "use-accumulators")) use = use->next;
        for (size_t i = 0; r->has_accumulators && i < xp3_value_size(selection); i++)
        {
            const XMQNode *n = xp3_value_node(selection, i);
            while (n && xml_node_parent(n)) n = xml_node_parent(n);
            if (n) xml_xslt30_table_set(r, &r->applicable, n, use ? use : &xml_xslt30_no_accumulators);
        }
        x30_apply(r, selection, mode, args, o);
    }
    xml_xslt30_finish_results(r, output, xml_xslt30_close_result(r, &b));
}

Xslt30Run *xml_xslt30_run(const Xslt30Stylesheet *s, const Xslt30Start *start, Xslt30Error *error)
{
    static Xslt30Settings none;
    Xslt30Error dummy;
    if (!error) error = &dummy;
    memset(error, 0, sizeof(*error));
    Xslt30Run *r = (Xslt30Run*)calloc(1, sizeof(Xslt30Run));
    if (r)
    {
        r->s = s;
        r->start = start;
        r->c.s = &r->own;
        r->c.settings = &none;
        r->c.error = &r->error;
        for (const Xslt30Component *k = s->first; k; k = k->next) if (k->kind == XSLT30_C_ACCUMULATOR) r->has_accumulators = true;
        r->settings = start->xpath;
        // fn:transform compiles with the settings of the start, and starts like this run.
        r->transformer.settings = start->compile;
        r->transformer.start = start;
        if (!r->settings.transform)
        {
            r->settings.transform = xml_xslt30_fn_transform;
            r->settings.transform_data = &r->transformer;
        }
        r->host.data = r;
        r->host.variable = x30_on_variable;
        r->host.call = x30_on_call;
        r->host.loaded = x30_on_loaded;
        r->host.space = x30_on_space;
        if (start->loader) r->host.load = x30_on_load;
        r->ctx = r->own.ctx = xp3_ctx_new(&r->settings, &r->host);
        // The stack is shared with the run that calls fn:transform.
        if (r->ctx && start->caller) xp3_ctx_share_stack(r->ctx, start->caller);
        else if (r->ctx) xp3_ctx_limit_stack(r->ctx);
        if (r->ctx) xp3_ctx_number_after(r->ctx, s->ctx);
        r->globals = (const Xp3Value**)calloc(s->num_globals + 1, sizeof(Xp3Value*));
        r->evaluating = (bool*)calloc(s->num_globals + 1, sizeof(bool));
    }
    if (!r || !r->ctx || !r->globals || !r->evaluating)
    {
        snprintf(error->code, sizeof(error->code), "XTDE0000");
        snprintf(error->message, sizeof(error->message), "out of memory");
        xml_xslt30_run_free(r);
        return NULL;
    }
    if (setjmp(r->c.jump) == 0)
    {
        x30_start(r);
        return r;
    }
    *error = r->error;
    error->info = NULL;
    xml_xslt30_run_free(r);
    return NULL;
}

bool xml_xslt30_own_expr(Xslt30Run *r, Xp3Expr *e)
{
    Xslt30Stylesheet *s = &r->own;
    if (s->num_exprs == s->cap_exprs)
    {
        size_t cap = s->cap_exprs ? 2 * s->cap_exprs : 16;
        Xp3Expr **exprs = (Xp3Expr**)realloc(s->exprs, cap * sizeof(Xp3Expr*));
        if (!exprs)
        {
            xp3_expr_free(e);
            return false;
        }
        s->exprs = exprs;
        s->cap_exprs = cap;
    }
    s->exprs[s->num_exprs++] = e;
    return true;
}

void xml_xslt30_run_free(Xslt30Run *r)
{
    if (!r) return;
    xp3_ctx_free(r->ctx);
    free(r->globals);
    free(r->evaluating);
    free(r->calls);
    free(r->counts);
    for (size_t i = 0; i < r->own.num_exprs; i++) xp3_expr_free(r->own.exprs[i]);
    free(r->own.exprs);
    void *b = r->own.arena.blocks;
    while (b)
    {
        void *next = *(void**)b;
        free(b);
        b = next;
    }
    free(r);
}

const Xp3Value *xml_xslt30_result(const Xslt30Run *r)
{
    return r->results->value;
}

const Xslt30Result *xml_xslt30_results(const Xslt30Run *r)
{
    return r->results;
}

Xp3Ctx *xml_xslt30_ctx(const Xslt30Run *r)
{
    return r->ctx;
}

#endif // XML_XSLT30_RUN_MODULE
