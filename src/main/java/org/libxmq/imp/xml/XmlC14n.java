/* This file is ported from libxml2 (c14n.c, version 2.16.0 as found
   in the libxmq fork in 3rdparty/libxml2).
   libxml2 is covered by the following notice (from libxml2/Copyright):

 Copyright (C) 1998-2012 Daniel Veillard.  All Rights Reserved.
 Copyright (C) The Libxml2 Contributors.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is fur-
nished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FIT-
NESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
*/

package org.libxmq.imp.xml;

import java.util.ArrayList;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Objects;

import org.libxmq.XMQNodeType;

/**
 * Canonical XML, a port of libxml2 c14n.c (xml_c14n.c in C) on the native dom:
 * Canonical XML 1.0 (http://www.w3.org/TR/xml-c14n), Exclusive XML Canonicalization 1.0
 * (http://www.w3.org/TR/xml-exc-c14n) and Canonical XML 1.1 (http://www.w3.org/TR/xml-c14n11),
 * with or without comments, of a whole document or of an XPath 1.0 node set.
 *
 * Author of c14n.c: Aleksey Sanin. The port keeps the structure and the names of libxml2:
 * xmlC14NFooBar is fooBar. A character reference that the dom keeps as a node (xmq does,
 * libxml2 never) is canonicalized as its character.
 */
public final class XmlC14n
{
    /** Canonical XML 1.0. */
    public static final int MODE_1_0 = 0;
    /** Exclusive XML Canonicalization 1.0. */
    public static final int MODE_EXCLUSIVE_1_0 = 1;
    /** Canonical XML 1.1. */
    public static final int MODE_1_1 = 2;

    /** Decides if a node (or a namespace ns of the element parent) is in the output. */
    public interface IsVisibleCallback
    {
        /**
         * Returns true if the node is visible.
         * @param node The node, or null for a namespace.
         * @param ns The namespace, or null for a node.
         * @param parent The parent of the node, the element of the namespace.
         * @return True if visible.
         */
        boolean isVisible(XmlNode node, XmlNs ns, XmlNode parent);
    }

    private static final String XML_XML_NAMESPACE = "http://www.w3.org/XML/1998/namespace";
    private static final int XML_NAMESPACES_DEFAULT = 16;

    private static final int XMLC14N_BEFORE_DOCUMENT_ELEMENT = 0;
    private static final int XMLC14N_INSIDE_DOCUMENT_ELEMENT = 1;
    private static final int XMLC14N_AFTER_DOCUMENT_ELEMENT = 2;

    private static final int XMLC14N_NORMALIZE_ATTR = 0;
    private static final int XMLC14N_NORMALIZE_COMMENT = 1;
    private static final int XMLC14N_NORMALIZE_PI = 2;
    private static final int XMLC14N_NORMALIZE_TEXT = 3;

    // xmlC14NVisibleNsStack
    private static final class VisibleNsStack
    {
        int nsCurEnd;       // Number of nodes in the set.
        int nsPrevStart;    // The beginning of the stack for previous visible node.
        int nsPrevEnd;      // The end of the stack for previous visible node.
        int nsMax;          // Size of the array as allocated.
        XmlNs[] nsTab;      // Array of ns in no particular order.
        XmlNode[] nodeTab;  // Array of nodes in no particular order.
    }

    // xmlC14NCtx
    private static final class Ctx
    {
        // Input parameters.
        XmlDocument doc;
        IsVisibleCallback is_visible_callback;
        boolean with_comments;
        StringBuilder buf;

        // Position in the XML document.
        int pos;
        boolean parent_is_doc;
        VisibleNsStack ns_rendered;

        // C14N mode.
        int mode;

        // Exclusive canonicalization.
        String[] inclusive_ns_prefixes;

        // Error messages.
        StringBuilder errors;
    }

    /** An entry of the sorted attribute list: a libxml2 xmlAttr. value is set only for the
        xml:base attribute that fixupBaseAttr creates, else it is read from attr. */
    private static final class Attr
    {
        XmlAttr attr;
        XmlNs ns;
        String name;
        String value;

        Attr(XmlAttr attr, XmlNs ns, String name, String value)
        {
            this.attr = attr;
            this.ns = ns;
            this.name = name;
            this.value = value;
        }
    }

    /** libxml2 xmlList with a compare function: sorted, an insert goes before the first entry that
        is not less than the new one, so equal entries end up newest first. */
    private static final class SortedList<T>
    {
        final List<T> items = new ArrayList<>();
        final java.util.Comparator<T> compare;

        SortedList(java.util.Comparator<T> compare)
        {
            this.compare = compare;
        }

        // xmlListLowerSearch
        int lowerSearch(T data)
        {
            int i = 0;
            while (i < items.size() && compare.compare(items.get(i), data) < 0) i++;
            return i;
        }

        // xmlListInsert
        void insert(T data)
        {
            items.add(lowerSearch(data), data);
        }

        // xmlListSearch
        T search(T data)
        {
            int i = lowerSearch(data);
            if (i == items.size()) return null;
            if (compare.compare(items.get(i), data) == 0) return items.get(i);
            return null;
        }
    }

    private XmlC14n()
    {
    }

    // Strings //////////////////////////////////////////////////////////////////////////////

    /** libxml2 xmlStrEqual: null equals only null. */
    private static boolean xmlStrEqual(String a, String b)
    {
        return Objects.equals(a, b);
    }

    /** libxml2 xmlStrcmp: null is less than every string, the utf-8 bytes compare unsigned
        (which is the order of the code points). */
    private static int xmlStrcmp(String a, String b)
    {
        if (a == b) return 0;
        if (a == null) return -1;
        if (b == null) return 1;
        int i = 0, j = 0;
        while (i < a.length() && j < b.length())
        {
            int ca = a.codePointAt(i);
            int cb = b.codePointAt(j);
            if (ca != cb) return ca < cb ? -1 : 1;
            i += Character.charCount(ca);
            j += Character.charCount(cb);
        }
        if (i < a.length()) return 1;
        if (j < b.length()) return -1;
        return 0;
    }

    private static int strlen(String s)
    {
        return s == null ? 0 : s.length();
    }

    // Errors ///////////////////////////////////////////////////////////////////////////////

    // xmlC14NErrFull
    private static void errFull(Ctx ctxt, StringBuilder errors, String msg)
    {
        if (ctxt != null && errors == null) errors = ctxt.errors;
        if (errors == null) return;
        errors.append(msg);
        if (msg.isEmpty() || msg.charAt(msg.length() - 1) != '\n') errors.append('\n');
    }

    // xmlC14NErrParam
    private static void errParam(Ctx ctxt)
    {
        errFull(ctxt, null, "Invalid argument\n");
    }

    // xmlC14NErrInvalidNode
    private static void errInvalidNode(Ctx ctxt, String node_type, String extra)
    {
        errFull(ctxt, null, "Node " + node_type + " is invalid here : " + extra + "\n");
    }

    // xmlC14NErrUnknownNode
    private static void errUnknownNode(Ctx ctxt, int node_type, String extra)
    {
        errFull(ctxt, null, "Unknown node type " + node_type + " found : " + extra + "\n");
    }

