/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_CASE_H
#define XML_XPATH31_CASE_H

/* The Unicode case mappings of fn:upper-case and fn:lower-case, and the case variants of
   the flag i of the regular expressions, the tables are generated
   into xml_xpath31_case.c by scripts/generate_xml_xpath31_case_tables.py. */

#include<stddef.h>
#include<stdint.h>

/** Write the upper case of the character cp (one to three characters) into out and return
    how many. A character without an upper case maps to itself. */
size_t xp3_case_upper(uint32_t cp, uint32_t out[3]);
/** The same for the lower case. */
size_t xp3_case_lower(uint32_t cp, uint32_t out[3]);
/** Write the other characters of the case class of cp (connected by single character
    upper and lower case mappings, eg k for K and the Kelvin sign) into out, at most max,
    and return how many. */
size_t xp3_case_variants(uint32_t cp, uint32_t *out, size_t max);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_CASE_MODULE
#endif

#endif // XML_XPATH31_CASE_H
