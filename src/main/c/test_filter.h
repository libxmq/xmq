/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* Selecting and counting the cases of the test programs, the C version of tests/count.sh which
   describes the environment variables. Only for tests, not a part of the library. */

#ifndef TEST_FILTER_H
#define TEST_FILTER_H

#include<stdbool.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#ifndef PLATFORM_WINAPI
#include<regex.h>
#endif

/** Are all the cases to be run. */
static inline bool test_all_selected(void)
{
    const char *c = getenv("XMQ_TEST_COUNT_ONLY");
    const char *f = getenv("XMQ_TEST_FILTER");
    return !(c && !strcmp(c, "true")) && !(f && *f);
}

/** Does the name match the extended regular expression in XMQ_TEST_FILTER (on windows: does it
    contain it), or is there no filter. */
static inline bool test_selected(const char *name)
{
    if (test_all_selected()) return true;
    const char *c = getenv("XMQ_TEST_COUNT_ONLY");
    if (c && !strcmp(c, "true")) return false;
    const char *f = getenv("XMQ_TEST_FILTER");
#ifdef PLATFORM_WINAPI
    return strstr(name, f) != NULL;
#else
    static regex_t re;
    static bool compiled = false;
    if (!compiled)
    {
        if (regcomp(&re, f, REG_EXTENDED | REG_NOSUB) != 0)
        {
            fprintf(stderr, "ERROR: the FILTER %s is not a regular expression\n", f);
            exit(2);
        }
        compiled = true;
    }
    return regexec(&re, name, 0, NULL, 0) == 0;
#endif
}

/** Add to the counts of the run, called once at the end of a test program. */
static inline void test_write_counts(long ok, long failed, long skipped)
{
    const char *file = getenv("XMQ_TEST_COUNTS");
    if (!file || !*file) return;
    FILE *f = fopen(file, "a");
    if (!f) return;
    fprintf(f, "ok %ld\nfailed %ld\nskipped %ld\n", ok, failed, skipped);
    fclose(f);
}

#endif
