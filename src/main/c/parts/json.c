
#include"json.h"

#ifndef BUILDING_DIST_XMQ

#include"always.h"
#include"colors.h"
#include"hashmap.h"
#include"membuffer.h"
#include"xmq_internals.h"
#include"xmq_parser.h"
#include"xmq_printer.h"
#include"stack.h"
#include"text.h"
#include"utf8.h"
#include"xml.h"

#include<assert.h>
#include<string.h>
#include<stdbool.h>

#endif

#ifdef JSON_MODULE

// The json part is excluded with XMQ_NO_JSON, except eat_json_quote that the xmq
// parser also uses for its json style "quotes", trim_index_suffix that the yaml
// parser also uses, and json_is_number and json_is_keyword (at the end) that XPath 3.1 uses.
#ifndef XMQ_NO_JSON

void eat_json_boolean(XMQParseState *state);
void eat_json_null(XMQParseState *state);
void eat_json_number(XMQParseState *state);
void eat_json_quote(XMQParseState *state, char **content_start, char **content_stop);

void fixup_json(XMQDoc *doq, XMQNode *node);

/** The character at state->i, or 0 at the end of the buffer, which is never valid json. */
static char json_peek(XMQParseState *state)
{
    return state->i < state->buffer_stop ? *state->i : 0;
}

void parse_json(XMQParseState *state, const char *key_start, const char *key_stop);
void parse_json_array(XMQParseState *state, const char *key_start, const char *key_stop);
void parse_json_boolean(XMQParseState *state, const char *key_start, const char *key_stop);
void parse_json_null(XMQParseState *state, const char *key_start, const char *key_stop);
void parse_json_number(XMQParseState *state, const char *key_start, const char *key_stop);
void parse_json_object(XMQParseState *state, const char *key_start, const char *key_stop);
void parse_json_quote(XMQParseState *state, const char *key_start, const char *key_stop);

bool has_number_ended(char c);
bool has_attr_other_than_AS_(XMQNode *node);
const char *is_jnumber(const char *start, const char *stop);
bool is_json_boolean(XMQParseState *state);
bool is_json_null(XMQParseState *state);
bool is_json_number(XMQParseState *state);
bool is_json_quote_start(char c);
bool is_json_whitespace(char c);
bool is_json_key_element_name(const char *start, const char *stop, const char **colon);
void json_print_namespace_declaration(XMQPrintState *ps, XmlNs *ns);
XMQStatus json_print_attribute(XMQPrintState *ps, XMQAttr* a);
void json_print_attributes(XMQPrintState *ps, XMQNode* node);
void json_print_array_with_children(XMQPrintState *ps,
                                    XMQNode *container,
                                    XMQNode *node);
void json_print_comment_node(XMQPrintState *ps, XMQNode* node, bool prefix_ul, size_t total, size_t used);
XMQStatus json_print_doctype_node(XMQPrintState *ps, XMQNode* node);
void json_print_entity_node(XMQPrintState *ps, XMQNode* node);
XMQStatus json_print_standalone_quote(XMQPrintState *ps, XMQNode *container, XMQNode* node, size_t total, size_t used);
void json_print_node(XMQPrintState *ps, XMQNode *container, XMQNode *node, size_t total, size_t used);
XMQStatus json_print_value(XMQPrintState *ps, XMQNode *from, XMQNode *to, Level level, bool force_string);
XMQStatus json_print_element_name(XMQPrintState *ps, XMQNode *container, XMQNode *node, size_t total, size_t used);
void json_print_element_with_children(XMQPrintState *ps, XMQNode *container, XMQNode *node, size_t total, size_t used);
void json_print_key_node(XMQPrintState *ps, XMQNode *container, XMQNode *node, size_t total, size_t used, bool force_string);

void json_check_comma(XMQPrintState *ps);
void json_print_comma(XMQPrintState *ps);
void json_print_leaf_node(XMQPrintState *ps, XMQNode *container, XMQNode *node, size_t total, size_t used);


char equals[] = "=";
char underline[] = "_";
char leftpar[] = "(";
char rightpar[] = ")";
char leftbrace[] = "{";
char rightbrace[] = "}";
char array[] = "A";
char string[] = "S";

bool is_json_whitespace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool is_json_quote_start(char c)
{
    return c == '"';
}

/** Can the json key be the name of the element? The key _ cannot, since the element _ is an
    anonymous value (the empty key), so it is stored like the other unsafe keys: _(_=_) */
bool is_json_key_element_name(const char *start, const char *stop, const char **colon)
{
    if (stop == start+1 && *start == '_') return false;
    return is_xmq_element_name(start, stop, colon);
}

#endif // XMQ_NO_JSON

/** The value of the four hex digits of a \uXXXX escape at i, or -1 if they are not there. */
static int json_hex4(const char *i, const char *stop)
{
    if (stop - i < 4) return -1;
    int uc = 0;
    for (int k = 0; k < 4; ++k)
    {
        if (!is_hex(i[k])) return -1;
        uc = (uc << 4) | hex_value(i[k]);
    }
    return uc;
}

void eat_json_quote(XMQParseState *state, char **content_start, char **content_stop)
{
    const char *start = state->i;
    const char *stop = state->buffer_stop;

    MemBuffer *buf = new_membuffer();

    const char *i = start;
    size_t line = state->line;
    size_t col = state->col;

    increment('"', 1, &i, &line, &col);

    while (i < stop)
    {
        char c = *i;
        if (c == '"')
        {
            increment(c, 1, &i, &line, &col);
            break;
        }
        if (c == '\\')
        {
            increment(c, 1, &i, &line, &col);
            c = i < stop ? *i : 0; // A backslash at the end is an invalid escape.
            if (c == '"' || c == '\\' || c == 'b' || c == 'f' || c == 'n' || c == 'r' || c == 't' || c == '/')
            {
                increment(c, 1, &i, &line, &col);
                switch(c)
                {
                case 'b': c = 8; break;
                case 'f': c = 12; break;
                case 'n': c = 10; break;
                case 'r': c = 13; break;
                case 't': c = 9; break;
                case '/': c = '/'; break; // Silly, but actually used sometimes in json....
                }
                membuffer_append_char(buf, c);
                continue;
            }
            else if (c == 'u')
            {
                increment(c, 1, &i, &line, &col);
                int uc = json_hex4(i, stop);
                if (uc >= 0)
                {
                    for (int k = 0; k < 4; ++k) increment(c, 1, &i, &line, &col);
                    if (uc >= 0xd800 && uc <= 0xdfff)
                    {
                        // A character above U+FFFF is written as two surrogates, eg \ud83d\ude00.
                        int low = -1;
                        if (uc <= 0xdbff && stop - i >= 6 && i[0] == '\\' && i[1] == 'u') low = json_hex4(i+2, stop);
                        if (low >= 0xdc00 && low <= 0xdfff)
                        {
                            for (int k = 0; k < 6; ++k) increment(c, 1, &i, &line, &col);
                            uc = 0x10000 + ((uc - 0xd800) << 10) + (low - 0xdc00);
                        }
                        else
                        {
                            // A lone surrogate is not a character, it cannot be written as utf8.
                            uc = 0xfffd;
                        }
                    }
                    UTF8Char utf8;
                    size_t n = encode_utf8(uc, &utf8);

                    for (size_t j = 0; j < n; ++j)
                    {
                        membuffer_append_char(buf, utf8.bytes[j]);
                    }
                    continue;
                }
            }
            free_membuffer_and_free_content(buf);
            state->error_nr = XMQ_ERROR_JSON_INVALID_ESCAPE;
            longjmp(state->error_handler, 1);
        }
        membuffer_append_char(buf, c);
        increment(c, 1, &i, &line, &col);
    }
    // Add a zero termination to the string which is not used except for
    // guaranteeing that there is at least one allocated byte for empty strings.
    membuffer_append_null(buf);
    state->i = i;
    state->line = line;
    state->col = col;

    // Calculate the real length which might be less than the original
    // since escapes have disappeared. Add 1 to have at least something to allocate.
    size_t len = membuffer_used(buf);
    char *quote = free_membuffer_but_return_trimmed_content(buf);
    *content_start = quote;
    *content_stop = quote+len-1; // Drop the zero byte.
}
void trim_index_suffix(const char *key_start, const char **stop)
{
    const char *key_stop = *stop;

    if (key_start && key_stop && key_start < key_stop && *(key_stop-1) == ']')
    {
        // This is an indexed element name "path[32]":"123" ie the 32:nd xml element
        // which has been indexed because json objects must have unique keys.
        // Well strictly speaking the json permits multiple keys, but no implementation does....
        //
        // Lets drop the suffix [32].
        const char *i = key_stop-2;
        // Skip the digits stop at [ or key_start
        while (i > key_start && *i >= '0' && *i <= '9' && *i != '[') i--;
        if (i > key_start && *i == '[')
        {
            // We found a [ which is not at key_start. Trim off suffix!
            *stop = i;
        }
    }
}

