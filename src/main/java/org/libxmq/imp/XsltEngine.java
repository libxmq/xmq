/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.function.Consumer;
import java.util.function.Function;

import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlUri;
import org.libxmq.imp.xml.XsltOutput;
import org.libxmq.imp.xml.libxslt1.Settings;
import org.libxmq.imp.xml.libxslt1.Stylesheet;
import org.libxmq.imp.xml.libxslt1.Transform;
import org.libxmq.imp.xml.xslt30.Xslt30Command;

/**
 * A compiled stylesheet of any version, with its parameters: a port of XMQXslt in xmq.c. The version of the
 * stylesheet decides the engine. It is used by org.libxmq.Xslt and by the command transform.
 */
public final class XsltEngine
{
    static final String XSL_NS = "http://www.w3.org/1999/XSL/Transform";

    private final Function<String, XmlDocument> loader; // null for files.
    private final Consumer<String> message;             // Gets the messages, each ends with a newline.
    private final FilePermissions permissions;          // Never null, what the version 1.0 can read and write.
    private final Xslt30Command.Results results;        // null for files.
    // One of them is set.
    private Stylesheet style;
    private Xslt30Command style30;
    // The value of each parameter: an xpath (String) or a document (XmlDocument).
    private final Map<String, Object> params = new LinkedHashMap<>();
    private XmlDocument[] param_docs; // By the positions of params, during a transform of the version 1.0.
    private String start_template, start_mode, output_dir;

    /**
     * Nothing is compiled yet.
     * @param loader Reads the modules and the documents by their uris, null for files. The permissions say
     *               which uris it gets.
     * @param permissions What the stylesheet can read and write, they are copied.
     * @param message Gets the messages of the compile and of the transforms.
     * @param results Gets the results of xsl:result-document (XSLT 3.0), null for files.
     */
    public XsltEngine(Function<String, XmlDocument> loader, FilePermissions permissions, Consumer<String> message, Xslt30Command.Results results)
    {
        // The document has its uri as its url.
        this.loader = loader == null ? null : uri ->
        {
            XmlDocument d = loader.apply(uri);
            if (d != null) d.setUrl(uri);
            return d;
        };
        this.permissions = permissions.copy();
        this.message = message;
        this.results = results;
    }

    /** Whether the stylesheet has the version 2.0 or later. */
    // xmq_xslt_is_later
    static boolean isLater(XmlDocument src)
    {
        XmlNode root = src.firstChild();
        while (root != null && !(root instanceof XmlElement)) root = root.next();
        if (root == null) return false;
        boolean is_xsl = XSL_NS.equals(XmlDomApi.nodeNsUri(root));
        if (is_xsl && root.name().equals("package")) return true;
        XmlAttr version = XmlDomApi.nodeGetAttr(root, "version", is_xsl ? null : XSL_NS);
        if (version == null) return false;
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("^\\s*([0-9]+)").matcher(version.value());
        return m.find() && new java.math.BigInteger(m.group(1)).compareTo(java.math.BigInteger.TWO) >= 0;
    }

    /**
     * Compile the stylesheet, it is not changed.
     * @param src The stylesheet, its url is the base of its relative uris.
     * @param packages The packages that xsl:use-package (XSLT 3.0) can use.
     * @return False after a message.
     */
    // xmqCompileXslt
    public boolean compile(XmlDocument src, List<XmlDocument> packages)
    {
        if (isLater(src))
        {
            style30 = new Xslt30Command(loader, permissions, message, results);
            return style30.compile(src, packages);
        }
        permissions.addNamed(src.url());
        // A copy of the stylesheet, the compiler changes it.
        XmlDocument dom = new XmlDocument();
        if (src.version() != null) dom.setVersion(src.version());
        if (src.encoding() != null) dom.setEncoding(src.encoding());
        if (src.url() != null) dom.setUrl(src.url());
        for (XmlNode n = src.firstChild(); n != null; n = n.next()) XmlDomApi.nodeAppendChild(dom, XmlDomApi.nodeCopy(dom, n, true));
        for (XmlNode n = dom.firstChild(); n != null; n = n.next())
        {
            if (n instanceof XmlElement) XmlDomApi.nodeReconcileNs(n);
        }
        Settings settings = new Settings();
        settings.message_callback = message::accept;
        settings.loader = this::load;
        settings.may_write = this::mayWrite;
        style = org.libxmq.imp.xml.libxslt1.Xslt.compile(dom, settings);
        return style != null;
    }

    /** Whether the stylesheet has the version 2.0 or later. */
    public boolean isLater()
    {
        return style30 != null;
    }

    /** The code of the error when the last compile, transform or save failed, null if it has none. */
    public String errorCode()
    {
        return style30 != null ? style30.errorCode() : null;
    }

