/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The exact numbers of XPath 3.1, see xml_xpath31_decimal.h. */

#ifndef BUILDING_DIST_XMQ

#include"xml_xpath31_decimal.h"

#include<math.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#endif

#ifdef XML_XPATH31_DECIMAL_MODULE

// Wide unsigned integers of 32 bit limbs, the least significant first. 768 bits hold the
// widest intermediate value: a 128 bit coefficient times 10^170 in a division.
#define XP3_BIG_LIMBS 24
// The most decimal digits that always fit in a Xp3Big (10^231 < 2^768).
#define XP3_BIG_DIGITS 231

typedef struct
{
    uint32_t l[XP3_BIG_LIMBS];
} Xp3Big;

static void xp3_big_zero(Xp3Big *b)
{
    memset(b, 0, sizeof(*b));
}

static void xp3_big_from_u128(Xp3Big *b, Xp3U128 v)
{
    xp3_big_zero(b);
    b->l[0] = (uint32_t)v.lo;
    b->l[1] = (uint32_t)(v.lo >> 32);
    b->l[2] = (uint32_t)v.hi;
    b->l[3] = (uint32_t)(v.hi >> 32);
}

static bool xp3_big_fits_u128(const Xp3Big *b)
{
    for (int i = 4; i < XP3_BIG_LIMBS; i++) if (b->l[i]) return false;
    return true;
}

static Xp3U128 xp3_big_to_u128(const Xp3Big *b)
{
    Xp3U128 v;
    v.lo = (uint64_t)b->l[0] | ((uint64_t)b->l[1] << 32);
    v.hi = (uint64_t)b->l[2] | ((uint64_t)b->l[3] << 32);
    return v;
}

static bool xp3_big_is_zero(const Xp3Big *b)
{
    for (int i = 0; i < XP3_BIG_LIMBS; i++) if (b->l[i]) return false;
    return true;
}

static bool xp3_big_is_odd(const Xp3Big *b)
{
    return b->l[0] & 1;
}

/** b = b * m + a, false on overflow. */
static bool xp3_big_mul_add_small(Xp3Big *b, uint32_t m, uint32_t a)
{
    uint64_t carry = a;
    for (int i = 0; i < XP3_BIG_LIMBS; i++)
    {
        uint64_t t = (uint64_t)b->l[i] * m + carry;
        b->l[i] = (uint32_t)t;
        carry = t >> 32;
    }
    return carry == 0;
}

/** b = b / d, returns the remainder. */
static uint32_t xp3_big_divmod_small(Xp3Big *b, uint32_t d)
{
    uint64_t rem = 0;
    for (int i = XP3_BIG_LIMBS - 1; i >= 0; i--)
    {
        uint64_t cur = (rem << 32) | b->l[i];
        b->l[i] = (uint32_t)(cur / d);
        rem = cur % d;
    }
    return (uint32_t)rem;
}

static int xp3_big_cmp(const Xp3Big *a, const Xp3Big *b)
{
    for (int i = XP3_BIG_LIMBS - 1; i >= 0; i--)
    {
        if (a->l[i] != b->l[i]) return a->l[i] < b->l[i] ? -1 : 1;
    }
    return 0;
}

/** r = a + b, false on overflow. r may be a or b. */
static bool xp3_big_add(Xp3Big *r, const Xp3Big *a, const Xp3Big *b)
{
    uint64_t carry = 0;
    for (int i = 0; i < XP3_BIG_LIMBS; i++)
    {
        uint64_t t = (uint64_t)a->l[i] + b->l[i] + carry;
        r->l[i] = (uint32_t)t;
        carry = t >> 32;
    }
    return carry == 0;
}

/** r = a - b, where a >= b. r may be a or b. */
static void xp3_big_sub(Xp3Big *r, const Xp3Big *a, const Xp3Big *b)
{
    int64_t borrow = 0;
    for (int i = 0; i < XP3_BIG_LIMBS; i++)
    {
        int64_t t = (int64_t)a->l[i] - (int64_t)b->l[i] - borrow;
        borrow = t < 0;
        r->l[i] = (uint32_t)(t + (borrow ? ((int64_t)1 << 32) : 0));
    }
}

