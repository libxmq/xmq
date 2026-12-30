/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.io.BufferedWriter;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlParseException;
import org.libxmq.imp.xml.XmlParser;
import org.libxmq.imp.xml.libxslt1.Settings;
import org.libxmq.imp.xml.libxslt1.Stylesheet;
import org.libxmq.imp.xml.libxslt1.Transform;
import org.libxmq.imp.xml.libxslt1.Xslt;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Query;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;

/**
   Run the jobs of the W3C XSLT 3.0 test suite with the engines of xmqj, see xslt30_suite.c for the
   job files and the output files. It is the same program as xslt30_run.c, so that the output files
   can be compared.

     java -cp build/classes:. org.libxmq.imp.xml.xslt30.SuiteRun JOB_DIR OUT_DIR [SET...]

   Each case runs in its own thread with a time limit and a large stack, in one process.

   A stylesheet with version 1.0 or 1.1 is run with the XSLT 1.0 engine, the ways to start a
   transform that XSLT 1.0 does not have are notimpl. The others need the XSLT 3.0 engine.
*/
public class SuiteRun
{
    static final long TIMEOUT_MS = 60000;   // More than for xmq, the cases share one process and its memory.
    static final long STACK = 1L << 30;
    static final String XSL = "http://www.w3.org/1999/XSL/Transform";
    static final String TREE = "serialize(., map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() })";
    static final String AS_XML = "map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() }";

    /** A line of a job: the keyword and the fields, null when there are fewer. */
    record Line(String key, String a, String b, String c)
    {
    }

    /** The run ends here, what it wrote is its output. */
    static final class Stop extends RuntimeException
    {
        private static final long serialVersionUID = 1L;

        Stop()
        {
            super(null, null, false, false);
        }
    }

    /** One case. */
    static final class Job
    {
        final List<Line> lines = new ArrayList<>();
        final StringBuilder out = new StringBuilder();
        /** The time is out, the thread of the case may still write. */
        boolean closed;

        synchronized void line(String key, String... fields)
        {
            if (closed) return;
            out.append(key);
            for (String f : fields) out.append('\t').append(escape(f));
            out.append('\n');
        }

        /** Write the last line of the case. */
        Stop stop(String key, String... fields)
        {
            line(key, fields);
            return new Stop();
        }

        /** The first field of the first line with the keyword, or null. */
        String first(String key)
        {
            for (Line l : lines) if (l.key.equals(key)) return l.a != null ? l.a : "";
            return null;
        }

        XmlDocument parseXml(byte[] text, String url)
        {
            if (text == null) throw stop("error", "NONE", "the file cannot be read");
            try
            {
                XmlDocument doc = XmlParser.parse(text, null, 0);
                doc.setUrl(url);
                return doc;
            }
            catch (XmlParseException e)
            {
                throw stop("error", "NONE", e.error);
            }
        }

        XmlDocument readXml(String path)
        {
            byte[] text = null;
            try
            {
                text = Files.readAllBytes(Path.of(path));
            }
            catch (IOException e)
            {
                // The file cannot be read.
            }
            return parseXml(text, path);
        }

        /** The stylesheet that the xml-stylesheet instruction of the source names. */
        XmlDocument embeddedStylesheet(XmlDocument source)
        {
            String find = "let $d := . return (//processing-instruction('xml-stylesheet') ! parse-xml('<a ' || . || '/>')"
                + "/a[not(@alternate = 'yes')]/@href) ! (if (starts-with(., '#')) then string(.) else string(resolve-uri(., base-uri($d))))";
            List<XPath31Query.Item> r;
            try
            {
                r = new XPath31Query().evaluate(find, source);
            }
            catch (XPath31Error e)
            {
                throw stop("notimpl", e.text);
            }
            if (r.size() != 1) throw stop("notimpl", "several embedded stylesheets");
            String href = r.get(0).string;
            if (!href.startsWith("#")) return readXml(href.startsWith("file://") ? href.substring(7) : href);
            XPath31Query q = new XPath31Query();
            q.addVariable(null, "id", "'" + href.substring(1) + "'");
            r = q.evaluate("//*[@id = $id or @xml:id = $id]", source);
            if (r.size() != 1 || r.get(0).node == null) throw stop("notimpl", "the embedded stylesheet was not found");
            XmlDocument doc = new XmlDocument();
            doc.setUrl(source.url());
            XmlNode copy = XmlDomApi.nodeCopy(doc, r.get(0).node, true);
            XmlDomApi.nodeAppendChild(doc, copy);
            XmlDomApi.nodeReconcileNs(copy);
            return doc;
        }

