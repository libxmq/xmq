/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Test Xslt, XsltSettings and XsltException with stylesheets of the versions 1.0 and 3.0. The same cases as for
// the C api in tests/test_010_save_xslt30_result.c to test_013_xslt30_loader.c and test_018_xslt_api.c.

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HexFormat;

import org.libxmq.InputSettings;
import org.libxmq.Permissions;
import org.libxmq.Query;
import org.libxmq.XMQ;
import org.libxmq.XMQDoc;
import org.libxmq.Xslt;
import org.libxmq.XsltException;
import org.libxmq.XsltSettings;

public class XsltTests
{
    static boolean ok = true;

    public static void main(String[] args) throws Exception
    {
        XMQDoc doc = parse("<a><b>1</b></a>");
        params(doc, "1.0");
        params(doc, "3.0");
        param_result(doc);
        whitespace(doc);
        start(doc);
        errors(doc);
        save();
        results();
        packages();
        loader("3.0");
        loader("1.0");
        files();
        deep();
        if (!ok) System.exit(1);
        System.out.println("OK: XsltTests");
        System.exit(0);
    }

    static void check(boolean b, String what)
    {
        if (!b)
        {
            System.out.println("ERROR: XsltTests " + what);
            ok = false;
        }
    }

    static void same(String got, String expected, String what)
    {
        if (!java.util.Objects.equals(got, expected)) check(false, what + "\n  expected: " + expected + "\n  got:      " + got);
    }

    static XMQDoc parse(String s) throws Exception
    {
        return new XMQ().parseBuffer(s, new InputSettings().setTrimNone(true));
    }

    static String sheet(String version, String content)
    {
        return "<xsl:stylesheet version='" + version + "' xmlns:xsl='http://www.w3.org/1999/XSL/Transform' xmlns:p='urn:p'"
             + " exclude-result-prefixes='p'><xsl:output omit-xml-declaration='yes'/>" + content + "</xsl:stylesheet>";
    }

    static Xslt compile(String version, String content) throws Exception
    {
        return Xslt.compile(parse(sheet(version, content)), new XsltSettings().setMessages(m -> { }));
    }

    /** The result as text, or the code of the error. */
    static String run(Xslt x, XMQDoc doc)
    {
        try
        {
            return new String(x.save(x.transform(doc)), StandardCharsets.UTF_8).stripTrailing();
        }
        catch (XsltException e)
        {
            check(!e.getMessage().isEmpty(), "a message");
            return "" + e.code();
        }
    }

    static void expect(String what, Xslt x, XMQDoc doc, String expected)
    {
        same(run(x, doc), expected, what);
    }

    static void bad(Class<?> type, Runnable r, String what)
    {
        try
        {
            r.run();
        }
        catch (RuntimeException e)
        {
            if (type.isInstance(e)) return;
        }
        check(false, "no " + type.getSimpleName() + " for " + what);
    }

    /** The parameters are the same in both versions. */
    static void params(XMQDoc doc, String version) throws Exception
    {
        Xslt x = compile(version, "<xsl:strip-space elements='o'/><xsl:param name='d' select=\"'none'\"/><xsl:param name='p:d'/>"
                         + "<xsl:template match='/'><r><xsl:copy-of select='$d'/>,<xsl:value-of select='count($p:d//i)'/></r></xsl:template>");
        XMQDoc one = parse("<o> <i>1</i> </o>"), two = parse("<o><i>2</i><i/></o>");
        x.setParamXPath("{urn:p}d", version.equals("3.0") ? "()" : "/..");
        expect("no document", x, doc, "<r>none,0</r>");
        x.setParamDoc("d", one).setParamDoc("{urn:p}d", two);
        // The whitespace is stripped from a copy.
        expect("documents", x, doc, "<r><o><i>1</i></o>,2</r>");
        expect("documents again", x, doc, "<r><o><i>1</i></o>,2</r>");
        x.setParamDoc("d", two);
        expect("another document", x, doc, "<r><o><i>2</i><i/></o>,2</r>");
        x.setParam("d", "it's");
        expect("a string", x, doc, "<r>it's,2</r>");
        x.setParam("d", "it's \"1\"");
        expect("a string with both quotes", x, doc, "<r>it's \"1\",2</r>");
        x.setParamDoc("d", doc);
        expect("the source", x, doc, "<r><a><b>1</b></a>,2</r>");
        check(new Query(one).select("/o/text()").count() == 2, "the document is not changed");
        bad(IllegalArgumentException.class, () -> x.setParam("", "1"), "an empty name");
        bad(IllegalArgumentException.class, () -> x.setParamDoc("", one), "an empty name");
        bad(NullPointerException.class, () -> x.setParamDoc("d", null), "no document");
    }