#ifndef XMQ_NO_JSON

void set_node_namespace(XMQParseState *state, XMQNode* node, const char *node_name)
{
    if (state->element_namespace)
    {
        // Have a namespace before the element name, eg abc:work
        XmlNs *ns = xml_ns_lookup_prefix(node, state->element_namespace);
        if (!ns)
        {
            // The namespaces does not yet exist. Lets hope it will be declared
            // inside the attributes of this node. Use a temporary href for now.
            ns = xml_ns_declare(node, state->element_namespace, NULL);
            debug("[XMQ] created namespace prefix=%s in element %s\n", state->element_namespace, node_name);
        }
        debug("[XMQ] setting namespace prefix=%s for element %s\n", state->element_namespace, node_name);
        xml_node_set_ns(node, ns);
        free(state->element_namespace);
        state->element_namespace = NULL;
    }
    else if (state->default_namespace)
    {
        // We have a default namespace.
        XmlNs* ns = (XmlNs*)state->default_namespace;
        assert(xml_ns_prefix(ns) == NULL);
        debug("[XMQ] set default namespace with href=%s for element %s\n", xml_ns_uri(ns), node_name);
        xml_node_set_ns(node, ns);
    }
}

void parse_json_quote(XMQParseState *state, const char *key_start, const char *key_stop)
{
    int start_line = state->line;
    int start_col = state->col;

    char *content_start = NULL;
    char *content_stop = NULL;

    // Decode and content_start points to newly allocated buffer where escapes have been removed.
    eat_json_quote(state, &content_start, &content_stop);
    size_t content_len = content_stop-content_start;
    // Kept in the state until it is freed, so that it is freed when a callback fails too.
    if (!state->json_keys) state->json_keys = stack_create();
    stack_push(state->json_keys, content_start);

    trim_index_suffix(key_start, &key_stop);

    if (key_start && *key_start == '|' && key_stop == key_start+1)
    {
        // This is "|":"symbol" which means a pure text node in xml.
        DO_CALLBACK_SIM(quote, state, start_line, 1, content_start, content_stop, content_stop);
        free(stack_pop(state->json_keys));
        return;
    }

    if (key_start && key_stop == key_start+2 && *key_start == '/' && *(key_start+1) == '/')
    {
        // This is "//":"symbol" which means a comment node in xml.
        DO_CALLBACK_SIM(comment, state, start_line, start_col, content_start, content_stop, content_stop);
        free(stack_pop(state->json_keys));
        return;
    }

    if (key_start && key_stop == key_start+3 && *key_start == '_' && *(key_start+1) == '/' && *(key_start+2) == '/')
    {
        // This is "_//":"symbol" which means a comment node in xml prefixing the root xml node.
        if (!state->root_found) state->add_pre_node_before = (XMQNode*)state->element_stack->top->data;
        else                    state->add_post_node_after = (XMQNode*)state->element_stack->top->data;
        DO_CALLBACK_SIM(comment, state, start_line, start_col, content_start, content_stop, content_stop);
        if (!state->root_found) state->add_pre_node_before = NULL;
        else                    state->add_post_node_after = NULL;
        free(stack_pop(state->json_keys));
        return;
    }

    if (key_start && key_stop == key_start+1 && *key_start == '_' )
    {
        // This is the element name "_":"symbol" stored inside the json object,
        // in situations where the name is not visible as a key. For example
        // the root json object and any object in arrays.
        XMQNode* container = (XMQNode*)state->element_stack->top->data;
        size_t len = content_stop - content_start;
        char *name = (char*)malloc(len+1);
        memcpy(name, content_start, len);
        name[len] = 0;
        const char *colon = NULL;
        bool do_return = true;
        if (is_xmq_element_name(name, name+len, &colon))
        {
            if (!colon)
            {
                xml_node_set_name(container, name);
            }
            else
            {
                DO_CALLBACK_SIM(element_ns, state, state->line, state->col, name, colon, colon);
                xml_node_set_name(container, colon+1);
                set_node_namespace(state, container, colon+1);
            }
        }
        else
        {
            // Oups! we cannot use this as an element name! What should we do?
            //xmlNodeSetName(container, "Baaad")
            PRINT_WARNING("xmq: Warning! \"_\":\"%s\" cannot be converted into an valid element name!\n", name);
            do_return = false;
        }
        free(name);
        if (do_return)
        {
            free(stack_pop(state->json_keys));
            // This will be set many times.
            state->root_found = true;
            return;
        }
    }

    if (key_start && *key_start == '!' && !state->doctype_found)
    {
        size_t len = key_stop-key_start;
        if (len == 8 && !strncmp("!DOCTYPE", key_start, 8))
        {
            // This is the one and only !DOCTYPE element.
            DO_CALLBACK_SIM(element_key, state, state->line, state->col, key_start, key_stop, key_stop);
            state->parsing_doctype = true;
            state->add_pre_node_before = (XMQNode*)state->element_stack->top->data;
            DO_CALLBACK_SIM(element_value_quote, state, state->line, state->col, content_start, content_stop, content_stop);
            state->add_pre_node_before = NULL;
            free(stack_pop(state->json_keys));
            return;
        }
    }

    const char *unsafe_key_start = NULL;
    const char *unsafe_key_stop = NULL;
    const char *colon = NULL;

    if (!key_start || key_start == key_stop)
    {
        // No key and the empty key translates into a _
        key_start = underline;
        key_stop = underline+1;
    }
    else if (!is_json_key_element_name(key_start, key_stop, &colon))
    {
        unsafe_key_start = key_start;
        unsafe_key_stop = key_stop;
        key_start = underline;
        key_stop = underline+1;
    }

    if (*key_start == '_' && key_stop > key_start+1)
    {
        // Check if this is an xmlns ns declaration.
        if (key_stop - key_start >= 6 && !strncmp(key_start, "_xmlns", 6))
        {
            // Declaring the use of a namespace.
            if (colon)
            {
                // We have for example: "_xmlns:xls":"http://a.b.c."
                DO_CALLBACK_SIM(ns_declaration, state, state->line, state->col, key_start+1, colon?colon:key_stop, key_stop);
                assert (state->declaring_xmlns == true);
                DO_CALLBACK_SIM(attr_value_quote, state, start_line, start_col, content_start, content_stop, content_stop)
            }
            else
            {
                // The default namespace. "_xmlns":"http://a.b.c"
                DO_CALLBACK_SIM(ns_declaration, state, state->line, state->col, key_start+1, key_stop, key_stop);
                DO_CALLBACK_SIM(attr_value_quote, state, start_line, start_col, content_start, content_stop, content_stop)
            }
        }
        else
        {
            // This is a normal attribute that was stored as "_attr":"value"
            DO_CALLBACK_SIM(attr_key, state, state->line, state->col, key_start+1, key_stop, key_stop);
            DO_CALLBACK_SIM(attr_value_quote, state, start_line, start_col, content_start, content_stop, content_stop);
        }
        free(stack_pop(state->json_keys));
        return;
    }

    if (!unsafe_key_start && colon)
    {
        DO_CALLBACK_SIM(element_ns, state, state->line, state->col, key_start, colon, colon);
        key_start = colon+1;
    }
    DO_CALLBACK_SIM(element_key, state, state->line, state->col, key_start, key_stop, key_stop);

    bool need_string_type =
        content_len > 0 && (
            (content_len == 4 && !strncmp(content_start, "true", 4)) ||
            (content_len == 5 && !strncmp(content_start, "false", 5)) ||
            (content_len == 4 && !strncmp(content_start, "null", 4)) ||
            content_stop == is_jnumber(content_start, content_stop));

    if (need_string_type || unsafe_key_start)
    {
        // Ah, this is the string "false" not the boolean false. Mark this with the attribute S to show that it is a string.
        DO_CALLBACK_SIM(apar_left, state, state->line, state->col, leftpar, leftpar+1, leftpar+1);
        if (unsafe_key_start)
        {
            DO_CALLBACK_SIM(attr_key, state, state->line, state->col, underline, underline+1, underline+1);
            DO_CALLBACK_SIM(attr_value_quote, state, state->line, state->col, unsafe_key_start, unsafe_key_stop, unsafe_key_stop);
        }
        if (need_string_type)
        {
            DO_CALLBACK_SIM(attr_key, state, state->line, state->col, string, string+1, string+1);
        }
        DO_CALLBACK_SIM(apar_right, state, state->line, state->col, rightpar, rightpar+1, rightpar+1);
    }

    DO_CALLBACK_SIM(element_value_text, state, start_line, start_col, content_start, content_stop, content_stop);
    free(stack_pop(state->json_keys));
}

