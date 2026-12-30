/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

package org.libxmq;

import org.libxmq.imp.ixml.glr.IxmlFailure;
import org.libxmq.imp.ixml.glr.IxmlParser;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;

/**
   A compiled ixml grammar, used to parse many inputs, see XMQ.compileIXML and
   XMQ.parseBufferWithIXML. Like an XMQDoc parsed with XMQ_CONTENT_IXML in xmq.h.
   Any ixml grammar can be used. Several threads can parse with it at the same time.
*/
public final class IXML
{
    private final String source;
    private final IxmlParser parser;

    private IXML(String source, IxmlParser parser)
    {
        this.source = source;
        this.parser = parser;
    }

    /**
       Compile an ixml grammar.
       @param grammar The ixml grammar source.
       @return The compiled grammar.
       @throws ParseException if the grammar has a syntax error.
     */
    public static IXML compile(String grammar) throws ParseException
    {
        try
        {
            return new IXML(grammar, IxmlParser.compile(grammar));
        }
        catch (IllegalArgumentException e)
        {
            throw error(e.getMessage(), "grammar");
        }
    }

    /**
       The ixml grammar source.
       @return The source.
     */
    public String source()
    {
        return source;
    }

    /**
       Parse an input with the grammar.
       @param input The input to parse.
       @return The parse tree.
       @throws ParseException if the input is rejected by the grammar.
     */
    public XMQDoc parse(String input) throws ParseException
    {
        return result(parser.parseInputOrFailure(input, false));
    }

    /**
       Parse an UTF-8 input with the grammar. The code points are decoded directly from
       the bytes, the input is not copied into a String.
       @param input The input to parse, UTF-8.
       @return The parse tree.
       @throws ParseException if the input is rejected by the grammar, or is not valid UTF-8.
     */
    public XMQDoc parse(byte[] input) throws ParseException
    {
        return parse(input, 0, input.length);
    }

    /**
       Parse an UTF-8 input with the grammar, the bytes start to stop of the buffer.
       @param buf The buffer with the input, UTF-8.
       @param start The first byte of the input.
       @param stop The end of the input, exclusive.
       @return The parse tree.
       @throws ParseException if the input is rejected by the grammar, or is not valid UTF-8.
     */
    public XMQDoc parse(byte[] buf, int start, int stop) throws ParseException
    {
        return result(parser.parseInputOrFailure(buf, start, stop, false));
    }

    private static XmlDocument result(XmlDocument d) throws ParseException
    {
        if (!IxmlFailure.isFailure(d)) return d;
        XmlElement info = d.rootElement().element("info");
        throw error(info != null ? info.textContent() : "syntax error", "input");
    }

    private static ParseException error(String message, String source)
    {
        return new ParseException(ParseErrorCode.XMQ_ERROR_IXML_SYNTAX_ERROR, message, 0, 0, source, message, 0);
    }
}
