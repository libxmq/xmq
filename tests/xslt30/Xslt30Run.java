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
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Query;

/**
   Run the jobs of the W3C XSLT 3.0 test suite with the engines of xmqj, see xslt30_suite.c for the
   job files and the output files. It is the same program as xslt30_run.c, so that the output files
   can be compared.

     java -cp build/classes:. org.libxmq.imp.xml.xslt30.Xslt30Run JOB_DIR OUT_DIR [SET...]

   Each case runs in its own thread with a time limit and a large stack, in one process.

   A stylesheet with version 1.0 or 1.1 is run with the XSLT 1.0 engine, the ways to start a
   transform that XSLT 1.0 does not have are notimpl. The others need the XSLT 3.0 engine.
*/
public class Xslt30Run
{
    static final long TIMEOUT_MS = 20000;
    static final long STACK = 1L << 30;
    static final String XSL = "http://www.w3.org/1999/XSL/Transform";
    static final String TREE = "serialize(., map { 'method': 'xml', 'omit-xml-declaration': true(), 'indent': false() })";
    /** compare_out.py counts a case with this message as not yet ported. */
    static final String NOT_YET = "not ported yet";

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
            throw stop("notimpl", NOT_YET);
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
            System.err.println("Usage: Xslt30Run JOB_DIR OUT_DIR [SET...]");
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
