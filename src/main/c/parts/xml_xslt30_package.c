/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#endif

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XSLT30_PACKAGE_MODULE

/* Packages, section 3.5 of XSLT 3.0. Every package that is used is read again for every
   xsl:use-package, so a component of a used package is one Xslt30Component for every use. A
   reference to a component is bound to the one that its package sees, own or accepted from a
   used package, and then to the component that overrides it in the packages that use it. */

#define X30P_MAX_PORTIONS 64

// Versions ///////////////////////////////////////////////////////////////////////////////

typedef struct X30pPortion
{
    const char *s;
    size_t n;
    bool is_int;
} X30pPortion;

static bool x30p_is_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

/** The portions of the version, without the zero integers at the end of the numbers when trim.
    Returns their number, or -1 when it is not a version. */
static int x30p_portions(const char *s, size_t len, X30pPortion *p, bool trim)
{
    while (len && x30p_is_space(*s)) { s++; len--; }
    while (len && x30p_is_space(s[len-1])) len--;
    size_t i = 0;
    int n = 0;
    for (;;)
    {
        size_t start = i;
        while (i < len && s[i] >= '0' && s[i] <= '9') i++;
        if (i == start || n >= X30P_MAX_PORTIONS) return -1;
        p[n].s = s + start;
        p[n].n = i - start;
        p[n++].is_int = true;
        if (i < len && s[i] == '.')
        {
            i++;
            continue;
        }
        break;
    }
    int ints = n;
    if (trim)
    {
        while (ints > 0 && strspn(p[ints-1].s, "0") >= p[ints-1].n) ints--;
        n = ints;
    }
    if (i == len) return n;
    if (s[i] != '-' || !xml_xslt30_is_ncname(s + i + 1, len - i - 1)) return -1;
    p[n].s = s + i + 1;
    p[n].n = len - i - 1;
    p[n++].is_int = false;
    return n;
}

static int x30p_compare_portion(const X30pPortion *a, const X30pPortion *b)
{
    if (a->is_int != b->is_int) return a->is_int ? 1 : -1;
    const char *x = a->s, *y = b->s;
    size_t nx = a->n, ny = b->n;
    if (a->is_int)
    {
        while (nx > 1 && *x == '0') { x++; nx--; }
        while (ny > 1 && *y == '0') { y++; ny--; }
        if (nx != ny) return nx < ny ? -1 : 1;
    }
    int d = memcmp(x, y, nx < ny ? nx : ny);
    if (d) return d < 0 ? -1 : 1;
    return nx == ny ? 0 : nx < ny ? -1 : 1;
}

static int x30p_compare(const X30pPortion *a, int na, const X30pPortion *b, int nb)
{
    for (int i = 0; i < na && i < nb; i++)
    {
        int d = x30p_compare_portion(&a[i], &b[i]);
        if (d) return d;
    }
    if (na == nb) return 0;
    if (na < nb) return b[na].is_int ? -1 : 1;
    return a[nb].is_int ? 1 : -1;
}

/** Whether the version begins with the portions of the prefix. */
static bool x30p_has_prefix(const X30pPortion *v, int nv, const X30pPortion *p, int np)
{
    if (nv < np) return false;
    for (int i = 0; i < np; i++) if (x30p_compare_portion(&v[i], &p[i])) return false;
    return true;
}

/** Whether the version matches one range of a PackageVersionRange. */
static bool x30p_in_range(const char *version, const char *s, size_t n, bool *ok)
{
    X30pPortion v[X30P_MAX_PORTIONS + 1], raw[X30P_MAX_PORTIONS + 1], from[X30P_MAX_PORTIONS + 1];
    int nv = x30p_portions(version, strlen(version), v, true);
    int nraw = x30p_portions(version, strlen(version), raw, false);
    while (n && x30p_is_space(*s)) { s++; n--; }
    while (n && x30p_is_space(s[n-1])) n--;
    if (nv < 0 || nraw < 0 || !n)
    {
        *ok = false;
        return false;
    }
    // to X, or V to X.
    const char *to = NULL;
    for (size_t i = 0; i + 2 <= n; i++)
    {
        bool before = i == 0 || x30p_is_space(s[i-1]), after = i + 2 < n && x30p_is_space(s[i+2]);
        if (s[i] == 't' && s[i+1] == 'o' && before && after) to = s + i;
    }
    if (to)
    {
        const char *end = to + 2;
        while (x30p_is_space(*end)) end++;
        size_t ne = (size_t)(s + n - end);
        bool prefix = ne >= 2 && !memcmp(end + ne - 2, ".*", 2);
        X30pPortion e[X30P_MAX_PORTIONS + 1], er[X30P_MAX_PORTIONS + 1];
        int count = x30p_portions(end, prefix ? ne - 2 : ne, e, true);
        int nr = x30p_portions(end, prefix ? ne - 2 : ne, er, false);
        int nf = to > s ? x30p_portions(s, (size_t)(to - s), from, true) : 0;
        if (count < 0 || nr < 0 || nf < 0)
        {
            *ok = false;
            return false;
        }
        if (to > s && x30p_compare(v, nv, from, nf) < 0) return false;
        // The version is at most a version that matches the end.
        return x30p_compare(v, nv, e, count) <= 0 || (prefix && x30p_has_prefix(raw, nraw, er, nr));
    }
    if (s[n-1] == '+')
    {
        int nf = x30p_portions(s, n - 1, from, true);
        if (nf < 0)
        {
            *ok = false;
            return false;
        }
        return x30p_compare(v, nv, from, nf) >= 0;
    }
    if (n >= 2 && !memcmp(s + n - 2, ".*", 2))
    {
        int np = x30p_portions(s, n - 2, from, false);
        if (np < 0 || !from[np-1].is_int)
        {
            // Nothing follows a name, so the prefix only matches the version itself.
            if (np < 0) *ok = false;
            return false;
        }
        return x30p_has_prefix(raw, nraw, from, np);
    }
    int nf = x30p_portions(s, n, from, true);
    if (nf < 0)
    {
        *ok = false;
        return false;
    }
    return x30p_compare(v, nv, from, nf) == 0;
}

