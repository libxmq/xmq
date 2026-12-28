#ifndef BUILDING_DIST_XMQ

#include"always.h"
#include"text.h"
#include"utf8.h"
#include"xmq_internals.h"
#include"xml.h"
#include"xmq_parser.h"
#include"xmq_printer.h"

#include<assert.h>
#include<string.h>
#include<stdbool.h>

#endif

#ifdef XMQ_PRINTER_MODULE

// The xmq printer is excluded with XMQ_NO_XMQ_PRINTING, except the few helpers below
// that the json, yaml and clines printers and the xmq quoting of log lines also use.
#ifndef XMQ_NO_XMQ_PRINTING

size_t find_attr_key_max_u_width(XMQAttr *a);
size_t find_namespace_max_u_width(size_t max, XmlNs *ns);
size_t find_element_key_max_width(XMQNode* node, XMQNode* *restart_find_at_node);
const char *toHtmlEntity(int uc);
void node_strlen_name_prefix(XMQNode *node, const char **name, size_t *name_len, const char **prefix, size_t *prefix_len, size_t *total_len);


/**
    count_necessary_quotes:
    @start: Points to first byte of memory buffer to scan for quotes.
    @stop:  Points to byte after memory buffer.
    @add_nls: Returns whether we need leading and ending newlines.
    @add_compound: Compounds ( ) is necessary.
    @prefer_double_quotes: Set to true, will change the default to double quotes, instead of single quotes.
    @use_double_quotese: Set to true if the quote should use double quotes.

    Scan the content to determine how it must be quoted, or if the content can
    remain as text without quotes. Return 0, nl_begin=nl_end=false for safe text.
    Return 1,3 or more for unsafe text with at most a single quote '.
    Return -1 if content only contains ' apostrophes and no newlines. Print using json string "..."
    If forbid_nl is true, then we are generating xmq on a single line.
    Set add_nls to true if content starts or end with a quote and forbid_nl==false.
    Set add_compound to true if content starts or ends with spaces/newlines or if forbid_nl==true and
    content starts/ends with quotes.
*/
#endif // XMQ_NO_XMQ_PRINTING
int count_necessary_quotes(const char *start, const char *stop, bool *add_nls, bool *add_compound, bool prefer_double_quotes, bool *use_double_quotes)
{
    bool all_safe = true;

    assert(stop > start);

    if (unsafe_value_start(*start, stop - start > 1 ? *(start+1):0))
    {
        // Content starts with = & // /* or < so it must be quoted.
        all_safe = false;
    }

    size_t only_prepended_newlines = 0;
    size_t only_appended_newlines = 0;
    const char *ls = has_leading_space_nl(start, stop, &only_prepended_newlines);
    const char *es = has_ending_nl_space(start, stop, &only_appended_newlines);

    // We do not need to add a compound, if there is no leading nl+space or if there is pure newlines.
    // Likewise for the ending. Test this.
    if ((ls != NULL && only_prepended_newlines == 0) || // We have leading nl and some non-newlines.
        (es != NULL && only_appended_newlines == 0))    // We have ending nl and some non-newlines.
    {
        // Leading ending ws + nl, nl + ws will be trimmed, so we need a compound and entities.
        *add_compound = true;
    }
    else
    {
        *add_compound = false;
    }

    size_t max_single = 0;
    size_t curr_single = 0;
    size_t max_double = 0;
    size_t curr_double = 0;

    for (const char *i = start; i < stop; ++i)
    {
        char c = *i;
        all_safe &= is_safe_value_char(i, stop);
        if (c == '\'')
        {
            curr_single++;
            if (curr_single > max_single) max_single = curr_single;
        }
        else
        {
            curr_single = 0;
            if (c == '"')
            {
                curr_double++;
                if (curr_double > max_double) max_double = curr_double;
            }
            else
            {
                curr_double = 0;
            }
        }
    }

    bool leading_ending_sqs = false;
    bool leading_ending_dqs = false;
    // We default to using single quotes. But prefer_double_quotes can be set with --prefer-double-quotes
    bool use_dqs = prefer_double_quotes;

    if (*start == '\'' || *(stop-1) == '\'') leading_ending_sqs = true;
    if (*start == '"' || *(stop-1) == '"') leading_ending_dqs = true;

    if (leading_ending_sqs && !leading_ending_dqs)
    {
        // If there is leading and ending single quotes, then always use double quotes.
        use_dqs = true;
    }
    else if (!leading_ending_sqs && leading_ending_dqs)
    {
        // If there are leading ending double quotes, then always use single quotes.
        use_dqs = false;
    }
    else if (max_double > max_single && max_double > 0) use_dqs = false; // We have more doubles than singles, use single quotes.
    else if (max_double < max_single) use_dqs = true;  // We have fewer doubles than singles, use double quotes.
    else // max_double == max_single
    {
        assert(max_double == max_single);
        if (max_double > 0)
        {
            // If more than one quote is needed, then always use single quotes.
            use_dqs = false;
        }
    }

    size_t max;
    if (use_dqs)
    {
        max = max_double;
    }
    else
    {
        max = max_single;
    }

    // We found x quotes, thus we need x+1 quotes to quote them.
    if (max > 0) max++;
    // Content contains no quotes ', but has unsafe chars, a single quote is enough.
    if (max == 0 && !all_safe) max = 1;
    // Content contains two sequential '' quotes, must bump nof required quotes to 3.
    // Since two quotes means the empty string.
    if (max == 2) max = 3;

    if ((use_dqs && leading_ending_dqs) || (!use_dqs && leading_ending_sqs))
    {
        // If leading or ending quote, then add newlines both at the beginning and at the end.
        // Strictly speaking, if only a leading quote, then only newline at beginning is needed.
        // However to reduce visual confusion, we add newlines at beginning and end.

        // We might quote this using:
        // '''
        // 'howdy'
        // '''
        *add_nls = true;
    }
    else
    {
        *add_nls = false;
    }

    *use_double_quotes = use_dqs;

    return max;
}
#ifndef XMQ_NO_XMQ_PRINTING

/**
    count_necessary_slashes:
    @start: Start of buffer in which to count the slashes.
    @stop: Points to byte after buffer.

    Scan the comment to determine how it must be commented.
    If the comment contains asterisk plus slashes, then find the max num
    slashes after an asterisk. The returned value is 1 + this max.
*/
size_t count_necessary_slashes(const char *start, const char *stop)
{
    int max = 0;
    int curr = 0;
    bool counting = false;

    for (const char *i = start; i < stop; ++i)
    {
        char c = *i;
        if (counting)
        {
            if (c == '/')
            {
                curr++;
                if (curr > max) max = curr;
            }
            else
            {
                counting = false;
            }
        }

        if (!counting)
        {
            if (c == '*')
            {
                counting = true;
                curr = 0;
            }
        }
    }
    return max+1;
}

/**
  Scan the attribute names and find the max unicode character width.
*/
size_t find_attr_key_max_u_width(XMQAttr *a)
{
    size_t max = 0;
    while (a)
    {
        const char *name;
        const char *prefix;
        size_t total_u_len;
        attr_strlen_name_prefix(a, &name, &prefix, &total_u_len);

        if (total_u_len > max) max = total_u_len;
        a = xml_next_attribute(a);
    }
    return max;
}

/**
  Scan nodes until there is a node which is not suitable for using the = sign.
  I.e. it has multiple children or no children. This node unsuitable node is stored in
  restart_find_at_node or NULL if all nodes were suitable.
*/
size_t find_element_key_max_width(XMQNode* element, XMQNode* *restart_find_at_node)
{
    size_t max = 0;
    XMQNode* i = element;
    while (i)
    {
        if (!is_key_value_node(i) || xml_first_attribute(i))
        {
            if (i == element) *restart_find_at_node = xml_next_sibling(i);
            else *restart_find_at_node = i;
            return max;
        }
        const char *name;
        const char *prefix;
        size_t total_u_len;
        element_strlen_name_prefix(i, &name, &prefix, &total_u_len);

        if (total_u_len > max) max = total_u_len;
        i = xml_next_sibling(i);
    }
    *restart_find_at_node = NULL;
    return max;
}