    // xmlC14NErrRelativeNamespace
    private static void errRelativeNamespace(Ctx ctxt, String ns_uri)
    {
        // libxml2 passes the (empty) scheme of the uri, glibc prints a NULL as (null).
        errFull(ctxt, null, "Relative namespace UR is invalid here : " + (ns_uri != null ? ns_uri : "(null)") + "\n");
    }

    // xmlC14NErr
    private static void err(Ctx ctxt, String msg)
    {
        errFull(ctxt, null, msg);
    }

    // The implementation internals /////////////////////////////////////////////////////////

    private static boolean isVisible(Ctx ctx, XmlNode node, XmlNs ns, XmlNode parent)
    {
        return ctx.is_visible_callback == null || ctx.is_visible_callback.isVisible(node, ns, parent);
    }

    private static boolean isExclusive(Ctx ctx)
    {
        return ctx.mode == MODE_EXCLUSIVE_1_0;
    }

    private static XmlNs nodeNs(XmlNode n)
    {
        if (n instanceof XmlElement e) return e.ns();
        if (n instanceof XmlAttr a) return a.ns();
        return null;
    }

    /** libxml2 xmlSearchNs: the in scope declaration of prefix, the xml prefix is predefined. */
    private static XmlNs searchNs(XmlNode node, String prefix)
    {
        if ("xml".equals(prefix)) return XmlElement.XML_NS;
        XmlNode orig = node;
        while (node != null && !(node instanceof XmlElement)) node = node.parent();
        for (; node instanceof XmlElement e; node = node.parent())
        {
            for (XmlNs cur : e.nsDefs())
            {
                if (xmlStrEqual(cur.prefix(), prefix) && cur.uri() != null) return cur;
            }
            if (orig != node)
            {
                XmlNs cur = e.ns();
                if (cur != null && xmlStrEqual(cur.prefix(), prefix) && cur.uri() != null) return cur;
            }
        }
        return null;
    }

    /** The node set of an XPath result for isNodeInNodeset: the nodes (a faster
        xmlXPathNodeSetContains) and the namespace nodes. */
    private static final class NodeSet implements IsVisibleCallback
    {
        final IdentityHashMap<XmlNode, Boolean> nodes = new IdentityHashMap<>();
        final List<XPathNamespaceNode> ns_nodes = new ArrayList<>();

        NodeSet(List<XmlNode> list)
        {
            for (XmlNode n : list)
            {
                if (n instanceof XPathNamespaceNode nn) ns_nodes.add(nn);
                else nodes.put(n, Boolean.TRUE);
            }
        }

        // xmlC14NIsNodeInNodeset
        @Override
        public boolean isVisible(XmlNode node, XmlNs ns, XmlNode parent)
        {
            if (node == null && ns == null) return true;
            if (ns == null) return nodes.containsKey(node);
            // A namespace node of the set is the same node if it belongs to the same element and has the
            // same prefix (xmlXPathNodeSetContains). The parent of an attribute is its element.
            if (parent instanceof XmlAttr a) parent = a.element();
            // If the input is an XPath node-set, then the node-set must explicitly
            // contain every node to be rendered to the canonical form.
            for (XPathNamespaceNode n : ns_nodes)
            {
                if (parent != null && n.element() == parent && xmlStrEqual(n.prefix(), ns.prefix())) return true;
            }
            return false;
        }
    }

    // xmlC14NVisibleNsStackCreate
    private static VisibleNsStack visibleNsStackCreate()
    {
        return new VisibleNsStack();
    }

    // xmlC14NVisibleNsStackAdd
    private static int visibleNsStackAdd(VisibleNsStack cur, XmlNs ns, XmlNode node)
    {
        if (cur == null || (cur.nsTab == null && cur.nodeTab != null) || (cur.nsTab != null && cur.nodeTab == null))
        {
            return 1;
        }
        if (cur.nsMax <= cur.nsCurEnd)
        {
            int newSize = cur.nsMax != 0 ? cur.nsMax * 2 : XML_NAMESPACES_DEFAULT;
            cur.nsTab = cur.nsTab == null ? new XmlNs[newSize] : java.util.Arrays.copyOf(cur.nsTab, newSize);
            cur.nodeTab = cur.nodeTab == null ? new XmlNode[newSize] : java.util.Arrays.copyOf(cur.nodeTab, newSize);
            cur.nsMax = newSize;
        }
        cur.nsTab[cur.nsCurEnd] = ns;
        cur.nodeTab[cur.nsCurEnd] = node;
        ++cur.nsCurEnd;
        return 0;
    }

    // xmlC14NVisibleNsStackSave
    private static void visibleNsStackSave(VisibleNsStack cur, VisibleNsStack state)
    {
        state.nsCurEnd = cur.nsCurEnd;
        state.nsPrevStart = cur.nsPrevStart;
        state.nsPrevEnd = cur.nsPrevEnd;
    }

    // xmlC14NVisibleNsStackRestore
    private static void visibleNsStackRestore(VisibleNsStack cur, VisibleNsStack state)
    {
        cur.nsCurEnd = state.nsCurEnd;
        cur.nsPrevStart = state.nsPrevStart;
        cur.nsPrevEnd = state.nsPrevEnd;
    }

    // xmlC14NVisibleNsStackShift
    private static void visibleNsStackShift(VisibleNsStack cur)
    {
        cur.nsPrevStart = cur.nsPrevEnd;
        cur.nsPrevEnd = cur.nsCurEnd;
    }

    // xmlC14NStrEqual, null equals "".
    private static boolean c14nStrEqual(String str1, String str2)
    {
        if (str1 == str2) return true;
        if (str1 == null) return str2.isEmpty();
        if (str2 == null) return str1.isEmpty();
        return str1.equals(str2);
    }

    /** Checks whether the namespace prefix=href was already rendered. libxml2 passes an
        xmlNs, a zeroed one for the default namespace xmlns="". */
    // xmlC14NVisibleNsStackFind
    private static boolean visibleNsStackFind(VisibleNsStack cur, String ns_prefix, String ns_href)
    {
        // If the default namespace xmlns="" is not defined yet then we do not want to print it out.
        String prefix = ns_prefix == null ? "" : ns_prefix;
        String href = ns_href == null ? "" : ns_href;
        boolean has_empty_ns = c14nStrEqual(prefix, null) && c14nStrEqual(href, null);

        if (cur.nsTab != null)
        {
            int start = has_empty_ns ? 0 : cur.nsPrevStart;
            for (int i = cur.nsCurEnd - 1; i >= start; --i)
            {
                XmlNs ns1 = cur.nsTab[i];
                if (c14nStrEqual(prefix, ns1 == null ? null : ns1.prefix()))
                {
                    return c14nStrEqual(href, ns1 == null ? null : ns1.uri());
                }
            }
        }
        return has_empty_ns;
    }

