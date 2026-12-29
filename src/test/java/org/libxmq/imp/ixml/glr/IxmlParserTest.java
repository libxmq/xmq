/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import static org.junit.Assert.*;

import java.nio.charset.StandardCharsets;
import java.util.stream.IntStream;

import org.junit.Test;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlSave;

public class IxmlParserTest
{
    private static String text(XmlDocument d)
    {
        return XmlSave.docDump(d, "utf-8", false, false).replaceFirst("^<\\?xml[^>]*\\?>\\s*", "").strip();
    }

    private static String parse(String grammar, String input)
    {
        return text(IxmlParser.compile(grammar).parseInputOrFailure(input, false));
    }

    /** The info of the failure document. */
    private static String error(String grammar, String input)
    {
        XmlDocument d = IxmlParser.compile(grammar).parseInputOrFailure(input, false);
        assertTrue(IxmlFailure.isFailure(d));
        return d.rootElement().element("info").textContent();
    }

    @Test public void marksRenamesAndInsertions()
    {
        assertEquals("<s d=\"2&lt;\"><b>1</b>q<e>3</e></s>",
                     parse("s = a>b, @c>d, +'q', -'z', ^e. a = '1'. c = '2', +'<'. -e = '3'.", "12z3"));
        // Inside an attribute all marks but hidden characters are ignored.
        assertEquals("<s a=\"13\"/>", parse("s = @a. a = b, @c, -'2', ^d. b = '1'. c = . d = '3'.", "123"));
        assertEquals("<s><å>å</å>😀</s>", parse("s = å, ~['a'-'z']. å = 'å'.", "å😀"));
        assertEquals("<s xmlns:ixml=\"http://invisiblexml.org/NS\" ixml:state=\"version-mismatch\">x</s>",
                     parse("ixml version '2.0'. s = 'x'.", "x"));
    }

    @Test public void dynamicErrors()
    {
        assertTrue(error("s = @a, @a. a = 'x'.", "xx").startsWith("dynamic error D02:"));
        assertTrue(error("ª = 'x'.", "x").startsWith("dynamic error D03:"));
        assertTrue(error("s = +#1, 'x'.", "x").startsWith("dynamic error D04:"));
        assertTrue(error("@s = 'x'.", "x").startsWith("dynamic error D05:"));
        assertTrue(error("-s = 'y', a. a = 'x'.", "yx").startsWith("dynamic error D06:"));
        assertTrue(error("-s = a, a. a = 'x'.", "xx").startsWith("dynamic error D06:"));
        assertTrue(error("-s = -'x'.", "x").startsWith("dynamic error D06:"));
        assertTrue(error("s = @a. a>xmlns = 'x'.", "x").startsWith("dynamic error D07:"));
    }

    @Test public void rejected()
    {
        assertTrue(error("s = 'a', #a, 'å', 'b'.", "a\nåc").startsWith("ixml:2:2: syntax error"));
        byte[] bad = { 'a', (byte)0xc3, '(' };
        IxmlParser p = IxmlParser.compile("s = ~[]*.");
        assertEquals("ixml:1:2: invalid UTF-8: 0xC3",
                     p.parseInputOrFailure(bad, 0, bad.length, false).rootElement().element("info").textContent());
        assertNull(p.parseInputOrFailure(bad, 0, bad.length, true).rootElement());
        // Also when the syntax error comes first.
        p = IxmlParser.compile("s = 'b'.");
        assertEquals("ixml:1:2: invalid UTF-8: 0xC3",
                     p.parseInputOrFailure(bad, 0, bad.length, false).rootElement().element("info").textContent());
    }

    @Test public void nots()
    {
        String text = "s = (!'åb', ['a'-'z'; 'å'])*.";
        assertEquals("<s>a--&gt;b</s>", parse("s = 'a', !'--b', ~[]*.", "a-->b"));
        assertTrue(error("s = 'a', !'--b', ~[]*.", "a--b").startsWith("ixml:1:2: syntax error"));
        // The forbidden characters are cut by the end of the input.
        assertEquals("<s>a--</s>", parse("s = 'a', !'--b', ~[]*.", "a--"));
        assertEquals("<s>xåxåab</s>", parse(text, "xåxåab"));
        assertTrue(error(text, "xåxåba").startsWith("ixml:1:4: syntax error"));
        // A rule after the not, each of its alternatives is forbidden.
        String keyword = "s = !kw, ['a'-'z'; '1']+. kw = 'if', ['0'-'9'] | 'else'.";
        assertTrue(error(keyword, "if1").startsWith("ixml:1:1: syntax error"));
        assertEquals("<s>ifx</s>", parse(keyword, "ifx"));
        // Nothing may follow.
        assertEquals("<s>a</s>", parse("s = 'a', !~[], 'b'?.", "a"));
        // The input ends in the middle of the buffer.
        byte[] buf = "a--b".getBytes(StandardCharsets.UTF_8);
        assertEquals("<s>a--</s>", text(IxmlParser.compile("s = 'a', !'--b', ~[]*.").parseInputOrFailure(buf, 0, 3, false)));
    }

    @Test public void onlyAPartOfTheBuffer()
    {
        byte[] buf = "xxabxx".getBytes(StandardCharsets.UTF_8);
        assertEquals("<s>ab</s>", text(IxmlParser.compile("s = 'a', 'b'.").parseInputOrFailure(buf, 2, 4, false)));
    }

    @Test public void deepTrees()
    {
        int n = 200000;
        String input = "(".repeat(n) + "x" + ")".repeat(n);
        assertEquals("<s>" + input + "</s>", parse("s = h. -h = '(', h, ')' | 'x'.", input));
        assertTrue(error("s = '(', s, ')' | 'x'.", input).startsWith("dynamic error: nesting is too deep"));
    }

    @Test public void severalThreadsShareAGrammar()
    {
        IxmlParser p = IxmlParser.compile("s = w++-' '. w = ['a'-'z']+.");
        IntStream.range(0, 2000).parallel().forEach(i ->
        {
            String w = "abc".substring(i % 3);
            assertEquals("<s><w>" + w + "</w><w>x</w></s>", text(p.parseInputOrFailure(w + " x", false)));
        });
    }
}
