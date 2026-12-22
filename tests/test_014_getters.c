/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The getters xmqGetString, xmqGetInt, xmqGetLong, xmqGetDouble and xmqGetNode (D148):
// exactly one node must match, the value is written only on XMQ_OK and a failure leaves
// its status and message in the document.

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

static bool error_contains(XMQDoc *doc, XMQStatus rc, const char *text)
{
    const char *e = xmqDocError(doc);
    return xmqDocErrno(doc) == (int)rc && e && strstr(e, text);
}

int main(int argc, char **argv)
{
    XMQDoc *doc = NULL;
    if (xmqOf("car { model = Saab wheel = 1 wheel = 2 empty = '' speed = 0x7b octal = 010 neg = -12 "
              "spaced = ' 42 ' bad = 12abc eight = 08 big = 2147483648 huge = 9223372036854775808 "
              "weight = 500.5 inf = 1e999 tiny = 1e-999 color(c = red) = blue nested { x = 1 } }", &doc) != XMQ_OK)
    {
        printf("ERROR: cannot parse: %s\n", xmqDocError(doc));
        xmqFreeDoc(doc);
        return 1;
    }

    // Found.
    const char *s = NULL;
    check(xmqGetString(doc, "/car/model", &s) == XMQ_OK && !strcmp(s, "Saab"), "string");
    check(xmqGetString(doc, "/car/empty", &s) == XMQ_OK && !strcmp(s, ""), "an empty element is \"\"");
    check(xmqGetString(doc, "/car/color/@c", &s) == XMQ_OK && !strcmp(s, "red"), "attribute");
    check(xmqGetString(doc, "/car/color/text()", &s) == XMQ_OK && !strcmp(s, "blue"), "text node");
    check(xmqGetString(doc, "/car/nested", &s) == XMQ_OK && !strcmp(s, ""), "an element child gives \"\"");

    XMQNode *car = NULL;
    check(xmqGetNode(doc, "/car", &car) == XMQ_OK && car && !strcmp(xmqGetName(car), "car"), "node");
    check(xmqGetStringRel(doc, "model", car, &s) == XMQ_OK && !strcmp(s, "Saab"), "string rel");

    int32_t i = 0;
    check(xmqGetInt(doc, "/car/speed", &i) == XMQ_OK && i == 123, "hex int");
    check(xmqGetInt(doc, "/car/octal", &i) == XMQ_OK && i == 8, "octal int");
    check(xmqGetInt(doc, "/car/neg", &i) == XMQ_OK && i == -12, "negative int");
    check(xmqGetIntRel(doc, "spaced", car, &i) == XMQ_OK && i == 42, "int with whitespace");

    int64_t l = 0;
    check(xmqGetLong(doc, "/car/big", &l) == XMQ_OK && l == 2147483648LL, "long");

    double d = 0;
    check(xmqGetDouble(doc, "/car/weight", &d) == XMQ_OK && d == 500.5, "double");
    check(xmqGetDouble(doc, "/car/tiny", &d) == XMQ_OK && d >= 0 && d < 1e-300, "double underflow");

    // Not found, the value keeps its default.
    s = "default";
    check(xmqGetString(doc, "/car/nothing", &s) == XMQ_ERROR_NOT_FOUND && !strcmp(s, "default"), "not found keeps the value");
    check(error_contains(doc, XMQ_ERROR_NOT_FOUND, "Could not find /car/nothing"), "not found message");
    i = 4;
    check(xmqGetInt(doc, "count(/car/wheel)", &i) == XMQ_ERROR_NOT_FOUND && i == 4, "not a node set is not found");

    // Too many.
    check(xmqGetString(doc, "/car/wheel", &s) == XMQ_ERROR_TOO_MANY && !strcmp(s, "default"), "too many");
    check(error_contains(doc, XMQ_ERROR_TOO_MANY, "Found 2 matches for /car/wheel"), "too many message");
    XMQNode *n = NULL;
    check(xmqGetNode(doc, "/car/wheel", &n) == XMQ_ERROR_TOO_MANY && n == NULL, "too many nodes");

    // Bad xpath.
    check(xmqGetString(doc, "/car/[", &s) == XMQ_ERROR_XPATH, "bad xpath");
    check(error_contains(doc, XMQ_ERROR_XPATH, "XPath error"), "bad xpath message");

    // Decoding and range.
    i = 4;
    check(xmqGetInt(doc, "/car/bad", &i) == XMQ_ERROR_DECODING && i == 4, "not an int");
    check(error_contains(doc, XMQ_ERROR_DECODING, "[12abc]"), "decoding message");
    check(xmqGetInt(doc, "/car/eight", &i) == XMQ_ERROR_DECODING, "08 is not octal");
    check(xmqGetInt(doc, "/car/empty", &i) == XMQ_ERROR_DECODING, "empty is not an int");
    check(xmqGetInt(doc, "/car/big", &i) == XMQ_ERROR_BAD_RANGE && i == 4, "int out of range");
    check(xmqGetLong(doc, "/car/huge", &l) == XMQ_ERROR_BAD_RANGE, "long out of range");
    check(xmqGetDouble(doc, "/car/model", &d) == XMQ_ERROR_DECODING, "not a double");
    check(xmqGetDouble(doc, "/car/inf", &d) == XMQ_ERROR_BAD_RANGE, "double out of range");

    // NULL arguments.
    check(xmqGetString(NULL, "/car/model", &s) == XMQ_ERROR_BAD_VALUE, "NULL doc");
    check(xmqGetString(doc, NULL, &s) == XMQ_ERROR_BAD_VALUE, "NULL xpath");
    check(xmqGetString(doc, "/car/model", NULL) == XMQ_ERROR_BAD_VALUE, "NULL value");

    xmqFreeDoc(doc);
    return failures ? 1 : 0;
}