/** Whether the version matches the PackageVersionRange. ok is false when the range is not one. */
static bool x30p_matches(const char *version, const char *range, bool *ok)
{
    *ok = true;
    const char *s = range;
    while (x30p_is_space(*s)) s++;
    size_t n = strlen(s);
    while (n && x30p_is_space(s[n-1])) n--;
    if (n == 1 && *s == '*') return true;
    bool found = false;
    for (;;)
    {
        const char *comma = (const char*)memchr(s, ',', n);
        size_t len = comma ? (size_t)(comma - s) : n;
        if (x30p_in_range(version, s, len, ok)) found = true;
        if (!*ok) return false;
        if (!comma) break;
        n -= len + 1;
        s = comma + 1;
    }
    return found;
}

bool xml_xslt30_is_version(const char *s)
{
    X30pPortion p[X30P_MAX_PORTIONS + 1];
    return x30p_portions(s, strlen(s), p, false) > 0;
}

/** The root of the package or NULL. */
static XMQNode *x30p_root(XmlDom *dom)
{
    XMQNode *root = dom ? xml_dom_root_element(dom) : NULL;
    return root && xml_xslt30_is_element(root, "package") ? root : NULL;
}

/** The attribute of the root without the whitespace around it, in buf, NULL when it is not there. */
static const char *x30p_trimmed(const XMQNode *root, const char *name, char *buf, size_t size)
{
    XMQAttr *a = xml_node_get_attr(root, name, NULL);
    const char *v = a ? xml_attr_simple_value(a) : NULL;
    if (!v) return NULL;
    while (x30p_is_space(*v)) v++;
    size_t len = strlen(v);
    while (len && x30p_is_space(v[len - 1])) len--;
    if (len >= size) len = size - 1;
    memcpy(buf, v, len);
    buf[len] = 0;
    return buf;
}

XmlDom *xml_xslt30_package_by_name(XmlDom *const *packages, size_t num, const char *name, const char *range, bool *bad_range)
{
    XmlDom *best = NULL;
    char best_version[256] = "";
    bool ok = true;
    (void)x30p_matches("1", range, &ok);
    *bad_range = !ok;
    for (size_t i = 0; i < num && ok; i++)
    {
        XMQNode *root = x30p_root(packages[i]);
        char n[1024], buf[256];
        if (!root || !x30p_trimmed(root, "name", n, sizeof(n)) || strcmp(n, name)) continue;
        const char *v = x30p_trimmed(root, "package-version", buf, sizeof(buf));
        if (!v) v = "1";
        if (!xml_xslt30_is_version(v) || !x30p_matches(v, range, &ok)) continue;
        X30pPortion pa[X30P_MAX_PORTIONS + 1], pb[X30P_MAX_PORTIONS + 1];
        if (best && x30p_compare(pa, x30p_portions(v, strlen(v), pa, true), pb, x30p_portions(best_version, strlen(best_version), pb, true)) <= 0) continue;
        best = packages[i];
        snprintf(best_version, sizeof(best_version), "%s", v);
    }
    return best;
}

XmlDom *xml_xslt30_find_package(Xslt30Compiler *c, const XMQNode *use, const char **name, const char **version)
{
    const char *want = xml_xslt30_dom_attr(c, use, "name", NULL);
    const char *range = xml_xslt30_dom_attr(c, use, "package-version", NULL);
    if (!want) xml_xslt30_raise(c, use, "XTSE0010", "xsl:use-package must have the attribute name");
    want = xml_xslt30_trim(c, want);
    if (!range) range = "*";
    XmlDom *best = NULL;
    const char *best_version = NULL;
    for (size_t i = 0; i < c->settings->num_packages; i++)
    {
        XMQNode *root = x30p_root(c->settings->packages[i]);
        const char *n = root ? xml_xslt30_dom_attr(c, root, "name", NULL) : NULL;
        if (!n || strcmp(xml_xslt30_trim(c, n), want)) continue;
        const char *v = xml_xslt30_dom_attr(c, root, "package-version", NULL);
        v = v ? xml_xslt30_trim(c, v) : "1";
        if (!xml_xslt30_is_version(v)) continue;
        bool ok;
        bool match = x30p_matches(v, range, &ok);
        if (!ok) xml_xslt30_raise(c, use, "XTSE0020", "the package-version \"%s\" is not a range of versions", range);
        if (!match) continue;
        X30pPortion a[X30P_MAX_PORTIONS + 1], b[X30P_MAX_PORTIONS + 1];
        if (best && x30p_compare(a, x30p_portions(v, strlen(v), a, true), b, x30p_portions(best_version, strlen(best_version), b, true)) <= 0) continue;
        best = c->settings->packages[i];
        best_version = v;
    }
    if (!best)
    {
        bool ok;
        (void)x30p_matches("1", range, &ok);
        if (!ok) xml_xslt30_raise(c, use, "XTSE0020", "the package-version \"%s\" is not a range of versions", range);
        xml_xslt30_raise(c, use, "XTSE3000", "there is no package %s with the version %s", want, range);
    }
    *name = want;
    *version = best_version;
    return best;
}

// Visibility /////////////////////////////////////////////////////////////////////////////

static const char *const x30p_kinds[] = { "template", "function", "variable", "attribute-set", "mode" };
static const Xslt30ComponentKind x30p_kind_values[] = { XSLT30_C_TEMPLATE, XSLT30_C_FUNCTION, XSLT30_C_VARIABLE, XSLT30_C_ATTRIBUTE_SET, XSLT30_C_MODE };
static const char *const x30p_visibilities[] = { "public", "private", "final", "abstract", "hidden" };

