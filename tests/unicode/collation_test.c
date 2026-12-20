/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The conformance test of the UCA collation of select3
   (src/main/c/parts/xml_xpath31_collation.c) with CollationTest_NON_IGNORABLE_SHORT.txt
   and CollationTest_SHIFTED_SHORT.txt of the UCA: the lines are sorted, so the key of
   every line must be at least the key of the line before, and when they are equal the
   code points of their NFD must be in order (the identical level of the test). NON_IGNORABLE uses three
   levels, SHIFTED four with every variable element of the DUCET variable
   (maxVariable=symbol). A line with a surrogate code point is skipped: it cannot be UTF-8.
   Run by tests/test_collation.sh.

   Usage: collation_test CollationTest_NON_IGNORABLE_SHORT.txt|CollationTest_SHIFTED_SHORT.txt */

#include<stdio.h>
#include<stdlib.h>
#include<string.h>

#include"../../src/main/c/parts/xml_xpath31_normalize.c"
#include"../../src/main/c/parts/xml_xpath31_collation_tables.c"
#include"../../src/main/c/parts/xml_xpath31_collation.c"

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

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "Usage: collation_test CollationTest_..._SHORT.txt\n");
        return 1;
    }
    FILE *f = fopen(argv[1], "r");
    if (!f)
    {
        fprintf(stderr, "Cannot open %s\n", argv[1]);
        return 1;
    }
    Xp3Collation c;
    memset(&c, 0, sizeof(c));
    c.kind = XP3_COLLATION_KIND_UCA;
    bool shifted = strstr(argv[1], "SHIFTED") != NULL;
    c.strength = shifted ? 4 : 3;
    c.alternate = shifted ? 1 : 0;
    c.max_variable = 2;

    char line[1024];
    char text[1024], prev_text[1024];
    uint32_t cps[256], prev_cps[256];
    size_t ncps = 0, prev_ncps = 0;
    unsigned char *prev_key = NULL;
    size_t prev_key_len = 0;
    size_t num_lines = 0, num_checked = 0, num_skipped = 0, num_failed = 0, line_no = 0;
    bool has_prev = false;
    while (fgets(line, sizeof(line), f))
    {
        line_no++;
        if (line[0] == '#' || line[0] == '\n') continue;
        num_lines++;
        ncps = 0;
        size_t o = 0;
        bool surrogate = false;
        for (char *p = line; *p && *p != '\n' && ncps < 256;)
        {
            char *next;
            unsigned long cp = strtoul(p, &next, 16);
            if (next == p) break;
            if (cp >= 0xD800 && cp <= 0xDFFF) surrogate = true;
            cps[ncps++] = (uint32_t)cp;
            o += encode((uint32_t)cp, text + o);
            p = next;
        }
        text[o] = 0;
        if (surrogate)
        {
            num_skipped++;
            continue;
        }
        size_t key_len;
        unsigned char *key = xp3_collation_key(&c, text, o, &key_len);
        if (!key)
        {
            printf("ERROR: line %zu: no key\n", line_no);
            num_failed++;
            continue;
        }
        if (has_prev)
        {
            int r = memcmp(prev_key, key, prev_key_len < key_len ? prev_key_len : key_len);
            if (!r) r = prev_key_len < key_len ? -1 : prev_key_len > key_len ? 1 : 0;
            if (!r)
            {
                // The UTF-8 bytes of the NFD order like its code points.
                size_t la, lb;
                char *a = xp3_normalize(prev_text, strlen(prev_text), XP3_NFD, &la);
                char *b = xp3_normalize(text, o, XP3_NFD, &lb);
                r = a && b ? strcmp(a, b) : 1;
                free(a);
                free(b);
            }
            if (r > 0)
            {
                if (num_failed < 20)
                {
                    printf("ERROR: line %zu:", line_no);
                    for (size_t i = 0; i < ncps; i++) printf(" %04X", cps[i]);
                    printf(" sorts before the line before:");
                    for (size_t i = 0; i < prev_ncps; i++) printf(" %04X", prev_cps[i]);
                    printf("\n");
                }
                num_failed++;
            }
        }
        num_checked++;
        free(prev_key);
        prev_key = key;
        prev_key_len = key_len;
        memcpy(prev_cps, cps, ncps * sizeof(uint32_t));
        prev_ncps = ncps;
        memcpy(prev_text, text, o + 1);
        has_prev = true;
    }
    free(prev_key);
    fclose(f);
    const char *name = strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1];
    printf("%s: %s collation (UCA %s): %zu lines, %zu checked, %zu skipped (surrogates), %zu failed\n",
           num_failed ? "ERROR" : "OK", name, xp3_uca_version, num_lines, num_checked, num_skipped, num_failed);
    return num_failed ? 1 : 0;
}