        /** Run the job with a stylesheet of version 2.0 or 3.0. */
        void run30(XmlDocument xsl, XmlDocument source)
        {
            Xslt30.Settings settings = new Xslt30.Settings();
            Xslt30.Start start = new Xslt30.Start();
            start.xpath.baseUri = first("base");
            start.xpath.now = Long.parseLong(System.getenv("XSLT30_NOW")) * 1000;
            List<String[]> namespaces = new ArrayList<>();
            for (Line l : lines)
            {
                if (l.a == null) continue;
                Name name = splitName(l.a);
                switch (l.key)
                {
                case "static":
                {
                    Xslt30.StaticParam p = new Xslt30.StaticParam();
                    p.uri = name.uri();
                    p.local = name.local();
                    p.select = l.b;
                    settings.staticParams.add(p);
                    break;
                }
                case "param": case "tparam": case "ttunnel":
                {
                    Xslt30.Param p = new Xslt30.Param();
                    p.uri = name.uri();
                    p.local = name.local();
                    p.select = l.b;
                    p.tunnel = l.key.equals("ttunnel");
                    (l.key.equals("param") ? start.params : start.templateParams).add(p);
                    break;
                }
                case "arg": start.args.add(l.a); break;
                case "package": settings.packages.add(readXml(l.a)); break;
                case "template":
                    start.templateUri = name.uri();
                    start.templateName = name.local();
                    break;
                case "mode":
                    start.modeUri = name.uri();
                    start.mode = name.local();
                    break;
                case "function":
                    start.functionUri = name.uri();
                    start.function = name.local();
                    break;
                case "ns": namespaces.add(new String[] { l.a, l.b }); break;
                case "document": case "resource": start.xpath.addResource(l.a, l.b); break;
                case "collection": start.xpath.addCollection(l.a); break;
                case "item": start.xpath.addCollectionItem(l.a, l.b); break;
                default: break;
                }
            }
            start.xpath.namespaces = namespaces.toArray(new String[0][]);
            String output = first("output");
            start.baseOutputUri = output == null || output.equals("#absent") ? null : output;
            start.select = first("select");
            start.matchSelect = first("match");
            start.raw = first("raw") != null;
            start.assertions = first("assertions") != null;
            start.messages = new Xslt30.Messages()
            {
                @Override
                public void message(String xml, boolean terminate)
                {
                    line("message", xml);
                }

                @Override
                public void warning(String text)
                {
                    line("warning", text);
                }

                @Override
                public boolean wantsWarnings()
                {
                    return true;
                }
            };
            start.compile = settings;
            start.source = source;
            Xslt30.Run r;
            try
            {
                r = Xslt30Run.run(Xslt30Compile.compile(xsl, settings), start);
            }
            catch (Xslt30Error e)
            {
                writeError(e);
                return;
            }
            if (start.raw) writeItems(r);
            else write(r, r.results, first("serialize") != null, "text", "tree");
            boolean isText = first("serialize-docs") != null;
            for (Xslt30.Result d = r.results.next; d != null; d = d.next) write(r, d, isText, "doctext", "doc", d.uri);
        }

        /** Split Q{uri}local, the uri is null for other names. */
        static Name splitName(String name)
        {
            int close = name.startsWith("Q{") ? name.indexOf('}') : -1;
            return close < 0 ? new Name(null, name) : new Name(name.substring(2, close), name.substring(close + 1));
        }

        void writeError(Xslt30Error e)
        {
            if (e.notImplemented) line("notimpl", e.text);
            else line("error", e.code, e.uri + ":" + e.line + ": " + e.text);
        }

        /** The result as xml, or the message when it cannot be written so. */
        static String tree(Xslt30.Run r, Seq v)
        {
            try
            {
                return XPath31Host.serialize(r.ctx, v, AS_XML);
            }
            catch (XPath31Error e)
            {
                return e.text;
            }
        }

