/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_NORMALIZE_H
#define XML_XPATH31_NORMALIZE_H

/* The Unicode normalization forms (UAX #15) of fn:normalize-unicode and of the
   serialization parameter normalization-form. The tables and the code are generated into
   xml_xpath31_normalize.c by scripts/generate_xml_xpath31_normalize_tables.py from the
   Unicode Character Database (3rdparty/fetch_and_build.sh ucd). */

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

typedef enum
{
    XP3_NFC,
    XP3_NFD,
    XP3_NFKC,
    XP3_NFKD,
} Xp3NormalizationForm;

/** The version of the Unicode Character Database of the tables, eg "15.1.0". */
extern const char *xp3_normalize_unicode_version;

/** Normalize the UTF-8 text s of len bytes to the form. Returns a NUL terminated text
    that the caller frees, its length in out_len, or NULL for invalid UTF-8 (or when out
    of memory). */
char *xp3_normalize(const char *s, size_t len, Xp3NormalizationForm form, size_t *out_len);

/** The canonical combining class of the code point (0 for a starter). */
int xp3_normalize_class(uint32_t cp);

/** Whether this is a composing character: its combining class is not 0, or it is the second
    character of a primary composite. A text in the form FULLY-NORMALIZED does not start with one. */
bool xp3_normalize_is_composing(uint32_t cp);

/** The most code points of a full canonical decomposition. */
#define XP3_NORMALIZE_MAX_CANONICAL 4

/** Write the full canonical decomposition of the code point (Hangul included) into out,
    which has room for XP3_NORMALIZE_MAX_CANONICAL code points, and return their number:
    1 with the code point itself when it does not decompose. The canonical ordering of
    the result with its neighbours is left to the caller. */
size_t xp3_normalize_decompose(uint32_t cp, uint32_t *out);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_NORMALIZE_MODULE
#endif

#endif // XML_XPATH31_NORMALIZE_H
