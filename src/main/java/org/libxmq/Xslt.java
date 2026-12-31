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

import java.util.ArrayList;
import java.util.List;
import java.util.Objects;
import java.util.function.Consumer;
import java.util.function.Function;

import org.libxmq.imp.XsltEngine;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.xslt30.Xslt30Command;

/**
 * A compiled XSLT stylesheet, like XMQXslt in the C api. The version attribute of the stylesheet chooses the engine:
 * XSLT 1.0 for 1.0 and 1.1, XSLT 3.0 for 2.0 and later.
 *
 * <pre>
 * XMQDoc sheet = new XMQ().parseFile(Path.of("page.xslq"), new InputSettings().setTrimNone(true));
 * Xslt xslt = Xslt.compile(sheet).setParam("title", "My page");
 * XMQDoc page = xslt.transform(doc);
 * Files.write(Path.of("page.html"), xslt.save(page));
 * </pre>
 *
 * The relative uris in the stylesheet (xsl:import, xsl:include, document()) are relative to its file, when it was
 * parsed from one, else to the current directory.
 *
 * The messages are printed on stderr, see {@link XsltSettings#setMessages}. One thread at a time can use an Xslt and
 * the documents that it uses. A stylesheet that recurses deeply needs a thread with a large stack.
 */
public final class Xslt
{
    private final XsltEngine engine_;
    private final StringBuilder messages_ = new StringBuilder(); // Of the current compilation, transform or save.

    private Xslt(XsltSettings settings)
    {
        Consumer<String> to = settings.messages_ != null ? settings.messages_ : m -> System.err.print(m);
        Function<String, XMQDoc> loader = settings.loader_;
        XsltSettings.ResultHandler results = settings.results_;
        Function<String, XmlDocument> load = loader == null ? null : uri -> (XmlDocument)loader.apply(uri);
        Xslt30Command.Results store = results == null ? null : (uri, result, text) -> results.result(uri, result, text);
        engine_ = new XsltEngine(load, settings.permissions_.copy(), m -> message(to, m), store);
    }

    private void message(Consumer<String> to, String m)
    {
        messages_.append(m);
        to.accept(m);
    }

    /** The exception for the messages of what just failed. */
    private XsltException failed(String what)
    {
        String m = messages_.toString().stripTrailing();
        return new XsltException(m.isEmpty() ? what : m, engine_.errorCode());
    }

    /**
       Compile a stylesheet, which permits it to read and write nothing.
       @param stylesheet The stylesheet, which is not changed and not used afterwards. Parse it with
                         setTrimNone(true) to keep all its whitespace.
       @return The compiled stylesheet.
       @throws XsltException if there is an error in the stylesheet.
    */
    public static Xslt compile(XMQDoc stylesheet) throws XsltException
    {
        return compile(stylesheet, null);
    }

    /**
       Compile a stylesheet with settings, like xmqCompileXslt in the C api.
       @param stylesheet The stylesheet, see compile(XMQDoc).
       @param settings The loader, messages, results, packages and permissions, null for the defaults.
       @return The compiled stylesheet.
       @throws XsltException if there is an error in the stylesheet.
    */
    public static Xslt compile(XMQDoc stylesheet, XsltSettings settings) throws XsltException
    {
        XsltSettings s = settings != null ? settings : new XsltSettings();
        Xslt x = new Xslt(s);
        List<XmlDocument> packages = new ArrayList<>();
        for (XMQDoc p : s.packages_) packages.add((XmlDocument)p);
        if (!x.engine_.compile((XmlDocument)Objects.requireNonNull(stylesheet), packages)) throw x.failed("the stylesheet cannot be compiled");
        return x;
    }

    private static String checkName(String name)
    {
        if (name.isEmpty()) throw new IllegalArgumentException("a name cannot be empty");
        return name;
    }

    private void needs3(String what)
    {
        if (!engine_.isLater()) throw new IllegalStateException(what + " needs a stylesheet of version 2.0 or later");
    }