bool is_json_null(XMQParseState *state)
{
    const char *i = state->i;
    const char *stop = state->buffer_stop;

    if (stop - i >= 4 && !strncmp("null", i, 4)) return true;
    return false;
}

void eat_json_null(XMQParseState *state)
{
    const char *i = state->i;
    size_t line = state->line;
    size_t col = state->col;

    increment('n', 1, &i, &line, &col);
    increment('u', 1, &i, &line, &col);
    increment('l', 1, &i, &line, &col);
    increment('l', 1, &i, &line, &col);

    state->i = i;
    state->line = line;
    state->col = col;
}

void parse_json_null(XMQParseState *state, const char *key_start, const char *key_stop)
{
    const char *start = state->i;
    int start_line = state->line;
    int start_col = state->col;

    eat_json_null(state);
    const char *stop = state->i;

    const char *unsafe_key_start = NULL;
    const char *unsafe_key_stop = NULL;
    const char *colon = NULL;

    trim_index_suffix(key_start, &key_stop);

    if (key_start && *key_start == '_' && key_stop > key_start+1)
    {
        // script:{"_async":null "_href":"abc"}
        // translates into scripts(async href=abc)
        // detect attribute before this null. Make into attribute without value.
        DO_CALLBACK_SIM(attr_key, state, state->line, state->col, key_start+1, key_stop, key_stop);
        return;
    }

    if (!key_start || key_start == key_stop)
    {
        // No key and the empty key translates into a _
        key_start = underline;
        key_stop = underline+1;
    }
    else if (!is_json_key_element_name(key_start, key_stop, &colon))
    {
        unsafe_key_start = key_start;
        unsafe_key_stop = key_stop;
        key_start = underline;
        key_stop = underline+1;
    }

    if (!unsafe_key_start && colon)
    {
        DO_CALLBACK_SIM(element_ns, state, state->line, state->col, key_start, colon, colon);
        key_start = colon+1;
    }
    DO_CALLBACK_SIM(element_key, state, state->line, state->col, key_start, key_stop, key_stop);
    if (unsafe_key_start)
    {
        DO_CALLBACK_SIM(apar_left, state, state->line, state->col, leftpar, leftpar+1, leftpar+1);
        if (unsafe_key_start)
        {
            DO_CALLBACK_SIM(attr_key, state, state->line, state->col, underline, underline+1, underline+1);
            DO_CALLBACK_SIM(attr_value_quote, state, state->line, state->col, unsafe_key_start, unsafe_key_stop, unsafe_key_stop);
        }
        DO_CALLBACK_SIM(apar_right, state, state->line, state->col, rightpar, rightpar+1, rightpar+1);
    }

    DO_CALLBACK(element_value_text, state, start_line, start_col, start, stop, stop);
}

bool is_json_boolean(XMQParseState *state)
{
    const char *i = state->i;
    const char *stop = state->buffer_stop;

    if (stop - i >= 4 && !strncmp("true", i, 4)) return true;
    if (stop - i >= 5 && !strncmp("false", i, 5)) return true;
    return false;
}

void eat_json_boolean(XMQParseState *state)
{
    const char *i = state->i;
    //const char *stop = state->buffer_stop;
    size_t line = state->line;
    size_t col = state->col;

    if (*i == 't')
    {
        increment('t', 1, &i, &line, &col);
        increment('r', 1, &i, &line, &col);
        increment('u', 1, &i, &line, &col);
        increment('e', 1, &i, &line, &col);
    }
    else
    {
        increment('f', 1, &i, &line, &col);
        increment('a', 1, &i, &line, &col);
        increment('l', 1, &i, &line, &col);
        increment('s', 1, &i, &line, &col);
        increment('e', 1, &i, &line, &col);
    }

    state->i = i;
    state->line = line;
    state->col = col;
}

void parse_json_boolean(XMQParseState *state, const char *key_start, const char *key_stop)
{
    const char *start = state->i;
    int start_line = state->line;
    int start_col = state->col;

    eat_json_boolean(state);
    const char *stop = state->i;

    const char *unsafe_key_start = NULL;
    const char *unsafe_key_stop = NULL;
    const char *colon = NULL;

    trim_index_suffix(key_start, &key_stop);

    if (!key_start || key_start == key_stop)
    {
        // No key and the empty key translates into a _
        key_start = underline;
        key_stop = underline+1;
    }
    else if (!is_json_key_element_name(key_start, key_stop, &colon))
    {
        unsafe_key_start = key_start;
        unsafe_key_stop = key_stop;
        key_start = underline;
        key_stop = underline+1;
    }

    if (!unsafe_key_start && colon)
    {
        DO_CALLBACK_SIM(element_ns, state, state->line, state->col, key_start, colon, colon);
        key_start = colon+1;
    }
    DO_CALLBACK_SIM(element_key, state, state->line, state->col, key_start, key_stop, key_stop);
    if (unsafe_key_start)
    {
        DO_CALLBACK_SIM(apar_left, state, state->line, state->col, leftpar, leftpar+1, leftpar+1);
        if (unsafe_key_start)
        {
            DO_CALLBACK_SIM(attr_key, state, state->line, state->col, underline, underline+1, underline+1);
            DO_CALLBACK_SIM(attr_value_quote, state, state->line, state->col, unsafe_key_start, unsafe_key_stop, unsafe_key_stop);
        }
        DO_CALLBACK_SIM(apar_right, state, state->line, state->col, rightpar, rightpar+1, rightpar+1);
    }

    DO_CALLBACK(element_value_text, state, start_line, start_col, start, stop, stop);
}

