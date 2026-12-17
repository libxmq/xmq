/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

/**
 * The date, time and duration values of XPath 3.1 (F&amp;O 3.1 chapters 8 to 10), a port of
 * xml_xpath31_datetime.c.
 *
 * <p>A date or time value (xs:dateTime, date, time, gYearMonth, gYear, gMonthDay, gDay and
 * gMonth) holds all the components of a dateTime. The components that its type does not
 * have are those of its starting instant, the reference 1972-12-31T00:00:00 that F&amp;O uses
 * for comparisons. Years follow XSD 1.1: year 0 is 1 BCE, and they are limited to nine
 * digits. Seconds keep nine fraction digits (nanoseconds), more are truncated.
 *
 * <p>A duration is a number of months and a number of seconds with nanoseconds, all with
 * the same sign.
 */
public final class XPath31DateTime
{
    private XPath31DateTime()
    {
    }

    // The kinds of date and time values (Xp3DateKind), each is a type of xs.
    static final int DT_DATETIME = 0;
    static final int DT_DATE = 1;
    static final int DT_TIME = 2;
    static final int DT_GYEARMONTH = 3;
    static final int DT_GYEAR = 4;
    static final int DT_GMONTHDAY = 5;
    static final int DT_GDAY = 6;
    static final int DT_GMONTH = 7;

    // The kinds of durations (Xp3DurationKind).
    static final int DU_DURATION = 0;
    static final int DU_YEARMONTH = 1;
    static final int DU_DAYTIME = 2;

    // Xp3DtStatus.
    static final int DT_OK = 0;
    // Not a lexical form of the type, or an invalid date (FORG0001).
    static final int DT_SYNTAX = 1;
    // A year beyond nine digits (FODT0001) or a duration beyond 64 bits (FODT0002).
    static final int DT_RANGE = 2;

    /** The largest year, and the smallest is its negation. */
    static final long DT_MAX_YEAR = 999999999;

    static final int NANOS = 1000000000;
    // The largest number of seconds a dateTime is moved by, beyond it the year is out of range.
    static final long DT_MAX_SECONDS = 40000000000000000L;

    /** A date or time value (Xp3DateTime). */
    static final class DateTime
    {
        long year;
        int nanos;
        int tz;        // Minutes east of UTC, when hasTz.
        int month, day, hour, minute, second;
        boolean hasTz;

        DateTime copy()
        {
            DateTime d = new DateTime();
            d.year = year;
            d.nanos = nanos;
            d.tz = tz;
            d.month = month;
            d.day = day;
            d.hour = hour;
            d.minute = minute;
            d.second = second;
            d.hasTz = hasTz;
            return d;
        }

        void set(DateTime d)
        {
            year = d.year;
            nanos = d.nanos;
            tz = d.tz;
            month = d.month;
            day = d.day;
            hour = d.hour;
            minute = d.minute;
            second = d.second;
            hasTz = d.hasTz;
        }
    }

    /** A duration (Xp3Duration). */
    static final class Duration
    {
        long months;
        long seconds;
        int nanos;     // The same sign as seconds.

        Duration()
        {
        }

        Duration(long months, long seconds, int nanos)
        {
            this.months = months;
            this.seconds = seconds;
            this.nanos = nanos;
        }

        Duration copy()
        {
            return new Duration(months, seconds, nanos);
        }
    }

    /** A position in a string that is read, the end reads as 0 like the NUL of C. */
    static final class Cursor
    {
        final String s;
        int i;

        Cursor(String s)
        {
            this.s = s;
        }

        Cursor(Cursor c)
        {
            s = c.s;
            i = c.i;
        }

        char at(int k)
        {
            int j = i + k;
            return j < s.length() ? s.charAt(j) : 0;
        }

        char ch()
        {
            return at(0);
        }
    }

    // xp3_dt_fdiv
    static long fdiv(long a, long b)
    {
        long q = a / b;
        if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
        return q;
    }

    // xp3_dt_fmod
    static long fmod(long a, long b)
    {
        return a - fdiv(a, b) * b;
    }

    // xp3_dt_is_leap
    static boolean isLeap(long year)
    {
        return fmod(year, 4) == 0 && (fmod(year, 100) != 0 || fmod(year, 400) == 0);
    }

    private static final int[] DAYS = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    // xp3_dt_days_in_month
    static int daysInMonth(long year, int month)
    {
        if (month == 2 && isLeap(year)) return 29;
        return DAYS[month - 1];
    }

