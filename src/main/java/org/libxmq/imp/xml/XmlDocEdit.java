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

import static org.libxmq.imp.xml.XmlDomApi.*;

/**
 * Edits of a document that the C version has in xmq.c: replacing entity references
 * (xmqReplaceEntity, xmqReplaceEntityWithNode) and changing the prefix of a namespace
 * declaration (xmqChangePrefix). The code follows the C functions, see their names.
 */
public final class XmlDocEdit
{
    private XmlDocEdit()
    {
    }

    /** The prefix was free or got a counter; the default namespace cannot be used. */
    public static final String DEFAULT_TAKEN = new String("default taken");

    // xmq_text_merge
    private static XmlNode textMerge(XmlNode a, XmlNode b)
    {
        String t = nodeContent(b);
        if (t != null) nodeAppendContent(a, t);
        nodeFree(b);
        return a;
    }

    // is_content_node
    private static boolean isContentNode(XmlNode n)
    {
        int k = nodeKind(n);
        return k == TEXT || k == CDATA;
    }

    // xmq_skip_doctypes
    private static XmlNode skipDoctypes(XmlNode n)
    {
        while (n != null && nodeKind(n) == DTD) n = nodeNext(n);
        return n;
    }

    // xmq_copy_for_ref
    private static XmlNode copyForRef(XmlDocument doc, XmlNode n, boolean in_attribute)
    {
        int kind = nodeKind(n);
        if (!in_attribute || isContentNode(n) || kind == ENTITY_REF) return nodeCopy(doc, n, true);
        if (kind != ELEMENT) return null;
        return nodeNewText(doc, nodeStringValue(n));
    }

    // xmq_replace_ref_with_nodes
    private static XmlNode replaceRefWithNodes(XmlDocument doc, XmlNode ref, XmlNode node_content)
    {
        boolean in_attribute = nodeKind(nodeParent(ref)) == ATTRIBUTE;
        boolean is_document = nodeKind(node_content) == DOCUMENT;
        XmlNode last = ref;
        XmlNode c = is_document ? skipDoctypes(nodeFirstChild(node_content)) : node_content;
        while (c != null)
        {
            XmlNode copy = copyForRef(doc, c, in_attribute);
            if (copy != null)
            {
                nodeAddNextSibling(last, copy);
                if (nodeKind(copy) == ELEMENT) nodeReconcileNs(copy);
                last = copy;
            }
            c = is_document ? skipDoctypes(nodeNext(c)) : null;
        }
        if (last == ref)
        {
            // Nothing to insert, eg an attribute and a file with only a comment.
            last = nodeNewText(doc, "");
            nodeAddNextSibling(ref, last);
        }
        XmlNode first = nodeNext(ref);
        XmlNode before = nodePrev(ref);
        XmlNode after = nodeNext(last);
        nodeUnlink(ref);
        nodeFree(ref);
        // The first and the last text are merged with the texts next to them.
        if (before != null && isContentNode(before) && isContentNode(first))
        {
            boolean only_one = first == last;
            first = textMerge(before, first);
            if (only_one) last = first;
        }
        if (after != null && isContentNode(after) && isContentNode(last)) after = nodeNext(textMerge(last, after));
        return after;
    }

    // xmq_replace_entity
    private static XmlNode replaceEntity(XmlDocument doc, XmlNode node, String entity, String content,
                                         XmlNode node_content, int[] count)
    {
        if (node == null) return null;

        XmlNode next = nodeNext(node);

        if (nodeKind(node) == ENTITY_REF)
        {
            if (nodeName(node).equals(entity))
            {
                count[0]++;
                if (content == null && node_content != null) return replaceRefWithNodes(doc, node, node_content);
                XmlNode new_node = nodeNewText(doc, content != null ? content : "");
                nodeReplace(node, new_node);
                nodeFree(node);
                node = new_node;
                next = nodeNext(node);
            }
            if (nodePrev(node) != null && isContentNode(nodePrev(node)) && isContentNode(node))
            {
                node = textMerge(nodePrev(node), node);
                next = nodeNext(node);

                if (nodeNext(node) != null && isContentNode(nodeNext(node)))
                {
                    node = textMerge(node, nodeNext(node));
                    next = nodeNext(node);
                }
            }
            return next;
        }

        if (node instanceof XmlElement e)
        {
            for (XmlAttr a : e.attributes())
            {
                XmlNode i = nodeFirstChild(attrNode(a));
                while (i != null)
                {
                    i = replaceEntity(doc, i, entity, content, node_content, count);
                }
            }
        }

        XmlNode i = nodeFirstChild(node);
        while (i != null)
        {
            i = replaceEntity(doc, i, entity, content, node_content, count);
        }

        return next;
    }