    static void param_result(XMQDoc doc) throws Exception
    {
        // The result is the document of the parameter itself, which remains the caller's.
        Xslt x = compile("3.0", "<xsl:output build-tree='no'/><xsl:param name='d'/><xsl:template match='/'><xsl:sequence select='$d'/></xsl:template>");
        XMQDoc one = parse("<o><i>1</i></o>");
        x.setParamDoc("d", one);
        expect("the parameter as the result", x, doc, "<o><i>1</i></o>");
        expect("the parameter as the result again", x, doc, "<o><i>1</i></o>");
        check(x.transform(doc) != one, "a copy");

        // The type of the parameter is checked, and it has the uri of its file.
        x = compile("3.0", "<xsl:param name='d' as='document-node(element(o))' required='yes'/><xsl:template match='/'><r><xsl:value-of select='base-uri($d)'/></r></xsl:template>");
        expect("required", x, doc, "XTDE0050");
        x.setParamDoc("d", doc);
        expect("the type", x, doc, "XTTE0590");
        Path file = Files.createTempFile("xslt ", ".xml");
        try
        {
            Files.writeString(file, "<o/>");
            XMQDoc parsed = new XMQ().parseFile(file, new InputSettings());
            x.setParamDoc("d", parsed);
            for (int i = 0; i < 2; i++) expect("the uri", x, doc, "<r>" + file.toUri() + "</r>");
        }
        finally
        {
            Files.delete(file);
        }
    }

    /** A stylesheet in xml keeps its whitespace with setTrimNone. */
    static void whitespace(XMQDoc doc) throws Exception
    {
        for (String version : new String[] { "1.0", "3.0" })
        {
            String s = sheet(version, "\n<xsl:template match='/'><r><xsl:text> </xsl:text><i> </i>x </r></xsl:template>\n");
            expect("whitespace " + version, Xslt.compile(parse(s)), doc, "<r> <i/>x </r>");
        }
    }

    static void start(XMQDoc doc) throws Exception
    {
        Xslt x = compile("3.0", "<xsl:mode name='p:m' visibility='public'/><xsl:template match='/'>default</xsl:template>"
                         + "<xsl:template name='t'>t<xsl:value-of select='//b'/></xsl:template><xsl:template name='p:t'>p:t</xsl:template>"
                         + "<xsl:template match='/' mode='m'>m</xsl:template><xsl:template match='/' mode='p:m'>p:m</xsl:template>");
        expect("no start", x, doc, "default");
        expect("a template", x.setStart("t", null), doc, "t1");
        expect("a template in a namespace", x.setStart("{urn:p}t", null), doc, "p:t");
        expect("a mode", x.setStart(null, "m"), doc, "m");
        expect("a mode in a namespace", x.setStart(null, "{urn:p}m"), doc, "p:m");
        expect("no template", x.setStart("nope", null), doc, "XTDE0040");
        expect("no mode", x.setStart(null, "nope"), doc, "XTDE0045");
        bad(IllegalArgumentException.class, () -> x.setStart("t", "m"), "both");
        bad(IllegalArgumentException.class, () -> x.setStart("", null), "an empty template");
        bad(IllegalArgumentException.class, () -> x.setStart(null, ""), "an empty mode");
        expect("the default", x.setStart(null, null), doc, "default");
        Xslt one = compile("1.0", "<xsl:template match='/'>1</xsl:template>");
        bad(IllegalStateException.class, () -> one.setStart(null, null), "the start of 1.0");
        bad(IllegalStateException.class, () -> one.setOutputDir("x"), "the output directory of 1.0");
    }

    static String compile_error(String version, String content) throws Exception
    {
        try
        {
            compile(version, content);
            return "compiled";
        }
        catch (XsltException e)
        {
            check(!e.getMessage().isEmpty(), "a message");
            return "" + e.code();
        }
    }

