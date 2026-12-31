/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Test Query.select3, XPath 3.1 with XPath3, Sequence, Item and Permissions. The same cases as for xmqSelect3 in
// tests/test_017_select3.c.

import java.nio.file.Files;
import java.nio.file.Path;

import org.libxmq.BadXPathException;
import org.libxmq.DecodingException;
import org.libxmq.InputSettings;
import org.libxmq.Item;
import org.libxmq.OutputSettings;
import org.libxmq.Permissions;
import org.libxmq.Query;
import org.libxmq.Sequence;
import org.libxmq.XMQ;
import org.libxmq.XMQDoc;
import org.libxmq.XMQNode;
import org.libxmq.XPath3;

public class Select3Tests
{
    static boolean ok = true;

    static final String DOC = "<r k='v'><b>1</b><b>22</b><d><x>2</x><c>3</c></d><p:e xmlns:p='urn:p'/></r>";

    public static void main(String[] args) throws Exception
    {
        XMQDoc doc = parse(DOC);
        Query q = new Query(doc);
        settings(q);
        permissions(q);
        items(q);
        to_doc(q);
        errors(q);
        source(q);
        if (!ok) System.exit(1);
        System.out.println("OK: Select3Tests");
        System.exit(0);
    }

    static void check(boolean b, String what)
    {
        if (!b)
        {
            System.out.println("ERROR: Select3Tests " + what);
            ok = false;
        }
    }

    static void same(String got, String expected, String what)
    {
        if (!java.util.Objects.equals(got, expected))
        {
            check(false, what + "\n  expected: " + expected + "\n  got:      " + got);
        }
    }

    static XMQDoc parse(String s) throws Exception
    {
        return new XMQ().parseBuffer(s, new InputSettings().setTrimNone(true));
    }

    static String print(XMQDoc doc)
    {
        return new XMQ().toXMQ(doc, new OutputSettings().setCompact(true)).stripTrailing();
    }

    /** The items as KIND TYPE STRING, separated by |, or the code of the error. */
    static void expect(Query q, String xpath, XPath3 xp, String expected)
    {
        StringBuilder got = new StringBuilder();
        try
        {
            for (Item i : q.select3(xpath, xp))
            {
                if (got.length() > 0) got.append('|');
                got.append(i.kind().toString().toLowerCase()).append(' ').append(i.type()).append(' ').append(i.string() != null ? i.string() : "-");
            }
        }
        catch (BadXPathException e)
        {
            got.append("error ").append(e.code());
            check(e.getMessage() != null, "a message");
        }
        same(got.toString(), expected, xpath);
    }

    static void expect_doc(Query q, String xpath, String expected) throws Exception
    {
        String got;
        try
        {
            got = print(q.select3(xpath).toDoc());
        }
        catch (BadXPathException e)
        {
            got = e.getMessage();
        }
        same(got, expected, "the document of " + xpath);
    }

    static void bad(Runnable r, String what)
    {
        boolean thrown = false;
        try
        {
            r.run();
        }
        catch (IllegalArgumentException e)
        {
            thrown = true;
        }
        check(thrown, "IllegalArgumentException for " + what);
    }

