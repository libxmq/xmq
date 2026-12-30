/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The formatting functions of XPath 3.1, see xml_xpath31_format.h. */

#include"xml_xpath31_format.h"
#include"text.h"

#include<math.h>
#include<stdarg.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XPATH31_FORMAT_MODULE

// The most grouping separators of one picture.
#define XP3_FMT_MAX_GROUPS 64
// A count of digits that no value reaches, for unlimited widths.
#define XP3_FMT_UNLIMITED 1000000

// Strings and code points ////////////////////////////////////////////////////////////////

typedef struct
{
    char *s;
    size_t n, cap;
    bool oom;
} Xp3FmtBuf;

typedef struct
{
    Xp3FmtStatus status;
    char *error;
    size_t error_size;
} Xp3FmtErr;

static void xp3_fmt_add(Xp3FmtBuf *b, const char *s, size_t len)
{
    if (b->oom) return;
    if (b->n + len + 1 > b->cap)
    {
        size_t cap = b->cap ? b->cap : 64;
        while (b->n + len + 1 > cap) cap *= 2;
        char *p = (char*)realloc(b->s, cap);
        if (!p)
        {
            b->oom = true;
            return;
        }
        b->s = p;
        b->cap = cap;
    }
    memcpy(b->s + b->n, s, len);
    b->n += len;
    b->s[b->n] = 0;
}

static void xp3_fmt_str(Xp3FmtBuf *b, const char *s)
{
    xp3_fmt_add(b, s, strlen(s));
}

static void xp3_fmt_cp(Xp3FmtBuf *b, uint32_t c)
{
    char u[4];
    size_t n;
    if (c < 0x80) { u[0] = (char)c; n = 1; }
    else if (c < 0x800) { u[0] = (char)(0xC0 | (c >> 6)); u[1] = (char)(0x80 | (c & 0x3F)); n = 2; }
    else if (c < 0x10000)
    {
        u[0] = (char)(0xE0 | (c >> 12)); u[1] = (char)(0x80 | ((c >> 6) & 0x3F)); u[2] = (char)(0x80 | (c & 0x3F)); n = 3;
    }
    else
    {
        u[0] = (char)(0xF0 | (c >> 18)); u[1] = (char)(0x80 | ((c >> 12) & 0x3F));
        u[2] = (char)(0x80 | ((c >> 6) & 0x3F)); u[3] = (char)(0x80 | (c & 0x3F)); n = 4;
    }
    xp3_fmt_add(b, u, n);
}

static void xp3_fmt_spaces(Xp3FmtBuf *b, size_t n)
{
    for (size_t i = 0; i < n; i++) xp3_fmt_add(b, " ", 1);
}

/** The code points of the UTF-8 string, a byte that does not start a valid sequence is
    taken as a code point of its own. The caller frees the array. */
static uint32_t *xp3_fmt_decode(const char *s, size_t *num)
{
    size_t len = strlen(s);
    uint32_t *c = (uint32_t*)malloc((len + 1) * sizeof(uint32_t));
    if (!c) return NULL;
    size_t n = 0;
    const unsigned char *p = (const unsigned char*)s;
    for (size_t i = 0; i < len;)
    {
        unsigned char b = p[i];
        uint32_t cp = b;
        size_t k = 1;
        if (b >= 0xF0 && i + 3 < len && (p[i+1] & 0xC0) == 0x80 && (p[i+2] & 0xC0) == 0x80 && (p[i+3] & 0xC0) == 0x80)
        {
            cp = ((uint32_t)(b & 0x07) << 18) | ((uint32_t)(p[i+1] & 0x3F) << 12) | ((uint32_t)(p[i+2] & 0x3F) << 6) | (p[i+3] & 0x3F);
            k = 4;
        }
        else if (b >= 0xE0 && i + 2 < len && (p[i+1] & 0xC0) == 0x80 && (p[i+2] & 0xC0) == 0x80)
        {
            cp = ((uint32_t)(b & 0x0F) << 12) | ((uint32_t)(p[i+1] & 0x3F) << 6) | (p[i+2] & 0x3F);
            k = 3;
        }
        else if (b >= 0xC0 && b < 0xE0 && i + 1 < len && (p[i+1] & 0xC0) == 0x80)
        {
            cp = ((uint32_t)(b & 0x1F) << 6) | (p[i+1] & 0x3F);
            k = 2;
        }
        c[n++] = cp;
        i += k;
    }
    *num = n;
    return c;
}

static bool xp3_fmt_error(Xp3FmtErr *e, Xp3FmtStatus st, const char *fmt, ...)
{
    if (e->status != XP3_FMT_OK) return false;
    e->status = st;
    if (e->error && e->error_size)
    {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(e->error, e->error_size, fmt, ap);
        va_end(ap);
    }
    return false;
}

/** The result string, or NULL with the status when there was an error. */
static char *xp3_fmt_finish(Xp3FmtBuf *b, Xp3FmtErr *e, Xp3FmtStatus *status)
{
    if (e->status == XP3_FMT_OK && b->oom) xp3_fmt_error(e, XP3_FMT_MEMORY, "out of memory");
    if (e->status == XP3_FMT_OK && !b->s) xp3_fmt_add(b, "", 0);
    if (e->status == XP3_FMT_OK && b->oom) xp3_fmt_error(e, XP3_FMT_MEMORY, "out of memory");
    *status = e->status;
    if (e->status != XP3_FMT_OK)
    {
        free(b->s);
        return NULL;
    }
    return b->s;
}

// Unicode //////////////////////////////////////////////////////////////////////////////

uint32_t xp3_digit_zero(uint32_t cp)
{
    if (cp < 0x30) return 0;
    if (cp <= 0x39) return 0x30;
    if (cp < 0x660) return 0;
    UnicodeCategoryRange *r;
    size_t n;
    if (!unicode_get_category_part("Nd", &r, &n)) return 0;
    // Every range of Nd is made of whole digit families, each starts with its zero.
    size_t lo = 0, hi = n;
    while (lo < hi)
    {
        size_t mid = lo + (hi - lo) / 2;
        if ((int)cp < r[mid].from) hi = mid;
        else if ((int)cp > r[mid].to) lo = mid + 1;
        else return (uint32_t)r[mid].from + ((cp - (uint32_t)r[mid].from) / 10) * 10;
    }
    return 0;
}

/** Whether the code point is a letter or a number (Nd Nl No Lu Ll Lt Lm Lo), which a
    grouping separator of format-integer is not. */
static bool xp3_fmt_is_alnum(uint32_t cp)
{
    if (cp < 0x80) return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
    static const char *cats[] = { "L", "N" };
    for (size_t i = 0; i < 2; i++)
    {
        for (const char **p = unicode_lookup_category_parts(cats[i]); p && *p; p++)
        {
            UnicodeCategoryRange *r;
            size_t n;
            if (unicode_get_category_part(*p, &r, &n) && category_has_code((int)cp, r, n)) return true;
        }
    }
    return false;
}

void xp3_decimal_format_default(Xp3DecimalFormat *df)
{
    df->decimal_separator = '.';
    df->grouping_separator = ',';
    df->exponent_separator = 'e';
    df->minus_sign = '-';
    df->percent = '%';
    df->per_mille = 0x2030;
    df->zero_digit = '0';
    df->digit = '#';
    df->pattern_separator = ';';
    df->infinity = "Infinity";
    df->nan = "NaN";
}

// Format tokens ////////////////////////////////////////////////////////////////////////

typedef enum
{
    XP3_TOK_DECIMAL,   // A decimal digit pattern.
    XP3_TOK_ALPHA,     // A bijective alphabetic numbering: A, a, Α, α.
    XP3_TOK_ROMAN,     // I or i.
    XP3_TOK_WORDS,     // w, W or Ww.
    XP3_TOK_SEQUENCE,  // Symbols for 1, 2, 3... of xp3_fmt_sequences: ① ⑴ ⒈.
    XP3_TOK_NAME,      // n, N or Nn, only for the date components.
} Xp3FmtTokKind;

typedef enum
{
    XP3_CASE_LOWER,
    XP3_CASE_UPPER,
    XP3_CASE_TITLE,
} Xp3FmtCase;

typedef struct
{
    Xp3FmtTokKind kind;
    Xp3FmtCase lcase;
    // XP3_TOK_DECIMAL: the digit family, the digit signs and the grouping separators,
    // their positions counted in digit signs from the right. regular is the grouping
    // size G when the grouping is regular, else 0.
    uint32_t zero;
    int mandatory, optional;
    int num_groups;
    int group_pos[XP3_FMT_MAX_GROUPS];
    uint32_t group_char[XP3_FMT_MAX_GROUPS];
    int regular;
    // XP3_TOK_ALPHA: the alphabet. XP3_TOK_SEQUENCE: the first symbol.
    const uint32_t *alphabet;
    int alphabet_len;
    uint32_t first;
    bool ordinal;
} Xp3FmtToken;

