/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_JSON_H
#define XML_XPATH31_JSON_H

/* The JSON text parser of XPath 3.1, used by xml_xpath31.c for fn:parse-json, json-doc
   and json-to-xml (F&O 3.1 section 17.5).

   The input is a JSON-text of RFC 7159: any value surrounded by whitespace, after an
   optional byte order mark. The parser is strict also when the option liberal is true,
   which F&O allows (the extensions accepted are implementation-defined). The result is a
   tree that keeps every string in its escaped form (the text between the quotes) and every
   number as its text, since the functions treat escapes and numbers differently; the
   escapes are already checked, xp3_json_string_char decodes them. */

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

typedef enum
{
    XP3_JSON_OK,
    XP3_JSON_SYNTAX,   // Not a JSON text (FOJS0001).
    XP3_JSON_DEPTH,    // Nested deeper than XP3_JSON_MAX_DEPTH.
    XP3_JSON_MEMORY,
} Xp3JsonStatus;

typedef enum
{
    XP3_JSON_OBJECT,
    XP3_JSON_ARRAY,
    XP3_JSON_STRING,
    XP3_JSON_NUMBER,
    XP3_JSON_TRUE,
    XP3_JSON_FALSE,
    XP3_JSON_NULL,
} Xp3JsonKind;

// The deepest nesting of arrays and objects.
#define XP3_JSON_MAX_DEPTH 1000

typedef struct Xp3JsonValue
{
    int kind;              // Xp3JsonKind
    // A string: the text between the quotes, escapes not decoded. A number: its text.
    const char *text;
    size_t len;
    // The members of an array, the values of an object.
    struct Xp3JsonValue **kids;
    size_t num_kids;
    // The keys of an object, escaped like a string.
    const char **keys;
    size_t *key_lens;
} Xp3JsonValue;

typedef struct Xp3JsonDoc Xp3JsonDoc;

/** Parse the JSON text of len bytes (UTF-8). Returns the document, or NULL with the status
    and a message in error. When liberal is true the text can also have comments, // to the end
    of the line and between slash star and star slash, a comma after the last member of an
    array or object, and control characters, eg newlines, that are not escaped in a string. */
Xp3JsonDoc *xp3_json_parse(const char *text, size_t len, bool liberal, Xp3JsonStatus *status, char *error, size_t error_size);
Xp3JsonValue *xp3_json_root(Xp3JsonDoc *doc);
void xp3_json_free(Xp3JsonDoc *doc);

/** Decode the character at p of an escaped JSON string that ends at end: its code point,
    whether it was an escape, and the bytes it takes. 𝄞 is one escape of the
    code point U+1D11E, a surrogate that is not part of such a pair is an escape of its own
    code point. */
size_t xp3_json_string_char(const char *p, const char *end, uint32_t *cp, bool *escaped);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_JSON_MODULE
#endif

#endif // XML_XPATH31_JSON_H
