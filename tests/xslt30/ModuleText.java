/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;

import org.libxmq.ParseException;
import org.libxmq.imp.XsltSupport;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.HostFunction;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Pattern;
import org.libxmq.imp.xml.xslt30.Xslt30.AttrType;
import org.libxmq.imp.xml.xslt30.Xslt30.Compiler;
import org.libxmq.imp.xml.xslt30.Xslt30.Declaration;
import org.libxmq.imp.xml.xslt30.Xslt30.Element;
import org.libxmq.imp.xml.xslt30.Xslt30.Expose;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Part;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;
import org.libxmq.imp.xml.xslt30.Xslt30.StaticParam;

/**
   What the first part of the XSLT 3.0 compiler makes of stylesheets as text, the same program as
   module_text.c, which describes it.

     java -cp build/classes:. org.libxmq.imp.xml.xslt30.ModuleText LIST OUT

   The groups of the list, each begins with a line G, run at the same time.
*/
public class ModuleText
{
    static final long STACK = 1L << 28;
    static final boolean FULL = System.getenv("MODULE_TEXT_FULL") != null;

    java.io.ByteArrayOutputStream file = new java.io.ByteArrayOutputStream();
    StringBuilder out;
    String sheet;
    int number;

    void beginLine(String key, int number)
    {
        out = new StringBuilder(sheet).append(' ').append(key);
        if (number >= 0) out.append(number);
        out.append(' ');
    }

    static long hash(byte[] s, int from)
    {
        long h = 0xcbf29ce484222325L;
        for (int i = from; i < s.length; i++) h = (h ^ (s[i] & 255)) * 1099511628211L;
        return h;
    }

    void endLine()
    {
        byte[] line = out.toString().getBytes(StandardCharsets.UTF_8);
        int keep = line.length;
        if (keep > 1000 && !FULL)
        {
            keep = 600;
            while ((line[keep] & 0xc0) == 0x80) keep--;
        }
        file.write(line, 0, keep);
        if (keep < line.length)
        {
            file.writeBytes(String.format("#%d:%016x", line.length, hash(line, keep)).getBytes(StandardCharsets.UTF_8));
        }
        file.write('\n');
    }

    void writeText(String s)
    {
        if (s == null) out.append('-');
        else out.append('"').append(s.replace("\\", "\\\\").replace("\n", "\\n").replace("\r", "\\r").replace("\t", "\\t")).append('"');
    }

    void writeError(Xslt30Error e)
    {
        out.append("error ").append(e.code).append(e.notImplemented ? "not implemented" : "").append(' ').append(e.uri).append(':').append(e.line).append(' ');
        writeText(e.text);
        if (e.info != null) out.append(" info");
    }

    void writeName(Name n)
    {
        if (n.uri() != null) out.append('{').append(n.uri()).append('}');
        out.append(n.local() != null ? n.local() : "-");
    }

    void writeValue(Seq v)
    {
        for (int i = 0; i < v.n(); i++)
        {
            out.append(' ').append(XPath31Host.type(v, i)).append(' ');
            try
            {
                writeText(XPath31Host.string(v, i));
            }
            catch (XPath31Error e)
            {
                out.append(e.code).append(' ');
                writeText(e.text);
            }
        }
    }

    void writeStatic(Static st)
    {
        out.append(" static version ").append(String.format(java.util.Locale.ROOT, "%.4f", st.version)).append(" expand ").append(st.expandText ? 1 : 0).append(" mode ");
        writeName(st.defaultMode);
        out.append(" base ");
        writeText(st.xpath.baseUri);
        out.append(" ns ");
        writeText(st.defaultNs);
        for (String[] ns : st.xpath.namespaces) out.append(' ').append(ns[0]).append('=').append(ns[1]);
        out.append(" elements ");
        writeText(st.xpath.defaultElementNamespace);
        out.append(" collation ");
        writeText(st.xpath.defaultCollation);
        out.append(" excluded");
        for (String s : st.excluded) out.append(' ').append(s);
        out.append(" extensions");
        for (String s : st.extensions) out.append(' ').append(s);
        out.append(" package ").append(st.pkg.name != null ? st.pkg.name : "-");
    }

