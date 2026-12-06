/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The regular expressions of XPath 3.1, see xml_xpath31_regex.h. */

#include"xml_xpath31_regex.h"
#include"xml_xpath31_case.h"
#include"xml_unicode.h"
#include"xml_chars.h"

#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XPATH31_REGEX_MODULE

// The largest program, a counted repetition is compiled into copies of its operand.
#define XP3_RE_MAX_PROGRAM 1000000
// A larger count of a quantifier {n,m} is a counted loop instead of copies of the operand.
#define XP3_RE_MAX_COPIES 16
// Counts above this are taken as this, no string is that long.
#define XP3_RE_HUGE_COUNT 1000000000000000L

// Memory //////////////////////////////////////////////////////////////////////////////

/* The sets, nodes and strings of a compiled expression live in blocks that are freed
   together with it. */
typedef struct Xp3ReBlock
{
    struct Xp3ReBlock *next;
} Xp3ReBlock;

// Character sets ///////////////////////////////////////////////////////////////////////

typedef enum
{
    XP3_RE_ITEM_RANGE,    // lo..hi
    XP3_RE_ITEM_SPACE,    // \s
    XP3_RE_ITEM_INITNAME, // \i
    XP3_RE_ITEM_NAMECHAR, // \c
    XP3_RE_ITEM_DIGIT,    // \d
    XP3_RE_ITEM_WORD,     // \w
    XP3_RE_ITEM_CATEGORY, // \p{Lu}, cat is the index in xp3_re_categories.
    XP3_RE_ITEM_BLOCK,    // \p{IsBasicLatin}
} Xp3ReItemKind;

typedef struct
{
    int kind;
    bool neg;            // \S \I \C \D \W \P{..}
    uint32_t lo, hi;
    int cat;
    const char *block;
} Xp3ReItem;

/* [items] or [^items], with an optional subtraction -[sub]. */
typedef struct Xp3ReSet
{
    bool neg;
    Xp3ReItem *items;
    size_t n, cap;
    struct Xp3ReSet *sub;
} Xp3ReSet;

typedef int (*Xp3ReCatFunc)(int code);

typedef struct
{
    const char *name;
    Xp3ReCatFunc fn;   // NULL for Cn, which xml_unicode does not have.
} Xp3ReCategory;

static const Xp3ReCategory xp3_re_categories[] =
{
    { "L", xml_ucs_is_cat_l }, { "Lu", xml_ucs_is_cat_lu }, { "Ll", xml_ucs_is_cat_ll },
    { "Lt", xml_ucs_is_cat_lt }, { "Lm", xml_ucs_is_cat_lm }, { "Lo", xml_ucs_is_cat_lo },
    { "M", xml_ucs_is_cat_m }, { "Mn", xml_ucs_is_cat_mn }, { "Mc", xml_ucs_is_cat_mc },
    { "Me", xml_ucs_is_cat_me }, { "N", xml_ucs_is_cat_n }, { "Nd", xml_ucs_is_cat_nd },
    { "Nl", xml_ucs_is_cat_nl }, { "No", xml_ucs_is_cat_no }, { "P", xml_ucs_is_cat_p },
    { "Pc", xml_ucs_is_cat_pc }, { "Pd", xml_ucs_is_cat_pd }, { "Ps", xml_ucs_is_cat_ps },
    { "Pe", xml_ucs_is_cat_pe }, { "Pi", xml_ucs_is_cat_pi }, { "Pf", xml_ucs_is_cat_pf },
    { "Po", xml_ucs_is_cat_po }, { "Z", xml_ucs_is_cat_z }, { "Zs", xml_ucs_is_cat_zs },
    { "Zl", xml_ucs_is_cat_zl }, { "Zp", xml_ucs_is_cat_zp }, { "S", xml_ucs_is_cat_s },
    { "Sm", xml_ucs_is_cat_sm }, { "Sc", xml_ucs_is_cat_sc }, { "Sk", xml_ucs_is_cat_sk },
    { "So", xml_ucs_is_cat_so }, { "C", xml_ucs_is_cat_c }, { "Cc", xml_ucs_is_cat_cc },
    { "Cf", xml_ucs_is_cat_cf }, { "Co", xml_ucs_is_cat_co }, { "Cn", NULL },
};

#define XP3_RE_CAT_C 31
#define XP3_RE_CAT_CN 35

// The program ///////////////////////////////////////////////////////////////////////////

typedef enum
{
    XP3_RE_CHAR,      // The character cp, with fold also its case variants alts.
    XP3_RE_SET,       // A character of set, with fold also when a case variant is.
    XP3_RE_ANY,       // . any character, except newline and carriage return unless x (dot all).
    XP3_RE_BOL,       // ^, x for multi line.
    XP3_RE_EOL,       // $, x for multi line.
    XP3_RE_SPLIT,     // Try x, then y.
    XP3_RE_JMP,       // Continue at x.
    XP3_RE_SAVE,      // The position into the group slot x.
    XP3_RE_BACKREF,   // The text of group x, with fold case insensitive.
    XP3_RE_MARK,      // The position into the loop register x.
    XP3_RE_LOOPCHK,   // An iteration of a loop that matched nothing leaves the loop, to y.
    XP3_RE_CNTZERO,   // The counter of register x to 0.
    XP3_RE_CNTINC,    // Add one to the counter of register x.
    XP3_RE_CNTLOOP,   // A counted loop of register x: below min (cp) continue, at max (y,
                      // -1 for none) leave to the end (alts index 0 holds it), else split.
    XP3_RE_MATCH,
} Xp3ReOp;

typedef struct
{
    int op;
    int x, y;
    long min, max, end;  // XP3_RE_CNTLOOP
    bool greedy;         // XP3_RE_CNTLOOP
    bool fold;
    uint32_t cp;
    uint32_t *alts;
    int num_alts;
    Xp3ReSet *set;
} Xp3ReInst;

struct Xp3Regex
{
    Xp3ReBlock *blocks;
    Xp3ReInst *prog;
    size_t num_prog, cap_prog;
    size_t num_groups;   // Capturing groups, without group 0.
    size_t *group_parent; // The enclosing capturing group of each group, 0 for none.
    size_t num_regs;     // Loop registers.
    int mode;
    bool anchored;       // Starts with ^ without the flag m, only a match at the start.
    // The state of the matcher, kept between the calls.
    long *slots;
    long *regs;
    struct Xp3ReEntry *stack;
    size_t stack_cap;
};

// The tree //////////////////////////////////////////////////////////////////////////////

typedef enum
{
    XP3_RE_N_EMPTY,
    XP3_RE_N_CHAR,
    XP3_RE_N_SET,
    XP3_RE_N_ANY,
    XP3_RE_N_BOL,
    XP3_RE_N_EOL,
    XP3_RE_N_CAT,
    XP3_RE_N_ALT,
    XP3_RE_N_GROUP,    // group is the number of a capturing group, 0 for (?:...).
    XP3_RE_N_REPEAT,   // min, max (-1 for no limit), greedy.
    XP3_RE_N_BACKREF,
} Xp3ReNodeKind;

