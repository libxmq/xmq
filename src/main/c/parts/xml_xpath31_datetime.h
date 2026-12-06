/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_DATETIME_H
#define XML_XPATH31_DATETIME_H

/* The date, time and duration values of XPath 3.1 (F&O 3.1 chapters 8 to 10), used by
   xml_xpath31.c.

   A date or time value (xs:dateTime, date, time, gYearMonth, gYear, gMonthDay, gDay and
   gMonth) holds all the components of a dateTime. The components that its type does not
   have are those of its starting instant, the reference 1972-12-31T00:00:00 that F&O uses
   for comparisons: a gMonth --05 is held as 1972-05-01T00:00:00, a time 10:00:00 as
   1972-12-31T10:00:00. Years follow XSD 1.1: year 0 is 1 BCE, and they are limited to
   nine digits. Seconds keep nine fraction digits (nanoseconds), more are truncated.

   A duration is a number of months and a number of seconds with nanoseconds, all with the
   same sign. An xs:yearMonthDuration has no seconds, an xs:dayTimeDuration no months.

   Timezones and the timeline: a value without a timezone is placed on the timeline with
   the implicit timezone, given in minutes east of UTC. */

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

/** The kinds of date and time values, each is a type of xs. */
typedef enum
{
    XP3_DT_DATETIME,
    XP3_DT_DATE,
    XP3_DT_TIME,
    XP3_DT_GYEARMONTH,
    XP3_DT_GYEAR,
    XP3_DT_GMONTHDAY,
    XP3_DT_GDAY,
    XP3_DT_GMONTH,
} Xp3DateKind;

/** The kinds of durations. */
typedef enum
{
    XP3_DU_DURATION,
    XP3_DU_YEARMONTH,
    XP3_DU_DAYTIME,
} Xp3DurationKind;

typedef struct Xp3DateTime
{
    int64_t year;
    uint32_t nanos;
    int16_t tz;        // Minutes east of UTC, when has_tz.
    uint8_t month, day, hour, minute, second;
    bool has_tz;
} Xp3DateTime;

typedef struct Xp3Duration
{
    int64_t months;
    int64_t seconds;
    int32_t nanos;     // The same sign as seconds.
} Xp3Duration;

typedef enum
{
    XP3_DT_OK,
    XP3_DT_SYNTAX,     // Not a lexical form of the type, or an invalid date (FORG0001).
    XP3_DT_RANGE,      // A year beyond nine digits (FODT0001) or a duration beyond 64 bits (FODT0002).
} Xp3DtStatus;

/** The largest year, and the smallest is its negation. */
#define XP3_DT_MAX_YEAR 999999999
/** A buffer of this size holds any value written by xp3_dt_to_string and xp3_du_to_string. */
#define XP3_DT_STRING_SIZE 64

/** Parse the lexical form of the kind, without whitespace. A dateTime or time of 24:00:00
    becomes 00:00:00 of the next day. */
Xp3DtStatus xp3_dt_parse(const char *s, Xp3DateKind kind, Xp3DateTime *out);
/** Write the canonical form. */
void xp3_dt_to_string(const Xp3DateTime *d, Xp3DateKind kind, char *buf, size_t size);
/** Keep the components of the kind and set the others to those of the starting instant. */
void xp3_dt_normalize(Xp3DateTime *d, Xp3DateKind kind);
/** Whether the year is a leap year, and the days of the month. */
bool xp3_dt_is_leap(int64_t year);
int xp3_dt_days_in_month(int64_t year, int month);

/** The point on the timeline: seconds since 1970-01-01T00:00:00Z and nanoseconds 0..999999999. */
void xp3_dt_timeline(const Xp3DateTime *d, int implicit_tz, int64_t *seconds, int32_t *nanos);
/** Build the value of a point on the timeline, shown in the timezone tz (minutes). */
Xp3DtStatus xp3_dt_from_timeline(int64_t seconds, int32_t nanos, bool has_tz, int tz, Xp3DateTime *out);
/** -1, 0 or 1. */
int xp3_dt_compare(const Xp3DateTime *a, const Xp3DateTime *b, int implicit_tz);

/** Add months (F&O 10.8.4, the day is clamped to the end of the month), or seconds and
    nanoseconds, to a dateTime. */
Xp3DtStatus xp3_dt_add_months(Xp3DateTime *d, int64_t months);
Xp3DtStatus xp3_dt_add_seconds(Xp3DateTime *d, int64_t seconds, int32_t nanos);
/** a - b as a dayTimeDuration. */
Xp3DtStatus xp3_dt_subtract(const Xp3DateTime *a, const Xp3DateTime *b, int implicit_tz, Xp3Duration *out);
/** Move the value to the timezone tz (minutes), or remove its timezone when has_tz is
    false; a value without a timezone keeps its local time (F&O 10.7). */
Xp3DtStatus xp3_dt_adjust(Xp3DateTime *d, bool has_tz, int tz);

/** Parse an RFC 1123 style date of fn:parse-ietf-date into a dateTime with the timezone of
    the input (a name becomes its offset, none is Z). */
Xp3DtStatus xp3_dt_parse_ietf(const char *s, Xp3DateTime *out);

/** Parse the lexical form of the kind of duration, without whitespace. */
Xp3DtStatus xp3_du_parse(const char *s, Xp3DurationKind kind, Xp3Duration *out);
void xp3_du_to_string(Xp3Duration d, Xp3DurationKind kind, char *buf, size_t size);
/** Compare the seconds parts, -1, 0 or 1. */
int xp3_du_compare_seconds(Xp3Duration a, Xp3Duration b);
/** a + b, both parts, XP3_DT_RANGE on overflow. */
Xp3DtStatus xp3_du_add(Xp3Duration a, Xp3Duration b, Xp3Duration *out);
Xp3Duration xp3_du_neg(Xp3Duration d);
/** A duration of the given seconds and nanoseconds, false when the seconds do not fit. */
bool xp3_du_seconds_from_parts(bool neg, uint64_t seconds, uint32_t nanos, Xp3Duration *out);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_DATETIME_MODULE
#endif

#endif // XML_XPATH31_DATETIME_H
