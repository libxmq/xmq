/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/*
    The native side of the comparison of the wasm libxmq with the C libxmq
    (tests/libxmq_wasm/test_003_compare.mjs). It runs the cases of a cases file with the
    functions of xmq.h and writes the results to stdout. tests/libxmq_wasm/driver.js does
    exactly the same through the npm package libxmq, so the two outputs must be equal byte
    for byte. Keep the two drivers in step.

        driver CASES_FILE STDERR_TMP_FILE > results

    A line of the cases file is a case, its fields separated by tabs:

        read     CONTENT_TYPE FLAGS FILE      parse, then print as xmq, compact xmq, xml, html,
                                              json, yaml, clines and text
        ixml     GRAMMAR INPUT [XSL]          parse with the ixml grammar, print as xmq and xml,
                                              and transform the result with XSL if given
        xslt     DIR XSL XML                  in DIR: compile XSL, transform XML, save the result
        xsd      DIR XSD XML                  in DIR: compile XSD, validate XML
        tokenize FILE                         color the tokens of FILE as html

    The same with the file functions of xmq.h and the default loaders, which in node read
    the real files (D72):

        readfile CONTENT_TYPE FLAGS FILE      as read, with xmqParseFileWithType
        tokenizefile FILE                     as tokenize, with xmqTokenizeFile
        xsltfile DIR XSL XML                  as xslt, with xmqParseFileWithType and no settings
        xsdfile  DIR XSD XML                  as xsd, with xmqParseFileWithType and no settings

    Every case starts with a line \001case N, the stderr written by libxmq during the case
    follows under == stderr. Files are read by the driver and parsed from buffers, and the
    xslt and xsd loaders read files the same way, since the wasm module has no file system.
*/

#include "xmq.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE *out;

static void put(const char *s)
{
    fwrite(s, 1, strlen(s), out);
}

static void put_n(const char *s, size_t n)
{
    fwrite(s, 1, n, out);
}

static void put_int(int i)
{
    fprintf(out, "%d", i);
}

/** Read a whole file, NULL if it cannot be read. A file:// prefix is removed. */
static char *read_file(const char *path, size_t *len)
{
    if (!strncmp(path, "file://", 7)) path += 7;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 4096, n = 0;
    char *buf = (char*)malloc(cap);
    for (;;)
    {
        if (n + 4096 > cap)
        {
            cap *= 2;
            buf = (char*)realloc(buf, cap);
        }
        size_t r = fread(buf + n, 1, 4096, f);
        n += r;
        if (r == 0) break;
    }
    fclose(f);
    buf[n] = 0;
    *len = n;
    return buf;
}

// The file ops use the file functions of xmq.h instead of reading the files themselves,
// and no settings, that is the default loaders.
static bool use_files = false;

/** A new empty document, the driver gives up when memory is exhausted. */
static XMQDoc *new_doc()
{
    XMQDoc *doc = NULL;
    if (xmqNewDoc(&doc) != XMQ_OK) exit(1);
    return doc;
}

/** Parse a file into a new document with content detection, NULL if it cannot be read. */
static XMQDoc *load(const char *path, XMQContentType ct, int flags, bool *ok)
{
    if (use_files)
    {
        XMQDoc *doc = new_doc();
        *ok = xmqParseFileWithType(doc, path, NULL, ct, flags) == XMQ_OK;
        return doc;
    }
    size_t len;
    char *buf = read_file(path, &len);
    if (!buf) return NULL;
    XMQDoc *doc = new_doc();
    xmqSetDocSourceName(doc, path);
    *ok = xmqParseBufferWithType(doc, buf, buf + len, NULL, ct, flags) == XMQ_OK;
    free(buf);
    return doc;
}

