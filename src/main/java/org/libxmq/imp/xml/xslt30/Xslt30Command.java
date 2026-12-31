/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.AccessDeniedException;
import java.nio.file.FileSystemException;
import java.nio.file.Files;
import java.nio.file.InvalidPathException;
import java.nio.file.NoSuchFileException;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.function.Consumer;
import java.util.function.Function;

import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlUri;
import org.libxmq.imp.xml.XsltOutput;
import org.libxmq.imp.xml.libxslt1.Transform;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Serialize;
import org.libxmq.imp.xml.xslt30.Xslt30.Param;
import org.libxmq.imp.xml.xslt30.Xslt30.Result;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.Settings;
import org.libxmq.imp.xml.xslt30.Xslt30.Start;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * A compiled stylesheet of version 2.0 or later for the command transform, a port of the xslt30 part
 * of XMQXslt in xmq.c: compile it, run it, print the messages and the errors, give the principal
 * result as a document and write the files of xsl:result-document.
 */
public final class Xslt30Command
{
    /** Gets the results of xsl:result-document. */
    public interface Results
    {
        /**
         * Store a result.
         * @param uri Its absolute uri.
         * @param result The result.
         * @param text The result serialized as the stylesheet asks for.
         * @throws IOException When it cannot be stored, then the transform fails.
         */
        void result(String uri, XmlDocument result, byte[] text) throws IOException;
    }

    private final Function<String, XmlDocument> loader; // null for files.
    private final Consumer<String> message;             // Gets the messages, each ends with a newline.
    private final FilePermissions permissions;          // Never null.
    private final Results results;                      // null for files.
    private Stylesheet style;
    private String code;                                // Of the last error, null when it has none.

    /**
     * Nothing is compiled yet.
     * @param loader Reads the modules and the documents by their uris, null for files.
     * @param permissions What the stylesheet can read and write, it is copied.
     * @param message Gets the messages of the compile and of the transforms.
     * @param results Gets the results of xsl:result-document, null for files.
     */
    public Xslt30Command(Function<String, XmlDocument> loader, FilePermissions permissions, Consumer<String> message, Results results)
    {
        this.permissions = permissions.copy();
        this.loader = loader;
        this.message = message;
        this.results = results;
    }

    /** The code of the error when the last compile, transform or save failed, null if it has none. */
    public String errorCode()
    {
        return code;
    }

    /**
     * Compile the stylesheet.
     * @param stylesheet The stylesheet, its url is the base of its relative uris.
     * @param packages The packages that xsl:use-package can use, found by their names.
     * @return False after a message.
     */
    // xmq_compile_xslt30
    public boolean compile(XmlDocument stylesheet, List<XmlDocument> packages)
    {
        permissions.addNamed(stylesheet.url());
        for (XmlDocument p : packages) permissions.addNamed(p.url());
        Settings settings = new Settings();
        settings.permissions = permissions;
        if (loader != null) settings.loader = loader::apply;
        settings.packages.addAll(packages);
        try
        {
            style = Xslt30Compile.compile(stylesheet, settings);
            return true;
        }
        catch (Xslt30Error e)
        {
            error(e);
            return false;
        }
    }

    // xmq_xslt30_error
    private void error(Xslt30Error e)
    {
        code = e.notImplemented || e.code.isEmpty() ? null : e.code;
        String where = "";
        if (!e.uri.isEmpty()) where = e.uri + (e.line != 0 ? ":" + e.line : "") + ": ";
        message.accept(where + (e.notImplemented ? "not implemented: " : "error " + e.code + ": ") + e.text + "\n");
    }

    /** Text that is not escaped gets the name that the other serializers look for, as in a result of XSLT 1.0. */
    private static void nameRaw(XmlNode n)
    {
        XmlDomApi.nodeSetName(n, "textnoenc");
    }

