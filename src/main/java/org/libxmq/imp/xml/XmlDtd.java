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

package org.libxmq.imp.xml;

import org.libxmq.XMQNodeType;

import org.libxmq.XMQDtd;

import java.util.LinkedHashMap;
import java.util.Map;

import org.libxmq.XMQEntityDecl;

/**
 * A document type definition, ie the &lt;!DOCTYPE name ...&gt; declaration
 * with its internal subset. The declarations of the internal subset are
 * the children of this node.
 */
public class XmlDtd extends XmlNode implements XMQDtd
{
    String external_id_;
    String system_id_;
    final Map<String, XmlEntityDecl> entities_ = new LinkedHashMap<>();
    final Map<String, XmlEntityDecl> pentities_ = new LinkedHashMap<>();
    final java.util.List<XmlDtdDecl> notations_ = new java.util.ArrayList<>();
    int num_decls_;

    // True if the internal subset had parameter entity references, set by the parser.
    boolean has_pe_refs_;

    /**
     * Create a dtd.
     * @param name The doctype name, eg html.
     * @param external_id The public id or null.
     * @param system_id The system id or null.
     */
    public XmlDtd(String name, String external_id, String system_id)
    {
        super(name);
        external_id_ = external_id;
        system_id_ = system_id;
    }

    @Override
    public XMQNodeType type()
    {
        return XMQNodeType.DTD;
    }

    /**
     * Returns the public id.
     * @return The external id or null.
     */
    public String externalId()
    {
        return external_id_;
    }

    /**
     * Returns the system id.
     * @return The system id or null.
     */
    public String systemId()
    {
        return system_id_;
    }

    /**
     * Add an entity declaration, like libxml2 xmlAddDocEntity. A redeclared
     * entity is ignored, the first declaration wins.
     * @param e The declaration.
     * @return The declaration, or null if it was already declared.
     */
    public XmlEntityDecl addEntity(XMQEntityDecl e)
    {
        XmlEntityDecl c = (XmlEntityDecl)e;
        Map<String, XmlEntityDecl> m = (c.etype() == XmlEntityDecl.INTERNAL_PARAMETER
                                        || c.etype() == XmlEntityDecl.EXTERNAL_PARAMETER) ? pentities_ : entities_;
        if (m.containsKey(c.name())) return null;
        m.put(c.name(), c);
        appendRaw(c);
        num_decls_++;
        return c;
    }

    /**
     * Add an element, attribute list or notation declaration.
     * @param d The declaration.
     */
    public void addDecl(XmlDtdDecl d)
    {
        appendRaw(d);
        num_decls_++;
    }

    /**
     * Add a notation declaration. Like in libxml2, notations are not
     * children of the dtd, they are kept in a separate table and are
     * printed before the other declarations.
     * @param d The notation declaration.
     */
    public void addNotation(XmlDtdDecl d)
    {
        for (XmlDtdDecl n : notations_)
        {
            if (n.name().equals(d.name())) return;
        }
        notations_.add(d);
        num_decls_++;
    }

    /**
     * Returns the notation declarations.
     * @return The live list of notations.
     */
    public java.util.List<XmlDtdDecl> notations()
    {
        return notations_;
    }

    /**
     * Find a general entity declaration.
     * @param name The entity name.
     * @return The declaration or null.
     */
    public XmlEntityDecl getEntity(String name)
    {
        return entities_.get(name);
    }

    /**
     * Find a parameter entity declaration.
     * @param name The entity name.
     * @return The declaration or null.
     */
    public XmlEntityDecl getParameterEntity(String name)
    {
        return pentities_.get(name);
    }

    /**
     * Returns true if the dtd has any declarations, ie an internal subset.
     * @return True if there are declarations.
     */
    public boolean hasDeclarations()
    {
        return num_decls_ > 0;
    }

    @Override
    void collectText(StringBuilder sb)
    {
    }
}
