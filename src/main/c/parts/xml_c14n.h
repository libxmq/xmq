/* This file is ported from libxml2 (c14n.c, version 2.16.0 as found
   in the libxmq fork in 3rdparty/libxml2).
   libxml2 is covered by the following notice (from libxml2/Copyright):

 Copyright (C) 1998-2012 Daniel Veillard.  All Rights Reserved.
 Copyright (C) The Libxml2 Contributors.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is fur-
nished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FIT-
NESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
*/

#ifndef XML_C14N_H
#define XML_C14N_H

/* Canonical XML, a port of libxml2 c14n.c on the native dom: Canonical XML 1.0
   (http://www.w3.org/TR/xml-c14n), Exclusive XML Canonicalization 1.0
   (http://www.w3.org/TR/xml-exc-c14n) and Canonical XML 1.1, with or without
   comments, of a whole document or of an XPath node set.

   Like libxml2 the document should have its entities expanded and the attributes
   defaulted by the dtd added (libxml2 XML_PARSE_NOENT | XML_PARSE_DTDATTR); a
   remaining reference to a general entity is an error. A character reference that
   the dom keeps as a node (xmq does, libxml2 never) is canonicalized as its character. */

#ifndef BUILDING_DIST_XMQ
#include"xml_dom.h"
#include"xml_xpath.h"
#include"membuffer.h"
#endif

/** The c14n mode (libxml2 xmlC14NMode). */
typedef enum
{
    XML_C14N_MODE_1_0 = 0,
    XML_C14N_MODE_EXCLUSIVE_1_0 = 1,
    XML_C14N_MODE_1_1 = 2
} XmlC14NMode;

/** Decides if a node is in the canonicalized subset (libxml2 xmlC14NIsVisibleCallback). node is an
    element, text, attribute node... with its parent; for a namespace node node is NULL, ns is the
    declaration and parent the element whose namespace axis is processed. Returns non zero if visible. */
typedef int (*XmlC14NIsVisibleCallback)(void *user_data, const XMQNode *node, const XmlNs *ns, const XMQNode *parent);

/** Write the canonical form of the document to buf (libxml2 xmlC14NExecute). inclusive_ns_prefixes is a
    NULL terminated list (or NULL), used only by the exclusive mode. Returns the number of bytes written,
    or -1 on an error; then the messages (each ending with a newline) are in *error (malloced) if error is
    not NULL. */
int xml_c14n_execute(XmlDom *doc, XmlC14NIsVisibleCallback is_visible_callback, void *user_data,
                     int mode, const char **inclusive_ns_prefixes, int with_comments, MemBuffer *buf,
                     char **error);

/** The canonical form of the nodes of an XPath node set, or of the whole document if nodes is NULL
    (libxml2 xmlC14NDocSaveTo). */
int xml_c14n_doc_save_to(XmlDom *doc, const XmlXPathResult *nodes, int mode,
                         const char **inclusive_ns_prefixes, int with_comments, MemBuffer *buf, char **error);

/** As xml_c14n_doc_save_to but returns the canonical form as a malloced string in *doc_txt_ptr
    (libxml2 xmlC14NDocDumpMemory). Returns its length or -1. */
int xml_c14n_doc_dump_memory(XmlDom *doc, const XmlXPathResult *nodes, int mode,
                             const char **inclusive_ns_prefixes, int with_comments, char **doc_txt_ptr,
                             char **error);

#define XML_C14N_MODULE

#endif // XML_C14N_H