    static void errors(XMQDoc doc) throws Exception
    {
        same(compile_error("3.0", "<xsl:nope/>"), "XTSE0010", "compile error");
        same(compile_error("1.0", "<xsl:template/>"), "null", "compile error 1.0");
        Xslt x = compile("3.0", "<xsl:param name='e' select='0'/><xsl:template match='/'><xsl:choose><xsl:when test='$e = 1'><xsl:sequence select=\"error(QName('urn:p', 'p:mine'))\"/></xsl:when>"
                         + "<xsl:when test='$e = 2'><xsl:message terminate='yes'>stop</xsl:message></xsl:when><xsl:otherwise>ok</xsl:otherwise></xsl:choose></xsl:template>");
        expect("error()", x.setParamXPath("e", "1"), doc, "p:mine");
        expect("xsl:message", x.setParamXPath("e", "2"), doc, "XTMM9000");
        expect("a parameter", x.setParamXPath("e", "1 +"), doc, "XPST0003");
        expect("no error", x.setParamXPath("e", "0"), doc, "ok");
        expect("xsl:message 1.0", compile("1.0", "<xsl:template match='/'><xsl:message terminate='yes'>stop</xsl:message></xsl:template>"), doc, "null");

        // The messages go to the function, and an exception has those of its own call.
        StringBuilder got = new StringBuilder();
        for (String version : new String[] { "1.0", "3.0" })
        {
            got.setLength(0);
            Xslt m = Xslt.compile(parse(sheet(version, "<xsl:template match='/'><xsl:message>hello</xsl:message><xsl:message terminate='yes'>stop</xsl:message></xsl:template>")),
                                  new XsltSettings().setMessages(got::append));
            for (int i = 0; i < 2; i++)
            {
                String message = "";
                got.setLength(0);
                try { m.transform(doc); } catch (XsltException e) { message = e.getMessage(); }
                check(got.toString().startsWith("hello\n") && message.equals(got.toString().stripTrailing()), "the messages of " + version + ": " + message);
            }
        }
    }

    /** The text of the result of a stylesheet, with the bytes as hex when hex is set. */
    static String output(String output, String content, boolean hex) throws Exception
    {
        Xslt x = Xslt.compile(parse("<xsl:stylesheet version='3.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'>" + output
                                    + "<xsl:template match='/'>" + content + "</xsl:template></xsl:stylesheet>"));
        byte[] b = x.save(x.transform(parse("<a/>")));
        return hex ? HexFormat.of().formatHex(b) : new String(b, StandardCharsets.UTF_8);
    }

    static void save() throws Exception
    {
        same(output("", "<r/>", false), "<?xml version=\"1.0\" encoding=\"UTF-8\"?><r/>", "xml");
        same(output("<xsl:output method='html' indent='no'/>", "<p><br/></p>", false), "<p><br></p>", "html");
        same(output("<xsl:output method='text' encoding='utf-16'/>", "å", true), "fffee500", "utf-16");
        same(output("<xsl:output method='json'/>", "<xsl:sequence select='array{1, 2}'/>", false), "[1,2]", "json");
        same(output("", "<xsl:result-document method='text' encoding='iso-8859-1'>å</xsl:result-document>", true), "e5", "the encoding of xsl:result-document");
        Xslt x = Xslt.compile(parse("<xsl:stylesheet version='1.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform'><xsl:output method='html'/>"
                                    + "<xsl:template match='/'><p><br/></p></xsl:template></xsl:stylesheet>"));
        expect("html 1.0", x, parse("<a/>"), "<p><br></p>");
    }

    /** What the handler got, or the end of the error. */
    static String results(String content, String dir, int accept) throws Exception
    {
        StringBuilder got = new StringBuilder();
        int[] left = { accept };
        XsltSettings s = new XsltSettings().setMessages(m -> { }).setResults((uri, result, text) ->
        {
            String a = result.rootElement() != null ? result.rootElement().name() : "none";
            got.append(uri).append(' ').append(a).append(' ').append(HexFormat.of().formatHex(text)).append('\n');
            if (left[0]-- <= 0) throw new IOException("full");
        });
        Xslt x = Xslt.compile(parse(sheet("3.0", "<xsl:template match='/'>" + content + "</xsl:template>")), s).setOutputDir(dir);
        try
        {
            got.append(new String(x.save(x.transform(parse("<r/>"))), StandardCharsets.UTF_8));
        }
        catch (XsltException e)
        {
            got.append(e.code()).append(' ').append(e.getMessage());
        }
        return got.toString();
    }

