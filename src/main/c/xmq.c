/* libxmq - Copyright (C) 2023-2026 Fredrik Öhrström (spdx: MIT)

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

/* Compile with -fvisibility=hidden (gcc and clang) when xmq.c is built into a shared library.
   xmq.h declares the public api with default visibility, so only the xmq* functions of
   xmq.h are exported and the internal functions of the parts stay hidden (D77). Without
   the flag every non-static internal function is exported too. This does not apply to
   Windows dlls. */

#include"xmq.h"

#include<assert.h>
#include<ctype.h>
#include<errno.h>
#include<float.h>
#include<limits.h>
#include<math.h>
#include<setjmp.h>
#include<stddef.h>
#include<stdint.h>
#include<stdio.h>
#include<string.h>
#include<sys/stat.h>
#include<time.h>
#include<unistd.h>
#if (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
#include<sys/resource.h>
#endif

// If we are concatening a single source file dist/xmq.dc then add the define BUILDING_DIST_XMQ
//#define BUILDING_DIST_XMQ

// PART HEADERS //////////////////////////////////////////////////

#include"parts/always.h"
#include"parts/colors.h"
#include"parts/core.h"
#include"parts/default_themes.h"
#include"parts/entities.h"
#include"parts/utf8.h"
#include"parts/hashmap.h"
#include"parts/lang.h"
#include"parts/ixml.h"
#include"parts/membuffer.h"
#include"parts/permissions.h"
#include"parts/stack.h"
#include"parts/text.h"
#include"parts/vector.h"
#include"parts/xml_chars.h"
#include"parts/xml_dom.h"
#include"parts/xml_parser.h"
#include"parts/xml_save.h"
#include"parts/xml_html.h"
#include"parts/xml_html_parser.h"
#include"parts/xml_html_save.h"
#include"parts/xml_xpath.h"
#include"parts/xml_xpath31_parser.h"
#include"parts/xml_xpath31_decimal.h"
#include"parts/xml_xpath31_case.h"
#include"parts/xml_xpath31_normalize.h"
#include"parts/xml_xpath31_collation_tables.h"
#include"parts/xml_xpath31_collation.h"
#include"parts/xml_xpath31_signatures.h"
#include"parts/xml_xpath31_datetime.h"
#include"parts/xml_xpath31_regex.h"
#include"parts/xml_xpath31_format.h"
#include"parts/xml_xpath31_json.h"
#include"parts/xml_xpath31_serialize.h"
#include"parts/xml_xpath31.h"
#include"parts/xml_xslt30.h"
#include"parts/select3.h"
#include"parts/xml_uri.h"
#include"parts/xml_unicode.h"
#include"parts/xml_xsd10_regexp.h"
#include"parts/xml_pattern.h"
#include"parts/xml_c14n.h"
#include"parts/xml_xsd10_types.h"
#include"parts/xml_xsd10_schemas.h"
#include"parts/xml_xsd10_parse.h"
#include"parts/xml_xsd10_build.h"
#include"parts/xml_xsd10_valid.h"
#include"parts/xml_libxslt1_xslt.h"
#include"parts/xml_libxslt1_transform.h"
#include"parts/xml.h"
#include"parts/xmq_parser.h"
#include"parts/xmq_printer.h"
#include"parts/yaep_allocate.h"
#include"parts/yaep_hashtab.h"
#include"parts/yaep_objstack.h"
#include"parts/yaep_vlobject.h"
#include"parts/yaep.h"
#include"parts/yaep_structs.h"
#include"parts/yaep_cspc.h"
#include"parts/yaep_util.h"
#include"parts/yaep_symbols.h"
#include"parts/yaep_terminal_bitset.h"
#include"parts/yaep_tree.h"
#include"parts/yaep_print.h"

// XMQ STRUCTURES ////////////////////////////////////////////////

#include"parts/xmq_internals.h"

// FUNCTIONALITY /////////////////////////////////////////////////

#include"parts/json.h"
#include"parts/yaml.h"
#include"parts/ixml.h"

//////////////////////////////////////////////////////////////////////////////////

void add_key_number(XmlDom *doc, XMQNode *root, const char *key, int number);
void add_key_string(XmlDom *doc, XMQNode *root, const char *key, const char *value);
void add_nl(XMQParseState *state);
size_t calculate_buffer_size(const char *start, const char *stop, int indent, const char *pre_line, const char *post_line);
bool check_leading_space_nl(const char *start, const char *stop);
void copy_and_insert(MemBuffer *mb, const char *start, const char *stop, int num_prefix_spaces, const char *implicit_indentation, const char *explicit_space, const char *newline, const char *prefix_line, const char *postfix_line);
char *copy_lines(int num_prefix_spaces, const char *start, const char *stop, int num_quotes, bool use_dqs, bool add_nls, bool add_compound, const char *implicit_indentation, const char *explicit_space, const char *newline, const char *prefix_line, const char *postfix_line);
void copy_quote_settings_from_output_settings(XMQQuoteSettings *qs, XMQOutputSettings *os);
XMQNode* create_entity(XMQParseState *state, size_t l, size_t c, const char *cstart, const char *cstop, const char*stop, XMQNode* parent);
XMQStatus create_node(XMQParseState *state, size_t line, const char *start, const char *stop);
XMQNode *parent_node(XMQParseState *state);
XmlNs* find_ns(XMQNode* node, const char *prefix);
void update_namespace_href(XMQParseState *state, XmlNs* ns, const char *start, const char *stop);
XMQReturnXMLNode create_quote(XMQParseState *state, size_t l, size_t col, const char *start, const char *stop, const char *suffix,  XMQNode* parent);
XMQStatus debug_content_comment(XMQParseState *state, size_t line, size_t start_col, const char *start, const char *stop, const char *suffix);
XMQStatus debug_content_comment_continuation(XMQParseState *state, size_t line, size_t start_col, const char *start, const char *stop, const char *suffix);
XMQStatus debug_content_value(XMQParseState *state, size_t line, size_t start_col, const char *start, const char *stop, const char *suffix);
XMQStatus debug_content_quote(XMQParseState *state, size_t line, size_t start_col, const char *start, const char *stop, const char *suffix);
XMQStatus do_attr_key(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_attr_ns(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_ns_declaration(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_attr_value_compound_entity(XMQParseState *state, size_t l, size_t c, const char *cstart, const char *cstop, const char*stop);
XMQStatus do_attr_value_compound_quote(XMQParseState *state, size_t l, size_t c, const char *cstart, const char *cstop, const char*stop);
XMQStatus do_attr_value_entity(XMQParseState *state, size_t l, size_t c, const char *cstart, const char *cstop, const char*stop);
XMQStatus do_attr_value_text(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_attr_value_quote(XMQParseState*state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_comment(XMQParseState*state, size_t l, size_t c, const char *start, const char *stop, const char *suffix);
XMQStatus do_comment_continuation(XMQParseState*state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_apar_left(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_apar_right(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_brace_left(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_brace_right(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_cpar_left(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_cpar_right(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_equals(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_key(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_name(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_ns(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_value_compound_entity(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_value_compound_quote(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_value_entity(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_value_text(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_element_value_quote(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_entity(XMQParseState *state, size_t l, size_t c, const char *cstart, const char *cstop, const char*stop);
XMQStatus do_ns_colon(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_embedded_xml(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_quote(XMQParseState *state, size_t l, size_t col, const char *start, const char *stop, const char *suffix);
XMQStatus do_whitespace(XMQParseState *state, size_t line, size_t col, const char *start, const char *stop, const char *suffix);
bool find_line(const char *start, const char *stop, size_t *indent, const char **after_last_non_space, const char **eol);
void fixup_html(XMQDoc *doq, XMQNode *node, bool inside_cdata_declared);
void fixup_comments(XMQDoc *doq, XMQNode *node, int depth);
void fixup_ns(XMQNode* new_node, XmlNs* pns, XMQNS ns);
XmlNs *prep_ancestor_namespace(XMQNode *node, const char *uri, const char *prefix);
XmlNs *create_unique_ns(XMQNode *unique_prefix_check_node, XMQNode *declaration_node, const char *uri);
void generate_dom_from_yaep_node(XmlDom* doc, XMQNode* node, YaepTreeNode *n, YaepTreeNode *parent, int depth, int index);
void handle_yaep_syntax_error(YaepParseRun *pr, int err_tok_num);

size_t line_length(const char *start, const char *stop, int *numq, int *lq, int *eq);
const char *node_yaep_type_to_string(YaepTreeNodeType t);
void reset_ansi(XMQParseState *state);
void reset_ansi_nl(XMQParseState *state);
const char *skip_any_potential_bom(const char *start, const char *stop);
void text_print_node(XMQPrintState *ps, XMQNode *node);
void text_print_nodes(XMQPrintState *ps, XMQNode *from);
void cline_print_node(XMQPrintState *ps, XMQNode *node);
void cline_print_nodes(XMQPrintState *ps, XMQNode *from);
void cline_print_xpath(XMQPrintState *ps, XMQNode *node);
void cline_print_attributes(XMQPrintState *ps, XMQNode *node);
void cline_print_attr(XMQPrintState *ps, XMQAttr *a);
bool write_print_stderr(void *writer_state_ignored, const char *start, const char *stop);
bool write_print_stdout(void *writer_state_ignored, const char *start, const char *stop);
bool write_print_memory(void *writer_state, const char *start, const char *stop);
void write_safe_html(XMQWrite write, void *writer_state, const char *start, const char *stop);
void write_safe_tex(XMQWrite write, void *writer_state, const char *start, const char *stop);
bool xmqVerbose();
void xmqSetupParseCallbacksNoop(XMQParseCallbacks *callbacks);
bool xmq_parse_buffer(XMQDoc *doq, const char *start, const char *stop, const char *implicit_root, int flags);
bool xmq_parse_file(XMQDoc *doq, const char *file, const char *implicit_root, int flags);
bool xmq_parse_reader(XMQDoc *doq, XMQReader *reader, const char *implicit_root, int flags);
bool xmq_parse_buffer_with_type(XMQDoc *doq, const char *start, const char *stop, const char *implicit_root, XMQContentType ct, int flags);
bool xmq_parse_file_with_type(XMQDoc *doq, const char *file, const char *implicit_root, XMQContentType ct, int flags);
bool xmq_parse_buffer_with_ixml(XMQDoc *doc, const char *start, const char *stop, XMQDoc *ixml_grammar, int flags);
bool xmq_parse_file_with_ixml(XMQDoc *doc, const char *file_name, XMQDoc *ixml_grammar, int flags);
bool xmq_parse_buffer_html(XMQDoc *doq, const char *start, const char *stop, int flags);
bool xmq_parse_buffer_xml(XMQDoc *doq, const char *start, const char *stop, int flags);
bool xmq_parse_buffer_text(XMQDoc *doq, const char *start, const char *stop, const char *implicit_root);
bool xmq_parse_buffer_clines(XMQDoc *doq, const char *start, const char *stop, const char *implicit_root);
void xmq_print_html(XMQDoc *doq, XMQOutputSettings *output_settings);
void xmq_print_xml(XMQDoc *doq, XMQOutputSettings *output_settings);
void xmq_print_xmq(XMQDoc *doq, XMQOutputSettings *output_settings);
void xmq_print_json(XMQDoc *doq, XMQOutputSettings *output_settings);
bool xmq_set_doc_error_excluded(XMQDoc *doq, const char *what, const char *define);
void xmq_print_text(XMQDoc *doq, XMQOutputSettings *output_settings);
void xmq_print_clines(XMQDoc *doq, XMQOutputSettings *output_settings);
char *xmq_quote_with_entity_newlines(const char *start, const char *stop, XMQQuoteSettings *settings);
char *xmq_quote_default(int indent, const char *start, const char *stop, XMQQuoteSettings *settings);
const char *xml_element_type_to_string(XmlNodeKind type);
const char *indent_depth(int i);
void free_indent_depths();
int move_element(XmlDom* d, XMQNode* e, XMQNode* p, XMQMoveTo position, XMQNode* sibling);

// Declare tokenize_whitespace tokenize_name functions etc...
#define X(TYPE) XMQStatus tokenize_##TYPE(XMQParseState*state, size_t line, size_t col,const char *start, const char *stop, const char *suffix);
LIST_OF_XMQ_TOKENS
#undef X

// Declare debug_whitespace debug_name functions etc...
#define X(TYPE) XMQStatus debug_token_##TYPE(XMQParseState*state,size_t line,size_t col,const char*start,const char*stop,const char*suffix);
LIST_OF_XMQ_TOKENS
#undef X

//////////////////////////////////////////////////////////////////////////////////

char ansi_reset_color[] = "\033[0m";

void xmqSetupDefaultColors(XMQOutputSettings *os)
{
    bool use_color = os->color_mode != XMQ_MONO;
    bool dark_mode = (os->color_mode == XMQ_BG_DARK) || (os->color_mode == XMQ_BG_AUTO);
//    bool truecolor = os->truecolor;
    XMQTheme *theme = os->theme;
    if (os->render_theme_spec == NULL)
    {
        if (os->render_to == XMQ_RENDER_TEX) dark_mode = false;
        os->render_theme_spec = dark_mode?"dark":"light";
    }
    else
    {
        if (ends_with(os->render_theme_spec, NULL, "-dark"))
        {
            dark_mode = true;
        }
        if (ends_with(os->render_theme_spec, NULL, "-light"))
        {
            dark_mode = false;
        }
    }

    verbose("xmq=", "use theme %s", os->render_theme_spec);
    installTheme(theme, os->render_theme_spec);

    os->indentation_space = theme->indentation_space; // " ";
    os->explicit_space = theme->explicit_space; // " ";
    os->explicit_nl = theme->explicit_nl; // "\n";
    os->explicit_tab = theme->explicit_tab; // "\t";
    os->explicit_cr = theme->explicit_cr; // "\r";

    if (os->render_to == XMQ_RENDER_PLAIN)
    {
    }
    else
    if (os->render_to == XMQ_RENDER_TERMINAL)
    {
        setup_terminal_coloring(os, theme, dark_mode, use_color, os->truecolor, os->render_raw);
    }
    else if (os->render_to == XMQ_RENDER_HTML)
    {
        setup_html_coloring(os, theme, dark_mode, use_color, os->render_raw);
    }
    else if (os->render_to == XMQ_RENDER_TEX)
    {
        setup_tex_coloring(os, theme, dark_mode, use_color, os->render_raw);
    }

    if (os->only_style)
    {
        printf("%s\n", theme->style.pre);
        exit(0);
    }

}

const char *add_color(XMQColorDef *colors, XMQColorName n, char **pp, bool truecolor);
const char *add_color(XMQColorDef *colors, XMQColorName n, char **pp, bool truecolor)
{
    // Also on windows, the console understands the 256 and true colors of the theme since
    // xmq enables the virtual terminal processing (windows 10 and later).
    XMQColorDef *def = &colors[n];
    char *p = *pp;
    // Remember where the color starts in the buffer.
    char *color = p;
    char tmp[128];
    generate_ansi_color(tmp, 128, def, truecolor);
    // Append the new color to the buffer.
    strcpy(p, tmp);
    p += strlen(tmp);
    *p++ = 0;
    // Export the new position in the buffer
    *pp = p;
    // Return the color position;
    return color;
}
void setup_terminal_coloring(XMQOutputSettings *os, XMQTheme *theme, bool dark_mode, bool use_color, bool truecolor, bool render_raw)
{
    if (!use_color) return;

    XMQColorDef *colors = theme->colors_darkbg;
    if (!dark_mode) colors = theme->colors_lightbg;

    char *commands = (char*)malloc(4096);
    xmq_output_settings_own(os, commands);
    char *p = commands;

    const char *c = add_color(colors, XMQ_COLOR_C, &p, truecolor);
    theme->comment.pre = c;
    theme->comment_continuation.pre = c;

    c = add_color(colors, XMQ_COLOR_Q, &p, truecolor);
    theme->quote.pre = c;

    c = add_color(colors, XMQ_COLOR_E, &p, truecolor);
    theme->entity.pre = c;
    theme->element_value_entity.pre = c;
    theme->element_value_compound_entity.pre = c;
    theme->attr_value_entity.pre = c;
    theme->attr_value_compound_entity.pre = c;

    c = add_color(colors, XMQ_COLOR_NS, &p, truecolor);
    theme->element_ns.pre = c;
    theme->attr_ns.pre = c;

    c = add_color(colors, XMQ_COLOR_EN, &p, truecolor);
    theme->element_name.pre = c;

    c = add_color(colors,XMQ_COLOR_EK, &p, truecolor);
    theme->element_key.pre = c;

    c = add_color(colors, XMQ_COLOR_EKV, &p, truecolor);
    theme->element_value_text.pre = c;
    theme->element_value_quote.pre = c;
    theme->element_value_compound_quote.pre = c;

    c = add_color(colors, XMQ_COLOR_AK, &p, truecolor);
    theme->attr_key.pre = c;

    c = add_color(colors, XMQ_COLOR_AKV, &p, truecolor);
    theme->attr_value_text.pre = c;
    theme->attr_value_quote.pre = c;
    theme->attr_value_compound_quote.pre = c;

    c = add_color(colors, XMQ_COLOR_CP, &p, truecolor);
    theme->cpar_left.pre  = c;
    theme->cpar_right.pre = c;

    c = add_color(colors, XMQ_COLOR_NSD, &p, truecolor);
    theme->ns_declaration.pre = c;

    c = add_color(colors, XMQ_COLOR_UW, &p, truecolor);
    theme->unicode_whitespace.pre = c;

    c = add_color(colors, XMQ_COLOR_XLS, &p, truecolor);
    theme->ns_override_xsl.pre = c;

    c = add_color(colors, XMQ_COLOR_XML, &p, truecolor);
    theme->embedded_xml.pre = c;

    theme->whitespace.pre  = NOCOLOR;
    theme->equals.pre      = NOCOLOR;
    theme->brace_left.pre  = NOCOLOR;
    theme->brace_right.pre = NOCOLOR;
    theme->apar_left.pre    = NOCOLOR;
    theme->apar_right.pre   = NOCOLOR;
    theme->ns_colon.pre = NOCOLOR;

    theme->document.post = NOCOLOR;
}

// Append the pre-element CSS for the color class clazz
// using either the dark or the light background colors.
static void append_pre_html_coloring(MemBuffer *style_pre, XMQTheme *theme, bool dark_mode, const char *clazz)
{
    XMQColorDef *def;

    membuffer_append(style_pre, "pre.");
    membuffer_append(style_pre, clazz);
    membuffer_append(style_pre, "{white-space:pre-wrap;word-break:break-all;border-radius:2px;background-color:#");

    // Lookup the bg color in dark/light.
    def = dark_mode?&theme->colors_darkbg[XMQ_COLOR_BG_INDEX]:&theme->colors_lightbg[XMQ_COLOR_BG_INDEX];
    if (def->r == -1)
    {
        // No override, use default.
        membuffer_append(style_pre, dark_mode?"263338":"fffcf2");
    }
    else
    {
        // Override of the bg color. Use it.
        char buf[7];
        snprintf(buf, 7, "%02x%02x%02x", def->r, def->g, def->b);
        membuffer_append(style_pre, buf);
    }
    membuffer_append(style_pre, ";border:solid 1px ");
    membuffer_append(style_pre, dark_mode?"#555555":"#888888");
    membuffer_append(style_pre, ";display:block;width:fit-content;margin-left:auto;margin-right:auto;padding:1em;color:#");

    // Lookup the fg color in dark/light.
    def = dark_mode?&theme->colors_darkbg[XMQ_COLOR_FG_INDEX]:&theme->colors_lightbg[XMQ_COLOR_FG_INDEX];
    if (def->r == -1)
    {
        // No override, use default.
        membuffer_append(style_pre, dark_mode?"ffffff":"000000");
    }
    else
    {
        // Override of the fg color. Use it.
        char buf[7];
        snprintf(buf, 7, "%02x%02x%02x", def->r, def->g, def->b);
        membuffer_append(style_pre, buf);
    }
    membuffer_append(style_pre, ";}\n");

    for (int i=0; i<NUM_XMQ_COLOR_NAMES; ++i)
    {
        XMQColorDef *cdef = dark_mode?&theme->colors_darkbg[i]:&theme->colors_lightbg[i];
        // A color that the theme does not set (eg FG and BG, used for the pre above) has
        // no rule, its r, g and b are -1.
        if (cdef->r == -1) continue;
        char buf[128];
        generate_html_color(buf, 128, cdef, colorName(i));
        membuffer_append(style_pre, "pre.");
        membuffer_append(style_pre, clazz);
        membuffer_append(style_pre, " ");
        membuffer_append(style_pre, buf);
    }
}

void setup_html_coloring(XMQOutputSettings *os, XMQTheme *theme, bool dark_mode, bool use_color, bool render_raw)
{
    os->indentation_space = " ";
    os->explicit_nl = "\n";
    if (!render_raw)
    {
        // Setup automatic dark/light mode detection:
        // By default the page follows the browser setting via the CSS
        // 'prefers-color-scheme' media query and uses the class xmq_auto.
        // The default (when the browser has no preference) is light mode.
        // The dark or light mode can be forced with XMQ_BG=dark|light or
        // --bg=dark|light in which case the classes xmq_dark/xmq_light are used.
        const char *body_class = "xmq_auto";
        if (os->color_mode == XMQ_BG_DARK)
        {
            body_class = "xmq_dark";
        }
        if (os->color_mode == XMQ_BG_LIGHT)
        {
            body_class = "xmq_light";
        }

        theme->document.pre =
            "<!DOCTYPE html>\n<html>\n";
        theme->document.post =
            "</html>";
        theme->header.pre =
            "<head><meta http-equiv=\"content-type\" content=\"text/html; charset=UTF-8\">"
            "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1, maximum-scale=5\"><style>";
        theme->header.post =
            "</style></head>";

        MemBuffer *style_pre = new_membuffer();

        membuffer_append(style_pre,
                         "@media screen and (orientation: portrait) { pre { font-size: 2vw; } }"
                         "@media screen and (orientation: landscape) { pre { max-width: 98%; font-size: 1rem; } }");

        // Body class used on the <body> element.
        {
            char *body_pre = (char*)malloc(64);
            xmq_output_settings_own(os, body_pre);
            snprintf(body_pre, 64, "<body class=\"%s\">", body_class);
            theme->body.pre = body_pre;
        }

        // Default body background (light mode / no preference).
        XMQColorDef *def = &theme->colors_lightbg[XMQ_COLOR_BG_INDEX];
        if (def->r == -1) def = NULL; // No override, use default.
        membuffer_append(style_pre, "body{background-color:#");
        if (def) { char buf[7]; snprintf(buf, 7, "%02x%02x%02x", def->r, def->g, def->b); membuffer_append(style_pre, buf); }
        else membuffer_append(style_pre, "ffffff");
        membuffer_append(style_pre, ";}\n");

        // Setup CSS for dark mode (applied when the browser prefers dark mode).
        membuffer_append(style_pre, "@media (prefers-color-scheme: dark) {\n");
        membuffer_append(style_pre, "body.xmq_auto{background-color:black;}\n");
        append_pre_html_coloring(style_pre, theme, true, "xmq_auto");
        membuffer_append(style_pre, "}\n");

        // Setup CSS for forced dark mode (XMQ_BG=dark or --bg=dark).
        membuffer_append(style_pre, "body.xmq_dark{background-color:black;}\n");
        append_pre_html_coloring(style_pre, theme, true, "xmq_dark");

        // Setup CSS for light mode (applied when the browser prefers light mode).
        membuffer_append(style_pre, "@media (prefers-color-scheme: light) {\n");
        append_pre_html_coloring(style_pre, theme, false, "xmq_auto");
        membuffer_append(style_pre, "}\n");

        // Setup CSS for forced light mode (XMQ_BG=light or --bg=light).
        append_pre_html_coloring(style_pre, theme, false, "xmq_light");

        membuffer_append_null(style_pre);

        theme->style.pre = free_membuffer_but_return_trimmed_content(style_pre);
        xmq_output_settings_own(os, (void*)theme->style.pre);

        theme->body.post =
            "</body>";
    }

    theme->content.pre = "<pre>";
    theme->content.post = "</pre>";

    // The class xmq_auto automatically follows the browser dark/light mode
    // preference, see the 'prefers-color-scheme' media queries in the style
    // section above. When a dark or a light background was forced (XMQ_BG or
    // --bg) the matching xmq_dark/xmq_light class is used instead.
    const char *mode_class = "xmq_auto";
    if (os->color_mode == XMQ_BG_DARK)
    {
        mode_class = "xmq_dark";
    }
    if (os->color_mode == XMQ_BG_LIGHT)
    {
        mode_class = "xmq_light";
    }

    char *buf = (char*)malloc(1024);
    xmq_output_settings_own(os, buf);
    const char *id = os->use_id;
    const char *idb = "id=\"";
    const char *ide = "\" ";
    if (!id)
    {
        id = "";
        idb = "";
        ide = "";
    }
    const char *clazz = os->use_class;
    const char *space = " ";
    if (!clazz)
    {
        clazz = "";
        space = "";
    }
    snprintf(buf, 1023, "<pre %s%s%sclass=\"xmq %s%s%s\">", idb, id, ide, mode_class, space, clazz);
    theme->content.pre = buf;

    theme->whitespace.pre  = NULL;
    theme->indentation_whitespace.pre = NULL;
    theme->unicode_whitespace.pre  = "<xmqUW>";
    theme->unicode_whitespace.post  = "</xmqUW>";
    theme->equals.pre      = NULL;
    theme->brace_left.pre  = NULL;
    theme->brace_right.pre = NULL;
    theme->apar_left.pre    = NULL;
    theme->apar_right.pre   = NULL;
    theme->cpar_left.pre = "<xmqCP>";
    theme->cpar_left.post = "</xmqCP>";
    theme->cpar_right.pre = "<xmqCP>";
    theme->cpar_right.post = "</xmqCP>";
    theme->quote.pre = "<xmqQ>";
    theme->quote.post = "</xmqQ>";
    theme->entity.pre = "<xmqE>";
    theme->entity.post = "</xmqE>";
    theme->comment.pre = "<xmqC>";
    theme->comment.post = "</xmqC>";
    theme->comment_continuation.pre = "<xmqC>";
    theme->comment_continuation.post = "</xmqC>";
    theme->element_ns.pre = "<xmqNS>";
    theme->element_ns.post = "</xmqNS>";
    theme->element_name.pre = "<xmqEN>";
    theme->element_name.post = "</xmqEN>";
    theme->element_key.pre = "<xmqEK>";
    theme->element_key.post = "</xmqEK>";
    theme->element_value_text.pre = "<xmqEKV>";
    theme->element_value_text.post = "</xmqEKV>";
    theme->element_value_quote.pre = "<xmqEKV>";
    theme->element_value_quote.post = "</xmqEKV>";
    theme->element_value_entity.pre = "<xmqE>";
    theme->element_value_entity.post = "</xmqE>";
    theme->element_value_compound_quote.pre = "<xmqEKV>";
    theme->element_value_compound_quote.post = "</xmqEKV>";
    theme->element_value_compound_entity.pre = "<xmqE>";
    theme->element_value_compound_entity.post = "</xmqE>";
    theme->attr_ns.pre = "<xmqNS>";
    theme->attr_ns.post = "</xmqNS>";
    theme->attr_key.pre = "<xmqAK>";
    theme->attr_key.post = "</xmqAK>";
    theme->attr_value_text.pre = "<xmqAKV>";
    theme->attr_value_text.post = "</xmqAKV>";
    theme->attr_value_quote.pre = "<xmqAKV>";
    theme->attr_value_quote.post = "</xmqAKV>";
    theme->attr_value_entity.pre = "<xmqE>";
    theme->attr_value_entity.post = "</xmqE>";
    theme->attr_value_compound_quote.pre = "<xmqAKV>";
    theme->attr_value_compound_quote.post = "</xmqAKV>";
    theme->attr_value_compound_entity.pre = "<xmqE>";
    theme->attr_value_compound_entity.post = "</xmqE>";
    theme->ns_declaration.pre = "<xmqNSD>";
    theme->ns_declaration.post = "</xmqNSD>";
    theme->ns_override_xsl.pre = "<xmqXSL>";
    theme->ns_override_xsl.post = "</xmqXSL>";
    theme->embedded_xml.pre = "<xmqXML>";
    theme->embedded_xml.post = "</xmqXML>";
    theme->ns_colon.pre = NULL;
}

void setup_tex_coloring(XMQOutputSettings *os, XMQTheme *theme, bool dark_mode, bool use_color, bool render_raw)
{
    XMQColorDef *colors = theme->colors_darkbg;
    if (!dark_mode) colors = theme->colors_lightbg;

    os->indentation_space = "\\xmqI ";
    os->explicit_space = " ";
    os->explicit_nl = "\\linebreak\n";

    if (!render_raw)
    {
        theme->document.pre =
            "\\documentclass[10pt,a4paper]{article}\n"
            "\\usepackage{color}\n"
            "\\usepackage{bold-extra}\n";

        char *style_pre = (char*)malloc(4096);
        char *p = style_pre;

        for (int i=0; i<NUM_XMQ_COLOR_NAMES; ++i)
        {
            char buf[128];
            generate_tex_color(buf, 128, &theme->colors_lightbg[i], colorName(i));
            strcpy(p, buf);
            p += strlen(p);
            *p++ = '\n';
        }

        for (int i=0; i<NUM_XMQ_COLOR_NAMES; ++i)
        {
            char buf[128];
            const char *bold_pre = "";
            const char *bold_post = "";
            const char *underline_pre = "";
            const char *underline_post = "";

            if (colors[i].bold)
            {
                bold_pre = "\\textbf{";
                bold_post = "}";
            }
            if (colors[i].underline)
            {
                underline_pre = "\\underline{";
                underline_post = "}";
            }

            snprintf(buf, 128, "\\newcommand{\\%s}[1]{{\\color{%s}%s%s#1%s%s}}\n",
                     colorName(i), colorName(i), bold_pre, underline_pre, bold_post, underline_post);

            strcpy(p, buf);
            p += strlen(p);
        }

        const char *cmds =
            "\\newcommand{\\xmqI}[0]{{\\mbox{\\ }}}\n";

        strcpy(p, cmds);
        p += strlen(p);
        *p = 0;

        theme->style.pre = style_pre;
        xmq_output_settings_own(os, style_pre);

        theme->body.pre = "\n\\begin{document}\n";
        theme->body.post = "\n\\end{document}\n";
    }

    theme->content.pre = "\\texttt{\\flushleft\\noindent ";
    theme->content.post = "\n}\n";
    theme->whitespace.pre  = NULL;
    theme->indentation_whitespace.pre = NULL;
    theme->unicode_whitespace.pre  = "\\xmqUW{";
    theme->unicode_whitespace.post  = "}";
    theme->equals.pre      = NULL;
    theme->brace_left.pre  = NULL;
    theme->brace_right.pre = NULL;
    theme->apar_left.pre    = NULL;
    theme->apar_right.pre   = NULL;
    theme->cpar_left.pre = "\\xmqCP{";
    theme->cpar_left.post = "}";
    theme->cpar_right.pre = "\\xmqCP{";
    theme->cpar_right.post = "}";
    theme->quote.pre = "\\xmqQ{";
    theme->quote.post = "}";
    theme->entity.pre = "\\xmqE{";
    theme->entity.post = "}";
    theme->comment.pre = "\\xmqC{";
    theme->comment.post = "}";
    theme->comment_continuation.pre = "\\xmqC{";
    theme->comment_continuation.post = "}";
    theme->element_ns.pre = "\\xmqNS{";
    theme->element_ns.post = "}";
    theme->element_name.pre = "\\xmqEN{";
    theme->element_name.post = "}";
    theme->element_key.pre = "\\xmqEK{";
    theme->element_key.post = "}";
    theme->element_value_text.pre = "\\xmqEKV{";
    theme->element_value_text.post = "}";
    theme->element_value_quote.pre = "\\xmqEKV{";
    theme->element_value_quote.post = "}";
    theme->element_value_entity.pre = "\\xmqE{";
    theme->element_value_entity.post = "}";
    theme->element_value_compound_quote.pre = "\\xmqEKV{";
    theme->element_value_compound_quote.post = "}";
    theme->element_value_compound_entity.pre = "\\xmqE{";
    theme->element_value_compound_entity.post = "}";
    theme->attr_ns.pre = "\\xmqNS{";
    theme->attr_ns.post = "}";
    theme->attr_key.pre = "\\xmqAK{";
    theme->attr_key.post = "}";
    theme->attr_value_text.pre = "\\xmqAKV{";
    theme->attr_value_text.post = "}";
    theme->attr_value_quote.pre = "\\xmqAKV{";
    theme->attr_value_quote.post = "}";
    theme->attr_value_entity.pre = "\\xmqE{";
    theme->attr_value_entity.post = "}";
    theme->attr_value_compound_quote.pre = "\\xmqAKV{";
    theme->attr_value_compound_quote.post = "}";
    theme->attr_value_compound_entity.pre = "\\xmqE{";
    theme->attr_value_compound_entity.post = "}";
    theme->ns_declaration.pre = "\\xmqNSD{";
    theme->ns_declaration.post = "}";
    theme->ns_override_xsl.pre = "\\xmqXSL{";
    theme->ns_override_xsl.post = "}";
    theme->embedded_xml.pre = "\\xmqXML{";
    theme->embedded_xml.post = "}";
    theme->ns_colon.pre = NULL;
}

void xmqOverrideSettings(XMQOutputSettings *settings,
                         const char *indentation_space,
                         const char *explicit_space,
                         const char *explicit_tab,
                         const char *explicit_cr,
                         const char *explicit_nl)
{
    if (indentation_space) settings->indentation_space = indentation_space;
    if (explicit_space) settings->explicit_space = explicit_space;
    if (explicit_tab) settings->explicit_tab = explicit_tab;
    if (explicit_cr) settings->explicit_cr = explicit_cr;
    if (explicit_nl) settings->explicit_nl = explicit_nl;
}

void xmqRenderHtmlSettings(XMQOutputSettings *settings,
                           const char *use_id,
                           const char *use_class)
{
    if (use_id) settings->use_id = use_id;
    if (use_class) settings->use_class = use_class;
}

void xmqOverrideColor(XMQOutputSettings *os, const char *render_style, XMQColorName cn, const char *pre, const char *post, const char *ns)
{
    //
}

int xmqStateErrno(XMQParseState *state)
{
    return (int)state->error_nr;
}

#define X(TYPE) \
    XMQStatus tokenize_##TYPE(XMQParseState*state, size_t line, size_t col,const char *start,const char *stop,const char *suffix) { \
        if (!state->simulated) { \
            const char *pre, *post;  \
            getThemeStrings(state->output_settings, COLOR_##TYPE, &pre, &post); \
            if (pre) state->output_settings->content.write(state->output_settings->content.writer_state, pre, NULL); \
            if (state->output_settings->render_to == XMQ_RENDER_TERMINAL) { \
                state->output_settings->content.write(state->output_settings->content.writer_state, start, stop); \
            } else if (state->output_settings->render_to == XMQ_RENDER_HTML) { \
                write_safe_html(state->output_settings->content.write, state->output_settings->content.writer_state, start, stop); \
            } else if (state->output_settings->render_to == XMQ_RENDER_TEX) { \
                write_safe_tex(state->output_settings->content.write, state->output_settings->content.writer_state, start, stop); \
            } \
            if (post) state->output_settings->content.write(state->output_settings->content.writer_state, post, NULL); \
        } \
        return XMQ_OK; \
    }
LIST_OF_XMQ_TOKENS
#undef X


const char *xmqStateErrorMsg(XMQParseState *state)
{
    if (!state->generated_error_msg && state->generating_error_msg)
    {
        state->generated_error_msg = free_membuffer_but_return_trimmed_content(state->generating_error_msg);
        state->generating_error_msg = NULL;
    }
    return state->generated_error_msg;
}

void reset_ansi(XMQParseState *state)
{
    state->output_settings->content.write(state->output_settings->content.writer_state, ansi_reset_color, NULL);
}

void reset_ansi_nl(XMQParseState *state)
{
    state->output_settings->content.write(state->output_settings->content.writer_state, ansi_reset_color, NULL);
    state->output_settings->content.write(state->output_settings->content.writer_state, "\n", NULL);
}

void add_nl(XMQParseState *state)
{
    state->output_settings->content.write(state->output_settings->content.writer_state, "\n", NULL);
}

XMQOutputSettings *xmq_new_output_settings()
{
    XMQOutputSettings *os = (XMQOutputSettings*)calloc(1, sizeof(XMQOutputSettings));
    if (!os) return NULL;
    XMQTheme *theme = (XMQTheme*)calloc(1, sizeof(XMQTheme));
    if (!theme)
    {
        free(os);
        return NULL;
    }
    os->theme = theme;

    os->indentation_space = theme->indentation_space = " ";
    os->explicit_space = theme->explicit_space = " ";
    os->explicit_nl = theme->explicit_nl = "\n";
    os->explicit_tab = theme->explicit_tab = "\t";
    os->explicit_cr = theme->explicit_cr = "\r";
    os->add_indent = 4;
    os->color_mode = XMQ_MONO;
    os->allow_json_quotes = true;
    os->final_newline = true;

    return os;
}

XMQStatus xmqNewOutputSettings(XMQOutputSettings **settings)
{
    if (!settings) return XMQ_ERROR_BAD_VALUE;
    *settings = xmq_new_output_settings();
    return *settings ? XMQ_OK : XMQ_ERROR_OOM;
}

void xmq_output_settings_own(XMQOutputSettings *os, void *buffer)
{
    assert(os->num_owned < (int)(sizeof(os->owned) / sizeof(os->owned[0])));
    os->owned[os->num_owned++] = buffer;
}

void xmqFreeOutputSettings(XMQOutputSettings *os)
{
    if (!os) return;
    if (os->theme)
    {
        free(os->theme);
        os->theme = NULL;
    }
    for (int i = 0; i < os->num_owned; ++i) free(os->owned[i]);
    os->num_owned = 0;
    free(os->output_file);
    os->output_file = NULL;
    free(os->c14n_inclusive_prefixes);
    os->c14n_inclusive_prefixes = NULL;
    // A memory output buffer that was never handed over (eg after a parse error).
    if (os->output_buffer)
    {
        free_membuffer_and_free_content(os->output_buffer);
        os->output_buffer = NULL;
    }
    free(os);
}

void xmqSetAddIndent(XMQOutputSettings *os, int add_indent)
{
    os->add_indent = add_indent;
}

void xmqSetCompact(XMQOutputSettings *os, bool compact)
{
    os->compact = compact;
}

void xmqSetColorMode(XMQOutputSettings *os, XMQColorMode color_mode)
{
    os->color_mode = color_mode;
}

void xmqSetTrueColor(XMQOutputSettings *os, bool truecolor)
{
    os->truecolor = truecolor;
}

void xmqSetPreferDoubleQuotes(XMQOutputSettings *os, bool prefer_double_quotes)
{
    os->prefer_double_quotes = prefer_double_quotes;
}

void xmqSetFinalNewline(XMQOutputSettings *os, bool final_newline)
{
    os->final_newline = final_newline;
}

void xmqSetEscapeNewlines(XMQOutputSettings *os, bool escape_newlines)
{
    os->escape_newlines = escape_newlines;
}

void xmqSetEscapeNon7bit(XMQOutputSettings *os, bool escape_non_7bit)
{
    os->escape_non_7bit = escape_non_7bit;
}

void xmqSetEscapeTabs(XMQOutputSettings *os, bool escape_tabs)
{
    os->escape_tabs = escape_tabs;
}

void xmqSetOutputFormat(XMQOutputSettings *os, XMQContentType output_format)
{
    os->output_format = output_format;
}

void xmqSetAddDecl(XMQOutputSettings *os, bool add_decl)
{
    os->add_decl = add_decl;
}

void xmqSetCanonical(XMQOutputSettings *os, XMQCanonical mode, bool with_comments, const char *inclusive_prefixes)
{
    os->c14n_mode = (int)mode;
    os->c14n_with_comments = with_comments;
    free(os->c14n_inclusive_prefixes);
    os->c14n_inclusive_prefixes = inclusive_prefixes ? strdup(inclusive_prefixes) : NULL;
}

void xmqSetRenderFormat(XMQOutputSettings *os, XMQRenderFormat render_to)
{
    os->render_to = render_to;
}

void xmqSetRenderRaw(XMQOutputSettings *os, bool render_raw)
{
    os->render_raw = render_raw;
}

void xmqSetRenderTheme(XMQOutputSettings *os, const char *theme_spec)
{
    os->render_theme_spec = theme_spec;
}

void xmqSetRenderOnlyStyle(XMQOutputSettings *os, bool only_style)
{
    os->only_style = only_style;
}

void xmqSetWriterContent(XMQOutputSettings *os, XMQWriter content)
{
    os->content = content;
}

void xmqSetWriterError(XMQOutputSettings *os, XMQWriter error)
{
    os->error = error;
}

bool write_print_stdout(void *writer_state_ignored, const char *start, const char *stop)
{
    if (!start) return true;
    if (!stop)
    {
        fputs(start, stdout);
    }
    else
    {
        assert(stop > start);
        fwrite(start, stop-start, 1, stdout);
    }
    return true;
}

bool write_print_stderr(void *writer_state_ignored, const char *start, const char *stop)
{
    if (!start) return true;
    if (!stop)
    {
        fputs(start, stderr);
    }
    else
    {
        fwrite(start, stop-start, 1, stderr);
    }
    return true;
}

void write_safe_html(XMQWrite write, void *writer_state, const char *start, const char *stop)
{
    for (const char *i = start; i < stop; ++i)
    {
        const char *amp = "&amp;";
        const char *lt = "&lt;";
        const char *gt = "&gt;";
        const char *quot = "&quot;";
        if (*i == '&') write(writer_state, amp, amp+5);
        else if (*i == '<') write(writer_state, lt, lt+4);
        else if (*i == '>') write(writer_state, gt, gt+4);
        else if (*i == '"') write(writer_state, quot, quot+6); //"
        else write(writer_state, i, i+1);
    }
}

void write_safe_tex(XMQWrite write, void *writer_state, const char *start, const char *stop)
{
    for (const char *i = start; i < stop; ++i)
    {
        const char *amp = "\\&";
        const char *bs = "\\\\";
        const char *us = "\\_";
        if (*i == '&') write(writer_state, amp, amp+2);
        else if (*i == '\\') write(writer_state, bs, bs+2);
        else if (*i == '_') write(writer_state, us, us+2);
        else write(writer_state, i, i+1);
    }
}

void xmqSetupPrintStdOutStdErr(XMQOutputSettings *ps)
{
    free(ps->output_file);
    ps->output_file = NULL;
    ps->content.writer_state = NULL; // Not needed
    ps->content.write = write_print_stdout;
    ps->error.writer_state = NULL; // Not needed
    ps->error.write = write_print_stderr;
}

bool write_print_memory(void *writer_state, const char *start, const char *stop)
{
    // No buffer when the output has been handed over, until xmqSetupPrintMemory is called again.
    if (!writer_state) return false;
    membuffer_append_region((MemBuffer*)writer_state, start, stop);
    return true;
}

/** The writer of xmqSetupPrintFile, the state is the output settings with the open file. */
static bool write_print_file(void *writer_state, const char *start, const char *stop)
{
    XMQOutputSettings *os = (XMQOutputSettings*)writer_state;
    if (!start || !os->output_fp) return false;
    size_t n = stop ? (size_t)(stop - start) : strlen(start);
    return fwrite(start, 1, n, os->output_fp) == n;
}

/** The writer of xmqSetupPrintFileDescriptor, the state is the descriptor. */
static bool write_print_fd(void *writer_state, const char *start, const char *stop)
{
    if (!start) return true;
    int fd = (int)(intptr_t)writer_state;
    size_t n = stop ? (size_t)(stop - start) : strlen(start);
    while (n > 0)
    {
        ssize_t w = write(fd, start, n);
        if (w < 0)
        {
            if (errno == EINTR) continue;
            return false;
        }
        start += w;
        n -= (size_t)w;
    }
    return true;
}

/** Forget a file set up by xmqSetupPrintFile, when the output is set up again. */
static void xmq_forget_print_file(XMQOutputSettings *os)
{
    free(os->output_file);
    os->output_file = NULL;
}

void xmqSetupPrintFile(XMQOutputSettings *os, const char *file)
{
    xmq_forget_print_file(os);
    os->output_file = file ? strdup(file) : NULL;
    os->content.writer_state = os;
    os->content.write = write_print_file;
    os->error.writer_state = NULL;
    os->error.write = write_print_stderr;
}

void xmqSetupPrintFileDescriptor(XMQOutputSettings *os, int fd)
{
    xmq_forget_print_file(os);
    os->content.writer_state = (void*)(intptr_t)fd;
    os->content.write = write_print_fd;
    os->error.writer_state = NULL;
    os->error.write = write_print_stderr;
}

void xmqSetupPrintMemory(XMQOutputSettings *os, char **start, char **stop)
{
    xmq_forget_print_file(os);
    os->output_buffer_start = start;
    os->output_buffer_stop = stop;
    os->output_buffer = new_membuffer();
    os->content.writer_state = os->output_buffer;
    os->content.write = write_print_memory;
    os->error.writer_state = os->output_buffer;
    os->error.write = write_print_memory;
}

XMQParseCallbacks *xmq_new_parse_callbacks()
{
    return (XMQParseCallbacks*)calloc(1, sizeof(XMQParseCallbacks));
}

XMQStatus xmqNewParseCallbacks(XMQParseCallbacks **callbacks)
{
    if (!callbacks) return XMQ_ERROR_BAD_VALUE;
    *callbacks = xmq_new_parse_callbacks();
    return *callbacks ? XMQ_OK : XMQ_ERROR_OOM;
}

XMQParseState *xmq_new_parse_state(XMQParseCallbacks *callbacks, XMQOutputSettings *output_settings)
{
    XMQParseState *state = (XMQParseState*)calloc(1, sizeof(XMQParseState));
    if (!state) return NULL;
    state->element_stack = stack_create();
    if (!state->element_stack)
    {
        free(state);
        return NULL;
    }
    state->parse = callbacks;
    state->output_settings = output_settings;
    state->magic_cookie = MAGIC_COOKIE;

    return state;
}

XMQStatus xmqNewParseState(XMQParseCallbacks *callbacks, XMQOutputSettings *settings, XMQParseState **state)
{
    if (!state) return XMQ_ERROR_BAD_VALUE;
    *state = NULL;
    // The callbacks must be set up first, eg with xmqSetupParseCallbacksColorizeTokens.
    if (!callbacks || !settings || callbacks->magic_cookie != MAGIC_COOKIE) return XMQ_ERROR_BAD_VALUE;
    *state = xmq_new_parse_state(callbacks, settings);
    return *state ? XMQ_OK : XMQ_ERROR_OOM;
}

bool xmqTokenizeBuffer(XMQParseState *state, const char *start, const char *stopp)
{
    if (state->magic_cookie != MAGIC_COOKIE)
    {
        PRINT_ERROR("Parser state not initialized!\n");
        assert(0);
        exit(1);
    }

    state->buffer_start = start;
    state->buffer_stop =  stopp?stopp:start + strlen(start);
    state->i = start;
    state->line = 1;
    state->col = 1;
    state->error_nr = XMQ_OK;
    state->element_seen = false;
    state->doctype_seen = false;

    XMQContentType detected_ct = xmqDetectContentType(state->buffer_start, state->buffer_stop);
    if (detected_ct != XMQ_CONTENT_XMQ)
    {
        state->generated_error_msg = strdup("xmq: you can only tokenize the xmq format");
        state->error_nr = XMQ_ERROR_NOT_XMQ;
        return false;
    }


    // The xmq source must be valid UTF-8.
    if (xmq_reject_invalid_utf8(state)) return false;

    if (state->parse->init) state->parse->init(state);

    XMQOutputSettings *output_settings = state->output_settings;
    XMQWrite write = output_settings->content.write;
    void *writer_state = output_settings->content.writer_state;

    const char *pre = output_settings->theme->content.pre;
    const char *post = output_settings->theme->content.post;
    if (pre) write(writer_state, pre, NULL);

    if (!setjmp(state->error_handler))
    {
        // Start parsing!
        parse_xmq(state);
        if (state->i < state->buffer_stop)
        {
            state->error_nr = XMQ_ERROR_UNEXPECTED_CLOSING_BRACE;
            longjmp(state->error_handler, 1);
        }
    }
    else
    {
        XMQStatus error_nr = state->error_nr;
        if (error_nr == XMQ_ERROR_INVALID_CHAR && state->last_suspicios_quote_end)
        {
            // Add warning about suspicious quote before the error.
            generate_state_error_message(state, XMQ_WARNING_QUOTES_NEEDED, state->buffer_start, state->buffer_stop);
        }
        generate_state_error_message(state, error_nr, state->buffer_start, state->buffer_stop);

        return false;
    }

    if (post) write(writer_state, post, NULL);

    if (state->parse->done) state->parse->done(state);

    if (output_settings->output_buffer &&
        output_settings->output_buffer_start &&
        output_settings->output_buffer_stop)
    {
        // NUL terminated like the output of xmqPrint, stop points to the NUL.
        membuffer_append_null(output_settings->output_buffer);
        size_t size = membuffer_used(output_settings->output_buffer);
        char *buffer = free_membuffer_but_return_trimmed_content(output_settings->output_buffer);
        output_settings->output_buffer = NULL; // Handed over to the caller.
        if (output_settings->content.write == write_print_memory) output_settings->content.writer_state = NULL;
        if (output_settings->error.write == write_print_memory) output_settings->error.writer_state = NULL;
        *output_settings->output_buffer_start = buffer;
        *output_settings->output_buffer_stop = buffer+size-1;
    }

    return true;
}

bool xmqTokenizeFile(XMQParseState *state, const char *file)
{
    bool rc = false;
    const char *buffer = NULL;
    size_t fsize = 0;
    XMQContentType content = XMQ_CONTENT_XMQ;

    XMQDoc *doq = xmq_new_doc();
    assert(doq);

    if (file)
    {
        xmqSetDocSourceName(doq, file);
        rc = load_file(doq, file, &fsize, &buffer);
    }
    else
    {
        xmqSetDocSourceName(doq, "-");
        rc = load_stdin(doq, &fsize, &buffer);
    }
    if (!rc) return false;

    xmqSetStateSourceName(state, file);

    content = xmqDetectContentType(buffer, buffer+fsize);
    if (content != XMQ_CONTENT_XMQ)
    {
        state->generated_error_msg = strdup("You can only tokenize xmq!");
        state->error_nr = XMQ_ERROR_NOT_XMQ;
        rc = false;
        goto exit;
    }

    rc = xmqTokenizeBuffer(state, buffer, buffer+fsize);

    exit:

    free((void*)buffer);
    xmqFreeDoc(doq);

    return rc;
}

/** This function is used only for detecting the kind of content: xmq, xml, html, json. */
const char *find_word_ignore_case(const char *start, const char *stop, const char *word)
{
    const char *i = start;
    size_t len = strlen(word);

    while (i < stop && is_xml_whitespace(*i)) i++;
    // Never compare or look beyond stop.
    if (i < stop && (size_t)(stop-i) >= len && !strncasecmp(i, word, len))
    {
        const char *next = i+len;
        if (next == stop || is_xml_whitespace(*next) || *next == 0 || !isalnum(*next))
        {
            // The word was properly terminated with a 0, or a whitespace or something not alpha numeric.
            return i+strlen(word);
        }
    }
    return NULL;
}

XMQContentType xmqDetectContentType(const char *start, const char *stop)
{
    const char *i = start;

    while (i < stop)
    {
        char c = *i;
        if (!is_xml_whitespace(c))
        {
            if (c == '<')
            {
                if (stop - i > 4 &&
                    *(i+1) == '?' &&
                    *(i+2) == 'x' &&
                    *(i+3) == 'm' &&
                    *(i+4) == 'l')
                {
                    debug("xmq=", "content detected as xml since <?xml found");
                    return XMQ_CONTENT_XML;
                }

                if (stop - i > 3 &&
                    *(i+1) == '!' &&
                    *(i+2) == '-' &&
                    *(i+3) == '-')
                {
                    // This is a comment, zip past it.
                    while (stop - i > 2 &&
                           !(*(i+0) == '-' &&
                             *(i+1) == '-' &&
                             *(i+2) == '>'))
                    {
                        i++;
                    }
                    i += 3;
                    // No closing comment, return as xml.
                    if (i >= stop)
                    {
                        debug("xmq=", "content detected as xml since comment start found");
                        return XMQ_CONTENT_XML;
                    }
                    // Pick up after the comment.
                    c = *i;
                }

                // Starts with <html or < html
                const char *is_html = find_word_ignore_case(i+1, stop, "html");
                if (is_html)
                {
                    debug("xmq=", "content detected as html since html found");
                    return XMQ_CONTENT_HTML;
                }

                // Starts with <!doctype  html
                const char *is_doctype = find_word_ignore_case(i, stop, "<!doctype");
                if (is_doctype)
                {
                    i = is_doctype;
                    is_html = find_word_ignore_case(is_doctype, stop, "html");
                    if (is_html)
                    {
                        debug("xmq=", "content detected as html since doctype html found");
                        return XMQ_CONTENT_HTML;
                    }
                }
                // Otherwise we assume it is xml. If you are working with html content inside
                // the html, then use --html
                debug("xmq=", "content assumed to be xml");
                return XMQ_CONTENT_XML; // Or HTML...
            }
            // A minus and a digit is a negative number, no xmq starts with a minus.
            bool negative = c == '-' && i+1 < stop && *(i+1) >= '0' && *(i+1) <= '9';
            if (c == '{' || c == '"' || c == '[' || (c >= '0' && c <= '9') || negative) // "
            {
                debug("xmq=", "content detected as json");
                return XMQ_CONTENT_JSON;
            }
            // Strictly speaking true,false and null are valid xmq files. But we assume
            // it is json since it must be very rare with a single <true> <false> <null> tag in xml/xmq/html/htmq etc.
            // Force xmq with --xmq for the cli command.
            size_t l = 0;
            if (c == 't' || c == 'n') l = 4;
            else if (c == 'f') l = 5;

            if (l != 0)
            {
                if (i+l-1 < stop)
                {
                    if (i+l == stop || (*(i+l) == '\n' && i+l+1 == stop))
                    {
                        if (!strncmp(i, "true", 4) ||
                            !strncmp(i, "false", 5) ||
                            !strncmp(i, "null", 4))
                        {
                            debug("xmq=", "content detected as json since true/false/null found");
                            return XMQ_CONTENT_JSON;
                        }
                    }
                }
            }
            debug("xmq=", "content assumed to be xmq");
            return XMQ_CONTENT_XMQ;
        }
        i++;
    }

    debug("xmq=", "empty content assumed to be xmq");
    return XMQ_CONTENT_XMQ;
}


/** Scan a line, ie until \n pr \r\n or \r or NULL.
    Return true if a newline was found. */
bool find_line(const char *start, // Start scanning the line from here.
               const char *stop,  // Points to char after end of buffer.
               size_t *indent,  // Store indentation in number of spaces.
               const char **after_last_non_space, // Points to char after last non-space char on line, start if whole line is spaces.
               const char **eol)    // Points to char after '\n' or to stop.
{
    assert(start <= stop);

    bool has_nl = false;
    size_t ndnt = 0;
    const char *lnws = start;
    const char *i = start;

    // Skip spaces as indententation.
    while (i < stop && (*i == ' ' || *i == '\t'))
    {
        if (*i == ' ') ndnt++;
        else ndnt += 8; // Count tab as 8 chars.
        i++;
    }
    *indent = ndnt;

    // Find eol \n and the last non-space char.
    while (i < stop)
    {
        if (*i == '\n' || *i == '\r')
        {
            if (*i == '\r' && *(i+1) == '\n') i++;
            i++;
            has_nl = true;
            break;
        }
        if (*i != ' ' && *i != '\t') lnws = i+1;
        i++;
    }

    *after_last_non_space = lnws;
    *eol = i;

    return has_nl;
}

void xmqSetDebug(bool e)
{
    xmq_debug_enabled_ = e;
}

bool xmqDebugging()
{
    return xmq_debug_enabled_;
}

void xmqSetTrace(bool e)
{
    xmq_trace_enabled_ = e;
}

bool xmqTracing()
{
    return xmq_trace_enabled_;
}

void xmqSetVerbose(bool e)
{
    xmq_verbose_enabled_ = e;
}

bool xmqVerbose() {
    return xmq_verbose_enabled_;
}

void xmqSetProgress(bool e)
{
    xmq_progress_enabled_ = e;
}

void xmqSetLogHumanReadable(bool e)
{
    xmq_log_line_config_.human_readable_ = e;
}

void xmqLogFilter(const char *log_filter)
{
    xmq_log_filter_ = log_filter;
}

/**
    xmq_un_quote:
    @indent: The number of chars before the quote starts on the first line.
    @space: Use this space to prepend the first line if needed due to indent.
    @start: Start of buffer to unquote.
    @stop: Points to byte after buffer.

    Do the reverse of xmq_quote, take a quote (with or without the surrounding single quotes)
    and removes any incidental indentation. Returns a newly malloced buffer
    that must be free:ed later.

    Use indent 0 if the quote ' is first on the line.
    The indent is 1 if there is a single space before the starting quote ' etc.

    As a special case, if both indent is 0 and space is 0, then the indent of the
    first line is picked from the second line.
*/
XMQReturnString xmq_un_quote(const char *start, const char *stop, bool remove_qs, bool is_xmq)
{
    if (!stop) stop = start+strlen(start);

    size_t j = 0;
    if (remove_qs)
    {
        // Remove the surrounding quotes, if requested.
        const char q = *start;
        if (q == '\'' || q == '"')
        {
            while (*(start+j) == q && *(stop-j-1) == q && (start+j) < (stop-j)) j++;
        }
    }

    start = start+j;
    stop = stop-j;

    return xmq_trim_quote(start, stop, is_xmq, false);
}

/**
    xmq_un_comment:

    Do the reverse of xmq_comment, Takes a comment (including /✻ ✻/ ///✻ ✻///) and removes any incidental
    indentation and trailing spaces. Returns a newly malloced buffer
    that must be free:ed later.

    The indent is 0 if the / first on the line.
    The indent is 1 if there is a single space before the starting / etc.
*/
XMQReturnString xmq_un_comment(const char *start, const char *stop)
{
    if (start > stop) return (XMQReturnString){ XMQ_ERROR_BAD_RANGE, NULL };

    const char *i = start;

    // Eat slashes.
    while (i < stop && *i == '/') i++;

    if (i == stop || *i != '*')
    {
        // No asterisk * after the slashes. This is a single line comment //.....
        i = (stop-start >= 2) ? start+2 : stop;
        // If there is a space after //, skip it.
        if (i < stop && *i == ' ') i++;
        // Remove trailing spaces.
        while (i < stop && *(stop-1) == ' ') stop--;
        assert(i <= stop);
        return xmq_trim_quote(i, stop, true, true);
    }

    // Continue to eat slashes.
    while (i < stop && *i == '/') i++;

    if (i == start)
    {
        // The asterisk is first, this is a comment continuation.
        // Remove the ending / slashes.
        while (*(stop-1) == '/' && stop > start) stop--;
    }
    else
    {
        // There is an asterisk after the slashes. A standard /* */ comment
        // Remove the surrounding / slashes.
        size_t j = 0;
        while (*(start+j) == '/' && *(stop-j-1) == '/' && (start+j) < (stop-j))
        {
            j++;
        }

        start = start+j;
        stop = stop-j;
    }

    // Check that the star is there.
    assert(*start == '*' && *(stop-1) == '*');
    start++;
    stop--;

    // Skip a single space immediately after the asterisk or before the ending asterisk.
    // I.e. /* Comment */ results in the comment text "Comment"
    if (*start == ' ')
    {
        start++;
    }
    if (*(stop-1) == ' ')
    {
        if (stop-1 >= start)
        {
            stop--;
        }
    }

    return xmq_trim_quote(start, stop, true, true);
}

bool check_leading_space_nl(const char *start, const char *stop)
{
    while (start < stop && *start == ' ') start++;
    // All spaces, not space_nl.
    if (start == stop) return false;
    // Spaces and now nl, then it is space_nl!
    if (*start == '\n') return true;
    // Anything else, then it is not space_nl.
    return false;
}

size_t calculate_incidental_indent(const char *start, const char *stop)
{
    size_t indent = (size_t)-1; // Maximum indentation possible.
    const char *i = start;

    // Find first newline.
    while (i < stop && *i != 10) i++;

    // No newlines?
    if (i >= stop) return (size_t)-1; // No incidental indentation.

    for (;;)
    {
        // We have reached a newline character.
        assert(*i == '\n');
        i++;

        const char *line_start = i;
        // Look for content.
        while (i < stop && *i == ' ') i++;
        if (i >= stop) break;
        if (*i != 10 && *i != 13)
        {
            // We reached real content.
            size_t ind = i-line_start;
            if (ind < indent) indent = ind;
        }
        // Look for end of line.
        while (i < stop && *i != 10) i++;
        if (i >= stop)
        {
            break;
        }
    }

    return indent;
}

XMQReturnString xmq_trim_quote(const char *start, const char *stop, bool is_xmq, bool is_comment)
{
    size_t append_newlines = 0;
    size_t last_line_spaces = (size_t)-1;

    if (has_ending_nl_space(start, stop, NULL))
    {
        // So it is, now trim from the end.
        while (stop > start)
        {
            char c = *(stop-1);
            if (c == '\n') append_newlines++;
            if (c == ' ' && append_newlines == 0)
            {
                if (last_line_spaces == (size_t)-1) last_line_spaces = 0;
                last_line_spaces++;
            }
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
            stop--;
        }
    }
    // If there is one or more ending newlines, then one is dropped, but keep the rest.
    if (append_newlines > 0) append_newlines--;

    if (stop == start)
    {
        // Oups! Quote was all space and newlines.
        char *buf = (char*)malloc(append_newlines+1);
        if (!buf) return (XMQReturnString){ XMQ_ERROR_OOM, NULL };
        size_t i;
        for (i = 0; i < append_newlines; ++i) buf[i] = '\n';
        buf[i] = 0;
        return (XMQReturnString){ XMQ_OK, buf };
    }

    // Set to false if quote starts with 'content\n...
    // Set to true if quote starts with '    \n....
    bool leads_space_nl = check_leading_space_nl(start, stop);
    // The leading space nl is used to determine the last lines incidental effect.
    // If we have foo = 'quote
    //                     again
    //                   again
    //                  '
    // Since the quotes are aligned, then we assume that the incidental is the last line+1
    // But if we have foo = '
    //                      quote
    //                        again
    //                      again
    //                      '
    // Then we assume that the incidental is the last line + 0.
    // This makes more sense when using 3 or more quotes, ie.
    //                foo = ''''
    //                      quote
    //                        again
    //                      again
    //                      ''''
    // and            foo = ''''quote
    //                            again
    //                          again
    //                      ''''

    size_t incidental = calculate_incidental_indent(start, stop);
    if (is_xmq && last_line_spaces < incidental)
    {
        incidental = last_line_spaces;
        if (!leads_space_nl)
        {
            incidental++;
            if (is_comment) incidental += 2;
        }
    }

    if (incidental == (size_t)-1)
    {
        // No newline was found, then do not trim, but re-add ending newlines.
        char *buf = (char*)malloc(stop-start+append_newlines+1);
        if (!buf) return (XMQReturnString){ XMQ_ERROR_OOM, NULL };
        memcpy(buf, start, stop-start);
        size_t i = stop-start;
        for (size_t j = 0; j < append_newlines; ++j) buf[i++] = '\n';
        buf[i++] = 0;
        return (XMQReturnString){ XMQ_OK, buf };
    }

    size_t prepend_newlines = 0;

    // For each found line, this is where the line ends after trimming line ending whitespace.
    const char *after_last_non_space;

    // This is where the newline char was found.
    const char *eol;

    size_t found_indent = 0;

    bool first_line = true;

    // Now find the first line.
    find_line(start, stop, &found_indent, &after_last_non_space, &eol);

    // Check if the first line is all spaces.
    if (has_leading_space_nl(start, stop, NULL))
    {
        // There is no first line (there was leading space/newline) thus we
        // start removing incidental indentation immediately below.
        first_line = false;
        // Skip the already scanned first line.
        start = eol;
        const char *i = start;
        while (i < stop)
        {
            char c = *i;
            if (c == '\n')
            {
                start = i+1; // Restart find lines from here.
                prepend_newlines++;
            }
            else if (c != '\r') break;
            i++;
        }
    }

    // Allocate max size of output buffer, it usually becomes smaller
    // when incidental indentation and trailing whitespace is removed.
    size_t n = stop-start+prepend_newlines+append_newlines+1;
    char *output = (char*)malloc(n);
    char *o = output;

    // Insert any necessary prepended newlines.
    while (prepend_newlines) { *o++ = '\n'; prepend_newlines--; }

    // Start scanning the lines from beginning.
    // Now use the found incidental to copy the right parts.
    const char *i = start;

    while (i < stop)
    {
        bool has_nl = find_line(i, stop, &found_indent, &after_last_non_space, &eol);

        if (first_line)
        {
            first_line = false;
        }
        else
        {
            // Skip the incidental indentation, if there is indentation to be skipped.
            // Since empty lines do not count.
            if (*i == ' ')
            {
                size_t n = incidental;
                //assert(found_indent >= incidental);
                while (n > 0)
                {
                    char c = *i;
                    if (c != ' ') break;
                    i++;
                    n--;
                }
            }
        }
        // Copy content, but not line ending xml whitespace ie space, tab, cr.
        while (i < after_last_non_space) { *o++ = *i++; }

        if (has_nl)
        {
            *o++ = '\n';
        }
        else
        {
            // The final line has no nl, here we copy any ending spaces as well!
            while (i < eol) { *o++ = *i++; }
        }
        i = eol;
    }

    // Insert any necessary appended newlines.
    while (append_newlines) { *o++ = '\n'; append_newlines--; }
    *o++ = 0;
    size_t real_size = o-output;
    output = (char*)realloc(output, real_size);
    if (!output) return (XMQReturnString){ XMQ_ERROR_OOM, NULL };
    return (XMQReturnString){ XMQ_OK, output };
}

void xmqSetupParseCallbacksNoop(XMQParseCallbacks *callbacks)
{
    memset(callbacks, 0, sizeof(*callbacks));

#define X(TYPE) callbacks->handle_##TYPE = NULL;
LIST_OF_XMQ_TOKENS
#undef X

    callbacks->magic_cookie = MAGIC_COOKIE;
}

#define WRITE_ARGS(...) state->output_settings->content.write(state->output_settings->content.writer_state, __VA_ARGS__)

#define X(TYPE) XMQStatus debug_token_##TYPE(XMQParseState*state,size_t line,size_t col,const char*start,const char*stop,const char*suffix) { \
    WRITE_ARGS("["#TYPE, NULL); \
    if (state->simulated) { WRITE_ARGS(" SIM", NULL); } \
    WRITE_ARGS(" \"", NULL); \
    XMQReturnString rs = xmq_quote_as_c(start, stop, false);   \
    if (rs.status != XMQ_OK) return rs.status; \
    char *tmp = rs.string; \
    WRITE_ARGS(tmp, NULL); \
    free(tmp); \
    WRITE_ARGS("\"", NULL); \
    char buf[32]; \
    snprintf(buf, 32, " %zu:%zu]", line, col); \
    buf[31] = 0; \
    WRITE_ARGS(buf, NULL); \
    return XMQ_OK; \
};
LIST_OF_XMQ_TOKENS
#undef X

void xmqSetupParseCallbacksDebugTokens(XMQParseCallbacks *callbacks)
{
    memset(callbacks, 0, sizeof(*callbacks));
#define X(TYPE) callbacks->handle_##TYPE = debug_token_##TYPE ;
LIST_OF_XMQ_TOKENS
#undef X

    callbacks->done = add_nl;

    callbacks->magic_cookie = MAGIC_COOKIE;
}

XMQStatus debug_content_value(XMQParseState *state,
                              size_t line,
                              size_t start_col,
                              const char *start,
                              const char *stop,
                              const char *suffix)
{
    XMQReturnString rs = xmq_quote_as_c(start, stop, false);
    if (rs.status != XMQ_OK) return rs.status;
    char *tmp = rs.string;
    WRITE_ARGS("{value \"", NULL);
    WRITE_ARGS(tmp, NULL);
    WRITE_ARGS("\"}", NULL);
    free(tmp);
    return XMQ_OK;
}


XMQStatus debug_content_quote(XMQParseState *state,
                              size_t line,
                              size_t start_col,
                              const char *start,
                              const char *stop,
                              const char *suffix)
{
    XMQReturnString rs = xmq_un_quote(start, stop, true, true);
    if (rs.status != XMQ_OK) return rs.status;
    char *trimmed = rs.string;
    rs = xmq_quote_as_c(trimmed, trimmed+strlen(trimmed), false);
    if (rs.status != XMQ_OK)
    {
        free(trimmed);
        return rs.status;
    }
    char *tmp = rs.string;
    WRITE_ARGS("{quote \"", NULL);
    WRITE_ARGS(tmp, NULL);
    WRITE_ARGS("\"}", NULL);
    free(tmp);
    free(trimmed);
    return XMQ_OK;
}

XMQStatus debug_content_comment(XMQParseState *state,
                                size_t line,
                                size_t start_col,
                                const char *start,
                                const char *stop,
                                const char *suffix)
{
    XMQReturnString rs = xmq_un_comment(start, stop);
    if (rs.status != XMQ_OK) return rs.status;
    char *trimmed = rs.string;
    rs = xmq_quote_as_c(trimmed, trimmed+strlen(trimmed), false);
    if (rs.status != XMQ_OK)
    {
        free(trimmed);
        return rs.status;
    }
    char *tmp = rs.string;
    WRITE_ARGS("{comment \"", NULL);
    WRITE_ARGS(tmp, NULL);
    WRITE_ARGS("\"}", NULL);
    free(tmp);
    free(trimmed);
    return XMQ_OK;
}

XMQStatus debug_content_comment_continuation(XMQParseState *state,
                                             size_t line,
                                             size_t start_col,
                                             const char *start,
                                             const char *stop,
                                             const char *suffix)
{
    XMQReturnString rs = xmq_un_comment(start, stop);
    if (rs.status != XMQ_OK) return rs.status;
    char *trimmed = rs.string;
    rs = xmq_quote_as_c(trimmed, trimmed+strlen(trimmed), false);
    if (rs.status != XMQ_OK)
    {
        free(trimmed);
        return rs.status;
    }
    char *tmp = rs.string;
    WRITE_ARGS("{comment_continuation \"", NULL);
    WRITE_ARGS(tmp, NULL);
    WRITE_ARGS("\"}", NULL);
    free(tmp);
    free(trimmed);
    return XMQ_OK;
}

void xmqSetupParseCallbacksDebugContent(XMQParseCallbacks *callbacks)
{
    memset(callbacks, 0, sizeof(*callbacks));
    callbacks->handle_element_value_text = debug_content_value;
    callbacks->handle_attr_value_text = debug_content_value;
    callbacks->handle_quote = debug_content_quote;
    callbacks->handle_comment = debug_content_comment;
    callbacks->handle_comment_continuation = debug_content_comment_continuation;
    callbacks->handle_element_value_quote = debug_content_quote;
    callbacks->handle_element_value_compound_quote = debug_content_quote;
    callbacks->handle_attr_value_quote = debug_content_quote;
    callbacks->handle_attr_value_compound_quote = debug_content_quote;
    callbacks->done = add_nl;

    callbacks->magic_cookie = MAGIC_COOKIE;
}

void xmqSetupParseCallbacksColorizeTokens(XMQParseCallbacks *callbacks, XMQRenderFormat render_format)
{
    memset(callbacks, 0, sizeof(*callbacks));

#define X(TYPE) callbacks->handle_##TYPE = tokenize_##TYPE ;
LIST_OF_XMQ_TOKENS
#undef X

    callbacks->magic_cookie = MAGIC_COOKIE;
}

XMQDoc *xmq_new_doc()
{
    XMQDoc *d = (XMQDoc*)malloc(sizeof(XMQDoc));
    if (!d) return NULL;
    memset(d, 0, sizeof(XMQDoc));
    d->dom_ = xml_dom_new();
    return d;
}

XMQStatus xmqNewDoc(XMQDoc **doc)
{
    if (!doc) return XMQ_ERROR_BAD_VALUE;
    *doc = xmq_new_doc();
    return *doc ? XMQ_OK : XMQ_ERROR_OOM;
}

XMQStatus xmqSetDocType(XMQDoc *doq, const char *name)
{
    XMQNode *dtd = xml_dom_set_dtd(doq->dom_, name, NULL, NULL);
    if (dtd) return XMQ_OK;
    return XMQ_ERROR_OOM;
}

const char *get_prefix_and_uri(const char *puri, char **out_prefix);

const char *get_prefix_and_uri(const char *puri, char **out_prefix)
{
    return xml_ns_split_puri(puri, out_prefix);
}

XMQStatus xmqAddRootElement(XMQDoc *doq, const char *name, XMQNS ns, XMQNode **node)
{
    if (node) *node = NULL;
    if (!doq || !name) return XMQ_ERROR_BAD_VALUE;

    XMQNode *new_node = xml_node_new_element(doq->dom_, name, NULL);
    xml_dom_set_root_element(doq->dom_, new_node);
    if (ns.action != XMQ_NS_PARENT) xml_node_apply_xmqns(new_node, ns);
    doq->root_ = new_node;
    if (node) *node = new_node;
    return XMQ_OK;
}

XMQStatus xmqAddNamespace(XMQDoc *doq, XMQNode *node, XMQNS ns)
{
    if (!doq || !node || ns.action != XMQ_NS_HERE) return XMQ_ERROR_BAD_VALUE;

    char *prefix = NULL;
    const char *uri = get_prefix_and_uri(ns.uri, &prefix);

    // The new namespace must have a prefix.
    if (!uri || !prefix)
    {
        free(prefix);
        return XMQ_ERROR_BAD_VALUE;
    }

    XMQStatus rc = XMQ_OK;
    XmlNs *found = xml_ns_lookup_prefix(node, prefix);
    if (!found || !xml_ns_uri(found) || strcmp(xml_ns_uri(found), uri))
    {
        if (!xml_ns_declare(node, prefix, uri)) rc = XMQ_ERROR_BAD_VALUE;
    }
    free(prefix);
    return rc;
}

/** Add an element, node may be NULL (D149). */
static XMQStatus xmq_add_element(XMQDoc *doq, XMQNode *parent, const char *name, XMQNS ns, XMQNode **node)
{
    if (node) *node = NULL;
    if (!doq || !parent || !name) return XMQ_ERROR_BAD_VALUE;
    // Default to place the new node in the same namespace as the parent node.
    // But this can be overridden below.
    XMQNode *new_node = xml_node_new_element(doq->dom_, name, xml_node_ns(parent));
    xml_node_append_child(parent, new_node);
    if (ns.action != XMQ_NS_PARENT) xml_node_apply_xmqns(new_node, ns);

    if (node) *node = new_node;
    return XMQ_OK;
}

/** Add a key value, node may be NULL. */
static XMQStatus xmq_add_key_value(XMQDoc *doq, XMQNode *parent, const char *key, const char *value, XMQNS ns, XMQNode **node)
{
    if (node) *node = NULL;
    if (!key || !value) return XMQ_ERROR_BAD_VALUE;
    XMQNode *n = NULL;
    XMQStatus rc = xmq_add_element(doq, parent, key, ns, &n);
    if (rc != XMQ_OK) return rc;
    xml_node_append_child(n, xml_node_new_text(doq->dom_, value));
    if (node) *node = n;
    return XMQ_OK;
}

XMQStatus xmqAddText(XMQDoc *doq, XMQNode *parent, const char *text, size_t len)
{
    if (!doq || !parent || (!text && len > 0)) return XMQ_ERROR_BAD_VALUE;
    if (len == 0) return XMQ_OK;
    XMQNode *t = xml_node_new_text_len(doq->dom_, text, len);
    if (!t) return XMQ_ERROR_OOM;
    // Merges the text with a previous text node.
    xml_node_add_child(parent, t);
    return XMQ_OK;
}

bool xmqHasAttribute(XMQNode *node, const char *name)
{
    if (!node || !name || xml_node_kind(node) != XML_DOM_ELEMENT) return false;
    for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
    {
        // Like libxml2 xmlHasProp: the name matches regardless of namespace.
        if (!strcmp(xml_attr_name(a), name)) return true;
    }
    return false;
}

XMQContentMark xmqContentMark(XMQNode *node)
{
    XMQContentMark m = { NULL, 0, NULL };
    if (!node) return m;
    XMQNode *last = xml_node_last_child(node);
    m.child = last;
    if (last && xml_node_kind(last) == XML_DOM_TEXT && xml_node_content(last))
    {
        m.text_len = strlen(xml_node_content(last));
    }
    XMQAttr *a = xml_node_first_attr(node);
    while (a && xml_attr_next(a)) a = xml_attr_next(a);
    m.attr = a;
    return m;
}

/** Wrap the content after the mark, element may be NULL. */
static XMQStatus xmq_wrap_content(XMQDoc *doq, XMQNode *node, XMQContentMark mark, const char *name, XMQNode **element)
{
    XMQNode *n = node;
    if (element) *element = NULL;
    if (!doq || !n || !name) return XMQ_ERROR_BAD_VALUE;
    XMQNode *w = xml_node_new_element(doq->dom_, name, xml_node_ns(n));
    if (!w) return XMQ_ERROR_OOM;
    XMQNode *mc = (XMQNode*)mark.child;
    XMQNode *c = mc ? xml_node_next(mc) : xml_node_first_child(n);
    if (mc && xml_node_kind(mc) == XML_DOM_TEXT && xml_node_content(mc))
    {
        // Text added after the mark may have been merged into the marked text node, split it.
        const char *content = xml_node_content(mc);
        size_t len = strlen(content);
        if (len > mark.text_len)
        {
            XMQNode *t = xml_node_new_text_len(doq->dom_, content + mark.text_len, len - mark.text_len);
            char *prefix = strndup(content, mark.text_len);
            xml_node_set_content(mc, prefix);
            free(prefix);
            xml_node_append_child(w, t);
        }
    }
    while (c)
    {
        XMQNode *next = xml_node_next(c);
        xml_node_add_child(w, c);
        c = next;
    }
    XMQAttr *a = mark.attr ? xml_attr_next((XMQAttr*)mark.attr) : xml_node_first_attr(n);
    while (a)
    {
        XMQAttr *next = xml_attr_next(a);
        xml_node_move_attr(w, a);
        a = next;
    }
    xml_node_add_child(n, w);
    if (element) *element = w;
    return XMQ_OK;
}

XMQStatus xmq_add_attrs(XMQDoc *doc, XMQNode *node, const XMQAddAttr *attrs, size_t num_attrs);
XMQStatus xmq_add_attrs(XMQDoc *doc, XMQNode *node, const XMQAddAttr *attrs, size_t num_attrs)
{
    for (size_t i = 0; i < num_attrs; ++i)
    {
        const XMQAddAttr *aa = attrs+i;
        const char *name = aa->name;
        if (!name) break;
        const char *value = aa->value;
        if (!value) value = "";
        if (xmqSetAttribute(doc, node, name, value, NS_NONE) != XMQ_OK) break;
    }
    return XMQ_OK;
}

/** Add a key value with attributes, node may be NULL. */
static XMQStatus xmq_add_key_value_with_attrs(XMQDoc *doq,
                                              XMQNode *parent,
                                              const char *key,
                                              const char *value,
                                              XMQNS ns,
                                              XMQAttrList attrs,
                                              XMQNode **node)
{
    XMQNode *n = NULL;
    XMQStatus rc = xmq_add_key_value(doq, parent, key, value, ns, &n);
    if (rc == XMQ_OK)
    {
        xmq_add_attrs(doq, n, attrs.array, attrs.count);
    }
    if (node) *node = n;
    return rc;
}

/** Add an element with attributes, node may be NULL. */
static XMQStatus xmq_add_element_with_attrs(XMQDoc *doq,
                                            XMQNode *parent,
                                            const char *name,
                                            XMQNS ns,
                                            XMQAttrList attrs,
                                            XMQNode **node)
{
    XMQNode *n = NULL;
    XMQStatus rc = xmq_add_element(doq, parent, name, ns, &n);
    if (rc == XMQ_OK)
    {
        xmq_add_attrs(doq, n, attrs.array, attrs.count);
    }
    if (node) *node = n;
    return rc;
}

/*
 * Move element e under parent p.
 *
 * position:
 *   XMQ_MOVE_FIRST   - make e the first child of p
 *   XMQ_MOVE_LAST    - make e the last child of p
 *   XMQ_MOVE_BEFORE  - insert e immediately before sibling
 *   XMQ_MOVE_AFTER   - insert e immediately after sibling
 *
 * sibling is ignored for FIRST/LAST and must be a child of p
 * for BEFORE/AFTER.
 *
 * Returns 0 on success, -1 on invalid input/failure.
 */
int move_element(XmlDom *d, XMQNode *e, XMQNode *p, XMQMoveTo position, XMQNode *sibling)
{
    if (d == NULL || e == NULL || p == NULL) return -1;
    if (xml_node_dom(e) != d || xml_node_dom(p) != d) return -1;
    if (e == p) return -1;

    // Moving p underneath one of its descendants would create a cycle.
    for (XMQNode *n = p; n != NULL; n = xml_node_parent(n))
    {
        if (n == e) return -1;
    }

    switch (position)
    {
    case XMQ_MOVE_FIRST:
    case XMQ_MOVE_LAST:
        break;
    case XMQ_MOVE_BEFORE:
    case XMQ_MOVE_AFTER:
        if (sibling == NULL || sibling == e || xml_node_dom(sibling) != d || xml_node_parent(sibling) != p) return -1;
        break;
    default:
        return -1;
    }

    xml_node_unlink(e);

    switch (position) {
    case XMQ_MOVE_FIRST:
        if (xml_node_first_child(p)) xml_node_add_prev_sibling(xml_node_first_child(p), e);
        else xml_node_add_child(p, e);
        break;
    case XMQ_MOVE_LAST:
        xml_node_add_child(p, e);
        break;
    case XMQ_MOVE_BEFORE:
        xml_node_add_prev_sibling(sibling, e);
        break;
    case XMQ_MOVE_AFTER:
        xml_node_add_next_sibling(sibling, e);
        break;
    default:
        return -1;
    }
    xml_node_reconcile_ns(e);
    return 0;
}

bool xmqMoveElement(XMQDoc *from_doq,
                    XMQNode *from_parent,
                    XMQNode *element,
                    XMQDoc *to_doq,
                    XMQNode *to_parent,
                    XMQMoveTo where,
                    XMQNode *sibling)
{
    if (from_doq == to_doq)
    {
        int rc = move_element(from_doq->dom_, element, to_parent, where, sibling);
        return rc == 0;
    }
    assert(false);
    return false;
}

/** Set an attribute, attr may be NULL. */
static XMQStatus xmq_set_attribute(XMQDoc *doq, XMQNode *node, const char *name, const char *value, XMQNS ns, XMQAttr **attr)
{
    if (attr) *attr = NULL;
    // NULLs not accepted.
    if (!doq || !node || !name || !value) return XMQ_ERROR_BAD_VALUE;
    return xml_node_set_attr_xmqns(node, name, value, ns, attr);
}

// The node builders come in pairs (D149): the plain form gives no node, the Out form gives it
// through its last parameter, which must not be NULL.

XMQStatus xmqAddElement(XMQDoc *doq, XMQNode *parent, const char *name, XMQNS ns)
{
    return xmq_add_element(doq, parent, name, ns, NULL);
}

XMQStatus xmqAddElementOut(XMQDoc *doq, XMQNode *parent, const char *name, XMQNS ns, XMQNode **node)
{
    if (!node) return XMQ_ERROR_BAD_VALUE;
    return xmq_add_element(doq, parent, name, ns, node);
}

XMQStatus xmqAddElementWithAttrs(XMQDoc *doq, XMQNode *parent, const char *name, XMQNS ns, XMQAttrList attrs)
{
    return xmq_add_element_with_attrs(doq, parent, name, ns, attrs, NULL);
}

XMQStatus xmqAddElementWithAttrsOut(XMQDoc *doq, XMQNode *parent, const char *name, XMQNS ns, XMQAttrList attrs, XMQNode **node)
{
    if (!node) return XMQ_ERROR_BAD_VALUE;
    return xmq_add_element_with_attrs(doq, parent, name, ns, attrs, node);
}

XMQStatus xmqAddKeyValue(XMQDoc *doq, XMQNode *parent, const char *key, const char *value, XMQNS ns)
{
    return xmq_add_key_value(doq, parent, key, value, ns, NULL);
}

XMQStatus xmqAddKeyValueOut(XMQDoc *doq, XMQNode *parent, const char *key, const char *value, XMQNS ns, XMQNode **node)
{
    if (!node) return XMQ_ERROR_BAD_VALUE;
    return xmq_add_key_value(doq, parent, key, value, ns, node);
}

XMQStatus xmqAddKeyValueWithAttrs(XMQDoc *doq, XMQNode *parent, const char *key, const char *value, XMQNS ns, XMQAttrList attrs)
{
    return xmq_add_key_value_with_attrs(doq, parent, key, value, ns, attrs, NULL);
}

XMQStatus xmqAddKeyValueWithAttrsOut(XMQDoc *doq, XMQNode *parent, const char *key, const char *value, XMQNS ns, XMQAttrList attrs, XMQNode **node)
{
    if (!node) return XMQ_ERROR_BAD_VALUE;
    return xmq_add_key_value_with_attrs(doq, parent, key, value, ns, attrs, node);
}

XMQStatus xmqWrapContent(XMQDoc *doq, XMQNode *node, XMQContentMark mark, const char *name)
{
    return xmq_wrap_content(doq, node, mark, name, NULL);
}

XMQStatus xmqWrapContentOut(XMQDoc *doq, XMQNode *node, XMQContentMark mark, const char *name, XMQNode **element)
{
    if (!element) return XMQ_ERROR_BAD_VALUE;
    return xmq_wrap_content(doq, node, mark, name, element);
}

XMQStatus xmqSetAttribute(XMQDoc *doq, XMQNode *node, const char *name, const char *value, XMQNS ns)
{
    return xmq_set_attribute(doq, node, name, value, ns, NULL);
}

XMQStatus xmqSetAttributeOut(XMQDoc *doq, XMQNode *node, const char *name, const char *value, XMQNS ns, XMQAttr **attr)
{
    if (!attr) return XMQ_ERROR_BAD_VALUE;
    return xmq_set_attribute(doq, node, name, value, ns, attr);
}

XmlDom *xmq_get_dom(XMQDoc *doq)
{
    return doq->dom_;
}

void xmq_set_dom(XMQDoc *doq, XmlDom *doc)
{
    doq->dom_ = doc;
    doq->root_ = doq->dom_ ? xml_dom_root_element(doq->dom_) : NULL;
}

void xmqSetDocSourceName(XMQDoc *doq, const char *source_name)
{
    if (source_name)
    {
        char *buf = (char*)malloc(strlen(source_name)+1);
        strcpy(buf, source_name);
        // Free a name set before, after the copy since source_name can be that name.
        free((void*)doq->source_name_);
        doq->source_name_ = buf;
    }
}

const char *xmqGetDocSourceName(XMQDoc *doq)
{
    return doq->source_name_;
}

XMQContentType xmqGetOriginalContentType(XMQDoc *doq)
{
    return doq->original_content_type_;
}

size_t xmqGetOriginalSize(XMQDoc *doq)
{
    return doq->original_size_;
}

void xmqSetOriginalSize(XMQDoc *doq, size_t size)
{
    doq->original_size_ = size;
}

XMQNode *xmqGetRootNode(XMQDoc *doq)
{
    return doq->root_;
}

void xmqFreeParseCallbacks(XMQParseCallbacks *cb)
{
    free(cb);
}

void xmqFreeParseState(XMQParseState *state)
{
    if (!state) return;

    free(state->source_name);
    state->source_name = NULL;
    free(state->generated_error_msg);
    state->generated_error_msg = NULL;
    if (state->generating_error_msg)
    {
        free_membuffer_and_free_content(state->generating_error_msg);
        state->generating_error_msg = NULL;
    }
    stack_free(state->element_stack);
    state->element_stack = NULL;
    free(state->attr_names);
    state->attr_names = NULL;
    if (state->json_keys)
    {
        // A failed json parse leaves the keys of the objects it was in.
        while (state->json_keys->size > 0) free(stack_pop(state->json_keys));
        stack_free(state->json_keys);
        state->json_keys = NULL;
    }
    // A pi whose content was never parsed (the parse failed) still owns its name.
    free((char*)state->pi_name);
    state->pi_name = NULL;
    if (state->compound_text) free_membuffer_and_free_content(state->compound_text);
    state->compound_text = NULL;
    // Settings are not freed here.
    state->output_settings = NULL;

#ifndef XMQ_NO_IXML
    if (state->ixml_rules) vector_free_and_values(state->ixml_rules, free_ixml_rule_ptr);
    state->ixml_rules = NULL;

    if (state->ixml_terminals_map) hashmap_free_and_values(state->ixml_terminals_map, free_ixml_terminal_ptr);
    state->ixml_terminals_map = NULL;

    if (state->ixml_non_terminals_map) hashmap_free(state->ixml_non_terminals_map);
    state->ixml_non_terminals_map = NULL;

    if (state->ixml_non_terminals) vector_free_and_values(state->ixml_non_terminals, free_ixml_nonterminal_ptr);
    state->ixml_non_terminals = NULL;

    if (state->ixml_rule_stack) stack_free(state->ixml_rule_stack);
    state->ixml_rule_stack = NULL;
#endif

    if (state->used_unicodes)
    {
        free(state->used_unicodes);
        state->used_unicodes = NULL;
    }
    free(state->ixml_source_copy);
    state->ixml_source_copy = NULL;
    free(state);
}

void xmqClearDoc(XMQDoc *doq)
{
    if (!doq) return;
    if (doq->error_)
    {
        debug("xmq=", "freeing error message");
        free((void*)doq->error_);
        doq->error_ = NULL;
    }
    if (doq->dom_)
    {
        debug("xmq=", "freeing xml doc");
        xml_dom_free(doq->dom_);
        doq->dom_ = xml_dom_new();
        doq->root_ = NULL;
    }
#ifndef XMQ_NO_IXML
    if (doq->yaep_grammar_)
    {
        yaepFreeGrammar (doq->yaep_parse_run_, doq->yaep_grammar_);
        yaepFreeParseRun (doq->yaep_parse_run_);
        xmqFreeParseState(doq->xmq_parse_state_);
        doq->yaep_grammar_ = NULL;
        doq->yaep_parse_run_ = NULL;
        doq->xmq_parse_state_ = NULL;
    }
#endif
    if (doq->ixml_trace_)
    {
        xmqFreeDoc(doq->ixml_trace_);
        doq->ixml_trace_ = NULL;
    }
    free(doq->ixml_completions_);
    doq->ixml_completions_ = NULL;
    debug("xmq=", "clearing xmq doc");
}

void xmqFreeDoc(XMQDoc *doq)
{
    if (!doq) return;
    if (doq->source_name_)
    {
        debug("xmq=", "freeing source name");
        free((void*)doq->source_name_);
        doq->source_name_ = NULL;
    }
    if (doq->error_)
    {
        debug("xmq=", "freeing error message");
        free((void*)doq->error_);
        doq->error_ = NULL;
    }
    if (doq->dom_)
    {
        debug("xmq=", "freeing xml doc");
        xml_dom_free(doq->dom_);
        doq->dom_ = NULL;
    }
#ifndef XMQ_NO_IXML
    if (doq->yaep_grammar_)
    {
        yaepFreeGrammar (doq->yaep_parse_run_, doq->yaep_grammar_);
        yaepFreeParseRun (doq->yaep_parse_run_);
        xmqFreeParseState(doq->xmq_parse_state_);
        doq->yaep_grammar_ = NULL;
        doq->yaep_parse_run_ = NULL;
        doq->xmq_parse_state_ = NULL;
    }
#endif
    if (doq->ixml_trace_)
    {
        xmqFreeDoc(doq->ixml_trace_);
        doq->ixml_trace_ = NULL;
    }
    free(doq->ixml_completions_);
    doq->ixml_completions_ = NULL;
    free(doq->xslt_encoding_);
    free(doq->xslt_options_);

    debug("xmq=", "freeing xmq doc");
    free(doq);
}

const char *skip_any_potential_bom(const char *start, const char *stop)
{
    if (stop - start > 3)
    {
        int a = (unsigned char)*(start+0);
        int b = (unsigned char)*(start+1);
        int c = (unsigned char)*(start+2);
        if (a == 0xef && b == 0xbb && c == 0xbf)
        {
            // The UTF8 bom, this is fine, just skip it.
            return start+3;
        }
    }

    if (stop - start > 2)
    {
        unsigned char a = *(start+0);
        unsigned char b = *(start+1);
        if ((a == 0xff && b == 0xfe) ||
            (a == 0xfe && b == 0xff))
        {
            // We cannot handle UTF-16 files.
            return NULL;
        }
    }

    // Assume content, no bom.
    return start;
}

bool xmq_parse_buffer(XMQDoc *doq, const char *start, const char *stop, const char *implicit_root, int flags)
{
    bool rc = true;
    XMQOutputSettings *output_settings = xmq_new_output_settings();
    XMQParseCallbacks *parse = xmq_new_parse_callbacks();

    xmq_setup_parse_callbacks(parse);

    XMQParseState *state = xmq_new_parse_state(parse, output_settings);
    if (!output_settings || !parse || !state)
    {
        xmqFreeParseState(state);
        xmqFreeParseCallbacks(parse);
        xmqFreeOutputSettings(output_settings);
        doq->errno_ = XMQ_ERROR_OOM;
        return false;
    }
    state->merge_text = !(flags & XMQ_FLAG_NOMERGE);
    state->doq = doq;
    xmqSetStateSourceName(state, doq->source_name_);

    if (implicit_root != NULL && implicit_root[0] == 0) implicit_root = NULL;

    state->implicit_root = implicit_root;

    stack_push(state->element_stack, xml_dom_document(doq->dom_));
    // Now state->element_stack->top->data points to doq->docptr_;
    state->element_last = NULL; // Will be set when the first node is created.
    // The doc root will be set when the first element node is created.

    // Time to tokenize the buffer and invoke the parse callbacks.
    xmqTokenizeBuffer(state, start, stop);

    if (xmqStateErrno(state))
    {
        rc = false;
        doq->errno_ = xmqStateErrno(state);
        doq->error_ = build_error_message("%s\n", xmqStateErrorMsg(state));
    }

    xmqFreeParseState(state);
    xmqFreeParseCallbacks(parse);
    xmqFreeOutputSettings(output_settings);

    return rc;
}

bool xmq_parse_file(XMQDoc *doq, const char *file, const char *implicit_root, int flags)
{
    bool ok = true;
    char *buffer = NULL;
    size_t fsize = 0;
    XMQContentType content = XMQ_CONTENT_XMQ;
    size_t block_size = 0;
    size_t n = 0;

    xmqSetDocSourceName(doq, file);

    FILE *f = fopen(file, "rb");
    if (!f) {
        doq->errno_ = XMQ_ERROR_CANNOT_READ_FILE;
        doq->error_ = build_error_message("xmq: %s: No such file or directory\n", file);
        ok = false;
        goto exit;
    }

    fseek(f, 0, SEEK_END);
    fsize = ftell(f);
    fseek(f, 0, SEEK_SET);

    buffer = (char*)malloc(fsize + 1);
    if (!buffer)
    {
        doq->errno_ = XMQ_ERROR_OOM;
        doq->error_ = build_error_message("xmq: %s: File too big, out of memory\n", file);
        ok = false;
        goto exit;
    }

    block_size = fsize;
    if (block_size > 10000) block_size = 10000;
    n = 0;
    do {
        // We need to read smaller blocks because of a bug in Windows C-library..... blech.
        if (n + block_size > fsize) block_size = fsize - n;
        size_t r = fread(buffer+n, 1, block_size, f);
        debug("xmq=", "read %zu bytes total %zu", r, n);
        if (!r) break;
        n += r;
    } while (n < fsize);

    debug("xmq=", "read total %zu bytes", n);

    if (n != fsize)
    {
        ok = false;
        doq->errno_ = XMQ_ERROR_CANNOT_READ_FILE;
        goto exit;
    }
    fclose(f);
    buffer[fsize] = 0;

    content = xmqDetectContentType(buffer, buffer+fsize);
    if (content != XMQ_CONTENT_XMQ)
    {
        ok = false;
        doq->errno_ = XMQ_ERROR_NOT_XMQ;
        goto exit;
    }

    ok = xmq_parse_buffer(doq, buffer, buffer+fsize, implicit_root, flags);

    exit:

    free(buffer);

    return ok;
}

const char *xmqVersion()
{
    return VERSION;
}

const char *xmqFeatures()
{
    return ""
#ifndef XMQ_NO_XMQ_PRINTING
        " xmq-printing"
#endif
#ifndef XMQ_NO_JSON
        " json"
#endif
#ifndef XMQ_NO_YAML
        " yaml"
#endif
#ifndef XMQ_NO_LIBXSLT
        " xslt"
#endif
#ifndef XMQ_NO_XSD
        " xsd"
#endif
#ifndef XMQ_NO_IXML
        " ixml"
#endif
#ifndef XMQ_NO_HTML
        " html"
#endif
#ifndef XMQ_NO_XPATH31
        " xpath31"
#endif
#ifdef XML_XSLT30_MODULE
        " xslt30"
#endif
        ;
}

XMQStatus do_whitespace(XMQParseState *state,
                   size_t line,
                   size_t col,
                   const char *start,
                   const char *stop,
                   const char *suffix)
{
    return XMQ_OK;
}

/** Remember the line of a new node. A text that was merged into the text before it keeps its line. */
static void set_line(XMQNode *n, size_t line)
{
    if (n && xml_node_line(n) == 0) xml_node_set_line(n, (int)line);
}

/** The text of a quote without its quotes and incidental indentation. */
static XMQReturnString quote_content(XMQParseState *state, const char *start, const char *stop)
{
    if (!state->no_trim_quotes) return xmq_un_quote(start, stop, true, true);
    char *copy = strndup(start, stop-start);
    if (!copy) return (XMQReturnString){ XMQ_ERROR_OOM, NULL };
    return (XMQReturnString){ XMQ_OK, copy };
}

XMQReturnXMLNode create_quote(XMQParseState *state,
                              size_t l,
                              size_t col,
                              const char *start,
                              const char *stop,
                              const char *suffix,
                              XMQNode* parent)
{
    // There is no node for the value, eg an attribute of a processing
    // instruction ?a(b='c'), the value is dropped.
    if (!parent) return (XMQReturnXMLNode){ XMQ_OK, NULL };

    XMQReturnString rs = quote_content(state, start, stop);
    if (rs.status != XMQ_OK) return (XMQReturnXMLNode){ rs.status, NULL };
    XMQNode *n = xml_node_new_text(state->doq->dom_, rs.string);
    free(rs.string);
    if (state->merge_text)
    {
        n = xml_node_add_child(parent, n);
    }
    else
    {
        // Prevent merging of this new text node with previous text nodes.
        xml_node_append_child(parent, n);
    }
    set_line(n, l);
    return (XMQReturnXMLNode){ XMQ_OK, n };
}

XMQStatus do_quote(XMQParseState *state,
                   size_t l,
                   size_t col,
                   const char *start,
                   const char *stop,
                   const char *suffix)
{
    create_root(state, NULL, l);
    XMQReturnXMLNode rn = create_quote(state, l, col, start, stop, suffix,
                                       parent_node(state));
    if (rn.status != XMQ_OK) return rn.status;
    state->element_last = rn.node;
    return XMQ_OK;
}

/** Write the character of a character entity, eg &#10; or &#xa;, as NUL terminated utf8 into buf. */
static void char_entity_to_utf8(XMQParseState *state, const char *start, const char *stop, char buf[MAX_NUM_UTF8_BYTES+1])
{
    char *tmp = strndup(start, stop-start);
    long uc = 0;
    if (tmp[2] == 'x') uc = strtol(tmp+3, NULL, 16);
    else uc = strtol(tmp+2, NULL, 10);
    free(tmp);
    // Reject character entities outside the valid Unicode range, ie #2000000. Otherwise encode_utf8 would abort on an assert.
    if (uc < 0 || uc > 0x10ffff)
    {
        state->error_nr = XMQ_ERROR_INVALID_CHAR;
        longjmp(state->error_handler, 1);
    }
    UTF8Char uni;
    size_t len = encode_utf8(uc, &uni);
    memcpy(buf, uni.bytes, len);
    buf[len] = 0;
}

static bool is_char_entity(const char *start, const char *stop)
{
    return stop-start > 1 && start[1] == '#';
}

XMQNode* create_entity(XMQParseState *state,
                         size_t l,
                         size_t c,
                         const char *start,
                         const char *stop,
                         const char *suffix,
                         XMQNode* parent)
{
    // There is no node for the value, eg an attribute of a processing
    // instruction ?a(b=&x;), the value is dropped.
    if (!parent) return NULL;
    XMQNode* n = NULL;
    if (is_char_entity(start, stop) && state->merge_text)
    {
        // Make into text that will be merged.
        char buf[MAX_NUM_UTF8_BYTES+1];
        char_entity_to_utf8(state, start, stop, buf);
        n = xml_node_add_child(parent, xml_node_new_text(state->doq->dom_, buf));
    }
    else
    {
        // Named references are kept as is, and character entities that should not be merged
        // with the surrounding text. Drop the & and a trailing ; if present,
        // eg &ff needs no ; (only lowercase hex characters) and is the reference ff.
        char *name = strndup(start+1, stop-start-1);
        size_t len = strlen(name);
        if (len > 0 && name[len-1] == ';') name[len-1] = 0;
        n = xml_node_new_entity_ref(state->doq->dom_, name);
        free(name);
        xml_node_append_child(parent, n);
    }
    set_line(n, l);
    return n;
}

XMQStatus do_entity(XMQParseState *state,
               size_t l,
               size_t c,
               const char *start,
               const char *stop,
               const char *suffix)
{
    create_root(state, NULL, l);
    state->element_last = create_entity(state, l, c, start, stop, suffix, parent_node(state));
    return XMQ_OK;
}

/** The node that gets a comment or a doctype from json before it: the root found in json,
    or the implicit root when this is the parent of it. */
static XMQNode *pre_node(XMQParseState *state)
{
    XMQNode *node = (XMQNode*)state->add_pre_node_before;
    XMQNode *parent = xml_node_parent(node);
    return parent && parent == state->doq->root_ ? parent : node;
}

XMQStatus do_comment(XMQParseState*state,
                size_t line,
                size_t col,
                const char *start,
                const char *stop,
                const char *suffix)
{
    XMQNode* parent = parent_node(state);
    char *trimmed = NULL;
    if (state->no_trim_quotes)
    {
        trimmed = strndup(start, stop-start);
        if (!trimmed) return XMQ_ERROR_OOM;
    }
    else
    {
        XMQReturnString rs = xmq_un_comment(start, stop);
        if (rs.status != XMQ_OK) return XMQ_ERROR_OOM;
        trimmed = rs.string;
    }
    XMQNode *n = xml_node_new_comment(state->doq->dom_, trimmed);
    if (state->add_pre_node_before)
    {
        // Insert comment before this node.
        xml_node_add_prev_sibling(pre_node(state), n);
    }
    else if (state->add_post_node_after)
    {
        // Insert comment after this node.
        xml_node_add_next_sibling((XMQNode*)state->add_post_node_after, n);
    }
    else
    {
        xml_node_add_child(parent, n);
    }
    set_line(n, line);
    state->element_last = n;
    free(trimmed);
    return XMQ_OK;
}

XMQStatus do_comment_continuation(XMQParseState*state,
                             size_t line,
                             size_t col,
                             const char *start,
                             const char *stop,
                             const char *suffix)
{
    XMQNode* last = (XMQNode*)state->element_last;
    // We have ///* alfa *///* beta *///* gamma *///
    // and this function is invoked with "* beta *///"
    const char *i = stop-1;
    // Count n slashes from the end
    size_t n = 0;
    while (i > start && *i == '/') { n++; i--; }
    // Since we know that we are invoked pointing into a buffer with /// before start, we
    // can safely do start-n.
    XMQReturnString rs = xmq_un_comment(start-n, stop);
    if (rs.status != XMQ_OK) return rs.status;
    char *trimmed = rs.string;
    size_t l = strlen(trimmed);
    char *tmp = (char*)malloc(l+2);
    if (!tmp)
    {
        free(trimmed);
        return XMQ_OK;
    }
    tmp[0] = '\n';
    memcpy(tmp+1, trimmed, l);
    tmp[l+1] = 0;
    xml_node_append_content(last, tmp, l+1);
    free(trimmed);
    free(tmp);
    return XMQ_OK;
}

/** Create the processing instruction whose name was found before the content. */
static void finish_pi(XMQParseState *state, size_t line, const char *start, const char *stop)
{
    char *content = potentially_add_leading_ending_space(start, stop);
    XMQNode *n = xml_node_new_pi(state->doq->dom_, state->pi_name, content);
    free(content);
    set_line(n, line);
    xml_node_add_child(parent_node(state), n);
    state->parsing_pi = false;
    free((char*)state->pi_name);
    state->pi_name = NULL;
}

/** Parse the content of the doctype with the xml parser and add it to the document. */
static void finish_doctype(XMQParseState *state, const char *content)
{
    MemBuffer *mb = new_membuffer();
    membuffer_append(mb, "<!DOCTYPE ");
    membuffer_append(mb, content);
    membuffer_append(mb, "><foo></foo>");
    size_t len = membuffer_used(mb);
    membuffer_append_null(mb);
    char *buf = free_membuffer_but_return_trimmed_content(mb);
    XMQNode* dtd = parse_doctype_raw(state->doq, buf, buf+len);
    free(buf);
    if (!dtd)
    {
        state->error_nr = XMQ_ERROR_BAD_DOCTYPE;
        return;
    }
    XMQNode *old = xml_dom_dtd(state->doq->dom_);
    if (old) xml_node_free(old);
    // Insert the doctype before the root found in json, or else last in the document.
    if (state->add_pre_node_before) xml_node_add_prev_sibling(pre_node(state), dtd);
    else xml_node_add_child(xml_dom_document(state->doq->dom_), dtd);
    state->parsing_doctype = false;
    state->doctype_found = true;
}

XMQStatus do_element_value_text(XMQParseState *state,
                           size_t line,
                           size_t col,
                           const char *start,
                           const char *stop,
                           const char *suffix)
{
    if (state->parsing_pi)
    {
        finish_pi(state, line, start, stop);
    }
    else if (state->parsing_doctype)
    {
        char *tmp = strndup(start, stop-start);
        XMQNode *n = xml_dom_set_dtd(state->doq->dom_, tmp, NULL, NULL);
        xml_node_add_child(xml_dom_document(state->doq->dom_), n);
        free(tmp);

        state->parsing_doctype = false;
        state->doctype_found = true;
    }
    else
    {
        XMQNode *n = xml_node_new_text_len(state->doq->dom_, start, stop-start);
        set_line(xml_node_add_child((XMQNode*)state->element_last, n), line);
    }
    return XMQ_OK;
}

XMQStatus do_element_value_quote(XMQParseState *state,
                            size_t line,
                            size_t col,
                            const char *start,
                            const char *stop,
                            const char *suffix)
{
    XMQReturnString rs = quote_content(state, start, stop);
    if (rs.status != XMQ_OK) return rs.status;
    char *trimmed = rs.string;
    if (state->parsing_pi)
    {
        finish_pi(state, line, trimmed, trimmed+strlen(trimmed));
    }
    else if (state->parsing_doctype)
    {
        finish_doctype(state, trimmed);
    }
    else
    {
        XMQNode *n = xml_node_new_text(state->doq->dom_, trimmed);
        set_line(xml_node_add_child((XMQNode*)state->element_last, n), line);
    }
    free(trimmed);
    if (state->error_nr) longjmp(state->error_handler, 1);
    return XMQ_OK;
}

XMQStatus do_element_value_entity(XMQParseState *state,
                             size_t line,
                             size_t col,
                             const char *start,
                             const char *stop,
                             const char *suffix)
{
    if (state->parsing_pi)
    {
        if (is_char_entity(start, stop))
        {
            char buf[MAX_NUM_UTF8_BYTES+1];
            char_entity_to_utf8(state, start, stop, buf);
            finish_pi(state, line, buf, buf+strlen(buf));
            return XMQ_OK;
        }
        // A pi has only text, the content of ?a=&amp; is the text of the entity.
        return do_element_value_text(state, line, col, start, stop, suffix);
    }
    create_entity(state, line, col, start, stop, suffix, (XMQNode*)state->element_last);
    return XMQ_OK;
}

XMQStatus do_element_value_compound_quote(XMQParseState *state,
                                     size_t line,
                                     size_t col,
                                     const char *start,
                                     const char *stop,
                                     const char *suffix)
{
    if (state->compound_text)
    {
        XMQReturnString rs = quote_content(state, start, stop);
        if (rs.status != XMQ_OK) return rs.status;
        membuffer_append(state->compound_text, rs.string);
        free(rs.string);
        return XMQ_OK;
    }
    XMQReturnXMLNode rn = create_quote(state, line, col, start, stop, suffix, (XMQNode*)state->element_stack->top->data);
    state->element_last = rn.node;
    return rn.status;
}

XMQStatus do_element_value_compound_entity(XMQParseState *state,
                                      size_t line,
                                      size_t col,
                                      const char *start,
                                      const char *stop,
                                      const char *suffix)
{
    if (state->compound_text)
    {
        if (is_char_entity(start, stop))
        {
            char buf[MAX_NUM_UTF8_BYTES+1];
            char_entity_to_utf8(state, start, stop, buf);
            membuffer_append(state->compound_text, buf);
        }
        else
        {
            membuffer_append_region(state->compound_text, start, stop);
        }
        return XMQ_OK;
    }
    state->element_last = create_entity(state, line, col, start, stop, suffix, (XMQNode*)state->element_stack->top->data);
    return XMQ_OK;
}

XMQStatus do_attr_ns(XMQParseState *state,
                size_t line,
                size_t col,
                const char *start,
                const char *stop,
                const char *suffix)
{
    if (!state->declaring_xmlns)
    {
        // Normal attribute namespace found before the attribute key, eg x:alfa=123 xlink:href=http...
        char *ns = strndup(start, stop-start);
        state->attribute_namespace = ns;
    }
    else
    {
        // This is the first namespace after the xmlns declaration, eg. xmlns:xsl = http....
        // The xsl has already been handled in do_ns_declaration that used suffix
        // to peek ahead to the xsl name.
    }
    return XMQ_OK;
}

// A namespace declaration without a value, eg xmlns:abc without = uri, declares nothing.
// It ends at the next attribute (or the closing parenthesis), so that the value of the next
// attribute is not taken as its uri. The namespace keeps no uri, like an undeclared prefix.
static void end_valueless_ns_declaration(XMQParseState *state)
{
    if (state->declaring_xmlns)
    {
        state->declaring_xmlns = false;
        state->declaring_xmlns_namespace = NULL;
    }
}

XMQStatus do_ns_declaration(XMQParseState *state,
                       size_t line,
                       size_t col,
                       const char *start,
                       const char *stop,
                       const char *suffix)
{
    end_valueless_ns_declaration(state);

    // We found a namespace declaration attribute. It is either a default declaration xmlns=... or xmlns:prefix=...
    //
    // We can see the difference here since the parser will invoke with suffix
    // either pointing to stop (xmlns=) or after stop (xmlns:foo=)
    XMQNode* element = (XMQNode*)state->element_stack->top->data;
    if (!element)
    {
        // There is no element node, eg a processing instruction element
        // like ?root( ... ) has no node to attach a namespace to.
        // Declare nothing; the value handlers will just eat the uri.
        state->declaring_xmlns = true;
        state->declaring_xmlns_namespace = NULL;
        return XMQ_OK;
    }
    XmlNs* ns = NULL;
    if (stop == suffix)
    {
        // Stop is the same as suffix, so no prefix has been added.
        // I.e. this is a default namespace, eg: xmlns=uri
        if (xml_node_kind(element) == XML_DOM_ELEMENT)
        {
            ns = xml_ns_declare(element, NULL, NULL);
            debug("xmq=", "create default namespace in element %s", xml_node_name(element));
            if (!ns)
            {
                // Oups, this element already has a default namespace.
                // This is probably due to multiple xmlns=uri declarations. Is this an error or not?
                ns = xml_ns_lookup_prefix(element, NULL);
            }
            // An element without prefix has the inherited default namespace (or none),
            // the default namespace declared on the element itself replaces it.
            if (ns && (xml_node_ns(element) == NULL || xml_ns_prefix(xml_node_ns(element)) == NULL))
            {
                debug("xmq=", "set default namespace in element %s prefix=%s href=%s", xml_node_name(element), xml_ns_prefix(ns), xml_ns_uri(ns));
                xml_node_set_ns(element, ns);
            }
        }
    }
    else
    {
        // This a new namespace with a prefix. xmlns:prefix=uri
        // Stop points to the colon, suffix points to =.
        // The prefix starts at stop+1.
        size_t len = suffix-(stop+1);
        char *name = strndup(stop+1, len);

        ns = find_ns(element, name);
        if (!ns && !strcmp(name, "xml")) ns = xml_ns_lookup_prefix(element, name);

        if (ns)
        {
            // Oups, this exact namespace has already been created, for example due to the namespace prefix
            // of the element itself, eg: abc:element(xmlns:abc = uri)
            // or from an attribute elment(gurka:alfa = 123 xmlns:gurka = uri)
            // Lets pick this ns up and reuse it. If an ancestor declares the prefix, then it
            // is declared again on this element when the uri is found, see update_namespace_href.
            debug("xmq=", "found existing element namespace for xmlns:%s", name);
        }
        else
        {
            // Not used before, create a new namespace.
            if (xml_node_kind(element) == XML_DOM_ELEMENT) ns = xml_ns_declare(element, name, NULL);
            debug("xmq=", "created new namespace declaration xmlns:%s", name);
        }
        free(name);
    }

    if (!ns)
    {
        // The element is a node that can not hold a namespace declaration,
        // eg an entity reference. There is nothing to attach the namespace
        // to, so just have the value handlers eat the uri without error.
        state->declaring_xmlns = true;
        state->declaring_xmlns_namespace = NULL;
        return XMQ_OK;
    }
    state->declaring_xmlns = true;
    state->declaring_xmlns_namespace = ns;
    return XMQ_OK;
}

XmlNs* find_ns(XMQNode* node, const char *prefix)
{
    for (XMQNode* cur = node; cur; cur = xml_node_parent(cur))
    {
        if (xml_node_kind(cur) != XML_DOM_ELEMENT) continue;
        for (XmlNs *ns = xml_node_first_ns_decl(cur); ns; ns = xml_ns_next_decl(ns))
        {
            if ((prefix == NULL && xml_ns_prefix(ns) == NULL) ||
                (prefix && xml_ns_prefix(ns) && !strcmp(prefix, xml_ns_prefix(ns))))
            {
                return ns;
            }
        }
    }
    return NULL;
}

XMQStatus do_attr_key(XMQParseState *state,
                 size_t line,
                 size_t col,
                 const char *start,
                 const char *stop,
                 const char *suffix)
{
    end_valueless_ns_declaration(state);
    size_t n = stop - start;
    char *key = (char*)malloc(n+1);
    memcpy(key, start, n);
    key[n] = 0;

    XMQNode* parent = (XMQNode*)state->element_stack->top->data;
    if (!parent)
    {
        // There is no element node, eg a processing instruction element
        // like ?root( ... ) has no node. Use the document node instead.
        parent = xml_dom_document(state->doq->dom_);
    }
    XMQAttr* attr = NULL;

    if (xml_node_kind(parent) != XML_DOM_ELEMENT)
    {
        // Attributes can only be attached to elements, the value is dropped.
        free(state->attribute_namespace);
        state->attribute_namespace = NULL;
    }
    else if (!state->attribute_namespace)
    {
        // A normal attribute with no namespace.
        attr = xml_node_append_attr(parent, key, NULL, NULL);
    }
    else
    {
        XmlNs *ns = find_ns(parent, state->attribute_namespace);
        if (!ns && !strcmp(state->attribute_namespace, "xml")) ns = xml_ns_lookup_prefix(parent, "xml");

        if (ns)
        {
            debug("xmq=", "found existing namespace for attribute %s:%s inside %s", state->attribute_namespace, key, xml_node_name(parent));
        }
        else
        {
            // The namespaces does not yet exist. Lets create it.. Lets hope it will be declared
            // inside the attributes of this node. Use a temporary href for now.
            ns = xml_ns_declare(parent, state->attribute_namespace, NULL);
            debug("xmq=", "created new namespace for attribute %s:%s inside %s", state->attribute_namespace, key, xml_node_name(parent));
        }
        attr = xml_node_append_attr(parent, key, ns, NULL);
        free(state->attribute_namespace);
        state->attribute_namespace = NULL;
    }

    // The new attribute attr should now be added to the parent elements: properties list.
    // Remember this attr as the last element so that we can set the value.
    state->element_last = attr ? xml_attr_node(attr) : NULL;

    free(key);
    return XMQ_OK;
}

/** The default namespace of an element without prefix that is added to parent, or NULL. */
static XmlNs *default_namespace(XMQNode *parent)
{
    // An ancestor without prefix is itself in the default namespace, so normally the parent decides.
    for (XMQNode *i = parent; i && xml_node_kind(i) == XML_DOM_ELEMENT; i = xml_node_parent(i))
    {
        XmlNs *ns = xml_node_ns(i);
        if (!ns || !xml_ns_prefix(ns)) return ns;
        for (ns = xml_node_first_ns_decl(i); ns; ns = xml_ns_next_decl(ns))
        {
            if (xml_ns_prefix(ns)) continue;
            const char *uri = xml_ns_uri(ns);
            return uri && *uri ? ns : NULL; // xmlns='' ends the default namespace.
        }
    }
    return NULL;
}

/** Declare the prefix of ns, which belongs to an ancestor, again on the element. The element
    and its attributes so far, that use the prefix, get the new declaration. */
static XmlNs *redeclare_namespace(XMQNode *element, XmlNs *ns)
{
    XmlNs *own = xml_ns_declare(element, xml_ns_prefix(ns), NULL);
    if (xml_node_ns(element) == ns) xml_node_set_ns(element, own);
    for (XMQAttr *a = xml_node_first_attr(element); a; a = xml_attr_next(a))
    {
        if (xml_node_ns(xml_attr_node(a)) == ns) xml_node_set_ns(xml_attr_node(a), own);
    }
    return own;
}

void update_namespace_href(XMQParseState *state,
                           XmlNs* ns,
                           const char *start,
                           const char *stop)
{
    if (!stop) stop = start+strlen(start);

    XMQNode* element = (XMQNode*)state->element_stack->top->data;
    if (xml_ns_prefix(ns) && element && find_ns(xml_node_parent(element), xml_ns_prefix(ns)) == ns)
    {
        ns = redeclare_namespace(element, ns);
    }

    char *href = strndup(start, stop-start);
    xml_ns_set_uri(ns, href);
    free(href);
    debug("xmq=", "update namespace %s with href=%s", xml_ns_prefix(ns), xml_ns_uri(ns));

    if (start == stop && !xml_ns_prefix(ns) && element && xml_node_ns(element) == ns) // An empty href, xmlns=
    {
        debug("xmq=", "remove default namespace in element %s", xml_node_name(element));
        xml_node_set_ns(element, NULL);
    }
}

XMQStatus do_attr_value_text(XMQParseState *state,
                        size_t line,
                        size_t col,
                        const char *start,
                        const char *stop,
                        const char *suffix)
{
    if (state->declaring_xmlns)
    {
        // Note: declaring_xmlns_namespace may be NULL if the declaration
        // happened on an element without a node, eg a processing instruction.
        if (state->declaring_xmlns_namespace != NULL)
        {
            update_namespace_href(state, (XmlNs*)state->declaring_xmlns_namespace, start, stop);
        }
        state->declaring_xmlns = false;
        state->declaring_xmlns_namespace = NULL;
        return XMQ_OK;
    }
    if (!state->element_last) return XMQ_OK;
    XMQNode *n = xml_node_new_text_len(state->doq->dom_, start, stop-start);
    set_line(xml_node_add_child((XMQNode*)state->element_last, n), line);
    return XMQ_OK;
}

XMQStatus do_attr_value_quote(XMQParseState*state,
                         size_t line,
                         size_t col,
                         const char *start,
                         const char *stop,
                         const char *suffix)
{
    if (state->declaring_xmlns)
    {
        char *trimmed = NULL;
        if (state->no_trim_quotes)
        {
            trimmed = strndup(start, stop-start);
            if (!trimmed) return XMQ_ERROR_OOM;
        }
        else
        {
            XMQReturnString rs = xmq_un_quote(start, stop, true, true);
            if (rs.status != XMQ_OK) return rs.status;
            trimmed = rs.string;
        }
        // Note: declaring_xmlns_namespace may be NULL if the declaration
        // happened on an element without a node, eg a processing instruction.
        if (state->declaring_xmlns_namespace != NULL)
        {
            update_namespace_href(state, (XmlNs*)state->declaring_xmlns_namespace, trimmed, NULL);
        }
        state->declaring_xmlns = false;
        state->declaring_xmlns_namespace = NULL;
        free(trimmed);
        return XMQ_OK;
    }
    XMQReturnXMLNode rn = create_quote(state, line, col, start, stop, suffix, (XMQNode*)state->element_last);
    return rn.status;
}

XMQStatus do_attr_value_entity(XMQParseState *state,
                          size_t line,
                          size_t col,
                          const char *start,
                          const char *stop,
                          const char *suffix)
{
    create_entity(state, line, col, start, stop, suffix, (XMQNode*)state->element_last);
    return XMQ_OK;
}

XMQStatus do_attr_value_compound_quote(XMQParseState *state,
                                  size_t line,
                                  size_t col,
                                  const char *start,
                                  const char *stop,
                                  const char *suffix)
{
    XMQReturnXMLNode rn = create_quote(state, line, col, start, stop, suffix, (XMQNode*)state->element_stack->top->data);
    state->element_last = rn.node;
    return rn.status;
}

XMQStatus do_attr_value_compound_entity(XMQParseState *state,
                                             size_t line,
                                             size_t col,
                                             const char *start,
                                             const char *stop,
                                             const char *suffix)
{
    state->element_last = create_entity(state, line, col, start, stop, suffix, (XMQNode*)state->element_stack->top->data);
    return XMQ_OK;
}

/** The node that gets the new children: the top of the element stack, or the document (or its
    implicit root) when the top is not a node, eg in the body of a processing instruction ?a { b }. */
XMQNode *parent_node(XMQParseState *state)
{
    XMQNode *parent = (XMQNode*)state->element_stack->top->data;
    return parent ? parent : (XMQNode*)state->element_stack->bottom->data;
}

/** Create the root of the document, if there is none, before its first content is added. This
    is first itself, or with --root=NAME a new element, unless first has this name. The content
    is an element, or a quote or an entity for which first is NULL. A comment, a pi or a doctype
    before it stays outside of the implicit root. */
void create_root(XMQParseState *state, XMQNode *first, size_t line)
{
    if (state->root_created) return;
    XMQNode *root = first;
    if (state->implicit_root && (!first || strcmp(xml_node_name(first), state->implicit_root)))
    {
        root = xml_node_new_element(state->doq->dom_, state->implicit_root, NULL);
        set_line(root, line);
        // From now on it gets the nodes that would be added to the document.
        state->element_stack->bottom->data = root;
    }
    if (!root) return;
    xml_dom_set_root_element(state->doq->dom_, root);
    state->doq->root_ = root;
    state->root_created = true;
}

XMQStatus create_node(XMQParseState *state, size_t line, const char *start, const char *stop)
{
    size_t len = stop-start;
    char *name = strndup(start, len);
    if (!name) return XMQ_ERROR_OOM;

    if (!strcmp(name, "!DOCTYPE"))
    {
        state->parsing_doctype = true;
    }
    else if (name[0] == '?')
    {
        state->parsing_pi = true;
        free((char*)state->pi_name); // A pi inside a pi without content, eg ?a?b
        state->pi_name = strdup(name+1); // Drop the ?
        if (!state->pi_name)
        {
            free(name);
            return XMQ_ERROR_OOM;
        }
    }
    else
    {
        XMQNode *new_node = xml_node_new_element(state->doq->dom_, name, NULL);
        set_line(new_node, line);
        create_root(state, new_node, line);
        XMQNode *parent = parent_node(state);
        xml_node_add_child(parent, new_node);

        if (state->element_namespace)
        {
            // Have a namespace before the element name, eg abc:work
            XmlNs *ns = find_ns(new_node, state->element_namespace);
            if (!ns && !strcmp(state->element_namespace, "xml")) ns = xml_ns_lookup_prefix(new_node, "xml");
            if (!ns)
            {
                // The namespaces does not yet exist. Lets hope it will be declared
                // inside the attributes of this node. Use a temporary href for now.
                ns = xml_ns_declare(new_node, state->element_namespace, NULL);
                debug("xmq=", "created namespace prefix=%s in element %s", state->element_namespace, name);
            }
            debug("xmq=", "setting namespace prefix=%s for element %s", state->element_namespace, name);
            xml_node_set_ns(new_node, ns);
            free(state->element_namespace);
            state->element_namespace = NULL;
        }
        else
        {
            xml_node_set_ns(new_node, default_namespace(parent));
        }

        state->element_last = new_node;
    }

    free(name);
    return XMQ_OK;
}

XMQStatus do_element_ns(XMQParseState *state,
                   size_t line,
                   size_t col,
                   const char *start,
                   const char *stop,
                   const char *suffix)
{
    char *ns = strndup(start, stop-start);
    state->element_namespace = ns;
    return XMQ_OK;
}

XMQStatus do_ns_colon(XMQParseState *state,
                 size_t line,
                 size_t col,
                 const char *start,
                 const char *stop,
                 const char *suffix)
{
    return XMQ_OK;
}

XMQStatus do_embedded_xml(XMQParseState *state,
                          size_t line,
                          size_t col,
                          const char *start,
                          const char *stop,
                          const char *suffix)
{
    // parse_xmq_embedded_xml has already added the nodes of the fragment.
    return XMQ_OK;
}

XMQStatus do_element_name(XMQParseState *state,
                     size_t line,
                     size_t col,
                     const char *start,
                     const char *stop,
                     const char *suffix)
{
    create_node(state, line, start, stop);
    return XMQ_OK;
}

XMQStatus do_element_key(XMQParseState *state,
                    size_t line,
                    size_t col,
                    const char *start,
                    const char *stop,
                    const char *suffix)
{
    return create_node(state, line, start, stop);
}

XMQStatus do_equals(XMQParseState *state,
               size_t line,
               size_t col,
               const char *start,
               const char *stop,
               const char *suffix)
{
    return XMQ_OK;
}

XMQStatus do_brace_left(XMQParseState *state,
                   size_t line,
                   size_t col,
                   const char *start,
                   const char *stop,
                   const char *suffix)
{
    stack_push(state->element_stack, state->element_last);
    // The document is at the bottom of the stack, then one entry per nesting level.
    if (state->element_stack->size > XMQ_MAX_NESTING_DEPTH + 1)
    {
        state->error_nr = XMQ_ERROR_TOO_DEEP;
        longjmp(state->error_handler, 1);
    }
    return XMQ_OK;
}

XMQStatus do_brace_right(XMQParseState *state,
                    size_t line,
                    size_t col,
                    const char *start,
                    const char *stop,
                    const char *suffix)
{
    state->element_last = stack_pop(state->element_stack);
    return XMQ_OK;
}

XMQStatus do_apar_left(XMQParseState *state,
                 size_t line,
                 size_t col,
                 const char *start,
                 const char *stop,
                 const char *suffix)
{
    stack_push(state->element_stack, state->element_last);
    return XMQ_OK;
}

XMQStatus do_apar_right(XMQParseState *state,
                  size_t line,
                  size_t col,
                  const char *start,
                  const char *stop,
                  const char *suffix)
{
    end_valueless_ns_declaration(state);
    state->element_last = stack_pop(state->element_stack);
    return XMQ_OK;
}

XMQStatus do_cpar_left(XMQParseState *state,
                  size_t line,
                  size_t col,
                  const char *start,
                  const char *stop,
                  const char *suffix)
{
    // A pi and a doctype have no node yet, their parts are collected as text.
    if (state->parsing_pi || state->parsing_doctype) state->compound_text = new_membuffer();
    stack_push(state->element_stack, state->element_last);
    return XMQ_OK;
}

XMQStatus do_cpar_right(XMQParseState *state,
                        size_t line,
                        size_t col,
                        const char *start,
                        const char *stop,
                        const char *suffix)
{
    state->element_last = stack_pop(state->element_stack);
    if (state->compound_text)
    {
        membuffer_append_null(state->compound_text);
        const char *text = state->compound_text->buffer_;
        if (state->parsing_pi) finish_pi(state, line, text, text+strlen(text));
        else finish_doctype(state, text);
        free_membuffer_and_free_content(state->compound_text);
        state->compound_text = NULL;
        if (state->error_nr) longjmp(state->error_handler, 1);
    }
    return XMQ_OK;
}

void xmq_setup_parse_callbacks(XMQParseCallbacks *callbacks)
{
    if (!callbacks) return;
    memset(callbacks, 0, sizeof(*callbacks));

#define X(TYPE) callbacks->handle_##TYPE = do_##TYPE;
LIST_OF_XMQ_TOKENS
#undef X

    callbacks->magic_cookie = MAGIC_COOKIE;
}

void copy_quote_settings_from_output_settings(XMQQuoteSettings *qs, XMQOutputSettings *os)
{
    qs->indentation_space = os->indentation_space;
    qs->explicit_space = os->explicit_space;
    qs->explicit_nl = os->explicit_nl;
    qs->prefix_line = os->prefix_line;
    qs->postfix_line = os->prefix_line;
    qs->compact = os->compact;
    qs->allow_json_quotes = os->allow_json_quotes;
}

/** True if the subtree has an entity reference that is not a character reference. */
static bool xmq_c14n_has_entity_refs(XMQNode *node)
{
    if (xml_node_kind(node) == XML_DOM_ENTITY_REF)
    {
        const char *name = xml_node_name(node);
        if (!name || name[0] != '#') return true;
    }
    if (xml_node_kind(node) == XML_DOM_DTD) return false;
    if (xml_node_kind(node) == XML_DOM_ELEMENT)
    {
        for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
        {
            if (xmq_c14n_has_entity_refs(xml_attr_node(a))) return true;
        }
    }
    for (XMQNode *c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (xmq_c14n_has_entity_refs(c)) return true;
    }
    return false;
}

/** Add the attributes defaulted in the dtd to the elements below node, as the parser does with
    dtd_attr (libxml2 XML_PARSE_DTDATTR): canonical xml includes them. */
static void xmq_c14n_add_dtd_defaults(XMQNode *dtd, XMQNode *node)
{
    if (xml_node_kind(node) == XML_DOM_ELEMENT)
    {
        const XmlNs *ens = xml_node_ns(node);
        const char *eprefix = ens ? xml_ns_prefix(ens) : NULL;
        size_t elen = (eprefix ? strlen(eprefix) + 1 : 0) + strlen(xml_node_name(node));
        for (XMQNode *d = xml_node_first_child(dtd); d; d = xml_node_next(d))
        {
            if (xml_node_kind(d) != XML_DOM_ATTRIBUTE_DECL) continue;
            const char *value = xml_decl_default_value(d);
            const char *text = xml_node_content(d);
            const char *attr = xml_node_name(d);
            if (!value || !text || !attr || strncmp(text, "<!ATTLIST ", 10)) continue;
            // The text is <!ATTLIST element attr ..., compare the element qname.
            const char *el = text + 10;
            if (strlen(el) <= elen || el[elen] != ' ') continue;
            if (eprefix)
            {
                size_t pl = strlen(eprefix);
                if (strncmp(el, eprefix, pl) || el[pl] != ':' || strncmp(el + pl + 1, xml_node_name(node), elen - pl - 1)) continue;
            }
            else if (strncmp(el, xml_node_name(node), elen)) continue;
            if (!strcmp(attr, "xmlns") || !strncmp(attr, "xmlns:", 6)) continue;
            const char *colon = strchr(attr, ':');
            const char *local = colon ? colon + 1 : attr;
            XmlNs *ans = NULL;
            if (colon)
            {
                char *apfx = strndup(attr, (size_t)(colon - attr));
                ans = xml_ns_lookup_prefix(node, apfx);
                free(apfx);
            }
            if (xml_node_get_attr(node, local, ans ? xml_ns_uri(ans) : NULL)) continue;
            XMQAttr *a = xml_node_append_attr(node, local, ans, NULL);
            xml_node_append_child(xml_attr_node(a), xml_node_new_text(xml_node_dom(node), value));
        }
    }
    for (XMQNode *c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) xmq_c14n_add_dtd_defaults(dtd, c);
    }
}

static void xmq_c14n_set_error(XMQDoc *doq, const char *msg)
{
    size_t n = strlen(msg);
    doq->errno_ = XMQ_ERROR_C14N;
    free((void*)doq->error_);
    doq->error_ = build_error_message("xmq: c14n: %s%s", msg, (n > 0 && msg[n-1] == '\n') ? "" : "\n");
}

/** Print the canonical xml of xmqSetCanonical. */
static void xmq_print_xml_c14n(XMQDoc *doq, XMQOutputSettings *os)
{
    XmlDom *dom = doq->dom_;
    XmlDom *copy = NULL;
    if (xml_dom_dtd(dom) || xmq_c14n_has_entity_refs(xml_dom_document(dom)))
    {
        // Expand the entities and add the dtd default attributes in a copy, printing does not
        // change the document.
        copy = xml_dom_new();
        for (XMQNode *c = xml_node_first_child(xml_dom_document(dom)); c; c = xml_node_next(c))
        {
            xml_add_root_child(copy, xml_node_copy(copy, c, true));
        }
        XmlParseSettings settings;
        xml_parse_settings_default(&settings);
        settings.source_name = doq->source_name_;
        settings.no_cdata = true;
        XmlParseError error;
        memset(&error, 0, sizeof(error));
        if (!xml_expand_entities(copy, NULL, NULL, doq->original_size_, &settings, &error))
        {
            xmq_c14n_set_error(doq, error.short_message ? error.short_message : "entity expansion failed");
            xml_parse_error_free(&error);
            xml_dom_free(copy);
            return;
        }
        xml_parse_error_free(&error);
        if (xml_dom_dtd(copy))
        {
            for (XMQNode *c = xml_node_first_child(xml_dom_document(copy)); c; c = xml_node_next(c))
            {
                if (xml_node_kind(c) == XML_DOM_ELEMENT) xmq_c14n_add_dtd_defaults(xml_dom_dtd(copy), c);
            }
        }
        dom = copy;
    }

    // The inclusive prefixes, separated by spaces or commas.
    char *prefixes = os->c14n_inclusive_prefixes ? strdup(os->c14n_inclusive_prefixes) : NULL;
    const char **list = NULL;
    if (prefixes)
    {
        size_t n = 0;
        list = (const char**)calloc(strlen(prefixes) + 2, sizeof(char*));
        for (char *tok = strtok(prefixes, " ,"); tok; tok = strtok(NULL, " ,")) list[n++] = tok;
        list[n] = NULL;
    }

    int mode = XML_C14N_MODE_1_0;
    if (os->c14n_mode == XMQ_C14N_EXCLUSIVE_1_0) mode = XML_C14N_MODE_EXCLUSIVE_1_0;
    else if (os->c14n_mode == XMQ_C14N_1_1) mode = XML_C14N_MODE_1_1;

    char *out = NULL;
    char *error = NULL;
    int size = xml_c14n_doc_dump_memory(dom, NULL, mode, list, os->c14n_with_comments, &out, &error);
    if (size < 0)
    {
        xmq_c14n_set_error(doq, error ? error : "failed");
    }
    else if (size > 0 && os->content.write)
    {
        os->content.write(os->content.writer_state, out, out + size);
    }
    free(out);
    free(error);
    free((void*)list);
    free(prefixes);
    if (copy) xml_dom_free(copy);
}

void xmq_print_xml(XMQDoc *doq, XMQOutputSettings *output_settings)
{
    xmq_fixup_html_before_writeout(doq);

    if (output_settings->c14n_mode != XMQ_C14N_NONE)
    {
        xmq_print_xml_c14n(doq, output_settings);
        return;
    }

    size_t size = 0;
    char *buffer = xml_save_doc(doq->dom_, "utf-8", false, output_settings->add_decl, &size);

    // Through the content writer, so the output goes to memory, a file or stdout.
    if (size > 0 && output_settings->content.write) output_settings->content.write(output_settings->content.writer_state, buffer, buffer + size);
    free(buffer);

    debug("xmq=", "xmq_print_xml wrote %zu bytes", size);
}

void xmq_print_html(XMQDoc *doq, XMQOutputSettings *output_settings)
{
#ifdef XMQ_NO_HTML
    (void)output_settings;
    xmq_set_doc_error_excluded(doq, "html", "XMQ_NO_HTML");
    return;
#endif
    xmq_fixup_html_before_writeout(doq);
    char *buffer = xml_html_save_doc(doq->dom_, true, NULL);
    size_t size = strlen(buffer);
    if (size > 0 && output_settings->content.write) output_settings->content.write(output_settings->content.writer_state, buffer, buffer + size);
    free(buffer);
    debug("xmq=", "xmq_print_html wrote %zu bytes", size);
}

/** Mark a document with the error of a feature excluded from the build (eg XMQ_NO_JSON).
    Always returns false, the result of a parse that failed. */
bool xmq_set_doc_error_excluded(XMQDoc *doq, const char *what, const char *define)
{
    if (!doq) return false;
    char buf[256];
    snprintf(buf, sizeof(buf), "xmq: %s was excluded when xmq was built (%s)\n", what, define);
    free((void*)doq->error_);
    doq->error_ = strdup(buf);
    doq->errno_ = XMQ_ERROR_EXCLUDED_FROM_BUILD;
    return false;
}

void xmq_print_json(XMQDoc *doq, XMQOutputSettings *os)
{
#ifdef XMQ_NO_JSON
    (void)os;
    xmq_set_doc_error_excluded(doq, "json", "XMQ_NO_JSON");
}
#else
    if (doq == NULL || doq->dom_ == NULL) return;
    xmq_fixup_json_before_writeout(doq);

    void *first = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !first) return;
    void *last = xml_node_last_child(xml_dom_document(doq->dom_));

    XMQPrintState ps = {};
    ps.pre_nodes = stack_create();
    ps.post_nodes = stack_create();
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;
    ps.doq = doq;
    if (os->compact) os->escape_newlines = true;
    ps.output_settings = os;
    assert(os->content.write);

    // Find any leading (doctype/comments) and ending (comments) nodes and store in pre_nodes and post_nodes inside ps.
    // Adjust the first and last pointer.
    collect_leading_ending_comments_doctype(&ps, (XMQNode**)&first, (XMQNode**)&last);
    json_print_object_nodes(&ps, NULL, (XMQNode*)first, (XMQNode*)last);
    if (os->final_newline) write(writer_state, "\n", NULL);

    stack_free(ps.pre_nodes);
    stack_free(ps.post_nodes);
}
#endif // XMQ_NO_JSON

void text_print_node(XMQPrintState *ps, XMQNode *node)
{
    XMQOutputSettings *output_settings = ps->output_settings;
    XMQWrite write = output_settings->content.write;
    void *writer_state = output_settings->content.writer_state;

    if (is_content_node(node))
    {
        const char *content = xml_element_content(node);
        write(writer_state, content, NULL);
    }
    else if (is_entity_node(node))
    {
        const char *name = xml_element_name(node);
        write(writer_state, "<ENTITY>", NULL);
        write(writer_state, name, NULL);
    }
    else if (is_element_node(node))
    {
        text_print_nodes(ps, xml_node_first_child(node));
    }
}

void text_print_nodes(XMQPrintState *ps, XMQNode *from)
{
    XMQNode *i = from;

    while (i)
    {
        text_print_node(ps, i);
        i = xml_next_sibling(i);
    }
}

void xmq_print_text(XMQDoc *doq, XMQOutputSettings *os)
{
    void *first = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !first) return;

    XMQPrintState ps = {};
    ps.doq = doq;
    ps.output_settings = os;

    text_print_nodes(&ps, (XMQNode*)first);
}

void cline_print_xpath(XMQPrintState *ps, XMQNode *node)
{
    XMQOutputSettings *output_settings = ps->output_settings;
    XMQWrite write = output_settings->content.write;
    void *writer_state = output_settings->content.writer_state;

    if (!node || xml_node_kind(node) == XML_DOM_DOCUMENT) return;
    if (xml_node_parent(node))
    {
        cline_print_xpath(ps, xml_node_parent(node));
        write(writer_state, "/", NULL);
    }
    write(writer_state, xml_element_name(node), NULL);
}

void cline_print_node(XMQPrintState *ps, XMQNode *node)
{
    XMQOutputSettings *output_settings = ps->output_settings;
    XMQWrite write = output_settings->content.write;
    void *writer_state = output_settings->content.writer_state;

    // Skip the dtd and entity references: the children of an entity reference
    // is its declaration, which can refer back to it (infinite recursion).
    if (xml_node_kind(node) == XML_DOM_DTD || is_entity_node(node)) return;

    if (has_attributes(node))
    {
        cline_print_attributes(ps, node);
    }
    if (is_content_node(node))
    {
        cline_print_xpath(ps, xml_node_parent(node));
        write(writer_state, "=", NULL);
        const char *content = xml_element_content(node);
        XMQReturnString rs = xmq_quote_as_c(content, NULL, false);
        assert(rs.status == XMQ_OK);
        char *q = rs.string;
        write(writer_state, "\"", NULL);
        write(writer_state, q, NULL);
        write(writer_state, "\"", NULL);
        free(q);
        write(writer_state, "\n", NULL);
    }
    else if (xml_node_first_child(node))
    {
        cline_print_nodes(ps, xml_node_first_child(node));
    }
    else if (is_element_node(node))
    {
        cline_print_xpath(ps, node);
        write(writer_state, "=\"\"\n", NULL);
    }
    else if (is_entity_node(node))
    {
    }
}

void cline_print_nodes(XMQPrintState *ps, XMQNode *from)
{
    XMQNode *i = from;

    while (i)
    {
        cline_print_node(ps, i);
        i = xml_next_sibling(i);
    }
}

void cline_print_attributes(XMQPrintState *ps, XMQNode *node)
{
    XMQAttr *i = xml_first_attribute(node);

    while (i)
    {
        cline_print_attr(ps, i);
        i = xml_next_attribute(i);
    }
}

void cline_print_attr(XMQPrintState *ps, XMQAttr *a)
{
    cline_print_xpath(ps, xml_attr_owner(a));

    const char *key;
    const char *prefix;
    size_t total_u_len;
    attr_strlen_name_prefix(a, &key, &prefix, &total_u_len);

    print_utf8(ps, COLOR_none, 1, "/@", NULL);
    if (prefix)
    {
        print_utf8(ps, COLOR_none, 2, prefix, NULL, ":", NULL);
    }
    print_utf8(ps, COLOR_none, 2, key, NULL, "=", NULL);

    if (xml_node_first_child(xml_attr_node(a)) != NULL)
    {
        char *value = xml_node_string_value(xml_attr_node(a));
        XMQReturnString rs = xmq_quote_as_c(value, NULL, true);
        assert(rs.status == XMQ_OK);
        char *quoted_value = rs.string;
        print_utf8(ps, COLOR_none, 1, quoted_value, NULL);
        free(quoted_value);
        free(value);
    }
    else
    {
        print_utf8(ps, COLOR_none, 1, "\"\"", NULL);
    }

    print_utf8(ps, COLOR_none, 1, "\n", NULL);
}

void xmq_print_clines(XMQDoc *doq, XMQOutputSettings *os)
{
    void *first = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !first) return;

    XMQPrintState ps = {};
    ps.doq = doq;
    ps.output_settings = os;

    cline_print_nodes(&ps, (XMQNode*)first);
}

void xmq_print_xmq(XMQDoc *doq, XMQOutputSettings *os)
{
#ifdef XMQ_NO_XMQ_PRINTING
    (void)os;
    xmq_set_doc_error_excluded(doq, "printing xmq", "XMQ_NO_XMQ_PRINTING");
}
#else
    if (doq == NULL || doq->dom_ == NULL) return;
    void *first = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !first) return;
    void *last = xml_node_last_child(xml_dom_document(doq->dom_));

    XMQPrintState ps = {};
    ps.doq = doq;
    if (os->compact) os->escape_newlines = true;
    ps.output_settings = os;
    assert(os->content.write);

    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;
    XMQTheme *theme = os->theme;

    if (theme->document.pre) write(writer_state, theme->document.pre, NULL);
    if (theme->header.pre) write(writer_state, theme->header.pre, NULL);
    if (theme->style.pre) write(writer_state, theme->style.pre, NULL);
    if (theme->header.post) write(writer_state, theme->header.post, NULL);
    if (theme->body.pre) write(writer_state, theme->body.pre, NULL);

    if (theme->content.pre) write(writer_state, theme->content.pre, NULL);
    print_nodes(&ps, (XMQNode*)first, (XMQNode*)last, 0);
    if (theme->content.post) write(writer_state, theme->content.post, NULL);

    if (theme->body.post) write(writer_state, theme->body.post, NULL);
    if (theme->document.post) write(writer_state, theme->document.post, NULL);

    if (os->final_newline) write(writer_state, "\n", NULL);
}
#endif // XMQ_NO_XMQ_PRINTING

static void xmq_print_dispatch(XMQDoc *doq, XMQOutputSettings *output_settings);

void xmqPrint(XMQDoc *doq, XMQOutputSettings *output_settings)
{
    if (output_settings->output_file)
    {
        // xmqSetupPrintFile: each print creates the file, writes it and closes it.
        output_settings->output_fp = fopen(output_settings->output_file, "wb");
        if (!output_settings->output_fp)
        {
            char *msg = (char*)build_error_message("xmq: %s: cannot open for writing\n", output_settings->output_file);
            fputs(msg, stderr);
            if (doq)
            {
                free((void*)doq->error_);
                doq->error_ = msg;
                doq->errno_ = XMQ_ERROR_CANNOT_WRITE_FILE;
            }
            else free(msg);
            return;
        }
        xmq_print_dispatch(doq, output_settings);
        fclose(output_settings->output_fp);
        output_settings->output_fp = NULL;
        return;
    }
    xmq_print_dispatch(doq, output_settings);
}

static void xmq_print_dispatch(XMQDoc *doq, XMQOutputSettings *output_settings)
{
    if (output_settings->output_format == XMQ_CONTENT_XML)
    {
        xmq_print_xml(doq, output_settings);
    }
    else if (output_settings->output_format == XMQ_CONTENT_HTML)
    {
        xmq_print_html(doq, output_settings);
    }
    else if (output_settings->output_format == XMQ_CONTENT_JSON)
    {
        xmq_print_json(doq, output_settings);
    }
    else if (output_settings->output_format == XMQ_CONTENT_YAML)
    {
#ifdef XMQ_NO_YAML
        xmq_set_doc_error_excluded(doq, "yaml", "XMQ_NO_YAML");
#else
        xmq_print_yaml(doq, output_settings);
#endif
    }
    else if (output_settings->output_format == XMQ_CONTENT_TEXT)
    {
        xmq_print_text(doq, output_settings);
    }
    else if (output_settings->output_format == XMQ_CONTENT_CLINES)
    {
        xmq_print_clines(doq, output_settings);
    }
    else
    {
        xmq_print_xmq(doq, output_settings);
    }

    if (output_settings->output_buffer &&
        output_settings->output_buffer_start &&
        output_settings->output_buffer_stop)
    {
        membuffer_append_null(output_settings->output_buffer);
        size_t size = membuffer_used(output_settings->output_buffer);
        char *buffer = free_membuffer_but_return_trimmed_content(output_settings->output_buffer);
        output_settings->output_buffer = NULL; // Handed over to the caller.
        if (output_settings->content.write == write_print_memory) output_settings->content.writer_state = NULL;
        if (output_settings->error.write == write_print_memory) output_settings->error.writer_state = NULL;
        *output_settings->output_buffer_start = buffer;
        // The output is NUL terminated, stop points to the NUL (not after it).
        *output_settings->output_buffer_stop = buffer+size-1;
    }
}

void xmqAnnotateOffsets(XMQDoc *doq, const char *attribute_name, const char *ns)
{
#ifdef XMQ_NO_XMQ_PRINTING
    (void)attribute_name; (void)ns;
    xmq_set_doc_error_excluded(doq, "printing xmq", "XMQ_NO_XMQ_PRINTING");
#else
    annotate_offsets(doq->dom_, attribute_name, ns);
#endif
}

// Use an internal bit for signaling comment trimming.
#define TRIM_COMMENT 65536
// Use an internal bit for signaling treating tabs as part of incidental indentation.
#define TRIM_TABS    65536*2

void trim_text_node(XMQNode *node, int flags)
{
    // If node has whitespace preserve set, then do not trim.
    //if (xmlNodeGetSpacePreserve (node)) return;

    const char *content = xml_element_content(node);
    // We remove any all whitespace node.
    // This ought to have been removed with XML_NOBLANKS alas that does not always happen.
    // Perhaps because libxml thinks that some of these are signficant whitespace.
    //
    // However we cannot really figure out exactly what is significant and what is not from
    // the default trimming. We will over-trim when going from html to htmq unless
    // --trim=none is used.
    if (is_all_xml_whitespace(content))
    {
        xml_node_free(node);
        return;
    }
    // This is not entirely whitespace, now use the xmq_un_quote function to remove any incidental indentation.
    // Use indent==0 and space==0 to indicate to the unquote function to assume the the first line indent
    // is the same as the second line indent! This is necessary to gracefully handle all the possible xml indentations.
    const char *start = content;
    const char *stop = start+strlen(start);

    if (flags & TRIM_COMMENT)
    {
        // For comments we always remove leading and ending spaces.
        while (start < stop && *start == ' ') start++;
        while (stop > start && *(stop-1) == ' ') stop--;
    }

    XMQReturnString rs = xmq_un_quote(start, stop, false, false);
    assert(rs.status == XMQ_OK);
    char *trimmed = rs.string;
    if (trimmed[0] == 0)
    {
        xml_node_free(node);
        free(trimmed);
        return;
    }
    xml_node_set_content(node, trimmed);
    free(trimmed);
}

void trim_node(XMQNode *node, int flags)
{
    debug("xmq=", "trim %s", xml_element_type_to_string(xml_node_kind(node)));

    if (is_content_node(node))
    {
        trim_text_node(node, flags);
        return;
    }

    if (is_comment_node(node))
    {
        trim_text_node(node, flags | TRIM_COMMENT);
        return;
    }

    // Do not recurse into these
    if (xml_node_kind(node) == XML_DOM_ENTITY_DECL) return;

    XMQNode* i = xml_first_child(node);
    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in trim.
        trim_node(i, flags);
        i = next;
    }
}

void xmqTrimWhitespace(XMQDoc *doq, int flags)
{
    XMQNode *i = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !i) return;

    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in trim.
        trim_node(i, flags);
        i = next;
    }
}

/*
XMQNode *merge_surrounding_text_nodes(XMQNode *node)
{
    const char *val = (const char *)node->name;
    // Not a hex entity.
    if (val[0] != '#' || val[1] != 'x') return node->next;

    debug("xmq=", "merge hex %s chars %s", val, xml_element_type_to_string(node->type));

    UTF8Char uni;
    int uc = strtol(val+2, NULL, 16);
    size_t len = encode_utf8(uc, &uni);
    char buf[MAX_NUM_UTF8_BYTES+1]; // One utf8 char, len <= 4.
    memcpy(buf, uni.bytes, len);
    buf[len] = 0;

    XMQNode* prev = node->prev;
    XMQNode* next = node->next;
    if (prev && prev->type == XML_TEXT_NODE)
    {
        xmlNodeAddContentLen(prev, (char*)buf, len);
        xmlUnlinkNode(node);
        xmlFreeNode(node);
        debug("xmq=", "merge left");
    }
    if (next && next->type == XML_TEXT_NODE)
    {
        xmlNodeAddContent(prev, next->content);
        XMQNode *n = next->next;
        xmlUnlinkNode(next);
        xmlFreeNode(next);
        next = n;
        debug("xmq=", "merge right");
    }

    return next;
}

XMQNode *merge_hex_chars_node(XMQNode *node)
{
    if (node->type == XML_ENTITY_REF_NODE)
    {
        return merge_surrounding_text_nodes(node);
    }

    // Do not recurse into these
    if (node->type == XML_ENTITY_DECL) return node->next;

    XMQNode* i = xml_first_child(node);
    while (i)
    {
        i = merge_hex_chars_node(i);
    }
    return node->next;
}

void xmqMergeHexCharEntities(XMQDoc *doq)
{
    XMQNode *i = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !i) return;

    while (i)
    {
        i = merge_hex_chars_node(i);
    }
}
*/

char *escape_xml_comment(const char *comment)
{
    // The escape char is ␐ which is utf8 0xe2 0x90 0x90
    size_t escapes = 0;
    const char *i = comment;
    for (; *i; ++i)
    {
        if (*i == '-' && ( *(i+1) == '-' ||
                           (*(const unsigned char*)(i+1) == 0xe2 &&
                            *(const unsigned char*)(i+2) == 0x90 &&
                            *(const unsigned char*)(i+3) == 0x90)))
        {
            escapes++;
        }
    }

    // If no escapes are needed, return NULL.
    if (!escapes) return NULL;

    size_t len = i-comment;
    size_t new_len = len+escapes*3+1;
    char *tmp = (char*)malloc(new_len);

    i = comment;
    char *j = tmp;
    for (; *i; ++i)
    {
        *j++ = *i;
        if (*i == '-' && ( *(i+1) == '-' ||
                           (*(const unsigned char*)(i+1) == 0xe2 &&
                            *(const unsigned char*)(i+2) == 0x90 &&
                            *(const unsigned char*)(i+3) == 0x90)))
        {
            *j++ = 0xe2;
            *j++ = 0x90;
            *j++ = 0x90;
        }
    }
    *j = 0;

    assert( (size_t)((j-tmp)+1) == new_len);
    return tmp;
}

char *unescape_xml_comment(const char *comment)
{
    // The escape char is ␐ which is utf8 0xe2 0x90 0x90
    size_t escapes = 0;
    const char *i = comment;

    for (; *i; ++i)
    {
        if (*i == '-' && (*(const unsigned char*)(i+1) == 0xe2 &&
                          *(const unsigned char*)(i+2) == 0x90 &&
                          *(const unsigned char*)(i+3) == 0x90))
        {
            escapes++;
        }
    }

    // If no escapes need to be removed, then return NULL.
    if (!escapes) return NULL;

    size_t len = i-comment;
    char *tmp = (char*)malloc(len+1);

    i = comment;
    char *j = tmp;
    for (; *i; ++i)
    {
        *j++ = *i;
        if (*i == '-' && (*(const unsigned char*)(i+1) == 0xe2 &&
                          *(const unsigned char*)(i+2) == 0x90 &&
                          *(const unsigned char*)(i+3) == 0x90))
        {
            // Skip the dle quote character.
            i += 3;
        }
    }
    *j++ = 0;

    size_t new_len = j-tmp;
    tmp = (char*)realloc(tmp, new_len);

    return tmp;
}

void fixup_html(XMQDoc *doq, XMQNode *node, bool inside_cdata_declared)
{
    if (xml_node_kind(node) == XML_DOM_COMMENT)
    {
        // When writing an xml comment we must replace --- with -␐-␐-.
        // An already existing -␐- is replaced with -␐␐- etc.
        char *new_content = escape_xml_comment(xml_node_content(node));
        if (new_content)
        {
            // Oups, the content contains -- which must be quoted as -␐-␐
            // Likewise, if the content contains -␐-␐ it will be quoted as -␐␐-␐␐
            xml_node_set_content(node, new_content);
            free(new_content);
        }
        return;
    }
    else if (xml_node_kind(node) == XML_DOM_CDATA)
    {
        // When the html is loaded by the libxml2 parser it creates a cdata
        // node instead of a text node for the style content.
        // If this is allowed to be printed as is, then this creates broken html.
        // I.e. <style><![CDATA[h1{color:red;}]]></style>
        // But we want: <style>h1{color:red;}</style>
        // Workaround until I understand the proper fix, just make it a text node.
        XMQNode *text = xml_node_new_text(doq->dom_, xml_node_content(node));
        xml_node_replace(node, text);
        xml_node_free(node);
        return;
    }
    else if (is_entity_node(node) && inside_cdata_declared)
    {
        // A character reference becomes its character, an entity reference is dropped.
        char *new_content = xml_node_string_value(node);
        XMQNode *new_node = xml_node_new_text(doq->dom_, new_content);
        free(new_content);
        xml_node_replace(node, new_node);
        xml_node_free(node);
        return;
    }

    // Do not descend into the dtd or into entity references: the children of an
    // entity reference is its declaration, which can refer back to it.
    if (xml_node_kind(node) == XML_DOM_DTD || xml_node_kind(node) == XML_DOM_ENTITY_REF) return;

    XMQNode *i = xml_first_child(node);
    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in trim.

        bool r = inside_cdata_declared;

        if (xml_node_name(i) &&
            (!strcasecmp(xml_node_name(i), "style") ||
             !strcasecmp(xml_node_name(i), "script")))
        {
            // The html style and script nodes are declared as cdata nodes.
            // The &#10; will not be decoded, instead remain as is a ruin the style.
            // Since htmq does not care about this distinction, we have to remove any
            // quoting specified in the htmq before entering the cdata declared node.
            r = true;
        }

        fixup_html(doq, i, r);
        i = next;
    }
}

void xmq_fixup_html_before_writeout(XMQDoc *doq)
{
    XMQNode *i = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !i) return;

    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in fixup_html.
        fixup_html(doq, i, false);
        i = next;
    }
}

char *depths_[64] = {};

const char *indent_depth(int i)
{
    if (i < 0 || i > 63) return "----";
    char *c = depths_[i];
    if (!c)
    {
        c = (char*)malloc(i*4+1);
        memset(c, ' ', i*4);
        c[i*4] = 0;
        depths_[i] = c;
    }
    return c;
}

void free_indent_depths()
{
    for (int i = 0; i < 64; ++i)
    {
        if (depths_[i])
        {
            free(depths_[i]);
            depths_[i] = NULL;
        }
    }
}

const char *xml_element_type_to_string(XmlNodeKind type)
{
    switch (type)
    {
    case XML_DOM_ELEMENT: return "element";
    case XML_DOM_ATTRIBUTE: return "attribute";
    case XML_DOM_TEXT: return "text";
    case XML_DOM_CDATA: return "cdata";
    case XML_DOM_ENTITY_REF: return "entity_ref";
    case XML_DOM_PI: return "pi";
    case XML_DOM_COMMENT: return "comment";
    case XML_DOM_DOCUMENT: return "document";
    case XML_DOM_DTD: return "dtd";
    case XML_DOM_ELEMENT_DECL: return "element_decl";
    case XML_DOM_ATTRIBUTE_DECL: return "attribute_decl";
    case XML_DOM_ENTITY_DECL: return "entity_decl";
    case XML_DOM_NAMESPACE: return "namespace_decl";
    case XML_DOM_NOTATION_DECL: return "notation";
    case XML_DOM_PE_REF: return "pe_ref";
    }
    return "?";
}

void fixup_comments(XMQDoc *doq, XMQNode *node, int depth)
{
    debug("xmq=", "fixup comments %s|%s %s", indent_depth(depth), xml_node_name(node), xml_element_type_to_string(xml_node_kind(node)));
    if (xml_node_kind(node) == XML_DOM_COMMENT)
    {
        // An xml comment containing dle escapes for example: -␐-␐- is replaceed with ---.
        // If multiple dle escapes exists, then for example: -␐␐- is replaced with -␐-.
        char *content_needed_escaping = unescape_xml_comment(xml_node_content(node));
        if (content_needed_escaping)
        {
            if (xmq_debug_enabled_)
            {
                XMQReturnString rs = xmq_quote_as_c(xml_node_content(node), NULL, false);
                assert(rs.status == XMQ_OK);
                char *from = rs.string;
                rs = xmq_quote_as_c(content_needed_escaping, NULL, false);
                assert(rs.status == XMQ_OK);
                char *to = rs.string;
                debug("xmq=", "fix comment \"%s\" to \"%s\"", from, to);
            }

            xml_node_set_content(node, content_needed_escaping);
            free(content_needed_escaping);
        }
        return;
    }

    // Do not recurse into these
    if (xml_node_kind(node) == XML_DOM_ENTITY_DECL) return;

    XMQNode *i = xml_first_child(node);
    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in trim.
        fixup_comments(doq, i, depth+1);
        i = next;
    }
}

void xmq_fixup_comments_after_readin(XMQDoc *doq)
{
    XMQNode *i = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !i) return;

    debug("xmq=", "fixup comments after readin");

    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in fixup_comments.
        fixup_comments(doq, i, 0);
        i = next;
    }
}

const char *xmqDocError(XMQDoc *doq)
{
    // A function that could not allocate the document returns NULL for it.
    if (!doq) return "out of memory";
    return doq->error_;
}

XMQStatus xmqDocErrno(XMQDoc *doq)
{
    if (!doq) return XMQ_ERROR_OOM;
    return (XMQStatus)doq->errno_;
}

void xmqSetStateSourceName(XMQParseState *state, const char *source_name)
{
    if (source_name)
    {
        size_t l = strlen(source_name);
        state->source_name = (char*)malloc(l+1);
        strcpy(state->source_name, source_name);
    }
}

void xmqSetPrintAllParsesIXML(XMQParseState *state, bool all_parses)
{
    state->ixml_all_parses = all_parses;
}

size_t calculate_buffer_size(const char *start, const char *stop, int indent, const char *pre_line, const char *post_line)
{
    size_t pre_n = strlen(pre_line);
    size_t post_n = strlen(post_line);
    const char *o = start;
    for (const char *i = start; i < stop; ++i)
    {
        char c = *i;
        if (c == '\n')
        {
            // Indent the line.
            for (int i=0; i<indent; ++i) o++;
            o--; // Remove the \n
            o += pre_n; // Add any pre line prefixes.
            o += post_n; // Add any post line suffixes (default is 1 for "\n")
        }
        o++;
    }
    return o-start;
}

void copy_and_insert(MemBuffer *mb,
                     const char *start,
                     const char *stop,
                     int num_prefix_spaces,
                     const char *implicit_indentation,
                     const char *explicit_space,
                     const char *newline,
                     const char *prefix_line,
                     const char *postfix_line)
{
    for (const char *i = start; i < stop; ++i)
    {
        char c = *i;
        if (c == '\n')
        {
            membuffer_append_region(mb, postfix_line, NULL);
            membuffer_append_region(mb, newline, NULL);
            membuffer_append_region(mb, prefix_line, NULL);

            // Indent the next line.
            for (int i=0; i<num_prefix_spaces; ++i) membuffer_append_region(mb, implicit_indentation, NULL);
        }
        else if (c == ' ')
        {
            membuffer_append_region(mb, explicit_space, NULL);
        }
        else
        {
            membuffer_append_char(mb, c);
        }
    }
}

char *copy_lines(int num_prefix_spaces,
                 const char *start,
                 const char *stop,
                 int num_quotes,
                 bool use_dqs,
                 bool add_nls,
                 bool add_compound,
                 const char *implicit_indentation,
                 const char *explicit_space,
                 const char *newline,
                 const char *prefix_line,
                 const char *postfix_line)
{
    MemBuffer *mb = new_membuffer();

    const char *short_start = start;
    const char *short_stop = stop;

    if (add_compound)
    {
        membuffer_append(mb, "( ");

        short_start = has_leading_space_nl(start, stop, NULL);
        if (!short_start) short_start = start;
        short_stop = has_ending_nl_space(start, stop, NULL);
        if (!short_stop || short_stop == start) short_stop = stop;

        const char *i = start;

        while (i < short_start)
        {
            membuffer_append_entity(mb, *i);
            i++;
        }
    }

    const char q = use_dqs?'"':'\'';

    for (int i = 0; i < num_quotes; ++i) membuffer_append_char(mb, q);
    membuffer_append_region(mb, prefix_line, NULL);
    if (add_nls)
    {
        membuffer_append_region(mb, postfix_line, NULL);
        membuffer_append_region(mb, newline, NULL);
        membuffer_append_region(mb, prefix_line, NULL);
        for (int i = 0; i < num_prefix_spaces; ++i) membuffer_append_region(mb, implicit_indentation, NULL);
    }
    // Copy content into quote.
    copy_and_insert(mb, short_start, short_stop, num_prefix_spaces, implicit_indentation, explicit_space, newline, prefix_line, postfix_line);
    // Done copying content.

    if (add_nls)
    {
        membuffer_append_region(mb, postfix_line, NULL);
        membuffer_append_region(mb, newline, NULL);
        membuffer_append_region(mb, prefix_line, NULL);
        for (int i = 0; i < num_prefix_spaces; ++i) membuffer_append_region(mb, implicit_indentation, NULL);
    }

    membuffer_append_region(mb, postfix_line, NULL);
    for (int i = 0; i < num_quotes; ++i) membuffer_append_char(mb, q);

    if (add_compound)
    {
        const char *i = short_stop;

        while (i < stop)
        {
            membuffer_append_entity(mb, *i);
            i++;
        }

        membuffer_append(mb, " )");
    }

    membuffer_append_null(mb);

    return free_membuffer_but_return_trimmed_content(mb);
}

size_t line_length(const char *start, const char *stop, int *numq, int *lq, int *eq)
{
    const char *i = start;
    int llq = 0, eeq = 0;
    int num = 0, max = 0;
    // Skip line leading quotes
    const char q = *i;
    assert(q == '\'' || q == '"');
    while (*i == q) { i++; llq++;  }
    const char *lstart = i; // Points to text after leading quotes.
    // Find end of line.
    while (i < stop && *i != '\n') i++;
    const char *eol = i;
    i--;
    while (i > lstart && *i == q) { i--; eeq++; }
    i++;
    const char *lstop = i;
    // Mark endof text inside ending quotes.
    for (i = lstart; i < lstop; ++i)
    {
        if (*i == q)
        {
            num++;
            if (num > max) max = num;
        }
        else
        {
            num = 0;
        }
    }
    *numq = max;
    *lq = llq;
    *eq = eeq;
    assert( (llq+eeq+(lstop-lstart)) == eol-start);
    return lstop-lstart;
}

char *xmq_quote_with_entity_newlines(const char *start, const char *stop, XMQQuoteSettings *settings)
{
    // This code must only be invoked if there is at least one newline inside the to-be quoted text!
    MemBuffer *mb = new_membuffer();

    const char *i = start;
    bool found_nl = false;
    while (i < stop)
    {
        int numq;
        int lq = 0;
        int eq = 0;
        size_t line_len = line_length(i, stop, &numq, &lq, &eq);
        i += lq;
        for (int j = 0; j < lq; ++j) membuffer_append(mb, "&#39;");
        if (line_len > 0)
        {
            if (numq == 0 && (settings->force)) numq = 1; else numq++;
            if (numq == 2) numq++;
            for (int i=0; i<numq; ++i) membuffer_append(mb, "'");
            membuffer_append_region(mb, i, i+line_len);
            for (int i=0; i<numq; ++i) membuffer_append(mb, "'");
        }
        for (int j = 0; j < eq; ++j) membuffer_append(mb, "&#39;");
        i += line_len+eq;
        if (i < stop && *i == '\n')
        {
            if (!found_nl) found_nl = true;
            membuffer_append(mb, "&#10;");
            i++;
        }
    }
    return free_membuffer_but_return_trimmed_content(mb);
}

char *xmq_quote_default(int indent,
                        const char *start,
                        const char *stop,
                        XMQQuoteSettings *settings)
{
    bool add_nls = false;
    bool add_compound = false;
    bool use_double_quotes = false;
    bool prefer_double_quotes = false;
    int numq = count_necessary_quotes(start, stop, &add_nls, &add_compound, prefer_double_quotes, &use_double_quotes);

    if (numq > 0)
    {
        // If nl_begin is true and we have quotes, then we have to forced newline already due to quotes at
        // the beginning or end, therefore we use indent as is, however if
        if (add_nls == false) // then we might have to adjust the indent, or even introduce a nl_begin/nl_end.
        {
            if (indent == -1)
            {
                // Special case, -1 indentation requested this means the quote should be on its own line.
                // then we must insert newlines.
                // Otherwise the indentation will be 1.
                // e.g.
                // |'
                // |alfa beta
                // |gamma delta
                // |'
                add_nls = true;
                indent = 0;
            }
            else
            {
                // We have a nonzero indentation and number of quotes is 1 or 3.
                // Then the actual source indentation will be +1 or +3.
                if (numq < 4)
                {
                    // e.g. quote at 4 will have source at 5.
                    // |    'alfa beta
                    // |     gamma delta'
                    // e.g. quote at 4 will have source at 7.
                    // |    '''alfa beta
                    // |       gamma delta'
                    indent += numq;
                }
                else
                {
                    // More than 3 quotes, then we add newlines.
                    // e.g. quote at 4 will have source at 4.
                    // |    ''''
                    // |    alfa beta '''
                    // |    gamma delta
                    // |    ''''
                    add_nls = true;
                }
            }
        }
    }
    if (numq == 0 && settings->force) numq = 1;
    return copy_lines(indent,
                      start,
                      stop,
                      numq,
                      use_double_quotes,
                      add_nls,
                      add_compound,
                      settings->indentation_space,
                      settings->explicit_space,
                      settings->explicit_nl,
                      settings->prefix_line,
                      settings->postfix_line);
}


/**
    xmq_comment:

    Make a single line or multi line comment. Support compact mode with multiple line comments.
*/
char *xmq_comment(int indent, const char *start, const char *stop, XMQQuoteSettings *settings)
{
    assert(indent >= 0);
    assert(start);

    if (stop == NULL) stop = start+strlen(start);

    if (settings->compact)
    {
        return xmq_quote_with_entity_newlines(start, stop, settings);
    }

    return xmq_quote_default(indent, start, stop, settings);
}

static XMQSelection *xmq_select_rel(XMQDoc *doc, const char *xpath, XMQNode *relative);

struct XMQSelection
{
    /** The xpath result, it also owns the namespace nodes it contains, so it is kept. NULL when the xpath failed. */
    XmlXPathResult *result;
    /** The number of nodes, 0 for a result that is not a node set. */
    size_t count;
    /** The position of the next node returned by xmqSelectionNext. */
    size_t index;
    XMQStatus status;
    /** The error message, allocated, or NULL. */
    char *error;
};

XMQStatus xmqSelect(XMQDoc *doc, const char *xpath, XMQSelection **selection)
{
    return xmqSelectRel(doc, xpath, NULL, selection);
}

XMQStatus xmqSelectRel(XMQDoc *doc, const char *xpath, XMQNode *relative, XMQSelection **selection)
{
    if (!selection) return XMQ_ERROR_BAD_VALUE;
    *selection = NULL;
    if (!doc || !xpath) return XMQ_ERROR_BAD_VALUE;
    *selection = xmq_select_rel(doc, xpath, relative);
    if (!*selection) return XMQ_ERROR_OOM;
    return (*selection)->status;
}

/** Evaluate the xpath into a new selection, NULL if doc or xpath is NULL or memory is
    exhausted. A failed xpath gives a selection with the status XMQ_ERROR_XPATH and its message. */
static XMQSelection *xmq_select_rel(XMQDoc *doc, const char *xpath, XMQNode *relative)
{
    if (!doc || !xpath) return NULL;
    XMQSelection *sel = (XMQSelection*)calloc(1, sizeof(XMQSelection));
    if (!sel) return NULL;
    sel->status = XMQ_OK;
    if (!doc->dom_) return sel; // An empty document, nothing is selected.

    XmlXPathSettings settings;
    xml_xpath_settings_default(&settings);
    // Without a relative node there is no context node, only the document (like libxml2).
    settings.no_context_node = (relative == NULL);
    XMQNode *context = relative ? relative : xml_dom_document(doc->dom_);
    XmlXPathError error;
    memset(&error, 0, sizeof(error));
    sel->result = xml_xpath_eval(xpath, context, &settings, &error);
    if (!sel->result)
    {
        sel->status = XMQ_ERROR_XPATH;
        // The detailed message includes the static one, eg "Unregistered function: f".
        const char *msg = error.detail[0] ? error.detail : error.message ? error.message : "Invalid expression";
        // Like the libxml2 xpath error report: the message, the expression and a ^ at the error.
        size_t len = strlen(msg) + strlen(xpath) + error.offset + 64;
        sel->error = (char*)malloc(len);
        if (sel->error)
        {
            if (error.evaluating)
            {
                snprintf(sel->error, len, "XPath error : %s\n%s", msg, xpath);
            }
            else
            {
                snprintf(sel->error, len, "XPath error : %s\n%s\n%*s^", msg, xpath, (int)error.offset, "");
            }
        }
        return sel;
    }
    sel->count = xml_xpath_result_size(sel->result);
    return sel;
}

bool xmqSelectionNext(XMQSelection *selection, XMQNode **node)
{
    if (node) *node = NULL;
    if (!selection || selection->index >= selection->count) return false;
    XMQNode *n = xml_xpath_result_node(selection->result, selection->index++);
    if (node) *node = n;
    return true;
}

size_t xmqSelectionCount(XMQSelection *selection)
{
    return selection ? selection->count : 0;
}

XMQNode *xmqSelectionAt(XMQSelection *selection, size_t index)
{
    if (!selection || index >= selection->count) return NULL;
    return xml_xpath_result_node(selection->result, index);
}

void xmqSelectionReset(XMQSelection *selection)
{
    if (selection) selection->index = 0;
}

XMQStatus xmqSelectionStatus(XMQSelection *selection)
{
    return selection ? selection->status : XMQ_ERROR_OOM;
}

const char *xmqSelectionError(XMQSelection *selection)
{
    return selection ? selection->error : NULL;
}

void xmqFreeSelection(XMQSelection *selection)
{
    if (!selection) return;
    if (selection->result) xml_xpath_result_free(selection->result);
    free(selection->error);
    free(selection);
}

const char *xmqGetName(XMQNode *node)
{
    XMQNode* p = (XMQNode*)node;
    if (p)
    {
        return xml_node_name(p);
    }
    return NULL;
}

const char *xmqGetContent(XMQNode *node)
{
    if (!node) return NULL;
    switch (xml_node_kind(node))
    {
    case XML_DOM_ELEMENT:
        if (xml_node_first_child(node)) return xml_node_content(xml_node_first_child(node));
        return NULL;
    case XML_DOM_TEXT:
    case XML_DOM_CDATA:
    case XML_DOM_COMMENT:
    case XML_DOM_PI:
        return xml_node_content(node);
    default:
        return NULL;
    }
}

XMQNodeType xmqGetNodeType(XMQNode *node)
{
    if (!node) return XMQ_NODE_UNKNOWN;
    switch (xml_node_kind(node))
    {
    case XML_DOM_ELEMENT: return XMQ_NODE_ELEMENT;
    case XML_DOM_TEXT: return XMQ_NODE_TEXT;
    case XML_DOM_CDATA: return XMQ_NODE_CDATA;
    case XML_DOM_ENTITY_REF: return XMQ_NODE_ENTITY_REF;
    case XML_DOM_PI: return XMQ_NODE_PI;
    case XML_DOM_COMMENT: return XMQ_NODE_COMMENT;
    case XML_DOM_DOCUMENT: return XMQ_NODE_DOCUMENT;
    case XML_DOM_DTD: return XMQ_NODE_DOCTYPE;
    default: return XMQ_NODE_UNKNOWN;
    }
}

XMQNode *xmqGetDocNode(XMQDoc *doq)
{
    if (!doq || !doq->dom_) return NULL;
    return xml_dom_document(doq->dom_);
}

XMQNode *xmqGetParent(XMQNode *node)
{
    return node ? xml_node_parent(node) : NULL;
}

XMQNode *xmqFirstChild(XMQNode *node)
{
    return node ? xml_node_first_child(node) : NULL;
}

XMQNode *xmqLastChild(XMQNode *node)
{
    return node ? xml_node_last_child(node) : NULL;
}

XMQNode *xmqNextSibling(XMQNode *node)
{
    return node ? xml_node_next(node) : NULL;
}

XMQNode *xmqPrevSibling(XMQNode *node)
{
    return node ? xml_node_prev(node) : NULL;
}

const char *xmqGetNamespaceUri(XMQNode *node)
{
    if (!node || xml_node_kind(node) != XML_DOM_ELEMENT) return NULL;
    return xml_node_ns_uri(node);
}

const char *xmqGetNamespacePrefix(XMQNode *node)
{
    if (!node || xml_node_kind(node) != XML_DOM_ELEMENT) return NULL;
    const char *p = xml_node_ns_prefix(node);
    return (p && *p) ? p : NULL;
}

int xmqGetLine(XMQNode *node)
{
    return node ? xml_node_line(node) : 0;
}

XMQAttr *xmqFirstAttr(XMQNode *node)
{
    if (!node || xml_node_kind(node) != XML_DOM_ELEMENT) return NULL;
    return xml_node_first_attr(node);
}

XMQAttr *xmqNextAttr(XMQAttr *attr)
{
    return attr ? xml_attr_next(attr) : NULL;
}

XMQAttr *xmqGetAttr(XMQNode *node, const char *name)
{
    if (!node || !name || xml_node_kind(node) != XML_DOM_ELEMENT) return NULL;
    for (XMQAttr *a = xml_node_first_attr(node); a; a = xml_attr_next(a))
    {
        if (!strcmp(xml_attr_name(a), name)) return a;
    }
    return NULL;
}

const char *xmqGetAttrName(XMQAttr *attr)
{
    return attr ? xml_attr_name(attr) : NULL;
}

const char *xmqGetAttrValue(XMQAttr *attr)
{
    return attr ? xml_attr_simple_value(attr) : NULL;
}

const char *xmqGetAttrNamespaceUri(XMQAttr *attr)
{
    return attr ? xml_node_ns_uri(xml_attr_node(attr)) : NULL;
}

const char *xmqGetAttrNamespacePrefix(XMQAttr *attr)
{
    if (!attr) return NULL;
    const char *p = xml_node_ns_prefix(xml_attr_node(attr));
    return (p && *p) ? p : NULL;
}

XMQNode *xmqGetAttrOwner(XMQAttr *attr)
{
    return attr ? xml_attr_owner(attr) : NULL;
}

void xmqSetContent(XMQNode *node, const char *raw_content)
{
    xml_node_set_content(node, raw_content);
}

/** The query of the getters (D150): the strings it joined, the message of the last failed
    getter and the first error other than XMQ_ERROR_NOT_FOUND. */
struct XMQQuery
{
    XMQDoc *doc;
    /** The node the xpaths start at, NULL for the document. */
    XMQNode *base;
    /** The joined strings, freed with the query. */
    char **strings;
    size_t num_strings;
    size_t max_strings;
    /** The message of the last failed getter, allocated, or NULL. */
    char *error;
    /** The first error other than XMQ_ERROR_NOT_FOUND. */
    XMQStatus status;
};

XMQStatus xmqNewQuery(XMQDoc *doc, XMQNode *base, XMQQuery **query)
{
    if (!query) return XMQ_ERROR_BAD_VALUE;
    *query = NULL;
    if (!doc) return XMQ_ERROR_BAD_VALUE;
    XMQQuery *q = (XMQQuery*)calloc(1, sizeof(XMQQuery));
    if (!q) return XMQ_ERROR_OOM;
    q->doc = doc;
    q->base = base;
    q->status = XMQ_OK;
    *query = q;
    return XMQ_OK;
}

void xmqFreeQuery(XMQQuery *query)
{
    if (!query) return;
    for (size_t i = 0; i < query->num_strings; ++i) free(query->strings[i]);
    free(query->strings);
    free(query->error);
    free(query);
}

const char *xmqQueryError(XMQQuery *query)
{
    if (!query) return "out of memory";
    return query->error;
}

XMQStatus xmqQueryStatus(XMQQuery *query)
{
    if (!query) return XMQ_ERROR_OOM;
    return query->status;
}

/** Store the status and the message (allocated, may be NULL) of a failed getter in the query. */
static XMQStatus xmq_query_fail(XMQQuery *q, XMQStatus rc, const char *msg)
{
    free(q->error);
    q->error = (char*)msg;
    if (q->status == XMQ_OK && rc != XMQ_ERROR_NOT_FOUND) q->status = rc;
    return rc;
}

/** Check the arguments of a getter, a failure is remembered by the query. */
static XMQStatus xmq_query_check(XMQQuery *q, const char *xpath, const void *value, const char *getter)
{
    if (!q) return XMQ_ERROR_BAD_VALUE;
    if (!xpath || !value)
    {
        return xmq_query_fail(q, XMQ_ERROR_BAD_VALUE, build_error_message("xmq: %s with a NULL %s\n",
                                                                          getter, xpath ? "value" : "xpath"));
    }
    return XMQ_OK;
}

/** Find the single node that matches the xpath, the common part of the getters (D148). */
static XMQStatus xmq_get_single(XMQQuery *q, const char *xpath, XMQNode *relative, XMQNode **out)
{
    XMQSelection *sel = xmq_select_rel(q->doc, xpath, relative ? relative : q->base);
    if (!sel)
    {
        return xmq_query_fail(q, XMQ_ERROR_OOM, NULL);
    }
    XMQStatus rc = XMQ_OK;
    if (sel->status != XMQ_OK)
    {
        rc = xmq_query_fail(q, sel->status, build_error_message("%s\n", sel->error ? sel->error : "XPath error"));
    }
    else if (sel->count == 0)
    {
        rc = xmq_query_fail(q, XMQ_ERROR_NOT_FOUND, build_error_message("xmq: Could not find %s\n", xpath));
    }
    else if (sel->count > 1)
    {
        rc = xmq_query_fail(q, XMQ_ERROR_TOO_MANY,
                            build_error_message("xmq: Found %zu matches for %s\n", sel->count, xpath));
    }
    else
    {
        *out = xmqSelectionAt(sel, 0);
    }
    xmqFreeSelection(sel);
    return rc;
}

/** Keep a joined string in the query, it is freed with the query. */
static bool xmq_query_keep(XMQQuery *q, char *s)
{
    if (q->num_strings == q->max_strings)
    {
        size_t n = q->max_strings ? q->max_strings * 2 : 8;
        char **a = (char**)realloc(q->strings, n * sizeof(char*));
        if (!a) return false;
        q->strings = a;
        q->max_strings = n;
    }
    q->strings[q->num_strings++] = s;
    return true;
}

static bool xmq_is_text_kind(XMQNode *n)
{
    return xml_node_kind(n) == XML_DOM_TEXT || xml_node_kind(n) == XML_DOM_CDATA;
}

/** The content of a node found by a getter, like getString in Java: the text and cdata children of
    an element joined, the value of an attribute, the content of any other node. A single child is
    returned without a copy, a joined string is kept in the query. */
static XMQStatus xmq_get_node_content(XMQQuery *q, XMQNode *node, const char **content)
{
    int kind = xml_node_kind(node);
    if (kind != XML_DOM_ELEMENT && kind != XML_DOM_ATTRIBUTE)
    {
        const char *c = xml_node_content(node);
        *content = c ? c : "";
        return XMQ_OK;
    }
    size_t count = 0, len = 0;
    XMQNode *single = NULL;
    for (XMQNode *c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (!xmq_is_text_kind(c) || !xml_node_content(c)) continue;
        count++;
        single = c;
        len += strlen(xml_node_content(c));
    }
    if (count == 0)
    {
        *content = "";
        return XMQ_OK;
    }
    if (count == 1)
    {
        *content = xml_node_content(single);
        return XMQ_OK;
    }
    char *joined = (char*)malloc(len + 1);
    if (!joined || !xmq_query_keep(q, joined))
    {
        free(joined);
        return xmq_query_fail(q, XMQ_ERROR_OOM, NULL);
    }
    char *p = joined;
    for (XMQNode *c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (!xmq_is_text_kind(c) || !xml_node_content(c)) continue;
        size_t n = strlen(xml_node_content(c));
        memcpy(p, xml_node_content(c), n);
        p += n;
    }
    *p = 0;
    *content = joined;
    return XMQ_OK;
}

/** Find the content of the single node that matches the xpath. */
static XMQStatus xmq_get_content(XMQQuery *q, const char *xpath, XMQNode *relative, const char **content)
{
    XMQNode *node = NULL;
    XMQStatus rc = xmq_get_single(q, xpath, relative, &node);
    if (rc != XMQ_OK) return rc;
    return xmq_get_node_content(q, node, content);
}

/** True if only whitespace follows p. */
static bool xmq_get_only_space(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return *p == 0;
}

static XMQStatus xmq_get_decoding_error(XMQQuery *q, const char *type, const char *xpath, const char *content)
{
    return xmq_query_fail(q, XMQ_ERROR_DECODING,
                          build_error_message("xmq: Could not decode a [%s] from the value [%s] of %s\n",
                                              type, content, xpath));
}

static XMQStatus xmq_get_range_error(XMQQuery *q, const char *type, const char *xpath, const char *content)
{
    return xmq_query_fail(q, XMQ_ERROR_BAD_RANGE,
                          build_error_message("xmq: The value [%s] of %s does not fit in a [%s]\n",
                                              content, xpath, type));
}

/** Decode the content of the single node as an integer between min and max, base 0 of
    strtoll: a leading 0x is hex and a leading 0 octal. */
static XMQStatus xmq_get_integer(XMQQuery *q, const char *xpath, XMQNode *relative, const char *type,
                                 long long min, long long max, long long *value)
{
    const char *content = NULL;
    XMQStatus rc = xmq_get_content(q, xpath, relative, &content);
    if (rc != XMQ_OK) return rc;

    char *end = NULL;
    errno = 0;
    long long v = strtoll(content, &end, 0);
    if (end == content || !xmq_get_only_space(end))
    {
        return xmq_get_decoding_error(q, type, xpath, content);
    }
    if (errno == ERANGE || v < min || v > max)
    {
        return xmq_get_range_error(q, type, xpath, content);
    }
    *value = v;
    return XMQ_OK;
}

XMQStatus xmqGetNode(XMQQuery *q, const char *xpath, XMQNode **node)
{
    return xmqGetNodeRel(q, xpath, NULL, node);
}

XMQStatus xmqGetNodeRel(XMQQuery *q, const char *xpath, XMQNode *relative, XMQNode **node)
{
    XMQStatus rc = xmq_query_check(q, xpath, node, "xmqGetNode");
    if (rc != XMQ_OK) return rc;
    return xmq_get_single(q, xpath, relative, node);
}

XMQStatus xmqGetInt(XMQQuery *q, const char *xpath, int32_t *value)
{
    return xmqGetIntRel(q, xpath, NULL, value);
}

XMQStatus xmqGetIntRel(XMQQuery *q, const char *xpath, XMQNode *relative, int32_t *value)
{
    XMQStatus rc = xmq_query_check(q, xpath, value, "xmqGetInt");
    if (rc != XMQ_OK) return rc;
    long long v = 0;
    rc = xmq_get_integer(q, xpath, relative, "int", INT32_MIN, INT32_MAX, &v);
    if (rc == XMQ_OK) *value = (int32_t)v;
    return rc;
}

XMQStatus xmqGetLong(XMQQuery *q, const char *xpath, int64_t *value)
{
    return xmqGetLongRel(q, xpath, NULL, value);
}

XMQStatus xmqGetLongRel(XMQQuery *q, const char *xpath, XMQNode *relative, int64_t *value)
{
    XMQStatus rc = xmq_query_check(q, xpath, value, "xmqGetLong");
    if (rc != XMQ_OK) return rc;
    long long v = 0;
    rc = xmq_get_integer(q, xpath, relative, "long", INT64_MIN, INT64_MAX, &v);
    if (rc == XMQ_OK) *value = (int64_t)v;
    return rc;
}

XMQStatus xmqGetString(XMQQuery *q, const char *xpath, const char **value)
{
    return xmqGetStringRel(q, xpath, NULL, value);
}

XMQStatus xmqGetStringRel(XMQQuery *q, const char *xpath, XMQNode *relative, const char **value)
{
    XMQStatus rc = xmq_query_check(q, xpath, value, "xmqGetString");
    if (rc != XMQ_OK) return rc;
    return xmq_get_content(q, xpath, relative, value);
}

XMQStatus xmqGetDouble(XMQQuery *q, const char *xpath, double *value)
{
    return xmqGetDoubleRel(q, xpath, NULL, value);
}

XMQStatus xmqGetDoubleRel(XMQQuery *q, const char *xpath, XMQNode *relative, double *value)
{
    XMQStatus rc = xmq_query_check(q, xpath, value, "xmqGetDouble");
    if (rc != XMQ_OK) return rc;
    const char *content = NULL;
    rc = xmq_get_content(q, xpath, relative, &content);
    if (rc != XMQ_OK) return rc;

    char *end = NULL;
    errno = 0;
    double v = strtod(content, &end);
    if (end == content || !xmq_get_only_space(end))
    {
        return xmq_get_decoding_error(q, "double", xpath, content);
    }
    // An underflow gives a number close to zero, which is fine, an overflow does not fit.
    if (errno == ERANGE && (v == HUGE_VAL || v == -HUGE_VAL))
    {
        return xmq_get_range_error(q, "double", xpath, content);
    }
    *value = v;
    return XMQ_OK;
}

static void xmq_print_parse_message(void *user_data, const char *message)
{
    // Like the libxml2 default error handler.
    fputs(message, stderr);
}

static bool xmq_should_trim(int flags)
{
    bool should_trim = false;
    if ((flags & XMQ_FLAG_TRIM_HEURISTIC) ||
        (flags & XMQ_FLAG_TRIM_EXACT)) should_trim = true;
    if (flags & XMQ_FLAG_TRIM_NONE) should_trim = false;
    return should_trim;
}

bool xmq_parse_buffer_xml(XMQDoc *doq, const char *start, const char *stop, int flags)
{
    XmlParseSettings settings;
    xml_parse_settings_default(&settings);
    settings.source_name = doq->source_name_;
    settings.no_cdata = true;
    settings.no_blanks = xmq_should_trim(flags);
    settings.message_callback = xmq_print_parse_message;

    XmlParseError error;
    XmlDom *doc = xml_parse_buffer(start, stop, &settings, &error);
    if (doc == NULL)
    {
        doq->errno_ = XMQ_ERROR_PARSING_XML;
        // Print the error message like libxml2 did.
        if (error.message) fputs(error.message, stderr);
        doq->error_ = NULL;
        xml_parse_error_free(&error);
        return false;
    }
    xml_parse_error_free(&error);

    if (doq->dom_)
    {
        xml_dom_free(doq->dom_);
    }

    doq->dom_ = doc;
    doq->root_ = xml_dom_root_element(doc);

    xmq_fixup_comments_after_readin(doq);

    return true;
}

/** Merge the text node b into the text node a before it, b is freed. */
static XMQNode *xmq_text_merge(XMQNode *a, XMQNode *b)
{
    const char *t = xml_node_content(b);
    if (t) xml_node_append_content(a, t, strlen(t));
    xml_node_free(b);
    return a;
}

/** The first node at or after n that is put in place of an entity reference, not a doctype. */
static XMQNode *xmq_skip_doctypes(XMQNode *n)
{
    while (n && xml_node_kind(n) == XML_DOM_DTD) n = xml_node_next(n);
    return n;
}

/** The copy of n that is put in place of an entity reference. An attribute value can only hold
    texts and references, so there an element is its text, and a comment or pi is nothing (NULL). */
static XMQNode *xmq_copy_for_ref(XmlDom *doc, XMQNode *n, bool in_attribute)
{
    int kind = xml_node_kind(n);
    if (!in_attribute || is_content_node(n) || kind == XML_DOM_ENTITY_REF) return xml_node_copy(doc, n, true);
    if (kind != XML_DOM_ELEMENT) return NULL;
    char *text = xml_node_string_value(n);
    XMQNode *copy = xml_node_new_text(doc, text ? text : "");
    free(text);
    return copy;
}

/** Replace the reference ref with a copy of node_content, or when that is a document, of its
    nodes but the doctype. Returns the next node to visit. */
static XMQNode *xmq_replace_ref_with_nodes(XmlDom *doc, XMQNode *ref, XMQNode *node_content)
{
    bool in_attribute = xml_node_kind(xml_node_parent(ref)) == XML_DOM_ATTRIBUTE;
    bool is_document = xml_node_kind(node_content) == XML_DOM_DOCUMENT;
    XMQNode *last = ref;
    XMQNode *c = is_document ? xmq_skip_doctypes(xml_node_first_child(node_content)) : node_content;
    while (c)
    {
        XMQNode *copy = xmq_copy_for_ref(doc, c, in_attribute);
        if (copy)
        {
            xml_node_add_next_sibling(last, copy);
            if (xml_node_kind(copy) == XML_DOM_ELEMENT) xml_node_reconcile_ns(copy);
            last = copy;
        }
        c = is_document ? xmq_skip_doctypes(xml_node_next(c)) : NULL;
    }
    if (last == ref)
    {
        // Nothing to insert, eg an attribute and a file with only a comment.
        last = xml_node_new_text(doc, "");
        xml_node_add_next_sibling(ref, last);
    }
    XMQNode *first = xml_node_next(ref);
    XMQNode *before = xml_node_prev(ref);
    XMQNode *after = xml_node_next(last);
    xml_node_unlink(ref);
    xml_node_free(ref);
    // The first and the last text are merged with the texts next to them.
    if (before && is_content_node(before) && is_content_node(first))
    {
        bool only_one = first == last;
        first = xmq_text_merge(before, first);
        if (only_one) last = first;
    }
    if (after && is_content_node(after) && is_content_node(last))
    {
        after = xml_node_next(xmq_text_merge(last, after));
    }
    return after;
}

/** Replace the references to entity in node and below with content (a text), a copy of
    node_content (a document stands for its nodes), or an empty text when both are NULL.
    Returns the next node to visit. */
static XMQNode *xmq_replace_entity(XmlDom *doc, XMQNode *node, const char *entity, const char *content,
                                   XMQNode *node_content, int *count)
{
    if (!node) return NULL;

    XMQNode *next = xml_node_next(node);

    if (xml_node_kind(node) == XML_DOM_ENTITY_REF)
    {
        if (!strcmp(xml_node_name(node), entity))
        {
            (*count)++;
            if (!content && node_content) return xmq_replace_ref_with_nodes(doc, node, node_content);
            XMQNode *new_node = xml_node_new_text(doc, content ? content : ""); // eg --with-file of an empty file.
            xml_node_replace(node, new_node);
            xml_node_free(node);
            node = new_node;
            next = xml_node_next(node);
        }
        if (xml_node_prev(node) != NULL && is_content_node(xml_node_prev(node)) && is_content_node(node))
        {
            node = xmq_text_merge(xml_node_prev(node), node);
            next = xml_node_next(node);

            if (xml_node_next(node) != NULL && is_content_node(xml_node_next(node)))
            {
                node = xmq_text_merge(node, xml_node_next(node));
                next = xml_node_next(node);
            }
        }
        return next;
    }

    for (XMQAttr *a = xml_first_attribute(node); a; a = xml_next_attribute(a))
    {
        XMQNode *i = xml_node_first_child(xml_attr_node(a));
        while (i)
        {
            i = xmq_replace_entity(doc, i, entity, content, node_content, count);
        }
    }

    XMQNode *i = xml_node_first_child(node);
    while (i)
    {
        i = xmq_replace_entity(doc, i, entity, content, node_content, count);
    }

    return next;
}

static int xmq_replace_entities(XMQDoc *doq, const char *entity, const char *content, XMQNode *node_content)
{
    XmlDom *doc = doq ? xmq_get_dom(doq) : NULL;
    if (!doc || !entity) return 0;
    if (node_content && xml_node_kind(node_content) == XML_DOM_DOCUMENT)
    {
        // An empty document, or one with only a doctype, is an empty text.
        if (!xmq_skip_doctypes(xml_node_first_child(node_content))) node_content = NULL;
    }
    int count = 0;
    XMQNode *i = xml_node_first_child(xml_dom_document(doc));
    while (i)
    {
        xmq_replace_entity(doc, i, entity, content, node_content, &count);
        i = xml_node_next(i);
    }
    return count;
}

int xmqReplaceEntity(XMQDoc *doq, const char *entity, const char *content)
{
    return xmq_replace_entities(doq, entity, content, NULL);
}

int xmqReplaceEntityWithNode(XMQDoc *doq, const char *entity, XMQDoc *idoq, XMQNode *inode)
{
    (void)idoq; // The node knows its document.
    return xmq_replace_entities(doq, entity, NULL, inode);
}

/** Is prefix declared on an element below node, other than by except. */
static bool xmq_prefix_declared_below(const XMQNode *node, const char *prefix, const XmlNs *except)
{
    for (XMQNode *c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) != XML_DOM_ELEMENT) continue;
        for (XmlNs *d = xml_node_first_ns_decl(c); d; d = xml_ns_next_decl(d))
        {
            if (d == except) continue;
            const char *p = xml_ns_prefix(d);
            if ((!p && !prefix) || (p && prefix && !strcmp(p, prefix))) return true;
        }
        if (xmq_prefix_declared_below(c, prefix, except)) return true;
    }
    return false;
}

/** Does an attribute of node or below use the namespace ns. */
static bool xmq_ns_used_by_attribute(XMQNode *node, const XmlNs *ns)
{
    for (XMQAttr *a = xml_first_attribute(node); a; a = xml_next_attribute(a))
    {
        if (xml_node_ns(xml_attr_node(a)) == ns) return true;
    }
    for (XMQNode *c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT && xmq_ns_used_by_attribute(c, ns)) return true;
    }
    return false;
}

/** Is node, or an element below it that a new default namespace on node would reach, in
    no namespace. Elements that declare a default namespace themselves are not reached. */
static bool xmq_no_ns_element_reached(XMQNode *node)
{
    if (xml_node_ns(node) == NULL) return true;
    for (XMQNode *c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) != XML_DOM_ELEMENT) continue;
        bool declares_default = false;
        for (XmlNs *d = xml_node_first_ns_decl(c); d; d = xml_ns_next_decl(d))
        {
            if (!xml_ns_prefix(d)) declares_default = true;
        }
        if (!declares_default && xmq_no_ns_element_reached(c)) return true;
    }
    return false;
}

/** Is prefix taken for the declaration decl on node: in scope there (other than by decl),
    declared below, or reserved. */
static bool xmq_prefix_taken(const XMQNode *node, const char *prefix, const XmlNs *decl)
{
    if (!strcmp(prefix, "xml") || !strcmp(prefix, "xmlns")) return true;
    XmlNs *found = xml_ns_lookup_prefix(node, prefix);
    if (found && found != decl) return true;
    return xmq_prefix_declared_below(node, prefix, decl);
}

XMQStatus xmqChangePrefix(XMQDoc *doq, XMQNode *node, const char *ns_uri, const char *old_prefix, const char *new_prefix, char **prefix)
{
    if (prefix) *prefix = NULL;
    if (!doq || !node || xml_node_kind(node) != XML_DOM_ELEMENT) return XMQ_ERROR_NAMESPACE_NOT_FOUND;
    if (old_prefix && !*old_prefix) old_prefix = NULL;
    if (new_prefix && !*new_prefix) new_prefix = NULL;

    XmlNs *decl = NULL;
    for (XmlNs *d = xml_node_first_ns_decl(node); d; d = xml_ns_next_decl(d))
    {
        const char *p = xml_ns_prefix(d);
        const char *u = xml_ns_uri(d);
        bool same_prefix = (!p && !old_prefix) || (p && old_prefix && !strcmp(p, old_prefix));
        bool same_uri = (!u && !ns_uri) || (u && ns_uri && !strcmp(u, ns_uri));
        if (same_prefix && same_uri)
        {
            decl = d;
            break;
        }
    }
    if (!decl) return XMQ_ERROR_NAMESPACE_NOT_FOUND;

    if (!new_prefix)
    {
        if (old_prefix)
        {
            // The default namespace cannot get a counter, it is free or it is not.
            XmlNs *found = xml_ns_lookup_prefix(node, NULL);
            if ((found && found != decl) ||
                xmq_prefix_declared_below(node, NULL, decl) ||
                xmq_ns_used_by_attribute(node, decl) ||
                xmq_no_ns_element_reached(node))
            {
                return XMQ_ERROR_NAMESPACE_PREFIX_ALREADY_TAKEN;
            }
            xml_ns_set_prefix(decl, NULL);
        }
        if (prefix) *prefix = strdup("");
        return XMQ_OK;
    }

    // The requested prefix, or the first free of prefix1, prefix2...
    size_t len = strlen(new_prefix);
    char *chosen = (char*)malloc(len + 21);
    if (!chosen) return XMQ_ERROR_OOM;
    strcpy(chosen, new_prefix);
    if (!old_prefix || strcmp(old_prefix, new_prefix))
    {
        for (unsigned long n = 1; xmq_prefix_taken(node, chosen, decl); n++)
        {
            snprintf(chosen + len, 21, "%lu", n);
        }
        xml_ns_set_prefix(decl, chosen);
    }
    if (prefix) *prefix = chosen;
    else free(chosen);
    return XMQ_OK;
}

bool xmq_parse_reader(XMQDoc *doq, XMQReader *reader, const char *implicit_root, int flags)
{
    if (!doq || !reader || !reader->read) return false;
    MemBuffer *mb = new_membuffer();
    char block[4096];
    for (;;)
    {
        size_t n = reader->read(reader->reader_state, block, block + sizeof(block));
        if (n == 0) break;
        if (n > sizeof(block)) n = sizeof(block);
        membuffer_append_region(mb, block, block + n);
    }
    membuffer_append_null(mb);
    size_t size = mb->used_ - 1;
    char *buffer = free_membuffer_but_return_trimmed_content(mb);
    bool ok = xmq_parse_buffer(doq, buffer, buffer + size, implicit_root, flags);
    free(buffer);
    return ok;
}

bool xmqTokenizeFileDescriptor(XMQParseState *state, int fd)
{
    XMQDoc *doq = xmq_new_doc();
    size_t fsize = 0;
    const char *buffer = NULL;
    if (!load_fd(doq, fd, &fsize, &buffer))
    {
        const char *e = xmqDocError(doq);
        state->generated_error_msg = strdup(e ? e : "xmq: cannot read the file descriptor");
        state->error_nr = XMQ_ERROR_CANNOT_READ_FILE;
        xmqFreeDoc(doq);
        return false;
    }
    bool rc;
    if (xmqDetectContentType(buffer, buffer + fsize) != XMQ_CONTENT_XMQ)
    {
        state->generated_error_msg = strdup("You can only tokenize xmq!");
        state->error_nr = XMQ_ERROR_NOT_XMQ;
        rc = false;
    }
    else
    {
        rc = xmqTokenizeBuffer(state, buffer, buffer + fsize);
    }
    free((void*)buffer);
    xmqFreeDoc(doq);
    return rc;
}

XMQStatus xmqExpandEntities(XMQDoc *doq)
{
    if (!doq || !doq->dom_) return XMQ_OK;
    XmlParseSettings settings;
    xml_parse_settings_default(&settings);
    settings.source_name = doq->source_name_;
    settings.no_cdata = true;
    settings.message_callback = xmq_print_parse_message;

    XmlParseError error;
    bool ok = xml_expand_entities(doq->dom_, NULL, NULL, doq->original_size_, &settings, &error);
    if (!ok)
    {
        doq->errno_ = XMQ_ERROR_ENTITY_EXPANSION;
        free((void*)doq->error_);
        doq->error_ = build_error_message("xmq: %s\n", error.short_message ? error.short_message : "entity expansion failed");
        xml_parse_error_free(&error);
        return XMQ_ERROR_ENTITY_EXPANSION;
    }
    xml_parse_error_free(&error);
    doq->root_ = xml_dom_root_element(doq->dom_);
    return XMQ_OK;
}

bool xmq_parse_buffer_html(XMQDoc *doq, const char *start, const char *stop, int flags)
{
#ifdef XMQ_NO_HTML
    (void)start; (void)stop; (void)flags;
    return xmq_set_doc_error_excluded(doq, "html", "XMQ_NO_HTML");
#endif
    XmlHtmlParseSettings settings;
    xml_html_parse_settings_default(&settings);
    settings.source_name = doq->source_name_;
    settings.no_blanks = xmq_should_trim(flags);

    XmlDom *doc = xml_html_parse_buffer(start, stop, &settings);

    if (xml_dom_root_element(doc) == NULL)
    {
        PRINT_ERROR("empty document\n");
        xml_dom_free(doc);
        return 0;
    }

    if (doq->dom_)
    {
        xml_dom_free(doq->dom_);
    }
    doq->dom_ = doc;
    doq->root_ = xml_dom_root_element(doc);

    xmq_fixup_comments_after_readin(doq);

    return true;
}

bool xmq_parse_buffer_text(XMQDoc *doq, const char *start, const char *stop, const char *implicit_root)
{
    XMQNode *text = xml_node_new_text_len(doq->dom_, start, stop-start);

    if (implicit_root && implicit_root[0])
    {
        // We have an implicit root must be created since input is text.
        XMQNode *root = xml_node_new_element(doq->dom_, implicit_root, NULL);
        xml_dom_set_root_element(doq->dom_, root);
        doq->root_ = root;
        xml_node_append_child(root, text);
    }
    else
    {
        // There is no implicit root. Text is the new root node.
        xml_node_append_child(xml_dom_document(doq->dom_), text);
    }
    return true;
}

bool xmq_prepare_node(const char *start, const char *stop);

bool xmq_prepare_node(const char *start, const char *stop)
{
    const char *i = start;

    if (*i != '/') return false;

    while (i < stop)
    {
    }
    return false;
}

/* Reading clines, the inverse of xmq_print_clines. The format does not say where an element
   ends, eg /a/b="1" /a/b="2" can be two elements b or one with two texts. A line belongs to the
   elements of the line before it as long as that is possible, otherwise a new element starts:
   an attribute after the content or repeating a name, a text directly after a text, and
   anything after ="" (an empty element). */

/** An element on the path of the last line. */
typedef struct
{
    XMQNode *node;
    const char *name; // Points into the clines, eg q:alfa.
    size_t len;
    bool closed; // Written as an empty element, nothing more can be added to it.
} ClinesElement;

typedef struct
{
    XMQDoc *doq;
    XMQNode *top; // The document, or the implicit root.
    ClinesElement *open; // The path of the last line.
    size_t num_open;
    size_t max_open;
} ClinesState;

/** Is this a name between two slashes of a path. */
static bool is_clines_name(const char *start, const char *stop)
{
    if (start == stop) return false;
    for (const char *i = start; i < stop; ++i)
    {
        unsigned char c = (unsigned char)*i;
        if (c <= ' ' || c == '"' || c == '\'' || c == '=' || c == '@') return false;
    }
    return true;
}

/** The namespace of a name with a prefix (*name is moved after the colon), or NULL. Clines have
    no declarations, so like in xmq an undeclared prefix gets a namespace without an uri. */
static XmlNs *clines_ns(XMQNode *element, char **name)
{
    char *colon = strchr(*name, ':');
    if (!colon || colon == *name || !colon[1]) return NULL;
    *colon = 0;
    XmlNs *ns = xml_ns_lookup_prefix(element, *name);
    if (!ns) ns = xml_ns_declare(element, *name, NULL);
    *name = colon+1;
    return ns;
}

/** Create an element below the last one on the path. */
static bool clines_open(ClinesState *cs, const char *start, const char *stop)
{
    if (cs->num_open == cs->max_open)
    {
        size_t max = cs->max_open ? 2*cs->max_open : 32;
        ClinesElement *open = (ClinesElement*)realloc(cs->open, max*sizeof(ClinesElement));
        if (!open) return false;
        cs->open = open;
        cs->max_open = max;
    }
    XMQNode *parent = cs->num_open > 0 ? cs->open[cs->num_open-1].node : cs->top;
    char *full = strndup(start, stop-start);
    if (!full) return false;
    const char *local = strchr(full, ':');
    bool prefixed = local && local != full && local[1];
    XMQNode *node = xml_node_new_element(cs->doq->dom_, prefixed ? local+1 : full, NULL);
    xml_node_append_child(parent, node);
    char *name = full;
    XmlNs *ns = clines_ns(node, &name);
    if (ns) xml_node_set_ns(node, ns);
    free(full);

    ClinesElement *e = &cs->open[cs->num_open++];
    e->node = node;
    e->name = start;
    e->len = stop-start;
    e->closed = false;
    return true;
}

/** Add the line /path="text" or /path/@name="text" to the document. */
static XMQStatus clines_add_line(ClinesState *cs, const char *start, const char *stop, const char *implicit_root)
{
    const char *eq = start;
    while (eq < stop && *eq != '=') eq++;
    if (stop - eq < 3 || eq[1] != '"' || stop[-1] != '"') return XMQ_ERROR_PARSING_CLINES;

    // Check the path before the document is changed.
    size_t depth = 0;
    const char *attr = NULL;
    for (const char *i = start; i < eq; )
    {
        if (*i != '/' || attr) return XMQ_ERROR_PARSING_CLINES;
        const char *name = ++i;
        while (i < eq && *i != '/') i++;
        if (name < i && *name == '@') attr = ++name;
        else depth++;
        if (!is_clines_name(name, i)) return XMQ_ERROR_PARSING_CLINES;
    }
    if (attr && depth == 0) return XMQ_ERROR_PARSING_CLINES;
    if (depth > XMQ_MAX_NESTING_DEPTH) return XMQ_ERROR_TOO_DEEP;

    char *value = xmq_unescape_c(eq+2, stop-1);
    if (!value) return XMQ_ERROR_PARSING_CLINES;
    bool empty = value[0] == 0;

    if (implicit_root && implicit_root[0] && cs->top == xml_dom_document(cs->doq->dom_) &&
        !xml_dom_root_element(cs->doq->dom_))
    {
        // Like for xmq, the implicit root is added unless the first element is the root.
        const char *s = depth > 0 ? start+1 : start;
        const char *e = s;
        while (e < eq && *e != '/') e++;
        if (depth == 0 || strlen(implicit_root) != (size_t)(e-s) || strncmp(implicit_root, s, e-s))
        {
            XMQNode *root = xml_node_new_element(cs->doq->dom_, implicit_root, NULL);
            xml_node_append_child(cs->top, root);
            cs->top = root;
        }
    }

    if (depth == 0)
    {
        // The line ="text" is a text next to the root element, or in the implicit root.
        cs->num_open = 0;
        xml_node_append_child(cs->top, xml_node_new_text(cs->doq->dom_, value));
        free(value);
        return XMQ_OK;
    }

    // How many elements of the path are those of the last line.
    size_t common = 0;
    const char *i = start;
    const char *path_stop = attr ? attr-2 : eq;
    while (i < path_stop && common < cs->num_open)
    {
        const char *name = i+1;
        const char *end = name;
        while (end < path_stop && *end != '/') end++;
        ClinesElement *e = &cs->open[common];
        if (e->closed || e->len != (size_t)(end-name) || memcmp(e->name, name, e->len)) break;
        common++;
        i = end;
    }

    if (common == depth)
    {
        XMQNode *node = cs->open[common-1].node;
        XMQNode *last = xml_node_last_child(node);
        bool can_add = !last;
        if (attr && can_add)
        {
            // An element cannot have the same attribute twice.
            for (XMQAttr *a = xml_first_attribute(node); a && can_add; a = xml_next_attribute(a))
            {
                const char *key;
                const char *prefix;
                size_t total;
                attr_strlen_name_prefix(a, &key, &prefix, &total);
                size_t plen = prefix ? strlen(prefix)+1 : 0;
                if (plen+strlen(key) == (size_t)(eq-attr) &&
                    (!prefix || (!strncmp(attr, prefix, plen-1) && attr[plen-1] == ':')) &&
                    !strncmp(attr+plen, key, strlen(key))) can_add = false;
            }
        }
        else if (!attr && !empty)
        {
            can_add = !last || !is_content_node(last);
        }
        if (!can_add) common--;
    }

    cs->num_open = common;
    if (common < depth)
    {
        // Find the first step that is not open.
        const char *s = start;
        for (size_t n = 0; n < common; ++n)
        {
            s++;
            while (*s != '/') s++;
        }
        while (s < path_stop)
        {
            const char *name = s+1;
            s = name;
            while (s < path_stop && *s != '/') s++;
            if (!clines_open(cs, name, s)) { free(value); return XMQ_ERROR_OOM; }
        }
    }

    ClinesElement *e = &cs->open[cs->num_open-1];
    if (attr)
    {
        char *full = strndup(attr, eq-attr);
        char *name = full;
        XmlNs *ns = clines_ns(e->node, &name);
        xml_node_append_attr(e->node, name, ns, empty ? NULL : value);
        free(full);
    }
    else if (empty) e->closed = true;
    else xml_node_append_child(e->node, xml_node_new_text(cs->doq->dom_, value));
    free(value);
    return XMQ_OK;
}

bool xmq_parse_buffer_clines(XMQDoc *doq, const char *start, const char *stop, const char *implicit_root)
{
    ClinesState cs;
    memset(&cs, 0, sizeof(cs));
    cs.doq = doq;
    cs.top = xml_dom_document(doq->dom_);

    size_t bad_len = 0;
    const char *bad = find_invalid_utf8(start, stop, &bad_len);

    XMQStatus status = XMQ_OK;
    int line = 0;
    for (const char *i = start; i < stop && status == XMQ_OK; )
    {
        line++;
        const char *eol = (const char*)memchr(i, '\n', stop-i);
        if (!eol) eol = stop;
        const char *end = eol;
        if (end > i && end[-1] == '\r') end--;
        if (bad && bad < eol) status = XMQ_ERROR_INVALID_UTF8;
        else if (end > i) status = clines_add_line(&cs, i, end, implicit_root);
        i = eol < stop ? eol+1 : stop;
    }
    free(cs.open);
    doq->root_ = xml_dom_root_element(doq->dom_);
    if (status == XMQ_OK) return true;

    doq->errno_ = status;
    free((void*)doq->error_);
    doq->error_ = build_error_message("xmq: %s:%d: %s\n", doq->source_name_ ? doq->source_name_ : "clines", line, xmqParseErrorToString(status));
    return false;
}

bool xmq_parse_buffer_with_type(XMQDoc *doq,
                            const char *start,
                            const char *stop,
                            const char *implicit_root,
                            XMQContentType ct,
                            int flags)
{
    bool ok = true;

    if (!stop) stop = start+strlen(start);

    // Unicode files might lead with a byte ordering mark.
    start = skip_any_potential_bom(start, stop);
    if (!start) return false;

    XMQContentType detected_ct = XMQ_CONTENT_UNKNOWN;
    if (ct != XMQ_CONTENT_IXML) detected_ct = xmqDetectContentType(start, stop);
    else ct = XMQ_CONTENT_IXML;

    if (ct == XMQ_CONTENT_DETECT)
    {
        ct = detected_ct;
    }
    else
    {
        if (ct != detected_ct && ct != XMQ_CONTENT_TEXT && ct != XMQ_CONTENT_IXML && ct != XMQ_CONTENT_YAML && ct != XMQ_CONTENT_CLINES)
        {
            if (detected_ct == XMQ_CONTENT_XML && ct == XMQ_CONTENT_HTML)
            {
                // This is fine! We might be loading a fragment of html
                // that is detected as xml.
            }
            else
            {
                switch (ct) {
                case XMQ_CONTENT_XMQ: doq->errno_ = XMQ_ERROR_EXPECTED_XMQ; break;
                case XMQ_CONTENT_HTMQ: doq->errno_ = XMQ_ERROR_EXPECTED_HTMQ; break;
                case XMQ_CONTENT_XML: doq->errno_ = XMQ_ERROR_EXPECTED_XML; break;
                case XMQ_CONTENT_HTML: doq->errno_ = XMQ_ERROR_EXPECTED_HTML; break;
                case XMQ_CONTENT_JSON: doq->errno_ = XMQ_ERROR_EXPECTED_JSON; break;
                default: break;
                }
                // The content does not look like the forced type, eg --xmq on xml.
                free((void*)doq->error_);
                if (doq->source_name_) doq->error_ = build_error_message("xmq: %s: %s\n", doq->source_name_, xmqParseErrorToString((XMQStatus)doq->errno_));
                else doq->error_ = build_error_message("xmq: %s\n", xmqParseErrorToString((XMQStatus)doq->errno_));
                ok = false;
                goto exit;
            }
        }
    }

    doq->original_content_type_ = detected_ct;
    doq->original_size_ = stop-start;

    switch (ct)
    {
    case XMQ_CONTENT_XMQ: ok = xmq_parse_buffer(doq, start, stop, implicit_root, flags); break;
    case XMQ_CONTENT_HTMQ: ok = xmq_parse_buffer(doq, start, stop, implicit_root, flags); break;
    case XMQ_CONTENT_XML: ok = xmq_parse_buffer_xml(doq, start, stop, flags); break;
    case XMQ_CONTENT_HTML: ok = xmq_parse_buffer_html(doq, start, stop, flags); break;
#ifdef XMQ_NO_JSON
    case XMQ_CONTENT_JSON: ok = xmq_set_doc_error_excluded(doq, "json", "XMQ_NO_JSON"); break;
#else
    case XMQ_CONTENT_JSON: ok = xmq_parse_buffer_json(doq, start, stop, implicit_root); break;
#endif
#ifdef XMQ_NO_YAML
    case XMQ_CONTENT_YAML: ok = xmq_set_doc_error_excluded(doq, "yaml", "XMQ_NO_YAML"); break;
#else
    case XMQ_CONTENT_YAML: ok = xmq_parse_buffer_yaml(doq, start, stop, implicit_root); break;
#endif
    case XMQ_CONTENT_IXML: ok = xmq_parse_buffer_ixml(doq, start, stop, flags); break;
    case XMQ_CONTENT_TEXT: ok = xmq_parse_buffer_text(doq, start, stop, implicit_root); break;
    case XMQ_CONTENT_CLINES: ok = xmq_parse_buffer_clines(doq, start, stop, implicit_root); break;
    default: break;
    }

exit:

    if (ok)
    {
        bool should_trim = false;

        if ((flags & XMQ_FLAG_TRIM_HEURISTIC) ||
            (flags & XMQ_FLAG_TRIM_EXACT)) should_trim = true;

        if (!(flags & XMQ_FLAG_TRIM_NONE) &&
            (ct == XMQ_CONTENT_XML ||
             ct == XMQ_CONTENT_HTML))
        {
            should_trim = true;
        }

        if (should_trim) xmqTrimWhitespace(doq, flags);
    }

    return ok;
}

/** The status of a parse of the document by one of the internal parse functions: XMQ_OK when
    it succeeded, otherwise the error stored in the document. A failure that stored no error
    (eg a NULL argument) is XMQ_ERROR_BAD_VALUE. */
static XMQStatus xmq_parse_status(XMQDoc *doq, bool ok)
{
    if (ok) return XMQ_OK;
    if (doq && doq->errno_) return (XMQStatus)doq->errno_;
    return XMQ_ERROR_BAD_VALUE;
}

XMQStatus xmqParseBuffer(XMQDoc *doc, const char *start, const char *stop, const char *implicit_root, int flags)
{
    if (!doc || !start) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(doc, xmq_parse_buffer(doc, start, stop, implicit_root, flags));
}

XMQStatus xmqParseFile(XMQDoc *doc, const char *file, const char *implicit_root, int flags)
{
    if (!doc || !file) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(doc, xmq_parse_file(doc, file, implicit_root, flags));
}

XMQStatus xmqParseReader(XMQDoc *doc, XMQReader *reader, const char *implicit_root, int flags)
{
    if (!doc || !reader) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(doc, xmq_parse_reader(doc, reader, implicit_root, flags));
}

XMQStatus xmqParseBufferWithType(XMQDoc *doc,
                                 const char *start,
                                 const char *stop,
                                 const char *implicit_root,
                                 XMQContentType ct,
                                 int flags)
{
    if (!doc || !start) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(doc, xmq_parse_buffer_with_type(doc, start, stop, implicit_root, ct, flags));
}

XMQStatus xmqParseFileWithType(XMQDoc *doc,
                               const char *file,
                               const char *implicit_root,
                               XMQContentType ct,
                               int flags)
{
    if (!doc) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(doc, xmq_parse_file_with_type(doc, file, implicit_root, ct, flags));
}

XMQStatus xmqParseBufferWithIXML(XMQDoc *doc, const char *start, const char *stop, XMQDoc *ixml_grammar, int flags)
{
    if (!doc || !start || !ixml_grammar) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(doc, xmq_parse_buffer_with_ixml(doc, start, stop, ixml_grammar, flags));
}

XMQStatus xmqParseFileWithIXML(XMQDoc *doc, const char *file, XMQDoc *ixml_grammar, int flags)
{
    if (!doc || !ixml_grammar) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(doc, xmq_parse_file_with_ixml(doc, file, ixml_grammar, flags));
}

/** Create a document from an xmq buffer, a xmqNewDoc and a
    xmqParseBufferWithType with XMQ_CONTENT_XMQ in one call. */
XMQStatus xmqOf(const char *s, XMQDoc **doc)
{
    if (!doc) return XMQ_ERROR_BAD_VALUE;
    *doc = xmq_new_doc();
    if (!*doc) return XMQ_ERROR_OOM;
    if (!s) return XMQ_ERROR_BAD_VALUE;
    return xmq_parse_status(*doc, xmq_parse_buffer_with_type(*doc, s, NULL, NULL, XMQ_CONTENT_XMQ, 0));
}

bool xmq_parse_file_with_type(XMQDoc *doq,
                          const char *file,
                          const char *implicit_root,
                          XMQContentType ct,
                          int flags)
{
    bool rc = true;
    size_t fsize;
    const char *buffer;

    if (file)
    {
        xmqSetDocSourceName(doq, file);
        rc = load_file(doq, file, &fsize, &buffer);
    }
    else
    {
        xmqSetDocSourceName(doq, "-");
        rc = load_stdin(doq, &fsize, &buffer);
    }
    if (!rc) return false;

    rc = xmq_parse_buffer_with_type(doq, buffer, buffer+fsize, implicit_root, ct, flags);

    free((void*)buffer);

    return rc;
}

static void infer_missing_element_names_rec(XMQNode *node)
{
    for (XMQNode *child = xml_node_first_child(node); child; child = xml_node_next(child))
    {
        if (xml_node_kind(child) != XML_DOM_ELEMENT) continue;

        // Give an anonymous child the singular form of the name of the
        // parent, items -> item, steps -> step, branches -> branch.
        if (xml_node_name(child) &&
            xml_node_name(node) &&
            strcmp(xml_node_name(node), "_") != 0 &&
            !strcmp(xml_node_name(child), "_"))
        {
            char *nm = plural_to_singular(xml_node_name(node));
            if (nm != NULL)
            {
                xml_node_set_name(child, nm);
                free(nm);
            }
        }

        infer_missing_element_names_rec(child);
    }
}

bool xmqInferMissingElementNames(XMQDoc *doq, const char *root_name)
{
    if (doq == NULL || doq->dom_ == NULL) return false;

    XMQNode *root = xml_dom_root_element(doq->dom_);
    if (root == NULL) return true; // No root, nothing to do.

    // Give the root a name when it is anonymous and a root name is supplied.
    if (root_name != NULL &&
        root_name[0] != 0 &&
        strcmp(xml_node_name(root), "_") == 0)
    {
        xml_node_set_name(root, root_name);
    }

    if (xml_node_kind(root) == XML_DOM_ELEMENT)
    {
        infer_missing_element_names_rec(root);
    }

    return true;
}


XMQNode* parse_doctype_raw(XMQDoc *doq, const char *start, const char *stop)
{
    XmlParseSettings settings;
    xml_parse_settings_default(&settings);
    settings.source_name = doq->source_name_;
    settings.message_callback = xmq_print_parse_message;
    XmlParseError error;
    XmlDom *doc = xml_parse_buffer(start, stop, &settings, &error);
    if (!doc)
    {
        if (error.message) fputs(error.message, stderr);
        xml_parse_error_free(&error);
        return NULL;
    }
    xml_parse_error_free(&error);

    XMQNode *dtd = xml_dom_dtd(doc);
    XMQNode *copy = dtd ? xml_node_copy(doq->dom_, dtd, true) : NULL;
    xml_dom_free(doc);

    return copy;
}

/* Transform markers ////////////////////////////////////////////////////////

   An xslt 1.0 transform cannot create entity references, a doctype, an empty
   text node, a namespace declaration that is not used, or an element/attribute
   name with an undeclared prefix. A transform (eg library/core/xmq.xslq that
   builds the xmq document from the parse tree of library/core/xmq.ixml) can
   instead output marker elements in the namespace XMQ_MARKERS_NS
   (https://libxmq.org/ns), these are replaced after the transform. The older namespace
   XMQ_MARKERS_NS_OLD (https://libxmq.org/xmq/markers), used by older
   library transforms, is also accepted:

     xmq:entity(name = nbsp)        the entity reference &nbsp;
     xmq:entity(name = #10)         the character (merged into the text)
     xmq:empty                      an empty text node
     xmq:comment = 'a--b'           a comment that xsl:comment refuses (-- or ending -)
     xmq:doctype = 'html'           the doctype <!DOCTYPE html>
     xmq:xml = '<a>..</a>'          the parsed xml
     xmq:xmlns(prefix = a) = uri    the declaration xmlns:a = uri on the parent
                                    (prefix empty for the default namespace)
     xmq:attribute(name = a:b ns = uri) { text and xmq:entity }
                                    the attribute on the parent, in namespace uri
                                    (an empty uri for an undeclared prefix, which
                                    is declared without uri like the xmq parser does)
     xmq:element(name = a:b) {...}  the element renamed to a:b, the undeclared
                                    prefix is declared without uri on it, like
                                    the xmq parser does

   Namespace declarations that the transform added and that repeat an
   identical declaration of an ancestor are removed, the explicit xmq:xmlns
   declarations are kept. */

#define XMQ_MARKERS_NS "https://libxmq.org/ns"
#define XMQ_MARKERS_NS_OLD "https://libxmq.org/xmq/markers"
#define XMQ_EXPLICIT_NS ((void*)1)

static bool is_markers_ns(const char *uri)
{
    return uri && (!strcmp(uri, XMQ_MARKERS_NS) || !strcmp(uri, XMQ_MARKERS_NS_OLD));
}

static bool is_marker(XMQNode* n, const char *name)
{
    return xml_node_kind(n) == XML_DOM_ELEMENT && xml_node_ns(n) && is_markers_ns(xml_ns_uri(xml_node_ns(n))) &&
        (name == NULL || !strcmp(xml_node_name(n), name));
}

static char *marker_prop(XMQNode* n, const char *name)
{
    XMQAttr *a = xml_node_get_attr(n, name, NULL);
    if (!a) return strdup("");
    return xml_node_string_value(xml_attr_node(a));
}

static char *marker_content(XMQNode* n)
{
    return xml_node_string_value(n);
}

/** An entity marker becomes a text node (character entity) or an entity reference. */
static XMQNode* marker_entity_node(XmlDom* doc, XMQNode* marker)
{
    char *name = marker_prop(marker, "name");
    XMQNode* n = NULL;
    if (name[0] == '#')
    {
        long uc = (name[1] == 'x') ? strtol(name+2, NULL, 16) : strtol(name+1, NULL, 10);
        if (uc > 0 && uc <= 0x10ffff)
        {
            UTF8Char uni;
            size_t len = encode_utf8(uc, &uni);
            char buf[MAX_NUM_UTF8_BYTES+1]; // One utf8 char, len <= 4.
            memcpy(buf, uni.bytes, len);
            buf[len] = 0;
            n = xml_node_new_text(doc, buf);
        }
    }
    if (!n)
    {
        n = xml_node_new_entity_ref(doc, name);
    }
    free(name);
    return n;
}

static void marker_replace(XMQNode* marker, XMQNode* n)
{
    // Insert without merging text, adjacent text is merged by cleanup_after_markers.
    if (n) xml_node_add_prev_sibling(marker, n);
    xml_node_free(marker);
}

static XmlNs* marker_find_ns_def(XMQNode* e, const char *prefix)
{
    for (XmlNs* ns = xml_node_first_ns_decl(e); ns; ns = xml_ns_next_decl(ns))
    {
        if (prefix == NULL && xml_ns_prefix(ns) == NULL) return ns;
        if (prefix && xml_ns_prefix(ns) && !strcmp(prefix, xml_ns_prefix(ns))) return ns;
    }
    return NULL;
}

static void marker_xmlns(XMQNode* parent, XMQNode* marker)
{
    char *prefix = marker_prop(marker, "prefix");
    char *href = marker_content(marker);
    const char *p = prefix[0] ? prefix : NULL;
    if (xml_node_kind(parent) == XML_DOM_ELEMENT)
    {
        XmlNs* ns = marker_find_ns_def(parent, p);
        if (!ns) ns = xml_ns_declare(parent, p, href);
        if (ns)
        {
            xml_ns_set_user_data(ns, XMQ_EXPLICIT_NS);
            // Move the declaration last, the markers come in source order.
            xml_ns_move_decl_last(parent, ns);
        }
    }
    free(prefix);
    free(href);
}

static void marker_attribute(XmlDom* doc, XMQNode* parent, XMQNode* marker)
{
    if (xml_node_kind(parent) != XML_DOM_ELEMENT) return;
    char *name = marker_prop(marker, "name");
    char *uri = marker_prop(marker, "ns");
    XMQAttr* a = NULL;
    char *colon = strchr(name, ':');
    if (colon)
    {
        // A prefixed name, an undeclared prefix (empty uri) is declared with
        // an empty uri like the xmq parser does.
        *colon = 0;
        XmlNs* ns = NULL;
        if (uri[0])
        {
            ns = xml_ns_lookup_prefix(parent, name);
            if (!ns || !xml_ns_uri(ns) || strcmp(xml_ns_uri(ns), uri))
            {
                ns = xml_ns_declare(parent, name, uri);
            }
        }
        else
        {
            ns = marker_find_ns_def(parent, name);
            if (!ns) ns = xml_ns_declare(parent, name, NULL);
        }
        if (ns) xml_ns_set_user_data(ns, XMQ_EXPLICIT_NS);
        a = xml_node_append_attr(parent, colon+1, ns, NULL);
        *colon = ':';
    }
    else
    {
        a = xml_node_append_attr(parent, name, NULL, NULL);
    }
    if (a)
    {
        for (XMQNode* c = xml_node_first_child(marker); c; c = xml_node_next(c))
        {
            XMQNode* n = NULL;
            if (xml_node_kind(c) == XML_DOM_TEXT) n = xml_node_new_text(doc, xml_node_content(c));
            else if (is_marker(c, "entity")) n = marker_entity_node(doc, c);
            if (n) xml_node_add_child(xml_attr_node(a), n);
        }
    }
    free(name);
    free(uri);
}

static void marker_doctype(XMQDoc *doq, XMQNode* marker)
{
    XmlDom* doc = doq->dom_;
    char *value = marker_content(marker);
    size_t tn = strlen(value);
    size_t n = tn+10+1+12;
    char *buf = (char*)malloc(n);
    strcpy(buf, "<!DOCTYPE ");
    memcpy(buf+10, value, tn);
    memcpy(buf+10+tn, "><foo></foo>", 12);
    buf[n-1] = 0;
    XMQNode* dtd = parse_doctype_raw(doq, buf, buf+n-1);
    if (dtd && !xml_dom_dtd(doc))
    {
        xml_node_add_prev_sibling(marker, dtd);
    }
    else if (dtd)
    {
        xml_node_free(dtd);
    }
    free(buf);
    free(value);
}

static XMQNode* marker_xml(XmlDom* doc, XMQNode* marker)
{
    char *value = marker_content(marker);
    XMQNode* node = NULL;
    XmlParseSettings settings;
    xml_parse_settings_default(&settings);
    settings.no_cdata = true;
    settings.no_blanks = true;
    settings.message_callback = xmq_print_parse_message;
    XmlParseError error;
    XmlDom *fdoc = xml_parse_buffer(value, value+strlen(value), &settings, &error);
    if (!fdoc && error.message) fputs(error.message, stderr);
    xml_parse_error_free(&error);
    if (fdoc)
    {
        XMQNode* root = xml_dom_root_element(fdoc);
        // The comments and processing instructions before the root element are kept
        // before it, like parse_xmq_embedded_xml does (D69).
        for (XMQNode *k = xml_node_first_child(xml_dom_document(fdoc)); root && k && k != root; k = xml_node_next(k))
        {
            XmlNodeKind kind = xml_node_kind(k);
            if (kind == XML_DOM_COMMENT || kind == XML_DOM_PI) xml_node_add_prev_sibling(marker, xml_node_copy(doc, k, true));
        }
        if (root) node = xml_node_copy(doc, root, true);
        xml_dom_free(fdoc);
    }
    free(value);
    return node;
}

static void replace_markers(XMQDoc *doq, XMQNode* parent)
{
    XmlDom* doc = doq->dom_;
    XMQNode* next = NULL;
    for (XMQNode* i = xml_node_first_child(parent); i; i = next)
    {
        next = xml_node_next(i);
        if (!is_marker(i, NULL))
        {
            if (xml_node_kind(i) == XML_DOM_ELEMENT) replace_markers(doq, i);
            continue;
        }
        const char *m = xml_node_name(i);
        if (!strcmp(m, "entity")) marker_replace(i, marker_entity_node(doc, i));
        else if (!strcmp(m, "empty")) marker_replace(i, xml_node_new_text(doc, ""));
        else if (!strcmp(m, "comment"))
        {
            char *c = marker_content(i);
            marker_replace(i, xml_node_new_comment(doc, c));
            free(c);
        }
        else if (!strcmp(m, "xml")) marker_replace(i, marker_xml(doc, i));
        else if (!strcmp(m, "doctype"))
        {
            marker_doctype(doq, i);
            marker_replace(i, NULL);
        }
        else if (!strcmp(m, "xmlns"))
        {
            marker_xmlns(parent, i);
            marker_replace(i, NULL);
        }
        else if (!strcmp(m, "attribute"))
        {
            marker_attribute(doc, parent, i);
            marker_replace(i, NULL);
        }
        else if (!strcmp(m, "element"))
        {
            // An element with an undeclared prefix, declare the prefix
            // without uri on it like the xmq parser does.
            char *name = marker_prop(i, "name");
            xml_node_remove_attr(i, "name", NULL);
            XmlNs* ns = NULL;
            char *colon = strchr(name, ':');
            if (colon)
            {
                *colon = 0;
                ns = xml_ns_declare(i, name, NULL);
                if (ns) xml_ns_set_user_data(ns, XMQ_EXPLICIT_NS);
                *colon = ':';
            }
            xml_node_set_name(i, colon ? colon+1 : name);
            xml_node_set_ns(i, ns);
            free(name);
            replace_markers(doq, i);
        }
        else
        {
            replace_markers(doq, i);
        }
    }
}

/** Remove the marker namespace declarations and the declarations that
    repeat an identical declaration of an ancestor. Merge adjacent text nodes
    created when markers were replaced. */
static void cleanup_after_markers(XmlDom* doc, XMQNode* node)
{
    if (xml_node_kind(node) == XML_DOM_ELEMENT)
    {
        XmlNs* next = NULL;
        for (XmlNs* ns = xml_node_first_ns_decl(node); ns; ns = next)
        {
            next = xml_ns_next_decl(ns);
            bool remove = false;
            XmlNs* replacement = NULL;
            if (is_markers_ns(xml_ns_uri(ns)))
            {
                remove = true;
            }
            else if (xml_ns_user_data(ns) != XMQ_EXPLICIT_NS && xml_node_parent(node) && xml_node_kind(xml_node_parent(node)) == XML_DOM_ELEMENT)
            {
                XmlNs* anc = xml_ns_lookup_prefix(xml_node_parent(node), xml_ns_prefix(ns));
                if (anc && xml_ns_uri(anc) && xml_ns_uri(ns) && !strcmp(xml_ns_uri(anc), xml_ns_uri(ns)))
                {
                    remove = true;
                    replacement = anc;
                }
            }
            if (remove)
            {
                xml_ns_remove_decl(node, ns, replacement);
            }
        }
    }
    for (XMQNode* c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        while (xml_node_kind(c) == XML_DOM_TEXT && xml_node_next(c) && xml_node_kind(xml_node_next(c)) == XML_DOM_TEXT)
        {
            XMQNode* n = xml_node_next(c);
            const char *t = xml_node_content(n);
            xml_node_append_content(c, t, strlen(t));
            xml_node_free(n);
        }
        if (xml_node_kind(c) == XML_DOM_ELEMENT) cleanup_after_markers(doc, c);
    }
}

static bool has_markers(XMQNode* node)
{
    for (XMQNode* c = xml_node_first_child(node); c; c = xml_node_next(c))
    {
        if (is_marker(c, NULL)) return true;
        if (xml_node_kind(c) == XML_DOM_ELEMENT && has_markers(c)) return true;
    }
    return false;
}

void xmq_replace_transform_markers(XMQDoc *doq)
{
    XmlDom* doc = doq->dom_;
    if (!doc || !has_markers(xml_dom_document(doc))) return;
    replace_markers(doq, xml_dom_document(doc));
    cleanup_after_markers(doc, xml_dom_document(doc));
    doq->root_ = xml_dom_root_element(doc);
}

#ifndef XMQ_NO_JSON
bool xmq_parse_buffer_json(XMQDoc *doq,
                           const char *start,
                           const char *stop,
                           const char *implicit_root)
{
    bool rc = true;
    XMQOutputSettings *os = xmq_new_output_settings();
    XMQParseCallbacks *parse = xmq_new_parse_callbacks();

    xmq_setup_parse_callbacks(parse);

    XMQParseState *state = xmq_new_parse_state(parse, os);
    if (!os || !parse || !state)
    {
        xmqFreeParseState(state);
        xmqFreeParseCallbacks(parse);
        xmqFreeOutputSettings(os);
        doq->errno_ = XMQ_ERROR_OOM;
        return false;
    }
    state->no_trim_quotes = true;
    state->doq = doq;
    xmqSetStateSourceName(state, doq->source_name_);

    if (implicit_root != NULL && implicit_root[0] == 0) implicit_root = NULL;

    state->implicit_root = implicit_root;

    stack_push(state->element_stack, xml_dom_document(doq->dom_));
    // Now state->element_stack->top->data points to doq->docptr_;
    state->element_last = NULL; // Will be set when the first node is created.
    // The doc root will be set when the first element node is created.

    // Time to tokenize the buffer and invoke the parse callbacks.
    xmq_tokenize_buffer_json(state, start, stop);

    if (xmqStateErrno(state))
    {
        rc = false;
        doq->errno_ = xmqStateErrno(state);
        doq->error_ = build_error_message("%s\n", xmqStateErrorMsg(state));
    }

    xmqFreeParseState(state);
    xmqFreeParseCallbacks(parse);
    xmqFreeOutputSettings(os);

    return rc;
}
#endif // XMQ_NO_JSON

#ifndef XMQ_NO_IXML

bool xmq_parse_buffer_ixml(XMQDoc *ixml_grammar,
                           const char *start,
                           const char *stop,
                           int flags)
{
    assert(ixml_grammar->yaep_grammar_ == NULL);

    bool rc = true;
    if (!stop) stop = start+strlen(start);

    XMQOutputSettings *os = xmq_new_output_settings();
    XMQParseCallbacks *parse = xmq_new_parse_callbacks();
    if (parse) parse->magic_cookie = MAGIC_COOKIE;

    XMQParseState *state = xmq_new_parse_state(parse, os);
    if (!os || !parse || !state)
    {
        xmqFreeParseState(state);
        xmqFreeParseCallbacks(parse);
        xmqFreeOutputSettings(os);
        ixml_grammar->errno_ = XMQ_ERROR_OOM;
        return false;
    }
    xmqSetStateSourceName(state, xmqGetDocSourceName(ixml_grammar));

    state->doq = ixml_grammar;
    state->build_xml_of_ixml = false;
    YaepGrammar *grammar = yaepNewGrammar();
    YaepParseRun *run = yaepNewParseRun(grammar);
    ixml_grammar->yaep_grammar_ = grammar;
    ixml_grammar->yaep_parse_run_ = run;
    ixml_grammar->xmq_parse_state_ = state;
    if (xmqVerbose()) run->verbose = true;
    if (xmqDebugging()) run->debug = run->verbose = true;
    if (xmqTracing()) run->trace = run->debug = run->verbose = true;

    // The buffer api does not require a NUL at stop, but the ixml grammar parser
    // looks at the character at stop. Parse a NUL terminated copy, kept with the state.
    size_t len = stop - start;
    state->ixml_source_copy = (char*)malloc(len+1);
    memcpy(state->ixml_source_copy, start, len);
    state->ixml_source_copy[len] = 0;
    start = state->ixml_source_copy;
    stop = start + len;

    // Lets parse the ixml source to construct a yaep grammar.
    // This yaep grammar is cached in ixml_grammar->yaep_grammar_.
    ixml_build_yaep_grammar((YaepParseRun*)ixml_grammar->yaep_parse_run_,
                            (YaepGrammar*)ixml_grammar->yaep_grammar_,
                            state,
                            start,
                            stop,
                            NULL,
                            NULL);

    if (xmqStateErrno(state))
    {
        rc = false;
        ixml_grammar->errno_ = xmqStateErrno(state);
        ixml_grammar->error_ = build_error_message("%s\n", xmqStateErrorMsg(state));
    }

    // Do not free the xmq state, the yaep run nor the state,
    // it must be kept alive with the doc
    xmqFreeParseCallbacks(parse);
    xmqFreeOutputSettings(os);

    return rc;
}

void xmq_set_yaep_grammar(XMQDoc *doc, YaepGrammar *g)
{
    doc->yaep_grammar_ = g;
}

YaepGrammar *xmq_get_yaep_grammar(XMQDoc *doc)
{
    return doc->yaep_grammar_;
}

YaepParseRun *xmq_get_yaep_parse_run(XMQDoc *doc)
{
    return doc->yaep_parse_run_;
}

XMQParseState *xmq_get_xmq_parse_state(XMQDoc *doc)
{
    return doc->xmq_parse_state_;
}

void add_key_number(XmlDom *doc, XMQNode *root, const char *key, int value)
{
    char buf[1024];
    snprintf(buf, 1024, "%d", value);
    add_key_string(doc, root, key, buf);
}

void add_key_string(XmlDom *doc, XMQNode *root, const char *key, const char *value)
{
    XMQNode *element = xml_node_new_element(doc, key, NULL);
    xml_node_append_child(root, element);
    xml_node_append_child(element, xml_node_new_text(doc, value));
}

/** Add a top level node to the document: an element becomes the root element. */
static void xmq_dom_add_top(XmlDom *doc, XMQNode *n)
{
    if (xml_node_kind(n) == XML_DOM_ELEMENT) xml_dom_set_root_element(doc, n);
    else xml_node_add_child(xml_dom_document(doc), n);
}

/** What the ixml parser expected where it stopped, for each grammar rule: the strings,
    characters and character sets as written in an ixml grammar, eg 'gives', #20 or
    ['a'-'z'; #a], and the end of the input. ixml has no tokens, so a string like 'gives'
    is expected one character at a time: the characters from the dot of the item to the next
    charset or rule are shown together. A generated rule (|1) is shown as the named rule
    it was made for. The Java version (EarleyParser.expected) does the same. */
typedef enum
{
    IXML_EXPECTED_STRING,  // Characters, raw is them as utf-8.
    IXML_EXPECTED_CHAR,    // A control character.
    IXML_EXPECTED_CHARSET, // A character set.
    IXML_EXPECTED_END      // The end of the input.
} IXMLExpectedKind;

typedef struct
{
    IXMLExpectedKind kind;
    char *rule; // The named rule, NULL for the end of the input.
    char *text; // As written in an ixml grammar, eg 'gives' #a ['a'-'z'] or end of input.
    char *raw;  // For a string the characters themselves, eg gives, else as text.
} IXMLExpectedItem;

typedef struct
{
    IXMLExpectedItem *items;
    int num, size;
    // The owner of each generated rule: the rule whose rhs refers to it.
    char **owner_from, **owner_to;
    int num_owners;
} IXMLExpected;

static void expected_add(IXMLExpected *e, IXMLExpectedKind kind, const char *rule, const char *text, const char *raw)
{
    for (int i = 0; i < e->num; i++)
    {
        bool same_rule = (rule == NULL && e->items[i].rule == NULL) ||
                         (rule != NULL && e->items[i].rule != NULL && !strcmp(rule, e->items[i].rule));
        if (same_rule && !strcmp(e->items[i].text, text)) return;
    }
    if (e->num == e->size)
    {
        e->size = e->size ? e->size*2 : 16;
        e->items = (IXMLExpectedItem*)realloc(e->items, e->size * sizeof(IXMLExpectedItem));
    }
    e->items[e->num].kind = kind;
    e->items[e->num].rule = rule ? strdup(rule) : NULL;
    e->items[e->num].text = strdup(text);
    e->items[e->num].raw = strdup(raw);
    e->num++;
}

static void expected_free(IXMLExpected *e)
{
    for (int i = 0; i < e->num; i++)
    {
        free(e->items[i].rule);
        free(e->items[i].text);
        free(e->items[i].raw);
    }
    free(e->items);
    free(e->owner_from);
    free(e->owner_to);
}

/** Find the owner of every generated rule, |1 |2 ..., in the ixml rules. */
static void expected_find_owners(IXMLExpected *e, XMQParseState *state)
{
    if (!state || !state->ixml_rules) return;
    size_t n = 0;
    for (size_t i = 0; i < state->ixml_rules->size; i++)
    {
        IXMLRule *r = (IXMLRule*)vector_element_at(state->ixml_rules, i);
        n += r->rhs_terms->size;
    }
    e->owner_from = (char**)calloc(n + 1, sizeof(char*));
    e->owner_to = (char**)calloc(n + 1, sizeof(char*));
    for (size_t i = 0; i < state->ixml_rules->size; i++)
    {
        IXMLRule *r = (IXMLRule*)vector_element_at(state->ixml_rules, i);
        for (size_t j = 0; j < r->rhs_terms->size; j++)
        {
            IXMLTerm *term = (IXMLTerm*)vector_element_at(r->rhs_terms, j);
            if (term->type != IXML_NON_TERMINAL || !term->nt || !term->nt->name) continue;
            if (term->nt->name[0] != '|' || !strcmp(term->nt->name, r->rule_name->name)) continue;
            e->owner_from[e->num_owners] = term->nt->name;
            e->owner_to[e->num_owners] = r->rule_name->name;
            e->num_owners++;
        }
    }
}

/** The named rule that the rule belongs to: itself, or for a generated rule the named
    rule it was made for. */
static const char *expected_rule_name(IXMLExpected *e, const char *name)
{
    for (int depth = 0; depth < 1000 && name[0] == '|'; depth++)
    {
        const char *owner = NULL;
        for (int i = 0; i < e->num_owners; i++)
        {
            if (!strcmp(e->owner_from[i], name)) { owner = e->owner_to[i]; break; }
        }
        if (!owner) break;
        name = owner;
    }
    return name;
}

/** Append s to buf (of size), cut if it does not fit. */
static void expected_cat(char *buf, size_t size, const char *s)
{
    size_t len = strlen(buf);
    snprintf(buf+len, size-len, "%s", s);
}

/** Append a code point as written in an ixml grammar: 'a', "'" or #a for a control character or space. */
static void expected_cat_codepoint(char *buf, size_t size, int cp)
{
    char s[16];
    if (cp < 0x21 || cp == 0x7f) snprintf(s, sizeof(s), "#%x", cp);
    else if (cp == '\'') snprintf(s, sizeof(s), "\"'\"");
    else
    {
        UTF8Char u;
        size_t n = encode_utf8(cp, &u);
        snprintf(s, sizeof(s), "'%.*s'", (int)n, u.bytes);
    }
    expected_cat(buf, size, s);
}

/** The characters codes[0..n) as an ixml string: 'gives', "it's", or a single character
    as expected_cat_codepoint writes it. The string ends before a control character. */
static void expected_cat_string(char *buf, size_t size, const int *codes, int n)
{
    int len = 0;
    while (len < n && codes[len] >= 0x20 && codes[len] != 0x7f) len++;
    if (len < 2)
    {
        expected_cat_codepoint(buf, size, codes[0]);
        return;
    }
    bool has_single = false, has_double = false;
    for (int i = 0; i < len; i++)
    {
        if (codes[i] == '\'') has_single = true;
        if (codes[i] == '"') has_double = true;
    }
    char q = (has_single && !has_double) ? '"' : '\'';
    char qs[2] = { q, 0 };
    expected_cat(buf, size, qs);
    for (int i = 0; i < len; i++)
    {
        if (codes[i] == q) expected_cat(buf, size, qs); // A quote is doubled.
        UTF8Char u;
        size_t ulen = encode_utf8(codes[i], &u);
        u.bytes[ulen] = 0;
        expected_cat(buf, size, u.bytes);
    }
    expected_cat(buf, size, qs);
}

/** The charset as written in an ixml grammar, from its name (see generate_charset_rule_name):
    ~[-#78;#a] gives ~['x'; #a], the mark (here -) is left out. */
static void charset_rule_name_to_text(const char *name, char *buf, size_t size)
{
    const char *p = name;
    buf[0] = 0;
    if (*p == '~') { expected_cat(buf, size, "~"); p++; }
    p++; // [
    if (*p == '-' || *p == '^' || *p == '@') p++; // The mark.
    expected_cat(buf, size, "[");
    bool first = true;
    while (*p && *p != ']')
    {
        if (!first) expected_cat(buf, size, "; ");
        first = false;
        if (*p == '#')
        {
            char *end;
            int from = (int)strtol(p+1, &end, 16);
            p = end;
            expected_cat_codepoint(buf, size, from);
            if (p[0] == '-' && p[1] == '#')
            {
                int to = (int)strtol(p+2, &end, 16);
                p = end;
                expected_cat(buf, size, "-");
                expected_cat_codepoint(buf, size, to);
            }
        }
        else
        {
            // A category, eg L or Nd.
            char category[8];
            int n = 0;
            while (*p && *p != ';' && *p != ']' && n < 7) category[n++] = *p++;
            category[n] = 0;
            expected_cat(buf, size, category);
        }
        if (*p == ';') p++;
    }
    expected_cat(buf, size, "]");
}

static void collect_expected(void *data, YaepExpectedKind kind, const char *lhs, const char *symbol, int code,
                             const int *rest, int rest_len)
{
    IXMLExpected *e = (IXMLExpected*)data;
    const char *rule = expected_rule_name(e, lhs);
    char buf[1024];
    buf[0] = 0;
    switch (kind)
    {
    case YAEP_EXPECTED_END:
        expected_add(e, IXML_EXPECTED_END, NULL, "end of input", "");
        break;
    case YAEP_EXPECTED_TERMINAL:
    {
        // The characters up to the next charset or rule.
        int n = 0;
        while (n < rest_len && rest[n] >= 0) n++;
        expected_cat_string(buf, sizeof(buf), rest, n);
        // The same characters as utf-8, up to a control character.
        char raw[1024];
        raw[0] = 0;
        int len = 0;
        while (len < n && rest[len] >= 0x20 && rest[len] != 0x7f)
        {
            UTF8Char u;
            size_t ulen = encode_utf8(rest[len], &u);
            u.bytes[ulen] = 0;
            expected_cat(raw, sizeof(raw), u.bytes);
            len++;
        }
        if (len > 0) expected_add(e, IXML_EXPECTED_STRING, rule, buf, raw);
        else expected_add(e, IXML_EXPECTED_CHAR, rule, buf, buf);
        break;
    }
    case YAEP_EXPECTED_CLASS:
        // A charset is a class terminal of yaep, named after the charset.
        charset_rule_name_to_text(symbol, buf, sizeof(buf));
        expected_add(e, IXML_EXPECTED_CHARSET, rule, buf, buf);
        break;
    case YAEP_EXPECTED_NONTERMINAL:
        break;
    }
}

/** Sort by rule then text, the end of the input last. */
static int compare_expected(const void *a, const void *b)
{
    const IXMLExpectedItem *x = (const IXMLExpectedItem*)a, *y = (const IXMLExpectedItem*)b;
    if (x->rule == NULL || y->rule == NULL) return (x->rule == NULL) - (y->rule == NULL);
    int c = strcmp(x->rule, y->rule);
    if (c != 0) return c;
    return strcmp(x->text, y->text);
}

/** The expected as lines, one per rule: "expected verb: 'gives', 'goes' or 'is'" and
    "expected end of input". The caller frees it. */
static char *expected_lines(IXMLExpected *e)
{
    size_t len = 32;
    for (int i = 0; i < e->num; i++) len += strlen(e->items[i].text) + (e->items[i].rule ? strlen(e->items[i].rule) : 0) + 32;
    char *s = (char*)malloc(len);
    s[0] = 0;
    for (int i = 0; i < e->num; )
    {
        int j = i;
        while (j < e->num && e->items[j].rule && e->items[i].rule && !strcmp(e->items[i].rule, e->items[j].rule)) j++;
        if (j == i) j = i+1; // The end of the input.
        expected_cat(s, len, "\nexpected ");
        if (e->items[i].rule)
        {
            expected_cat(s, len, e->items[i].rule);
            expected_cat(s, len, ": ");
        }
        for (int k = i; k < j; k++)
        {
            if (k > i) expected_cat(s, len, k == j-1 ? " or " : ", ");
            expected_cat(s, len, e->items[k].text);
        }
        i = j;
    }
    return s;
}

/** Called when the whole input has been read (XMQ_FLAG_IXML_COMPLETE): store what could
    follow the input in the document (at_end_data), see xmqTakeIXMLCompletions. The user
    data of the run is the ixml grammar, for the names of the generated rules. */
static void complete_at_end(YaepParseRun *pr)
{
    XMQDoc *doc = (XMQDoc*)pr->at_end_data;
    IXMLExpected expected;
    memset(&expected, 0, sizeof(expected));
    expected_find_owners(&expected, (XMQParseState*)pr->user_data);
    yaepExpectedSymbols(pr, collect_expected, &expected);
    // qsort must not be given NULL, there are no items when nothing could follow.
    if (expected.num > 1) qsort(expected.items, expected.num, sizeof(IXMLExpectedItem), compare_expected);

    MemBuffer *mb = new_membuffer();
    for (int i = 0; i < expected.num; i++)
    {
        IXMLExpectedItem *it = &expected.items[i];
        const char *kind = it->kind == IXML_EXPECTED_STRING ? "string" :
                           it->kind == IXML_EXPECTED_CHAR ? "char" :
                           it->kind == IXML_EXPECTED_CHARSET ? "charset" : "end";
        membuffer_printf(mb, "%s\t%s\t%s\n", kind, it->rule ? it->rule : "", it->raw);
    }
    membuffer_append_null(mb);
    expected_free(&expected);
    free(doc->ixml_completions_);
    doc->ixml_completions_ = free_membuffer_but_return_trimmed_content(mb);
}

void handle_yaep_syntax_error(YaepParseRun *pr, int err_tok_num)
{
    int line = 0, col = 0;
    find_line_col(pr->buffer_start, pr->buffer_stop, err_tok_num, &line, &col);

    // What the parser could have read instead, for each rule, sorted.
    IXMLExpected expected;
    memset(&expected, 0, sizeof(expected));
    // The user data of the run is the ixml grammar, for the names of the generated rules.
    expected_find_owners(&expected, (XMQParseState*)pr->user_data);
    yaepExpectedSymbols(pr, collect_expected, &expected);
    // qsort must not be given NULL, there are no items when nothing could follow.
    if (expected.num > 1) qsort(expected.items, expected.num, sizeof(IXMLExpectedItem), compare_expected);
    char *more = expected_lines(&expected);

    size_t buf_size = 1024 + strlen(more);
    char *buf = (char*)malloc(buf_size);
    snprintf(buf, buf_size, "ixml:%d:%d: syntax error\n", line, col);
    int start = err_tok_num - 20;
    if (start < 0) start = 0;
    int stop = err_tok_num + 20;

    size_t len = strlen(buf);
    size_t j = len;
    for (int i = start; i < stop && pr->buffer_start + i < pr->buffer_stop && pr->buffer_start[i] != 0; ++i)
    {
        buf[j++] =  pr->buffer_start[i];
    }
    buf[j++] = '\n';
    for (int i = start; i < err_tok_num; ++i)
    {
        buf[j++] = ' ';
    }
    buf[j++] = '^';
    buf[j++] = 0;
    // Then: expected verb: 'gives', 'goes' or 'is'
    expected_cat(buf, buf_size, more);
    free(more);

    XmlDom *new_doc = xml_dom_new();
    XMQNode *root = xml_node_new_element(new_doc, "ixml", NULL);
    xml_dom_set_root_element(new_doc, root);
    XmlNs *ns = xml_ns_declare(root, "ixml", "http://invisiblexml.org/NS");
    xml_node_set_attr(root, "state", ns, "failed");

    add_key_string(new_doc, root, "info", buf);
    add_key_number(new_doc, root, "line", line);
    add_key_number(new_doc, root, "column", col);
    add_key_number(new_doc, root, "pos", err_tok_num+1);
    for (int i = 0; i < expected.num; i++)
    {
        // expected(rule=verb) = 'gives'
        XMQNode *e = xml_node_new_element(new_doc, "expected", NULL);
        xml_node_append_child(root, e);
        if (expected.items[i].rule) xml_node_set_attr(e, "rule", NULL, expected.items[i].rule);
        xml_node_append_child(e, xml_node_new_text(new_doc, expected.items[i].text));
    }
    expected_free(&expected);
    free(buf);

    XMQDoc *failure = xmq_new_doc();
    assert(failure);
    xml_dom_free(failure->dom_);
    xmq_set_dom(failure, new_doc);
    pr->failure = failure;
}

const char *node_yaep_type_to_string(YaepTreeNodeType t)
{
    switch (t)
    {
    case YAEP_NIL: return "NIL";
    case YAEP_TERM: return "TERM";
    case YAEP_ANODE: return "ANODE";
    case YAEP_ALT: return "ALT";
    default:
        return "?";
    }
    return "?";
}

void collect_text(YaepTreeNode *n, MemBuffer *mb);

// The first dynamic error found while generating the dom from the yaep tree, eg
// an attribute that occurs twice on an element (ixml error D02), or NULL.
static char *ixml_dynamic_error_ = NULL;

// The number of elements being generated from the yaep tree, at most XMQ_MAX_NESTING_DEPTH.
static size_t ixml_element_depth_ = 0;

#define IXML_TOO_DEEP_MSG "dynamic error: nesting is too deep, the output has more than 10000 nested elements"

// The parse tree can be as deep as the input is long, it is walked using an explicit
// stack of work, not recursion, so that a deeply nested input does not exhaust the stack.
typedef struct
{
    YaepTreeNode *n;
    YaepTreeNode *parent;
    XMQNode *node;
    int depth;
    int index;
    bool end_element; // The children of an element are done.
    bool alternative; // The node is an alternative of an ambiguity, node is its xmq:ambiguous element.
} IXMLDomWork;

typedef struct
{
    IXMLDomWork *items;
    size_t size;
    size_t capacity;
    // The text of adjacent terminals and insertions of the same parent is collected here
    // and becomes one text node when a node is added or the parent changes. Adding the
    // characters one by one to a text node would copy the text for every character.
    MemBuffer *text;
    XMQNode *text_parent; // The parent of the collected text, NULL is the top level.
    bool has_text;
} IXMLDomWorkStack;

static void dom_work_push(IXMLDomWorkStack *s, YaepTreeNode *n, YaepTreeNode *parent, XMQNode *node, int depth, int index, bool end_element)
{
    if (s->size == s->capacity)
    {
        s->capacity = s->capacity ? s->capacity*2 : 256;
        s->items = (IXMLDomWork*)realloc(s->items, s->capacity*sizeof(IXMLDomWork));
        assert(s->items);
    }
    IXMLDomWork *w = &s->items[s->size++];
    w->n = n;
    w->parent = parent;
    w->node = node;
    w->depth = depth;
    w->index = index;
    w->end_element = end_element;
    w->alternative = false;
}

static void collect_text_one(IXMLDomWorkStack *work, YaepTreeNode *n, MemBuffer *mb);
static void generate_dom_from_yaep_one(XmlDom* doc, IXMLDomWorkStack *work, XMQNode* node, YaepTreeNode *n, YaepTreeNode *parent, int depth, int index);

static void ixml_generate_ambiguous(XmlDom *doc, IXMLDomWorkStack *work, XMQNode *node, YaepTreeNode *n, int depth, bool alternative);
static void ixml_generate_alternative(XmlDom *doc, IXMLDomWorkStack *work, XMQNode *node, YaepTreeNode *n, int depth);

/** Reverse the work pushed from position from, so that it is popped in the order it was pushed. */
static void ixml_flush_text(XmlDom *doc, IXMLDomWorkStack *work);
static void dom_work_reverse_from(IXMLDomWorkStack *s, size_t from)
{
    for (size_t a = from, b = s->size; a + 1 < b; ++a, --b)
    {
        IXMLDomWork tmp = s->items[a];
        s->items[a] = s->items[b-1];
        s->items[b-1] = tmp;
    }
}

/** Remember the first dynamic error, eg ixml_dynamic_error("D02", "the attribute %s ...", name). */
static void ixml_dynamic_error(const char *code, const char *format, ...)
{
    if (ixml_dynamic_error_) return;
    char msg[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(msg, sizeof(msg), format, args);
    va_end(args);
    char buf[1100];
    snprintf(buf, sizeof(buf), "dynamic error %s: %s", code, msg);
    ixml_dynamic_error_ = strdup(buf);
}

/** D04: a character that is not allowed in xml can not be serialized. */
static void ixml_check_output_char(int c)
{
    if (!xml_is_valid_char(c)) ixml_dynamic_error("D04", "the character #%x can not be serialized as xml", c);
}

/** D04 for every character of an inserted utf-8 text. */
static void ixml_check_output_text(const char *s)
{
    const char *stop = s + strlen(s);
    while (s < stop)
    {
        int c = 0;
        size_t len = 0;
        if (!decode_utf8(s, stop, &c, &len) || len == 0) break;
        ixml_check_output_char(c);
        s += len;
    }
}

/** D03: the name of an element or attribute must be an xml name. */
static void ixml_check_name(const char *name)
{
    if (!xml_is_valid_name(name, false)) ixml_dynamic_error("D03", "the name %s is not a valid xml name", name);
}

/** The alternative of the first rule in the grammar. The last found alternative is first in the list. */
static YaepTreeNode *first_alternative(YaepTreeNode *n)
{
    YaepTreeNode *first = NULL;
    for (; n != NULL; n = n->val.alt.next)
    {
        YaepTreeNode *a = n->val.alt.node;
        // The alternatives are for the same nonterminal, every ixml rule gives an abstract node.
        assert(a->type == YAEP_ANODE);
        if (first == NULL || a->val.anode.position <= first->val.anode.position) first = a;
    }
    return first;
}

void collect_text(YaepTreeNode *n, MemBuffer *mb)
{
    if (n == NULL) return;
    IXMLDomWorkStack work = { NULL, 0, 0, NULL, NULL, false };
    dom_work_push(&work, n, NULL, NULL, 0, 0, false);
    while (work.size > 0)
    {
        YaepTreeNode *nn = work.items[--work.size].n;
        if (nn) collect_text_one(&work, nn, mb);
    }
    free(work.items);
}

static void collect_text_one(IXMLDomWorkStack *work, YaepTreeNode *n, MemBuffer *mb)
{
    if (n->type == YAEP_ANODE)
    {
        YaepAbstractNode *an = &n->val.anode;
        if (an->name[0] == '|' && an->name[1] == '+')
        {
            // The content to be inserted has been encoded in the rule name.
            // A hack yes. Does it work? Yes!
            if(an->name[2] == '#')
            {
                int value = (int)strtol(an->name+3, NULL, 16);
                ixml_check_output_char(value);
                UTF8Char utf8;
                size_t len = encode_utf8(value, &utf8);
                utf8.bytes[len] = 0;
                membuffer_append(mb, utf8.bytes);
            }
            else
            {
                ixml_check_output_text(an->name+2);
                membuffer_append(mb, an->name+2);
            }
        }
        else
        {
            // Normal node, collect its children, in order.
            size_t from = work->size;
            for (int i=0; an->children[i] != NULL; ++i)
            {
                dom_work_push(work, an->children[i], NULL, NULL, 0, 0, false);
            }
            dom_work_reverse_from(work, from);
        }
    }
    else
    if (n->type == YAEP_TERM)
    {
        YaepTerminalNode *at = &n->val.terminal;
        if (at->mark != '-')
        {
            ixml_check_output_char(at->code);
            UTF8Char utf8;
            size_t len = encode_utf8(at->code, &utf8);
            utf8.bytes[len] = 0;
            membuffer_append(mb, utf8.bytes);
        }
    }
    else
    if (n->type == YAEP_ALT)
    {
        // There is no room for the alternatives in the text of an attribute. Use the first one,
        // the parse is marked as ambiguous. A controlled ambiguity is not marked, it is an error.
        if (n->val.alt.packed && !ixml_dynamic_error_)
        {
            ixml_dynamic_error_ = strdup("dynamic error: a rule with =* is ambiguous inside an attribute");
        }
        dom_work_push(work, first_alternative(n), NULL, NULL, 0, 0, false);
    }
}

/** D06: the output must be well-formed xml, one root element and no text outside it,
    whitespace is fine. */
static void ixml_add_top(XmlDom *doc, XMQNode *n)
{
    if (xml_node_kind(n) == XML_DOM_ELEMENT && xml_dom_root_element(doc) != NULL)
    {
        ixml_dynamic_error("D06", "the output has more than one root element");
    }
    else if (xml_node_kind(n) != XML_DOM_ELEMENT)
    {
        const char *t = xml_node_content(n);
        for (; t && *t; t++)
        {
            if (*t != ' ' && *t != '\t' && *t != '\n' && *t != '\r')
            {
                ixml_dynamic_error("D06", "the output has text outside the root element");
                break;
            }
        }
    }
    xmq_dom_add_top(doc, n);
}

void generate_dom_from_yaep_node(XmlDom* doc, XMQNode* node, YaepTreeNode *n, YaepTreeNode *parent, int depth, int index)
{
    IXMLDomWorkStack work = { NULL, 0, 0, NULL, NULL, false };
    dom_work_push(&work, n, parent, node, depth, index, false);
    while (work.size > 0)
    {
        IXMLDomWork w = work.items[--work.size];
        if (w.end_element)
        {
            ixml_element_depth_--;
            continue;
        }
        if (w.alternative) ixml_generate_alternative(doc, &work, w.node, w.n, w.depth);
        else generate_dom_from_yaep_one(doc, &work, w.node, w.n, w.parent, w.depth, w.index);
    }
    ixml_flush_text(doc, &work);
    if (work.text) free_membuffer_and_free_content(work.text);
    free(work.items);
}

/** Add the collected text as one text node to its parent. */
static void ixml_flush_text(XmlDom *doc, IXMLDomWorkStack *work)
{
    if (!work->has_text) return;
    XMQNode *t = xml_node_new_text_len(doc, work->text->buffer_, work->text->used_);
    if (work->text_parent == NULL) ixml_add_top(doc, t);
    else xml_node_add_child(work->text_parent, t);
    work->text->used_ = 0;
    work->has_text = false;
}

/** Collect the text of a terminal or an insertion for the parent node. */
static void ixml_add_text(XmlDom *doc, IXMLDomWorkStack *work, XMQNode *node, const char *text, size_t len)
{
    if (work->has_text && work->text_parent != node) ixml_flush_text(doc, work);
    if (!work->text) work->text = new_membuffer();
    membuffer_append_region(work->text, text, text + len);
    work->text_parent = node;
    work->has_text = true;
}

/** Add an element to the parent node (NULL is the top level), after the collected text. */
static void ixml_add_node(XmlDom *doc, IXMLDomWorkStack *work, XMQNode *node, XMQNode *new_node)
{
    ixml_flush_text(doc, work);
    if (node == NULL) ixml_add_top(doc, new_node);
    else xml_node_add_child(node, new_node);
}

/** Set an attribute in the xmq namespace, eg xmq:hidden. */
static void ixml_set_xmq_attr(XMQNode *node, const char *name, const char *value)
{
    xml_node_set_attr_xmqns(node, name, value, NS_ANCESTOR("{xmq}" IXML_XMQ_NS), NULL);
}

/** Add the element of an ambiguity or of an alternative: the rule of an, or xmq:_ when an is NULL
    or a generated rule (|0 |1 ...). A rule that the grammar hides is marked with xmq:hidden, its
    children take its place when an alternative has been chosen. The end of the element is pushed
    as work. Returns NULL if the nesting is too deep. */
static XMQNode *ixml_add_ambiguity_element(XmlDom *doc, IXMLDomWorkStack *work, XMQNode *node, YaepAbstractNode *an,
                                           bool ambiguous, bool alternative)
{
    if (ixml_element_depth_ >= XMQ_MAX_NESTING_DEPTH)
    {
        if (!ixml_dynamic_error_) ixml_dynamic_error_ = strdup(IXML_TOO_DEEP_MSG);
        return NULL;
    }
    ixml_element_depth_++;
    bool named = an != NULL && an->name[0] != '|';
    if (named) ixml_check_name(an->name);
    XMQNode *new_node = xml_node_new_element(doc, named ? an->name : "_", NULL);
    ixml_add_node(doc, work, node, new_node);
    if (!named) xml_node_apply_xmqns(new_node, NS_ANCESTOR("{xmq}" IXML_XMQ_NS));
    if (ambiguous) ixml_set_xmq_attr(new_node, "ambiguous", "");
    if (alternative) ixml_set_xmq_attr(new_node, "alternative", "");
    if (!named || an->mark == '-') ixml_set_xmq_attr(new_node, "hidden", "");
    dom_work_push(work, NULL, NULL, NULL, 0, 0, true);
    return new_node;
}

/** The only child of the alternative n if it is a rule with a name that gives an element (or would
    if it was not hidden), or an ambiguity of such a rule. Otherwise NULL. */
static YaepTreeNode *ixml_single_named_child(YaepTreeNode *n)
{
    YaepTreeNode *single = NULL;
    for (YaepTreeNode **c = n->val.anode.children; *c != NULL; ++c)
    {
        // A not operator gives nothing.
        if ((*c)->type == YAEP_ANODE && !strncmp((*c)->val.anode.name, "|!", 2)) continue;
        if (single) return NULL;
        single = *c;
    }
    if (!single) return NULL;
    YaepTreeNode *a = single->type == YAEP_ALT ? single->val.alt.node : single;
    if (a->type != YAEP_ANODE || a->val.anode.name[0] == '|' || a->val.anode.mark == '@') return NULL;
    return single;
}

/** Push the children of n, to be generated in order into node. */
static void ixml_push_children(IXMLDomWorkStack *work, YaepTreeNode *n, XMQNode *node, int depth)
{
    size_t from = work->size;
    for (int i=0; n->val.anode.children[i] != NULL; ++i)
    {
        dom_work_push(work, n->val.anode.children[i], n, node, depth, i, false);
    }
    dom_work_reverse_from(work, from);
}

/** The alternatives n of an ambiguous rule: the element of the rule marked with xmq:ambiguous,
    with a child marked with xmq:alternative for each parse, in the order of the rule. */
static void ixml_generate_ambiguous(XmlDom *doc, IXMLDomWorkStack *work, XMQNode *node, YaepTreeNode *n, int depth, bool alternative)
{
    YaepTreeNode *first = first_alternative(n);
    if (first->val.anode.mark == '@')
    {
        // An attribute has no room for the alternatives, use the first one.
        dom_work_push(work, first, n, node, depth, 0, false);
        return;
    }
    XMQNode *new_node = ixml_add_ambiguity_element(doc, work, node, &first->val.anode, true, alternative);
    if (!new_node) return;

    // The work is popped from the end: push the highest position first, and for the same
    // position (the same rule with its input split differently) the last found first.
    size_t from = work->size;
    for (YaepTreeNode *alt = n; alt != NULL; alt = alt->val.alt.next)
    {
        dom_work_push(work, alt->val.alt.node, n, new_node, depth+1, 0, false);
        work->items[work->size-1].alternative = true;
        for (size_t i = work->size-1; i > from; --i)
        {
            IXMLDomWork *a = &work->items[i-1], *b = &work->items[i];
            if (a->n->val.anode.position >= b->n->val.anode.position) break;
            IXMLDomWork tmp = *a;
            *a = *b;
            *b = tmp;
        }
    }
}

/** An alternative that is a single named rule is the element of that rule, other alternatives
    are an xmq:_ with the position of the alternative in its rule. */
static void ixml_generate_alternative(XmlDom *doc, IXMLDomWorkStack *work, XMQNode *node, YaepTreeNode *n, int depth)
{
    YaepTreeNode *child = ixml_single_named_child(n);
    if (child && child->type == YAEP_ALT)
    {
        ixml_generate_ambiguous(doc, work, node, child, depth, true);
        return;
    }
    XMQNode *new_node = ixml_add_ambiguity_element(doc, work, node, child ? &child->val.anode : NULL, false, true);
    if (!new_node) return;
    if (!child)
    {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", n->val.anode.position);
        ixml_set_xmq_attr(new_node, "position", buf);
    }
    ixml_push_children(work, child ? child : n, new_node, depth+1);
}

/** Generate the dom for the tree node n, the work for its children is pushed in order. */
static void generate_dom_from_yaep_one(XmlDom* doc, IXMLDomWorkStack *work, XMQNode* node, YaepTreeNode *n, YaepTreeNode *parent, int depth, int index)
{
    // An empty translation, eg of a symbol that derives the empty string, gives nothing.
    if (n == NULL || n->type == YAEP_NIL) return;
    if (n->type == YAEP_TERM && n->val.terminal.code == -1) return;
    if (n->type == YAEP_ANODE)
    {
        YaepAbstractNode *an = &n->val.anode;

        if (an != NULL && an->name != NULL)
        {
            if (an->name[0] == '|' && an->name[1] == '!')
            {
                // The content is a not lookahead node. Discard it.
            }
            else if (an->name[0] == '|' && an->name[1] == '+')
            {
                // The content to be inserted has been encoded in the rule name.
                // A hack yes. Does it work? Yes!
                // Note: a |+// name used to create a comment node that was then
                // overwritten (and leaked) by the text node below, the text is kept.
                if(an->name[2] == '#')
                {
                    int value = (int)strtol(an->name+3, NULL, 16);
                    ixml_check_output_char(value);
                    UTF8Char c;
                    size_t len = encode_utf8(value, &c);
                    ixml_add_text(doc, work, node, c.bytes, len);
                }
                else
                {
                    ixml_check_output_text(an->name+2);
                    ixml_add_text(doc, work, node, an->name+2, strlen(an->name+2));
                }
            }
            else if (an->mark != '-')
            {
                if (an->mark == '@')
                {
                    // This should become an attribute.
                    MemBuffer *mb = new_membuffer();
                    collect_text(n, mb);
                    membuffer_append_null(mb);
                    ixml_check_name(an->name);
                    if (!strcmp(an->name, "xmlns"))
                    {
                        ixml_dynamic_error("D07", "an attribute can not be named xmlns");
                    }
                    if (!node || xml_node_kind(node) != XML_DOM_ELEMENT)
                    {
                        // D05: there is no element for the attribute, eg the root is an attribute.
                        ixml_dynamic_error("D05", "the attribute %s is not inside an element", an->name);
                    }
                    // It is a dynamic error (D02) if an element gets the same attribute twice.
                    else if (xml_node_get_attr(node, an->name, NULL))
                    {
                        ixml_dynamic_error("D02", "the attribute %s occurs more than once on an element", an->name);
                    }
                    else if (node && xml_node_kind(node) == XML_DOM_ELEMENT)
                    {
                        xml_node_set_attr(node, an->name, NULL, mb->buffer_);
                    }
                    free_membuffer_and_free_content(mb);
                }
                else
                {
                    // Normal node that should be generated.
                    ixml_check_name(an->name);
                    if (ixml_element_depth_ >= XMQ_MAX_NESTING_DEPTH)
                    {
                        // Like the other parsers, deeper nesting is an error.
                        if (!ixml_dynamic_error_) ixml_dynamic_error_ = strdup(IXML_TOO_DEEP_MSG);
                        return;
                    }
                    ixml_element_depth_++;
                    XMQNode* new_node = xml_node_new_element(doc, an->name, NULL);
                    ixml_add_node(doc, work, node, new_node);

                    // The element depth is decremented when the children are done.
                    dom_work_push(work, NULL, NULL, NULL, 0, 0, true);
                    size_t from = work->size;
                    for (int i=0; an->children[i] != NULL; ++i)
                    {
                        dom_work_push(work, an->children[i], n, new_node, depth+1, i, false);
                    }
                    dom_work_reverse_from(work, from);
                }
            }
            else
            {
                // Skip anonymous node whose name starts with / and deleted nodes with mark=-
                size_t from = work->size;
                for (int i=0; an->children[i] != NULL; ++i)
                {
                    dom_work_push(work, an->children[i], n, node, depth+1, i, false);
                }
                dom_work_reverse_from(work, from);
            }
        }
    }
    else if (n->type == YAEP_ALT)
    {
        ixml_generate_ambiguous(doc, work, node, n, depth, false);
    }
    else
    if (n->type == YAEP_TERM)
    {
        YaepTerminalNode *at = &n->val.terminal;
        if (at->mark != '-')
        {
            ixml_check_output_char(at->code);
            UTF8Char utf8;
            size_t len = encode_utf8(at->code, &utf8);
            utf8.bytes[len] = 0;
            ixml_add_text(doc, work, node, utf8.bytes, len);
        }
    }
    else
    {
        for (int i=0; i<depth; ++i) printf("    ");
        printf("[%d] ", index);
        printf("WOOT %s\n", node_yaep_type_to_string(n->type));
    }
}

/** Records the trace events of a yaep parse into a trace document, see xmqTakeIXMLTrace. */
typedef struct
{
    XMQDoc *trace;
    XmlDom *dom;
    XMQNode *grammar, *input, *steps, *tree;
    // The tree nodes by build step, nodes[step-1], to add the cost and chosen.
    XMQNode **nodes;
    int num_nodes, nodes_size;
} IXMLTraceRecorder;

/** The tree node added at step, or NULL. */
static XMQNode *trace_node(IXMLTraceRecorder *r, int step)
{
    if (step < 1 || step > r->num_nodes) return NULL;
    return r->nodes[step-1];
}

static XMQNode *trace_add(IXMLTraceRecorder *r, XMQNode *parent, const char *name)
{
    XMQNode *e = xml_node_new_element(r->dom, name, NULL);
    xml_node_append_child(parent, e);
    return e;
}

static void trace_set_int(XMQNode *e, const char *name, int value)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", value);
    xml_node_set_attr(e, name, NULL, buf);
}

/** A token is written like '1' by yaep, store it without the quotes: 1. Others, eg #a and ω, as they are. */
static void trace_add_token_text(IXMLTraceRecorder *r, XMQNode *e, const char *token)
{
    size_t len = strlen(token);
    if (len >= 3 && token[0] == '\'' && token[len-1] == '\'')
    {
        xml_node_append_child(e, xml_node_new_text_len(r->dom, token+1, len-2));
    }
    else
    {
        xml_node_append_child(e, xml_node_new_text(r->dom, token));
    }
}

static void trace_event(YaepParseRun *pr, YaepTraceEvent *ev)
{
    IXMLTraceRecorder *r = (IXMLTraceRecorder*)pr->trace_data;
    XMQNode *e = NULL;
    switch (ev->kind)
    {
    case YAEP_TRACE_RULE:
        e = trace_add(r, r->grammar, "rule");
        xml_node_set_attr(e, "name", NULL, ev->lhs);
        xml_node_set_attr(e, "rhs", NULL, ev->matched);
        break;
    case YAEP_TRACE_TOKEN:
        e = trace_add(r, r->input, "token");
        trace_set_int(e, "pos", ev->pos);
        trace_add_token_text(r, e, ev->token);
        e = trace_add(r, r->steps, "read");
        trace_set_int(e, "pos", ev->pos);
        break;
    case YAEP_TRACE_ITEM:
        e = trace_add(r, r->steps, "item");
        trace_set_int(e, "id", ev->id);
        trace_set_int(e, "from", ev->from);
        trace_set_int(e, "to", ev->to);
        xml_node_set_attr(e, "state", NULL, ev->state);
        xml_node_set_attr(e, "rule", NULL, ev->lhs);
        xml_node_set_attr(e, "matched", NULL, ev->matched);
        xml_node_set_attr(e, "expected", NULL, ev->expected);
        break;
    case YAEP_TRACE_TREE:
        e = trace_add(r, r->tree, "node");
        trace_set_int(e, "step", ev->step);
        trace_set_int(e, "parent", ev->parent);
        trace_set_int(e, "id", ev->id);
        trace_set_int(e, "from", ev->from);
        trace_set_int(e, "to", ev->to);
        xml_node_set_attr(e, "rule", NULL, ev->lhs);
        xml_node_set_attr(e, "rhs", NULL, ev->matched);
        xml_node_set_attr(e, "chosen", NULL, "no");
        if (ev->step > r->nodes_size)
        {
            r->nodes_size = ev->step * 2;
            r->nodes = (XMQNode**)realloc(r->nodes, r->nodes_size * sizeof(XMQNode*));
        }
        for (; r->num_nodes < ev->step; r->num_nodes++) r->nodes[r->num_nodes] = NULL;
        r->nodes[ev->step-1] = e;
        break;
    case YAEP_TRACE_COST:
        if ((e = trace_node(r, ev->step))) trace_set_int(e, "cost", ev->cost);
        break;
    case YAEP_TRACE_CHOSEN:
        if ((e = trace_node(r, ev->step)))
        {
            xml_node_set_attr(e, "chosen", NULL, "yes");
            trace_set_int(e, "tree-parent", ev->parent);
        }
        break;
    }
}

static void trace_recorder_start(IXMLTraceRecorder *r, YaepParseRun *run)
{
    r->trace = xmq_new_doc();
    r->dom = r->trace->dom_;
    XMQNode *root = xml_node_new_element(r->dom, "trace", NULL);
    xml_dom_set_root_element(r->dom, root);
    xml_node_set_attr(root, "engine", NULL, "yaep");
    r->grammar = trace_add(r, root, "grammar");
    r->input = trace_add(r, root, "input");
    r->steps = trace_add(r, root, "steps");
    r->tree = trace_add(r, root, "tree");
    r->nodes = NULL;
    r->num_nodes = r->nodes_size = 0;
    run->trace_event = trace_event;
    run->trace_data = r;
}

/** Stop recording and hand the trace over to doc. */
static void trace_recorder_stop(IXMLTraceRecorder *r, YaepParseRun *run, XMQDoc *doc)
{
    run->trace_event = NULL;
    run->trace_data = NULL;
    free(r->nodes);
    r->nodes = NULL;
    if (doc->ixml_trace_) xmqFreeDoc(doc->ixml_trace_);
    r->trace->root_ = xml_dom_root_element(r->dom);
    doc->ixml_trace_ = r->trace;
}

char *xmqIXMLFromDoc(XMQDoc *grammar, char **error)
{
    // error can be NULL when the caller does not want the message.
    char *message = NULL;
    char *text = grammar ? ixml_text_from_xml_grammar(xmq_get_dom(grammar), &message) : NULL;
    if (error) *error = message;
    else free(message);
    return text;
}

char *xmqTakeIXMLCompletions(XMQDoc *doc)
{
    if (!doc) return NULL;
    char *c = doc->ixml_completions_;
    doc->ixml_completions_ = NULL;
    return c;
}

XMQDoc *xmqTakeIXMLTrace(XMQDoc *doc)
{
    if (!doc) return NULL;
    XMQDoc *trace = doc->ixml_trace_;
    doc->ixml_trace_ = NULL;
    return trace;
}

/**
    The content parsed with an ixml grammar must be valid UTF-8 (with code points up to #10ffff),
    since the content scan and the yaep tokenizer index tables by code point.
    If not, the doc gets a failure document (unless fail silent) and an error, true is returned.
*/
static bool ixml_reject_invalid_utf8(XMQDoc *doc, const char *start, const char *stop, int flags)
{
    size_t bad_len = 0;
    const char *bad = find_invalid_utf8(start, stop, &bad_len);
    if (!bad) return false;

    int line = 1, col = 1, pos = 1;
    for (const char *k = start; k < bad; ++k)
    {
        if ((*k & 0xc0) == 0x80) continue;
        pos++;
        if (*k == '\n') { line++; col = 1; }
        else col++;
    }
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "ixml:%d:%d: invalid UTF-8:", line, col);
    for (size_t k = 0; k < bad_len && n > 0 && (size_t)n < sizeof(buf); ++k)
    {
        n += snprintf(buf+n, sizeof(buf)-n, " 0x%02X", (unsigned char)bad[k]);
    }

    XmlDom *new_doc = xml_dom_new();
    if (!(flags & XMQ_FLAG_IXML_FAIL_SILENT))
    {
        XMQNode *root = xml_node_new_element(new_doc, "ixml", NULL);
        xml_dom_set_root_element(new_doc, root);
        XmlNs *ns = xml_ns_declare(root, "ixml", "http://invisiblexml.org/NS");
        xml_node_set_attr(root, "state", ns, "failed");
        add_key_string(new_doc, root, "info", buf);
        add_key_number(new_doc, root, "line", line);
        add_key_number(new_doc, root, "column", col);
        add_key_number(new_doc, root, "pos", pos);
    }
    xml_dom_free(doc->dom_);
    xmq_set_dom(doc, new_doc);

    free((void*)doc->error_);
    doc->error_ = strdup(buf);
    doc->errno_ = XMQ_ERROR_INVALID_UTF8;
    return true;
}

/** Give the ixml grammar to yaep and parse the content. Returns false if yaep rejected the grammar, otherwise *rc is the result of yaepParse. */
static bool ixml_read_grammar_and_parse(XMQDoc *doc, XMQDoc *ixml_grammar, XMQParseState *state,
                                        const char *start, const char *stop, int flags, int *rc)
{
    YaepGrammar *grammar = xmq_get_yaep_grammar(ixml_grammar);
    YaepParseRun *run = xmq_get_yaep_parse_run(ixml_grammar);

    int r = ixml_add_grammar_to_yaep(state, run);

    if (r != 0)
    {
        // The grammar was checked when it was read, so this should not happen. Do not
        // longjmp to state->error_handler here, it belongs to the grammar reading that
        // has returned.
        fprintf(stderr, "xmq: internal error generating yaep grammar from ixml grammar %s\n", yaep_error_message(grammar));
        return false;
    }

    run->one_parse_p = (flags & XMQ_FLAG_IXML_ALL_PARSES) == 0;
    run->cost_p = false;

    if (state->ixml_costs_enabled || state->ixml_prios_enabled)
    {
        verbose("xmq=", "ixml rule costs and priorities are used to resolve ambigiuity");
        // A rule has a cost (=<) or an alternative has a priority ({[xmq prefer]}). Find all
        // parses and pick the best.
        run->one_parse_p = false;
        run->cost_p = true;
    }

    // If we are compiling again with the same grammar.
    yaepResetParseRun(run);

    run->buffer_start = start;
    run->buffer_stop = stop;

    run->syntax_error = handle_yaep_syntax_error;
    // The document gets the completions, from the normal parse.
    free(doc->ixml_completions_);
    doc->ixml_completions_ = NULL;
    run->at_end = (flags & XMQ_FLAG_IXML_COMPLETE) ? complete_at_end : NULL;
    run->at_end_data = doc;

    // Parse source content using the yaep grammar, previously generated from the ixml source.
    *rc = yaepParse(run, grammar);
    return true;
}

bool xmq_parse_buffer_with_ixml(XMQDoc *doc, const char *start, const char *stop, XMQDoc *ixml_grammar, int flags)
{
    bool ok = false;

    if (!doc || !start || !ixml_grammar) return false;
    if (!stop) stop = start+strlen(start);

    if (ixml_reject_invalid_utf8(doc, start, stop, flags)) return false;

    XMQParseState *state = xmq_get_xmq_parse_state(ixml_grammar);

    // Now add all character terminals in the content (not yet added) to the grammar,
    // the charsets are class terminals that these terminals are members of.
    scan_content_add_terminals(state, start, stop);

    // Record the parse into a trace document (xmq --traceixml=file).
    IXMLTraceRecorder recorder;
    bool tracing = (flags & XMQ_FLAG_IXML_TRACE) != 0;
    if (tracing) trace_recorder_start(&recorder, xmq_get_yaep_parse_run(ixml_grammar));

    ixml_print_grammar(state);

    YaepParseRun *run = xmq_get_yaep_parse_run(ixml_grammar);
    YaepGrammar *grammar = xmq_get_yaep_grammar(ixml_grammar);
    int rc = 0;
    if (!ixml_read_grammar_and_parse(doc, ixml_grammar, state, start, stop, flags, &rc)) return false;
    run->at_end = NULL;
    run->at_end_data = NULL;

    // The completions are kept also when the document is cleared below.
    char *completions = doc->ixml_completions_;
    doc->ixml_completions_ = NULL;

    if (rc && !run->failure)
    {
        // A yaep error that is not a syntax error has no failure document.
        xmqClearDoc(doc);
        free((void*)doc->error_);
        doc->error_ = strdup(yaep_error_message(grammar));
        doc->errno_ = XMQ_ERROR_IXML_SYNTAX_ERROR;
        ok = false;
    }
    else if (rc)
    {
        // There was an error, pick the generated error tree.
        if (flags & XMQ_FLAG_IXML_FAIL_SILENT)
        {
            // Create an empty document.
            xmqClearDoc(doc);

            // Free the unused failure document.
            xml_dom_free(run->failure->dom_);
            xmq_set_dom(run->failure, NULL);
            ok = false;
        }
        else
        {
            xml_dom_free(doc->dom_);
            // Copy the generated failure document as output.
            xmq_set_dom(doc, run->failure->dom_);
            xmq_set_dom(run->failure, NULL);
            ok = false;
        }
    }
    else
    {
        // IXML parse was fine, generate a DOM from the yaep tree.
        ixml_element_depth_ = 0;
        generate_dom_from_yaep_node(doc->dom_, NULL, run->root, NULL, 0, 0);
        doc->root_ = xml_dom_root_element(doc->dom_);
        if (doc->root_ == NULL)
        {
            // D06: everything was hidden, there is no root element.
            ixml_dynamic_error("D06", "the output has no root element");
        }
        ok = true;
        if (ixml_dynamic_error_)
        {
            // A dynamic error in the serialization, eg a duplicate attribute (D02).
            // The output is a failure document like for a syntax error.
            XmlDom *new_doc = xml_dom_new();
            if (!(flags & XMQ_FLAG_IXML_FAIL_SILENT))
            {
                XMQNode *root = xml_node_new_element(new_doc, "ixml", NULL);
                xml_dom_set_root_element(new_doc, root);
                XmlNs *ns = xml_ns_declare(root, "ixml", "http://invisiblexml.org/NS");
                xml_node_set_attr(root, "state", ns, "failed");
                add_key_string(new_doc, root, "info", ixml_dynamic_error_);
            }
            xml_dom_free(doc->dom_);
            xmq_set_dom(doc, new_doc);
            free(ixml_dynamic_error_);
            ixml_dynamic_error_ = NULL;
            run->ambiguous_p = false;
            ok = false;
        }
    }

    // A result gets ixml:state="ambiguous", "version-mismatch" or both separated by space,
    // as the ixml specification says. A failure document has ixml:state="failed".
    bool version_mismatch = ok && state->ixml_version_mismatch;
    if (run->ambiguous_p || version_mismatch)
    {
        XMQNode *element = xml_dom_root_element(doc->dom_);
        if (element)
        {
            XmlNs *ns = xml_ns_lookup_prefix(element, "ixml");
            if (ns == NULL)
            {
                ns = xml_ns_declare(element, "ixml", "http://invisiblexml.org/NS");
            }
            char value[64];
            value[0] = 0;
            if (run->ambiguous_p) strcat(value, " ambiguous");
            if (version_mismatch) strcat(value, " version-mismatch");
            xml_node_set_attr(element, "state", ns, value+1);
        }
    }

    if (run->root)
    {
        yaepFreeTree(run->root);
        run->root = NULL;
    }

    if (tracing) trace_recorder_stop(&recorder, xmq_get_yaep_parse_run(ixml_grammar), doc);
    doc->ixml_completions_ = completions;

    return ok;
}

bool xmq_parse_file_with_ixml(XMQDoc *doc, const char *file_name, XMQDoc *ixml_grammar, int flags)
{
    const char *buffer;
    size_t buffer_len = 0;
    bool ok = load_file(doc, file_name, &buffer_len, &buffer);

    if (!ok) return false;

    ok = xmq_parse_buffer_with_ixml(doc, buffer, buffer+buffer_len, ixml_grammar, flags);

    free((char*)buffer);

    return ok;
}

#else // XMQ_NO_IXML

bool xmq_parse_buffer_ixml(XMQDoc *ixml_grammar, const char *start, const char *stop, int flags)
{
    (void)start; (void)stop; (void)flags;
    return xmq_set_doc_error_excluded(ixml_grammar, "ixml", "XMQ_NO_IXML");
}

bool xmq_parse_buffer_with_ixml(XMQDoc *doc, const char *start, const char *stop, XMQDoc *ixml_grammar, int flags)
{
    (void)start; (void)stop; (void)ixml_grammar; (void)flags;
    return xmq_set_doc_error_excluded(doc, "ixml", "XMQ_NO_IXML");
}

char *xmqIXMLFromDoc(XMQDoc *grammar, char **error)
{
    (void)grammar;
    if (error) *error = strdup("ixml is not compiled in (XMQ_NO_IXML)");
    return NULL;
}

char *xmqTakeIXMLCompletions(XMQDoc *doc)
{
    (void)doc;
    return NULL;
}

XMQDoc *xmqTakeIXMLTrace(XMQDoc *doc)
{
    (void)doc;
    return NULL;
}

bool xmq_parse_file_with_ixml(XMQDoc *doc, const char *file_name, XMQDoc *ixml_grammar, int flags)
{
    (void)file_name; (void)ixml_grammar; (void)flags;
    return xmq_set_doc_error_excluded(doc, "ixml", "XMQ_NO_IXML");
}

#endif // XMQ_NO_IXML

char *xmqCompactQuote(const char *content)
{
#ifdef XMQ_NO_XMQ_PRINTING
    (void)content;
    return NULL;
#else
    MemBuffer *mb = new_membuffer();

    XMQOutputSettings os;
    memset(&os, 0, sizeof(os));
    os.compact = true;
    os.escape_newlines = true;
    os.output_buffer = mb;
    os.content.writer_state = os.output_buffer;
    os.content.write = write_print_memory;
    os.error.writer_state = os.output_buffer;
    os.error.write = write_print_memory;
    os.explicit_space = " ";
    os.explicit_tab = "\t";

    XMQPrintState ps;
    memset(&ps, 0, sizeof(ps));
    ps.output_settings = &os;

    XmlDom *tmp = xml_dom_new();
    XMQNode *node = xml_node_new_text(tmp, content);
    print_value(&ps , node, NULL, NULL, LEVEL_ELEMENT_VALUE, false);
    xml_node_free(node);
    xml_dom_free(tmp);

    membuffer_append_null(mb);

    return free_membuffer_but_return_trimmed_content(mb);
#endif
}


XMQStatus xmqNewLineConfig(XMQLineConfig **lc)
{
    if (!lc) return XMQ_ERROR_BAD_VALUE;
    *lc = (XMQLineConfig*)calloc(1, sizeof(XMQLineConfig));
    return *lc ? XMQ_OK : XMQ_ERROR_OOM;
}

void xmqFreeLineConfig(XMQLineConfig *lc)
{
    free(lc);
}

void xmqSetLineHumanReadable(XMQLineConfig *lc, bool enabled)
{
    lc->human_readable_ = enabled;
}

char *xmqLineDoc(XMQLineConfig *lc, XMQDoc *doc)
{
    XMQOutputSettings *settings = xmq_new_output_settings();
    if (!settings) return NULL;
    xmqSetCompact(settings, true);
    xmqSetEscapeNewlines(settings, true);
    xmqSetFinalNewline(settings, false);
    xmqSetColorMode(settings, XMQ_MONO);
    xmqSetOutputFormat(settings, XMQ_CONTENT_XMQ);
    xmqSetRenderFormat(settings, XMQ_RENDER_PLAIN);

    char *start, *stop;
    xmqSetupPrintMemory(settings, &start, &stop);
    xmqPrint(doc, settings);

    xmqFreeOutputSettings(settings);

    return start;
}

/**
    Advance *ap past the arguments that the printf format consumes. A va_list given to
    vsnprintf is indeterminate afterwards (it is advanced on x86_64 linux but not on arm64
    macos), so the format is printed from a copy and the arguments are skipped here.
*/
static void skip_printf_args(const char *format, va_list *ap)
{
    for (const char *i = format; *i; i++)
    {
        if (*i != '%') continue;
        i++;
        if (*i == '%') continue;
        // Flags.
        while (*i && strchr("-+ #0'", *i)) i++;
        // Width.
        if (*i == '*') { (void)va_arg(*ap, int); i++; }
        else while (*i >= '0' && *i <= '9') i++;
        // Precision.
        if (*i == '.')
        {
            i++;
            if (*i == '*') { (void)va_arg(*ap, int); i++; }
            else while (*i >= '0' && *i <= '9') i++;
        }
        // Length modifier.
        int len = 0; // 0 int, 1 long, 2 long long, 3 size_t, 4 intmax_t, 5 ptrdiff_t, 6 long double
        if (*i == 'h') { i++; if (*i == 'h') i++; }
        else if (*i == 'l') { i++; len = 1; if (*i == 'l') { i++; len = 2; } }
        else if (*i == 'z') { i++; len = 3; }
        else if (*i == 'j') { i++; len = 4; }
        else if (*i == 't') { i++; len = 5; }
        else if (*i == 'L') { i++; len = 6; }
        // Conversion.
        switch (*i)
        {
        case 'd': case 'i': case 'o': case 'u': case 'x': case 'X': case 'c':
            if (len == 1) (void)va_arg(*ap, long);
            else if (len == 2) (void)va_arg(*ap, long long);
            else if (len == 3) (void)va_arg(*ap, size_t);
            else if (len == 4) (void)va_arg(*ap, intmax_t);
            else if (len == 5) (void)va_arg(*ap, ptrdiff_t);
            else (void)va_arg(*ap, int);
            break;
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A':
            if (len == 6) (void)va_arg(*ap, long double);
            else (void)va_arg(*ap, double);
            break;
        case 's': case 'p': case 'n':
            (void)va_arg(*ap, void*);
            break;
        case 0:
            return;
        default:
            break;
        }
    }
}

char *xmq_line_vprintf_hr(XMQLineConfig *lc, const char *element_name, va_list ap);
char *xmq_line_vprintf_hr(XMQLineConfig *lc, const char *element_name, va_list ap_in)
{
    // A local copy, so that its address can be given to skip_printf_args.
    va_list ap;
    va_copy(ap, ap_in);

    // Lets check that last character. We can have:
    // 1) A complete xmq object.
    //    debug("xmq{", "alfa=", "%d", 42, "}");
    //    logs as: (xmq) alfa=42
    // 2) A single string.
    //    debug("xmq=", "size=%zu name=%s", the_size, the_name);
    //    logs as: (xmq) size=42 name=info
    // 3) Forgot to indicate { or =.
    //    debug("Fix me!");
    //    logs as: (log) Fix me!

    char c = element_name[strlen(element_name)-1];

    char module[256];
    snprintf(module, 256, "(%.*s) ", (int)strlen(element_name)-1, element_name);

    if (c != '{')
    {
        MemBuffer *mb = new_membuffer();
        const char *format;
        if ( c != '=')
        {
            // User forgot to indicate either { or =.
            format = element_name;
            membuffer_append(mb, "(log) ");
        }
        else
        {
            format = va_arg(ap, const char *);
        }
        char *buf = buf_vsnprintf(format, ap);
        va_end(ap);
        membuffer_append(mb, buf);
        free(buf);
        membuffer_prefix_lines(mb, module);
        membuffer_append_null(mb);
        return free_membuffer_but_return_trimmed_content(mb);
    }

    MemBuffer *mb = new_membuffer();

    char *buf = (char*)malloc(1024);
    size_t buf_size = 1024;
    memset(buf, 0, buf_size);

    bool first = true;

    for (;;)
    {
        const char *key = va_arg(ap, const char*);
        if (!key) break;
        if (*key == '}') break;

        size_t kl = strlen(key);

        if (!first)
        {
            membuffer_append(mb, " ");
        }
        first = false;

        if (key[kl-1] != '=')
        {
            warning("xmq.warn=", "Warning erroneous api usage! Line printf key \"%s\" does not end with = sign!", key);
            break;
        }

        membuffer_append_region(mb, key, key+kl-1);
        membuffer_append(mb, ":");

        const char *format = va_arg(ap, const char *);
        free(buf);
        buf = buf_vsnprintf(format, ap);
        skip_printf_args(format, &ap);
        membuffer_append(mb, buf);
    }

    free(buf);
    va_end(ap);

    membuffer_prefix_lines(mb, module);
    membuffer_append_null(mb);

    return free_membuffer_but_return_trimmed_content(mb);
}

char *xmq_line_vprintf_xmq(XMQLineConfig *lc, const char *element_name, va_list ap);
char *xmq_line_vprintf_xmq(XMQLineConfig *lc, const char *element_name, va_list ap_in)
{
    // A local copy, so that its address can be given to skip_printf_args.
    va_list ap;
    va_copy(ap, ap_in);

    // Lets check that last character. We can have:
    // 1) A complete xmq object.
    //    debug("xmq.cli{", "alfa=", "%d", 42, "}");
    //    logs as: xmq.cli{alfa=42}
    // 2) A single string.
    //    debug("xmq.cli=", "size=%zu name=%s", the_size, the_name);
    //    logs as: xmq.cli='size=42 name=info'
    // 3) Forgot to indicate { or =.
    //    debug("Fix me!");
    //    logs as: log='Fix me!'

    char c = element_name[strlen(element_name)-1];

    if (c != '{')
    {
        MemBuffer *mb = new_membuffer();
        const char *format;
        if ( c != '=')
        {
            // User forgot to indicate either { or =.
            format = element_name;
            membuffer_append(mb, "log=");
        }
        else
        {
            format = va_arg(ap, const char *);
            membuffer_append(mb, element_name);
        }
        char *buf = buf_vsnprintf(format, ap);
        va_end(ap);
        char *q = xmqCompactQuote(buf);
        free(buf);
        membuffer_append(mb, q);
        free(q);
        membuffer_append_null(mb);
        return free_membuffer_but_return_trimmed_content(mb);
    }

    MemBuffer *mb = new_membuffer();
    membuffer_append(mb, element_name);

    char *buf = (char*)malloc(1024);
    size_t buf_size = 1024;
    memset(buf, 0, buf_size);

    for (;;)
    {
        const char *key = va_arg(ap, const char*);
        if (!key) break;
        if (*key == '}') break;

        size_t kl = strlen(key);
        char last = membuffer_back(mb);
        if (last != '"' && last != '\'' && last != '(' && last != ')'  && last != '{' && last != '}')
        {
            membuffer_append(mb, " ");
        }

        if (key[kl-1] != '=')
        {
            warning("xmq.warn=", "Warning erroneous api usage! Line printf key \"%s\" does not end with = sign!", key);
            break;
        }

        // The key has an = sign at the end. E.g. size=
        membuffer_append(mb, key);
        const char *format = va_arg(ap, const char *);
        free(buf);
        buf = buf_vsnprintf(format, ap);
        skip_printf_args(format, &ap);

        char *quote = xmqCompactQuote(buf);
        membuffer_append(mb, quote);
        free(quote);
    }

    free(buf);
    va_end(ap);
    membuffer_append(mb, "}");
    membuffer_append_null(mb);

    return free_membuffer_but_return_trimmed_content(mb);
}

char *xmqLineVPrintf(XMQLineConfig *lc, const char *element_name, va_list ap)
{
    if (lc->human_readable_)
    {
        return xmq_line_vprintf_hr(lc, element_name, ap);
    }
    return xmq_line_vprintf_xmq(lc, element_name, ap);
}

char *xmqLinePrintf(XMQLineConfig *lc, const char *element_name, ...)
{
    va_list ap;
    va_start(ap, element_name);

    char *v = xmqLineVPrintf(lc, element_name, ap);

    va_end(ap);

    return v;
}

#if !defined(XMQ_NO_LIBXSLT) || !defined(XMQ_NO_XSD)

/** The base url of a document, against which the relative uris in it are resolved (xsl:import,
    xsl:include, document(), xs:include...): the url of its dom, or else its source name,
    which xmqParseFile and xmqParseFileWithType set to the file name, like libxml2 sets the
    url of a document it reads from a file. Stdin (-) has no base, nor has a document
    without a source name; then relative uris are relative to the current directory. */
static const char *xmq_doc_base_url(XMQDoc *doq, XmlDom *dom)
{
    if (dom && xml_dom_url(dom)) return xml_dom_url(dom);
    if (doq && doq->source_name_ && strcmp(doq->source_name_, "-")) return doq->source_name_;
    return NULL;
}

/** The native dom of an xmq document, taken over (the document is left empty). */
static XmlDom *xmq_take_dom(XMQDoc *doq, const char *url)
{
    XmlDom *dom = xmq_get_dom(doq);
    if (!dom) return NULL;
    xmq_set_dom(doq, NULL);
    if (url && !xml_dom_url(dom)) xml_dom_set_url(dom, url);
    return dom;
}

static void xmq_set_doc_error(XMQDoc *doq, MemBuffer *mb)
{
    if (!doq || !mb) return;
    membuffer_append_null(mb);
    char *msg = free_membuffer_but_return_trimmed_content(mb);
    if (!*msg)
    {
        free(msg);
        return;
    }
    free((void*)doq->error_);
    doq->error_ = msg;
}

#endif

/////////////////////////////////////////////////////////////////////////////////////
// XSLT: the native port of libxslt for version 1.0 (parts/xml_libxslt1_*), and the engine
// for XSLT 3.0 (parts/xml_xslt30_*) for the versions 2.0 and later.

#ifndef XMQ_NO_LIBXSLT

struct XMQXslt
{
    XmlLibxslt1Stylesheet *style;
#ifdef XML_XSLT30_MODULE
    Xslt30Stylesheet *style30; // One of style and style30 is set.
#endif
    XMQXsltSettings settings;
    MemBuffer *messages;      // The messages of the current compilation or transformation.
    char **params;            // name, xpath value pairs, NULL terminated.
    XMQDoc **param_docs;      // The document of each parameter, NULL when its value is an xpath.
    size_t num_params;
    char *start_template;     // The initial template or mode (XSLT 3.0), local or {uri}local. At most
    char *start_mode;         // one of them is set.
    char error_code[16];      // Of the current compilation or transformation (XSLT 3.0), "" when there is none.
    char *output_dir;         // Of xsl:result-document, NULL for the current directory.
    XMQPermissions *permissions; // A copy of those in the settings, never NULL.
};

static void xmq_xslt_message(void *user_data, const char *message)
{
    XMQXslt *x = (XMQXslt*)user_data;
    if (x->messages) membuffer_append(x->messages, message);
    if (x->settings.message_callback) x->settings.message_callback(x->settings.message_user_data, message);
    else fputs(message, stderr);
}


static XmlDom *xmq_xslt_loader(void *user_data, const char *uri, XmlLibxslt1LoadType type)
{
    XMQXslt *x = (XMQXslt*)user_data;
    XMQDoc *doq = NULL;
    // document('') of a stylesheet without url: the stylesheet itself.
    if (type == XML_LIBXSLT1_LOAD_DOCUMENT && (!uri || !*uri) && x->style) return xml_libxslt1_copy_stylesheet_doc(x->style);
    // The document of a parameter in XSLT 1.0, see xmqSetXsltParamDoc. The transform owns what it loads.
    if (type == XML_LIBXSLT1_LOAD_DOCUMENT && x->style && uri && !strncmp(uri, "xmq-param:", 10))
    {
        size_t i = (size_t)strtoul(uri + 10, NULL, 10);
        XMQDoc *p = i < x->num_params ? x->param_docs[i] : NULL;
        XmlDom *copy = p && xmq_get_dom(p) ? xml_libxslt1_copy_doc(xmq_get_dom(p)) : NULL;
        if (copy) xml_dom_set_url(copy, xmq_doc_base_url(p, xmq_get_dom(p)));
        return copy;
    }
    bool uses_loader = x->settings.loader && xmq_permissions_uses_loader(x->permissions, uri);
    if (uses_loader)
    {
        doq = x->settings.loader(x->settings.loader_user_data, uri);
    }
    else
    {
        const char *path = uri;
        if (!strncmp(path, "file://", 7))
        {
            path += 7;
            if (!strncmp(path, "localhost/", 10)) path += 9;
        }
        doq = xmq_new_doc();
        // Like libxml2, an uri reference with %XX escapes is a file name once unescaped.
        char *unescaped = NULL;
        if (!strchr(path, ':') && strchr(path, '%'))
        {
            FILE *f = fopen(path, "rb");
            if (f) fclose(f);
            else unescaped = xml_uri_unescape_string(path, -1, NULL);
        }
        XmqReadKind kind = type == XML_LIBXSLT1_LOAD_DOCUMENT ? XMQ_READ_DOCUMENT : XMQ_READ_INCLUDE;
        if (!xmq_permits_reading(x->permissions, kind, unescaped ? unescaped : path))
        {
            xmq_xslt_message(x, "xmq: ");
            xmq_xslt_message(x, unescaped ? unescaped : path);
            xmq_xslt_message(x, " cannot be read without --permit-reading-files\n");
            free(unescaped);
            xmqFreeDoc(doq);
            return NULL;
        }
        bool parsed = xmq_parse_file_with_type(doq, unescaped ? unescaped : path, NULL, XMQ_CONTENT_DETECT, XMQ_FLAG_TRIM_NONE);
        free(unescaped);
        if (!parsed)
        {
            const char *error = xmqDocError(doq);
            if (error) xmq_xslt_message(x, error);
            xmqFreeDoc(doq);
            return NULL;
        }
    }
    if (!doq) return NULL;
    XmlDom *dom = xmq_take_dom(doq, uri);
    if (uses_loader) xml_dom_set_url(dom, uri);
    xmqFreeDoc(doq);
    return dom;
}

/** Whether xsl:document (XSLT 1.1) can write the file. */
static bool xmq_xslt_may_write(void *user_data, const char *file)
{
    XMQXslt *x = (XMQXslt*)user_data;
    if (xmq_permits_writing(x->permissions, file, NULL)) return true;
    xmq_xslt_message(x, "xmq: ");
    xmq_xslt_message(x, file);
    xmq_xslt_message(x, " cannot be written without --permit-writing-files\n");
    return false;
}

/** Free the messages, or keep them as the error of the document when it failed. */
static void xmq_xslt_end_messages(XMQXslt *x, XMQDoc *failed)
{
    if (failed) strcpy(failed->xslt_error_code_, x->error_code);
    if (failed) xmq_set_doc_error(failed, x->messages);
    else free_membuffer_and_free_content(x->messages);
    x->messages = NULL;
}

/** A document with the dom, which is freed when there is no memory. */
static XMQDoc *xmq_xslt_result(XmlDom *dom, XMQContentType ct)
{
    XMQDoc *rd = dom ? xmq_new_doc() : NULL;
    if (!rd)
    {
        xml_dom_free(dom);
        return NULL;
    }
    XmlDom *old = xmq_get_dom(rd);
    xmq_set_dom(rd, dom);
    if (old) xml_dom_free(old);
    rd->original_content_type_ = ct;
    return rd;
}

/** Whether the stylesheet has the version 2.0 or later. */
static bool xmq_xslt_is_later(XmlDom *dom)
{
    XMQNode *root = xml_dom_root_element(dom);
    if (!root) return false;
    const char *xsl = "http://www.w3.org/1999/XSL/Transform";
    const char *uri = xml_node_ns_uri(root);
    bool is_xsl = uri && !strcmp(uri, xsl);
    if (is_xsl && !strcmp(xml_node_name(root), "package")) return true;
    XMQAttr *a = xml_node_get_attr(root, "version", is_xsl ? NULL : xsl);
    const char *version = a ? xml_attr_simple_value(a) : NULL;
    return version && strtod(version, NULL) >= 2;
}

#ifdef XML_XSLT30_MODULE

static void xmq_xslt30_error(XMQXslt *x, const Xslt30Error *e)
{
    char where[600] = "", text[1400];
    snprintf(x->error_code, sizeof(x->error_code), "%s", e->not_implemented ? "" : e->code);
    if (e->uri[0] && e->line) snprintf(where, sizeof(where), "%s:%d: ", e->uri, e->line);
    else if (e->uri[0]) snprintf(where, sizeof(where), "%s: ", e->uri);
    if (e->not_implemented) snprintf(text, sizeof(text), "%snot implemented: %s\n", where, e->message);
    else snprintf(text, sizeof(text), "%serror %s: %s\n", where, e->code, e->message);
    xmq_xslt_message(x, text);
}

static void xmq_xslt30_message(void *user_data, const char *xml, bool terminate)
{
    (void)terminate;
    XMQXslt *x = (XMQXslt*)user_data;
    char *line = (char*)malloc(strlen(xml) + 2);
    if (!line) return;
    strcpy(line, xml);
    strcat(line, "\n");
    xmq_xslt_message(x, line);
    free(line);
}

static void xmq_xslt30_warning(void *user_data, const char *text)
{
    char *s = (char*)malloc(strlen(text) + 10);
    if (!s) return;
    strcpy(s, "warning: ");
    strcat(s, text);
    xmq_xslt30_message(user_data, s, false);
    free(s);
}

/** A module from the loader of the settings. */
static XmlDom *xmq_xslt30_loader(void *user_data, const char *uri)
{
    return xmq_xslt_loader(user_data, uri, XML_LIBXSLT1_LOAD_STYLESHEET);
}

/** A document of fn:doc, document() or fn:collection from the loader of the settings. */
static XmlDom *xmq_xslt30_doc_loader(void *user_data, const char *uri)
{
    return xmq_xslt_loader(user_data, uri, XML_LIBXSLT1_LOAD_DOCUMENT);
}

static bool xmq_compile_xslt30(XMQXslt *x, XMQDoc *stylesheet, XmlDom *dom)
{
    Xslt30Settings xs;
    memset(&xs, 0, sizeof(xs));
    xs.permissions = x->permissions;
    if (x->settings.loader)
    {
        xs.loader = xmq_xslt30_loader;
        xs.loader_user_data = x;
    }
    // The packages are found by their names, their urls are for their xsl:include.
    XmlDom **packages = x->settings.num_packages ? (XmlDom**)calloc(x->settings.num_packages, sizeof(XmlDom*)) : NULL;
    for (size_t i = 0; packages && i < x->settings.num_packages; i++)
    {
        XMQDoc *p = x->settings.packages[i];
        XmlDom *d = p ? xmq_get_dom(p) : NULL;
        const char *url = d ? xmq_doc_base_url(p, d) : NULL;
        if (url && !xml_dom_url(d)) xml_dom_set_url(d, url);
        xmq_permissions_add_named(x->permissions, url);
        packages[xs.num_packages++] = d;
    }
    xs.packages = packages;
    Xslt30Error error;
    x->messages = new_membuffer();
    x->style30 = xml_xslt30_compile(dom, &xs, &error);
    free(packages);
    // The documents of the caller are not used afterwards.
    x->settings.packages = NULL;
    x->settings.num_packages = 0;
    if (!x->style30) xmq_xslt30_error(x, &error);
    xmq_xslt_end_messages(x, x->style30 ? NULL : stylesheet);
    return x->style30 != NULL;
}

/** Copy the nodes of the result, with the marks of the text that is not escaped. */
static void xmq_xslt30_copy_result(XmlDom *dom, XMQNode *to, XMQNode *document)
{
    for (XMQNode *n = xml_node_first_child(document); n; n = xml_node_next(n))
    {
        XMQNode *copy = xml_node_copy(dom, n, true);
        if (!copy) continue;
        xml_node_append_child(to, copy);
        XMQNode *a = n, *b = copy;
        while (a)
        {
            if (xp3_ser_is_raw(a))
            {
                xp3_ser_set_raw(b);
                // The name that the other serializers look for, as in a result of XSLT 1.0.
                xml_node_set_name(b, "textnoenc");
            }
            if (xml_node_kind(a) == XML_DOM_ELEMENT && xml_node_first_child(a))
            {
                a = xml_node_first_child(a);
                b = xml_node_first_child(b);
                continue;
            }
            while (a != n && !xml_node_next(a))
            {
                a = xml_node_parent(a);
                b = xml_node_parent(b);
            }
            if (a == n) break;
            a = xml_node_next(a);
            b = xml_node_next(b);
        }
    }
}

/** The result as a document, or NULL and the error. */
static XMQDoc *xmq_xslt30_result_doc(Xslt30Run *r, const Xslt30Result *result, Xslt30Error *error)
{
    const char *method = xml_xslt30_method(result);
    const Xp3Value *v = result->value;
    XMQNode *document = xp3_value_size(v) == 1 ? xp3_value_node(v, 0) : NULL;
    char *text = NULL;
    XmlDom *dom = NULL;
    XMQContentType ct = XMQ_CONTENT_TEXT;
    memset(error, 0, sizeof(*error));
    if (document && xml_node_kind(document) == XML_DOM_DOCUMENT && strcmp(method, "json") && strcmp(method, "adaptive"))
    {
        if (strcmp(method, "text")) ct = !strcmp(method, "html") ? XMQ_CONTENT_HTML : XMQ_CONTENT_XML;
        // The tree that the run made is taken, a copy of any other one.
        dom = xml_xslt30_take_result(r, result);
        if (!dom && (dom = xml_dom_new())) xmq_xslt30_copy_result(dom, xml_dom_document(dom), document);
    }
    else
    {
        // A map or an array is not a tree.
        text = xml_xslt30_serialize(r, result, error);
        if (!text) return NULL;
        dom = xml_dom_new();
        if (dom && *text) xml_node_append_child(xml_dom_document(dom), xml_node_new_text(dom, text));
    }
    XMQDoc *rd = xmq_xslt_result(dom, ct);
    if (rd)
    {
        rd->xslt_encoding_ = strdup(xml_xslt30_encoding(result));
        if (!text) rd->xslt_options_ = xml_xslt30_options(r, result, error);
        if (!text && !rd->xslt_options_)
        {
            xmqFreeDoc(rd);
            rd = NULL;
        }
    }
    free(text);
    return rd;
}

/** Append the absolute file: uri of a path, which can be relative to the current directory. */
static void xmq_xslt30_append_file_uri(MemBuffer *mb, const char *file)
{
    MemBuffer *path = new_membuffer();
    char cwd[4096];
    if (*file != '/' && !(isalpha((unsigned char)*file) && file[1] == ':') && getcwd(cwd, sizeof(cwd)))
    {
        membuffer_append(path, cwd);
        membuffer_append(path, "/");
    }
    membuffer_append(path, file);
    membuffer_append_null(path);
    char *p = free_membuffer_but_return_trimmed_content(path);
#ifdef PLATFORM_WINAPI
    for (char *q = p; *q; q++) if (*q == '\\') *q = '/';
#endif
    char *escaped = xml_uri_escape_str(p, "/:@!$&'()*+,;=-._~");
    membuffer_append(mb, *p == '/' ? "file://" : "file:///");
    membuffer_append(mb, escaped ? escaped : "");
    free(escaped);
    free(p);
}

/** The absolute uri of the document of a parameter: that of its file, or the uri it has. */
static char *xmq_xslt30_param_uri(const char *base)
{
    size_t n = 0;
    while (isalnum((unsigned char)base[n]) || base[n] == '+' || base[n] == '-' || base[n] == '.') n++;
    // A single letter is a drive.
    if (n > 1 && base[n] == ':') return strdup(base);
    MemBuffer *mb = new_membuffer();
    xmq_xslt30_append_file_uri(mb, base);
    membuffer_append_null(mb);
    return free_membuffer_but_return_trimmed_content(mb);
}

/** The output directory as a file: uri that ends with a slash, or the uri that was given. */
static char *xmq_xslt30_output_uri(const char *dir)
{
    MemBuffer *mb = new_membuffer();
    if (!dir) dir = "";
    const char *colon = strstr(dir, "://");
    if (colon && strcspn(dir, "/") == (size_t)(colon + 1 - dir)) membuffer_append(mb, dir);
    else xmq_xslt30_append_file_uri(mb, dir);
    membuffer_append(mb, "/");
    membuffer_append_null(mb);
    char *uri = free_membuffer_but_return_trimmed_content(mb);
    for (size_t n = strlen(uri); n > 1 && uri[n-2] == '/' && uri[n-1] == '/'; n--) uri[n-1] = 0;
    // Without . and .. in the path.
    char *clean = NULL;
    if (xml_uri_build_safe("./", uri, &clean) || !clean) return uri;
    free(uri);
    return clean;
}

/** The file of a file: uri, NULL when it is not one. To be freed by the caller. */
static char *xmq_xslt30_file(const char *uri)
{
    if (strncmp(uri, "file:", 5)) return NULL;
    uri += 5;
    if (!strncmp(uri, "//localhost/", 12)) uri += 11;
    else if (!strncmp(uri, "//", 2)) uri += 2;
    if (*uri != '/' || uri[strcspn(uri, "?#")] || uri[strlen(uri) - 1] == '/') return NULL;
#ifdef PLATFORM_WINAPI
    if (isalpha((unsigned char)uri[1]) && uri[2] == ':') uri++;
#endif
    return xml_uri_unescape_string(uri, -1, NULL);
}

/** Write the file and make the directories that are missing. Returns false when it failed, see errno. */
static bool xmq_xslt30_write(char *file, const char *text, size_t len)
{
    for (char *p = strchr(file + 1, '/'); p; p = strchr(p + 1, '/'))
    {
        *p = 0;
#ifdef PLATFORM_WINAPI
        int rc = mkdir(file);
#else
        int rc = mkdir(file, 0777);
#endif
        // A directory above can exist although it cannot be written, then fopen tells what is wrong.
        (void)rc;
        *p = '/';
    }
    FILE *f = fopen(file, "wb");
    if (!f) return false;
    bool ok = fwrite(text, 1, len, f) == len;
    int failed = errno;
    if (fclose(f)) return false;
    errno = failed;
    return ok;
}

/** A result of xsl:result-document, when it has been serialized. */
typedef struct
{
    XMQDoc *doc;
    char *text;
    size_t len;
    char *file;
} XMQXslt30Output;

/** Serialize the results after the first one and store them. Nothing is stored when one cannot be
    serialized. Returns false after a message. */
static bool xmq_xslt30_store(XMQXslt *x, Xslt30Run *r, const Xslt30Result *first)
{
    size_t n = 0, i = 0;
    for (const Xslt30Result *d = first; d; d = d->next) n++;
    if (!n) return true;
    XMQXslt30Output *out = (XMQXslt30Output*)calloc(n, sizeof(XMQXslt30Output));
    bool ok = out != NULL;
    for (const Xslt30Result *d = first; d && ok; d = d->next, i++)
    {
        Xslt30Error error;
        char *text = xml_xslt30_serialize(r, d, &error);
        if (text) out[i].text = xml_xslt30_encode(text, xml_xslt30_encoding(d), &out[i].len);
        if (text && x->settings.result_callback) out[i].doc = xmq_xslt30_result_doc(r, d, &error);
        free(text);
        if (!out[i].text || (x->settings.result_callback && !out[i].doc))
        {
            if (d->at && d->at->uri && !error.uri[0])
            {
                snprintf(error.uri, sizeof(error.uri), "%s", d->at->uri);
                error.line = d->at->line;
            }
            xmq_xslt30_error(x, &error);
            ok = false;
        }
        else if (!x->settings.result_callback && !(out[i].file = xmq_xslt30_file(d->uri)))
        {
            xmq_xslt_message(x, "error: cannot write ");
            xmq_xslt_message(x, d->uri);
            xmq_xslt_message(x, ", it is not the uri of a file\n");
            ok = false;
        }
    }
    for (i = 0; ok && i < n; i++)
    {
        if (!out[i].file || xmq_permits_writing(x->permissions, out[i].file, x->output_dir)) continue;
        xmq_xslt_message(x, "error: cannot write ");
        xmq_xslt_message(x, out[i].file);
        xmq_xslt_message(x, " without --permit-writing-files or --output-dir\n");
        ok = false;
    }
    i = 0;
    for (const Xslt30Result *d = first; d && ok; d = d->next, i++)
    {
        errno = 0;
        ok = x->settings.result_callback
            ? x->settings.result_callback(x->settings.result_user_data, d->uri, out[i].doc, out[i].text, out[i].len)
            : xmq_xslt30_write(out[i].file, out[i].text, out[i].len);
        if (ok) continue;
        MemBuffer *mb = new_membuffer();
        membuffer_append(mb, "error: cannot write ");
        membuffer_append(mb, out[i].file ? out[i].file : d->uri);
        if (errno)
        {
            membuffer_append(mb, ": ");
            membuffer_append(mb, strerror(errno));
        }
        membuffer_append(mb, "\n");
        membuffer_append_null(mb);
        char *message = free_membuffer_but_return_trimmed_content(mb);
        xmq_xslt_message(x, message);
        free(message);
    }
    for (i = 0; out && i < n; i++)
    {
        xmqFreeDoc(out[i].doc);
        free(out[i].text);
        free(out[i].file);
    }
    free(out);
    return ok;
}

/** Split local or {uri}local. Returns the local name, the uri is to be freed by the caller and NULL
    for no namespace. */
static const char *xmq_xslt30_name(const char *name, char **uri)
{
    const char *close = *name == '{' ? strchr(name, '}') : NULL;
    *uri = close && close > name + 1 ? strndup(name + 1, (size_t)(close - name - 1)) : NULL;
    return close ? close + 1 : name;
}

static XMQDoc *xmq_transform_xslt30(XMQXslt *x, XMQDoc *doc, XmlDom *source)
{
    Xslt30Start start;
    memset(&start, 0, sizeof(start));
    start.source = xml_dom_document(source);
    start.on_message = xmq_xslt30_message;
    start.on_warning = xmq_xslt30_warning;
    start.user_data = x;
    // fn:transform reads its stylesheets through the loader too. The packages of the settings
    // are only kept during the compile.
    Xslt30Settings compile;
    memset(&compile, 0, sizeof(compile));
    compile.permissions = x->permissions;
    start.xpath.permissions = x->permissions;
    if (x->settings.loader)
    {
        start.loader = xmq_xslt30_doc_loader;
        start.loader_user_data = x;
        compile.loader = xmq_xslt30_loader;
        compile.loader_user_data = x;
    }
    start.compile = &compile;
    Xslt30Param *params = (Xslt30Param*)calloc(x->num_params + 1, sizeof(Xslt30Param));
    char **uris = (char**)calloc(x->num_params + 1, sizeof(char*));
    bool *has_url = (bool*)calloc(x->num_params + 1, sizeof(bool));
    for (size_t i = 0; params && uris && has_url && i < x->num_params; i++)
    {
        params[i].local = xmq_xslt30_name(x->params[2 * i], &uris[i]);
        params[i].uri = uris[i];
        params[i].select = x->params[2 * i + 1];
        start.num_params++;
        XmlDom *d = x->param_docs[i] ? xmq_get_dom(x->param_docs[i]) : NULL;
        if (!d) continue;
        params[i].document = xml_dom_document(d);
        // Like the source it has the uri of its file during the transform.
        const char *name = d == source || xml_dom_url(d) ? NULL : xmq_doc_base_url(x->param_docs[i], d);
        char *url = name ? xmq_xslt30_param_uri(name) : NULL;
        if (url) xml_dom_set_url(d, url);
        has_url[i] = url != NULL;
        free(url);
    }
    start.params = params;
    char *start_uri = NULL;
    if (x->start_template) start.template_name = xmq_xslt30_name(x->start_template, &start_uri);
    if (x->start_mode) start.mode = xmq_xslt30_name(x->start_mode, &start_uri);
    if (x->start_template) start.template_uri = start_uri;
    else start.mode_uri = start_uri;
    // The documents of the source have a base url, which can be a file name.
    const char *base = xmq_doc_base_url(doc, source);
    xmq_permissions_set_source(x->permissions, base);
    char *old_url = xml_dom_url(source) ? strdup(xml_dom_url(source)) : NULL;
    if (base) xml_dom_set_url(source, base);

    char *output_uri = xmq_xslt30_output_uri(x->output_dir);
    start.base_output_uri = output_uri;

    XMQDoc *res = NULL;
    Xslt30Error error;
    x->messages = new_membuffer();
    Xslt30Run *r = xml_xslt30_run(x->style30, &start, &error);
    if (r)
    {
        const Xslt30Result *results = xml_xslt30_results(r);
        res = xmq_xslt30_result_doc(r, results, &error);
        if (!res) xmq_xslt30_error(x, &error);
        else if (!xmq_xslt30_store(x, r, results->next))
        {
            xmqFreeDoc(res);
            res = NULL;
        }
        xml_xslt30_run_free(r);
    }
    else xmq_xslt30_error(x, &error);
    free(output_uri);
    xml_dom_set_url(source, old_url);
    free(old_url);
    for (size_t i = 0; uris && i < x->num_params; i++) free(uris[i]);
    for (size_t i = 0; has_url && i < x->num_params; i++) if (has_url[i]) xml_dom_set_url(xmq_get_dom(x->param_docs[i]), NULL);
    free(has_url);
    free(start_uri);
    free(uris);
    free(params);
    xmq_xslt_end_messages(x, res ? NULL : doc);
    return res;
}

static char *xmq_save_xslt30_result(XMQXslt *x, XMQDoc *result, size_t *len)
{
    XMQNode *document = xml_dom_document(xmq_get_dom(result));
    size_t n = 0;
    char *text = NULL, *s = NULL;
    Xslt30Error error;
    memset(&error, 0, sizeof(error));
    if (result->xslt_encoding_ && !result->xslt_options_)
    {
        text = xml_node_string_value(document);
    }
    else
    {
        const char *options = result->xslt_options_ ? result->xslt_options_ : "map { 'omit-xml-declaration': false() }";
        text = xml_xslt30_serialize_document(options, document, &error);
    }
    if (text) s = xml_xslt30_encode(text, result->xslt_encoding_ ? result->xslt_encoding_ : "UTF-8", &n);
    free(text);
    if (!s)
    {
        x->messages = new_membuffer();
        xmq_xslt30_error(x, &error);
        xmq_xslt_end_messages(x, result);
    }
    if (len) *len = n;
    return s;
}

#endif

XMQStatus xmqCompileXslt(XMQDoc *stylesheet, XMQXsltSettings *settings, XMQXslt **xslt)
{
    if (!xslt) return XMQ_ERROR_BAD_VALUE;
    *xslt = NULL;
    XmlDom *src = stylesheet ? xmq_get_dom(stylesheet) : NULL;
    if (!src) return XMQ_ERROR_XSLT_COMPILE;
    stylesheet->xslt_error_code_[0] = 0;
    XMQXslt *x = (XMQXslt*)calloc(1, sizeof(XMQXslt));
    if (!x) return XMQ_ERROR_OOM;
    if (settings) x->settings = *settings;
    x->permissions = xmq_permissions_copy(x->settings.permissions);
    x->settings.permissions = NULL;
    if (!x->permissions)
    {
        free(x);
        return XMQ_ERROR_OOM;
    }
    xmq_permissions_add_named(x->permissions, xmq_doc_base_url(stylesheet, src));
    if (xmq_xslt_is_later(src))
    {
#ifdef XML_XSLT30_MODULE
        const char *url = xmq_doc_base_url(stylesheet, src);
        if (url && !xml_dom_url(src)) xml_dom_set_url(src, url);
        if (xmq_compile_xslt30(x, stylesheet, src))
        {
            *xslt = x;
            return XMQ_OK;
        }
        xmqFreePermissions(x->permissions);
        free(x);
        return XMQ_ERROR_XSLT_COMPILE;
#else
        xmqFreePermissions(x->permissions);
        free(x);
        xmq_set_doc_error_excluded(stylesheet, "xslt30", "XMQ_NO_XSLT30");
        return XMQ_ERROR_EXCLUDED_FROM_BUILD;
#endif
    }
    // A copy of the stylesheet, the compiler changes it.
    XmlDom *dom = xml_dom_new();
    if (xml_dom_version(src)) xml_dom_set_version(dom, xml_dom_version(src));
    if (xml_dom_encoding(src)) xml_dom_set_encoding(dom, xml_dom_encoding(src));
    // Relative uris in the stylesheet (import, include, document()) are resolved against its
    // base url, without one against the current directory.
    const char *base = xmq_doc_base_url(stylesheet, src);
    if (base) xml_dom_set_url(dom, base);
    for (XMQNode *c = xml_node_first_child(xml_dom_document(src)); c; c = xml_node_next(c))
    {
        XMQNode *copy = xml_node_copy(dom, c, true);
        if (copy) xml_node_append_child(xml_dom_document(dom), copy);
    }
    for (XMQNode *c = xml_node_first_child(xml_dom_document(dom)); c; c = xml_node_next(c))
    {
        if (xml_node_kind(c) == XML_DOM_ELEMENT) xml_node_reconcile_ns(c);
    }
    XmlLibxslt1Settings xs;
    xml_libxslt1_settings_default(&xs);
    xs.message_callback = xmq_xslt_message;
    xs.message_user_data = x;
    xs.loader = xmq_xslt_loader;
    xs.loader_user_data = x;
    xs.may_write = xmq_xslt_may_write;
    xs.may_write_user_data = x;
    x->messages = new_membuffer();
    x->style = xml_libxslt1_compile(dom, &xs);
    if (!x->style)
    {
        xml_dom_free(dom);
        xmq_set_doc_error(stylesheet, x->messages);
        x->messages = NULL;
        xmqFreePermissions(x->permissions);
        free(x);
        return XMQ_ERROR_XSLT_COMPILE;
    }
    free_membuffer_and_free_content(x->messages);
    x->messages = NULL;
    *xslt = x;
    return XMQ_OK;
}

/** Set the parameter to the xpath, which is taken over, or to the document. An earlier value is replaced. */
static XMQStatus xmq_set_xslt_param(XMQXslt *xslt, const char *name, char *xpath, XMQDoc *doc)
{
    if (!xpath && !doc) return XMQ_ERROR_OOM;
    size_t i = 0;
    while (i < xslt->num_params && strcmp(xslt->params[2 * i], name)) i++;
    if (i == xslt->num_params)
    {
        char **params = (char**)realloc(xslt->params, (2 * i + 3) * sizeof(char*));
        if (params) xslt->params = params;
        XMQDoc **docs = (XMQDoc**)realloc(xslt->param_docs, (i + 1) * sizeof(XMQDoc*));
        if (docs) xslt->param_docs = docs;
        char *n = params && docs ? strdup(name) : NULL;
        if (!n)
        {
            free(xpath);
            return XMQ_ERROR_OOM;
        }
        params[2 * i] = n;
        params[2 * i + 1] = params[2 * i + 2] = NULL;
        docs[i] = NULL;
    }
    if (doc)
    {
        // XSLT 1.0 only has parameters that are expressions, the loader gives it the document.
        xpath = (char*)malloc(48);
        if (xpath) snprintf(xpath, 48, "document('xmq-param:%zu')", i);
        else if (i == xslt->num_params) free(xslt->params[2 * i]);
        if (!xpath)
        {
            if (i == xslt->num_params) xslt->params[2 * i] = NULL;
            return XMQ_ERROR_OOM;
        }
    }
    if (i == xslt->num_params) xslt->num_params++;
    free(xslt->params[2 * i + 1]);
    xslt->params[2 * i + 1] = xpath;
    xslt->param_docs[i] = doc;
    return XMQ_OK;
}

void xmqSetXsltParam(XMQXslt *xslt, const char *name, const char *value, bool is_xpath)
{
    if (!xslt || !name || !value) return;
    char *v;
    if (is_xpath)
    {
        v = strdup(value);
    }
    else
    {
        // A string literal, like xsltQuoteUserParams (concat() when both quotes are used).
        if (!strchr(value, '\''))
        {
            size_t n = strlen(value) + 3;
            v = (char*)malloc(n);
            snprintf(v, n, "'%s'", value);
        }
        else if (!strchr(value, '"'))
        {
            size_t n = strlen(value) + 3;
            v = (char*)malloc(n);
            snprintf(v, n, "\"%s\"", value);
        }
        else
        {
            MemBuffer *mb = new_membuffer();
            membuffer_append(mb, "concat('");
            for (const char *p = value; *p; p++)
            {
                if (*p == '\'') membuffer_append(mb, "', \"'\", '");
                else membuffer_append_char(mb, *p);
            }
            membuffer_append(mb, "')");
            membuffer_append_null(mb);
            v = free_membuffer_but_return_trimmed_content(mb);
        }
    }
    xmq_set_xslt_param(xslt, name, v, NULL);
}

XMQStatus xmqSetXsltParamDoc(XMQXslt *xslt, const char *name, XMQDoc *doc)
{
    if (!xslt || !name || !*name || !doc) return XMQ_ERROR_BAD_VALUE;
    return xmq_set_xslt_param(xslt, name, NULL, doc);
}

XMQStatus xmqSetXsltStart(XMQXslt *xslt, const char *template_name, const char *mode)
{
    if (!xslt || xslt->style || (template_name && mode)) return XMQ_ERROR_BAD_VALUE;
    if ((template_name && !*template_name) || (mode && !*mode)) return XMQ_ERROR_BAD_VALUE;
    char *t = template_name ? strdup(template_name) : NULL, *m = mode ? strdup(mode) : NULL;
    if ((template_name && !t) || (mode && !m)) return XMQ_ERROR_OOM;
    free(xslt->start_template);
    free(xslt->start_mode);
    xslt->start_template = t;
    xslt->start_mode = m;
    return XMQ_OK;
}

const char *xmqXsltErrorCode(XMQDoc *doc)
{
    return doc && doc->xslt_error_code_[0] ? doc->xslt_error_code_ : NULL;
}

XMQStatus xmqSetXsltOutputDir(XMQXslt *xslt, const char *dir)
{
    if (!xslt || xslt->style) return XMQ_ERROR_BAD_VALUE;
    free(xslt->output_dir);
    xslt->output_dir = dir && *dir ? strdup(dir) : NULL;
    return XMQ_OK;
}

XMQStatus xmqTransform(XMQXslt *xslt, XMQDoc *doc, XMQDoc **result)
{
    if (!result) return XMQ_ERROR_BAD_VALUE;
    *result = NULL;
    XmlDom *source = doc ? xmq_get_dom(doc) : NULL;
    if (!xslt || !source) return XMQ_ERROR_XSLT_TRANSFORM;
    doc->xslt_error_code_[0] = xslt->error_code[0] = 0;
#ifdef XML_XSLT30_MODULE
    if (xslt->style30)
    {
        *result = xmq_transform_xslt30(xslt, doc, source);
        return *result ? XMQ_OK : XMQ_ERROR_XSLT_TRANSFORM;
    }
#endif
    xslt->messages = new_membuffer();
    int type = XML_LIBXSLT1_OUTPUT_XML;
    xmq_permissions_set_source(xslt->permissions, xmq_doc_base_url(doc, source));
    xmq_permissions_take_refused(xslt->permissions);
    XmlDom *res = xml_libxslt1_apply_stylesheet(xslt->style, source, (const char**)xslt->params, &type);
    if (xmq_permissions_take_refused(xslt->permissions))
    {
        // In XSLT 1.0 a document that cannot be read is only a warning, but a refused file is an error.
        xml_dom_free(res);
        res = NULL;
    }
    xmq_xslt_end_messages(xslt, res ? NULL : doc);
    if (!res) return XMQ_ERROR_XSLT_TRANSFORM;
    *result = xmq_xslt_result(res, type == XML_LIBXSLT1_OUTPUT_HTML ? XMQ_CONTENT_HTML :
                                   type == XML_LIBXSLT1_OUTPUT_TEXT ? XMQ_CONTENT_TEXT : XMQ_CONTENT_XML);
    if (!*result) return XMQ_ERROR_OOM;
    return XMQ_OK;
}

char *xmqSaveXsltResult(XMQXslt *xslt, XMQDoc *result, size_t *len)
{
    if (!xslt || !result) return NULL;
    result->xslt_error_code_[0] = xslt->error_code[0] = 0;
#ifdef XML_XSLT30_MODULE
    if (xslt->style30) return xmq_save_xslt30_result(xslt, result, len);
#endif
    XmlDom *dom = xmq_get_dom(result);
    XMQContentType ct = result->original_content_type_;
    int type = ct == XMQ_CONTENT_HTML ? XML_LIBXSLT1_OUTPUT_HTML : ct == XMQ_CONTENT_TEXT ? XML_LIBXSLT1_OUTPUT_TEXT : XML_LIBXSLT1_OUTPUT_XML;
    return xml_libxslt1_save_result_to_string(dom, xslt->style, type, len);
}

void xmqFreeXslt(XMQXslt *xslt)
{
    if (!xslt) return;
    if (xslt->style) xml_libxslt1_stylesheet_free(xslt->style);
#ifdef XML_XSLT30_MODULE
    xml_xslt30_free(xslt->style30);
#endif
    for (size_t i = 0; i < 2 * xslt->num_params; i++) free(xslt->params[i]);
    free(xslt->params);
    free(xslt->param_docs);
    free(xslt->start_template);
    free(xslt->start_mode);
    free(xslt->output_dir);
    xmqFreePermissions(xslt->permissions);
    if (xslt->messages) free_membuffer_and_free_content(xslt->messages);
    free(xslt);
}

#else // XMQ_NO_LIBXSLT

XMQStatus xmqCompileXslt(XMQDoc *stylesheet, XMQXsltSettings *settings, XMQXslt **xslt)
{
    (void)settings;
    if (xslt) *xslt = NULL;
    xmq_set_doc_error_excluded(stylesheet, "xslt", "XMQ_NO_LIBXSLT");
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

void xmqSetXsltParam(XMQXslt *xslt, const char *name, const char *value, bool is_xpath)
{
    (void)xslt; (void)name; (void)value; (void)is_xpath;
}

XMQStatus xmqSetXsltParamDoc(XMQXslt *xslt, const char *name, XMQDoc *doc)
{
    (void)xslt; (void)name; (void)doc;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqSetXsltStart(XMQXslt *xslt, const char *template_name, const char *mode)
{
    (void)xslt; (void)template_name; (void)mode;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

const char *xmqXsltErrorCode(XMQDoc *doc)
{
    (void)doc;
    return NULL;
}

XMQStatus xmqSetXsltOutputDir(XMQXslt *xslt, const char *dir)
{
    (void)xslt; (void)dir;
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

XMQStatus xmqTransform(XMQXslt *xslt, XMQDoc *doc, XMQDoc **result)
{
    (void)xslt;
    if (result) *result = NULL;
    xmq_set_doc_error_excluded(doc, "xslt", "XMQ_NO_LIBXSLT");
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

char *xmqSaveXsltResult(XMQXslt *xslt, XMQDoc *result, size_t *len)
{
    (void)xslt; (void)result;
    if (len) *len = 0;
    return NULL;
}

void xmqFreeXslt(XMQXslt *xslt)
{
    (void)xslt;
}

#endif // XMQ_NO_LIBXSLT

// XSD 1.0 ////////////////////////////////////////////////////////////////////////

#ifndef XMQ_NO_XSD

struct XMQXsd
{
    XmlXsd10Schema *schema;
    XmlDom *dom;               // The copy of the schema document, used by the schema.
    XMQXsdSettings settings;
    MemBuffer *messages;       // The messages of the current compilation or validation.
    XMQPermissions *permissions; // A copy of those in the settings, never NULL.
};

static void xmq_xsd_deliver(XMQXsd *x, const char *message, bool is_warning)
{
    if (x->messages) membuffer_append(x->messages, message);
    if (x->settings.message_callback) x->settings.message_callback(x->settings.message_user_data, message, is_warning);
}

static void xmq_xsd_vdeliver(XMQXsd *x, bool is_warning, const char *fmt, va_list ap)
{
    va_list aq;
    va_copy(aq, ap);
    int n = vsnprintf(NULL, 0, fmt, aq);
    va_end(aq);
    if (n < 0) return;
    char *buf = (char*)malloc((size_t)n + 1);
    vsnprintf(buf, (size_t)n + 1, fmt, ap);
    xmq_xsd_deliver(x, buf, is_warning);
    free(buf);
}

/** The plain libxml2 style callbacks, called as cb(ctx, "%s", message). */
static void xmq_xsd_error(void *ctx, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    xmq_xsd_vdeliver((XMQXsd*)ctx, false, fmt, ap);
    va_end(ap);
}

static void xmq_xsd_warning(void *ctx, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    xmq_xsd_vdeliver((XMQXsd*)ctx, true, fmt, ap);
    va_end(ap);
}

/** Without a message callback the messages are printed like libxml2 prints them without
    callbacks (xmlFormatError on stderr), and collected for xmqDocError. */
static void xmq_xsd_structured(void *ctx, const XmlXsd10Error *err)
{
    XMQXsd *x = (XMQXsd*)ctx;
    char *m = xml_xsd10_format_error_string(err);
    if (!m) return;
    fputs(m, stderr);
    if (x->messages) membuffer_append(x->messages, m);
    free(m);
}

/** Whether a schema can be read, for xs:include, xs:import and xs:redefine. */
static bool xmq_xsd_may_read(void *user_data, const char *file)
{
    XMQXsd *x = (XMQXsd*)user_data;
    if (xmq_permits_reading(x->permissions, XMQ_READ_INCLUDE, file)) return true;
    const char *why = "cannot be read without --permit-reading-files";
    size_t n = strlen(file) + strlen(why) + 10;
    char *message = (char*)malloc(n);
    if (!message) return false;
    snprintf(message, n, "xmq: %s %s\n", file, why);
    if (x->settings.message_callback) xmq_xsd_deliver(x, message, false);
    else
    {
        fputs(message, stderr);
        if (x->messages) membuffer_append(x->messages, message);
    }
    free(message);
    return false;
}

static XmlDom *xmq_xsd_loader(void *user_data, const char *uri)
{
    XMQXsd *x = (XMQXsd*)user_data;
    XMQDoc *doq = x->settings.loader(x->settings.loader_user_data, uri);
    if (!doq) return NULL;
    XmlDom *dom = xmq_take_dom(doq, uri);
    xmqFreeDoc(doq);
    return dom;
}

XMQStatus xmqCompileXsd(XMQDoc *schema, XMQXsdSettings *settings, XMQXsd **xsd)
{
    if (!xsd) return XMQ_ERROR_BAD_VALUE;
    *xsd = NULL;
    XmlDom *src = schema ? xmq_get_dom(schema) : NULL;
    if (!src) return XMQ_ERROR_XSD_COMPILE;
    XMQXsd *x = (XMQXsd*)calloc(1, sizeof(XMQXsd));
    if (!x) return XMQ_ERROR_OOM;
    if (settings) x->settings = *settings;
    x->permissions = xmq_permissions_copy(x->settings.permissions);
    x->settings.permissions = NULL;
    if (!x->permissions)
    {
        free(x);
        return XMQ_ERROR_OOM;
    }
    // A copy of the schema document, it must live as long as the schema.
    x->dom = xml_dom_new();
    if (xml_dom_version(src)) xml_dom_set_version(x->dom, xml_dom_version(src));
    if (xml_dom_encoding(src)) xml_dom_set_encoding(x->dom, xml_dom_encoding(src));
    // Relative uris in the schema (include, import, redefine) are resolved against its base url.
    const char *base = xmq_doc_base_url(schema, src);
    if (base) xml_dom_set_url(x->dom, base);
    xmq_permissions_add_named(x->permissions, base);
    for (XMQNode *c = xml_node_first_child(xml_dom_document(src)); c; c = xml_node_next(c))
    {
        XMQNode *copy = xml_node_copy(x->dom, c, true);
        if (copy) xml_node_append_child(xml_dom_document(x->dom), copy);
    }
    x->messages = new_membuffer();
    XmlXsd10ParserCtxt *pctxt = xml_xsd10_new_doc_parser_ctxt(x->dom);
    if (pctxt)
    {
        if (x->settings.message_callback) xml_xsd10_set_parser_errors(pctxt, xmq_xsd_error, xmq_xsd_warning, x);
        else xml_xsd10_set_parser_structured_errors(pctxt, xmq_xsd_structured, x);
        if (x->settings.loader) xml_xsd10_set_resource_loader(pctxt, xmq_xsd_loader, x);
        xml_xsd10_set_may_read(pctxt, xmq_xsd_may_read, x);
        x->schema = xml_xsd10_parse(pctxt);
        xml_xsd10_free_parser_ctxt(pctxt);
    }
    if (xmq_permissions_take_refused(x->permissions))
    {
        // An import that cannot be read is only a warning, but a refused file is an error.
        xml_xsd10_free(x->schema);
        x->schema = NULL;
    }
    if (!x->schema)
    {
        xmq_set_doc_error(schema, x->messages);
        x->messages = NULL;
        xml_dom_free(x->dom);
        xmqFreePermissions(x->permissions);
        free(x);
        return XMQ_ERROR_XSD_COMPILE;
    }
    free_membuffer_and_free_content(x->messages);
    x->messages = NULL;
    *xsd = x;
    return XMQ_OK;
}

void xmqSetXsdMessageCallback(XMQXsd *xsd, XMQXsdMessageCallback callback, void *user_data)
{
    if (!xsd) return;
    xsd->settings.message_callback = callback;
    xsd->settings.message_user_data = user_data;
}

XMQStatus xmqValidate(XMQXsd *xsd, XMQDoc *doc)
{
    XmlDom *dom = doc ? xmq_get_dom(doc) : NULL;
    if (!xsd || !xsd->schema) return XMQ_ERROR_XSD_COMPILE;
    if (!dom) return XMQ_ERROR_XSD_INVALID;
    XmlXsd10ValidCtxt *vctxt = xml_xsd10_new_valid_ctxt(xsd->schema);
    if (!vctxt) return XMQ_ERROR_XSD_COMPILE;
    xsd->messages = new_membuffer();
    if (xsd->settings.message_callback) xml_xsd10_set_valid_errors(vctxt, xmq_xsd_error, xmq_xsd_warning, xsd);
    else xml_xsd10_set_valid_structured_errors(vctxt, xmq_xsd_structured, xsd);
    if (!xml_xsd10_is_valid(vctxt))
    {
        xml_xsd10_free_valid_ctxt(vctxt);
        free_membuffer_and_free_content(xsd->messages);
        xsd->messages = NULL;
        return XMQ_ERROR_XSD_COMPILE;
    }
    int rc = xml_xsd10_validate_doc(vctxt, dom);
    xml_xsd10_free_valid_ctxt(vctxt);
    if (rc != 0)
    {
        xmq_set_doc_error(doc, xsd->messages);
        xsd->messages = NULL;
        return XMQ_ERROR_XSD_INVALID;
    }
    free_membuffer_and_free_content(xsd->messages);
    xsd->messages = NULL;
    return XMQ_OK;
}

void xmqFreeXsd(XMQXsd *xsd)
{
    if (!xsd) return;
    xml_xsd10_free(xsd->schema);
    if (xsd->dom) xml_dom_free(xsd->dom);
    if (xsd->messages) free_membuffer_and_free_content(xsd->messages);
    xmqFreePermissions(xsd->permissions);
    free(xsd);
}

#else // XMQ_NO_XSD

XMQStatus xmqCompileXsd(XMQDoc *schema, XMQXsdSettings *settings, XMQXsd **xsd)
{
    (void)settings;
    if (xsd) *xsd = NULL;
    xmq_set_doc_error_excluded(schema, "xsd", "XMQ_NO_XSD");
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

void xmqSetXsdMessageCallback(XMQXsd *xsd, XMQXsdMessageCallback callback, void *user_data)
{
    (void)xsd; (void)callback; (void)user_data;
}

XMQStatus xmqValidate(XMQXsd *xsd, XMQDoc *doc)
{
    (void)xsd;
    xmq_set_doc_error_excluded(doc, "xsd", "XMQ_NO_XSD");
    return XMQ_ERROR_EXCLUDED_FROM_BUILD;
}

void xmqFreeXsd(XMQXsd *xsd)
{
    (void)xsd;
}

#endif // XMQ_NO_XSD

#ifdef BUILDING_DIST_XMQ

#include"parts/always.c"
#include"parts/colors.c"
#include"parts/core.c"
#include"parts/default_themes.c"
#include"parts/entities.c"
#include"parts/hashmap.c"
#include"parts/stack.c"
#include"parts/membuffer.c"
#include"parts/permissions.c"
#include"parts/ixml.c"
#include"parts/json.c"
#include"parts/yaml.c"
#include"parts/text.c"
#include"parts/lang.c"
#include"parts/utf8.c"
#include"parts/vector.c"
#include"parts/xml_chars.c"
#include"parts/xml_dom.c"
#include"parts/xml_parser.c"
#include"parts/xml_save.c"
#include"parts/xml_html.c"
#include"parts/xml_html_parser.c"
#include"parts/xml_html_save.c"
#include"parts/xml_xpath.c"
#include"parts/xml_xpath31_parser.c"
#include"parts/xml_xpath31_decimal.c"
#include"parts/xml_xpath31_case.c"
#include"parts/xml_xpath31_normalize.c"
#include"parts/xml_xpath31_collation_tables.c"
#include"parts/xml_xpath31_collation.c"
#include"parts/xml_xpath31_signatures.c"
#include"parts/xml_xpath31_datetime.c"
#include"parts/xml_xpath31_regex.c"
#include"parts/xml_xpath31_format.c"
#include"parts/xml_xpath31_json.c"
#include"parts/xml_xpath31_serialize.c"
#include"parts/xml_xpath31.c"
#include"parts/xml_xslt30_elements.c"
#include"parts/xml_xslt30_module.c"
#include"parts/xml_xslt30_compile.c"
#include"parts/xml_xslt30_tree.c"
#include"parts/xml_xslt30_run.c"
#include"parts/xml_xslt30_group.c"
#include"parts/xml_xslt30_number.c"
#include"parts/xml_xslt30_control.c"
#include"parts/xml_xslt30_merge.c"
#include"parts/xml_xslt30_accumulator.c"
#include"parts/xml_xslt30_output.c"
#include"parts/xml_xslt30_package.c"
#include"parts/xml_xslt30_transform.c"
#include"parts/select3.c"
#include"parts/xml_uri.c"
#include"parts/xml_unicode.c"
#include"parts/xml_xsd10_regexp.c"
#include"parts/xml_pattern.c"
#include"parts/xml_c14n.c"
#include"parts/xml_xsd10_types.c"
#include"parts/xml_xsd10_schemas.c"
#include"parts/xml_xsd10_parse.c"
#include"parts/xml_xsd10_build.c"
#include"parts/xml_xsd10_valid.c"
#include"parts/xml_libxslt1_xslt.c"
#include"parts/xml_libxslt1_transform.c"
#include"parts/xml.c"
#include"parts/xmq_internals.c"
#include"parts/xmq_parser.c"
#include"parts/xmq_printer.c"
#include"parts/yaep_allocate.c"
#include"parts/yaep_cspc.c"
#include"parts/yaep_hashtab.c"
#include"parts/yaep_objstack.c"
#include"parts/yaep_vlobject.c"
#include"parts/yaep_util.c"
#include"parts/yaep_symbols.c"
#include"parts/yaep_terminal_bitset.c"
#include"parts/yaep_tree.c"
#include"parts/yaep_print.c"
#include"parts/yaep.c"

#endif