static const uint32_t xp3_fmt_latin_upper[] =
{
    'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O','P','Q','R','S','T','U','V','W','X','Y','Z',
};
static const uint32_t xp3_fmt_latin_lower[] =
{
    'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o','p','q','r','s','t','u','v','w','x','y','z',
};
// The Greek alphabet without the final sigma.
static const uint32_t xp3_fmt_greek_upper[] =
{
    0x391,0x392,0x393,0x394,0x395,0x396,0x397,0x398,0x399,0x39A,0x39B,0x39C,0x39D,0x39E,0x39F,0x3A0,0x3A1,
    0x3A3,0x3A4,0x3A5,0x3A6,0x3A7,0x3A8,0x3A9,
};
static const uint32_t xp3_fmt_greek_lower[] =
{
    0x3B1,0x3B2,0x3B3,0x3B4,0x3B5,0x3B6,0x3B7,0x3B8,0x3B9,0x3BA,0x3BB,0x3BC,0x3BD,0x3BE,0x3BF,0x3C0,0x3C1,
    0x3C3,0x3C4,0x3C5,0x3C6,0x3C7,0x3C8,0x3C9,
};

/** The grouping separator at the position P (digits to its right), if any. */
static bool xp3_fmt_group_at(const Xp3FmtToken *t, int pos, uint32_t *sep)
{
    if (pos <= 0 || t->num_groups == 0) return false;
    if (t->regular)
    {
        if (pos % t->regular) return false;
        *sep = t->group_char[0];
        return true;
    }
    for (int i = 0; i < t->num_groups; i++)
    {
        if (t->group_pos[i] == pos)
        {
            *sep = t->group_char[i];
            return true;
        }
    }
    return false;
}

/** Whether the grouping is regular: all separators the same character and at the
    multiples of the smallest position, every multiple below the digit signs taken. */
static int xp3_fmt_regular(const int *pos, const uint32_t *chars, int n, int digits)
{
    if (n == 0) return 0;
    int g = pos[0];
    for (int i = 0; i < n; i++)
    {
        if (chars[i] != chars[0]) return 0;
        if (pos[i] < g) g = pos[i];
    }
    if (g <= 0) return 0;
    for (int i = 0; i < n; i++) if (pos[i] % g) return 0;
    for (int m = g; m < digits; m += g)
    {
        bool found = false;
        for (int i = 0; i < n && !found; i++) found = pos[i] == m;
        if (!found) return 0;
    }
    return g;
}

/** Parse a decimal digit pattern of format-integer (F&O 4.6.1). False when it is invalid. */
static bool xp3_fmt_parse_decimal(const uint32_t *c, size_t n, Xp3FmtToken *t)
{
    memset(t, 0, sizeof(*t));
    t->kind = XP3_TOK_DECIMAL;
    bool prev_sep = true;
    int sep_index[XP3_FMT_MAX_GROUPS];
    for (size_t i = 0; i < n; i++)
    {
        uint32_t z;
        if (c[i] == '#')
        {
            if (t->mandatory) return false;
            t->optional++;
            prev_sep = false;
        }
        else if ((z = xp3_digit_zero(c[i])) != 0)
        {
            if (t->zero && z != t->zero) return false;
            t->zero = z;
            t->mandatory++;
            prev_sep = false;
        }
        else if (xp3_fmt_is_alnum(c[i])) return false;
        else
        {
            if (prev_sep || t->num_groups == XP3_FMT_MAX_GROUPS) return false;
            sep_index[t->num_groups] = (int)i;
            t->group_char[t->num_groups] = c[i];
            t->num_groups++;
            prev_sep = true;
        }
    }
    if (prev_sep || !t->mandatory) return false;
    int digits = t->mandatory + t->optional;
    for (int g = 0; g < t->num_groups; g++)
    {
        int right = 0;
        for (size_t i = (size_t)sep_index[g] + 1; i < n; i++) if (c[i] == '#' || xp3_digit_zero(c[i])) right++;
        t->group_pos[g] = right;
    }
    t->regular = xp3_fmt_regular(t->group_pos, t->group_char, t->num_groups, digits);
    return true;
}

static void xp3_fmt_default_token(Xp3FmtToken *t, int mandatory)
{
    memset(t, 0, sizeof(*t));
    t->kind = XP3_TOK_DECIMAL;
    t->zero = '0';
    t->mandatory = mandatory;
}

/* The symbols that are numbers: the token is the one for 1, the numbers from, from + 1... up to to
   are symbol, symbol + 1... */
typedef struct
{
    uint32_t token;
    uint64_t from, to;
    uint32_t symbol;
} Xp3FmtSequence;

static const Xp3FmtSequence xp3_fmt_sequences[] =
{
    { 0x2460, 1, 20, 0x2460 }, { 0x2460, 0, 0, 0x24EA }, { 0x2460, 21, 35, 0x3251 }, { 0x2460, 36, 50, 0x32B1 }, // ①
    { 0x2474, 1, 20, 0x2474 },                                                        // ⑴
    { 0x2488, 1, 20, 0x2488 }, { 0x2488, 0, 0, 0x1F100 },                             // ⒈
    { 0x24F5, 1, 10, 0x24F5 },                                                        // ⓵
    { 0x2776, 1, 10, 0x2776 }, { 0x2776, 0, 0, 0x24FF }, { 0x2776, 11, 20, 0x24EB },  // ❶
    { 0x2780, 1, 10, 0x2780 }, { 0x2780, 0, 0, 0x1F10B },                             // ➀
    { 0x278A, 1, 10, 0x278A }, { 0x278A, 0, 0, 0x1F10C },                             // ➊
    { 0x3220, 1, 10, 0x3220 },                                                        // ㈠
    { 0x3280, 1, 10, 0x3280 },                                                        // ㊀
    { 0x10107, 1, 10, 0x10107 },                                                      // Aegean numbers
    { 0x102E1, 1, 10, 0x102E1 },                                                      // Coptic epact numbers
    { 0x10E60, 1, 10, 0x10E60 },                                                      // Rumi numerals
    { 0x11052, 1, 10, 0x11052 },                                                      // Brahmi numbers
    { 0x111E1, 1, 10, 0x111E1 },                                                      // Sinhala archaic numbers
    { 0x1D360, 1, 9, 0x1D360 },                                                       // Counting rods
    { 0x1E8C7, 1, 9, 0x1E8C7 },                                                       // Mende Kikakui digits
    { 0x1F102, 1, 9, 0x1F102 }, { 0x1F102, 0, 0, 0x1F101 },                           // 🄂
};

#define XP3_FMT_NUM_SEQUENCES (sizeof(xp3_fmt_sequences) / sizeof(xp3_fmt_sequences[0]))

/** Classify a primary format token. Returns 1 when it is understood, 0 when it is not
    supported (the caller falls back) and -1 when it is an invalid decimal digit pattern. */
static int xp3_fmt_parse_token(const uint32_t *c, size_t n, bool names, Xp3FmtToken *t)
{
    memset(t, 0, sizeof(*t));
    for (size_t i = 0; i < n; i++)
    {
        if (xp3_digit_zero(c[i])) return xp3_fmt_parse_decimal(c, n, t) ? 1 : -1;
    }
    if (n == 2 && c[0] == 'W' && c[1] == 'w')
    {
        t->kind = XP3_TOK_WORDS;
        t->lcase = XP3_CASE_TITLE;
        return 1;
    }
    if (names && n == 2 && c[0] == 'N' && c[1] == 'n')
    {
        t->kind = XP3_TOK_NAME;
        t->lcase = XP3_CASE_TITLE;
        return 1;
    }
    if (n != 1) return 0;
    for (size_t i = 0; i < XP3_FMT_NUM_SEQUENCES; i++)
    {
        if (xp3_fmt_sequences[i].token != c[0]) continue;
        t->kind = XP3_TOK_SEQUENCE;
        t->first = c[0];
        return 1;
    }
    switch (c[0])
    {
    case 'A': t->kind = XP3_TOK_ALPHA; t->alphabet = xp3_fmt_latin_upper; t->alphabet_len = 26; return 1;
    case 'a': t->kind = XP3_TOK_ALPHA; t->alphabet = xp3_fmt_latin_lower; t->alphabet_len = 26; return 1;
    case 0x391: t->kind = XP3_TOK_ALPHA; t->alphabet = xp3_fmt_greek_upper; t->alphabet_len = 24; return 1;
    case 0x3B1: t->kind = XP3_TOK_ALPHA; t->alphabet = xp3_fmt_greek_lower; t->alphabet_len = 24; return 1;
    case 'I': t->kind = XP3_TOK_ROMAN; t->lcase = XP3_CASE_UPPER; return 1;
    case 'i': t->kind = XP3_TOK_ROMAN; t->lcase = XP3_CASE_LOWER; return 1;
    case 'W': t->kind = XP3_TOK_WORDS; t->lcase = XP3_CASE_UPPER; return 1;
    case 'w': t->kind = XP3_TOK_WORDS; t->lcase = XP3_CASE_LOWER; return 1;
    case 'N': if (names) { t->kind = XP3_TOK_NAME; t->lcase = XP3_CASE_UPPER; return 1; } return 0;
    case 'n': if (names) { t->kind = XP3_TOK_NAME; t->lcase = XP3_CASE_LOWER; return 1; } return 0;
    }
    return 0;
}

