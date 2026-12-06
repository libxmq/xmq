/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The date, time and duration values of XPath 3.1, see xml_xpath31_datetime.h. */

#ifndef BUILDING_DIST_XMQ

#include"xml_xpath31_datetime.h"

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#endif

#ifdef XML_XPATH31_DATETIME_MODULE

#define XP3_NANOS 1000000000
// The largest number of seconds a dateTime is moved by, beyond it the year is out of range.
#define XP3_DT_MAX_SECONDS 40000000000000000LL

static int64_t xp3_dt_fdiv(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

static int64_t xp3_dt_fmod(int64_t a, int64_t b)
{
    return a - xp3_dt_fdiv(a, b) * b;
}

bool xp3_dt_is_leap(int64_t year)
{
    return xp3_dt_fmod(year, 4) == 0 && (xp3_dt_fmod(year, 100) != 0 || xp3_dt_fmod(year, 400) == 0);
}

int xp3_dt_days_in_month(int64_t year, int month)
{
    static const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month == 2 && xp3_dt_is_leap(year)) return 29;
    return days[month - 1];
}

/** The days since 1970-01-01 of a date of the proleptic Gregorian calendar (H. Hinnant). */
static int64_t xp3_dt_days_from_civil(int64_t y, int m, int d)
{
    y -= m <= 2;
    int64_t era = xp3_dt_fdiv(y, 400);
    int64_t yoe = y - era * 400;
    int64_t doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void xp3_dt_civil_from_days(int64_t z, int64_t *year, int *month, int *day)
{
    z += 719468;
    int64_t era = xp3_dt_fdiv(z, 146097);
    int64_t doe = z - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    *day = (int)(doy - (153 * mp + 2) / 5 + 1);
    *month = (int)(mp < 10 ? mp + 3 : mp - 9);
    *year = yoe + era * 400 + (*month <= 2);
}

void xp3_dt_normalize(Xp3DateTime *d, Xp3DateKind kind)
{
    switch (kind)
    {
    case XP3_DT_DATETIME:
        return;
    case XP3_DT_DATE:
        d->hour = d->minute = d->second = 0;
        d->nanos = 0;
        return;
    case XP3_DT_TIME:
        d->year = 1972;
        d->month = 12;
        d->day = 31;
        return;
    case XP3_DT_GYEARMONTH:
        d->day = 1;
        break;
    case XP3_DT_GYEAR:
        d->month = 1;
        d->day = 1;
        break;
    case XP3_DT_GMONTHDAY:
        d->year = 1972;
        break;
    case XP3_DT_GDAY:
        d->year = 1972;
        d->month = 12;
        break;
    case XP3_DT_GMONTH:
        d->year = 1972;
        d->day = 1;
        break;
    }
    d->hour = d->minute = d->second = 0;
    d->nanos = 0;
}

// Parsing //////////////////////////////////////////////////////////////////////////////

static bool xp3_dt_digit(char ch)
{
    return ch >= '0' && ch <= '9';
}

/** Exactly two digits. */
static bool xp3_dt_two(const char **p, int *out)
{
    const char *s = *p;
    if (!xp3_dt_digit(s[0]) || !xp3_dt_digit(s[1])) return false;
    *out = (s[0] - '0') * 10 + (s[1] - '0');
    *p = s + 2;
    return true;
}

static bool xp3_dt_char(const char **p, char ch)
{
    if (**p != ch) return false;
    (*p)++;
    return true;
}

/** A year: an optional minus, four digits or more without a leading zero. */
static Xp3DtStatus xp3_dt_year(const char **p, int64_t *out)
{
    const char *s = *p;
    bool neg = xp3_dt_char(&s, '-');
    const char *start = s;
    while (xp3_dt_digit(*s)) s++;
    size_t n = (size_t)(s - start);
    if (n < 4 || (n > 4 && *start == '0')) return XP3_DT_SYNTAX;
    if (n > 9) return XP3_DT_RANGE;
    int64_t y = 0;
    for (const char *q = start; q < s; q++) y = y * 10 + (*q - '0');
    *out = neg ? -y : y;
    *p = s;
    return XP3_DT_OK;
}

/** Seconds: two digits and an optional fraction, of which nine digits are kept. */
static bool xp3_dt_seconds(const char **p, int *seconds, uint32_t *nanos)
{
    if (!xp3_dt_two(p, seconds)) return false;
    *nanos = 0;
    if (**p != '.') return true;
    (*p)++;
    if (!xp3_dt_digit(**p)) return false;
    uint32_t scale = XP3_NANOS / 10;
    for (; xp3_dt_digit(**p); (*p)++)
    {
        *nanos += (uint32_t)(**p - '0') * scale;
        scale /= 10;
    }
    return true;
}

/** An optional timezone at the end: Z or +hh:mm, at most 14:00. */
static bool xp3_dt_timezone(const char **p, Xp3DateTime *d)
{
    d->has_tz = false;
    d->tz = 0;
    if (**p == 0) return true;
    if (xp3_dt_char(p, 'Z'))
    {
        d->has_tz = true;
        return true;
    }
    char sign = **p;
    if (sign != '+' && sign != '-') return false;
    (*p)++;
    int h, m;
    if (!xp3_dt_two(p, &h) || !xp3_dt_char(p, ':') || !xp3_dt_two(p, &m)) return false;
    if (m > 59 || h > 14 || (h == 14 && m > 0)) return false;
    d->has_tz = true;
    d->tz = (int16_t)((sign == '-' ? -1 : 1) * (h * 60 + m));
    return true;
}

static bool xp3_dt_time(const char **p, Xp3DateTime *d, bool *end_of_day)
{
    int h, m, s;
    if (!xp3_dt_two(p, &h) || !xp3_dt_char(p, ':') || !xp3_dt_two(p, &m) || !xp3_dt_char(p, ':')) return false;
    if (!xp3_dt_seconds(p, &s, &d->nanos)) return false;
    if (m > 59 || s > 59) return false;
    *end_of_day = false;
    if (h == 24)
    {
        // 24:00:00 is the end of the day, the start of the next.
        if (m || s || d->nanos) return false;
        *end_of_day = true;
        h = 0;
    }
    else if (h > 23) return false;
    d->hour = (uint8_t)h;
    d->minute = (uint8_t)m;
    d->second = (uint8_t)s;
    return true;
}

Xp3DtStatus xp3_dt_parse(const char *s, Xp3DateKind kind, Xp3DateTime *out)
{
    Xp3DateTime d;
    memset(&d, 0, sizeof(d));
    d.year = 1972;
    d.month = 12;
    d.day = 31;
    int month = 1, day = 1;
    bool end_of_day = false;
    const char *p = s;
    if (kind == XP3_DT_DATETIME || kind == XP3_DT_DATE || kind == XP3_DT_GYEARMONTH || kind == XP3_DT_GYEAR)
    {
        Xp3DtStatus st = xp3_dt_year(&p, &d.year);
        if (st != XP3_DT_OK) return st;
        if (kind != XP3_DT_GYEAR && (!xp3_dt_char(&p, '-') || !xp3_dt_two(&p, &month))) return XP3_DT_SYNTAX;
        if ((kind == XP3_DT_DATETIME || kind == XP3_DT_DATE) && (!xp3_dt_char(&p, '-') || !xp3_dt_two(&p, &day))) return XP3_DT_SYNTAX;
        if (kind == XP3_DT_DATETIME && (!xp3_dt_char(&p, 'T') || !xp3_dt_time(&p, &d, &end_of_day))) return XP3_DT_SYNTAX;
    }
    else if (kind == XP3_DT_TIME)
    {
        if (!xp3_dt_time(&p, &d, &end_of_day)) return XP3_DT_SYNTAX;
        end_of_day = false;
        month = 12;
        day = 31;
    }
    else if (kind == XP3_DT_GDAY)
    {
        if (!xp3_dt_char(&p, '-') || !xp3_dt_char(&p, '-') || !xp3_dt_char(&p, '-') || !xp3_dt_two(&p, &day)) return XP3_DT_SYNTAX;
        month = 12;
    }
    else
    {
        if (!xp3_dt_char(&p, '-') || !xp3_dt_char(&p, '-') || !xp3_dt_two(&p, &month)) return XP3_DT_SYNTAX;
        if (kind == XP3_DT_GMONTHDAY && (!xp3_dt_char(&p, '-') || !xp3_dt_two(&p, &day))) return XP3_DT_SYNTAX;
    }
    if (!xp3_dt_timezone(&p, &d) || *p) return XP3_DT_SYNTAX;
    if (month < 1 || month > 12 || day < 1 || day > xp3_dt_days_in_month(d.year, month)) return XP3_DT_SYNTAX;
    d.month = (uint8_t)month;
    d.day = (uint8_t)day;
    xp3_dt_normalize(&d, kind);
    if (end_of_day)
    {
        Xp3DtStatus st = xp3_dt_add_seconds(&d, 86400, 0);
        if (st != XP3_DT_OK) return st;
    }
    *out = d;
    return XP3_DT_OK;
}

// Writing //////////////////////////////////////////////////////////////////////////////

/** Append ".fraction" without trailing zeros, nothing for zero nanoseconds. */
static size_t xp3_dt_fraction(char *buf, size_t size, uint32_t nanos)
{
    if (!nanos || size < 12) return 0;
    char f[16];
    snprintf(f, sizeof(f), ".%09u", (unsigned)nanos);
    size_t n = strlen(f);
    while (f[n - 1] == '0') n--;
    memcpy(buf, f, n);
    buf[n] = 0;
    return n;
}

void xp3_dt_to_string(const Xp3DateTime *d, Xp3DateKind kind, char *buf, size_t size)
{
    char tmp[XP3_DT_STRING_SIZE];
    size_t n = 0;
    long long ay = (long long)(d->year < 0 ? -d->year : d->year);
    const char *sign = d->year < 0 ? "-" : "";
    switch (kind)
    {
    case XP3_DT_DATETIME:
        n = (size_t)snprintf(tmp, sizeof(tmp), "%s%04lld-%02d-%02dT%02d:%02d:%02d", sign, ay, d->month, d->day, d->hour, d->minute, d->second);
        n += xp3_dt_fraction(tmp + n, sizeof(tmp) - n, d->nanos);
        break;
    case XP3_DT_DATE:
        n = (size_t)snprintf(tmp, sizeof(tmp), "%s%04lld-%02d-%02d", sign, ay, d->month, d->day);
        break;
    case XP3_DT_TIME:
        n = (size_t)snprintf(tmp, sizeof(tmp), "%02d:%02d:%02d", d->hour, d->minute, d->second);
        n += xp3_dt_fraction(tmp + n, sizeof(tmp) - n, d->nanos);
        break;
    case XP3_DT_GYEARMONTH:
        n = (size_t)snprintf(tmp, sizeof(tmp), "%s%04lld-%02d", sign, ay, d->month);
        break;
    case XP3_DT_GYEAR:
        n = (size_t)snprintf(tmp, sizeof(tmp), "%s%04lld", sign, ay);
        break;
    case XP3_DT_GMONTHDAY:
        n = (size_t)snprintf(tmp, sizeof(tmp), "--%02d-%02d", d->month, d->day);
        break;
    case XP3_DT_GDAY:
        n = (size_t)snprintf(tmp, sizeof(tmp), "---%02d", d->day);
        break;
    case XP3_DT_GMONTH:
        n = (size_t)snprintf(tmp, sizeof(tmp), "--%02d", d->month);
        break;
    }
    if (d->has_tz)
    {
        if (d->tz == 0) snprintf(tmp + n, sizeof(tmp) - n, "Z");
        else
        {
            int a = d->tz < 0 ? -d->tz : d->tz;
            snprintf(tmp + n, sizeof(tmp) - n, "%c%02d:%02d", d->tz < 0 ? '-' : '+', a / 60, a % 60);
        }
    }
    snprintf(buf, size, "%s", tmp);
}

// The timeline /////////////////////////////////////////////////////////////////////////

/** The seconds of the local time since 1970-01-01T00:00:00, without the timezone. */
static int64_t xp3_dt_local_seconds(const Xp3DateTime *d)
{
    return xp3_dt_days_from_civil(d->year, d->month, d->day) * 86400 + d->hour * 3600 + d->minute * 60 + d->second;
}

/** Set the date and time from local seconds, the timezone is not changed. */
static Xp3DtStatus xp3_dt_set_local_seconds(Xp3DateTime *d, int64_t local)
{
    int64_t days = xp3_dt_fdiv(local, 86400);
    int64_t rest = local - days * 86400;
    int64_t year;
    int month, day;
    xp3_dt_civil_from_days(days, &year, &month, &day);
    if (year > XP3_DT_MAX_YEAR || year < -XP3_DT_MAX_YEAR) return XP3_DT_RANGE;
    d->year = year;
    d->month = (uint8_t)month;
    d->day = (uint8_t)day;
    d->hour = (uint8_t)(rest / 3600);
    d->minute = (uint8_t)(rest / 60 % 60);
    d->second = (uint8_t)(rest % 60);
    return XP3_DT_OK;
}

void xp3_dt_timeline(const Xp3DateTime *d, int implicit_tz, int64_t *seconds, int32_t *nanos)
{
    *seconds = xp3_dt_local_seconds(d) - (int64_t)(d->has_tz ? d->tz : implicit_tz) * 60;
    *nanos = (int32_t)d->nanos;
}

Xp3DtStatus xp3_dt_from_timeline(int64_t seconds, int32_t nanos, bool has_tz, int tz, Xp3DateTime *out)
{
    Xp3DateTime d;
    memset(&d, 0, sizeof(d));
    d.has_tz = has_tz;
    d.tz = (int16_t)(has_tz ? tz : 0);
    d.nanos = (uint32_t)nanos;
    if (seconds > XP3_DT_MAX_SECONDS || seconds < -XP3_DT_MAX_SECONDS) return XP3_DT_RANGE;
    Xp3DtStatus st = xp3_dt_set_local_seconds(&d, seconds + (int64_t)d.tz * 60);
    if (st == XP3_DT_OK) *out = d;
    return st;
}

int xp3_dt_compare(const Xp3DateTime *a, const Xp3DateTime *b, int implicit_tz)
{
    int64_t sa, sb;
    int32_t na, nb;
    xp3_dt_timeline(a, implicit_tz, &sa, &na);
    xp3_dt_timeline(b, implicit_tz, &sb, &nb);
    if (sa != sb) return sa < sb ? -1 : 1;
    if (na != nb) return na < nb ? -1 : 1;
    return 0;
}

// Arithmetic ///////////////////////////////////////////////////////////////////////////

Xp3DtStatus xp3_dt_add_months(Xp3DateTime *d, int64_t months)
{
    // More months than the whole range of years always overflow.
    if (months > 24LL * XP3_DT_MAX_YEAR || months < -24LL * XP3_DT_MAX_YEAR) return XP3_DT_RANGE;
    int64_t m = (int64_t)d->month - 1 + months;
    int64_t year = d->year + xp3_dt_fdiv(m, 12);
    if (year > XP3_DT_MAX_YEAR || year < -XP3_DT_MAX_YEAR) return XP3_DT_RANGE;
    int month = (int)xp3_dt_fmod(m, 12) + 1;
    int last = xp3_dt_days_in_month(year, month);
    d->year = year;
    d->month = (uint8_t)month;
    if (d->day > last) d->day = (uint8_t)last;
    return XP3_DT_OK;
}

Xp3DtStatus xp3_dt_add_seconds(Xp3DateTime *d, int64_t seconds, int32_t nanos)
{
    if (seconds > XP3_DT_MAX_SECONDS || seconds < -XP3_DT_MAX_SECONDS) return XP3_DT_RANGE;
    int64_t total_nanos = (int64_t)d->nanos + nanos;
    int64_t carry = xp3_dt_fdiv(total_nanos, XP3_NANOS);
    Xp3DateTime r = *d;
    r.nanos = (uint32_t)(total_nanos - carry * XP3_NANOS);
    Xp3DtStatus st = xp3_dt_set_local_seconds(&r, xp3_dt_local_seconds(d) + seconds + carry);
    if (st == XP3_DT_OK) *d = r;
    return st;
}

/** A duration of seconds and nanoseconds, given the same sign. */
static Xp3Duration xp3_du_make(int64_t seconds, int64_t nanos)
{
    seconds += xp3_dt_fdiv(nanos, XP3_NANOS);
    nanos = xp3_dt_fmod(nanos, XP3_NANOS);
    if (seconds < 0 && nanos > 0)
    {
        seconds++;
        nanos -= XP3_NANOS;
    }
    Xp3Duration r;
    r.months = 0;
    r.seconds = seconds;
    r.nanos = (int32_t)nanos;
    return r;
}

Xp3DtStatus xp3_dt_subtract(const Xp3DateTime *a, const Xp3DateTime *b, int implicit_tz, Xp3Duration *out)
{
    int64_t sa, sb;
    int32_t na, nb;
    xp3_dt_timeline(a, implicit_tz, &sa, &na);
    xp3_dt_timeline(b, implicit_tz, &sb, &nb);
    *out = xp3_du_make(sa - sb, (int64_t)na - nb);
    return XP3_DT_OK;
}

Xp3DtStatus xp3_dt_adjust(Xp3DateTime *d, bool has_tz, int tz)
{
    if (!has_tz)
    {
        d->has_tz = false;
        d->tz = 0;
        return XP3_DT_OK;
    }
    if (d->has_tz)
    {
        Xp3DtStatus st = xp3_dt_add_seconds(d, (int64_t)(tz - d->tz) * 60, 0);
        if (st != XP3_DT_OK) return st;
    }
    d->has_tz = true;
    d->tz = (int16_t)tz;
    return XP3_DT_OK;
}

// fn:parse-ietf-date ///////////////////////////////////////////////////////////////////

static bool xp3_dt_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

static bool xp3_dt_skip_space(const char **p)
{
    const char *s = *p;
    while (xp3_dt_space(**p)) (*p)++;
    return *p != s;
}

/** A word of letters, matched against the names without case, returns the index or -1. */
static int xp3_dt_name(const char **p, const char *const *names, size_t num)
{
    const char *s = *p;
    size_t n = 0;
    while ((s[n] >= 'a' && s[n] <= 'z') || (s[n] >= 'A' && s[n] <= 'Z')) n++;
    for (size_t i = 0; i < num; i++)
    {
        if (strlen(names[i]) != n) continue;
        size_t j = 0;
        for (; j < n; j++)
        {
            char x = s[j], y = names[i][j];
            if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
            if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
            if (x != y) break;
        }
        if (j == n)
        {
            *p = s + n;
            return (int)i;
        }
    }
    return -1;
}

/** One to max digits. */
static bool xp3_dt_digits(const char **p, int min, int max, int *out, int *count)
{
    int v = 0, n = 0;
    while (n < max && xp3_dt_digit(**p))
    {
        v = v * 10 + (**p - '0');
        (*p)++;
        n++;
    }
    if (n < min || xp3_dt_digit(**p)) return false;
    *out = v;
    if (count) *count = n;
    return true;
}

static const char *const xp3_dt_months[] =
{
    "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec",
};

/** dsep ::= S | (S? "-" S?) */
static bool xp3_dt_dsep(const char **p)
{
    bool space = xp3_dt_skip_space(p);
    if (xp3_dt_char(p, '-'))
    {
        xp3_dt_skip_space(p);
        return true;
    }
    return space;
}

static bool xp3_dt_ietf_time(const char **p, Xp3DateTime *d, int *offset)
{
    int h, m, s = 0;
    if (!xp3_dt_digits(p, 1, 2, &h, NULL) || !xp3_dt_char(p, ':') || !xp3_dt_digits(p, 2, 2, &m, NULL)) return false;
    d->nanos = 0;
    if (xp3_dt_char(p, ':'))
    {
        if (!xp3_dt_digits(p, 2, 2, &s, NULL)) return false;
        if (**p == '.')
        {
            (*p)++;
            if (!xp3_dt_digit(**p)) return false;
            uint32_t scale = XP3_NANOS / 10;
            for (; xp3_dt_digit(**p); (*p)++)
            {
                d->nanos += (uint32_t)(**p - '0') * scale;
                scale /= 10;
            }
        }
    }
    if (h > 24 || m > 59 || s > 59 || (h == 24 && (m || s || d->nanos))) return false;
    d->hour = (uint8_t)h;
    d->minute = (uint8_t)m;
    d->second = (uint8_t)s;
    // The timezone, (S? timezone)?
    *offset = 0;
    const char *save = *p;
    xp3_dt_skip_space(p);
    static const char *const names[] = { "UT", "UTC", "GMT", "EST", "EDT", "CST", "CDT", "MST", "MDT", "PST", "PDT" };
    static const int offsets[] = { 0, 0, 0, -5, -4, -6, -5, -7, -6, -8, -7 };
    int i = xp3_dt_name(p, names, sizeof(names) / sizeof(names[0]));
    if (i >= 0)
    {
        *offset = offsets[i] * 60;
        return true;
    }
    char sign = **p;
    if (sign != '+' && sign != '-')
    {
        *p = save;
        return true;
    }
    (*p)++;
    // tzoffset ::= ("+"|"-") tzhours ":"? tzminutes?, tzhours one or two digits, tzminutes two.
    int th, tm = 0, nh;
    if (!xp3_dt_digits(p, 1, 4, &th, &nh)) return false;
    if (nh > 2)
    {
        tm = th % 100;
        th /= 100;
    }
    else if (xp3_dt_char(p, ':') && xp3_dt_digit(**p))
    {
        if (!xp3_dt_digits(p, 2, 2, &tm, NULL)) return false;
    }
    if (tm > 59 || th > 14 || (th == 14 && tm > 0)) return false;
    *offset = (sign == '-' ? -1 : 1) * (th * 60 + tm);
    // An optional "(" tzname ")" after an offset.
    save = *p;
    xp3_dt_skip_space(p);
    if (xp3_dt_char(p, '('))
    {
        xp3_dt_skip_space(p);
        if (xp3_dt_name(p, names, sizeof(names) / sizeof(names[0])) < 0) return false;
        xp3_dt_skip_space(p);
        if (!xp3_dt_char(p, ')')) return false;
    }
    else *p = save;
    return true;
}

static bool xp3_dt_ietf_year(const char **p, int64_t *year)
{
    int y, n;
    if (!xp3_dt_digits(p, 2, 4, &y, &n) || n == 3) return false;
    *year = n == 2 ? 1900 + y : y;
    return true;
}

Xp3DtStatus xp3_dt_parse_ietf(const char *s, Xp3DateTime *out)
{
    static const char *const days[] =
    {
        "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday",
        "mon", "tue", "wed", "thu", "fri", "sat", "sun",
    };
    Xp3DateTime d;
    memset(&d, 0, sizeof(d));
    const char *p = s;
    int offset = 0, day, month;
    xp3_dt_skip_space(&p);
    if (xp3_dt_name(&p, days, sizeof(days) / sizeof(days[0])) >= 0)
    {
        xp3_dt_char(&p, ',');
        if (!xp3_dt_skip_space(&p)) return XP3_DT_SYNTAX;
    }
    if (xp3_dt_digit(*p))
    {
        // datespec S time
        if (!xp3_dt_digits(&p, 1, 2, &day, NULL) || !xp3_dt_dsep(&p)) return XP3_DT_SYNTAX;
        month = xp3_dt_name(&p, xp3_dt_months, 12);
        if (month < 0 || !xp3_dt_dsep(&p) || !xp3_dt_ietf_year(&p, &d.year)) return XP3_DT_SYNTAX;
        if (!xp3_dt_skip_space(&p) || !xp3_dt_ietf_time(&p, &d, &offset)) return XP3_DT_SYNTAX;
    }
    else
    {
        // asctime ::= monthname dsep daynum S time S year
        month = xp3_dt_name(&p, xp3_dt_months, 12);
        if (month < 0 || !xp3_dt_dsep(&p) || !xp3_dt_digits(&p, 1, 2, &day, NULL)) return XP3_DT_SYNTAX;
        if (!xp3_dt_skip_space(&p) || !xp3_dt_ietf_time(&p, &d, &offset)) return XP3_DT_SYNTAX;
        if (!xp3_dt_skip_space(&p) || !xp3_dt_ietf_year(&p, &d.year)) return XP3_DT_SYNTAX;
    }
    xp3_dt_skip_space(&p);
    if (*p) return XP3_DT_SYNTAX;
    month++;
    if (day < 1 || day > xp3_dt_days_in_month(d.year, month)) return XP3_DT_SYNTAX;
    d.month = (uint8_t)month;
    d.day = (uint8_t)day;
    bool end_of_day = d.hour == 24;
    if (end_of_day) d.hour = 0;
    d.has_tz = true;
    d.tz = (int16_t)offset;
    if (end_of_day && xp3_dt_add_seconds(&d, 86400, 0) != XP3_DT_OK) return XP3_DT_SYNTAX;
    *out = d;
    return XP3_DT_OK;
}

// Durations ////////////////////////////////////////////////////////////////////////////

/** v = v * m + a without overflow of int64, all non negative. */
static bool xp3_du_mul_add(int64_t *v, int64_t m, int64_t a)
{
    if (m && *v > (INT64_MAX - a) / m) return false;
    *v = *v * m + a;
    return true;
}

/** Digits into a non negative int64, false when there are none, RANGE status on overflow. */
static bool xp3_du_number(const char **p, int64_t *out, bool *overflow)
{
    const char *s = *p;
    int64_t v = 0;
    while (xp3_dt_digit(**p))
    {
        if (!xp3_du_mul_add(&v, 10, **p - '0')) *overflow = true;
        (*p)++;
    }
    *out = v;
    return *p != s;
}

Xp3DtStatus xp3_du_parse(const char *s, Xp3DurationKind kind, Xp3Duration *out)
{
    const char *p = s;
    bool neg = xp3_dt_char(&p, '-');
    if (!xp3_dt_char(&p, 'P')) return XP3_DT_SYNTAX;
    int64_t years = 0, months = 0, days = 0, hours = 0, minutes = 0, seconds = 0;
    uint32_t nanos = 0;
    bool overflow = false, any = false;
    // The date part, Y M D in this order.
    static const char date_designators[] = "YMD";
    int next = 0;
    while (*p && *p != 'T')
    {
        int64_t v;
        if (!xp3_du_number(&p, &v, &overflow)) return XP3_DT_SYNTAX;
        const char *d = strchr(date_designators + next, *p);
        if (!*p || !d) return XP3_DT_SYNTAX;
        next = (int)(d - date_designators) + 1;
        if (*d == 'Y') years = v;
        else if (*d == 'M') months = v;
        else days = v;
        if (kind == XP3_DU_YEARMONTH && *d == 'D') return XP3_DT_SYNTAX;
        if (kind == XP3_DU_DAYTIME && *d != 'D') return XP3_DT_SYNTAX;
        p++;
        any = true;
    }
    if (xp3_dt_char(&p, 'T'))
    {
        if (kind == XP3_DU_YEARMONTH || !*p) return XP3_DT_SYNTAX;
        static const char time_designators[] = "HMS";
        next = 0;
        while (*p)
        {
            int64_t v;
            if (!xp3_du_number(&p, &v, &overflow)) return XP3_DT_SYNTAX;
            uint32_t frac = 0;
            bool has_fraction = false;
            if (*p == '.')
            {
                p++;
                if (!xp3_dt_digit(*p)) return XP3_DT_SYNTAX;
                uint32_t scale = XP3_NANOS / 10;
                for (; xp3_dt_digit(*p); p++)
                {
                    frac += (uint32_t)(*p - '0') * scale;
                    scale /= 10;
                }
                has_fraction = true;
            }
            const char *d = strchr(time_designators + next, *p);
            if (!*p || !d || (has_fraction && *d != 'S')) return XP3_DT_SYNTAX;
            next = (int)(d - time_designators) + 1;
            if (*d == 'H') hours = v;
            else if (*d == 'M') minutes = v;
            else
            {
                seconds = v;
                nanos = frac;
            }
            p++;
            any = true;
        }
    }
    if (!any || *p) return XP3_DT_SYNTAX;
    if (overflow) return XP3_DT_RANGE;
    // The months are years * 12 + months, the seconds ((days * 24 + hours) * 60 + minutes) * 60 + seconds.
    int64_t total_months = years, total_seconds = days;
    if (!xp3_du_mul_add(&total_months, 12, months) ||
        !xp3_du_mul_add(&total_seconds, 24, hours) ||
        !xp3_du_mul_add(&total_seconds, 60, minutes) ||
        !xp3_du_mul_add(&total_seconds, 60, seconds))
    {
        return XP3_DT_RANGE;
    }
    out->months = neg ? -total_months : total_months;
    out->seconds = neg ? -total_seconds : total_seconds;
    out->nanos = neg ? -(int32_t)nanos : (int32_t)nanos;
    return XP3_DT_OK;
}

void xp3_du_to_string(Xp3Duration d, Xp3DurationKind kind, char *buf, size_t size)
{
    char tmp[XP3_DT_STRING_SIZE];
    size_t n = 0;
    bool neg = d.months < 0 || d.seconds < 0 || d.nanos < 0;
    uint64_t months = (uint64_t)(d.months < 0 ? -(d.months + 1) : d.months) + (d.months < 0 ? 1 : 0);
    uint64_t secs = (uint64_t)(d.seconds < 0 ? -(d.seconds + 1) : d.seconds) + (d.seconds < 0 ? 1 : 0);
    uint32_t nanos = (uint32_t)(d.nanos < 0 ? -d.nanos : d.nanos);
    if (kind == XP3_DU_YEARMONTH) secs = nanos = 0;
    if (kind == XP3_DU_DAYTIME) months = 0;
    if (!months && !secs && !nanos)
    {
        snprintf(buf, size, "%s", kind == XP3_DU_YEARMONTH ? "P0M" : "PT0S");
        return;
    }
    n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "%sP", neg ? "-" : "");
    if (months / 12) n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "%lluY", (unsigned long long)(months / 12));
    if (months % 12) n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "%lluM", (unsigned long long)(months % 12));
    uint64_t days = secs / 86400, h = secs / 3600 % 24, m = secs / 60 % 60, s = secs % 60;
    if (days) n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "%lluD", (unsigned long long)days);
    if (h || m || s || nanos)
    {
        n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "T");
        if (h) n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "%lluH", (unsigned long long)h);
        if (m) n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "%lluM", (unsigned long long)m);
        if (s || nanos)
        {
            n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "%llu", (unsigned long long)s);
            n += xp3_dt_fraction(tmp + n, sizeof(tmp) - n, nanos);
            n += (size_t)snprintf(tmp + n, sizeof(tmp) - n, "S");
        }
    }
    snprintf(buf, size, "%s", tmp);
}