    /** The days since 1970-01-01 of a date of the proleptic Gregorian calendar (H. Hinnant). */
    // xp3_dt_days_from_civil
    static long daysFromCivil(long y, int m, int d)
    {
        y -= m <= 2 ? 1 : 0;
        long era = fdiv(y, 400);
        long yoe = y - era * 400;
        long doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
        long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + doe - 719468;
    }

    // xp3_dt_civil_from_days, returns the year and sets month and day in md[0] and md[1].
    static long civilFromDays(long z, int[] md)
    {
        z += 719468;
        long era = fdiv(z, 146097);
        long doe = z - era * 146097;
        long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        long mp = (5 * doy + 2) / 153;
        md[1] = (int)(doy - (153 * mp + 2) / 5 + 1);
        md[0] = (int)(mp < 10 ? mp + 3 : mp - 9);
        return yoe + era * 400 + (md[0] <= 2 ? 1 : 0);
    }

    // xp3_dt_normalize
    static void normalize(DateTime d, int kind)
    {
        switch (kind)
        {
        case DT_DATETIME:
            return;
        case DT_DATE:
            d.hour = d.minute = d.second = 0;
            d.nanos = 0;
            return;
        case DT_TIME:
            d.year = 1972;
            d.month = 12;
            d.day = 31;
            return;
        case DT_GYEARMONTH:
            d.day = 1;
            break;
        case DT_GYEAR:
            d.month = 1;
            d.day = 1;
            break;
        case DT_GMONTHDAY:
            d.year = 1972;
            break;
        case DT_GDAY:
            d.year = 1972;
            d.month = 12;
            break;
        case DT_GMONTH:
            d.year = 1972;
            d.day = 1;
            break;
        default:
            break;
        }
        d.hour = d.minute = d.second = 0;
        d.nanos = 0;
    }

    // Parsing //////////////////////////////////////////////////////////////////////////////

    // xp3_dt_digit
    static boolean digit(char ch)
    {
        return ch >= '0' && ch <= '9';
    }

    /** Exactly two digits, -1 when there are not. */
    // xp3_dt_two
    static int two(Cursor p)
    {
        if (!digit(p.at(0)) || !digit(p.at(1))) return -1;
        int v = (p.at(0) - '0') * 10 + (p.at(1) - '0');
        p.i += 2;
        return v;
    }

    // xp3_dt_char
    static boolean ch(Cursor p, char ch)
    {
        if (p.ch() != ch) return false;
        p.i++;
        return true;
    }

    /** A year: an optional minus, four digits or more without a leading zero. */
    // xp3_dt_year
    static int year(Cursor p, DateTime out)
    {
        Cursor s = new Cursor(p);
        boolean neg = ch(s, '-');
        int start = s.i;
        while (digit(s.ch())) s.i++;
        int n = s.i - start;
        if (n < 4 || (n > 4 && s.s.charAt(start) == '0')) return DT_SYNTAX;
        if (n > 9) return DT_RANGE;
        long y = 0;
        for (int q = start; q < s.i; q++) y = y * 10 + (s.s.charAt(q) - '0');
        out.year = neg ? -y : y;
        p.i = s.i;
        return DT_OK;
    }

    /** Seconds: two digits and an optional fraction, of which nine digits are kept. Returns the
        seconds, or -1, and sets d.nanos. */
    // xp3_dt_seconds
    static int seconds(Cursor p, DateTime d)
    {
        int seconds = two(p);
        if (seconds < 0) return -1;
        d.nanos = 0;
        if (p.ch() != '.') return seconds;
        p.i++;
        if (!digit(p.ch())) return -1;
        int scale = NANOS / 10;
        for (; digit(p.ch()); p.i++)
        {
            d.nanos += (p.ch() - '0') * scale;
            scale /= 10;
        }
        return seconds;
    }

    /** An optional timezone at the end: Z or +hh:mm, at most 14:00. */
    // xp3_dt_timezone
    static boolean timezone(Cursor p, DateTime d)
    {
        d.hasTz = false;
        d.tz = 0;
        if (p.ch() == 0) return true;
        if (ch(p, 'Z'))
        {
            d.hasTz = true;
            return true;
        }
        char sign = p.ch();
        if (sign != '+' && sign != '-') return false;
        p.i++;
        int h = two(p);
        if (h < 0 || !ch(p, ':')) return false;
        int m = two(p);
        if (m < 0) return false;
        if (m > 59 || h > 14 || (h == 14 && m > 0)) return false;
        d.hasTz = true;
        d.tz = (short)((sign == '-' ? -1 : 1) * (h * 60 + m));
        return true;
    }