    static void results() throws Exception
    {
        String two = "<main/><xsl:result-document href='x.xml'><a>1</a></xsl:result-document>"
                   + "<xsl:result-document href='../y' method='text' encoding='utf-16'>å</xsl:result-document>";
        same(results(two, "https://a.b/c/d", 2), "https://a.b/c/d/x.xml a 3c613e313c2f613e\nhttps://a.b/c/y none fffee500\n<main/>", "results");
        same(results(two, "/o u/./t/", 2), "file:///o%20u/t/x.xml a 3c613e313c2f613e\nfile:///o%20u/y none fffee500\n<main/>", "results of a directory");
        same(results(two, "/o", 1), "file:///o/x.xml a 3c613e313c2f613e\nfile:///y none fffee500\nnull error: cannot write file:///y: full", "a result that is not stored");
        String twice = results("<xsl:result-document href='x'><a/></xsl:result-document><xsl:result-document href='x'/>", "/o", 9);
        check(twice.startsWith("XTDE1490 ") && twice.endsWith("there are two results for file:///o/x"), "two results for a uri: " + twice);
    }

    static String packages(String range, String... packages) throws Exception
    {
        XsltSettings s = new XsltSettings().setMessages(m -> { });
        for (String p : packages) s.addPackage(parse(p));
        try
        {
            Xslt x = Xslt.compile(parse("<xsl:stylesheet version='3.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform' xmlns:g='urn:greet'"
                + " exclude-result-prefixes='g'><xsl:output omit-xml-declaration='yes'/><xsl:use-package name='urn:greet' package-version='" + range + "'/>"
                + "<xsl:template match='/'><out><xsl:value-of select='g:hello(string(/a))'/></out></xsl:template></xsl:stylesheet>"), s);
            return run(x, parse("<a>you</a>"));
        }
        catch (XsltException e)
        {
            return e.code();
        }
    }

    static String xml_package(String version, String greeting)
    {
        return "<xsl:package name='urn:greet' package-version='" + version + "' version='3.0' xmlns:xsl='http://www.w3.org/1999/XSL/Transform' xmlns:g='urn:greet'>"
             + "<xsl:function name='g:hello' visibility='public'><xsl:param name='w'/><xsl:sequence select=\"'" + greeting + " ' || $w\"/></xsl:function></xsl:package>";
    }

    static void packages() throws Exception
    {
        String xmq = "xsl:package(name = urn:greet package-version = 1.5 version = 3.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform xmlns:g = urn:greet)"
                   + "{ xsl:function(name = g:hello visibility = public) { xsl:param(name = w) xsl:sequence(select = \"'Hej ' || $w\") } }";
        same(packages("1.0", xml_package("1.0", "Hi")), "<out>Hi you</out>", "an xml package");
        same(packages("*", xmq), "<out>Hej you</out>", "an xmq package");
        same(packages("1.*", xml_package("1.0", "Hi"), xmq, xml_package("2.0", "Hallo")), "<out>Hej you</out>", "the highest version");
        same(packages("3", xml_package("1.0", "Hi")), "XTSE3000", "no version");
        same(packages("*"), "XTSE3000", "no package");
    }

    static void loader(String version) throws Exception
    {
        StringBuilder asked = new StringBuilder();
        XsltSettings s = new XsltSettings().setMessages(m -> { }).setLoader(uri ->
        {
            asked.append(uri).append(' ');
            try
            {
                if (uri.equals("xmq:cities")) return parse("cities { city = Lund city = Umeå }");
                if (uri.equals("xmq:common")) return parse("xsl:stylesheet(version = " + version + " xmlns:xsl = http://www.w3.org/1999/XSL/Transform) { xsl:template(name = head) { h = Cities } }");
            }
            catch (Exception e)
            {
                throw new RuntimeException(e);
            }
            return null;
        });
        Xslt x = Xslt.compile(parse(sheet(version, "<xsl:include href='xmq:common'/><xsl:param name='u'/><xsl:template match='/'><r><xsl:call-template name='head'/>"
                                          + "<xsl:value-of select='count(document($u)//city)'/></r></xsl:template>")), s);
        expect("loader " + version, x.setParam("u", "xmq:cities"), parse("<a/>"), "<r><h>Cities</h>2</r>");
        same(asked.toString(), "xmq:common xmq:cities ", "the uris of the loader");
        // A missing document is only a warning in XSLT 1.0.
        expect("loader missing " + version, x.setParam("u", "xmq:nope"), parse("<a/>"), version.equals("3.0") ? "FODC0002" : "<r><h>Cities</h>0</r>");
    }

