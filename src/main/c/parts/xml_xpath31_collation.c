/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The collations of select3: the codepoint collation, the HTML ASCII case insensitive
   collation and the Unicode Collation Algorithm (UTS #10) with the DUCET of
   xml_xpath31_collation_tables.c and the parameters of F&O 3.1 5.3.3.

   A text is first decomposed (NFD) character by character, so every code point knows the
   bytes of the character of the source text it comes from, then canonically ordered. The
   collation elements are found by the longest contiguous contraction, extended by the
   unblocked non-starters that follow (S2.1 of UTS #10), else by the table or the implicit
   weights. Variable weighting, the case level, case first, backwards secondaries and
   numeric digits are applied to the elements, which then give a sort key or the collation
   units of the matching functions. */

#include"xml_xpath31_collation.h"
#include"xml_xpath31_collation_tables.h"
#include"xml_xpath31_normalize.h"

#ifdef XML_XPATH31_COLLATION_MODULE

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

typedef struct
{
    uint32_t cp;
    size_t start, end; // The bytes of the source character.
} Xp3CollChar;

typedef struct
{
    uint16_t w[4];   // The primary, secondary, tertiary and quaternary weights.
    bool upper;      // The case of the element, from its tertiary weight.
    size_t group;    // The character or contraction that gave the element.
} Xp3CollElem;

typedef struct
{
    size_t start, end; // The bytes of the source characters of the group.
} Xp3CollGroup;

typedef struct
{
    Xp3CollChar *ch;
    size_t nch, capch;
    Xp3CollElem *el;
    size_t nel, capel;
    Xp3CollGroup *gr;
    size_t ngr, capgr;
    bool failed;
} Xp3CollBuf;

static bool xp3_coll_grow(void **p, size_t *cap, size_t n, size_t size)
{
    if (n < *cap) return true;
    size_t cap2 = *cap ? *cap * 2 : 64;
    void *q = realloc(*p, cap2 * size);
    if (!q) return false;
    *p = q;
    *cap = cap2;
    return true;
}

static void xp3_coll_push_char(Xp3CollBuf *b, uint32_t cp, size_t start, size_t end)
{
    if (b->failed || !xp3_coll_grow((void**)&b->ch, &b->capch, b->nch, sizeof(Xp3CollChar)))
    {
        b->failed = true;
        return;
    }
    b->ch[b->nch].cp = cp;
    b->ch[b->nch].start = start;
    b->ch[b->nch].end = end;
    b->nch++;
}

static size_t xp3_coll_push_group(Xp3CollBuf *b, size_t start, size_t end)
{
    if (b->failed || !xp3_coll_grow((void**)&b->gr, &b->capgr, b->ngr, sizeof(Xp3CollGroup)))
    {
        b->failed = true;
        return 0;
    }
    b->gr[b->ngr].start = start;
    b->gr[b->ngr].end = end;
    return b->ngr++;
}

static void xp3_coll_push_elem(Xp3CollBuf *b, uint16_t p, uint16_t s, uint16_t t, uint16_t q, size_t group)
{
    if (b->failed || !xp3_coll_grow((void**)&b->el, &b->capel, b->nel, sizeof(Xp3CollElem)))
    {
        b->failed = true;
        return;
    }
    Xp3CollElem *e = &b->el[b->nel++];
    e->w[0] = p;
    e->w[1] = s;
    e->w[2] = t;
    e->w[3] = q;
    // The tertiary weights of DUCET that mark an upper case letter (UTS #10, the case
    // parameters of UTS #35).
    e->upper = t == 0x08 || t == 0x09 || t == 0x0A || t == 0x0B || t == 0x0C || t == 0x0E ||
               t == 0x11 || t == 0x12 || t == 0x1D;
    e->group = group;
}

static void xp3_coll_free(Xp3CollBuf *b)
{
    free(b->ch);
    free(b->el);
    free(b->gr);
}

/* Decode one UTF-8 character at s (before stop), returns its length, 0 for invalid UTF-8. */
static size_t xp3_coll_decode(const unsigned char *s, const unsigned char *stop, uint32_t *cp)
{
    size_t len;
    uint32_t c = s[0];
    if (c < 0x80) { *cp = c; return 1; }
    else if ((c & 0xE0) == 0xC0) { len = 2; c &= 0x1F; }
    else if ((c & 0xF0) == 0xE0) { len = 3; c &= 0x0F; }
    else if ((c & 0xF8) == 0xF0) { len = 4; c &= 0x07; }
    else return 0;
    if ((size_t)(stop - s) < len) return 0;
    for (size_t i = 1; i < len; i++)
    {
        if ((s[i] & 0xC0) != 0x80) return 0;
        c = (c << 6) | (s[i] & 0x3F);
    }
    *cp = c;
    return len;
}

/* The canonical decomposition (NFD) of the text, with the source bytes of every code point. */
static bool xp3_coll_chars(Xp3CollBuf *b, const char *s, size_t len)
{
    const unsigned char *p = (const unsigned char*)s;
    const unsigned char *stop = p + len;
    while (p < stop)
    {
        uint32_t cp;
        size_t l = xp3_coll_decode(p, stop, &cp);
        if (!l) return false;
        size_t start = (size_t)(p - (const unsigned char*)s);
        uint32_t d[XP3_NORMALIZE_MAX_CANONICAL];
        size_t n = xp3_normalize_decompose(cp, d);
        for (size_t i = 0; i < n; i++) xp3_coll_push_char(b, d[i], start, start + l);
        p += l;
    }
    if (b->failed) return false;
    // The canonical ordering: a stable sort of each run of non-starters by their class.
    for (size_t i = 1; i < b->nch; i++)
    {
        int ci = xp3_normalize_class(b->ch[i].cp);
        if (!ci) continue;
        Xp3CollChar c = b->ch[i];
        size_t j = i;
        while (j > 0 && xp3_normalize_class(b->ch[j - 1].cp) > ci)
        {
            b->ch[j] = b->ch[j - 1];
            j--;
        }
        b->ch[j] = c;
    }
    return true;
}

/* Add the raw collation element ce of the group with the variable weighting of the collation. */
static void xp3_coll_weigh(const Xp3Collation *c, Xp3CollBuf *b, uint32_t ce, size_t group, bool *after_variable)
{
    uint16_t p = (uint16_t)(ce >> 16), s = (uint16_t)((ce >> 5) & 0x1FF), t = (uint16_t)(ce & 0x1F);
    if (c->alternate == 0)
    {
        xp3_coll_push_elem(b, p, s, t, 0, group);
        return;
    }
    bool variable = p != 0 && p <= xp3_uca_variable_top[c->max_variable];
    if (variable)
    {
        // Shifted keeps the primary as the quaternary weight, blanked drops the element.
        xp3_coll_push_elem(b, 0, 0, 0, c->alternate == 1 ? p : 0, group);
        *after_variable = true;
    }
    else if ((p == 0 && s == 0 && t == 0) || (p == 0 && *after_variable))
    {
        xp3_coll_push_elem(b, 0, 0, 0, 0, group);
    }
    else
    {
        xp3_coll_push_elem(b, p, s, t, c->alternate == 1 ? 0xFFFF : 0, group);
        if (p) *after_variable = false;
    }
}

/* Whether the code points seq of n match the contraction exactly. */
static bool xp3_coll_is(const Xp3UcaContraction *k, const uint32_t *seq, size_t n)
{
    if (k->cp_len != n) return false;
    for (size_t i = 0; i < n; i++) if (k->cps[i] != seq[i]) return false;
    return true;
}

/* The collation elements of the decomposed text in b->ch. */
static bool xp3_coll_elements(const Xp3Collation *c, Xp3CollBuf *b)
{
    size_t n = b->nch;
    bool *used = (bool*)calloc(n ? n : 1, sizeof(bool));
    if (!used) return false;
    bool after_variable = false;
    uint32_t ces[XP3_UCA_MAX_ELEMENTS];
    for (size_t i = 0; i < n && !b->failed;)
    {
        if (used[i])
        {
            i++;
            continue;
        }
        uint32_t cp = b->ch[i].cp;
        if (c->numeric && xp3_uca_digit(cp) >= 0)
        {
            // A run of decimal digits is one group: the primary of 0, then the number of
            // significant digits, then the digits, so that the primaries order by value.
            size_t j = i;
            while (j < n && !used[j] && xp3_uca_digit(b->ch[j].cp) >= 0) j++;
            size_t k = i;
            while (k + 1 < j && xp3_uca_digit(b->ch[k].cp) == 0) k++;
            size_t g = xp3_coll_push_group(b, b->ch[i].start, b->ch[j - 1].end);
            xp3_uca_lookup(0x30, ces);
            uint32_t zero = ces[0] & 0xFFFF0000;
            size_t digits = j - k < 0x7AFF ? j - k : 0x7AFF;
            xp3_coll_weigh(c, b, zero | (0x20 << 5) | 0x02, g, &after_variable);
            xp3_coll_weigh(c, b, ((uint32_t)(0x8000 + digits) << 16) | (0x20 << 5) | 0x02, g, &after_variable);
            for (; k < j; k++)
            {
                size_t m = xp3_uca_lookup(b->ch[k].cp, ces);
                for (size_t x = 0; x < m; x++) xp3_coll_weigh(c, b, ces[x], g, &after_variable);
            }
            i = j;
            continue;
        }
        size_t start = b->ch[i].start, end = b->ch[i].end;
        size_t num;
        const Xp3UcaContraction *list = xp3_uca_contractions(cp, &num);
        const Xp3UcaContraction *best = NULL;
        size_t consumed = 1;
        if (list)
        {
            // The longest contraction of the contiguous code points.
            for (size_t k = 0; k < num; k++)
            {
                size_t len = list[k].cp_len;
                if (i + len > n || (best && len <= best->cp_len)) continue;
                bool ok = true;
                for (size_t m = 1; m < len && ok; m++) ok = !used[i + m] && b->ch[i + m].cp == list[k].cps[m];
                if (ok) best = &list[k];
            }
            if (best) consumed = best->cp_len;
            // Extend it with the unblocked non-starters that follow (S2.1.1-S2.1.3).
            uint32_t seq[XP3_UCA_MAX_ELEMENTS];
            size_t len = best ? best->cp_len : 1;
            if (best) memcpy(seq, best->cps, len * sizeof(uint32_t));
            else seq[0] = cp;
            int blocking = 0;
            for (size_t j = i + consumed; j < n && len < XP3_UCA_MAX_ELEMENTS; j++)
            {
                if (used[j]) continue;
                int cc = xp3_normalize_class(b->ch[j].cp);
                if (cc == 0) break;
                if (blocking < cc)
                {
                    seq[len] = b->ch[j].cp;
                    const Xp3UcaContraction *found = NULL;
                    for (size_t k = 0; k < num && !found; k++) if (xp3_coll_is(&list[k], seq, len + 1)) found = &list[k];
                    if (found)
                    {
                        best = found;
                        len++;
                        used[j] = true;
                        if (b->ch[j].start < start) start = b->ch[j].start;
                        if (b->ch[j].end > end) end = b->ch[j].end;
                        continue;
                    }
                }
                if (cc > blocking) blocking = cc;
            }
        }
        for (size_t m = 1; m < consumed; m++)
        {
            if (b->ch[i + m].start < start) start = b->ch[i + m].start;
            if (b->ch[i + m].end > end) end = b->ch[i + m].end;
        }
        size_t g = xp3_coll_push_group(b, start, end);
        if (best)
        {
            for (size_t x = 0; x < best->ce_len; x++) xp3_coll_weigh(c, b, best->ces[x], g, &after_variable);
        }
        else
        {
            size_t m = xp3_uca_lookup(cp, ces);
            for (size_t x = 0; x < m; x++) xp3_coll_weigh(c, b, ces[x], g, &after_variable);
        }
        i += consumed;
    }
    free(used);
    return !b->failed;
}

static bool xp3_coll_build(const Xp3Collation *c, Xp3CollBuf *b, const char *s, size_t len)
{
    memset(b, 0, sizeof(*b));
    if (!xp3_coll_chars(b, s, len) || !xp3_coll_elements(c, b))
    {
        xp3_coll_free(b);
        return false;
    }
    return true;
}

/* The case weight of an element on the case level, and the case bits of a tertiary weight. */
static uint16_t xp3_coll_case(const Xp3Collation *c, bool upper)
{
    if (c->case_first == 2) return upper ? 1 : 2;
    return upper ? 2 : 1;
}

static uint16_t xp3_coll_tertiary(const Xp3Collation *c, const Xp3CollElem *e)
{
    if (!c->case_first || c->case_level) return e->w[2];
    return (uint16_t)((xp3_coll_case(c, e->upper) << 5) | e->w[2]);
}

typedef struct
{
    unsigned char *k;
    size_t n, cap;
    bool failed;
} Xp3CollKey;

static void xp3_coll_put(Xp3CollKey *k, const unsigned char *bytes, size_t n)
{
    if (k->failed) return;
    if (k->n + n > k->cap)
    {
        size_t cap = k->cap ? k->cap : 64;
        while (cap < k->n + n) cap *= 2;
        unsigned char *p = (unsigned char*)realloc(k->k, cap);
        if (!p)
        {
            k->failed = true;
            return;
        }
        k->k = p;
        k->cap = cap;
    }
    memcpy(k->k + k->n, bytes, n);
    k->n += n;
}

static void xp3_coll_put16(Xp3CollKey *k, uint16_t w)
{
    unsigned char bytes[2] = { (unsigned char)(w >> 8), (unsigned char)(w & 0xFF) };
    xp3_coll_put(k, bytes, 2);
}

static void xp3_coll_lower_ascii(unsigned char *s, size_t n)
{
    for (size_t i = 0; i < n; i++) if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (unsigned char)(s[i] + 32);
}

unsigned char *xp3_collation_key(const Xp3Collation *c, const char *s, size_t len, size_t *key_len)
{
    if (c->kind != XP3_COLLATION_KIND_UCA)
    {
        // The UTF-8 bytes order like the code points.
        unsigned char *k = (unsigned char*)malloc(len ? len : 1);
        if (!k) return NULL;
        memcpy(k, s, len);
        if (c->kind == XP3_COLLATION_KIND_HTML_ASCII) xp3_coll_lower_ascii(k, len);
        *key_len = len;
        return k;
    }
    Xp3CollBuf b;
    if (!xp3_coll_build(c, &b, s, len)) return NULL;
    // The levels are separated by 0000, which is lower than every weight.
    Xp3CollKey k;
    memset(&k, 0, sizeof(k));
    for (size_t i = 0; i < b.nel; i++) if (b.el[i].w[0]) xp3_coll_put16(&k, b.el[i].w[0]);
    if (c->strength >= 2)
    {
        xp3_coll_put16(&k, 0);
        for (size_t x = 0; x < b.nel; x++)
        {
            size_t i = c->backwards ? b.nel - 1 - x : x;
            if (b.el[i].w[1]) xp3_coll_put16(&k, b.el[i].w[1]);
        }
    }
    if (c->case_level)
    {
        xp3_coll_put16(&k, 0);
        for (size_t i = 0; i < b.nel; i++) if (b.el[i].w[0]) xp3_coll_put16(&k, xp3_coll_case(c, b.el[i].upper));
    }
    if (c->strength >= 3)
    {
        xp3_coll_put16(&k, 0);
        for (size_t i = 0; i < b.nel; i++) if (b.el[i].w[2]) xp3_coll_put16(&k, xp3_coll_tertiary(c, &b.el[i]));
    }
    if (c->strength >= 4 && c->alternate == 1)
    {
        xp3_coll_put16(&k, 0);
        for (size_t i = 0; i < b.nel; i++) if (b.el[i].w[3]) xp3_coll_put16(&k, b.el[i].w[3]);
    }
    if (c->strength >= 5)
    {
        // The identical level: the code points of the NFD.
        xp3_coll_put16(&k, 0);
        for (size_t i = 0; i < b.nch; i++)
        {
            unsigned char bytes[3] = { (unsigned char)(b.ch[i].cp >> 16), (unsigned char)(b.ch[i].cp >> 8), (unsigned char)b.ch[i].cp };
            xp3_coll_put(&k, bytes, 3);
        }
    }
    xp3_coll_free(&b);
    if (k.failed || !k.k)
    {
        free(k.k);
        if (k.failed) return NULL;
        k.k = (unsigned char*)malloc(1);
        if (!k.k) return NULL;
    }
    *key_len = k.n;
    return k.k;
}

int xp3_collation_compare(const Xp3Collation *c, const char *a, size_t alen, const char *b, size_t blen)
{
    if (c->kind == XP3_COLLATION_KIND_CODEPOINT)
    {
        int r = memcmp(a, b, alen < blen ? alen : blen);
        if (!r) r = alen < blen ? -1 : alen > blen ? 1 : 0;
        return r < 0 ? -1 : r > 0 ? 1 : 0;
    }
    size_t ka_len, kb_len;
    unsigned char *ka = xp3_collation_key(c, a, alen, &ka_len);
    unsigned char *kb = xp3_collation_key(c, b, blen, &kb_len);
    int r = -2;
    if (ka && kb)
    {
        r = memcmp(ka, kb, ka_len < kb_len ? ka_len : kb_len);
        if (!r) r = ka_len < kb_len ? -1 : ka_len > kb_len ? 1 : 0;
        r = r < 0 ? -1 : r > 0 ? 1 : 0;
    }
    free(ka);
    free(kb);
    return r;
}

/* The collation units for matching: the weights of the levels of the strength. */
#define XP3_COLL_UNIT 5

static size_t xp3_coll_unit(const Xp3Collation *c, const Xp3CollElem *e, uint16_t *u)
{
    size_t n = 0;
    u[n++] = e->w[0];
    if (c->strength >= 2) u[n++] = e->w[1];
    if (c->case_level) u[n++] = e->w[0] ? xp3_coll_case(c, e->upper) : 0;
    if (c->strength >= 3) u[n++] = xp3_coll_tertiary(c, e);
    if (c->strength >= 4 && c->alternate == 1) u[n++] = e->w[3];
    return n;
}

typedef struct
{
    uint16_t w[XP3_COLL_UNIT];
    size_t group;
} Xp3CollUnit;

/* The units of b that are not ignorable at the strength of the collation, or NULL. */
static Xp3CollUnit *xp3_coll_units(const Xp3Collation *c, Xp3CollBuf *b, size_t *n)
{
    Xp3CollUnit *units = (Xp3CollUnit*)malloc((b->nel ? b->nel : 1) * sizeof(Xp3CollUnit));
    if (!units) return NULL;
    *n = 0;
    for (size_t i = 0; i < b->nel; i++)
    {
        Xp3CollUnit u;
        memset(&u, 0, sizeof(u));
        size_t m = xp3_coll_unit(c, &b->el[i], u.w);
        bool ignorable = true;
        for (size_t x = 0; x < m; x++) if (u.w[x]) ignorable = false;
        if (ignorable) continue;
        u.group = b->el[i].group;
        units[(*n)++] = u;
    }
    return units;
}

static bool xp3_coll_find_bytes(const Xp3Collation *c, const char *s, size_t slen, const char *t, size_t tlen,
                                Xp3CollationMatch match, size_t *start, size_t *end)
{
    if (tlen > slen) return false;
    bool lower = c->kind == XP3_COLLATION_KIND_HTML_ASCII;
    size_t first = match == XP3_COLLATION_ENDS_WITH ? slen - tlen : 0;
    size_t last = match == XP3_COLLATION_STARTS_WITH ? 0 : slen - tlen;
    for (size_t i = first; i <= last; i++)
    {
        bool ok = true;
        for (size_t j = 0; j < tlen && ok; j++)
        {
            unsigned char x = (unsigned char)s[i + j], y = (unsigned char)t[j];
            if (lower)
            {
                if (x >= 'A' && x <= 'Z') x = (unsigned char)(x + 32);
                if (y >= 'A' && y <= 'Z') y = (unsigned char)(y + 32);
            }
            ok = x == y;
        }
        // A match starts at a character, not in the middle of a UTF-8 sequence.
        if (ok && (i == slen || ((unsigned char)s[i] & 0xC0) != 0x80))
        {
            *start = i;
            *end = i + tlen;
            return true;
        }
    }
    return false;
}

bool xp3_collation_find(const Xp3Collation *c, const char *s, size_t slen, const char *t, size_t tlen,
                        Xp3CollationMatch match, size_t *start, size_t *end)
{
    if (c->kind != XP3_COLLATION_KIND_UCA) return xp3_coll_find_bytes(c, s, slen, t, tlen, match, start, end);
    *start = SIZE_MAX;
    Xp3CollBuf sb, tb;
    if (!xp3_coll_build(c, &sb, s, slen)) return false;
    if (!xp3_coll_build(c, &tb, t, tlen))
    {
        xp3_coll_free(&sb);
        return false;
    }
    size_t ns = 0, nt = 0;
    Xp3CollUnit *su = xp3_coll_units(c, &sb, &ns);
    Xp3CollUnit *tu = xp3_coll_units(c, &tb, &nt);
    bool found = false;
    if (su && tu)
    {
        *start = 0;
        if (nt == 0)
        {
            // Only ignorable units: an empty match at the start (at the end for ends-with).
            *start = *end = match == XP3_COLLATION_ENDS_WITH ? slen : 0;
            found = true;
        }
        else if (nt <= ns)
        {
            size_t first = match == XP3_COLLATION_ENDS_WITH ? ns - nt : 0;
            size_t last = match == XP3_COLLATION_STARTS_WITH ? 0 : ns - nt;
            for (size_t k = first; k <= last && !found; k++)
            {
                // The match covers whole groups: no contraction or expansion is split.
                if (k > 0 && su[k - 1].group == su[k].group) continue;
                if (k + nt < ns && su[k + nt].group == su[k + nt - 1].group) continue;
                bool ok = true;
                for (size_t x = 0; x < nt && ok; x++) ok = !memcmp(su[k + x].w, tu[x].w, sizeof(su[k + x].w));
                if (!ok) continue;
                size_t a = SIZE_MAX, z = 0;
                for (size_t x = 0; x < nt; x++)
                {
                    const Xp3CollGroup *g = &sb.gr[su[k + x].group];
                    if (g->start < a) a = g->start;
                    if (g->end > z) z = g->end;
                }
                *start = a;
                *end = z;
                found = true;
            }
        }
    }
    free(su);
    free(tu);
    xp3_coll_free(&sb);
    xp3_coll_free(&tb);
    return found;
}

#undef XP3_COLL_UNIT

/* Whether the language tag is collated by the root collation without a tailoring. */
static bool xp3_coll_root_language(const char *lang, size_t n)
{
    if (n == 0) return true;
    if ((n == 2 && !strncmp(lang, "en", 2)) || (n > 2 && !strncmp(lang, "en-", 3))) return true;
    if ((n == 3 && !strncmp(lang, "und", 3)) || (n == 4 && !strncmp(lang, "root", 4))) return true;
    return false;
}

static bool xp3_coll_value(const char *v, size_t n, const char *s)
{
    return strlen(s) == n && !strncmp(v, s, n);
}

bool xp3_collation_parse(const char *uri, Xp3Collation *out, char *error, size_t error_size)
{
    memset(out, 0, sizeof(*out));
    out->strength = 3;
    out->max_variable = 1;
    out->case_first = 0;
    if (!strcmp(uri, XP3_COLLATION_CODEPOINT))
    {
        out->kind = XP3_COLLATION_KIND_CODEPOINT;
        return true;
    }
    if (!strcmp(uri, XP3_COLLATION_HTML_ASCII))
    {
        out->kind = XP3_COLLATION_KIND_HTML_ASCII;
        return true;
    }
    size_t base = strlen(XP3_COLLATION_UCA);
    if (strncmp(uri, XP3_COLLATION_UCA, base) || (uri[base] && uri[base] != '?'))
    {
        snprintf(error, error_size, "select3 does not support the collation %s", uri);
        return false;
    }
    out->kind = XP3_COLLATION_KIND_UCA;
    const char *q = uri[base] ? uri + base + 1 : uri + base;
    // The first pass finds fallback, which decides what an unsupported parameter is.
    bool fallback = true;
    for (int pass = 0; pass < 2; pass++)
    {
        const char *p = q;
        while (*p)
        {
            const char *semi = strchr(p, ';');
            size_t len = semi ? (size_t)(semi - p) : strlen(p);
            const char *eq = (const char*)memchr(p, '=', len);
            size_t klen = eq ? (size_t)(eq - p) : len;
            const char *v = eq ? eq + 1 : p + len;
            size_t vlen = eq ? len - klen - 1 : 0;
            bool ok = true;
            if (pass == 0)
            {
                if (xp3_coll_value(p, klen, "fallback"))
                {
                    if (xp3_coll_value(v, vlen, "no")) fallback = false;
                    else if (!xp3_coll_value(v, vlen, "yes")) ok = false;
                }
            }
            else if (xp3_coll_value(p, klen, "fallback"))
            {
                ok = xp3_coll_value(v, vlen, "no") || xp3_coll_value(v, vlen, "yes");
            }
            else if (xp3_coll_value(p, klen, "lang"))
            {
                ok = xp3_coll_root_language(v, vlen);
            }
            else if (xp3_coll_value(p, klen, "version"))
            {
                ok = xp3_coll_value(v, vlen, xp3_uca_version);
            }
            else if (xp3_coll_value(p, klen, "strength"))
            {
                static const char *names[] = { "primary", "secondary", "tertiary", "quaternary", "identical" };
                ok = false;
                for (int i = 0; i < 5 && !ok; i++)
                {
                    char digit[2] = { (char)('1' + i), 0 };
                    if (xp3_coll_value(v, vlen, names[i]) || xp3_coll_value(v, vlen, digit))
                    {
                        out->strength = i + 1;
                        ok = true;
                    }
                }
            }
            else if (xp3_coll_value(p, klen, "maxVariable"))
            {
                static const char *names[] = { "space", "punct", "symbol", "currency" };
                ok = false;
                for (int i = 0; i < 4 && !ok; i++)
                {
                    if (xp3_coll_value(v, vlen, names[i]))
                    {
                        out->max_variable = i;
                        ok = true;
                    }
                }
            }
            else if (xp3_coll_value(p, klen, "alternate"))
            {
                if (xp3_coll_value(v, vlen, "non-ignorable")) out->alternate = 0;
                else if (xp3_coll_value(v, vlen, "shifted")) out->alternate = 1;
                else if (xp3_coll_value(v, vlen, "blanked")) out->alternate = 2;
                else ok = false;
            }
            else if (xp3_coll_value(p, klen, "caseFirst"))
            {
                if (xp3_coll_value(v, vlen, "lower")) out->case_first = 1;
                else if (xp3_coll_value(v, vlen, "upper")) out->case_first = 2;
                else ok = false;
            }
            else if (xp3_coll_value(p, klen, "backwards") || xp3_coll_value(p, klen, "caseLevel") ||
                     xp3_coll_value(p, klen, "numeric") || xp3_coll_value(p, klen, "normalization"))
            {
                bool yes = xp3_coll_value(v, vlen, "yes");
                if (!yes && !xp3_coll_value(v, vlen, "no")) ok = false;
                else if (xp3_coll_value(p, klen, "backwards")) out->backwards = yes;
                else if (xp3_coll_value(p, klen, "caseLevel")) out->case_level = yes;
                else if (xp3_coll_value(p, klen, "numeric")) out->numeric = yes;
                // The text is always normalized (NFD), normalization=no gives the same result.
            }
            else if (xp3_coll_value(p, klen, "reorder"))
            {
                // Only the default order of the script groups.
                ok = vlen == 0 || xp3_coll_value(v, vlen, "default");
            }
            else
            {
                ok = false;
            }
            if (!ok && (pass == 0 || !fallback))
            {
                snprintf(error, error_size, "select3 does not support %.*s in the collation %s", (int)len, p, uri);
                return false;
            }
            p += len;
            if (*p == ';') p++;
        }
    }
    return true;
}

#endif // XML_XPATH31_COLLATION_MODULE