        /** Write the result as text with the serialization parameters, or as a tree, after the uri. */
        void write(Xslt30.Run r, Xslt30.Result d, boolean isText, String textKey, String treeKey, String... uri)
        {
            try
            {
                List<String> fields = new ArrayList<>(Arrays.asList(uri));
                fields.add(isText ? Xslt30Output.serialize(r, d) : tree(r, d.value));
                line(isText ? textKey : treeKey, fields.toArray(new String[0]));
            }
            catch (Xslt30Error e)
            {
                writeError(e);
            }
        }

        void writeItems(Xslt30.Run r)
        {
            Seq v = r.results.value;
            for (int i = 0; i < v.n(); i++)
            {
                XmlNode n = XPath31Host.node(v, i);
                String type = XPath31Host.type(v, i), s = "";
                int kind = n != null ? XmlDomApi.nodeKind(n) : 0;
                if (n != null && (kind == XmlDomApi.ATTRIBUTE || kind == XmlDomApi.NAMESPACE))
                {
                    type = "attribute";
                    s = XmlDomApi.nodeStringValue(n);
                }
                else if (n != null)
                {
                    type = kind == XmlDomApi.DOCUMENT ? "document" : "node";
                    Seq one = new Seq();
                    XPath31Host.addItem(one, v, i);
                    s = tree(r, one);
                }
                else if (type.indexOf('(') >= 0) type = "function";
                else if (type.equals("xs:QName"))
                {
                    String[] q = XPath31Host.qname(v, i);
                    s = "Q{" + (q[0] != null ? q[0] : "") + "}" + q[1];
                }
                else s = XPath31Host.string(v, i);
                line("item", type, s);
            }
        }

        /** Run the job with a stylesheet of version 1.0 or 1.1. */
        void run10(XmlDocument xsl, XmlDocument source)
        {
            for (String key : new String[] { "package", "static", "select", "template", "mode", "function", "raw", "collection" })
            {
                if (first(key) != null) throw stop("notimpl", key);
            }
            if (source == null) throw stop("notimpl", "no source document");

            StringBuilder messages = new StringBuilder();
            boolean[] compiling = { true };
            String[] error = { "" };
            Settings settings = new Settings();
            settings.message_callback = m ->
            {
                if (compiling[0])
                {
                    if (error[0].isEmpty()) error[0] = m;
                    return;
                }
                messages.append(m);
                line("message", m.replace("&", "&amp;").replace("<", "&lt;"));
            };
            for (XmlNode n = xsl.firstChild(); n != null; n = n.next())
            {
                if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT) XmlDomApi.nodeReconcileNs(n);
            }
            Stylesheet style = Xslt.compile(xsl, settings);
            if (style == null) throw stop("error", "NONE", error[0]);
            compiling[0] = false;
            Map<String, String> params = new LinkedHashMap<>();
            for (Line l : lines)
            {
                if (l.key.equals("param") && l.b != null) params.put(l.a.startsWith("Q{}") ? l.a.substring(3) : l.a, l.b);
            }
            String[] list = new String[2 * params.size()];
            int k = 0;
            for (Map.Entry<String, String> e : params.entrySet())
            {
                list[k++] = e.getKey();
                list[k++] = e.getValue();
            }
            int[] type = { Transform.OUTPUT_XML };
            XmlDocument result = Transform.applyStylesheet(style, source, k == 0 ? null : list, type);
            if (result == null) throw stop("error", "NONE", messages.toString());
            if (first("serialize") != null)
            {
                byte[] text = Transform.saveResultToString(result, style, type[0]);
                line("text", text == null ? "" : new String(text, StandardCharsets.UTF_8));
            }
            else line("tree", new XPath31Query().evaluate(TREE, result).get(0).string);
        }

