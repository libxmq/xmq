/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.util.ArrayList;
import java.util.List;

import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;

/**
 * One evaluation of an XPath 3.1 expression for the commands select3, delete3, replace3 and
 * for-each3 (xp3_evaluate and Xp3Result of xml_xpath31.h). An evaluation that needs a deeper stack than that of
 * the thread is the error XPDY0130, so the commands are run in a thread with a large stack.
 */
public final class XPath31Query
{
    /** An item of the result (Xp3ResultItem). */
    public static final class Item
    {
        /** The node, or null when the item is not a node. */
        public final XmlNode node;
        /** The item cast to xs:string, a canonical text of a map, an array or a function, null for a node. */
        public final String string;
        /** The type, eg xs:integer, node(), map(*), array(*) or function(*). */
        public final String type;

        Item(XmlNode node, String string, String type)
        {
            this.node = node;
            this.string = string;
            this.type = type;
        }
    }

    private final XPath31.Settings settings = new XPath31.Settings();
    private final List<String[]> namespaces = new ArrayList<>();

    /** A map or an array in the result becomes an element in the json mapping of xmq (D90). */
    public boolean mapsAsElements;

    /** A query with nothing but the built-in names. */
    public XPath31Query()
    {
    }

    /**
     * Declare a prefix that the expressions may use.
     * @param prefix The prefix.
     * @param uri The namespace.
     */
    public void addNamespace(String prefix, String uri)
    {
        namespaces.add(new String[] { prefix, uri });
        settings.namespaces = namespaces.toArray(new String[0][]);
    }

    /**
     * Declare an external variable.
     * @param uri The namespace of its name, or null.
     * @param local The local name.
     * @param select The expression that gives its value.
     */
    public void addVariable(String uri, String local, String select)
    {
        XPath31.Variable v = new XPath31.Variable();
        v.uri = uri;
        v.local = local;
        v.select = select;
        settings.variables.add(v);
    }

    /**
     * Add a document that fn:doc returns.
     * @param uri The uri of the document.
     * @param doc The document.
     */
    public void addDocument(String uri, XmlDocument doc)
    {
        XPath31.Document d = new XPath31.Document();
        d.uri = uri;
        d.document = XmlDomApi.domDocument(doc);
        settings.documents.add(d);
    }

    /**
     * Set the static context.
     * @param base_uri The static base uri, or null.
     * @param collation The default collation, null for the codepoint collation.
     * @param element_namespace The default element namespace, or null.
     */
    public void setStaticContext(String base_uri, String collation, String element_namespace)
    {
        settings.baseUri = base_uri;
        settings.defaultCollation = collation;
        settings.defaultElementNamespace = element_namespace;
    }

    /** The files and environment variables that can be read, null for all. */
    public void setPermissions(FilePermissions permissions)
    {
        settings.permissions = permissions;
    }

    /** What fn:transform does, without it the function is the error FOXT0004. */
    public void setTransform(XPath31.Transform transform)
    {
        settings.transform = transform;
    }

    /**
     * Evaluate an expression.
     * @param expr The expression.
     * @param context The context item, or null for none.
     * @return The items of the result.
     * @throws XPath31Error When the expression is wrong or its evaluation fails.
     */
    public List<Item> evaluate(String expr, XmlNode context)
    {
        return XPath31.evaluateResult(expr, context, settings, mapsAsElements);
    }
}
