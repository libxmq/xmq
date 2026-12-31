/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// XMQPermissions: a stylesheet and a schema can read, write and get environment variables only when the
// settings permit it, NULL settings permit nothing, and the compiled stylesheet has its own copy.
// The command line options are tested in test_cmd_028_permissions.sh.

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

static XMQDoc *parse(const char *s)
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) return NULL;
    check(s, xmqParseBufferWithType(doc, s, NULL, NULL, XMQ_CONTENT_XML, XMQ_FLAG_TRIM_NONE) == XMQ_OK);
    return doc;
}

static void ignore(void *user_data, const char *message)
{
    (void)user_data;
    (void)message;
}

static void ignore_xsd(void *user_data, const char *message, bool is_warning)
{
    (void)user_data;
    (void)message;
    (void)is_warning;
}

/** Whether the select gives the expected text, or with NULL whether the transform fails. */
static bool transform(const char *version, const char *select, XMQPermissions *permissions, const char *expected)
{
    char xsl[2048];
    snprintf(xsl, sizeof(xsl), "<xsl:stylesheet version='%s' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'><xsl:output method='text'/>"
             "<xsl:template match='/'><xsl:value-of select=\"%s\"/></xsl:template></xsl:stylesheet>", version, select);
    XMQDoc *style = parse(xsl), *doc = parse("<a/>"), *result = NULL;
    XMQXsltSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.message_callback = ignore;
    settings.permissions = permissions;
    XMQXslt *xslt = NULL;
    XMQStatus rc = xmqCompileXslt(style, &settings, &xslt);
    if (rc == XMQ_OK) rc = xmqTransform(xslt, doc, &result);
    char *s = result ? xmqSaveXsltResult(xslt, result, NULL) : NULL;
    bool ok = expected ? rc == XMQ_OK && s && !strcmp(s, expected) : rc != XMQ_OK;
    free(s);
    xmqFreeDoc(result);
    xmqFreeXslt(xslt);
    xmqFreeDoc(doc);
    xmqFreeDoc(style);
    return ok;
}

int main()
{
    // The test runs in its own output directory.
    const char *dir = ".";
    char file[1024], select[1200], schema[1400];
    snprintf(file, sizeof(file), "%s/test_016_permissions.xsd", dir);
    FILE *f = fopen(file, "wb");
    if (!f)
    {
        printf("ERROR: cannot write %s\n", file);
        return 1;
    }
    fputs("<xs:schema xmlns:xs='http://www.w3.org/2001/XMLSchema'><xs:element name='a'/></xs:schema>", f);
    fclose(f);

    XMQPermissions *nothing = NULL, *some = NULL;
    check("null", xmqNewPermissions(NULL) == XMQ_ERROR_BAD_VALUE);
    check("new", xmqNewPermissions(&nothing) == XMQ_OK && xmqNewPermissions(&some) == XMQ_OK);
    check("read", xmqPermitReading(some, "/no/such/directory") == XMQ_OK && xmqPermitReading(some, dir) == XMQ_OK);
    check("env", xmqPermitEnvVar(some, "PATH") == XMQ_OK);
    check("empty", xmqPermitReading(some, "") == XMQ_ERROR_BAD_VALUE && xmqPermitWriting(some, "") == XMQ_ERROR_BAD_VALUE);
    check("missing", xmqPermitReading(NULL, dir) == XMQ_ERROR_BAD_VALUE && xmqPermitEnvVar(some, NULL) == XMQ_ERROR_BAD_VALUE);

    const char *versions[] = { "1.0", "3.0" };
    for (int i = 0; i < 2; i++)
    {
        snprintf(select, sizeof(select), "count(document('%s')/*)", file);
        check("document() without permissions", transform(versions[i], select, NULL, NULL));
        check("document() with nothing permitted", transform(versions[i], select, nothing, NULL));
        check("document()", transform(versions[i], select, some, "1"));
    }
    snprintf(select, sizeof(select), "unparsed-text-available('%s')", file);
    check("unparsed-text without permissions", transform("3.0", select, NULL, "false"));
    check("unparsed-text", transform("3.0", select, some, "true"));
    check("environment-variable without permissions", transform("3.0", "count(environment-variable('PATH'))", nothing, "0"));
    if (getenv("PATH")) check("environment-variable", transform("3.0", "count(environment-variable('PATH'))", some, "1"));

    snprintf(schema, sizeof(schema), "<xs:schema xmlns:xs='http://www.w3.org/2001/XMLSchema'><xs:include schemaLocation='%s'/></xs:schema>", file);
    XMQXsdSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.message_callback = ignore_xsd;
    XMQXsd *xsd = NULL;
    XMQDoc *doc = parse(schema), *a = parse("<a/>");
    check("xs:include without permissions", xmqCompileXsd(doc, &settings, &xsd) == XMQ_ERROR_XSD_COMPILE);
    settings.permissions = some;
    check("xs:include", xmqCompileXsd(doc, &settings, &xsd) == XMQ_OK);
    xmqFreePermissions(some);
    check("validate", xsd && xmqValidate(xsd, a) == XMQ_OK);
    xmqFreeXsd(xsd);
    xmqFreeDoc(a);
    xmqFreeDoc(doc);
    xmqFreePermissions(nothing);
    xmqFreePermissions(NULL);
    if (!errors) printf("OK: permissions\n");
    return errors != 0;
}
