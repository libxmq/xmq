/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

/**
 * The exact numbers of XPath 3.1: xs:decimal and xs:integer (D80), a port of
 * xml_xpath31_decimal.c.
 *
 * <p>A value is a coefficient of 128 bits (up to 38 digits), a scale (the number of digits
 * after the point) and a sign: the value is (-1)^neg * coef / 10^scale. An xs:integer has the
 * scale 0. The wider intermediate results of multiplication and division use arrays of 32
 * bit limbs, as in C.
 *
 * <p>A value is always normalized: no trailing zeros after the point and no negative zero. A
 * result with more digits than fit is rounded half down (to the nearest, a tie toward zero)
 * as long as there are digits after the point; when the integer part does not fit the
 * operation fails with OVERFLOW. Division gives max(18, scale(a) - scale(b) + 18) digits
 * after the point, rounded half down, as Saxon does.
 */
public final class XPath31Decimal
{
    private XPath31Decimal()
    {
    }

    /** An xs:decimal value (Xp3Dec), never changed. */
    public static final class Dec
    {
        final long hi, lo;   // The coefficient, unsigned.
        final int scale;
        final boolean neg;

        Dec(long hi, long lo, int scale, boolean neg)
        {
            this.hi = hi;
            this.lo = lo;
            this.scale = scale;
            this.neg = neg;
        }
    }

    /** Whether the value is below zero. */
    public static boolean isNegative(Dec d)
    {
        return d.neg;
    }

    // Xp3DecStatus.
    public static final int DEC_OK = 0;
    static final int DEC_OVERFLOW = 1;   // The integer part does not fit in 128 bits.
    static final int DEC_DIV_ZERO = 2;
    static final int DEC_SYNTAX = 3;     // Not a lexical form of xs:decimal or xs:integer.

    // Xp3Rounding, how quantize rounds away digits.
    static final int ROUND_DOWN = 0;          // Toward zero.
    static final int ROUND_FLOOR = 1;         // Toward -INF.
    static final int ROUND_CEILING = 2;       // Toward +INF.
    static final int ROUND_HALF_DOWN = 3;     // To the nearest, a tie toward zero.
    static final int ROUND_HALF_UP = 4;       // To the nearest, a tie away from zero.
    static final int ROUND_HALF_CEILING = 5;  // To the nearest, a tie toward +INF (fn:round).
    static final int ROUND_HALF_EVEN = 6;     // To the nearest, a tie to the even digit.

    /** The most digits after the point, more are rounded away. */
    static final int DEC_MAX_SCALE = 76;

    // Wide unsigned integers of 32 bit limbs, the least significant first. 768 bits hold the
    // widest intermediate value: a 128 bit coefficient times 10^170 in a division.
    private static final int BIG_LIMBS = 24;
    // The most decimal digits that always fit in a Big (10^231 < 2^768).
    private static final int BIG_DIGITS = 231;

    private static final long M32 = 0xFFFFFFFFL;

    /** Xp3Big, the limbs hold unsigned 32 bit values. */
    private static final class Big
    {
        final int[] l = new int[BIG_LIMBS];

        Big copy()
        {
            Big b = new Big();
            System.arraycopy(l, 0, b.l, 0, BIG_LIMBS);
            return b;
        }

        void set(Big b)
        {
            System.arraycopy(b.l, 0, l, 0, BIG_LIMBS);
        }
    }

    private static long u(int limb)
    {
        return limb & M32;
    }

    // xp3_big_zero
    private static void bigZero(Big b)
    {
        java.util.Arrays.fill(b.l, 0);
    }

    // xp3_big_from_u128
    private static void bigFromU128(Big b, long hi, long lo)
    {
        bigZero(b);
        b.l[0] = (int)lo;
        b.l[1] = (int)(lo >>> 32);
        b.l[2] = (int)hi;
        b.l[3] = (int)(hi >>> 32);
    }

