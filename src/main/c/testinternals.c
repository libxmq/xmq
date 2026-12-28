/* libxmq - Copyright 2023-2025 Fredrik Öhrström (spdx: MIT)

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

#include<assert.h>
#include<ctype.h>
#include<errno.h>
#include<math.h>
#include<setjmp.h>
#include<stdarg.h>
#include<stdbool.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<unistd.h>


#include"xmq.h"
#include"parts/xmq_internals.h"
#include"parts/text.h"
#include"parts/membuffer.h"
#include"parts/xmq_printer.h"
#include"parts/xml_xpath31_parser.h"
#include"parts/xml_xpath31_decimal.h"
#include"parts/xml_xpath31.h"
#include"xmq-sanitizer-options.h"
#include"test_filter.h"

// DEFINITIONS ///////////////////////////////////

const char *test_content_type_to_string(XMQContentType t);
void test_content(const char *content, XMQContentType expected_ct);
void test_mem_buffer();
void test_sl(const char *s, size_t expected_b_len, size_t expected_u_len);
void test_trim_comment(int start_col, const char *in, const char *expected);
void test_trim_quote(const char *in, const char *expected);
void test_quote(int indent, bool compact, char *in, char *expected);

#define TESTS \
    X(test_indented_quotes) \
    X(test_buffer) \
    X(test_xmq) \
    X(test_trimming_quotes) \
    X(test_trimming_comments) \
    X(test_detect_content) \
    X(test_slashes) \
    X(test_quoting) \
    X(test_whitespaces) \
    X(test_strlen) \
    X(test_escaping) \
    X(test_yaep) \
    X(test_yaep_reuse_grammar) \
    X(test_annotate_offsets) \
    X(test_move_elements) \
    X(test_navigation) \
    X(test_expand_entities) \
    X(test_xpath31_parser) \
    X(test_xpath31_decimal) \
    X(test_xpath31_compiled) \

#define X(name) void name();
    TESTS
#undef X

bool all_ok_ = true;

const char *test_content_type_to_string(XMQContentType t)
{
    switch (t)
    {
    case XMQ_CONTENT_UNKNOWN: return "unknown";
    case XMQ_CONTENT_DETECT: return "detect";
    case XMQ_CONTENT_XMQ: return "xmq";
    case XMQ_CONTENT_XML: return "xml";
    case XMQ_CONTENT_HTMQ: return "htmq";
    case XMQ_CONTENT_HTML: return "html";
    case XMQ_CONTENT_JSON: return "json";
    case XMQ_CONTENT_IXML: return "ixml";
    case XMQ_CONTENT_TEXT: return "text";
    case XMQ_CONTENT_CLINES: return "clines";
    case XMQ_CONTENT_YAML: return "yaml";
    }
    assert(0);
    return "?";
}

void test_buffer()
{
    /*
    InternalBuffer ib;
    new_buffer(&ib, 1);
    const char *s = "abc___";
    append_buffer(&ib, s, s+strlen(s));
    append_buffer(&ib, s, s+strlen(s));
    append_buffer(&ib, s, s+strlen(s));
    append_buffer(&ib, s, s+strlen(s));
    append_buffer(&ib, s, s+strlen(s));
    if (strncmp(ib.buf, "abc___abc___abc___abc___abc___", ib.used))
    {
        all_ok_ = false;
        printf("Buffer test failed!\n");
    }
    free_buffer(&ib);
    */
}



void test_xmq()
{
    /*
    char *in = "alfa";

    XMQCallbacks callbacks;
    xmq_setup_callbacks_debug_tokens(&callbacks);
    XMQParseState *state = xmqAllocateParseState(&callbacks);
    xmqTokenizeBuffer(state, in, in+strlen(in), XMQ_CONTENT_XMQ);
    free(state);
    */
}

void test_trim_quote(const char *in, const char *expected)
{
    XMQReturnString rs = xmq_un_quote(in, in+strlen(in), true, true);
    assert(rs.status == XMQ_OK);
    char *out = rs.string;
    if (strcmp(out, expected))
    {
        all_ok_ = false;
        rs = xmq_quote_as_c(in, in+strlen(in), false);
        assert(rs.status == XMQ_OK);
        char *inb = rs.string;
        rs = xmq_quote_as_c(expected, expected+strlen(expected), false);
        assert(rs.status == XMQ_OK);
        char *exb = rs.string;
        rs = xmq_quote_as_c(out, out+strlen(out), false);
        assert(rs.status == XMQ_OK);
        char *gob = rs.string;

        printf("Trimming \"%s\"\n", inb);
        printf("expected \"%s\"\n", exb);
        printf("but got  \"%s\"\n", gob);

        free(inb);
        free(exb);
        free(gob);
        exit(1);
    }
    free(out);
}


void test_trim_comment(int start_col, const char *in, const char *expected)
{
    XMQReturnString rs = xmq_un_comment(in, in+strlen(in));
    assert(rs.status == XMQ_OK);
    char *out = rs.string;
    if (strcmp(out, expected))
    {
        all_ok_ = false;
        rs = xmq_quote_as_c(in, in+strlen(in), false);
        assert(rs.status == XMQ_OK);
        char *inb = rs.string;
        rs = xmq_quote_as_c(expected, expected+strlen(expected), false);
        assert(rs.status == XMQ_OK);
        char *exb = rs.string;
        rs = xmq_quote_as_c(out, out+strlen(out), false);
        assert(rs.status == XMQ_OK);
        char *gob = rs.string;

        printf("Trimming \"%s\"\n", inb);
        printf("expected \"%s\"\n", exb);
        printf("but got  \"%s\"\n", gob);

        free(inb);
        free(exb);
        free(gob);
    }
    free(out);
}

void test_trimming_quotes()
{
    // No newlines means no trimming.
    test_trim_quote(" ", " ");
    test_trim_quote("  ", "  ");
    test_trim_quote("  x  ", "  x  ");
    test_trim_quote("  x", "  x");
    test_trim_quote("x", "x");

    // A single newline is removed.
    test_trim_quote("\n", "");
    // A lot spaces are removed and one less newline.
    test_trim_quote("  \n \n    \n\n ", "\n\n\n");
    test_trim_quote("   \n", "");
    test_trim_quote("   \n   ", "");

    // First line leading spaces are kept if there is some non-space on the first line.
    test_trim_quote(" x\n ", " x");
    test_trim_quote(" x\n ", " x");

    // Incidental is removed.
    test_trim_quote("\n x\n ", "x");
    test_trim_quote("x\n          ", "x");

    // Remove incidental indentation. Source code indentation is colum 2 (= 1 space before)
    // which corresponds to abc and def being aligned.
    test_trim_quote("abc\n def", "abc\ndef");

    // Yes, the abc has one extra indentation.
    test_trim_quote(" abc\n def", " abc\ndef");
    // Incidental is 1 because of first line and second line.
    test_trim_quote("\n QhowdyQ\n ", "QhowdyQ");
    // Incidental is 0 because of second line.
    test_trim_quote("\nQhowdyQ\n ", "QhowdyQ");

    // Remove incidetal. Indentation number irrelevant since first line is empty.
    test_trim_quote("\n    x\n  y\n    z\n", "  x\ny\n  z");

    // Assume first line has the found incidental indentation.
    test_trim_quote("HOWDY\n    HOWDY\n    HOWDY", "HOWDY\nHOWDY\nHOWDY");

    // Remove incidental. Indentation number irrelevant since first line is empty.
    test_trim_quote("\n    x\n  y\n    z\n", "  x\ny\n  z");

    // Last line influences incidental indentation, even if it is all spaces.
    test_trim_quote("\n    x\n  ", "  x");
    test_trim_quote("\n    x\n\n  ", "  x\n");

}

