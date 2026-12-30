/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

/** The environment variables, those of the caller when the java daemon runs a request. */
public final class Env
{
    private Env()
    {
    }

    /**
     * Get an environment variable.
     * @param name The variable.
     * @return The value or null.
     */
    public static String get(String name)
    {
        return Daemon.getenv(name);
    }

    /**
     * All the environment variables.
     * @return The names and values.
     */
    public static java.util.Map<String, String> all()
    {
        return Daemon.environment();
    }

    /**
     * The local timezone, that of the TZ of the caller when the java daemon runs a request.
     * @return The timezone.
     */
    public static java.util.TimeZone timeZone()
    {
        String tz = Daemon.active() ? get("TZ") : null;
        if (tz == null) return java.util.TimeZone.getDefault();
        return java.util.TimeZone.getTimeZone(tz.startsWith(":") ? tz.substring(1) : tz);
    }
}