    // xp3_big_fits_u128
    private static boolean bigFitsU128(Big b)
    {
        for (int i = 4; i < BIG_LIMBS; i++) if (b.l[i] != 0) return false;
        return true;
    }

    // xp3_big_to_u128, the high half.
    private static long bigHi(Big b)
    {
        return u(b.l[2]) | (u(b.l[3]) << 32);
    }

    // xp3_big_to_u128, the low half.
    private static long bigLo(Big b)
    {
        return u(b.l[0]) | (u(b.l[1]) << 32);
    }

    // xp3_big_is_zero
    private static boolean bigIsZero(Big b)
    {
        for (int i = 0; i < BIG_LIMBS; i++) if (b.l[i] != 0) return false;
        return true;
    }

    // xp3_big_is_odd
    private static boolean bigIsOdd(Big b)
    {
        return (b.l[0] & 1) != 0;
    }

    /** b = b * m + a, false on overflow. m and a are unsigned 32 bit values. */
    // xp3_big_mul_add_small
    private static boolean bigMulAddSmall(Big b, long m, long a)
    {
        long carry = a;
        for (int i = 0; i < BIG_LIMBS; i++)
        {
            // At most (2^32-1)^2 + 2^32-1 < 2^64, compared as unsigned.
            long t = u(b.l[i]) * m + carry;
            b.l[i] = (int)t;
            carry = t >>> 32;
        }
        return carry == 0;
    }

    /** b = b / d, returns the remainder. */
    // xp3_big_divmod_small
    private static long bigDivmodSmall(Big b, long d)
    {
        long rem = 0;
        for (int i = BIG_LIMBS - 1; i >= 0; i--)
        {
            long cur = (rem << 32) | u(b.l[i]);
            b.l[i] = (int)Long.divideUnsigned(cur, d);
            rem = Long.remainderUnsigned(cur, d);
        }
        return rem;
    }

    // xp3_big_cmp
    private static int bigCmp(Big a, Big b)
    {
        for (int i = BIG_LIMBS - 1; i >= 0; i--)
        {
            if (a.l[i] != b.l[i]) return u(a.l[i]) < u(b.l[i]) ? -1 : 1;
        }
        return 0;
    }

    /** r = a + b, false on overflow. r may be a or b. */
    // xp3_big_add
    private static boolean bigAdd(Big r, Big a, Big b)
    {
        long carry = 0;
        for (int i = 0; i < BIG_LIMBS; i++)
        {
            long t = u(a.l[i]) + u(b.l[i]) + carry;
            r.l[i] = (int)t;
            carry = t >>> 32;
        }
        return carry == 0;
    }

    /** r = a - b, where a &gt;= b. r may be a or b. */
    // xp3_big_sub
    private static void bigSub(Big r, Big a, Big b)
    {
        long borrow = 0;
        for (int i = 0; i < BIG_LIMBS; i++)
        {
            long t = u(a.l[i]) - u(b.l[i]) - borrow;
            borrow = t < 0 ? 1 : 0;
            r.l[i] = (int)(t + (borrow != 0 ? (1L << 32) : 0));
        }
    }

    /** r = a * b, false on overflow. */
    // xp3_big_mul
    private static boolean bigMul(Big r, Big a, Big b)
    {
        int[] t = new int[2 * BIG_LIMBS];
        for (int i = 0; i < BIG_LIMBS; i++)
        {
            if (a.l[i] == 0) continue;
            long carry = 0;
            for (int j = 0; j < BIG_LIMBS; j++)
            {
                // At most (2^32-1)^2 + 2 * (2^32-1) = 2^64 - 1, so unsigned arithmetic.
                long p = u(a.l[i]) * u(b.l[j]) + u(t[i + j]) + carry;
                t[i + j] = (int)p;
                carry = p >>> 32;
            }
            t[i + BIG_LIMBS] = (int)carry;
        }
        for (int i = BIG_LIMBS; i < 2 * BIG_LIMBS; i++) if (t[i] != 0) return false;
        System.arraycopy(t, 0, r.l, 0, BIG_LIMBS);
        return true;
    }

