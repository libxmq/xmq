/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Write the cases of the XPath 3.1 values for the Java port, evaluated by the C xp3_evaluate:
   casts, the printing of doubles and floats, decimal arithmetic and the effective boolean
   value. The Java TestInternals (XPath31Test) makes the same calls and compares.

   cc -O1 -Isrc/main/c -o gen tests/gen_xpath31_values.c $(./tests/xmq_link_libs.sh build/default/release)
   ./gen > tests/xpath31_values.txt

   A line is the kind, its fields and the result, separated by tabs. The result is the type
   and the string of the single item, or ! with the error code and message. A tab, newline,
   carriage return or backslash in a field is written \t, \n, \r or \\. */

#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/xml_dom.h"
#include"parts/xml_xpath31.h"

#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

static void put(const char *s)
{
    for (; *s; s++)
    {
        if (*s == '\t') fputs("\\t", stdout);
        else if (*s == '\n') fputs("\\n", stdout);
        else if (*s == '\r') fputs("\\r", stdout);
        else if (*s == '\\') fputs("\\\\", stdout);
        else putchar(*s);
    }
}

/* The XPath string literal of s. */
static char *literal(const char *s)
{
    char *r = (char*)malloc(strlen(s) * 2 + 3);
    size_t o = 0;
    r[o++] = '"';
    for (; *s; s++)
    {
        if (*s == '"') r[o++] = '"';
        r[o++] = *s;
    }
    r[o++] = '"';
    r[o] = 0;
    return r;
}

/* Evaluate and write the result; returns whether it is one item without an error. */
static int eval(const char *expr, char *type_out, char *string_out)
{
    Xp3Error err;
    memset(&err, 0, sizeof(err));
    Xp3Result *r = xp3_evaluate(expr, NULL, NULL, &err);
    if (!r)
    {
        fputs("!", stdout);
        put(err.code);
        putchar('\t');
        put(err.message);
        putchar('\n');
        return 0;
    }
    int ok = xp3_result_size(r) == 1;
    if (ok)
    {
        const char *t = xp3_result_type(r, 0), *s = xp3_result_string(r, 0);
        put(t);
        putchar('\t');
        put(s ? s : "");
        if (type_out) snprintf(type_out, 64, "%s", t);
        if (string_out) snprintf(string_out, 4096, "%s", s ? s : "");
    }
    else fputs("?size", stdout);
    putchar('\n');
    xp3_result_free(r);
    return ok;
}

static const char *types[] =
{
    "untypedAtomic", "string", "normalizedString", "token", "language", "NMTOKEN", "Name",
    "NCName", "ID", "IDREF", "ENTITY", "anyURI", "boolean", "decimal", "integer",
    "nonPositiveInteger", "negativeInteger", "long", "int", "short", "byte",
    "nonNegativeInteger", "unsignedLong", "unsignedInt", "unsignedShort", "unsignedByte",
    "positiveInteger", "float", "double", "QName", "hexBinary", "base64Binary", "dateTime",
    "dateTimeStamp", "date", "time", "gYearMonth", "gYear", "gMonthDay", "gDay", "gMonth",
    "duration", "yearMonthDuration", "dayTimeDuration",
};
#define NUM_TYPES (sizeof(types) / sizeof(types[0]))

