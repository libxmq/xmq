/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlParseException;
import org.libxmq.imp.xml.XmlParser;
import org.libxmq.imp.xml.XmlUri;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Ctx;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xslt30.Xslt30.Param;
import org.libxmq.imp.xml.xslt30.Xslt30.Result;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.Settings;
import org.libxmq.imp.xml.xslt30.Xslt30.Start;
import org.libxmq.imp.xml.xslt30.Xslt30.StaticParam;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * fn:transform (XPath and XQuery Functions and Operators 3.1 section 14.6), a port of
 * xml_xslt30_transform.c: compile and run a stylesheet from an expression, of a stylesheet or of select3.
 *
 * <p>An object says how a stylesheet is compiled and started (Xslt30Transformer).
 */
public final class Xslt30Transform implements XPath31.Transform
{
    // A stylesheet that transforms with itself ends here, every level is compiled and run in memory.
    private static final int MAX_DEPTH = 100;

    /** The stylesheets and the documents are read from files, and there are no messages. */
    public static final Xslt30Transform FROM_FILES = new Xslt30Transform(null, null);

    private Settings settings;     // null for the defaults.
    private final Start start;     // null for no messages and files for the documents.

    Xslt30Transform(Settings settings, Start start)
    {
        this.settings = settings;
        this.start = start;
    }

    /** The settings of the caller are not used after the compile. */
    void forgetSettings()
    {
        settings = null;
    }

    // x30t_fail
    private static XPath31Error fail(String code, String text)
    {
        throw new XPath31Error(code, XPath31.cutBytes(text, 1023));
    }

    /** The string of an option that must be one string. A node is atomized, as the function conversion
        rules say. */
    // x30t_string
    private static String string(String name, Seq v)
    {
        String type = v.n() == 1 ? XPath31Host.type(v, 0) : "";
        if (v.n() != 1 || type.equals("map(*)") || type.equals("array(*)") || type.equals("function(*)"))
        {
            throw fail("XPTY0004", "the option " + name + " of fn:transform must be one string");
        }
        return XPath31Host.string(v, 0);
    }

    /** The uri, null for no namespace, and the local name. */
    // x30t_qname
    private static String[] qname(String name, Seq v)
    {
        String[] q = v.n() == 1 ? XPath31Host.qname(v, 0) : null;
        if (q == null) throw fail("XPTY0004", "the option " + name + " of fn:transform must be an xs:QName");
        if (q[0] != null && q[0].isEmpty()) q[0] = null;
        return q;
    }

    // x30t_boolean
    private static boolean bool(String name, Seq v)
    {
        String s = string(name, v);
        if (!s.equals("true") && !s.equals("false")) throw fail("XPTY0004", "the option " + name + " of fn:transform must be a boolean");
        return s.equals("true");
    }

    /** The parameters in a map with xs:QName keys. */
    // x30t_params
    private static void params(String name, Seq v, boolean tunnel, List<Param> params)
    {
        int n = v.n() == 1 ? XPath31Host.mapSize(v, 0) : -1;
        if (n < 0) throw fail("XPTY0004", "the option " + name + " of fn:transform must be a map");
        for (int i = 0; i < n; i++)
        {
            Seq[] entry = XPath31Host.mapEntry(v, 0, i);
            String[] q = qname(name, entry[0]);
            Param p = new Param();
            p.uri = q[0];
            p.local = q[1];
            p.value = entry[1];
            p.tunnel = tunnel;
            params.add(p);
        }
    }

    /** The document of the URI, read by the loader of the settings or from the file. */
    // x30t_read
    private XmlDocument read(String uri, FilePermissions permissions)
    {
        String[] message = { "it cannot be read" };
        boolean loads = settings != null && settings.loader != null && FilePermissions.usesLoader(permissions, uri);
        XmlDocument dom = loads ? settings.loader.load(uri) : Xslt30Module.loadFile(uri, permissions, FilePermissions.Kind.DOCUMENT, message);
        if (dom != null) return dom;
        throw fail("FOXT0002", "the stylesheet " + XPath31.cutBytes(uri, 300) + " cannot be read: " + XPath31.cutBytes(message[0], 250));
    }