/** r = a * b, false on overflow. */
static bool xp3_big_mul(Xp3Big *r, const Xp3Big *a, const Xp3Big *b)
{
    uint32_t t[2 * XP3_BIG_LIMBS];
    memset(t, 0, sizeof(t));
    for (int i = 0; i < XP3_BIG_LIMBS; i++)
    {
        if (!a->l[i]) continue;
        uint64_t carry = 0;
        for (int j = 0; j < XP3_BIG_LIMBS; j++)
        {
            uint64_t p = (uint64_t)a->l[i] * b->l[j] + t[i + j] + carry;
            t[i + j] = (uint32_t)p;
            carry = p >> 32;
        }
        t[i + XP3_BIG_LIMBS] = (uint32_t)carry;
    }
    for (int i = XP3_BIG_LIMBS; i < 2 * XP3_BIG_LIMBS; i++) if (t[i]) return false;
    memcpy(r->l, t, sizeof(r->l));
    return true;
}

static int xp3_big_bit_length(const Xp3Big *b)
{
    for (int i = XP3_BIG_LIMBS - 1; i >= 0; i--)
    {
        if (b->l[i])
        {
            int n = 32;
            while (!(b->l[i] & ((uint32_t)1 << (n - 1)))) n--;
            return i * 32 + n;
        }
    }
    return 0;
}

/** q = a / b and r = a % b, b is not zero. */
static void xp3_big_divmod(const Xp3Big *a, const Xp3Big *b, Xp3Big *q, Xp3Big *r)
{
    if (xp3_big_bit_length(b) <= 32)
    {
        *q = *a;
        uint32_t rem = xp3_big_divmod_small(q, b->l[0]);
        xp3_big_zero(r);
        r->l[0] = rem;
        return;
    }
    // Long division, one bit at a time.
    Xp3Big quot, rem;
    xp3_big_zero(&quot);
    xp3_big_zero(&rem);
    for (int bit = xp3_big_bit_length(a) - 1; bit >= 0; bit--)
    {
        // rem = rem * 2 + the bit of a.
        uint32_t carry = (a->l[bit / 32] >> (bit % 32)) & 1;
        for (int i = 0; i < XP3_BIG_LIMBS; i++)
        {
            uint32_t next = rem.l[i] >> 31;
            rem.l[i] = (rem.l[i] << 1) | carry;
            carry = next;
        }
        if (xp3_big_cmp(&rem, b) >= 0)
        {
            xp3_big_sub(&rem, &rem, b);
            quot.l[bit / 32] |= (uint32_t)1 << (bit % 32);
        }
    }
    *q = quot;
    *r = rem;
}

/** b = b * 10^n, false on overflow. */
static bool xp3_big_mul_pow10(Xp3Big *b, int n)
{
    for (; n >= 9; n -= 9) if (!xp3_big_mul_add_small(b, 1000000000u, 0)) return false;
    uint32_t m = 1;
    for (; n > 0; n--) m *= 10;
    return xp3_big_mul_add_small(b, m, 0);
}

/** Whether a value rounded away from digits of the remainder is rounded up in magnitude.
    half is the remainder compared with half of the unit (-1, 0, 1), nonzero tells whether
    the remainder is not zero. */
static bool xp3_round_up(Xp3Rounding mode, bool neg, int half, bool nonzero, bool odd)
{
    switch (mode)
    {
    case XP3_ROUND_DOWN: return false;
    case XP3_ROUND_FLOOR: return neg && nonzero;
    case XP3_ROUND_CEILING: return !neg && nonzero;
    case XP3_ROUND_HALF_DOWN: return half > 0;
    case XP3_ROUND_HALF_UP: return half >= 0 && nonzero;
    case XP3_ROUND_HALF_CEILING: return half > 0 || (half == 0 && nonzero && !neg);
    case XP3_ROUND_HALF_EVEN: return half > 0 || (half == 0 && nonzero && odd);
    }
    return false;
}

