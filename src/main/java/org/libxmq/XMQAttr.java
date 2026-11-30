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
   An xml attribute, like xmqAttributeType. Its children are the raw value
   split into text nodes and entity references, and the value is the
   concatenation of the children.

   The implementation in org.libxmq.imp.xml, XmlAttr, implements this
   interface.
*/
public interface XMQAttr extends XMQNode
{
    /**
       Returns the namespace of the attribute, like the XmlAttr ns.
       @return The namespace or null.
     */
    XMQNS ns();

    /**
       Set the namespace of the attribute.
       @param ns The namespace or null.
     */
    void setNs(XMQNS ns);

    /**
       Returns the value of the attribute, the concatenation of the children.
       Character references contribute their character.
       @return The value, never null.
     */
    String value();

    /**
       Returns the raw value as found in the file, or null for a parsed
       attribute.
       @return The raw value or null.
     */
    String rawValue();

    /**
       Set the value of the attribute. If the value contains entities, then
       the value is kept as-is in a single text child, and rawValue() returns
       it, like for a raw attribute found in a file.
       @param value The value.
     */
    void setValue(String value);

    /**
       Returns the element this attribute belongs to.
       @return The element or null.
     */
    XMQElement element();
}
