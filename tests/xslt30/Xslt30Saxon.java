/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

import java.io.File;
import java.io.PrintStream;
import java.io.StringReader;
import java.io.StringWriter;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

import javax.xml.transform.Source;
import javax.xml.transform.stream.StreamSource;

import net.sf.saxon.expr.XPathContext;
import net.sf.saxon.lib.Resource;
import net.sf.saxon.lib.ResourceCollection;
import net.sf.saxon.om.Item;
import net.sf.saxon.s9api.Destination;
import net.sf.saxon.s9api.DocumentBuilder;
import net.sf.saxon.s9api.Processor;
import net.sf.saxon.s9api.QName;
import net.sf.saxon.s9api.RawDestination;
import net.sf.saxon.s9api.SaxonApiException;
import net.sf.saxon.s9api.Serializer;
import net.sf.saxon.s9api.XPathCompiler;
import net.sf.saxon.s9api.XdmAtomicValue;
import net.sf.saxon.s9api.XdmDestination;
import net.sf.saxon.s9api.XdmItem;
import net.sf.saxon.s9api.XdmNode;
import net.sf.saxon.s9api.XdmNodeKind;
import net.sf.saxon.s9api.XdmValue;
import net.sf.saxon.s9api.XmlProcessingError;
import net.sf.saxon.s9api.Xslt30Transformer;
import net.sf.saxon.s9api.XsltCompiler;
import net.sf.saxon.s9api.XsltExecutable;
import net.sf.saxon.trans.XPathException;

/**
   Run the jobs of the W3C XSLT 3.0 test suite with Saxon-HE, see xslt30_suite.c for the
   job files and the output files. Saxon is the reference: what it passes tells that the
   harness is right, and what it fails needs an explanation.

     java -cp Saxon-HE.jar:xmlresolver.jar:. Xslt30Saxon JOB_DIR OUT_DIR [SET...]
*/
public class Xslt30Saxon
{
    static final long TIMEOUT_MS = 60000;
    static final String XSL = "http://www.w3.org/1999/XSL/Transform";
    static final String DEFAULT = "xslt30:default-collection";
    static final String BASE_OUTPUT = "file:///xslt30/out/result.xml";

    /** A line of a job: the keyword and its fields. */
    record Line(String key, String[] f) { }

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

    static QName name(String eqname)
    {
        int end = eqname.indexOf('}');
        return new QName(eqname.substring(2, end), eqname.substring(end + 1));
    }

    /** The output of a case, a list of lines. */
    static class Out
    {
        final List<String> lines = Collections.synchronizedList(new ArrayList<>());

        void add(String key, String... fields)
        {
            StringBuilder b = new StringBuilder(key);
            for (String f : fields) b.append('\t').append(escape(f));
            lines.add(b.toString());
        }
    }

    /** One case. */
    static class Job
    {
        final List<Line> lines = new ArrayList<>();
        final Out out = new Out();
        final Processor proc = new Processor(false);
        final Map<String, String> documents = new HashMap<>();
        final Map<String, List<String>> collections = new HashMap<>();
        final List<XmlProcessingError> errors = new ArrayList<>();

        String first(String key)
        {
            for (Line l : lines) if (l.key.equals(key)) return l.f.length > 0 ? l.f[0] : "";
            return null;
        }

        boolean has(String key)
        {
            return first(key) != null;
        }

        String xml(XdmNode node) throws SaxonApiException
        {
            StringWriter w = new StringWriter();
            Serializer s = proc.newSerializer(w);
            s.setOutputProperty(Serializer.Property.METHOD, "xml");
            s.setOutputProperty(Serializer.Property.OMIT_XML_DECLARATION, "yes");
            s.setOutputProperty(Serializer.Property.INDENT, "no");
            s.serializeNode(node);
            return w.toString();
        }

        XPathCompiler xpath()
        {
            XPathCompiler c = proc.newXPathCompiler();
            c.setLanguageVersion("3.1");
            for (Line l : lines) if (l.key.equals("ns")) c.declareNamespace(l.f[0], l.f[1]);
            c.setBaseURI(URI.create(first("base")));
            return c;
        }