    // xp3_dt_time, end_of_day[0] is set.
    static boolean time(Cursor p, DateTime d, boolean[] endOfDay)
    {
        int h = two(p);
        if (h < 0 || !ch(p, ':')) return false;
        int m = two(p);
        if (m < 0 || !ch(p, ':')) return false;
        int s = seconds(p, d);
        if (s < 0) return false;
        if (m > 59 || s > 59) return false;
        endOfDay[0] = false;
        if (h == 24)
        {
            // 24:00:00 is the end of the day, the start of the next.
            if (m != 0 || s != 0 || d.nanos != 0) return false;
            endOfDay[0] = true;
            h = 0;
        }
        else if (h > 23) return false;
        d.hour = h;
        d.minute = m;
        d.second = s;
        return true;
    }

    /** Parse the lexical form of the kind, without whitespace. A dateTime or time of 24:00:00
        becomes 00:00:00 of the next day. */
    // xp3_dt_parse
    static int parse(String s, int kind, DateTime out)
    {
        DateTime d = new DateTime();
        d.year = 1972;
        d.month = 12;
        d.day = 31;
        int month = 1, day = 1;
        boolean[] endOfDay = { false };
        Cursor p = new Cursor(s);
        if (kind == DT_DATETIME || kind == DT_DATE || kind == DT_GYEARMONTH || kind == DT_GYEAR)
        {
            int st = year(p, d);
            if (st != DT_OK) return st;
            if (kind != DT_GYEAR)
            {
                if (!ch(p, '-')) return DT_SYNTAX;
                month = two(p);
                if (month < 0) return DT_SYNTAX;
            }
            if (kind == DT_DATETIME || kind == DT_DATE)
            {
                if (!ch(p, '-')) return DT_SYNTAX;
                day = two(p);
                if (day < 0) return DT_SYNTAX;
            }
            if (kind == DT_DATETIME && (!ch(p, 'T') || !time(p, d, endOfDay))) return DT_SYNTAX;
        }
        else if (kind == DT_TIME)
        {
            if (!time(p, d, endOfDay)) return DT_SYNTAX;
            endOfDay[0] = false;
            month = 12;
            day = 31;
        }
        else if (kind == DT_GDAY)
        {
            if (!ch(p, '-') || !ch(p, '-') || !ch(p, '-')) return DT_SYNTAX;
            day = two(p);
            if (day < 0) return DT_SYNTAX;
            month = 12;
        }
        else
        {
            if (!ch(p, '-') || !ch(p, '-')) return DT_SYNTAX;
            month = two(p);
            if (month < 0) return DT_SYNTAX;
            if (kind == DT_GMONTHDAY)
            {
                if (!ch(p, '-')) return DT_SYNTAX;
                day = two(p);
                if (day < 0) return DT_SYNTAX;
            }
        }
        if (!timezone(p, d) || p.ch() != 0) return DT_SYNTAX;
        if (month < 1 || month > 12 || day < 1 || day > daysInMonth(d.year, month)) return DT_SYNTAX;
        d.month = month;
        d.day = day;
        normalize(d, kind);
        if (endOfDay[0])
        {
            int st = addSeconds(d, 86400, 0);
            if (st != DT_OK) return st;
        }
        out.set(d);
        return DT_OK;
    }

    // Writing //////////////////////////////////////////////////////////////////////////////

    /** Append ".fraction" without trailing zeros, nothing for zero nanoseconds. */
    // xp3_dt_fraction
    static void fraction(StringBuilder buf, int nanos)
    {
        if (nanos == 0) return;
        String f = String.format("%09d", nanos);
        int n = f.length();
        while (f.charAt(n - 1) == '0') n--;
        buf.append('.').append(f, 0, n);
    }

    private static String pad(long v, int width)
    {
        String s = Long.toString(v);
        StringBuilder b = new StringBuilder();
        for (int i = s.length(); i < width; i++) b.append('0');
        return b.append(s).toString();
    }

