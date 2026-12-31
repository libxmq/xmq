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

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Objects;
import java.util.function.Consumer;
import java.util.function.Function;

/**
 * The settings for compiling a stylesheet with {@link Xslt#compile(XMQDoc, XsltSettings)}, like XMQXsltSettings in
 * the C api: how to load imported files, where the messages and the results of xsl:result-document go, the packages
 * and what the stylesheet can read and write. All of them are optional.
 */
public final class XsltSettings
{
    /** Receives the results of xsl:result-document, like XMQXsltResultCallback in the C api. */
    public interface ResultHandler
    {
        /**
           Store a result.
           @param uri The absolute uri: the href is resolved against the output directory, see Xslt.setOutputDir.
           @param result The result.
           @param text The result serialized as the stylesheet asks for, in the encoding it asks for.
           @throws IOException if the result cannot be stored, then the transform fails.
        */
        void result(String uri, XMQDoc result, byte[] text) throws IOException;
    }

    Function<String, XMQDoc> loader_;
    Consumer<String> messages_;
    ResultHandler results_;
    final List<XMQDoc> packages_ = new ArrayList<>();
    Permissions permissions_ = new Permissions();

    /**
       Create settings that read files, print the messages on stderr and permit nothing.
    */
    public XsltSettings()
    {
    }

    /**
       Load the documents of xsl:import, xsl:include and document(), and in XSLT 3.0 also of doc() and
       collection(), with a function in place of the files. The permissions are not used for them.
       @param loader Gets the uri, which is absolute, or as written when it has a scheme, eg xmq:name. It returns
                     the document, or null if it cannot be loaded. The transform can change the document, so
                     return a new one each time.
       @return This object, for method chaining.
    */
    public XsltSettings setLoader(Function<String, XMQDoc> loader)
    {
        loader_ = loader;
        return this;
    }

    /**
       Give the messages of the compilation and the transforms (errors, warnings, xsl:message) to a function in
       place of printing them on stderr. An XsltException has the messages too.
       @param messages Gets a message, or a part of one: a message ends with a newline.
       @return This object, for method chaining.
    */
    public XsltSettings setMessages(Consumer<String> messages)
    {
        messages_ = messages;
        return this;
    }

    /**
       Give the results of xsl:result-document to a handler in place of writing files. It is called for every
       result when the whole transform has succeeded, in the order of the stylesheet. Only for XSLT 3.0,
       xsl:document of XSLT 1.1 always writes its file.
       @param results The handler.
       @return This object, for method chaining.
    */
    public XsltSettings setResults(ResultHandler results)
    {
        results_ = results;
        return this;
    }

    /**
       Add a package that xsl:use-package (XSLT 3.0) can use. The name and version are read from its xsl:package,
       the highest version that matches is used. Ignored for XSLT 1.0.
       @param doc The package, call it once for each of them. It is only read while the stylesheet is compiled.
       @return This object, for method chaining.
    */
    public XsltSettings addPackage(XMQDoc doc)
    {
        packages_.add(Objects.requireNonNull(doc));
        return this;
    }

    /**
       Set what the stylesheet can read and write. Without it only the document that is transformed, and the
       files that the stylesheet and its packages include from their own directories can be read.
       @param permissions The permissions, which are copied by the compilation, null permits nothing.
       @return This object, for method chaining.
    */
    public XsltSettings setPermissions(Permissions permissions)
    {
        permissions_ = permissions != null ? permissions : new Permissions();
        return this;
    }
}