/** m = m / 10^k rounded by mode, neg is the sign of the value. */
static void xp3_big_shift_round(Xp3Big *m, int k, bool neg, Xp3Rounding mode)
{
    if (k <= 0) return;
    if (k > XP3_BIG_DIGITS)
    {
        // m < 10^231 is less than half of 10^k.
        bool nonzero = !xp3_big_is_zero(m);
        xp3_big_zero(m);
        if (xp3_round_up(mode, neg, -1, nonzero, false)) m->l[0] = 1;
        return;
    }
    Xp3Big p, q, r;
    xp3_big_zero(&p);
    p.l[0] = 1;
    xp3_big_mul_pow10(&p, k);
    xp3_big_divmod(m, &p, &q, &r);
    bool nonzero = !xp3_big_is_zero(&r);
    Xp3Big twice;
    xp3_big_add(&twice, &r, &r);
    int half = xp3_big_cmp(&twice, &p);
    if (xp3_round_up(mode, neg, half, nonzero, xp3_big_is_odd(&q)))
    {
        xp3_big_mul_add_small(&q, 1, 1);
    }
    *m = q;
}

static Xp3U128 xp3_u128(uint64_t hi, uint64_t lo)
{
    Xp3U128 v;
    v.hi = hi;
    v.lo = lo;
    return v;
}

static Xp3Dec xp3_dec_normalize(Xp3Dec d)
{
    if (d.coef.hi == 0 && d.coef.lo == 0)
    {
        d.scale = 0;
        d.neg = false;
        return d;
    }
    if (d.scale == 0) return d;
    Xp3Big b;
    xp3_big_from_u128(&b, d.coef);
    while (d.scale > 0)
    {
        Xp3Big t = b;
        if (xp3_big_divmod_small(&t, 10) != 0) break;
        b = t;
        d.scale--;
    }
    d.coef = xp3_big_to_u128(&b);
    return d;
}

/** Make a value of m / 10^scale with as many digits after the point as fit. */
static Xp3DecStatus xp3_dec_fit(Xp3Big m, int scale, bool neg, Xp3Rounding mode, Xp3Dec *out)
{
    if (scale > XP3_DEC_MAX_SCALE)
    {
        xp3_big_shift_round(&m, scale - XP3_DEC_MAX_SCALE, neg, mode);
        scale = XP3_DEC_MAX_SCALE;
    }
    if (scale < 0)
    {
        if (!xp3_big_mul_pow10(&m, -scale)) return XP3_DEC_OVERFLOW;
        scale = 0;
    }
    if (!xp3_big_fits_u128(&m))
    {
        // Round away as few digits as needed, in one rounding.
        int k = 1;
        for (;; k++)
        {
            if (k > scale) return XP3_DEC_OVERFLOW;
            Xp3Big t = m;
            xp3_big_shift_round(&t, k, neg, mode);
            if (xp3_big_fits_u128(&t))
            {
                m = t;
                break;
            }
        }
        scale -= k;
    }
    Xp3Dec d;
    d.coef = xp3_big_to_u128(&m);
    d.scale = scale;
    d.neg = neg;
    *out = xp3_dec_normalize(d);
    return XP3_DEC_OK;
}

Xp3Dec xp3_dec_from_uint64(uint64_t u)
{
    Xp3Dec d;
    d.coef = xp3_u128(0, u);
    d.scale = 0;
    d.neg = false;
    return d;
}

Xp3Dec xp3_dec_from_int64(int64_t i)
{
    // The magnitude of INT64_MIN does not fit in an int64.
    uint64_t mag = i < 0 ? (uint64_t)(-(i + 1)) + 1 : (uint64_t)i;
    Xp3Dec d = xp3_dec_from_uint64(mag);
    d.neg = i < 0;
    return d;
}

bool xp3_dec_to_int64(Xp3Dec d, int64_t *out)
{
    if (d.scale != 0 || d.coef.hi != 0) return false;
    uint64_t mag = d.coef.lo;
    if (d.neg)
    {
        if (mag > (uint64_t)INT64_MAX + 1) return false;
        *out = mag == (uint64_t)INT64_MAX + 1 ? INT64_MIN : -(int64_t)mag;
        return true;
    }
    if (mag > (uint64_t)INT64_MAX) return false;
    *out = (int64_t)mag;
    return true;
}

bool xp3_dec_is_zero(Xp3Dec d)
{
    return d.coef.hi == 0 && d.coef.lo == 0;
}

bool xp3_dec_is_integer(Xp3Dec d)
{
    return d.scale == 0;
}

Xp3Dec xp3_dec_neg(Xp3Dec d)
{
    if (!xp3_dec_is_zero(d)) d.neg = !d.neg;
    return d;
}

Xp3Dec xp3_dec_abs(Xp3Dec d)
{
    d.neg = false;
    return d;
}