    /** An error of the stylesheet. */
    // x30t_failed
    private static XPath31Error failed(Xslt30Error e)
    {
        throw new XPath31Error(e.code.isEmpty() ? "FOXT0003" : e.code, e.text, e.notImplemented, null, null);
    }

    /** The value of a result in the delivery format, after the post-process function. */
    // x30t_delivered
    private static Seq delivered(Ctx c, Run run, Result result, String format, Seq post, String key)
    {
        Seq v = result.value;
        if (format.equals("serialized"))
        {
            v = new Seq();
            try
            {
                XPath31Host.addString(v, Xslt30Output.serialize(run, result));
            }
            catch (Xslt30Error e)
            {
                throw failed(e);
            }
        }
        if (post == null) return v;
        Seq k = new Seq();
        XPath31Host.addString(k, key);
        return XPath31Host.call(c, post, k, v);
    }

    // x30t_options
    private static final List<String> OPTIONS = Arrays.asList(
        "base-output-uri", "cache", "delivery-format", "enable-assertions", "enable-messages", "enable-trace",
        "function-params", "global-context-item", "initial-function", "initial-match-selection", "initial-mode",
        "initial-template", "package-location", "package-name", "package-node", "package-text", "package-version",
        "post-process", "requested-properties", "serialization-params", "source-node", "static-params",
        "stylesheet-base-uri", "stylesheet-location", "stylesheet-node", "stylesheet-params", "stylesheet-text",
        "template-params", "tunnel-params", "vendor-options", "xslt-version");

    /** The options that a call gives. */
    private static final class Options
    {
        private final Seq[] values = new Seq[OPTIONS.size()];

        // x30t_read_options
        Options(Seq options)
        {
            int n = XPath31Host.mapSize(options, 0);
            for (int i = 0; i < n; i++)
            {
                Seq[] entry = XPath31Host.mapEntry(options, 0, i);
                // Keys that are not strings, and unknown options, are not used.
                if (entry[0].n() != 1 || XPath31Host.node(entry[0], 0) != null) continue;
                int o = OPTIONS.indexOf(XPath31Host.string(entry[0], 0));
                if (o >= 0) values[o] = entry[1];
            }
        }

        /** The value of the option, or null. */
        // X30T_OPT
        Seq get(String name)
        {
            return values[OPTIONS.indexOf(name)];
        }

        String string(String name, String absent)
        {
            Seq v = get(name);
            return v != null ? Xslt30Transform.string(name, v) : absent;
        }
    }

    // The ways to give the stylesheet.
    private static final String[] WAYS =
    {
        "stylesheet-location", "stylesheet-node", "stylesheet-text", "package-name", "package-location", "package-node", "package-text"
    };