/**
  Scan the namespace links and find the max unicode character width.
*/
// True if the node has a namespace declaration to print, ie with a uri (a namespace
// without a uri is an undeclared prefix, which has no declaration).
static bool has_printable_namespace_defs(XMQNode *node)
{
    for (XmlNs *ns = xml_first_namespace_def(node); ns; ns = xml_next_namespace_def(ns))
    {
        if (xml_namespace_href(ns) != NULL) return true;
    }
    return false;
}

size_t find_namespace_max_u_width(size_t max, XmlNs *ns)
{
    while (ns)
    {
        const char *prefix;
        size_t total_u_len;
        namespace_strlen_prefix(ns, &prefix, &total_u_len);

        // Print only new/overriding namespaces, an undeclared prefix (no uri) is not printed.
        if (xml_namespace_href(ns) != NULL && total_u_len > max) max = total_u_len;
        ns = xml_ns_next_decl(ns);
    }

    return max;
}

void print_nodes(XMQPrintState *ps, XMQNode *from, XMQNode *to, size_t align)
{
    XMQNode *i = from;
    XMQNode *restart_find_at_node = from;
    size_t max = 0;

    while (i)
    {
        // We need to search ahead to find the max width of the node names so that we can align the equal signs.
        if (!ps->output_settings->compact && i == restart_find_at_node)
        {
            max = find_element_key_max_width(i, &restart_find_at_node);
        }

        print_node(ps, i, max);
        i = xml_next_sibling(i);
    }
}

void print_content_node(XMQPrintState *ps, XMQNode *node)
{
    print_value(ps, node, NULL, NULL, LEVEL_XMQ, false);
}

void print_entity_node(XMQPrintState *ps, XMQNode *node)
{
    check_space_before_entity_node(ps);

    XMQColor c = COLOR_entity;

    print_utf8(ps, c, 1, "&", NULL);
    print_utf8(ps, c, 1, xml_node_name(node), NULL);
    print_utf8(ps, c, 1, ";", NULL);
}

void print_comment_line(XMQPrintState *ps, const char *start, const char *stop, bool compact)
{
    print_utf8(ps, COLOR_comment, 1, start, stop);
}

void print_comment_lines(XMQPrintState *ps, const char *start, const char *stop, bool compact)
{
    const char *i = start;
    const char *line = i;

    size_t num_slashes = count_necessary_slashes(start, stop);

    print_slashes(ps, NULL, "*", num_slashes);
    size_t add_spaces = ps->current_indent + 1 + num_slashes;
    if (!compact) {
        if (*i != '\n') print_white_spaces(ps, 1);
        add_spaces++;
    }

    size_t prev_line_indent = ps->line_indent;
    ps->line_indent = add_spaces;

    for (; i < stop; ++i)
    {
        if (*i == '\n')
        {
            if (line > start) {
                if (compact) {
                    print_slashes(ps, "*", "*", num_slashes);
                }
                else
                {
                    if (*(i-1) == 10)
                    {
                        // This is an empty line. Do not indent.
                        print_nl(ps, NULL, NULL);
                    }
                    else
                    {
                        print_nl_and_indent(ps, NULL, NULL);
                    }
                }
            }
            print_comment_line(ps, line, i, compact);
            line = i+1;
        }
    }
    if (line == start)
    {
        // No newlines found.
        print_comment_line(ps, line, i, compact);
    }
    else if (line < stop)
    {
        // There is a remaining line that ends with stop and not newline.
        if (line > start) {
            if (compact) {
                print_slashes(ps, "*", "*", num_slashes);
            }
            else
            {
                print_nl_and_indent(ps, NULL, NULL);
            }
        }
        print_comment_line(ps, line, i, compact);
    }
    else if (compact)
    {
        // The last newline, eg /*a*/**/
        print_slashes(ps, "*", "*", num_slashes);
    }
    else
    {
        // The comment ends with a newline. The parser drops the newline before the closing */, so an
        // empty line is added. The last * is put below the first *, which tells the parser the
        // indentation, or after the text when it starts below the first *.
        print_nl(ps, NULL, NULL);
        if (*start != '\n') ps->line_indent = add_spaces - 2;
        print_nl_and_indent(ps, NULL, NULL);
    }
    if (!compact && (line == start || line < stop || *start == '\n')) print_white_spaces(ps, 1);
    print_slashes(ps, "*", NULL, num_slashes);
    ps->last_char = '/';
    ps->line_indent = prev_line_indent;
}

void print_comment_node(XMQPrintState *ps, XMQNode *node)
{
    const char *comment = xml_element_content(node);
    const char *start = comment;
    const char *stop = comment+strlen(comment);

    check_space_before_comment(ps);

    bool has_newline = has_newlines(start, stop);
    if (!has_newline)
    {
        if (ps->output_settings->compact && count_necessary_slashes(start, stop) > 1)
        {
            // The comment contains */ and needs more slashes, eg //*x */ y*//.
            print_comment_lines(ps, start, stop, true);
        }
        else if (ps->output_settings->compact)
        {
            print_utf8(ps, COLOR_comment, 3, "/*", NULL, start, stop, "*/", NULL);
            ps->last_char = '/';
        }
        else
        {
            print_utf8(ps, COLOR_comment, 2, "// ", NULL, start, stop);
            ps->last_char = 1;
        }
    }
    else
    {
        print_comment_lines(ps, start, stop, ps->output_settings->compact);
        ps->last_char = '/';
    }
}

size_t print_element_name_and_attributes(XMQPrintState *ps, XMQNode *node)
{
    size_t name_len, prefix_len, total_u_len;
    const char *name;
    const char *prefix;

    XMQColor ns_color = COLOR_element_ns;
    XMQColor key_color = COLOR_element_key;
    XMQColor name_color = COLOR_element_name;

    check_space_before_key(ps);

    node_strlen_name_prefix(node, &name, &name_len, &prefix, &prefix_len, &total_u_len);

    if (prefix)
    {
        if (!strcmp(prefix, "xsl"))
        {
            //ns_color = COLOR_ns_override_xsl;
            key_color = COLOR_ns_override_xsl;
            name_color = COLOR_ns_override_xsl;
        }
        print_utf8(ps, ns_color, 1, prefix, NULL);
        print_utf8(ps, COLOR_ns_colon, 1, ":", NULL);
        /*
          Useful code to debug namespaces.
          print_utf8(ps, COLOR_ns_colon, 1, "[", NULL);
          char bb[64];
          snprintf(bb, 64, "node=%p ns=%p href=", node, node->ns);
          print_utf8(ps, key_color, 1, bb, NULL);
          print_utf8(ps, key_color, 1, node->ns->uri, NULL);
          print_utf8(ps, COLOR_ns_colon, 1, "] ", NULL);
        */
    }


    if (is_key_value_node(node) && !xml_first_attribute(node))
    {
        // Only print using key color if = and no attributes.
        // I.e. alfa=1
        print_utf8(ps, key_color, 1, name, NULL);
    }
    else
    {
        // All other cases print with node color.
        // I.e. alfa{a b} alfa(x=1)=1
        print_utf8(ps, name_color, 1, name, NULL);
    }

    bool has_non_empty_ns = has_printable_namespace_defs(node);

    if (xml_first_attribute(node) || has_non_empty_ns)
    {
        print_utf8(ps, COLOR_apar_left, 1, "(", NULL);
        print_attributes(ps, node);
        print_utf8(ps, COLOR_apar_right, 1, ")", NULL);
    }

    return total_u_len;
}

