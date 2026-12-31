/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// xmqSelect3: XPath 3.1 with parameters, namespaces, permissions..., the items of an XMQSequence, the document
// made from it, and the errors. The expressions themselves are tested by the QT3 suite and the select3 tests.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmq.h"

static int errors = 0;

static void check(const char *name, bool ok)
{
    if (ok) return;
    printf("ERROR: %s\n", name);
    errors++;
}

static bool same(const char *a, const char *b)
{
    return a && b ? !strcmp(a, b) : a == b;
}

static XMQDoc *parse(const char *s)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    check(s, xmqParseBufferWithType(doc, s, NULL, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) == XMQ_OK);
    return doc;
}

/** The document as compact xmq, free it. */
static char *print(XMQDoc *doc)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) return NULL;
    char *start = NULL, *stop = NULL;
    xmqSetCompact(os, true);
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    // Without the newline at the end.
    size_t n = start ? strlen(start) : 0;
    if (n > 0 && start[n-1] == '\n') start[n-1] = 0;
    return start;
}

/** The items as KIND TYPE STRING, separated by |, or the code of the error. */
static void expect(XMQDoc *doc, const char *xpath, XMQXPath3 *xp, const char *expected)
{
    static const char *kinds[] = { "none", "node", "atomic", "map", "array", "function" };
    char got[4096] = "";
    XMQSequence *seq = NULL;
    XMQStatus rc = xmqSelect3(doc, xpath, xp, &seq);
    if (rc == XMQ_OK)
    {
        for (size_t i = 0; i < xmqSequenceCount(seq); i++)
        {
            size_t n = strlen(got);
            const char *s = xmqSequenceString(seq, i);
            snprintf(got + n, sizeof(got) - n, "%s%s %s %s", i ? "|" : "", kinds[xmqSequenceKind(seq, i)], xmqSequenceType(seq, i), s ? s : "-");
        }
    }
    else
    {
        const char *code = xmqSequenceErrorCode(seq);
        snprintf(got, sizeof(got), "%d %s", (int)rc, code ? code : "none");
        check("the status of a failed sequence", xmqSequenceStatus(seq) == rc && xmqSequenceError(seq) && xmqSequenceCount(seq) == 0);
    }
    if (strcmp(got, expected))
    {
        printf("ERROR: %s\n  expected: %s\n  got:      %s\n", xpath, expected, got);
        errors++;
    }
    xmqFreeSequence(seq);
}

/** The document of the sequence as compact xmq, or the message when it cannot be made. */
static void expect_doc(XMQDoc *doc, const char *xpath, const char *expected)
{
    XMQSequence *seq = NULL;
    XMQDoc *out = NULL;
    check(xpath, xmqSelect3(doc, xpath, NULL, &seq) == XMQ_OK);
    XMQStatus rc = xmqSequenceToDoc(seq, &out);
    check("the document and the status", (rc == XMQ_OK) == (out != NULL) && (rc == XMQ_OK || rc == XMQ_ERROR_XPATH));
    char *text = out ? print(out) : NULL;
    const char *got = out ? text : xmqSequenceError(seq);
    if (!same(got, expected))
    {
        printf("ERROR: the document of %s\n  expected: %s\n  got:      %s\n", xpath, expected, got ? got : "NULL");
        errors++;
    }
    free(text);
    xmqFreeSequence(seq);
    xmqFreeDoc(out);
}