static bool x30p_is_param(const Xslt30Component *k)
{
    return xml_xslt30_is_element(k->node, "param");
}

/** Whether the component has a visibility that packages can change: the others are private. */
static bool x30p_is_named_component(const Xslt30Component *k)
{
    switch (k->kind)
    {
    case XSLT30_C_TEMPLATE: case XSLT30_C_FUNCTION: case XSLT30_C_VARIABLE: case XSLT30_C_ATTRIBUTE_SET:
        return k->name.local != NULL;
    default:
        return false;
    }
}

static bool x30p_same_id(const Xslt30Component *k, Xslt30ComponentKind kind, Xslt30Name name, size_t arity)
{
    return k->kind == kind && k->name.local && (kind != XSLT30_C_FUNCTION || k->arity == arity) && xml_xslt30_same_name(k->name, name);
}

/** The rank of the match of the name, 0 when it does not match. */
static int x30p_rank(const Xslt30Expose *e, Xslt30ComponentKind kind, Xslt30Name name, size_t arity)
{
    if (!name.local || !strcmp(name.local, "#unnamed")) return 0;
    if (e->kind >= 0 && e->kind != (int)kind) return 0;
    if (e->arity >= 0 && (kind != XSLT30_C_FUNCTION || (size_t)e->arity != arity)) return 0;
    // The name of a function must have the arity (erratum E36).
    if (e->rank == 3 && kind == XSLT30_C_FUNCTION && e->arity < 0) return 0;
    if (strcmp(e->uri, "*") && strcmp(e->uri, name.uri ? name.uri : "")) return 0;
    if (strcmp(e->local, "*") && strcmp(e->local, name.local)) return 0;
    return e->rank;
}

/** The visibility of xsl:accept for a component with the visibility in the used package, -1 when
    it is not permitted. */
static int x30p_accept_table(Xslt30Visibility accept, Xslt30Visibility used)
{
    bool exposed = used == XSLT30_VIS_PUBLIC || used == XSLT30_VIS_FINAL;
    switch (accept)
    {
    case XSLT30_VIS_PUBLIC: return used == XSLT30_VIS_PUBLIC ? XSLT30_VIS_PUBLIC : -1;
    case XSLT30_VIS_PRIVATE: return exposed ? XSLT30_VIS_PRIVATE : -1;
    case XSLT30_VIS_FINAL: return exposed ? XSLT30_VIS_FINAL : -1;
    case XSLT30_VIS_ABSTRACT: return used == XSLT30_VIS_ABSTRACT ? XSLT30_VIS_ABSTRACT : -1;
    default: return exposed || used == XSLT30_VIS_ABSTRACT ? XSLT30_VIS_HIDDEN : -1;
    }
}

/** The visibility of xsl:expose for a component with a declared visibility, -1 when it is not
    permitted. */
static int x30p_expose_table(Xslt30Visibility exposed, Xslt30Visibility declared)
{
    switch (exposed)
    {
    case XSLT30_VIS_PUBLIC: return declared == XSLT30_VIS_PUBLIC ? XSLT30_VIS_PUBLIC : -1;
    case XSLT30_VIS_PRIVATE: return declared != XSLT30_VIS_ABSTRACT ? XSLT30_VIS_PRIVATE : -1;
    case XSLT30_VIS_FINAL: return declared == XSLT30_VIS_PUBLIC || declared == XSLT30_VIS_FINAL ? XSLT30_VIS_FINAL : -1;
    default: return declared == XSLT30_VIS_ABSTRACT ? XSLT30_VIS_ABSTRACT : -1;
    }
}

/** The xsl:expose or xsl:accept that applies, the last of those with the best match. For
    xsl:accept (used is the visibility in the used package, else -1) a wildcard whose
    visibility is not permitted does not match. */
static const Xslt30Expose *x30p_best(const Xslt30Expose *e, Xslt30ComponentKind kind, Xslt30Name name, size_t arity, int used)
{
    const Xslt30Expose *best = NULL;
    for (; e; e = e->next)
    {
        int rank = x30p_rank(e, kind, name, arity);
        if (!rank || (used >= 0 && rank < 3 && x30p_accept_table(e->visibility, (Xslt30Visibility)used) < 0)) continue;
        if (!best || rank >= best->rank) best = e;
    }
    return best;
}

/** The visibility in the using package of a component that the used package u has with the
    visibility v. */
static Xslt30Visibility x30p_accept(const Xslt30Package *u, Xslt30ComponentKind kind, Xslt30Name name, size_t arity, bool is_param, Xslt30Visibility v)
{
    if (is_param) return XSLT30_VIS_PUBLIC;
    if (v == XSLT30_VIS_HIDDEN) return v;
    const Xslt30Expose *best = x30p_best(u->accepts, kind, name, arity, (int)v);
    if (best)
    {
        int w = x30p_accept_table(best->visibility, v);
        return w < 0 ? XSLT30_VIS_HIDDEN : (Xslt30Visibility)w;
    }
    return v == XSLT30_VIS_PUBLIC || v == XSLT30_VIS_FINAL ? XSLT30_VIS_PRIVATE : XSLT30_VIS_HIDDEN;
}

/** The visibility of a component in the package that declares it. declared is the attribute
    visibility, -1 when there is none. */
