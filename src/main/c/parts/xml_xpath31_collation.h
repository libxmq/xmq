/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_COLLATION_H
#define XML_XPATH31_COLLATION_H

/* The collations of select3 (F&O 3.1 5.3): the codepoint collation, the HTML ASCII case
   insensitive collation and the UCA collation http://www.w3.org/2013/collation/UCA with
   its parameters. The UCA collation is the Unicode Collation Algorithm (UTS #10) with the
   DUCET, whose tables are generated into xml_xpath31_collation_tables.c by
   scripts/generate_xml_xpath31_collation_tables.py (3rdparty/fetch_and_build.sh ucd).
   There are no tailorings: every language collates like the root. */

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

#define XP3_COLLATION_CODEPOINT "http://www.w3.org/2005/xpath-functions/collation/codepoint"
#define XP3_COLLATION_HTML_ASCII "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive"
#define XP3_COLLATION_UCA "http://www.w3.org/2013/collation/UCA"

typedef enum
{
    XP3_COLLATION_KIND_CODEPOINT,
    XP3_COLLATION_KIND_HTML_ASCII,
    XP3_COLLATION_KIND_UCA,
} Xp3CollationKind;

/** A collation with the parameters of the UCA collation, see xp3_collation_parse. */
typedef struct
{
    Xp3CollationKind kind;
    int strength;     // 1 primary, 2 secondary, 3 tertiary, 4 quaternary, 5 identical.
    int max_variable; // 0 space, 1 punct, 2 symbol, 3 currency.
    int alternate;    // 0 non-ignorable, 1 shifted, 2 blanked.
    bool backwards;   // The secondary weights are compared from the end.
    bool case_level;  // A level of the case (upper or lower) after the secondary level.
    int case_first;   // 0 the DUCET order, 1 lower first, 2 upper first.
    bool numeric;     // A run of decimal digits collates as its number.
} Xp3Collation;

/** Parse the absolute collation URI into out. Returns false when the collation is not
    supported (FOCH0002), with the reason in error. A UCA parameter that is unknown or has
    a value that is not supported is ignored with fallback=yes (the default) and is an
    error with fallback=no. */
bool xp3_collation_parse(const char *uri, Xp3Collation *out, char *error, size_t error_size);

/** The collation key of the UTF-8 text s of len bytes: two texts compare like their keys
    compared with memcmp (a shorter key that is a prefix sorts first). Returns a key that
    the caller frees, its length in key_len, or NULL for invalid UTF-8 or out of memory. */
unsigned char *xp3_collation_key(const Xp3Collation *c, const char *s, size_t len, size_t *key_len);

/** Compare the UTF-8 texts a and b with the collation: -1, 0 or 1 (-2 when out of memory). */
int xp3_collation_compare(const Xp3Collation *c, const char *a, size_t alen, const char *b, size_t blen);

typedef enum
{
    XP3_COLLATION_CONTAINS,    // The first match anywhere.
    XP3_COLLATION_STARTS_WITH, // A match at the start.
    XP3_COLLATION_ENDS_WITH,   // A match at the end.
} Xp3CollationMatch;

/** Find the collation units of t in s (F&O 5.3.1, minimal match): true with the byte range
    [*start, *end) of the characters of s that the matched units come from, at the start
    for an empty match. With the codepoint collation the units are the code points. Returns
    false when there is no match, and sets *start to SIZE_MAX when out of memory. */
bool xp3_collation_find(const Xp3Collation *c, const char *s, size_t slen, const char *t, size_t tlen,
                        Xp3CollationMatch match, size_t *start, size_t *end);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_COLLATION_MODULE
#endif

#endif // XML_XPATH31_COLLATION_H