void print_leaf_node(XMQPrintState *ps,
                     XMQNode *node)
{
    print_element_name_and_attributes(ps, node);
}

void print_key_node(XMQPrintState *ps,
                    XMQNode *node,
                    size_t align)
{
    print_element_name_and_attributes(ps, node);

    if (!ps->output_settings->compact)
    {
        size_t len = ps->current_indent - ps->line_indent;
        size_t pad = 1;
        if (len < align) pad = 1+align-len;
        print_white_spaces(ps, pad);
    }
    print_utf8(ps, COLOR_equals, 1, "=", NULL);
    if (!ps->output_settings->compact) print_white_spaces(ps, 1);

    print_value(ps, xml_first_child(node), NULL, NULL, LEVEL_ELEMENT_VALUE, false);
}

void print_element_with_children(XMQPrintState *ps,
                                 XMQNode *node,
                                 size_t align)
{
    print_element_name_and_attributes(ps, node);

    void *from = xml_first_child(node);
    void *to = xml_last_child(node);

    check_space_before_opening_brace(ps);
    print_utf8(ps, COLOR_brace_left, 1, "{", NULL);

    ps->line_indent += ps->output_settings->add_indent;

    while (xml_prev_sibling((XMQNode*)from)) from = xml_prev_sibling((XMQNode*)from);
    assert(from != NULL);

    print_nodes(ps, (XMQNode*)from, (XMQNode*)to, align);

    ps->line_indent -= ps->output_settings->add_indent;

    check_space_before_closing_brace(ps);
    print_utf8(ps, COLOR_brace_right, 1, "}", NULL);
}

void print_doctype(XMQPrintState *ps, XMQNode *node)
{
    if (!node) return;

    check_space_before_key(ps);
    print_utf8(ps, COLOR_element_key, 1, "!DOCTYPE", NULL);
    if (!ps->output_settings->compact) print_white_spaces(ps, 1);
    print_utf8(ps, COLOR_equals, 1, "=", NULL);
    if (!ps->output_settings->compact) print_white_spaces(ps, 1);

    char *c = xml_save_node(node, 0, false, NULL);
    if (ps->output_settings->compact)
    {
        size_t n = strlen(c);
        char *end = c+n;
        for (char *i = c; i < end; ++i)
        {
            if (*i == '\n') *i = ' ';
        }
    }
    print_value(ps, NULL, c+10, c+strlen(c)-1, LEVEL_ELEMENT_VALUE, false);

    free(c);
}

void print_pi_node(XMQPrintState *ps, XMQNode *node)
{
    if (!node) return;

    check_space_before_key(ps);
    size_t name_len = strlen(xml_node_name(node));
    print_utf8(ps, COLOR_element_key, 2, "?", NULL, xml_node_name(node), NULL);
    if (!ps->output_settings->compact) print_white_spaces(ps, 1);
    print_utf8(ps, COLOR_equals, 1, "=", NULL);
    if (!ps->output_settings->compact) print_white_spaces(ps, 1);

    char *c = xml_save_node(node, 0, false, NULL);
    size_t n = strlen(c);
    // now detect if we need to add a leading/ending space.
    if (c[n-1] == '>' && c[n-2] == '?')
    {
        n-=2;
    }
    char *content = potentially_add_leading_ending_space(c+name_len+3, c+n);
    n = strlen(content);
    char *end = content+n;

    if (ps->output_settings->compact)
    {
        for (char *i = content; i < end; ++i)
        {
            if (*i == '\n') *i = ' ';
        }
    }

    print_value(ps, NULL, content, end, LEVEL_ELEMENT_VALUE, false);

    free(content);
    free(c);
}

void print_node(XMQPrintState *ps, XMQNode *node, size_t align)
{
    // Standalone quote must be quoted: 'word' 'some words'
    if (is_content_node(node))
    {
        return print_content_node(ps, node);
    }

    // This is an entity reference node. &something;
    if (is_entity_node(node))
    {
        return print_entity_node(ps, node);
    }

    // This is a comment // or /* ... */
    if (is_comment_node(node))
    {
        return print_comment_node(ps, node);
    }

    // This is a pi node ?something
    if (is_pi_node(node))
    {
        return print_pi_node(ps, node);
    }

    // This is doctype node.
    if (is_doctype_node(node))
    {
        return print_doctype(ps, node);
    }

    // This is a node with no children, ie br
    if (is_leaf_node(node))
    {
        return print_leaf_node(ps, node);
    }

    // This is a key = value or key = 'value value' node and there are no attributes.
    if (is_key_value_node(node))
    {
        return print_key_node(ps, node, align);
    }

    // All other nodes are printed
    return print_element_with_children(ps, node, align);
}

#endif // XMQ_NO_XMQ_PRINTING
void print_white_spaces(XMQPrintState *ps, int num)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQTheme *c = os->theme;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;
    if (c && c->whitespace.pre) write(writer_state, c->whitespace.pre, NULL);
    for (int i=0; i<num; ++i)
    {
        write(writer_state, os->indentation_space, NULL);
    }
    ps->current_indent += num;
    if (c && c->whitespace.post) write(writer_state, c->whitespace.post, NULL);
}
#ifndef XMQ_NO_XMQ_PRINTING

void print_all_whitespace(XMQPrintState *ps, const char *start, const char *stop, Level level)
{
    const char *i = start;
    while (true)
    {
        if (i >= stop) break;
        if (*i == ' ')
        {
            const char *j = i;
            while (*j == ' ' && j < stop) j++;
            check_space_before_quote(ps, level);
            print_quoted_spaces(ps, level_to_quote_color(level), (size_t)(j-i));
            i += j-i;
        }
        else
        {
            check_space_before_entity_node(ps);
            print_char_entity(ps, level_to_entity_color(level), i, stop);
            i++;
        }
    }
}

void print_explicit_spaces(XMQPrintState *ps, XMQColor c, int num)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    const char *pre = NULL;
    const char *post = NULL;
    getThemeStrings(os, c, &pre, &post);

    write(writer_state, pre, NULL);
    for (int i=0; i<num; ++i)
    {
        write(writer_state, os->explicit_space, NULL);
    }
    ps->current_indent += num;
    write(writer_state, post, NULL);
}

void print_quoted_spaces(XMQPrintState *ps, XMQColor color, int num)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    const char *pre = NULL;
    const char *post = NULL;
    getThemeStrings(os, color, &pre, &post);

    if (pre) write(writer_state, pre, NULL);
    write(writer_state, "'", NULL);
    for (int i=0; i<num; ++i)
    {
        write(writer_state, os->explicit_space, NULL);
    }
    ps->current_indent += num;
    ps->last_char = '\'';
    write(writer_state, "'", NULL);
    if (post) write(writer_state, post, NULL);
}

void print_quotes(XMQPrintState *ps, int num, XMQColor color, bool use_double_quotes)
{
    assert(num > 0);
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    const char *pre = NULL;
    const char *post = NULL;
    getThemeStrings(os, color, &pre, &post);

    if (pre) write(writer_state, pre, NULL);
    const char *q = "'";
    if (use_double_quotes) q = "\"";
    for (int i=0; i<num; ++i)
    {
        write(writer_state, q, NULL);
    }
    ps->current_indent += num;
    ps->last_char = q[0];
    if (post) write(writer_state, post, NULL);
}

void print_double_quote(XMQPrintState *ps, XMQColor color)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    const char *pre = NULL;
    const char *post = NULL;
    getThemeStrings(os, color, &pre, &post);

    if (pre) write(writer_state, pre, NULL);
    write(writer_state, "\"", NULL);
    ps->current_indent += 1;
    ps->last_char = '"';
    if (post) write(writer_state, post, NULL);
}

