/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.XMQNodeType;

/**
 * Print the xmq DOM as block style yaml, a port of xmq_print_yaml in yaml.c.
 * The attributes become the keys _name, like in json, the S attribute forces a
 * quoted string and A marks a sequence.
 */
final class YamlPrinter
{
    private final StringBuilder out = new StringBuilder();
    private final int indent;

    private YamlPrinter(int indent)
    {
        this.indent = indent < 1 ? 2 : indent;
    }

    /**
     * Print the document as yaml.
     * @param doc The document.
     * @param indent The indentation per level, less than 1 gives 2.
     * @param final_newline Add a final newline.
     * @return The yaml.
     */
    static String print(XmlDocument doc, int indent, boolean final_newline)
    {
        YamlPrinter p = new YamlPrinter(indent);
        boolean started = false;
        for (XmlNode r = doc.firstChild(); r != null; r = r.next())
        {
            // Yaml has no doctype, skip the dtd (and its entity declarations).
            if (r.type() == XMQNodeType.DTD) continue;
            if (r.type() == XMQNodeType.ELEMENT && r.name().equals("_") && !JsonPrinter.is_key_value_node(r))
            {
                // The standard root element: its attributes and children are the top level.
                if (has(r, "A")) warn_sequence_attributes(r);
                else if (has_attr_keys(r))
                {
                    if (started) p.out.append('\n');
                    p.attr_keys(0, r, true);
                    started = true;
                }
                XmlNode first = r.firstChild();
                if (first != null)
                {
                    p.children(0, first, r.lastChild(), has(r, "A"), !started);
                    started = true;
                }
            }
            else
            {
                if (started) p.out.append('\n');
                p.child(0, r);
                started = true;
            }
        }
        if (final_newline) p.out.append('\n');
        return p.out.toString();
    }

    static boolean is_text(XmlNode n)
    {
        return n.type() == XMQNodeType.TEXT || n.type() == XMQNodeType.CDATA;
    }

    static boolean has(XmlNode n, String attr)
    {
        return n instanceof XmlElement e && e.attribute(attr) != null;
    }

    static boolean ascii_alpha(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }

    /**
     * Does text that is a yaml string need quotes to keep its meaning, like yaml_needs_quotes.
     * @param s The text.
     * @return True if quotes are needed.
     */
    static boolean needs_quotes(String s)
    {
        if (s == null || s.isEmpty()) return true;
        if ("!&*?:{}[],#|>'\"%@`".indexOf(s.charAt(0)) >= 0) return true;
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (!ascii_alpha(c) && !(c >= '0' && c <= '9') && c != '_' && c != '-' && c != '.' && c != '/' && c != ' ') return true;
        }
        return s.charAt(s.length() - 1) == ' ';
    }

    void comment(XmlNode node)
    {
        out.append("# ");
        String p = node.content() == null ? "" : node.content();
        for (int i = 0; i < p.length(); i++)
        {
            char c = p.charAt(i);
            out.append(c == '\n' || c == '\t' || c == '\r' ? ' ' : c);
        }
    }

    // The scalar value of the node range from..to, quoted if necessary.
    void value(XmlNode from, XmlNode to, boolean force_string)
    {
        if (from == to)
        {
            String content = JsonPrinter.element_content(from);
            if (content != null && !JsonPrinter.is_entity(from) && !force_string && !needs_quotes(content))
            {
                out.append(content);
                return;
            }
        }
        out.append('"');
        for (XmlNode i = from; i != null; i = i == to ? null : i.next())
        {
            if (JsonPrinter.is_entity(i))
            {
                out.append('&').append(i.name()).append(';');
                continue;
            }
            String content = JsonPrinter.element_content(i);
            if (content != null) out.append(JsonPrinter.quote(content, false));
        }
        out.append('"');
    }

    // Like xml_element_name(i) && strcmp(i->name, node->name) == 0, the libxml2 names.
    static boolean same_name(XmlNode i, XmlNode node)
    {
        String a = JsonPrinter.name(i);
        return a != null && a.equals(JsonPrinter.name(node));
    }

    static int dup_used(XmlNode node)
    {
        int used = 0;
        for (XmlNode i = node.prev(); i != null; i = i.prev()) if (same_name(i, node)) used++;
        return used;
    }

    static int dup_total(XmlNode node)
    {
        int total = 1;
        for (XmlNode i = node.prev(); i != null; i = i.prev()) if (same_name(i, node)) total++;
        for (XmlNode i = node.next(); i != null; i = i.next()) if (same_name(i, node)) total++;
        return total;
    }

    void key(String name, int total, int used)
    {
        if (!name.isEmpty() && !needs_quotes(name)) out.append(name);
        else out.append(JsonPrinter.quote(name, false));
        if (total > 1) out.append('[').append(used).append(']');
    }

    // Is the attribute written as a key _name? Not the yaml markers A and S, nor _ (the name).
    static boolean attr_is_key(XmlAttr a)
    {
        String n = a.name();
        return !n.equals("A") && !n.equals("S") && !n.equals("_");
    }

    // Does the node have attributes or namespace declarations that are written as keys?
    static boolean has_attr_keys(XmlNode node)
    {
        if (!(node instanceof XmlElement e)) return false;
        for (XmlAttr a : e.attributes()) if (attr_is_key(a)) return true;
        return !e.nsDefs().isEmpty();
    }

    // The attributes and namespace declarations of the node as the keys _name: "value", like
    // json, one per line at col, the first at the cursor when inline_first.
    void attr_keys(int col, XmlNode node, boolean inline_first)
    {
        if (!(node instanceof XmlElement e)) return;
        boolean inline_here = inline_first;
        for (XmlAttr a : e.attributes())
        {
            if (!attr_is_key(a)) continue;
            if (!inline_here) out.append('\n').append(" ".repeat(col));
            inline_here = false;
            out.append('_');
            if (a.ns() != null && a.ns().prefix() != null) out.append(a.ns().prefix()).append(':');
            out.append(a.name()).append(": ");
            if (a.firstChild() != null) value(a.firstChild(), a.lastChild(), true);
            else out.append("\"\"");
        }
        for (XmlNs ns : e.nsDefs())
        {
            if (!inline_here) out.append('\n').append(" ".repeat(col));
            inline_here = false;
            out.append("_xmlns");
            if (ns.prefix() != null) out.append(':').append(ns.prefix());
            out.append(": \"").append(ns.uri() != null ? ns.uri() : "").append('"');
        }
    }

    // A sequence has no keys, its attributes are lost, like for a json array.
    static void warn_sequence_attributes(XmlNode node)
    {
        if (has_attr_keys(node))
        {
            System.err.print("xmq: Warning! The element \"" + node.name() + "\" loses its attributes when converted to a yaml sequence!\n");
        }
    }

    // The siblings first..last, one per line at col, prefixed with "- " when dashed.
    void children(int col, XmlNode first, XmlNode last, boolean dashed, boolean inline_first)
    {
        boolean inline_here = inline_first;
        for (XmlNode i = first; i != null; i = i == last ? null : i.next())
        {
            if (inline_here)
            {
                if (dashed) out.append("- ");
            }
            else
            {
                out.append('\n').append(" ".repeat(col));
                if (dashed) out.append("- ");
            }
            inline_here = false;
            child(col + (dashed ? 2 : 0), i);
        }
    }

    void child(int col, XmlNode node)
    {
        if (node.type() == XMQNodeType.COMMENT)
        {
            comment(node);
            return;
        }
        if (JsonPrinter.is_entity(node))
        {
            out.append("\"&").append(node.name()).append(";\"");
            return;
        }
        if (node.type() == XMQNodeType.TEXT || node.type() == XMQNodeType.CDATA)
        {
            // Text in mixed content, eg <comment>a<comment>b</comment>c</comment>. Written like
            // the json output does: the key "|", or "|[0]" "|[1]" ... when there are several.
            int total = 1, used = 0;
            for (XmlNode i = node.prev(); i != null; i = i.prev()) if (is_text(i)) { total++; used++; }
            for (XmlNode i = node.next(); i != null; i = i.next()) if (is_text(i)) total++;
            out.append(total > 1 ? "\"|[" + used + "]\": " : "\"|\": ");
            value(node, node, true);
            return;
        }
        String name = JsonPrinter.name(node);
        if (name == null) name = "";
        boolean under = name.equals("_");
        boolean attrs = has_attr_keys(node);

        if (JsonPrinter.is_key_value_node(node))
        {
            boolean force_string = has(node, "S");
            if (attrs)
            {
                // With attributes the value is a mapping of the attributes and the text "|", like json.
                int c = col;
                if (!under)
                {
                    key(name, dup_total(node), dup_used(node));
                    out.append(':');
                    c = col + indent;
                }
                attr_keys(c, node, under);
                out.append('\n').append(" ".repeat(c));
                out.append("\"|\": ");
                value(node.firstChild(), node.lastChild(), force_string);
                return;
            }
            if (!under)
            {
                key(name, dup_total(node), dup_used(node));
                out.append(": ");
            }
            // A bare scalar item has the "- " already at the cursor.
            value(node.firstChild(), node.lastChild(), force_string);
            return;
        }

        boolean a = has(node, "A");
        if (a) warn_sequence_attributes(node);
        XmlNode first = node.firstChild();

        if (under)
        {
            // An anonymous container, a (possibly nested) sequence item.
            if (attrs && !a)
            {
                attr_keys(col, node, true);
                if (first != null) children(col, first, node.lastChild(), false, false);
                return;
            }
            if (first == null)
            {
                out.append("\"\"");
                return;
            }
            children(col, first, node.lastChild(), a, true);
            return;
        }
        // A named container: "name:" followed by its attributes and children one level deeper.
        key(name, dup_total(node), dup_used(node));
        out.append(':');
        if (attrs && !a) attr_keys(col + indent, node, false);
        if (first == null) return;
        children(col + indent, first, node.lastChild(), a, false);
    }
}