    /** Write the canonical form. */
    // xp3_dt_to_string
    static String toString(DateTime d, int kind)
    {
        StringBuilder tmp = new StringBuilder();
        long ay = d.year < 0 ? -d.year : d.year;
        String sign = d.year < 0 ? "-" : "";
        switch (kind)
        {
        case DT_DATETIME:
            tmp.append(sign).append(pad(ay, 4)).append('-').append(pad(d.month, 2)).append('-').append(pad(d.day, 2))
                .append('T').append(pad(d.hour, 2)).append(':').append(pad(d.minute, 2)).append(':').append(pad(d.second, 2));
            fraction(tmp, d.nanos);
            break;
        case DT_DATE:
            tmp.append(sign).append(pad(ay, 4)).append('-').append(pad(d.month, 2)).append('-').append(pad(d.day, 2));
            break;
        case DT_TIME:
            tmp.append(pad(d.hour, 2)).append(':').append(pad(d.minute, 2)).append(':').append(pad(d.second, 2));
            fraction(tmp, d.nanos);
            break;
        case DT_GYEARMONTH:
            tmp.append(sign).append(pad(ay, 4)).append('-').append(pad(d.month, 2));
            break;
        case DT_GYEAR:
            tmp.append(sign).append(pad(ay, 4));
            break;
        case DT_GMONTHDAY:
            tmp.append("--").append(pad(d.month, 2)).append('-').append(pad(d.day, 2));
            break;
        case DT_GDAY:
            tmp.append("---").append(pad(d.day, 2));
            break;
        case DT_GMONTH:
            tmp.append("--").append(pad(d.month, 2));
            break;
        default:
            break;
        }
        if (d.hasTz)
        {
            if (d.tz == 0) tmp.append('Z');
            else
            {
                int a = d.tz < 0 ? -d.tz : d.tz;
                tmp.append(d.tz < 0 ? '-' : '+').append(pad(a / 60, 2)).append(':').append(pad(a % 60, 2));
            }
        }
        return tmp.toString();
    }

    // The timeline /////////////////////////////////////////////////////////////////////////

    /** The seconds of the local time since 1970-01-01T00:00:00, without the timezone. */
    // xp3_dt_local_seconds
    static long localSeconds(DateTime d)
    {
        return daysFromCivil(d.year, d.month, d.day) * 86400 + d.hour * 3600L + d.minute * 60L + d.second;
    }

    /** Set the date and time from local seconds, the timezone is not changed. */
    // xp3_dt_set_local_seconds
    static int setLocalSeconds(DateTime d, long local)
    {
        long days = fdiv(local, 86400);
        long rest = local - days * 86400;
        int[] md = new int[2];
        long year = civilFromDays(days, md);
        if (year > DT_MAX_YEAR || year < -DT_MAX_YEAR) return DT_RANGE;
        d.year = year;
        d.month = md[0];
        d.day = md[1];
        d.hour = (int)(rest / 3600);
        d.minute = (int)(rest / 60 % 60);
        d.second = (int)(rest % 60);
        return DT_OK;
    }

    /** The point on the timeline: seconds since 1970-01-01T00:00:00Z, the nanoseconds are d.nanos. */
    // xp3_dt_timeline
    static long timeline(DateTime d, int implicitTz)
    {
        return localSeconds(d) - (long)(d.hasTz ? d.tz : implicitTz) * 60;
    }

    /** Build the value of a point on the timeline, shown in the timezone tz (minutes). */
    // xp3_dt_from_timeline
    static int fromTimeline(long seconds, int nanos, boolean hasTz, int tz, DateTime out)
    {
        DateTime d = new DateTime();
        d.hasTz = hasTz;
        d.tz = (short)(hasTz ? tz : 0);
        d.nanos = nanos;
        if (seconds > DT_MAX_SECONDS || seconds < -DT_MAX_SECONDS) return DT_RANGE;
        int st = setLocalSeconds(d, seconds + (long)d.tz * 60);
        if (st == DT_OK) out.set(d);
        return st;
    }

    /** -1, 0 or 1. */
    // xp3_dt_compare
    static int compare(DateTime a, DateTime b, int implicitTz)
    {
        long sa = timeline(a, implicitTz), sb = timeline(b, implicitTz);
        int na = a.nanos, nb = b.nanos;
        if (sa != sb) return sa < sb ? -1 : 1;
        if (na != nb) return na < nb ? -1 : 1;
        return 0;
    }

    // Arithmetic ///////////////////////////////////////////////////////////////////////////

