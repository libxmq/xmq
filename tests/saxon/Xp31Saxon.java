/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Map;

import net.sf.saxon.s9api.DocumentBuilder;
import net.sf.saxon.s9api.Processor;
import net.sf.saxon.s9api.QName;
import net.sf.saxon.s9api.SaxonApiException;
import net.sf.saxon.s9api.XPathCompiler;
import net.sf.saxon.s9api.XPathExecutable;
import net.sf.saxon.s9api.XPathSelector;
import net.sf.saxon.s9api.XdmArray;
import net.sf.saxon.s9api.XdmAtomicValue;
import net.sf.saxon.s9api.XdmFunctionItem;
import net.sf.saxon.s9api.XdmItem;
import net.sf.saxon.s9api.XdmMap;
import net.sf.saxon.s9api.XdmNode;
import net.sf.saxon.s9api.XdmNodeKind;
import net.sf.saxon.s9api.XdmValue;

/**
   Evaluate XPath 3.1 expressions with Saxon-HE, for the comparison with select3 in
   tests/test_saxon.sh. The same output as tests/saxon/xp3_print.c:

     java -cp Saxon-HE.jar:xmlresolver.jar:. Xp31Saxon expressions.txt doc.xml...

   Each line of expressions.txt is an expression, evaluated on each document with the
   document node as context item and the prefixes of the root element in scope. Each
   document starts with "### file", or the single line "### file PARSE" when it cannot be
   parsed. For each expression:

     == expression
     xs:integer 3            an atomic value: its type and its value cast to xs:string
     node /Q{}r[1]/@a        a node: its fn:path()
     map(*) map{...}         a map, array(*) [...] an array, function(*) function Q{uri}f#2
                             a function, as their canonical text, see canonical below
     ERROR XPTY0004          an error and its code

   In values a backslash, newline, carriage return and tab are written \\ \n \r \t.
*/
public class Xp31Saxon
{
    static final String[][] PREDECLARED =
    {
        { "xml", "http://www.w3.org/XML/1998/namespace" },
        { "xs", "http://www.w3.org/2001/XMLSchema" },
        { "fn", "http://www.w3.org/2005/xpath-functions" },
        { "math", "http://www.w3.org/2005/xpath-functions/math" },
        { "map", "http://www.w3.org/2005/xpath-functions/map" },
        { "array", "http://www.w3.org/2005/xpath-functions/array" },
        { "err", "http://www.w3.org/2005/xqt-errors" },
    };

    static String escape(String s)
    {
        StringBuilder b = new StringBuilder();
        for (char c : s.toCharArray())
        {
            switch (c)
            {
            case '\\' -> b.append("\\\\");
            case '\n' -> b.append("\\n");
            case '\r' -> b.append("\\r");
            case '\t' -> b.append("\\t");
            default -> b.append(c);
            }
        }
        return b.toString();
    }

    static String typeName(XdmAtomicValue a)
    {
        QName t = a.getTypeName();
        return "http://www.w3.org/2001/XMLSchema".equals(t.getNamespace()) ? "xs:" + t.getLocalName() : t.getEQName();
    }

    static String canonicalSeq(XdmValue v, XPathExecutable pathOf) throws SaxonApiException
    {
        StringBuilder b = new StringBuilder("(");
        boolean first = true;
        for (XdmItem it : v)
        {
            if (!first) b.append(", ");
            first = false;
            b.append(canonical(it, pathOf));
        }
        return b.append(')').toString();
    }