#endif // XMQ_NO_XMQ_PRINTING
void print_nl_and_indent(XMQPrintState *ps, const char *prefix, const char *postfix)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    if (postfix) write(writer_state, postfix, NULL);
    write(writer_state, os->explicit_nl, NULL);
    ps->current_indent = 0;
    ps->last_char = 0;
    print_white_spaces(ps, ps->line_indent);
    if (ps->restart_line) write(writer_state, ps->restart_line, NULL);
    if (prefix) write(writer_state, prefix, NULL);
}
#ifndef XMQ_NO_XMQ_PRINTING

void print_nl(XMQPrintState *ps, const char *prefix, const char *postfix)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    if (postfix) write(writer_state, postfix, NULL);
    write(writer_state, os->explicit_nl, NULL);
    ps->current_indent = 0;
    ps->last_char = 0;
    if (ps->restart_line) write(writer_state, ps->restart_line, NULL);
    if (prefix) write(writer_state, prefix, NULL);
}

size_t print_char_entity(XMQPrintState *ps, XMQColor color, const char *start, const char *stop)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;
    const char *pre, *post;
    getThemeStrings(os, color, &pre, &post);

    int uc = 0;
    size_t bytes = 0;
    if (decode_utf8(start, stop, &uc, &bytes))
    {
        // Max entity &#1114112; max buf is 11 bytes including terminating zero byte.
        char buf[32] = {};
        memset(buf, 0, sizeof(buf));

        const char *replacement = NULL;
        if (ps->output_settings->escape_non_7bit &&
            ps->output_settings->output_format == XMQ_CONTENT_HTMQ)
        {
            replacement = toHtmlEntity(uc);
        }

        if (replacement)
        {
            snprintf(buf, 32, "&%s;", replacement);
        }
        else
        {
            snprintf(buf, 32, "&#%d;", uc);
        }

        if (pre) write(writer_state, pre, NULL);
        print_utf8(ps, COLOR_none, 1, buf, NULL);
        if (post) write(writer_state, post, NULL);

        ps->last_char = ';';
        ps->current_indent += strlen(buf);
    }
    else
    {
        if (pre) write(writer_state, pre, NULL);
        write(writer_state, "&badutf8;", NULL);
        if (post) write(writer_state, post, NULL);
    }

    return bytes;
}

void print_slashes(XMQPrintState *ps, const char *pre, const char *post, size_t n)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;
    const char *cpre = NULL;
    const char *cpost = NULL;
    getThemeStrings(os, COLOR_comment, &cpre, &cpost);

    if (cpre) write(writer_state, cpre, NULL);
    if (pre) write(writer_state, pre, NULL);
    for (size_t i = 0; i < n; ++i) write(writer_state, "/", NULL);
    if (post) write(writer_state, post, NULL);
    if (cpost) write(writer_state, cpost, NULL);
}

bool need_separation_before_attribute_key(XMQPrintState *ps)
{
    // If the previous value was quoted, then no space is needed, ie.
    // 'x y z'key=
    // If the previous text was attribute start, then no space is needed, ie.
    // (key=
    // If the previous text was compound endt, then no space is needed, ie.
    // ))key=
    // If the previous text was entity, then no space is needed, ie.
    // &x10;key=
    // if previous value was text, then a space is necessary, ie.
    // xyz key=
    char c = ps->last_char;
    return c != 0 && c != '\'' && c != '"' && c != '(' && c != ')' && c != ';';
}

bool need_separation_before_entity(XMQPrintState *ps)
{
    // No space needed for:
    // 'x y z'&nbsp;
    // =&nbsp;
    // {&nbsp;
    // }&nbsp;
    // ;&nbsp;
    // Otherwise a space is needed:
    // xyz &nbsp;
    char c = ps->last_char;
    return c != 0 && c != '=' && c != '\'' && c != '"' && c != '{' && c != '}' && c != ';' && c != '(' && c != ')';
}

bool need_separation_before_element_name(XMQPrintState *ps)
{
    // No space needed for:
    // 'x y z'key=
    // {key=
    // }key=
    // ;key=
    // */key=
    // )key=
    // Otherwise a space is needed:
    // xyz key=
    char c = ps->last_char;
    return c != 0 && c != '\'' && c != '"' && c != '{' && c != '}' && c != ';' && c != ')' && c != '/';
}

bool need_separation_before_quote(XMQPrintState *ps)
{
    // If the previous node was quoted, then a space is necessary, ie
    // 'a b c' 'next quote'
    // for simplicity we also separate "a b c" this could be improved.
    // otherwise last char is the end of a text value, and no space is necessary, ie
    // key=value'next quote'
    char c = ps->last_char;
    return c == '\'' || c == '"';
}

bool need_separation_before_comment(XMQPrintState *ps)
{
    // If the previous value was quoted, then then no space is needed, ie.
    // 'x y z'/*comment*/
    // If the previous value was an entity &...; then then no space is needed, ie.
    // &nbsp;/*comment*/
    // if previous value was text, then a space is necessary, ie.
    // xyz /*comment*/
    // if previous value was } or )) then no space is is needed.
    // }/*comment*/   ((...))/*comment*/
    char c = ps->last_char;
    return c != 0 && c != '\'' && c != '"' && c != '{' && c != ')' && c != '}' && c != ';';
}

void check_space_before_attribute(XMQPrintState *ps)
{
    char c = ps->last_char;
    if (c == '(') return;
    if (!ps->output_settings->compact)
    {
        print_nl_and_indent(ps, NULL, NULL);
    }
    else if (need_separation_before_attribute_key(ps))
    {
        print_white_spaces(ps, 1);
    }
}

void check_space_before_entity_node(XMQPrintState *ps)
{
    char c = ps->last_char;
    if (c == '(') return;
    if (!ps->output_settings->compact && c != '=')
    {
        print_nl_and_indent(ps, NULL, NULL);
    }
    else if (need_separation_before_entity(ps))
    {
        print_white_spaces(ps, 1);
    }
}


void check_space_before_quote(XMQPrintState *ps, Level level)
{
    char c = ps->last_char;
    if (c == 0) return;
    if (!ps->output_settings->compact && (c != '=' || level == LEVEL_XMQ) && c != '(')
    {
        print_nl_and_indent(ps, NULL, NULL);
    }
    else if (need_separation_before_quote(ps))
    {
        print_white_spaces(ps, 1);
    }
}

void check_space_before_key(XMQPrintState *ps)
{
    char c = ps->last_char;
    if (c == 0) return;

    if (!ps->output_settings->compact)
    {
        print_nl_and_indent(ps, NULL, NULL);
    }
    else if (need_separation_before_element_name(ps))
    {
        print_white_spaces(ps, 1);
    }
}

void check_space_before_opening_brace(XMQPrintState *ps)
{
    char c = ps->last_char;

    if (!ps->output_settings->compact)
    {
        if (c == ')')
        {
            print_nl_and_indent(ps, NULL, NULL);
        }
        else
        {
            print_white_spaces(ps, 1);
        }
    }
}

void check_space_before_closing_brace(XMQPrintState *ps)
{
    if (!ps->output_settings->compact)
    {
        print_nl_and_indent(ps, NULL, NULL);
    }
}

void check_space_before_comment(XMQPrintState *ps)
{
    char c = ps->last_char;

    if (c == 0) return;
    if (!ps->output_settings->compact)
    {
        print_nl_and_indent(ps, NULL, NULL);
    }
    else if (need_separation_before_comment(ps))
    {
        print_white_spaces(ps, 1);
    }
}