    // xmlExcC14NVisibleNsStackFind
    private static boolean excVisibleNsStackFind(VisibleNsStack cur, String ns_prefix, String ns_href, Ctx ctx)
    {
        // If the default namespace xmlns="" is not defined yet then we do not want to print it out.
        String prefix = ns_prefix == null ? "" : ns_prefix;
        String href = ns_href == null ? "" : ns_href;
        boolean has_empty_ns = c14nStrEqual(prefix, null) && c14nStrEqual(href, null);

        if (cur.nsTab != null)
        {
            for (int i = cur.nsCurEnd - 1; i >= 0; --i)
            {
                XmlNs ns1 = cur.nsTab[i];
                if (c14nStrEqual(prefix, ns1 == null ? null : ns1.prefix()))
                {
                    if (c14nStrEqual(href, ns1 == null ? null : ns1.uri()))
                    {
                        return isVisible(ctx, null, ns1, cur.nodeTab[i]);
                    }
                    return false;
                }
            }
        }
        return has_empty_ns;
    }

    /** Checks whether the namespace is the predefined xml namespace. */
    // xmlC14NIsXmlNs
    private static boolean isXmlNs(XmlNs ns)
    {
        return ns != null && xmlStrEqual(ns.prefix(), "xml") && xmlStrEqual(ns.uri(), XML_XML_NAMESPACE);
    }

    /** Compares the namespaces by their prefixes. */
    // xmlC14NNsCompare
    private static int nsCompare(XmlNs ns1, XmlNs ns2)
    {
        if (ns1 == ns2) return 0;
        if (ns1 == null) return -1;
        if (ns2 == null) return 1;
        return xmlStrcmp(ns1.prefix(), ns2.prefix());
    }

    // xmlOutputBufferWriteQuotedString
    private static void writeQuotedString(StringBuilder buf, String string)
    {
        if (string.indexOf('"') >= 0)
        {
            if (string.indexOf('\'') >= 0)
            {
                buf.append('"');
                buf.append(string.replace("\"", "&quot;"));
                buf.append('"');
            }
            else
            {
                buf.append('\'').append(string).append('\'');
            }
        }
        else
        {
            buf.append('"').append(string).append('"');
        }
    }

    /** Prints the namespace prefix=href to the output buffer. */
    // xmlC14NPrintNamespaces
    private static boolean printNamespaces(String prefix, String href, Ctx ctx)
    {
        if (prefix != null)
        {
            ctx.buf.append(" xmlns:").append(prefix).append('=');
        }
        else
        {
            ctx.buf.append(" xmlns=");
        }
        if (href != null) writeQuotedString(ctx.buf, href);
        else ctx.buf.append("\"\"");
        return true;
    }

    // xmlListWalk(list, xmlC14NPrintNamespacesWalker, ctx)
    private static void printNamespacesList(SortedList<XmlNs> list, Ctx ctx)
    {
        for (XmlNs ns : list.items)
        {
            if (!printNamespaces(ns.prefix(), ns.uri(), ctx)) break;
        }
    }

    /**
     * Prints out canonical namespace axis of the current node to the
     * buffer from C14N context as follows
     *
     * Canonical XML v 1.0 (http://www.w3.org/TR/xml-c14n)
     *
     * Namespace Axis
     * Consider a list L containing only namespace nodes in the
     * axis and in the node-set in lexicographic order (ascending). To begin
     * processing L, if the first node is not the default namespace node (a node
     * with no namespace URI and no local name), then generate a space followed
     * by xmlns="" if and only if the following conditions are met:
     *    - the element E that owns the axis is in the node-set
     *    - The nearest ancestor element of E in the node-set has a default
     *      namespace node in the node-set (default namespace nodes always
     *      have non-empty values in XPath)
     * The latter condition eliminates unnecessary occurrences of xmlns="" in
     * the canonical form since an element only receives an xmlns="" if its
     * default namespace is empty and if it has an immediate parent in the
     * canonical form that has a non-empty default namespace. To finish
     * processing  L, simply process every namespace node in L, except omit
     * namespace node with local name xml, which defines the xml prefix,
     * if its string value is http://www.w3.org/XML/1998/namespace.
     */
    // xmlC14NProcessNamespacesAxis
    private static int processNamespacesAxis(Ctx ctx, XmlElement cur, boolean visible)
    {
        boolean already_rendered;
        boolean has_empty_ns = false;

        // Create a sorted list to store element namespaces.
        SortedList<XmlNs> list = new SortedList<>(XmlC14n::nsCompare);

        // Check all namespaces.
        for (XmlNode n = cur; n instanceof XmlElement e; n = n.parent())
        {
            for (XmlNs ns : e.nsDefs())
            {
                XmlNs tmp = searchNs(cur, ns.prefix());

                if (tmp == ns && !isXmlNs(ns) && isVisible(ctx, null, ns, cur))
                {
                    already_rendered = visibleNsStackFind(ctx.ns_rendered, ns.prefix(), ns.uri());
                    if (visible)
                    {
                        visibleNsStackAdd(ctx.ns_rendered, ns, cur);
                    }
                    if (!already_rendered)
                    {
                        list.insert(ns);
                    }
                    if (strlen(ns.prefix()) == 0)
                    {
                        has_empty_ns = true;
                    }
                }
            }
        }

        /* If the first node is not the default namespace node (a node with no
           namespace URI and no local name), then generate a space followed by
           xmlns="" if and only if the following conditions are met:
            - the element E that owns the axis is in the node-set
            - the nearest ancestor element of E in the node-set has a default
              namespace node in the node-set (default namespace nodes always
              have non-empty values in XPath) */
        if (visible && !has_empty_ns)
        {
            if (!visibleNsStackFind(ctx.ns_rendered, null, null))
            {
                printNamespaces(null, null, ctx);
            }
        }

        // Print out all elements from list.
        printNamespacesList(list, ctx);
        return 0;
    }