    /**
       Set a top level parameter of the stylesheet to a string.
       @param name The name. A name in a namespace is written {uri}local. One that the stylesheet does not
                   declare is ignored.
       @param value The string. An earlier value of the parameter is replaced.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the name is empty.
    */
    public Xslt setParam(String name, String value)
    {
        engine_.setParam(checkName(name), Objects.requireNonNull(value));
        return this;
    }

    /**
       Set a top level parameter of the stylesheet to the value of an XPath expression (like NAME:=VALUE on the
       command line).
       @param name The name, see setParam.
       @param xpath The expression, XPath 1.0 or 3.1 as the version of the stylesheet. It is evaluated by each
                    transform, and an error in it is an error of the transform.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the name is empty.
    */
    public Xslt setParamXPath(String name, String xpath)
    {
        engine_.setParamXPath(checkName(name), Objects.requireNonNull(xpath));
        return this;
    }

    /**
       Set a top level parameter of the stylesheet to a document (like NAME@=FILE on the command line), like
       xmqSetXsltParamDoc in the C api.
       @param name The name, see setParam.
       @param doc The document, which is not changed and not copied.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the name is empty.
    */
    public Xslt setParamDoc(String name, XMQDoc doc)
    {
        engine_.setParamDoc(checkName(name), (XmlDocument)Objects.requireNonNull(doc));
        return this;
    }

    /**
       Start the transforms with a template, or with the template rules of a mode, like xmqSetXsltStart in the C
       api. Without it, or with null for both, a transform starts with the template rules of the default mode. A
       name in a namespace is written {uri}local.
       @param template The named template, the document is its context item. One that does not exist is the
                       error XTDE0040 of the transform. Null to start with a mode.
       @param mode The mode, the document is matched with its template rules. One that does not exist is the
                   error XTDE0045 of the transform. Null to start with a template.
       @return This object, for method chaining.
       @throws IllegalArgumentException if a name is empty, or both are given.
       @throws IllegalStateException if the stylesheet has the version 1.0.
    */
    public Xslt setStart(String template, String mode)
    {
        needs3("setStart");
        if (template != null && mode != null) throw new IllegalArgumentException("a transform starts with a template or a mode, not both");
        if (template != null) checkName(template);
        if (mode != null) checkName(mode);
        engine_.setStart(template, mode);
        return this;
    }

    /**
       Set the directory that the href of xsl:result-document is relative to, and permit writing in it. An href
       can still lead outside it, which needs a permission. The directory is made when a file is written there.
       @param dir The directory, relative to the current directory, or a uri like https://example.com/out for a
                  result handler. Null for the current directory, which is the default and must be permitted, see
                  Permissions.permitWriting.
       @return This object, for method chaining.
       @throws IllegalStateException if the stylesheet has the version 1.0.
    */
    public Xslt setOutputDir(String dir)
    {
        needs3("setOutputDir");
        engine_.setOutputDir(dir != null && dir.isEmpty() ? null : dir);
        return this;
    }

    /**
       Transform a document, like xmqTransform in the C api. The results of xsl:result-document are written to
       files, or given to the result handler, when the transform has succeeded.
       @param doc The document. A stylesheet of version 1.0 with xsl:strip-space strips whitespace from it.
       @return The result, a new document. See save.
       @throws XsltException if the transform fails, code() is the reason.
    */
    public XMQDoc transform(XMQDoc doc) throws XsltException
    {
        messages_.setLength(0);
        XmlDocument d = (XmlDocument)doc;
        XmlDocument result = engine_.transform(d, d.url());
        if (result == null) throw failed("the transform failed");
        return result;
    }

    /**
       Serialize a result of transform as the xsl:output of the stylesheet asks for (method, encoding, indent,
       doctype, xml declaration), like xmqSaveXsltResult in the C api. The result of a stylesheet of version
       2.0 or later with the method json or adaptive is a document with the serialized text, since a map or
       an array is not a tree.
       @param result The result of transform.
       @return The text in the encoding of the stylesheet, UTF-8 if it does not say.
       @throws XsltException if it cannot be serialized.
    */
    public byte[] save(XMQDoc result) throws XsltException
    {
        messages_.setLength(0);
        byte[] text = engine_.save((XmlDocument)result);
        if (text == null) throw failed("the result cannot be serialized");
        return text;
    }
}
