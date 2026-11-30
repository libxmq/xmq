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
   A document type definition, the internal subset of a doctype. The children
   are the declarations: entity declarations, element declarations, attribute
   list declarations and notation declarations, plus the parameter entity
   references kept as written.

   The implementation in org.libxmq.imp.xml, XmlDtd, implements this
   interface.
*/
public interface XMQDtd extends XMQNode
{
    /**
       Returns the public id of the doctype, eg in
       &lt;!DOCTYPE library PUBLIC "libxmq" "xmq.dtd"&gt;.
       @return The public id or null.
     */
    String externalId();

    /**
       Returns the system id of the doctype.
       @return The system id or null.
     */
    String systemId();

    /**
       Add an entity declaration to the dtd.
       @param e The entity declaration.
       @return The entity declaration.
     */
    XMQEntityDecl addEntity(XMQEntityDecl e);

    /**
       Find an entity declaration by name.
       @param name The entity name.
       @return The entity declaration or null.
     */
    XMQEntityDecl getEntity(String name);

    /**
       Find a parameter entity declaration by name.
       @param name The parameter entity name.
       @return The parameter entity declaration or null.
     */
    XMQEntityDecl getParameterEntity(String name);

    /**
       Returns true if the dtd has any declarations.
       @return True if there are entity, element, attribute or notation
        declarations.
     */
    boolean hasDeclarations();
}