    static void settings(Query q) throws Exception
    {
        XPath3 xp = new XPath3();

        // Namespaces, with the compiled expression dropped when a uri changes.
        expect(q, "count(//p:e)", xp, "error XPST0081");
        xp.addNamespace("p", "urn:p");
        expect(q, "count(//p:e)", xp, "atomic xs:integer 1");
        xp.addNamespace("p", "urn:q");
        expect(q, "count(//p:e)", xp, "atomic xs:integer 0");
        xp.addNamespace("q", "urn:p");
        expect(q, "count(//p:e), count(//q:e)", xp, "atomic xs:integer 0|atomic xs:integer 1");
        bad(() -> xp.addNamespace("", "urn:p"), "an empty prefix");
        bad(() -> xp.addNamespace("r", ""), "an empty uri");

        // Parameters.
        expect(q, "$n + 1", xp, "error XPST0008");
        xp.setParamXPath("n", "1 + 1");
        expect(q, "$n + 1", xp, "atomic xs:integer 3");
        xp.setParamXPath("n", "10");
        expect(q, "$n + 1", xp, "atomic xs:integer 11");
        xp.setParam("n", "it's \"1\" + 1");
        expect(q, "$n", xp, "atomic xs:string it's \"1\" + 1");
        xp.setParam("{urn:p}n", "p");
        expect(q, "$n = $q:n, $q:n", xp, "atomic xs:boolean false|atomic xs:string p");
        xp.setParamXPath("m", "$n");
        expect(q, "1", xp, "error XPST0008");
        xp.setParamXPath("m", "()");
        for (String name : new String[] { "", "a b", "p:n", "{urn:p", "{urn:p}", "$n" }) bad(() -> xp.setParam(name, "1"), "the name " + name);

        // A document as a parameter.
        XMQDoc other = parse("<o><i>x</i></o>");
        xp.setParamDoc("d", other);
        expect(q, "$d//i, doc('xmq-param:d') is $d", xp, "node node() x|atomic xs:boolean true");
        check(q.select3("$d/o", xp).at(0).node() == other.rootElement(), "the node of the document");
        xp.setParamXPath("d", "5");
        expect(q, "$d", xp, "atomic xs:integer 5");

        // The other settings.
        String others = "count(//e), 'a' = 'A', static-base-uri()";
        expect(q, others, xp, "atomic xs:integer 0|atomic xs:boolean false");
        xp.setElementNamespace("urn:p").setCollation("http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive").setBaseUri("file:///x/y");
        expect(q, others, xp, "atomic xs:integer 1|atomic xs:boolean true|atomic xs:anyURI file:///x/y");
        xp.setElementNamespace(null).setCollation(null).setBaseUri(null);
        expect(q, others, xp, "atomic xs:integer 0|atomic xs:boolean false");
        xp.setCollation("");
        expect(q, "'a' = 'A'", xp, "error FOCH0002");
        xp.setCollation(null);

        // More expressions than are kept.
        for (int round = 0; round < 2; round++)
        {
            xp.setParam("n", "" + round);
            for (int i = 0; i < 150; i++) expect(q, "$n, " + i + " + 1", xp, "atomic xs:string " + round + "|atomic xs:integer " + (i + 1));
        }
    }

    static void permissions(Query q) throws Exception
    {
        Path dir = Files.createTempDirectory("select3");
        Path file = dir.resolve("a b.txt");
        try
        {
            Files.writeString(file, "hello");
            String read = "unparsed-text('" + file.toUri() + "')";
            XPath3 xp = new XPath3();
            expect(q, read, null, "error FOUT1170");
            expect(q, read, xp, "error FOUT1170");
            Permissions p = new Permissions().permitReading(dir);
            xp.setPermissions(p);
            expect(q, read, xp, "atomic xs:string hello");
            xp.setPermissions(null);
            expect(q, read, xp, "error FOUT1170");
            if (System.getenv("PATH") != null)
            {
                expect(q, "exists(environment-variable('PATH'))", xp, "atomic xs:boolean false");
                xp.setPermissions(new Permissions().permitEnvVar("PATH"));
                expect(q, "exists(environment-variable('PATH'))", xp, "atomic xs:boolean true");
            }
            bad(() -> p.permitEnvVar(""), "an empty variable");
        }
        finally
        {
            Files.deleteIfExists(file);
            Files.delete(dir);
        }
    }

    static String decode(Item i)
    {
        String s;
        try { s = "" + i.asLong(); } catch (DecodingException e) { s = "-"; }
        try { s += " " + i.asDouble(); } catch (DecodingException e) { s += " -"; }
        try { s += " " + i.asBoolean(); } catch (DecodingException e) { s += " -"; }
        return s;
    }