typedef struct Xp3ReNode
{
    int kind;
    uint32_t cp;
    Xp3ReSet *set;
    int group;
    long min, max;
    bool greedy;
    struct Xp3ReNode **kids;
    size_t n, cap;
} Xp3ReNode;

typedef struct
{
    Xp3Regex *re;
    const char *p;       // The pattern, after the removal of whitespace of the flag x.
    size_t pos, len;
    int mode;
    bool fold, dotall, multiline;
    size_t groups_opened;
    bool *group_closed;  // By group number, the groups closed so far.
    size_t cap_closed;
    Xp3RegexStatus status;
    char *error;
    size_t error_size;
    size_t loop_regs;
    size_t current_group; // The innermost capturing group being parsed.
} Xp3ReParser;

static void *xp3_re_alloc(Xp3Regex *re, size_t size)
{
    Xp3ReBlock *b = (Xp3ReBlock*)calloc(1, sizeof(Xp3ReBlock) + 16 + size);
    if (!b) return NULL;
    b->next = re->blocks;
    re->blocks = b;
    return (char*)b + ((sizeof(Xp3ReBlock) + 15) & ~(size_t)15);
}

static bool xp3_re_fail(Xp3ReParser *ps, Xp3RegexStatus status, const char *fmt, const char *arg)
{
    if (ps->status != XP3_RE_OK) return false;
    ps->status = status;
    if (ps->error && ps->error_size)
    {
        char msg[200];
        snprintf(msg, sizeof(msg), fmt, arg ? arg : "");
        snprintf(ps->error, ps->error_size, "%s at offset %zu", msg, ps->pos);
    }
    return false;
}

static Xp3ReNode *xp3_re_node(Xp3ReParser *ps, int kind)
{
    Xp3ReNode *n = (Xp3ReNode*)xp3_re_alloc(ps->re, sizeof(Xp3ReNode));
    if (!n)
    {
        xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
        return NULL;
    }
    n->kind = kind;
    return n;
}

static bool xp3_re_add_kid(Xp3ReParser *ps, Xp3ReNode *n, Xp3ReNode *kid)
{
    if (n->n == n->cap)
    {
        size_t cap = n->cap ? n->cap * 2 : 4;
        Xp3ReNode **kids = (Xp3ReNode**)xp3_re_alloc(ps->re, cap * sizeof(Xp3ReNode*));
        if (!kids) return xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
        if (n->n) memcpy(kids, n->kids, n->n * sizeof(Xp3ReNode*));
        n->kids = kids;
        n->cap = cap;
    }
    n->kids[n->n++] = kid;
    return true;
}

static Xp3ReSet *xp3_re_new_set(Xp3ReParser *ps)
{
    Xp3ReSet *s = (Xp3ReSet*)xp3_re_alloc(ps->re, sizeof(Xp3ReSet));
    if (!s) xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
    return s;
}

static Xp3ReItem *xp3_re_add_item(Xp3ReParser *ps, Xp3ReSet *s, int kind)
{
    if (s->n == s->cap)
    {
        size_t cap = s->cap ? s->cap * 2 : 4;
        Xp3ReItem *items = (Xp3ReItem*)xp3_re_alloc(ps->re, cap * sizeof(Xp3ReItem));
        if (!items)
        {
            xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
            return NULL;
        }
        if (s->n) memcpy(items, s->items, s->n * sizeof(Xp3ReItem));
        s->items = items;
        s->cap = cap;
    }
    Xp3ReItem *it = &s->items[s->n++];
    memset(it, 0, sizeof(*it));
    it->kind = kind;
    return it;
}

// UTF-8 /////////////////////////////////////////////////////////////////////////////////

/** Decode the character at p (before stop), return its length. An invalid byte is taken
    as the character of its value. */
static size_t xp3_re_decode(const char *p, const char *stop, uint32_t *cp)
{
    const unsigned char *u = (const unsigned char*)p;
    size_t avail = (size_t)(stop - p);
    if (u[0] < 0x80 || avail < 2)
    {
        *cp = u[0];
        return 1;
    }
    if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80)
    {
        *cp = ((uint32_t)(u[0] & 0x1F) << 6) | (u[1] & 0x3F);
        return 2;
    }
    if ((u[0] & 0xF0) == 0xE0 && avail >= 3 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80)
    {
        *cp = ((uint32_t)(u[0] & 0x0F) << 12) | ((uint32_t)(u[1] & 0x3F) << 6) | (u[2] & 0x3F);
        return 3;
    }
    if ((u[0] & 0xF8) == 0xF0 && avail >= 4 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80 && (u[3] & 0xC0) == 0x80)
    {
        *cp = ((uint32_t)(u[0] & 0x07) << 18) | ((uint32_t)(u[1] & 0x3F) << 12) | ((uint32_t)(u[2] & 0x3F) << 6) | (u[3] & 0x3F);
        return 4;
    }
    *cp = u[0];
    return 1;
}

// Matching a character //////////////////////////////////////////////////////////////////

