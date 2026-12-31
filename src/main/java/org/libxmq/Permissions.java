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

package org.libxmq;

import java.nio.file.Path;

import org.libxmq.imp.xml.FilePermissions;

/**
 * The files that XPath 3.1 expressions can read and the environment variables they can get, like
 * XMQPermissions in the C api. Nothing is permitted from the start:
 *
 * <pre>
 * XPath3 xp = new XPath3().setPermissions(new Permissions().permitReading(Path.of("data")));
 * Sequence s = query.select3("doc('data/prices.xml')//price", xp);
 * </pre>
 *
 * A file is compared after links and .. have been resolved. The file that the document was parsed from can
 * always be read.
 */
public final class Permissions
{
    private final FilePermissions permissions_ = new FilePermissions();

    /**
       Create permissions where nothing is permitted.
    */
    public Permissions()
    {
    }

    /**
       Permit reading the files in a directory and below it, like xmqPermitReading.
       @param dir The directory, call it once for each directory.
       @return This object, for method chaining.
    */
    public Permissions permitReading(Path dir)
    {
        permissions_.permitReading(directory(dir));
        return this;
    }

    /**
       Permit writing files in a directory and below it, like xmqPermitWriting. An XPath 3.1 expression can only
       write files with a stylesheet, which it runs with transform().
       @param dir The directory, call it once for each directory.
       @return This object, for method chaining.
    */
    public Permissions permitWriting(Path dir)
    {
        permissions_.permitWriting(directory(dir));
        return this;
    }

    /**
       Permit reading an environment variable with environment-variable(), like xmqPermitEnvVar.
       @param name The name of the variable.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the name is empty.
    */
    public Permissions permitEnvVar(String name)
    {
        if (name.isEmpty()) throw new IllegalArgumentException("the name of the environment variable is empty");
        permissions_.permitEnvVar(name);
        return this;
    }

    /** The empty path is the current directory. */
    private static String directory(Path dir)
    {
        String s = dir.toString();
        return s.isEmpty() ? "." : s;
    }

    /** A copy for an engine. */
    FilePermissions copy()
    {
        return permissions_.copy();
    }
}
