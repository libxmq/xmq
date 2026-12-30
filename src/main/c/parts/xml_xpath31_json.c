/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The JSON text parser of XPath 3.1, see xml_xpath31_json.h. */

#include"xml_xpath31_json.h"

#include<stdarg.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#ifdef XML_XPATH31_JSON_MODULE

// The values and arrays of a document are taken from blocks that are freed together.
typedef struct Xp3JsonBlock
{
    struct Xp3JsonBlock *next;
    size_t used, size;
} Xp3JsonBlock;

struct Xp3JsonDoc
{
    Xp3JsonBlock *blocks;
    Xp3JsonValue *root;
};

typedef struct
{
    Xp3JsonDoc *doc;
    const char *start, *p, *end;
    bool liberal;
    Xp3JsonStatus status;
    char *error;
    size_t error_size;
} Xp3JsonParser;

static void *xp3_json_alloc(Xp3JsonParser *jp, size_t n)
{
    n = (n + 15) & ~(size_t)15;
    Xp3JsonBlock *b = jp->doc->blocks;
    if (!b || b->used + n > b->size)
    {
        size_t size = n > 65536 ? n : 65536;
        b = (Xp3JsonBlock*)malloc(sizeof(Xp3JsonBlock) + 16 + size);
        if (!b) return NULL;
        b->next = jp->doc->blocks;
        b->used = 0;
        b->size = size;
        jp->doc->blocks = b;
    }
    char *base = (char*)(b + 1);
    base += (16 - ((uintptr_t)base & 15)) & 15;
    void *r = base + b->used;
    b->used += n;
    memset(r, 0, n);
    return r;
}

static bool xp3_json_fail(Xp3JsonParser *jp, Xp3JsonStatus st, const char *fmt, ...)
{
    if (jp->status != XP3_JSON_OK) return false;
    jp->status = st;
    if (jp->error_size)
    {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(jp->error, jp->error_size, fmt, ap);
        va_end(ap);
        size_t n = strlen(jp->error);
        if (st == XP3_JSON_SYNTAX && n < jp->error_size) snprintf(jp->error + n, jp->error_size - n, " at offset %zu", (size_t)(jp->p - jp->start));
    }
    return false;
}

static void xp3_json_ws(Xp3JsonParser *jp)
{
    for (;;)
    {
        while (jp->p < jp->end && (*jp->p == ' ' || *jp->p == '\t' || *jp->p == '\n' || *jp->p == '\r')) jp->p++;
        if (!jp->liberal || jp->end - jp->p < 2 || *jp->p != '/') return;
        if (jp->p[1] == '/')
        {
            while (jp->p < jp->end && *jp->p != '\n') jp->p++;
        }
        else if (jp->p[1] == '*')
        {
            const char *i = jp->p + 2;
            while (jp->end - i >= 2 && (i[0] != '*' || i[1] != '/')) i++;
            if (jp->end - i < 2) return; // Not terminated, a syntax error at the comment.
            jp->p = i + 2;
        }
        else return;
    }
}

static int xp3_json_hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool xp3_json_hex4(const char *p, const char *end, uint32_t *v)
{
    if (end - p < 4) return false;
    uint32_t r = 0;
    for (int i = 0; i < 4; i++)
    {
        int h = xp3_json_hex(p[i]);
        if (h < 0) return false;
        r = r * 16 + (uint32_t)h;
    }
    *v = r;
    return true;
}

/** A string at the quote, its escaped text in text and len. */
static bool xp3_json_string(Xp3JsonParser *jp, const char **text, size_t *len)
{
    jp->p++;
    const char *s = jp->p;
    while (jp->p < jp->end && *jp->p != '"')
    {
        unsigned char ch = (unsigned char)*jp->p;
        if (ch < 0x20 && !jp->liberal) return xp3_json_fail(jp, XP3_JSON_SYNTAX, "a control character must be escaped in a JSON string");
        if (ch == '\\')
        {
            if (jp->p + 1 >= jp->end) break;
            char e = jp->p[1];
            if (e == 'u')
            {
                uint32_t v;
                if (!xp3_json_hex4(jp->p + 2, jp->end, &v)) return xp3_json_fail(jp, XP3_JSON_SYNTAX, "\\u must be followed by four hexadecimal digits");
                jp->p += 6;
                continue;
            }
            if (!strchr("\"\\/bfnrt", e) || !e)
            {
                // The whole character, not the first byte of it.
                uint32_t cp;
                bool escaped;
                size_t n = xp3_json_string_char(jp->p + 1, jp->end, &cp, &escaped);
                return xp3_json_fail(jp, XP3_JSON_SYNTAX, "invalid escape \\%.*s in a JSON string", (int)n, jp->p + 1);
            }
            jp->p += 2;
            continue;
        }
        jp->p++;
    }
    // It can also stop at a backslash that is the last character.
    if (jp->p >= jp->end || *jp->p != '"') return xp3_json_fail(jp, XP3_JSON_SYNTAX, "a JSON string is not terminated");
    *text = s;
    *len = (size_t)(jp->p - s);
    jp->p++;
    return true;
}