bool is_json_number(XMQParseState *state)
{
    return NULL != is_jnumber(state->i, state->buffer_stop);
}

void eat_json_number(XMQParseState *state)
{
    const char *start = state->i;
    const char *stop = state->buffer_stop;
    const char *i = start;
    size_t line = state->line;
    size_t col = state->col;

    const char *end = is_jnumber(i, stop);
    assert(end); // Must not call eat_json_number without check for a number before...
    increment('?', end-start, &i, &line, &col);

    state->i = i;
    state->line = line;
    state->col = col;
}

void parse_json_number(XMQParseState *state, const char *key_start, const char *key_stop)
{
    const char *start = state->i;
    int start_line = state->line;
    int start_col = state->col;

    eat_json_number(state);
    const char *stop = state->i;

    const char *unsafe_key_start = NULL;
    const char *unsafe_key_stop = NULL;
    const char *colon = NULL;

    trim_index_suffix(key_start, &key_stop);

    if (!key_start || key_start == key_stop)
    {
        // No key and the empty key translates into a _
        key_start = underline;
        key_stop = underline+1;
    }
    else if (!is_json_key_element_name(key_start, key_stop, &colon))
    {
        unsafe_key_start = key_start;
        unsafe_key_stop = key_stop;
        key_start = underline;
        key_stop = underline+1;
    }

    if (!unsafe_key_start && colon)
    {
        DO_CALLBACK_SIM(element_ns, state, state->line, state->col, key_start, colon, colon);
        key_start = colon+1;
    }
    DO_CALLBACK_SIM(element_key, state, state->line, state->col, key_start, key_stop, key_stop);
    if (unsafe_key_start)
    {
        DO_CALLBACK_SIM(apar_left, state, state->line, state->col, leftpar, leftpar+1, leftpar+1);
        if (unsafe_key_start)
        {
            DO_CALLBACK_SIM(attr_key, state, state->line, state->col, underline, underline+1, underline+1);
            DO_CALLBACK_SIM(attr_value_quote, state, state->line, state->col, unsafe_key_start, unsafe_key_stop, unsafe_key_stop);
        }
        DO_CALLBACK_SIM(apar_right, state, state->line, state->col, rightpar, rightpar+1, rightpar+1);
    }

    DO_CALLBACK(element_value_text, state, start_line, start_col, start, stop, stop);
}

bool xmq_tokenize_buffer_json(XMQParseState *state, const char *start, const char *stop)
{
    if (state->magic_cookie != MAGIC_COOKIE)
    {
        PRINT_ERROR("Parser state not initialized!\n");
        assert(0);
        exit(1);
    }

    state->buffer_start = start;
    state->buffer_stop = stop;
    state->i = start;
    state->line = 1;
    state->col = 1;
    state->error_nr = XMQ_OK;

    // The json source must be valid UTF-8.
    if (xmq_reject_invalid_utf8(state)) return false;

    if (state->parse->init) state->parse->init(state);

    if (!setjmp(state->error_handler))
    {
        parse_json(state, NULL, NULL);
        if (state->i < state->buffer_stop)
        {
            state->error_nr = XMQ_ERROR_UNEXPECTED_CLOSING_BRACE;
            longjmp(state->error_handler, 1);
        }
    }
    else
    {
        XMQStatus error_nr = state->error_nr;
        generate_state_error_message(state, error_nr, start, stop);
        return false;
    }

    if (state->parse->done) state->parse->done(state);
    return true;
}

void parse_json_array(XMQParseState *state, const char *key_start, const char *key_stop)
{
    char c = json_peek(state);
    assert(c == '[');
    increment(c, 1, &state->i, &state->line, &state->col);

    const char *unsafe_key_start = NULL;
    const char *unsafe_key_stop = NULL;
    const char *colon = NULL;

    trim_index_suffix(key_start, &key_stop);

    if (!key_start || key_start == key_stop)
    {
        // No key and the empty key translates into a _
        key_start = underline;
        key_stop = underline+1;
    }
    else if (!is_json_key_element_name(key_start, key_stop, &colon))
    {
        unsafe_key_start = key_start;
        unsafe_key_stop = key_stop;
        key_start = underline;
        key_stop = underline+1;
    }

    if (!unsafe_key_start && colon)
    {
        DO_CALLBACK_SIM(element_ns, state, state->line, state->col, key_start, colon, colon);
        key_start = colon+1;
    }
    DO_CALLBACK_SIM(element_key, state, state->line, state->col, key_start, key_stop, key_stop);
    DO_CALLBACK_SIM(apar_left, state, state->line, state->col, leftpar, leftpar+1, leftpar+1);
    if (unsafe_key_start)
    {
        DO_CALLBACK_SIM(attr_key, state, state->line, state->col, underline, underline+1, underline+1);
        DO_CALLBACK_SIM(attr_value_quote, state, state->line, state->col, unsafe_key_start, unsafe_key_stop, unsafe_key_stop);
    }
    DO_CALLBACK_SIM(attr_key, state, state->line, state->col, array, array+1, array+1);
    DO_CALLBACK_SIM(apar_right, state, state->line, state->col, rightpar, rightpar+1, rightpar+1);

    DO_CALLBACK_SIM(brace_left, state, state->line, state->col, leftbrace, leftbrace+1, leftbrace+1);

    const char *stop = state->buffer_stop;

    c = ',';

    while (state->i < stop && c == ',')
    {
        eat_xml_whitespace(state, NULL, NULL);
        c = json_peek(state);
        if (c == ']') break;

        parse_json(state, NULL, NULL);
        c = json_peek(state);
        if (c == ',') increment(c, 1, &state->i, &state->line, &state->col);
    }

    if (c != ']')
    {
        state->error_nr = XMQ_ERROR_JSON_INVALID_CHAR;
        longjmp(state->error_handler, 1);
    }
    increment(c, 1, &state->i, &state->line, &state->col);

    DO_CALLBACK_SIM(brace_right, state, state->line, state->col, rightbrace, rightbrace+1, rightbrace+1);
}

void parse_json(XMQParseState *state, const char *key_start, const char *key_stop)
{
    eat_xml_whitespace(state, NULL, NULL);

    char c = json_peek(state);

    if (is_json_quote_start(c)) parse_json_quote(state, key_start, key_stop);
    else if (is_json_boolean(state)) parse_json_boolean(state, key_start, key_stop);
    else if (is_json_null(state)) parse_json_null(state, key_start, key_stop);
    else if (is_json_number(state)) parse_json_number(state, key_start, key_stop);
    else if (c == '{' || c == '[')
    {
        if (++state->nesting_depth > XMQ_MAX_NESTING_DEPTH)
        {
            state->error_nr = XMQ_ERROR_TOO_DEEP;
            longjmp(state->error_handler, 1);
        }
        if (c == '{') parse_json_object(state, key_start, key_stop);
        else parse_json_array(state, key_start, key_stop);
        state->nesting_depth--;
    }
    else
    {
        state->error_nr = XMQ_ERROR_JSON_INVALID_CHAR;
        longjmp(state->error_handler, 1);
    }
    eat_xml_whitespace(state, NULL, NULL);
}

typedef struct
{
    size_t total;
    size_t used;
} Counter;

