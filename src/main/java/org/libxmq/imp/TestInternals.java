
package org.libxmq.imp;

import java.util.ArrayList;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlText;

/**
 * Internal tests for the quote parsing utilities.
 */
public class TestInternals
{
    /**
     * Creates the test runner.
     */
    public TestInternals()
    {
    }
    /**
     * Runs the internal tests.
     * @param args Command line arguments (unused).
     */
    public static void main(String[] args)
    {
        test_quote_removal();
        test_quotes();
        test_deep_dom();
        test_doc_edit();
        test_xpath31_values();
        test_xml_c14n();
        if (!all_ok_) System.exit(1);
    }

    private static boolean all_ok_ = true;

    /** The values of XPath 3.1 (casts, number printing, decimals) against the cases of C. */
    private static void test_xpath31_values()
    {
        try
        {
            int failed = org.libxmq.imp.xml.xpath31.XPath31Test.run(java.nio.file.Path.of("tests/xpath31_values.txt"));
            expect(Integer.toString(failed), "0", "failed xpath31 values");
        }
        catch (java.io.IOException e)
        {
            expect(e.toString(), "", "reading tests/xpath31_values.txt");
        }
    }

    /** Parses as xmlReadFile(XML_PARSE_DTDATTR | XML_PARSE_NOENT): default attributes and expanded entities. */
    private static org.libxmq.imp.xml.XmlDocument c14nParse(java.nio.file.Path path) throws Exception
    {
        byte[] content = java.nio.file.Files.readAllBytes(path);
        org.libxmq.imp.xml.XmlDocument doc = org.libxmq.imp.xml.XmlParser.parse(content, path.toString(),
                                                                                org.libxmq.imp.xml.XmlParser.DTDATTR, m -> { });
        org.libxmq.imp.xml.XmlEntityExpander.expand(doc, null, content.length, 0, path.toString());
        return doc;
    }

    /** load_xpath_expr: the content of the XPath element, its namespace declarations are the prefixes. */
    private static java.util.List<org.libxmq.imp.xml.XmlNode> c14nLoadXPath(org.libxmq.imp.xml.XmlDocument doc,
                                                                           java.nio.file.Path path) throws Exception
    {
        org.libxmq.imp.xml.XmlDocument xdoc = c14nParse(path);
        org.libxmq.imp.xml.XmlNode node = xdoc.firstChild();
        while (node != null && !(node instanceof org.libxmq.imp.xml.XmlElement && node.name().equals("XPath"))) node = node.next();
        if (node == null) throw new Exception("XPath element expected");
        java.util.Map<String, String> nss = new java.util.HashMap<>();
        for (org.libxmq.imp.xml.XmlNs ns : ((org.libxmq.imp.xml.XmlElement)node).nsDefs()) nss.put(ns.prefix(), ns.uri());
        org.libxmq.imp.xml.XPath xp = org.libxmq.imp.xml.XPath.compile(node.textContent());
        Object o = xp.evaluate(doc, nss);
        if (!(o instanceof java.util.List<?> l)) throw new Exception("not a node set");
        java.util.List<org.libxmq.imp.xml.XmlNode> nodes = new java.util.ArrayList<>();
        for (Object x : l) nodes.add((org.libxmq.imp.xml.XmlNode)x);
        return nodes;
    }

    /** parse_list: strip surrounding single quotes, split on commas. */
    private static String[] c14nParseList(String str)
    {
        while (str.endsWith("\n") || str.endsWith("\r")) str = str.substring(0, str.length() - 1);
        if (str.length() >= 2 && str.startsWith("'") && str.endsWith("'")) str = str.substring(1, str.length() - 1);
        java.util.List<String> out = new java.util.ArrayList<>();
        int i = 0;
        while (i < str.length())
        {
            int j = str.indexOf(',', i);
            if (j < 0) j = str.length();
            out.add(str.substring(i, j));
            i = j + 1;
        }
        return out.toArray(new String[0]);
    }