static const char *values[] =
{
    "0", "-0", "1", "+1", "-1", "1.5", "-1.5", ".5", "5.", "1e5", "1E-5", "INF", "-INF", "NaN",
    "+INF", " 12 ", "\t3\n", "1.0", "100", "0.1", "-0.0", "1e0", "e5", "1e", "--1", "1.2.3",
    "123456789012345678901234567890123456789", "1234567890123456789012345678901234567890",
    "340282366920938463463374607431768211455", "340282366920938463463374607431768211456",
    "18446744073709551615", "18446744073709551616", "9223372036854775807",
    "9223372036854775808", "-9223372036854775808", "-9223372036854775809", "32767", "32768",
    "-32769", "-128", "-129", "127", "128", "255", "256", "65535", "65536", "4294967295",
    "4294967296", "2147483647", "2147483648", "-2147483649",
    "0.12345678901234567890123456789012345678901234567890",
    "12345678901234567890.12345678901234567890123", "0.000000000000000000000000000000000000001",
    "1e400", "-1e400", "4.9e-324", "2.2250738585072014e-308", "1.7976931348623157e308",
    "3.4028235e38", "3.4028236e38", "1.17549435e-38", "1.4e-45", "0.30000000000000004",
    "123456.7", "1234567", "0.000001", "0.0000001", "999999.9", "1000000",
    "true", "false", "TRUE", " true ", "yes",
    "", " ", "a b  c", " a\tb\nc ", "abc", "en-US", "x-123456789", "en-", "123", "a:b", ":a",
    "a:", "a:b:c", "xs:string", "fn:x", "foo:bar", "1abc", "_x", "-x", ".x", "\xc3\xa9",
    "\xe6\x97\xa5\xe6\x9c\xac", "a\xc2\xb7", "http://x/y z", "0A1b", "0A1", "zz", "AAAA",
    "AAA=", "AA==", "AB==", "A B C D", "QUJD", "QUI=", "QQ==", "QR==", "=AAA",
    "2024-02-29", "2023-02-29", "2024-02-29T24:00:00", "2024-12-31T24:00:00Z", "2024-13-01",
    "-0001-01-01", "0000-01-01", "10000-01-01", "01234-01-01", "999999999-12-31",
    "1000000000-01-01", "2024-01-01T10:20:30.123456789123Z", "2024-01-01T10:20:30+14:00",
    "2024-01-01T10:20:30+14:01", "2024-01-01T10:20:30-05:30", "2024-01-01T10:20:30.5",
    "2024-01-01T10:20", "12:00:00", "24:00:00", "23:59:60", "00:00:00.000", "13:14:15-01:00",
    "--05", "--05-31", "--02-29", "--02-30", "---31", "---00", "2024-05", "2024-05Z", "2024",
    "-2024", "P1Y2M3DT4H5M6.789S", "-P1Y", "PT", "P", "P1D", "PT1.5S", "P1Y2M", "PT36H",
    "P0D", "-PT0S", "P1M1Y", "PT1.5M", "P9223372036854775807D", "PT9223372036854775807S",
    "P768614336404564650Y", "P768614336404564651Y", "-P106751991167300DT15H30M7.999999999S",
    "P0Y0M0DT0H0M0.000S",
};
#define NUM_VALUES (sizeof(values) / sizeof(values[0]))

static uint64_t rng = 88172645463325252ULL;

static uint64_t next_random(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return rng;
}

static void doubles(void)
{
    static const double fixed[] =
    {
        0.1, 0.2, 0.3, 1.0 / 3, 2.0 / 3, 1e21, 1e22, 1e23, 123456789012345680000.0, 5e-324,
        2.2250738585072014e-308, 1.7976931348623157e308, 999999.9999999999, 1000000.0,
        999999.0, 0.000001, 0.0000009999999999999999, 1e-7, 0.5, 100.0, 1e15, 1e16, 1e17,
        9007199254740993.0, 4.35, 2.675, 1.005, 0.15, 0.25, 0.35, 1.5e300, -0.0001234,
    };
    char repr[64], expr[160];
    for (int f = 0; f < 2; f++)
    {
        for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]) + 400; i++)
        {
            double d;
            if (i < sizeof(fixed) / sizeof(fixed[0])) d = fixed[i];
            else
            {
                uint64_t bits = next_random();
                if (f)
                {
                    uint32_t fb = (uint32_t)bits;
                    float x;
                    memcpy(&x, &fb, sizeof(x));
                    d = x;
                }
                else memcpy(&d, &bits, sizeof(d));
                // Also numbers of a usual size, with few digits.
                if (i % 3 == 0) d = (double)(int64_t)(bits % 2000000) / ((i % 7) ? 1000.0 : 1.0);
            }
            if (d != d) continue;
            snprintf(repr, sizeof(repr), "%.17g", d);
            snprintf(expr, sizeof(expr), "xs:%s(\"%s\")", f ? "float" : "double", repr);
            printf("%s\t%s\t", f ? "F" : "D", repr);
            eval(expr, NULL, NULL);
        }
    }
}