static Xslt30Visibility x30p_visibility(Xslt30Compiler *c, const Xslt30Package *p, const XMQNode *node, Xslt30ComponentKind kind,
                                        Xslt30Name name, size_t arity, int declared)
{
    const Xslt30Expose *best = x30p_best(p->exposes, kind, name, arity, -1);
    int v;
    if (best && best->rank == 3)
    {
        v = declared < 0 ? (int)best->visibility : x30p_expose_table(best->visibility, (Xslt30Visibility)declared);
        if (v < 0)
        {
            xml_xslt30_raise(c, best->node, "XTSE3010", "xsl:expose makes %s %s, but it is declared %s", name.local,
                             x30p_visibilities[best->visibility], x30p_visibilities[declared]);
        }
    }
    else if (declared >= 0) v = declared;
    else if (best) v = (int)best->visibility;
    else if (!p->is_explicit && (kind == XSLT30_C_TEMPLATE || kind == XSLT30_C_MODE)) v = XSLT30_VIS_PUBLIC;
    else v = XSLT30_VIS_PRIVATE;
    if (v == XSLT30_VIS_ABSTRACT && declared != XSLT30_VIS_ABSTRACT)
    {
        xml_xslt30_raise(c, best ? best->node : node, "XTSE3025", "xsl:expose cannot make %s abstract", name.local);
    }
    return (Xslt30Visibility)v;
}

static int x30p_word(Xslt30Compiler *c, const XMQNode *node, const char *attr, const char *const *words, size_t num, bool required)
{
    const char *v = xml_xslt30_dom_attr(c, node, attr, NULL);
    if (!v)
    {
        if (required) xml_xslt30_raise(c, node, "XTSE0010", "xsl:%s must have the attribute %s", xml_node_name(node), attr);
        return -1;
    }
    v = xml_xslt30_trim(c, v);
    for (size_t i = 0; i < num; i++) if (!strcmp(v, words[i])) return (int)i;
    if (!strcmp(attr, "component") && !strcmp(v, "*")) return (int)num;
    xml_xslt30_raise(c, node, "XTSE0020", "the attribute %s of xsl:%s cannot be \"%s\"", attr, xml_node_name(node), v);
}

/** Add the names of an xsl:expose or xsl:accept to the list. */
static void x30p_read_names(Xslt30Compiler *c, const XMQNode *node, Xslt30Expose **list)
{
    const Xslt30Static *st = (const Xslt30Static*)xml_node_user_data(node);
    bool is_accept = xml_xslt30_is_element(node, "accept");
    int kind = x30p_word(c, node, "component", x30p_kinds, 5, true);
    int visibility = x30p_word(c, node, "visibility", x30p_visibilities, is_accept ? 5 : 4, true);
    const char *names = xml_xslt30_dom_attr(c, node, "names", NULL);
    if (!names) xml_xslt30_raise(c, node, "XTSE0010", "xsl:%s must have the attribute names", xml_node_name(node));
    Xslt30Expose **end = list;
    while (*end) end = &(*end)->next;
    const char *tok;
    while ((tok = xml_xslt30_token(c, &names)) != NULL)
    {
        Xslt30Expose *e = (Xslt30Expose*)xml_xslt30_alloc(c, sizeof(Xslt30Expose));
        e->kind = kind < 5 ? (int)x30p_kind_values[kind] : -1;
        e->visibility = (Xslt30Visibility)visibility;
        e->node = node;
        e->arity = -1;
        const char *close = strrchr(tok, '}'), *hash = strchr(close ? close : tok, '#');
        size_t n = strlen(tok);
        if (hash)
        {
            char *after;
            e->arity = strtol(hash + 1, &after, 10);
            if (hash[1] < '0' || hash[1] > '9' || *after)
            {
                xml_xslt30_raise(c, node, "XTSE0020", "\"%s\" in the attribute names of xsl:%s is not a name", tok, xml_node_name(node));
            }
            n = (size_t)(hash - tok);
            tok = xml_xslt30_strndup(c, tok, n);
        }
        if (!strcmp(tok, "*"))
        {
            e->uri = e->local = "*";
            e->rank = 1;
        }
        else if (!strncmp(tok, "*:", 2) && xml_xslt30_is_ncname(tok + 2, n - 2))
        {
            e->uri = "*";
            e->local = tok + 2;
            e->rank = 2;
        }
        else if (!strncmp(tok, "Q{", 2) && n >= 4 && close && close == tok + n - 2 && tok[n-1] == '*')
        {
            e->uri = xml_xslt30_strndup(c, tok + 2, n - 4);
            e->local = "*";
            e->rank = 2;
        }
        else if (n > 2 && !strcmp(tok + n - 2, ":*") && xml_xslt30_is_ncname(tok, n - 2))
        {
            const char *prefix = xml_xslt30_strndup(c, tok, n - 2);
            e->uri = xml_xslt30_prefix(st, prefix);
            if (!e->uri) xml_xslt30_raise(c, node, "XTSE0020", "the prefix %s is not declared", prefix);
            e->local = "*";
            e->rank = 2;
        }
        else
        {
            Xslt30Name name = xml_xslt30_name(c, node, st, tok);
            e->uri = name.uri ? name.uri : "";
            e->local = name.local;
            e->rank = 3;
        }
        if (e->rank < 3 && hash) xml_xslt30_raise(c, node, "XTSE0020", "a wildcard in xsl:%s has no arity", xml_node_name(node));
        if (kind == 5 && e->rank == 3)
        {
            xml_xslt30_raise(c, node, is_accept ? "XTSE3032" : "XTSE3022", "xsl:%s with component=\"*\" must have wildcards in names", xml_node_name(node));
        }
        *end = e;
        end = &e->next;
    }
}

bool xml_xslt30_is_exposed(const Xslt30Package *p, Xslt30ComponentKind kind, Xslt30Name name, size_t arity)
{
    return x30p_best(p->exposes, kind, name, arity, -1) != NULL;
}

Xslt30Expose *xml_xslt30_read_accepts(Xslt30Compiler *c, const XMQNode *use)
{
    Xslt30Expose *list = NULL;
    for (const XMQNode *n = xml_node_first_child(use); n; n = xml_node_next(n))
    {
        if (xml_xslt30_is_element(n, "accept")) x30p_read_names(c, n, &list);
    }
    return list;
}

