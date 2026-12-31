/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef SELECT3_H
#define SELECT3_H

/* The public api for XPath 3.1 (XMQXPath3 and XMQSequence in xmq.h, D167) on top of the evaluator in
   xml_xpath31.h. With XMQ_NO_XPATH31 the functions return XMQ_ERROR_EXCLUDED_FROM_BUILD. */

#ifndef BUILDING_DIST_XMQ
#include"xmq.h"
#endif

#include<stddef.h>

/** Add the path to the uri in out, a buffer of size bytes, with % escapes. */
void xmq_add_uri_path(char *out, size_t size, const char *path);

/** A map or an array of the sequences selected with xp has a string that shows it, for the message of a
    command that needs nodes, and no element. */
void xmq_show_xpath3_maps(XMQXPath3 *xp);

#define SELECT3_MODULE

#endif // SELECT3_H