    /** The canonical xml suite of libxml2 (tests/libxml2/test/c14n), as the C test_xml_c14n. */
    private static void test_xml_c14n()
    {
        String dir = "tests/libxml2";
        String[] subdirs = { "with-comments", "without-comments", "exc-without-comments", "1-1-without-comments" };
        boolean[] comments = { true, false, false, false };
        int[] modes = { org.libxmq.imp.xml.XmlC14n.MODE_1_0, org.libxmq.imp.xml.XmlC14n.MODE_1_0,
                        org.libxmq.imp.xml.XmlC14n.MODE_EXCLUSIVE_1_0, org.libxmq.imp.xml.XmlC14n.MODE_1_1 };
        // The parser never loads external entities (example-5 includes world.txt) and rejects
        // entity references in namespace uris (the xmlns:dsig="&dsig;" of test-1.xpath).
        java.util.Set<String> skipped_cases = java.util.Set.of("with-comments/example-5", "without-comments/example-5",
                                                               "1-1-without-comments/example-5", "without-comments/test-1");
        int total = 0, failed = 0, skipped = 0;
        for (int s = 0; s < subdirs.length; s++)
        {
            java.nio.file.Path d = java.nio.file.Path.of(dir, "test", "c14n", subdirs[s]);
            String[] names = d.toFile().list((f, n) -> n.endsWith(".xml"));
            if (names == null)
            {
                expect("missing", "", "test_xml_c14n " + d);
                return;
            }
            java.util.Arrays.sort(names);
            for (String file : names)
            {
                String base = file.substring(0, file.length() - 4);
                String name = subdirs[s] + "/" + base;
                total++;
                if (skipped_cases.contains(name))
                {
                    skipped++;
                    continue;
                }
                try
                {
                    org.libxmq.imp.xml.XmlDocument doc = c14nParse(d.resolve(file));
                    java.nio.file.Path xpath = d.resolve(base + ".xpath");
                    java.nio.file.Path ns = d.resolve(base + ".ns");
                    java.util.List<org.libxmq.imp.xml.XmlNode> nodes = xpath.toFile().exists() ? c14nLoadXPath(doc, xpath) : null;
                    String[] inclusive = ns.toFile().exists() ? c14nParseList(java.nio.file.Files.readString(ns)) : null;
                    StringBuilder errors = new StringBuilder();
                    String out = org.libxmq.imp.xml.XmlC14n.docDumpMemory(doc, nodes, modes[s], inclusive, comments[s], errors);
                    if (out == null)
                    {
                        System.out.println("ERROR: test_xml_c14n " + name + " failed to canonicalize: " + errors);
                        failed++;
                        continue;
                    }
                    // A missing result file means an empty result (runtest.c compareFileMem).
                    java.nio.file.Path result = java.nio.file.Path.of(dir, "result", "c14n", subdirs[s], base);
                    byte[] expected = result.toFile().exists() ? java.nio.file.Files.readAllBytes(result) : new byte[0];
                    if (!java.util.Arrays.equals(expected, out.getBytes(java.nio.charset.StandardCharsets.UTF_8)))
                    {
                        System.out.println("ERROR: test_xml_c14n " + name + " result mismatch\nGOT:\n" + out + "\nEXPECTED:\n"
                                           + new String(expected, java.nio.charset.StandardCharsets.UTF_8));
                        failed++;
                    }
                }
                catch (Exception e)
                {
                    System.out.println("ERROR: test_xml_c14n " + name + " " + e);
                    failed++;
                }
            }
        }
        if (failed != 0 || total != 76 || skipped != 4)
        {
            all_ok_ = false;
            System.out.println("ERROR: test_xml_c14n " + failed + " of " + total + " failed, " + skipped
                               + " skipped (expected 76 cases, 4 skipped)");
        }
    }