static void test_settings(XMQDoc *doc)
{
    XMQXPath3 *xp = NULL;
    check("new null", xmqNewXPath3(NULL) == XMQ_ERROR_BAD_VALUE);
    check("new", xmqNewXPath3(&xp) == XMQ_OK && xp);

    // Namespaces, with the compiled expression dropped when a uri changes.
    expect(doc, "count(//p:e)", xp, "65 XPST0081");
    check("namespace", xmqAddXPath3Namespace(xp, "p", "urn:p") == XMQ_OK);
    expect(doc, "count(//p:e)", xp, "atomic xs:integer 1");
    check("another uri", xmqAddXPath3Namespace(xp, "p", "urn:q") == XMQ_OK);
    expect(doc, "count(//p:e)", xp, "atomic xs:integer 0");
    check("a second prefix", xmqAddXPath3Namespace(xp, "q", "urn:p") == XMQ_OK);
    expect(doc, "count(//p:e), count(//q:e)", xp, "atomic xs:integer 0|atomic xs:integer 1");
    check("a bad namespace", xmqAddXPath3Namespace(xp, "", "urn:p") == XMQ_ERROR_BAD_VALUE && xmqAddXPath3Namespace(xp, "r", NULL) == XMQ_ERROR_BAD_VALUE &&
          xmqAddXPath3Namespace(NULL, "p", "urn:p") == XMQ_ERROR_BAD_VALUE);

    // Parameters.
    expect(doc, "$n + 1", xp, "65 XPST0008");
    check("an xpath", xmqSetXPath3Param(xp, "n", "1 + 1", true) == XMQ_OK);
    expect(doc, "$n + 1", xp, "atomic xs:integer 3");
    check("another value", xmqSetXPath3Param(xp, "n", "10", true) == XMQ_OK);
    expect(doc, "$n + 1", xp, "atomic xs:integer 11");
    check("a string", xmqSetXPath3Param(xp, "n", "it's \"1\" + 1", false) == XMQ_OK);
    expect(doc, "$n", xp, "atomic xs:string it's \"1\" + 1");
    check("in a namespace", xmqSetXPath3Param(xp, "{urn:p}n", "p", false) == XMQ_OK);
    expect(doc, "$n = $q:n, $q:n", xp, "atomic xs:boolean false|atomic xs:string p");
    check("sees no other", xmqSetXPath3Param(xp, "m", "$n", true) == XMQ_OK);
    expect(doc, "1", xp, "65 XPST0008");
    check("replaced", xmqSetXPath3Param(xp, "m", "()", true) == XMQ_OK);
    const char *bad[] = { "", "a b", "p:n", "{urn:p", "{urn:p}", "$n" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) check(bad[i], xmqSetXPath3Param(xp, bad[i], "1", false) == XMQ_ERROR_BAD_VALUE);
    check("null param", xmqSetXPath3Param(xp, NULL, "1", false) == XMQ_ERROR_BAD_VALUE && xmqSetXPath3Param(xp, "a", NULL, true) == XMQ_ERROR_BAD_VALUE &&
          xmqSetXPath3ParamDoc(xp, "a", NULL) == XMQ_ERROR_BAD_VALUE);

    // A document as a parameter.
    XMQDoc *other = parse("<o><i>x</i></o>");
    check("a document", xmqSetXPath3ParamDoc(xp, "d", other) == XMQ_OK);
    expect(doc, "$d//i, doc('xmq-param:d') is $d", xp, "node node() x|atomic xs:boolean true");
    XMQSequence *seq = NULL;
    check("select in it", xmqSelect3(doc, "$d/o", xp, &seq) == XMQ_OK && same(xmqGetName(xmqSequenceNode(seq, 0)), "o"));
    xmqFreeSequence(seq);
    check("no document", xmqSetXPath3Param(xp, "d", "5", true) == XMQ_OK);
    expect(doc, "$d", xp, "atomic xs:integer 5");

    // The other settings.
    expect(doc, "count(//e), 'a' = 'A', static-base-uri()", xp, "atomic xs:integer 0|atomic xs:boolean false");
    check("element namespace", xmqSetXPath3ElementNamespace(xp, "urn:p") == XMQ_OK);
    check("collation", xmqSetXPath3Collation(xp, "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive") == XMQ_OK);
    check("base uri", xmqSetXPath3BaseUri(xp, "file:///x/y") == XMQ_OK);
    expect(doc, "count(//e), 'a' = 'A', static-base-uri()", xp, "atomic xs:integer 1|atomic xs:boolean true|atomic xs:anyURI file:///x/y");
    check("reset", xmqSetXPath3ElementNamespace(xp, NULL) == XMQ_OK && xmqSetXPath3Collation(xp, NULL) == XMQ_OK && xmqSetXPath3BaseUri(xp, NULL) == XMQ_OK);
    expect(doc, "count(//e), 'a' = 'A', static-base-uri()", xp, "atomic xs:integer 0|atomic xs:boolean false");
    check("null settings", xmqSetXPath3ElementNamespace(NULL, "a") == XMQ_ERROR_BAD_VALUE && xmqSetXPath3Collation(NULL, "a") == XMQ_ERROR_BAD_VALUE &&
          xmqSetXPath3BaseUri(NULL, "a") == XMQ_ERROR_BAD_VALUE && xmqSetXPath3Permissions(NULL, NULL) == XMQ_ERROR_BAD_VALUE);

    // More expressions than are kept.
    for (int round = 0; round < 2; round++)
    {
        for (int i = 0; i < 150; i++)
        {
            char xpath[64], expected[64];
            snprintf(xpath, sizeof(xpath), "$n, %d + 1", i);
            snprintf(expected, sizeof(expected), "atomic xs:string %d|atomic xs:integer %d", round, i + 1);
            if (i == 0) xmqSetXPath3Param(xp, "n", round ? "1" : "0", false);
            expect(doc, xpath, xp, expected);
        }
    }
    xmqFreeXPath3(xp);
    xmqFreeXPath3(NULL);
    xmqFreeDoc(other);
}