void test_trimming_comments()
{
    // The comment indictor is a triplet "/* " ie slash star space
    // Likewise the comment ending is also a triplet " */" space star slash
    // Thus "/* ALFA */" is just the string "ALFA"
    // However a duo "/*" "*/" is also allowed
    // Thus "/*ALFA*/" is also just the string "ALFA".
    // Apart from this the trimming is identical to the quote trimming.
    test_trim_comment(17, "/**/", "");
    test_trim_comment(17, "/*    */", "  ");
    // The indent is ignored since the first line is empty.
    test_trim_comment(17, "/*\n   ALFA\n   BETA\n   GAMMA\n*/", "ALFA\nBETA\nGAMMA");
    test_trim_comment(17, "/////* ALFA */////", "ALFA");
    test_trim_comment(17, "/////*ALFA*/////", "ALFA");
    test_trim_comment(1, "/*ALFA\n  BETA*/", "ALFA\nBETA");
    test_trim_comment(1, "/* ALFA\n   BETA*/", "ALFA\nBETA");
    test_trim_comment(5,     "/* ALFA\n"
                         "       BETA */"
                       , "ALFA\nBETA");
}

void test_quote(int indent, bool compact, char *in, char *expected)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);
    if (compact)
    {
        os->compact = true;
        os->escape_newlines = true;
    }
    os->allow_json_quotes = false;
    xmqSetupPrintMemory(os, NULL, NULL);

    XMQPrintState ps;
    memset(&ps, 0, sizeof(XMQPrintState));
    ps.output_settings = os;

    XmlDom *dom = xml_dom_new();
    XMQNode *parent = xml_node_new_element(dom, "test", NULL);
    XMQNode *node = xml_node_new_text(dom, in);
    xml_node_append_child(parent, node);

    ps.current_indent = indent;
    ps.line_indent = indent;
    print_node(&ps, parent, LEVEL_XMQ);

    xml_node_free(parent);
    xml_dom_free(dom);

    size_t size = membuffer_used(os->output_buffer);
    char *out = free_membuffer_but_return_trimmed_content(os->output_buffer);
    os->output_buffer = NULL; // Taken over here, the settings must not free it.
    out = realloc(out, size+1);
    out[size] = 0;

    if (strcmp(out, expected))
    {
        all_ok_ = false;
        XMQReturnString rs = xmq_quote_as_c(in, in+strlen(in), false);
        assert(rs.status == XMQ_OK);
        char *inb = rs.string;
        rs = xmq_quote_as_c(expected, expected+strlen(expected), false);
        assert(rs.status == XMQ_OK);
        char *exb = rs.string;
        rs = xmq_quote_as_c(out, out+strlen(out), false);
        assert(rs.status == XMQ_OK);
        char *gob = rs.string;

        printf("Quoting \"%s\" with indent %d\n", inb, indent);
        printf("expected \"%s\"\n", exb);
        printf("but got  \"%s\"\n", gob);

        free(inb);
        free(exb);
        free(gob);
        free(out);
        exit(1);
    }

    if (!compact)
    {
        // Can only test non-compact quotes back for the moment.
        // "test = " or "test="
        size_t skip = 7;
        if (compact) skip = 5;
        XMQReturnString rs = xmq_un_quote(out+skip, out+size, true, true);
        assert(rs.status == XMQ_OK);
        char *trimmed = rs.string;

        if (strcmp(trimmed, in))
        {
            all_ok_ = false;
            rs = xmq_quote_as_c(out, out+strlen(out), false);
            assert(rs.status == XMQ_OK);
            char *inb = rs.string;
            rs = xmq_quote_as_c(in, in+strlen(in), false);
            assert(rs.status == XMQ_OK);
            char *exb = rs.string;
            rs = xmq_quote_as_c(trimmed, trimmed+strlen(trimmed), false);
            assert(rs.status == XMQ_OK);
            char *gob = rs.string;

            printf("Trimming back  \"%s\"\n", inb);
            printf("expected \"%s\"\n", exb);
            printf("but got  \"%s\"\n", gob);

            free(inb);
            free(exb);
            free(gob);
        }
        free(trimmed);
    }
    free(out);
    xmqFreeOutputSettings(os);
}

void test_quoting()
{
    test_quote(10, true, "howdy\ndowdy", "test=('howdy'&#10;'dowdy')");
    test_quote(0, false, "howdy\ndowdy", "test = 'howdy\n        dowdy'");

    test_quote(0, true, "   alfa\n beta  \n\n\nGamma Delta\n",
                        "test=('   alfa'&#10;' beta  '&#10;&#10;&#10;'Gamma Delta'&#10;)");
/* TODO    test_quote(0, true,
               " alfa \n 'gurka' \n_''''_\n",
               "test=(' alfa '&#10;''' 'gurka' '''&#10;'''''_''''_'''''&#10;)");*/

    test_quote(0, true,
               "'''X'''",
               "test=\"'''X'''\"");
    test_quote(0, true,
               "X'",
               "test=\"X'\"");
    test_quote(0, true,
               "X'\n",
               "test=(\"X'\"&#10;)");

    test_quote(0, true,
               "01", "test=01");
    test_quote(10, false, "", "test = ''");
    test_quote(10, false, "x", "test = x");
    test_quote(10, false, "/root/home/bar.c", "test = /root/home/bar.c");
    test_quote(10, false, "C:\\root\\home", "test = C:\\root\\home");
// TODO    test_quote(10, false, "//root/home", "test = '//root/home'");
// TODO    test_quote(10, false, "=47", "test = '=47'");
    test_quote(10, false, "47=", "test = 47=");

// TODO    test_quote(10, false,"&", "test = '&'");
// TODO    test_quote(10, false, "=", "test = '='");
// TODO    test_quote(10, false,"&nbsp;", "test = '&nbsp;'");
    test_quote(10, false, "https://www.vvv.zzz/aaa?x=3&y=4", "test = https://www.vvv.zzz/aaa?x=3&y=4");
    test_quote(10, false, " ", "test = ' '");
    test_quote(0, false, "(", "test = '('");
// TODO    test_quote(-1, false, "(", "test = '\n(\n'");
    /*
    test_quote(4, ")", "')'");
    test_quote(-1, ")", "'\n)\n'");
    test_quote(4, "{", "'{'");
    test_quote(4, "}", "'}'");
    test_quote(4, "\"", "'\"'");
    test_quote(-1, "\"", "'\n\"\n'");
    test_quote(10, "   123   123   ", "'   123   123   '");
    test_quote(10, "   123\n123   ", "'   123\n           123   '");
    */
    test_quote(4, false, " ' ", "test = \" ' \"");
    test_quote(4, false, " '' ", "test = \" '' \"");

    test_quote(0, false, "alfa\nbeta", "test = 'alfa\n        beta'");
    test_quote(1, false, "alfa\nbeta", "test = 'alfa\n         beta'");

//TODO     test_quote(4, false, " ''' ", "test = '''' ''' ''''");
//TODO //    test_quote(4, " '''' ", "''''' '''' '''''");

//TODO    test_quote(0, false, "'", "test = &apos;");
//    test_quote(0, false, "'\"alfa\"", "test = xxx");
//    test_quote(1, false, "'\"alfa", "test = '''\n        'alfa\n        '''");
//    test_quote(0, false, "alfa\"'", "test = '''\n       alfa'\n       '''");
//    test_quote(1, false, "alfa\"'", "test = '''\n        alfa'\n        '''");

}

