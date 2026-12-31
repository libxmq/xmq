/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef PERMISSIONS_H
#define PERMISSIONS_H

/* The files and environment variables that stylesheets, XPath 3.1 expressions and schemas may use
   (D166). The engines take NULL as everything is permitted, for the tests that run them directly. The
   public api gives them a copy of the XMQPermissions of the program, or an empty one, never NULL. */

#ifndef BUILDING_DIST_XMQ
#include"xmq.h"
#endif

#include<stdbool.h>
#include<stddef.h>

/** What a file is read for. */
typedef enum
{
    XMQ_READ_INCLUDE,  // xsl:include, xsl:import, xs:include...: permitted beside a named file.
    XMQ_READ_DOCUMENT  // Everything else.
} XmqReadKind;

/** A copy, an empty one for NULL. */
XMQPermissions *xmq_permissions_copy(const XMQPermissions *p);

/** The url (a path or a file: uri, may be NULL) is a stylesheet, package or schema named by the user: the
    file can be read, and the files in the same directory can be included. */
void xmq_permissions_add_named(XMQPermissions *p, const char *url);

/** The url of the source document, which can be read. It replaces the source before it. */
void xmq_permissions_set_source(XMQPermissions *p, const char *url);

/** Only ask the loader of the program for the uris with this prefix, the others are read as files. */
void xmq_permissions_set_loader_prefix(XMQPermissions *p, const char *prefix);

/** Whether the loader of the program reads the uri. */
bool xmq_permissions_uses_loader(const XMQPermissions *p, const char *uri);

/** Whether the file, a path as it is given to fopen, can be read. */
bool xmq_permits_reading(XMQPermissions *p, XmqReadKind kind, const char *file);

/** Whether the file can be written, output_dir (may be NULL) is permitted too. */
bool xmq_permits_writing(XMQPermissions *p, const char *file, const char *output_dir);

/** Whether the environment variable can be read. */
bool xmq_permits_env_var(const XMQPermissions *p, const char *name);

/** Whether something was refused since the last call. */
bool xmq_permissions_take_refused(XMQPermissions *p);

#define PERMISSIONS_MODULE

#endif // PERMISSIONS_H