static void print_as(XMQDoc *doc, const char *name, XMQContentType format, bool compact)
{
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) exit(1);
    xmqSetOutputFormat(os, format);
    xmqSetCompact(os, compact);
    xmqSetupDefaultColors(os);
    char *start = NULL, *stop = NULL;
    xmqSetupPrintMemory(os, &start, &stop);
    xmqPrint(doc, os);
    xmqFreeOutputSettings(os);
    put("== ");
    put(name);
    put("\n");
    if (start)
    {
        put_n(start, stop - start);
        free(start);
    }
    else
    {
        put("(no output)");
    }
    put("\n");
}

static void put_status(const char *what, int status)
{
    put(what);
    put(" ");
    put_int(status);
    put("\n");
}

static void put_error(XMQDoc *doc)
{
    const char *e = xmqDocError(doc);
    put("error: ");
    put(e ? e : "(none)");
    put("\n");
}

static void case_read(char **f, int n)
{
    if (n < 4) { put("bad case\n"); return; }
    XMQContentType ct = (XMQContentType)atoi(f[1]);
    int flags = atoi(f[2]);
    bool ok = false;
    XMQDoc *doc = load(f[3], ct, flags, &ok);
    if (!doc) { put("cannot read\n"); return; }
    put_status("parse", ok);
    put_status("errno", xmqDocErrno(doc));
    if (!ok)
    {
        put_error(doc);
    }
    else
    {
        print_as(doc, "xmq", XMQ_CONTENT_XMQ, false);
        print_as(doc, "compact", XMQ_CONTENT_XMQ, true);
        print_as(doc, "xml", XMQ_CONTENT_XML, false);
        print_as(doc, "html", XMQ_CONTENT_HTML, false);
        print_as(doc, "json", XMQ_CONTENT_JSON, false);
        print_as(doc, "yaml", XMQ_CONTENT_YAML, false);
        print_as(doc, "clines", XMQ_CONTENT_CLINES, false);
        print_as(doc, "text", XMQ_CONTENT_TEXT, false);
    }
    xmqFreeDoc(doc);
}

// The loader and the messages of xslt and xsd.
static XMQDoc *loader(void *user_data, const char *uri)
{
    (void)user_data;
    put("[load ");
    put(uri);
    put("]\n");
    bool ok = false;
    XMQDoc *doc = load(uri, XMQ_CONTENT_DETECT, 0, &ok);
    if (doc && !ok)
    {
        xmqFreeDoc(doc);
        return NULL;
    }
    return doc;
}

static void xslt_message(void *user_data, const char *message)
{
    (void)user_data;
    put("[message]");
    put(message);
    put("[/message]\n");
}

static void xsd_message(void *user_data, const char *message, bool is_warning)
{
    (void)user_data;
    put(is_warning ? "[warning]" : "[message]");
    put(message);
    put("[/message]\n");
}

// The default loaders can read and write every file.
static XMQPermissions *permit_all()
{
    XMQPermissions *p = NULL;
    if (xmqNewPermissions(&p) != XMQ_OK) return NULL;
    xmqPermitReading(p, "/");
    xmqPermitWriting(p, "/");
    return p;
}

static void transform(XMQDoc *stylesheet, XMQDoc *doc)
{
    XMQXsltSettings settings = { loader, NULL, xslt_message, NULL }, files = { 0 };
    XMQXslt *xslt = NULL;
    files.permissions = permit_all();
    XMQStatus status = xmqCompileXslt(stylesheet, use_files ? &files : &settings, &xslt);
    xmqFreePermissions(files.permissions);
    put_status("compile", status);
    if (status != XMQ_OK)
    {
        put_error(stylesheet);
        return;
    }
    xmqSetXsltParam(xslt, "test", "passed_value", false);
    xmqSetXsltParam(xslt, "test2", "passed_value2", false);
    XMQDoc *result = NULL;
    status = xmqTransform(xslt, doc, &result);
    put_status("transform", status);
    if (status != XMQ_OK)
    {
        put_error(doc);
    }
    else
    {
        size_t len = 0;
        char *s = xmqSaveXsltResult(xslt, result, &len);
        put("== result ");
        put_int((int)len);
        put("\n");
        if (s)
        {
            put_n(s, len);
            free(s);
        }
        put("\n");
    }
    xmqFreeDoc(result);
    xmqFreeXslt(xslt);
}

