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

import org.libxmq.imp.xml.XmlDtd;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlEntityDecl;

/**
   A document, the top level of an XMQ/XML/HTML/JSON DOM. The children are
   the top level nodes: the dtd (if any), comments, processing instructions
   and the root element. Unlike many JVM DOMs, a document can also have text
   and multiple elements at the top level, which xmq needs to represent xmq
   content with multiple roots.

   The implementation in org.libxmq.imp.xml, XmlDocument, implements this
   interface. The methods that use node types use the imp.xml types until
   there are interfaces for them in org.libxmq.
*/
public interface XMQDoc extends XMQNode
{
    /**
       Returns true if this is an html document.
       @return True if html.
     */
    boolean isHtml();

    /**
       Mark the document as html or xml.
       @param html True for html.
     */
    void setHtml(boolean html);

    /**
       Returns the root element, ie the first top level element.
       @return The root element or null.
     */
    XMQElement rootElement();

    /**
       Set the root element, replacing any existing root element, like
       libxml2 xmlDocSetRootElement.
       @param e The new root.
     */
    void setRootElement(XmlElement e);

    /**
       Returns the internal subset dtd.
       @return The dtd or null.
     */
    XmlDtd intSubset();

    /**
       Set the dtd, like libxml2 xmlCreateIntSubset. Unless the dtd is already
       a child, it is added as the first child of an html document, and before
       the first element of an xml document (or last if there is no element).
       @param dtd The dtd.
     */
    void setIntSubset(XmlDtd dtd);

    /**
       Find a general entity declared in the internal subset.
       @param name The entity name.
       @return The declaration or null.
     */
    XmlEntityDecl getEntity(String name);

    /**
       Returns the xml version.
       @return The version, eg 1.0.
     */
    String version();

    /**
       Set the xml version.
       @param v The version.
     */
    void setVersion(String v);

    /**
       Returns the declared encoding.
       @return The encoding or null.
     */
    String encoding();

    /**
       Set the declared encoding.
       @param e The encoding.
     */
    void setEncoding(String e);

    /**
       Returns the standalone declaration, -1 if not declared, 0 for no, 1 for yes.
       @return The standalone value.
     */
    int standalone();

    /**
       Set the standalone declaration.
       @param s -1 if not declared, 0 for no, 1 for yes.
     */
    void setStandalone(int s);

    /**
       Returns the source url/name of the document.
       @return The url or null.
     */
    String url();

    /**
       Set the source url/name of the document.
       @param url The url.
     */
    void setUrl(String url);
}