/** NameStartChar of XML 1.0 fifth edition, \i of XPath 3.1. */
static bool xp3_re_name_start(uint32_t c)
{
    return c == ':' || (c >= 'A' && c <= 'Z') || c == '_' || (c >= 'a' && c <= 'z') ||
        (c >= 0xC0 && c <= 0xD6) || (c >= 0xD8 && c <= 0xF6) || (c >= 0xF8 && c <= 0x2FF) ||
        (c >= 0x370 && c <= 0x37D) || (c >= 0x37F && c <= 0x1FFF) || (c >= 0x200C && c <= 0x200D) ||
        (c >= 0x2070 && c <= 0x218F) || (c >= 0x2C00 && c <= 0x2FEF) || (c >= 0x3001 && c <= 0xD7FF) ||
        (c >= 0xF900 && c <= 0xFDCF) || (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
}

/** NameChar of XML 1.0 fifth edition, \c of XPath 3.1. */
static bool xp3_re_name_char(uint32_t c)
{
    return xp3_re_name_start(c) || c == '-' || c == '.' || (c >= '0' && c <= '9') || c == 0xB7 ||
        (c >= 0x300 && c <= 0x36F) || (c >= 0x203F && c <= 0x2040);
}

static bool xp3_re_category(int cat, uint32_t c, int mode)
{
    int code = (int)c;
    if (cat == XP3_RE_CAT_CN || (cat == XP3_RE_CAT_C && mode != XP3_RE_XSD))
    {
        // Cn, the code points not assigned in xml_unicode, which libxml2 leaves empty.
        if (mode == XP3_RE_XSD) return false;
        bool assigned = xml_ucs_is_cat_l(code) || xml_ucs_is_cat_m(code) || xml_ucs_is_cat_n(code) ||
            xml_ucs_is_cat_p(code) || xml_ucs_is_cat_z(code) || xml_ucs_is_cat_s(code) ||
            xml_ucs_is_cat_cc(code) || xml_ucs_is_cat_cf(code) || xml_ucs_is_cat_co(code) ||
            (c >= 0xD800 && c <= 0xDFFF);
        if (cat == XP3_RE_CAT_CN) return !assigned;
        return !assigned || xml_ucs_is_cat_c(code);
    }
    return xp3_re_categories[cat].fn(code) != 0;
}

static bool xp3_re_item_matches(const Xp3ReItem *it, uint32_t c, int mode)
{
    bool r = false;
    int code = (int)c;
    switch (it->kind)
    {
    case XP3_RE_ITEM_RANGE: r = c >= it->lo && c <= it->hi; break;
    case XP3_RE_ITEM_SPACE: r = c == ' ' || c == '\t' || c == '\n' || c == '\r'; break;
    case XP3_RE_ITEM_INITNAME:
        if (mode == XP3_RE_XSD) r = xml_char_is_letter(code) || c == '_' || c == ':';
        else r = xp3_re_name_start(c);
        break;
    case XP3_RE_ITEM_NAMECHAR:
        if (mode == XP3_RE_XSD)
        {
            r = xml_char_is_letter(code) || xml_char_is_digit(code) || c == '.' || c == '-' || c == '_' ||
                c == ':' || xml_char_is_combining(code) || xml_char_is_extender(code);
        }
        else r = xp3_re_name_char(c);
        break;
    case XP3_RE_ITEM_DIGIT: r = xml_ucs_is_cat_nd(code) != 0; break;
    case XP3_RE_ITEM_WORD:
        // [#x0000-#x10FFFF]-[\p{P}\p{Z}\p{C}]
        r = !(xml_ucs_is_cat_p(code) || xml_ucs_is_cat_z(code) || xp3_re_category(XP3_RE_CAT_C, c, mode));
        break;
    case XP3_RE_ITEM_CATEGORY: r = xp3_re_category(it->cat, c, mode); break;
    case XP3_RE_ITEM_BLOCK: r = xml_ucs_is_block(code, it->block) == 1; break;
    }
    return it->neg ? !r : r;
}

/** Whether c is in the set. With the flag i (fold) a character or a range of the set also
    takes the case variants of c, but a category like \p{Lu} does not, and a negated set
    [^Q] is the negation of that: q is not in [^Q]. */
static bool xp3_re_set_matches(const Xp3ReSet *s, uint32_t c, bool fold, int mode)
{
    uint32_t v[8];
    size_t nv = fold ? xp3_case_variants(c, v, 8) : 0;
    bool in = false;
    for (size_t i = 0; i < s->n && !in; i++)
    {
        const Xp3ReItem *it = &s->items[i];
        in = xp3_re_item_matches(it, c, mode);
        if (it->kind == XP3_RE_ITEM_RANGE)
        {
            for (size_t k = 0; k < nv && !in; k++) in = xp3_re_item_matches(it, v[k], mode);
        }
    }
    if (s->neg) in = !in;
    if (in && s->sub && xp3_re_set_matches(s->sub, c, fold, mode)) in = false;
    return in;
}

static bool xp3_re_same_char(uint32_t a, uint32_t b, bool fold)
{
    if (a == b) return true;
    if (!fold) return false;
    uint32_t v[8];
    size_t n = xp3_case_variants(a, v, 8);
    for (size_t i = 0; i < n; i++) if (v[i] == b) return true;
    return false;
}

// Parsing ///////////////////////////////////////////////////////////////////////////////

static int xp3_re_peek(Xp3ReParser *ps)
{
    return ps->pos < ps->len ? (unsigned char)ps->p[ps->pos] : -1;
}

static uint32_t xp3_re_next_char(Xp3ReParser *ps)
{
    uint32_t cp;
    ps->pos += xp3_re_decode(ps->p + ps->pos, ps->p + ps->len, &cp);
    return cp;
}

static Xp3ReNode *xp3_re_parse_alt(Xp3ReParser *ps);

/** \p{..} or \P{..} after the p or P, into the item. */
static bool xp3_re_parse_property(Xp3ReParser *ps, Xp3ReItem *it)
{
    if (xp3_re_peek(ps) != '{') return xp3_re_fail(ps, XP3_RE_SYNTAX, "expected { after \\p%s", NULL);
    ps->pos++;
    size_t start = ps->pos;
    while (ps->pos < ps->len && ps->p[ps->pos] != '}') ps->pos++;
    if (ps->pos >= ps->len) return xp3_re_fail(ps, XP3_RE_SYNTAX, "missing } after \\p{%s", NULL);
    size_t n = ps->pos - start;
    ps->pos++;
    char name[128];
    if (n == 0 || n >= sizeof(name)) return xp3_re_fail(ps, XP3_RE_SYNTAX, "invalid character property%s", NULL);
    memcpy(name, ps->p + start, n);
    name[n] = 0;
    if (n > 2 && name[0] == 'I' && name[1] == 's')
    {
        for (size_t i = 2; i < n; i++)
        {
            char ch = name[i];
            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-'))
            {
                return xp3_re_fail(ps, XP3_RE_SYNTAX, "invalid block name %s", name);
            }
        }
        if (xml_ucs_is_block(0, name + 2) < 0) return xp3_re_fail(ps, XP3_RE_SYNTAX, "unknown block %s", name);
        char *copy = (char*)xp3_re_alloc(ps->re, n - 1);
        if (!copy) return xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
        memcpy(copy, name + 2, n - 1);
        it->kind = XP3_RE_ITEM_BLOCK;
        it->block = copy;
        return true;
    }
    for (size_t i = 0; i < sizeof(xp3_re_categories) / sizeof(xp3_re_categories[0]); i++)
    {
        if (!strcmp(xp3_re_categories[i].name, name))
        {
            it->kind = XP3_RE_ITEM_CATEGORY;
            it->cat = (int)i;
            return true;
        }
    }
    return xp3_re_fail(ps, XP3_RE_SYNTAX, "unknown character category %s", name);
}

/** The escape after a backslash, as a single character (*single set, returns true) or as
    an item of a set (*single false). Back references are handled by the caller. */
static bool xp3_re_parse_escape(Xp3ReParser *ps, bool *single, uint32_t *cp, Xp3ReItem *it)
{
    int c = xp3_re_peek(ps);
    if (c < 0) return xp3_re_fail(ps, XP3_RE_SYNTAX, "the expression ends with a \\%s", NULL);
    ps->pos++;
    *single = true;
    switch (c)
    {
    case 'n': *cp = '\n'; return true;
    case 'r': *cp = '\r'; return true;
    case 't': *cp = '\t'; return true;
    case '\\': case '|': case '.': case '?': case '*': case '+': case '(': case ')':
    case '{': case '}': case '-': case '[': case ']': case '^':
        *cp = (uint32_t)c;
        return true;
    case '$':
        if (ps->mode == XP3_RE_XSD) break;
        *cp = '$';
        return true;
    }
    *single = false;
    memset(it, 0, sizeof(*it));
    switch (c)
    {
    case 's': case 'S': it->kind = XP3_RE_ITEM_SPACE; break;
    case 'i': case 'I': it->kind = XP3_RE_ITEM_INITNAME; break;
    case 'c': case 'C': it->kind = XP3_RE_ITEM_NAMECHAR; break;
    case 'd': case 'D': it->kind = XP3_RE_ITEM_DIGIT; break;
    case 'w': case 'W': it->kind = XP3_RE_ITEM_WORD; break;
    case 'p': case 'P':
        if (!xp3_re_parse_property(ps, it)) return false;
        break;
    default:
    {
        char s[2] = { (char)c, 0 };
        ps->pos--;
        return xp3_re_fail(ps, XP3_RE_SYNTAX, "invalid escape \\%s", s);
    }
    }
    it->neg = c >= 'A' && c <= 'Z';
    return true;
}

/** A character of a range in a set, an ordinary character or a single character escape. */
static bool xp3_re_parse_range_char(Xp3ReParser *ps, uint32_t *cp)
{
    int c = xp3_re_peek(ps);
    if (c < 0) return xp3_re_fail(ps, XP3_RE_SYNTAX, "missing ] of a character class%s", NULL);
    if (c == '[' || c == ']') return xp3_re_fail(ps, XP3_RE_SYNTAX, "invalid character range%s", NULL);
    if (c != '\\')
    {
        *cp = xp3_re_next_char(ps);
        return true;
    }
    ps->pos++;
    bool single;
    Xp3ReItem it;
    if (!xp3_re_parse_escape(ps, &single, cp, &it)) return false;
    if (!single) return xp3_re_fail(ps, XP3_RE_SYNTAX, "a multi character escape cannot be the end of a range%s", NULL);
    return true;
}

/** [...] after the [, up to and with the ]. */
static Xp3ReSet *xp3_re_parse_class(Xp3ReParser *ps)
{
    Xp3ReSet *set = xp3_re_new_set(ps);
    if (!set) return NULL;
    if (xp3_re_peek(ps) == '^')
    {
        set->neg = true;
        ps->pos++;
    }
    bool first = true;
    for (;;)
    {
        int c = xp3_re_peek(ps);
        if (c < 0)
        {
            xp3_re_fail(ps, XP3_RE_SYNTAX, "missing ] of a character class%s", NULL);
            return NULL;
        }
        if (c == ']')
        {
            if (first)
            {
                xp3_re_fail(ps, XP3_RE_SYNTAX, "empty character class%s", NULL);
                return NULL;
            }
            ps->pos++;
            return set;
        }
        if (c == '-' && ps->pos + 1 < ps->len && ps->p[ps->pos + 1] == '[')
        {
            // A subtraction [a-z-[aeiou]], the last part of the class.
            if (first)
            {
                xp3_re_fail(ps, XP3_RE_SYNTAX, "a subtraction needs a class before it%s", NULL);
                return NULL;
            }
            ps->pos += 2;
            set->sub = xp3_re_parse_class(ps);
            if (!set->sub) return NULL;
            if (xp3_re_peek(ps) != ']')
            {
                xp3_re_fail(ps, XP3_RE_SYNTAX, "a subtraction must end the character class%s", NULL);
                return NULL;
            }
            ps->pos++;
            return set;
        }
        if (c == '[')
        {
            xp3_re_fail(ps, XP3_RE_SYNTAX, "[ must be escaped in a character class%s", NULL);
            return NULL;
        }
        // XSD 1.1 (and XPath): a - that does not make a range is an ordinary character,
        // [a-a-x-x] is a, - and x.
        uint32_t lo;
        if (c == '\\')
        {
            ps->pos++;
            bool single;
            Xp3ReItem it;
            if (!xp3_re_parse_escape(ps, &single, &lo, &it)) return NULL;
            if (!single)
            {
                Xp3ReItem *add = xp3_re_add_item(ps, set, it.kind);
                if (!add) return NULL;
                *add = it;
                first = false;
                continue;
            }
        }
        else
        {
            // Two unescaped - in a row only before a subtraction, [x--[a]] is x and - without
            // a, but [a--] and [a--b] are errors (QT3 cbcl-matches-005, re00071).
            if (c == '-' && !first && ps->pos + 1 < ps->len && ps->p[ps->pos + 1] == '-'
                && !(ps->pos + 2 < ps->len && ps->p[ps->pos + 2] == '['))
            {
                xp3_re_fail(ps, XP3_RE_SYNTAX, "-- must be followed by [ in a character class%s", NULL);
                return NULL;
            }
            lo = xp3_re_next_char(ps);
        }
        first = false;
        uint32_t hi = lo;
        // An unescaped - does not end a range (XSD 1.0 XmlChar), [\---[a]] is \-, - and -[a].
        if (xp3_re_peek(ps) == '-' && ps->pos + 1 < ps->len && ps->p[ps->pos + 1] != '[' && ps->p[ps->pos + 1] != ']'
            && ps->p[ps->pos + 1] != '-')
        {
            ps->pos++;
            if (!xp3_re_parse_range_char(ps, &hi)) return NULL;
            if (hi < lo)
            {
                xp3_re_fail(ps, XP3_RE_SYNTAX, "the range ends before it starts%s", NULL);
                return NULL;
            }
        }
        Xp3ReItem *add = xp3_re_add_item(ps, set, XP3_RE_ITEM_RANGE);
        if (!add) return NULL;
        add->lo = lo;
        add->hi = hi;
    }
}

static bool xp3_re_parse_number(Xp3ReParser *ps, long *out)
{
    int c = xp3_re_peek(ps);
    if (c < '0' || c > '9') return xp3_re_fail(ps, XP3_RE_SYNTAX, "expected a number in a quantifier%s", NULL);
    long v = 0;
    while ((c = xp3_re_peek(ps)) >= '0' && c <= '9')
    {
        if (v < XP3_RE_HUGE_COUNT) v = v * 10 + (c - '0');
        if (v > XP3_RE_HUGE_COUNT) v = XP3_RE_HUGE_COUNT;
        ps->pos++;
    }
    *out = v;
    return true;
}

/** An atom with its quantifier. */
static Xp3ReNode *xp3_re_parse_piece(Xp3ReParser *ps)
{
    int c = xp3_re_peek(ps);
    Xp3ReNode *atom = NULL;
    bool xsd = ps->mode == XP3_RE_XSD;
    if (c == '(')
    {
        ps->pos++;
        int group = 0;
        if (!xsd && ps->pos + 1 < ps->len && ps->p[ps->pos] == '?' && ps->p[ps->pos + 1] == ':') ps->pos += 2;
        else
        {
            group = (int)++ps->groups_opened;
            if ((size_t)group >= ps->cap_closed)
            {
                size_t cap = ps->cap_closed ? ps->cap_closed * 2 : 16;
                while ((size_t)group >= cap) cap *= 2;
                bool *closed = (bool*)calloc(cap, sizeof(bool));
                if (!closed)
                {
                    xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
                    return NULL;
                }
                size_t *parents = (size_t*)realloc(ps->re->group_parent, cap * sizeof(size_t));
                if (!parents)
                {
                    free(closed);
                    xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
                    return NULL;
                }
                if (ps->cap_closed) memcpy(closed, ps->group_closed, ps->cap_closed * sizeof(bool));
                free(ps->group_closed);
                ps->group_closed = closed;
                ps->re->group_parent = parents;
                ps->cap_closed = cap;
            }
            ps->re->group_parent[group] = ps->current_group;
        }
        size_t outer = ps->current_group;
        if (group) ps->current_group = (size_t)group;
        Xp3ReNode *inner = xp3_re_parse_alt(ps);
        ps->current_group = outer;
        if (!inner) return NULL;
        if (xp3_re_peek(ps) != ')')
        {
            xp3_re_fail(ps, XP3_RE_SYNTAX, "missing )%s", NULL);
            return NULL;
        }
        ps->pos++;
        if (group) ps->group_closed[group] = true;
        atom = xp3_re_node(ps, XP3_RE_N_GROUP);
        if (!atom || !xp3_re_add_kid(ps, atom, inner)) return NULL;
        atom->group = group;
    }
    else if (c == '[')
    {
        ps->pos++;
        atom = xp3_re_node(ps, XP3_RE_N_SET);
        if (!atom) return NULL;
        atom->set = xp3_re_parse_class(ps);
        if (!atom->set) return NULL;
    }
    else if (c == '.')
    {
        ps->pos++;
        atom = xp3_re_node(ps, XP3_RE_N_ANY);
    }
    else if (!xsd && (c == '^' || c == '$'))
    {
        ps->pos++;
        atom = xp3_re_node(ps, c == '^' ? XP3_RE_N_BOL : XP3_RE_N_EOL);
    }
    else if (c == '\\')
    {
        ps->pos++;
        int d = xp3_re_peek(ps);
        if (!xsd && d >= '1' && d <= '9')
        {
            // A back reference: more digits belong to it while the group they give has
            // been opened before it.
            long n = d - '0';
            ps->pos++;
            while ((d = xp3_re_peek(ps)) >= '0' && d <= '9' && (size_t)(n * 10 + (d - '0')) <= ps->groups_opened)
            {
                n = n * 10 + (d - '0');
                ps->pos++;
            }
            if ((size_t)n > ps->groups_opened || !ps->group_closed[n])
            {
                char s[32];
                snprintf(s, sizeof(s), "%ld", n);
                xp3_re_fail(ps, XP3_RE_SYNTAX, "the back reference \\%s is not to a group closed before it", s);
                return NULL;
            }
            atom = xp3_re_node(ps, XP3_RE_N_BACKREF);
            if (!atom) return NULL;
            atom->group = (int)n;
        }
        else
        {
            bool single;
            uint32_t cp;
            Xp3ReItem it;
            if (!xp3_re_parse_escape(ps, &single, &cp, &it)) return NULL;
            if (single)
            {
                atom = xp3_re_node(ps, XP3_RE_N_CHAR);
                if (atom) atom->cp = cp;
            }
            else
            {
                atom = xp3_re_node(ps, XP3_RE_N_SET);
                if (!atom) return NULL;
                atom->set = xp3_re_new_set(ps);
                if (!atom->set) return NULL;
                Xp3ReItem *add = xp3_re_add_item(ps, atom->set, it.kind);
                if (!add) return NULL;
                *add = it;
            }
        }
    }
    else if (xsd && (c == '{' || c == '}'))
    {
        // XSD 1.0, like xml_regexp: { and } are ordinary characters where no quantifier
        // can be.
        ps->pos++;
        atom = xp3_re_node(ps, XP3_RE_N_CHAR);
        if (atom) atom->cp = (uint32_t)c;
    }
    else if (c == '?' || c == '*' || c == '+' || c == '{' || c == '}' || c == ']' || c == ')')
    {
        char s[2] = { (char)c, 0 };
        xp3_re_fail(ps, XP3_RE_SYNTAX, "unexpected %s", s);
        return NULL;
    }
    else
    {
        atom = xp3_re_node(ps, XP3_RE_N_CHAR);
        if (atom) atom->cp = xp3_re_next_char(ps);
    }
    if (!atom) return NULL;

    c = xp3_re_peek(ps);
    long min, max;
    if (c == '?') { min = 0; max = 1; }
    else if (c == '*') { min = 0; max = -1; }
    else if (c == '+') { min = 1; max = -1; }
    else if (c == '{')
    {
        ps->pos++;
        if (!xp3_re_parse_number(ps, &min)) return NULL;
        max = min;
        if (xp3_re_peek(ps) == ',')
        {
            ps->pos++;
            if (xp3_re_peek(ps) == '}') max = -1;
            else if (!xp3_re_parse_number(ps, &max)) return NULL;
        }
        if (xp3_re_peek(ps) != '}')
        {
            xp3_re_fail(ps, XP3_RE_SYNTAX, "missing } of a quantifier%s", NULL);
            return NULL;
        }
        if (max >= 0 && max < min)
        {
            xp3_re_fail(ps, XP3_RE_SYNTAX, "the quantifier has its maximum below its minimum%s", NULL);
            return NULL;
        }
    }
    else return atom;
    ps->pos++;
    bool greedy = true;
    if (!xsd && xp3_re_peek(ps) == '?')
    {
        greedy = false;
        ps->pos++;
    }
    Xp3ReNode *rep = xp3_re_node(ps, XP3_RE_N_REPEAT);
    if (!rep || !xp3_re_add_kid(ps, rep, atom)) return NULL;
    rep->min = min;
    rep->max = max;
    rep->greedy = greedy;
    c = xp3_re_peek(ps);
    // In XSD 1.0 a piece is an atom with at most one quantifier, a { after it is the
    // character {, a{2}{3} is aa{3}.
    if (c == '?' || c == '*' || c == '+' || (c == '{' && !xsd))
    {
        xp3_re_fail(ps, XP3_RE_SYNTAX, "a quantifier cannot follow a quantifier%s", NULL);
        return NULL;
    }
    return rep;
}

static Xp3ReNode *xp3_re_parse_branch(Xp3ReParser *ps)
{
    Xp3ReNode *cat = xp3_re_node(ps, XP3_RE_N_CAT);
    if (!cat) return NULL;
    for (;;)
    {
        int c = xp3_re_peek(ps);
        if (c < 0 || c == '|' || c == ')') return cat;
        Xp3ReNode *piece = xp3_re_parse_piece(ps);
        if (!piece || !xp3_re_add_kid(ps, cat, piece)) return NULL;
    }
}

static Xp3ReNode *xp3_re_parse_alt(Xp3ReParser *ps)
{
    Xp3ReNode *first = xp3_re_parse_branch(ps);
    if (!first) return NULL;
    if (xp3_re_peek(ps) != '|') return first;
    Xp3ReNode *alt = xp3_re_node(ps, XP3_RE_N_ALT);
    if (!alt || !xp3_re_add_kid(ps, alt, first)) return NULL;
    while (xp3_re_peek(ps) == '|')
    {
        ps->pos++;
        Xp3ReNode *b = xp3_re_parse_branch(ps);
        if (!b || !xp3_re_add_kid(ps, alt, b)) return NULL;
    }
    return alt;
}

// Compiling /////////////////////////////////////////////////////////////////////////////

static int xp3_re_emit(Xp3ReParser *ps, int op, int x, int y)
{
    Xp3Regex *re = ps->re;
    if (re->num_prog >= XP3_RE_MAX_PROGRAM)
    {
        xp3_re_fail(ps, XP3_RE_LIMIT, "the regular expression is too large%s", NULL);
        return -1;
    }
    if (re->num_prog == re->cap_prog)
    {
        size_t cap = re->cap_prog ? re->cap_prog * 2 : 64;
        Xp3ReInst *p = (Xp3ReInst*)realloc(re->prog, cap * sizeof(Xp3ReInst));
        if (!p)
        {
            xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
            return -1;
        }
        re->prog = p;
        re->cap_prog = cap;
    }
    Xp3ReInst *in = &re->prog[re->num_prog];
    memset(in, 0, sizeof(*in));
    in->op = op;
    in->x = x;
    in->y = y;
    return (int)re->num_prog++;
}

static bool xp3_re_compile_node(Xp3ReParser *ps, Xp3ReNode *n);

static bool xp3_re_compile_repeat(Xp3ReParser *ps, Xp3ReNode *n)
{
    Xp3ReNode *kid = n->kids[0];
    if (n->min > XP3_RE_MAX_COPIES || n->max > XP3_RE_MAX_COPIES)
    {
        // CNTZERO r; L0: CNTLOOP r; MARK m; kid; LOOPCHK m, end; CNTINC r; JMP L0; end:
        // An iteration that matches nothing leaves the loop, the remaining iterations
        // would match nothing too.
        int reg = (int)ps->loop_regs++;
        int mark = (int)ps->loop_regs++;
        if (xp3_re_emit(ps, XP3_RE_CNTZERO, reg, 0) < 0) return false;
        int loop = xp3_re_emit(ps, XP3_RE_CNTLOOP, reg, 0);
        if (loop < 0 || xp3_re_emit(ps, XP3_RE_MARK, mark, 0) < 0) return false;
        if (!xp3_re_compile_node(ps, kid)) return false;
        int chk = xp3_re_emit(ps, XP3_RE_LOOPCHK, mark, 0);
        if (chk < 0 || xp3_re_emit(ps, XP3_RE_CNTINC, reg, 0) < 0 || xp3_re_emit(ps, XP3_RE_JMP, loop, 0) < 0) return false;
        int out = (int)ps->re->num_prog;
        ps->re->prog[chk].y = out;
        Xp3ReInst *in = &ps->re->prog[loop];
        in->min = n->min;
        in->max = n->max;
        in->end = out;
        in->greedy = n->greedy;
        return true;
    }
    for (long i = 0; i < n->min; i++) if (!xp3_re_compile_node(ps, kid)) return false;
    if (n->max < 0)
    {
        // L0: SPLIT L1, exit; L1: MARK r; kid; LOOPCHK r, exit; JMP L0; exit:
        int reg = (int)ps->loop_regs++;
        int split = xp3_re_emit(ps, XP3_RE_SPLIT, 0, 0);
        if (split < 0) return false;
        if (xp3_re_emit(ps, XP3_RE_MARK, reg, 0) < 0) return false;
        if (!xp3_re_compile_node(ps, kid)) return false;
        int chk = xp3_re_emit(ps, XP3_RE_LOOPCHK, reg, 0);
        if (chk < 0 || xp3_re_emit(ps, XP3_RE_JMP, split, 0) < 0) return false;
        int out = (int)ps->re->num_prog;
        ps->re->prog[chk].y = out;
        ps->re->prog[split].x = n->greedy ? split + 1 : out;
        ps->re->prog[split].y = n->greedy ? out : split + 1;
        return true;
    }
    // The optional copies are nested, once one is skipped the rest are skipped too.
    long optional = n->max - n->min;
    int *splits = (int*)malloc((size_t)(optional ? optional : 1) * sizeof(int));
    if (!splits) return xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
    bool ok = true;
    for (long i = 0; i < optional && ok; i++)
    {
        splits[i] = xp3_re_emit(ps, XP3_RE_SPLIT, 0, 0);
        ok = splits[i] >= 0 && xp3_re_compile_node(ps, kid);
    }
    if (ok)
    {
        int end = (int)ps->re->num_prog;
        for (long i = 0; i < optional; i++)
        {
            Xp3ReInst *in = &ps->re->prog[splits[i]];
            in->x = n->greedy ? splits[i] + 1 : end;
            in->y = n->greedy ? end : splits[i] + 1;
        }
    }
    free(splits);
    return ok;
}

static bool xp3_re_compile_node(Xp3ReParser *ps, Xp3ReNode *n)
{
    int at;
    switch (n->kind)
    {
    case XP3_RE_N_EMPTY:
        return true;
    case XP3_RE_N_CHAR:
    {
        at = xp3_re_emit(ps, XP3_RE_CHAR, 0, 0);
        if (at < 0) return false;
        Xp3ReInst *in = &ps->re->prog[at];
        in->cp = n->cp;
        if (ps->fold)
        {
            uint32_t v[8];
            size_t k = xp3_case_variants(n->cp, v, 8);
            if (k)
            {
                uint32_t *alts = (uint32_t*)xp3_re_alloc(ps->re, k * sizeof(uint32_t));
                if (!alts) return xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
                memcpy(alts, v, k * sizeof(uint32_t));
                in = &ps->re->prog[at];
                in->alts = alts;
                in->num_alts = (int)k;
            }
        }
        return true;
    }
    case XP3_RE_N_SET:
        at = xp3_re_emit(ps, XP3_RE_SET, 0, 0);
        if (at < 0) return false;
        ps->re->prog[at].set = n->set;
        ps->re->prog[at].fold = ps->fold;
        return true;
    case XP3_RE_N_ANY:
        return xp3_re_emit(ps, XP3_RE_ANY, ps->dotall, 0) >= 0;
    case XP3_RE_N_BOL:
        return xp3_re_emit(ps, XP3_RE_BOL, ps->multiline, 0) >= 0;
    case XP3_RE_N_EOL:
        return xp3_re_emit(ps, XP3_RE_EOL, ps->multiline, 0) >= 0;
    case XP3_RE_N_CAT:
        for (size_t i = 0; i < n->n; i++) if (!xp3_re_compile_node(ps, n->kids[i])) return false;
        return true;
    case XP3_RE_N_ALT:
    {
        // SPLIT L1, L2; L1: a; JMP end; L2: SPLIT ... ; last
        int *jumps = (int*)malloc(n->n * sizeof(int));
        if (!jumps) return xp3_re_fail(ps, XP3_RE_MEMORY, "out of memory%s", NULL);
        bool ok = true;
        size_t num_jumps = 0;
        for (size_t i = 0; i < n->n && ok; i++)
        {
            if (i + 1 < n->n)
            {
                int split = xp3_re_emit(ps, XP3_RE_SPLIT, 0, 0);
                ok = split >= 0 && xp3_re_compile_node(ps, n->kids[i]);
                int jmp = ok ? xp3_re_emit(ps, XP3_RE_JMP, 0, 0) : -1;
                ok = ok && jmp >= 0;
                if (ok)
                {
                    jumps[num_jumps++] = jmp;
                    ps->re->prog[split].x = split + 1;
                    ps->re->prog[split].y = (int)ps->re->num_prog;
                }
            }
            else ok = xp3_re_compile_node(ps, n->kids[i]);
        }
        for (size_t i = 0; ok && i < num_jumps; i++) ps->re->prog[jumps[i]].x = (int)ps->re->num_prog;
        free(jumps);
        return ok;
    }
    case XP3_RE_N_GROUP:
        if (!n->group) return xp3_re_compile_node(ps, n->kids[0]);
        if (xp3_re_emit(ps, XP3_RE_SAVE, 2 * n->group, 0) < 0) return false;
        if (!xp3_re_compile_node(ps, n->kids[0])) return false;
        return xp3_re_emit(ps, XP3_RE_SAVE, 2 * n->group + 1, 0) >= 0;
    case XP3_RE_N_REPEAT:
        return xp3_re_compile_repeat(ps, n);
    case XP3_RE_N_BACKREF:
        at = xp3_re_emit(ps, XP3_RE_BACKREF, n->group, 0);
        if (at < 0) return false;
        ps->re->prog[at].fold = ps->fold;
        return true;
    }
    return true;
}

/** Remove the whitespace of the flag x, except in character classes. */
static char *xp3_re_remove_whitespace(const char *p, size_t len, size_t *out_len)
{
    char *r = (char*)malloc(len + 1);
    if (!r) return NULL;
    size_t n = 0;
    int depth = 0;
    for (size_t i = 0; i < len; i++)
    {
        char c = p[i];
        if (c == '\\' && i + 1 < len)
        {
            r[n++] = c;
            if (depth > 0 || !(p[i + 1] == ' ' || p[i + 1] == '\t' || p[i + 1] == '\n' || p[i + 1] == '\r'))
            {
                r[n++] = p[++i];
            }
            continue;
        }
        if (c == '[') depth++;
        else if (c == ']' && depth > 0) depth--;
        else if (depth == 0 && (c == ' ' || c == '\t' || c == '\n' || c == '\r')) continue;
        r[n++] = c;
    }
    r[n] = 0;
    *out_len = n;
    return r;
}

Xp3Regex *xp3_regex_compile(const char *pattern, const char *flags, int mode, Xp3RegexStatus *status,
                            char *error, size_t error_size)
{
    if (error && error_size) error[0] = 0;
    bool fold = false, dotall = false, multiline = false, extended = false, literal = false;
    for (const char *f = flags ? flags : ""; *f; f++)
    {
        switch (*f)
        {
        case 's': dotall = true; break;
        case 'm': multiline = true; break;
        case 'i': fold = true; break;
        case 'x': extended = true; break;
        case 'q': literal = true; break;
        default:
            *status = XP3_RE_BAD_FLAGS;
            if (error && error_size) snprintf(error, error_size, "invalid flag %c", *f);
            return NULL;
        }
    }
    Xp3Regex *re = (Xp3Regex*)calloc(1, sizeof(Xp3Regex));
    if (!re)
    {
        *status = XP3_RE_MEMORY;
        return NULL;
    }
    re->mode = mode;
    Xp3ReParser ps;
    memset(&ps, 0, sizeof(ps));
    ps.re = re;
    ps.mode = mode;
    ps.fold = fold;
    ps.dotall = dotall && !literal;
    ps.multiline = multiline && !literal;
    ps.error = error;
    ps.error_size = error_size;
    char *stripped = NULL;
    size_t len = strlen(pattern);
    if (extended && !literal)
    {
        stripped = xp3_re_remove_whitespace(pattern, len, &len);
        if (!stripped)
        {
            free(re);
            *status = XP3_RE_MEMORY;
            return NULL;
        }
    }
    ps.p = stripped ? stripped : pattern;
    ps.len = len;

    Xp3ReNode *root;
    if (literal)
    {
        // The flag q: every character stands for itself.
        root = xp3_re_node(&ps, XP3_RE_N_CAT);
        while (root && ps.pos < ps.len)
        {
            Xp3ReNode *ch = xp3_re_node(&ps, XP3_RE_N_CHAR);
            if (!ch || !xp3_re_add_kid(&ps, root, ch)) break;
            ch->cp = xp3_re_next_char(&ps);
        }
    }
    else
    {
        root = xp3_re_parse_alt(&ps);
        if (root && ps.pos < ps.len) xp3_re_fail(&ps, XP3_RE_SYNTAX, "unexpected )%s", NULL);
    }
    if (ps.status == XP3_RE_OK)
    {
        re->num_groups = ps.groups_opened;
        if (root->kind == XP3_RE_N_CAT && root->n && root->kids[0]->kind == XP3_RE_N_BOL && !ps.multiline) re->anchored = true;
        xp3_re_emit(&ps, XP3_RE_SAVE, 0, 0);
        xp3_re_compile_node(&ps, root);
        xp3_re_emit(&ps, XP3_RE_SAVE, 1, 0);
        xp3_re_emit(&ps, XP3_RE_MATCH, 0, 0);
        re->num_regs = ps.loop_regs;
    }
    free(stripped);
    free(ps.group_closed);
    if (ps.status != XP3_RE_OK)
    {
        *status = ps.status;
        xp3_regex_free(re);
        return NULL;
    }
    re->slots = (long*)malloc(2 * (re->num_groups + 1) * sizeof(long));
    re->regs = (long*)malloc((re->num_regs ? re->num_regs : 1) * sizeof(long));
    if (!re->slots || !re->regs)
    {
        *status = XP3_RE_MEMORY;
        xp3_regex_free(re);
        return NULL;
    }
    *status = XP3_RE_OK;
    return re;
}

void xp3_regex_free(Xp3Regex *re)
{
    if (!re) return;
    while (re->blocks)
    {
        Xp3ReBlock *next = re->blocks->next;
        free(re->blocks);
        re->blocks = next;
    }
    free(re->prog);
    free(re->group_parent);
    free(re->slots);
    free(re->regs);
    free(re->stack);
    free(re);
}

size_t xp3_regex_num_groups(const Xp3Regex *re)
{
    return re->num_groups;
}

size_t xp3_regex_group_parent(const Xp3Regex *re, size_t group)
{
    return group >= 1 && group <= re->num_groups ? re->group_parent[group] : 0;
}

// Matching //////////////////////////////////////////////////////////////////////////////

typedef enum
{
    XP3_RE_E_BRANCH,  // Resume at pc and pos.
    XP3_RE_E_SLOT,    // Restore the slot at to the value.
    XP3_RE_E_REG,     // Restore the loop register at to the value.
} Xp3ReEntryKind;

typedef struct Xp3ReEntry
{
    int kind;
    int at;
    long value;
} Xp3ReEntry;

static bool xp3_re_push(Xp3Regex *re, size_t *sp, int kind, int at, long value)
{
    if (*sp == re->stack_cap)
    {
        size_t cap = re->stack_cap ? re->stack_cap * 2 : 256;
        Xp3ReEntry *s = (Xp3ReEntry*)realloc(re->stack, cap * sizeof(Xp3ReEntry));
        if (!s) return false;
        re->stack = s;
        re->stack_cap = cap;
    }
    re->stack[*sp].kind = kind;
    re->stack[*sp].at = at;
    re->stack[*sp].value = value;
    (*sp)++;
    return true;
}

/** Run the program anchored at start. Returns 1 when it matches (the slots hold the
    groups), 0 when not, -1 with the status set. With whole, only a match that ends at len. */
static int xp3_re_run(Xp3Regex *re, const char *s, size_t len, size_t start, bool whole, long *steps, Xp3RegexStatus *status)
{
    const char *stop = s + len;
    for (size_t i = 0; i < 2 * (re->num_groups + 1); i++) re->slots[i] = -1;
    for (size_t i = 0; i < re->num_regs; i++) re->regs[i] = -1;
    size_t sp = 0;
    int pc = 0;
    long pos = (long)start;
    for (;;)
    {
        if (++*steps > XP3_RE_MAX_STEPS)
        {
            *status = XP3_RE_LIMIT;
            return -1;
        }
        const Xp3ReInst *in = &re->prog[pc];
        bool ok = true;
        switch (in->op)
        {
        case XP3_RE_CHAR:
        case XP3_RE_SET:
        case XP3_RE_ANY:
        {
            if ((size_t)pos >= len)
            {
                ok = false;
                break;
            }
            uint32_t cp;
            size_t n = xp3_re_decode(s + pos, stop, &cp);
            if (in->op == XP3_RE_CHAR)
            {
                ok = cp == in->cp;
                for (int i = 0; !ok && i < in->num_alts; i++) ok = cp == in->alts[i];
            }
            else if (in->op == XP3_RE_SET) ok = xp3_re_set_matches(in->set, cp, in->fold, re->mode);
            else ok = in->x || (cp != '\n' && cp != '\r');
            if (ok)
            {
                pos += (long)n;
                pc++;
            }
            break;
        }
        case XP3_RE_BOL:
            // With m also after a newline, but not after one that ends the string.
            ok = pos == 0 || (in->x && s[pos - 1] == '\n' && (size_t)pos < len);
            pc++;
            break;
        case XP3_RE_EOL:
            ok = (size_t)pos == len || (in->x && s[pos] == '\n');
            pc++;
            break;
        case XP3_RE_SPLIT:
            if (!xp3_re_push(re, &sp, XP3_RE_E_BRANCH, in->y, pos))
            {
                *status = XP3_RE_MEMORY;
                return -1;
            }
            pc = in->x;
            break;
        case XP3_RE_JMP:
            pc = in->x;
            break;
        case XP3_RE_SAVE:
            if (!xp3_re_push(re, &sp, XP3_RE_E_SLOT, in->x, re->slots[in->x]))
            {
                *status = XP3_RE_MEMORY;
                return -1;
            }
            re->slots[in->x] = pos;
            pc++;
            break;
        case XP3_RE_MARK:
            if (!xp3_re_push(re, &sp, XP3_RE_E_REG, in->x, re->regs[in->x]))
            {
                *status = XP3_RE_MEMORY;
                return -1;
            }
            re->regs[in->x] = pos;
            pc++;
            break;
        case XP3_RE_LOOPCHK:
            pc = re->regs[in->x] == pos ? in->y : pc + 1;
            break;
        case XP3_RE_CNTZERO:
        case XP3_RE_CNTINC:
            if (!xp3_re_push(re, &sp, XP3_RE_E_REG, in->x, re->regs[in->x]))
            {
                *status = XP3_RE_MEMORY;
                return -1;
            }
            re->regs[in->x] = in->op == XP3_RE_CNTZERO ? 0 : re->regs[in->x] + 1;
            pc++;
            break;
        case XP3_RE_CNTLOOP:
        {
            long count = re->regs[in->x];
            if (count < in->min) pc++;
            else if (in->max >= 0 && count >= in->max) pc = (int)in->end;
            else
            {
                int first = in->greedy ? pc + 1 : (int)in->end;
                int second = in->greedy ? (int)in->end : pc + 1;
                if (!xp3_re_push(re, &sp, XP3_RE_E_BRANCH, second, pos))
                {
                    *status = XP3_RE_MEMORY;
                    return -1;
                }
                pc = first;
            }
            break;
        }
        case XP3_RE_BACKREF:
        {
            long gs = re->slots[2 * in->x], ge = re->slots[2 * in->x + 1];
            pc++;
            // A group that did not take part matches the empty string.
            if (gs < 0 || ge < 0) break;
            long p = pos;
            const char *gstop = s + ge;
            for (long g = gs; g < ge && ok; )
            {
                if ((size_t)p >= len)
                {
                    ok = false;
                    break;
                }
                uint32_t a, b;
                g += (long)xp3_re_decode(s + g, gstop, &a);
                p += (long)xp3_re_decode(s + p, stop, &b);
                ok = xp3_re_same_char(a, b, in->fold);
            }
            if (ok) pos = p;
            break;
        }
        case XP3_RE_MATCH:
            if (!whole || (size_t)pos == len) return 1;
            ok = false;
            break;
        }
        if (ok) continue;
        // Back track: undo the slots and registers set since the last branch.
        for (;;)
        {
            if (sp == 0) return 0;
            Xp3ReEntry *e = &re->stack[--sp];
            if (e->kind == XP3_RE_E_SLOT) re->slots[e->at] = e->value;
            else if (e->kind == XP3_RE_E_REG) re->regs[e->at] = e->value;
            else
            {
                pc = e->at;
                pos = e->value;
                break;
            }
        }
    }
}

int xp3_regex_search(Xp3Regex *re, const char *s, size_t len, size_t start, long *groups, Xp3RegexStatus *status)
{
    *status = XP3_RE_OK;
    long steps = 0;
    // A first instruction that is a character without case variants is looked for directly.
    const Xp3ReInst *first = re->num_prog > 1 ? &re->prog[1] : NULL;
    bool scan = first && first->op == XP3_RE_CHAR && first->num_alts == 0 && first->cp < 0x80;
    for (size_t at = start; at <= len; )
    {
        if (scan)
        {
            const char *hit = at < len ? (const char*)memchr(s + at, (int)first->cp, len - at) : NULL;
            if (!hit) return 0;
            at = (size_t)(hit - s);
        }
        int r = xp3_re_run(re, s, len, at, false, &steps, status);
        if (r < 0) return -1;
        if (r)
        {
            for (size_t i = 0; i < 2 * (re->num_groups + 1); i++) groups[i] = re->slots[i];
            // A group whose start or end is missing did not take part.
            for (size_t k = 0; k <= re->num_groups; k++)
            {
                if (groups[2 * k] < 0 || groups[2 * k + 1] < 0) groups[2 * k] = groups[2 * k + 1] = -1;
            }
            return 1;
        }
        if (re->anchored || at >= len) break;
        uint32_t cp;
        at += xp3_re_decode(s + at, s + len, &cp);
    }
    return 0;
}

int xp3_regex_match_whole(Xp3Regex *re, const char *s, size_t len, Xp3RegexStatus *status)
{
    *status = XP3_RE_OK;
    long steps = 0;
    return xp3_re_run(re, s, len, 0, true, &steps, status);
}

bool xp3_regex_matches_empty(Xp3Regex *re, Xp3RegexStatus *status)
{
    long steps = 0;
    *status = XP3_RE_OK;
    return xp3_re_run(re, "", 0, 0, false, &steps, status) == 1;
}

#undef XP3_RE_MAX_PROGRAM
#undef XP3_RE_MAX_COPIES
#undef XP3_RE_HUGE_COUNT
#undef XP3_RE_CAT_C
#undef XP3_RE_CAT_CN

#endif // XML_XPATH31_REGEX_MODULE
