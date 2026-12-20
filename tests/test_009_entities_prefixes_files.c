/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Test the functions that were declared in xmq.h long before they were implemented:
// xmqReplaceEntity, xmqReplaceEntityWithNode, xmqChangePrefix, xmqParseReader,
// xmqSetupPrintFile, xmqSetupPrintFileDescriptor and xmqTokenizeFileDescriptor.
// It runs in the test output directory and writes its files there.

#include<assert.h>
#include<fcntl.h>
#include<stdlib.h>
#include<string.h>
#include<unistd.h>
#include<xmq.h>
#include"test.h"

char *test = __FILE__;
bool all_ok = true;

static XMQDoc *parse(const char *xmq)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK ||
        xmqParseBufferWithType(doc, xmq, NULL, NULL, XMQ_CONTENT_XMQ, 0) != XMQ_OK)
    {
        printf("ERROR: %s could not parse %s\n%s", test, xmq, xmqDocError(doc));
        exit(1);
    }
    return doc;
}

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        printf("ERROR: %s %s\n", test, what);
        all_ok = false;
    }
}

/** The document as compact xmq, the caller frees it. */
static char *compact(XMQDoc *doc, XMQContentType format)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);
    xmqSetCompact(os, true);
    xmqSetFinalNewline(os, false);
    xmqSetOutputFormat(os, format);
    xmqSetRenderFormat(os, XMQ_RENDER_PLAIN);
    char *start = NULL, *stop = NULL;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    return start;
}

static void expect_doc(XMQDoc *doc, const char *expected, const char *what)
{
    char *s = compact(doc, XMQ_CONTENT_XMQ);
    if (!expectString(test, s, expected))
    {
        printf("ERROR: %s in %s\n", test, what);
        all_ok = false;
    }
    free(s);
}