    // xp3_big_bit_length
    private static int bigBitLength(Big b)
    {
        for (int i = BIG_LIMBS - 1; i >= 0; i--)
        {
            if (b.l[i] != 0)
            {
                return i * 32 + (32 - Integer.numberOfLeadingZeros(b.l[i]));
            }
        }
        return 0;
    }

    /** q = a / b and r = a % b, b is not zero. */
    // xp3_big_divmod
    private static void bigDivmod(Big a, Big b, Big q, Big r)
    {
        if (bigBitLength(b) <= 32)
        {
            Big t = a.copy();
            long rem = bigDivmodSmall(t, u(b.l[0]));
            q.set(t);
            bigZero(r);
            r.l[0] = (int)rem;
            return;
        }
        // Long division, one bit at a time.
        Big quot = new Big(), rem = new Big();
        for (int bit = bigBitLength(a) - 1; bit >= 0; bit--)
        {
            // rem = rem * 2 + the bit of a.
            int carry = (a.l[bit / 32] >>> (bit % 32)) & 1;
            for (int i = 0; i < BIG_LIMBS; i++)
            {
                int next = rem.l[i] >>> 31;
                rem.l[i] = (rem.l[i] << 1) | carry;
                carry = next;
            }
            if (bigCmp(rem, b) >= 0)
            {
                bigSub(rem, rem, b);
                quot.l[bit / 32] |= 1 << (bit % 32);
            }
        }
        q.set(quot);
        r.set(rem);
    }

    /** b = b * 10^n, false on overflow. */
    // xp3_big_mul_pow10
    private static boolean bigMulPow10(Big b, int n)
    {
        for (; n >= 9; n -= 9) if (!bigMulAddSmall(b, 1000000000L, 0)) return false;
        long m = 1;
        for (; n > 0; n--) m *= 10;
        return bigMulAddSmall(b, m, 0);
    }

    /** Whether a value rounded away from digits of the remainder is rounded up in magnitude.
        half is the remainder compared with half of the unit (-1, 0, 1), nonzero tells whether
        the remainder is not zero. */
    // xp3_round_up
    private static boolean roundUp(int mode, boolean neg, int half, boolean nonzero, boolean odd)
    {
        switch (mode)
        {
        case ROUND_DOWN: return false;
        case ROUND_FLOOR: return neg && nonzero;
        case ROUND_CEILING: return !neg && nonzero;
        case ROUND_HALF_DOWN: return half > 0;
        case ROUND_HALF_UP: return half >= 0 && nonzero;
        case ROUND_HALF_CEILING: return half > 0 || (half == 0 && nonzero && !neg);
        case ROUND_HALF_EVEN: return half > 0 || (half == 0 && nonzero && odd);
        default: return false;
        }
    }

    /** m = m / 10^k rounded by mode, neg is the sign of the value. */
    // xp3_big_shift_round
    private static void bigShiftRound(Big m, int k, boolean neg, int mode)
    {
        if (k <= 0) return;
        if (k > BIG_DIGITS)
        {
            // m < 10^231 is less than half of 10^k.
            boolean nonzero = !bigIsZero(m);
            bigZero(m);
            if (roundUp(mode, neg, -1, nonzero, false)) m.l[0] = 1;
            return;
        }
        Big p = new Big(), q = new Big(), r = new Big();
        p.l[0] = 1;
        bigMulPow10(p, k);
        bigDivmod(m, p, q, r);
        boolean nonzero = !bigIsZero(r);
        Big twice = new Big();
        bigAdd(twice, r, r);
        int half = bigCmp(twice, p);
        if (roundUp(mode, neg, half, nonzero, bigIsOdd(q)))
        {
            bigMulAddSmall(q, 1, 1);
        }
        m.set(q);
    }