static bool xp3_json_digits(Xp3JsonParser *jp)
{
    const char *s = jp->p;
    while (jp->p < jp->end && *jp->p >= '0' && *jp->p <= '9') jp->p++;
    return jp->p > s;
}

static bool xp3_json_number(Xp3JsonParser *jp, Xp3JsonValue *v)
{
    const char *s = jp->p;
    if (*jp->p == '-') jp->p++;
    if (jp->p < jp->end && *jp->p == '0') jp->p++;
    else if (!(jp->p < jp->end && *jp->p >= '1' && *jp->p <= '9') || !xp3_json_digits(jp))
    {
        return xp3_json_fail(jp, XP3_JSON_SYNTAX, "invalid JSON number");
    }
    if (jp->p < jp->end && *jp->p == '.')
    {
        jp->p++;
        if (!xp3_json_digits(jp)) return xp3_json_fail(jp, XP3_JSON_SYNTAX, "a JSON number needs digits after the decimal point");
    }
    if (jp->p < jp->end && (*jp->p == 'e' || *jp->p == 'E'))
    {
        jp->p++;
        if (jp->p < jp->end && (*jp->p == '+' || *jp->p == '-')) jp->p++;
        if (!xp3_json_digits(jp)) return xp3_json_fail(jp, XP3_JSON_SYNTAX, "a JSON number needs digits in the exponent");
    }
    v->kind = XP3_JSON_NUMBER;
    v->text = s;
    v->len = (size_t)(jp->p - s);
    return true;
}

static bool xp3_json_literal(Xp3JsonParser *jp, const char *word)
{
    size_t n = strlen(word);
    if ((size_t)(jp->end - jp->p) < n || memcmp(jp->p, word, n)) return false;
    jp->p += n;
    return true;
}

// A growing list of values (and keys) while an array or object is read, kept in the
// blocks of the document.
typedef struct
{
    Xp3JsonValue **v;
    const char **k;
    size_t *kl;
    size_t n, cap;
} Xp3JsonList;

static bool xp3_json_list_add(Xp3JsonParser *jp, Xp3JsonList *l, Xp3JsonValue *v, const char *key, size_t key_len, bool keyed)
{
    if (l->n == l->cap)
    {
        size_t cap = l->cap ? l->cap * 2 : 8;
        Xp3JsonValue **nv = (Xp3JsonValue**)xp3_json_alloc(jp, cap * sizeof(Xp3JsonValue*));
        const char **nk = keyed ? (const char**)xp3_json_alloc(jp, cap * sizeof(const char*)) : NULL;
        size_t *nkl = keyed ? (size_t*)xp3_json_alloc(jp, cap * sizeof(size_t)) : NULL;
        if (!nv || (keyed && (!nk || !nkl))) return xp3_json_fail(jp, XP3_JSON_MEMORY, "out of memory");
        if (l->n) memcpy(nv, l->v, l->n * sizeof(Xp3JsonValue*));
        if (keyed && l->n)
        {
            memcpy(nk, l->k, l->n * sizeof(const char*));
            memcpy(nkl, l->kl, l->n * sizeof(size_t));
        }
        l->v = nv;
        l->k = nk;
        l->kl = nkl;
        l->cap = cap;
    }
    l->v[l->n] = v;
    if (keyed)
    {
        l->k[l->n] = key;
        l->kl[l->n] = key_len;
    }
    l->n++;
    return true;
}

static Xp3JsonValue *xp3_json_value(Xp3JsonParser *jp, size_t depth);

static bool xp3_json_container(Xp3JsonParser *jp, Xp3JsonValue *v, size_t depth)
{
    bool object = *jp->p == '{';
    char close = object ? '}' : ']';
    if (depth >= XP3_JSON_MAX_DEPTH) return xp3_json_fail(jp, XP3_JSON_DEPTH, "JSON nested deeper than %d levels", XP3_JSON_MAX_DEPTH);
    jp->p++;
    v->kind = object ? XP3_JSON_OBJECT : XP3_JSON_ARRAY;
    Xp3JsonList l;
    memset(&l, 0, sizeof(l));
    xp3_json_ws(jp);
    if (jp->p < jp->end && *jp->p == close) jp->p++;
    else
    {
        for (;;)
        {
            const char *key = NULL;
            size_t key_len = 0;
            xp3_json_ws(jp);
            if (jp->liberal && l.n && jp->p < jp->end && *jp->p == close)
            {
                // The comma was after the last member.
                jp->p++;
                break;
            }
            if (object)
            {
                if (jp->p >= jp->end || *jp->p != '"') return xp3_json_fail(jp, XP3_JSON_SYNTAX, "expected a string key in a JSON object");
                if (!xp3_json_string(jp, &key, &key_len)) return false;
                xp3_json_ws(jp);
                if (jp->p >= jp->end || *jp->p != ':') return xp3_json_fail(jp, XP3_JSON_SYNTAX, "expected : after a key in a JSON object");
                jp->p++;
            }
            Xp3JsonValue *kid = xp3_json_value(jp, depth + 1);
            if (!kid) return false;
            if (!xp3_json_list_add(jp, &l, kid, key, key_len, object)) return false;
            xp3_json_ws(jp);
            if (jp->p < jp->end && *jp->p == ',')
            {
                jp->p++;
                continue;
            }
            if (jp->p < jp->end && *jp->p == close)
            {
                jp->p++;
                break;
            }
            return xp3_json_fail(jp, XP3_JSON_SYNTAX, "expected , or %c in a JSON %s", close, object ? "object" : "array");
        }
    }
    v->kids = l.v;
    v->num_kids = l.n;
    v->keys = l.k;
    v->key_lens = l.kl;
    return true;
}