Xp3DecStatus xp3_dec_parse(const char *s, size_t len, bool integer, Xp3Dec *out)
{
    const char *p = s, *end = s + len;
    bool neg = false;
    if (p < end && (*p == '+' || *p == '-'))
    {
        neg = *p == '-';
        p++;
    }
    Xp3Big m;
    xp3_big_zero(&m);
    int digits = 0, scale = 0;
    bool point = false, overflow = false;
    for (; p < end; p++)
    {
        if (*p == '.' && !point && !integer)
        {
            point = true;
            continue;
        }
        if (*p < '0' || *p > '9') return XP3_DEC_SYNTAX;
        digits++;
        // Digits far after the point cannot change the value that fits.
        if (point && scale > XP3_DEC_MAX_SCALE + 2) continue;
        if (!xp3_big_mul_add_small(&m, 10, (uint32_t)(*p - '0'))) overflow = true;
        if (point) scale++;
    }
    if (digits == 0) return XP3_DEC_SYNTAX;
    if (overflow) return XP3_DEC_OVERFLOW;
    return xp3_dec_fit(m, scale, neg, XP3_ROUND_HALF_DOWN, out);
}

void xp3_dec_to_string(Xp3Dec d, char *buf, size_t size)
{
    char digits[48];
    size_t n = 0;
    Xp3Big b;
    xp3_big_from_u128(&b, d.coef);
    do
    {
        digits[n++] = (char)('0' + xp3_big_divmod_small(&b, 10));
    } while (!xp3_big_is_zero(&b));
    // digits holds the coefficient, least significant first.
    char out[XP3_DEC_STRING_SIZE];
    size_t o = 0;
    if (d.neg) out[o++] = '-';
    if ((int)n <= d.scale)
    {
        out[o++] = '0';
        out[o++] = '.';
        for (int i = d.scale; i > (int)n; i--) out[o++] = '0';
        for (size_t i = n; i > 0; i--) out[o++] = digits[i - 1];
    }
    else
    {
        for (size_t i = n; i > 0; i--)
        {
            out[o++] = digits[i - 1];
            if ((int)(i - 1) == d.scale && d.scale > 0) out[o++] = '.';
        }
    }
    out[o] = 0;
    snprintf(buf, size, "%s", out);
}

Xp3DecStatus xp3_dec_from_double(double d, Xp3Dec *out)
{
    if (d == 0)
    {
        *out = xp3_dec_from_int64(0);
        return XP3_DEC_OK;
    }
    // The 38 significant digits of the exact binary value, correctly rounded by printf.
    char buf[64];
    snprintf(buf, sizeof(buf), "%.37e", fabs(d));
    Xp3Big m;
    xp3_big_zero(&m);
    const char *p = buf;
    for (; *p && *p != 'e'; p++)
    {
        if (*p >= '0' && *p <= '9') xp3_big_mul_add_small(&m, 10, (uint32_t)(*p - '0'));
    }
    int exponent = *p == 'e' ? atoi(p + 1) : 0;
    return xp3_dec_fit(m, 37 - exponent, d < 0, XP3_ROUND_HALF_DOWN, out);
}

double xp3_dec_to_double(Xp3Dec d)
{
    char buf[XP3_DEC_STRING_SIZE];
    xp3_dec_to_string(d, buf, sizeof(buf));
    return strtod(buf, NULL);
}

/** The coefficients of a and b as Xp3Big with the same scale, the larger of the two. */
static int xp3_dec_align(Xp3Dec a, Xp3Dec b, Xp3Big *x, Xp3Big *y)
{
    int scale = a.scale > b.scale ? a.scale : b.scale;
    xp3_big_from_u128(x, a.coef);
    xp3_big_from_u128(y, b.coef);
    // A coefficient below 2^128 times at most 10^76 fits in 768 bits.
    xp3_big_mul_pow10(x, scale - a.scale);
    xp3_big_mul_pow10(y, scale - b.scale);
    return scale;
}

int xp3_dec_cmp(Xp3Dec a, Xp3Dec b)
{
    if (a.neg != b.neg) return a.neg ? -1 : 1;
    Xp3Big x, y;
    xp3_dec_align(a, b, &x, &y);
    int r = xp3_big_cmp(&x, &y);
    return a.neg ? -r : r;
}