    // xp3_dec_normalize
    private static Dec normalize(Dec d)
    {
        if (d.hi == 0 && d.lo == 0)
        {
            return new Dec(0, 0, 0, false);
        }
        if (d.scale == 0) return d;
        Big b = new Big();
        bigFromU128(b, d.hi, d.lo);
        int scale = d.scale;
        while (scale > 0)
        {
            Big t = b.copy();
            if (bigDivmodSmall(t, 10) != 0) break;
            b = t;
            scale--;
        }
        return new Dec(bigHi(b), bigLo(b), scale, d.neg);
    }

    /** Make a value of m / 10^scale with as many digits after the point as fit. */
    // xp3_dec_fit
    private static int fit(Big m, int scale, boolean neg, int mode, Dec[] out)
    {
        m = m.copy();
        if (scale > DEC_MAX_SCALE)
        {
            bigShiftRound(m, scale - DEC_MAX_SCALE, neg, mode);
            scale = DEC_MAX_SCALE;
        }
        if (scale < 0)
        {
            if (!bigMulPow10(m, -scale)) return DEC_OVERFLOW;
            scale = 0;
        }
        if (!bigFitsU128(m))
        {
            // Round away as few digits as needed, in one rounding.
            int k = 1;
            for (;; k++)
            {
                if (k > scale) return DEC_OVERFLOW;
                Big t = m.copy();
                bigShiftRound(t, k, neg, mode);
                if (bigFitsU128(t))
                {
                    m = t;
                    break;
                }
            }
            scale -= k;
        }
        out[0] = normalize(new Dec(bigHi(m), bigLo(m), scale, neg));
        return DEC_OK;
    }

    // xp3_dec_from_uint64, u is unsigned.
    static Dec fromUint64(long u)
    {
        return new Dec(0, u, 0, false);
    }

    // xp3_dec_from_int64
    public static Dec fromInt64(long i)
    {
        // The magnitude of INT64_MIN does not fit in an int64.
        long mag = i < 0 ? (-(i + 1)) + 1 : i;
        return new Dec(0, mag, 0, i < 0);
    }

    /** The value as an int64, null when it has a fraction or does not fit. */
    // xp3_dec_to_int64
    public static Long toInt64(Dec d)
    {
        if (d.scale != 0 || d.hi != 0) return null;
        long mag = d.lo;
        if (d.neg)
        {
            if (Long.compareUnsigned(mag, Long.MIN_VALUE) > 0) return null;
            return mag == Long.MIN_VALUE ? Long.MIN_VALUE : -mag;
        }
        if (mag < 0) return null;
        return mag;
    }

    // xp3_dec_is_zero
    static boolean isZero(Dec d)
    {
        return d.hi == 0 && d.lo == 0;
    }

    // xp3_dec_is_integer
    static boolean isInteger(Dec d)
    {
        return d.scale == 0;
    }

    // xp3_dec_neg
    static Dec neg(Dec d)
    {
        if (!isZero(d)) return new Dec(d.hi, d.lo, d.scale, !d.neg);
        return d;
    }

    // xp3_dec_abs
    static Dec abs(Dec d)
    {
        return new Dec(d.hi, d.lo, d.scale, false);
    }

    /** Parse the lexical form of xs:decimal ([+-]? digits with an optional point) or, when
        integer is true, of xs:integer ([+-]? digits), without any whitespace. */
    // xp3_dec_parse
    public static int parse(String s, boolean integer, Dec[] out)
    {
        int p = 0, end = s.length();
        boolean neg = false;
        if (p < end && (s.charAt(p) == '+' || s.charAt(p) == '-'))
        {
            neg = s.charAt(p) == '-';
            p++;
        }
        Big m = new Big();
        int digits = 0, scale = 0;
        boolean point = false, overflow = false;
        for (; p < end; p++)
        {
            char ch = s.charAt(p);
            if (ch == '.' && !point && !integer)
            {
                point = true;
                continue;
            }
            if (ch < '0' || ch > '9') return DEC_SYNTAX;
            digits++;
            // Digits far after the point cannot change the value that fits.
            if (point && scale > DEC_MAX_SCALE + 2) continue;
            if (!bigMulAddSmall(m, 10, ch - '0')) overflow = true;
            if (point) scale++;
        }
        if (digits == 0) return DEC_SYNTAX;
        if (overflow) return DEC_OVERFLOW;
        return fit(m, scale, neg, ROUND_HALF_DOWN, out);
    }