// Finding and binding ////////////////////////////////////////////////////////////////////

/** The component in xsl:override of package p for the used package u, NULL when there is none. */
static const Xslt30Component *x30p_overrider(const Xslt30Stylesheet *s, const Xslt30Package *p, const Xslt30Package *u,
                                             Xslt30ComponentKind kind, Xslt30Name name, size_t arity)
{
    for (const Xslt30Component *k = s->first; k; k = k->next)
    {
        if (k->overrides == u && k->package == p && x30p_same_id(k, kind, name, arity)) return k;
    }
    return NULL;
}

/** The component that the package sees with the symbolic identifier, own or accepted from a
    used package and not hidden, and its visibility there. count, when not NULL, gets the number
    of such components: more than one is an error. */
static const Xslt30Component *x30p_seen(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30ComponentKind kind,
                                        Xslt30Name name, size_t arity, Xslt30Visibility *vis, int *count)
{
    const Xslt30Component *found = NULL;
    int n = 0;
    for (const Xslt30Component *k = s->first; k; k = k->next)
    {
        if (k->package != p || k->overridden || !x30p_same_id(k, kind, name, arity)) continue;
        found = k;
        *vis = k->visibility;
        n = 1;
        break;
    }
    for (const Xslt30Package *u = p->first_used; u && (count || !found); u = u->next_used)
    {
        Xslt30Visibility v = XSLT30_VIS_PRIVATE;
        const Xslt30Component *t = x30p_seen(s, u, kind, name, arity, &v, NULL);
        if (!t || x30p_overrider(s, p, u, kind, name, arity)) continue;
        v = x30p_accept(u, kind, name, arity, x30p_is_param(t), v);
        if (v == XSLT30_VIS_HIDDEN) continue;
        if (!found)
        {
            found = t;
            *vis = v;
        }
        n++;
    }
    if (count) *count = n;
    return found;
}

static const Xslt30Mode *x30p_seen_mode(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30Name name, Xslt30Visibility *vis, int *count);

const Xslt30Component *xml_xslt30_seen(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30ComponentKind kind, Xslt30Name name, size_t arity, Xslt30Visibility *vis)
{
    return x30p_seen(s, p, kind, name, arity, vis, NULL);
}

const Xslt30Mode *xml_xslt30_seen_mode(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30Name name, Xslt30Visibility *vis)
{
    return x30p_seen_mode(s, p, name, vis, NULL);
}

const Xslt30Component *xml_xslt30_bind(const Xslt30Stylesheet *s, const Xslt30Package *from, Xslt30ComponentKind kind, Xslt30Name name, size_t arity)
{
    Xslt30Visibility v = XSLT30_VIS_PRIVATE;
    const Xslt30Component *t = x30p_seen(s, from, kind, name, arity, &v, NULL);
    for (const Xslt30Package *p = from; t && p->user; p = p->user)
    {
        const Xslt30Component *o = v == XSLT30_VIS_PUBLIC || v == XSLT30_VIS_ABSTRACT ? x30p_overrider(s, p->user, p, kind, name, arity) : NULL;
        if (o)
        {
            t = o;
            v = o->visibility;
        }
        else v = x30p_accept(p, kind, name, arity, x30p_is_param(t), v);
    }
    return t;
}

static bool x30p_is_unnamed(Xslt30Name name)
{
    return !name.local || !strcmp(name.local, "#unnamed");
}

/** A mode of the package itself, or one that it adds template rules to. */
static const Xslt30Mode *x30p_own_mode(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30Name name, const Xslt30Package *overrides)
{
    if (x30p_is_unnamed(name)) name.local = "#unnamed";
    for (const Xslt30Mode *m = s->modes; m; m = m->next)
    {
        if (m->package == p && m->overrides == overrides && xml_xslt30_same_name(m->name, name)) return m;
    }
    return NULL;
}

/** Like x30p_seen for modes. The unnamed mode is always private. */
static const Xslt30Mode *x30p_seen_mode(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30Name name, Xslt30Visibility *vis, int *count)
{
    const Xslt30Mode *found = NULL;
    int n = 0;
    for (const Xslt30Mode *m = s->modes; m && !found; m = m->next)
    {
        if (m->package != p || !xml_xslt30_same_name(m->name, name) || !strcmp(m->name.local, "#all")) continue;
        found = m;
        *vis = m->visibility;
        n = 1;
    }
    for (const Xslt30Package *u = p->first_used; u && (count || !found) && !x30p_is_unnamed(name); u = u->next_used)
    {
        Xslt30Visibility v = XSLT30_VIS_PRIVATE;
        const Xslt30Mode *t = x30p_seen_mode(s, u, name, &v, NULL);
        if (!t || x30p_own_mode(s, p, name, u)) continue;
        v = x30p_accept(u, XSLT30_C_MODE, name, 0, false, v);
        if (v == XSLT30_VIS_HIDDEN) continue;
        if (!found)
        {
            found = t;
            *vis = v;
        }
        n++;
    }
    if (count) *count = n;
    return found;
}

const Xslt30Mode *xml_xslt30_bind_mode(const Xslt30Stylesheet *s, const Xslt30Package *from, Xslt30Name name)
{
    static const Xslt30Name all = { NULL, "#all" };
    if (x30p_is_unnamed(name)) return x30p_own_mode(s, from, name, NULL);
    Xslt30Visibility v = XSLT30_VIS_PRIVATE;
    const Xslt30Mode *t = x30p_seen_mode(s, from, name, &v, NULL);
    if (!t) return x30p_own_mode(s, from, all, NULL);
    for (const Xslt30Package *p = from; p->user; p = p->user)
    {
        const Xslt30Mode *o = v == XSLT30_VIS_PUBLIC ? x30p_own_mode(s, p->user, name, p) : NULL;
        if (o)
        {
            t = o;
            v = o->visibility;
        }
        else v = x30p_accept(p, XSLT30_C_MODE, name, 0, false, v);
    }
    return t;
}