        void run()
        {
            String stylesheet = first("stylesheet"), path = first("source"), text = first("sourcetext"), base = first("base");
            XmlDocument doc = path != null ? readXml(path) : null;
            if (text != null) doc = parseXml(text.getBytes(StandardCharsets.UTF_8), (base != null ? base : "") + "inline.xml");
            XmlDocument xsl = stylesheet != null ? readXml(stylesheet) : doc != null ? embeddedStylesheet(doc) : null;
            if (xsl == null) return;
            XmlNode root = xsl.rootElement();
            XmlAttr version = root != null ? XmlDomApi.nodeGetAttr(root, "version", null) : null;
            if (root != null && version == null) version = XmlDomApi.nodeGetAttr(root, "version", XSL);
            if (version != null && version.value().startsWith("1.")) run10(xsl, doc);
            else run30(xsl, doc);
        }
    }

    static String escape(String s)
    {
        return s.replace("\\", "\\\\").replace("\n", "\\n").replace("\r", "\\r").replace("\t", "\\t");
    }

    static String unescape(String s)
    {
        if (s.indexOf('\\') < 0) return s;
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (c == '\\' && i + 1 < s.length())
            {
                c = s.charAt(++i);
                c = c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c;
            }
            b.append(c);
        }
        return b.toString();
    }

    /** Run the job in a thread of its own and return what it wrote, when it ended well. */
    static String runGuarded(Job j)
    {
        String[] crash = new String[1];
        Thread t = new Thread(null, () ->
        {
            try
            {
                j.run();
            }
            catch (Stop e)
            {
                // The output is written.
            }
            catch (Throwable e)
            {
                StackTraceElement[] at = e.getStackTrace();
                crash[0] = e + (at.length > 0 ? " at " + at[0] : "");
            }
        }, "case", STACK);
        t.setDaemon(true);
        t.start();
        try
        {
            t.join(TIMEOUT_MS);
        }
        catch (InterruptedException e)
        {
            throw new IllegalStateException(e);
        }
        synchronized (j)
        {
            j.closed = true;
            if (t.isAlive()) return "crash\ttimeout\n";
            if (crash[0] != null) return "crash\t" + escape(crash[0]) + "\n";
            return j.out.toString();
        }
    }

    static void runSet(String jobDir, String outDir, String set) throws IOException
    {
        Job job = new Job();
        try (BufferedWriter out = Files.newBufferedWriter(Path.of(outDir, set + ".out"), StandardCharsets.UTF_8))
        {
            // Only a newline ends a line.
            for (String line : Files.readString(Path.of(jobDir, set + ".job"), StandardCharsets.UTF_8).split("\n"))
            {
                if (line.startsWith("case\t") || line.startsWith("skip\t")) out.write(line + "\n");
                else if (line.equals("end"))
                {
                    if (!job.lines.isEmpty()) out.write(runGuarded(job));
                    job = new Job();
                    out.write("end\n");
                }
                else
                {
                    String[] f = Arrays.copyOf(line.split("\t", 4), 4);
                    for (int i = 0; i < 4; i++) if (f[i] != null) f[i] = unescape(f[i]);
                    job.lines.add(new Line(f[0], f[1], f[2], f[3]));
                }
            }
        }
    }

    public static void main(String[] args) throws Exception
    {
        if (args.length < 2)
        {
            System.err.println("Usage: SuiteRun JOB_DIR OUT_DIR [SET...]");
            System.exit(2);
        }
        List<File> jobs = new ArrayList<>();
        for (int i = 2; i < args.length; i++) jobs.add(new File(args[0], args[i] + ".job"));
        if (jobs.isEmpty())
        {
            File[] all = new File(args[0]).listFiles((d, name) -> name.endsWith(".job"));
            if (all == null) throw new IOException("cannot read " + args[0]);
            Collections.addAll(jobs, all);
        }
        // The largest set first, so that it is not alone at the end.
        jobs.sort((a, b) -> a.length() != b.length() ? Long.compare(b.length(), a.length()) : a.compareTo(b));
        ExecutorService pool = Executors.newFixedThreadPool(Math.max(1, Math.min(16, Runtime.getRuntime().availableProcessors() / 2)));
        List<Future<?>> running = new ArrayList<>();
        for (File f : jobs)
        {
            String set = f.getName().substring(0, f.getName().length() - 4);
            running.add(pool.submit(() ->
            {
                runSet(args[0], args[1], set);
                return null;
            }));
        }
        for (Future<?> f : running) f.get();
        // A case that did not finish in time can still be running.
        System.exit(0);
    }
}