void print_attribute(XMQPrintState *ps, XMQAttr *a, size_t align)
{
    check_space_before_attribute(ps);

    const char *key;
    const char *prefix;
    size_t total_u_len;

    attr_strlen_name_prefix(a, &key, &prefix, &total_u_len);

    if (prefix)
    {
        print_utf8(ps, COLOR_attr_ns, 1, prefix, NULL);
        print_utf8(ps, COLOR_ns_colon, 1, ":", NULL);
    }

    //Useful code to debug namespaces.
    /*
    print_utf8(ps, COLOR_ns_colon, 1, "[", NULL);
    char bb[64];
    snprintf(bb, 64, "node=%p ns=%p href=", a, a->ns);
    print_utf8(ps, COLOR_ns_colon, 1, bb, NULL);
    if (a->ns && a->ns->uri)
    {
        print_utf8(ps, COLOR_ns_colon, 1, a->ns->uri, NULL);
    }
    print_utf8(ps, COLOR_ns_colon, 1, "] ", NULL);
    */

    print_utf8(ps, COLOR_attr_key, 1, key, NULL);

    XMQNode *value = xml_node_first_child(xml_attr_node(a));
    if (value != NULL && !is_single_empty_text_node(value))
    {
        if (!ps->output_settings->compact) print_white_spaces(ps, 1+align-total_u_len);

        print_utf8(ps, COLOR_equals, 1, "=", NULL);

        if (!ps->output_settings->compact) print_white_spaces(ps, 1);

        print_value(ps, value, NULL, NULL, LEVEL_ATTR_VALUE, false);
    }
}

void print_namespace_declaration(XMQPrintState *ps, XmlNs *ns, size_t align)
{
    // A namespace without a uri is an undeclared prefix, eg local:thing without xmlns:local,
    // there is no declaration to print (like the xml printer). The prefix stays in the names.
    if (xml_namespace_href(ns) == NULL) return;

    check_space_before_attribute(ps);

    const char *prefix;
    size_t total_u_len;

    namespace_strlen_prefix(ns, &prefix, &total_u_len);

    print_utf8(ps, COLOR_ns_declaration, 1, "xmlns", NULL);

    if (prefix)
    {
        print_utf8(ps, COLOR_ns_colon, 1, ":", NULL);
        XMQColor ns_color = COLOR_attr_ns;
        if (!strcmp(prefix, "xsl")) ns_color = COLOR_ns_override_xsl;
        print_utf8(ps, ns_color, 1, prefix, NULL);
    }

    const char *v = xml_namespace_href(ns);

    if (v != NULL)
    {
        if (!ps->output_settings->compact) print_white_spaces(ps, 1+align-total_u_len);

        print_utf8(ps, COLOR_equals, 1, "=", NULL);

        if (!ps->output_settings->compact) print_white_spaces(ps, 1);

        print_value(ps, NULL, v, v+strlen(v), LEVEL_ATTR_VALUE, false);
    }
}


void print_attributes(XMQPrintState *ps,
                      XMQNode* node)
{
    XMQAttr *a = xml_first_attribute(node);

    size_t max = 0;
    if (!ps->output_settings->compact) max = find_attr_key_max_u_width(a);

    XmlNs *ns = xml_first_namespace_def(node);
    if (!ps->output_settings->compact) max = find_namespace_max_u_width(max, ns);

    size_t line_indent = ps->line_indent;
    ps->line_indent = ps->current_indent;
    while (a)
    {
        print_attribute(ps, a, max);
        a = xml_next_attribute(a);
    }

    while (ns)
    {
        print_namespace_declaration(ps, ns, max);
        ns = xml_next_namespace_def(ns);
    }

    ps->line_indent = line_indent;
}

// True if the content has lines after the first and every such line with content starts
// with a space, eg x\n y, then the parser would remove the space as incidental indentation.
static bool continuation_lines_indented(const char *start, const char *stop)
{
    bool found = false;
    const char *i = start;
    while (i < stop && *i != '\n') i++;
    while (i < stop)
    {
        // At a newline, look at the next line.
        i++;
        const char *line_start = i;
        while (i < stop && *i == ' ') i++;
        if (i < stop && *i != '\n' && *i != '\r')
        {
            if (i == line_start) return false; // A line with content and no indentation.
            found = true;
        }
        while (i < stop && *i != '\n') i++;
    }
    return found;
}

// True if every line of the content with content starts with a space (the leading empty
// lines are skipped), then the parser would remove the space as incidental indentation if
// there is no closing quote line that gives the indentation.
static bool all_lines_indented(const char *start, const char *stop)
{
    bool found = false;
    const char *i = start;
    while (i < stop)
    {
        const char *line_start = i;
        while (i < stop && *i == ' ') i++;
        if (i < stop && *i != '\n' && *i != '\r')
        {
            if (i == line_start) return false;
            found = true;
        }
        while (i < stop && *i != '\n') i++;
        if (i < stop) i++;
    }
    return found;
}

void print_quote_lines_and_color_uwhitespace(XMQPrintState *ps,
                                             XMQColor color,
                                             const char *start,
                                             const char *stop)
{
    XMQOutputSettings *os = ps->output_settings;
    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    const char *pre, *post;
    getThemeStrings(os, color, &pre, &post);

    if (pre) write(writer_state, pre, NULL);

    const char *old_restart_line = ps->restart_line;
    if (!post) ps->restart_line = pre;
    else ps->restart_line = NULL;

    // The parser removes the incidental indentation, the smallest indentation of the lines
    // after the first. If every such line with content starts with a space, eg 'x\n y',
    // that space would be removed too. Then the content starts on its own line, where the
    // parser takes the indentation of the closing quote line as the incidental indentation.
    bool lead_nl = (*start == '\n') || continuation_lines_indented(start, stop);

    // We are leading with a newline, print an extra into the quote, which will be trimmed away during parse.
    if (*start == '\n')
    {
        print_nl(ps, pre, post);
    }
    else if (lead_nl)
    {
        print_nl_and_indent(ps, pre, post);
    }

    bool all_newlines = true;
    for (const char *i = start; i < stop;)
    {
        if (*i == '\n')
        {
            if (stop - i > 1 && *(i+1) != '\n')
            {
                print_nl_and_indent(ps, pre, post);
            }
            else
            {
                print_nl(ps, pre, post);
            }
            i++;
        }
        else
        {
            i += print_utf8_char(ps, i, stop);
            all_newlines = false;
        }
    }
    // We are ending with a newline, print an extra into the quote, which will be trimmed away during parse.
    // When the content started on its own line (lead_nl), the parser takes the indentation of the
    // closing quote line as the incidental indentation, then the closing quote is aligned with
    // the content. Otherwise the content is one column after the quote and so is the closing
    // quote line, eg 'a\n    b\n' is printed as:
    // 'a
    //  b
    // '
    if (*(stop-1) == '\n')
    {
        // Only newlines, the indentation does not matter, the closing quote is aligned with the quote.
        bool align_with_quote = !lead_nl || all_newlines;
        if (align_with_quote) ps->line_indent--;
        if (!all_newlines)
        {
            print_nl_and_indent(ps, NULL, post);
        }
        else
        {
            ps->current_indent = 0;
            ps->last_char = 0;
            print_white_spaces(ps, ps->line_indent);
            // The last print_nl started the color again.
            if (post) write(writer_state, post, NULL);
        }
        if (align_with_quote) ps->line_indent++;
    }
    // The content started on its own line and every line is indented, then the closing quote
    // is put on its own line, aligned with the content, to give the incidental indentation.
    // The parser drops this last newline.
    if (lead_nl && *(stop-1) != '\n' && all_lines_indented(start, stop))
    {
        print_nl_and_indent(ps, NULL, post);
    }
    else if (*(stop-1) != '\n' && post) write(writer_state, post, NULL);
    ps->restart_line = old_restart_line;
}