    /** The canonical text of an item inside a map or an array, the same as select3 writes
        (xp3_canonical in xml_xpath31.c): xs:type "value" with \ before " and \, a newline
        as \n, node PATH, map{KEY:(V, ...), ...} ordered by the text of the entries,
        [(M, ...), ...], and function Q{uri}local#arity or function anonymous#arity. */
    static String canonical(XdmItem item, XPathExecutable pathOf) throws SaxonApiException
    {
        if (item instanceof XdmNode node)
        {
            XPathSelector p = pathOf.load();
            p.setContextItem(node);
            return "node " + p.evaluateSingle().getStringValue();
        }
        if (item instanceof XdmAtomicValue a)
        {
            StringBuilder b = new StringBuilder(typeName(a)).append(" \"");
            for (char c : a.getStringValue().toCharArray())
            {
                if (c == '"' || c == '\\') b.append('\\');
                if (c == '\n') b.append("\\n");
                else b.append(c);
            }
            return b.append('"').toString();
        }
        if (item instanceof XdmMap m)
        {
            List<String> entries = new ArrayList<>();
            for (Map.Entry<XdmAtomicValue, XdmValue> e : m.entrySet())
            {
                entries.add(canonical(e.getKey(), pathOf) + ":" + canonicalSeq(e.getValue(), pathOf));
            }
            // Ordered by the bytes of the UTF-8, like strcmp.
            entries.sort((x, y) -> Arrays.compareUnsigned(x.getBytes(StandardCharsets.UTF_8), y.getBytes(StandardCharsets.UTF_8)));
            return "map{" + String.join(", ", entries) + "}";
        }
        if (item instanceof XdmArray a)
        {
            List<String> members = new ArrayList<>();
            for (XdmValue m : a.asList()) members.add(canonicalSeq(m, pathOf));
            return "[" + String.join(", ", members) + "]";
        }
        XdmFunctionItem f = (XdmFunctionItem)item;
        QName name = f.getName();
        return "function " + (name == null ? "anonymous" : "Q{" + name.getNamespace() + "}" + name.getLocalName()) + "#" + f.getArity();
    }

    static String code(SaxonApiException e)
    {
        QName q = e.getErrorCode();
        return q == null ? "UNKNOWN" : q.getLocalName();
    }

    public static void main(String[] args) throws Exception
    {
        Processor processor = new Processor(false);
        DocumentBuilder builder = processor.newDocumentBuilder();
        builder.setLineNumbering(false);
        List<String> expressions = Files.readAllLines(new File(args[0]).toPath(), StandardCharsets.UTF_8);
        StringBuilder out = new StringBuilder();
        for (int i = 1; i < args.length; i++)
        {
            XdmNode doc;
            try
            {
                doc = builder.build(new File(args[i]));
            }
            catch (SaxonApiException e)
            {
                out.append("### ").append(args[i]).append(" PARSE\n");
                continue;
            }
            out.append("### ").append(args[i]).append('\n');
            evaluate(processor, doc, expressions, out);
            if (out.length() > 1 << 20)
            {
                System.out.print(out);
                out.setLength(0);
            }
        }
        System.out.print(out);
    }

    static void evaluate(Processor processor, XdmNode doc, List<String> expressions, StringBuilder out) throws Exception
    {

        XPathCompiler compiler = processor.newXPathCompiler();
        compiler.setLanguageVersion("3.1");
        // The static base URI is the current directory, like select3 on the command line.
        compiler.setBaseURI(new java.net.URI("file://" + new File("").getAbsolutePath() + "/"));
        for (String[] ns : PREDECLARED) compiler.declareNamespace(ns[0], ns[1]);
        // The prefixes declared on the root element, like select3.
        for (XdmNode root : doc.children())
        {
            if (root.getNodeKind() != XdmNodeKind.ELEMENT) continue;
            for (net.sf.saxon.om.NamespaceBinding nb : root.getUnderlyingNode().getAllNamespaces())
            {
                String prefix = nb.getPrefix();
                if (prefix.isEmpty() || prefix.equals("xml")) continue;
                compiler.declareNamespace(prefix, nb.getNamespaceUri().toString());
            }
        }
        XPathExecutable pathOf = compiler.compile("path(.)");

        for (String expr : expressions)
        {
            if (expr.isEmpty()) continue;
            out.append("== ").append(expr).append('\n');
            try
            {
                XPathSelector sel = compiler.compile(expr).load();
                sel.setContextItem(doc);
                XdmValue value = sel.evaluate();
                for (XdmItem item : value)
                {
                    if (item instanceof XdmNode node)
                    {
                        XPathSelector p = pathOf.load();
                        p.setContextItem(node);
                        out.append("node ").append(p.evaluateSingle().getStringValue()).append('\n');
                    }
                    else if (item instanceof XdmAtomicValue a)
                    {
                        QName t = a.getTypeName();
                        String type = "http://www.w3.org/2001/XMLSchema".equals(t.getNamespace()) ? "xs:" + t.getLocalName() : t.getEQName();
                        out.append(type).append(' ').append(escape(a.getStringValue())).append('\n');
                    }
                    else
                    {
                        String type = item instanceof XdmMap ? "map(*)" : item instanceof XdmArray ? "array(*)" : "function(*)";
                        out.append(type).append(' ').append(escape(canonical(item, pathOf))).append('\n');
                    }
                }
            }
            catch (SaxonApiException e)
            {
                out.append("ERROR ").append(code(e)).append('\n');
            }
        }
    }
}