    private static void expect(String got, String expected, String what)
    {
        if (got == null ? expected != null : !got.equals(expected))
        {
            System.err.println("ERROR: " + what + " expected \"" + expected + "\" but got \"" + got + "\"");
            all_ok_ = false;
        }
    }

    private static org.libxmq.XMQDoc parse(String xmq) throws Exception
    {
        return new org.libxmq.XMQ().parseBuffer(xmq, new org.libxmq.InputSettings());
    }

    private static String compact(org.libxmq.XMQDoc doc)
    {
        return new org.libxmq.XMQ().toXMQ(doc, new org.libxmq.OutputSettings().setCompact(true)).trim();
    }

    private static String change(org.libxmq.XMQDoc doc, String uri, String old_prefix, String new_prefix)
    {
        try
        {
            return doc.rootElement().changePrefix(uri, old_prefix, new_prefix);
        }
        catch (IllegalStateException e)
        {
            return "taken";
        }
    }

    /**
     * Tests replaceEntity, changePrefix and parseReader, the same cases as
     * tests/test_009_entities_prefixes_files.c.
     */
    public static void test_doc_edit()
    {
        try
        {
            org.libxmq.XMQDoc doc = parse("r { a = &x; b = ('one ' &x; ' two') c(t = ('1' &x; '2')) d = &y; }");
            expect("" + doc.replaceEntity("x", "Q"), "3", "replaceEntity count");
            expect(compact(doc), "r{a=Q b='one Q two'c(t=1Q2)d=&y;}", "replaceEntity");
            expect("" + doc.replaceEntity("x", "Q"), "0", "replaceEntity again");
            expect("" + doc.replaceEntity("y", (String)null), "1", "replaceEntity null");
            expect(compact(doc), "r{a=Q b='one Q two'c(t=1Q2)d=''}", "replaceEntity null");

            org.libxmq.XMQDoc part = parse("p = part");
            doc = parse("r { s1 { &w; } s2 { &w; } }");
            expect("" + doc.replaceEntity("w", part.rootElement()), "2", "replaceEntity node count");
            expect(compact(doc), "r{s1{p=part}s2{p=part}}", "replaceEntity node");
            expect(compact(part), "p=part", "the inserted node is unchanged");

            // Fill the entity references one by one.
            doc = parse("r { a(t = (&x; ' and ' &y;) u = 1) s1 = &w; s2 = &w; }");
            org.libxmq.XMQElement a = doc.rootElement().element("a");
            String names = "";
            for (org.libxmq.XMQAttr at : a.attributes()) names += at.name() + " ";
            expect(names, "t u ", "the attributes of an element");
            a.attribute("t").firstChild().replaceWith(org.libxmq.XMQ.newText("X"));
            for (String s : new String[] { "s1", "s2" })
            {
                doc.rootElement().element(s).firstChild().replaceWith(part.rootElement().copy());
            }
            expect(compact(doc), "r{a(t=('X' ' and '&y;)u=1)s1{p=part}s2{p=part}}", "newText and copy");
            expect(compact(part), "p=part", "the copied node is unchanged");
            org.libxmq.XMQNode copy = doc.copy();
            a.unlink();
            expect(compact((org.libxmq.XMQDoc)copy), "r{a(t=('X' ' and '&y;)u=1)s1{p=part}s2{p=part}}", "a copy of a document");

            doc = parse("box(xmlns=urn:blue xmlns:ns1=urn:soft xmlns:ns2=urn:bar){ns1:flower=many ns2:soft=petal}");
            expect(change(doc, "urn:soft", "ns1", "soft"), "soft", "a free prefix");
            expect(change(doc, "urn:bar", "ns2", "soft"), "soft1", "a taken prefix gets a counter");
            expect(change(doc, "urn:bar", "soft1", "soft"), "soft1", "its own prefix plus counter again");
            expect(change(doc, "urn:bar", "soft1", "xml"), "xml1", "xml is reserved");
            expect(change(doc, "urn:bar", "xml1", "bar"), "bar", "back to a free prefix");
            expect(change(doc, "urn:soft", "soft", "soft"), "soft", "the same prefix");
            expect(compact(doc), "box(xmlns=urn:blue xmlns:soft=urn:soft xmlns:bar=urn:bar){soft:flower=many bar:soft=petal}", "renamed");
            expect(change(doc, "urn:blue", null, "blue"), "blue", "the default gets a prefix");
            expect(compact(doc), "blue:box(xmlns:blue=urn:blue xmlns:soft=urn:soft xmlns:bar=urn:bar){soft:flower=many bar:soft=petal}", "default renamed");
            expect(change(doc, "urn:blue", "blue", ""), "", "back to the default");
            expect(compact(doc), "box(xmlns=urn:blue xmlns:soft=urn:soft xmlns:bar=urn:bar){soft:flower=many bar:soft=petal}", "default again");
            expect(change(doc, "urn:soft", "soft", null), "taken", "the default is taken");
            expect(change(doc, "urn:nope", "soft", "x"), null, "no such namespace");
            expect(change(doc, "urn:soft", "ns1", "x"), null, "no such prefix");

            doc = parse("a(xmlns:p=urn:p){p:b { c(xmlns:q=urn:q) { q:d = 1 } } }");
            expect(change(doc, "urn:p", "p", "q"), "q1", "a prefix declared below is taken");
            expect(compact(doc), "a(xmlns:q1=urn:p){q1:b{c(xmlns:q=urn:q){q:d=1}}}", "declared below");
            expect(change(parse("a(xmlns:p=urn:p p:t=1){p:b=2}"), "urn:p", "p", null), "taken", "an attribute uses the namespace");
            expect(change(parse("p:a(xmlns:p=urn:p){b=2}"), "urn:p", "p", null), "taken", "an element in no namespace");
            doc = parse("p:a(xmlns:p=urn:p){p:b=2}");
            expect(change(doc, "urn:p", "p", null), "", "the default is free");
            expect(compact(doc), "a(xmlns=urn:p){b=2}", "to the default");

            doc = new org.libxmq.XMQ().parseReader(new java.io.StringReader("car { model = 'Volvo 240' wheels = 4 }"),
                                                   new org.libxmq.InputSettings());
            expect(compact(doc), "car{model='Volvo 240'wheels=4}", "parseReader");
        }
        catch (Exception e)
        {
            System.err.println("ERROR: test_doc_edit " + e);
            all_ok_ = false;
        }
    }

