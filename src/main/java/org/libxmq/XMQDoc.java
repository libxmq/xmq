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

/**
   An xml document, like xmqDocumentType. A document node has children: the
   root element, and, before or after it, doctype (dtd), comments and
   processing instructions.
*/
public interface XMQDoc extends XMQNode
{
    /**
       Returns the root element, like xmqGetDocumentElement.
       @return The root element or null.
     */
    XMQElement rootElement();

    /**
       Set the root element.
       @param e The root element.
     */
    void setRootElement(XMQElement e);

    /**
       Returns the internal doctype, the dtd, or null.
       @return The dtd or null.
     */
    XMQDtd intSubset();

    /**
       Set the internal doctype.
       @param dtd The dtd.
     */
    void setIntSubset(XMQDtd dtd);

    /**
       Returns the entity declaration with a given name from the dtd internal
       subset, or null if not found.
       @param name The name of the entity.
       @return The entity declaration or null.
     */
    XMQEntityDecl getEntity(String name);

    /**
       Replace every reference to the entity, in content and in attribute values,
       with a text. Adjacent texts are merged. As xmqReplaceEntity in C.
       @param entity The entity name.
       @param content The text, null removes the references.
       @return The number of references replaced.
     */
    int replaceEntity(String entity, String content);

    /**
       Replace every reference to the entity with a deep copy of a node, which can
       belong to another document. In an attribute value an element is inserted as its
       text. As xmqReplaceEntityWithNode in C.
       @param entity The entity name.
       @param node The node to copy, null removes the references.
       @return The number of references replaced.
     */
    int replaceEntity(String entity, XMQNode node);
}