void test_indented_quotes()
{
    /*
'alfa
 beta'
    */
//    test_trim_quote(1, "'alfa\n beta'", "alfa\nbeta");
    /*
 'alfa
  beta'
    */
//    test_trim_quote(1, "'alfa\n  beta'", "alfa\nbeta");
    /*
  'alfa
   beta'
    */
//    test_trim_quote(2, "'alfa\n   beta'", "alfa\nbeta");
    /*
   'alfa
beta'
    */
//    test_trim_quote(3, "'alfa\nbeta'", "    alfa\nbeta");


    /*
'alfa
 beta
'
     */
//    test_quote(0, "alfa\nbeta", "'alfa\n beta'");

    /*
 'alfa
  beta'
     */
//    test_quote(1, "alfa\nbeta", "'alfa\n  beta'");

    /*
'
alfa
beta
'
     */
//    test_quote(-1, "alfa\nbeta", "'\nalfa\nbeta\n'");

}


/*
void test_quotec(int indent,
                 char *in,
                 char *expected,
                 const char *indentation_space,
                 const char *explicit_space,
                 const char *explicit_nl,
                 const char *prefix_line,
                 const char *postfix_line)
{
    XMQQuoteSettings s = {};
    s.indentation_space = indentation_space;
    s.explicit_space = explicit_space;
    s.explicit_nl = explicit_nl;
    s.prefix_line = prefix_line;
    s.postfix_line = postfix_line;
    char *out = xxmq_quote(indent, in, in+strlen(in), &s);

    if (strcmp(out, expected))
    {
        all_ok_ = false;
        char *inb = xmq_quote_as_c(in, in+strlen(in));
        char *exb = xmq_quote_as_c(expected, expected+strlen(expected));
        char *gob = xmq_quote_as_c(out, out+strlen(out));

        printf("Quoting \"%s\" with indent %d\n", inb, indent);
        printf("expected \"%s\"\n", exb);
        printf("but got  \"%s\"\n", gob);

        free(inb);
        free(exb);
        free(gob);
        return;
    }
    free(out);
}
*/
/*
void test_quote_coloring()
{
    test_quotec(10,
                "FIRST",
                "<SPAN>FIRST</SPAN>",
                "&nbsp;",
                "<space>",
                "<BR>\n",
                "<SPAN>",
                "</SPAN>");

    test_quotec(-1,
                "FIRST\nSECOND",
                "'<SPAN></SPAN><BR><SPAN>FIRST</SPAN><BR><SPAN>SECOND</SPAN><BR><SPAN></SPAN>'",
                "&nbsp;",
                "<space>",
                "<BR>",
                "<SPAN>",
                "</SPAN>");

    test_quotec(10,
                "FIRST\nSECOND",
                "'<SPAN>FIRST</SPAN><BR><SPAN>&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;SECOND</SPAN>'",
                "&nbsp;",
                "<space>",
                "<BR>",
                "<SPAN>",
                "</SPAN>");

    test_quotec(10,
                "FIRST\nSECOND",
                "'<SPAN>FIRST</SPAN><BR><SPAN>&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;SECOND</SPAN>'",
                "&nbsp;",
                "<space>",
                "<BR>",
                "<SPAN>",
                "</SPAN>");

    test_quotec(3,
                "FIRST\n    SECOND",
                "'<SPAN>FIRST</SPAN><BR><SPAN>&nbsp;&nbsp;&nbsp;&nbsp;<space><space><space><space>SECOND</SPAN>'",
                "&nbsp;",
                "<space>",
                "<BR>",
                "<SPAN>",
                "</SPAN>");

}
*/
void test_content(const char *content, XMQContentType expected_ct)
{
    XMQContentType ct = xmqDetectContentType(content, content+strlen(content));
    if (ct != expected_ct)
    {
        printf("ERROR: Expected %s but got %s for \"%s\"\n",
               test_content_type_to_string(expected_ct),
               test_content_type_to_string(ct),
               content);
        all_ok_ = false;
    }

}
void test_detect_content()
{
    test_content("alfa { beta }", XMQ_CONTENT_XMQ);
    // true false and null could be valid xmq/xml nodes
    // however it is much more likely that this is json...
    test_content("true", XMQ_CONTENT_JSON);

    test_content("<alfa>foo</alfa>", XMQ_CONTENT_XML);
    test_content(" <!doctype   html><html>foo</html>", XMQ_CONTENT_HTML);
    test_content(" <  html>foo</html>", XMQ_CONTENT_HTML);
    test_content("<html", XMQ_CONTENT_HTML);

    test_content("{ }", XMQ_CONTENT_JSON);
    test_content("[ true, false ]", XMQ_CONTENT_JSON);
    test_content("1.123123", XMQ_CONTENT_JSON);
    test_content(" \"foo\" ", XMQ_CONTENT_JSON);
}

void test_slashes()
{
    const char *howdy = "xxxxALFA*/xxxx";
    size_t n = count_necessary_slashes(howdy, howdy+strlen(howdy));
    if (n != 2) {
        printf("ERROR: Expected 2 slashes!\n");
        all_ok_ = false;
    }
}

void test_whitespaces()
{
    const char *howdy = " xxx"; // The first char is a non-breakable space U+A0 or utf8 C2 A0.
    size_t n = count_whitespace(howdy, howdy+5); // 5 because space is two bytes.
    if (n != 2) {
        printf("ERROR: Expected 2 utf8 bytes but got %zu!\n", n);
        all_ok_ = false;
    }
}

void test_mem_buffer()
{
    /*
    if (!TEST_MEM_BUFFER())
    {
        printf("ERROR: membuffer test failed!\n");
        all_ok_ = false;
    }
    */
}

void test_sl(const char *s, size_t expected_b_len, size_t expected_u_len)
{
    size_t b_len, u_len;

    str_b_u_len(s, NULL, &b_len, &u_len);

    if (b_len != expected_b_len || u_len != expected_u_len)
    {
        printf("ERROR: test strlen test failed \"%s\" expected %zu %zu but got %zu %zu!\n",
               s, expected_b_len, expected_u_len, b_len, u_len);
        all_ok_ = false;
    }
}
void test_strlen()
{
    const char *start = "HEJSANåäö";
    const char *stop = start+strlen(start);
    size_t b_len = 0;
    size_t u_len = 0;
    str_b_u_len(start, stop, &b_len, &u_len);

    if (b_len != 12 || u_len != 9)
    {
        printf("Expected other strlen values!\n");
        all_ok_ = false;
    }
    test_sl("HOWDY", 5, 5);
    test_sl("åäö", 6, 3);
}

void test_escaping()
{
}

void test_ixml_case(const char *ixml, const char *input, const char *expected);