Xp3DecStatus xp3_dec_add(Xp3Dec a, Xp3Dec b, Xp3Dec *out)
{
    Xp3Big x, y, r;
    int scale = xp3_dec_align(a, b, &x, &y);
    bool neg;
    if (a.neg == b.neg)
    {
        xp3_big_add(&r, &x, &y);
        neg = a.neg;
    }
    else if (xp3_big_cmp(&x, &y) >= 0)
    {
        xp3_big_sub(&r, &x, &y);
        neg = a.neg;
    }
    else
    {
        xp3_big_sub(&r, &y, &x);
        neg = b.neg;
    }
    return xp3_dec_fit(r, scale, neg, XP3_ROUND_HALF_DOWN, out);
}

Xp3DecStatus xp3_dec_sub(Xp3Dec a, Xp3Dec b, Xp3Dec *out)
{
    return xp3_dec_add(a, xp3_dec_neg(b), out);
}

Xp3DecStatus xp3_dec_mul(Xp3Dec a, Xp3Dec b, Xp3Dec *out)
{
    Xp3Big x, y, r;
    xp3_big_from_u128(&x, a.coef);
    xp3_big_from_u128(&y, b.coef);
    xp3_big_mul(&r, &x, &y);
    return xp3_dec_fit(r, a.scale + b.scale, a.neg != b.neg, XP3_ROUND_HALF_DOWN, out);
}

Xp3DecStatus xp3_dec_div(Xp3Dec a, Xp3Dec b, Xp3Dec *out)
{
    if (xp3_dec_is_zero(b)) return XP3_DEC_DIV_ZERO;
    int scale = a.scale - b.scale + 18;
    if (scale < 18) scale = 18;
    // a / b = (a.coef * 10^(scale - a.scale + b.scale) / b.coef) / 10^scale
    Xp3Big x, y, q, r;
    xp3_big_from_u128(&x, a.coef);
    xp3_big_from_u128(&y, b.coef);
    xp3_big_mul_pow10(&x, scale - a.scale + b.scale);
    xp3_big_divmod(&x, &y, &q, &r);
    Xp3Big twice;
    xp3_big_add(&twice, &r, &r);
    bool neg = a.neg != b.neg;
    if (xp3_round_up(XP3_ROUND_HALF_DOWN, neg, xp3_big_cmp(&twice, &y), !xp3_big_is_zero(&r), xp3_big_is_odd(&q)))
    {
        xp3_big_mul_add_small(&q, 1, 1);
    }
    return xp3_dec_fit(q, scale, neg, XP3_ROUND_HALF_DOWN, out);
}

Xp3DecStatus xp3_dec_idiv(Xp3Dec a, Xp3Dec b, Xp3Dec *out)
{
    if (xp3_dec_is_zero(b)) return XP3_DEC_DIV_ZERO;
    Xp3Big x, y, q, r;
    xp3_dec_align(a, b, &x, &y);
    xp3_big_divmod(&x, &y, &q, &r);
    return xp3_dec_fit(q, 0, a.neg != b.neg, XP3_ROUND_DOWN, out);
}

Xp3DecStatus xp3_dec_mod(Xp3Dec a, Xp3Dec b, Xp3Dec *out)
{
    if (xp3_dec_is_zero(b)) return XP3_DEC_DIV_ZERO;
    Xp3Big x, y, q, r;
    int scale = xp3_dec_align(a, b, &x, &y);
    xp3_big_divmod(&x, &y, &q, &r);
    return xp3_dec_fit(r, scale, a.neg, XP3_ROUND_DOWN, out);
}

Xp3DecStatus xp3_dec_quantize(Xp3Dec d, int scale, Xp3Rounding mode, Xp3Dec *out)
{
    if (d.scale <= scale)
    {
        *out = d;
        return XP3_DEC_OK;
    }
    Xp3Big m;
    xp3_big_from_u128(&m, d.coef);
    xp3_big_shift_round(&m, d.scale - scale, d.neg, mode);
    // A negative scale multiplies back, eg 1234 to -2 is 12 then 1200.
    return xp3_dec_fit(m, scale, d.neg, XP3_ROUND_DOWN, out);
}

#undef XP3_BIG_LIMBS
#undef XP3_BIG_DIGITS

#endif // XML_XPATH31_DECIMAL_MODULE
