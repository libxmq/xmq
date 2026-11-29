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

import java.util.Collections;
import java.util.Iterator;
import java.util.List;
import java.util.NoSuchElementException;

import org.libxmq.imp.xml.XmlNode;

/**
 * The nodes selected by an xpath, returned by {@link Query#select(String)}. Like
 * XMQSelection in the C api: the xpath is evaluated once, when the selection is created,
 * and the nodes come in document order. A selection is Iterable, so it is used in a
 * for loop, and each call to iterator() starts from the first node:
 *
 * <pre>
 * for (XmlNode book : query.select("//book"))
 * {
 *     // use book, an exception thrown here needs no cleanup
 * }
 * </pre>
 *
 * The nodes belong to the document, which must not be changed while the selection is used.
 */
public final class Selection implements Iterable<XmlNode>
{
    private final List<XmlNode> nodes_;

    /**
       Create a selection of nodes.
       @param nodes The selected nodes in document order, null for no nodes.
    */
    Selection(List<XmlNode> nodes)
    {
        nodes_ = nodes == null ? Collections.emptyList() : Collections.unmodifiableList(nodes);
    }

    /**
       The number of nodes, like xmqSelectionCount.
       @return The number of selected nodes.
    */
    public int count()
    {
        return nodes_.size();
    }

    /**
       Get a node by its position, like xmqSelectionAt.
       @param index The position, 0 is the first node.
       @return The node.
       @throws IndexOutOfBoundsException if index is negative or not less than count().
    */
    public XmlNode at(int index)
    {
        return nodes_.get(index);
    }

    /**
       Is the selection empty?
       @return True if no node was selected.
    */
    public boolean isEmpty()
    {
        return nodes_.isEmpty();
    }

    /**
       The selected nodes as an unmodifiable list.
       @return The nodes in document order.
    */
    public List<XmlNode> nodes()
    {
        return nodes_;
    }

    /**
       Iterate over the selected nodes, from the first node, like xmqSelectionNext.
       The iterator cannot remove nodes.
       @return A new iterator.
    */
    @Override
    public Iterator<XmlNode> iterator()
    {
        return new Iterator<XmlNode>()
        {
            private int index_ = 0;

            @Override
            public boolean hasNext()
            {
                return index_ < nodes_.size();
            }

            @Override
            public XmlNode next()
            {
                if (index_ >= nodes_.size()) throw new NoSuchElementException();
                return nodes_.get(index_++);
            }
        };
    }
}