static Xp3JsonValue *xp3_json_value(Xp3JsonParser *jp, size_t depth)
{
    xp3_json_ws(jp);
    Xp3JsonValue *v = (Xp3JsonValue*)xp3_json_alloc(jp, sizeof(Xp3JsonValue));
    if (!v)
    {
        xp3_json_fail(jp, XP3_JSON_MEMORY, "out of memory");
        return NULL;
    }
    if (jp->p >= jp->end)
    {
        xp3_json_fail(jp, XP3_JSON_SYNTAX, "expected a JSON value");
        return NULL;
    }
    bool ok;
    char ch = *jp->p;
    if (ch == '{' || ch == '[') ok = xp3_json_container(jp, v, depth);
    else if (ch == '"')
    {
        v->kind = XP3_JSON_STRING;
        ok = xp3_json_string(jp, &v->text, &v->len);
    }
    else if (ch == '-' || (ch >= '0' && ch <= '9')) ok = xp3_json_number(jp, v);
    else if (xp3_json_literal(jp, "true")) { v->kind = XP3_JSON_TRUE; ok = true; }
    else if (xp3_json_literal(jp, "false")) { v->kind = XP3_JSON_FALSE; ok = true; }
    else if (xp3_json_literal(jp, "null")) { v->kind = XP3_JSON_NULL; ok = true; }
    else ok = xp3_json_fail(jp, XP3_JSON_SYNTAX, "expected a JSON value");
    return ok ? v : NULL;
}

Xp3JsonDoc *xp3_json_parse(const char *text, size_t len, bool liberal, Xp3JsonStatus *status, char *error, size_t error_size)
{
    if (error_size) error[0] = 0;
    Xp3JsonDoc *doc = (Xp3JsonDoc*)calloc(1, sizeof(Xp3JsonDoc));
    if (!doc)
    {
        *status = XP3_JSON_MEMORY;
        if (error_size) snprintf(error, error_size, "out of memory");
        return NULL;
    }
    Xp3JsonParser jp;
    jp.doc = doc;
    jp.start = jp.p = text;
    jp.end = text + len;
    jp.liberal = liberal;
    jp.status = XP3_JSON_OK;
    jp.error = error;
    jp.error_size = error_size;
    // The byte order mark U+FEFF.
    if (len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) jp.p += 3;
    doc->root = xp3_json_value(&jp, 0);
    if (doc->root)
    {
        xp3_json_ws(&jp);
        if (jp.p < jp.end) xp3_json_fail(&jp, XP3_JSON_SYNTAX, "unexpected text after the JSON value");
    }
    if (jp.status != XP3_JSON_OK)
    {
        *status = jp.status;
        xp3_json_free(doc);
        return NULL;
    }
    *status = XP3_JSON_OK;
    return doc;
}

Xp3JsonValue *xp3_json_root(Xp3JsonDoc *doc)
{
    return doc->root;
}

void xp3_json_free(Xp3JsonDoc *doc)
{
    if (!doc) return;
    Xp3JsonBlock *b = doc->blocks;
    while (b)
    {
        Xp3JsonBlock *next = b->next;
        free(b);
        b = next;
    }
    free(doc);
}

size_t xp3_json_string_char(const char *p, const char *end, uint32_t *cp, bool *escaped)
{
    unsigned char c = (unsigned char)*p;
    if (c != '\\')
    {
        *escaped = false;
        size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if ((size_t)(end - p) < n) n = (size_t)(end - p);
        uint32_t v = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
        for (size_t i = 1; i < n; i++) v = (v << 6) | ((unsigned char)p[i] & 0x3F);
        *cp = v;
        return n;
    }
    *escaped = true;
    char e = p[1];
    switch (e)
    {
    case 'b': *cp = 8; return 2;
    case 'f': *cp = 12; return 2;
    case 'n': *cp = 10; return 2;
    case 'r': *cp = 13; return 2;
    case 't': *cp = 9; return 2;
    case 'u':
    {
        uint32_t v = 0;
        xp3_json_hex4(p + 2, end, &v);
        uint32_t lo;
        if (v >= 0xD800 && v <= 0xDBFF && end - p >= 12 && p[6] == '\\' && p[7] == 'u' &&
            xp3_json_hex4(p + 8, end, &lo) && lo >= 0xDC00 && lo <= 0xDFFF)
        {
            *cp = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
            return 12;
        }
        *cp = v;
        return 6;
    }
    default: *cp = (unsigned char)e; return 2;
    }
}

#endif // XML_XPATH31_JSON_MODULE