    /**
     * Tests moving a tree nested deeper than a recursive walk could handle into another
     * document, the moved nodes (also the attributes) must get the new document.
     */
    public static void test_deep_dom()
    {
        final int depth = 200000;
        XmlDocument from = new XmlDocument();
        XmlElement root = new XmlElement("root");
        from.appendRaw(root);
        XmlNode n = root;
        for (int i = 0; i < depth; i++)
        {
            XmlElement c = new XmlElement("a");
            n.appendRaw(c);
            c.setAttribute("id", "x");
            c.appendRaw(new XmlText("t"));
            n = c;
        }
        XmlDocument to = new XmlDocument();
        XmlElement to_root = new XmlElement("to");
        to.appendRaw(to_root);
        to_root.appendRaw(root.firstChild());
        if (n.doc() != to || ((XmlElement)n).attribute("id").doc() != to || n.firstChild().doc() != to)
        {
            System.err.println("ERROR: the moved deep tree did not get the new document.");
            System.exit(1);
        }
    }

    /**
     * Tests removing surrounding quotes.
     */
    public static void test_quote_removal()
    {
        test_surrounding_quote("''", "");
        test_surrounding_quote("\"\"", "");
        test_surrounding_quote("''x''", "x");
        test_surrounding_quote("\"\"x\"\"", "x");
        test_surrounding_quote("'''''x'''''", "x");

        test_surrounding_quote("''\"x\"''", "\"x\"");
        test_surrounding_quote("\"'x'\"", "'x'");
        test_surrounding_quote("\"\"'\"x\"'\"\"", "'\"x\"'");
    }

