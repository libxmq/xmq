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
*/
public interface XMQAttr extends XMQNode
{
    /**
       Returns the namespace of the attribute, like the libxml2 xmlAttr ns.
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
       Character references contribute their character, but the other entity references
       nothing: ('Open ' &amp;app.name;) gives "Open ". So setValue(value()) loses them, replace
       the entity reference children instead to change only a part of the value.
       @return The value, never null.
     */
    String value();

    /**
       Returns the value of the attribute with its entity references written as
       &amp;name; for display. The text is not escaped, so the quoted text '&amp;x;' and the
       reference &amp;x; give the same raw value: look at the children to tell them apart.
       @return The raw value, never null.
     */
    String rawValue();

    /**
       Set the value of the attribute: the children are replaced with a single text.
       An &amp;name; in the value is text too, it does not become an entity reference.
       @param value The value.
     */
    void setValue(String value);

    /**
       Returns the element this attribute belongs to.
       @return The element or null.
     */
    XMQElement element();
}
