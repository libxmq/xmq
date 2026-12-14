/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.earley;

/**
 * The environment variable XMQ_EARLEY_SETTINGS turns optimizations of the Earley parser on
 * (+name) or off (-name), to measure what they bring, eg XMQ_EARLEY_SETTINGS="-cores +lookahead".
 * The settings are separated by spaces or commas, a later setting overrides an earlier one, and
 * an unknown setting is an error, with the same message as read_earley_settings in yaep.c.
 *
 * The settings name optimizations of the C parser:
 * - cores:     share the state set cores between sets (default on).
 * - goto:      jump to the set built before for the same set, token and next token (default off).
 * - lookahead: drop a dotted rule whose lookahead bitset does not contain the next token (default off).
 * - stats:     print the statistics of every parse on stderr (default off).
 * This parser is a plain Earley parser without any of them, so they are read and checked but change
 * nothing here.
 */
public final class EarleySettings
{
    /** Share the state set cores (C only). */
    public final boolean cores;
    /** Jump to a cached set (C only). */
    public final boolean go_to;
    /** Filter dotted rules with the lookahead bitsets (C only). */
    public final boolean lookahead;
    /** Print the statistics of every parse (C only). */
    public final boolean stats;

    private EarleySettings(boolean cores, boolean go_to, boolean lookahead, boolean stats)
    {
        this.stats = stats;
        this.cores = cores;
        this.go_to = go_to;
        this.lookahead = lookahead;
    }

    /** Read the settings from the environment.
     * @return the settings
     * @throws IllegalArgumentException with the message of the C parser for an unknown setting */
    public static EarleySettings read()
    {
        return parse(System.getenv("XMQ_EARLEY_SETTINGS"));
    }

    /** Parse settings.
     * @param settings the value of XMQ_EARLEY_SETTINGS, null gives the defaults
     * @return the settings
     * @throws IllegalArgumentException with the message of the C parser for an unknown setting */
    public static EarleySettings parse(String settings)
    {
        boolean cores = true;
        boolean go_to = false;
        boolean lookahead = false;
        boolean stats = false;
        if (settings == null) return new EarleySettings(cores, go_to, lookahead, stats);

        int i = 0;
        int n = settings.length();
        while (i < n)
        {
            char c = settings.charAt(i);
            if (c == ' ' || c == ',')
            {
                i++;
                continue;
            }
            int start = i;
            while (i < n && settings.charAt(i) != ' ' && settings.charAt(i) != ',') i++;
            String setting = settings.substring(start, i);
            boolean on = setting.charAt(0) == '+';
            boolean sign = on || setting.charAt(0) == '-';
            String name = setting.substring(1);

            if (sign && name.equals("cores"))
            {
                cores = on;
            }
            else if (sign && name.equals("goto"))
            {
                go_to = on;
            }
            else if (sign && name.equals("lookahead"))
            {
                lookahead = on;
            }
            else if (sign && name.equals("stats"))
            {
                stats = on;
            }
            else
            {
                throw new IllegalArgumentException("XMQ_EARLEY_SETTINGS: unknown setting \"" + setting
                                                   + "\", expected +cores, -cores, +goto, -goto, +lookahead, -lookahead, +stats or -stats");
            }
        }
        return new EarleySettings(cores, go_to, lookahead, stats);
    }
}