    /** The document of an uri in a stylesheet of the version 1.0. */
    // xmq_xslt_loader
    private XmlDocument load(String uri, int type)
    {
        // document('') of a stylesheet without url: the stylesheet itself.
        if (type == Settings.LOAD_DOCUMENT && (uri == null || uri.isEmpty()) && style != null) return Transform.copyStylesheetDoc(style);
        // The document of a parameter, the transform can change what it loads.
        if (type == Settings.LOAD_DOCUMENT && style != null && uri.matches("xmq-param:[0-9]{1,9}"))
        {
            int i = Integer.parseInt(uri.substring(10));
            return param_docs != null && i < param_docs.length && param_docs[i] != null ? Transform.copyDoc(param_docs[i]) : null;
        }
        if (loader != null && FilePermissions.usesLoader(permissions, uri)) return loader.apply(uri);
        String path = uri;
        if (path.startsWith("file://"))
        {
            path = path.substring(7);
            if (path.startsWith("localhost/")) path = path.substring(9);
        }
        // Like libxml2, an uri reference with %XX escapes is a file name once unescaped.
        if (path.indexOf(':') < 0 && path.indexOf('%') >= 0 && !Files.isRegularFile(Path.of(path)))
        {
            String u = XmlUri.unescapeString(path, -1);
            if (u != null) path = u;
        }
        FilePermissions.Kind kind = type == Settings.LOAD_DOCUMENT ? FilePermissions.Kind.DOCUMENT : FilePermissions.Kind.INCLUDE;
        if (!FilePermissions.permitsReading(permissions, kind, path))
        {
            message.accept("xmq: " + path + " cannot be read without --permit-reading-files\n");
            return null;
        }
        String[] error = new String[1];
        XmlDocument d = Cli.loadForXslt(path, null, error);
        if (d != null) d.setUrl(uri);
        else if (error[0] != null) message.accept(error[0]);
        return d;
    }

    /** Whether xsl:document (XSLT 1.1) can write the file. */
    // xmq_xslt_may_write
    private boolean mayWrite(String file)
    {
        if (FilePermissions.permitsWriting(permissions, file, null)) return true;
        message.accept("xmq: " + file + " cannot be written without --permit-writing-files\n");
        return false;
    }

    /** Set the parameter to a string. */
    // xmqSetXsltParam
    public void setParam(String name, String value)
    {
        String v;
        if (value.indexOf('\'') < 0) v = "'" + value + "'";
        else if (value.indexOf('"') < 0) v = '"' + value + '"';
        else v = "concat('" + value.replace("'", "', \"'\", '") + "')";
        params.put(name, v);
    }

    /** Set the parameter to the value of an xpath. */
    // xmqSetXsltParam
    public void setParamXPath(String name, String xpath)
    {
        params.put(name, xpath);
    }

    /** Set the parameter to a document, which is not copied. Its url is the name of its file, or null. */
    // xmqSetXsltParamDoc
    public void setParamDoc(String name, XmlDocument doc)
    {
        params.put(name, doc);
    }

    /** Start with a template or a mode (at most one of them is not null), only for the version 2.0 or later. */
    // xmqSetXsltStart
    public void setStart(String template, String mode)
    {
        start_template = template;
        start_mode = mode;
    }

    /** Where xsl:result-document writes, null for the current directory. Only for the version 2.0 or later. */
    // xmqSetXsltOutputDir
    public void setOutputDir(String dir)
    {
        output_dir = dir;
    }

    /**
     * Transform the document. Whitespace can be stripped from it by a stylesheet of the version 1.0.
     * @param doc The document.
     * @param base The name of its file or its uri, null for none.
     * @return The result, or null after a message.
     */
    // xmqTransform
    public XmlDocument transform(XmlDocument doc, String base)
    {
        String url = doc.url();
        try
        {
            if (style30 != null)
            {
                doc.setUrl(base);
                return style30.transform(doc, params, start_template, start_mode, output_dir);
            }
            // Documents parsed by xmq have no url in the C version, relative uris in document()
            // are resolved against the current directory.
            doc.setUrl(null);
            String[] pairs = new String[2 * params.size()];
            param_docs = new XmlDocument[params.size()];
            int i = 0;
            for (Map.Entry<String, Object> e : params.entrySet())
            {
                // XSLT 1.0 only has parameters that are expressions, the loader gives it the document.
                if (e.getValue() instanceof XmlDocument d) param_docs[i] = d;
                pairs[2 * i] = e.getKey();
                pairs[2 * i + 1] = param_docs[i] != null ? "document('xmq-param:" + i + "')" : (String)e.getValue();
                i++;
            }
            permissions.setSource(base);
            permissions.takeRefused();
            int[] type = new int[1];
            XmlDocument result = Transform.applyStylesheet(style, doc, pairs.length == 0 ? null : pairs, type);
            // In XSLT 1.0 a document that cannot be read is only a warning, but a refused file is an error.
            if (permissions.takeRefused() || result == null) return null;
            result.setXsltOutput(new XsltOutput(type[0], null, null));
            return result;
        }
        catch (StackOverflowError e)
        {
            // The thread of the caller can have a small stack.
            message.accept("error: the transform nests too deeply\n");
            return null;
        }
        finally
        {
            param_docs = null;
            doc.setUrl(url);
        }
    }

    /** The result as the xsl:output of the stylesheet asks for, or null after a message. */
    // xmqSaveXsltResult
    public byte[] save(XmlDocument result)
    {
        if (style30 != null) return style30.save(result);
        XsltOutput o = result.xsltOutput();
        return Transform.saveResultToString(result, style, o != null ? o.type() : Transform.OUTPUT_XML);
    }
}