        Map<QName, XdmValue> params(String key) throws SaxonApiException
        {
            Map<QName, XdmValue> m = new LinkedHashMap<>();
            for (Line l : lines) if (l.key.equals(key)) m.put(name(l.f[0]), xpath().evaluate(l.f[1], null));
            return m;
        }

        /** Saxon writes both file:/dir and file:///dir. */
        static String key(String uri)
        {
            return uri == null ? "" : uri.replaceFirst("^file:///", "file:/");
        }

        /** Never use the network: an unknown uri that is not a file can not be found. */
        Source resolve(String uri) throws XPathException
        {
            String path = documents.get(key(uri));
            if (path != null)
            {
                StreamSource s = new StreamSource(new File(path));
                s.setSystemId(uri);
                return s;
            }
            if (uri != null && uri.startsWith("http")) throw new XPathException("not found " + uri, "FODC0002");
            return null;
        }

        ResourceCollection collection(String uri) throws XPathException
        {
            List<String> items = collections.get(uri.equals(DEFAULT) ? "" : key(uri));
            if (items == null) throw new XPathException("no collection " + uri, "FODC0002");
            return new ResourceCollection()
            {
                public String getCollectionURI() { return uri; }
                public Iterator<String> getResourceURIs(XPathContext c) { return items.iterator(); }
                public boolean isStable(XPathContext c) { return true; }
                public Iterator<? extends Resource> getResources(XPathContext c)
                {
                    List<Resource> rs = new ArrayList<>();
                    for (String u : items) rs.add(new Resource()
                    {
                        public String getResourceURI() { return u; }
                        public String getContentType() { return "application/xml"; }
                        public Item getItem() throws XPathException
                        {
                            try
                            {
                                String[] parts = u.split("#", 2);
                                XdmNode doc = proc.newDocumentBuilder().build(resolve(u));
                                if (parts.length == 1) return doc.getUnderlyingNode();
                                XPathCompiler xp = proc.newXPathCompiler();
                                return ((XdmNode)xp.evaluate("id('" + parts[1] + "')", doc)).getUnderlyingNode();
                            }
                            catch (SaxonApiException e)
                            {
                                throw new XPathException(e.getMessage(), "FODC0002");
                            }
                        }
                    });
                    return rs.iterator();
                }
            };
        }

        void setUp()
        {
            List<String> items = null;
            for (Line l : lines)
            {
                switch (l.key)
                {
                case "document", "resource" -> documents.put(key(l.f[0]), l.f[1]);
                case "item" -> { documents.put(key(l.f[0]), l.f[1]); items.add(l.f[0]); }
                case "collection" -> collections.put(key(l.f[0]), items = new ArrayList<>());
                default -> { }
                }
            }
            var config = proc.getUnderlyingConfiguration();
            var standard = config.getResourceResolver();
            config.setResourceResolver(r ->
            {
                Source s = resolve(r.uri);
                return s != null ? s : standard.resolve(r);
            });
            config.setDefaultCollection(DEFAULT);
            var finder = config.getCollectionFinder();
            // A few cases use the directory collections of Saxon.
            config.setCollectionFinder((c, uri) -> uri.contains("?select=") ? finder.findCollection(c, uri) : collection(uri));
        }

        void report(XmlProcessingError e)
        {
            if (e.isWarning()) out.add("warning", e.getMessage());
            else errors.add(e);
        }

