/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_REGEX_H
#define XML_XPATH31_REGEX_H

/* The regular expressions of XPath 3.1 (F&O 3.1 section 5.6) for fn:matches, fn:replace,
   fn:tokenize and fn:analyze-string, used by xml_xpath31.c.

   The syntax is the one of XML Schema 1.1 (Part 2, appendix G) with the additions of F&O:
   the anchors ^ and $, the reluctant quantifiers *? +? ?? {n,m}?, back references \1,
   non-capturing groups (?:...), the single character escape \$ and the flags s, m, i, x
   and q. In the XSD mode (XP3_RE_XSD) the syntax is the plain XSD one, where ^ and $ are
   ordinary characters, and a match is always of the whole string.

   The expression is parsed into a tree and compiled into a program for a backtracking
   matcher, which keeps its own stack (no recursion over the input) and stops with
   XP3_RE_LIMIT after XP3_RE_MAX_STEPS steps, so that a catastrophic expression like
   (a*)*b gives an error instead of a hang. The categories \p{..}, \d and \w use the
   Unicode categories of text.c (the tables of the ixml engine), the blocks \p{Is..} use
   xml_unicode (Unicode 4.0.1, like the XSD regular expressions of xml_xsd10_regexp), the flag i
   the case variants of xml_xpath31_case.

   New code that needs regular expressions should use this part, not xml_xsd10_regexp, which is
   the libxml2 automaton kept for the XSD validation. */

#include<stdbool.h>
#include<stddef.h>

typedef struct Xp3Regex Xp3Regex;

typedef enum
{
    XP3_RE_OK,
    XP3_RE_BAD_FLAGS,  // FORX0001
    XP3_RE_SYNTAX,     // FORX0002
    XP3_RE_LIMIT,      // The matcher took too many steps, or the program is too large.
    XP3_RE_MEMORY,
} Xp3RegexStatus;

/** The XPath 3.1 syntax and search, or the plain XSD syntax and whole string matches. */
#define XP3_RE_XSD 1

/** The most steps of one call of xp3_regex_search. */
#define XP3_RE_MAX_STEPS 50000000

/** Compile the expression with the flags (NULL for none). Returns NULL and sets status,
    and a message in error, when it is invalid. */
Xp3Regex *xp3_regex_compile(const char *pattern, const char *flags, int mode, Xp3RegexStatus *status,
                            char *error, size_t error_size);
void xp3_regex_free(Xp3Regex *re);
/** The number of capturing groups. */
size_t xp3_regex_num_groups(const Xp3Regex *re);
/** The capturing group that encloses the group (1 to num_groups), 0 when none does. */
size_t xp3_regex_group_parent(const Xp3Regex *re, size_t group);
/** Whether the expression matches the empty string (at the start of the empty string). */
bool xp3_regex_matches_empty(Xp3Regex *re, Xp3RegexStatus *status);

/** Find the first match in s (len bytes of UTF-8) that starts at or after the byte offset
    start. On a match, groups[2*k] and groups[2*k+1] are the byte offsets of the start and
    end of group k (0 is the whole match), or -1 when the group did not take part, for k up
    to xp3_regex_num_groups. Returns 1 for a match, 0 for none, or -1 with status set. */
int xp3_regex_search(Xp3Regex *re, const char *s, size_t len, size_t start, long *groups, Xp3RegexStatus *status);
/** Whether the whole string matches, the matching of XSD patterns. */
int xp3_regex_match_whole(Xp3Regex *re, const char *s, size_t len, Xp3RegexStatus *status);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_REGEX_MODULE
#endif

#endif // XML_XPATH31_REGEX_H
