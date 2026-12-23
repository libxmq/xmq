#!/bin/sh
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Generate the part src/main/c/parts/xml_xpath31_parser.c, the parser of XPath 3.1
# expressions, from library/lang/xpath31.ixml with xmqj :generate-parser --c --prefix=xp3.
# The generated parser is wrapped like the other parts: the includes for a separate
# compile, the module guard XML_XPATH31_PARSER_MODULE (see xml_xpath31_parser.h), no main
# function, the function xp3_parse_expression of the header, and an #undef of every macro
# that the generated code defines, since dist/xmq.c is one file.
#
# Usage: scripts/generate_xpath31_parser.sh XMQJ OUTPUT
#   eg   scripts/generate_xpath31_parser.sh build/xmqj src/main/c/parts/xml_xpath31_parser.c

XMQJ="$1"
OUT="$2"

if [ -z "$XMQJ" ] || [ -z "$OUT" ]
then
    echo "Usage: scripts/generate_xpath31_parser.sh XMQJ OUTPUT"
    exit 1
fi

GEN="$OUT.gen"
TMP="$OUT.tmp"

if ! "$XMQJ" :generate-parser --c library/lang/xpath31.ixml --prefix=xp3 > "$GEN"
then
    rm -f "$GEN"
    exit 1
fi

{
    cat <<'EOF'
/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The parser of XPath 3.1 expressions, generated from library/lang/xpath31.ixml by
   scripts/generate_xpath31_parser.sh (make generate_parsers), do not edit. */

#ifndef BUILDING_DIST_XMQ

#include"xml_xpath31_parser.h"

#include<string.h>

#endif

#ifdef XML_XPATH31_PARSER_MODULE

#define XMQ_PARSER_NO_MAIN

EOF
    cat "$GEN"
    cat <<'EOF'

bool xp3_parse_expression(XMQDoc *doc, const char *start, const char *stop, Xp3SyntaxError *error)
{
    if (!stop) stop = start + strlen(start);
    xp3_Error e;
    bool ok = xp3_parse(doc, start, stop, &e);
    if (!ok && error)
    {
        error->line = e.line;
        error->col = e.col;
        error->offset = e.offset;
        memcpy(error->message, e.message, sizeof(error->message));
    }
    return ok;
}

// The macros of the generated parser, not shared with the other parts.
EOF
    grep -oE '^#define [A-Za-z_][A-Za-z0-9_]*' "$GEN" | awk '{ print "#undef " $2 }' | sort -u
    cat <<'EOF'
#undef XMQ_PARSER_NO_MAIN

#endif // XML_XPATH31_PARSER_MODULE
EOF
} > "$TMP"

rm -f "$GEN"
mv "$TMP" "$OUT"
