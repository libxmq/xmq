/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;

/**
 * XPath 3.1 expressions with their settings, for {@link org.libxmq.Query#select3(String)} and the commands
 * select3, delete3, replace3 and for-each3 (select3.c, and xp3_evaluate and Xp3Result of xml_xpath31.h).
 * The compiled expressions are kept. An evaluation that needs a deeper stack than that of
 * the thread is the error XPDY0130, so the commands are run in a thread with a large stack.
 */
public final class XPath31Query
{
    /** An item of the result (Xp3ResultItem). */
    public static final class Item
    {
        /** The node, or null when the item is not a node. */
        public final XmlNode node;
        /** The item cast to xs:string, a canonical text of a function, and of a map or an array without
            mapsAsElements. Otherwise null, as for a node. */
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

    /** The items of a result. */
    public static final class Result
    {
        /** The items in order. */
        public final List<Item> items;
        /** Why a map or an array has no element, or null when they all have one (xp3_result_element_error). */
        public final XPath31Error elementError;

        Result(List<Item> items, XPath31Error elementError)
        {
            this.items = items;
            this.elementError = elementError;
        }
    }

    /** How many compiled expressions are kept, the oldest is replaced (SELECT3_MAX_QUERIES). */
    private static final int MAX_COMPILED = 64;

    private final XPath31.Settings settings = new XPath31.Settings();
    private final List<String[]> namespaces = new ArrayList<>();
    private final Map<String, XPath31.Expr> compiled = new LinkedHashMap<>()
    {
        private static final long serialVersionUID = 1L;

        @Override
        protected boolean removeEldestEntry(Map.Entry<String, XPath31.Expr> eldest)
        {
            return size() > MAX_COMPILED;
        }
    };

    /** A map or an array in the result becomes an element in the json mapping of xmq (D90). */
    public boolean mapsAsElements;

    /** A query with nothing but the built-in names. */
    public XPath31Query()
    {
    }

    /**
     * Declare a prefix that the expressions may use, it replaces an earlier declaration.
     * @param prefix The prefix.
     * @param uri The namespace.
     */
    public void addNamespace(String prefix, String uri)
    {
        compiled.clear();
        namespaces.removeIf(ns -> ns[0].equals(prefix));
        namespaces.add(new String[] { prefix, uri });
        settings.namespaces = namespaces.toArray(new String[0][]);
    }

    /**
     * Declare an external variable, or give it another value.
     * @param uri The namespace of its name, or null.
     * @param local The local name.
     * @param select The expression that gives its value.
     */
    public void addVariable(String uri, String local, String select)
    {
        setVariable(uri, local, select, null);
    }

    /**
     * Declare an external variable, or give it another value, which is a node.
     * @param uri The namespace of its name, or null.
     * @param local The local name.
     * @param node The node.
     */
    public void addVariable(String uri, String local, XmlNode node)
    {
        setVariable(uri, local, null, node);
    }

    private void setVariable(String uri, String local, String select, XmlNode node)
    {
        // The variables are found by their index, so the compiled expressions remain valid.
        XPath31.Variable v = null;
        for (XPath31.Variable i : settings.variables) if (i.local.equals(local) && java.util.Objects.equals(i.uri, uri)) v = i;
        if (v == null)
        {
            v = new XPath31.Variable();
            v.uri = uri;
            v.local = local;
            settings.variables.add(v);
        }
        v.select = select;
        v.node = node;
    }

    /**
     * Add a document that fn:doc returns, it replaces an earlier one with the uri.
     * @param uri The uri of the document.
     * @param doc The document.
     */
    public void addDocument(String uri, XmlDocument doc)
    {
        XPath31.Document d = new XPath31.Document();
        d.uri = uri;
        d.document = XmlDomApi.domDocument(doc);
        settings.documents.removeIf(i -> i.uri.equals(uri));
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
        compiled.clear();
        settings.baseUri = base_uri;
        settings.defaultCollation = collation;
        settings.defaultElementNamespace = element_namespace;
    }

    /** The files and environment variables that can be read, null for all. */
    public void setPermissions(FilePermissions permissions)
    {
        compiled.clear();
        settings.permissions = permissions;
    }

    /** What fn:transform does, without it the function is the error FOXT0004. */
    public void setTransform(XPath31.Transform transform)
    {
        compiled.clear();
        settings.transform = transform;
    }

    /**
     * Evaluate an expression.
     * @param expr The expression.
     * @param context The context item, or null for none.
     * @return The items of the result.
     * @throws XPath31Error When the expression is wrong or its evaluation fails, or a map cannot be an element.
     */
    public List<Item> evaluate(String expr, XmlNode context)
    {
        Result r = select(expr, context);
        if (r.elementError != null) throw r.elementError;
        return r.items;
    }