    /**
     * Prints out exclusive canonical namespace axis of the current node to the
     * buffer from C14N context as follows
     *
     * Exclusive XML Canonicalization
     * http://www.w3.org/TR/xml-exc-c14n
     *
     * If the element node is in the XPath subset then output the node in
     * accordance with Canonical XML except for namespace nodes which are
     * rendered as follows:
     *
     * 1. Render each namespace node iff:
     *    * it is visibly utilized by the immediate parent element or one of
     *      its attributes, or is present in InclusiveNamespaces PrefixList, and
     *    * its prefix and value do not appear in ns_rendered. ns_rendered is
     *      obtained by popping the state stack in order to obtain a list of
     *      prefixes and their values which have already been rendered by
     *      an output ancestor of the namespace node's parent element.
     * 2. Append the rendered namespace node to the list ns_rendered of namespace
     * nodes rendered by output ancestors. Push ns_rendered on state stack and
     * recurse.
     * 3. After the recursion returns, pop thestate stack.
     */
    // xmlExcC14NProcessNamespacesAxis
    private static int excProcessNamespacesAxis(Ctx ctx, XmlElement cur, boolean visible)
    {
        XmlNs ns;
        boolean already_rendered;
        boolean has_empty_ns = false;
        boolean has_visibly_utilized_empty_ns = false;
        boolean has_empty_ns_in_inclusive_list = false;

        if (!isExclusive(ctx))
        {
            errParam(ctx);
            return -1;
        }

        // Create a sorted list to store element namespaces.
        SortedList<XmlNs> list = new SortedList<>(XmlC14n::nsCompare);

        /* Process inclusive namespaces: all namespace nodes appearing on inclusive ns list are
           handled as provided in Canonical XML. */
        if (ctx.inclusive_ns_prefixes != null)
        {
            for (String p : ctx.inclusive_ns_prefixes)
            {
                String prefix = p;
                // Special values for namespace with empty prefix.
                if (xmlStrEqual(prefix, "#default") || xmlStrEqual(prefix, ""))
                {
                    prefix = null;
                    has_empty_ns_in_inclusive_list = true;
                }

                ns = searchNs(cur, prefix);
                if (ns != null && !isXmlNs(ns) && isVisible(ctx, null, ns, cur))
                {
                    already_rendered = visibleNsStackFind(ctx.ns_rendered, ns.prefix(), ns.uri());
                    if (visible)
                    {
                        visibleNsStackAdd(ctx.ns_rendered, ns, cur);
                    }
                    if (!already_rendered)
                    {
                        list.insert(ns);
                    }
                    if (strlen(ns.prefix()) == 0)
                    {
                        has_empty_ns = true;
                    }
                }
            }
        }

        // Add node namespace.
        if (cur.ns() != null)
        {
            ns = cur.ns();
        }
        else
        {
            ns = searchNs(cur, null);
            has_visibly_utilized_empty_ns = true;
        }
        if (ns != null && !isXmlNs(ns))
        {
            if (visible && isVisible(ctx, null, ns, cur))
            {
                if (!excVisibleNsStackFind(ctx.ns_rendered, ns.prefix(), ns.uri(), ctx))
                {
                    list.insert(ns);
                }
            }
            if (visible)
            {
                visibleNsStackAdd(ctx.ns_rendered, ns, cur);
            }
            if (strlen(ns.prefix()) == 0)
            {
                has_empty_ns = true;
            }
        }

        // Add attributes.
        for (XmlAttr attr : cur.attributes())
        {
            /* We need to check that attribute is visible and has non default namespace
               (XML Namespaces: "default namespaces do not apply directly to attributes"). */
            XmlNs ans = attr.ns();
            if (ans != null && !isXmlNs(ans) && isVisible(ctx, attr, null, cur))
            {
                already_rendered = excVisibleNsStackFind(ctx.ns_rendered, ans.prefix(), ans.uri(), ctx);
                visibleNsStackAdd(ctx.ns_rendered, ans, cur);
                if (!already_rendered && visible)
                {
                    list.insert(ans);
                }
                if (strlen(ans.prefix()) == 0)
                {
                    has_empty_ns = true;
                }
            }
            else if (ans != null && strlen(ans.prefix()) == 0 && strlen(ans.uri()) == 0)
            {
                has_visibly_utilized_empty_ns = true;
            }
        }

        // Process xmlns="".
        if (visible && has_visibly_utilized_empty_ns && !has_empty_ns && !has_empty_ns_in_inclusive_list)
        {
            already_rendered = excVisibleNsStackFind(ctx.ns_rendered, null, null, ctx);
            if (!already_rendered)
            {
                printNamespaces(null, null, ctx);
            }
        }
        else if (visible && !has_empty_ns && has_empty_ns_in_inclusive_list)
        {
            if (!visibleNsStackFind(ctx.ns_rendered, null, null))
            {
                printNamespaces(null, null, ctx);
            }
        }

        // Print out all elements from list.
        printNamespacesList(list, ctx);
        return 0;
    }

    /** Checks whether the attribute is in the predefined xml namespace. */
    // xmlC14NIsXmlAttr
    private static boolean isXmlAttr(Attr attr)
    {
        return attr.ns != null && isXmlNs(attr.ns);
    }

    /** Compares two attributes. */
    // xmlC14NAttrsCompare
    private static int attrsCompare(Attr attr1, Attr attr2)
    {
        int ret;

        // Simple cases.
        if (attr1 == attr2) return 0;
        if (attr1 == null) return -1;
        if (attr2 == null) return 1;
        if (attr1.ns == attr2.ns)
        {
            return xmlStrcmp(attr1.name, attr2.name);
        }

        /* Attributes in the default namespace are first because the default namespace is not
           applied to unqualified attributes. */
        if (attr1.ns == null) return -1;
        if (attr2.ns == null) return 1;
        if (attr1.ns.prefix() == null) return -1;
        if (attr2.ns.prefix() == null) return 1;

        ret = xmlStrcmp(attr1.ns.uri(), attr2.ns.uri());
        if (ret == 0)
        {
            ret = xmlStrcmp(attr1.name, attr2.name);
        }
        return ret;
    }

    /** The value of an attribute with the entity references expanded (xmlNodeListGetString). */
    private static String attrValue(Attr attr)
    {
        if (attr.value != null) return attr.value;
        return attr.attr.value();
    }

    private static Attr newAttr(XmlAttr attr)
    {
        return new Attr(attr, attr.ns(), attr.name(), null);
    }

    /** Prints out canonical attribute of the current node to the buffer. */
    // xmlC14NPrintAttrs
    private static boolean printAttrs(Attr attr, Ctx ctx)
    {
        ctx.buf.append(' ');
        if (attr.ns != null && strlen(attr.ns.prefix()) > 0)
        {
            ctx.buf.append(attr.ns.prefix()).append(':');
        }
        ctx.buf.append(attr.name).append("=\"");

        String value = attrValue(attr);
        if (value != null)
        {
            ctx.buf.append(c11nNormalizeString(value, XMLC14N_NORMALIZE_ATTR));
        }
        ctx.buf.append('"');
        return true;
    }

    /** xmlHasNsProp(cur, name, ns) */
    private static XmlAttr hasNsProp(XmlNode cur, String name, String ns)
    {
        if (!(cur instanceof XmlElement e)) return null;
        for (XmlAttr a : e.attributes())
        {
            XmlNs ans = a.ns();
            if (!xmlStrEqual(a.name(), name)) continue;
            if (ns == null ? ans == null : (ans != null && xmlStrEqual(ans.uri(), ns))) return a;
        }
        return null;
    }

    /** Finds an attribute in a hidden parent node, null if not found. */
    // xmlC14NFindHiddenParentAttr
    private static XmlAttr findHiddenParentAttr(Ctx ctx, XmlNode cur, String name, String ns)
    {
        while (cur != null && !isVisible(ctx, cur, null, cur.parent()))
        {
            XmlAttr res = hasNsProp(cur, name, ns);
            if (res != null) return res;
            cur = cur.parent();
        }
        return null;
    }