static void case_ixml(char **f, int n)
{
    if (n < 3) { put("bad case\n"); return; }
    bool ok = false;
    XMQDoc *grammar = load(f[1], XMQ_CONTENT_IXML, 0, &ok);
    if (!grammar) { put("cannot read\n"); return; }
    put_status("grammar", ok);
    if (!ok)
    {
        put_error(grammar);
        xmqFreeDoc(grammar);
        return;
    }
    size_t len;
    char *buf = read_file(f[2], &len);
    if (!buf) { put("cannot read\n"); xmqFreeDoc(grammar); return; }
    XMQDoc *doc = new_doc();
    xmqSetDocSourceName(doc, f[2]);
    ok = xmqParseBufferWithIXML(doc, buf, buf + len, grammar, 0) == XMQ_OK;
    free(buf);
    put_status("parse", ok);
    put_status("errno", xmqDocErrno(doc));
    if (!ok) put_error(doc);
    print_as(doc, "xmq", XMQ_CONTENT_XMQ, false);
    print_as(doc, "xml", XMQ_CONTENT_XML, false);
    if (n >= 4 && f[3][0])
    {
        XMQDoc *xsl = load(f[3], XMQ_CONTENT_DETECT, 0, &ok);
        if (!xsl) put("cannot read\n");
        else
        {
            if (ok) transform(xsl, doc);
            else put_error(xsl);
            xmqFreeDoc(xsl);
        }
    }
    xmqFreeDoc(doc);
    xmqFreeDoc(grammar);
}

static void case_xslt(char **f, int n)
{
    if (n < 4) { put("bad case\n"); return; }
    if (chdir(f[1])) { put("cannot chdir\n"); return; }
    bool ok_xsl = false, ok_xml = false;
    XMQDoc *xsl = load(f[2], XMQ_CONTENT_DETECT, 0, &ok_xsl);
    XMQDoc *xml = load(f[3], XMQ_CONTENT_DETECT, 0, &ok_xml);
    if (!xsl || !xml) put("cannot read\n");
    else
    {
        put_status("stylesheet", ok_xsl);
        put_status("input", ok_xml);
        if (!ok_xsl) put_error(xsl);
        else if (!ok_xml) put_error(xml);
        else transform(xsl, xml);
    }
    if (xsl) xmqFreeDoc(xsl);
    if (xml) xmqFreeDoc(xml);
}

static void case_xsd(char **f, int n)
{
    if (n < 4) { put("bad case\n"); return; }
    if (chdir(f[1])) { put("cannot chdir\n"); return; }
    bool ok_xsd = false, ok_xml = false;
    XMQDoc *xsd = load(f[2], XMQ_CONTENT_DETECT, 0, &ok_xsd);
    XMQDoc *xml = load(f[3], XMQ_CONTENT_DETECT, 0, &ok_xml);
    if (!xsd || !xml) put("cannot read\n");
    else
    {
        put_status("schema", ok_xsd);
        put_status("input", ok_xml);
        if (!ok_xsd) put_error(xsd);
        else if (!ok_xml) put_error(xml);
        else
        {
            XMQXsdSettings settings = { loader, NULL, xsd_message, NULL }, files = { 0 };
            XMQXsd *schema = NULL;
            files.permissions = permit_all();
            XMQStatus status = xmqCompileXsd(xsd, use_files ? &files : &settings, &schema);
            xmqFreePermissions(files.permissions);
            put_status("compile", status);
            if (status != XMQ_OK) put_error(xsd);
            else
            {
                put_status("validate", xmqValidate(schema, xml));
                xmqFreeXsd(schema);
            }
        }
    }
    if (xsd) xmqFreeDoc(xsd);
    if (xml) xmqFreeDoc(xml);
}

