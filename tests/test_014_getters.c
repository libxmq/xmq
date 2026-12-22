/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The getters xmqGetString, xmqGetInt, xmqGetLong, xmqGetDouble and xmqGetNode read through
// an XMQQuery (D148, D150): exactly one node must match, the value is written only on XMQ_OK,
// a joined string lives in the query and a failure is remembered by the query, never by the
// document.

#include <stdio.h>
#include <string.h>
#include "xmq.h"

static int failures = 0;

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        printf("ERROR: %s\n", what);
        failures++;
    }
}

static bool error_contains(XMQQuery *q, const char *text)
{
    const char *e = xmqQueryError(q);
    return e && strstr(e, text);
}

int main(int argc, char **argv)
{
    XMQDoc *doc = NULL;
    if (xmqOf("car { model = Saab wheel = 1 wheel = 2 empty = '' speed = 0x7b octal = 010 neg = -12 "
              "spaced = ' 42 ' bad = 12abc eight = 08 big = 2147483648 huge = 9223372036854775808 "
              "weight = 500.5 inf = 1e999 tiny = 1e-999 color(c = red) = blue nested { x = 1 } "
              "history { 'Bought 1983' &#10; 'Sold 1999' } mixed { 'a' b = 1 'c' } }", &doc) != XMQ_OK)
    {
        printf("ERROR: cannot parse: %s\n", xmqDocError(doc));
        xmqFreeDoc(doc);
        return 1;
    }

    XMQQuery *q = NULL;
    check(xmqNewQuery(doc, NULL, &q) == XMQ_OK && q, "xmqNewQuery");

    // Found.
    const char *s = NULL;
    check(xmqGetString(q, "/car/model", &s) == XMQ_OK && !strcmp(s, "Saab"), "string");
    check(xmqGetString(q, "/car/empty", &s) == XMQ_OK && !strcmp(s, ""), "an empty element is \"\"");
    check(xmqGetString(q, "/car/color/@c", &s) == XMQ_OK && !strcmp(s, "red"), "attribute");
    check(xmqGetString(q, "/car/color/text()", &s) == XMQ_OK && !strcmp(s, "blue"), "text node");
    check(xmqGetString(q, "/car/nested", &s) == XMQ_OK && !strcmp(s, ""), "an element child gives \"\"");
    check(xmqGetString(q, "/car/history", &s) == XMQ_OK && !strcmp(s, "Bought 1983\nSold 1999"), "joined text");
    check(xmqGetString(q, "/car/mixed", &s) == XMQ_OK && !strcmp(s, "ac"), "joined text skips elements");

    XMQNode *car = NULL;
    check(xmqGetNode(q, "/car", &car) == XMQ_OK && car && !strcmp(xmqGetName(car), "car"), "node");
    check(xmqGetStringRel(q, "model", car, &s) == XMQ_OK && !strcmp(s, "Saab"), "string rel");

    int32_t i = 0;
    check(xmqGetInt(q, "/car/speed", &i) == XMQ_OK && i == 123, "hex int");
    check(xmqGetInt(q, "/car/octal", &i) == XMQ_OK && i == 8, "octal int");
    check(xmqGetInt(q, "/car/neg", &i) == XMQ_OK && i == -12, "negative int");
    check(xmqGetIntRel(q, "spaced", car, &i) == XMQ_OK && i == 42, "int with whitespace");

    int64_t l = 0;
    check(xmqGetLong(q, "/car/big", &l) == XMQ_OK && l == 2147483648LL, "long");

    double d = 0;
    check(xmqGetDouble(q, "/car/weight", &d) == XMQ_OK && d == 500.5, "double");
    check(xmqGetDouble(q, "/car/tiny", &d) == XMQ_OK && d >= 0 && d < 1e-300, "double underflow");

    // Not found keeps the value and is not remembered as the first error.
    s = "default";
    check(xmqGetString(q, "/car/nothing", &s) == XMQ_ERROR_NOT_FOUND && !strcmp(s, "default"), "not found keeps the value");
    check(error_contains(q, "Could not find /car/nothing"), "not found message");
    i = 4;
    check(xmqGetInt(q, "count(/car/wheel)", &i) == XMQ_ERROR_NOT_FOUND && i == 4, "not a node set is not found");
    check(xmqQueryStatus(q) == XMQ_OK, "not found is not the first error");

    // Too many, the first error.
    check(xmqGetString(q, "/car/wheel", &s) == XMQ_ERROR_TOO_MANY && !strcmp(s, "default"), "too many");
    check(error_contains(q, "Found 2 matches for /car/wheel"), "too many message");
    check(xmqQueryStatus(q) == XMQ_ERROR_TOO_MANY, "too many is the first error");
    XMQNode *n = NULL;
    check(xmqGetNode(q, "/car/wheel", &n) == XMQ_ERROR_TOO_MANY && n == NULL, "too many nodes");

    // Bad xpath.
    check(xmqGetString(q, "/car/[", &s) == XMQ_ERROR_XPATH, "bad xpath");
    check(error_contains(q, "XPath error"), "bad xpath message");

    // Decoding and range.
    i = 4;
    check(xmqGetInt(q, "/car/bad", &i) == XMQ_ERROR_DECODING && i == 4, "not an int");
    check(error_contains(q, "[12abc]"), "decoding message");
    check(xmqGetInt(q, "/car/eight", &i) == XMQ_ERROR_DECODING, "08 is not octal");
    check(xmqGetInt(q, "/car/empty", &i) == XMQ_ERROR_DECODING, "empty is not an int");
    check(xmqGetInt(q, "/car/big", &i) == XMQ_ERROR_BAD_RANGE && i == 4, "int out of range");
    check(xmqGetLong(q, "/car/huge", &l) == XMQ_ERROR_BAD_RANGE, "long out of range");
    check(xmqGetDouble(q, "/car/model", &d) == XMQ_ERROR_DECODING, "not a double");
    check(xmqGetDouble(q, "/car/inf", &d) == XMQ_ERROR_BAD_RANGE, "double out of range");
    check(xmqQueryStatus(q) == XMQ_ERROR_TOO_MANY, "the first error stays");

    // NULL arguments.
    check(xmqGetString(NULL, "/car/model", &s) == XMQ_ERROR_BAD_VALUE, "NULL query");
    check(xmqGetString(q, NULL, &s) == XMQ_ERROR_BAD_VALUE, "NULL xpath");
    check(xmqGetString(q, "/car/model", NULL) == XMQ_ERROR_BAD_VALUE, "NULL value");
    XMQQuery *qn = NULL;
    check(xmqNewQuery(NULL, NULL, &qn) == XMQ_ERROR_BAD_VALUE && qn == NULL, "NULL doc");
    check(!strcmp(xmqQueryError(NULL), "out of memory") && xmqQueryStatus(NULL) == XMQ_ERROR_OOM, "NULL query status");

    // The getters never change the document.
    check(xmqDocError(doc) == NULL && xmqDocErrno(doc) == XMQ_OK, "the document is untouched");
    xmqFreeQuery(q);

    // A query with a base node.
    XMQQuery *qc = NULL;
    check(xmqNewQuery(doc, car, &qc) == XMQ_OK, "xmqNewQuery with base");
    check(xmqGetString(qc, "model", &s) == XMQ_OK && !strcmp(s, "Saab"), "relative to the base");
    check(xmqGetString(qc, "history", &s) == XMQ_OK && !strcmp(s, "Bought 1983\nSold 1999"), "joined from the base");
    check(xmqQueryStatus(qc) == XMQ_OK && xmqQueryError(qc) == NULL, "no error");
    xmqFreeQuery(qc);
    xmqFreeQuery(NULL);

    xmqFreeDoc(doc);
    return failures ? 1 : 0;
}
