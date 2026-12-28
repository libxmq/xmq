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
}