void test_ixml_case(const char *ixml, const char *input, const char *expected)
{
    bool ok = false;

    XMQDoc *grammar = NULL;
    if (xmqNewDoc(&grammar) != XMQ_OK) assert(false);
    ok = xmqParseBufferWithType(grammar, ixml, NULL, NULL, XMQ_CONTENT_IXML, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse ixml!\n");
        all_ok_ = false;
        return;
    }

    XMQDoc *dom = NULL;
    if (xmqNewDoc(&dom) != XMQ_OK) assert(false);
    ok = xmqParseBufferWithIXML(dom, input, NULL, grammar, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse content with ixml grammar!\n");
        all_ok_ = false;
        return;
    }

    XMQLineConfig *lc = NULL;
    if (xmqNewLineConfig(&lc) != XMQ_OK) assert(false);
    char *line = xmqLineDoc(lc, dom);

    if (strcmp(line, expected))
    {
        printf("ERROR: ixml parsing failed.\n"
               "ixml:   %s\n"
               "input:  %s\n"
               "expect: %s\n"
               "got:    %s\n",
               ixml, input, expected, line);
        all_ok_ = false;
    }
    free(line);
    xmqFreeLineConfig(lc);
    xmqFreeDoc(dom);
    xmqFreeDoc(grammar);
}

void test_yaep()
{
    test_ixml_case("words = ~[]*.", "alfa beta gamma", "words='alfa beta gamma'");
    test_ixml_case("a=n++-','.n=[N]+.", "123,9,455,123", "a{n=123 n=9 n=455 n=123}");
}

void test_ixml_grammar(XMQDoc *grammar, const char *ixml, const char *input, const char *expected);

void test_ixml_grammar(XMQDoc *grammar, const char *ixml, const char *input, const char *expected)
{
    bool ok = false;

    XMQDoc *dom = NULL;
    if (xmqNewDoc(&dom) != XMQ_OK) assert(false);
    ok = xmqParseBufferWithIXML(dom, input, NULL, grammar, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse content with ixml grammar!\n");
        all_ok_ = false;
        return;
    }

    XMQLineConfig *lc = NULL;
    if (xmqNewLineConfig(&lc) != XMQ_OK) assert(false);
    char *line = xmqLineDoc(lc, dom);

    if (strcmp(line, expected))
    {
        printf("ERROR: ixml parsing failed.\n"
               "ixml:   %s\n"
               "input:  %s\n"
               "expect: %s\n"
               "got:    %s\n",
               ixml, input, expected, line);
        all_ok_ = false;
    }
    free(line);
    xmqFreeLineConfig(lc);
    xmqFreeDoc(dom);
}

void test_yaep_reuse_grammar()
{
    bool ok = false;

    XMQDoc *grammar = NULL;
    if (xmqNewDoc(&grammar) != XMQ_OK) assert(false);
    const char *ixml = "words = ~[]*.";
    ok = xmqParseBufferWithType(grammar, ixml, NULL, NULL, XMQ_CONTENT_IXML, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse ixml!\n");
        all_ok_ = false;
        return;
    }

    test_ixml_grammar(grammar, ixml, "abc", "words=abc");
    test_ixml_grammar(grammar, ixml, "xyz", "words=xyz");

    xmqFreeDoc(grammar);
}

void test_annotate_offsets()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    bool ok = xmqParseBufferWithType(doc, "<root>ABC<a>xyz</a>DEFG<b>112233</b></root>", NULL, NULL, XMQ_CONTENT_XML, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse xml!\n");
        all_ok_ = false;
        return;
    }

    xmqAnnotateOffsets(doc, "o", NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);
    xmqSetCompact(os, true);
    char *start;
    char *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    if (strcmp(start, "root(o=0){'ABC'a(o=3)=xyz'DEFG'b(o=10)=112233}\n"))
    {
        all_ok_ = false;
        printf("Annotate failed: >%s<\n", start);
    }
    free(start);
    xmqFreeDoc(doc);
}

void test_move_elements()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    bool ok = xmqParseBufferWithType(doc, "<root><first>123</first>ABC<a>xyz</a>DEFG<b>112233</b></root>", NULL, NULL, XMQ_CONTENT_XML, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse xml!\n");
        all_ok_ = false;
        return;
    }

    XMQNode *root = NULL, *first = NULL, *a = NULL, *b = NULL;
    XMQQuery *q = NULL;
    if (xmqNewQuery(doc, NULL, &q) != XMQ_OK) assert(false);
    xmqGetNode(q, "/root", &root);
    xmqGetNode(q, "/root/first", &first);
    xmqGetNode(q, "/root/a", &a);
    xmqGetNode(q, "/root/b", &b);
    XMQStatus qrc = xmqQueryStatus(q);
    xmqFreeQuery(q);
    if (qrc != XMQ_OK || !root || !first || !a || !b)
    {
        printf("Could not find the nodes to move!\n");
        all_ok_ = false;
        xmqFreeDoc(doc);
        return;
    }

    xmqMoveElement(doc, root, a, doc, root, XMQ_MOVE_AFTER, b);
    xmqMoveElement(doc, root, first, doc, root, XMQ_MOVE_LAST, NULL);

    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);
    xmqSetCompact(os, true);
    char *start;
    char *stop;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    if (strcmp(start, "root{'ABC' 'DEFG'b=112233 a=xyz first=123}\n"))
    {
        all_ok_ = false;
        printf("Move failed: >%s<\n", start);
    }
    free(start);
    xmqFreeDoc(doc);
}

#define NAV_CHECK(cond) do { if (!(cond)) { all_ok_ = false; printf("Navigation failed: %s (line %d)\n", #cond, __LINE__); } } while (0)