    /** Fixes up the xml:base attribute, returns the new attribute (value set) or null. */
    // xmlC14NFixupBaseAttr
    private static Attr fixupBaseAttr(Ctx ctx, XmlAttr xml_base_attr)
    {
        if (xml_base_attr == null || xml_base_attr.element() == null)
        {
            errParam(ctx);
            return null;
        }

        // Start from current value.
        String res = xml_base_attr.value();

        // Go up the stack until we find a node that we rendered already.
        XmlNode cur = xml_base_attr.element().parent();
        while (cur != null && !isVisible(ctx, cur, null, cur.parent()))
        {
            XmlAttr attr = hasNsProp(cur, "base", XML_XML_NAMESPACE);
            if (attr != null)
            {
                // Get attr value.
                String tmp_str = attr.value();

                /* We need to add '/' if our current base uri ends with '..' or '.'
                   to ensure that we are forced to go "up" all the time. */
                byte[] u8 = XmlUri.toUtf8(tmp_str);
                int tmp_str_len = u8.length;
                if (tmp_str_len > 1 && u8[tmp_str_len - 2] == '.')
                {
                    tmp_str = tmp_str + "/";
                }

                // Build uri.
                int[] code = { 0 };
                String tmp_str2 = XmlUri.buildSafe(res, tmp_str, code);
                if (code[0] != 0 || tmp_str2 == null)
                {
                    if (code[0] < 0) err(ctx, "Memory allocation failed\n");
                    else err(ctx, "processing xml:base attribute - can't construct uri");
                    return null;
                }

                // Cleanup and set the new res.
                res = tmp_str2;
            }

            // Next.
            cur = cur.parent();
        }

        // Check if result uri is empty or not.
        if (res == null || res.isEmpty())
        {
            return null;
        }

        // Create and return the new attribute node.
        return new Attr(null, xml_base_attr.ns(), "base", res);
    }

    /**
     * Prints out canonical attribute axis of the current node to the
     * buffer from C14N context as follows
     *
     * Canonical XML v 1.0 (http://www.w3.org/TR/xml-c14n)
     *
     * Attribute Axis
     * In lexicographic order (ascending), process each node that
     * is in the element's attribute axis and in the node-set.
     *
     * The processing of an element node E MUST be modified slightly
     * when an XPath node-set is given as input and the element's
     * parent is omitted from the node-set.
     *
     * Exclusive XML Canonicalization v 1.0 (http://www.w3.org/TR/xml-exc-c14n)
     *
     * Canonical XML applied to a document subset requires the search of the
     * ancestor nodes of each orphan element node for attributes in the xml
     * namespace, such as xml:lang and xml:space. These are copied into the
     * element node except if a declaration of the same attribute is already
     * in the attribute axis of the element (whether or not it is included in
     * the document subset). This search and copying are omitted from the
     * Exclusive XML Canonicalization method.
     */
    // xmlC14NProcessAttrsAxis
    private static int processAttrsAxis(Ctx ctx, XmlElement cur, boolean parent_visible)
    {
        // Special processing for 1.1 spec.
        XmlAttr xml_base_attr = null;
        XmlAttr xml_lang_attr = null;
        XmlAttr xml_space_attr = null;

        // Create a sorted list to store element attributes.
        SortedList<Attr> list = new SortedList<>(XmlC14n::attrsCompare);

        switch (ctx.mode)
        {
        case MODE_1_0:
            /* The processing of an element node E MUST be modified slightly when an XPath node-set is
               given as input and the element's parent is omitted from the node-set. The method for processing
               the attribute axis of an element E in the node-set is enhanced. All element nodes along E's
               ancestor axis are examined for nearest occurrences of attributes in the xml namespace, such
               as xml:lang and xml:space (whether or not they are in the node-set). From this list of attributes,
               remove any that are in E's attribute axis (whether or not they are in the node-set). Then,
               lexicographically merge this attribute list with the nodes of E's attribute axis that are in
               the node-set. The result of visiting the attribute axis is computed by processing the attribute
               nodes in this merged attribute list. */

            // Add all visible attributes from current node.
            for (XmlAttr attr : cur.attributes())
            {
                // Check that attribute is visible.
                if (isVisible(ctx, attr, null, cur))
                {
                    list.insert(newAttr(attr));
                }
            }

            // Handle xml attributes.
            if (parent_visible && cur.parent() != null && !isVisible(ctx, cur.parent(), null, cur.parent().parent()))
            {
                // If XPath node-set is not specified then the parent is always visible!
                XmlNode tmp = cur.parent();
                while (tmp instanceof XmlElement te)
                {
                    for (XmlAttr attr : te.attributes())
                    {
                        Attr probe = newAttr(attr);
                        if (isXmlAttr(probe))
                        {
                            if (list.search(probe) == null)
                            {
                                list.insert(probe);
                            }
                        }
                    }
                    tmp = tmp.parent();
                }
            }
            break;

        case MODE_EXCLUSIVE_1_0:
            /* Attributes in the XML namespace, such as xml:lang and xml:space
               are not imported into orphan nodes of the document subset. */

            // Add all visible attributes from current node.
            for (XmlAttr attr : cur.attributes())
            {
                // Check that attribute is visible.
                if (isVisible(ctx, attr, null, cur))
                {
                    list.insert(newAttr(attr));
                }
            }
            // Do nothing special for xml attributes.
            break;

        case MODE_1_1:
            /* The processing of an element node E MUST be modified slightly when an XPath node-set is
               given as input and some of the element's ancestors are omitted from the node-set.

               Simple inheritable attributes are attributes that have a value that requires at most a simple
               redeclaration. This redeclaration is done by supplying a new value in the child axis. The
               redeclaration of a simple inheritable attribute A contained in one of E's ancestors is done
               by supplying a value to an attribute Ae inside E with the same name. Simple inheritable attributes
               are xml:lang and xml:space.

               The method for processing the attribute axis of an element E in the node-set is hence enhanced.
               All element nodes along E's ancestor axis are examined for the nearest occurrences of simple
               inheritable attributes in the xml namespace, such as xml:lang and xml:space (whether or not they
               are in the node-set). From this list of attributes, any simple inheritable attributes that are
               already in E's attribute axis (whether or not they are in the node-set) are removed. Then,
               lexicographically merge this attribute list with the nodes of E's attribute axis that are in
               the node-set. The result of visiting the attribute axis is computed by processing the attribute
               nodes in this merged attribute list.

               The xml:id attribute is not a simple inheritable attribute and no processing of these attributes is
               performed.

               The xml:base attribute is not a simple inheritable attribute and requires special processing beyond
               a simple redeclaration.

               Attributes in the XML namespace other than xml:base, xml:id, xml:lang, and xml:space MUST be processed
               as ordinary attributes. */

            // Add all visible attributes from current node.
            for (XmlAttr attr : cur.attributes())
            {
                Attr probe = newAttr(attr);
                // Special processing for XML attribute kiks in only when we have invisible parents.
                if (!parent_visible || !isXmlAttr(probe))
                {
                    // Check that attribute is visible.
                    if (isVisible(ctx, attr, null, cur))
                    {
                        list.insert(probe);
                    }
                }
                else
                {
                    boolean matched = false;

                    // Check for simple inheritance attributes.
                    if (!matched && xml_lang_attr == null && xmlStrEqual(attr.name(), "lang"))
                    {
                        xml_lang_attr = attr;
                        matched = true;
                    }
                    if (!matched && xml_space_attr == null && xmlStrEqual(attr.name(), "space"))
                    {
                        xml_space_attr = attr;
                        matched = true;
                    }

                    // Check for base attr.
                    if (!matched && xml_base_attr == null && xmlStrEqual(attr.name(), "base"))
                    {
                        xml_base_attr = attr;
                        matched = true;
                    }

                    // Otherwise, it is a normal attribute, so just check if it is visible.
                    if (!matched && isVisible(ctx, attr, null, cur))
                    {
                        list.insert(probe);
                    }
                }
            }

            // Special processing for XML attribute kiks in only when we have invisible parents.
            if (parent_visible)
            {
                // Simple inheritance attributes - copy.
                if (xml_lang_attr == null)
                {
                    xml_lang_attr = findHiddenParentAttr(ctx, cur.parent(), "lang", XML_XML_NAMESPACE);
                }
                if (xml_lang_attr != null)
                {
                    list.insert(newAttr(xml_lang_attr));
                }
                if (xml_space_attr == null)
                {
                    xml_space_attr = findHiddenParentAttr(ctx, cur.parent(), "space", XML_XML_NAMESPACE);
                }
                if (xml_space_attr != null)
                {
                    list.insert(newAttr(xml_space_attr));
                }

                // Base uri attribute - fix up.
                if (xml_base_attr == null)
                {
                    // If we don't have base uri attribute, check if we have a "hidden" one above.
                    xml_base_attr = findHiddenParentAttr(ctx, cur.parent(), "base", XML_XML_NAMESPACE);
                }
                if (xml_base_attr != null)
                {
                    Attr fixed = fixupBaseAttr(ctx, xml_base_attr);
                    if (fixed != null)
                    {
                        list.insert(fixed);
                    }
                }
            }
            break;
        default:
            break;
        }

        // Print out all elements from list.
        for (Attr a : list.items)
        {
            if (!printAttrs(a, ctx)) break;
        }
        return 0;
    }

