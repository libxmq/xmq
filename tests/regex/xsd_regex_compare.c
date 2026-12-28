/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

   Compare the regular expressions of XPath 3.1 (parts/xml_xpath31_regex.c) in their XSD
   mode with the XSD regular expressions of parts/xml_xsd10_regexp.c (the libxml2 automaton),
   for tests/test_regex_xsd.sh. Both must accept and reject the same expressions and give
   the same whole string matches.

   The expressions are those of the libxml2 suite (tests/libxml2/test/regexp, with their
   strings) and a generated corpus: structured expressions built from characters, escapes,
   categories, blocks, classes, groups, alternations and quantifiers, and token soups for
   the error paths, each matched against strings generated from its characters.

   Every case is classified, one line per case in the results file:
     SAME           both reject, or both accept and give the same matches
     LIMIT          the backtracking matcher gave up (step limit), xml_xsd10_regexp did not
     DIFF_COMPILE   one accepts the expression and the other rejects it
     DIFF_MATCH     both accept it but a string matches in one only
   A DIFF that a line of the expected differences file covers is reported as EXPECTED.
   The lines (# starts a comment) are:
     error: TEXT     xml_xsd10_regexp accepts the expression, the error of xml_xpath31_regex
                     contains TEXT
     accepts: TEXT   xml_xsd10_regexp rejects the expression, it contains TEXT
     match: EXPR     the matches of the expression EXPR differ
   The exit code is 1 when there is an unexpected DIFF.

   Usage: xsd_regex_compare regexp_dir count:seed expected_differences results
*/

#include"test_filter.h"
#include"xmq.h"
#include"parts/xml_xsd10_regexp.h"
#include"parts/xml_xpath31_regex.h"

#include<dirent.h>
#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>

typedef struct
{
    char **lines;
    size_t n;
} Lines;

static Lines expected_;
static FILE *results_;
static long n_same_, n_limit_, n_diff_, n_expected_;

static bool is_expected(const char *verdict, const char *pattern, bool a_accepts, const char *msg)
{
    for (size_t i = 0; i < expected_.n; i++)
    {
        const char *l = expected_.lines[i];
        if (!strcmp(verdict, "DIFF_COMPILE") && a_accepts && !strncmp(l, "error: ", 7) && strstr(msg, l + 7)) return true;
        if (!strcmp(verdict, "DIFF_COMPILE") && !a_accepts && !strncmp(l, "accepts: ", 9) && strstr(pattern, l + 9)) return true;
        if (!strcmp(verdict, "DIFF_MATCH") && !strncmp(l, "match: ", 7) && !strcmp(l + 7, pattern)) return true;
    }
    return false;
}

static void print_escaped(FILE *f, const char *s)
{
    for (; *s; s++)
    {
        if (*s == '\n') fputs("\\n", f);
        else if (*s == '\r') fputs("\\r", f);
        else if (*s == '\t') fputs("\\t", f);
        else fputc(*s, f);
    }
}

/** The string with \n, \r and \t escaped, for the results file. */
static const char *escaped(const char *s, char *out, size_t size)
{
    size_t n = 0;
    for (; *s && n + 3 < size; s++)
    {
        const char *e = *s == '\n' ? "\\n" : *s == '\r' ? "\\r" : *s == '\t' ? "\\t" : NULL;
        if (e)
        {
            out[n++] = e[0];
            out[n++] = e[1];
        }
        else out[n++] = *s;
    }
    out[n] = 0;
    return out;
}

static void quiet_error(void *data, const char *message, const char *regexp, int index)
{
    (void)data; (void)message; (void)regexp; (void)index;
}

/** Compare one expression on the strings. */
// The file of the suite is selected by FILTER, then all its expressions are.
static bool file_selected_;
static long n_skipped_;

static void compare(const char *pattern, char **strings, size_t num)
{
    if (!file_selected_ && !test_selected(pattern))
    {
        n_skipped_++;
        return;
    }
    XmlXsd10Regexp *a = xml_xsd10_regexp_compile_with_errors(pattern, quiet_error, NULL);
    Xp3RegexStatus status;
    char msg[256];
    Xp3Regex *b = xp3_regex_compile(pattern, NULL, XP3_RE_XSD, &status, msg, sizeof(msg));
    const char *verdict = "SAME";
    char detail[512] = "";
    char text[256];
    if ((a == NULL) != (b == NULL))
    {
        verdict = "DIFF_COMPILE";
        snprintf(detail, sizeof(detail), "xml_xsd10_regexp %s, xml_xpath31_regex %s", a ? "accepts" : "rejects", b ? "accepts" : msg);
    }
    else if (a && b)
    {
        for (size_t i = 0; i < num; i++)
        {
            int ra = xml_xsd10_regexp_exec(a, strings[i]);
            int rb = xp3_regex_match_whole(b, strings[i], strlen(strings[i]), &status);
            if (rb < 0)
            {
                verdict = "LIMIT";
                snprintf(detail, sizeof(detail), "on \"%s\"", escaped(strings[i], text, sizeof(text)));
                break;
            }
            if ((ra == 1) != (rb == 1))
            {
                verdict = "DIFF_MATCH";
                snprintf(detail, sizeof(detail), "\"%s\": xml_xsd10_regexp %d, xml_xpath31_regex %d", escaped(strings[i], text, sizeof(text)), ra, rb);
                break;
            }
        }
    }
    bool a_accepts = a != NULL;
    if (b) msg[0] = 0;
    if (a) xml_xsd10_regexp_free(a);
    if (b) xp3_regex_free(b);
    if (!strcmp(verdict, "SAME")) n_same_++;
    else if (!strcmp(verdict, "LIMIT")) n_limit_++;
    else if (is_expected(verdict, pattern, a_accepts, msg))
    {
        n_expected_++;
        verdict = "EXPECTED";
    }
    else
    {
        n_diff_++;
        if (n_diff_ <= 30)
        {
            printf("UNEXPECTED %s ", verdict);
            print_escaped(stdout, pattern);
            printf(" %s\n", detail);
        }
    }
    fprintf(results_, "%s ", verdict);
    print_escaped(results_, pattern);
    fprintf(results_, " %s\n", detail);
}

// The libxml2 suite ///////////////////////////////////////////////////////////////////////

/** A file of test/regexp: "=>expression" lines, each followed by strings. */
static void suite_file(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[8192];
    char *pattern = NULL;
    char **strings = NULL;
    size_t num = 0;
    for (;;)
    {
        bool more = fgets(line, sizeof(line), f) != NULL;
        if (more)
        {
            size_t len = strlen(line);
            while (len && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
        }
        if (!more || (line[0] == '=' && line[1] == '>'))
        {
            if (pattern) compare(pattern, strings, num);
            free(pattern);
            for (size_t i = 0; i < num; i++) free(strings[i]);
            free(strings);
            pattern = NULL;
            strings = NULL;
            num = 0;
            if (!more) break;
            pattern = strdup(line + 2);
            continue;
        }
        if (!pattern || line[0] == '#') continue;
        strings = (char**)realloc(strings, (num + 1) * sizeof(char*));
        strings[num++] = strdup(line);
    }
    fclose(f);
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const*)a, *(char *const*)b);
}