void json_print_object_nodes(XMQPrintState *ps, XMQNode *container, XMQNode *from, XMQNode *to)
{
    XMQNode *i = from;

    HashMap* map = hashmap_create(100);

    while (i)
    {
        const char *name = xml_node_libxml_name(i);
        if (name && strcmp(name, "_")) // We have a name and it is NOT a single _
        {
            Counter *c = (Counter*)hashmap_get(map, name);
            if (!c)
            {
                c = (Counter*)malloc(sizeof(Counter));
                memset(c, 0, sizeof(Counter));
                hashmap_put(map, name, c);
            }
            c->total++;
        }
        if (i == to) break;
        i = xml_next_sibling(i);
    }

    i = from;
    while (i)
    {
        const char *name = xml_node_libxml_name(i);
        if (name && strcmp(name, "_"))
        {
            Counter *c = (Counter*)hashmap_get(map, name);
            json_print_node(ps, container, i, c->total, c->used);
            c->used++;
        }
        else
        {
            json_print_node(ps, container, i, 1, 0);
        }
        if (i == to) break;
        i = xml_next_sibling(i);
    }

    hashmap_free_and_values(map, free);
}

void json_print_array_nodes(XMQPrintState *ps, XMQNode *container, XMQNode *from, XMQNode *to)
{
    XMQNode *i = from;
    while (i)
    {
        json_check_comma(ps);
        bool force_string = xml_get_attribute(i, "S");
        // Only a text node is a value, eg not a comment // 0 (like JsonPrinter.element_content).
        int kind = xml_node_kind(i);
        const char *content = (kind == XML_DOM_TEXT || kind == XML_DOM_CDATA) ? xml_element_content(i) : NULL;
        bool is_number = content && json_is_number(content);
        bool is_keyword = content && json_is_keyword(content);

        if (force_string || is_number || is_keyword)
        {
            json_print_value(ps, xml_first_child(i), xml_last_child(i), LEVEL_ELEMENT_VALUE, force_string);
        }
        else
        {
            json_print_node(ps, NULL, i, 1, 0);
        }
        i = xml_next_sibling(i);
    }
}

bool has_attr_other_than_AS_(XMQNode *node)
{
    XMQAttr *a = xml_first_attribute(node);

    while (a)
    {
        if (strcmp(xml_attr_name(a), "A") &&
            strcmp(xml_attr_name(a), "S") &&
            strcmp(xml_attr_name(a), "_")) return true;
        a = xml_attr_next(a);
    }

    return false;
}

void json_print_node(XMQPrintState *ps, XMQNode *container, XMQNode *node, size_t total, size_t used)
{
    // This is a comment translated into "//":"Comment text"
    if (is_comment_node(node))
    {
        json_print_comment_node(ps, node, false, total, used);
        return;
    }

    // Standalone quote must be quoted: 'word' 'some words'
    if (is_content_node(node))
    {
        json_print_standalone_quote(ps, container, node, total, used);
        return;
    }

    // This is an entity reference node. &something;
    if (is_entity_node(node))
    {
        json_print_entity_node(ps, node);
        return;
    }

    // This is a node with no children, but the only such valid json nodes are
    // the empty object _ ---> {} or _(A) ---> [].
    if (is_leaf_node(node) && container)
    {
        return json_print_leaf_node(ps, container, node, total, used);
    }

    // This is a key = value or key = 'value value' or key = ( 'value' &#10; )
    // Also! If the node has attributes, then we cannot print as key value in json.
    // It has to be an object.
    if (is_key_value_node(node) &&
        (!has_attributes(node) ||
         !has_attr_other_than_AS_(node)))
    {
        bool force_string = xml_get_attribute(node, "S");
        return json_print_key_node(ps, container, node, total, used, force_string);
    }

    // The node is marked foo(A) { } translate this into: "foo":[ ]
    if (xml_get_attribute(node, "A"))
    {
        const char *name = xml_element_name(node);
        bool is_underline = (name[0] == '_' && name[1] == 0);
        bool has_attr = has_attr_other_than_AS_(node);
        if (!is_underline && !container)
        {
            // The xmq "alfa(A) { _=hello _=there }" translates into
            // the json ["hello","there"] and there is no sensible
            // way of storing the alfa element name. Fixable?
            PRINT_WARNING("xmq: Warning! The element name \"%s\" is lost when converted to an unnamed json array!\n", name);
        }
        if (has_attr)
        {
            // The xmq "_(A beta=123) { _=hello _=there }" translates into
            // the json ["hello","there"] and there is no sensible
            // way of storing the beta attribute. Fixable?
            PRINT_WARNING("xmq: Warning! The element \"%s\" loses its attributes when converted to a json array!\n", name);
        }
        return json_print_array_with_children(ps, container, node);
    }

    // All other nodes are printed
    json_print_element_with_children(ps, container, node, total, used);
}

void parse_json_object(XMQParseState *state, const char *key_start, const char *key_stop)
{
    char c = json_peek(state);
    assert(c == '{');
    increment(c, 1, &state->i, &state->line, &state->col);

    const char *unsafe_key_start = NULL;
    const char *unsafe_key_stop = NULL;
    const char *colon = NULL;

    trim_index_suffix(key_start, &key_stop);

    if (!key_start || key_start == key_stop)
    {
        // No key and the empty key translates into a _
        key_start = underline;
        key_stop = underline+1;
    }
    else if (!is_json_key_element_name(key_start, key_stop, &colon))
    {
        unsafe_key_start = key_start;
        unsafe_key_stop = key_stop;
        key_start = underline;
        key_stop = underline+1;
    }

    if (!unsafe_key_start && colon)
    {
        DO_CALLBACK_SIM(element_ns, state, state->line, state->col, key_start, colon, colon);
        key_start = colon+1;
    }
    DO_CALLBACK_SIM(element_key, state, state->line, state->col, key_start, key_stop, key_stop);
    if (unsafe_key_start)
    {
        DO_CALLBACK_SIM(apar_left, state, state->line, state->col, leftpar, leftpar+1, leftpar+1);
        DO_CALLBACK_SIM(attr_key, state, state->line, state->col, underline, underline+1, underline+1);
        DO_CALLBACK_SIM(attr_value_quote, state, state->line, state->col, unsafe_key_start, unsafe_key_stop, unsafe_key_stop);
        DO_CALLBACK_SIM(apar_right, state, state->line, state->col, rightpar, rightpar+1, rightpar+1);
    }

    DO_CALLBACK_SIM(brace_left, state, state->line, state->col, leftbrace, leftbrace+1, leftbrace+1);

    const char *stop = state->buffer_stop;

    c = ',';

    while (state->i < stop && c == ',')
    {
        eat_xml_whitespace(state, NULL, NULL);
        c = json_peek(state);
        if (c == '}') break;

        if (!is_json_quote_start(c))
        {
            state->error_nr = XMQ_ERROR_JSON_INVALID_CHAR;
            longjmp(state->error_handler, 1);
        }

        // Find the key string, ie speed in { "speed":123 }
        char *new_key_start = NULL;
        char *new_key_stop = NULL;
        eat_json_quote(state, &new_key_start, &new_key_stop);
        // Kept in the state until it is freed, so that it is freed on an error too.
        if (!state->json_keys) state->json_keys = stack_create();
        stack_push(state->json_keys, new_key_start);

        eat_xml_whitespace(state, NULL, NULL);
        c = json_peek(state);

        if (c == ':')
        {
            increment(c, 1, &state->i, &state->line, &state->col);
        }
        else
        {
            state->error_nr = XMQ_ERROR_JSON_INVALID_CHAR;
            longjmp(state->error_handler, 1);
        }

        parse_json(state, new_key_start, new_key_stop);
        free(stack_pop(state->json_keys));

        c = json_peek(state);
        if (c == ',') increment(c, 1, &state->i, &state->line, &state->col);
    }

    if (c != '}')
    {
        state->error_nr = XMQ_ERROR_JSON_INVALID_CHAR;
        longjmp(state->error_handler, 1);
    }
    increment(c, 1, &state->i, &state->line, &state->col);

    DO_CALLBACK_SIM(brace_right, state, state->line, state->col, rightbrace, rightbrace+1, rightbrace+1);
}

