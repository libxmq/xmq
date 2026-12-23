/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_PARSER_H
#define XML_XPATH31_PARSER_H

/* The parser of XPath 3.1 expressions. xml_xpath31_parser.c is generated from the grammar
   library/lang/xpath31.ixml by scripts/generate_xpath31_parser.sh (make generate_parsers),
   it is the parser of xmqj :generate-parser --c with the prefix xp3. The parse tree is the
   tree of the grammar, without its cleanup xpath31.xslq, so every precedence level has an
   element, eg 1 is XPath { Expr { OrExpr { ... PostfixExpr { IntegerLiteral = 1 } } } }.
   The parts are left out with XMQ_NO_XPATH31. */

#include"xmq.h"

#include<stdbool.h>
#include<stddef.h>

/** The position and the message of a syntax error (XPST0003). */
typedef struct Xp3SyntaxError
{
    size_t line, col, offset; // Line and col start at 1, offset is in code points from 0.
    char message[256];
} Xp3SyntaxError;

/**
   Parse the XPath 3.1 expression from start to stop (stop NULL means NUL terminated) into
   the empty document doc, whose root element is XPath. Returns false on a syntax error, then
   error (if not NULL) tells where and doc has a partial tree.
*/
bool xp3_parse_expression(XMQDoc *doc, const char *start, const char *stop, Xp3SyntaxError *error);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_PARSER_MODULE
#endif

#endif // XML_XPATH31_PARSER_H