static void run_suite(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    char *names[256];
    size_t n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < 256) if (e->d_name[0] != '.') names[n++] = strdup(e->d_name);
    closedir(d);
    qsort(names, n, sizeof(char*), compare_names);
    for (size_t i = 0; i < n; i++)
    {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        file_selected_ = test_selected(path);
        suite_file(path);
        free(names[i]);
    }
}

// The generated corpus ////////////////////////////////////////////////////////////////////

static uint64_t rng_ = 1;

static uint32_t rnd(void)
{
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 7;
    rng_ ^= rng_ << 17;
    return (uint32_t)(rng_ >> 11);
}

static int rn(int n)
{
    return (int)(rnd() % (uint32_t)n);
}

typedef struct
{
    char *s;
    size_t n, cap;
} Buf;

static void add(Buf *b, const char *s)
{
    size_t len = strlen(s);
    if (b->n + len + 1 > b->cap)
    {
        while (b->n + len + 1 > b->cap) b->cap = b->cap ? b->cap * 2 : 64;
        b->s = (char*)realloc(b->s, b->cap);
    }
    memcpy(b->s + b->n, s, len + 1);
    b->n += len;
}

static const char *chars_[] = { "a", "b", "c", "x", "1", "9", "-", "^", "$", "é", "Ω", "中", " ", "_", ":", "#" };
static const char *escapes_[] =
{
    "\\d", "\\D", "\\w", "\\W", "\\s", "\\S", "\\i", "\\I", "\\c", "\\C", "\\n", "\\t", "\\.", "\\-",
    "\\^", "\\\\", "\\|", "\\[", "\\]", "\\{", "\\}", "\\(", "\\)", "\\*", "\\+", "\\?",
    "\\p{L}", "\\p{Lu}", "\\p{Ll}", "\\p{Nd}", "\\p{N}", "\\p{P}", "\\p{Z}", "\\p{S}", "\\p{C}", "\\p{Cn}",
    "\\P{L}", "\\P{Lu}", "\\p{IsBasicLatin}", "\\p{IsGreek}", "\\P{IsBasicLatin}", "\\p{IsCJKUnifiedIdeographs}",
};
static const char *class_items_[] =
{
    "a", "b", "x", "a-c", "0-9", "a-z", "\\d", "\\s", "\\w", "\\p{Lu}", "\\-", "\\]", "é", "α-ω", "^", "$",
};
static const char *quantifiers_[] = { "?", "*", "+", "{2}", "{1,3}", "{2,}", "{0,1}", "{0}", "{3,2}", "{,2}" };

static void gen_alt(Buf *b, int depth);

