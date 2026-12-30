/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.function.Supplier;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlParseException;
import org.libxmq.imp.xml.XmlParser;
import org.libxmq.imp.xml.xpath31.XPath31.Ctx;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Host;
import org.libxmq.imp.xml.xpath31.XPath31.HostFunction;
import org.libxmq.imp.xml.xpath31.XPath31.KeyTable;
import org.libxmq.imp.xml.xpath31.XPath31.Names;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31.Settings;
import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;

/**
   The interface of the XPath 3.1 evaluator for a host as text, the same program as host_text.c, which
   describes it.

     java -cp build/classes:. org.libxmq.imp.xml.xpath31.HostText LIST OUT

   The groups of the list run at the same time.
*/
public class HostText
{
    static final String XSL = "http://www.w3.org/1999/XSL/Transform";
    static final int MAX_NODES = 150;
    static final int MAX_DOCS = 4;
    static final long STACK = 1L << 28;
    static final boolean FULL = System.getenv("HOST_TEXT_FULL") != null;

    // The host ///////////////////////////////////////////////////////////////////////////

    static final int NUM_IDS = 1000;
    static final int NUM_VALUES = 9;
    static final String[] TYPE_TEXTS =
    {
        "xs:string?", "xs:integer*", "node()*", "xs:double+", "map(*)", "element()", "function(*)*", "item()"
    };
    static final Expr[] TYPES = new Expr[8];
    static final Map<Integer, HostFunction> FUNCTIONS = new HashMap<>();
    static final List<String> KNOWN = Arrays.asList(
        "key", "current", "document", "current-group", "current-grouping-key", "regex-group", "system-property");

    static int nameHash(String s)
    {
        int h = 0;
        for (byte b : s.getBytes(StandardCharsets.UTF_8)) h = (h * 31 + (b & 255)) % NUM_IDS;
        return h;
    }

    static void makeFunctions()
    {
        for (int i = 0; i < 8; i++) TYPES[i] = XPath31.compileType(TYPE_TEXTS[i], null);
        for (int h = 0; h < NUM_IDS; h++) for (int arity = 0; arity < 8; arity++)
        {
            HostFunction hf = new HostFunction();
            hf.id = h * 8 + arity + h % 2;
            if (h % 8 == 1 || h % 8 == 2)
            {
                hf.paramTypes = new Expr[8];
                hf.paramTypes[h % 8 - 1] = TYPES[h % 8 - 1];
            }
            if (h % 8 == 3) hf.resultType = TYPES[0];
            if (h % 8 == 4) hf.resultType = TYPES[2];
            FUNCTIONS.put(h * 8 + arity, hf);
        }
    }

    static final class TestHost implements Names, Host
    {
        Ctx c;
        final Seq[] values = new Seq[NUM_VALUES];

        @Override
        public int findVariable(String uri, String local)
        {
            return local.equals("undeclared") ? -1 : nameHash(local);
        }

        @Override
        public HostFunction findFunction(String uri, String local, int arity)
        {
            if (uri == null || arity > 7) return null;
            if (uri.equals(XPath31.FN_NS) && !KNOWN.contains(local)) return null;
            return FUNCTIONS.get(nameHash(local) * 8 + arity);
        }

        @Override
        public Seq variable(int id)
        {
            if (id % 16 == 15) throw new XPath31Error("XTDE0640", "the variable " + id + " is circular");
            return values[id % NUM_VALUES];
        }

        @Override
        public Seq call(int id, Seq[] args, Focus context)
        {
            if (id % 16 == 14) throw new XPath31Error("XTDE9999", "the call of the function " + id);
            Seq v = new Seq();
            for (Seq a : args) for (int k = 0; k < a.n(); k++) XPath31Host.addItem(v, a, k);
            if (id % 2 == 0) return v;
            if (context.item != null)
            {
                v.it.add(context.item);
                XPath31Host.addInteger(v, context.pos);
                XPath31Host.addInteger(v, context.size);
            }
            XPath31Host.addBoolean(v, XPath31Host.dynamicCall(c));
            XPath31Host.addBoolean(v, XPath31Host.inInlineFunction(c));
            return v;
        }
    }

