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

package org.libxmq.imp;

/**
 * Join the command line arguments into a single line that is parsed with the
 * xmq command line grammar xmqcli.ixml. This must be identical to the C
 * function xmq_cli_join_argv in src/main/c/xmq-cli-join.h.
 *
 * The line starts with xmq, then every argument follows separated by a single
 * space. The kind of an argument is given by its first characters, never by
 * quoting: :name and :name:resource are commands (only the resource is
 * quoted), --name and --name=value are options (only the value is quoted), -x
 * is a short option, the argument after -- or -i is a value whatever it
 * starts with, a single - is a value and anything else is a value. A value
 * that is empty or contains whitespace, a quote, a double quote or a backslash
 * is written inside double quotes, where " and \ are escaped with a backslash
 * (an empty option value is not quoted). An argument that starts with a colon
 * or a minus but is not a well formed command or option is an error.
 */
public final class CliJoin
{
    /** A command line argument that is not a well formed command or option. */
    public static final class BadArgument extends RuntimeException
    {
        private static final long serialVersionUID = 1L;

        BadArgument(String message)
        {
            super(message);
        }
    }

    private CliJoin()
    {
    }

    static boolean needs_quotes(String s, boolean is_option_value)
    {
        if (s.isEmpty()) return !is_option_value;
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\'' || c == '"' || c == '\\') return true;
        }
        return false;
    }

    static void append_value(StringBuilder sb, String s, boolean is_option_value)
    {
        if (!needs_quotes(s, is_option_value))
        {
            sb.append(s);
            return;
        }
        sb.append('"');
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (c == '"' || c == '\\') sb.append('\\');
            sb.append(c);
        }
        sb.append('"');
    }

    static boolean is_alpha(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }

    static boolean is_namechar(char c)
    {
        return is_alpha(c) || (c >= '0' && c <= '9') || c == '-' || c == '_';
    }

    /**
     * The length of the name at offset i: a letter, then letters, digits, - and _
     * With short_name set, the first can also be a digit, as in -1.
     */
    static int name_len(String s, int i, boolean short_name)
    {
        if (i >= s.length()) return 0;
        char c = s.charAt(i);
        if (!(is_alpha(c) || (short_name && c >= '0' && c <= '9'))) return 0;
        int n = 1;
        while (i + n < s.length() && is_namechar(s.charAt(i + n))) n++;
        return n;
    }

    /**
     * Join the arguments (without the program name) into a command line.
     * @param args The arguments, ie argv[1..].
     * @return The command line, starting with xmq.
     * @throws BadArgument for an argument that starts with a colon or a minus
     *         but is not a well formed command or option.
     */
    public static String join(String[] args)
    {
        StringBuilder sb = new StringBuilder("xmq");
        // The -- or -i that takes the next argument as a value, null if none.
        String next_is_value = null;
        for (String arg : args)
        {
            sb.append(' ');
            if (next_is_value != null)
            {
                // The argument after -- or -i.
                append_value(sb, arg, false);
                next_is_value = null;
            }
            else if (arg.startsWith(":"))
            {
                // A command :name or :name:resource
                int n = name_len(arg, 1, false);
                if (n == 0 || (1 + n < arg.length() && arg.charAt(1 + n) != ':'))
                {
                    throw new BadArgument("bad command " + arg + ", a command is :name or :name:resource, "
                                          + "write -- before a value that starts with a colon");
                }
                sb.append(arg, 0, 1 + n);
                if (1 + n < arg.length())
                {
                    sb.append(':');
                    append_value(sb, arg.substring(2 + n), false);
                }
            }
            else if (arg.equals("--"))
            {
                sb.append("--");
                next_is_value = arg;
            }
            else if (arg.startsWith("--"))
            {
                // An option --name or --name=value, quote only the value.
                int n = name_len(arg, 2, false);
                if (n == 0 || (2 + n < arg.length() && arg.charAt(2 + n) != '='))
                {
                    throw new BadArgument("bad option " + arg + ", an option is --name or --name=value, "
                                          + "write -- before a value that starts with a minus");
                }
                sb.append(arg, 0, 2 + n);
                if (2 + n < arg.length())
                {
                    sb.append('=');
                    append_value(sb, arg.substring(3 + n), true);
                }
            }
            else if (arg.startsWith("-") && arg.length() > 1)
            {
                // A short option -x or -lx, -i takes the next argument.
                int n = name_len(arg, 1, true);
                if (n == 0 || 1 + n != arg.length())
                {
                    throw new BadArgument("bad option " + arg + ", a short option is -x, "
                                          + "write -- before a value that starts with a minus");
                }
                sb.append(arg);
                if (arg.equals("-i")) next_is_value = arg;
            }
            else
            {
                append_value(sb, arg, false);
            }
        }
        if (next_is_value != null)
        {
            throw new BadArgument(next_is_value + " must be followed by an argument");
        }
        return sb.toString();
    }

    /**
     * Print the joined command line, used by the tests.
     * @param args The arguments to join.
     */
    public static void main(String[] args)
    {
        try
        {
            System.out.println(join(args));
        }
        catch (BadArgument e)
        {
            System.out.println("error: " + e.getMessage());
            System.exit(1);
        }
    }
}