XMQStatus json_print_value(XMQPrintState *ps, XMQNode *from, XMQNode *to, Level level, bool force_string)
{
    XMQOutputSettings *output_settings = ps->output_settings;
    XMQWrite write = output_settings->content.write;
    void *writer_state = output_settings->content.writer_state;

    XMQNode *node = from;
    if (!node)
    {
        // An element without content, eg _(S) in an array, is the empty string.
        write(writer_state, "\"\"", NULL);
        ps->last_char = '"';
        return XMQ_OK;
    }
    const char *content = xml_element_content(node);

    // An entity reference (kept when it is not a character entity) has no content.
    if (content &&
        !xml_next_sibling(node) &&
        !force_string &&
        (json_is_number(xml_element_content(node))
         || json_is_keyword(xml_element_content(node))))
    {
        // This is a number or a keyword. E.g. 123 true false null
        write(writer_state, content, NULL);
        ps->last_char = content[strlen(content)-1];
    }
    else if (content && !xml_next_sibling(node) && content[0] == 0)
    {
        write(writer_state, "\"\"", NULL);
        ps->last_char = '"';
    }
    else
    {
        print_utf8(ps, COLOR_none, 1, "\"", NULL);

        // The text and the entities (kept as &name; when the content could not be
        // collapsed by fixup_json, ie it contains an unknown entity) from from to to.
        do
        {
            if (is_entity_node(node))
            {
                const char *name = xml_element_name(node);
                print_utf8(ps, COLOR_none, 3, "&", NULL, name, NULL, ";", NULL);
            }
            else
            {
                const char *value = xml_element_content(node);
                if (value)
                {
                    XMQReturnString rs = xmq_quote_as_json(value, value+strlen(value), false);
                    if (rs.status != XMQ_OK) return rs.status;
                    char *quoted_value = rs.string;
                    print_utf8(ps, COLOR_none, 1, quoted_value, NULL);
                    free(quoted_value);
                }
            }
            if (node == to) break;
            node = xml_next_sibling(node);
        } while (node);

        print_utf8(ps, COLOR_none, 1, "\"", NULL);
        ps->last_char = '"';
    }
    return XMQ_OK;
}

void json_print_array_with_children(XMQPrintState *ps,
                                    XMQNode *container,
                                    XMQNode *node)
{
    json_check_comma(ps);

    if (container)
    {
        // We have a containing node, then we can print this using "name" : [ ... ]
        json_print_element_name(ps, container, node, 1, 0);
        print_utf8(ps, COLOR_none, 1, ":", NULL);
        if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);
    }

    void *from = xml_first_child(node);
    void *to = xml_last_child(node);

    print_utf8(ps, COLOR_brace_left, 1, "[", NULL);
    ps->last_char = '[';

    ps->line_indent += ps->output_settings->add_indent;
    if (!ps->output_settings->compact) print_nl_and_indent(ps, NULL, NULL);

    if (!container)
    {
        // Top level object or object inside array. [ {} {} ]
        // Dump the element name! It cannot be represented!
    }

    if (from)
    {
        while (xml_prev_sibling((XMQNode*)from)) from = xml_prev_sibling((XMQNode*)from);
        assert(from != NULL);
    }

    json_print_array_nodes(ps, NULL, (XMQNode*)from, (XMQNode*)to);

    ps->line_indent -= ps->output_settings->add_indent;

    if (!ps->output_settings->compact) print_nl_and_indent(ps, NULL, NULL);
    print_utf8(ps, COLOR_brace_right, 1, "]", NULL);
    ps->last_char = ']';
}

/** The value of an attribute in json, the same as the content of an element (see
    fixup_json and json_print_value): the text with the character entities replaced,
    or, when it contains an unknown entity, the text with every entity kept as &name;.
    The string value of the attribute node would drop the entities. */
static char *json_attribute_value(XMQAttr *a)
{
    XMQNode *node = xml_attr_node(a);
    char *collapsed = xml_collapse_text(node);
    if (collapsed) return collapsed;

    size_t len = 0;
    for (XMQNode *i = xml_first_child(node); i; i = xml_node_next(i))
    {
        if (xml_node_kind(i) == XML_DOM_ENTITY_REF) len += strlen(xml_node_name(i)) + 2;
        else if (xml_node_content(i)) len += strlen(xml_node_content(i));
    }
    char *buf = (char*)malloc(len+1);
    char *out = buf;
    for (XMQNode *i = xml_first_child(node); i; i = xml_node_next(i))
    {
        if (xml_node_kind(i) == XML_DOM_ENTITY_REF)
        {
            const char *name = xml_node_name(i);
            size_t l = strlen(name);
            *out++ = '&';
            memcpy(out, name, l);
            out += l;
            *out++ = ';';
        }
        else if (xml_node_content(i))
        {
            const char *c = xml_node_content(i);
            size_t l = strlen(c);
            memcpy(out, c, l);
            out += l;
        }
    }
    *out = 0;
    return buf;
}

XMQStatus json_print_attribute(XMQPrintState *ps, XMQAttr *a)
{
    const char *key;
    const char *prefix;
    size_t total_u_len;
    attr_strlen_name_prefix(a, &key, &prefix, &total_u_len);

    // Do not print "_" attributes since they are the name of the element
    // when the element name is not valid xml.
    if (!strcmp(key, "_")) return XMQ_OK;

    json_check_comma(ps);

    XMQReturnString rs = xmq_quote_as_json(key, key+strlen(key), false);
    if (rs.status != XMQ_OK) return rs.status;
    char *quoted_key = rs.string;
    print_utf8(ps, COLOR_none, 1, "\"_", NULL);
    if (prefix)
    {
        print_utf8(ps, COLOR_none, 1, prefix, NULL);
        print_utf8(ps, COLOR_none, 1, ":", NULL);
    }
    print_utf8(ps, COLOR_none, 2, quoted_key, NULL, "\":", NULL);
    if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);
    free(quoted_key);

    if (xml_node_first_child(xml_attr_node(a)) != NULL)
    {
        char *value = json_attribute_value(a);
        XMQReturnString rs = xmq_quote_as_json(value, value+strlen(value), true);
        if (rs.status != XMQ_OK) return rs.status;
        char *quoted_value = rs.string;
        print_utf8(ps, COLOR_none, 1, quoted_value, NULL);
        free(quoted_value);
        free(value);
    }
    else
    {
        print_utf8(ps, COLOR_none, 1, "null", NULL);
    }
    return XMQ_OK;
}

void json_print_namespace_declaration(XMQPrintState *ps, XmlNs *ns)
{
    const char *prefix;
    size_t total_u_len;

    namespace_strlen_prefix(ns, &prefix, &total_u_len);

    json_check_comma(ps);

    print_utf8(ps, COLOR_none, 1, "\"_xmlns", NULL);

    if (prefix)
    {
        print_utf8(ps, COLOR_none, 1, ":", NULL);
        print_utf8(ps, COLOR_none, 1, prefix, NULL);
    }
    print_utf8(ps, COLOR_none, 1, "\":", NULL);
    if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);

    const char *v = xml_namespace_href(ns);

    if (v != NULL)
    {
        print_utf8(ps, COLOR_none, 3, "\"", NULL, v, NULL, "\"", NULL);
    }
    else
    {
        print_utf8(ps, COLOR_none, 1, "null", NULL);
    }

}

