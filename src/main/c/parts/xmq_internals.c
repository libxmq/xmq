#ifndef BUILDING_DIST_XMQ

#include"always.h"
#include"colors.h"
#include"text.h"
#include"xmq_internals.h"
#include"membuffer.h"

#endif

#ifdef XMQ_INTERNALS_MODULE

void generate_state_error_message(XMQParseState *state, XMQStatus error_nr, const char *start, const char *stop)
{
    // Error detected during parsing and this is where the longjmp will end up!
    if (!state->generating_error_msg)
    {
        state->generating_error_msg = new_membuffer();
    }
    else
    {
        membuffer_drop_last_null(state->generating_error_msg);
        membuffer_append(state->generating_error_msg, "\n");
    }

    const char *error = xmqParseErrorToString(error_nr);

    const char *statei = state->i;
    size_t line = state->line;
    size_t col = state->col;

    // For certain errors we have a better point where the error triggered.
    if (error_nr == XMQ_ERROR_BODY_NOT_CLOSED)
    {
        statei = state->last_body_start;
        line = state->last_body_start_line;
        col = state->last_body_start_col;
    }
    else if (error_nr == XMQ_ERROR_ATTRIBUTES_NOT_CLOSED)
    {
        statei = state->last_attr_start;
        line = state->last_attr_start_line;
        col = state->last_attr_start_col;
    }
    else if (error_nr == XMQ_ERROR_QUOTE_NOT_CLOSED)
    {
        statei = state->last_quote_start;
        line = state->last_quote_start_line;
        col = state->last_quote_start_col;
    }
    else if (error_nr == XMQ_ERROR_EXPECTED_CONTENT_AFTER_EQUALS)
    {
        statei = state->last_equals_start;
        line = state->last_equals_start_line;
        col = state->last_equals_start_col;
    }
    else if (error_nr == XMQ_WARNING_QUOTES_NEEDED)
    {
        statei = state->last_suspicios_quote_end;
        line = state->last_suspicios_quote_end_line;
        col = state->last_suspicios_quote_end_col;
    }

    if (!statei)
    {
        // The parser did not yet record a position for this kind of error.
        statei = state->i;
    }
    if (!statei)
    {
        // No position at all, skip the line snippet logic below.
        statei = start;
    }

    // Move pointer to the beginning of the line and
    // calculate the indent for the line so that we
    // can position the ^ marker under the problematic character.
    // Give up on lines longer than 1024 characters.
    size_t line_length = 0;
    size_t indent = 0;

    const char *line_start = statei;
    while (line_start > start && *(line_start-1) != '\n' && line_length < 1024)
    {
        line_length++;
        line_start--;
        indent++;
    }

    // Now find the end of the line. For invalid UTF-8 the line is shown up to the bad bytes.
    const char *line_stop = statei;
    while (error_nr != XMQ_ERROR_INVALID_UTF8 && line_stop < stop && *line_stop && *line_stop != '\n' && line_length < 1024)
    {
        line_length++;
        line_stop++;
    }

    const char *char_error = "";
    char buf[32];

    if (error_nr == XMQ_ERROR_INVALID_CHAR ||
        error_nr == XMQ_ERROR_JSON_INVALID_CHAR)
    {
        UTF8Char utf8_char;
        peek_utf8_char(statei, stop, &utf8_char);
        char utf8_codepoint[16]; // utf8_char_to_codepoint_string writes up to 16, eg U+10A29F for a too large code point.
        utf8_char_to_codepoint_string(&utf8_char, utf8_codepoint);

        snprintf(buf, 32, " \"%s\" %s", utf8_char.bytes, utf8_codepoint);
        char_error = buf;
    }

    char line_error[1024];
    line_error[0] = 0;
    if (statei < stop)
    {
        snprintf(line_error, 1024, "\n%.*s\n %*s",
                 (int)line_length,
                 line_start,
                 (int)indent,
                 "^");
    }

    const char *e_or_w = "error";
    if (error_nr >= XMQ_WARNING_QUOTES_NEEDED)
    {
        e_or_w = "warning";
    }
    char error_msg[2048];
    memset(error_msg, 0, sizeof(error_msg));
    // The detail follows the error: "ixml syntax error: expected , or . here"
    bool has_info = state->error_info && state->error_info[0];
    snprintf(error_msg, 2048,
             "%s:%zu:%zu: %s: %s%s%s%s%s",
             // A buffer without a source name, eg from xmqOf, is called buffer, like in Java.
             state->source_name ? state->source_name : "buffer",
             line, col,
             e_or_w,
             error,
             has_info ? ": " : "",
             has_info ? state->error_info : "",
             char_error,
             line_error
        );
    error_msg[2047] = 0;
    membuffer_append(state->generating_error_msg, error_msg);
    membuffer_append_null(state->generating_error_msg);
}

