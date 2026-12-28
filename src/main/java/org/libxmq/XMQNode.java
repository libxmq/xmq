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

import java.util.List;

/**
   Base of all nodes in the xmq DOM: documents, elements, attributes, text,
   comments, dtds and so on. The DOM is modelled after libxml2, the nodes are
   linked with parent/children/next/prev pointers, entity references are kept
   as nodes, and adding a text node next to another text node merges them.
   Like XMQNode in xmq.h.
*/
public interface XMQNode
{
    /**
       Returns the type of this node.
       @return The node type.
     */
    XMQNodeType type();

    /**
       Returns the name of the node. For an element or attribute this is the
       local name (without namespace prefix). For a pi it is the target, for
       an entity reference or declaration it is the entity name.
       @return The name or null.
     */
    String name();

    /**
       Set the name of the node.
       @param name The new name.
     */
    void setName(String name);

    /**
       Returns the source line of the node, like xmqGetLineNumber: elements get
       the line where their start tag ends, text the line where its first chunk
       was read, comments, processing instructions and cdata sections the line
       where they end.
       @return The line, 0 if unknown.
     */
    int line();

    /**
       Set the source line of the node.
       @param line The line.
     */
    void setLine(int line);

    /**
       Returns the parent node.
       @return The parent or null.
     */
    XMQNode parent();

    /**
       Returns the next sibling.
       @return The next sibling or null.
     */
    XMQNode next();

    /**
       Returns the previous sibling.
       @return The previous sibling or null.
     */
    XMQNode prev();

    /**
       Returns the document owning this node.
       @return The document or null.
     */
    XMQDoc doc();

    /**
       Returns the first child.
       @return The first child or null.
     */
    XMQNode firstChild();

    /**
       Returns the last child.
       @return The last child or null.
     */
    XMQNode lastChild();

    /**
       Returns a new list with the children of this node.
       @return The children, an empty list if none.
     */
    List<XMQNode> children();

    /**
       Returns the number of children.
       @return The number of children.
     */
    int numChildren();

    /**
       Returns the text content of text like nodes (text, cdata, comment, pi).
       Returns null for other nodes, use textContent() for the concatenated
       text of an element.
       @return The content or null.
     */
    String content();

    /**
       Set the content of a text like node. For an element, all children are
       replaced with a single text node, like xmqSetNodeContent.
       @param content The new content.
     */
    void setContent(String content);

    /**
       Returns the string value of the node, like the xpath string(). For an element
       this is the concatenation of all descendant text, where entity
       references contribute nothing (entities are never expanded implicitly)
       and character references kept as nodes their character.
       @return The text content, never null.
     */
    String textContent();

    /**
       Append a child without merging adjacent text nodes.
       @param child The child to append, it is unlinked first.
       @return The child.
     */
    XMQNode appendRaw(XMQNode child);

    /**
       Add a child like xmqAddChild. If the child is a text node and the
       current last child is also a text node, then the text is merged into
       the existing last child, and the existing node is returned.
       @param child The child to add.
       @return The node holding the child content.
     */
    XMQNode addChild(XMQNode child);

    /**
       Insert a sibling before this node, like xmqAddPrevSibling (but without
       text merging).
       @param n The node to insert.
       @return The inserted node.
     */
    XMQNode addPrevSibling(XMQNode n);

    /**
       Insert a sibling after this node, like xmqAddNextSibling (but without
       text merging).
       @param n The node to insert.
       @return The inserted node.
     */
    XMQNode addNextSibling(XMQNode n);

    /**
       Remove this node from its parent and siblings, like xmqUnlinkNode.
     */
    void unlink();

    /**
       Returns a deep copy of this node: with its attributes and everything inside it. The copy
       has no parent and belongs to the same document. A node can only be in one place, so insert
       a copy to use it several times.
       @return The copy.
     */
    XMQNode copy();

    /**
       Replace this node with another node, like xmqReplaceNode. The other node is moved from
       where it was, use copy() to keep it there.
       @param n The replacement.
     */
    void replaceWith(XMQNode n);

    /**
       Returns the full name, ie prefix:name if the node has a namespace with
       a prefix.
       @return The full name.
     */
    String fullName();
}