void json_print_attributes(XMQPrintState *ps,
                           XMQNode* node)
{
    XMQAttr *a = xml_first_attribute(node);
    XmlNs *ns = xml_first_namespace_def(node);

    while (a)
    {
        json_print_attribute(ps, a);
        a = xml_next_attribute(a);
    }

    while (ns)
    {
        json_print_namespace_declaration(ps, ns);
        ns = xml_next_namespace_def(ns);
    }
}

void json_print_element_with_children(XMQPrintState *ps,
                                      XMQNode *container,
                                      XMQNode *node,
                                      size_t total,
                                      size_t used)
{
    json_check_comma(ps);

    if (container)
    {
        // We have a containing node, then we can print this using "name" : { ... }
        json_print_element_name(ps, container, node, total, used);
        print_utf8(ps, COLOR_none, 1, ":", NULL);
        if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);
    }

    void *from = xml_first_child(node);
    void *to = xml_last_child(node);

    print_utf8(ps, COLOR_brace_left, 1, "{", NULL);
    ps->last_char = '{';

    ps->line_indent += ps->output_settings->add_indent;

    if (!ps->output_settings->compact) print_nl_and_indent(ps, NULL, NULL);

    while (!container && ps->pre_nodes && ps->pre_nodes->size > 0)
    {
        XMQNode* node = (XMQNode*)stack_rock(ps->pre_nodes);

        if (is_doctype_node(node))
        {
            json_print_doctype_node(ps, node);
        }
        else if (is_comment_node(node))
        {
            json_print_comment_node(ps, node, true, ps->pre_post_num_comments_total, ps->pre_post_num_comments_used++);
        }
        else
        {
            assert(false);
        }
    }

    const char *name = xml_element_name(node);
    bool is_underline = (name[0] == '_' && name[1] == 0);
    if (!container && name && !is_underline)
    {
        // Top level object or object inside array.
        // Hide the name of the object inside the json object with the key "_".
        // I.e. x { a=1 } -> { "_":"x", "a":1 }
        json_check_comma(ps);
        print_utf8(ps, COLOR_none, 1, "\"_\":", NULL);
        if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);
        ps->last_char = ' ';
        json_print_element_name(ps, container, node, total, used);
    }

    json_print_attributes(ps, node);

    if (from)
    {
        while (xml_prev_sibling((XMQNode*)from)) from = xml_prev_sibling((XMQNode*)from);
        assert(from != NULL);
    }

    json_print_object_nodes(ps, node, (XMQNode*)from, (XMQNode*)to);

    while (!container && ps->post_nodes && ps->post_nodes->size > 0)
    {
        XMQNode* node = (XMQNode*)stack_rock(ps->post_nodes);

        if (is_comment_node(node))
        {
            json_print_comment_node(ps, node, true, ps->pre_post_num_comments_total, ps->pre_post_num_comments_used++);
        }
        else
        {
            assert(false);
        }
    }

    ps->line_indent -= ps->output_settings->add_indent;
    if (!ps->output_settings->compact) print_nl_and_indent(ps, NULL, NULL);
    print_utf8(ps, COLOR_brace_right, 1, "}", NULL);
    ps->last_char = '}';
}

XMQStatus json_print_element_name(XMQPrintState *ps, XMQNode *container, XMQNode *node, size_t total, size_t used)
{
    const char *name = xml_node_name(node);
    const char *prefix = NULL;

    if (xml_node_ns(node) && xml_ns_prefix(xml_node_ns(node)))
    {
        prefix = xml_ns_prefix(xml_node_ns(node));
    }

    print_utf8(ps, COLOR_none, 1, "\"", NULL);

    if (prefix)
    {
        print_utf8(ps, COLOR_none, 1, prefix, NULL);
        print_utf8(ps, COLOR_none, 1, ":", NULL);
    }

    if (name[0] != '_' || name[1] != 0)
    {
        print_utf8(ps, COLOR_none, 1, name, NULL);
    }
    else
    {
        XMQAttr *a = xml_get_attribute(node, "_");
        if (a)
        {
            // The key was stored inside the attribute because it could not
            // be used as the element name.
            char *value = xml_node_string_value(xml_attr_node(a));
            XMQReturnString rs = xmq_quote_as_json(value, value+strlen(value), false);
            if (rs.status != XMQ_OK) return rs.status;
            char *quoted_value = rs.string;
            print_utf8(ps, COLOR_none, 1, quoted_value, NULL);
            free(quoted_value);
            free(value);
            ps->last_char = '"';
        }
    }

    if (total > 1)
    {
        char buf[32];
        buf[31] = 0;
        snprintf(buf, 32, "[%zu]", used);
        print_utf8(ps, COLOR_none, 1, buf, NULL);
    }
    print_utf8(ps, COLOR_none, 1, "\"", NULL);

    ps->last_char = '"';
    return XMQ_OK;
}

void json_print_key_node(XMQPrintState *ps,
                         XMQNode *container,
                         XMQNode *node,
                         size_t total,
                         size_t used,
                         bool force_string)
{
    json_check_comma(ps);

    if (container)
    {
        json_print_element_name(ps, container, node, total, used);
        print_utf8(ps, COLOR_equals, 1, ":", NULL);
        if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);
        ps->last_char = ':';
    }

    json_print_value(ps, xml_first_child(node), xml_last_child(node), LEVEL_ELEMENT_VALUE, force_string);
}

void json_check_comma(XMQPrintState *ps)
{
    char c = ps->last_char;
    if (c == 0) return;

    if (c != '{' && c != '[' && c != ',')
    {
        json_print_comma(ps);
    }
}

void json_print_comma(XMQPrintState *ps)
{
    XMQOutputSettings *output_settings = ps->output_settings;
    XMQWrite write = output_settings->content.write;
    void *writer_state = output_settings->content.writer_state;
    write(writer_state, ",", NULL);
    ps->last_char = ',';
    ps->current_indent ++;
    if (!ps->output_settings->compact) print_nl_and_indent(ps, NULL, NULL);
}

void json_print_comment_node(XMQPrintState *ps,
                             XMQNode *node,
                             bool prefix_ul,
                             size_t total,
                             size_t used)
{
    json_check_comma(ps);

    if (prefix_ul) print_utf8(ps, COLOR_equals, 1, "\"_//", NULL);
    else print_utf8(ps, COLOR_equals, 1, "\"//", NULL);

    if (total > 1)
    {
        char buf[32];
        buf[31] = 0;
        snprintf(buf, 32, "[%zu]\":", used);
        print_utf8(ps, COLOR_equals, 1, buf, NULL);
    }
    else
    {
        print_utf8(ps, COLOR_equals, 1, "\":", NULL);
    }
    if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);
    ps->last_char = ':';
    json_print_value(ps, node, node, LEVEL_XMQ, true);
    ps->last_char = '"';
}

XMQStatus json_print_doctype_node(XMQPrintState *ps, XMQNode* node)
{
    json_check_comma(ps);

    // Print !DOCTYPE inside top level object.
    // I.e. !DOCTYPE=html html { body = a } -> { "!DOCTYPE":"html", "html":{ "body":"a"}}
    print_utf8(ps, COLOR_none, 1, "\"!DOCTYPE\":", NULL);
    ps->last_char = ':';
    char *c = xml_save_node(node, 0, false, NULL);
    XMQReturnString rs = xmq_quote_as_json(c+10, c+strlen(c)-1, true);
    if (rs.status != XMQ_OK)
    {
        free(c);
        return XMQ_ERROR_OOM;
    }
    char *quoted_value = rs.string;
    print_utf8(ps, COLOR_none, 1, quoted_value, NULL);
    free(quoted_value);
    free(c);
    ps->last_char = '"';
    return XMQ_OK;
}

