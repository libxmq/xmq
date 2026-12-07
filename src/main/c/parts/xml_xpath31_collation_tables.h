/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_COLLATION_TABLES_H
#define XML_XPATH31_COLLATION_TABLES_H

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

/* The DUCET of the Unicode Collation Algorithm (UTS #10), generated into
   xml_xpath31_collation_tables.c by scripts/generate_xml_xpath31_collation_tables.py. A
   collation element is packed as primary << 16 | secondary << 5 | tertiary. */

typedef struct
{
    const uint32_t *cps;  // The code points of the contraction.
    uint8_t cp_len;
    const uint32_t *ces;  // Its collation elements.
    uint8_t ce_len;
} Xp3UcaContraction;

/** The most collation elements of one code point or contraction. */
#define XP3_UCA_MAX_ELEMENTS 32

/** The version of the UCA of the tables, eg "15.1.0". */
extern const char *xp3_uca_version;

/** The tops of the primaries of the variable groups space, punct, symbol and currency. */
extern const uint16_t xp3_uca_variable_top[4];

/** Write the collation elements of the code point (from the DUCET or the implicit weights)
    into out, which has room for XP3_UCA_MAX_ELEMENTS, and return their number. */
size_t xp3_uca_lookup(uint32_t cp, uint32_t *out);

/** The contractions that start with the code point, sorted, and their number in count. */
const Xp3UcaContraction *xp3_uca_contractions(uint32_t first, size_t *count);

/** The value 0-9 of a decimal digit (Nd), or -1. */
int xp3_uca_digit(uint32_t cp);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_COLLATION_TABLES_MODULE
#endif

#endif // XML_XPATH31_COLLATION_TABLES_H