/**
    Check that the buffer of the parse state (buffer_start to buffer_stop) is valid UTF-8.
    If not, the error XMQ_ERROR_INVALID_UTF8 with the position and the bad bytes is generated
    and true is returned. Used by the xmq, json and yaml parsers.
*/
bool xmq_reject_invalid_utf8(XMQParseState *state)
{
    size_t bad_len = 0;
    const char *bad = find_invalid_utf8(state->buffer_start, state->buffer_stop, &bad_len);
    if (bad)
    {
        size_t line = 1, col = 1;
        for (const char *k = state->buffer_start; k < bad; ++k)
        {
            if (*k == '\n') { line++; col = 1; }
            else if ((*k & 0xc0) != 0x80) col++;
        }
        state->i = bad;
        state->line = line;
        state->col = col;
        char *b = state->error_info_buf;
        b[0] = 0;
        for (size_t k = 0; k < bad_len; ++k)
        {
            snprintf(b + strlen(b), sizeof(state->error_info_buf) - strlen(b), k ? " 0x%02X" : "0x%02X", (unsigned char)bad[k]);
        }
        state->error_info = b;
        state->error_nr = XMQ_ERROR_INVALID_UTF8;
        generate_state_error_message(state, XMQ_ERROR_INVALID_UTF8, state->buffer_start, state->buffer_stop);
        return true;
    }
    return false;
}