// Numbers as digits ////////////////////////////////////////////////////////////////////

/** Write the decimal digits of the unsigned value, buf needs room for 21 bytes. */
static void xp3_fmt_u64_digits(uint64_t v, char *buf)
{
    char tmp[24];
    int n = 0;
    do
    {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    for (int i = 0; i < n; i++) buf[i] = tmp[n - 1 - i];
    buf[n] = 0;
}

/** The value of the digits when it fits in 64 bits. */
static bool xp3_fmt_digits_u64(const char *ds, uint64_t *out)
{
    uint64_t v = 0;
    for (; *ds; ds++)
    {
        if (v > (UINT64_MAX - 9) / 10) return false;
        v = v * 10 + (uint64_t)(*ds - '0');
    }
    *out = v;
    return true;
}

/** Digits with the grouping separators of the token, in its digit family. */
static void xp3_fmt_put_decimal(Xp3FmtBuf *b, const char *ds, const Xp3FmtToken *t)
{
    size_t len = strlen(ds);
    size_t pad = t->mandatory > 0 && (size_t)t->mandatory > len ? (size_t)t->mandatory - len : 0;
    size_t total = len + pad;
    for (size_t i = 0; i < total; i++)
    {
        uint32_t sep;
        if (i > 0 && xp3_fmt_group_at(t, (int)(total - i), &sep)) xp3_fmt_cp(b, sep);
        int d = i < pad ? 0 : ds[i - pad] - '0';
        xp3_fmt_cp(b, (t->zero ? t->zero : '0') + (uint32_t)d);
    }
}

static const char *xp3_fmt_ordinal_suffix(const char *ds)
{
    size_t len = strlen(ds);
    int last = ds[len - 1] - '0';
    int tens = len > 1 ? ds[len - 2] - '0' : 0;
    if (tens == 1) return "th";
    if (last == 1) return "st";
    if (last == 2) return "nd";
    if (last == 3) return "rd";
    return "th";
}

// English words ////////////////////////////////////////////////////////////////////////

static const char *xp3_fmt_ones[] =
{
    "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven",
    "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen",
};
static const char *xp3_fmt_tens[] =
{
    "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety",
};
static const char *xp3_fmt_scales[] =
{
    "", "thousand", "million", "billion", "trillion", "quadrillion", "quintillion", "sextillion",
    "septillion", "octillion", "nonillion", "decillion", "undecillion",
};

/** The words of 1..999. */
static void xp3_fmt_words_999(Xp3FmtBuf *b, int v)
{
    if (v >= 100)
    {
        xp3_fmt_str(b, xp3_fmt_ones[v / 100]);
        xp3_fmt_str(b, " hundred");
        v %= 100;
        if (!v) return;
        xp3_fmt_str(b, " and ");
    }
    if (v < 20)
    {
        xp3_fmt_str(b, xp3_fmt_ones[v]);
        return;
    }
    xp3_fmt_str(b, xp3_fmt_tens[v / 10]);
    if (v % 10)
    {
        xp3_fmt_str(b, "-");
        xp3_fmt_str(b, xp3_fmt_ones[v % 10]);
    }
}

/** The English words of the digits, false when the number is too large for the names. */
static bool xp3_fmt_words(Xp3FmtBuf *b, const char *ds)
{
    size_t len = strlen(ds);
    size_t groups = (len + 2) / 3;
    if (groups > sizeof(xp3_fmt_scales) / sizeof(xp3_fmt_scales[0])) return false;
    if (len == 1 && ds[0] == '0')
    {
        xp3_fmt_str(b, "zero");
        return true;
    }
    int g[16];
    for (size_t k = 0; k < groups; k++)
    {
        // Group k counts from the right.
        int v = 0;
        for (int i = 2; i >= 0; i--)
        {
            size_t at = (size_t)(3 * k + (size_t)i);
            if (at < len) v = v * 10 + (ds[len - 1 - at] - '0');
            else v = v * 10;
        }
        g[k] = v;
    }
    bool first = true;
    for (size_t k = groups; k-- > 0;)
    {
        if (!g[k]) continue;
        if (!first) xp3_fmt_str(b, k == 0 && g[0] < 100 ? " and " : " ");
        xp3_fmt_words_999(b, g[k]);
        if (k)
        {
            xp3_fmt_str(b, " ");
            xp3_fmt_str(b, xp3_fmt_scales[k]);
        }
        first = false;
    }
    return true;
}

/** Turn the last word of the cardinal words from the position from into an ordinal. */
static void xp3_fmt_ordinal_words(Xp3FmtBuf *b, size_t from)
{
    size_t start = b->n;
    while (start > from && b->s[start - 1] != ' ' && b->s[start - 1] != '-') start--;
    const char *w = b->s + start;
    static const char *irregular[][2] =
    {
        { "one", "first" }, { "two", "second" }, { "three", "third" }, { "five", "fifth" },
        { "eight", "eighth" }, { "nine", "ninth" }, { "twelve", "twelfth" },
    };
    for (size_t i = 0; i < sizeof(irregular) / sizeof(irregular[0]); i++)
    {
        if (!strcmp(w, irregular[i][0]))
        {
            b->n = start;
            b->s[b->n] = 0;
            xp3_fmt_str(b, irregular[i][1]);
            return;
        }
    }
    if (b->n > start && b->s[b->n - 1] == 'y')
    {
        b->n--;
        b->s[b->n] = 0;
        xp3_fmt_str(b, "ieth");
        return;
    }
    xp3_fmt_str(b, "th");
}

/** Apply the case to the ASCII letters of the buffer from start. */
static void xp3_fmt_apply_case(Xp3FmtBuf *b, size_t start, Xp3FmtCase lcase)
{
    bool word_start = true;
    for (size_t i = start; i < b->n; i++)
    {
        char ch = b->s[i];
        bool letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
        if (letter)
        {
            // Title case leaves the word "and" in lower case: One Hundred and Two.
            bool is_and = word_start && lcase == XP3_CASE_TITLE && i + 3 <= b->n && !strncmp(b->s + i, "and", 3) &&
                (i + 3 == b->n || b->s[i + 3] == ' ');
            bool upper = lcase == XP3_CASE_UPPER || (lcase == XP3_CASE_TITLE && word_start && !is_and);
            if (upper && ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
            if (!upper && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
            b->s[i] = ch;
        }
        word_start = !letter && ch != '\'';
    }
}

// Formatting a non-negative integer with a token /////////////////////////////////////////

/** Write the non-negative integer of the digits with the token; a value that the token
    cannot show (0 in a alphabetic numbering, a large roman number) uses the token 1. */
static void xp3_fmt_put_integer(Xp3FmtBuf *b, const char *ds, const Xp3FmtToken *t)
{
    uint64_t v = 0;
    bool fits = xp3_fmt_digits_u64(ds, &v);
    switch (t->kind)
    {
    case XP3_TOK_ALPHA:
        if (fits && v >= 1)
        {
            uint32_t tmp[64];
            int n = 0;
            uint64_t x = v;
            while (x > 0 && n < 64)
            {
                x--;
                tmp[n++] = t->alphabet[x % (uint64_t)t->alphabet_len];
                x /= (uint64_t)t->alphabet_len;
            }
            for (int i = n; i-- > 0;) xp3_fmt_cp(b, tmp[i]);
            return;
        }
        break;
    case XP3_TOK_ROMAN:
        if (fits && v >= 1 && v <= 4999)
        {
            static const int values[] = { 1000, 900, 500, 400, 100, 90, 50, 40, 10, 9, 5, 4, 1 };
            static const char *upper[] = { "M", "CM", "D", "CD", "C", "XC", "L", "XL", "X", "IX", "V", "IV", "I" };
            static const char *lower[] = { "m", "cm", "d", "cd", "c", "xc", "l", "xl", "x", "ix", "v", "iv", "i" };
            int x = (int)v;
            for (int i = 0; i < 13; i++)
            {
                while (x >= values[i])
                {
                    xp3_fmt_str(b, t->lcase == XP3_CASE_UPPER ? upper[i] : lower[i]);
                    x -= values[i];
                }
            }
            return;
        }
        break;
    case XP3_TOK_WORDS:
    {
        size_t start = b->n;
        if (xp3_fmt_words(b, ds))
        {
            if (t->ordinal && !b->oom) xp3_fmt_ordinal_words(b, start);
            if (!b->oom) xp3_fmt_apply_case(b, start, t->lcase);
            return;
        }
        break;
    }
    case XP3_TOK_SEQUENCE:
        for (size_t i = 0; fits && i < XP3_FMT_NUM_SEQUENCES; i++)
        {
            const Xp3FmtSequence *q = &xp3_fmt_sequences[i];
            if (q->token != t->first || v < q->from || v > q->to) continue;
            xp3_fmt_cp(b, q->symbol + (uint32_t)(v - q->from));
            return;
        }
        break;
    case XP3_TOK_DECIMAL:
        xp3_fmt_put_decimal(b, ds, t);
        if (t->ordinal) xp3_fmt_str(b, xp3_fmt_ordinal_suffix(ds));
        return;
    case XP3_TOK_NAME:
        break;
    }
    Xp3FmtToken one;
    xp3_fmt_default_token(&one, 1);
    one.ordinal = t->ordinal;
    xp3_fmt_put_integer(b, ds, &one);
}

/** Whether the format modifier of format-integer matches ^([co](\(.+\))?)?[at]?$, and
    whether it asks for ordinal numbers. */
static bool xp3_fmt_parse_modifier(const uint32_t *c, size_t n, bool *ordinal)
{
    *ordinal = false;
    size_t i = 0;
    size_t end = n;
    if (end > 0 && (c[end - 1] == 'a' || c[end - 1] == 't')) end--;
    if (i < end && (c[i] == 'c' || c[i] == 'o'))
    {
        *ordinal = c[i] == 'o';
        i++;
        if (i < end)
        {
            if (c[i] != '(' || c[end - 1] != ')' || end - i < 3) return false;
            i = end;
        }
    }
    return i == end;
}

char *xp3_format_integer(Xp3Dec value, const char *picture, Xp3FmtStatus *status, char *error, size_t error_size)
{
    Xp3FmtErr e = { XP3_FMT_OK, error, error_size };
    Xp3FmtBuf b = { NULL, 0, 0, false };
    size_t n;
    uint32_t *c = xp3_fmt_decode(picture, &n);
    if (!c)
    {
        xp3_fmt_error(&e, XP3_FMT_MEMORY, "out of memory");
        return xp3_fmt_finish(&b, &e, status);
    }
    size_t token_len = n;
    for (size_t i = n; i-- > 0;)
    {
        if (c[i] == ';')
        {
            token_len = i;
            break;
        }
    }
    Xp3FmtToken t;
    bool ordinal = false;
    if (token_len == 0) xp3_fmt_error(&e, XP3_FMT_PICTURE, "the picture \"%s\" has no format token", picture);
    else if (token_len < n && !xp3_fmt_parse_modifier(c + token_len + 1, n - token_len - 1, &ordinal))
    {
        xp3_fmt_error(&e, XP3_FMT_PICTURE, "the format modifier of the picture \"%s\" is invalid", picture);
    }
    else
    {
        int r = xp3_fmt_parse_token(c, token_len, false, &t);
        if (r < 0) xp3_fmt_error(&e, XP3_FMT_PICTURE, "the picture \"%s\" is not a valid decimal digit pattern", picture);
        else
        {
            if (r == 0) xp3_fmt_default_token(&t, 1);
            t.ordinal = ordinal;
            char ds[XP3_DEC_STRING_SIZE];
            xp3_dec_to_string(xp3_dec_abs(value), ds, sizeof(ds));
            if (value.neg && !xp3_dec_is_zero(value)) xp3_fmt_str(&b, "-");
            xp3_fmt_put_integer(&b, ds, &t);
        }
    }
    free(c);
    return xp3_fmt_finish(&b, &e, status);
}

// format-number //////////////////////////////////////////////////////////////////////////

typedef struct
{
    size_t prefix_start, prefix_end, suffix_start, suffix_end;  // Indexes in the picture.
    int int_groups[XP3_FMT_MAX_GROUPS];
    int num_int_groups;
    int regular;
    int frac_groups[XP3_FMT_MAX_GROUPS];
    int num_frac_groups;
    int min_int, min_frac, max_frac, scaling, min_exp;
    bool has_decimal, percent, per_mille, has_exponent;
} Xp3FmtSub;

static bool xp3_fmt_is_family(const Xp3DecimalFormat *df, uint32_t c)
{
    return c >= df->zero_digit && c <= df->zero_digit + 9;
}

/** The active characters of the picture except the exponent separator (F&O 4.7.3). */
static bool xp3_fmt_active(const Xp3DecimalFormat *df, uint32_t c)
{
    return c == df->decimal_separator || c == df->grouping_separator || c == df->digit ||
        c == df->pattern_separator || xp3_fmt_is_family(df, c);
}

/** Analyze the sub-picture c[a..z) (F&O 4.7.3 and 4.7.4). */
static bool xp3_fmt_analyze(const uint32_t *c, size_t a, size_t z, const Xp3DecimalFormat *df, Xp3FmtSub *s, Xp3FmtErr *e,
                            const char *picture)
{
    memset(s, 0, sizeof(*s));
    // An exponent separator with active characters on both sides is the exponent sign.
    size_t exp_at = z;
    bool any_before = false;
    for (size_t i = a; i < z; i++)
    {
        if (c[i] == df->exponent_separator && any_before)
        {
            bool any_after = false;
            for (size_t k = i + 1; k < z && !any_after; k++) any_after = xp3_fmt_active(df, c[k]);
            if (any_after)
            {
                if (exp_at != z) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has two exponent separators", picture);
                exp_at = i;
            }
        }
        if (xp3_fmt_active(df, c[i])) any_before = true;
    }
    s->has_exponent = exp_at != z;
    size_t left = z, right = a;
    for (size_t i = a; i < z; i++)
    {
        if (xp3_fmt_active(df, c[i]) || i == exp_at)
        {
            if (left == z) left = i;
            right = i + 1;
        }
    }
    int percents = 0, per_milles = 0, decimals = 0;
    for (size_t i = a; i < z; i++)
    {
        if (c[i] == df->percent) percents++;
        if (c[i] == df->per_mille) per_milles++;
        if (c[i] == df->decimal_separator) decimals++;
    }
    if (percents + per_milles > 1) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has more than one percent or per-mille sign", picture);
    if (decimals > 1) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has more than one decimal separator", picture);
    s->percent = percents > 0;
    s->per_mille = per_milles > 0;
    if (left == z) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has no digit", picture);
    for (size_t i = left; i < right; i++)
    {
        if (!xp3_fmt_active(df, c[i]) && i != exp_at)
        {
            return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has a passive character between active characters", picture);
        }
    }
    if (s->has_exponent && (s->percent || s->per_mille))
    {
        return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has both an exponent and a percent or per-mille sign", picture);
    }
    if (s->has_exponent)
    {
        for (size_t i = exp_at + 1; i < right; i++)
        {
            if (!xp3_fmt_is_family(df, c[i])) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the exponent of the picture \"%s\" is not only digits", picture);
            s->min_exp++;
        }
    }
    s->prefix_start = a;
    s->prefix_end = left;
    s->suffix_start = right;
    s->suffix_end = z;
    size_t mant_end = s->has_exponent ? exp_at : right;
    size_t dec_at = mant_end;
    for (size_t i = left; i < mant_end; i++) if (c[i] == df->decimal_separator) dec_at = i;
    s->has_decimal = dec_at != mant_end;
    bool digits = false;
    for (size_t i = left; i < mant_end; i++)
    {
        if (c[i] == df->digit || xp3_fmt_is_family(df, c[i])) digits = true;
        if (c[i] == df->grouping_separator)
        {
            if (i + 1 < mant_end && c[i + 1] == df->grouping_separator)
            {
                return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has two adjacent grouping separators", picture);
            }
            if ((i + 1 < mant_end && c[i + 1] == df->decimal_separator) || (i > left && c[i - 1] == df->decimal_separator))
            {
                return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has a grouping separator next to the decimal separator", picture);
            }
            if (!s->has_decimal && i + 1 == mant_end)
            {
                return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" ends its integer part with a grouping separator", picture);
            }
        }
    }
    if (!digits) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has no digit", picture);
    // The integer part c[left..dec_at), the fractional part c[dec_at+1..mant_end).
    bool seen_mandatory = false;
    int int_digits = 0;
    for (size_t i = left; i < dec_at; i++)
    {
        if (xp3_fmt_is_family(df, c[i]))
        {
            seen_mandatory = true;
            s->min_int++;
            int_digits++;
        }
        else if (c[i] == df->digit)
        {
            if (seen_mandatory) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has an optional digit after a mandatory digit", picture);
            int_digits++;
        }
    }
    uint32_t chars[XP3_FMT_MAX_GROUPS];
    for (size_t i = left; i < dec_at; i++)
    {
        if (c[i] != df->grouping_separator) continue;
        if (s->num_int_groups == XP3_FMT_MAX_GROUPS) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has too many grouping separators", picture);
        int r = 0;
        for (size_t k = i + 1; k < dec_at; k++) if (c[k] == df->digit || xp3_fmt_is_family(df, c[k])) r++;
        chars[s->num_int_groups] = c[i];
        s->int_groups[s->num_int_groups++] = r;
    }
    s->regular = xp3_fmt_regular(s->int_groups, chars, s->num_int_groups, int_digits);
    s->scaling = s->min_int;
    if (s->has_decimal)
    {
        bool seen_optional = false;
        int frac_digits = 0;
        for (size_t i = dec_at + 1; i < mant_end; i++)
        {
            if (xp3_fmt_is_family(df, c[i]))
            {
                if (seen_optional) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has a mandatory digit after an optional digit", picture);
                s->min_frac++;
                frac_digits++;
            }
            else if (c[i] == df->digit)
            {
                seen_optional = true;
                frac_digits++;
            }
            else if (c[i] == df->grouping_separator)
            {
                if (s->num_frac_groups == XP3_FMT_MAX_GROUPS) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has too many grouping separators", picture);
                s->frac_groups[s->num_frac_groups++] = frac_digits;
            }
        }
        s->max_frac = frac_digits;
    }
    if (s->min_int == 0 && s->max_frac == 0)
    {
        if (s->has_exponent)
        {
            s->min_frac = 1;
            s->max_frac = 1;
        }
        else s->min_int = 1;
    }
    if (s->has_exponent && s->min_int == 0)
    {
        bool optional = false;
        for (size_t i = left; i < dec_at; i++) if (c[i] == df->digit) optional = true;
        if (optional) s->min_int = 1;
    }
    if (s->min_int == 0 && s->min_frac == 0) s->min_frac = 1;
    return true;
}

/** A non-negative number as significant digits and the position of the point: the value
    is 0.d1d2d3... * 10^point. No digits for zero. */
typedef struct
{
    char d[1200];
    int len;
    int point;
} Xp3FmtDigits;

static void xp3_fmt_digits_from_string(const char *s, Xp3FmtDigits *out)
{
    // s is [-]digits[.digits]
    if (*s == '-') s++;
    out->len = 0;
    out->point = 0;
    bool after = false;
    bool leading = true;
    for (; *s; s++)
    {
        if (*s == '.')
        {
            after = true;
            continue;
        }
        if (leading && *s == '0')
        {
            if (after) out->point--;
            continue;
        }
        leading = false;
        if (out->len < (int)sizeof(out->d) - 1) out->d[out->len++] = *s;
        if (!after) out->point++;
    }
    while (out->len > 0 && out->d[out->len - 1] == '0') out->len--;
    if (out->len == 0) out->point = 0;
    out->d[out->len] = 0;
}

/** The shortest digits that read back as the double (or float). */
static void xp3_fmt_digits_from_double(double v, bool is_float, Xp3FmtDigits *out)
{
    v = fabs(v);
    if (v == 0)
    {
        out->len = 0;
        out->point = 0;
        out->d[0] = 0;
        return;
    }
    char buf[64];
    for (int p = 1; p <= 17; p++)
    {
        snprintf(buf, sizeof(buf), "%.*e", p - 1, v);
        double back = strtod(buf, NULL);
        if (is_float ? (float)back == (float)v : back == v) break;
    }
    // buf is d.ddde[+-]x
    char *e = strchr(buf, 'e');
    int exp10 = atoi(e + 1);
    out->len = 0;
    for (char *p = buf; p < e; p++) if (*p >= '0' && *p <= '9') out->d[out->len++] = *p;
    while (out->len > 0 && out->d[out->len - 1] == '0') out->len--;
    out->d[out->len] = 0;
    out->point = exp10 + 1;
}

/** Round to frac digits after the point, a tie to even (fn:round-half-to-even). */
static void xp3_fmt_round(Xp3FmtDigits *x, int frac)
{
    if (x->len == 0) return;
    int keep = x->point + frac;
    if (keep >= x->len) return;
    bool up;
    if (keep < 0) up = false;
    else
    {
        char first = x->d[keep];
        bool rest = false;
        for (int i = keep + 1; i < x->len; i++) if (x->d[i] != '0') rest = true;
        if (first > '5' || (first == '5' && rest)) up = true;
        else if (first == '5') up = keep > 0 && ((x->d[keep - 1] - '0') & 1);
        else up = false;
    }
    if (keep <= 0)
    {
        if (up)
        {
            x->d[0] = '1';
            x->len = 1;
            x->point = -frac + 1;
        }
        else x->len = 0;
    }
    else
    {
        x->len = keep;
        if (up)
        {
            int i = keep - 1;
            while (i >= 0 && x->d[i] == '9')
            {
                x->d[i] = '0';
                i--;
            }
            if (i >= 0) x->d[i]++;
            else
            {
                memmove(x->d + 1, x->d, (size_t)x->len);
                x->d[0] = '1';
                x->len++;
                x->point++;
            }
        }
    }
    while (x->len > 0 && x->d[x->len - 1] == '0') x->len--;
    if (x->len == 0) x->point = 0;
    x->d[x->len] = 0;
}

static void xp3_fmt_put_range(Xp3FmtBuf *b, const uint32_t *c, size_t from, size_t to)
{
    for (size_t i = from; i < to; i++) xp3_fmt_cp(b, c[i]);
}

char *xp3_format_number(Xp3FmtNumber value, const char *picture, const Xp3DecimalFormat *df, Xp3FmtStatus *status,
                        char *error, size_t error_size)
{
    Xp3FmtErr e = { XP3_FMT_OK, error, error_size };
    Xp3FmtBuf b = { NULL, 0, 0, false };
    size_t n;
    uint32_t *c = xp3_fmt_decode(picture, &n);
    if (!c)
    {
        xp3_fmt_error(&e, XP3_FMT_MEMORY, "out of memory");
        return xp3_fmt_finish(&b, &e, status);
    }
    size_t sep = n;
    int seps = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (c[i] == df->pattern_separator)
        {
            seps++;
            sep = i;
        }
    }
    Xp3FmtSub pos, neg;
    bool ok = true;
    if (seps > 1)
    {
        ok = xp3_fmt_error(&e, XP3_FMT_PICTURE, "the picture \"%s\" has more than one pattern separator", picture);
    }
    if (ok) ok = xp3_fmt_analyze(c, 0, sep, df, &pos, &e, picture);
    if (ok && seps) ok = xp3_fmt_analyze(c, sep + 1, n, df, &neg, &e, picture);
    if (ok)
    {
        bool is_nan = !value.is_dec && isnan(value.d);
        bool negative = value.is_dec ? value.dec.neg && !xp3_dec_is_zero(value.dec) : signbit(value.d) != 0;
        const Xp3FmtSub *s = negative && seps ? &neg : &pos;
        if (is_nan) xp3_fmt_str(&b, df->nan);
        else
        {
            if (negative && !seps) xp3_fmt_cp(&b, df->minus_sign);
            xp3_fmt_put_range(&b, c, s->prefix_start, s->prefix_end);
            // The adjusted number.
            Xp3FmtDigits *xd = (Xp3FmtDigits*)malloc(sizeof(Xp3FmtDigits));
            if (!xd) xp3_fmt_error(&e, XP3_FMT_MEMORY, "out of memory");
            bool infinite = false;
            if (xd && value.is_dec)
            {
                char ds[XP3_DEC_STRING_SIZE];
                xp3_dec_to_string(value.dec, ds, sizeof(ds));
                xp3_fmt_digits_from_string(ds, xd);
                if (xd->len)
                {
                    if (s->percent) xd->point += 2;
                    if (s->per_mille) xd->point += 3;
                }
            }
            else if (xd)
            {
                double d = value.d;
                if (s->percent) d = value.is_float ? (double)((float)d * 100.0f) : d * 100;
                if (s->per_mille) d = value.is_float ? (double)((float)d * 1000.0f) : d * 1000;
                infinite = isinf(d);
                if (!infinite) xp3_fmt_digits_from_double(d, value.is_float, xd);
            }
            if (xd && infinite) xp3_fmt_str(&b, df->infinity);
            else if (xd)
            {
                int exponent = 0;
                if (s->min_exp > 0 && xd->len)
                {
                    exponent = xd->point - s->scaling;
                    xd->point = s->scaling;
                }
                // The mantissa is rounded after it is chosen, so 0.99999999 with 0.0e0
                // is 10.0e-1 (F&O 4.7.5).
                xp3_fmt_round(xd, s->max_frac);
                // The integer and fractional digits.
                int int_len = xd->point > 0 ? xd->point : 0;
                int frac_len = xd->len - xd->point > 0 ? xd->len - xd->point : 0;
                if (frac_len < s->min_frac) frac_len = s->min_frac;
                int int_total = int_len < s->min_int ? s->min_int : int_len;
                for (int i = 0; i < int_total; i++)
                {
                    int k = i - (int_total - int_len);  // The index among the integer digits.
                    if (i > 0)
                    {
                        int pos_from_right = int_total - i;
                        bool found = false;
                        if (s->regular) found = pos_from_right % s->regular == 0;
                        else for (int g = 0; g < s->num_int_groups && !found; g++) found = s->int_groups[g] == pos_from_right;
                        if (found) xp3_fmt_cp(&b, df->grouping_separator);
                    }
                    int d = k < 0 || k >= xd->len ? 0 : xd->d[k] - '0';
                    xp3_fmt_cp(&b, df->zero_digit + (uint32_t)d);
                }
                // #e0 has a fractional part of one digit without a decimal separator.
                if (frac_len > 0)
                {
                    xp3_fmt_cp(&b, df->decimal_separator);
                    for (int i = 0; i < frac_len; i++)
                    {
                        if (i > 0)
                        {
                            bool found = false;
                            for (int g = 0; g < s->num_frac_groups && !found; g++) found = s->frac_groups[g] == i;
                            if (found) xp3_fmt_cp(&b, df->grouping_separator);
                        }
                        int k = xd->point + i;  // The index of the digit.
                        int d = k < 0 || k >= xd->len ? 0 : xd->d[k] - '0';
                        xp3_fmt_cp(&b, df->zero_digit + (uint32_t)d);
                    }
                }
                if (s->min_exp > 0)
                {
                    xp3_fmt_cp(&b, df->exponent_separator);
                    if (exponent < 0) xp3_fmt_cp(&b, df->minus_sign);
                    char es[24];
                    xp3_fmt_u64_digits((uint64_t)(exponent < 0 ? -(int64_t)exponent : exponent), es);
                    for (int i = (int)strlen(es); i < s->min_exp; i++) xp3_fmt_cp(&b, df->zero_digit);
                    for (char *p = es; *p; p++) xp3_fmt_cp(&b, df->zero_digit + (uint32_t)(*p - '0'));
                }
            }
            free(xd);
            xp3_fmt_put_range(&b, c, s->suffix_start, s->suffix_end);
        }
    }
    free(c);
    return xp3_fmt_finish(&b, &e, status);
}

