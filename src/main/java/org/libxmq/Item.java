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

import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31Query;

/**
 * An item of a {@link Sequence}, the result of an XPath 3.1 expression: a node, an atomic value (a string, number,
 * date...), a map, an array or a function.
 */
public final class Item
{
    /** What an item is, like XMQItemKind in the C api. */
    public enum Kind
    {
        /** A node: an element, attribute, text, document... */
        NODE,
        /** An atomic value, see type(). */
        ATOMIC,
        /** A map. */
        MAP,
        /** An array. */
        ARRAY,
        /** A function that is not a map or an array. */
        FUNCTION
    }

    private final XPath31Query.Item item_;

    /** An item of a result. */
    Item(XPath31Query.Item item)
    {
        item_ = item;
    }

    /**
       What the item is, like xmqSequenceKind.
       @return The kind.
    */
    public Kind kind()
    {
        return switch (item_.type)
        {
        case "map(*)" -> Kind.MAP;
        case "array(*)" -> Kind.ARRAY;
        case "function(*)" -> Kind.FUNCTION;
        default -> item_.node != null ? Kind.NODE : Kind.ATOMIC;
        };
    }

    /**
       The type of the item, like xmqSequenceType.
       @return The type, eg xs:string, xs:integer, xs:date, node(), map(*), array(*) or function(*).
    */
    public String type()
    {
        return item_.type;
    }

    /**
       The node of the item, like xmqSequenceNode. For a map or an array it is an element, in the form that
       xmq gives json: map{'a':1} is the element _ with the child a.
       @return The node, or null for an atomic value, a function, and a map or array with a function in it.
    */
    public XMQNode node()
    {
        return item_.node;
    }

    /**
       The string of the item, like xmqSequenceString: an atomic value as a string, the text in a node, or a
       text that shows the name of a function.
       @return The string, or null for a map or an array, use node().
    */
    public String string()
    {
        if (item_.string != null || kind() != Kind.NODE) return item_.string;
        String s = XmlDomApi.nodeStringValue(item_.node);
        return s != null ? s : "";
    }

    /**
       Get the item as an integer, like xmqSequenceLong. The string of the atomic value or the node must be a
       decimal integer, with any whitespace around it.
       @return The integer.
       @throws DecodingException if it is not an integer, or does not fit in a long.
    */
    public long asLong() throws DecodingException
    {
        String s = lexical("long");
        if (!s.matches("[+-]?[0-9]+")) throw new DecodingException("long", null, s);
        try
        {
            return Long.parseLong(s);
        }
        catch (NumberFormatException e)
        {
            throw new DecodingException("long", null, s);
        }
    }

    /**
       Get the item as a double, written as an xs:double, eg 1.5, 1e3, INF or NaN, like xmqSequenceDouble.
       @return The double.
       @throws DecodingException if it is not a double.
    */
    public double asDouble() throws DecodingException
    {
        String s = lexical("double");
        switch (s)
        {
        case "NaN": return Double.NaN;
        case "INF": case "+INF": return Double.POSITIVE_INFINITY;
        case "-INF": return Double.NEGATIVE_INFINITY;
        default: break;
        }
        // Java reads also 1.5f and hexadecimal numbers.
        if (!s.matches("[+-]?([0-9]+(\\.[0-9]*)?|\\.[0-9]+)([eE][+-]?[0-9]+)?")) throw new DecodingException("double", null, s);
        return Double.parseDouble(s);
    }

    /**
       Get the item as a boolean, written as an xs:boolean: true, false, 1 or 0, like xmqSequenceBool.
       @return The boolean.
       @throws DecodingException if it is not a boolean.
    */
    public boolean asBoolean() throws DecodingException
    {
        String s = lexical("boolean");
        if (s.equals("true") || s.equals("1")) return true;
        if (s.equals("false") || s.equals("0")) return false;
        throw new DecodingException("boolean", null, s);
    }

    /** The string of a node or an atomic value without the whitespace around it (select3_lexical). */
    private String lexical(String type) throws DecodingException
    {
        Kind k = kind();
        if (k != Kind.NODE && k != Kind.ATOMIC) throw new DecodingException(type, null, item_.type);
        String s = string();
        int start = 0, stop = s.length();
        while (start < stop && isSpace(s.charAt(start))) start++;
        while (stop > start && isSpace(s.charAt(stop - 1))) stop--;
        return s.substring(start, stop);
    }

    private static boolean isSpace(char c)
    {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n';
    }
}