static void case_tokenize(char **f, int n)
{
    if (n < 2) { put("bad case\n"); return; }
    size_t len = 0;
    char *buf = NULL;
    if (!use_files)
    {
        buf = read_file(f[1], &len);
        if (!buf) { put("cannot read\n"); return; }
    }
    XMQOutputSettings *os = NULL;
    if (xmqNewOutputSettings(&os) != XMQ_OK) exit(1);
    xmqSetRenderFormat(os, XMQ_RENDER_HTML);
    xmqSetupDefaultColors(os);
    char *start = NULL, *stop = NULL;
    xmqSetupPrintMemory(os, &start, &stop);
    XMQParseCallbacks *cb = NULL;
    if (xmqNewParseCallbacks(&cb) != XMQ_OK) exit(1);
    xmqSetupParseCallbacksColorizeTokens(cb, XMQ_RENDER_HTML);
    XMQParseState *state = NULL;
    if (xmqNewParseState(cb, os, &state) != XMQ_OK) exit(1);
    xmqSetStateSourceName(state, f[1]);
    bool ok = use_files ? xmqTokenizeFile(state, f[1]) : xmqTokenizeBuffer(state, buf, buf + len);
    free(buf);
    put_status("tokenize", ok);
    put_status("errno", xmqStateErrno(state));
    if (!ok)
    {
        const char *e = xmqStateErrorMsg(state);
        put("error: ");
        put(e ? e : "(none)");
        put("\n");
    }
    put("== html\n");
    if (start)
    {
        put_n(start, stop - start);
        free(start);
    }
    put("\n");
    xmqFreeParseState(state);
    xmqFreeParseCallbacks(cb);
    xmqFreeOutputSettings(os);
}

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        fprintf(stderr, "Usage: driver CASES_FILE STDERR_TMP_FILE\n");
        return 1;
    }
    out = stdout;
    size_t len;
    char *cases = read_file(argv[1], &len);
    if (!cases)
    {
        fprintf(stderr, "driver: cannot read %s\n", argv[1]);
        return 1;
    }
    char cwd[4096];
    if (!getcwd(cwd, sizeof(cwd))) return 1;

    int nr = 0;
    char *line = cases;
    while (line < cases + len)
    {
        char *eol = strchr(line, '\n');
        if (!eol) eol = cases + len;
        *eol = 0;
        char *f[8];
        int n = 0;
        char *p = line;
        while (n < 8)
        {
            f[n++] = p;
            char *t = strchr(p, '\t');
            if (!t) break;
            *t = 0;
            p = t + 1;
        }
        fprintf(out, "\001case %d\n", nr++);

        // The stderr of the case goes to the tmp file.
        fflush(stderr);
        int fd = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);
        dup2(fd, 2);
        close(fd);

        const char *op = f[0];
        size_t oplen = strlen(op);
        use_files = oplen > 4 && !strcmp(op + oplen - 4, "file");
        char opname[32];
        snprintf(opname, sizeof(opname), "%.*s", (int)(use_files ? oplen - 4 : oplen), op);
        f[0] = opname;

        if (!strcmp(f[0], "read")) case_read(f, n);
        else if (!strcmp(f[0], "ixml")) case_ixml(f, n);
        else if (!strcmp(f[0], "xslt")) case_xslt(f, n);
        else if (!strcmp(f[0], "xsd")) case_xsd(f, n);
        else if (!strcmp(f[0], "tokenize")) case_tokenize(f, n);
        else put("unknown case\n");

        if (chdir(cwd)) return 1;
        fflush(stderr);
        size_t elen = 0;
        char *e = read_file(argv[2], &elen);
        if (e && elen > 0)
        {
            put("== stderr\n");
            put_n(e, elen);
        }
        free(e);
        fflush(out);
        line = eol + 1;
    }
    free(cases);
    return 0;
}