    /** The next node in document order below the top, or null. */
    private static XmlNode following(XmlNode n, XmlNode top)
    {
        if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT && XmlDomApi.nodeFirstChild(n) != null) return XmlDomApi.nodeFirstChild(n);
        while (n != top && XmlDomApi.nodeNext(n) == null) n = XmlDomApi.nodeParent(n);
        return n != top ? XmlDomApi.nodeNext(n) : null;
    }

    /** Copy the nodes of the result, with the marks of the text that is not escaped. */
    // xmq_xslt30_copy_result
    private static XmlDocument copyResult(XmlNode document)
    {
        XmlDocument dom = XmlDomApi.domNew();
        for (XmlNode n = XmlDomApi.nodeFirstChild(document); n != null; n = XmlDomApi.nodeNext(n))
        {
            XmlDomApi.nodeAppendChild(dom, XmlDomApi.nodeCopy(dom, n, true));
        }
        XmlNode a = XmlDomApi.nodeFirstChild(document), b = XmlDomApi.nodeFirstChild(dom);
        while (a != null && b != null)
        {
            if (XPath31Serialize.isRaw(a))
            {
                XPath31Serialize.setRaw(b);
                nameRaw(b);
            }
            a = following(a, document);
            b = following(b, dom);
        }
        return dom;
    }

    /** The result as a document. Throws the error. */
    // xmq_xslt30_result_doc
    private static XmlDocument resultDoc(Run r, Result result)
    {
        String method = Xslt30Output.method(result);
        XmlNode document = result.value.n() == 1 ? XPath31Host.node(result.value, 0) : null;
        if (document != null && XmlDomApi.nodeKind(document) == XmlDomApi.DOCUMENT && !method.equals("json") && !method.equals("adaptive"))
        {
            // The tree that the run made is taken, a copy of a document of the caller.
            XmlDocument dom = XmlDomApi.nodeDom(document);
            boolean callers = r.start.source != null && dom == XmlDomApi.nodeDom(r.start.source);
            for (Param p : r.start.params) callers |= p.document != null && dom == XmlDomApi.nodeDom(p.document);
            if (callers) dom = copyResult(document);
            else Xslt30Tree.takeResult(dom);
            int type = method.equals("text") ? Transform.OUTPUT_TEXT : method.equals("html") ? Transform.OUTPUT_HTML : Transform.OUTPUT_XML;
            dom.setXsltOutput(new XsltOutput(type, Xslt30Output.encoding(result), Xslt30Output.options(r, result)));
            return dom;
        }
        // A map or an array is not a tree.
        String text = Xslt30Output.serialize(r, result);
        XmlDocument dom = XmlDomApi.domNew();
        if (!text.isEmpty()) XmlDomApi.nodeAppendChild(dom, XmlDomApi.nodeNewText(dom, text));
        dom.setXsltOutput(new XsltOutput(Transform.OUTPUT_TEXT, Xslt30Output.encoding(result), null));
        return dom;
    }

    private static boolean isDrive(String s)
    {
        return s.length() > 1 && s.charAt(1) == ':' && (s.charAt(0) | 32) >= 'a' && (s.charAt(0) | 32) <= 'z';
    }

    /** The absolute file: uri of a path, which can be relative to the current directory. */
    // xmq_xslt30_append_file_uri
    private static String fileUri(String file)
    {
        String path = file;
        if (!file.startsWith("/") && !isDrive(file)) path = System.getProperty("user.dir") + "/" + file;
        if (java.io.File.separatorChar == '\\') path = path.replace('\\', '/');
        return (path.startsWith("/") ? "file://" : "file:///") + XmlUri.escapeStr(path, "/:@!$&'()*+,;=-._~");
    }

    /** The absolute uri of the document of a parameter: that of its file, or the uri it has. */
    // xmq_xslt30_param_uri
    private static String paramUri(String base)
    {
        // A single letter is a drive.
        return base.matches("(?s)[A-Za-z0-9+.-]{2,}:.*") ? base : fileUri(base);
    }

    /** The output directory as a file: uri that ends with a slash, or the uri that was given. */
    // xmq_xslt30_output_uri
    private static String outputUri(String dir)
    {
        if (dir == null) dir = "";
        int colon = dir.indexOf("://");
        String uri = (colon >= 0 && dir.indexOf('/') == colon + 1 ? dir : fileUri(dir)) + "/";
        while (uri.length() > 1 && uri.endsWith("//")) uri = uri.substring(0, uri.length() - 1);
        // Without . and .. in the path.
        String clean = XmlUri.buildSafe("./", uri, null);
        return clean != null ? clean : uri;
    }

    /** The file of a file: uri, null when it is not one. */
    // xmq_xslt30_file
    private static String file(String uri)
    {
        if (uri == null || !uri.startsWith("file:")) return null;
        uri = uri.substring(5);
        if (uri.startsWith("//localhost/")) uri = uri.substring(11);
        else if (uri.startsWith("//")) uri = uri.substring(2);
        if (!uri.startsWith("/") || uri.indexOf('?') >= 0 || uri.indexOf('#') >= 0 || uri.endsWith("/")) return null;
        if (java.io.File.separatorChar == '\\' && isDrive(uri.substring(1))) uri = uri.substring(1);
        return XmlUri.unescapeString(uri, -1);
    }

    /** Write the file and make the directories that are missing. Returns null, or why it failed. */
    // xmq_xslt30_write
    private static String write(String file, byte[] text)
    {
        try
        {
            Path path = Path.of(file);
            try
            {
                if (path.getParent() != null) Files.createDirectories(path.getParent());
            }
            catch (IOException e)
            {
                // A directory above can exist although it cannot be written, then the write tells what is wrong.
            }
            if (Files.isDirectory(path)) return "Is a directory";
            for (Path p = path.getParent(); p != null; p = p.getParent())
            {
                if (Files.exists(p) && !Files.isDirectory(p)) return "Not a directory";
            }
            Files.write(path, text);
            return null;
        }
        catch (AccessDeniedException e)
        {
            return "Permission denied";
        }
        catch (NoSuchFileException | InvalidPathException e)
        {
            return "No such file or directory";
        }
        catch (FileSystemException e)
        {
            return e.getReason() != null ? e.getReason() : "Input/output error";
        }
        catch (IOException e)
        {
            return e.getMessage() != null ? e.getMessage() : "Input/output error";
        }
    }

    /** Serialize the results after the first one and store them. Nothing is stored when one cannot be
        serialized. Returns false after a message. */
    // xmq_xslt30_store
    private boolean store(Run r, Result first, String outputDir)
    {
        List<byte[]> texts = new ArrayList<>();
        List<String> files = new ArrayList<>();
        List<XmlDocument> docs = new ArrayList<>();
        for (Result d = first; d != null; d = d.next)
        {
            try
            {
                texts.add(Xslt30Output.encode(Xslt30Output.serialize(r, d), Xslt30Output.encoding(d)));
                if (results != null) docs.add(resultDoc(r, d));
            }
            catch (Xslt30Error e)
            {
                boolean hasPlace = d.at != null && d.at.uri != null && e.uri.isEmpty();
                error(hasPlace ? new Xslt30Error(e.code, e.text, e.notImplemented, d.at.uri, d.at.line, null) : e);
                return false;
            }
            if (results != null) continue;
            String file = file(d.uri);
            if (file == null)
            {
                message.accept("error: cannot write " + d.uri + ", it is not the uri of a file\n");
                return false;
            }
            files.add(file);
        }
        int k = 0;
        for (Result d = first; results != null && d != null; d = d.next, k++)
        {
            try
            {
                results.result(d.uri, docs.get(k), texts.get(k));
            }
            catch (IOException e)
            {
                message.accept("error: cannot write " + d.uri + (e.getMessage() != null ? ": " + e.getMessage() : "") + "\n");
                return false;
            }
        }
        for (String file : files)
        {
            if (FilePermissions.permitsWriting(permissions, file, outputDir)) continue;
            message.accept("error: cannot write " + file + " without --permit-writing-files or --output-dir\n");
            return false;
        }
        for (int i = 0; i < files.size(); i++)
        {
            String failed = write(files.get(i), texts.get(i));
            if (failed == null) continue;
            message.accept("error: cannot write " + files.get(i) + ": " + failed + "\n");
            return false;
        }
        return true;
    }

    /**
     * Transform the document.
     * @param source The document, it is not changed. Its url is the base of its relative uris.
     * @param params The values of the stylesheet parameters by their names, NAME or {URI}NAME: an XPath
     *               expression (String), or a document (XmlDocument). A document is not changed, its url is
     *               the name of its file, or null.
     * @param template The template to start with, NAME or {URI}NAME, or null.
     * @param mode The mode to start with, or null.
     * @param outputDir Where xsl:result-document writes its files, null for the current directory.
     * @return The principal result, or null after a message.
     */
    // xmq_transform_xslt30
    public XmlDocument transform(XmlDocument source, Map<String, Object> params, String template, String mode, String outputDir)
    {
        code = null;
        Start start = new Start();
        start.source = source;
        permissions.setSource(source != null ? source.url() : null);
        start.xpath.permissions = permissions;
        start.messages = new Xslt30.Messages()
        {
            // xmq_xslt30_message
            @Override public void message(String xml, boolean terminate)
            {
                message.accept(xml + "\n");
            }

            // xmq_xslt30_warning
            @Override public void warning(String text)
            {
                message.accept("warning: " + text + "\n");
            }

            @Override public boolean wantsWarnings()
            {
                return true;
            }
        };
        // fn:transform reads its stylesheets through the loader too. The packages of the settings
        // are only kept during the compile.
        start.compile = new Settings();
        start.compile.permissions = permissions;
        if (loader != null)
        {
            start.loader = loader::apply;
            start.compile.loader = loader::apply;
        }
        if (template != null)
        {
            Param t = param(template);
            start.templateUri = t.uri;
            start.templateName = t.local;
        }
        if (mode != null)
        {
            Param m = param(mode);
            start.modeUri = m.uri;
            start.mode = m.local;
        }
        // A document has the uri of its file during the transform.
        Map<XmlDocument, String> urls = new IdentityHashMap<>();
        for (Map.Entry<String, Object> e : params.entrySet())
        {
            Param p = param(e.getKey());
            start.params.add(p);
            if (e.getValue() instanceof String select) p.select = select;
            if (!(e.getValue() instanceof XmlDocument d)) continue;
            p.document = d;
            if (d == source || d.url() == null || urls.containsKey(d)) continue;
            urls.put(d, d.url());
            d.setUrl(paramUri(d.url()));
        }
        start.baseOutputUri = outputUri(outputDir);
        try
        {
            Run r = Xslt30Run.run(style, start);
            XmlDocument result = resultDoc(r, r.results);
            return store(r, r.results.next, outputDir) ? result : null;
        }
        catch (Xslt30Error e)
        {
            error(e);
            return null;
        }
        finally
        {
            for (Map.Entry<XmlDocument, String> e : urls.entrySet()) e.getKey().setUrl(e.getValue());
        }
    }

    /** The result as text in its encoding, or null after a message. */
    // xmq_save_xslt30_result
    public byte[] save(XmlDocument result)
    {
        code = null;
        XsltOutput o = result.xsltOutput();
        String encoding = o != null && o.encoding() != null ? o.encoding() : "UTF-8";
        try
        {
            String text = o != null && o.encoding() != null && o.options() == null
                ? XmlDomApi.nodeStringValue(result)
                : Xslt30Output.serializeDocument(o != null && o.options() != null ? o.options() : "map { 'omit-xml-declaration': false() }", result);
            return Xslt30Output.encode(text != null ? text : "", encoding);
        }
        catch (Xslt30Error e)
        {
            error(e);
            return null;
        }
    }

    /** A parameter with the name, NAME or {URI}NAME. */
    // xmq_xslt30_name
    private static Param param(String name)
    {
        Param p = new Param();
        int close = name.startsWith("{") ? name.indexOf('}') : -1;
        if (close > 1) p.uri = name.substring(1, close);
        p.local = close >= 0 ? name.substring(close + 1) : name;
        return p;
    }
}