static void test_permissions(XMQDoc *doc)
{
    FILE *f = fopen("test_017_select3.txt", "wb");
    if (!f)
    {
        check("cannot write test_017_select3.txt", false);
        return;
    }
    fputs("hello", f);
    fclose(f);
    XMQPermissions *p = NULL;
    XMQXPath3 *xp = NULL;
    check("new", xmqNewPermissions(&p) == XMQ_OK && xmqNewXPath3(&xp) == XMQ_OK);
    const char *read = "unparsed-text('test_017_select3.txt')";
    expect(doc, read, NULL, "65 FOUT1170");
    expect(doc, read, xp, "65 FOUT1170");
    check("permit", xmqPermitReading(p, ".") == XMQ_OK && xmqSetXPath3Permissions(xp, p) == XMQ_OK);
    xmqFreePermissions(p);
    expect(doc, read, xp, "atomic xs:string hello");
    check("permit nothing", xmqSetXPath3Permissions(xp, NULL) == XMQ_OK);
    expect(doc, read, xp, "65 FOUT1170");
    xmqFreeXPath3(xp);
}

static void test_items(XMQDoc *doc)
{
    expect(doc, "//b, 1.5, 'x', true(), xs:date('2020-01-02'), map{'a':1}, [1,2], abs#1, //@k", NULL,
           "node node() 1|node node() 22|atomic xs:decimal 1.5|atomic xs:string x|atomic xs:boolean true|atomic xs:date 2020-01-02|"
           "map map(*) -|array array(*) -|function function(*) function Q{http://www.w3.org/2005/xpath-functions}abs#1|node node() v");
    expect(doc, "()", NULL, "");

    XMQSequence *seq = NULL;
    check("select", xmqSelect3(doc, "'-12', ' 7 ', '010', '9223372036854775808', '1.5', 'x', '', //b[2], 1e3, map{}, '-INF', 'NaN', '0x10', 'true', 0, '1e', '.', '1e999'", NULL, &seq) == XMQ_OK);
    static const struct { XMQStatus as_long; int64_t l; XMQStatus as_double; double d; XMQStatus as_bool; bool b; } want[] =
    {
        { XMQ_OK, -12, XMQ_OK, -12, XMQ_ERROR_DECODING, false },
        { XMQ_OK, 7, XMQ_OK, 7, XMQ_ERROR_DECODING, false },
        { XMQ_OK, 10, XMQ_OK, 10, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_BAD_RANGE, 0, XMQ_OK, 9223372036854775808.0, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_OK, 1.5, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, false },
        { XMQ_OK, 22, XMQ_OK, 22, XMQ_ERROR_DECODING, false },
        { XMQ_OK, 1000, XMQ_OK, 1000, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_OK, -INFINITY, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_OK, NAN, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, 0, XMQ_OK, true },
        { XMQ_OK, 0, XMQ_OK, 0, XMQ_OK, false },
        { XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, 0, XMQ_ERROR_DECODING, false },
        { XMQ_ERROR_DECODING, 0, XMQ_OK, INFINITY, XMQ_ERROR_DECODING, false },
    };
    size_t num = sizeof(want) / sizeof(want[0]);
    check("count", xmqSequenceCount(seq) == num);
    for (size_t i = 0; i < num; i++)
    {
        // A value that is not decoded is not changed.
        int64_t l = 0;
        double d = 0;
        bool b = false;
        bool ok = xmqSequenceLong(seq, i, &l) == want[i].as_long && l == want[i].l && xmqSequenceDouble(seq, i, &d) == want[i].as_double &&
            (isnan(want[i].d) ? isnan(d) : d == want[i].d) && xmqSequenceBool(seq, i, &b) == want[i].as_bool && b == want[i].b;
        if (!ok) printf("ERROR: item %zu %s is %lld %g %d\n", i, xmqSequenceString(seq, i), (long long)l, d, b);
        errors += !ok;
    }
    int64_t l = 4;
    check("no such item", xmqSequenceLong(seq, num, &l) == XMQ_ERROR_NOT_FOUND && l == 4 && !xmqSequenceString(seq, num) && !xmqSequenceType(seq, num) &&
          !xmqSequenceNode(seq, num) && xmqSequenceKind(seq, num) == XMQ_ITEM_NONE);
    check("null", xmqSequenceLong(NULL, 0, &l) == XMQ_ERROR_BAD_VALUE && xmqSequenceLong(seq, 0, NULL) == XMQ_ERROR_BAD_VALUE &&
          xmqSequenceStatus(NULL) == XMQ_ERROR_OOM && !xmqSequenceError(NULL) && !xmqSequenceErrorCode(NULL) && xmqSequenceCount(NULL) == 0);
    check("no error", xmqSequenceStatus(seq) == XMQ_OK && !xmqSequenceError(seq) && !xmqSequenceErrorCode(seq));
    xmqFreeSequence(seq);
    xmqFreeSequence(NULL);

    // The nodes of the document are the same nodes, a map has an element.
    XMQSequence *b = NULL;
    check("nodes", xmqSelect3(doc, "//b[1], map{'k':(1,2)}, 5, map{'f':abs#1}", NULL, &seq) == XMQ_OK);
    XMQNode *first = xmqSequenceNode(seq, 0), *map = xmqSequenceNode(seq, 1);
    check("the names", same(xmqGetName(first), "b") && same(xmqGetName(map), "_") && !xmqSequenceNode(seq, 2) && !xmqSequenceNode(seq, 3));
    check("relative", xmqSelect3Rel(doc, "following-sibling::b/string(), . is /r/b[1]", first, NULL, &b) == XMQ_OK &&
          same(xmqSequenceString(b, 0), "22") && same(xmqSequenceString(b, 1), "true"));
    xmqFreeSequence(b);
    check("relative to a map", xmqSelect3Rel(doc, "count(k/*)", map, NULL, &b) == XMQ_OK && same(xmqSequenceString(b, 0), "2"));
    xmqFreeSequence(b);
    xmqFreeSequence(seq);

    // The nodes that an expression makes live as long as the sequence, also those of a transform.
    XMQXPath3 *xp = NULL;
    check("new", xmqNewXPath3(&xp) == XMQ_OK);
    check("made", xmqSelect3(doc, "parse-xml('<m>made</m>')/m, transform(map{'source-node':., 'stylesheet-text':\"<xsl:stylesheet version='3.0' "
                             "xmlns:xsl='http://www.w3.org/1999/XSL/Transform'><xsl:template match='/'><t><xsl:value-of select='//b'/></t></xsl:template>"
                             "</xsl:stylesheet>\"})?output/t", xp, &seq) == XMQ_OK);
    xmqFreeXPath3(xp);
    check("made nodes", same(xmqSequenceString(seq, 0), "made") && same(xmqGetName(xmqSequenceNode(seq, 1)), "t") && same(xmqSequenceString(seq, 1), "1 22"));
    xmqFreeSequence(seq);
}