static char *read_all(const char *file)
{
    FILE *f = fopen(file, "rb");
    if (!f) return NULL;
    char *buf = (char*)malloc(65536);
    size_t n = fread(buf, 1, 65535, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

void test_replace_entity()
{
    // In content, in a compound value and in an attribute value, merged with the texts.
    XMQDoc *doc = parse("r { a = &x; b = ('one ' &x; ' two') c(t = ('1' &x; '2')) d = &y; }");
    int n = xmqReplaceEntity(doc, "x", "Q");
    check(n == 3, "xmqReplaceEntity did not replace 3 references");
    expect_doc(doc, "r{a=Q b='one Q two'c(t=1Q2)d=&y;}", "xmqReplaceEntity");
    check(xmqReplaceEntity(doc, "x", "Q") == 0, "a second xmqReplaceEntity replaced something");
    // NULL replaces with nothing.
    check(xmqReplaceEntity(doc, "y", NULL) == 1, "xmqReplaceEntity with NULL did not replace 1");
    expect_doc(doc, "r{a=Q b='one Q two'c(t=1Q2)d=''}", "xmqReplaceEntity NULL");
    xmqFreeDoc(doc);
}

void test_replace_entity_with_node()
{
    XMQDoc *part = parse("p = part");
    XMQDoc *doc = parse("r { s1 { &w; } s2 { &w; } }");
    int n = xmqReplaceEntityWithNode(doc, "w", part, xmqGetRootNode(part));
    check(n == 2, "xmqReplaceEntityWithNode did not replace 2 references");
    // Both get a copy, the part is not moved.
    expect_doc(doc, "r{s1{p=part}s2{p=part}}", "xmqReplaceEntityWithNode");
    expect_doc(part, "p=part", "the inserted node is unchanged");
    xmqFreeDoc(doc);
    xmqFreeDoc(part);
}

/** Change a prefix and return the chosen prefix, or the status as a string. */
static char *change(XMQDoc *doc, XMQNode *node, const char *uri, const char *old_prefix, const char *new_prefix)
{
    char *prefix = NULL;
    XMQStatus status = xmqChangePrefix(doc, node, uri, old_prefix, new_prefix, &prefix);
    if (status != XMQ_OK)
    {
        char *s = (char*)malloc(32);
        snprintf(s, 32, "status %d", status);
        return s;
    }
    return prefix;
}

static void expect_change(XMQDoc *doc, XMQNode *node, const char *uri, const char *old_prefix,
                          const char *new_prefix, const char *expected, const char *what)
{
    char *got = change(doc, node, uri, old_prefix, new_prefix);
    if (!expectString(test, got, expected))
    {
        printf("ERROR: %s in %s\n", test, what);
        all_ok = false;
    }
    free(got);
}

void test_change_prefix()
{
    // ns1 and ns2 are generated, as in examples/c/generated_prefixes.
    XMQDoc *doc = NULL;
    check(xmqNewDoc(&doc) == XMQ_OK, "xmqNewDoc failed");
    XMQNode *box = NULL;
    xmqAddRootElement(doc, "box", NS_HERE("urn:blue"), &box);
    xmqAddKeyValue(doc, box, "flower", "many", NS_ANCESTOR("urn:soft"), NULL);
    xmqAddKeyValue(doc, box, "soft", "petal", NS_ANCESTOR("urn:bar"), NULL);
    expect_doc(doc, "box(xmlns=urn:blue xmlns:ns1=urn:soft xmlns:ns2=urn:bar){ns1:flower=many ns2:soft=petal}", "generated");

    expect_change(doc, box, "urn:soft", "ns1", "soft", "soft", "a free prefix");
    expect_change(doc, box, "urn:bar", "ns2", "soft", "soft1", "a taken prefix gets a counter");
    expect_change(doc, box, "urn:bar", "soft1", "soft", "soft1", "its own prefix plus counter again");
    expect_change(doc, box, "urn:bar", "soft1", "xml", "xml1", "xml is reserved");
    expect_change(doc, box, "urn:bar", "xml1", "bar", "bar", "back to a free prefix");
    expect_change(doc, box, "urn:soft", "soft", "soft", "soft", "the same prefix");
    expect_doc(doc, "box(xmlns=urn:blue xmlns:soft=urn:soft xmlns:bar=urn:bar){soft:flower=many bar:soft=petal}", "renamed");

    // The default namespace gets a prefix.
    expect_change(doc, box, "urn:blue", XMQ_NO_PREFIX, "blue", "blue", "the default gets a prefix");
    expect_doc(doc, "blue:box(xmlns:blue=urn:blue xmlns:soft=urn:soft xmlns:bar=urn:bar){soft:flower=many bar:soft=petal}", "default renamed");
    // And back: the default namespace is free again.
    expect_change(doc, box, "urn:blue", "blue", "", "", "back to the default");
    expect_doc(doc, "box(xmlns=urn:blue xmlns:soft=urn:soft xmlns:bar=urn:bar){soft:flower=many bar:soft=petal}", "default again");
    // The default is taken now.
    expect_change(doc, box, "urn:soft", "soft", XMQ_NO_PREFIX, "status 33", "the default is taken");

    // Errors.
    expect_change(doc, box, "urn:nope", "soft", "x", "status 66", "no such namespace");
    expect_change(doc, box, "urn:soft", "ns1", "x", "status 66", "no such prefix");
    xmqFreeDoc(doc);

    // A declaration below that uses the requested prefix makes it taken.
    doc = parse("a(xmlns:p=urn:p){p:b { c(xmlns:q=urn:q) { q:d = 1 } } }");
    XMQNode *a = xmqGetRootNode(doc);
    expect_change(doc, a, "urn:p", "p", "q", "q1", "a prefix declared below is taken");
    expect_doc(doc, "a(xmlns:q1=urn:p){q1:b{c(xmlns:q=urn:q){q:d=1}}}", "declared below");
    xmqFreeDoc(doc);

    // An attribute cannot be in the default namespace, an element in no namespace would be
    // pulled into it.
    doc = parse("a(xmlns:p=urn:p p:t=1){p:b=2}");
    expect_change(doc, xmqGetRootNode(doc), "urn:p", "p", NULL, "status 33", "an attribute uses the namespace");
    xmqFreeDoc(doc);
    doc = parse("p:a(xmlns:p=urn:p){b=2}");
    expect_change(doc, xmqGetRootNode(doc), "urn:p", "p", NULL, "status 33", "an element in no namespace");
    xmqFreeDoc(doc);
    doc = parse("p:a(xmlns:p=urn:p){p:b=2}");
    expect_change(doc, xmqGetRootNode(doc), "urn:p", "p", NULL, "", "the default is free");
    expect_doc(doc, "a(xmlns=urn:p){b=2}", "to the default");
    xmqFreeDoc(doc);
}

struct StringReader
{
    const char *text;
    size_t pos;
};

/** A reader that gives at most 3 bytes at a time. */
static size_t read_string(void *reader_state, char *start, char *stop)
{
    struct StringReader *sr = (struct StringReader*)reader_state;
    size_t left = strlen(sr->text) - sr->pos;
    size_t n = left < 3 ? left : 3;
    if (n > (size_t)(stop - start)) n = stop - start;
    memcpy(start, sr->text + sr->pos, n);
    sr->pos += n;
    return n;
}

void test_parse_reader()
{
    struct StringReader sr = { "car { model = 'Volvo 240' wheels = 4 }", 0 };
    XMQReader reader = { &sr, read_string };
    XMQDoc *doc = NULL;
    check(xmqNewDoc(&doc) == XMQ_OK, "xmqNewDoc failed");
    check(xmqParseReader(doc, &reader, NULL, 0) == XMQ_OK, "xmqParseReader failed");
    expect_doc(doc, "car{model='Volvo 240'wheels=4}", "xmqParseReader");
    xmqFreeDoc(doc);

    struct StringReader bad = { "car {", 0 };
    reader.reader_state = &bad;
    check(xmqNewDoc(&doc) == XMQ_OK, "xmqNewDoc failed");
    check(xmqParseReader(doc, &reader, NULL, 0) == XMQ_ERROR_BODY_NOT_CLOSED, "xmqParseReader of a broken text succeeded");
    check(xmqDocError(doc) != NULL, "xmqParseReader of a broken text has no error");
    xmqFreeDoc(doc);

    // An implicit root.
    struct StringReader two = { "a = 1 b = 2", 0 };
    reader.reader_state = &two;
    check(xmqNewDoc(&doc) == XMQ_OK, "xmqNewDoc failed");
    check(xmqParseReader(doc, &reader, "r", 0) == XMQ_OK, "xmqParseReader with an implicit root failed");
    expect_doc(doc, "r{a=1 b=2}", "xmqParseReader implicit root");
    xmqFreeDoc(doc);
}

void test_print_file()
{
    XMQDoc *doc = parse("car { model = Volvo }");
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);
    xmqSetCompact(os, true);
    xmqSetFinalNewline(os, false);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetupPrintFile(os, "test_009_print.out");
    xmqPrint(doc, os);
    char *s = read_all("test_009_print.out");
    all_ok &= expectString(test, s, "car{model=Volvo}");
    free(s);

    // The xml printer writes through the writer too, and each print replaces the file.
    // The xml declaration is only printed when asked for with xmqSetAddDecl.
    xmqSetOutputFormat(os, XMQ_CONTENT_XML);
    xmqPrint(doc, os);
    s = read_all("test_009_print.out");
    all_ok &= expectString(test, s, "<car><model>Volvo</model></car>\n");
    free(s);
    xmqSetAddDecl(os, true);
    xmqPrint(doc, os);
    s = read_all("test_009_print.out");
    all_ok &= expectString(test, s, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<car><model>Volvo</model></car>\n");
    free(s);
    xmqSetAddDecl(os, false);

    // A file that cannot be written.
    xmqSetupPrintFile(os, "no_such_dir/test_009_print.out");
    int saved = dup(2);
    int null = open("/dev/null", O_WRONLY);
    dup2(null, 2);
    xmqPrint(doc, os);
    dup2(saved, 2);
    close(null);
    close(saved);
    check(xmqDocErrno(doc) == XMQ_ERROR_CANNOT_WRITE_FILE, "an unwritable file did not set XMQ_ERROR_CANNOT_WRITE_FILE");
    xmqFreeOutputSettings(os);

    // A file descriptor, which is not closed.
    int fd = open("test_009_fd.out", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);
    xmqSetCompact(os, true);
    xmqSetFinalNewline(os, false);
    xmqSetOutputFormat(os, XMQ_CONTENT_XMQ);
    xmqSetupPrintFileDescriptor(os, fd);
    xmqPrint(doc, os);
    xmqPrint(doc, os);
    check(write(fd, "!", 1) == 1, "the file descriptor was closed");
    close(fd);
    xmqFreeOutputSettings(os);
    s = read_all("test_009_fd.out");
    all_ok &= expectString(test, s, "car{model=Volvo}car{model=Volvo}!");
    free(s);
    xmqFreeDoc(doc);
}

/** Tokenize with colors as plain text to memory, from a file or a file descriptor. */
static char *tokenize(const char *file, bool use_fd, bool *ok)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) assert(false);
    xmqSetRenderFormat(os, XMQ_RENDER_TERMINAL);
    xmqSetColorMode(os, XMQ_BG_DARK);
    xmqSetupDefaultColors(os);
    char *start = NULL, *stop = NULL;
    xmqSetupPrintMemory(os, &start, &stop);
    XMQParseCallbacks *cb = NULL;
    if (xmqNewParseCallbacks(&cb) != XMQ_OK) assert(false);
    xmqSetupParseCallbacksColorizeTokens(cb, XMQ_RENDER_TERMINAL);
    XMQParseState *state = NULL;
    if (xmqNewParseState(cb, os, &state) != XMQ_OK) assert(false);
    if (use_fd)
    {
        int fd = open(file, O_RDONLY);
        *ok = xmqTokenizeFileDescriptor(state, fd);
        close(fd);
    }
    else
    {
        *ok = xmqTokenizeFile(state, file);
    }
    xmqFreeParseState(state);
    xmqFreeParseCallbacks(cb);
    xmqFreeOutputSettings(os);
    return start;
}

void test_tokenize_fd()
{
    FILE *f = fopen("test_009_tokens.xmq", "wb");
    fputs("car { model = Volvo // fast\n wheels = 4 }\n", f);
    fclose(f);
    bool ok_file = false, ok_fd = false;
    char *a = tokenize("test_009_tokens.xmq", false, &ok_file);
    char *b = tokenize("test_009_tokens.xmq", true, &ok_fd);
    check(ok_file && ok_fd, "tokenize failed");
    check(a != NULL && b != NULL && !strcmp(a, b), "xmqTokenizeFileDescriptor differs from xmqTokenizeFile");
    check(a != NULL && strstr(a, "Volvo") != NULL, "the tokens are missing");
    free(a);
    free(b);
}

int main(int argc, char **argv)
{
    test_replace_entity();
    test_replace_entity_with_node();
    test_change_prefix();
    test_parse_reader();
    test_print_file();
    test_tokenize_fd();
    if (!all_ok) return 1;
    return 0;
}
