/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef XML_XPATH31_SIGNATURES_H
#define XML_XPATH31_SIGNATURES_H

/* The signatures of the functions of F&O 3.1 (fn, math, map and array), that select3
   compares with a typed function test. The table is generated into
   xml_xpath31_signatures.c by scripts/generate_xml_xpath31_signatures.py from the function
   catalog of the specification (3rdparty/fetch_and_build.sh qtspecs). */

#include<stdbool.h>
#include<stddef.h>

typedef struct Xp3Signature
{
    const char *prefix;       // fn, math, map or array.
    const char *local;
    size_t arity;
    bool variadic;            // The last parameter repeats, any arity from arity up (fn:concat).
    const char *ret;          // A sequence type, or none (fn:error, item()* in select3).
    const char *params[5];    // Sequence types.
} Xp3Signature;

/** The signature of prefix:local#arity, or NULL. */
const Xp3Signature *xp3_signature_lookup(const char *prefix, const char *local, size_t arity);

#ifndef XMQ_NO_XPATH31
#define XML_XPATH31_SIGNATURES_MODULE
#endif

#endif // XML_XPATH31_SIGNATURES_H