    static final String[] KINDS = { "name", "template", "runtime", "type", "pattern" };

    void writeAs(Compiler c, XmlNode node, Static st, int kind, String text)
    {
        out.append(" | ").append(KINDS[kind]).append(' ');
        c.staticSt = st;
        c.isStatic = kind != 4;
        try
        {
            if (kind == 0) writeName(Xslt30Module.name(c, node, st, text));
            if (kind == 1)
            {
                for (Part p : Xslt30Module.template(c, node, st, text))
                {
                    if (p.expr() != null) out.append("[expr]");
                    else writeText(p.text());
                }
            }
            if (kind == 2)
            {
                try
                {
                    writeName(Xslt30Module.runtimeName(c, text, "http://default", "XTDE1234"));
                }
                catch (XPath31Error e)
                {
                    out.append(e.code).append(' ');
                    writeText(e.text);
                }
            }
            if (kind == 3)
            {
                Xslt30Module.expr(c, node, st, text, true);
                out.append("ok");
            }
            if (kind == 4) out.append(XPath31Pattern.size(Xslt30Module.pattern(c, node, st, text)));
        }
        catch (Xslt30Error e)
        {
            writeError(e);
        }
    }

    void writeNode(Compiler c, XmlNode n, Static parent)
    {
        beginLine("n", number++);
        if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT)
        {
            out.append("kind ").append(XmlDomApi.nodeKind(n)).append(' ');
            writeText(XmlDomApi.nodeContent(n));
            endLine();
            return;
        }
        Static st = (Static)XmlDomApi.nodeUserData(n);
        String uri = XmlDomApi.nodeNsUri(n);
        out.append(XmlDomApi.nodeLine(n)).append(" {").append(uri != null ? uri : "").append('}').append(XmlDomApi.nodeName(n));
        if (st != parent) writeStatic(st);
        for (XmlAttr a : XmlDomApi.nodeAttrs(n))
        {
            uri = XmlDomApi.nodeNsUri(a);
            String name = XmlDomApi.attrName(a), v = XmlDomApi.nodeStringValue(a);
            out.append(" @{").append(uri != null ? uri : "").append('}').append(name).append('=');
            writeText(v);
            out.append(' ').append(Xslt30Module.bool(v)).append(Xslt30Package.isVersion(v) ? 1 : 0).append(Xslt30Module.isReserved(v) ? 1 : 0);
            writeAs(c, n, st, 0, v);
            writeAs(c, n, st, 1, v);
            writeAs(c, n, st, 2, v);
            if (name.equals("as")) writeAs(c, n, st, 3, v);
            if (name.equals("match") || name.equals("count") || name.equals("from")) writeAs(c, n, st, 4, v);
        }
        endLine();
        for (XmlNode k = XmlDomApi.nodeFirstChild(n); k != null; k = XmlDomApi.nodeNext(k)) writeNode(c, k, st);
    }

    void writeExposes(Expose e)
    {
        for (; e != null; e = e.next)
        {
            out.append(" (").append(e.kind).append(" {").append(e.uri).append('}').append(e.local).append('#').append(e.arity)
                .append(" rank ").append(e.rank).append(" visibility ").append(e.visibility).append(')');
        }
    }

    void doSheet(XmlDocument dom, Xslt30.Settings settings)
    {
        Compiler c = Xslt30Module.newCompiler(settings);
        try
        {
            Xslt30Module.readModules(c, dom);
        }
        catch (Xslt30Error e)
        {
            beginLine("e", -1);
            writeError(e);
            endLine();
            return;
        }
        int i = 0;
        for (Package p = c.s.top; p != null; p = p.next)
        {
            beginLine("p", i++);
            writeText(p.name);
            out.append(" version ").append(p.version).append(" explicit ").append(p.isExplicit ? 1 : 0).append(" modes ")
                .append(p.declaredModes ? 1 : 0).append(" default ");
            writeName(p.defaultMode);
            out.append(" user ");
            writeText(p.user != null ? p.user.name : null);
            for (Package u = p.firstUsed; u != null; u = u.nextUsed) out.append(" uses ").append(u.name);
            writeExposes(p.accepts);
            endLine();
        }
        i = 0;
        for (Declaration d = c.first; d != null; d = d.next)
        {
            beginLine("d", i++);
            out.append("precedence ").append(d.level.firstPrecedence).append('-').append(d.level.precedence).append(d.isRoot ? " root" : "")
                .append(" module ").append(XmlDomApi.domUrl(XmlDomApi.nodeDom(d.node)));
            if (d.overrides != null) out.append(" overrides ").append(d.overrides.name != null ? d.overrides.name : "-");
            if (d.component != null)
            {
                out.append(" static ");
                writeName(d.component.name);
                out.append(' ').append(d.component.global);
                writeValue(d.component.value);
            }
            endLine();
        }
        number = 0;
        for (Declaration d = c.first; d != null; d = d.next)
        {
            // The children of the root element are declarations of their own.
            if (d.isRoot && Xslt30Module.isXsl(d.node)) continue;
            if (XmlDomApi.nodeDom(d.node) == XmlDomApi.nodeDom(c.first.node) || FULL)
            {
                writeNode(c, d.node, null);
                continue;
            }
            // Another module is included by many stylesheets, so its declaration is one line with the hash of all.
            java.io.ByteArrayOutputStream f = file;
            file = new java.io.ByteArrayOutputStream();
            int first = number;
            writeNode(c, d.node, null);
            byte[] text = file.toByteArray();
            file = f;
            beginLine("h", first);
            out.append(number - first).append(' ').append(String.format("%d:%016x", text.length, hash(text, 0)));
            endLine();
        }
    }

    static final String START = "xsl:stylesheet(version=3.0 xmlns:xsl=http://www.w3.org/1999/XSL/Transform "
        + "xmlns:xs=http://www.w3.org/2001/XMLSchema xmlns:f=http://f xmlns:e=http://e) {\n";

    /** The document of a body, see static.txt. */
    static XmlDocument parse(String body, String uri)
    {
        String text = body.startsWith("=") ? body.substring(1) : START + body + "\n}";
        try
        {
            XmlDocument dom = XsltSupport.parseModule(text.getBytes(StandardCharsets.UTF_8));
            XmlDomApi.domSetUrl(dom, uri);
            return dom;
        }
        catch (ParseException e)
        {
            throw new IllegalArgumentException(text, e);
        }
    }

    void doFile(String file) throws IOException
    {
        Map<String, String> modules = new HashMap<>();
        Xslt30.Settings settings = new Xslt30.Settings();
        for (String line : Files.readAllLines(Path.of(file)))
        {
            String[] f = line.split("\t", 4);
            if (f[0].equals("module") && f.length > 2) modules.putIfAbsent(f[1], f.length > 3 ? f[2] + "\t" + f[3] : f[2]);
            else if (f[0].equals("package") && f.length > 2) settings.packages.add(parse(f[2], "file:///test/" + f[1]));
            else if (f[0].equals("param") && f.length > 2)
            {
                StaticParam p = new StaticParam();
                p.local = f[1];
                p.select = f[2];
                settings.staticParams.add(p);
            }
            else
            {
                String body = f[0].equals("dump") && f.length > 2 ? f[2] : (f[0].equals("case") || f[0].equals("run")) && f.length > 3 ? f[3] : null;
                if (body == null) continue;
                sheet = file + ":" + f[1];
                Map<String, String> m = modules;
                settings.loader = uri ->
                {
                    String b = m.get(uri.substring(uri.lastIndexOf('/') + 1));
                    return b != null ? parse(b, uri) : null;
                };
                doSheet(parse(body, "file:///test/main"), settings);
                modules = new HashMap<>();
                settings = new Xslt30.Settings();
            }
        }
    }

    static XmlDocument loadPath(String path, String[] message) throws IOException
    {
        Path p = Path.of(path);
        XmlDocument dom = Xslt30Module.loadFile("file://" + (Files.exists(p) ? p.toRealPath().toString() : path), message);
        if (dom != null) XmlDomApi.domSetUrl(dom, path);
        return dom;
    }

    static final String[] VALUES = { "'a'", "1", "()", "(1, 2)", "xs:anyURI('u')", "parse-xml('<a/>')", "fn:QName('u', 'a:b')", "true()", "map{}" };

    void doTables()
    {
        sheet = "tables";
        for (int i = 0; i < Xslt30.NUM_ELEMENTS; i++)
        {
            Element e = Xslt30Elements.element(i);
            beginLine("element", i);
            out.append(e.name()).append(' ').append(Xslt30Elements.findElement(e.name())).append(' ').append(e.kind()).append(" content ");
            writeText(e.content());
            for (int k = 0; k < Xslt30.NUM_ELEMENTS; k++)
            {
                // All attributes of all elements.
                String attrs = Xslt30Elements.element(k).attrs();
                if (attrs.isEmpty()) continue;
                for (String a : attrs.split(" "))
                {
                    String name = a.substring(0, a.indexOf(':'));
                    AttrType t = Xslt30Elements.findAttr(e, name);
                    if (t == null) continue;
                    out.append(' ').append(name).append(' ').append(t.kind).append(' ').append(t.isTemplate ? 1 : 0).append(' ')
                        .append(t.required ? 1 : 0).append(' ').append(t.words);
                    if (Xslt30Elements.isStandardAttr(name)) out.append(" standard");
                }
            }
            for (String name : Xslt30Elements.required(e)) out.append(" required ").append(name);
            endLine();
        }
        // The functions, when the stylesheet is compiled.
        Compiler c = Xslt30Module.newCompiler(null);
        Xslt30Module.readModules(c, parse("", "file:///test/main"));
        c.staticSt = (Static)XmlDomApi.nodeUserData(c.first.node);
        for (int i = 0; i < c.s.systemFunctions.length; i++)
        {
            for (int round = 0; round < 3; round++)
            {
                beginLine(round == 0 ? "static" : round == 1 ? "compile" : "run", i);
                out.append(Xslt30Module.functionName(i));
                c.isStatic = round == 0;
                if (round == 2 && i == 0) Xslt30Module.finishNames(c);
                for (int arity = 0; arity < 5; arity++)
                {
                    HostFunction h = c.pkg.names.findFunction("http://www.w3.org/2005/xpath-functions", Xslt30Module.functionName(i), arity);
                    if (h == null)
                    {
                        out.append(" -");
                        continue;
                    }
                    out.append(' ').append(h.id);
                    // Which values are of the types.
                    for (int k = 0; k < VALUES.length; k++)
                    {
                        Seq v = XPath31Host.run(c.s.ctx, XPath31.compile(VALUES[k], null), null);
                        out.append(k > 0 ? ',' : ':');
                        for (int p = 0; p < arity; p++) out.append(XPath31Host.isInstance(c.s.ctx, v, h.paramTypes[p]) ? 1 : 0);
                        out.append(XPath31Host.isInstance(c.s.ctx, v, h.resultType) ? 1 : 0);
                    }
                }
                endLine();
            }
        }
    }

    static final String[] VERSIONS =
    {
        "1", "1.0", "1.0.0", "01", "2", "2.0.1", "10", "2-alpha", "2-beta", "2.0-alpha", "2.1-alpha",
        "1.2.3", "1.2.4", " 3 ", "0", "0.0", "0-x", "3.", "", "a", "1..2", "1-", "1-1", "1.-a", "1-å.b", "1-a b", "99999999999999999999.1"
    };
    static final String[] RANGES =
    {
        "*", "1", "1.0", "2.*", "2.0.*", "1.2.*", "1+", "2.0.1+", "to 2", "to 2.0.*", "1 to 2", "1 to 2.*", "1.2.3 to 1.2.4",
        "2-alpha", "2-alpha.*", "2-alpha+", "2-alpha to 2-beta", "1,2", "1, 3", " 1.2.3 , 10 ", "", ",", "1,", "to", "1 to", "to to 2", "x", "1 to x", "x to 1", "0", "0.*",
        "0+", "+", ".*", "1 *", "* ", "1.*.*", "1\tto\t2", "tot 2", "1to 2", "99999999999999999999+", "2.0.* to 3", "1 to 2 to 3", "to 2-alpha.*", "to 2.0-alpha"
    };

    void doVersions()
    {
        sheet = "versions";
        int nv = VERSIONS.length;
        List<XmlDocument> packages = new ArrayList<>();
        for (String v : VERSIONS) packages.add(parse("=xsl:package(name=a package-version='" + v + "' xmlns:xsl=" + Xslt30.XSL_NS + ")", v));
        // The last one has no version.
        packages.add(parse("=xsl:package(name=' a ' xmlns:xsl=" + Xslt30.XSL_NS + ")", "none"));
        boolean[] bad = new boolean[1];
        for (int r = 0; r < RANGES.length; r++)
        {
            beginLine("range", r);
            writeText(RANGES[r]);
            for (XmlDocument p : packages) out.append(Xslt30Package.packageByName(List.of(p), "a", RANGES[r], bad) != null ? 1 : 0);
            for (int n = 0; n <= nv; n += 3)
            {
                XmlDocument best = Xslt30Package.packageByName(packages.subList(0, n + 1), "a", RANGES[r], bad);
                out.append(' ');
                writeText(best != null ? XmlDomApi.domUrl(best) : null);
            }
            out.append(" bad ").append(bad[0] ? 1 : 0).append(" other ")
                .append(Xslt30Package.packageByName(packages.subList(0, nv), "b", RANGES[r], bad) != null ? 1 : 0);
            endLine();
        }
        // Every pair, the highest of the two.
        for (int i = 0; i < nv; i++)
        {
            beginLine("version", i);
            writeText(VERSIONS[i]);
            out.append(' ').append(Xslt30Package.isVersion(VERSIONS[i]) ? 1 : 0);
            for (int k = 0; k < nv; k++)
            {
                XmlDocument best = Xslt30Package.packageByName(List.of(packages.get(i), packages.get(k)), "a", "*", bad);
                out.append(best == null ? '-' : best == packages.get(i) ? '0' : '1');
            }
            endLine();
        }
    }

    static byte[] group(List<String> lines) throws IOException
    {
        ModuleText t = new ModuleText();
        Xslt30.Settings settings = new Xslt30.Settings();
        for (String line : lines)
        {
            String[] message = new String[1];
            if (line.equals("T")) t.doTables();
            if (line.equals("V")) t.doVersions();
            if (line.startsWith("F ")) t.doFile(line.substring(2));
            if (line.startsWith("P "))
            {
                XmlDocument p = loadPath(line.substring(2), message);
                if (p != null) settings.packages.add(p);
            }
            if (line.startsWith("S "))
            {
                t.sheet = line.substring(2);
                XmlDocument dom = loadPath(t.sheet, message);
                if (dom != null) t.doSheet(dom, settings);
                else
                {
                    t.beginLine("load", -1);
                    t.writeText(message[0]);
                    t.endLine();
                }
            }
        }
        return t.file.toByteArray();
    }

    public static void main(String[] args) throws Exception
    {
        if (args.length != 2)
        {
            System.err.println("Usage: ModuleText LIST OUT");
            System.exit(2);
        }
        List<List<String>> groups = new ArrayList<>();
        groups.add(new ArrayList<>());
        for (String line : Files.readAllLines(Path.of(args[0])))
        {
            if (line.equals("G")) groups.add(new ArrayList<>());
            else groups.get(groups.size() - 1).add(line);
        }
        int threads = Math.max(1, Math.min(16, Runtime.getRuntime().availableProcessors() / 2));
        ExecutorService pool = Executors.newFixedThreadPool(threads, r -> new Thread(null, r, "group", STACK));
        List<Future<byte[]>> results = new ArrayList<>();
        for (List<String> g : groups) results.add(pool.submit(() -> group(g)));
        try (OutputStream out = Files.newOutputStream(Path.of(args[1])))
        {
            for (Future<byte[]> f : results) out.write(f.get());
        }
        finally
        {
            pool.shutdownNow();
        }
    }
}