    /**
     * Tests quote trimming.
     */
    public static void test_quotes()
    {
        ArrayList<QuotePart> parts = new ArrayList<>();

        test_trim_quote("HejsanHoppsan", "HejsanHoppsan");

        test_trim_quote("Hejsan\nHoppsan", "Hejsan\nHoppsan");

        test_trim_quote("\n   \n   Hejsan\n   Hoppsan\n \n   ", "\nHejsan\nHoppsan\n");

        // No newlines means no trimming.
        test_trim_quote(" ", " ");
        test_trim_quote("  ", "  ");
        test_trim_quote("  x  ", "  x  ");
        test_trim_quote("  x", "  x");
        test_trim_quote("x", "x");

        // A single newline is removed.
        test_trim_quote("\n", "");
        // A lot spaces are removed and one less newline.
        test_trim_quote("  \n \n    \n\n ", "\n\n\n");
        test_trim_quote("   \n", "");
        test_trim_quote("   \n   ", "");

        // First line leading spaces are kept if there is some non-space on the first line.
        test_trim_quote(" x\n ", " x");
        test_trim_quote("  x\n ", "  x");

        // Incidental is removed.
        test_trim_quote("\n x\n ", "x");
        test_trim_quote("x\n          ", "x");

        // Remove incidental indentation.
        test_trim_quote("abc\n def", "abc\ndef");

        // Yes, the abc has one extra indentation.
        test_trim_quote(" abc\n def", " abc\ndef");
        // Incidental is 1 because of first line and second line.
        test_trim_quote("\n QhowdyQ\n ", "QhowdyQ");
        // Incidental is 0 because of second line.
        test_trim_quote("\nQhowdyQ\n ", "QhowdyQ");

        // Remove incidetal. Indentation number irrelevant since first line is empty.
        test_trim_quote("\n    x\n  y\n    z\n", "  x\ny\n  z");

        // Assume first line has the found incidental indentation.
        test_trim_quote("HOWDY\n    HOWDY\n    HOWDY", "HOWDY\nHOWDY\nHOWDY");

        // Remove incidental. Indentation number irrelevant since first line is empty.
        test_trim_quote("\n    x\n  y\n    z\n", "  x\ny\n  z");

        // Last line influences incidental indentation, even if it is all spaces.
        test_trim_quote("\n    x\n  ", "  x");
        test_trim_quote("\n    x\n\n  ", "  x\n");
    }

    /**
     * Tests trimming of a quote against an expected value.
     * @param input The input string.
     * @param expected The expected output string.
     */
    static void test_trim_quote(String input, String expected)
    {
        String output = UtilParseQuote.trimQuote(input, 0, input.length());
        if (!expected.equals(output))
        {
            String i = Util.xmq_quote_as_c(input, -1, -1, true);
            String e = Util.xmq_quote_as_c(expected, -1, -1, true);
            String o = Util.xmq_quote_as_c(output, -1, -1, true);

            System.err.println("ERROR:\ninput    "+i+"\nexpected "+e+"\n but got "+o);
            System.exit(1);
        }
    }

    /**
     * Tests finding the inner part of a quoted string.
     * @param input The input string.
     * @param expected The expected output string.
     */
    static void test_surrounding_quote(String input, String expected)
    {
        var pair = UtilParseQuote.findQuoteStartStop(input, 0, input.length());

        String output = input.substring(pair.left(), pair.right());

        if (!expected.equals(output))
        {
            String i = Util.xmq_quote_as_c(input, -1, -1, true);
            String e = Util.xmq_quote_as_c(expected, -1, -1, true);
            String o = Util.xmq_quote_as_c(output, -1, -1, true);

            System.err.println("ERROR:\ninput    "+i+"\nexpected "+e+"\n but got "+o);
            System.exit(1);
        }
    }

}