void json_print_entity_node(XMQPrintState *ps, XMQNode* node)
{
    json_check_comma(ps);

    const char *name = xml_element_name(node);

    const char *key = ps->output_settings->compact ? "\"&\":\"&" : "\"&\": \"&";
    print_utf8(ps, COLOR_none, 3, key, NULL, name, NULL, ";\"", NULL);
    ps->last_char = '"';
}

XMQStatus json_print_standalone_quote(XMQPrintState *ps, XMQNode* container, XMQNode* node, size_t total, size_t used)
{
    json_check_comma(ps);
    const char *value = xml_element_content(node);
    XMQReturnString rs = xmq_quote_as_json(value, value+strlen(value), false);
    if (rs.status != XMQ_OK) return rs.status;
    char *quoted_value = rs.string;
    if (total == 1)
    {
        const char *key = ps->output_settings->compact ? "\"|\":\"" : "\"|\": \"";
        print_utf8(ps, COLOR_none, 3, key, NULL, quoted_value, NULL, "\"", NULL);
    }
    else
    {
        char buf[32];
        buf[31] = 0;
        snprintf(buf, 32, "\"|[%zu]\":%s\"", used, ps->output_settings->compact ? "" : " ");
        print_utf8(ps, COLOR_none, 3, buf, NULL, quoted_value, NULL, "\"", NULL);
    }
    free(quoted_value);
    ps->last_char = '"';

    return XMQ_OK;
}

void json_print_leaf_node(XMQPrintState *ps,
                          XMQNode *container,
                          XMQNode *node,
                          size_t total,
                          size_t used)
{
    XMQOutputSettings *output_settings = ps->output_settings;
    XMQWrite write = output_settings->content.write;
    void *writer_state = output_settings->content.writer_state;
    const char *name = xml_element_name(node);

    json_check_comma(ps);

    if (name)
    {
        // The anonymous _ has no key, unless the key is in its attribute _ (_(_='a b')).
        if (!(name[0] == '_' && name[1] == 0) || xml_get_attribute(node, "_"))
        {
            json_print_element_name(ps, container, node, total, used);
            write(writer_state, ":", NULL);
            if (!ps->output_settings->compact) print_utf8(ps, COLOR_none, 1, " ", NULL);
        }
    }

    if (xml_get_attribute(node, "A"))
    {
        write(writer_state, "[]", NULL);
        ps->last_char = ']';
    }
    else if (xml_get_attribute(node, "S") && !has_attr_other_than_AS_(node))
    {
        // An empty element forced to be a string: key(S) ---> "key":""
        write(writer_state, "\"\"", NULL);
        ps->last_char = '"';
    }
    else
    {
        if (has_attr_other_than_AS_(node))
        {
            write(writer_state, "{", NULL);
            ps->last_char = '{';
            json_print_attributes(ps, node);
            write(writer_state, "}", NULL);
            ps->last_char = '}';
        }
        else
        {
            write(writer_state, "{}", NULL);
            ps->last_char = '}';
        }
    }
}

void fixup_json(XMQDoc *doq, XMQNode *node)
{
    // Do not descend into the dtd or into entity references: the children of
    // an entity reference is its declaration, whose content can refer back
    // to the reference, which recursed until the stack overflowed.
    if (xml_node_kind(node) == XML_DOM_DTD || xml_node_kind(node) == XML_DOM_ENTITY_REF) return;

    if (is_element_node(node))
    {
        char *new_content = xml_collapse_text(node);
        if (new_content)
        {
            XMQNode *new_child = xml_node_new_text(doq->dom_, new_content);
            XMQNode *i = xml_node_first_child(node);
            while (i) {
                XMQNode *next = xml_node_next(i);
                xml_node_free(i);
                i = next;
            }
            xml_node_append_child(node, new_child);
            free(new_content);
            return;
        }
    }

    XMQNode *i = xml_first_child(node);
    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in trim.
        fixup_json(doq, i);
        i = next;
    }
}

void xmq_fixup_json_before_writeout(XMQDoc *doq)
{
    if (doq == NULL || doq->dom_ == NULL) return;
    XMQNode *i = xml_node_first_child(xml_dom_document(doq->dom_));
    if (!doq || !i) return;

    while (i)
    {
        XMQNode *next = xml_next_sibling(i); // i might be freed in fixup_json.
        fixup_json(doq, i);
        i = next;
    }
}

void collect_leading_ending_comments_doctype(XMQPrintState *ps, XMQNode* *first, XMQNode* *last)
{
    XMQNode* f = *first;
    XMQNode* l = *last;
    XMQNode* node;

    for (node = f; node && node != l; node = xml_node_next(node))
    {
        if (is_doctype_node(node) || is_comment_node(node))
        {
            stack_push(ps->pre_nodes, node);
            if (is_comment_node(node)) ps->pre_post_num_comments_total++;
            continue;
        }
        break;
    }

    if (*first != node)
    {
        *first = node;
        f = node;
    }

    for (node = l; node && node != f; node = xml_node_prev(node))
    {
        if (is_comment_node(node))
        {
            stack_push(ps->post_nodes, node);
            ps->pre_post_num_comments_total++;
            continue;
        }
        break;
    }

    if (*last != node)
    {
        *last = node;
    }
}

#endif // XMQ_NO_JSON

// Kept with XMQ_NO_JSON: XPath 3.1 marks the strings that look like json numbers or keywords.

bool has_number_ended(char c)
{
    return c == ' ' || c == '\n' || c == ',' || c == '}' || c == ']';
}

const char *is_jnumber(const char *start, const char *stop)
{
    if (stop == NULL) stop = start+strlen(start);
    if (start == stop) return NULL;

    bool found_e = false;
    bool found_e_sign = false;
    bool leading_zero = false;
    bool last_is_digit = false;
    bool found_dot = false;

    const char *i;
    for (i = start; i < stop; ++i)
    {
        char c = *i;

        last_is_digit = false;
        bool current_is_not_digit = (c < '0' || c > '9');

        if (i == start)
        {
            if (current_is_not_digit && c != '-' ) return NULL;
            if (c == '0') leading_zero = true;
            if (c != '-') last_is_digit = true;
            continue;
        }

        if (leading_zero)
        {
            leading_zero = false;
            if (has_number_ended(c)) return i;
            if (c != '.') return NULL;
            found_dot = true;
        }
        else if (c == '.')
        {
            if (found_dot) return NULL;
            found_dot = true;
        }
        else if (c == 'e' || c == 'E')
        {
            if (found_e) return NULL;
            found_e = true;
        }
        else if (found_e && !found_e_sign)
        {
            if (has_number_ended(c)) return i;
            if (current_is_not_digit && c != '-' && c != '+') return NULL;
            if (c == '+' || c == '-')
            {
                found_e_sign = true;
            }
            else
            {
                last_is_digit = true;
            }
        }
        else
        {
            found_e_sign = false;
            if (has_number_ended(c)) return i;
            if (current_is_not_digit) return NULL;
            last_is_digit = true;
        }
    }

    if (last_is_digit == false) return NULL;

    return i;
}

bool json_is_number(const char *start)
{
    const char *stop = start+strlen(start);
    return stop == is_jnumber(start, stop);
}

bool json_is_keyword(const char *start)
{
    if (!strcmp(start, "true")) return true;
    if (!strcmp(start, "false")) return true;
    if (!strcmp(start, "null")) return true;
    return false;
}

#endif // JSON_MODULE
