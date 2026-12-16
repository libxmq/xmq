/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The elements and attributes of XSLT 3.0, see XSLT30_ELEMENTS in xml_xslt30.h. */

#ifndef BUILDING_DIST_XMQ
#include"xml_xslt30.h"
#endif

#ifdef XML_XSLT30_ELEMENTS_MODULE

#include<stdio.h>
#include<string.h>

static const Xslt30Element x30_elements[] =
{
#define X(op, name, kind, attrs, content) { name, kind, attrs, content },
    XSLT30_ELEMENTS
#undef X
};

/** The names of the types in the table, every other type is a list of words. */
static const struct { const char *name; Xslt30ValueKind kind; } x30_types[] =
{
    { "string", XSLT30_V_STRING },
    { "bool", XSLT30_V_BOOL },
    { "maybe", XSLT30_V_MAYBE },
    { "boolomit", XSLT30_V_BOOLOMIT },
    { "typed", XSLT30_V_TYPED },
    { "expr", XSLT30_V_EXPR },
    { "pattern", XSLT30_V_PATTERN },
    { "type", XSLT30_V_TYPE },
    { "itemtype", XSLT30_V_ITEMTYPE },
    { "qname", XSLT30_V_QNAME },
    { "qnames", XSLT30_V_QNAMES },
    { "ncname", XSLT30_V_NCNAME },
    { "mode", XSLT30_V_MODE },
    { "modes", XSLT30_V_MODES },
    { "method", XSLT30_V_METHOD },
    { "prefix", XSLT30_V_PREFIX },
    { "token", XSLT30_V_TOKEN },
    { "tokens", XSLT30_V_TOKENS },
    { "nametests", XSLT30_V_NAMETESTS },
    { "accumulators", XSLT30_V_ACCUMULATORS },
    { "version", XSLT30_V_VERSION },
    { "integers", XSLT30_V_INTEGERS },
    { "language", XSLT30_V_LANGUAGE },
    { "char", XSLT30_V_CHAR },
    { "decimal", XSLT30_V_DECIMAL },
    { "uri", XSLT30_V_URI },
    { "schematype", XSLT30_V_SCHEMATYPE },
    { "validation", XSLT30_V_VALIDATION },
};

static const char *const x30_standard_attrs[] =
{
    "default-collation", "default-mode", "default-validation", "exclude-result-prefixes", "expand-text",
    "extension-element-prefixes", "use-when", "version", "xpath-default-namespace",
};

int xml_xslt30_find_element(const char *local)
{
    for (int i = 0; i < XSLT30_NUM_ELEMENTS; i++) if (!strcmp(x30_elements[i].name, local)) return i;
    return -1;
}

const Xslt30Element *xml_xslt30_element(int op)
{
    return op >= 0 && op < XSLT30_NUM_ELEMENTS ? &x30_elements[op] : NULL;
}

/** Read "type" "type!" or "{type}" up to the next space. */
static void x30_attr_type(const char *t, Xslt30AttrType *type)
{
    size_t n = strcspn(t, " ");
    memset(type, 0, sizeof(*type));
    if (n && t[n-1] == '!')
    {
        type->required = true;
        n--;
    }
    if (n > 1 && t[0] == '{')
    {
        type->is_template = true;
        t++;
        n -= 2;
    }
    type->kind = XSLT30_V_WORD;
    type->words = t;
    type->words_len = n;
    for (size_t i = 0; i < sizeof(x30_types) / sizeof(x30_types[0]); i++)
    {
        if (strlen(x30_types[i].name) == n && !strncmp(x30_types[i].name, t, n)) type->kind = x30_types[i].kind;
    }
}

bool xml_xslt30_find_attr(const Xslt30Element *e, const char *name, Xslt30AttrType *type)
{
    size_t n = strlen(name);
    const char *p = e->attrs;
    while (*p)
    {
        size_t len = strcspn(p, ":");
        if (len == n && !strncmp(p, name, n))
        {
            x30_attr_type(p + len + 1, type);
            return true;
        }
        p += strcspn(p, " ");
        while (*p == ' ') p++;
    }
    return false;
}

bool xml_xslt30_next_required(const char **p, char *name, size_t size)
{
    while (**p)
    {
        const char *start = *p;
        size_t len = strcspn(start, " ");
        *p += len;
        while (**p == ' ') (*p)++;
        if (start[len-1] != '!') continue;
        snprintf(name, size, "%.*s", (int)strcspn(start, ":"), start);
        return true;
    }
    return false;
}

bool xml_xslt30_is_standard_attr(const char *name)
{
    for (size_t i = 0; i < sizeof(x30_standard_attrs) / sizeof(x30_standard_attrs[0]); i++)
    {
        if (!strcmp(x30_standard_attrs[i], name)) return true;
    }
    return false;
}

#endif // XML_XSLT30_ELEMENTS_MODULE