    /** Add months (F&amp;O 10.8.4, the day is clamped to the end of the month). */
    // xp3_dt_add_months
    static int addMonths(DateTime d, long months)
    {
        // More months than the whole range of years always overflow.
        if (months > 24L * DT_MAX_YEAR || months < -24L * DT_MAX_YEAR) return DT_RANGE;
        long m = (long)d.month - 1 + months;
        long year = d.year + fdiv(m, 12);
        if (year > DT_MAX_YEAR || year < -DT_MAX_YEAR) return DT_RANGE;
        int month = (int)fmod(m, 12) + 1;
        int last = daysInMonth(year, month);
        d.year = year;
        d.month = month;
        if (d.day > last) d.day = last;
        return DT_OK;
    }

    /** Add seconds and nanoseconds to a dateTime. */
    // xp3_dt_add_seconds
    static int addSeconds(DateTime d, long seconds, int nanos)
    {
        if (seconds > DT_MAX_SECONDS || seconds < -DT_MAX_SECONDS) return DT_RANGE;
        long totalNanos = (long)d.nanos + nanos;
        long carry = fdiv(totalNanos, NANOS);
        DateTime r = d.copy();
        r.nanos = (int)(totalNanos - carry * NANOS);
        int st = setLocalSeconds(r, localSeconds(d) + seconds + carry);
        if (st == DT_OK) d.set(r);
        return st;
    }

    /** A duration of seconds and nanoseconds, given the same sign. */
    // xp3_du_make
    static Duration duMake(long seconds, long nanos)
    {
        seconds += fdiv(nanos, NANOS);
        nanos = fmod(nanos, NANOS);
        if (seconds < 0 && nanos > 0)
        {
            seconds++;
            nanos -= NANOS;
        }
        return new Duration(0, seconds, (int)nanos);
    }

    /** a - b as a dayTimeDuration. */
    // xp3_dt_subtract
    static Duration subtract(DateTime a, DateTime b, int implicitTz)
    {
        long sa = timeline(a, implicitTz), sb = timeline(b, implicitTz);
        return duMake(sa - sb, (long)a.nanos - b.nanos);
    }

    /** Move the value to the timezone tz (minutes), or remove its timezone when hasTz is
        false; a value without a timezone keeps its local time (F&amp;O 10.7). */
    // xp3_dt_adjust
    static int adjust(DateTime d, boolean hasTz, int tz)
    {
        if (!hasTz)
        {
            d.hasTz = false;
            d.tz = 0;
            return DT_OK;
        }
        if (d.hasTz)
        {
            int st = addSeconds(d, (long)(tz - d.tz) * 60, 0);
            if (st != DT_OK) return st;
        }
        d.hasTz = true;
        d.tz = (short)tz;
        return DT_OK;
    }

    // fn:parse-ietf-date ///////////////////////////////////////////////////////////////////

    // xp3_dt_space
    static boolean space(char ch)
    {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
    }

    // xp3_dt_skip_space
    static boolean skipSpace(Cursor p)
    {
        int s = p.i;
        while (space(p.ch())) p.i++;
        return p.i != s;
    }

