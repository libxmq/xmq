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
   An xml element, like xmqElementType. Its name may be prefixed, its
   namespace is found (or not) by searchNs, its attributes are kept in source
   order, and the namespace declarations (xmlns and xmlns:prefix) are kept
   separately from the attributes.

   The implementation in org.libxmq.imp.xml, XmlElement, implements this
   interface.
*/
public interface XMQElement extends XMQNode
{
    /**
       Returns the namespace this element belongs to.
       @return The namespace or null.
     */
    XMQNS ns();

    /**
       Set the namespace this element belongs to.
       @param ns The namespace or null.
     */
    void setNs(XMQNS ns);

    /**
       Declare a namespace on this element. If a namespace declaration with
       the same prefix already exists, its href is updated.
       @param prefix The prefix, or an empty string for the default
        namespace.
       @param href The namespace uri.
       @return The namespace declaration.
     */
    XMQNS declareNs(String prefix, String href);

    /**
       Find the namespace declaration for the element itself or a given
       prefix, walking up to the root if needed, as in libxslt. A lookup of
       the empty prefix gives the default namespace.
       @param prefix The prefix to look up, or the empty string for the
        default namespace.
       @return The namespace or null.
     */
    XMQNS searchNs(String prefix);

    /**
       Returns the attribute with a given name.
       @param name The name without prefix.
       @return The attribute or null.
     */
    XMQAttr attribute(String name);

    /**
       Returns the attribute with a given full name, ie including the prefix.
       @param name The full name.
       @return The attribute or null.
     */
    XMQAttr attributeByFullName(String name);

    /**
       Set an attribute on the element. If an attribute with the same name
       already exists, its value is updated.
       @param name The name without prefix.
       @param value The value.
       @return The attribute.
     */
    XMQAttr setAttribute(String name, String value);

    /**
       Add an attribute to the element.
       @param a The attribute (without an element).
       @return The attribute.
     */
    XMQAttr addAttribute(XMQAttr a);

    /**
       Remove an attribute by object identity.
       @param a The attribute.
     */
    void removeAttribute(XMQAttr a);

    /**
       Returns the value of the attribute with a given name.
       @param name The name without prefix.
       @return The value or null.
     */
    String attributeValue(String name);

    /**
       Returns a new list with all element children of this element.
       @return The elements, an empty list if none.
     */
    List<XMQElement> elements();

    /**
       Returns the child element with a given name, without looking into
       nested elements.
       @param name The name without prefix.
       @return The element or null.
     */
    XMQElement element(String name);
}
