/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Objects;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlUri;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Decimal;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.AttrType;
import org.libxmq.imp.xml.xslt30.Xslt30.Building;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Merged;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Result;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.State;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * The results of a transform: how xsl:output and xsl:result-document (XSLT 3.0 section 25 and 26) make
 * and serialize them, a port of xml_xslt30_output.c. They are written by the serializer of fn:serialize.
 * Its parameters become the text of a map, so there is one place that checks them.
 *
 * <p>Nothing is written here. The results are kept until the transform has succeeded, then the caller gets
 * them all. So xsl:try can undo a result, and a transform that fails leaves no files.
 */
final class Xslt30Output
{
    // X30_OUTPUT_NS
    private static final String OUTPUT_NS = "http://www.w3.org/2010/xslt-xquery-serialization";

    private Xslt30Output()
    {
    }

    /** A string literal of XPath. */
    // x30_put_string
    private static void putString(StringBuilder t, String s)
    {
        t.append('\'').append(s.replace("'", "''")).append('\'');
    }

    // x30_output_attr
    private static Attr outputAttr(Merged m, String name)
    {
        for (Attr a = m != null ? m.attrs : null; a != null; a = a.next) if (a.name.equals(name)) return a;
        return null;
    }

    /** Add the characters of the map and of those it uses, which come first. */
    // x30_put_characters
    private static void putCharacters(StringBuilder t, Stylesheet s, Package p, Attr maps)
    {
        if (maps == null || maps.names == null) return;
        for (Name name : maps.names)
        {
            for (Component k = s.first; k != null; k = k.next)
            {
                if (k.kind != Xslt30.C_CHARACTER_MAP || k.overridden || k.pkg != p || !k.name.equals(name)) continue;
                putCharacters(t, s, p, Xslt30Compile.attr(k.decl, "use-character-maps"));
                for (Instr i = k.decl.first; i != null; i = i.next)
                {
                    if (i.op != Xslt30Tables.OUTPUT_CHARACTER) continue;
                    t.append(t.charAt(t.length() - 1) == '(' ? "map:entry(" : ", map:entry(");
                    putString(t, Xslt30Compile.attr(i, "character").text);
                    t.append(", ");
                    putString(t, Xslt30Compile.attr(i, "string").text);
                    t.append(')');
                }
            }
        }
    }

    /** The document node when the value is only that, else null. */
    private static XmlNode onlyDocument(Seq v)
    {
        XmlNode n = v.n() == 1 ? XPath31Host.node(v, 0) : null;
        return n != null && XmlDomApi.nodeKind(n) == XmlDomApi.DOCUMENT ? n : null;
    }