        XsltExecutable compile() throws SaxonApiException
        {
            XsltCompiler c = proc.newXsltCompiler();
            c.setErrorReporter(this::report);
            c.setAssertionsEnabled(has("assertions"));
            params("static").forEach(c::setParameter);
            // A package can use the packages after it in the list, and before it.
            List<Line> packages = new ArrayList<>();
            for (Line l : lines) if (l.key.equals("package")) packages.add(l);
            for (int round = packages.size(); round > 0 && !packages.isEmpty(); round--)
            {
                for (Line l : new ArrayList<>(packages))
                {
                    try
                    {
                        c.importPackage(c.compilePackage(new StreamSource(new File(l.f[0]))));
                        packages.remove(l);
                        errors.clear();
                    }
                    catch (SaxonApiException e)
                    {
                        if (round == 1) throw e;
                        errors.clear();
                    }
                }
            }
            Source s = has("embedded") ? c.getAssociatedStylesheet(source(), null, null, null)
                                       : new StreamSource(new File(first("stylesheet")));
            return c.compile(s);
        }

        Source source()
        {
            if (has("sourcetext")) return new StreamSource(new StringReader(first("sourcetext")), first("base") + "inline.xml");
            return has("source") ? new StreamSource(new File(first("source"))) : null;
        }

        void writeItems(XdmValue value) throws SaxonApiException
        {
            for (XdmItem it : value)
            {
                if (it instanceof XdmNode n)
                {
                    boolean doc = n.getNodeKind() == XdmNodeKind.DOCUMENT;
                    if (n.getNodeKind() == XdmNodeKind.ATTRIBUTE || n.getNodeKind() == XdmNodeKind.NAMESPACE)
                    {
                        out.add("item", "attribute", n.getStringValue());
                    }
                    else out.add("item", doc ? "document" : "node", xml(n));
                }
                else if (it instanceof XdmAtomicValue a)
                {
                    QName t = a.getTypeName();
                    boolean xs = "http://www.w3.org/2001/XMLSchema".equals(t.getNamespace());
                    out.add("item", xs ? "xs:" + t.getLocalName() : t.getEQName(), xs && t.getLocalName().equals("QName") ? a.getQNameValue().getEQName() : a.getStringValue());
                }
                else out.add("item", "function", it.toString());
            }
        }

        void run() throws SaxonApiException
        {
            setUp();
            XsltExecutable exe = compile();
            Xslt30Transformer t = exe.load30();
            t.setErrorReporter(this::report);
            t.setMessageHandler(m ->
            {
                try { out.add("message", xml(m.getContent())); }
                catch (Exception e) { out.add("message", m.getStringValue()); }
            });
            String base = first("output");
            if (base == null) t.setBaseOutputURI(BASE_OUTPUT);
            else if (!base.equals("#absent")) t.setBaseOutputURI(base);

            XdmItem context = null;
            if (has("source") || has("sourcetext"))
            {
                DocumentBuilder b = proc.newDocumentBuilder();
                b.setWhitespaceStrippingPolicy(exe.getWhitespaceStrippingPolicy());
                context = b.build(source());
            }
            if (has("select"))
            {
                XdmValue v = xpath().evaluate(first("select"), context);
                context = v.size() == 0 ? null : v.itemAt(0);
            }

            t.setStylesheetParameters(params("param"));
            t.setInitialTemplateParameters(params("tparam"), false);
            t.setInitialTemplateParameters(params("ttunnel"), true);
            if (context != null) t.setGlobalContextItem(context);

            // The results of xsl:result-document, written when all is done.
            boolean serializeDocs = has("serialize-docs");
            Map<String, Object> docs = new LinkedHashMap<>();
            t.setResultDocumentHandler(uri ->
            {
                if (serializeDocs)
                {
                    StringWriter w = new StringWriter();
                    docs.put(uri.toString(), w);
                    return proc.newSerializer(w);
                }
                XdmDestination d = new XdmDestination();
                docs.put(uri.toString(), d);
                return d;
            });

            StringWriter text = new StringWriter();
            XdmDestination tree = new XdmDestination();
            RawDestination raw = new RawDestination();
            Destination d = has("serialize") ? proc.newSerializer(text) : has("raw") ? raw : tree;

            if (has("function"))
            {
                List<XdmValue> args = new ArrayList<>();
                for (Line l : lines) if (l.key.equals("arg")) args.add(xpath().evaluate(l.f[0], null));
                t.callFunction(name(first("function")), args.toArray(new XdmValue[0]), d);
            }
            else if (has("template")) t.callTemplate(name(first("template")), d);
            else
            {
                String mode = first("mode");
                XdmValue match = has("match") ? xpath().evaluate(first("match"), null) : context;
                if (mode == null && match == null) t.callTemplate(new QName(XSL, "initial-template"), d);
                else
                {
                    if (mode != null)
                    {
                        if (mode.equals("#unnamed")) t.setInitialMode(new QName(XSL, "unnamed"));
                        else if (mode.equals("#default")) t.setInitialMode(new QName(XSL, "default"));
                        else t.setInitialMode(name(mode));
                    }
                    if (match == null) throw new SaxonApiException(new XPathException("no initial match selection", "XTDE0044"));
                    t.applyTemplates(match, d);
                }
            }
            if (d == tree) out.add("tree", xml(tree.getXdmNode()));
            else if (d == raw) writeItems(raw.getXdmValue());
            else out.add("text", text.toString());
            for (var e : docs.entrySet())
            {
                if (e.getValue() instanceof XdmDestination x) out.add("doc", e.getKey(), xml(x.getXdmNode()));
                else out.add("doctext", e.getKey(), e.getValue().toString());
            }
        }

