/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import org.libxmq.imp.xml.xslt30.Xslt30.AttrType;
import org.libxmq.imp.xml.xslt30.Xslt30.Element;

/** The elements and attributes of XSLT 3.0, a port of xml_xslt30_elements.c. The table is Xslt30Tables. */
final class Xslt30Elements
{
    private Xslt30Elements()
    {
    }

    /** The names of the types in the table, the position is the kind. Every other type is a list of words. */
    // x30_types
    private static final List<String> TYPES = Arrays.asList(
        "string", null, "bool", "maybe", "boolomit", "typed", "expr", "pattern", "type", "itemtype", "qname", "qnames",
        "ncname", "mode", "modes", "method", "prefix", "token", "tokens", "nametests", "accumulators", "version",
        "integers", "language", "char", "decimal", "uri", "schematype", "validation");

    // x30_standard_attrs
    private static final List<String> STANDARD_ATTRS = Arrays.asList(
        "default-collation", "default-mode", "default-validation", "exclude-result-prefixes", "expand-text",
        "extension-element-prefixes", "use-when", "version", "xpath-default-namespace");

    /** The number of the element of XSLT 3.0 with the local name, -1 when there is none. */
    // xml_xslt30_find_element
    static int findElement(String local)
    {
        for (int i = 0; i < Xslt30.NUM_ELEMENTS; i++) if (Xslt30Tables.ELEMENTS[i].name().equals(local)) return i;
        return -1;
    }

    // xml_xslt30_element
    static Element element(int op)
    {
        return op >= 0 && op < Xslt30.NUM_ELEMENTS ? Xslt30Tables.ELEMENTS[op] : null;
    }

    /** Read "type" "type!" or "{type}". */
    // x30_attr_type
    private static AttrType attrType(String t)
    {
        AttrType type = new AttrType();
        if (t.endsWith("!"))
        {
            type.required = true;
            t = t.substring(0, t.length() - 1);
        }
        if (t.length() > 1 && t.charAt(0) == '{')
        {
            type.isTemplate = true;
            t = t.substring(1, t.length() - 1);
        }
        type.words = t;
        int kind = TYPES.indexOf(t);
        type.kind = kind >= 0 ? kind : Xslt30.V_WORD;
        return type;
    }

    /** The type of the attribute of the element, null when it has no such attribute. */
    // xml_xslt30_find_attr
    static AttrType findAttr(Element e, String name)
    {
        for (String a : e.attrs().split(" "))
        {
            int colon = a.indexOf(':');
            if (colon == name.length() && a.startsWith(name)) return attrType(a.substring(colon + 1));
        }
        return null;
    }

    /** The names of the required attributes of the element, in order. */
    // xml_xslt30_next_required
    static List<String> required(Element e)
    {
        List<String> names = new ArrayList<>();
        for (String a : e.attrs().split(" ")) if (a.endsWith("!")) names.add(a.substring(0, a.indexOf(':')));
        return names;
    }

    /** Whether the attribute can be on every element of XSLT (without a namespace) and every
        literal result element (in the namespace of XSLT). */
    // xml_xslt30_is_standard_attr
    static boolean isStandardAttr(String name)
    {
        return STANDARD_ATTRS.contains(name);
    }
}