    /** Checks that current element node has no relative namespaces defined, 0 if so or -1 otherwise. */
    // xmlC14NCheckForRelativeNamespaces
    private static int checkForRelativeNamespaces(Ctx ctx, XmlElement cur)
    {
        for (XmlNs ns : cur.nsDefs())
        {
            if (strlen(ns.uri()) > 0)
            {
                XmlUri[] uri = { null };
                int code = XmlUri.parseSafe(ns.uri(), uri);
                if (uri[0] == null)
                {
                    if (code < 0) err(ctx, "Memory allocation failed\n");
                    else err(ctx, "parsing namespace uri");
                    return -1;
                }
                if (strlen(uri[0].scheme) == 0)
                {
                    errRelativeNamespace(ctx, uri[0].scheme);
                    return -1;
                }
            }
        }
        return 0;
    }

    private static void writeQName(Ctx ctx, XmlElement cur)
    {
        XmlNs ns = cur.ns();
        if (ns != null && strlen(ns.prefix()) > 0)
        {
            ctx.buf.append(ns.prefix()).append(':');
        }
        ctx.buf.append(cur.name());
    }

    /**
     * Canonical XML v 1.0 (http://www.w3.org/TR/xml-c14n)
     *
     * Element Nodes
     * If the element is not in the node-set, then the result is obtained
     * by processing the namespace axis, then the attribute axis, then
     * processing the child nodes of the element that are in the node-set
     * (in document order). If the element is in the node-set, then the result
     * is an open angle bracket (&lt;), the element QName, the result of
     * processing the namespace axis, the result of processing the attribute
     * axis, a close angle bracket (&gt;), the result of processing the child
     * nodes of the element that are in the node-set (in document order), an
     * open angle bracket, a forward slash (/), the element QName, and a close
     * angle bracket.
     */
    // xmlC14NProcessElementNode
    private static int processElementNode(Ctx ctx, XmlElement cur, boolean visible)
    {
        int ret;
        VisibleNsStack state = new VisibleNsStack();
        boolean parent_is_doc = false;

        /* Check relative relative namespaces: implementations of XML canonicalization MUST report an
           operation failure on documents containing relative namespace URIs. */
        if (checkForRelativeNamespaces(ctx, cur) < 0) return -1;

        // Save ns_rendered stack position.
        visibleNsStackSave(ctx.ns_rendered, state);

        if (visible)
        {
            if (ctx.parent_is_doc)
            {
                // Save this flag into the stack.
                parent_is_doc = ctx.parent_is_doc;
                ctx.parent_is_doc = false;
                ctx.pos = XMLC14N_INSIDE_DOCUMENT_ELEMENT;
            }
            ctx.buf.append('<');
            writeQName(ctx, cur);
        }

        if (!isExclusive(ctx)) ret = processNamespacesAxis(ctx, cur, visible);
        else ret = excProcessNamespacesAxis(ctx, cur, visible);
        if (ret < 0) return -1;
        if (visible)
        {
            visibleNsStackShift(ctx.ns_rendered);
        }

        ret = processAttrsAxis(ctx, cur, visible);
        if (ret < 0) return -1;

        if (visible)
        {
            ctx.buf.append('>');
        }
        if (cur.firstChild() != null)
        {
            ret = processNodeList(ctx, cur.firstChild());
            if (ret < 0) return -1;
        }
        if (visible)
        {
            ctx.buf.append("</");
            writeQName(ctx, cur);
            ctx.buf.append('>');
            if (parent_is_doc)
            {
                // Restore this flag from the stack for next node.
                ctx.parent_is_doc = parent_is_doc;
                ctx.pos = XMLC14N_AFTER_DOCUMENT_ELEMENT;
            }
        }

        // Restore ns_rendered stack position.
        visibleNsStackRestore(ctx.ns_rendered, state);
        return 0;
    }