        void runGuarded()
        {
            String code = null, message = "";
            try
            {
                run();
                return;
            }
            catch (SaxonApiException e)
            {
                // The first reported error tells more than the one that ended the compilation.
                code = e.getErrorCode() == null ? null : e.getErrorCode().getLocalName();
                message = String.valueOf(e.getMessage());
                for (XmlProcessingError p : errors)
                {
                    if (p.getErrorCode() == null) continue;
                    code = p.getErrorCode().getLocalName();
                    message = p.getMessage();
                    break;
                }
            }
            catch (StackOverflowError e)
            {
                code = "STACK";
                message = "stack overflow";
            }
            catch (Throwable e)
            {
                out.add("crash", e.toString());
                return;
            }
            out.add("error", code == null ? "NONE" : code, message);
        }
    }

    static void runSet(File jobs, File result) throws Exception
    {
        try (PrintStream o = new PrintStream(result, StandardCharsets.UTF_8))
        {
            Job job = null;
            for (String s : Files.readAllLines(jobs.toPath()))
            {
                String[] f = s.split("\t", -1);
                String[] rest = Arrays.stream(f).skip(1).map(Xslt30Saxon::unescape).toArray(String[]::new);
                if (f[0].equals("case"))
                {
                    job = new Job();
                    o.println(s);
                }
                else if (f[0].equals("skip")) o.println(s);
                else if (!f[0].equals("end")) job.lines.add(new Line(f[0], rest));
                else
                {
                    if (!job.lines.isEmpty())
                    {
                        Thread t = new Thread(null, job::runGuarded, "case", 64L << 20);
                        t.setDaemon(true);
                        t.start();
                        t.join(TIMEOUT_MS);
                        // It can not be stopped, the program exits without it.
                        if (t.isAlive()) o.println("crash\ttimeout");
                        else job.out.lines.forEach(o::println);
                    }
                    o.println("end");
                }
            }
        }
    }

    public static void main(String[] args) throws Exception
    {
        List<String> sets = new ArrayList<>(Arrays.asList(args).subList(2, args.length));
        if (sets.isEmpty())
        {
            for (String f : new File(args[0]).list()) if (f.endsWith(".job")) sets.add(f.substring(0, f.length() - 4));
            Collections.sort(sets);
        }
        // A set on each thread, a few since some cases need much memory.
        var pool = Executors.newFixedThreadPool(Math.min(8, Runtime.getRuntime().availableProcessors()));
        List<Future<?>> all = new ArrayList<>();
        for (String set : sets) all.add(pool.submit(() ->
        {
            runSet(new File(args[0], set + ".job"), new File(args[1], set + ".out"));
            return null;
        }));
        for (Future<?> f : all) f.get();
        System.out.flush();
        Runtime.getRuntime().halt(0);
    }
}