    /** A word of letters, matched against the names without case, returns the index or -1. */
    // xp3_dt_name
    static int name(Cursor p, String[] names)
    {
        int n = 0;
        for (;;)
        {
            char c = p.at(n);
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) break;
            n++;
        }
        for (int i = 0; i < names.length; i++)
        {
            if (names[i].length() != n) continue;
            int j = 0;
            for (; j < n; j++)
            {
                char x = p.at(j), y = names[i].charAt(j);
                if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
                if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
                if (x != y) break;
            }
            if (j == n)
            {
                p.i += n;
                return i;
            }
        }
        return -1;
    }

    /** min to max digits into out[0], the count into out[1]. */
    // xp3_dt_digits
    static boolean digits(Cursor p, int min, int max, int[] out)
    {
        int v = 0, n = 0;
        while (n < max && digit(p.ch()))
        {
            v = v * 10 + (p.ch() - '0');
            p.i++;
            n++;
        }
        if (n < min || digit(p.ch())) return false;
        out[0] = v;
        out[1] = n;
        return true;
    }

    private static final String[] MONTHS =
    {
        "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec",
    };

    /** dsep ::= S | (S? "-" S?) */
    // xp3_dt_dsep
    static boolean dsep(Cursor p)
    {
        boolean space = skipSpace(p);
        if (ch(p, '-'))
        {
            skipSpace(p);
            return true;
        }
        return space;
    }

    private static final String[] TZ_NAMES = { "UT", "UTC", "GMT", "EST", "EDT", "CST", "CDT", "MST", "MDT", "PST", "PDT" };
    private static final int[] TZ_OFFSETS = { 0, 0, 0, -5, -4, -6, -5, -7, -6, -8, -7 };

    // xp3_dt_ietf_time, the offset in offset[0].
    static boolean ietfTime(Cursor p, DateTime d, int[] offset)
    {
        int[] v = new int[2];
        int h, m, s = 0;
        if (!digits(p, 1, 2, v)) return false;
        h = v[0];
        if (!ch(p, ':') || !digits(p, 2, 2, v)) return false;
        m = v[0];
        d.nanos = 0;
        if (ch(p, ':'))
        {
            if (!digits(p, 2, 2, v)) return false;
            s = v[0];
            if (p.ch() == '.')
            {
                p.i++;
                if (!digit(p.ch())) return false;
                int scale = NANOS / 10;
                for (; digit(p.ch()); p.i++)
                {
                    d.nanos += (p.ch() - '0') * scale;
                    scale /= 10;
                }
            }
        }
        if (h > 24 || m > 59 || s > 59 || (h == 24 && (m != 0 || s != 0 || d.nanos != 0))) return false;
        d.hour = h;
        d.minute = m;
        d.second = s;
        // The timezone, (S? timezone)?
        offset[0] = 0;
        int save = p.i;
        skipSpace(p);
        int i = name(p, TZ_NAMES);
        if (i >= 0)
        {
            offset[0] = TZ_OFFSETS[i] * 60;
            return true;
        }
        char sign = p.ch();
        if (sign != '+' && sign != '-')
        {
            p.i = save;
            return true;
        }
        p.i++;
        // tzoffset ::= ("+"|"-") tzhours ":"? tzminutes?, tzhours one or two digits, tzminutes two.
        int th, tm = 0, nh;
        if (!digits(p, 1, 4, v)) return false;
        th = v[0];
        nh = v[1];
        if (nh > 2)
        {
            tm = th % 100;
            th /= 100;
        }
        else if (ch(p, ':') && digit(p.ch()))
        {
            if (!digits(p, 2, 2, v)) return false;
            tm = v[0];
        }
        if (tm > 59 || th > 14 || (th == 14 && tm > 0)) return false;
        offset[0] = (sign == '-' ? -1 : 1) * (th * 60 + tm);
        // An optional "(" tzname ")" after an offset.
        save = p.i;
        skipSpace(p);
        if (ch(p, '('))
        {
            skipSpace(p);
            if (name(p, TZ_NAMES) < 0) return false;
            skipSpace(p);
            if (!ch(p, ')')) return false;
        }
        else p.i = save;
        return true;
    }

    // xp3_dt_ietf_year
    static boolean ietfYear(Cursor p, DateTime d)
    {
        int[] v = new int[2];
        if (!digits(p, 2, 4, v) || v[1] == 3) return false;
        d.year = v[1] == 2 ? 1900 + v[0] : v[0];
        return true;
    }

    private static final String[] DAY_NAMES =
    {
        "monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday",
        "mon", "tue", "wed", "thu", "fri", "sat", "sun",
    };

    /** Parse an RFC 1123 style date of fn:parse-ietf-date into a dateTime with the timezone of
        the input (a name becomes its offset, none is Z). */
    // xp3_dt_parse_ietf
    static int parseIetf(String s, DateTime out)
    {
        DateTime d = new DateTime();
        Cursor p = new Cursor(s);
        int[] offset = { 0 };
        int[] v = new int[2];
        int day, month;
        skipSpace(p);
        if (name(p, DAY_NAMES) >= 0)
        {
            ch(p, ',');
            if (!skipSpace(p)) return DT_SYNTAX;
        }
        if (digit(p.ch()))
        {
            // datespec S time
            if (!digits(p, 1, 2, v) || !dsep(p)) return DT_SYNTAX;
            day = v[0];
            month = name(p, MONTHS);
            if (month < 0 || !dsep(p) || !ietfYear(p, d)) return DT_SYNTAX;
            if (!skipSpace(p) || !ietfTime(p, d, offset)) return DT_SYNTAX;
        }
        else
        {
            // asctime ::= monthname dsep daynum S time S year
            month = name(p, MONTHS);
            if (month < 0 || !dsep(p) || !digits(p, 1, 2, v)) return DT_SYNTAX;
            day = v[0];
            if (!skipSpace(p) || !ietfTime(p, d, offset)) return DT_SYNTAX;
            if (!skipSpace(p) || !ietfYear(p, d)) return DT_SYNTAX;
        }
        skipSpace(p);
        if (p.ch() != 0) return DT_SYNTAX;
        month++;
        if (day < 1 || day > daysInMonth(d.year, month)) return DT_SYNTAX;
        d.month = month;
        d.day = day;
        boolean endOfDay = d.hour == 24;
        if (endOfDay) d.hour = 0;
        d.hasTz = true;
        d.tz = (short)offset[0];
        if (endOfDay && addSeconds(d, 86400, 0) != DT_OK) return DT_SYNTAX;
        out.set(d);
        return DT_OK;
    }

    // Durations ////////////////////////////////////////////////////////////////////////////

    /** v[0] = v[0] * m + a without overflow of int64, all non negative. */
    // xp3_du_mul_add
    static boolean duMulAdd(long[] v, long m, long a)
    {
        if (m != 0 && v[0] > (Long.MAX_VALUE - a) / m) return false;
        v[0] = v[0] * m + a;
        return true;
    }

    /** Digits into a non negative int64 (out[0]), false when there are none, overflow[0] on overflow. */
    // xp3_du_number
    static boolean duNumber(Cursor p, long[] out, boolean[] overflow)
    {
        int s = p.i;
        long[] v = { 0 };
        while (digit(p.ch()))
        {
            if (!duMulAdd(v, 10, p.ch() - '0')) overflow[0] = true;
            p.i++;
        }
        out[0] = v[0];
        return p.i != s;
    }

    private static final String DATE_DESIGNATORS = "YMD";
    private static final String TIME_DESIGNATORS = "HMS";

    /** Parse the lexical form of the kind of duration, without whitespace. */
    // xp3_du_parse
    static int duParse(String s, int kind, Duration out)
    {
        Cursor p = new Cursor(s);
        boolean neg = ch(p, '-');
        if (!ch(p, 'P')) return DT_SYNTAX;
        long years = 0, months = 0, days = 0, hours = 0, minutes = 0, seconds = 0;
        int nanos = 0;
        boolean[] overflow = { false };
        boolean any = false;
        long[] v = new long[1];
        // The date part, Y M D in this order.
        int next = 0;
        while (p.ch() != 0 && p.ch() != 'T')
        {
            if (!duNumber(p, v, overflow)) return DT_SYNTAX;
            int d = p.ch() == 0 ? -1 : DATE_DESIGNATORS.indexOf(p.ch(), next);
            if (d < 0) return DT_SYNTAX;
            char dc = DATE_DESIGNATORS.charAt(d);
            next = d + 1;
            if (dc == 'Y') years = v[0];
            else if (dc == 'M') months = v[0];
            else days = v[0];
            if (kind == DU_YEARMONTH && dc == 'D') return DT_SYNTAX;
            if (kind == DU_DAYTIME && dc != 'D') return DT_SYNTAX;
            p.i++;
            any = true;
        }
        if (ch(p, 'T'))
        {
            if (kind == DU_YEARMONTH || p.ch() == 0) return DT_SYNTAX;
            next = 0;
            while (p.ch() != 0)
            {
                if (!duNumber(p, v, overflow)) return DT_SYNTAX;
                int frac = 0;
                boolean hasFraction = false;
                if (p.ch() == '.')
                {
                    p.i++;
                    if (!digit(p.ch())) return DT_SYNTAX;
                    int scale = NANOS / 10;
                    for (; digit(p.ch()); p.i++)
                    {
                        frac += (p.ch() - '0') * scale;
                        scale /= 10;
                    }
                    hasFraction = true;
                }
                int d = p.ch() == 0 ? -1 : TIME_DESIGNATORS.indexOf(p.ch(), next);
                if (d < 0 || (hasFraction && TIME_DESIGNATORS.charAt(d) != 'S')) return DT_SYNTAX;
                char dc = TIME_DESIGNATORS.charAt(d);
                next = d + 1;
                if (dc == 'H') hours = v[0];
                else if (dc == 'M') minutes = v[0];
                else
                {
                    seconds = v[0];
                    nanos = frac;
                }
                p.i++;
                any = true;
            }
        }
        if (!any || p.ch() != 0) return DT_SYNTAX;
        if (overflow[0]) return DT_RANGE;
        // The months are years * 12 + months, the seconds ((days * 24 + hours) * 60 + minutes) * 60 + seconds.
        long[] totalMonths = { years }, totalSeconds = { days };
        if (!duMulAdd(totalMonths, 12, months) ||
            !duMulAdd(totalSeconds, 24, hours) ||
            !duMulAdd(totalSeconds, 60, minutes) ||
            !duMulAdd(totalSeconds, 60, seconds))
        {
            return DT_RANGE;
        }
        out.months = neg ? -totalMonths[0] : totalMonths[0];
        out.seconds = neg ? -totalSeconds[0] : totalSeconds[0];
        out.nanos = neg ? -nanos : nanos;
        return DT_OK;
    }

    // xp3_du_to_string
    static String duToString(Duration d, int kind)
    {
        StringBuilder tmp = new StringBuilder();
        boolean neg = d.months < 0 || d.seconds < 0 || d.nanos < 0;
        // The magnitudes as unsigned 64 bit values (that of INT64_MIN does not fit in a long).
        long months = (d.months < 0 ? -(d.months + 1) : d.months) + (d.months < 0 ? 1 : 0);
        long secs = (d.seconds < 0 ? -(d.seconds + 1) : d.seconds) + (d.seconds < 0 ? 1 : 0);
        int nanos = d.nanos < 0 ? -d.nanos : d.nanos;
        if (kind == DU_YEARMONTH)
        {
            secs = 0;
            nanos = 0;
        }
        if (kind == DU_DAYTIME) months = 0;
        if (months == 0 && secs == 0 && nanos == 0)
        {
            return kind == DU_YEARMONTH ? "P0M" : "PT0S";
        }
        tmp.append(neg ? "-" : "").append('P');
        long y = Long.divideUnsigned(months, 12), mo = Long.remainderUnsigned(months, 12);
        if (y != 0) tmp.append(Long.toUnsignedString(y)).append('Y');
        if (mo != 0) tmp.append(mo).append('M');
        long days = Long.divideUnsigned(secs, 86400);
        long h = Long.remainderUnsigned(Long.divideUnsigned(secs, 3600), 24);
        long m = Long.remainderUnsigned(Long.divideUnsigned(secs, 60), 60);
        long s = Long.remainderUnsigned(secs, 60);
        if (days != 0) tmp.append(Long.toUnsignedString(days)).append('D');
        if (h != 0 || m != 0 || s != 0 || nanos != 0)
        {
            tmp.append('T');
            if (h != 0) tmp.append(h).append('H');
            if (m != 0) tmp.append(m).append('M');
            if (s != 0 || nanos != 0)
            {
                tmp.append(s);
                fraction(tmp, nanos);
                tmp.append('S');
            }
        }
        return tmp.toString();
    }

    /** Compare the seconds parts, -1, 0 or 1. */
    // xp3_du_compare_seconds
    static int duCompareSeconds(Duration a, Duration b)
    {
        if (a.seconds != b.seconds) return a.seconds < b.seconds ? -1 : 1;
        if (a.nanos != b.nanos) return a.nanos < b.nanos ? -1 : 1;
        return 0;
    }

    // xp3_du_add_int64, null on overflow.
    static Long duAddInt64(long a, long b)
    {
        if ((b > 0 && a > Long.MAX_VALUE - b) || (b < 0 && a < Long.MIN_VALUE - b)) return null;
        return a + b;
    }

    /** a + b, both parts, null on overflow (XP3_DT_RANGE). */
    // xp3_du_add
    static Duration duAdd(Duration a, Duration b)
    {
        Long months = duAddInt64(a.months, b.months);
        if (months == null) return null;
        long nanos = (long)a.nanos + b.nanos;
        long carry = nanos / NANOS;
        nanos -= carry * NANOS;
        Long secs = duAddInt64(a.seconds, b.seconds);
        if (secs == null) return null;
        secs = duAddInt64(secs, carry);
        if (secs == null) return null;
        long sv = secs;
        // Give the nanoseconds the sign of the seconds.
        if (sv > 0 && nanos < 0)
        {
            sv--;
            nanos += NANOS;
        }
        else if (sv < 0 && nanos > 0)
        {
            sv++;
            nanos -= NANOS;
        }
        return new Duration(months, sv, (int)nanos);
    }

    // xp3_du_neg
    static Duration duNeg(Duration d)
    {
        return new Duration(-d.months, -d.seconds, -d.nanos);
    }

    /** A duration of the given seconds (unsigned) and nanoseconds, null when the seconds do not fit. */
    // xp3_du_seconds_from_parts
    static Duration duSecondsFromParts(boolean neg, long seconds, int nanos)
    {
        if (seconds < 0) return null; // Above INT64_MAX as an unsigned value.
        return new Duration(0, neg ? -seconds : seconds, neg ? -nanos : nanos);
    }
}