    /** What the permissions say about files, and the base of the uris. */
    static void files() throws Exception
    {
        Path dir = Files.createTempDirectory("xslt"), sub = Files.createDirectory(dir.resolve("sub"));
        String document = "<xsl:include href='inc.xsl'/><xsl:template match='/'><r><xsl:call-template name='t'/><xsl:value-of select=\"document('sub/d.xml')//i\"/></r></xsl:template>";
        try
        {
            Files.writeString(sub.resolve("d.xml"), "<d><i>7</i></d>");
            Files.writeString(dir.resolve("in.xml"), "<a><b>1</b></a>");
            XMQDoc in = new XMQ().parseFile(dir.resolve("in.xml"), new InputSettings());
            for (String version : new String[] { "1.0", "3.0" })
            {
                Files.writeString(dir.resolve("inc.xsl"), sheet(version, "<xsl:template name='t'>t</xsl:template>"));
                Files.writeString(dir.resolve("s.xsl"), sheet(version, document));
                XMQDoc style = new XMQ().parseFile(dir.resolve("s.xsl"), new InputSettings().setTrimNone(true));
                XsltSettings s = new XsltSettings().setMessages(m -> { });
                check(run(Xslt.compile(style, s), in).matches("null|FODC0002"), "a file that is not permitted, " + version);
                expect("a permitted file " + version, Xslt.compile(style, s.setPermissions(new Permissions().permitReading(sub))), in, "<r>t7</r>");
                expect("permits nothing again " + version, Xslt.compile(style, s.setPermissions(null)), in, version.equals("3.0") ? "FODC0002" : "null");
            }
            // The files of xsl:result-document.
            Xslt x = Xslt.compile(parse(sheet("3.0", "<xsl:template match='/'><xsl:result-document href='out/x.xml'><x/></xsl:result-document></xsl:template>")),
                                  new XsltSettings().setMessages(m -> { }));
            expect("not permitted", x, in, "null");
            x.setOutputDir(dir.toString()).transform(in);
            same(Files.readString(dir.resolve("out/x.xml")), "<x/>", "the file");
            check(new Query(in).select3("ends-with(base-uri(/), '/in.xml')").at(0).asBoolean(), "the uri of the source is as before");
        }
        finally
        {
            for (String f : new String[] { "sub/d.xml", "sub", "in.xml", "inc.xsl", "s.xsl", "out/x.xml", "out", "" }) Files.deleteIfExists(dir.resolve(f));
        }
    }

    /** A thread with a small stack gets an exception, and the stylesheet can be used again. */
    static void deep() throws Exception
    {
        for (String version : new String[] { "1.0", "3.0" })
        {
            Xslt x = compile(version, "<xsl:param name='n' select='2000'/><xsl:template match='/'><xsl:call-template name='t'><xsl:with-param name='n' select='$n'/></xsl:call-template></xsl:template>"
                             + "<xsl:template name='t'><xsl:param name='n'/><r><xsl:if test='$n &gt; 1'><xsl:call-template name='t'><xsl:with-param name='n' select='$n - 1'/></xsl:call-template></xsl:if></r></xsl:template>");
            XMQDoc doc = parse("<a/>");
            String[] got = new String[1];
            Throwable[] thrown = new Throwable[1];
            Thread t = new Thread(null, () -> got[0] = run(x, doc), "small", 256 * 1024);
            t.setUncaughtExceptionHandler((thread, e) -> thrown[0] = e);
            t.start();
            t.join();
            check(thrown[0] == null && got[0] != null && got[0].matches("null|XPDY0130"), "deep " + version + ": " + got[0] + " " + thrown[0]);
            expect("after deep " + version, x.setParamXPath("n", "2"), doc, "<r><r/></r>");
        }
    }
}