bool xml_xslt30_is_declared_mode(const Xslt30Stylesheet *s, const Xslt30Package *p, Xslt30Name name)
{
    Xslt30Visibility v;
    const Xslt30Mode *m = x30p_seen_mode(s, p, name, &v, NULL);
    return m && (m->package != p || m->decl || m->overrides);
}

const Xslt30Mode *xml_xslt30_overridden_mode(Xslt30Compiler *c, const Xslt30Component *k, Xslt30Name name, Xslt30Visibility *vis)
{
    Xslt30Visibility v = XSLT30_VIS_PRIVATE;
    if (x30p_is_unnamed(name) || !strcmp(name.local, "#all"))
    {
        xml_xslt30_raise(c, k->node, "XTSE3440", "a template rule in xsl:override cannot be in the mode %s", x30p_is_unnamed(name) ? "#unnamed" : "#all");
    }
    const Xslt30Mode *m = x30p_seen_mode(c->s, k->overrides, name, &v, NULL);
    if (!m) xml_xslt30_raise(c, k->node, "XTSE3058", "the used package has no mode %s", name.local);
    if (v != XSLT30_VIS_PUBLIC) xml_xslt30_raise(c, k->node, "XTSE3060", "the mode %s of the used package is %s", name.local, x30p_visibilities[v]);
    *vis = x30p_accept(k->overrides, XSLT30_C_MODE, name, 0, false, v);
    return m;
}

Xslt30Visibility xml_xslt30_mode_visibility(Xslt30Compiler *c, const Xslt30Mode *m)
{
    if (x30p_is_unnamed(m->name) || !strcmp(m->name.local, "#all")) return XSLT30_VIS_PRIVATE;
    const Xslt30Attr *a = NULL;
    for (a = m->decl ? m->decl->attrs : NULL; a && strcmp(a->name, "visibility"); a = a->next);
    Xslt30Visibility v = x30p_visibility(c, m->package, NULL, XSLT30_C_MODE, m->name, 0, a ? a->word : -1);
    if (v == XSLT30_VIS_ABSTRACT) xml_xslt30_raise(c, NULL, "XTSE0020", "the mode %s cannot be abstract", m->name.local);
    return v;
}

// The checks /////////////////////////////////////////////////////////////////////////////

static int x30p_declared(Xslt30Compiler *c, const Xslt30Component *k)
{
    if (!x30p_is_named_component(k)) return -1;
    return x30p_word(c, k->node, "visibility", x30p_visibilities, 4, false);
}

static void x30p_check_signature(Xslt30Compiler *c, const Xslt30Component *k);
static void x30p_check_accepts(Xslt30Compiler *c, Xslt30Package *u);

void xml_xslt30_visibilities(Xslt30Compiler *c)
{
    // The names of xsl:expose and xsl:accept.
    for (const Xslt30Component *k = c->s->first; k; k = k->next)
    {
        if (xml_xslt30_is_element(k->node, "expose") && xml_xslt30_is_xsl(k->node)) x30p_read_names(c, k->node, &k->package->exposes);
    }
    for (Xslt30Component *k = c->s->first; k; k = k->next)
    {
        // xsl:param has no visibility, the check of the attributes reports it.
        int declared = x30p_is_param(k) ? -1 : x30p_declared(c, k);
        bool is_static = k->value != NULL;
        if (!x30p_is_named_component(k) || is_static) k->visibility = XSLT30_VIS_PRIVATE;
        else if (x30p_is_param(k)) k->visibility = XSLT30_VIS_PUBLIC;
        else if (k->overrides) k->visibility = declared >= 0 ? (Xslt30Visibility)declared : XSLT30_VIS_PRIVATE;
        else k->visibility = x30p_visibility(c, k->package, k->node, k->kind, k->name, k->arity, declared);
        if (k->visibility == XSLT30_VIS_ABSTRACT && k->package == c->s->top)
        {
            xml_xslt30_raise(c, k->node, "XTSE3080", "the principal package has the abstract component %s", k->name.local);
        }
    }
    for (Xslt30Package *u = c->s->top->next; u; u = u->next) x30p_check_accepts(c, u);
    // The components that xsl:override overrides.
    for (Xslt30Component *k = c->s->first; k; k = k->next)
    {
        if (!k->overrides || !k->name.local) continue;
        Xslt30Visibility v = XSLT30_VIS_PRIVATE;
        k->original = x30p_seen(c->s, k->overrides, k->kind, k->name, k->arity, &v, NULL);
        if (!k->original) xml_xslt30_raise(c, k->node, "XTSE3058", "the used package has no %s %s to override", xml_node_name(k->node), k->name.local);
        if (v != XSLT30_VIS_PUBLIC && v != XSLT30_VIS_ABSTRACT)
        {
            xml_xslt30_raise(c, k->node, "XTSE3060", "%s is %s in the used package and cannot be overridden", k->name.local, x30p_visibilities[v]);
        }
        for (const Xslt30Component *o = c->s->first; o; o = o->next)
        {
            if (o != k && o->package == k->package && x30p_same_id(o, k->kind, k->name, k->arity))
            {
                xml_xslt30_raise(c, k->node, "XTSE3055", "%s is declared twice in the package", k->name.local);
            }
        }
    }
    for (const Xslt30Component *k = c->s->first; k; k = k->next) if (k->overrides && k->original) x30p_check_signature(c, k);
    // Two components with the same name.
    const Xslt30Stylesheet *s = c->s;
    for (const Xslt30Package *p = s->top; p; p = p->next)
    {
        if (!p->first_used) continue;
        for (const Xslt30Component *k = s->first; k; k = k->next)
        {
            if (!x30p_is_named_component(k)) continue;
            Xslt30Visibility v;
            int count = 0;
            if (x30p_seen(s, p, k->kind, k->name, k->arity, &v, &count) && count > 1)
            {
                xml_xslt30_raise(c, p->first_used->use, "XTSE3050", "the package has two components %s", k->name.local);
            }
            if (p == s->top && x30p_seen(s, p, k->kind, k->name, k->arity, &v, NULL) && v == XSLT30_VIS_ABSTRACT)
            {
                xml_xslt30_raise(c, NULL, "XTSE3080", "the principal package has the abstract component %s", k->name.local);
            }
        }
    }
}

