/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_SERIALIZE_H
#define XML_XPATH31_SERIALIZE_H

/* The xml, xhtml, html and text output methods of Serialization 3.1, used by fn:serialize
   of xml_xpath31.c (which does the json and adaptive methods itself and the steps of the
   sequence normalization that need items).

   The input is the sequence after the atomic values became strings: nodes (not attributes)
   and strings. The rest of the normalization is done here: a document node is replaced by
   its children, adjacent texts are joined and empty texts dropped. The encoding phase is
   skipped (fn:serialize returns a string), but a character that the encoding cannot
   represent is written as a character reference, or is the error SERE0008 where that is
   not possible. The encodings are UTF-8, UTF-16, UTF-32, US-ASCII and ISO-8859-1.
   normalization-form is checked here (none, NFC, NFD, NFKC and NFKD) and applied by
   fn:serialize to the whole result. */

#ifndef BUILDING_DIST_XMQ
#include"xml_dom.h"
#endif

#include<stdbool.h>
#include<stddef.h>
#include<stdint.h>

typedef enum
{
    XP3_SER_XML,
    XP3_SER_XHTML,
    XP3_SER_HTML,
    XP3_SER_TEXT,
} Xp3SerMethod;

/** An expanded QName, uri NULL for no namespace. */
typedef struct
{
    const char *uri;
    const char *local;
} Xp3SerName;

/** A character map entry: the character ch is written as str. */
typedef struct
{
    uint32_t ch;
    const char *str;
} Xp3SerCharMap;

typedef struct
{
    int method;                     // Xp3SerMethod
    bool indent;
    bool omit_xml_declaration;
    bool undeclare_prefixes;
    bool escape_uri_attributes;
    bool include_content_type;
    bool byte_order_mark;
    int standalone;                 // -1 omit, 0 no, 1 yes.
    const char *doctype_system;     // NULL when absent.
    const char *doctype_public;
    const char *version;            // The version parameter, eg "1.0".
    double html_version;            // The requested html version.
    const char *encoding;
    const char *media_type;         // NULL for the default of the method.
    const char *normalization_form; // NULL for none.
    const Xp3SerName *cdata;
    size_t num_cdata;
    const Xp3SerName *suppress;
    size_t num_suppress;
    const Xp3SerCharMap *maps;
    size_t num_maps;
} Xp3SerParams;

/** One item of the sequence to serialize: a node, or a string when node is NULL. */
typedef struct
{
    const XMQNode *node;
    const char *text;
} Xp3SerItem;

/** The defaults of fn:serialize: the xml method, no declaration, html version 5, utf-8. */
void xp3_ser_defaults(Xp3SerParams *p);
/** The highest code point the encoding can represent, 0 when it is not supported. */
uint32_t xp3_ser_encoding_max(const char *encoding);
/** The string of the character map for ch, or NULL. */
const char *xp3_ser_char_map(const Xp3SerParams *p, uint32_t ch);
/** Check the parameters of a method that are not checked by the item rules: the encoding
    (SESU0007), version (SESU0013), normalization-form (SESU0011) and the combinations
    (SEPM0009, SEPM0010). Returns false with the code and a message. */
bool xp3_ser_check(const Xp3SerParams *p, char code[16], char *error, size_t error_size);
/** Serialize the items. Returns a string allocated with malloc, or NULL with the error code
    (eg SEPM0004, or XPDY0130 when out of memory) and a message. */
/** Mark a text node as output without escaping (disable-output-escaping of XSLT). */
void xp3_ser_set_raw(XMQNode *text);
bool xp3_ser_is_raw(const XMQNode *text);

char *xp3_ser_serialize(const Xp3SerParams *p, const Xp3SerItem *items, size_t num_items, char code[16],
                        char *error, size_t error_size);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_SERIALIZE_MODULE
#endif

#endif // XML_XPATH31_SERIALIZE_H