    // One stylesheet /////////////////////////////////////////////////////////////////////////

    static final class Sheet
    {
        final OutputStream file;
        final String name;
        final TestHost host = new TestHost();
        final Settings settings = new Settings();
        Ctx c;
        final Seq contexts = new Seq(), nodes = new Seq();
        Seq before;
        int number;
        StringBuilder out;

        Sheet(OutputStream file, String name)
        {
            this.file = file;
            this.name = name;
        }

        void endLine() throws IOException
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
                long h = 0xcbf29ce484222325L;
                for (int i = keep; i < line.length; i++) h = (h ^ (line[i] & 0xff)) * 1099511628211L;
                file.write(String.format("#%d:%016x", line.length, h).getBytes(StandardCharsets.UTF_8));
            }
            file.write('\n');
        }

        Sheet text(String s)
        {
            out.append(Qt3Runner.oneLine(s));
            return this;
        }

        void error(XPath31Error e)
        {
            out.append(Qt3Runner.errorText(e));
            if (e.info == null) return;
            out.append(" info ").append(e.info.uri != null ? e.info.uri : "-").append(' ');
            out.append(e.info.prefix != null ? e.info.prefix : "-").append(' ');
            text(e.info.local);
            out.append(' ');
            text(e.info.description != null ? e.info.description : "-");
            out.append(' ').append(e.info.value != null ? e.info.value.n() : 0);
        }

        /** Write the value, or the error when it cannot be computed. Returns null after an error. */
        Seq value(Supplier<Seq> value)
        {
            try
            {
                Seq v = value.get();
                text(XPath31.canonicalSeq(v));
                return v;
            }
            catch (XPath31Error e)
            {
                error(e);
                return null;
            }
        }

        static Seq itemValue(Seq v, int i)
        {
            Seq r = new Seq();
            XPath31Host.addItem(r, v, i);
            return r;
        }

        void orders(Seq a)
        {
            int n = a.n();
            Seq[] values = new Seq[2 * n];
            for (int i = 0; i < n; i++)
            {
                values[2 * i] = itemValue(a, i);
                values[2 * i + 1] = itemValue(a, n - 1 - i);
            }
            String[] collations = { null, "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive", null };
            for (int kind = 0; kind < 3; kind++)
            {
                XPath31Host.SortKey[] keys = { new XPath31Host.SortKey(), new XPath31Host.SortKey() };
                keys[0].kind = kind;
                keys[0].descending = kind == 2;
                keys[0].collation = collations[kind];
                keys[1].kind = XPath31Host.SORT_TEXT;
                keys[1].descending = kind == 1;
                boolean[] same = new boolean[n];
                out.append(" | sort ");
                try
                {
                    int[] order = XPath31Host.sortValues(c, keys, values, n, same);
                    for (int i = 0; i < n; i++) out.append(order[i]).append(same[i] ? "=" : "").append(' ');
                }
                catch (XPath31Error e)
                {
                    error(e);
                }
            }
            for (int k = 0; k < 2; k++)
            {
                KeyTable t = XPath31Host.newKeys(collations[k]);
                out.append(" | keys ");
                for (int i = 0; i < n; i++)
                {
                    try
                    {
                        int number = XPath31Host.findKey(c, t, a, i, n - i > 1 && i % 3 == 2 ? 2 : 1, i % 5 != 4);
                        out.append(number < 0 ? "-" : "" + number).append(' ');
                    }
                    catch (XPath31Error e)
                    {
                        error(e);
                    }
                }
            }
        }

        /** What the functions of the interface make of the value. */
        void functions(Seq v)
        {
            int n = v.n();
            out.append(" | atomized ");
            Seq a = value(() -> XPath31Host.atomize(v));
            out.append(" | flat ");
            value(() -> XPath31Host.flatten(v));
            if (a != null && a.n() <= 20) orders(a);
            int numNodes = 0;
            for (int i = 0; i < n; i++)
            {
                out.append(" | item ").append(XPath31Host.type(v, i)).append(' ');
                if (XPath31Host.node(v, i) != null)
                {
                    numNodes++;
                    String base = XPath31Host.baseUri(c, XPath31Host.node(v, i));
                    text(base != null ? base : "-");
                }
                String[] q = XPath31Host.qname(v, i);
                if (q != null) out.append("Q{").append(q[0] != null ? q[0] : "-").append('}').append(q[1]).append(' ');
                try
                {
                    text(XPath31Host.string(v, i));
                }
                catch (XPath31Error e)
                {
                    error(e);
                }
                int size = XPath31Host.mapSize(v, i);
                if (size >= 0) out.append(" map ").append(size);
                for (int k = 0; k < size && k < 20; k++)
                {
                    Seq[] entry = XPath31Host.mapEntry(v, i, k);
                    out.append(' ');
                    value(() -> entry[0]);
                    out.append('=');
                    value(() -> entry[1]);
                }
                size = XPath31Host.arraySize(v, i);
                if (size >= 0) out.append(" array ").append(size);
                for (int k = 0; k < size && k < 20; k++)
                {
                    Seq member = XPath31Host.arrayMember(v, i, k);
                    out.append(' ');
                    value(() -> member);
                }
            }
            for (int i = 0; a != null && i < a.n(); i++)
            {
                Dec d = XPath31Host.rounded(a, i);
                out.append(i > 0 ? " " : " | rounded ");
                text(d != null ? XPath31.decimalToString(d) : "-");
            }
            if (numNodes == n)
            {
                Seq twice = new Seq();
                for (int i = 2 * n; i-- > 0;) XPath31Host.addItem(twice, v, i % n);
                out.append(" | in order ");
                value(() -> XPath31Host.inOrder(twice));
            }
            out.append(" | entry ");
            Seq entry = value(() -> XPath31Host.mapEntry(c, v, v));
            out.append(" | join ");
            value(() -> XPath31Host.mapJoin(c, v));
            if (entry != null)
            {
                Seq two = new Seq();
                XPath31Host.addItem(two, entry, 0);
                XPath31Host.addItem(two, entry, 0);
                out.append(" | join ");
                value(() -> XPath31Host.mapJoin(c, two));
            }
            out.append(" | identical ").append(XPath31Host.identical(c, v, v) ? 1 : 0).append(' ');
            out.append(before != null ? (XPath31Host.identical(c, v, before) ? 1 : 0) : 2);
            if (XPath31Host.identical(c, v, v) && XPath31Host.hash(v) != XPath31Host.hash(new Seq(new ArrayList<>(v.it)))) out.append(" the hash differs");
            for (int k = 0; k < 8; k++)
            {
                Expr type = TYPES[k];
                out.append(" | type ").append(k).append(' ').append(XPath31Host.isInstance(c, v, type) ? 1 : 0).append(' ');
                value(() -> XPath31Host.convert(c, v, type, "value"));
            }
            for (int k = 0; k < 3; k++)
            {
                Seq[] args = Arrays.copyOfRange(host.values, 1, 1 + k);
                out.append(" | call ").append(k).append(' ');
                value(() -> XPath31Host.call(c, v, args));
            }
            for (String params : new String[] { "map { 'method': 'adaptive' }", "map { 'method': 'json', 'indent': true() }", "map { 'method': 'xml', 'indent': 3 }" })
            {
                out.append(" | serialized ");
                try
                {
                    text(XPath31Host.serialize(c, v, params));
                }
                catch (XPath31Error e)
                {
                    error(e);
                }
            }
            before = v;
        }

        void pattern(Expr p)
        {
            for (int i = 0; i < XPath31Pattern.size(p); i++)
            {
                String n = XPath31Pattern.name(p, i);
                out.append(" | ").append(i).append(' ').append(String.format("%s", XPath31Pattern.priority(p, i)).replaceAll("\\.0$", ""));
                out.append(' ').append(n != null ? n : "-").append(' ');
                int num = 0, errors = 0;
                for (int k = 0; k < nodes.n(); k++)
                {
                    try
                    {
                        if (!XPath31Pattern.match(c, p, i, nodes, k)) continue;
                        num++;
                        out.append(k).append(' ');
                    }
                    catch (XPath31Error e)
                    {
                        if (errors++ < 2) error(e);
                    }
                }
                out.append("= ").append(num).append(", ").append(errors).append(" errors");
            }
            int excluded = 0;
            for (int k = 0; k < nodes.n(); k++)
            {
                XmlNode n = XPath31Host.node(nodes, k);
                if (n != null && XPath31Pattern.excludes(p, n)) excluded++;
            }
            out.append(" | excluded ").append(excluded);
        }

        void expression(Expr x)
        {
            boolean functionsDone = false;
            for (int i = 0; i <= contexts.n(); i++)
            {
                Focus at = i > 0 ? new Focus(contexts.get(i - 1), i, contexts.n()) : null;
                out.append(" | in ").append(i).append(' ');
                Seq v = value(() -> XPath31Host.run(c, x, at));
                try
                {
                    out.append(XPath31Host.runBoolean(c, x, at) ? " 1" : " 0");
                }
                catch (XPath31Error e)
                {
                    out.append(" -");
                }
                if (v != null && v.n() > 0 && v.n() <= 20 && !functionsDone)
                {
                    functionsDone = true;
                    functions(v);
                }
            }
        }

        static final List<String> PATTERNS = Arrays.asList("match", "count", "from", "group-starting-with", "group-ending-with");
        static final List<String> EXPRESSIONS = Arrays.asList(
            "select", "test", "use", "group-by", "group-adjacent", "initial-value", "key", "value", "use-when", "array", "map",
            "for-each-item", "for-each-source", "xpath", "context-item", "with-params", "namespace-context");

        void element(XmlNode e) throws IOException
        {
            List<String[]> nss = new ArrayList<>();
            settings.defaultElementNamespace = null;
            for (XmlNode p = e; p != null && XmlDomApi.nodeKind(p) == XmlDomApi.ELEMENT; p = XmlDomApi.nodeParent(p))
            {
                for (XmlNs ns : XmlDomApi.nodeNsDecls(p))
                {
                    if (XmlDomApi.nsPrefix(ns) != null && nss.size() < 64) nss.add(new String[] { XmlDomApi.nsPrefix(ns), XmlDomApi.nsHref(ns) });
                }
                XmlAttr a = settings.defaultElementNamespace != null ? null : XmlDomApi.nodeGetAttr(p, "xpath-default-namespace", null);
                if (a != null) settings.defaultElementNamespace = XmlDomApi.nodeStringValue(XmlDomApi.attrNode(a));
            }
            settings.namespaces = nss.toArray(new String[0][]);
            for (XmlAttr a = XmlDomApi.nodeFirstAttr(e); a != null; a = XmlDomApi.attrNext(a))
            {
                XmlNode node = XmlDomApi.attrNode(a);
                String attr = XmlDomApi.nodeName(node);
                boolean pattern = PATTERNS.contains(attr), type = attr.equals("as");
                if (XmlDomApi.nodeNsUri(node) != null || !(pattern || type || EXPRESSIONS.contains(attr))) continue;
                String text = XmlDomApi.nodeStringValue(node);
                out = new StringBuilder().append(name).append(':').append(++number).append(' ').append(attr).append(' ');
                Expr x = null;
                try
                {
                    x = pattern ? XPath31Pattern.compilePattern(text, settings) : type ? XPath31.compileType(text, settings) : XPath31.compile(text, settings);
                }
                catch (XPath31Error error)
                {
                    error(error);
                }
                if (x != null)
                {
                    StringBuilder b = new StringBuilder();
                    if (type) Qt3Runner.astSeqtype(b, x.type);
                    else Qt3Runner.astNode(b.append("slots").append(x.numSlots), x.ast);
                    out.append("A ");
                    text(b.toString());
                    if (pattern) pattern(x);
                    else if (!type) expression(x);
                    else for (int i = 0; i < NUM_VALUES; i++)
                    {
                        Seq v = host.values[i];
                        Expr t = x;
                        out.append(" | value ").append(i).append(' ').append(XPath31Host.isInstance(c, v, t) ? 1 : 0).append(' ');
                        value(() -> XPath31Host.convert(c, v, t, "value"));
                    }
                }
                endLine();
            }
        }

        static void addNodes(Seq nodes, XmlNode top)
        {
            int first = nodes.n();
            for (XmlNode n = top; n != null && nodes.n() < first + MAX_NODES; n = XPath31.nextInSubtree(top, n))
            {
                XPath31Host.addNode(nodes, n);
                XmlAttr a = XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT ? XmlDomApi.nodeFirstAttr(n) : null;
                for (; a != null; a = XmlDomApi.attrNext(a)) XPath31Host.addNode(nodes, XmlDomApi.attrNode(a));
            }
        }

        Seq valueOf(String text)
        {
            return XPath31Host.run(c, XPath31.compile(text, null), null);
        }

        void run(List<String> docs) throws IOException
        {
            XmlDocument xsl = load(name);
            if (xsl == null)
            {
                out = new StringBuilder(name + " - not parsed");
                endLine();
                return;
            }
            settings.now = Long.parseLong(System.getenv("XSLT30_NOW")) * 1000;
            settings.randomSeed = 1L;
            settings.baseUri = "http://example.com/base/";
            settings.noPredeclared = true;
            settings.names = host;
            c = host.c = XPath31Host.newContext(settings, host);

            List<XmlDocument> doms = new ArrayList<>();
            doms.add(xsl);
            for (String d : docs)
            {
                XmlDocument dom = load(d);
                if (dom != null) doms.add(dom);
            }
            for (int i = 0; i < doms.size(); i++)
            {
                XmlDocument dom = doms.get(i);
                XmlNode d = XmlDomApi.domDocument(dom), root = XmlDomApi.domRootElement(dom);
                XmlDomApi.nodeSetLine(d, -1000000 - i);
                XmlDomApi.domSetUrl(dom, i % 2 == 1 ? "" : "http://example.com/doc/a.xml");
                if (i % 2 == 1) XmlDomApi.nodeSetUserData(d, "http://example.com/made/b.xml");
                XPath31Host.addNode(contexts, d);
                XPath31Host.addNode(contexts, root);
                for (XmlNode n = XmlDomApi.nodeFirstChild(root); n != null; n = XmlDomApi.nodeNext(n))
                {
                    if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) continue;
                    XPath31Host.addNode(contexts, n);
                    break;
                }
                addNodes(nodes, d);
            }
            XmlDocument dom = XPath31Host.dom(c);
            XmlNode made = XmlDomApi.nodeNewElement(dom, "a", null);
            XmlDomApi.nodeSetAttr(made, "b", null, "c");
            XmlDomApi.nodeSetUserData(made, "http://example.com/made/c.xml");
            XmlDomApi.nodeAppendChild(made, XmlDomApi.nodeNewText(dom, "2"));
            XmlDomApi.nodeAppendChild(made, XmlDomApi.nodeNewElement(dom, "d", null));
            XPath31Host.own(c, made);
            XPath31Host.addNode(contexts, made);
            addNodes(nodes, made);
            XPath31Host.addInteger(contexts, 7);
            XPath31Host.addInteger(nodes, 7);
            XPath31Host.addString(nodes, "a");

            Seq[] v = host.values;
            for (int i = 0; i < NUM_VALUES; i++) v[i] = new Seq();
            XPath31Host.addString(v[1], "a");
            XPath31Host.addInteger(v[2], 3);
            v[3] = valueOf("3, 1, 2.0, 1e0, xs:float(1.1), 1.1");
            XPath31Host.addDouble(v[4], 2.5);
            XPath31Host.addNode(v[5], XmlDomApi.domRootElement(doms.get(doms.size() - 1)));
            v[6] = valueOf("'b', 'B', '10', 'a', 'A'");
            XPath31Host.addUntyped(v[7], "2");
            XPath31Host.addQName(v[8], "http://example.com/ns", "p", "q");
            XPath31Host.addUri(v[8], "http://example.com/");
            XPath31Host.addBoolean(v[8], true);

            XmlNode root = XmlDomApi.domRootElement(xsl);
            for (XmlNode n = root; n != null; n = XPath31.nextInSubtree(root, n))
            {
                if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT && XSL.equals(XmlDomApi.nodeNsUri(n))) element(n);
            }
        }
    }

    // The parts that the expressions of a stylesheet do not reach /////////////////////////////////

    static final class DocHost implements Names, Host
    {
        final int kind;   // 0 reads the documents, 1 does not, 2 has no values.
        Ctx c;
        Seq value;
        Expr nested;
        int space;
        int numLoaded;
        final Object[] spaces = { null, "one", "two" };

        DocHost(int kind)
        {
            this.kind = kind;
        }

        @Override
        public int findVariable(String uri, String local)
        {
            return local.equals("nested") ? 1 : 0;
        }

        @Override
        public HostFunction findFunction(String uri, String local, int arity)
        {
            return "http://example.com/p".equals(uri) && local.equals("f") ? new HostFunction() : null;
        }

        @Override
        public Seq variable(int id)
        {
            return id == 0 ? value : XPath31Host.run(c, nested, new Focus(value.get(0), 1, 1));
        }

        @Override
        public Seq call(int id, Seq[] args, Focus context)
        {
            return value;
        }

        @Override
        public void loaded(XmlNode document, Object space)
        {
            if (kind != 0) return;
            XmlNode root = XmlDomApi.domRootElement(XmlDomApi.nodeDom(document));
            XmlDomApi.nodeSetAttr(root, "loaded", null, ++numLoaded + "/" + Arrays.asList(spaces).indexOf(space));
        }

        @Override
        public Object space()
        {
            return kind == 0 ? spaces[space] : null;
        }

        @Override
        public boolean loads()
        {
            return kind == 0;
        }

        @Override
        public XmlDocument load(String uri)
        {
            if (uri.contains("none")) return null;
            XmlDocument dom = XmlDomApi.domNew();
            XmlNode e = XmlDomApi.nodeNewElement(dom, "loaded", null);
            XmlDomApi.domSetRootElement(dom, e);
            XmlDomApi.nodeSetAttr(e, "uri", null, uri);
            return dom;
        }
    }

    static Seq doTransform(Ctx c, Seq options, String baseUri)
    {
        if (XPath31Host.mapSize(options, 0) == 0) throw new XPath31Error("FOXT0002", "no options");
        Seq key = new Seq();
        XPath31Host.addString(key, baseUri != null ? baseUri : "-");
        return XPath31Host.mapEntry(c, key, options);
    }

    /** Evaluate the text and write the value. */
    static Seq writeRun(Sheet s, DocHost h, Settings settings, String text, Focus context) throws IOException
    {
        s.out = new StringBuilder("interface:" + ++s.number + " " + text + " = ");
        Seq v = s.value(() -> XPath31Host.run(h.c, XPath31.compile(text, settings), context));
        s.endLine();
        return v;
    }

    static XmlDocument parse(String text) throws IOException
    {
        try
        {
            return XmlParser.parse(text.getBytes(StandardCharsets.UTF_8), null, 0, message -> { });
        }
        catch (XmlParseException e)
        {
            throw new IOException(e);
        }
    }

    /** The error of the action, or valid. */
    static void check(Sheet s, String what, Runnable action) throws IOException
    {
        s.out = new StringBuilder("interface:" + ++s.number + " " + what + " ");
        try
        {
            action.run();
            s.out.append("valid");
        }
        catch (XPath31Error e)
        {
            s.error(e);
        }
        s.endLine();
    }

    static void doInterface(OutputStream file) throws IOException
    {
        Sheet s = new Sheet(file, "interface");
        XmlDocument ctx = parse("<ctx><a/></ctx>"), other = parse("<other/>"), third = parse("<third/>");
        XmlDomApi.domSetUrl(ctx, "http://example.com/doc/ctx.xml");
        XmlDomApi.domSetUrl(other, "http://example.com/doc/other.xml");
        DocHost[] h = new DocHost[3];
        Settings[] settings = new Settings[3];
        Seq context = new Seq();
        XPath31Host.addNode(context, XmlDomApi.domDocument(ctx));
        Focus at = new Focus(context.get(0), 1, 1);
        for (int i = 0; i < 3; i++)
        {
            h[i] = new DocHost(i);
            settings[i] = new Settings();
            settings[i].names = h[i];
            settings[i].baseUri = "http://example.com/base/";
            settings[i].namespaces = new String[][] { { "p", "http://example.com/p" } };
            if (i < 2) settings[i].transform = HostText::doTransform;
            // The host without anything is no host in Java.
            h[i].c = XPath31Host.newContext(settings[i], i < 2 ? h[i] : null);
            h[i].value = new Seq();
            XPath31Host.addNode(h[i].value, XmlDomApi.domDocument(i == 1 ? third : other));
            h[i].nested = XPath31.compile("name(*), doc-available('http://example.com/doc/ctx.xml')", settings[i]);
        }
        String[] texts =
        {
            "doc('x.xml') is doc('x.xml'), doc('x.xml')/*/@*/string(), base-uri(doc('x.xml'))",
            "doc-available('none.xml'), doc-available('x.xml')",
            "doc('none.xml')",
            "doc('http://example.com/doc/ctx.xml')/*/name()",
            "name(*), $nested, doc('http://example.com/doc/ctx.xml')/*/name()",
            "$nested",
            "$value/*/name()",
            "p:f()/*/name()",
            "p:f#0()/*/name()",
            "transform(map { })",
            "transform(map { 'a': 1 })",
            "for $i in 1 to 3 return transform(map { 'a': $i })?*?a",
            "static-base-uri(), document-uri(.)",
        };
        for (int i = 0; i < 3; i++) for (String text : texts) writeRun(s, h[i], settings[i], text, at);
        for (int i = 1; i < 6; i++)
        {
            h[0].space = i % 3;
            writeRun(s, h[0], settings[0], "doc('x.xml')/*/@loaded/string(), doc('http://example.com/doc/ctx.xml')/*/name()", at);
        }
        h[0].space = 0;
        Seq f = writeRun(s, h[1], settings[1], "p:f#0, function() { p:f()/*/name(), $value/*/name() }, function() { error($value) }", at);
        for (int i = 0; i < 3; i++)
        {
            Ctx c = h[i].c;
            for (int k = 0; k < 3; k++)
            {
                Seq fk = Sheet.itemValue(f, k);
                s.out = new StringBuilder("interface:" + ++s.number + " call " + i + " " + k + " ");
                s.value(() -> XPath31Host.call(c, fk));
                s.endLine();
            }
            writeRun(s, h[i], settings[i], "$value/*/name()", at);
        }
        String[] uris = { "a.xml", "../b.xml", "http://example.com/c.xml", "a%zz.xml", "a.xml#b", "none.xml" };
        for (int k = 0; k < uris.length; k++)
        {
            for (int i = 0; i < 2; i++)
            {
                s.out = new StringBuilder("interface:" + ++s.number + " document " + i + " " + uris[k] + " ");
                try
                {
                    XmlNode d = XPath31Host.document(h[i].c, uris[k], k == 1 ? "http://example.com/x/y/z" : "http://example.com/x/y");
                    s.text(XPath31Host.baseUri(h[i].c, d));
                }
                catch (XPath31Error e)
                {
                    s.error(e);
                }
                s.out.append(XPath31Host.hasRead(h[i].c, uris[k]) ? " 1" : " 0");
                for (String u : uris) s.out.append(XPath31Host.hasRead(h[i].c, "http://example.com/x/" + u) ? " 1" : " 0");
                s.endLine();
            }
        }
        String o = "<o:serialization-parameters xmlns:o='http://www.w3.org/2010/xslt-xquery-serialization'>", end = "</o:serialization-parameters>";
        String[] params =
        {
            "<serialization-parameters/>",
            o + "<o:indent value='yes'/>" + end,
            o + "<o:indent value='maybe'/>" + end,
            o + "<o:nothing value='1'/>" + end,
            o + "<o:method value='xml'/><o:method value='xml'/>" + end,
            "<o:other xmlns:o='http://www.w3.org/2010/xslt-xquery-serialization'/>",
        };
        for (int k = 0; k < params.length; k++)
        {
            XmlNode root = XmlDomApi.domRootElement(parse(params[k]));
            check(s, "parameters " + k, () -> XPath31Host.checkParameters(h[1].c, root));
        }
        String[][] regexes = { { "a+", "i" }, { "a+", "z" }, { "a(", "" }, { "[a-z&&]", "" }, { "", "" } };
        for (int k = 0; k < regexes.length; k++)
        {
            String[] r = regexes[k];
            check(s, "regex " + k, () -> XPath31Host.regex(h[1].c, r[0], r[1]));
        }
        writeRun(s, h[1], settings[1], "generate-id(parse-xml('<a/>')), generate-id(parse-xml('<a/>'))", at);
        XPath31Host.numberAfter(h[2].c, h[1].c);
        writeRun(s, h[2], settings[2], "generate-id(parse-xml('<a/>'))", at);
        XmlNode own = XmlDomApi.nodeNewElement(XPath31Host.dom(h[2].c), "own", null);
        XPath31Host.own(h[2].c, own);
        XmlDocument dom = XmlDomApi.domNew();
        XPath31Host.ownDocument(h[2].c, dom);
        Seq v = new Seq();
        XPath31Host.addNode(v, XmlDomApi.domDocument(dom));
        XPath31Host.addNode(v, own);
        for (int i = 0; i < 2; i++)
        {
            Focus item = new Focus(v.get(i), 1, 1);
            s.out = new StringBuilder("interface:" + ++s.number + " own " + i + " ");
            s.value(() -> XPath31Host.run(h[2].c, XPath31.compile("generate-id(), generate-id(parse-xml('<a/>'))", null), item));
            s.value(() -> XPath31Host.inOrder(v));
            s.endLine();
        }
    }

    static XmlDocument load(String file) throws IOException
    {
        try
        {
            return XmlParser.parse(Files.readAllBytes(Path.of(file)), null, XmlParser.NOCDATA, message -> { });
        }
        catch (XmlParseException e)
        {
            return null;
        }
    }

    static byte[] group(List<String> lines) throws IOException
    {
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        List<String> docs = new ArrayList<>();
        for (String l : lines)
        {
            if (l.startsWith("G")) docs.clear();
            else if (l.startsWith("D") && docs.size() < MAX_DOCS) docs.add(l.substring(2));
            else if (l.startsWith("I")) doInterface(out);
            else if (l.startsWith("S")) new Sheet(out, l.substring(2)).run(docs);
        }
        return out.toByteArray();
    }

    public static void main(String[] args) throws Exception
    {
        if (args.length != 2)
        {
            System.err.println("Usage: HostText LIST OUT");
            System.exit(2);
        }
        makeFunctions();
        List<List<String>> groups = new ArrayList<>();
        for (String l : Files.readAllLines(Path.of(args[0])))
        {
            if (l.startsWith("G") || groups.isEmpty()) groups.add(new ArrayList<>());
            groups.get(groups.size() - 1).add(l);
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