static void gen_atom(Buf *b, int depth)
{
    switch (rn(depth > 2 ? 4 : 6))
    {
    case 0: case 1:
        add(b, chars_[rn(sizeof(chars_) / sizeof(chars_[0]))]);
        break;
    case 2:
        add(b, escapes_[rn(sizeof(escapes_) / sizeof(escapes_[0]))]);
        break;
    case 3:
    {
        add(b, "[");
        if (rn(3) == 0) add(b, "^");
        if (rn(6) == 0) add(b, "-");
        int n = 1 + rn(3);
        for (int i = 0; i < n; i++) add(b, class_items_[rn(sizeof(class_items_) / sizeof(class_items_[0]))]);
        if (rn(6) == 0) add(b, "-");
        if (rn(5) == 0)
        {
            add(b, "-[");
            add(b, class_items_[rn(sizeof(class_items_) / sizeof(class_items_[0]))]);
            add(b, "]");
        }
        add(b, "]");
        break;
    }
    case 4:
        add(b, ".");
        break;
    default:
        add(b, "(");
        gen_alt(b, depth + 1);
        add(b, ")");
        break;
    }
    if (rn(3) == 0) add(b, quantifiers_[rn(sizeof(quantifiers_) / sizeof(quantifiers_[0]))]);
}

static void gen_alt(Buf *b, int depth)
{
    int branches = rn(4) == 0 ? 2 + rn(2) : 1;
    for (int i = 0; i < branches; i++)
    {
        if (i) add(b, "|");
        int pieces = rn(4);
        for (int k = 0; k < pieces; k++) gen_atom(b, depth);
    }
}

static const char *soup_[] =
{
    "(", ")", "[", "]", "{", "}", "|", "*", "+", "?", ".", "\\", "-", "^", "a", "b", "1", ",", "\\p{", "\\p{Lu}",
    "\\x", "\\1", "(?:", "{2", "2}", "[^", "-[", "\\P{Is", "Foo}",
};

static void gen_soup(Buf *b)
{
    int n = 1 + rn(6);
    for (int i = 0; i < n; i++) add(b, soup_[rn(sizeof(soup_) / sizeof(soup_[0]))]);
}

/** Strings from the characters of the corpus, more likely those of the expression. */
static char **gen_strings(const char *pattern, size_t *num)
{
    static const char *extra[] = { "a", "b", "c", "x", "1", "9", "-", " ", "é", "Ω", "中", "A", "Z", "_", ":", "\n", "^", "$" };
    size_t n = 24;
    char **r = (char**)malloc(n * sizeof(char*));
    for (size_t i = 0; i < n; i++)
    {
        Buf b = { NULL, 0, 0 };
        add(&b, "");
        int len = rn(7);
        for (int k = 0; k < len; k++)
        {
            size_t plen = strlen(pattern);
            if (plen && rn(2) == 0)
            {
                // A character of the expression itself.
                size_t at = (size_t)rn((int)plen);
                while (at > 0 && ((unsigned char)pattern[at] & 0xC0) == 0x80) at--;
                size_t cl = 1;
                while (pattern[at + cl] && ((unsigned char)pattern[at + cl] & 0xC0) == 0x80) cl++;
                char ch[8] = { 0 };
                memcpy(ch, pattern + at, cl);
                add(&b, ch);
            }
            else add(&b, extra[rn(sizeof(extra) / sizeof(extra[0]))]);
        }
        r[i] = b.s;
    }
    *num = n;
    return r;
}

static void run_generated(long count, uint64_t seed)
{
    file_selected_ = false;
    rng_ = seed ? seed : 1;
    for (long i = 0; i < count; i++)
    {
        Buf b = { NULL, 0, 0 };
        add(&b, "");
        if (rn(5) == 0) gen_soup(&b);
        else gen_alt(&b, 0);
        size_t num;
        char **strings = gen_strings(b.s, &num);
        compare(b.s, strings, num);
        for (size_t k = 0; k < num; k++) free(strings[k]);
        free(strings);
        free(b.s);
    }
}

static Lines read_lines(const char *file)
{
    Lines l = { NULL, 0 };
    FILE *f = fopen(file, "r");
    if (!f) return l;
    char line[8192];
    while (fgets(line, sizeof(line), f))
    {
        size_t len = strlen(line);
        while (len && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = 0;
        if (!len || line[0] == '#') continue;
        l.lines = (char**)realloc(l.lines, (l.n + 1) * sizeof(char*));
        l.lines[l.n++] = strdup(line);
    }
    fclose(f);
    return l;
}

int main(int argc, char **argv)
{
    if (argc < 5)
    {
        fprintf(stderr, "Usage: xsd_regex_compare regexp_dir count:seed expected_differences results\n");
        return 2;
    }
    long count = 20000;
    unsigned long long seed = 1;
    sscanf(argv[2], "%ld:%llu", &count, &seed);
    expected_ = read_lines(argv[3]);
    results_ = fopen(argv[4], "w");
    if (!results_)
    {
        fprintf(stderr, "xsd_regex_compare: cannot write %s\n", argv[4]);
        return 2;
    }
    run_suite(argv[1]);
    run_generated(count, seed);
    fclose(results_);
    printf("XSD regex comparison: %ld SAME, %ld LIMIT, %ld EXPECTED, %ld unexpected\n", n_same_, n_limit_, n_expected_, n_diff_);
    test_write_counts(n_same_ + n_limit_ + n_expected_, n_diff_, n_skipped_);
    return n_diff_ ? 1 : 0;
}