    // x30t_stylesheet
    private XmlDocument stylesheet(Options opt, String baseUri, FilePermissions permissions)
    {
        String given = null;
        int count = 0;
        for (String way : WAYS)
        {
            if (opt.get(way) == null) continue;
            given = way;
            count++;
        }
        if (count != 1) throw fail("FOXT0002", "fn:transform needs one of stylesheet-location, stylesheet-node, stylesheet-text and package-name");
        String base = opt.string("stylesheet-base-uri", baseUri), url = base;
        XmlDocument dom;
        switch (given)
        {
        case "stylesheet-location": case "package-location":
        {
            String href = string(given, opt.get(given));
            int[] error = new int[1];
            url = XmlUri.buildSafe(href, baseUri != null && !baseUri.isEmpty() ? baseUri : null, error);
            if (error[0] != 0 || url == null) throw fail("FOXT0002", "\"" + XPath31.cutBytes(href, 300) + "\" is not a URI");
            dom = read(url, permissions);
            break;
        }
        case "stylesheet-node": case "package-node":
        {
            Seq v = opt.get(given);
            XmlNode node = v.n() == 1 ? XPath31Host.node(v, 0) : null;
            if (node == null) throw fail("XPTY0004", "the option " + given + " of fn:transform must be one node");
            // The document of a document node is used as it is, another node is copied into a document.
            if (XmlDomApi.nodeKind(node) == XmlDomApi.DOCUMENT) return XmlDomApi.nodeDom(node);
            dom = XmlDomApi.domNew();
            XmlDomApi.nodeAppendChild(XmlDomApi.domDocument(dom), XmlDomApi.nodeCopy(dom, node, true));
            break;
        }
        case "stylesheet-text": case "package-text":
            try
            {
                dom = XmlParser.parse(string(given, opt.get(given)), null, 0);
                // The parser gives a document without a name another url.
                XmlDomApi.domSetUrl(dom, null);
            }
            catch (XmlParseException e)
            {
                throw fail("FOXT0002", "the stylesheet-text is not xml: " + XPath31.cutBytes(e.error != null ? e.error : "", 400));
            }
            break;
        default:
        {
            // The package of the name among those of the settings, with the highest version that matches.
            String want = string("package-name", opt.get("package-name")), range = opt.string("package-version", "*");
            boolean[] badRange = new boolean[1];
            XmlDocument p = settings != null ? Xslt30Package.packageByName(settings.packages, want, range, badRange) : null;
            if (p != null) return p;
            throw fail("FOXT0002", badRange[0] ? "the package-version \"" + XPath31.cutBytes(range, 300) + "\" is not a range of versions"
                                               : "there is no package " + XPath31.cutBytes(want, 300));
        }
        }
        if (url != null && (XmlDomApi.domUrl(dom) == null || opt.get("stylesheet-base-uri") != null)) XmlDomApi.domSetUrl(dom, url);
        return dom;
    }

    private static final Pattern NUMBER = Pattern.compile("^[ \\t\\n\\r\\f\\x0b]*([+-]?(?:[0-9]+\\.?[0-9]*|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?)");

    /** The number that the text begins with, as atof. */
    private static double number(String s)
    {
        Matcher m = NUMBER.matcher(s);
        return m.find() ? Double.parseDouble(m.group(1)) : 0;
    }

    /** The settings of the caller, but its static parameters are not those of this stylesheet. */
    private Settings settings(Seq staticParams, int depth)
    {
        Settings s = new Settings();
        s.transformDepth = depth;
        if (settings != null)
        {
            s.loader = settings.loader;
            s.collationAliases = settings.collationAliases;
            s.packages.addAll(settings.packages);
        }
        List<Param> params = new ArrayList<>();
        if (staticParams != null) params("static-params", staticParams, false, params);
        for (Param p : params)
        {
            StaticParam sp = new StaticParam();
            sp.uri = p.uri;
            sp.local = p.local;
            sp.value = p.value;
            s.staticParams.add(sp);
        }
        return s;
    }