static void test_to_doc(XMQDoc *doc)
{
    expect_doc(doc, "//b", "b=1 b=22");
    expect_doc(doc, "//@k, 1, 2, //b[1], 3", "k=v'1 2'b=1'3'");
    expect_doc(doc, "map{'a':1}", "_{a=1}");
    // A node after a selected ancestor is moved out of it, but not one before it.
    expect_doc(doc, "//d | //d/c", "d{x=2}c=3");
    expect_doc(doc, "//c, //d", "c=3 d{x=2 c=3}");
    expect_doc(doc, "//d, //d", "d{x=2 c=3}d{x=2 c=3}");
    expect_doc(doc, "//d, //c, //d", "d{x=2}c=3 d{x=2 c=3}");
    expect_doc(doc, "1, abs#1", "XPath error : SENR0001 a function cannot be put in a document");
    char *text = print(doc);
    check("the document is not changed", text && strstr(text, "d{x=2 c=3}"));
    free(text);

    XMQSequence *seq = NULL;
    XMQDoc *out = NULL;
    check("a function in a map", xmqSelect3(doc, "map{'f':abs#1}", NULL, &seq) == XMQ_OK && xmqSequenceToDoc(seq, &out) == XMQ_ERROR_XPATH && !out &&
          same(xmqSequenceErrorCode(seq), "SERE0021"));
    check("null", xmqSequenceToDoc(seq, NULL) == XMQ_ERROR_BAD_VALUE && xmqSequenceToDoc(NULL, &out) == XMQ_ERROR_BAD_VALUE);
    xmqFreeSequence(seq);
}