    /** Write the canonical form: no exponent, no trailing zeros, no point for an integer value. */
    // xp3_dec_to_string
    static String toString(Dec d)
    {
        char[] digits = new char[48];
        int n = 0;
        Big b = new Big();
        bigFromU128(b, d.hi, d.lo);
        do
        {
            digits[n++] = (char)('0' + bigDivmodSmall(b, 10));
        } while (!bigIsZero(b));
        // digits holds the coefficient, least significant first.
        StringBuilder out = new StringBuilder();
        if (d.neg) out.append('-');
        if (n <= d.scale)
        {
            out.append("0.");
            for (int i = d.scale; i > n; i--) out.append('0');
            for (int i = n; i > 0; i--) out.append(digits[i - 1]);
        }
        else
        {
            for (int i = n; i > 0; i--)
            {
                out.append(digits[i - 1]);
                if (i - 1 == d.scale && d.scale > 0) out.append('.');
            }
        }
        return out.toString();
    }

    /** The digits and the exponent that printf("%.*e", digits - 1, d) writes for a finite d &gt;= 0:
        the exact binary value correctly rounded, a tie to the even digit, like glibc. */
    static String[] printfE(double d, int digits)
    {
        java.math.BigDecimal r = new java.math.BigDecimal(d).round(new java.math.MathContext(digits, java.math.RoundingMode.HALF_EVEN));
        String u = r.unscaledValue().toString();
        if (r.signum() == 0)
        {
            StringBuilder z = new StringBuilder();
            for (int i = 0; i < digits; i++) z.append('0');
            return new String[] { z.toString(), "0" };
        }
        int exponent = u.length() - 1 - r.scale();
        StringBuilder all = new StringBuilder(u);
        while (all.length() < digits) all.append('0');
        return new String[] { all.substring(0, digits), Integer.toString(exponent) };
    }

    /** The decimal value closest to d, which must be finite. */
    // xp3_dec_from_double
    static int fromDouble(double d, Dec[] out)
    {
        if (d == 0)
        {
            out[0] = fromInt64(0);
            return DEC_OK;
        }
        // The 38 significant digits of the exact binary value, correctly rounded by printf.
        String[] e = printfE(Math.abs(d), 38);
        Big m = new Big();
        for (int i = 0; i < e[0].length(); i++) bigMulAddSmall(m, 10, e[0].charAt(i) - '0');
        int exponent = Integer.parseInt(e[1]);
        return fit(m, 37 - exponent, d < 0, ROUND_HALF_DOWN, out);
    }

    // The powers of ten that are exact as doubles.
    private static final double[] POW10 =
    {
        1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
        1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22
    };

    // xp3_dec_to_double
    public static double toDouble(Dec d)
    {
        // Both are exact as doubles, so the division is correctly rounded, like the string below.
        if (d.hi == 0 && d.lo >= 0 && d.lo <= 1L << 53 && d.scale >= 0 && d.scale < POW10.length)
        {
            double v = d.lo / POW10[d.scale];
            return d.neg ? -v : v;
        }
        return Double.parseDouble(toString(d));
    }

    /** The coefficients of a and b as Big with the same scale, the larger of the two. */
    // xp3_dec_align
    private static int align(Dec a, Dec b, Big x, Big y)
    {
        int scale = a.scale > b.scale ? a.scale : b.scale;
        bigFromU128(x, a.hi, a.lo);
        bigFromU128(y, b.hi, b.lo);
        // A coefficient below 2^128 times at most 10^76 fits in 768 bits.
        bigMulPow10(x, scale - a.scale);
        bigMulPow10(y, scale - b.scale);
        return scale;
    }