    // xmlC14NProcessNode
    private static int processNode(Ctx ctx, XmlNode cur)
    {
        int ret = 0;
        boolean visible = isVisible(ctx, cur, null, cur.parent());
        switch (cur.type())
        {
        case ELEMENT:
            ret = processElementNode(ctx, (XmlElement)cur, visible);
            break;
        case CDATA:
        case TEXT:
            /* Text Nodes
               the string value, except all ampersands are replaced
               by &amp;, all open angle brackets (<) are replaced by &lt;, all closing
               angle brackets (>) are replaced by &gt;, and all #xD characters are
               replaced by &#xD;. */
            // Cdata sections are processed as text nodes.
            if (visible && cur.content() != null)
            {
                ctx.buf.append(c11nNormalizeString(cur.content(), XMLC14N_NORMALIZE_TEXT));
            }
            break;
        case PI:
            /* Processing Instruction (PI) Nodes-
               The opening PI symbol (<?), the PI target name of the node,
               a leading space and the string value if it is not empty, and
               the closing PI symbol (?>). If the string value is empty,
               then the leading space is not added. Also, a trailing #xA is
               rendered after the closing PI symbol for PI children of the
               root node with a lesser document order than the document
               element, and a leading #xA is rendered before the opening PI
               symbol of PI children of the root node with a greater document
               order than the document element. */
            if (visible)
            {
                if (ctx.pos == XMLC14N_AFTER_DOCUMENT_ELEMENT) ctx.buf.append("\n<?");
                else ctx.buf.append("<?");

                ctx.buf.append(cur.name());
                if (cur.content() != null && !cur.content().isEmpty())
                {
                    ctx.buf.append(' ');
                    ctx.buf.append(c11nNormalizeString(cur.content(), XMLC14N_NORMALIZE_PI));
                }

                if (ctx.pos == XMLC14N_BEFORE_DOCUMENT_ELEMENT) ctx.buf.append("?>\n");
                else ctx.buf.append("?>");
            }
            break;
        case COMMENT:
            /* Comment Nodes
               Nothing if generating canonical XML without  comments. For
               canonical XML with comments, generate the opening comment
               symbol (<!--), the string value of the node, and the
               closing comment symbol (-->). Also, a trailing #xA is rendered
               after the closing comment symbol for comment children of the
               root node with a lesser document order than the document
               element, and a leading #xA is rendered before the opening
               comment symbol of comment children of the root node with a
               greater document order than the document element. (Comment
               children of the root node represent comments outside of the
               top-level document element and outside of the document type
               declaration). */
            if (visible && ctx.with_comments)
            {
                if (ctx.pos == XMLC14N_AFTER_DOCUMENT_ELEMENT) ctx.buf.append("\n<!--");
                else ctx.buf.append("<!--");

                if (cur.content() != null)
                {
                    ctx.buf.append(c11nNormalizeString(cur.content(), XMLC14N_NORMALIZE_COMMENT));
                }

                if (ctx.pos == XMLC14N_BEFORE_DOCUMENT_ELEMENT) ctx.buf.append("-->\n");
                else ctx.buf.append("-->");
            }
            break;
        case DOCUMENT:
        case HTML_DOCUMENT:
            if (cur.firstChild() != null)
            {
                ctx.pos = XMLC14N_BEFORE_DOCUMENT_ELEMENT;
                ctx.parent_is_doc = true;
                ret = processNodeList(ctx, cur.firstChild());
            }
            break;

        case ATTRIBUTE:
            errInvalidNode(ctx, "XML_ATTRIBUTE_NODE", "processing node");
            return -1;
        case NAMESPACE:
            errInvalidNode(ctx, "XML_NAMESPACE_DECL", "processing node");
            return -1;
        case ENTITY_REF:
            /* Not in libxml2: the dom keeps a character reference as a node (xmq does), it is text
               with the character. libxml2 has no such nodes since its parser always decodes them. */
            if (cur.name() != null && cur.name().startsWith("#"))
            {
                if (visible)
                {
                    ctx.buf.append(c11nNormalizeString(cur.textContent(), XMLC14N_NORMALIZE_TEXT));
                }
                break;
            }
            errInvalidNode(ctx, "XML_ENTITY_REF_NODE", "processing node");
            return -1;

        case DTD:
        case NOTATION_DECL:
        case ELEMENT_DECL:
        case ATTRIBUTE_DECL:
        case ENTITY_DECL:
        case PE_REF:
            // Should be ignored according to "W3C Canonical XML".
            break;
        default:
            errUnknownNode(ctx, cur.type().ordinal(), "processing node");
            return -1;
        }

        return ret;
    }

    /** Processes all nodes in the row starting from cur. */
    // xmlC14NProcessNodeList
    private static int processNodeList(Ctx ctx, XmlNode cur)
    {
        int ret;
        for (ret = 0; cur != null && ret >= 0; cur = cur.next())
        {
            ret = processNode(ctx, cur);
        }
        return ret;
    }

    /** Creates new C14N context object to store C14N parameters. */
    // xmlC14NNewCtx
    private static Ctx newCtx(XmlDocument doc, IsVisibleCallback is_visible_callback, int mode,
                              String[] inclusive_ns_prefixes, boolean with_comments, StringBuilder buf,
                              StringBuilder errors)
    {
        Ctx ctx = new Ctx();

        // Initialize C14N context.
        ctx.doc = doc;
        ctx.with_comments = with_comments;
        ctx.is_visible_callback = is_visible_callback;
        ctx.buf = buf;
        ctx.parent_is_doc = true;
        ctx.pos = XMLC14N_BEFORE_DOCUMENT_ELEMENT;
        ctx.errors = errors;
        ctx.ns_rendered = visibleNsStackCreate();

        // Set "mode" flag and remember list of inclusive prefixes for exclusive c14n.
        ctx.mode = mode;
        if (isExclusive(ctx))
        {
            ctx.inclusive_ns_prefixes = inclusive_ns_prefixes;
        }
        return ctx;
    }

    /**
     * Canonicalizes the document, like libxml2 xmlC14NExecute (xml_c14n_execute).
     * @param doc The document.
     * @param is_visible_callback Decides which nodes are output, null for all.
     * @param mode MODE_1_0, MODE_EXCLUSIVE_1_0 or MODE_1_1.
     * @param inclusive_ns_prefixes The inclusive prefixes of exclusive c14n, or null.
     * @param with_comments Keep the comments.
     * @param buf Receives the canonical xml.
     * @param errors Receives the error messages.
     * @return The number of utf-8 bytes written, or -1 on an error.
     */
    // xmlC14NExecute
    public static int execute(XmlDocument doc, IsVisibleCallback is_visible_callback, int mode,
                              String[] inclusive_ns_prefixes, boolean with_comments, StringBuilder buf,
                              StringBuilder errors)
    {
        if (buf == null || doc == null)
        {
            errFull(null, errors, "Invalid argument\n");
            return -1;
        }

        // For backward compatibility, we have to have "mode" as "int" and here we check that user gives valid value.
        if (mode != MODE_1_0 && mode != MODE_EXCLUSIVE_1_0 && mode != MODE_1_1)
        {
            errFull(null, errors, "Invalid argument\n");
            return -1;
        }

        int start = buf.length();
        Ctx ctx = newCtx(doc, is_visible_callback, mode, inclusive_ns_prefixes, with_comments, buf, errors);

        /* Root Node
           The root node is the parent of the top-level document element. The
           result of processing each of its child nodes that is in the node-set
           in document order. The root node does not generate a byte order mark,
           XML declaration, nor anything from within the document type
           declaration. */
        XmlNode children = doc.firstChild();
        if (children != null)
        {
            int ret = processNodeList(ctx, children);
            if (ret < 0) return -1;
        }

        // The number of bytes written.
        return XmlUri.toUtf8(buf.substring(start)).length;
    }

    /**
     * Canonicalizes the document or the XPath node set, like libxml2 xmlC14NDocDumpMemory.
     * @param doc The document.
     * @param nodes The node set of an XPath result, or null for the whole document.
     * @param mode MODE_1_0, MODE_EXCLUSIVE_1_0 or MODE_1_1.
     * @param inclusive_ns_prefixes The inclusive prefixes of exclusive c14n, or null.
     * @param with_comments Keep the comments.
     * @param errors Receives the error messages.
     * @return The canonical xml, or null on an error.
     */
    // xmlC14NDocDumpMemory
    public static String docDumpMemory(XmlDocument doc, List<XmlNode> nodes, int mode, String[] inclusive_ns_prefixes,
                                       boolean with_comments, StringBuilder errors)
    {
        StringBuilder buf = new StringBuilder();
        IsVisibleCallback set = nodes == null ? null : new NodeSet(nodes);
        // xmlC14NDocSaveTo with xmlC14NIsNodeInNodeset when there is a node set.
        int ret = execute(doc, set, mode, inclusive_ns_prefixes, with_comments, buf, errors);
        if (ret < 0) return null;
        return buf.toString();
    }

