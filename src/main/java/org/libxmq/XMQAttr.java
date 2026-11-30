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

import org.libxmq.imp.xml.XmlNs;

/**
   An attribute like node. Like in libxml2 the value is stored as children,
   text nodes and entity references, so that entity references in attribute
   values survive parsing and printing.

   The implementation in org.libxmq.imp.xml, XmlAttr, implements this
   interface. Until the node types are in org.libxmq, the node like arguments
   use the imp.xml types, while the returns use the org.libxmq interfaces.
*/
public interface XMQAttr extends XMQNode
{
    /**
       Returns the namespace of the attribute.
       @return The namespace or null.
     */
    XMQNS ns();

    /**
       Set the namespace of the attribute.
       @param ns The namespace or null.
     */
    void setNs(XmlNs ns);

    /**
       Returns the value of the attribute. Entities are never expanded
       implicitly: an entity reference contributes nothing, a character
       reference kept as a node contributes its character.
       @return The value, never null.
     */
    String value();

    /**
       Returns the value of the attribute where entity references are written
       as &amp;name;, ie the raw value as it would be written in xmq.
       @return The raw value, never null.
     */
    String rawValue();

    /**
       Replace the value of the attribute with a text value.
       @param value The new value.
     */
    void setValue(String value);

    /**
       Returns the element owning this attribute.
       @return The element or null.
     */
    XMQElement element();
}
