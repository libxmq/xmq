/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The conformance test of the Unicode normalization forms of select3
   (src/main/c/parts/xml_xpath31_normalize.c) with NormalizationTest.txt of the Unicode
   Character Database: every line c1;c2;c3;c4;c5 must satisfy the invariants of its
   header, and every character that Part 1 does not list must be unchanged by all four
   forms. Run by tests/test_normalization.sh.

   Usage: normalization_test NormalizationTest.txt */

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#include"../../src/main/c/parts/xml_xpath31_normalize.c"

static size_t num_failed;

static size_t encode(uint32_t c, char *o)
{
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | (c >> 6)); o[1] = (char)(0x80 | (c & 0x3F)); return 2; }
    if (c < 0x10000)
    {
        o[0] = (char)(0xE0 | (c >> 12)); o[1] = (char)(0x80 | ((c >> 6) & 0x3F)); o[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    o[0] = (char)(0xF0 | (c >> 18)); o[1] = (char)(0x80 | ((c >> 12) & 0x3F));
    o[2] = (char)(0x80 | ((c >> 6) & 0x3F)); o[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

/* The hex code points of a field as UTF-8. */
static void field(const char *f, const char *end, char *out)
{
    size_t o = 0;
    while (f < end)
    {
        char *next;
        unsigned long c = strtoul(f, &next, 16);
        if (next == f) break;
        o += encode((uint32_t)c, out + o);
        f = next;
    }
    out[o] = 0;
}

static const char *form_names[] = { "NFC", "NFD", "NFKC", "NFKD" };

static void check(size_t line, Xp3NormalizationForm form, const char *in, const char *expected)
{
    size_t len;
    char *r = xp3_normalize(in, strlen(in), form, &len);
    if (!r || strcmp(r, expected))
    {
        if (num_failed < 20) printf("ERROR: line %zu %s\n", line, form_names[form]);
        num_failed++;
    }
    free(r);
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "Usage: normalization_test NormalizationTest.txt\n");
        return 1;
    }
    FILE *f = fopen(argv[1], "r");
    if (!f)
    {
        fprintf(stderr, "Cannot read %s\n", argv[1]);
        return 1;
    }
    static bool listed[0x110000];
    char buf[4096];
    char c[5][1024];
    size_t line = 0, num_lines = 0;
    int part = -1;
    while (fgets(buf, sizeof(buf), f))
    {
        line++;
        if (buf[0] == '@')
        {
            part = atoi(buf + 5);
            continue;
        }
        if (buf[0] == '#' || buf[0] == '\n') continue;
        const char *p = buf;
        for (int i = 0; i < 5; i++)
        {
            const char *semi = strchr(p, ';');
            if (!semi) break;
            field(p, semi, c[i]);
            p = semi + 1;
        }
        if (part == 1) listed[strtoul(buf, NULL, 16)] = true;
        num_lines++;
        // NFC: c2 == toNFC(c1) == toNFC(c2) == toNFC(c3), c4 == toNFC(c4) == toNFC(c5).
        for (int i = 0; i < 3; i++) check(line, XP3_NFC, c[i], c[1]);
        for (int i = 3; i < 5; i++) check(line, XP3_NFC, c[i], c[3]);
        // NFD: c3 == toNFD(c1) == toNFD(c2) == toNFD(c3), c5 == toNFD(c4) == toNFD(c5).
        for (int i = 0; i < 3; i++) check(line, XP3_NFD, c[i], c[2]);
        for (int i = 3; i < 5; i++) check(line, XP3_NFD, c[i], c[4]);
        // NFKC: c4 == toNFKC(c1..c5), NFKD: c5 == toNFKD(c1..c5).
        for (int i = 0; i < 5; i++) check(line, XP3_NFKC, c[i], c[3]);
        for (int i = 0; i < 5; i++) check(line, XP3_NFKD, c[i], c[4]);
    }
    fclose(f);
    size_t num_invariant = 0;
    for (uint32_t cp = 0; cp < 0x110000; cp++)
    {
        if (listed[cp] || (cp >= 0xD800 && cp <= 0xDFFF)) continue;
        char s[5];
        s[encode(cp, s)] = 0;
        for (int form = 0; form < 4; form++) check(0, (Xp3NormalizationForm)form, s, s);
        num_invariant++;
    }
    printf("Unicode %s: %zu lines and %zu invariant characters, %zu failed checks\n",
           xp3_normalize_unicode_version, num_lines, num_invariant, num_failed);
    return num_failed ? 1 : 0;
}
