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
   An entity declaration inside a dtd, eg &lt;!ENTITY year "2026"&gt;. An
   entity is never expanded implicitly: in a parsed document the reference
   appears as a XMQNode of type ENTITY_REF with the entity name, and this
   declaration holds the replacement text (content(), expanded at parse time
   within the libxml2 limits) and the value as written (orig()).
*/
public interface XMQEntityDecl extends XMQNode
{
    /**
       Returns the entity type, a libxml2 entity type number, one of the
       entity type constants declared by the implementation, XmlEntityDecl in
       org.libxmq.imp.xml: INTERNAL_GENERAL, EXTERNAL_GENERAL_PARSED,
       EXTERNAL_GENERAL_UNPARSED, INTERNAL_PARAMETER, EXTERNAL_PARAMETER and
       INTERNAL_PREDEFINED.
       @return The entity type number.
     */
    int etype();

    /**
       Returns the value as written in the source, or null if the entity was
       predefined and not written.
       @return The original literal or null.
     */
    String orig();

    /**
       Returns the public id of the entity.
       @return The external id or null.
     */
    String externalId();

    /**
       Returns the system id of the entity.
       @return The system id or null.
     */
    String systemId();
}
