/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

#ifndef XMQ_CLI_JOIN_H
#define XMQ_CLI_JOIN_H

/*
  Join the command line arguments into a single line that is parsed with the
  xmq command line grammar xmqcli.ixml. The line starts with xmq (not argv[0]),
  then every argument follows separated by a single space.

  The kind of an argument is given by its first characters, never by quoting:
    :name and :name:resource   a command, only the resource is quoted
    --name and --name=value    an option, only the value is quoted
    -x -lx                     a short option
    --                         the next argument is a value, whatever it starts with
    -i                         the next argument is the content to parse, as it is
    -                          a value (stdin)
    anything else              a value
  A value that is empty or contains whitespace, a quote, a double quote or a
  backslash is written inside double quotes, where " and \ are escaped with a
  backslash (an empty option value is not quoted). An argument that starts with
  a colon or a minus but is not a well formed command or option is an error, it
  is never quoted into a value.

  The Java version is org.libxmq.imp.CliJoin, the two must be identical.
  The returned string is malloced and must be freed by the caller. On an error
  NULL is returned and the message is written to error.
*/

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool xmq_cli_join_needs_quotes(const char *s, bool is_option_value)
{
    if (*s == 0) return !is_option_value;
    for (const char *i = s; *i; ++i)
    {
        char c = *i;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\'' || c == '"' || c == '\\') return true;
    }
    return false;
}

static char *xmq_cli_join_append(char *o, const char *s, size_t n)
{
    memcpy(o, s, n);
    return o + n;
}

static char *xmq_cli_join_append_value(char *o, const char *s, bool is_option_value)
{
    if (!xmq_cli_join_needs_quotes(s, is_option_value)) return xmq_cli_join_append(o, s, strlen(s));
    *o++ = '"';
    for (const char *i = s; *i; ++i)
    {
        if (*i == '"' || *i == '\\') *o++ = '\\';
        *o++ = *i;
    }
    *o++ = '"';
    return o;
}

static bool xmq_cli_join_is_alpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool xmq_cli_join_is_namechar(char c)
{
    return xmq_cli_join_is_alpha(c) || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

/* The length of the name at s: a letter, then letters, digits, - and _
   With short set, the first can also be a digit, as in -1. */
static size_t xmq_cli_join_name_len(const char *s, bool short_name)
{
    if (!(xmq_cli_join_is_alpha(*s) || (short_name && *s >= '0' && *s <= '9'))) return 0;
    size_t n = 1;
    while (xmq_cli_join_is_namechar(s[n])) n++;
    return n;
}

static char *xmq_cli_join_argv(int argc, const char **argv, char *error, size_t error_size)
{
    // Worst case every char is escaped, plus quotes and a space per argument.
    size_t len = 4;
    for (int i = 1; i < argc; ++i) len += 2*strlen(argv[i]) + 3;
    char *out = (char*)malloc(len);
    char *o = out;
    o = xmq_cli_join_append(o, "xmq", 3);
    // The -- or -i that takes the next argument as a value, NULL if none.
    const char *next_is_value = NULL;
    for (int i = 1; i < argc; ++i)
    {
        const char *arg = argv[i];
        *o++ = ' ';
        if (next_is_value)
        {
            // The argument after -- or -i.
            o = xmq_cli_join_append_value(o, arg, false);
            next_is_value = NULL;
        }
        else if (arg[0] == ':')
        {
            // A command :name or :name:resource
            size_t n = xmq_cli_join_name_len(arg+1, false);
            if (n == 0 || (arg[1+n] != 0 && arg[1+n] != ':'))
            {
                snprintf(error, error_size, "bad command %s, a command is :name or :name:resource, "
                         "write -- before a value that starts with a colon", arg);
                free(out);
                return NULL;
            }
            o = xmq_cli_join_append(o, arg, 1+n);
            if (arg[1+n] == ':')
            {
                *o++ = ':';
                o = xmq_cli_join_append_value(o, arg+2+n, false);
            }
        }
        else if (arg[0] == '-' && arg[1] == '-' && arg[2] == 0)
        {
            o = xmq_cli_join_append(o, "--", 2);
            next_is_value = arg;
        }
        else if (arg[0] == '-' && arg[1] == '-')
        {
            // An option --name or --name=value, quote only the value.
            size_t n = xmq_cli_join_name_len(arg+2, false);
            if (n == 0 || (arg[2+n] != 0 && arg[2+n] != '='))
            {
                snprintf(error, error_size, "bad option %s, an option is --name or --name=value, "
                         "write -- before a value that starts with a minus", arg);
                free(out);
                return NULL;
            }
            o = xmq_cli_join_append(o, arg, 2+n);
            if (arg[2+n] == '=')
            {
                *o++ = '=';
                o = xmq_cli_join_append_value(o, arg+3+n, true);
            }
        }
        else if (arg[0] == '-' && arg[1] != 0)
        {
            // A short option -x or -lx, -i takes the next argument.
            size_t n = xmq_cli_join_name_len(arg+1, true);
            if (n == 0 || arg[1+n] != 0)
            {
                snprintf(error, error_size, "bad option %s, a short option is -x, "
                         "write -- before a value that starts with a minus", arg);
                free(out);
                return NULL;
            }
            o = xmq_cli_join_append(o, arg, 1+n);
            if (!strcmp(arg, "-i")) next_is_value = arg;
        }
        else
        {
            o = xmq_cli_join_append_value(o, arg, false);
        }
    }
    if (next_is_value)
    {
        snprintf(error, error_size, "%s must be followed by an argument", next_is_value);
        free(out);
        return NULL;
    }
    *o = 0;
    return out;
}

#endif // XMQ_CLI_JOIN_H
