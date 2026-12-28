/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp;

import java.util.ArrayList;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;

import static org.libxmq.imp.xml.XmlDomApi.*;

/**
 * Read clines, the inverse of Clines, a port of xmq_parse_buffer_clines in the C xmq.c.
 *
 * The format does not say where an element ends, eg /a/b="1" /a/b="2" can be two elements b or
 * one with two texts. A line belongs to the elements of the line before it as long as that is
 * possible, otherwise a new element starts: an attribute after the content or repeating a
 * name, a text directly after a text, and anything after ="" (an empty element).
 */
final class ClinesParser
{
    /** The line is not /path/to/node="value". */
    static final String NOT_CLINES =
        "expected a line like /path/to/element=\"text\" or /path/to/element/@attribute=\"text\"";

    /** An element on the path of the last line. */
    private static final class Open
    {
        XmlNode node;
        String name;
        boolean closed; // Written as an empty element, nothing more can be added to it.
    }

    private final XmlDocument doc = new XmlDocument();
    private final ArrayList<Open> open = new ArrayList<>(); // The path of the last line.

    private ClinesParser()
    {
    }

    /**
     * Parse clines.
     * @param content The clines.
     * @param source The name of the source for the error message.
     * @param bad_utf8_line The first line with invalid utf8, or 0.
     * @return The document, or null after an error message on stderr.
     */
    static XmlDocument parse(String content, String source, int bad_utf8_line)
    {
        ClinesParser p = new ClinesParser();
        int line = 0;
        for (int i = 0; i < content.length(); )
        {
            line++;
            int eol = content.indexOf('\n', i);
            if (eol < 0) eol = content.length();
            int end = eol;
            if (end > i && content.charAt(end - 1) == '\r') end--;
            String error = null;
            if (line == bad_utf8_line) error = "invalid UTF-8";
            else if (end > i) error = p.addLine(content.substring(i, end));
            if (error != null)
            {
                System.err.print("xmq: " + source + ":" + line + ": " + error + "\n\n");
                return null;
            }
            i = eol + 1;
        }
        return p.doc;
    }

    // is_clines_name
    private static boolean isName(String s)
    {
        if (s.isEmpty()) return false;
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (c <= ' ' || c == '"' || c == '\'' || c == '=' || c == '@') return false;
        }
        return true;
    }

    // The position of the colon of a name with a prefix, or -1.
    private static int colon(String name)
    {
        int c = name.indexOf(':');
        return c > 0 && c + 1 < name.length() ? c : -1;
    }

    // clines_ns
    private static XmlNs ns(XmlNode element, String name)
    {
        int c = colon(name);
        if (c < 0) return null;
        XmlNs ns = nsLookupPrefix(element, name.substring(0, c));
        return ns != null ? ns : nsDeclare(element, name.substring(0, c), null);
    }

    // clines_open
    private void open(String name)
    {
        XmlNode parent = open.isEmpty() ? doc : open.get(open.size() - 1).node;
        XmlNode node = nodeNewElement(doc, name.substring(colon(name) + 1), null);
        nodeAppendChild(parent, node);
        XmlNs ns = ns(node, name);
        if (ns != null) nodeSetNs(node, ns);
        Open o = new Open();
        o.node = node;
        o.name = name;
        open.add(o);
    }

    // clines_unquote
    private static String unquote(String s)
    {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            if (c == '"') return null;
            if (c == '\\')
            {
                if (++i == s.length()) return null;
                switch (s.charAt(i))
                {
                case '\\' -> c = '\\';
                case '"' -> c = '"';
                case 'a' -> c = 7;
                case 'b' -> c = 8;
                case 't' -> c = 9;
                case 'n' -> c = 10;
                case 'v' -> c = 11;
                case 'f' -> c = 12;
                case 'r' -> c = 13;
                case 'x' ->
                {
                    // Only the control characters are written like this, eg \x1b.
                    if (i + 2 >= s.length() || !JsonParser.is_hex(s.charAt(i + 1)) || !JsonParser.is_hex(s.charAt(i + 2))) return null;
                    c = (char)Integer.parseInt(s.substring(i + 1, i + 3), 16);
                    if (c == 0 || c > 127) return null;
                    i += 2;
                }
                default ->
                {
                    return null;
                }
                }
            }
            b.append(c);
        }
        return b.toString();
    }

    // clines_add_line, returns an error or null.
    private String addLine(String line)
    {
        int eq = line.indexOf('=');
        if (eq < 0 || line.length() - eq < 3 || line.charAt(eq + 1) != '"' || !line.endsWith("\"")) return NOT_CLINES;

        ArrayList<String> path = new ArrayList<>();
        String attr = null;
        for (int i = 0; i < eq; )
        {
            if (line.charAt(i) != '/' || attr != null) return NOT_CLINES;
            int start = ++i;
            while (i < eq && line.charAt(i) != '/') i++;
            String name = line.substring(start, i);
            if (name.startsWith("@"))
            {
                name = name.substring(1);
                attr = name;
            }
            else path.add(name);
            if (!isName(name)) return NOT_CLINES;
        }
        int depth = path.size();
        if (attr != null && depth == 0) return NOT_CLINES;
        if (depth > XMQParser.MAX_NESTING_DEPTH) return "nesting is too deep";

        String value = unquote(line.substring(eq + 2, line.length() - 1));
        if (value == null) return NOT_CLINES;

        if (depth == 0)
        {
            // The line ="text" is a text next to the root element.
            open.clear();
            nodeAppendChild(doc, nodeNewText(doc, value));
            return null;
        }

        // How many elements of the path are those of the last line.
        int common = 0;
        while (common < depth && common < open.size() && !open.get(common).closed &&
               open.get(common).name.equals(path.get(common))) common++;

        if (common == depth)
        {
            XmlNode node = open.get(common - 1).node;
            XmlNode last = nodeLastChild(node);
            boolean can_add = last == null;
            if (attr != null)
            {
                // An element cannot have the same attribute twice.
                for (XmlAttr a : ((XmlElement)node).attributes())
                {
                    String prefix = a.ns() != null ? a.ns().prefix() : null;
                    if (attr.equals(prefix != null ? prefix + ":" + a.name() : a.name())) can_add = false;
                }
            }
            else if (!value.isEmpty())
            {
                can_add = last == null || (nodeKind(last) != TEXT && nodeKind(last) != CDATA);
            }
            if (!can_add) common--;
        }

        while (open.size() > common) open.remove(open.size() - 1);
        for (int i = common; i < depth; i++) open(path.get(i));

        Open e = open.get(depth - 1);
        if (attr != null)
        {
            XmlNs ns = ns(e.node, attr);
            nodeAppendAttr(e.node, attr.substring(colon(attr) + 1), ns, value.isEmpty() ? null : value);
        }
        else if (value.isEmpty()) e.closed = true;
        else nodeAppendChild(e.node, nodeNewText(doc, value));
        return null;
    }
}