static void random_decimal(char *buf, size_t size)
{
    int digits = 1 + (int)(next_random() % 40);
    int point = (int)(next_random() % (digits + 2)) - 1;
    size_t o = 0;
    if (next_random() % 3 == 0) buf[o++] = '-';
    for (int i = 0; i < digits && o < size - 3; i++)
    {
        if (i == point && i > 0) buf[o++] = '.';
        int small = next_random() % 4 == 0;
        buf[o++] = (char)('0' + (small ? 0 : next_random() % 10));
    }
    buf[o] = 0;
}

static void arithmetic(void)
{
    static const char *ops[] = { "+", "-", "*", "div", "idiv", "mod" };
    static const char *fixed[][2] =
    {
        { "1", "3" }, { "2", "3" }, { "-1", "3" }, { "1", "0" }, { "0", "0" }, { "10", "-3" },
        { "-10", "3" }, { "99999999999999999999999999999999999999", "1" },
        { "99999999999999999999999999999999999999", "10" }, { "0.1", "0.2" },
        { "1.000000000000000000000000000000000001", "3" }, { "5", "0.5" }, { "7.5", "2" },
        { "-7.5", "2" }, { "1e0", "1" },
    };
    char a[64], b[64], expr[256];
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]) + 200; i++)
    {
        if (i < sizeof(fixed) / sizeof(fixed[0]))
        {
            snprintf(a, sizeof(a), "%s", fixed[i][0]);
            snprintf(b, sizeof(b), "%s", fixed[i][1]);
        }
        else
        {
            random_decimal(a, sizeof(a));
            random_decimal(b, sizeof(b));
        }
        for (size_t k = 0; k < sizeof(ops) / sizeof(ops[0]); k++)
        {
            snprintf(expr, sizeof(expr), "xs:decimal(\"%s\") %s xs:decimal(\"%s\")", a, ops[k], b);
            printf("A\t%s\t%s\t%s\t", ops[k], a, b);
            eval(expr, NULL, NULL);
        }
    }
}

int main(void)
{
    char expr[8192], type[64], string[4096];
    // The successful casts of each type, the sources of the casts between types.
    static char sources[NUM_TYPES][4][4096];
    int num_sources[NUM_TYPES] = { 0 };
    for (size_t t = 0; t < NUM_TYPES; t++)
    {
        for (size_t v = 0; v < NUM_VALUES; v++)
        {
            char *lit = literal(values[v]);
            snprintf(expr, sizeof(expr), "xs:%s(%s)", types[t], lit);
            free(lit);
            printf("C\t");
            put(values[v]);
            printf("\t%s\t", types[t]);
            if (eval(expr, type, string) && num_sources[t] < 2 && (v * 7 + t) % 3 == 0)
            {
                snprintf(sources[t][num_sources[t]++], 4096, "%s", values[v]);
            }
        }
    }
    for (size_t a = 0; a < NUM_TYPES; a++)
    {
        for (int i = 0; i < num_sources[a]; i++)
        {
            char *lit = literal(sources[a][i]);
            for (size_t b = 0; b < NUM_TYPES; b++)
            {
                snprintf(expr, sizeof(expr), "xs:%s(xs:%s(%s))", types[b], types[a], lit);
                printf("CC\t");
                put(sources[a][i]);
                printf("\t%s\t%s\t", types[a], types[b]);
                eval(expr, NULL, NULL);
            }
            snprintf(expr, sizeof(expr), "boolean(xs:%s(%s))", types[a], lit);
            printf("B\t");
            put(sources[a][i]);
            printf("\t%s\t", types[a]);
            eval(expr, NULL, NULL);
            free(lit);
        }
    }
    doubles();
    arithmetic();
    return 0;
}