void test_navigation()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    const char *xml =
        "<!--c--><r xmlns='urn:a' xmlns:b='urn:b' x='1' b:y='2'>T<b:e/><![CDATA[C]]><?p d?></r>";
    bool ok = xmqParseBufferWithType(doc, xml, NULL, NULL, XMQ_CONTENT_XML, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse xml!\n");
        all_ok_ = false;
        return;
    }
    XMQNode *dn = xmqGetDocNode(doc);
    NAV_CHECK(xmqGetNodeType(dn) == XMQ_NODE_DOCUMENT);
    XMQNode *c = xmqFirstChild(dn);
    NAV_CHECK(xmqGetNodeType(c) == XMQ_NODE_COMMENT);
    NAV_CHECK(!strcmp(xmqGetContent(c), "c"));
    XMQNode *r = xmqNextSibling(c);
    NAV_CHECK(r == xmqGetRootNode(doc));
    NAV_CHECK(xmqGetParent(r) == dn);
    NAV_CHECK(xmqGetParent(dn) == NULL);
    NAV_CHECK(xmqPrevSibling(r) == c);
    NAV_CHECK(xmqGetNodeType(r) == XMQ_NODE_ELEMENT);
    NAV_CHECK(!strcmp(xmqGetName(r), "r"));
    NAV_CHECK(!strcmp(xmqGetNamespaceUri(r), "urn:a"));
    NAV_CHECK(xmqGetNamespacePrefix(r) == NULL);
    NAV_CHECK(xmqGetLine(r) == 1);

    XMQAttr *a = xmqFirstAttr(r);
    NAV_CHECK(a && !strcmp(xmqGetAttrName(a), "x") && !strcmp(xmqGetAttrValue(a), "1"));
    NAV_CHECK(a && xmqGetAttrNamespaceUri(a) == NULL && xmqGetAttrOwner(a) == r);
    a = xmqNextAttr(a);
    NAV_CHECK(a && !strcmp(xmqGetAttrName(a), "y") && !strcmp(xmqGetAttrValue(a), "2"));
    NAV_CHECK(a && !strcmp(xmqGetAttrNamespaceUri(a), "urn:b") && !strcmp(xmqGetAttrNamespacePrefix(a), "b"));
    NAV_CHECK(xmqNextAttr(a) == NULL);
    NAV_CHECK(xmqGetAttr(r, "y") == a);
    NAV_CHECK(xmqGetAttr(r, "z") == NULL);

    XMQNode *t = xmqFirstChild(r);
    NAV_CHECK(xmqGetNodeType(t) == XMQ_NODE_TEXT && !strcmp(xmqGetContent(t), "T"));
    XMQNode *e = xmqNextSibling(t);
    NAV_CHECK(xmqGetNodeType(e) == XMQ_NODE_ELEMENT && !strcmp(xmqGetNamespacePrefix(e), "b"));
    NAV_CHECK(xmqFirstChild(e) == NULL && xmqFirstAttr(e) == NULL);
    XMQNode *cd = xmqNextSibling(e);
    // Cdata is merged into text when parsing.
    NAV_CHECK(xmqGetNodeType(cd) == XMQ_NODE_TEXT && !strcmp(xmqGetContent(cd), "C"));
    XMQNode *pi = xmqNextSibling(cd);
    NAV_CHECK(pi == xmqLastChild(r));
    NAV_CHECK(xmqGetNodeType(pi) == XMQ_NODE_PI && !strcmp(xmqGetName(pi), "p") && !strcmp(xmqGetContent(pi), "d"));
    NAV_CHECK(xmqNextSibling(pi) == NULL);
    NAV_CHECK(xmqGetNodeType(NULL) == XMQ_NODE_UNKNOWN && xmqFirstChild(NULL) == NULL);
    xmqFreeDoc(doc);
}

void test_expand_entities()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    const char *xml =
        "<!DOCTYPE r [<!ENTITY foo 'xyz'><!ENTITY el '<b>&foo;</b>'>]><r a='1&foo;2'>A&foo;B&el;</r>";
    bool ok = xmqParseBufferWithType(doc, xml, NULL, NULL, XMQ_CONTENT_XML, 0) == XMQ_OK;
    if (!ok)
    {
        printf("Could not parse xml!\n");
        all_ok_ = false;
        return;
    }
    // Before expansion the references contribute nothing.
    NAV_CHECK(xmqGetAttrValue(xmqFirstAttr(xmqGetRootNode(doc))) == NULL);
    NAV_CHECK(xmqExpandEntities(doc) == XMQ_OK);
    XMQNode *r = xmqGetRootNode(doc);
    NAV_CHECK(!strcmp(xmqGetAttrValue(xmqFirstAttr(r)), "1xyz2"));
    XMQNode *t = xmqFirstChild(r);
    NAV_CHECK(xmqGetNodeType(t) == XMQ_NODE_TEXT && !strcmp(xmqGetContent(t), "AxyzB"));
    XMQNode *b = xmqNextSibling(t);
    NAV_CHECK(xmqGetNodeType(b) == XMQ_NODE_ELEMENT && !strcmp(xmqGetName(b), "b") && !strcmp(xmqGetContent(b), "xyz"));
    NAV_CHECK(xmqNextSibling(b) == NULL);
    xmqFreeDoc(doc);

    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    xml = "<!DOCTYPE r [<!ENTITY a '&b;'><!ENTITY b '&a;'>]><r>&a;</r>";
    ok = xmqParseBufferWithType(doc, xml, NULL, NULL, XMQ_CONTENT_XML, 0) == XMQ_OK;
    NAV_CHECK(ok);
    NAV_CHECK(xmqExpandEntities(doc) == XMQ_ERROR_ENTITY_EXPANSION);
    NAV_CHECK(xmqDocError(doc) && strstr(xmqDocError(doc), "loop"));
    // The reference is kept.
    NAV_CHECK(xmqGetNodeType(xmqFirstChild(xmqGetRootNode(doc))) == XMQ_NODE_ENTITY_REF);
    xmqFreeDoc(doc);
}

// The generated XPath 3.1 parser builds the parse tree of library/lang/xpath31.ixml.
void test_xpath31_parser()
{
#ifndef XMQ_NO_XPATH31
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    Xp3SyntaxError err;
    NAV_CHECK(xp3_parse_expression(doc, "1 + 2", NULL, &err));
    XMQNode *root = xmqGetRootNode(doc);
    NAV_CHECK(root && !strcmp(xmqGetName(root), "XPath"));
    NAV_CHECK(!strcmp(xmqGetName(xmqFirstChild(root)), "Expr"));
    xmqFreeDoc(doc);

    // Only the part from start to stop is parsed.
    const char *expr = "for $x in 1 to 3 return $x, garbage(";
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    NAV_CHECK(xp3_parse_expression(doc, expr, expr + 26, &err));
    xmqFreeDoc(doc);

    // A syntax error tells where it is.
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    NAV_CHECK(!xp3_parse_expression(doc, "1 +\n  * ]", NULL, &err));
    NAV_CHECK(err.line == 2 && err.col == 5 && err.offset == 8 && err.message[0] != 0);
    xmqFreeDoc(doc);
#endif
}

#ifndef XMQ_NO_XPATH31
// Apply op to the decimals a and b (b is ignored by "neg") and compare the canonical result.
static void check_decimal(const char *a, const char *op, const char *b, const char *expected)
{
    Xp3Dec x, y, r;
    if (xp3_dec_parse(a, strlen(a), false, &x) != XP3_DEC_OK ||
        xp3_dec_parse(b, strlen(b), false, &y) != XP3_DEC_OK)
    {
        all_ok_ = false;
        printf("Decimal failed: cannot parse %s or %s\n", a, b);
        return;
    }
    Xp3DecStatus st = XP3_DEC_OK;
    if (!strcmp(op, "+")) st = xp3_dec_add(x, y, &r);
    else if (!strcmp(op, "-")) st = xp3_dec_sub(x, y, &r);
    else if (!strcmp(op, "*")) st = xp3_dec_mul(x, y, &r);
    else if (!strcmp(op, "div")) st = xp3_dec_div(x, y, &r);
    else if (!strcmp(op, "idiv")) st = xp3_dec_idiv(x, y, &r);
    else if (!strcmp(op, "mod")) st = xp3_dec_mod(x, y, &r);
    else if (!strcmp(op, "cmp"))
    {
        r = xp3_dec_from_int64(xp3_dec_cmp(x, y));
    }
    char got[XP3_DEC_STRING_SIZE];
    if (st == XP3_DEC_OVERFLOW) snprintf(got, sizeof(got), "OVERFLOW");
    else if (st == XP3_DEC_DIV_ZERO) snprintf(got, sizeof(got), "DIV_ZERO");
    else xp3_dec_to_string(r, got, sizeof(got));
    if (strcmp(got, expected))
    {
        all_ok_ = false;
        printf("Decimal failed: %s %s %s expected %s got %s\n", a, op, b, expected, got);
    }
}