    /** How it starts: the documents, the loader and the messages are those of the caller. */
    private Start start(Options opt, String format, int depth)
    {
        Start s = new Start();
        s.transformDepth = depth;
        if (start != null)
        {
            s.xpath = start.xpath;
            s.messages = start.messages;
            s.loader = start.loader;
            s.compile = start.compile;
        }
        s.raw = format.equals("raw");
        Seq v = opt.get("source-node");
        if (v != null)
        {
            s.source = v.n() == 1 ? XPath31Host.node(v, 0) : null;
            if (s.source == null) throw fail("XPTY0004", "the option source-node of fn:transform must be one node");
        }
        v = opt.get("global-context-item");
        if (v != null && v.n() != 1) throw fail("XPTY0004", "the option global-context-item of fn:transform must be one item");
        s.globalValue = v;
        s.matchValue = opt.get("initial-match-selection");
        if ((v = opt.get("initial-mode")) != null)
        {
            String[] q = qname("initial-mode", v);
            s.modeUri = q[0];
            s.mode = q[1];
        }
        if ((v = opt.get("initial-template")) != null)
        {
            String[] q = qname("initial-template", v);
            s.templateUri = q[0];
            s.templateName = q[1];
        }
        if ((v = opt.get("initial-function")) != null)
        {
            String[] q = qname("initial-function", v);
            s.functionUri = q[0];
            s.function = q[1];
        }
        if ((v = opt.get("function-params")) != null)
        {
            int n = v.n() == 1 ? XPath31Host.arraySize(v, 0) : -1;
            if (n < 0) throw fail("XPTY0004", "the option function-params of fn:transform must be an array");
            s.argValues = new Seq[n];
            for (int i = 0; i < n; i++) s.argValues[i] = XPath31Host.arrayMember(v, 0, i);
        }
        if (s.function != null && s.argValues == null) s.argValues = new Seq[0];
        if ((v = opt.get("stylesheet-params")) != null) params("stylesheet-params", v, false, s.params);
        if ((v = opt.get("template-params")) != null) params("template-params", v, false, s.templateParams);
        if ((v = opt.get("tunnel-params")) != null) params("tunnel-params", v, true, s.templateParams);
        s.baseOutputUri = opt.string("base-output-uri", null);
        if ((v = opt.get("enable-assertions")) != null) s.assertions = bool("enable-assertions", v);
        if ((v = opt.get("enable-messages")) != null && !bool("enable-messages", v)) s.messages = null;
        return s;
    }

    // xml_xslt30_fn_transform
    @Override
    public Seq transform(Ctx c, Seq options, String baseUri)
    {
        // A static expression has the settings, and a run has the start.
        int depth = 1 + Math.max(settings != null ? settings.transformDepth : 0, start != null ? start.transformDepth : 0);
        if (depth > MAX_DEPTH) throw fail("XPDY0130", "the calls of fn:transform are nested too deep");
        Options opt = new Options(options);
        String format = opt.string("delivery-format", "document");
        if (!format.equals("document") && !format.equals("serialized") && !format.equals("raw"))
        {
            throw fail("FOXT0002", "the delivery-format \"" + XPath31.cutBytes(format, 100) + "\" is not document, serialized or raw");
        }
        String version = opt.string("xslt-version", "3.0");
        double d = number(version);
        if (d != 1.0 && d != 2.0 && d != 3.0) throw fail("FOXT0001", "there is no XSLT processor of version " + XPath31.cutBytes(version, 50));
        Seq post = opt.get("post-process");
        if (post != null && (post.n() != 1 || !XPath31Host.type(post, 0).equals("function(*)")))
        {
            throw fail("XPTY0004", "the option post-process of fn:transform must be a function");
        }

        Settings with = settings(opt.get("static-params"), depth);
        // The files that the caller can read.
        FilePermissions permissions = XPath31Host.permissions(c);
        with.permissions = permissions;
        XmlDocument dom = stylesheet(opt, baseUri, permissions);
        Run run;
        try
        {
            Stylesheet s = Xslt30Compile.compile(dom, with);
            Start begin = start(opt, format, depth);
            if (start == null) begin.xpath.permissions = permissions;
            run = Xslt30Run.run(s, begin);
        }
        catch (Xslt30Error e)
        {
            throw failed(e);
        }

        // The map of the results: the principal one has the key output, or its URI when there is a base
        // output URI, the others their URIs.
        Seq entries = new Seq();
        for (Result r = run.results; r != null; r = r.next)
        {
            Seq key = new Seq();
            if (r.uri != null) XPath31Host.addUri(key, r.uri);
            else XPath31Host.addString(key, "output");
            Seq value = delivered(c, run, r, format, post, r.uri != null ? r.uri : "output");
            XPath31Host.addItem(entries, XPath31Host.mapEntry(c, key, value), 0);
        }
        return XPath31Host.mapJoin(c, entries);
    }
}
