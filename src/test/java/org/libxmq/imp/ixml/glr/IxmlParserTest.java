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

    /** Characters of a repetition get a single node in the forest, the result must not show it. */
    @Test public void runs()
    {
        assertEquals("<s>abcde</s>", parse("s = ['a'-'z']*.", "abcde"));
        assertEquals("<s><n>abc</n><n>de</n></s>", parse("s = n++-' '. n = ['a'-'z']+.", "abc de"));
        assertEquals("<s>a</s>", parse("s = 'a', -['b'-'z']*.", "abcde"));
        assertEquals("<s>aåäöb</s>", parse("s = ['a'; 'b'; 'å'; 'ä'; 'ö']+.", "aåäöb"));
        // A rule for each character, visible, hidden, renamed, or with something else in it.
        assertEquals("<s><c>a</c><c>b</c><c>c</c></s>", parse("s = c*. c = ['a'-'z'].", "abc"));
        assertEquals("<s>abcd</s>", parse("s = c*. -c = ['a'-'z'].", "abcd"));
        assertEquals("<s><d>a</d><d>b</d><d>c</d></s>", parse("s = c>d*. c = ['a'-'z'].", "abc"));
        assertEquals("<s x=\"abc-d\"/>", parse("s = x. @x = (c | esc)*. c = ['a'-'z']. esc = -'\\', ['-'].", "abc\\-d"));
        assertEquals("<s>a.b.c.</s>", parse("s = (['a'-'z'], +'.')*.", "abc"));
        assertTrue(parse("s = c*. @c = ['a'-'z'].", "abc").contains("D02"));
        // The rounds are inside each other when the rule is an element.
        assertEquals("<s><s><s><s>a</s>b</s>c</s>d</s>", parse("s = s, ['a'-'z'] | ['a'-'z'].", "abcd"));
        assertEquals("<r>abcd</r>", parse("r = s. -s = s, ['a'-'z'] | ['a'-'z'].", "abcd"));
        // What ends a run: a string that starts like the characters, a not, the end, an error.
        assertEquals("<s>xx<e>end</e></s>", parse("s = ['a'-'z']*, e. e = 'end'.", "xxend"));
        assertEquals("<s><n>abc</n>1</s>", parse("s = n, ['0'-'9']. n = ['a'-'c']+, !['a'-'c'].", "abc1"));
        assertTrue(error("s = ['a'-'z']*.", "abcd1").contains("syntax error"));
        // A cost for each round.
        assertEquals("<s><b>xxxx</b></s>", parse("s = a | b. a = c*. c =< 'x'. b =<<< 'x'*.", "xxxx"));
        assertEquals("<s><a><c>x</c><c>x</c></a></s>", parse("s = a | b. a = c*. c =< 'x'. b =<<< 'x'*.", "xx"));
    }

    private static final String AMBIGUOUS = " xmlns:ixml=\"http://invisiblexml.org/NS\" ixml:state=\"ambiguous\"";

    @Test public void conflicts()
    {
        String comment = "s = -'<!--', (!'-->', ~[])*, -'-->'.";
        assertEquals("<s>a - b -- c</s>", parse(comment, "<!--a - b -- c-->"));
        assertTrue(error(comment, "<!--a-->b-->").startsWith("ixml:1:9: syntax error"));
        // Palindromes need all readings until the end.
        assertEquals("<s>a<s>b<s>c</s>b</s>a</s>", parse("s = 'a', s, 'a' | 'b', s, 'b' | 'c'.", "abcba"));
        assertEquals("<s>a<s>a<s/>a</s>a</s>", parse("s = 'a', s, 'a' | .", "aaaa"));
        // Only one reading of an earlier part fits.
        assertEquals("<s><b>xx</b>2</s>", parse("s = a, '1' | b, '2'. a = 'x'+. b = 'x'+.", "xx2"));
    }

    @Test public void ambiguous()
    {
        assertEquals("<s" + AMBIGUOUS + "><a>x</a></s>", parse("s = a | b. a = 'x'. b = 'x'.", "x"));
        assertTrue(parse("s = s, s | 'a'.", "aaa").startsWith("<s" + AMBIGUOUS + ">"));
        assertEquals("<s><s>a</s><s>a</s></s>", parse("s = s, s | 'a'.", "aa"));
        assertEquals("<s" + AMBIGUOUS + ">a</s>", parse("s = 'a'*, 'a'*.", "a"));
    }

    @Test public void emptyRulesAndLoops()
    {
        // Rules that end over an edge that is added later (hidden left and right recursion).
        assertEquals("<s>a<s>a<s>a<e/></s><e/></s><e/></s>".replace("<s>a<e/></s>", "<s>a<s/><e/></s>"),
                     parse("s = 'a', s, e | . e = .", "aaa"));
        assertEquals("<s>xaa</s>", parse("s = t. -t = e, t, 'a' | 'x'. -e = .", "xaa"));
        // Loops, D127.
        assertEquals("<s" + AMBIGUOUS + ">a</s>", parse("s = s | 'a'.", "a"));
        assertEquals("<s" + AMBIGUOUS + ">a</s>", parse("s = !'x', s | 'a'.", "a"));
        assertEquals("<s>x</s>", parse("s = a | 'x'. a = a | 'y'.", "x"));
        assertEquals("<s><a>x</a>cc</s>", parse("s = a, !'cd', 'c', 'c'. a = a, !'cc' | 'x'.", "xcc"));
        assertTrue(error("s = a, !'cc', 'c', 'c'. a = a, !'cd' | 'x'.", "xcc").startsWith("ixml:1:2: syntax error"));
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

    private static final String NS = " xmlns:ixml=\"http://invisiblexml.org/NS\" ixml:state=\"ambiguous\"";
    private static final String XMQ_NS = " xmlns:xmq=\"https://libxmq.org/ns\"";

    /** The element of an alternative without a name. */
    private static String unnamed(int position, String content)
    {
        return "<xmq:_ xmq:alternative=\"\" xmq:hidden=\"\" xmq:position=\"" + position + "\">" + content + "</xmq:_>";
    }

    private static String all(String grammar, String input)
    {
        return text(IxmlParser.compile(grammar, true).parseInputOrFailure(input, false));
    }

    /** Nots after each other are checked together. */
    @Test public void severalNots()
    {
        String g = "s = (k | n), 'z'?. k = 'if' | 'in'. n = !'if', !'in', +'!', !['0'-'9'; 'z'], ['a'-'y'; '0'-'9']+.";
        assertEquals("<s><k>if</k></s>", parse(g, "if"));
        assertEquals("<s><n>!id</n>z</s>", parse(g, "idz"));
        assertEquals("<s><n>!i</n></s>", parse(g, "i"));
        assertTrue(error(g, "1a").contains("syntax error"));
        assertTrue(error(g, "ink").contains("syntax error"));
    }

    @Test public void costs()
    {
        String words = " a =< 'x'. b = 'x'.";
        assertEquals("<s><b>x</b></s>", parse("s = a | b." + words, "x"));
        // The cost is that of everything inside.
        assertEquals("<s><b>x</b><b>x</b></s>", parse("s = b, b | a, b | a, a." + words, "xx"));
        assertEquals("<s><c><b>x</b></c></s>", parse("s = d | c. c = b. d = a." + words, "x"));
        // A tie keeps the alternatives, but only the best ones.
        assertEquals("<s xmlns:xmq=\"https://libxmq.org/ns\"" + NS.replace(" ixml:state", " xmq:ambiguous=\"\" ixml:state")
                     + "><b xmq:alternative=\"\">x</b><c xmq:alternative=\"\">x</c></s>",
                     parse("s = a | b | c. c = 'x'." + words, "x"));
        // A loop that costs something is never the best tree, one that costs nothing is ambiguous.
        assertEquals("<b><c>z</c></b>", parse("b =< c. c = 'z' | b.", "z"));
        assertTrue(parse("s = b | 'y'. b = c. c = 'z' | b. q =< 'q'.", "z").contains("ixml:state=\"ambiguous\""));
    }

    @Test public void priorities()
    {
        assertEquals("<s><b>x</b></s>", parse("s = a | {[xmq prefer]} b. a = 'x'. b =<< 'x'.", "x"));
        assertEquals("<s><b>x</b></s>", parse("s = {[xmq avoid]} a | b. a = 'x'. b = 'x'.", "x"));
        assertEquals("<s><b>x</b></s>", parse("s = ({[xmq prio -2]} a | {[xmq\tprio -1 ]} b), 'y'?. a = 'x'. b = 'x'.", "x"));
        // It does not choose between two ways to split the input.
        assertTrue(parse("s = ({[xmq prefer]} a | b)*. a = 'xx'. b = 'x'+.", "xx").contains("xmq:ambiguous"));
        for (String wrong : new String[] { "s = 'a', {[xmq prefer]} 'b'.", "s = {[xmq prefer]} {[xmq avoid]} 'b'.",
                                           "s = {[xmq better]} 'b'.", "s = {[xmq prio 1234567890]} 'b'.",
                                           "s =* {[xmq prefer]} 'b' | 'b'.", "{[xmq prefer]} s = 'b'." })
        {
            assertThrows(wrong, IllegalArgumentException.class, () -> IxmlParser.compile(wrong));
        }
        // Other pragmas and nested ones are comments.
        assertEquals("<s>b</s>", parse("s = {[xmqs prefer]} { {[xmq prefer]} } 'b' {[nineml priority 2]}.", "b"));
        // The LL(*) parsers can not choose, so they refuse.
        assertThrows(IllegalArgumentException.class, () -> org.libxmq.imp.ixml.IXMLGrammar.parse("s = {[xmq prefer]} 'b'."));
    }

    @Test public void controlledAmbiguity()
    {
        // Hidden rules are marked, an alternative that is not a single rule is xmq:_.
        assertEquals("<s" + XMQ_NS + "><i xmq:ambiguous=\"\" xmq:hidden=\"\"><a xmq:alternative=\"\">xy</a>" + unnamed(2, "<b>x</b><c>y</c>")
                     + "<d xmq:alternative=\"\" xmq:hidden=\"\">xy</d></i>z</s>",
                     parse("s = i, 'z'. -i =* a | b, c | d. a =<<< 'xy'. b = 'x'. c = 'y'. -d = 'xy'.", "xyz"));
        // One alternative is not an ambiguity.
        assertEquals("<s><i><a>x</a></i></s>", parse("s = i. i =* a | 'y'. a = 'x'.", "x"));
        // It costs as much as its cheapest alternative.
        assertEquals("<s><c>x</c></s>", parse("s = i | c. i =* a | b. a =<< 'x'. b =<<< 'x'. c =< 'x'.", "x"));
        assertTrue(parse("s = i | c. i =* a | b. a =<< 'x'. b =<<< 'x'. c =<<< 'x'.", "x").startsWith("<s" + XMQ_NS + "><i xmq:ambiguous"));
        // Two ways to split the input for an alternative is an ordinary ambiguity, unless the costs decide.
        assertTrue(parse("s =* x, x. x = 'a'*.", "a").startsWith("<s" + NS + "><x"));
        assertEquals("<s" + XMQ_NS + " xmq:ambiguous=\"\">" + unnamed(1, "<x/><y>a</y>") + unnamed(2, "a") + "</s>",
                     parse("s =* x, y | 'a'. x = | c. y = 'a'?. c =< 'a'.", "a"));
        assertEquals("dynamic error: a rule with =* is ambiguous inside an attribute",
                     error("s = @k. k = i. -i =* a | b. a = 'x'. b = 'x'.", "x"));
    }

    @Test public void allParses()
    {
        // The five ways to split it, as two at the top and three with one inside.
        String c = "<s>c<s/><s/></s>";
        String two = " xmq:ambiguous=\"\">" + unnamed(1, "c<s/>" + c) + unnamed(1, "c" + c + "<s/>") + "</s>";
        assertEquals("<s" + XMQ_NS + NS.replace(" ixml:state", " xmq:ambiguous=\"\" ixml:state") + ">" + unnamed(1, "c<s/><s" + two)
                     + unnamed(1, "c" + c + c) + unnamed(1, "c<s" + two + "<s/>") + "</s>",
                     all("s = 'c', s, s | .", "ccc"));
        // A rule is never inside itself over the same input.
        String ab = "<a xmq:alternative=\"\">x</a><b xmq:alternative=\"\">x</b>";
        assertEquals("<s" + XMQ_NS + NS + "><i xmq:ambiguous=\"\"><i xmq:ambiguous=\"\" xmq:alternative=\"\">" + ab + "</i>" + ab + "</i></s>",
                     all("s = i. i = i | a | b. a = 'x'. b = 'x'.", "x"));
        assertEquals("<s>x</s>", all("s = 'x'.", "x"));
    }

    /** The lines about what was expected in the error of a rejected input. */
    private static String expected(String grammar, String input)
    {
        String e = error(grammar, input);
        int i = e.indexOf("\nexpected ");
        return i < 0 ? "" : e.substring(i + 1);
    }

    @Test public void expectedSymbols()
    {
        assertEquals("expected s: 'bc'", expected("s = 'abc'.", "ax"));
        assertEquals("expected s: 'c'\nexpected t: ['a'-'b']\nexpected end of input", expected("s = t*, 'c'?. t = ['a'-'b'].", "ax"));
        // The end of the input is rejected.
        assertEquals("expected s: 'c'\nexpected t: ['a'-'b']", expected("s = t*, 'c'. t = ['a'-'b'].", "a"));
        // Several stacks, a and b.
        assertEquals("expected a: 'y' or 'z'\nexpected b: 'w'", expected("s = a | b. a = 'x', ('y' | 'z'). b = 'x', 'w'.", "xq"));
        // The repetitions of s and t are one rule in the tables, the stack tells which of them it is.
        String same = "s = 'q', ['0'-'9']*, 'a' | t. t = 'r', ['0'-'9']*, 'b'.";
        assertEquals("expected s: 'a' or ['0'-'9']", expected(same, "q1x"));
        assertEquals("expected t: 'b' or ['0'-'9']", expected(same, "r1x"));
        // An insertion is not in the input.
        assertEquals("expected s: 'a'", expected("s = +'i', 'a'.", "x"));
        // Without the character that the not refuses, b could come.
        assertEquals("expected s: 'b'", expected("s = 'a', !'x', 'b'.", "ax"));
        // A dynamic error is not about what was read.
        assertEquals("", expected("s = @a, @a. a = 'x'.", "xx"));
    }

    @Test public void utf8()
    {
        byte[] b = "aå€𝄞".getBytes(java.nio.charset.StandardCharsets.UTF_8);
        int i = 0;
        int[] expected = { 'a', 0xe5, 0x20ac, 0x1d11e };
        for (int k = 0; k < expected.length; k++)
        {
            int d = Utf8.decode(b, i, b.length);
            assertEquals(expected[k], Utf8.codepoint(d));
            assertEquals(k + 1, Utf8.length(d));
            i += Utf8.length(d);
        }
        // Overlong, a surrogate, truncated and a stray continuation.
        for (int[] bad : new int[][] { { 0xc0, 0x80 }, { 0xed, 0xa0, 0x80 }, { 0xe2, 0x82 }, { 0x80 } })
        {
            byte[] bytes = new byte[bad.length];
            for (int k = 0; k < bad.length; k++) bytes[k] = (byte)bad[k];
            assertEquals(-1, Utf8.decode(bytes, 0, bytes.length));
        }
    }

    @Test public void slicesAndInvalidUtf8()
    {
        IxmlParser p = IxmlParser.compile("name = -'Hej ', [L]+, '!'.");
        byte[] lines = "Hej aaa!\nHej Hå!\nHej 𝄞!".getBytes(java.nio.charset.StandardCharsets.UTF_8);
        assertEquals("aaa!", p.parseInputOrFailure(lines, 0, 8, false).rootElement().textContent());
        assertEquals("Hå!", p.parseInputOrFailure(lines, 9, 17, false).rootElement().textContent());
        // Not a letter.
        assertEquals("5", p.parseInputOrFailure(lines, 18, lines.length, false).rootElement().element("pos").textContent());
        byte[] bad = { 'H', 'e', 'j', ' ', 'q', (byte)0xc3, '(', '!' };
        XmlDocument d = p.parseInputOrFailure(bad, 0, bad.length, false);
        assertEquals("ixml:1:6: invalid UTF-8: 0xC3", d.rootElement().element("info").textContent());
        assertNull(p.parseInputOrFailure(bad, 0, bad.length, true).rootElement());
    }
}