    /** The method when xsl:output has none: html or xhtml for such an element, else xml. */
    // x30_default_method
    private static String defaultMethod(Seq v)
    {
        XmlNode doc = onlyDocument(v);
        if (doc == null) return "xml";
        for (XmlNode n = XmlDomApi.nodeFirstChild(doc); n != null; n = XmlDomApi.nodeNext(n))
        {
            if (Xslt30Module.isText(n))
            {
                String s = XmlDomApi.nodeContent(n);
                if (s != null && !Xslt30Module.isBlank(s, 0)) return "xml";
            }
            if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) continue;
            String uri = XmlDomApi.nodeNsUri(n), name = XmlDomApi.nodeName(n);
            if (uri == null) return name.equalsIgnoreCase("html") ? "html" : "xml";
            return uri.equals("http://www.w3.org/1999/xhtml") && name.equals("html") ? "xhtml" : "xml";
        }
        return "xml";
    }

    // x30_methods
    private static final List<String> METHODS = Arrays.asList("xml", "html", "xhtml", "text", "json", "adaptive");

    /** The unnamed output definition, null when there is none. */
    // x30_unnamed_output
    private static Merged unnamedOutput(Stylesheet s, Package p)
    {
        for (Merged m = s.merged; m != null; m = m.next) if (m.kind == Xslt30.C_OUTPUT && m.name.local() == null && m.pkg == p) return m;
        return null;
    }

    /** The output method: xml, html, xhtml, text, json or adaptive. Without a method in the stylesheet it
        depends on the result. */
    // xml_xslt30_method
    static String method(Result result)
    {
        Attr a = outputAttr(result.output, "method");
        return a != null && a.word >= 0 ? METHODS.get(a.word) : defaultMethod(result.value);
    }

    /** The encoding that the result is to be written with. */
    // xml_xslt30_encoding
    static String encoding(Result result)
    {
        Attr a = outputAttr(result.output, "encoding");
        return a != null && !a.text.isEmpty() ? a.text : "UTF-8";
    }

    /** The serialization parameters as the text of a map for fn:serialize. */
    // xml_xslt30_options
    static String options(Run r, Result result)
    {
        Merged m = result.output;
        Attr a = outputAttr(m, "method");
        String method = method(result);
        if (a != null && a.word < 0) throw new Xslt30Error("", "the output method " + a.text, true, "", 0, null);
        StringBuilder t = new StringBuilder("map { 'method': ");
        putString(t, method);
        // For html the version is the one of html.
        a = outputAttr(m, "version");
        if (a != null && method.equals("html") && outputAttr(m, "html-version") == null)
        {
            boolean isNumber = !a.text.isEmpty() && a.text.chars().allMatch(ch -> ch >= '0' && ch <= '9' || ch == '.');
            t.append(", 'html-version': ").append(isNumber ? a.text : "0");
        }
        if (outputAttr(m, "omit-xml-declaration") == null) t.append(", 'omit-xml-declaration': false()");
        if (outputAttr(m, "indent") == null) t.append(method.equals("html") || method.equals("xhtml") ? ", 'indent': true()" : ", 'indent': false()");
        for (a = m != null ? m.attrs : null; a != null; a = a.next)
        {
            if (a.name.equals("method") || a.name.equals("build-tree") || a.name.equals("parameter-document")) continue;
            if (a.name.equals("item-separator") && a.text.equals("#absent")) continue;
            if (a.kind == Xslt30.V_BOOLOMIT && a.word == 2) continue;
            t.append(", '").append(a.name).append("': ");
            if (a.kind == Xslt30.V_EXPR) t.append(a.text);
            else if (a.name.equals("use-character-maps"))
            {
                // The last one wins for a character that is there twice.
                t.append("map:merge((");
                putCharacters(t, r.s, m.pkg, a);
                t.append("), map { 'duplicates': 'use-last' })");
            }
            else if (a.kind == Xslt30.V_BOOL || a.kind == Xslt30.V_BOOLOMIT) t.append(a.word != 0 ? "true()" : "false()");
            else if (a.kind == Xslt30.V_DECIMAL) t.append(a.text);
            else if (a.kind == Xslt30.V_QNAMES)
            {
                t.append('(');
                for (int i = 0; a.names != null && i < a.names.length; i++)
                {
                    t.append(i > 0 ? ", QName(" : "QName(");
                    putString(t, a.names[i].uri() != null ? a.names[i].uri() : "");
                    t.append(", ");
                    putString(t, a.names[i].local());
                    t.append(')');
                }
                t.append(')');
            }
            else if (a.kind == Xslt30.V_METHOD) putString(t, a.word >= 0 ? METHODS.get(a.word) : a.text);
            else putString(t, a.text);
        }
        return t.append(" }").toString();
    }

    // x30_serialize
    private static String serialize(String options, XPath31.Ctx ctx, Seq v)
    {
        try
        {
            return XPath31Host.serialize(ctx, v, options);
        }
        catch (XPath31Error e)
        {
            throw new Xslt30Error(e.code, e.text, e.notImplemented, "", 0, null);
        }
    }

    /** The result as text. */
    // xml_xslt30_serialize
    static String serialize(Run r, Result result)
    {
        return serialize(options(r, result), r.ctx, result.value);
    }

    /** A document as text, with the parameters that options gave. */
    // xml_xslt30_serialize_document
    static String serializeDocument(String options, XmlNode document)
    {
        XPath31.Ctx ctx = XPath31Host.newContext(new XPath31.Settings(), null);
        Seq v = new Seq();
        XPath31Host.addNode(v, document);
        return serialize(options, ctx, v);
    }

    /** Append n bytes of u. */
    // x30_put_unit
    private static void putUnit(ByteArrayOutputStream p, int u, int n, boolean big)
    {
        for (int i = 0; i < n; i++) p.write(u >>> 8 * (big ? n - 1 - i : i));
    }

    /** The text in an encoding that the serializer has accepted. UTF-16 and UTF-32 are little endian with
        a byte order mark, when their name does not say what they are. */
    // xml_xslt30_encode
    static byte[] encode(String text, String encoding)
    {
        int max = XPath31Host.encodingMax(encoding);
        int width = encoding.contains("16") ? 2 : encoding.contains("32") ? 4 : 1;
        if (max == 0x10FFFF && width == 1) return text.getBytes(StandardCharsets.UTF_8);
        if (max != 0x10FFFF) width = 1;
        int end = encoding.length();
        String order = end > 2 ? encoding.substring(end - 2) : "";
        boolean big = order.equalsIgnoreCase("be"), little = order.equalsIgnoreCase("le");
        ByteArrayOutputStream p = new ByteArrayOutputStream(width * text.length() + 4);
        if (width > 1 && !big && !little && !text.isEmpty() && text.charAt(0) != '\uFEFF') putUnit(p, 0xFEFF, width, false);
        for (int i = 0, c; i < text.length(); i += Character.charCount(c))
        {
            c = text.codePointAt(i);
            if (width == 2 && c >= 0x10000)
            {
                putUnit(p, Character.highSurrogate(c), 2, big);
                putUnit(p, Character.lowSurrogate(c), 2, big);
            }
            else putUnit(p, c, width, big);
        }
        return p.toByteArray();
    }

    // The serialization parameters ///////////////////////////////////////////////////////////

    /** The definition with the name, null when there is none. */
    // x30_named_output
    private static Merged namedOutput(Run r, Package p, Name name)
    {
        for (Merged m = r.s.merged; m != null; m = m.next)
        {
            if (m.kind == Xslt30.C_OUTPUT && m.name.local() != null && m.pkg == p && m.name.equals(name)) return m;
        }
        return null;
    }

    // x30_bad_parameter
    private static Xslt30Error badParameter(Run r, Attr a, String expected)
    {
        throw Xslt30Run.fail(r, "XTDE0030", "the value \"" + XPath31.cutBytes(a.text, 100) + "\" of the attribute " + a.name + " is not " + expected);
    }

    /** A name in a text that is known when the stylesheet runs, with the prefixes of the instruction. */
    private static Name runtimeName(Run r, Instr i, String s, String defaultUri, String code)
    {
        Static before = r.c.staticSt;
        r.c.staticSt = i.st;
        try
        {
            return Xslt30Module.runtimeName(r.c, s, defaultUri, code);
        }
        finally
        {
            r.c.staticSt = before;
        }
    }

    /** The names of a.text. Their prefixes are declared by the element of a parameter document, or
        when that is null by the instruction. */
    // x30_parameter_names
    private static void parameterNames(Run r, Instr i, XmlNode element, Attr a, boolean useDefault)
    {
        List<Name> names = new ArrayList<>();
        int[] p = { 0 };
        for (String t = Xslt30Module.token(a.text, p); t != null; t = Xslt30Module.token(a.text, p))
        {
            if (element != null && !t.startsWith("Q{"))
            {
                int colon = t.indexOf(':');
                XmlNs ns = colon >= 0 || useDefault ? XmlDomApi.nsLookupPrefix(element, colon >= 0 ? t.substring(0, colon) : null) : null;
                String uri = ns != null ? XmlDomApi.nsHref(ns) : null;
                names.add(new Name(uri != null && !uri.isEmpty() ? uri : null, t.substring(colon + 1)));
                continue;
            }
            try
            {
                names.add(runtimeName(r, i, t, useDefault ? i.st.defaultNs : null, "XTDE0030"));
            }
            catch (XPath31Error e)
            {
                throw badParameter(r, a, "a name with a declared prefix");
            }
        }
        a.names = names.toArray(new Name[0]);
    }

    /** The names of the first and then those of the second, which can be null. */
    private static Name[] join(Name[] first, Name[] second)
    {
        List<Name> all = new ArrayList<>();
        if (first != null) all.addAll(Arrays.asList(first));
        if (second != null) all.addAll(Arrays.asList(second));
        return all.toArray(new Name[0]);
    }

    /** Set a parameter of m from a text that is known when the stylesheet runs. */
    // x30_set_parameter
    private static void setParameter(Run r, Merged m, Instr i, XmlNode element, String name, String text)
    {
        AttrType type = Xslt30Elements.findAttr(Xslt30Elements.element(Xslt30Tables.OUTPUT), name);
        if (type == null) return;
        Attr a = new Attr();
        a.name = name;
        a.kind = type.kind;
        a.text = type.kind == Xslt30.V_STRING ? text : Xslt30Module.trim(text);
        a.word = -1;
        Attr old = outputAttr(m, name);
        switch (type.kind)
        {
        case Xslt30.V_BOOL: case Xslt30.V_BOOLOMIT:
            a.word = type.kind == Xslt30.V_BOOLOMIT && a.text.equals("omit") ? 2 : Xslt30Module.bool(a.text);
            if (a.word < 0) throw badParameter(r, a, "yes or no");
            break;
        case Xslt30.V_METHOD:
            a.word = METHODS.indexOf(a.text);
            if (a.word >= 0) break;
            parameterNames(r, i, element, a, false);
            if (a.names.length != 1 || a.names[0].uri() == null) throw badParameter(r, a, "an output method");
            break;
        case Xslt30.V_DECIMAL:
            if (XPath31Decimal.parse(a.text, false, new XPath31Decimal.Dec[1]) != XPath31Decimal.DEC_OK) throw badParameter(r, a, "a decimal number");
            break;
        case Xslt30.V_QNAMES:
            parameterNames(r, i, element, a, true);
            // Both those of xsl:output and of xsl:result-document.
            if (element == null && old != null) a.names = join(old.names, a.names);
            break;
        default:
            break;
        }
        // It takes the place of the old one, or is the last one.
        Attr before = null;
        for (Attr x = m.attrs; x != null && x != old; x = x.next) before = x;
        a.next = old != null ? old.next : null;
        if (before != null) before.next = a;
        else m.attrs = a;
    }

    /** The string value of the attribute, empty when there is none. */
    private static String attrValue(XmlNode n, String name)
    {
        XmlAttr a = XmlDomApi.nodeGetAttr(n, name, null);
        return a != null ? XmlDomApi.nodeStringValue(XmlDomApi.attrNode(a)) : "";
    }

    /** The character maps of a parameter document replace the others. */
    // x30_set_characters
    private static void setCharacters(Run r, Merged m, XmlNode element)
    {
        StringBuilder t = new StringBuilder("map { ");
        boolean isFirst = true;
        for (XmlNode n = XmlDomApi.nodeFirstChild(element); n != null; n = XmlDomApi.nodeNext(n))
        {
            if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) continue;
            if (!isFirst) t.append(", ");
            isFirst = false;
            putString(t, attrValue(n, "character"));
            t.append(": ");
            putString(t, attrValue(n, "map-string"));
        }
        t.append(" }");
        setParameter(r, m, null, element, "use-character-maps", "");
        Attr a = outputAttr(m, "use-character-maps");
        a.kind = Xslt30.V_EXPR;
        a.text = t.toString();
    }

    /** Set the parameters that the document of the attribute parameter-document has. When there is no
        such document the attribute is ignored. */
    // x30_parameter_document
    private static void parameterDocument(Run r, Merged m, String base)
    {
        Attr a = outputAttr(m, "parameter-document");
        if (a == null) return;
        XmlNode n;
        try
        {
            n = XPath31Host.document(r.ctx, a.text, base);
        }
        catch (XPath31Error e)
        {
            // The same code is used for a file that is not there.
            if (e.text.contains("not well-formed")) throw Xslt30Run.rethrow(r, e);
            return;
        }
        n = XmlDomApi.nodeFirstChild(n);
        while (n != null && XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) n = XmlDomApi.nodeNext(n);
        try
        {
            XPath31Host.checkParameters(r.ctx, n);
        }
        catch (XPath31Error e)
        {
            throw Xslt30Run.rethrow(r, e);
        }
        for (n = XmlDomApi.nodeFirstChild(n); n != null; n = XmlDomApi.nodeNext(n))
        {
            if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT || !OUTPUT_NS.equals(XmlDomApi.nodeNsUri(n))) continue;
            if (XmlDomApi.nodeName(n).equals("use-character-maps")) setCharacters(r, m, n);
            else setParameter(r, m, null, n, XmlDomApi.nodeName(n), attrValue(n, "value"));
        }
    }

    /** A copy of the definition that can be changed. */
    // x30_copy_output
    private static Merged copyOutput(Merged from, Package p)
    {
        Merged m = new Merged();
        m.kind = Xslt30.C_OUTPUT;
        m.pkg = p;
        Attr last = null;
        for (Attr a = from != null ? from.attrs : null; a != null; a = a.next)
        {
            Attr copy = a.copy();
            copy.next = null;
            if (last != null) last.next = copy;
            else m.attrs = copy;
            last = copy;
        }
        return m;
    }

    /** The parameters of the unnamed xsl:output, with those of its parameter-document. */
    // xml_xslt30_principal_output
    static Merged principalOutput(Run r)
    {
        Merged m = unnamedOutput(r.s, r.s.top);
        if (outputAttr(m, "parameter-document") == null) return m;
        Merged copy = copyOutput(m, r.s.top);
        parameterDocument(r, copy, null);
        return copy;
    }

    // Making the results /////////////////////////////////////////////////////////////////////

    /** Make a result: add its content to b.out between open and close, which gives its value. */
    // xml_xslt30_open_result
    static Building openResult(Run r, Merged output, boolean raw)
    {
        Building b = new Building();
        Attr a = outputAttr(output, "method");
        boolean isTree = a == null || (!a.text.equals("json") && !a.text.equals("adaptive"));
        a = outputAttr(output, "build-tree");
        b.buildTree = !raw && (a != null ? a.word == 1 : isTree);
        a = outputAttr(output, "item-separator");
        b.separator = a != null && !a.text.equals("#absent") ? a.text : null;
        b.all = new Out(null, new Seq());
        b.out = b.buildTree && b.separator == null ? Xslt30Tree.addDocument(r, b.all) : b.all.copy();
        b.out.isFinal = b.out.parent != null;
        return b;
    }

    // xml_xslt30_close_result
    static Seq closeResult(Run r, Building b)
    {
        if (b.buildTree && b.separator != null)
        {
            // The separator is between all items, also nodes.
            Seq items = b.all.seq;
            b.all.seq = new Seq();
            Out o = Xslt30Tree.addDocument(r, b.all);
            o.isFinal = true;
            for (int i = 0; i < items.n(); i++)
            {
                if (i > 0) Xslt30Tree.addText(r, o, b.separator);
                Xslt30Tree.addItem(r, o, items, i);
            }
        }
        return b.all.seq;
    }

    // x30_check_not_read
    private static void checkNotRead(Run r, String uri)
    {
        if (uri != null && XPath31Host.hasRead(r.ctx, uri)) throw Xslt30Run.fail(r, "XTDE1500", "the document " + uri + " is both read and written");
    }

    /** The URI of the attribute href. Characters that a URI cannot have, eg a space, are escaped. */
    // x30_output_uri
    private static String outputUri(Run r, String href)
    {
        String base = r.start.baseOutputUri;
        if (href.isEmpty()) return base;
        int[] error = { 0 };
        String uri = XmlUri.buildSafe(href, base, error);
        if (error[0] == 0 && uri != null) return uri;
        String escaped = XmlUri.escapeStr(href, ":/.?,#@!$&()*+;=~'");
        uri = escaped != null ? XmlUri.buildSafe(escaped, base, error) : null;
        if (error[0] != 0 || uri == null) throw Xslt30Run.fail(r, "XTDE0030", "\"" + XPath31.cutBytes(href, 200) + "\" is not a uri");
        return uri;
    }

    // xml_xslt30_result_document
    static void resultDocument(Run r, Instr i)
    {
        if (r.d.inTemporary()) throw Xslt30Run.fail(r, "XTDE1480", "xsl:result-document is not allowed in a variable, a function or a sort key");
        State before = r.save();

        String format = Xslt30Run.avtWord(r, i, "format", null);
        Merged from = unnamedOutput(r.s, i.st.pkg);
        if (format != null)
        {
            Name name;
            try
            {
                name = runtimeName(r, i, format, null, "XTDE1460");
            }
            catch (XPath31Error e)
            {
                throw Xslt30Run.rethrow(r, e);
            }
            from = namedOutput(r, i.st.pkg, name);
            if (from == null) throw Xslt30Run.fail(r, "XTDE1460", "there is no output definition " + XPath31.cutBytes(format, 100));
        }
        Merged output = copyOutput(from, i.st.pkg);
        for (Attr a = i.attrs; a != null; a = a.next)
        {
            if (a.name.equals("use-character-maps"))
            {
                Attr old = outputAttr(output, a.name);
                setParameter(r, output, i, null, a.name, "");
                // The last map wins.
                outputAttr(output, a.name).names = join(old != null ? old.names : null, a.names);
                continue;
            }
            String name = a.name.equals("output-version") ? "version" : a.name;
            // The names that are not serialization parameters are ignored.
            setParameter(r, output, i, null, name, Xslt30Run.avt(r, i, a.name, ""));
        }
        parameterDocument(r, output, i.st.xpath.baseUri);

        Result result = new Result();
        result.uri = outputUri(r, Xslt30Run.avtWord(r, i, "href", ""));
        result.output = output;
        result.at = i;
        result.next = r.results;
        for (Result o = r.results; o != null; o = o.next)
        {
            if (Objects.equals(o.uri, result.uri))
            {
                throw Xslt30Run.fail(r, "XTDE1490", "there are two results for " + (result.uri != null ? result.uri : "the principal output"));
            }
        }
        checkNotRead(r, result.uri);
        r.results = result;
        r.d.outputUri = result.uri;

        Building b = openResult(r, output, false);
        if (b.out.parent != null && result.uri != null) XmlDomApi.nodeSetUserData(b.out.parent, result.uri);
        Xslt30Run.sequence(r, i.first, b.out);
        r.c.at = i;
        result.value = closeResult(r, b);
        r.d = before;
    }

    /** Whether there is nothing in the result, so that there is no result tree for it. */
    // x30_is_nothing
    private static boolean isNothing(Seq v)
    {
        XmlNode d = onlyDocument(v);
        return v.n() == 0 || (d != null && XmlDomApi.nodeFirstChild(d) == null);
    }

    /** Put the principal result first and the others in their order, when the transform is done. */
    // xml_xslt30_finish_results
    static void finishResults(Run r, Merged output, Seq v)
    {
        Result principal = new Result();
        principal.uri = r.start.baseOutputUri;
        principal.output = output;
        principal.value = v;
        Result others = null;
        for (Result o = r.results, next; o != null; o = next)
        {
            next = o.next;
            r.c.at = o.at;
            checkNotRead(r, o.uri);
            if (Objects.equals(o.uri, principal.uri))
            {
                if (!isNothing(v)) throw Xslt30Run.fail(r, "XTDE1490", "xsl:result-document gives the principal output, and there is also a result outside it");
                principal = o;
                continue;
            }
            o.next = others;
            others = o;
        }
        r.c.at = null;
        principal.next = others;
        r.results = principal;
    }
}