    /**
     * Evaluate an expression. A map that cannot be an element is only an error of the result.
     * @param expr The expression.
     * @param context The context item, or null for none.
     * @return The result.
     * @throws XPath31Error When the expression is wrong or its evaluation fails.
     */
    // xmqSelect3Rel
    public Result select(String expr, XmlNode context)
    {
        XPath31.Expr e = compiled.get(expr);
        if (e == null)
        {
            e = XPath31.compileWithVariables(expr, settings);
            compiled.put(expr, e);
        }
        return XPath31.evaluateResult(e, context, settings, mapsAsElements);
    }

    /**
     * The message of an error. A syntax error has the line of the expression with a ^ below the error.
     * @param e The error.
     * @param expr The expression.
     * @return The message, like xmqSequenceError.
     */
    // select3_set_error
    public static String message(XPath31Error e, String expr)
    {
        if (e.notImplemented) return "not implemented: " + e.text;
        String s = "XPath error : " + e.code + " " + e.text;
        if (e.line == 0) return s;
        return s + "\n" + expr.split("\n", -1)[e.line - 1] + "\n" + " ".repeat(e.col - 1) + "^";
    }

    /**
     * Copy the items into a new document: an attribute becomes an element, a map or an array is its element
     * and atomic values next to each other become one text. A node that comes after a selected ancestor
     * is left out of the copy of the ancestor.
     * @param items The items, each with a node or a string.
     * @return The document.
     */
    // xmqSequenceToDoc
    public static XmlDocument toDocument(List<Item> items)
    {
        // The last position of each selected node that can be inside another one.
        IdentityHashMap<XmlNode, Integer> last = new IdentityHashMap<>();
        for (int i = 0; i < items.size(); i++)
        {
            XmlNode n = items.get(i).node;
            if (n == null || XmlDomApi.nodeParent(n) == null) continue;
            int kind = XmlDomApi.nodeKind(n);
            if (kind != XmlDomApi.ATTRIBUTE && kind != XmlDomApi.NAMESPACE) last.put(n, i);
        }
        XmlDocument out = new XmlDocument();
        for (int i = 0; i < items.size(); i++)
        {
            XmlNode n = items.get(i).node;
            int at = i;
            java.util.function.Predicate<XmlNode> comesLater = x -> last.getOrDefault(x, -1) > at;
            if (n == null)
            {
                // The values are separated by a space, as in the sequence normalization of serialization 3.1.
                StringBuilder b = new StringBuilder(items.get(i).string);
                while (i + 1 < items.size() && items.get(i + 1).node == null) b.append(' ').append(items.get(++i).string);
                out.appendRaw(XmlDomApi.nodeNewText(out, b.toString()));
                continue;
            }
            switch (XmlDomApi.nodeKind(n))
            {
            case XmlDomApi.ATTRIBUTE ->
            {
                XmlNode e = XmlDomApi.nodeNewElement(out, XmlDomApi.nodeName(n), null);
                for (XmlNode k = XmlDomApi.nodeFirstChild(n); k != null; k = XmlDomApi.nodeNext(k)) XmlDomApi.nodeAppendChild(e, XmlDomApi.nodeCopy(out, k, true));
                out.appendRaw(e);
            }
            case XmlDomApi.NAMESPACE ->
            {
                // Namespace nodes are not copied.
            }
            case XmlDomApi.DOCUMENT ->
            {
                for (XmlNode k = XmlDomApi.nodeFirstChild(n); k != null; k = XmlDomApi.nodeNext(k))
                {
                    if (!comesLater.test(k)) out.appendRaw(XmlDomApi.nodeCopyWithout(out, k, comesLater));
                }
            }
            default -> out.appendRaw(XmlDomApi.nodeCopyWithout(out, n, comesLater));
            }
        }
        return out;
    }

    /**
     * The path as a URI path: backslashes become slashes and the characters that a URI does not allow are escaped.
     * @param path The path.
     * @return The URI path.
     */
    // xmq_add_uri_path
    public static String uriPath(String path)
    {
        StringBuilder b = new StringBuilder();
        for (byte x : path.getBytes(StandardCharsets.UTF_8))
        {
            char ch = x == '\\' ? '/' : (char)(x & 0xFF);
            boolean plain = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || "-._~/:!$&'()*+,;=@".indexOf(ch) >= 0;
            if (plain) b.append(ch);
            else b.append(String.format("%%%02X", (int)ch));
        }
        return b.toString();
    }
}
