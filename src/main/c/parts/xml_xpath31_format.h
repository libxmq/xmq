/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_FORMAT_H
#define XML_XPATH31_FORMAT_H

/* The formatting functions of XPath 3.1, used by xml_xpath31.c: fn:format-integer (F&O 3.1
   section 4.6.1), fn:format-number (4.7) and fn:format-date, format-time and
   format-dateTime (9.8.4).

   The only language is English: other languages fall back to it (the date functions then
   start the result with [Language: en]). The numbering sequences are the decimal digits of
   every Unicode digit family, A a i I w W Ww, and the sequences that start with Α α and
   with the symbols of xp3_fmt_sequences, eg ① ⑴ ⒈.
   The calendars are AD (the default), CE and ISO; another known designator falls back to
   AD with [Calendar: AD] first. A place is ignored and timezones have no names.

   The digit families and the letters and numbers (which are not grouping separators)
   come from the Unicode categories of text.c, which the ixml engine uses too.

   Every function returns a string allocated with malloc, or NULL with the status set and
   a message in error. */

#ifndef BUILDING_DIST_XMQ
#include"xml_xpath31_datetime.h"
#include"xml_xpath31_decimal.h"
#endif

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

typedef enum
{
    XP3_FMT_OK,
    XP3_FMT_PICTURE,    // An invalid picture: FODF1310 for numbers, FOFD1340 for dates.
    XP3_FMT_COMPONENT,  // A component that the value does not have (FOFD1350).
    XP3_FMT_MEMORY,
} Xp3FmtStatus;

/** The properties of a decimal format (F&O 4.7.1), the characters are code points. */
typedef struct Xp3DecimalFormat
{
    uint32_t decimal_separator, grouping_separator, exponent_separator, minus_sign;
    uint32_t percent, per_mille, zero_digit, digit, pattern_separator;
    const char *infinity, *nan;
} Xp3DecimalFormat;

/** The number to format: an xs:decimal (or integer), or an xs:double or xs:float. */
typedef struct Xp3FmtNumber
{
    bool is_dec;
    bool is_float;   // The double holds an xs:float.
    Xp3Dec dec;
    double d;
} Xp3FmtNumber;

/** The unnamed decimal format: . , e - % ‰ 0 # ; Infinity NaN. */
void xp3_decimal_format_default(Xp3DecimalFormat *df);
/** The zero of the digit family of the code point (category Nd), or 0 when it is not a
    decimal digit. */
uint32_t xp3_digit_zero(uint32_t cp);

/** fn:format-integer of an integer value (scale 0). */
char *xp3_format_integer(Xp3Dec value, const char *picture, Xp3FmtStatus *status, char *error, size_t error_size);
/** fn:format-number. */
char *xp3_format_number(Xp3FmtNumber value, const char *picture, const Xp3DecimalFormat *df, Xp3FmtStatus *status,
                        char *error, size_t error_size);

/** fn:format-date, format-time and format-dateTime (kind XP3_DT_DATE, XP3_DT_TIME or
    XP3_DT_DATETIME). The language is NULL for the default. The calendar is NULL for the
    default, otherwise a designator in no namespace (an unknown one is FOFD1340) or ""
    for a calendar in a namespace, which is not supported. */
char *xp3_format_date(const Xp3DateTime *value, Xp3DateKind kind, const char *picture, const char *language,
                      const char *calendar, Xp3FmtStatus *status, char *error, size_t error_size);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_FORMAT_MODULE
#endif

#endif // XML_XPATH31_FORMAT_H
