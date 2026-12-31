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

import java.util.ArrayList;
import java.util.Collections;
import java.util.Iterator;
import java.util.List;

import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Query;

/**
 * The result of an XPath 3.1 expression, returned by {@link Query#select3(String)}: any number of items, which can
 * be nodes, atomic values (strings, numbers, dates...), maps, arrays and functions. Like XMQSequence in the C api.
 *
 * <pre>
 * for (Item price : query.select3("sort(//price ! xs:decimal(.))"))
 * {
 *     System.out.println(price.type() + " " + price.asDouble());
 * }
 * </pre>
 *
 * The nodes of the document belong to the document, which must not be changed while the sequence is used.
 */
public final class Sequence implements Iterable<Item>
{
    private final XPath31Query.Result result_;
    private final List<Item> items_;

    /** The sequence of a result. */
    Sequence(XPath31Query.Result result)
    {
        result_ = result;
        List<Item> items = new ArrayList<>(result.items.size());
        for (XPath31Query.Item i : result.items) items.add(new Item(i));
        items_ = Collections.unmodifiableList(items);
    }

    /**
       The number of items, like xmqSequenceCount.
       @return The number of items.
    */
    public int count()
    {
        return items_.size();
    }

    /**
       Get an item by its position.
       @param index The position, 0 is the first item.
       @return The item.
       @throws IndexOutOfBoundsException if index is negative or not less than count().
    */
    public Item at(int index)
    {
        return items_.get(index);
    }

    /**
       Is the sequence empty?
       @return True if there are no items.
    */
    public boolean isEmpty()
    {
        return items_.isEmpty();
    }

    /**
       The items as an unmodifiable list.
       @return The items in order.
    */
    public List<Item> items()
    {
        return items_;
    }

    /**
       Iterate over the items, from the first one. The iterator cannot remove items.
       @return A new iterator.
    */
    @Override
    public Iterator<Item> iterator()
    {
        return items_.iterator();
    }

    /**
       Copy the items into a new document, like the command :select3 and xmqSequenceToDoc: an attribute becomes an
       element, a map or an array the element of Item.node(), and atomic values next to each other one text,
       separated by spaces. A node inside another selected node, which comes later in the sequence, is only
       copied once.
       @return The document, which is independent of the sequence.
       @throws BadXPathException if there is a function in the sequence.
    */
    public XMQDoc toDoc() throws BadXPathException
    {
        if (result_.elementError != null) throw XPath3.error(result_.elementError, "");
        for (Item i : items_)
        {
            if (i.kind() == Item.Kind.FUNCTION)
            {
                throw new BadXPathException("XPath error : SENR0001 a function cannot be put in a document", "SENR0001");
            }
        }
        return XPath31Query.toDocument(result_.items);
    }
}
