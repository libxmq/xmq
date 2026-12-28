/* libxmq - Copyright (C) 2023 Fredrik Öhrström (spdx: MIT)

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

#ifndef TEXT_H
#define TEXT_H

#include"xmq.h"
#include<stdbool.h>
#include<stdlib.h>

// The status and a string, that the caller frees, returned by the quoting functions.
// Defined here and in xmq_internals.h, whichever is included first.
#ifndef XMQ_RETURN_STRING_DEFINED
#define XMQ_RETURN_STRING_DEFINED
struct XMQReturnString
{
    XMQStatus status;
    char *string;
};
typedef struct XMQReturnString XMQReturnString;
#endif

/**
    UTF8Char: storage for 1 to 4 utf8 bytes

    An utf8 char is at most 4 bytes since the max unicode nr is capped at U+10FFFF:

    Add an extra byte that we can set to zero if we need.
*/
#define MAX_NUM_UTF8_BYTES (4+1)
typedef struct
{
    char bytes[MAX_NUM_UTF8_BYTES];
} UTF8Char;

size_t count_whitespace(const char *i, const char *stop);
bool decode_utf8(const char *start, const char *stop, int *out_char, size_t *out_len);
/** Find the first invalid UTF-8 sequence: a stray continuation byte, a truncated
    sequence, an overlong encoding, a surrogate or a code point above U+10FFFF.
    Returns NULL if all is valid. *bad_len is the length of the invalid sequence,
    the first byte and the continuation bytes that follow it (at most 4). */
const char *find_invalid_utf8(const char *start, const char *stop, size_t *bad_len);
size_t encode_utf8(int uc, UTF8Char *utf8);
const char *has_ending_nl_space(const char *start, const char *stop, size_t *only_newlines);
const char *has_leading_space_nl(const char *start, const char *stop, size_t *only_newlines);
bool has_leading_ending_different_quotes(const char *start, const char *stop);
bool has_newlines(const char *start, const char *stop);
bool has_must_escape_chars(const char *start, const char *stop);
bool has_all_quotes(const char *start, const char *stop);
bool has_all_whitespace(const char *start, const char *stop, bool *all_space, bool *only_newlines);
void increment(char c, size_t num_bytes, const char **i, size_t *line, size_t *col);
bool is_lowercase_hex(char c);
bool is_xmq_token_whitespace(char c);
bool is_xml_whitespace(char c);
bool is_all_xml_whitespace(const char *s);
bool is_xmq_element_name(const char *start, const char *stop, const char **colon);
bool is_xmq_element_start(char c);
bool is_xmq_text_name(char c);
bool is_hex(char c);
unsigned char hex_value(char c);
bool is_unicode_whitespace(const char *start, const char *stop);
size_t num_utf8_bytes(char c);
size_t peek_utf8_char(const char *start, const char *stop, UTF8Char *uc);
void str_b_u_len(const char *start, const char *stop, size_t *b_len, size_t *u_len);
char to_hex(int c);
bool utf8_char_to_codepoint_string(UTF8Char *uc, char *buf);
// Quote the text as a C string literal, for C source, clines and messages. A control character
// without a letter has three octal digits, eg \033, since \x takes all the hex digits it finds.
XMQReturnString xmq_quote_as_c(const char *start, const char *stop, bool add_quotes);
// Quote the text as a json string, which also is a double quoted yaml string. A control character
// without a letter is written like \u001b.
XMQReturnString xmq_quote_as_json(const char *start, const char *stop, bool add_quotes);
// Decode the escapes of a C string literal, or of a json string, without its quotes. NULL if
// they are wrong, if a " is not escaped, or if the result has a NUL or is not utf8.
char *xmq_unescape_c(const char *start, const char *stop);
char *xmq_unescape_json(const char *start, const char *stop);
// Decode the quoted string that comes first, after whitespace. If it is wrong the result is the
// text [Not a valid C escaped string] or [Not a valid json string].
XMQReturnString xmq_unquote_as_c(const char *start, const char *stop);
XMQReturnString xmq_unquote_as_json(const char *start, const char *stop);
char *potentially_add_leading_ending_space(const char *start, const char *stop);
bool find_line_col(const char *start, const char *stop, size_t at, int *line, int *col);
const char *find_eol_or_stop(const char *start, const char *stop);

// Fetch a pointer to a NULL ended array of char pointers to category parts for the given name.
// For input "Lu" this function returns the array { "Lu", 0 }
// For input "L" this function returns the array  { "Lu","Ll","Lt","Lm","Lo",0 }
const char **unicode_lookup_category_parts(const char *name);

// A range of unicode code points, from and to inclusive.
typedef struct UnicodeCategoryRange UnicodeCategoryRange;
struct UnicodeCategoryRange
{
    int from;
    int to;
};

// Return the sorted, non overlapping, ranges of the unicode code points of a category.
// Ie. Ll=Letters lowercase, Lu=Letters uppercase etc.
bool unicode_get_category_part(const char *part, UnicodeCategoryRange **out_cat, size_t *out_cat_len);

// True if the code point is in one of the ranges, a binary search.
bool category_has_code(int code, UnicodeCategoryRange *cat, size_t cat_len);

bool ends_with(const char *start, const char *stop, const char *pattern);

#define TEXT_MODULE

#endif // TEXT_H