// Dates and times //////////////////////////////////////////////////////////////////////

static const char *xp3_fmt_months[] =
{
    "January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
    "November", "December",
};
static const char *xp3_fmt_days[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
static const char *xp3_fmt_day_abbrev[] = { "Mon", "Tues", "Weds", "Thurs", "Fri", "Sat", "Sun" };

/** Days since 1970-01-01 of the proleptic Gregorian date. */
static int64_t xp3_fmt_days_from_civil(int64_t y, int m, int d)
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void xp3_fmt_civil_from_days(int64_t z, int64_t *y, int *m, int *d)
{
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    int64_t doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = yoe + era * 400 + (*m <= 2);
}

/** The ISO day of the week, 1 for Monday to 7 for Sunday. */
static int xp3_fmt_weekday(int64_t days)
{
    int64_t w = (days + 3) % 7;  // 1970-01-01 was a Thursday.
    if (w < 0) w += 7;
    return (int)w + 1;
}

/** The Monday that starts the first week of the month: the week of its first Thursday. */
static int64_t xp3_fmt_month_week_start(int64_t year, int month)
{
    int64_t first = xp3_fmt_days_from_civil(year, month, 1);
    int64_t thursday = first + (4 - xp3_fmt_weekday(first) + 7) % 7;
    return thursday - 3;
}

/** The ISO week of the year, and the week in the month. The first week of a month is the
    one with its first Thursday, the days before it are in the last week of the previous
    month, the days after the end of the month stay in it (as QT3 format-date-011). */
static void xp3_fmt_weeks(const Xp3DateTime *v, int *week_of_year, int *week_of_month)
{
    int64_t days = xp3_fmt_days_from_civil(v->year, v->month, v->day);
    int64_t thursday = days + 4 - xp3_fmt_weekday(days);
    int64_t ty;
    int tm, td;
    xp3_fmt_civil_from_days(thursday, &ty, &tm, &td);
    *week_of_year = (int)((thursday - xp3_fmt_days_from_civil(ty, 1, 1)) / 7 + 1);
    int64_t start = xp3_fmt_month_week_start(v->year, v->month);
    if (days < start)
    {
        int64_t y = v->month == 1 ? v->year - 1 : v->year;
        start = xp3_fmt_month_week_start(y, v->month == 1 ? 12 : v->month - 1);
    }
    *week_of_month = (int)((days - start) / 7 + 1);
}

typedef struct
{
    uint32_t component;
    Xp3FmtToken tok;
    bool has_token;        // A first presentation modifier was given and understood.
    bool explicit_first;   // A first presentation modifier was given.
    uint32_t second;       // The second presentation modifier, or 0.
    int min_width, max_width;  // -1 when not given or *.
    bool has_width;
    const uint32_t *first;     // The first presentation modifier.
    size_t first_len;
} Xp3FmtMarker;

static bool xp3_fmt_parse_width_number(const uint32_t *c, size_t n, int *out)
{
    if (n == 1 && c[0] == '*')
    {
        *out = -1;
        return true;
    }
    if (n == 0) return false;
    int v = 0;
    for (size_t i = 0; i < n; i++)
    {
        if (c[i] < '0' || c[i] > '9') return false;
        if (v < 100000) v = v * 10 + (int)(c[i] - '0');
    }
    *out = v;
    return true;
}

/** Parse the variable marker c[0..n) without its brackets and whitespace. */
static bool xp3_fmt_parse_marker(const uint32_t *c, size_t n, Xp3FmtMarker *m, Xp3FmtErr *e, const char *picture)
{
    memset(m, 0, sizeof(*m));
    m->min_width = -1;
    m->max_width = -1;
    if (n == 0) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has an empty variable marker", picture);
    m->component = c[0];
    // strchr finds the terminating nul too, so a component that is not ASCII is tested first.
    if (m->component == 0 || m->component >= 128 || !strchr("YMDdFWwHhPmsfZzCE", (int)m->component))
    {
        return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has an unknown component", picture);
    }
    size_t comma = n;
    for (size_t i = 1; i < n; i++) if (c[i] == ',') comma = i;
    if (comma < n)
    {
        m->has_width = true;
        size_t dash = n;
        for (size_t i = comma + 1; i < n; i++) if (c[i] == '-') { dash = i; break; }
        if (!xp3_fmt_parse_width_number(c + comma + 1, dash - comma - 1, &m->min_width) ||
            (dash < n && !xp3_fmt_parse_width_number(c + dash + 1, n - dash - 1, &m->max_width)))
        {
            return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has an invalid width modifier", picture);
        }
        if (m->min_width == 0 || m->max_width == 0 || (m->max_width > 0 && m->min_width > 0 && m->max_width < m->min_width))
        {
            return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has an invalid width modifier", picture);
        }
    }
    const uint32_t *p = c + 1;
    size_t pn = comma - 1;
    if (pn > 1 && (p[pn - 1] == 'a' || p[pn - 1] == 't' || p[pn - 1] == 'c' || p[pn - 1] == 'o'))
    {
        m->second = p[pn - 1];
        pn--;
    }
    m->first = p;
    m->first_len = pn;
    if (pn > 0 && m->component == 'f')
    {
        // The pattern of the fractional seconds is checked reversed (xp3_fmt_put_fraction).
        m->explicit_first = true;
        bool digit = false;
        for (size_t i = 0; i < pn; i++) if (xp3_digit_zero(p[i]) || p[i] == '#') digit = true;
        if (digit && pn < 128)
        {
            uint32_t rev[128];
            for (size_t i = 0; i < pn; i++) rev[i] = p[pn - 1 - i];
            Xp3FmtToken t;
            if (!xp3_fmt_parse_decimal(rev, pn, &t))
            {
                return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has an invalid pattern of fractional seconds", picture);
            }
        }
    }
    else if (pn > 0)
    {
        m->explicit_first = true;
        int r = xp3_fmt_parse_token(p, pn, true, &m->tok);
        if (r < 0) return xp3_fmt_error(e, XP3_FMT_PICTURE, "the picture \"%s\" has an invalid decimal digit pattern", picture);
        m->has_token = r > 0;
    }
    return true;
}

/** The default first presentation modifier of the component. */
static void xp3_fmt_default_presentation(uint32_t component, Xp3FmtToken *t)
{
    switch (component)
    {
    case 'F': case 'P': case 'C': case 'E':
        memset(t, 0, sizeof(*t));
        t->kind = XP3_TOK_NAME;
        t->lcase = XP3_CASE_LOWER;
        return;
    case 'm': case 's':
        xp3_fmt_default_token(t, 2);
        return;
    }
    xp3_fmt_default_token(t, 1);
}

/** Write a name with the case and the width of the marker. */
static void xp3_fmt_put_name(Xp3FmtBuf *b, const char *full, const char *abbrev, const Xp3FmtMarker *m, Xp3FmtCase lcase)
{
    char name[64];
    snprintf(name, sizeof(name), "%s", full);
    int max = m->max_width;
    if (max > 0 && (int)strlen(name) > max)
    {
        if (abbrev) snprintf(name, sizeof(name), "%s", abbrev);
        if ((int)strlen(name) > max) name[max] = 0;
    }
    size_t start = b->n;
    xp3_fmt_str(b, name);
    if (!b->oom) xp3_fmt_apply_case(b, start, lcase);
    if (m->min_width > 0 && (int)strlen(name) < m->min_width) xp3_fmt_spaces(b, (size_t)(m->min_width - (int)strlen(name)));
}

/** Write an integer component: the marker's token, adjusted to the width, or the default. */
static void xp3_fmt_put_component(Xp3FmtBuf *b, int64_t value, const Xp3FmtMarker *m, const Xp3FmtToken *def)
{
    Xp3FmtToken t = m->has_token && m->tok.kind != XP3_TOK_NAME ? m->tok : *def;
    if (t.kind == XP3_TOK_NAME) xp3_fmt_default_token(&t, 1);
    if (m->second == 'o') t.ordinal = true;
    char ds[24];
    xp3_fmt_u64_digits((uint64_t)(value < 0 ? -value : value), ds);
    if (t.kind == XP3_TOK_DECIMAL && m->has_width && m->min_width > 0 && t.num_groups == 0 && t.mandatory < m->min_width)
    {
        int total = t.mandatory + t.optional;
        t.mandatory = m->min_width;
        t.optional = total > t.mandatory ? total - t.mandatory : 0;
    }
    size_t start = b->n;
    if (value < 0) xp3_fmt_str(b, "-");
    xp3_fmt_put_integer(b, ds, &t);
    if (t.kind != XP3_TOK_DECIMAL && m->min_width > 0)
    {
        // Count the characters written.
        size_t chars = 0;
        for (size_t i = start; i < b->n; i++) if (((unsigned char)b->s[i] & 0xC0) != 0x80) chars++;
        if ((int)chars < m->min_width) xp3_fmt_spaces(b, (size_t)m->min_width - chars);
    }
}

/** The fractional seconds (F&O 9.8.4.5). */
static void xp3_fmt_put_fraction(Xp3FmtBuf *b, uint32_t nanos, const Xp3FmtMarker *m)
{
    // The pattern is the first presentation modifier reversed, a valid decimal digit
    // pattern (checked when parsed); otherwise the default 1.
    Xp3FmtToken t;
    bool single = true;
    bool ok = false;
    if (m->explicit_first && m->first_len > 0 && m->first_len < 128)
    {
        uint32_t rev[128];
        for (size_t i = 0; i < m->first_len; i++) rev[i] = m->first[m->first_len - 1 - i];
        if (xp3_fmt_parse_decimal(rev, m->first_len, &t))
        {
            ok = true;
            single = t.mandatory == 1 && t.optional == 0 && t.num_groups == 0;
        }
    }
    if (!ok) xp3_fmt_default_token(&t, 1);
    int mandatory = t.mandatory;
    int total = t.mandatory + t.optional;
    // A single digit means as many digits as there are.
    if (single) total = XP3_FMT_UNLIMITED;
    if (m->has_width)
    {
        // The width does not lower the mandatory digits of the pattern, [f111,2-2] is 123.
        if (m->min_width > mandatory) mandatory = m->min_width;
        total = m->max_width > 0 ? m->max_width : XP3_FMT_UNLIMITED;
        if (total < mandatory) total = mandatory;
    }
    char ds[16];
    snprintf(ds, sizeof(ds), "%09u", nanos);
    int len = 9;
    if (len > total) len = total;
    // The digits are truncated, then the trailing zeros beyond the mandatory ones dropped.
    while (len > mandatory && len > 0 && ds[len - 1] == '0') len--;
    int out = len < mandatory ? mandatory : len;
    for (int i = 0; i < out; i++)
    {
        uint32_t sep;
        // The positions of the reversed pattern count from the left of the fraction.
        if (i > 0 && xp3_fmt_group_at(&t, i, &sep)) xp3_fmt_cp(b, sep);
        int d = i < len ? ds[i] - '0' : 0;
        xp3_fmt_cp(b, t.zero + (uint32_t)d);
    }
}

/** The timezone (F&O 9.8.4.6). */
static void xp3_fmt_put_timezone(Xp3FmtBuf *b, const Xp3DateTime *v, const Xp3FmtMarker *m)
{
    size_t start = b->n;
    bool military = m->explicit_first && m->first_len == 1 && m->first[0] == 'Z';
    if (!v->has_tz)
    {
        if (military) xp3_fmt_str(b, "J");
        return;
    }
    int tz = v->tz;
    int atz = tz < 0 ? -tz : tz;
    int hours = atz / 60, minutes = atz % 60;
    if (military && minutes == 0 && hours <= 12)
    {
        static const char east[] = "ZABCDEFGHIKLM";
        static const char west[] = "ZNOPQRSTUVWXY";
        char s[2] = { tz >= 0 ? east[hours] : west[hours], 0 };
        xp3_fmt_str(b, s);
        return;
    }
    if (m->component == 'z') xp3_fmt_str(b, "GMT");
    Xp3FmtToken t;
    bool numeric = m->has_token && m->tok.kind == XP3_TOK_DECIMAL && !military;
    if (numeric) t = m->tok;
    if (numeric && m->second == 't' && tz == 0)
    {
        xp3_fmt_str(b, "Z");
        return;
    }
    uint32_t zero = numeric ? t.zero : '0';
    int digits = numeric ? t.mandatory + t.optional : 4;
    bool grouped = numeric ? t.num_groups > 0 : true;
    uint32_t sepc = numeric && t.num_groups ? t.group_char[0] : ':';
    int hour_width = 2;
    if (numeric && grouped)
    {
        // The mandatory digits before the separator.
        hour_width = t.mandatory - t.group_pos[0];
        if (hour_width < 1) hour_width = 1;
    }
    else if (numeric) hour_width = digits <= 2 ? t.mandatory : (t.mandatory > 2 ? t.mandatory - 2 : 1);
    xp3_fmt_str(b, tz < 0 ? "-" : "+");
    char hs[24];
    xp3_fmt_u64_digits((uint64_t)hours, hs);
    for (int i = (int)strlen(hs); i < hour_width; i++) xp3_fmt_cp(b, zero);
    for (char *p = hs; *p; p++) xp3_fmt_cp(b, zero + (uint32_t)(*p - '0'));
    bool show_minutes = grouped || digits >= 3 || minutes != 0;
    if (show_minutes)
    {
        if (grouped) xp3_fmt_cp(b, sepc);
        else if (digits <= 2) xp3_fmt_cp(b, ':');
        xp3_fmt_cp(b, zero + (uint32_t)(minutes / 10));
        xp3_fmt_cp(b, zero + (uint32_t)(minutes % 10));
    }
    if (m->min_width > 0)
    {
        size_t chars = 0;
        for (size_t i = start; i < b->n; i++) if (((unsigned char)b->s[i] & 0xC0) != 0x80) chars++;
        if ((int)chars < m->min_width) xp3_fmt_spaces(b, (size_t)m->min_width - chars);
    }
}

static bool xp3_fmt_is_english(const char *language)
{
    return (language[0] == 'e' || language[0] == 'E') && (language[1] == 'n' || language[1] == 'N') &&
        (language[2] == 0 || language[2] == '-' || language[2] == '_');
}

/** Write one component of the value with the marker. */
static bool xp3_fmt_put_marker(Xp3FmtBuf *b, const Xp3DateTime *v, Xp3DateKind kind, const Xp3FmtMarker *m, bool iso,
                               Xp3FmtErr *e, const char *picture)
{
    bool has_date = kind != XP3_DT_TIME;
    bool has_time = kind != XP3_DT_DATE;
    uint32_t comp = m->component;
    if ((strchr("YMDdFWwE", (int)comp) && !has_date) || (strchr("HhPmsf", (int)comp) && !has_time))
    {
        return xp3_fmt_error(e, XP3_FMT_COMPONENT, "the picture \"%s\" uses the component %c that the value does not have", picture,
                             (char)comp);
    }
    Xp3FmtToken def;
    xp3_fmt_default_presentation(comp, &def);
    bool by_name = m->has_token ? m->tok.kind == XP3_TOK_NAME : def.kind == XP3_TOK_NAME;
    Xp3FmtCase lcase = m->has_token && m->tok.kind == XP3_TOK_NAME ? m->tok.lcase : XP3_CASE_LOWER;
    int64_t year = v->year;
    bool bc = !iso && year < 0;
    switch (comp)
    {
    case 'Y':
    {
        // A negative year is shown as its absolute value, -55 is 55 BC (as QT3
        // format-date-en141 expects; there is no year zero shift).
        int64_t y = year < 0 ? -year : year;
        int digits = -1;
        if (m->has_width && m->max_width > 0) digits = m->max_width;
        else if (m->has_token && m->tok.kind == XP3_TOK_DECIMAL && m->tok.mandatory + m->tok.optional >= 2)
        {
            digits = m->tok.mandatory + m->tok.optional;
        }
        if (digits > 0 && digits < 18)
        {
            int64_t mod = 1;
            for (int i = 0; i < digits; i++) mod *= 10;
            y %= mod;
        }
        xp3_fmt_put_component(b, y, m, &def);
        return true;
    }
    case 'M':
        if (by_name) xp3_fmt_put_name(b, xp3_fmt_months[v->month - 1], NULL, m, lcase);
        else xp3_fmt_put_component(b, v->month, m, &def);
        return true;
    case 'D':
        xp3_fmt_put_component(b, v->day, m, &def);
        return true;
    case 'd':
        xp3_fmt_put_component(b, xp3_fmt_days_from_civil(v->year, v->month, v->day) -
                              xp3_fmt_days_from_civil(v->year, 1, 1) + 1, m, &def);
        return true;
    case 'F':
    {
        int wd = xp3_fmt_weekday(xp3_fmt_days_from_civil(v->year, v->month, v->day));
        if (by_name)
        {
            const char *abbrev = xp3_fmt_day_abbrev[wd - 1];
            Xp3FmtMarker mm = *m;
            // A name of two letters at least.
            if (mm.max_width > 0 && mm.max_width < 2) mm.max_width = 2;
            xp3_fmt_put_name(b, xp3_fmt_days[wd - 1], abbrev, &mm, lcase);
        }
        else xp3_fmt_put_component(b, wd, m, &def);
        return true;
    }
    case 'W': case 'w':
    {
        int wy, wm;
        xp3_fmt_weeks(v, &wy, &wm);
        xp3_fmt_put_component(b, comp == 'W' ? wy : wm, m, &def);
        return true;
    }
    case 'H':
        xp3_fmt_put_component(b, v->hour, m, &def);
        return true;
    case 'h':
        xp3_fmt_put_component(b, v->hour % 12 == 0 ? 12 : v->hour % 12, m, &def);
        return true;
    case 'P':
        if (by_name)
        {
            bool dots = m->min_width >= 4;
            Xp3FmtMarker mm = *m;
            mm.min_width = 0;
            xp3_fmt_put_name(b, v->hour < 12 ? (dots ? "a.m." : "am") : (dots ? "p.m." : "pm"), NULL, &mm, lcase);
        }
        else xp3_fmt_put_component(b, v->hour < 12 ? 0 : 1, m, &def);
        return true;
    case 'm':
        xp3_fmt_put_component(b, v->minute, m, &def);
        return true;
    case 's':
        xp3_fmt_put_component(b, v->second, m, &def);
        return true;
    case 'f':
        xp3_fmt_put_fraction(b, v->nanos, m);
        return true;
    case 'Z': case 'z':
        xp3_fmt_put_timezone(b, v, m);
        return true;
    case 'C':
        xp3_fmt_put_name(b, iso ? "ISO" : "AD", NULL, m, by_name ? lcase : XP3_CASE_UPPER);
        return true;
    case 'E':
        if (iso)
        {
            if (year < 0) xp3_fmt_str(b, "-");
            return true;
        }
        xp3_fmt_put_name(b, bc ? "BC" : "AD", NULL, m, by_name && m->has_token ? lcase : XP3_CASE_UPPER);
        return true;
    }
    return true;
}

char *xp3_format_date(const Xp3DateTime *value, Xp3DateKind kind, const char *picture, const char *language,
                      const char *calendar, Xp3FmtStatus *status, char *error, size_t error_size)
{
    Xp3FmtErr e = { XP3_FMT_OK, error, error_size };
    Xp3FmtBuf b = { NULL, 0, 0, false };
    static const char *calendars[] =
    {
        "AD", "AH", "AME", "AM", "AP", "AS", "BE", "CB", "CE", "CL", "CS", "EE", "FE", "ISO", "JE", "KE", "KY",
        "ME", "MS", "NS", "OS", "RS", "SE", "SH", "SS", "TE", "VE", "VS",
    };
    bool iso = false;
    if (calendar)
    {
        bool known = false;
        for (size_t i = 0; i < sizeof(calendars) / sizeof(calendars[0]) && !known; i++) known = !strcmp(calendars[i], calendar);
        if (calendar[0] && !known)
        {
            xp3_fmt_error(&e, XP3_FMT_PICTURE, "the calendar %s is not known", calendar);
            return xp3_fmt_finish(&b, &e, status);
        }
        if (!strcmp(calendar, "ISO")) iso = true;
        else if (strcmp(calendar, "AD") && strcmp(calendar, "CE")) xp3_fmt_str(&b, "[Calendar: AD]");
    }
    if (language && language[0] && !xp3_fmt_is_english(language)) xp3_fmt_str(&b, "[Language: en]");
    size_t n;
    uint32_t *c = xp3_fmt_decode(picture, &n);
    if (!c)
    {
        xp3_fmt_error(&e, XP3_FMT_MEMORY, "out of memory");
        return xp3_fmt_finish(&b, &e, status);
    }
    uint32_t *marker = (uint32_t*)malloc((n + 1) * sizeof(uint32_t));
    if (!marker) xp3_fmt_error(&e, XP3_FMT_MEMORY, "out of memory");
    for (size_t i = 0; i < n && e.status == XP3_FMT_OK;)
    {
        if (c[i] == '[' && i + 1 < n && c[i + 1] == '[')
        {
            xp3_fmt_cp(&b, '[');
            i += 2;
            continue;
        }
        if (c[i] == ']')
        {
            if (i + 1 < n && c[i + 1] == ']')
            {
                xp3_fmt_cp(&b, ']');
                i += 2;
                continue;
            }
            xp3_fmt_error(&e, XP3_FMT_PICTURE, "the picture \"%s\" has a ] that is not doubled", picture);
            break;
        }
        if (c[i] != '[')
        {
            xp3_fmt_cp(&b, c[i]);
            i++;
            continue;
        }
        size_t k = i + 1;
        size_t mn = 0;
        while (k < n && c[k] != ']')
        {
            if (c[k] != ' ' && c[k] != '\t' && c[k] != '\n' && c[k] != '\r') marker[mn++] = c[k];
            k++;
        }
        if (k == n)
        {
            xp3_fmt_error(&e, XP3_FMT_PICTURE, "the picture \"%s\" has a [ without ]", picture);
            break;
        }
        Xp3FmtMarker m;
        if (!xp3_fmt_parse_marker(marker, mn, &m, &e, picture)) break;
        if (!xp3_fmt_put_marker(&b, value, kind, &m, iso, &e, picture)) break;
        i = k + 1;
    }
    free(marker);
    free(c);
    return xp3_fmt_finish(&b, &e, status);
}

#undef XP3_FMT_MAX_GROUPS
#undef XP3_FMT_UNLIMITED

#endif // XML_XPATH31_FORMAT_MODULE
