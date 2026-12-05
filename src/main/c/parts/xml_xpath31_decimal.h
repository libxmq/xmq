/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_DECIMAL_H
#define XML_XPATH31_DECIMAL_H

/* The exact numbers of XPath 3.1: xs:decimal and xs:integer (D80). A value is a coefficient
   of 128 bits (two uint64, up to 38 digits), a scale (the number of digits after the point)
   and a sign: the value is (-1)^neg * coef / 10^scale. An xs:integer has the scale 0.

   The code is portable C without __int128 (which gcc lacks on 32 bit targets): the wider
   intermediate results of multiplication and division use arrays of 32 bit limbs.

   A value is always normalized: no trailing zeros after the point and no negative zero. A
   result with more digits than fit is rounded half down (to the nearest, a tie toward
   zero) as long as there are digits after the point; when the integer part does not fit
   the operation fails with XP3_DEC_OVERFLOW. Division gives max(18, scale(a) - scale(b) +
   18) digits after the point, rounded half down, as Saxon does. */

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

typedef struct Xp3U128
{
    uint64_t hi, lo;
} Xp3U128;

typedef struct Xp3Dec
{
    Xp3U128 coef;
    int scale;
    bool neg;
} Xp3Dec;

typedef enum
{
    XP3_DEC_OK,
    XP3_DEC_OVERFLOW,   // The integer part does not fit in 128 bits.
    XP3_DEC_DIV_ZERO,
    XP3_DEC_SYNTAX,     // Not a lexical form of xs:decimal or xs:integer.
} Xp3DecStatus;

/** How xp3_dec_quantize rounds away digits. */
typedef enum
{
    XP3_ROUND_DOWN,          // Toward zero.
    XP3_ROUND_FLOOR,         // Toward -INF.
    XP3_ROUND_CEILING,       // Toward +INF.
    XP3_ROUND_HALF_DOWN,     // To the nearest, a tie toward zero.
    XP3_ROUND_HALF_UP,       // To the nearest, a tie away from zero.
    XP3_ROUND_HALF_CEILING,  // To the nearest, a tie toward +INF (fn:round).
    XP3_ROUND_HALF_EVEN,     // To the nearest, a tie to the even digit.
} Xp3Rounding;

/** The most digits after the point, more are rounded away. */
#define XP3_DEC_MAX_SCALE 76
/** A buffer of this size holds any value written by xp3_dec_to_string. */
#define XP3_DEC_STRING_SIZE 128

Xp3Dec xp3_dec_from_int64(int64_t i);
Xp3Dec xp3_dec_from_uint64(uint64_t u);
/** The value as an int64, false when it has a fraction or does not fit. */
bool xp3_dec_to_int64(Xp3Dec d, int64_t *out);
/** Parse the lexical form of xs:decimal ([+-]? digits with an optional point) or, when
    integer is true, of xs:integer ([+-]? digits), without any whitespace. */
Xp3DecStatus xp3_dec_parse(const char *s, size_t len, bool integer, Xp3Dec *out);
/** Write the canonical form: no exponent, no trailing zeros, no point for an integer value. */
void xp3_dec_to_string(Xp3Dec d, char *buf, size_t size);
/** The decimal value closest to d, which must be finite. */
Xp3DecStatus xp3_dec_from_double(double d, Xp3Dec *out);
double xp3_dec_to_double(Xp3Dec d);

bool xp3_dec_is_zero(Xp3Dec d);
bool xp3_dec_is_integer(Xp3Dec d);
/** -1, 0 or 1. */
int xp3_dec_cmp(Xp3Dec a, Xp3Dec b);
Xp3Dec xp3_dec_neg(Xp3Dec d);
Xp3Dec xp3_dec_abs(Xp3Dec d);

Xp3DecStatus xp3_dec_add(Xp3Dec a, Xp3Dec b, Xp3Dec *out);
Xp3DecStatus xp3_dec_sub(Xp3Dec a, Xp3Dec b, Xp3Dec *out);
Xp3DecStatus xp3_dec_mul(Xp3Dec a, Xp3Dec b, Xp3Dec *out);
Xp3DecStatus xp3_dec_div(Xp3Dec a, Xp3Dec b, Xp3Dec *out);
/** The quotient truncated toward zero, an integer. */
Xp3DecStatus xp3_dec_idiv(Xp3Dec a, Xp3Dec b, Xp3Dec *out);
/** a - b * (a idiv b), with the sign of a. */
Xp3DecStatus xp3_dec_mod(Xp3Dec a, Xp3Dec b, Xp3Dec *out);
/** Round to scale digits after the point, a negative scale rounds to tens, hundreds... */
Xp3DecStatus xp3_dec_quantize(Xp3Dec d, int scale, Xp3Rounding mode, Xp3Dec *out);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_DECIMAL_MODULE
#endif

#endif // XML_XPATH31_DECIMAL_H