    static void items(Query q) throws Exception
    {
        expect(q, "//b, 1.5, 'x', true(), xs:date('2020-01-02'), map{'a':1}, [1,2], abs#1, //@k", null,
               "node node() 1|node node() 22|atomic xs:decimal 1.5|atomic xs:string x|atomic xs:boolean true|atomic xs:date 2020-01-02|"
               + "map map(*) -|array array(*) -|function function(*) function Q{http://www.w3.org/2005/xpath-functions}abs#1|node node() v");
        expect(q, "()", null, "");
        check(q.select3("()").isEmpty() && q.select3("1 to 3").count() == 3 && q.select3("1 to 3").items().size() == 3, "count");

        String[][] numbers =
        {
            { "-12", "-12 -12.0 -" }, { " 7 ", "7 7.0 -" }, { "010", "10 10.0 -" }, { "9223372036854775808", "- 9.223372036854775807E18 -" },
            { "1.5", "- 1.5 -" }, { "x", "- - -" }, { "", "- - -" }, { "-INF", "- -Infinity -" }, { "NaN", "- NaN -" }, { "0x10", "- - -" },
            { "true", "- - true" }, { "0", "0 0.0 false" }, { "1e", "- - -" }, { ".", "- - -" }, { "1e999", "- Infinity -" }, { "1.5f", "- - -" },
            { "+3", "3 3.0 -" }, { "+INF", "- Infinity -" }, { "Infinity", "- - -" }, { "\u0663", "- - -" }
        };
        XPath3 xp = new XPath3();
        for (String[] n : numbers)
        {
            xp.setParam("s", n[0]);
            String expected = n[0].equals("9223372036854775808") ? "- " + 9223372036854775808.0 + " -" : n[1];
            same(decode(q.select3("$s", xp).at(0)), expected, "the number " + n[0]);
        }
        same(decode(q.select3("//b[2]").at(0)), "22 22.0 -", "a node");
        same(decode(q.select3("1e3").at(0)), "1000 1000.0 -", "a double");
        same(decode(q.select3("map{}").at(0)), "- - -", "a map");

        // The nodes of the document are the same nodes, a map has an element.
        Sequence s = q.select3("//b[1], map{'k':(1,2)}, 5, map{'f':abs#1}");
        XMQNode first = s.at(0).node(), map = s.at(1).node();
        check(first == q.select("//b").at(0) && map.name().equals("_") && s.at(2).node() == null && s.at(3).node() == null, "the nodes");
        expect(new Query(first), "following-sibling::b/string(), . is /r/b[1]", null, "atomic xs:string 22|atomic xs:boolean true");
        expect(new Query(map), "count(k/*)", null, "atomic xs:integer 2");

        s = q.select3("parse-xml('<m>made</m>')/m, transform(map{'source-node':., 'stylesheet-text':\"<xsl:stylesheet version='3.0' "
                      + "xmlns:xsl='http://www.w3.org/1999/XSL/Transform'><xsl:template match='/'><t><xsl:value-of select='//b'/></t></xsl:template>"
                      + "</xsl:stylesheet>\"})?output/t");
        check(s.at(0).string().equals("made") && s.at(1).node().name().equals("t") && s.at(1).string().equals("1 22"), "made nodes");
    }

    static void to_doc(Query q) throws Exception
    {
        expect_doc(q, "//b", "b=1 b=22");
        expect_doc(q, "//@k, 1, 2, //b[1], 3", "k=v'1 2'b=1'3'");
        expect_doc(q, "map{'a':1}", "_{a=1}");
        // A node after a selected ancestor is moved out of it, but not one before it.
        expect_doc(q, "//d | //d/c", "d{x=2}c=3");
        expect_doc(q, "//c, //d", "c=3 d{x=2 c=3}");
        expect_doc(q, "//d, //d", "d{x=2 c=3}d{x=2 c=3}");
        expect_doc(q, "//d, //c, //d", "d{x=2}c=3 d{x=2 c=3}");
        expect_doc(q, "1, abs#1", "XPath error : SENR0001 a function cannot be put in a document");
        expect_doc(q, "map{'f':abs#1}", "XPath error : SERE0021 a function item has no json form in the result");
        check(print((XMQDoc)q.node()).contains("d{x=2 c=3}"), "the document is not changed");
    }

    static void errors(Query q) throws Exception
    {
        expect(q, "1 + 'a'", null, "error XPTY0004");
        expect(q, "error(QName('urn:e', 'e:mine'), 'text')", null, "error e:mine");
        expect(q, "load-xquery-module('urn:m')", null, "error null");
        String message = "";
        try
        {
            q.select3("1 +\n  2 +* 3 )");
        }
        catch (BadXPathException e)
        {
            message = e.getMessage();
        }
        check(message.startsWith("XPath error : XPST0003 ") && message.contains("\n  2 +* 3 )\n") && message.endsWith("^"), "the message has the line: " + message);
        String code = "x";
        try
        {
            q.select("//b[");
        }
        catch (BadXPathException e)
        {
            code = e.code();
        }
        same(code, null, "the code of XPath 1.0");
        expect(new Query(new XMQ().newDoc()), "count(//a), 1 to 2", null, "atomic xs:integer 0|atomic xs:integer 1|atomic xs:integer 2");
    }

    /** The file of the document can be read, and is its uri. */
    static void source(Query q) throws Exception
    {
        expect(q, "count(base-uri(/))", null, "atomic xs:integer 0");
        Path file = Files.createTempFile("select3 ", ".xml");
        try
        {
            Files.writeString(file, "<a/>");
            Query f = new XMQ().queryFile(file, new InputSettings());
            String base = f.select3("base-uri(/)").at(0).string();
            check(base.contains("select3%20") && base.endsWith(".xml"), "the uri of the file " + base);
            // It is absolute, with a base uri.
            expect(f, "starts-with(document-uri(/), 'file:///')", new XPath3().setBaseUri("file:///"), "atomic xs:boolean true");
            expect(f, "unparsed-text('" + file.toUri() + "')", null, "atomic xs:string <a/>");
        }
        finally
        {
            Files.delete(file);
        }
    }
}