static void check_decimal_double(double d, const char *expected)
{
    Xp3Dec r;
    char got[XP3_DEC_STRING_SIZE];
    if (xp3_dec_from_double(d, &r) != XP3_DEC_OK) snprintf(got, sizeof(got), "OVERFLOW");
    else xp3_dec_to_string(r, got, sizeof(got));
    if (strcmp(got, expected))
    {
        all_ok_ = false;
        printf("Decimal failed: from double %.17g expected %s got %s\n", d, expected, got);
    }
}
#endif

// The 128 bit decimals of XPath 3.1, the division results are those of Saxon-HE.
void test_xpath31_decimal()
{
#ifndef XMQ_NO_XPATH31
    check_decimal("0.1", "+", "0.2", "0.3");
    check_decimal("1.50", "+", "1.5", "3");
    check_decimal("-1", "+", "1", "0");
    check_decimal("0.001", "-", "1", "-0.999");
    check_decimal("1.5", "*", "1.5", "2.25");
    check_decimal("18446744073709551615", "+", "1", "18446744073709551616");
    check_decimal("99999999999999999999999999999999999999", "+", "1", "100000000000000000000000000000000000000");
    check_decimal("340282366920938463463374607431768211455", "+", "1", "OVERFLOW");
    check_decimal("10000000000000000000000000000000000000", "*", "100", "OVERFLOW");
    // Digits after the point are rounded away to make room.
    check_decimal("12345678901234567890.123456789012345678", "*", "10", "123456789012345678901.23456789012345678");
    check_decimal("1", "div", "3", "0.333333333333333333");
    check_decimal("2", "div", "3", "0.666666666666666667");
    check_decimal("-2", "div", "3", "-0.666666666666666667");
    check_decimal("1", "div", "0.3", "3.333333333333333333");
    check_decimal("1", "div", "30", "0.033333333333333333");
    check_decimal("1", "div", "524288", "0.000001907348632812");
    check_decimal("3", "div", "524288", "0.000005722045898437");
    check_decimal("12345678901234567890.5", "div", "7", "1763668414462081127.2142857142857142857");
    check_decimal("1.5", "div", "0.5", "3");
    check_decimal("1", "div", "0", "DIV_ZERO");
    check_decimal("10", "idiv", "3.3", "3");
    check_decimal("-7", "idiv", "2", "-3");
    check_decimal("10", "mod", "3.3", "0.1");
    check_decimal("-10", "mod", "3.3", "-0.1");
    check_decimal("1", "cmp", "1.000", "0");
    check_decimal("-2", "cmp", "-10", "1");
    check_decimal("0.1", "cmp", "0.09999999999999999999999999", "1");
    check_decimal_double(0.5, "0.5");
    check_decimal_double(-2.0, "-2");
    check_decimal_double(1e30, "1000000000000000019884624838656");
    check_decimal_double(0.1, "0.10000000000000000555111512312578270212");
    check_decimal_double(1e40, "OVERFLOW");

    int64_t i;
    Xp3Dec d = xp3_dec_from_int64(INT64_MIN);
    NAV_CHECK(xp3_dec_to_int64(d, &i) && i == INT64_MIN);
    NAV_CHECK(!xp3_dec_to_int64(xp3_dec_neg(d), &i));
    NAV_CHECK(xp3_dec_parse("1.5", 3, true, &d) == XP3_DEC_SYNTAX);
    NAV_CHECK(xp3_dec_parse("+.5", 3, false, &d) == XP3_DEC_OK);
    NAV_CHECK(xp3_dec_parse("-", 1, false, &d) == XP3_DEC_SYNTAX);
    Xp3Dec q;
    xp3_dec_parse("-2.5", 4, false, &d);
    NAV_CHECK(xp3_dec_quantize(d, 0, XP3_ROUND_HALF_EVEN, &q) == XP3_DEC_OK && xp3_dec_to_int64(q, &i) && i == -2);
    NAV_CHECK(xp3_dec_quantize(d, 0, XP3_ROUND_HALF_CEILING, &q) == XP3_DEC_OK && xp3_dec_to_int64(q, &i) && i == -2);
    NAV_CHECK(xp3_dec_quantize(d, 0, XP3_ROUND_FLOOR, &q) == XP3_DEC_OK && xp3_dec_to_int64(q, &i) && i == -3);
    xp3_dec_parse("1250", 4, false, &d);
    NAV_CHECK(xp3_dec_quantize(d, -2, XP3_ROUND_HALF_EVEN, &q) == XP3_DEC_OK && xp3_dec_to_int64(q, &i) && i == 1200);
#endif
}

#ifndef XMQ_NO_XPATH31
/* A small host of compiled XPath 3.1 expressions: the variables $n (the argument of my:fact),
   $m (a value that the test sets) and $lazy (evaluated when it is used), and the functions
   my:fact#1 (an expression that calls itself), my:fail#0, my:pos#0 and fn:current#0. */
typedef struct
{
    Xp3Ctx *ctx;
    Xp3Expr *fact, *lazy, *integer;
    const Xp3Value *n, *m, *lazy_value, *current;
    int num_lazy; // How many times $lazy was evaluated.
    const Xp3Expr *param[1];
    Xp3HostFunction functions[4];
} Xp3TestHost;

enum { XP3T_N, XP3T_M, XP3T_LAZY };
enum { XP3T_FACT, XP3T_FAIL, XP3T_POS, XP3T_CURRENT };

static bool xp3t_find_variable(void *data, const char *uri, const char *local, size_t *id)
{
    (void)data;
    if (uri) return false;
    if (!strcmp(local, "n")) *id = XP3T_N;
    else if (!strcmp(local, "m")) *id = XP3T_M;
    else if (!strcmp(local, "lazy")) *id = XP3T_LAZY;
    else return false;
    return true;
}

static const Xp3HostFunction *xp3t_find_function(void *data, const char *uri, const char *local, size_t arity)
{
    Xp3TestHost *h = (Xp3TestHost*)data;
    if (!uri) return NULL;
    if (!strcmp(uri, "my") && !strcmp(local, "fact") && arity == 1) return &h->functions[XP3T_FACT];
    if (!strcmp(uri, "my") && !strcmp(local, "fail") && arity == 0) return &h->functions[XP3T_FAIL];
    if (!strcmp(uri, "my") && !strcmp(local, "pos") && arity == 0) return &h->functions[XP3T_POS];
    if (strstr(uri, "xpath-functions") && !strcmp(local, "current") && arity == 0) return &h->functions[XP3T_CURRENT];
    return NULL;
}

static const Xp3Value *xp3t_variable(void *data, size_t id, Xp3Error *error)
{
    Xp3TestHost *h = (Xp3TestHost*)data;
    if (id == XP3T_N) return h->n;
    if (id == XP3T_M) return h->m;
    if (!h->lazy_value)
    {
        // Evaluated inside another evaluation, but the value is used by later ones too.
        h->num_lazy++;
        const Xp3Value *v = xp3_run(h->ctx, h->lazy, NULL, error);
        h->lazy_value = v ? xp3_value_keep(h->ctx, v, error) : NULL;
    }
    return h->lazy_value;
}