int xp3_du_compare_seconds(Xp3Duration a, Xp3Duration b)
{
    if (a.seconds != b.seconds) return a.seconds < b.seconds ? -1 : 1;
    if (a.nanos != b.nanos) return a.nanos < b.nanos ? -1 : 1;
    return 0;
}

static bool xp3_du_add_int64(int64_t a, int64_t b, int64_t *out)
{
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) return false;
    *out = a + b;
    return true;
}

Xp3DtStatus xp3_du_add(Xp3Duration a, Xp3Duration b, Xp3Duration *out)
{
    Xp3Duration r;
    if (!xp3_du_add_int64(a.months, b.months, &r.months)) return XP3_DT_RANGE;
    int64_t nanos = (int64_t)a.nanos + b.nanos;
    int64_t carry = nanos / XP3_NANOS;
    nanos -= carry * XP3_NANOS;
    int64_t secs;
    if (!xp3_du_add_int64(a.seconds, b.seconds, &secs) || !xp3_du_add_int64(secs, carry, &secs)) return XP3_DT_RANGE;
    // Give the nanoseconds the sign of the seconds.
    if (secs > 0 && nanos < 0)
    {
        secs--;
        nanos += XP3_NANOS;
    }
    else if (secs < 0 && nanos > 0)
    {
        secs++;
        nanos -= XP3_NANOS;
    }
    r.seconds = secs;
    r.nanos = (int32_t)nanos;
    *out = r;
    return XP3_DT_OK;
}

Xp3Duration xp3_du_neg(Xp3Duration d)
{
    d.months = -d.months;
    d.seconds = -d.seconds;
    d.nanos = -d.nanos;
    return d;
}

bool xp3_du_seconds_from_parts(bool neg, uint64_t seconds, uint32_t nanos, Xp3Duration *out)
{
    if (seconds > (uint64_t)INT64_MAX) return false;
    out->months = 0;
    out->seconds = neg ? -(int64_t)seconds : (int64_t)seconds;
    out->nanos = neg ? -(int32_t)nanos : (int32_t)nanos;
    return true;
}

#undef XP3_NANOS
#undef XP3_DT_MAX_SECONDS

#endif // XML_XPATH31_DATETIME_MODULE