void print_safe_leaf_quote(XMQPrintState *ps,
                           XMQColor c,
                           const char *start,
                           const char *stop)
{
    bool compact = ps->output_settings->compact;
    bool force = true;
    bool add_nls = false;
    bool add_compound = false;
    bool use_double_quotes = false;
    int numq = count_necessary_quotes(start, stop, &add_nls, &add_compound, ps->output_settings->prefer_double_quotes, &use_double_quotes);
    size_t indent = ps->current_indent;

    if (numq > 0)
    {
        // If nl_begin is true and we have quotes, then we have to forced newline already due to quotes at
        // the beginning or end, therefore we use indent as is, however if
        if (add_nls == false) // then we might have to adjust the indent, or even introduce a nl_begin/nl_end.
        {
            if (indent == (size_t)-1)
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
                if (numq < 4 || compact)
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
                    // More than 3 quotes and not compact, then we add newlines.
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

    if (numq == 0 && force) numq = 1;

    size_t old_line_indent = 0;

    if (add_nls)
    {
        old_line_indent = ps->line_indent;
        ps->line_indent = ps->current_indent;
    }

    print_quotes(ps, numq, c, use_double_quotes);

    if (!add_nls)
    {
        old_line_indent = ps->line_indent;
        ps->line_indent = ps->current_indent;
    }

    if (add_nls)
    {
        print_nl_and_indent(ps, NULL, NULL);
    }

    print_quote_lines_and_color_uwhitespace(ps,
                                            c,
                                            start,
                                            stop);

    if (!add_nls)
    {
        ps->line_indent = old_line_indent;
    }

    if (add_nls)
    {
        print_nl_and_indent(ps, NULL, NULL);
    }

    print_quotes(ps, numq, c, use_double_quotes);

    if (add_nls)
    {
        ps->line_indent = old_line_indent;
    }
}

const char *find_next_line_end(XMQPrintState *ps, const char *start, const char *stop)
{
    const char *i = start;

    while (i < stop)
    {
        int c = (int)((unsigned char)*i);
        if (c == '\n') break;
        i++;
    }

    return i;
}

const char *find_next_char_that_needs_escape(XMQPrintState *ps, const char *start, const char *stop, bool using_dquotes)
{
    if (start >= stop) return start;

    bool compact = ps->output_settings->compact;
    bool newlines = ps->output_settings->escape_newlines;
    bool escape_tabs = ps->output_settings->escape_tabs;
    bool non7bit = ps->output_settings->escape_non_7bit;

    const char *i = start;
    char q = '\'';
    if (using_dquotes) q = '"';
    if (*i == q && compact) return i;
    const char *pre_stop = stop-1;
    if (compact && *pre_stop == q)
    {
        while (pre_stop > start && *pre_stop == q) pre_stop--;
        pre_stop++;
    }

    // Spaces and tabs at the end of a line in a multiline quote are removed by the parser,
    // so they are escaped. Also at the end of a multiline text where every line is indented,
    // since then the closing quote is put on its own line (see print_quote_lines_and_color_uwhitespace).
    bool escape_trailing = false;
    if (!compact && (*(stop-1) == ' ' || *(stop-1) == '\t') && memchr(start, '\n', stop-start))
    {
        escape_trailing = all_lines_indented(start, stop);
    }

    while (i < stop)
    {
        int c = (int)((unsigned char)*i);
        if (!compact && (c == ' ' || c == '\t'))
        {
            const char *j = i;
            while (j < stop && (*j == ' ' || *j == '\t')) j++;
            if (j < stop && (*j == '\n' || *j == '\r'))
            {
                // Only if the newline is inside the quote, ie the next line continues the quote.
                const char *k = j;
                if (*k == '\r' && stop - k > 1 && *(k+1) == '\n') k++;
                k++;
                if (k < stop)
                {
                    int n = (int)((unsigned char)*k);
                    bool next_escaped = (newlines && n == '\n') || (non7bit && n > 126) ||
                                        (n < 32 && n != '\t' && n != '\n') || (n == '\t' && escape_tabs);
                    if (!next_escaped) break;
                }
            }
            if (j == stop && escape_trailing) break;
        }
        if (compact && c == q && i == pre_stop) break;
        if (newlines && c == '\n') break;
        if (non7bit && c > 126) break;
        if (c < 32 && c != '\t' && c != '\n') break;
        if (c == '\t' && escape_tabs) break;
        i++;
    }

    // Now move backwards, perhaps there was newlines before this problematic character...
    // Then we have to escape those as well since they are ending the previous quote.
    /*
    const char *j = i-1;
    while (j > start)
    {
        int c = (int)((unsigned char)*j);
        if (c != '\n') break;
        j--;
        }*/
    return i; // j+1;
}

void print_value_internal_text(XMQPrintState *ps,
                               const char *start,
                               const char *stop,
                               Level level,
                               bool using_dquotes,
                               bool already_compounded)
{
    if (!stop) stop = start+strlen(start);

    if (!start || start >= stop || start[0] == 0)
    {
        // This is for empty attribute values.
        // Empty elements do not have print_value invoked so there is no equal char printed here (eg = '')
        check_space_before_quote(ps, level);
        print_utf8(ps, level_to_quote_color(level), 1, "''", NULL);
        return;
    }

    if (has_all_quotes(start, stop))
    {
        // A text with all single quotes or all double quotes.
        // "''''''''" or '"""""""'
        check_space_before_quote(ps, level);
        bool is_dq = *start == '"';
        print_quotes(ps, 1, level_to_quote_color(level), !is_dq);
        print_quotes(ps, stop-start, level_to_quote_color(level), is_dq);
        print_quotes(ps, 1, level_to_quote_color(level), !is_dq);
        return;
    }

    bool all_space = false;
    bool only_newlines = false;
    bool all_whitespace = has_all_whitespace(start, stop, &all_space, &only_newlines);

    if (all_space)
    {
        // This are all normal ascii 32 spaces. Print like: '     '
        check_space_before_quote(ps, level);
        print_quoted_spaces(ps, level_to_quote_color(level), (size_t)(stop-start));
        return;
    }

    if (all_whitespace)
    {
        if (only_newlines && !ps->output_settings->compact && ((size_t)(stop-start)) > 1)
        {
            // All newlines and more than 1 newline. This is printed further on.
        }
        else
        {
            // All whitespace, but more than just normal spaces, ie newlines!
            // This is often the case with trimmed whitespace, lets print using
            // entities, which makes this content be easy to spot when --trim=none is used.
            // Also works both for normal and compact mode.
            print_all_whitespace(ps, start, stop, level);
            return;
        }
    }

    if (is_xmq_text_value(start, stop) && (level == LEVEL_ELEMENT_VALUE || level == LEVEL_ATTR_VALUE))
    {
        // This is a key_node text value or an attribute text value, ie key = 123 or color=blue, ie no quoting needed.
        print_utf8(ps, level_to_quote_color(level), 1, start, stop);
        // A last ; / or = means that an entity, a comment or an equals sign was printed,
        // which needs no space before the next key or entity in compact mode. After a
        // text value, eg url=http://x/ x=a; or x=a= a space is needed, like after any
        // other text.
        char c = ps->last_char;
        if (c == ';' || c == '/' || c == '=') ps->last_char = 'a';
        return;
    }

    size_t only_prepended_newlines = 0;
    const char *new_start = has_leading_space_nl(start, stop, &only_prepended_newlines);
    if (new_start && only_prepended_newlines == 0)
    {
        // We have a leading mix of newlines and whitespace.
        print_all_whitespace(ps, start, new_start, level);
        start = new_start;
    }

    size_t only_appended_newlines = 0;
    const char *new_stop = has_ending_nl_space(start, stop, &only_appended_newlines);
    const char *old_stop = stop;
    if (new_stop && only_appended_newlines == 0)
    {
        // We have an ending mix of newlines and whitespace.
        stop = new_stop;
        // Move forward over normal spaces.
        while (stop < old_stop && *stop == ' ') stop++;
    }

    // Ok, normal content to be quoted. However we might need to split the content
    // at chars that need to be replaced with character entities. Normally no
    // chars need to be replaced. But in compact mode, the \n newlines are replaced with &#10;
    // If content contains CR LF its replaced with &#13;&#10;
    // Also one can replace all non-ascii chars with their entities if so desired.
    for (const char *from = start; from < stop; )
    {
        const char *to = find_next_char_that_needs_escape(ps, from, stop, using_dquotes);
        if (from == to)
        {
            check_space_before_entity_node(ps);
            to += print_char_entity(ps, level_to_entity_color(level), from, stop);
            while (stop - from > 1 && *(from+1) == '\n')
            {
                // Special case, we have escaped something right before newline(s).
                // Escape the newline(s) as well. This is important for CR LF.
                // If not then we have to loop around detecting that the newline
                // is leading a quote and needs to be escaped. Escape it here already.
                from++;
                check_space_before_entity_node(ps);
                to += print_char_entity(ps, level_to_entity_color(level), from, stop);
            }
        }
        else
        {
            bool add_nls = false;
            bool add_compound = false;
            bool compact = ps->output_settings->compact;
            bool use_double_quotes = false;
            count_necessary_quotes(from, to, &add_nls, &add_compound, ps->output_settings->prefer_double_quotes, &use_double_quotes);
            if (!add_compound && (!add_nls || !compact))
            {
                check_space_before_quote(ps, level);
                print_safe_leaf_quote(ps, level_to_quote_color(level), from, to);
            }
            else
            {
                print_value(ps, NULL, from, to, level, already_compounded);
            }
        }
        from = to;
    }

    if (new_stop && only_appended_newlines == 0)
    {
        // This trailing whitespace could not be printed inside the quote.
        print_all_whitespace(ps, stop, old_stop, level);
    }
}

#endif // XMQ_NO_XMQ_PRINTING
void print_color_pre(XMQPrintState *ps, XMQColor color)
{
    XMQOutputSettings *os = ps->output_settings;
    const char *pre = NULL;
    const char *post = NULL;
    getThemeStrings(os, color, &pre, &post);

    if (pre)
    {
        XMQWrite write = os->content.write;
        void *writer_state = os->content.writer_state;
        write(writer_state, pre, NULL);
    }
}
#ifndef XMQ_NO_XMQ_PRINTING

#endif // XMQ_NO_XMQ_PRINTING
void print_color_post(XMQPrintState *ps, XMQColor color)
{
    XMQOutputSettings *os = ps->output_settings;
    const char *pre = NULL;
    const char *post = NULL;
    getThemeStrings(os, color, &pre, &post);

    XMQWrite write = os->content.write;
    void *writer_state = os->content.writer_state;

    if (post)
    {
        write(writer_state, post, NULL);
    }
    else
    {
        write(writer_state, ps->replay_active_color_pre, NULL);
    }
}
#ifndef XMQ_NO_XMQ_PRINTING


/**
   print_value_internal:
   @ps: Print state.
   @node: Text node to be printed.
   @level: Printing node, key_value, kv_compound, attr_value, av_compound

   Print content as:
   EMPTY_: ''
   ENTITY: &#10;
   QUOTES: ( &apos;&apos; )
   WHITSP: ( &#32;&#32;&#10;&#32;&#32; )
   SPACES: '      '
   TEXT  : /root/home/foo&123
   QUOTE : 'x y z'
   QUOTEL: 'xxx
            yyy'
*/
void print_value_internal(XMQPrintState *ps, XMQNode *node, const char *start, const char *stop, Level level, bool using_dquotes, bool already_compounded)
{
    if (node && xml_node_kind(node) == XML_DOM_ENTITY_REF)
    {
        print_entity_node(ps, node);
        return;
    }

    if (!start)
    {
        start = xml_element_content(node);
        stop = NULL;
    }
    print_value_internal_text(ps, start, stop, level, using_dquotes, already_compounded);
}

/**
   quote_needs_compounded:
   @ps: The print state.
   @start: Content buffer start.
   @stop: Points to after last buffer byte.
   @prefer_dquotes: From the user preferences.
   @use_dquotes: Set to true if double quotes are needed.

   Used to determine early if the quote needs to be compounded.
*/
bool quote_needs_compounded(XMQPrintState *ps, const char *start, const char *stop, bool prefer_dquotes, bool *use_dquotes)
{
    bool compact = ps->output_settings->compact;
    bool escape_tabs = ps->output_settings->escape_tabs;
    if (stop == start+1)
    {
        // A single quote becomes &apos;
        // A single newline becomes &#10;
        // A single cr becomes &#13;
        // A single tab becomes &#9;
        if (*start == '\'') return false;
        if (*start == '\n') return false;
        if (*start == '\r') return false;
        if (*start == '\t') return false;
    }

    bool all_space, only_newlines;
    if (has_all_whitespace(start, stop, &all_space, &only_newlines) && !all_space && (compact || !only_newlines))
    {
        // Spaces, tabs and newlines are printed as several parts, see print_all_whitespace.
        return true;
    }

    size_t only_leading_newlines = 0;
    const char *ls = has_leading_space_nl(start, stop, &only_leading_newlines);
    if (ls != NULL && only_leading_newlines == 0) return true;
    size_t only_ending_newlines = 0;
    const char *es = has_ending_nl_space(start, stop, &only_ending_newlines);
    if (es != NULL && only_ending_newlines == 0) return true;

    if (!compact && start < stop && find_next_char_that_needs_escape(ps, start, stop, *use_dquotes) < stop)
    {
        // The quote is split, eg spaces at the end of a line are escaped.
        return true;
    }

    if (compact)
    {
        // In compact form newlines must be escaped: &#10;
        if (has_newlines(start, stop)) return true;
        // In compact form leading or ending single quotes triggers &#39; escapes
        // since we cannot use the multiline quote trick:
        // '''
        // 'alfa'
        // '''
        if (has_leading_ending_different_quotes(start, stop)) return true;
    }

    bool newlines = ps->output_settings->escape_newlines;
    bool non7bit = ps->output_settings->escape_non_7bit;
    int num_squotes = 0;
    int num_dquotes = 0;
    bool needs_compounded = false;

    for (const char *i = start; i < stop; ++i)
    {
        int c = (int)(unsigned char)(*i);
        if (c == '\'')
        {
            num_squotes++;
            continue;
        }
        if (c == '"')
        {
            num_dquotes++;
            continue;
        }
        if (newlines && c == '\n')
        {
            needs_compounded = true;
            continue;
        }
        if (non7bit && c > 126)
        {
            needs_compounded = true;
            continue;
        }
        if (c < 32 && c != '\t' && c != '\n')
        {
            needs_compounded = true;
            continue;
        }
        if (c == '\t' && escape_tabs)
        {
            needs_compounded = true;
            continue;
        }
    }

    if (num_dquotes == 0 && num_squotes == 0)
    {
        // No single or double quotes found, default to preferred quoting style.
        *use_dquotes = prefer_dquotes;
    }
    else if (num_dquotes > 0 && num_dquotes > 0)
    {
        // We have a mix of quotes. If first and last char is different, then we do not need a compound.
        char a = *(start);
        char b = *(stop-1);
        if (a == b)
        {
            // First and last are the same. Are they quotes?
            if (a == '\'' || a == '"')
            {
                // They are quotes. So use double quotes if they are single quotes.
                *use_dquotes = a == '\'';
            }
            else
            {
                // Same but not quotes, use the default quotes.
                *use_dquotes = prefer_dquotes;
            }
        }
        else
        {
            // First and last are different. Are they both quotes?
            if ((a == '\'' || a == '"') && (b == '\'' || b == '"'))
            {
                // We need compounded since there is no safe way to quote both sides.
                needs_compounded = true;
                *use_dquotes = prefer_dquotes;
            }
            else if (a == '\'' || a == '"')
            {
                // Only first is a quote. Use double quotes only if this is a single quote.
                *use_dquotes = a == '\'';
            }
            else if (b == '\'' || b == '"')
            {
                // Only last is a quote. Use double quotes only if this is a single quote.
                *use_dquotes = b == '\'';
            }
            else
            {
                // Niether are quotes. Use double quotes if the number of single quotes are greater than the number of double quotes.
                *use_dquotes = (num_squotes > num_dquotes);
            }
        }
    }
    else
    {
        if (num_squotes > 0) *use_dquotes = true;
        if (num_dquotes > 0) *use_dquotes = false;
    }
    return needs_compounded;
}

void print_value(XMQPrintState *ps,
                 XMQNode *node,
                 const char *start,
                 const char *stop,
                 Level level,
                 bool already_compounded)
{
    // Either print a node or start-stop. Not both.
    assert(!(node && start));

    // Check if there are more than one part, if so the value has to be compounded.
    bool is_compound = level != LEVEL_XMQ && node != NULL && xml_node_next(node) != NULL;
    bool prefer_dquotes = ps->output_settings->prefer_double_quotes;
    bool use_dquotes = prefer_dquotes;

    // Check if the single part will split into multiple parts and therefore needs to be compounded.
    if (level != LEVEL_XMQ && (start || (!is_compound && node && !is_entity_node(node))))
    {
        // Check if there are leading ending quotes/whitespace. But also
        // if compact output and there are newlines inside.
        if (!start)
        {
            start = xml_element_content(node);
            stop = start+strlen(start);
        }
        is_compound = quote_needs_compounded(ps, start, stop, prefer_dquotes, &use_dquotes);
    }

    size_t old_line_indent = ps->line_indent;

    if (is_compound && !already_compounded)
    {
        level = enter_compound_level(level);
        print_utf8(ps, COLOR_cpar_left, 1, "(", NULL);
        if (!ps->output_settings->compact) print_white_spaces(ps, 1);
        ps->line_indent = ps->current_indent;
    }

    if (start)
    {
        print_value_internal(ps, NULL, start, stop, level, use_dquotes, is_compound);
    }
    else
    {
        for (XMQNode *i = node; i; i = xml_next_sibling(i))
        {
            print_value_internal(ps, i, start, stop, level, use_dquotes, is_compound);
            if (level == LEVEL_XMQ) break;
        }
    }

    if (is_compound && !already_compounded)
    {
        if (!ps->output_settings->compact) print_white_spaces(ps, 1);
        print_utf8(ps, COLOR_cpar_right, 1, ")", NULL);
    }

    ps->line_indent = old_line_indent;
}

void node_strlen_name_prefix(XMQNode *node,
                        const char **name, size_t *name_len,
                        const char **prefix, size_t *prefix_len,
                        size_t *total_len)
{
    *name_len = strlen(xml_node_name(node));
    *name = xml_node_name(node);

    if (xml_node_ns_prefix(node))
    {
        *prefix = xml_node_ns_prefix(node);
        *prefix_len = strlen(*prefix);
        *total_len = *name_len + *prefix_len +1;
    }
    else
    {
        *prefix = NULL;
        *prefix_len = 0;
        *total_len = *name_len;
    }
    assert(*name != NULL);
}

#endif // XMQ_NO_XMQ_PRINTING
void attr_strlen_name_prefix(XMQAttr *attr, const char **name, const char **prefix, size_t *total_u_len)
{
    *name = xml_attr_name(attr);
    size_t name_b_len;
    size_t name_u_len;
    size_t prefix_b_len;
    size_t prefix_u_len;
    str_b_u_len(*name, NULL, &name_b_len, &name_u_len);

    if (xml_node_ns_prefix(xml_attr_node(attr)))
    {
        *prefix = xml_node_ns_prefix(xml_attr_node(attr));
        str_b_u_len(*prefix, NULL, &prefix_b_len, &prefix_u_len);
        *total_u_len = name_u_len + prefix_u_len + 1;
    }
    else
    {
        *prefix = NULL;
        prefix_b_len = 0;
        prefix_u_len = 0;
        *total_u_len = name_u_len;
    }
    assert(*name != NULL);
}
#ifndef XMQ_NO_XMQ_PRINTING

#endif // XMQ_NO_XMQ_PRINTING
void namespace_strlen_prefix(XmlNs *ns, const char **prefix, size_t *total_u_len)
{
    size_t prefix_b_len;
    size_t prefix_u_len;

    if (xml_ns_prefix(ns))
    {
        *prefix = xml_ns_prefix(ns);
        str_b_u_len(*prefix, NULL, &prefix_b_len, &prefix_u_len);
        *total_u_len = /* xmlns */ 5  + prefix_u_len + 1;
    }
    else
    {
        *prefix = NULL;
        prefix_b_len = 0;
        prefix_u_len = 0;
        *total_u_len = /* xmlns */ 5;
    }
}
#ifndef XMQ_NO_XMQ_PRINTING

void element_strlen_name_prefix(XMQNode *element, const char **name, const char **prefix, size_t *total_u_len)
{
    *name = xml_node_name(element);
    if (!*name)
    {
        *name = "";
        *prefix = "";
        *total_u_len = 0;
        return;
    }
    size_t name_b_len;
    size_t name_u_len;
    size_t prefix_b_len;
    size_t prefix_u_len;
    str_b_u_len(*name, NULL, &name_b_len, &name_u_len);

    if (xml_node_ns_prefix(element))
    {
        *prefix = xml_node_ns_prefix(element);
        str_b_u_len(*prefix, NULL, &prefix_b_len, &prefix_u_len);
        *total_u_len = name_u_len + prefix_u_len + 1;
    }
    else
    {
        *prefix = NULL;
        prefix_b_len = 0;
        prefix_u_len = 0;
        *total_u_len = name_u_len;
    }
    assert(*name != NULL);
}

struct OffsetCounter {
    int offset;
    const char *attribute_name;
    const char *ns;
};
typedef struct OffsetCounter OffsetCounter;

void annotate_node(OffsetCounter *counter, XMQNode *node);

void annotate_offsets(XmlDom *doc, const char *attribute_name, const char *ns)
{
    OffsetCounter c;
    c.offset = 0;
    c.attribute_name = attribute_name;
    c.ns = ns;
    annotate_node(&c, xml_dom_root_element(doc));
}

void annotate_node(OffsetCounter *counter, XMQNode *node)
{
    if (!node) return;

    char buf[64];
    snprintf(buf, 64, "%d", counter->offset);
    if (xml_node_kind(node) == XML_DOM_ELEMENT) xml_node_set_attr(node, counter->attribute_name, NULL, buf);
    if (xml_node_kind(node) == XML_DOM_ELEMENT)
    {
        XMQNode *i = xml_first_child(node);
        while (i)
        {
            XMQNode *next = xml_next_sibling(i);
            annotate_node(counter, i);
            i = next;
        }
    }
    else if (xml_node_kind(node) == XML_DOM_TEXT)
    {
        counter->offset += strlen(xml_node_content(node));
    }
}

#endif // XMQ_NO_XMQ_PRINTING
#endif // XMQ_PRINTER_MODULE
