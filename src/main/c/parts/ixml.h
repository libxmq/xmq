/* libxmq - Copyright (C) 2024 Fredrik Öhrström (spdx: MIT)

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

#ifndef IXML_H
#define IXML_H

#ifndef BUILDING_DIST_XMQ

#include"xmq.h"

#endif

struct YaepGrammar;
typedef struct YaepGrammar YaepGrammar;
struct YaepParseRun;
typedef struct YaepParseRun YaepParseRun;
struct yaep_tree_node;

struct IXMLRule;
typedef struct IXMLRule IXMLRule;
struct IXMLTerminal;
typedef struct IXMLTerminal IXMLTerminal;
struct IXMLNonTerminal;
typedef struct IXMLNonTerminal IXMLNonTerminal;

/* The extension %error, error recovery, is the nonterminal IXML_ERROR_RULE_NAME.
   Its rules, one or more of any character where each character costs 1, are given to yaep
   only in the recovery pass, a second parse after a failed one. In the normal parse it has
   no rules and matches nothing. Its default output is the element error in the namespace
   IXML_ERROR_NS (prefix xmq), a reference can rename it: %error>bad. The alternatives
   of an ambiguous parse are put in an element xmq:ambiguous in the same namespace. */
#define IXML_ERROR_RULE_NAME "|%error"
#define IXML_ERROR_NS "https://libxmq.org/ns"

bool ixml_build_yaep_grammar(YaepParseRun *pr,
                             YaepGrammar *g,
                             XMQParseState *state,
                             const char *grammar_start,
                             const char *grammar_stop,
                             const char *content_start, // Needed to minimize charset rule sizes.
                             const char *content_stop);

/** The ixml text of a grammar in xml form, the parse tree of the grammar with the ixml grammar,
    eg <ixml><rule name="S"><alt><literal string="a"/></alt></rule></ixml>. The text is read with
    the ixml grammar reader, so the yaep grammar is the same as for the original ixml text.
    Returns the malloced text, or NULL and *error a malloced message. */
struct XmlDom;
char *ixml_text_from_xml_grammar(struct XmlDom *dom, char **error);

IXMLTerminal *new_ixml_terminal();
IXMLNonTerminal *new_ixml_nonterminal();
void free_ixml_rule(IXMLRule *r);
void free_ixml_terminal(IXMLTerminal *t);
void free_ixml_nonterminal(IXMLNonTerminal *nt);
// The free functions above for vector_free_and_values and hashmap_free_and_values, that
// call a FreeFuncPtr, a function called through a pointer must have the pointer's type.
void free_ixml_rule_ptr(void *r);
void free_ixml_terminal_ptr(void *t);
void free_ixml_nonterminal_ptr(void *nt);
const char *ixml_to_yaep_read_terminal(YaepParseRun *pr,
                                       YaepGrammar *g,
                                       int *code,
                                       bool *is_class);
bool ixml_class_has_code(YaepParseRun *pr, YaepGrammar *g, const char *class_name, int code);
const char *ixml_to_yaep_read_rule(YaepParseRun *pr,
                                   YaepGrammar *g,
                                   const char ***rhs,
                                   const char **abs_node,
                                   int *cost,
                                   bool *packed,
                                   int **transl,
                                   char *mark,
                                   char **marks,
                                   const char ***aliases);

void scan_content_add_terminals(XMQParseState *state, const char *start, const char *stop);

void ixml_print_grammar(XMQParseState *state);

#ifndef XMQ_NO_IXML
#define IXML_MODULE
#endif

#endif // IXML_H