    /** -1, 0 or 1. */
    // xp3_dec_cmp
    static int cmp(Dec a, Dec b)
    {
        if (a.neg != b.neg) return a.neg ? -1 : 1;
        Big x = new Big(), y = new Big();
        align(a, b, x, y);
        int r = bigCmp(x, y);
        return a.neg ? -r : r;
    }

    // xp3_dec_add
    public static int add(Dec a, Dec b, Dec[] out)
    {
        Big x = new Big(), y = new Big(), r = new Big();
        int scale = align(a, b, x, y);
        boolean neg;
        if (a.neg == b.neg)
        {
            bigAdd(r, x, y);
            neg = a.neg;
        }
        else if (bigCmp(x, y) >= 0)
        {
            bigSub(r, x, y);
            neg = a.neg;
        }
        else
        {
            bigSub(r, y, x);
            neg = b.neg;
        }
        return fit(r, scale, neg, ROUND_HALF_DOWN, out);
    }

    // xp3_dec_sub
    static int sub(Dec a, Dec b, Dec[] out)
    {
        return add(a, neg(b), out);
    }

    // xp3_dec_mul
    static int mul(Dec a, Dec b, Dec[] out)
    {
        Big x = new Big(), y = new Big(), r = new Big();
        bigFromU128(x, a.hi, a.lo);
        bigFromU128(y, b.hi, b.lo);
        bigMul(r, x, y);
        return fit(r, a.scale + b.scale, a.neg != b.neg, ROUND_HALF_DOWN, out);
    }

    // xp3_dec_div
    static int div(Dec a, Dec b, Dec[] out)
    {
        if (isZero(b)) return DEC_DIV_ZERO;
        int scale = a.scale - b.scale + 18;
        if (scale < 18) scale = 18;
        // a / b = (a.coef * 10^(scale - a.scale + b.scale) / b.coef) / 10^scale
        Big x = new Big(), y = new Big(), q = new Big(), r = new Big();
        bigFromU128(x, a.hi, a.lo);
        bigFromU128(y, b.hi, b.lo);
        bigMulPow10(x, scale - a.scale + b.scale);
        bigDivmod(x, y, q, r);
        Big twice = new Big();
        bigAdd(twice, r, r);
        boolean neg = a.neg != b.neg;
        if (roundUp(ROUND_HALF_DOWN, neg, bigCmp(twice, y), !bigIsZero(r), bigIsOdd(q)))
        {
            bigMulAddSmall(q, 1, 1);
        }
        return fit(q, scale, neg, ROUND_HALF_DOWN, out);
    }

    /** The quotient truncated toward zero, an integer. */
    // xp3_dec_idiv
    static int idiv(Dec a, Dec b, Dec[] out)
    {
        if (isZero(b)) return DEC_DIV_ZERO;
        Big x = new Big(), y = new Big(), q = new Big(), r = new Big();
        align(a, b, x, y);
        bigDivmod(x, y, q, r);
        return fit(q, 0, a.neg != b.neg, ROUND_DOWN, out);
    }

    /** a - b * (a idiv b), with the sign of a. */
    // xp3_dec_mod
    static int mod(Dec a, Dec b, Dec[] out)
    {
        if (isZero(b)) return DEC_DIV_ZERO;
        Big x = new Big(), y = new Big(), q = new Big(), r = new Big();
        int scale = align(a, b, x, y);
        bigDivmod(x, y, q, r);
        return fit(r, scale, a.neg, ROUND_DOWN, out);
    }

    /** Round to scale digits after the point, a negative scale rounds to tens, hundreds... */
    // xp3_dec_quantize
    static int quantize(Dec d, int scale, int mode, Dec[] out)
    {
        if (d.scale <= scale)
        {
            out[0] = d;
            return DEC_OK;
        }
        Big m = new Big();
        bigFromU128(m, d.hi, d.lo);
        bigShiftRound(m, d.scale - scale, d.neg, mode);
        // A negative scale multiplies back, eg 1234 to -2 is 12 then 1200.
        return fit(m, scale, d.neg, ROUND_DOWN, out);
    }
}
