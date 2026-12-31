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

import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Query;
import org.libxmq.imp.xml.xslt30.Xslt30Transform;

/**
 * The settings of XPath 3.1 expressions: namespaces, parameters, permissions... for
 * {@link Query#select3(String, XPath3)}, like XMQXPath3 in the C api. All of them are optional.
 *
 * <pre>
 * XPath3 xp = new XPath3()
 *     .addNamespace("a", "http://www.w3.org/2005/Atom")
 *     .setParam("word", "xmq");
 * for (Item title : query.select3("sort(//a:title[contains(., $word)])", xp))
 * {
 *     System.out.println(title.string());
 * }
 * </pre>
 *
 * An expression is compiled the first time it is used, and the compiled expression is kept (the last
 * 64 of them), so use the same XPath3 for many selections. A parameter can get a new value between
 * the selections without compiling the expression again, any other setting drops the compiled expressions.
 *
 * One thread at a time can use an XPath3.
 */
public final class XPath3
{
    private final XPath31Query query_ = new XPath31Query();
    private FilePermissions permissions_;
    private String base_uri_;
    private String collation_;
    private String element_namespace_;

    /**
       Create settings without namespaces and parameters, where nothing is permitted.
    */
    public XPath3()
    {
        // A map or an array has an element, in the json mapping of xmq.
        query_.mapsAsElements = true;
        query_.setTransform(Xslt30Transform.FROM_FILES);
        setPermissions(null);
    }

    /**
       Declare a prefix for the expressions, like xmqAddXPath3Namespace. The prefixes xml, xs, fn, math, map,
       array and err are already declared, those of the document are not.
       @param prefix The prefix. The uri of an earlier declaration of it is replaced.
       @param uri The namespace.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the prefix or the uri is empty.
    */
    public XPath3 addNamespace(String prefix, String uri)
    {
        if (prefix.isEmpty() || uri.isEmpty()) throw new IllegalArgumentException("a prefix and its namespace cannot be empty");
        query_.addNamespace(prefix, uri);
        return this;
    }

    /**
       Set a parameter to a string, which the expressions use as the variable $name, like xmqSetXPath3Param.
       @param name The name. A name in a namespace is written {uri}local.
       @param value The string. An earlier value of the parameter is replaced.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the name is not a name.
    */
    public XPath3 setParam(String name, String value)
    {
        return setParamXPath(name, "'" + value.replace("'", "''") + "'");
    }

    /**
       Set a parameter to the value of an XPath 3.1 expression (like NAME:=VALUE on the command line).
       @param name The name, see setParam.
       @param xpath The expression, which has no context item and sees no parameters. It is evaluated by
                    each selection, and an error in it is an error of the selection.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the name is not a name.
    */
    public XPath3 setParamXPath(String name, String xpath)
    {
        String[] n = parameterName(name);
        query_.addVariable(n[0], n[1], java.util.Objects.requireNonNull(xpath));
        return this;
    }

    /**
       Set a parameter to a document (like NAME@=FILE on the command line), like xmqSetXPath3ParamDoc.
       doc('xmq-param:NAME') returns it too.
       @param name The name, see setParam.
       @param doc The document, which is not copied.
       @return This object, for method chaining.
       @throws IllegalArgumentException if the name is not a name.
    */
    public XPath3 setParamDoc(String name, XMQDoc doc)
    {
        String[] n = parameterName(name);
        XmlDocument d = (XmlDocument)java.util.Objects.requireNonNull(doc);
        query_.addVariable(n[0], n[1], XmlDomApi.domDocument(d));
        query_.addDocument("xmq-param:" + name, d);
        return this;
    }

    /**
       Set the namespace of the element names without a prefix in the expressions.
       @param uri The namespace, null for none.
       @return This object, for method chaining.
    */
    public XPath3 setElementNamespace(String uri)
    {
        element_namespace_ = uri;
        return setStaticContext();
    }

    /**
       Set the default collation, which strings are compared and sorted with.
       @param uri The collation, eg http://www.w3.org/2013/collation/UCA?strength=primary, null for the
                  order of the code points. One that is not supported is the error FOCH0002 when it is used.
       @return This object, for method chaining.
    */
    public XPath3 setCollation(String uri)
    {
        collation_ = uri;
        return setStaticContext();
    }

    /**
       Set the static base uri, which the relative uris of doc(), unparsed-text()... are resolved against.
       @param uri An absolute uri, eg file:///home/me/, null for none (then a relative uri is a path
                  from the current directory).
       @return This object, for method chaining.
    */
    public XPath3 setBaseUri(String uri)
    {
        base_uri_ = uri != null && uri.isEmpty() ? null : uri;
        return setStaticContext();
    }

    private XPath3 setStaticContext()
    {
        query_.setStaticContext(base_uri_, collation_, element_namespace_);
        return this;
    }

    /**
       Set the files that the expressions can read, and the environment variables they can get. Without it only
       the file of the document can be read.
       @param permissions The permissions, which are copied, null permits nothing.
       @return This object, for method chaining.
    */
    public XPath3 setPermissions(Permissions permissions)
    {
        permissions_ = permissions != null ? permissions.copy() : new FilePermissions();
        query_.setPermissions(permissions_);
        return this;
    }

    /** The namespace (null for none) and the local name of {uri}local (select3_param). */
    private static String[] parameterName(String name)
    {
        String uri = null, local = name;
        if (name.startsWith("{"))
        {
            int end = name.indexOf('}');
            if (end < 0) throw new IllegalArgumentException("the name of a parameter has no }: " + name);
            if (end > 1) uri = name.substring(1, end);
            local = name.substring(end + 1);
        }
        if (local.isEmpty() || local.chars().anyMatch(c -> ":{}$ \t\r\n".indexOf(c) >= 0))
        {
            throw new IllegalArgumentException("not the name of a parameter: " + name);
        }
        return new String[] { uri, local };
    }

    /** Evaluate the expression with the node as the context item (xmqSelect3Rel). */
    Sequence select(String xpath, XmlNode node) throws BadXPathException
    {
        XmlDocument doc = node instanceof XmlDocument d ? d : node != null ? (XmlDocument)node.doc() : null;
        String url = doc != null ? doc.url() : null;
        permissions_.setSource(url);
        // The document has the uri of its file during the evaluation.
        boolean set_url = url != null && !url.contains("://") && !url.startsWith("file:");
        if (set_url) doc.setUrl(XPath31Query.uriPath(url));
        try
        {
            return new Sequence(query_.select(xpath, node));
        }
        catch (XPath31Error e)
        {
            throw error(e, xpath);
        }
        finally
        {
            if (set_url) doc.setUrl(url);
        }
    }

    static BadXPathException error(XPath31Error e, String xpath)
    {
        return new BadXPathException(XPath31Query.message(e, xpath), e.code.isEmpty() ? null : e.code);
    }
}