static void test_errors(XMQDoc *doc)
{
    XMQSequence *seq = NULL;
    check("null", xmqSelect3(NULL, "1", NULL, &seq) == XMQ_ERROR_BAD_VALUE && xmqSelect3(doc, NULL, NULL, &seq) == XMQ_ERROR_BAD_VALUE && !seq &&
          xmqSelect3(doc, "1", NULL, NULL) == XMQ_ERROR_BAD_VALUE);
    expect(doc, "1 + 'a'", NULL, "65 XPTY0004");
    expect(doc, "error(QName('urn:e', 'e:mine'), 'text')", NULL, "65 e:mine");
    expect(doc, "load-xquery-module('urn:m')", NULL, "65 none");
    check("syntax", xmqSelect3(doc, "1 +\n  2 +* 3 )", NULL, &seq) == XMQ_ERROR_XPATH);
    const char *error = xmqSequenceError(seq);
    check("the message has the line", error && !strncmp(error, "XPath error : XPST0003 ", 23) && strstr(error, "\n  2 +* 3 )\n") && error[strlen(error)-1] == '^');
    int64_t l = 0;
    XMQDoc *out = NULL;
    check("a failed sequence", xmqSequenceLong(seq, 0, &l) == XMQ_ERROR_XPATH && xmqSequenceToDoc(seq, &out) == XMQ_ERROR_XPATH && !out);
    xmqFreeSequence(seq);

    XMQDoc *empty = NULL;
    check("empty", xmqNewDoc(&empty) == XMQ_OK);
    expect(empty, "count(//a), 1 to 2", NULL, "atomic xs:integer 0|atomic xs:integer 1|atomic xs:integer 2");
    xmqFreeDoc(empty);
}

int main()
{
    XMQDoc *doc = parse("<r k='v'><b>1</b><b>22</b><d><x>2</x><c>3</c></d><p:e xmlns:p='urn:p'/></r>");
    test_settings(doc);
    test_permissions(doc);
    test_items(doc);
    test_to_doc(doc);
    test_errors(doc);
    xmqFreeDoc(doc);
    if (!errors) printf("OK: select3\n");
    return errors != 0;
}
