/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The syntax tree of an XPath 3.1 expression as text, to compare the compilers of C and Java
   (tests/qt3/Qt3Runner.java writes the same text). The tree is private to xml_xpath31.c, so this
   file includes that part, and replaces it when it is linked before libxmq.a. The kinds, operators,
   axes, tests, functions and types are the numbers of the enums, which are the same in Java. */

#include"parts/xml_xpath31.c"

typedef struct
{
    char *s;
    size_t n, cap;
} AstText;

static void ast_add(AstText *b, const char *fmt, ...)
{
    for (;;)
    {
        va_list ap;
        va_start(ap, fmt);
        int n = vsnprintf(b->s + b->n, b->cap - b->n, fmt, ap);
        va_end(ap);
        if (b->n + (size_t)n < b->cap)
        {
            b->n += (size_t)n;
            return;
        }
        b->cap = 2 * b->cap + (size_t)n;
        b->s = (char*)realloc(b->s, b->cap);
    }
}

static void ast_name(AstText *b, const char *uri, const char *local)
{
    ast_add(b, "Q{%s}%s", uri ? uri : "", local ? local : "*");
}

static void ast_node(Xp3Ctx *c, AstText *b, const Xp3Ast *a);

static void ast_seqtype(Xp3Ctx *c, AstText *b, const Xp3SeqType *t)
{
    if (!t)
    {
        ast_add(b, "[-]");
        return;
    }
    ast_add(b, "[%d", t->kind);
    if (t->atomic) ast_add(b, " t%d", t->atomic);
    if (t->occurrence) ast_add(b, " %c", t->occurrence);
    if (t->any) ast_add(b, " any");
    if (t->test) ast_node(c, b, t->test);
    for (size_t i = 0; i < t->num_params; i++) ast_seqtype(c, b, t->params[i]);
    if (t->ret)
    {
        ast_add(b, " ret");
        ast_seqtype(c, b, t->ret);
    }
    ast_add(b, "]");
}

static void ast_node(Xp3Ctx *c, AstText *b, const Xp3Ast *a)
{
    if (!a)
    {
        ast_add(b, "(-)");
        return;
    }
    ast_add(b, "(%d", a->kind);
    if (a->op) ast_add(b, " o%d", a->op);
    if (a->kind == XA_STEP) ast_add(b, " t%d", a->test);
    if (a->str) ast_add(b, " \"%s\"", a->str);
    if (a->kind == XA_INTEGER || a->kind == XA_DECIMAL) ast_add(b, " %s", xp3_decimal_to_string(c, a->dec));
    if (a->kind == XA_DOUBLE) ast_add(b, " %s", xp3_double_to_string(c, a->d, false));
    if (a->uri || a->local) ast_name(b, a->uri, a->local);
    if (a->wildcard_uri) ast_add(b, " *uri");
    if (a->wildcard_local) ast_add(b, " *local");
    if (a->never) ast_add(b, " never");
    if (a->type) ast_add(b, " type%d", a->type);
    if (a->optional) ast_add(b, " optional");
    if (a->list) ast_add(b, " list");
    if (a->slot) ast_add(b, " slot%zu", a->slot);
    if (a->captured) ast_add(b, " captured");
    if (a->kind == XA_FUNCTION_REF) ast_add(b, " #%zu", a->arity);
    if (a->prefix) ast_add(b, " %s:", a->prefix);
    if (a->in_parentheses) ast_add(b, " parentheses");
    if (a->abbreviated) ast_add(b, " abbreviated");
    if (a->has_type_name) ast_add(b, " typename");
    if (a->any_position) ast_add(b, " anyposition");
    if (a->element_test) ast_node(c, b, a->element_test);
    if (a->seqtype) ast_seqtype(c, b, a->seqtype);
    if (a->kind == XA_INLINE)
    {
        ast_add(b, " slots%zu", a->num_slots);
        for (size_t i = 0; i < a->num_params; i++) ast_seqtype(c, b, a->param_types[i]);
        for (size_t i = 0; i < a->num_captures; i++)
        {
            ast_name(b, a->capture_uris[i], a->capture_locals[i]);
            ast_node(c, b, a->captures[i]);
        }
    }
    if (a->call)
    {
        // The arguments of a function reference are only placeholders.
        Xp3Ast call = *a->call;
        call.num_kids = 0;
        ast_add(b, " call");
        ast_node(c, b, &call);
    }
    for (size_t i = 0; i < a->num_kids; i++) ast_node(c, b, a->kids[i]);
    ast_add(b, ")");
}

char *xp3_ast_text(const char *expr, const Xp3Settings *settings, Xp3Error *error);

char *xp3_ast_text(const char *expr, const Xp3Settings *settings, Xp3Error *error)
{
    // The external variables are in scope as in xp3_evaluate.
    Xp3Externals ext = { settings, NULL };
    Xp3Names names = { &ext, xp3_external_find, NULL };
    Xp3Settings with = *settings;
    with.names = &names;
    Xp3Expr *e = xp3_compile(expr, &with, error);
    if (!e) return NULL;
    Xp3Ctx *c = xp3_ctx_new(settings, NULL);
    AstText b = { (char*)malloc(256), 0, 256 };
    ast_add(&b, "slots%zu", e->num_slots);
    ast_node(c, &b, e->ast);
    xp3_ctx_free(c);
    xp3_expr_free(e);
    return b.s;
}