/** Whether the types written in the attribute as of the two elements are the same. */
static bool x30p_same_type(Xslt30Compiler *c, const XMQNode *a, const XMQNode *b, const char *absent)
{
    const char *x = xml_xslt30_dom_attr(c, a, "as", NULL), *y = xml_xslt30_dom_attr(c, b, "as", NULL);
    if (!x) x = absent;
    if (!y) y = absent;
    for (;;)
    {
        while (x30p_is_space(*x)) x++;
        while (x30p_is_space(*y)) y++;
        if (*x != *y) return false;
        if (!*x) return true;
        x++;
        y++;
    }
}

static const XMQNode *x30p_param(Xslt30Compiler *c, const XMQNode *t, const Xslt30Static *st, Xslt30Name name, bool *tunnel)
{
    for (const XMQNode *p = xml_node_first_child(t); p; p = xml_node_next(p))
    {
        if (!xml_xslt30_is_element(p, "param")) continue;
        const char *n = xml_xslt30_dom_attr(c, p, "name", NULL);
        if (!n || !xml_xslt30_same_name(xml_xslt30_name(c, p, st, n), name)) continue;
        const char *tu = xml_xslt30_dom_attr(c, p, "tunnel", NULL);
        *tunnel = tu && xml_xslt30_bool(xml_xslt30_trim(c, tu)) == 1;
        return p;
    }
    return NULL;
}

static bool x30p_is_yes(Xslt30Compiler *c, const XMQNode *node, const char *attr)
{
    const char *v = xml_xslt30_dom_attr(c, node, attr, NULL);
    return v && xml_xslt30_bool(xml_xslt30_trim(c, v)) == 1;
}

/** The signature of the overriding component must be compatible with the one it overrides. */
static void x30p_check_signature(Xslt30Compiler *c, const Xslt30Component *k)
{
    const XMQNode *a = k->node, *b = k->original->node;
    const Xslt30Static *sa = (const Xslt30Static*)xml_node_user_data(a), *sb = (const Xslt30Static*)xml_node_user_data(b);
    bool ok = true;
    if (k->kind == XSLT30_C_VARIABLE || k->kind == XSLT30_C_FUNCTION || k->kind == XSLT30_C_TEMPLATE) ok = x30p_same_type(c, a, b, "item()*");
    if (k->kind == XSLT30_C_FUNCTION)
    {
        const XMQNode *p = xml_node_first_child(a), *q = xml_node_first_child(b);
        for (; ok; p = xml_node_next(p), q = xml_node_next(q))
        {
            while (p && !xml_xslt30_is_element(p, "param")) p = xml_node_next(p);
            while (q && !xml_xslt30_is_element(q, "param")) q = xml_node_next(q);
            if (!p || !q) break;
            ok = x30p_same_type(c, p, q, "item()*");
        }
        const char *x = xml_xslt30_dom_attr(c, a, "new-each-time", NULL), *y = xml_xslt30_dom_attr(c, b, "new-each-time", NULL);
        if (ok && strcmp(x ? xml_xslt30_trim(c, x) : "maybe", y ? xml_xslt30_trim(c, y) : "maybe")) ok = false;
    }
    if (k->kind == XSLT30_C_TEMPLATE)
    {
        // The parameters of the overridden template.
        for (const XMQNode *q = xml_node_first_child(b); q && ok; q = xml_node_next(q))
        {
            if (!xml_xslt30_is_element(q, "param")) continue;
            const char *n = xml_xslt30_dom_attr(c, q, "name", NULL);
            if (!n) continue;
            bool tq = x30p_is_yes(c, q, "tunnel"), tp = false;
            const XMQNode *p = x30p_param(c, a, sa, xml_xslt30_name(c, q, sb, n), &tp);
            if (!tq) ok = p && !tp && x30p_same_type(c, p, q, "item()*") && x30p_is_yes(c, p, "required") == x30p_is_yes(c, q, "required");
            else if (p) ok = tp && x30p_same_type(c, p, q, "item()*");
        }
        // The new parameters must be optional.
        for (const XMQNode *p = xml_node_first_child(a); p && ok; p = xml_node_next(p))
        {
            if (!xml_xslt30_is_element(p, "param")) continue;
            const char *n = xml_xslt30_dom_attr(c, p, "name", NULL);
            bool tq;
            if (n && !x30p_param(c, b, sb, xml_xslt30_name(c, p, sa, n), &tq) && x30p_is_yes(c, p, "required")) ok = false;
        }
        const XMQNode *x = xml_node_first_child(a), *y = xml_node_first_child(b);
        if (!xml_xslt30_is_element(x, "context-item")) x = NULL;
        if (!xml_xslt30_is_element(y, "context-item")) y = NULL;
        if (ok && (x || y))
        {
            const char *ux = x ? xml_xslt30_dom_attr(c, x, "use", NULL) : NULL, *uy = y ? xml_xslt30_dom_attr(c, y, "use", NULL) : NULL;
            ok = !strcmp(ux ? xml_xslt30_trim(c, ux) : "optional", uy ? xml_xslt30_trim(c, uy) : "optional") &&
                 (x && y ? x30p_same_type(c, x, y, "item()") : x30p_same_type(c, x ? x : y, x ? x : y, "item()"));
            if (ok && !(x && y))
            {
                const char *as = xml_xslt30_dom_attr(c, x ? x : y, "as", NULL);
                ok = !as || !strcmp(xml_xslt30_trim(c, as), "item()");
            }
        }
    }
    if (k->kind == XSLT30_C_ATTRIBUTE_SET || k->kind == XSLT30_C_FUNCTION)
    {
        const char *attr = k->kind == XSLT30_C_FUNCTION ? "streamability" : "streamable";
        if (k->kind == XSLT30_C_ATTRIBUTE_SET && x30p_is_yes(c, b, attr) && !x30p_is_yes(c, a, attr)) ok = false;
    }
    if (!ok) xml_xslt30_raise(c, a, "XTSE3070", "the signature of %s is not the same as of the component that it overrides", k->name.local);
}

