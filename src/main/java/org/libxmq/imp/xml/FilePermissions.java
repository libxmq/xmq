/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.InvalidPathException;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * The files and environment variables that stylesheets, XPath 3.1 expressions and schemas may use, a
 * port of permissions.c. Nothing is permitted from the start. The engines take null as everything is
 * permitted, for the tests that run them directly.
 */
public final class FilePermissions
{
    /** What a file is read for (XmqReadKind). */
    public enum Kind
    {
        /** xsl:include, xsl:import, xs:include...: permitted beside a named file. */
        INCLUDE,
        /** Everything else. */
        DOCUMENT
    }

    // Directories.
    private final List<String> reading = new ArrayList<>(), writing = new ArrayList<>();
    private final Set<String> envVars = new HashSet<>();
    // The files named by the user, and the real paths of those that were included.
    private final List<String> named = new ArrayList<>();
    private final Set<Path> included = new HashSet<>();
    private String source;
    private String loaderPrefix;
    private boolean refused;

    /** Nothing is permitted. */
    public FilePermissions()
    {
    }

    /** Permit reading in the directory and below it. */
    public void permitReading(String dir)
    {
        reading.add(dir);
    }

    /** Permit writing in the directory and below it. */
    public void permitWriting(String dir)
    {
        writing.add(dir);
    }

    /** Permit reading the environment variable. */
    public void permitEnvVar(String name)
    {
        envVars.add(name);
    }

    /** A copy without the source and the included files. */
    // xmq_permissions_copy
    public FilePermissions copy()
    {
        FilePermissions p = new FilePermissions();
        p.reading.addAll(reading);
        p.writing.addAll(writing);
        p.envVars.addAll(envVars);
        p.named.addAll(named);
        p.loaderPrefix = loaderPrefix;
        return p;
    }

    /** The url (a path or a file: uri, or null) is a stylesheet, package or schema named by the user: the
        file can be read, and the files in the same directory can be included. */
    // xmq_permissions_add_named
    public void addNamed(String url)
    {
        String file = urlFile(url);
        if (file != null) named.add(file);
    }

    /** The url of the source document, which can be read. It replaces the source before it. */
    // xmq_permissions_set_source
    public void setSource(String url)
    {
        source = urlFile(url);
    }

    /** Only ask the loader of the program for the uris with this prefix, the others are read as files. */
    // xmq_permissions_set_loader_prefix
    public void setLoaderPrefix(String prefix)
    {
        loaderPrefix = prefix;
    }

    /** Whether the loader of the program reads the uri. */
    // xmq_permissions_uses_loader
    public static boolean usesLoader(FilePermissions p, String uri)
    {
        return p == null || p.loaderPrefix == null || uri.startsWith(p.loaderPrefix);
    }

    /** Whether the file can be read, always when p is null. */
    // xmq_permits_reading
    public static boolean permitsReading(FilePermissions p, Kind kind, String file)
    {
        if (p == null) return true;
        Path real = resolve(file);
        boolean ok = false;
        if (real != null)
        {
            ok = isBelowAny(real, p.reading) || isFile(real, p.source) || p.included.contains(real);
            for (String n : p.named) ok = ok || isFile(real, n);
            if (!ok && kind == Kind.INCLUDE)
            {
                for (String n : p.named) ok = ok || isBeside(real, n);
                // An included file can be read again, document('') in it reads the file itself.
                if (ok) p.included.add(real);
            }
        }
        if (!ok) p.refused = true;
        return ok;
    }

    /** Whether the file can be written, output_dir (or null) is permitted too. */
    // xmq_permits_writing
    public static boolean permitsWriting(FilePermissions p, String file, String output_dir)
    {
        if (p == null) return true;
        Path real = resolve(file);
        String dir = urlFile(output_dir);
        boolean ok = real != null && (isBelowAny(real, p.writing) || (dir != null && isBelow(real, dir)));
        if (!ok) p.refused = true;
        return ok;
    }

    /** Whether the environment variable can be read. */
    // xmq_permits_env_var
    public static boolean permitsEnvVar(FilePermissions p, String name)
    {
        return p == null || p.envVars.contains(name);
    }

    /** Whether something was refused since the last call. */
    // xmq_permissions_take_refused
    public boolean takeRefused()
    {
        boolean r = refused;
        refused = false;
        return r;
    }

    /** The path without links and .., also of something that does not exist: then it is the real path
        of the directory above that exists and the names below it. null when that is not possible. */
    // perm_resolve
    private static Path resolve(String file)
    {
        if (file == null || file.isEmpty()) return null;
        try
        {
            return resolve(Path.of(file));
        }
        catch (InvalidPathException e)
        {
            return null;
        }
    }

    private static Path resolve(Path path)
    {
        try
        {
            return path.toRealPath();
        }
        catch (IOException e)
        {
            // It exists, but not what it leads to: a link to a file that a write would make somewhere else.
            if (Files.exists(path, LinkOption.NOFOLLOW_LINKS)) return null;
        }
        Path name = path.getFileName();
        if (name == null || name.toString().equals("..")) return null;
        Path above = path.getParent();
        Path dir = resolve(above != null ? above : Path.of(""));
        if (dir == null || name.toString().equals(".")) return dir;
        return dir.resolve(name);
    }

    /** Whether the resolved file is the directory, or in or below it. */
    // perm_is_below
    private static boolean isBelow(Path file, String directory)
    {
        Path dir = resolve(directory);
        return dir != null && file.startsWith(dir);
    }

    // perm_is_below_any
    private static boolean isBelowAny(Path file, List<String> directories)
    {
        for (String d : directories) if (isBelow(file, d)) return true;
        return false;
    }

    // perm_is_file
    private static boolean isFile(Path file, String other)
    {
        return other != null && file.equals(resolve(other));
    }

    /** Whether the resolved file is in the same directory as the named file. */
    // perm_is_beside
    private static boolean isBeside(Path file, String named)
    {
        // Stdin, a pipe of the shell or a file descriptor has no directory of its own.
        if (named.startsWith("/dev/") || named.startsWith("/proc/")) return false;
        try
        {
            Path above = Path.of(named).getParent();
            Path dir = resolve(above != null ? above : Path.of(""));
            return dir != null && dir.equals(file.getParent());
        }
        catch (InvalidPathException e)
        {
            return false;
        }
    }

    /** The path of the url of a document, null when it is not a file. */
    // perm_url_file
    private static String urlFile(String url)
    {
        if (url == null || url.isEmpty() || url.equals("-")) return null;
        if (!url.startsWith("file:")) return url;
        url = url.substring(5);
        if (url.startsWith("//localhost/")) url = url.substring(11);
        else if (url.startsWith("//")) url = url.substring(2);
        if (File.separatorChar == '\\' && url.length() > 2 && url.charAt(0) == '/' && url.charAt(2) == ':') url = url.substring(1);
        return XmlUri.unescapeString(url, -1);
    }
}
