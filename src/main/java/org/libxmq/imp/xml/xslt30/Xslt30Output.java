/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.Arrays;
import java.util.List;
import java.util.Objects;

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Building;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Merged;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Out;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Result;
import org.libxmq.imp.xml.xslt30.Xslt30.Run;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * The results of a transform: how xsl:output and xsl:result-document (XSLT 3.0 section 25 and 26) make
 * and serialize them, a port of xml_xslt30_output.c. They are written by the serializer of fn:serialize.
 * Its parameters become the text of a map, so there is one place that checks them.
 *
 * <p>Nothing is written here. The results are kept until the transform has succeeded, then the caller gets
 * them all. So xsl:try can undo a result, and a transform that fails leaves no files.
 *
 * <p>The attribute parameter-document, xsl:result-document and the encodings are not ported yet.
 */
final class Xslt30Output
{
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

    /** The result as text. */
    // xml_xslt30_serialize
    static String serialize(Run r, Result result)
    {
        String options = options(r, result);
        try
        {
            return XPath31Host.serialize(r.ctx, result.value, options);
        }
        catch (XPath31Error e)
        {
            throw new Xslt30Error(e.code, e.text, e.notImplemented, "", 0, null);
        }
    }

    /** The parameters of the unnamed xsl:output, with those of its parameter-document. */
    // xml_xslt30_principal_output
    static Merged principalOutput(Run r)
    {
        Merged m = unnamedOutput(r.s, r.s.top);
        if (outputAttr(m, "parameter-document") != null) throw Xslt30Run.notPorted(r);
        return m;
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