/** The names of xsl:accept must be permitted for the components of the used package. */
static void x30p_check_accepts(Xslt30Compiler *c, Xslt30Package *u)
{
    for (const Xslt30Component *t = c->s->first; t; t = t->next)
    {
        if (!x30p_is_named_component(t)) continue;
        Xslt30Visibility v = XSLT30_VIS_PRIVATE;
        if (x30p_seen(c->s, u, t->kind, t->name, t->arity, &v, NULL) != t || x30p_is_param(t)) continue;
        for (Xslt30Expose *e = u->accepts; e; e = e->next)
        {
            if (!x30p_rank(e, t->kind, t->name, t->arity)) continue;
            e->used = true;
            if (e->rank < 3) continue;
            if (x30p_accept_table(e->visibility, v) < 0)
            {
                xml_xslt30_raise(c, e->node, "XTSE3040", "%s is %s in the used package and cannot be accepted as %s", t->name.local,
                                 x30p_visibilities[v], x30p_visibilities[e->visibility]);
            }
            if (x30p_overrider(c->s, u->user, u, t->kind, t->name, t->arity))
            {
                xml_xslt30_raise(c, e->node, "XTSE3051", "%s is both accepted and overridden", t->name.local);
            }
        }
    }
}

/** The same for the modes, and the names of xsl:accept must match a component. */
static void x30p_check_accepted_modes(Xslt30Compiler *c, Xslt30Package *u)
{
    for (const Xslt30Mode *m = c->s->modes; m; m = m->next)
    {
        Xslt30Visibility v = XSLT30_VIS_PRIVATE;
        if (x30p_is_unnamed(m->name) || x30p_seen_mode(c->s, u, m->name, &v, NULL) != m) continue;
        for (Xslt30Expose *e = u->accepts; e; e = e->next)
        {
            if (!x30p_rank(e, XSLT30_C_MODE, m->name, 0)) continue;
            e->used = true;
            if (e->rank == 3 && x30p_accept_table(e->visibility, v) < 0)
            {
                xml_xslt30_raise(c, e->node, "XTSE3040", "the mode %s is %s in the used package and cannot be accepted as %s", m->name.local,
                                 x30p_visibilities[v], x30p_visibilities[e->visibility]);
            }
        }
    }
    for (const Xslt30Expose *e = u->accepts; e; e = e->next)
    {
        if (e->rank == 3 && !e->used) xml_xslt30_raise(c, e->node, "XTSE3030", "the used package has no component %s", e->local);
    }
}

void xml_xslt30_check_packages(Xslt30Compiler *c)
{
    const Xslt30Stylesheet *s = c->s;
    for (const Xslt30Component *k = s->first; k; k = k->next)
    {
        if (!x30p_is_named_component(k) || x30p_is_param(k)) continue;
        for (Xslt30Expose *e = k->package->exposes; e; e = e->next) if (x30p_rank(e, k->kind, k->name, k->arity)) e->used = true;
    }
    for (const Xslt30Mode *m = s->modes; m; m = m->next)
    {
        if (m->overrides) continue;
        for (Xslt30Expose *e = m->package->exposes; e; e = e->next) if (x30p_rank(e, XSLT30_C_MODE, m->name, 0)) e->used = true;
    }
    for (const Xslt30Package *p = s->top; p; p = p->next)
    {
        for (const Xslt30Expose *e = p->exposes; e; e = e->next)
        {
            if (e->rank == 3 && !e->used) xml_xslt30_raise(c, e->node, "XTSE3020", "the package has no component %s", e->local);
        }
    }
    for (Xslt30Package *u = s->top->next; u; u = u->next) x30p_check_accepted_modes(c, u);
    for (const Xslt30Package *p = s->top; p; p = p->next)
    {
        if (!p->first_used) continue;
        for (const Xslt30Mode *m = s->modes; m; m = m->next)
        {
            Xslt30Visibility v;
            int count = 0;
            if (!x30p_is_unnamed(m->name) && x30p_seen_mode(s, p, m->name, &v, &count) && count > 1)
            {
                xml_xslt30_raise(c, NULL, "XTSE3050", "the package has two modes %s", m->name.local);
            }
        }
    }
}

const Xslt30Component *xml_xslt30_original(const Xslt30Compiler *c, Xslt30ComponentKind kind, const char **code, const char **message)
{
    const Xslt30Component *k = c->component;
    if (!k || !k->overrides || k->kind != kind || !k->original)
    {
        *code = kind == XSLT30_C_VARIABLE ? "XPST0008" : kind == XSLT30_C_FUNCTION ? "XPST0017" : "XTSE0650";
        *message = "xsl:original is only in a component in xsl:override";
        return NULL;
    }
    if (k->original->visibility == XSLT30_VIS_ABSTRACT)
    {
        *code = "XTSE3075";
        *message = "xsl:original refers to an abstract component";
        return NULL;
    }
    return k->original;
}

#endif // XML_XSLT30_PACKAGE_MODULE