const char *xmqParseErrorToString(XMQStatus e)
{
    switch (e)
    {
    case XMQ_OK: return "no warning, no error";
    case XMQ_ERROR_CANNOT_READ_FILE: return "cannot read file";
    case XMQ_ERROR_OOM: return "out of memory";
    case XMQ_ERROR_NOT_XMQ: return "input file is not xmq";
    case XMQ_ERROR_QUOTE_NOT_CLOSED: return "quote is not closed";
    case XMQ_ERROR_ENTITY_NOT_CLOSED: return "entity is not closed";
    case XMQ_ERROR_COMMENT_NOT_CLOSED: return "comment is not closed";
    case XMQ_ERROR_COMMENT_CLOSED_WITH_TOO_MANY_SLASHES: return "comment closed with too many slashes";
    case XMQ_ERROR_BODY_NOT_CLOSED: return "body is not closed";
    case XMQ_ERROR_ATTRIBUTES_NOT_CLOSED: return "attributes are not closed";
    case XMQ_ERROR_COMPOUND_NOT_CLOSED: return "compound is not closed";
    case XMQ_ERROR_COMPOUND_MAY_NOT_CONTAIN: return "compound may only contain quotes and entities";
    case XMQ_ERROR_QUOTE_CLOSED_WITH_TOO_MANY_QUOTES: return "quote closed with too many quotes";
    case XMQ_ERROR_UNEXPECTED_CLOSING_BRACE: return "unexpected closing brace";
    case XMQ_ERROR_EXPECTED_CONTENT_AFTER_EQUALS: return "expected content after equals";
    case XMQ_ERROR_UNEXPECTED_TAB: return "invalid tab character found, remember that tab is not allowed as a field separator, to store tab as content it must be quoted";
    case XMQ_ERROR_INVALID_CHAR: return "unexpected character";
    case XMQ_ERROR_BAD_DOCTYPE: return "doctype could not be parsed";
    case XMQ_ERROR_CANNOT_HANDLE_XML: return "cannot handle xml use libxmq-all for this!";
    case XMQ_ERROR_CANNOT_HANDLE_HTML: return "cannot handle html use libxmq-all for this!";
    case XMQ_ERROR_CANNOT_HANDLE_JSON: return "cannot handle json use libxmq-all for this!";
    case XMQ_ERROR_JSON_INVALID_ESCAPE: return "invalid json escape";
    case XMQ_ERROR_JSON_INVALID_CHAR: return "unexpected json character";
    case XMQ_ERROR_EXPECTED_XMQ: return "expected xmq source";
    case XMQ_ERROR_EXPECTED_HTMQ: return "expected htmlq source";
    case XMQ_ERROR_EXPECTED_XML: return "expected xml source";
    case XMQ_ERROR_EXPECTED_HTML: return "expected html source";
    case XMQ_ERROR_EXPECTED_JSON: return "expected json source";
    case XMQ_ERROR_PARSING_XML: return "error parsing xml";
    case XMQ_ERROR_PARSING_HTML: return "error parsing html";
    case XMQ_ERROR_VALUE_CANNOT_START_WITH: return "value cannot start with = < /* or //";
    case XMQ_ERROR_IXML_SYNTAX_ERROR: return "ixml syntax error";
    case XMQ_ERROR_XSLT_COMPILE: return "xslt stylesheet cannot be compiled";
    case XMQ_ERROR_XSLT_TRANSFORM: return "xslt transformation failed";
    case XMQ_ERROR_XSD_COMPILE: return "xsd schema cannot be compiled";
    case XMQ_ERROR_XSD_INVALID: return "document is not valid according to the xsd schema";
    case XMQ_ERROR_EXCLUDED_FROM_BUILD: return "this feature was excluded when xmq was built";
    case XMQ_ERROR_XPATH: return "the xpath cannot be compiled or evaluated";
    case XMQ_ERROR_NAMESPACE_NOT_FOUND: return "no such namespace declaration";
    case XMQ_ERROR_CANNOT_WRITE_FILE: return "cannot write file";
    case XMQ_ERROR_C14N: return "cannot canonicalize the document";
    case XMQ_ERROR_NOT_FOUND: return "nothing matches the xpath";
    case XMQ_ERROR_TOO_MANY: return "more than one node matches the xpath";
    case XMQ_ERROR_DECODING: return "the content cannot be decoded into the type";
    case XMQ_ERROR_INVALID_NAMESPACE_URI: return "invalid namespace uri";
    case XMQ_ERROR_INVALID_NAMESPACE_PREFIX: return "invalid namespace prefix";
    case XMQ_ERROR_NAMESPACE_PREFIX_ALREADY_TAKEN: return "namespace prefix already taken";
    case XMQ_ERROR_BAD_RANGE: return "parameter in bad range";
    case XMQ_ERROR_BAD_VALUE: return "parameter has bad value";
    case XMQ_ERROR_XML_FRAGMENT_NOT_CLOSED: return "embedded xml fragment is not closed";
    case XMQ_ERROR_ENTITY_EXPANSION: return "entity expansion failed";
    case XMQ_ERROR_INVALID_UTF8: return "invalid UTF-8";
    case XMQ_ERROR_TOO_DEEP: return "nesting is too deep";
    case XMQ_ERROR_DUPLICATE_ATTRIBUTE: return "duplicate attribute";
    case XMQ_ERROR_PARSING_CLINES: return "expected a line like /path/to/element=\"text\" or /path/to/element/@attribute=\"text\"";
    case XMQ_ERROR_UNEXPECTED_DOCTYPE: return "there can only be one doctype and it must be before the first element";
    case XMQ_WARNING_QUOTES_NEEDED: return "perhaps you need more quotes to quote this quote";
    }
    assert(false);
    return "unknown error";
}

const char *needs_escape(XMQRenderFormat f, const char *start, const char *stop)
{
    if (f == XMQ_RENDER_HTML)
    {
        char c = *start;
        if (c == '&') return "&amp;";
        if (c == '<') return "&lt;";
        if (c == '>') return "&gt;";
        return NULL;
    }
    else if (f == XMQ_RENDER_TEX)
    {
        char c = *start;
        if (c == '\\') return "\\backslash;";
        if (c == '&') return "\\&";
        if (c == '#') return "\\#";
        if (c == '{') return "\\{";
        if (c == '}') return "\\}";
        if (c == '_') return "\\_";
        if (c == '\'') return "{'}";

        return NULL;
    }

    return NULL;
}

/**
    enter_compound_level:

    When parsing a value and the parser has entered a compound value,
    the level for the child quotes/entities are now handled as
    tokens inside the compound.

    LEVEL_ELEMENT_VALUE -> LEVEL_ELEMENT_VALUE_COMPOUND
    LEVEL_ATTR_VALUE -> LEVEL_ATTR_VALUE_COMPOUND
*/
Level enter_compound_level(Level l)
{
    assert(l != 0);
    return (Level)(((int)l)+1);
}

