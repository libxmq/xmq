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
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNs;

/**
   An element like node. Attributes are kept in source order. Namespace
   declarations (xmlns and xmlns:prefix) are not attributes, they are stored
   in the nsDefs list, like in libxml2.

   The implementation in org.libxmq.imp.xml, XmlElement, implements this
   interface. Until the node types are in org.libxmq, the node like arguments,
   and the elements of the lists, use the imp.xml types, while the returns
   use the org.libxmq interfaces.
*/
public interface XMQElement extends XMQNode
{
    /**
       Returns the namespace of the element.
       @return The namespace or null.
     */
    XMQNS ns();

    /**
       Set the namespace of the element.
       @param ns The namespace or null.
     */
    void setNs(XmlNs ns);

    /**
       Returns the namespace declarations on this element, in source order.
       @return The live list of declarations.
     */
    List<XmlNs> nsDefs();

    /**
       Declare a namespace on this element, like xmqAddNs. If the prefix is
       already declared on this element, the existing declaration is returned.
       @param prefix The prefix, null for the default namespace.
       @param href The uri.
       @return The declared namespace.
     */
    XMQNS declareNs(String prefix, String href);

    /**
       Search the namespace declared for the prefix on this element or its
       ancestors, like xmqSearchNs.
       @param prefix The prefix, null for the default namespace.
       @return The namespace or null.
     */
    XMQNS searchNs(String prefix);

    /**
       Returns the attributes, in source order.
       @return The live list of attributes.
     */
    List<XmlAttr> attributes();

    /**
       Add an attribute last, like xmqAddAttribute.
       @param a The attribute.
       @return The attribute.
     */
    XMQAttr addAttribute(XmlAttr a);

    /**
       Add or replace an attribute with a text value.
       @param name The attribute name.
       @param value The value.
       @return The attribute.
     */
    XMQAttr setAttribute(String name, String value);

    /**
       Remove an attribute.
       @param a The attribute to remove.
     */
    void removeAttribute(XmlAttr a);

    /**
       Find an attribute without a namespace by its name.
       @param name The name.
       @return The attribute or null.
     */
    XMQAttr attribute(String name);

    /**
       Find an attribute by its full name, ie prefix:name.
       @param full_name The full name.
       @return The attribute or null.
     */
    XMQAttr attributeByFullName(String full_name);

    /**
       Returns the value of an attribute.
       @param name The attribute name.
       @return The value or null if the attribute does not exist.
     */
    String attributeValue(String name);

    /**
       Returns the child elements.
       @return A new list of the child elements.
     */
    List<XmlElement> elements();

    /**
       Returns the first child element with the given name.
       @param name The local name.
       @return The element or null.
     */
    XMQElement element(String name);
}