static const Xp3Value *xp3t_call(void *data, size_t id, const Xp3Value *const *args, size_t num_args,
                                 const Xp3ContextItem *context, Xp3Error *error)
{
    Xp3TestHost *h = (Xp3TestHost*)data;
    (void)num_args;
    if (id == XP3T_CURRENT) return h->current;
    if (id == XP3T_POS)
    {
        Xp3Value *v = xp3_value_new(h->ctx);
        xp3_value_add_integer(h->ctx, v, (int64_t)context->pos);
        xp3_value_add_integer(h->ctx, v, (int64_t)context->size);
        if (context->value) xp3_value_add_item(h->ctx, v, context->value, context->index);
        return v;
    }
    if (id == XP3T_FAIL)
    {
        // The evaluation that fails closes the scope.
        if (!xp3_scope_enter(h->ctx)) return NULL;
        snprintf(error->code, sizeof(error->code), "MYFA0001");
        snprintf(error->message, sizeof(error->message), "my failure");
        return NULL;
    }
    const Xp3Value *before = h->n;
    h->n = args[0];
    const Xp3Value *v = NULL;
    if (xp3_scope_enter(h->ctx)) v = xp3_scope_leave(h->ctx, xp3_run(h->ctx, h->fact, NULL, error), NULL);
    h->n = before;
    return v;
}

/** The items of the value as TYPE:TEXT, separated by spaces. */
static void xp3t_text(Xp3TestHost *h, const Xp3Value *v, char *buf, size_t size)
{
    buf[0] = 0;
    for (size_t i = 0; i < xp3_value_size(v); i++)
    {
        char *s = xp3_value_string(h->ctx, v, i, NULL);
        size_t n = strlen(buf);
        snprintf(buf + n, size - n, "%s%s:%s", i ? " " : "", xp3_value_type(v, i), s ? s : "");
        free(s);
    }
}

/** Run the expression on the first item of the value at (may be NULL), expected is the text of
    the value or ERROR code. */
static const Xp3Value *check_compiled(Xp3TestHost *h, const Xp3Settings *settings, const Xp3Value *at, const char *text,
                                      const char *expected)
{
    char got[512];
    Xp3Error error;
    const Xp3Value *v = NULL;
    Xp3Expr *e = xp3_compile(text, settings, &error);
    if (e)
    {
        Xp3ContextItem context = { at, 0, 1, 1 };
        // Twice, a compiled expression is not changed by an evaluation.
        v = xp3_run(h->ctx, e, &context, &error);
        if (v) v = xp3_run(h->ctx, e, &context, &error);
    }
    if (v) xp3t_text(h, v, got, sizeof(got));
    else snprintf(got, sizeof(got), "ERROR %s", error.code);
    if (strcmp(got, expected))
    {
        all_ok_ = false;
        printf("Compiled expression failed: %s\nexpected %s\ngot      %s %s\n", text, expected, got, v ? "" : error.message);
    }
    xp3_expr_free(e);
    return v;
}
#endif