XMQColor level_to_quote_color(Level level)
{
    switch (level)
    {
    case LEVEL_XMQ: return COLOR_quote;
    case LEVEL_ELEMENT_VALUE: return COLOR_element_value_quote;
    case LEVEL_ELEMENT_VALUE_COMPOUND: return COLOR_element_value_compound_quote;
    case LEVEL_ATTR_VALUE: return COLOR_attr_value_quote;
    case LEVEL_ATTR_VALUE_COMPOUND: return COLOR_attr_value_compound_quote;
    }
    assert(false);
    return COLOR_none;
}

XMQColor level_to_entity_color(Level level)
{
    switch (level)
    {
    case LEVEL_XMQ: return COLOR_entity;
    case LEVEL_ELEMENT_VALUE: return COLOR_element_value_entity;
    case LEVEL_ELEMENT_VALUE_COMPOUND: return COLOR_element_value_compound_entity;
    case LEVEL_ATTR_VALUE: return COLOR_attr_value_entity;
    case LEVEL_ATTR_VALUE_COMPOUND: return COLOR_attr_value_compound_entity;
    }
    assert(false);
    return COLOR_none;
}

bool load_fd(XMQDoc *doq, int fd, size_t *out_fsize, const char **out_buffer)
{
    // A fixed block, not a variable length array.
    char block[1024];

    MemBuffer *mb = new_membuffer();

    while (true) {
        ssize_t n = read(fd, block, sizeof(block));
        if (n == 0) {
            break;
        }
        if (n == -1) {
            if (errno == EINTR) {
                continue;
            }
            doq->errno_ = XMQ_ERROR_CANNOT_READ_FILE;
            if (fd == 0) doq->error_ = build_error_message("xmq: Could not read stdin errno=%d\n", errno);
            else doq->error_ = build_error_message("xmq: Could not read file descriptor %d errno=%d\n", fd, errno);
            free_membuffer_and_free_content(mb);

            return false;
        }
        membuffer_append_region(mb, block, block + n);
    }

    membuffer_append_null(mb);

    *out_fsize = mb->used_-1;
    *out_buffer = free_membuffer_but_return_trimmed_content(mb);

    return true;
}

bool load_stdin(XMQDoc *doq, size_t *out_fsize, const char **out_buffer)
{
    bool rc = load_fd(doq, 0, out_fsize, out_buffer);
    close(0);
    return rc;
}

bool load_file(XMQDoc *doq, const char *file, size_t *out_fsize, const char **out_buffer)
{
    if (file == NULL || (file[0] == '-' && file[1] == 0))
    {
        return load_stdin(doq, out_fsize, out_buffer);
    }

    bool rc = false;
    char *buffer = NULL;
    size_t block_size = 0;
    size_t n = 0;

    FILE *f = fopen(file, "rb");
    if (!f) {
        doq->errno_ = XMQ_ERROR_CANNOT_READ_FILE;
        doq->error_ = build_error_message("xmq: %s: No such file or directory\n", file);
        return false;
    }

    fseek(f, 0, SEEK_END);
    size_t fsize = ftell(f);
    fseek(f, 0, SEEK_SET);

    debug("xmq=", "file size %zu", fsize);

    buffer = (char*)malloc(fsize + 1);
    if (!buffer)
    {
        doq->errno_ = XMQ_ERROR_OOM;
        doq->error_ = build_error_message("xmq: %s: File too big, out of memory\n", file);
        goto exit;
    }

    block_size = fsize;
    if (block_size > 10000) block_size = 10000;
    n = 0;
    do {
        if (n + block_size > fsize) block_size = fsize - n;
        size_t r = fread(buffer+n, 1, block_size, f);
        debug("xmq=", "read %zu bytes total %zu", r, n);
        if (!r) break;
        n += r;
    } while (n < fsize);

    debug("xmq=", "read total %zu bytes fsize %zu bytes", n, fsize);

    if (n != fsize) {
        rc = false;
        doq->errno_ = XMQ_ERROR_CANNOT_READ_FILE;
        doq->error_ = build_error_message("xmq: %s: Cannot read file\n", file);
        goto exit;
    }
    fclose(f);
    buffer[fsize] = 0;
    rc = true;

exit:

    *out_fsize = fsize;
    *out_buffer = buffer;
    return rc;
}

const char *build_error_message(const char* fmt, ...)
{
    char *buf = (char*)malloc(4096);
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, 4096, fmt, args);
    va_end(args);
    buf[4095] = 0;
    buf = (char*)realloc(buf, strlen(buf)+1);
    return buf;
}

#endif // XMQ_INTERNALS_MODULE