    /**
     * Converts a string to a canonical (normalized) format. The code is stolen
     * from xmlEscapeText. Added normalization of \x09, \x0a, \x0A and the mode parameter.
     */
    // xmlC11NNormalizeString
    private static String c11nNormalizeString(String input, int mode)
    {
        StringBuilder out = new StringBuilder(input.length() + 16);
        for (int i = 0; i < input.length(); i++)
        {
            char cur = input.charAt(i);
            if (cur == '<' && (mode == XMLC14N_NORMALIZE_ATTR || mode == XMLC14N_NORMALIZE_TEXT))
            {
                out.append("&lt;");
            }
            else if (cur == '>' && mode == XMLC14N_NORMALIZE_TEXT)
            {
                out.append("&gt;");
            }
            else if (cur == '&' && (mode == XMLC14N_NORMALIZE_ATTR || mode == XMLC14N_NORMALIZE_TEXT))
            {
                out.append("&amp;");
            }
            else if (cur == '"' && mode == XMLC14N_NORMALIZE_ATTR)
            {
                out.append("&quot;");
            }
            else if (cur == '\t' && mode == XMLC14N_NORMALIZE_ATTR)
            {
                out.append("&#x9;");
            }
            else if (cur == '\n' && mode == XMLC14N_NORMALIZE_ATTR)
            {
                out.append("&#xA;");
            }
            else if (cur == '\r')
            {
                out.append("&#xD;");
            }
            else
            {
                out.append(cur);
            }
        }
        return out.toString();
    }

    // Printing (xmq.c xmq_print_xml_c14n) ////////////////////////////////////////////////

    /** True if the subtree has an entity reference that is not a character reference. */
    // xmq_c14n_has_entity_refs
    private static boolean hasEntityRefs(XmlNode node)
    {
        if (node.type() == XMQNodeType.ENTITY_REF)
        {
            String name = node.name();
            if (name == null || !name.startsWith("#")) return true;
        }
        if (node.type() == XMQNodeType.DTD) return false;
        if (node instanceof XmlElement e)
        {
            for (XmlAttr a : e.attributes())
            {
                if (hasEntityRefs(a)) return true;
            }
        }
        for (XmlNode c = node.firstChild(); c != null; c = c.next())
        {
            if (hasEntityRefs(c)) return true;
        }
        return false;
    }

    /** Add the attributes defaulted in the dtd to the elements below node, as the parser does with
        DTDATTR: canonical xml includes them. */
    // xmq_c14n_add_dtd_defaults
    private static void addDtdDefaults(XmlDtd dtd, XmlNode node)
    {
        if (node instanceof XmlElement e)
        {
            String qname = e.ns() != null && e.ns().prefix() != null ? e.ns().prefix() + ":" + e.name() : e.name();
            for (XmlNode d = dtd.firstChild(); d != null; d = d.next())
            {
                if (d.type() != XMQNodeType.ATTRIBUTE_DECL) continue;
                XmlDtdDecl decl = (XmlDtdDecl)d;
                String value = decl.defaultValue();
                String text = decl.text();
                String attr = decl.name();
                if (value == null || text == null || attr == null || !text.startsWith("<!ATTLIST ")) continue;
                // The text is <!ATTLIST element attr ..., compare the element qname.
                if (!text.startsWith(qname + " ", 10)) continue;
                if (attr.equals("xmlns") || attr.startsWith("xmlns:")) continue;
                int colon = attr.indexOf(':');
                String local = colon >= 0 ? attr.substring(colon + 1) : attr;
                XmlNs ans = null;
                if (colon >= 0) ans = e.searchNs(attr.substring(0, colon));
                if (hasNsProp(e, local, ans != null ? ans.uri() : null) != null) continue;
                XmlAttr a = new XmlAttr(local, value);
                if (ans != null) a.setNs(ans);
                e.addAttribute(a);
            }
        }
        for (XmlNode c = node.firstChild(); c != null; c = c.next())
        {
            if (c instanceof XmlElement) addDtdDefaults(dtd, c);
        }
    }

    /**
     * Print the canonical xml of the document (to-xml --c14n, xmqSetCanonical): the entities are
     * expanded and the dtd default attributes added in a copy, the document is not changed.
     * @param doc The document.
     * @param mode MODE_1_0, MODE_EXCLUSIVE_1_0 or MODE_1_1.
     * @param with_comments Keep the comments.
     * @param inclusive_prefixes Space or comma separated prefixes for exclusive c14n, or null.
     * @param source The source name for messages.
     * @param input_size The size of the parsed input, for the entity amplification limit.
     * @return The canonical xml.
     * @throws XmlParseException With the message when the document cannot be canonicalized.
     */
    // xmq_print_xml_c14n
    public static String printCanonical(XmlDocument doc, int mode, boolean with_comments, String inclusive_prefixes,
                                        String source, long input_size) throws XmlParseException
    {
        XmlDocument dom = doc;
        if (doc.intSubset() != null || hasEntityRefs(doc))
        {
            // Expand the entities and add the dtd default attributes in a copy, printing does not
            // change the document.
            XmlDocument copy = new XmlDocument();
            for (XmlNode c = doc.firstChild(); c != null; c = c.next())
            {
                XmlNode n = XmlDomApi.nodeCopy(copy, c, true);
                copy.appendRaw(n);
                if (n instanceof XmlDtd d) copy.setIntSubsetRef(d);
            }
            try
            {
                XmlEntityExpander.expand(copy, null, input_size, XmlParser.NOCDATA, source);
            }
            catch (XmlParseException e)
            {
                String msg = e.error != null ? e.error : "entity expansion failed";
                throw new XmlParseException("xmq: c14n: " + msg + (msg.endsWith("\n") ? "" : "\n"), msg, 0);
            }
            if (copy.intSubset() != null)
            {
                for (XmlNode c = copy.firstChild(); c != null; c = c.next())
                {
                    if (c instanceof XmlElement) addDtdDefaults(copy.intSubset(), c);
                }
            }
            dom = copy;
        }

        String[] list = null;
        if (inclusive_prefixes != null)
        {
            List<String> l = new ArrayList<>();
            for (String t : inclusive_prefixes.split("[ ,]+")) if (!t.isEmpty()) l.add(t);
            list = l.toArray(new String[0]);
        }

        StringBuilder errors = new StringBuilder();
        String out = docDumpMemory(dom, null, mode, list, with_comments, errors);
        if (out == null)
        {
            String msg = errors.length() > 0 ? errors.toString() : "failed";
            throw new XmlParseException("xmq: c14n: " + msg + (msg.endsWith("\n") ? "" : "\n"), msg, 0);
        }
        return out;
    }
}