// Compiled XPath 3.1 expressions with the variables and functions of a host.
void test_xpath31_compiled()
{
#ifndef XMQ_NO_XPATH31
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) assert(false);
    if (xmqParseBuffer(doc, "r { a=1 a=2 b { a=3 } }", NULL, NULL, 0) != XMQ_OK) assert(false);

    Xp3TestHost h;
    memset(&h, 0, sizeof(h));
    Xp3Names names = { &h, xp3t_find_variable, xp3t_find_function };
    Xp3Host host = { &h, xp3t_variable, xp3t_call, NULL, NULL, NULL };
    XmlXPathNamespace ns[] = { { "my", "my" } };
    Xp3Settings s;
    memset(&s, 0, sizeof(s));
    s.namespaces = ns;
    s.num_namespaces = 1;
    s.names = &names;
    s.base_uri = "http://one/";
    Xp3Settings two = s;
    two.base_uri = "http://two/";

    Xp3Error error;
    h.integer = xp3_compile_type("xs:integer", &s, &error);
    h.param[0] = h.integer;
    for (size_t i = 0; i < 4; i++) h.functions[i].id = i;
    h.functions[XP3T_FACT].param_types = h.param;
    h.functions[XP3T_FACT].result_type = h.integer;
    h.fact = xp3_compile("if ($n le 1) then 1 else $n * my:fact($n - 1)", &s, &error);
    h.lazy = xp3_compile("map{'x': [1, (2, 3)], 'f': function($i) { $i + 1 }}", &s, &error);
    NAV_CHECK(h.integer && h.fact && h.lazy);
    Xp3Ctx *c = h.ctx = xp3_ctx_new(&s, &host);
    Xp3Value *root = xp3_value_new(c);
    NAV_CHECK(xp3_value_add_node(c, root, xmqGetRootNode(doc)));
    h.current = root;

    // Functions of the host: calls, references, partial application, conversion and signature.
    check_compiled(&h, &s, root, "a/string()", "xs:string:1 xs:string:2");
    check_compiled(&h, &s, root, "my:fact(5)", "xs:integer:120");
    check_compiled(&h, &s, root, "a ! my:fact(.)", "xs:integer:1 xs:integer:2");
    check_compiled(&h, &s, NULL, "for-each(1 to 4, my:fact#1)", "xs:integer:1 xs:integer:2 xs:integer:6 xs:integer:24");
    check_compiled(&h, &s, NULL, "let $f := my:fact(?) return $f(4)", "xs:integer:24");
    check_compiled(&h, &s, NULL, "function-lookup(QName('my', 'fact'), 1)(3)", "xs:integer:6");
    check_compiled(&h, &s, NULL, "empty(function-lookup(QName('my', 'fact'), 2))", "xs:boolean:true");
    check_compiled(&h, &s, NULL, "my:fact#1 instance of function(xs:integer) as xs:integer", "xs:boolean:true");
    check_compiled(&h, &s, NULL, "my:fact#1 instance of function(xs:integer) as xs:string", "xs:boolean:false");
    check_compiled(&h, &s, NULL, "my:fact('a')", "ERROR XPTY0004");
    check_compiled(&h, &s, NULL, "my:fact(1, 2)", "ERROR XPST0017");
    check_compiled(&h, &s, NULL, "my:unknown()", "ERROR XPST0017");
    check_compiled(&h, &s, NULL, "1 + my:fail()", "ERROR MYFA0001");
    check_compiled(&h, &s, NULL, "my:fact(100000)", "ERROR XPDY0130");
    // The host sees the focus, and fn:current is the item that the evaluation began with.
    check_compiled(&h, &s, root, "a[2]/my:pos()[position() < 3]", "xs:integer:1 xs:integer:1");
    check_compiled(&h, &s, root, "(7, 8, 9)[2] ! my:pos()", "xs:integer:1 xs:integer:1 xs:integer:8");
    check_compiled(&h, &s, root, "my:pos#0()[1]", "xs:integer:1");
    check_compiled(&h, &s, root, "b/a/count(current()/a)", "xs:integer:2");

    // Variables of the host, $lazy is evaluated once although the evaluations that used it ended.
    check_compiled(&h, &s, NULL, "$lazy?x?2", "xs:integer:2 xs:integer:3");
    check_compiled(&h, &s, NULL, "$lazy?f(41)", "xs:integer:42");
    NAV_CHECK(h.num_lazy == 1);
    check_compiled(&h, &s, NULL, "$unknown", "ERROR XPST0008");
    Xp3Value *some = xp3_value_new(c);
    NAV_CHECK(xp3_value_add_boolean(c, some, true) && xp3_value_add_double(c, some, 1.5) && xp3_value_add_untyped(c, some, "7"));
    NAV_CHECK(xp3_value_add_string(c, some, "t") && xp3_value_add_item(c, some, root, 0));
    h.m = some;
    check_compiled(&h, &s, NULL, "$m[position() < 5], count($m[5]/a)",
                   "xs:boolean:true xs:double:1.5 xs:untypedAtomic:7 xs:string:t xs:integer:2");
    check_compiled(&h, &s, NULL, "$m[3] + 1", "xs:double:8");

    // A function made by one expression and called by another: it has kept the variables and
    // the base URI that it saw.
    h.n = some;
    Xp3Expr *make = xp3_compile("let $k := 10 return [function($x) { $x + $k + count($n) }, static-base-uri#0, concat('a', ?), "
                                "xs:int#1, function() { static-base-uri() }, my:fact#1]", &two, &error);
    h.m = xp3_run(c, make, NULL, &error);
    h.n = NULL;
    NAV_CHECK(h.m != NULL);
    check_compiled(&h, &s, NULL, "$m(1)(1), $m(2)(), $m(3)('b'), $m(4)('5'), $m(5)(), $m(6)(3), static-base-uri()",
                   "xs:integer:16 xs:anyURI:http://two/ xs:string:ab xs:int:5 xs:anyURI:http://two/ xs:integer:6 xs:anyURI:http://one/");

    // Values that outlive a scope. The array doubles 60 times, so it must be copied as the
    // shared structure that it is, and an array that nests deeply has no limit.
    NAV_CHECK(xp3_scope_enter(c) && xp3_scope_enter(c));
    const Xp3Value *v = check_compiled(&h, &s, NULL, "'in', xs:QName('my:q'), xs:hexBinary('01ff')",
                                       "xs:string:in xs:QName:my:q xs:hexBinary:01FF");
    v = xp3_scope_leave(c, v, &error);
    v = xp3_scope_leave(c, v, &error);
    char text[256];
    xp3t_text(&h, v, text, sizeof(text));
    NAV_CHECK(!strcmp(text, "xs:string:in xs:QName:my:q xs:hexBinary:01FF"));
    Xp3Expr *twice = xp3_compile("fold-left(1 to 60, [1], function($a, $i) { [$a, $a] })", &s, &error);
    Xp3Expr *deep = xp3_compile("fold-left(1 to 100000, map{}, function($a, $i) { map{'x': $a, 'i': $i} })", &s, &error);
    NAV_CHECK(xp3_scope_enter(c));
    h.m = xp3_scope_leave(c, xp3_run(c, twice, NULL, &error), &error);
    check_compiled(&h, &s, NULL, "array:size($m), array:size($m(2)(1)(2))", "xs:integer:2 xs:integer:2");
    NAV_CHECK(xp3_scope_enter(c));
    h.m = xp3_scope_leave(c, xp3_run(c, deep, NULL, &error), &error);
    check_compiled(&h, &s, NULL, "$m?i, $m?x?x?i", "xs:integer:100000 xs:integer:99998");

    // Maps share their entries: 100000 changes are fast, and a changed map that leaves a scope
    // neither copies nor changes the map that it was made from.
    Xp3Expr *big = xp3_compile("fold-left(1 to 100000, map{}, function($a, $i) { map:put($a, $i, [$i]) })", &s, &error);
    NAV_CHECK(xp3_scope_enter(c));
    const Xp3Value *old_map = h.m = xp3_scope_leave(c, xp3_run(c, big, NULL, &error), &error);
    check_compiled(&h, &s, NULL, "map:size($m), $m(1)(1), $m(100000)(1), map:keys($m)[position() = (1, 100000)]",
                   "xs:integer:100000 xs:integer:1 xs:integer:100000 xs:integer:1 xs:integer:100000");
    Xp3Expr *change = xp3_compile("map:remove(map:put(map:put($m, 'new', 'x'), 7, 'seven'), (1, 2))", &s, &error);
    NAV_CHECK(xp3_scope_enter(c) && xp3_scope_enter(c));
    v = xp3_scope_leave(c, xp3_run(c, change, NULL, &error), &error);
    h.m = xp3_scope_leave(c, v, &error);
    check_compiled(&h, &s, NULL, "map:size($m), $m(7), $m('new'), $m(8)(1), empty($m(1)), map:keys($m)[position() = (1, 5, last())]",
                   "xs:integer:99999 xs:string:seven xs:string:x xs:integer:8 xs:boolean:true xs:integer:3 xs:integer:7 xs:string:new");
    h.m = old_map;
    check_compiled(&h, &s, NULL, "map:size($m), $m(7)(1), $m(1)(1), empty($m('new'))",
                   "xs:integer:100000 xs:integer:7 xs:integer:1 xs:boolean:true");
    xp3_expr_free(change);
    xp3_expr_free(big);

    // The effective boolean value and the conversion to a type.
    bool b = true;
    Xp3Expr *e = xp3_compile("a = 4", &s, &error);
    Xp3ContextItem at = { root, 0, 1, 1 };
    NAV_CHECK(xp3_run_boolean(c, e, &at, &b, &error) && !b);
    NAV_CHECK(!xp3_run_boolean(c, e, NULL, &b, &error) && !strcmp(error.code, "XPDY0002"));
    xp3_expr_free(e);
    Xp3Expr *type = xp3_compile_type("xs:double+", &s, &error);
    Xp3Value *u = xp3_value_new(c);
    xp3_value_add_untyped(c, u, "7");
    v = xp3_value_convert(c, u, type, "value of the parameter $p", &error);
    NAV_CHECK(v && xp3_value_size(v) == 1 && !strcmp(xp3_value_type(v, 0), "xs:double"));
    v = xp3_value_convert(c, xp3_value_new(c), type, "value of the parameter $p", &error);
    NAV_CHECK(!v && !strcmp(error.code, "XPTY0004") && !strncmp(error.message, "the value of the parameter $p is ", 33));
    xp3_expr_free(type);
    NAV_CHECK(!xp3_compile_type("xs:integer and true()", &s, &error) && !strcmp(error.code, "XPST0003"));
    NAV_CHECK(!xp3_compile_type("xs:integer)", &s, &error) && error.line == 1 && error.col == 11);
    NAV_CHECK(!xp3_compile("1 +", &s, &error) && error.has_position);

    xp3_ctx_free(c);
    xp3_expr_free(twice);
    xp3_expr_free(deep);
    xp3_expr_free(make);
    xp3_expr_free(h.fact);
    xp3_expr_free(h.lazy);
    xp3_expr_free(h.integer);
    xmqFreeDoc(doc);
#endif
}

static long ok_, failed_, skipped_;

// Run a test function if FILTER selects it, and count it.
static void run_test(void (*test)(), const char *name)
{
    if (!test_selected(name))
    {
        skipped_++;
        return;
    }
    bool before = all_ok_;
    all_ok_ = true;
    test();
    if (all_ok_) ok_++;
    else failed_++;
    all_ok_ = all_ok_ && before;
}

int main(int argc, char **argv)
{
#define X(name) run_test(name, #name);
    TESTS
#undef X

    // The test scripts print the result with a number.
    if (!getenv("XMQ_TEST_COUNTS"))
    {
        if (all_ok_) printf("OK: testinternals\n");
        else printf("ERROR: testinternals\n");
    }
    test_write_counts(ok_, failed_, skipped_);
    return all_ok_ ? 0 : 1;
}
