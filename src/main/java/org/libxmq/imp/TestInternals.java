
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