    /**
     * Replace each reference to an entity, in content and attribute values, with a text, or
     * a copy of a node (xmq_replace_entities).
     * @param doc The document.
     * @param entity The entity name.
     * @param content The text, or null.
     * @param node_content The node to copy when content is null, or null for an empty text.
     *                     A document stands for all its nodes but a doctype.
     * @return The number of replacements.
     */
    public static int replaceEntities(XmlDocument doc, String entity, String content, XmlNode node_content)
    {
        if (doc == null || entity == null) return 0;
        if (node_content != null && nodeKind(node_content) == DOCUMENT)
        {
            // An empty document, or one with only a doctype, is an empty text.
            if (skipDoctypes(nodeFirstChild(node_content)) == null) node_content = null;
        }
        int[] count = new int[1];
        XmlNode i = nodeFirstChild(doc);
        while (i != null)
        {
            replaceEntity(doc, i, entity, content, node_content, count);
            i = nodeNext(i);
        }
        return count[0];
    }

    private static boolean samePrefix(String a, String b)
    {
        return a == null ? b == null : a.equals(b);
    }

    // xmq_prefix_declared_below
    private static boolean prefixDeclaredBelow(XmlNode node, String prefix, XmlNs except)
    {
        for (XmlNode c = nodeFirstChild(node); c != null; c = nodeNext(c))
        {
            if (nodeKind(c) != ELEMENT) continue;
            for (XmlNs d : nodeNsDecls(c))
            {
                if (d == except) continue;
                if (samePrefix(nsPrefix(d), prefix)) return true;
            }
            if (prefixDeclaredBelow(c, prefix, except)) return true;
        }
        return false;
    }

    // xmq_ns_used_by_attribute
    private static boolean nsUsedByAttribute(XmlNode node, XmlNs ns)
    {
        if (node instanceof XmlElement e)
        {
            for (XmlAttr a : e.attributes())
            {
                if (nodeNs(attrNode(a)) == ns) return true;
            }
        }
        for (XmlNode c = nodeFirstChild(node); c != null; c = nodeNext(c))
        {
            if (nodeKind(c) == ELEMENT && nsUsedByAttribute(c, ns)) return true;
        }
        return false;
    }

    // xmq_no_ns_element_reached
    private static boolean noNsElementReached(XmlNode node)
    {
        if (nodeNs(node) == null) return true;
        for (XmlNode c = nodeFirstChild(node); c != null; c = nodeNext(c))
        {
            if (nodeKind(c) != ELEMENT) continue;
            boolean declares_default = false;
            for (XmlNs d : nodeNsDecls(c))
            {
                if (nsPrefix(d) == null) declares_default = true;
            }
            if (!declares_default && noNsElementReached(c)) return true;
        }
        return false;
    }

    // xmq_prefix_taken
    private static boolean prefixTaken(XmlNode node, String prefix, XmlNs decl)
    {
        if (prefix.equals("xml") || prefix.equals("xmlns")) return true;
        XmlNs found = nsLookupPrefix(node, prefix);
        if (found != null && found != decl) return true;
        return prefixDeclaredBelow(node, prefix, decl);
    }

    /**
     * Change the prefix of the declaration of uri with old_prefix on node (xmqChangePrefix).
     * @param node The element with the declaration.
     * @param uri The namespace uri.
     * @param old_prefix The prefix, null or "" for the default namespace.
     * @param new_prefix The requested prefix, null or "" for the default namespace.
     * @return The chosen prefix, "" for the default namespace, null if node has no such
     *         declaration, DEFAULT_TAKEN if the default namespace cannot be used.
     */
    public static String changePrefix(XmlNode node, String uri, String old_prefix, String new_prefix)
    {
        if (node == null || nodeKind(node) != ELEMENT) return null;
        if (old_prefix != null && old_prefix.isEmpty()) old_prefix = null;
        if (new_prefix != null && new_prefix.isEmpty()) new_prefix = null;

        XmlNs decl = null;
        for (XmlNs d : nodeNsDecls(node))
        {
            if (samePrefix(nsPrefix(d), old_prefix) && samePrefix(nsHref(d), uri))
            {
                decl = d;
                break;
            }
        }
        if (decl == null) return null;

        if (new_prefix == null)
        {
            if (old_prefix != null)
            {
                // The default namespace cannot get a counter, it is free or it is not.
                XmlNs found = nsLookupPrefix(node, null);
                if ((found != null && found != decl) ||
                    prefixDeclaredBelow(node, null, decl) ||
                    nsUsedByAttribute(node, decl) ||
                    noNsElementReached(node))
                {
                    return DEFAULT_TAKEN;
                }
                decl.setPrefix(null);
            }
            return "";
        }

        // The requested prefix, or the first free of prefix1, prefix2...
        String chosen = new_prefix;
        if (!new_prefix.equals(old_prefix))
        {
            for (long n = 1; prefixTaken(node, chosen, decl); n++)
            {
                chosen = new_prefix + n;
            }
            decl.setPrefix(chosen);
        }
        return chosen;
    }
}
