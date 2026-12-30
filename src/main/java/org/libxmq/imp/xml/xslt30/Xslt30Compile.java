/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.NamedDecimalFormat;
import org.libxmq.imp.xml.xpath31.XPath31Decimal;
import org.libxmq.imp.xml.xpath31.XPath31Format;
import org.libxmq.imp.xml.xpath31.XPath31Pattern;
import org.libxmq.imp.xml.xslt30.Xslt30.Alias;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.AttrType;
import org.libxmq.imp.xml.xslt30.Xslt30.Compiler;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Declaration;
import org.libxmq.imp.xml.xslt30.Xslt30.Element;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Local;
import org.libxmq.imp.xml.xslt30.Xslt30.Merged;
import org.libxmq.imp.xml.xslt30.Xslt30.Mode;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Part;
import org.libxmq.imp.xml.xslt30.Xslt30.Rule;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * Compile the declarations of an XSLT 3.0 stylesheet into instructions and report the static
 * errors, a port of xml_xslt30_compile.c. First all declarations get a component with their name,
 * so that an expression can refer to a variable or function that comes later. Then the
 * instructions are made, and last the references between them are checked.
 */
final class Xslt30Compile
{
    private Xslt30Compile()
    {
    }

    /** The attribute of the instruction, null when there is none. An attribute of a literal result
        element is only found when it is in the namespace of XSLT. */
    // xml_xslt30_attr
    static Attr attr(Instr i, String name)
    {
        for (Attr a = i.attrs; a != null; a = a.next) if (a.qname == null && a.name.equals(name)) return a;
        return null;
    }

    /** How many names the attribute has. */
    private static int numNames(Attr a)
    {
        return a != null && a.names != null ? a.names.length : 0;
    }

    // x30_has_name
    private static boolean hasName(Attr a, Name name)
    {
        for (int n = 0; n < numNames(a); n++) if (a.names[n].equals(name)) return true;
        return false;
    }

    // x30_word_is
    private static boolean wordIs(Instr i, String name, int word)
    {
        Attr a = attr(i, name);
        return a != null && a.parts == null && a.word == word;
    }

    // Attributes /////////////////////////////////////////////////////////////////////////////

    /** The number of the word in a list separated by |, or -1. */
    // x30_find_word
    private static int findWord(String words, String s)
    {
        return Arrays.asList(words.split("\\|", -1)).indexOf(s);
    }

    // x30_bad_value
    private static Xslt30Error badValue(Compiler c, XmlNode node, String name, String value, String expected)
    {
        throw Xslt30Module.raise(c, node, "XTSE0020", "the attribute " + name + "=\"" + XPath31.cutBytes(value, 100) + "\" must be " + expected);
    }

    /** The name of a NameTest, the uri or local that can be anything is *. An unprefixed name has the
        default namespace for elements when there is one. */
    // x30_name_test
    private static Name nameTest(Compiler c, XmlNode node, Static st, String t, boolean isElement)
    {
        int len = t.length();
        if (t.equals("*")) return new Name("*", "*");
        if (t.startsWith("*:")) return new Name("*", Xslt30Module.name(c, node, st, t.substring(2)).local());
        if (len > 1 && t.charAt(len - 1) == '*' && (t.charAt(len - 2) == ':' || t.charAt(len - 2) == '}'))
        {
            // Read prefix:x or Q{uri}x.
            return new Name(Xslt30Module.name(c, node, st, t.substring(0, len - 1) + "x").uri(), "*");
        }
        Name n = Xslt30Module.name(c, node, st, t);
        String uri = n.uri();
        if (uri == null && isElement && !t.startsWith("Q{")) uri = st.xpath.defaultElementNamespace;
        if (uri != null && uri.isEmpty()) uri = null;
        return new Name(uri, n.local());
    }

    private static boolean isDigit(char ch)
    {
        return ch >= '0' && ch <= '9';
    }

    /** Whether s is digits separated by dots and then a - and a name. */
    // x30_is_version
    private static boolean isVersion(String s)
    {
        int i = 0;
        for (;;)
        {
            int start = i;
            while (i < s.length() && isDigit(s.charAt(i))) i++;
            if (i == start) return false;
            if (i == s.length() || s.charAt(i) != '.') break;
            i++;
        }
        if (i == s.length()) return true;
        if (s.charAt(i) != '-' || i + 1 == s.length()) return false;
        // After the - a name that can begin with a digit or a dot.
        return Xslt30Module.isNcname("x" + s.substring(i + 1));
    }

    // x30_is_language
    private static boolean isLanguage(String s)
    {
        int i = 0;
        for (int part = 0; ; part++)
        {
            int start = i;
            while (i < s.length())
            {
                char ch = s.charAt(i);
                if (!(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z') && !(part > 0 && isDigit(ch))) break;
                i++;
            }
            if (i == start || i - start > 8) return false;
            if (i == s.length()) return true;
            if (s.charAt(i++) != '-') return false;
        }
    }

    // x30_is_integer
    private static boolean isInteger(String s)
    {
        int i = s.startsWith("-") || s.startsWith("+") ? 1 : 0;
        if (i == s.length()) return false;
        for (; i < s.length(); i++) if (!isDigit(s.charAt(i))) return false;
        return true;
    }

    /** The names of a list, for a mode also the words that begin with #. */
    // x30_names
    private static void names(Compiler c, XmlNode node, Static st, Attr a)
    {
        List<String> tokens = new ArrayList<>();
        int[] p = new int[1];
        for (String t = Xslt30Module.token(a.text, p); t != null; t = Xslt30Module.token(a.text, p)) tokens.add(t);
        int max = tokens.size();
        List<Name> names = new ArrayList<>();
        for (String t : tokens)
        {
            Name n = new Name(null, t);
            if (a.kind == Xslt30.V_MODE || a.kind == Xslt30.V_MODES)
            {
                String code = a.kind == Xslt30.V_MODE ? "XTSE0020" : "XTSE0550";
                if (t.equals("#default")) n = st.defaultMode;
                else if (t.equals("#all") ? a.kind == Xslt30.V_MODE : t.equals("#current") ? a.kind == Xslt30.V_MODES
                         : t.startsWith("#") && !t.equals("#unnamed"))
                {
                    throw Xslt30Module.raise(c, node, code, "the mode " + t + " is not allowed here");
                }
                else if (!t.startsWith("#"))
                {
                    c.nameCode = code;
                    n = Xslt30Module.name(c, node, st, t);
                }
                if (a.kind == Xslt30.V_MODES && t.equals("#all") && max > 1) throw Xslt30Module.raise(c, node, code, "the mode #all must be alone");
                if (names.contains(n)) throw Xslt30Module.raise(c, node, code, "the mode " + t + " is there twice");
            }
            else if (a.kind == Xslt30.V_ACCUMULATORS)
            {
                c.nameCode = "XTSE3300";
                if (!t.equals("#all")) n = Xslt30Module.name(c, node, st, t);
                else if (max > 1) throw Xslt30Module.raise(c, node, "XTSE3300", "#all must be alone in use-accumulators");
                if (names.contains(n)) throw Xslt30Module.raise(c, node, "XTSE3300", "the accumulator " + t + " is there twice");
            }
            else if (a.kind == Xslt30.V_NAMETESTS) n = nameTest(c, node, st, t, !a.name.equals("errors"));
            else if (t.equals("#default"))
            {
                // For cdata-section-elements and the like, an unprefixed name there has the default namespace.
                n = new Name(st.defaultNs, t);
            }
            else
            {
                if (a.name.equals("use-attribute-sets")) c.nameCode = "XTSE0710";
                n = Xslt30Module.name(c, node, st, t);
                if (n.uri() == null && !t.startsWith("Q{") && (a.name.equals("cdata-section-elements") || a.name.equals("suppress-indentation")))
                {
                    n = new Name(st.defaultNs, n.local());
                }
            }
            names.add(n);
            c.nameCode = null;
        }
        if (max == 0 && a.kind == Xslt30.V_MODES) throw Xslt30Module.raise(c, node, "XTSE0550", "the attribute mode has no names");
        if (max != 1 && (a.kind == Xslt30.V_MODE || a.kind == Xslt30.V_QNAME)) throw badValue(c, node, a.name, a.text, "a name");
        a.names = names.toArray(new Name[0]);
    }

    // x30_method
    private static void method(Compiler c, XmlNode node, Static st, Attr a)
    {
        a.word = findWord("xml|html|xhtml|text|json|adaptive", a.text);
        if (a.word >= 0) return;
        if (a.text.indexOf(':') < 0 && !a.text.startsWith("Q{")) throw Xslt30Module.raise(c, node, "XTSE1570", "there is no output method \"" + a.text + "\"");
        c.nameCode = "XTSE1570";
        Name n = Xslt30Module.name(c, node, st, a.text);
        c.nameCode = null;
        if (n.uri() == null) throw Xslt30Module.raise(c, node, "XTSE1570", "there is no output method \"" + a.text + "\"");
        a.names = new Name[] { n };
    }

    /** Compile the value of an attribute. */
    // x30_value
    private static void value(Compiler c, XmlNode node, Static st, AttrType type, Attr a)
    {
        a.word = -1;
        if (type.isTemplate)
        {
            Part[] parts = Xslt30Module.template(c, node, st, a.text);
            boolean fixed = parts.length == 0 || (parts.length == 1 && parts[0].expr() == null);
            if (!fixed)
            {
                a.parts = parts;
                return;
            }
            a.text = parts.length > 0 ? parts[0].text() : "";
            // An invalid name here is a dynamic error, XTDE0820 and others.
            if (a.kind == Xslt30.V_QNAME || a.kind == Xslt30.V_QNAMES || a.kind == Xslt30.V_METHOD) return;
        }
        int k = a.kind;
        boolean keep = k == Xslt30.V_STRING || k == Xslt30.V_CHAR || k == Xslt30.V_EXPR || k == Xslt30.V_PATTERN;
        if (!keep) a.text = Xslt30Module.trim(a.text);
        String s = a.text;
        switch (k)
        {
            case Xslt30.V_URI:
                // The merged attributes of xsl:output do not know where they were.
                if (!type.isTemplate && a.name.equals("parameter-document")) a.text = Xslt30Module.resolve(c, node, s, st.xpath.baseUri);
                break;
            case Xslt30.V_STRING:
            case Xslt30.V_TOKENS:
                break;
            case Xslt30.V_WORD:
                a.word = findWord(type.words, s);
                if (a.word < 0) throw badValue(c, node, a.name, s, XPath31.cutBytes("one of " + type.words, 199));
                break;
            case Xslt30.V_BOOL:
            case Xslt30.V_MAYBE:
            case Xslt30.V_BOOLOMIT:
            case Xslt30.V_TYPED:
                a.word = Xslt30Module.bool(s);
                if (k == Xslt30.V_MAYBE && s.equals("maybe")) a.word = 2;
                if (k == Xslt30.V_BOOLOMIT && s.equals("omit")) a.word = 2;
                if (k == Xslt30.V_TYPED && s.equals("strict")) a.word = 2;
                if (k == Xslt30.V_TYPED && s.equals("lax")) a.word = 3;
                if (k == Xslt30.V_TYPED && s.equals("unspecified")) a.word = 4;
                if (a.word < 0) throw badValue(c, node, a.name, s, "yes or no");
                if (k == Xslt30.V_TYPED && (a.word == 1 || a.word == 2))
                {
                    throw Xslt30Module.raise(c, node, "XTSE1660", "typed=\"" + s + "\" needs a schema aware processor");
                }
                break;
            case Xslt30.V_EXPR:
                a.expr = Xslt30Module.expr(c, node, st, s, false);
                break;
            case Xslt30.V_PATTERN:
            {
                // The pattern of xsl:accumulator-rule does not see $value.
                Local scope = c.scope;
                if (Xslt30Module.isElement(node, "accumulator-rule")) c.scope = null;
                a.expr = Xslt30Module.pattern(c, node, st, s);
                c.scope = scope;
                break;
            }
            case Xslt30.V_TYPE:
            case Xslt30.V_ITEMTYPE:
                a.expr = Xslt30Module.expr(c, node, st, s, true);
                if (k == Xslt30.V_ITEMTYPE && !s.isEmpty() && "?*+".indexOf(s.charAt(s.length() - 1)) >= 0) throw badValue(c, node, a.name, s, "an item type");
                break;
            case Xslt30.V_INTEGERS:
            {
                int[] p = new int[1];
                for (String t = Xslt30Module.token(s, p); t != null; t = Xslt30Module.token(s, p))
                {
                    if (!isInteger(t)) throw badValue(c, node, a.name, s, "integers");
                }
                break;
            }
            case Xslt30.V_LANGUAGE:
                if (!s.isEmpty() && !isLanguage(s)) throw badValue(c, node, a.name, s, "a language code");
                break;
            case Xslt30.V_VERSION:
                if (!isVersion(s)) throw badValue(c, node, a.name, s, "numbers with dots between and perhaps -name after them");
                break;
            case Xslt30.V_NAMETESTS:
            case Xslt30.V_ACCUMULATORS:
            case Xslt30.V_QNAME:
            case Xslt30.V_QNAMES:
            case Xslt30.V_MODE:
            case Xslt30.V_MODES:
                names(c, node, st, a);
                break;
            case Xslt30.V_NCNAME:
                if (s.indexOf(':') >= 0 || s.startsWith("Q{")) throw badValue(c, node, a.name, s, "a name without a prefix");
                Xslt30Module.name(c, node, st, s);
                break;
            case Xslt30.V_METHOD:
                method(c, node, st, a);
                break;
            case Xslt30.V_PREFIX:
                if (!s.equals("#default"))
                {
                    if (s.indexOf(':') >= 0 || s.isEmpty()) throw badValue(c, node, a.name, s, "a prefix or #default");
                    if (Xslt30Module.prefix(st, s) == null) throw Xslt30Module.raise(c, node, "XTSE0812", "the prefix " + s + " is not declared");
                }
                break;
            case Xslt30.V_TOKEN:
            {
                boolean ok = !s.isEmpty();
                for (int i = 0; i < s.length(); i++) if (Xslt30Module.isSpace(s.charAt(i))) ok = false;
                if (!ok) throw badValue(c, node, a.name, s, "one word");
                break;
            }
            case Xslt30.V_CHAR:
                if (s.codePointCount(0, s.length()) != 1) throw badValue(c, node, a.name, s, "one character");
                break;
            case Xslt30.V_DECIMAL:
                if (XPath31Decimal.parse(s, false, new XPath31Decimal.Dec[1]) == XPath31Decimal.DEC_OK) break;
                if (a.name.equals("priority")) throw Xslt30Module.raise(c, node, "XTSE0530", "the priority \"" + s + "\" is not a decimal number");
                throw badValue(c, node, a.name, s, "a decimal number");
            case Xslt30.V_SCHEMATYPE:
                Xslt30Module.name(c, node, st, s);
                throw Xslt30Module.raise(c, node, "XTSE1660", "the attribute type needs a schema aware processor");
            case Xslt30.V_VALIDATION:
                a.word = findWord("strip|preserve|lax|strict", s);
                if (a.word < 0) throw badValue(c, node, a.name, s, "strip, preserve, lax or strict");
                if (a.word == 3) throw Xslt30Module.raise(c, node, "XTSE1660", "validation=\"strict\" needs a schema aware processor");
                break;
            default:
                break;
        }
    }

    // x30_new_attr
    private static Attr newAttr(Instr i, String name, int kind, String text)
    {
        Attr a = new Attr();
        a.name = name;
        a.kind = kind;
        a.text = text;
        a.word = -1;
        if (i.attrs == null) i.attrs = a;
        else
        {
            Attr end = i.attrs;
            while (end.next != null) end = end.next;
            end.next = a;
        }
        return a;
    }

    // x30_attr_text
    private static String attrText(XmlAttr a)
    {
        String v = XmlDomApi.nodeStringValue(a);
        return v != null ? v : "";
    }

    // x30_attr_uri
    private static String attrUri(XmlAttr a)
    {
        String uri = XmlDomApi.nodeNsUri(a);
        return uri != null && !uri.isEmpty() ? uri : null;
    }

    private static boolean hasAttr(XmlNode node, String name, String uri)
    {
        return XmlDomApi.nodeGetAttr(node, name, uri) != null;
    }

    /** The type and the validation of a node cannot both be given. */
    // x30_check_validation
    private static void checkValidation(Compiler c, XmlNode node, String ns)
    {
        if (hasAttr(node, "type", ns) && hasAttr(node, "validation", ns))
        {
            throw Xslt30Module.raise(c, node, "XTSE1505", "the attributes type and validation cannot both be used");
        }
    }

    /** Check and compile the attributes of an element of XSLT. */
    // x30_attributes
    private static void attributes(Compiler c, XmlNode node, Instr i)
    {
        Element e = Xslt30Elements.element(i.op);
        boolean later = i.st.version > 3.0;
        for (XmlAttr a : XmlDomApi.nodeAttrs(node))
        {
            String uri = attrUri(a), name = XmlDomApi.attrName(a);
            if (uri != null && !uri.equals(Xslt30.XSL_NS)) continue;
            if (uri != null || (!Xslt30Elements.isStandardAttr(name) && Xslt30Elements.findAttr(e, name) == null))
            {
                if (!later) throw Xslt30Module.raise(c, node, "XTSE0090", "xsl:" + e.name() + " cannot have the attribute " + (uri != null ? "xsl:" : "") + name);
            }
        }
        AttrType type = Xslt30Elements.findAttr(e, "type");
        if (type != null && type.kind == Xslt30.V_SCHEMATYPE && hasAttr(node, "type", null) && !hasAttr(node, "validation", null))
        {
            throw Xslt30Module.raise(c, node, "XTSE1660", "the attribute type needs a schema aware processor");
        }
        for (String name : Xslt30Elements.required(e))
        {
            if (!hasAttr(node, name, null)) throw Xslt30Module.raise(c, node, "XTSE0010", "xsl:" + e.name() + " must have the attribute " + name);
        }
        checkValidation(c, node, null);
        for (XmlAttr a : XmlDomApi.nodeAttrs(node))
        {
            type = attrUri(a) == null ? Xslt30Elements.findAttr(e, XmlDomApi.attrName(a)) : null;
            if (type == null) continue;
            value(c, node, i.st, type, newAttr(i, XmlDomApi.attrName(a), type.kind, attrText(a)));
        }
    }

    // The content of an element //////////////////////////////////////////////////////////////

    /** Whether the node can be in a sequence constructor. */
    // x30_is_constructor
    private static boolean isConstructor(XmlNode n)
    {
        if (!Xslt30Module.isXsl(n)) return true;
        int op = Xslt30Elements.findElement(XmlDomApi.nodeName(n));
        if (op < 0)
        {
            Static st = (Static)XmlDomApi.nodeUserData(n);
            return st != null && st.version > 3.0;
        }
        char kind = Xslt30Elements.element(op).kind();
        return kind == 'I' || kind == 'B';
    }

    /** Whether the node is one of the names in a|b|c... */
    // x30_is_part
    private static boolean isPart(XmlNode n, String part)
    {
        if (part.equals("seq")) return isConstructor(n);
        return Xslt30Module.isXsl(n) && findWord(part, XmlDomApi.nodeName(n)) >= 0;
    }

    /** Check the children with the content of the table, see XSLT30_ELEMENTS. */
    // x30_check_content
    private static void checkContent(Compiler c, XmlNode node, Element e)
    {
        XmlNode n = XmlDomApi.nodeFirstChild(node);
        String content = e.content();
        if (content.equals("any") || content.equals("decls")) return;
        if (content.isEmpty())
        {
            if (n != null) throw Xslt30Module.raise(c, node, "XTSE0260", "xsl:" + e.name() + " must be empty");
            return;
        }
        if (content.equals("text"))
        {
            for (; n != null; n = XmlDomApi.nodeNext(n))
            {
                if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT) throw Xslt30Module.raise(c, n, "XTSE0010", "xsl:" + e.name() + " can only have text in it");
            }
            return;
        }
        for (String part : content.split(" +"))
        {
            char repeat = part.charAt(part.length() - 1);
            if ("?*+".indexOf(repeat) >= 0) part = part.substring(0, part.length() - 1);
            else repeat = 0;
            if (part.startsWith("(")) part = part.substring(1, part.length() - 1);
            boolean many = repeat == '*' || repeat == '+' || part.equals("seq");
            int count = 0;
            while (n != null && (many || count == 0) && isPart(n, part))
            {
                n = XmlDomApi.nodeNext(n);
                count++;
            }
            if (count == 0 && (repeat == '+' || (repeat == 0 && !many)))
            {
                throw Xslt30Module.raise(c, node, "XTSE0010", "xsl:" + e.name() + " must have xsl:" + part + " in it");
            }
        }
        if (n == null) return;
        if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT)
        {
            boolean isXsl = Xslt30Module.isXsl(n);
            boolean known = !isXsl || Xslt30Elements.findElement(XmlDomApi.nodeName(n)) >= 0;
            String code = Xslt30Module.isElement(n, "include") ? "XTSE0170" : Xslt30Module.isElement(n, "import") ? "XTSE0190" : "XTSE0010";
            String name = (isXsl ? "xsl:" : "") + XmlDomApi.nodeName(n);
            throw Xslt30Module.raise(c, n, code, known ? name + " is not allowed here in xsl:" + e.name()
                                     : "there is no " + name + " in XSLT 3.0, in xsl:" + e.name());
        }
        throw Xslt30Module.raise(c, node, "XTSE0010", "text is not allowed here in xsl:" + e.name());
    }

    /** The errors of an element that has both an expression and a content. */
    // x30_check_select
    private static void checkSelect(Compiler c, XmlNode node, Instr i)
    {
        String code, name = "select";
        boolean fallback = false, isTry = false;
        switch (i.op)
        {
            case Xslt30Tables.VARIABLE:
            case Xslt30Tables.PARAM:
            case Xslt30Tables.WITH_PARAM: code = "XTSE0620"; break;
            case Xslt30Tables.ATTRIBUTE: code = "XTSE0840"; break;
            case Xslt30Tables.VALUE_OF: code = "XTSE0870"; break;
            case Xslt30Tables.PROCESSING_INSTRUCTION: code = "XTSE0880"; break;
            case Xslt30Tables.NAMESPACE: code = "XTSE0910"; fallback = true; break;
            case Xslt30Tables.COMMENT: code = "XTSE0940"; break;
            case Xslt30Tables.SORT: code = "XTSE1015"; break;
            case Xslt30Tables.PERFORM_SORT: code = "XTSE1040"; fallback = true; break;
            case Xslt30Tables.KEY: code = "XTSE1205"; name = "use"; break;
            case Xslt30Tables.BREAK:
            case Xslt30Tables.ON_COMPLETION: code = "XTSE3125"; break;
            case Xslt30Tables.TRY: code = "XTSE3140"; isTry = fallback = true; break;
            case Xslt30Tables.CATCH: code = "XTSE3150"; break;
            case Xslt30Tables.SEQUENCE:
            case Xslt30Tables.ON_EMPTY:
            case Xslt30Tables.ON_NON_EMPTY: code = "XTSE3185"; fallback = true; break;
            case Xslt30Tables.MERGE_KEY: code = "XTSE3200"; break;
            case Xslt30Tables.MAP_ENTRY: code = "XTSE3280"; fallback = true; break;
            case Xslt30Tables.ACCUMULATOR_RULE: code = "XTSE0010"; break;
            default: return;
        }
        boolean content = false;
        for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = XmlDomApi.nodeNext(n))
        {
            if (fallback && Xslt30Module.isElement(n, "fallback")) continue;
            if (isTry && Xslt30Module.isElement(n, "catch")) continue;
            if (i.op == Xslt30Tables.PERFORM_SORT && Xslt30Module.isElement(n, "sort")) continue;
            content = true;
        }
        boolean select = attr(i, name) != null;
        String element = "xsl:" + XmlDomApi.nodeName(node);
        if (content && select) throw Xslt30Module.raise(c, node, code, element + " cannot have both the attribute " + name + " and a content");
        if (!content && !select && (i.op == Xslt30Tables.KEY || i.op == Xslt30Tables.NAMESPACE))
        {
            throw Xslt30Module.raise(c, node, code, element + " must have the attribute " + name + " or a content");
        }
    }

    // Instructions ///////////////////////////////////////////////////////////////////////////

    // x30_new_instr
    private static Instr newInstr(XmlNode node, int op, Instr parent)
    {
        Instr i = new Instr();
        i.op = op;
        XmlNode e = node;
        while (e != null && XmlDomApi.nodeKind(e) != XmlDomApi.ELEMENT) e = XmlDomApi.nodeParent(e);
        i.st = (Static)XmlDomApi.nodeUserData(e);
        i.uri = XmlDomApi.domUrl(XmlDomApi.nodeDom(node));
        i.line = XmlDomApi.nodeLine(node);
        i.parent = parent;
        if (parent != null)
        {
            if (parent.last != null) parent.last.next = i;
            else parent.first = i;
            parent.last = i;
        }
        return i;
    }

    /** Put a local variable in scope, it gets the next slot of the declaration. */
    // x30_bind
    private static int bind(Compiler c, Name name)
    {
        c.scope = new Local(name, c.component.numSlots++, c.scope);
        return c.scope.slot();
    }

    /** Text, or a text value template. */
    // x30_text
    private static void text(Compiler c, XmlNode node, Instr i, String text)
    {
        i.text = text != null ? text : "";
        if (!i.st.expandText) return;
        Part[] parts = Xslt30Module.template(c, node, i.st, i.text);
        if (parts.length == 0) i.text = "";
        else if (parts.length == 1 && parts[0].expr() == null) i.text = parts[0].text();
        else
        {
            i.text = null;
            i.parts = parts;
        }
    }

    // x30_children
    private static void children(Compiler c, XmlNode node, Instr i)
    {
        Local scope = c.scope;
        for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = XmlDomApi.nodeNext(n))
        {
            // The variables of xsl:try are not in scope in its xsl:catch.
            if (i.op == Xslt30Tables.TRY && Xslt30Module.isElement(n, "catch")) c.scope = scope;
            if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT) element(c, n, i);
            else text(c, node, newInstr(n, Xslt30.LITERAL_TEXT, i), XmlDomApi.nodeContent(n));
        }
        c.scope = scope;
    }

    // x30_find_alias
    private static Alias findAlias(Compiler c, String uri)
    {
        for (Alias a = c.s.aliases; a != null; a = a.next)
        {
            if (a.pkg == c.component.pkg && a.from.equals(uri != null ? uri : "")) return a;
        }
        return null;
    }

    // x30_is_in
    private static boolean isIn(String[] list, String uri)
    {
        return Arrays.asList(list).contains(uri);
    }

    /** Whether the URI is the result of an xsl:namespace-alias of the package. */
    // x30_is_alias_target
    private static boolean isAliasTarget(Compiler c, String uri)
    {
        for (Alias a = c.s.aliases; a != null; a = a.next)
        {
            if (a.pkg == c.component.pkg && !a.to.isEmpty() && a.to.equals(uri)) return true;
        }
        return false;
    }

    // x30_add_result_namespace
    private static void addResultNamespace(Compiler c, Static st, List<String[]> all, String prefix, String uri)
    {
        Alias a = findAlias(c, uri);
        // A namespace of a target namespace URI is copied, also when it is excluded or itself aliased (11.1.4).
        if (!isAliasTarget(c, uri))
        {
            if (a != null)
            {
                if (a.to.isEmpty()) return;
                prefix = a.prefix;
                uri = a.to;
            }
            else if (uri.equals(Xslt30.XSL_NS) || isIn(st.excluded, uri) || isIn(st.extensions, uri)) return;
        }
        for (String[] ns : all) if (ns[0].equals(prefix)) return;
        all.add(new String[] { prefix, uri });
    }

    /** The attributes of XSLT that a literal result element can have, and their kinds. */
    private static final String[] OWN_NAMES = { "inherit-namespaces", "type", "use-attribute-sets", "validation" };
    private static final int[] OWN_KINDS = { Xslt30.V_BOOL, Xslt30.V_SCHEMATYPE, Xslt30.V_QNAMES, Xslt30.V_VALIDATION };

    // x30_literal_element
    private static void literalElement(Compiler c, XmlNode node, Instr i)
    {
        Static st = i.st;
        String uri = XmlDomApi.nodeNsUri(node), prefix = XmlDomApi.nodeNsPrefix(node);
        if (uri != null && uri.isEmpty()) uri = null;
        i.name = new Name(uri, XmlDomApi.nodeName(node));
        i.prefix = prefix != null ? prefix : "";
        Alias alias = findAlias(c, uri);
        if (alias != null)
        {
            i.name = new Name(alias.to.isEmpty() ? null : alias.to, i.name.local());
            i.prefix = alias.prefix;
        }
        checkValidation(c, node, Xslt30.XSL_NS);
        for (XmlAttr a : XmlDomApi.nodeAttrs(node))
        {
            String name = XmlDomApi.attrName(a);
            uri = attrUri(a);
            AttrType type = new AttrType();
            if (Xslt30.XSL_NS.equals(uri))
            {
                if (Xslt30Elements.isStandardAttr(name)) continue;
                int k = Arrays.asList(OWN_NAMES).indexOf(name);
                if (k < 0)
                {
                    if (st.version > 3.0) continue;
                    throw Xslt30Module.raise(c, node, "XTSE0805", "there is no attribute xsl:" + name + " for a literal result element");
                }
                type.kind = OWN_KINDS[k];
                value(c, node, st, type, newAttr(i, name, type.kind, attrText(a)));
                continue;
            }
            Attr x = newAttr(i, name, Xslt30.V_STRING, attrText(a));
            prefix = XmlDomApi.nodeNsPrefix(a);
            alias = uri != null ? findAlias(c, uri) : null;
            if (alias != null)
            {
                uri = alias.to.isEmpty() ? null : alias.to;
                prefix = alias.prefix;
            }
            x.qname = new Name(uri, name);
            if (prefix != null && !prefix.isEmpty() && uri != null) x.name = prefix + ":" + name;
            type.isTemplate = true;
            value(c, node, st, type, x);
        }
        List<String[]> all = new ArrayList<>();
        if (st.defaultNs != null) addResultNamespace(c, st, all, "", st.defaultNs);
        for (String[] ns : st.xpath.namespaces) if (!ns[0].equals("xml")) addResultNamespace(c, st, all, ns[0], ns[1]);
        i.namespaces = all.toArray(new String[0][]);
    }

    /** The name of the declaration, variable or parameter, which must not be reserved. */
    // x30_declared_name
    private static Name declaredName(Compiler c, XmlNode node, Instr i)
    {
        Attr a = attr(i, "name");
        if (numNames(a) == 0 || i.op == Xslt30Tables.CALL_TEMPLATE) return Name.NONE;
        Name n = a.names[0];
        if (Xslt30Module.isReserved(n.uri()) && !(i.op == Xslt30Tables.TEMPLATE && n.uri().equals(Xslt30.XSL_NS) && n.local().equals("initial-template")))
        {
            throw Xslt30Module.raise(c, node, "XTSE0080", "the namespace of the name " + a.text + " is reserved");
        }
        return n;
    }

    /** Whether a type allows the empty sequence. */
    // x30_allows_empty
    private static boolean allowsEmpty(Attr as)
    {
        return as == null || as.text.isEmpty() || as.text.endsWith("?") || as.text.endsWith("*") || as.text.startsWith("empty-sequence");
    }

    /** The rules for xsl:param, and for the attributes that only a global variable can have. */
    // x30_check_variable
    private static void checkVariable(Compiler c, XmlNode node, Instr i)
    {
        Instr p = i.parent;
        boolean hasValue = attr(i, "select") != null || XmlDomApi.nodeFirstChild(node) != null;
        if (p != null && wordIs(i, "static", 1)) throw Xslt30Module.raise(c, node, "XTSE0020", "only a global variable can be static");
        if (p != null && attr(i, "visibility") != null) throw Xslt30Module.raise(c, node, "XTSE0020", "only a global variable can have a visibility");
        if (p == null && wordIs(i, "visibility", 3) && hasValue) throw Xslt30Module.raise(c, node, "XTSE0620", "an abstract variable must not have a value");
        if (i.op != Xslt30Tables.PARAM) return;
        if (wordIs(i, "tunnel", 1) && !(p != null && p.op == Xslt30Tables.TEMPLATE))
        {
            throw Xslt30Module.raise(c, node, "XTSE0020", "only a parameter of a template can be a tunnel parameter");
        }
        if (p != null && p.op == Xslt30Tables.FUNCTION)
        {
            if (hasValue) throw Xslt30Module.raise(c, node, "XTSE0760", "a parameter of a function cannot have a default value");
            if (wordIs(i, "required", 0)) throw Xslt30Module.raise(c, node, "XTSE0020", "a parameter of a function is always required");
            return;
        }
        boolean required = wordIs(i, "required", 1);
        if (required && hasValue) throw Xslt30Module.raise(c, node, "XTSE0010", "a required parameter cannot have a default value");
        if (p != null && p.op == Xslt30Tables.ITERATE)
        {
            if (required) throw Xslt30Module.raise(c, node, "XTSE0020", "a parameter of xsl:iterate cannot be required");
            if (!hasValue && !allowsEmpty(attr(i, "as")))
            {
                throw Xslt30Module.raise(c, node, "XTSE3520", "the parameter of xsl:iterate must have a value");
            }
        }
    }

    /** Two sibling xsl:param or xsl:with-param must have different names. */
    // x30_check_siblings
    private static void checkSiblings(Compiler c, XmlNode node, Instr i, String code)
    {
        for (Instr s = i.parent != null ? i.parent.first : null; s != null && s != i; s = s.next)
        {
            if (s.op == i.op && s.name.equals(i.name)) throw Xslt30Module.raise(c, node, code, "there are two parameters " + i.name.local());
        }
    }

    /** The rules of single instructions that the table does not have. */
    // x30_check_element
    private static void checkElement(Compiler c, XmlNode node, Instr i)
    {
        switch (i.op)
        {
            case Xslt30Tables.TEMPLATE:
            {
                boolean match = attr(i, "match") != null, name = attr(i, "name") != null;
                if (!match && !name) throw Xslt30Module.raise(c, node, "XTSE0500", "xsl:template must have the attribute match or name");
                if (!match && (attr(i, "mode") != null || attr(i, "priority") != null))
                {
                    throw Xslt30Module.raise(c, node, "XTSE0500", "xsl:template without match cannot have the attributes mode and priority");
                }
                if (!name && attr(i, "visibility") != null)
                {
                    throw Xslt30Module.raise(c, node, "XTSE0500", "xsl:template without name cannot have the attribute visibility");
                }
                break;
            }
            case Xslt30Tables.FUNCTION:
            {
                if (i.name.uri() == null) throw Xslt30Module.raise(c, node, "XTSE0740", "the name of the function " + i.name.local() + " must have a namespace");
                Attr a = attr(i, "override"), b = attr(i, "override-extension-function");
                if (a != null && b != null && a.word != b.word)
                {
                    throw Xslt30Module.raise(c, node, "XTSE0020", "override and override-extension-function must be the same");
                }
                Attr s = attr(i, "streamability");
                if (s == null) break;
                int w = findWord("unclassified|absorbing|inspection|filter|shallow-descent|deep-descent|ascent", s.text);
                if (w < 0 && s.text.indexOf(':') < 0 && !s.text.startsWith("Q{")) throw badValue(c, node, "streamability", s.text, "one of the categories of XSLT");
                if (w != 0 && !Xslt30Module.isElement(XmlDomApi.nodeFirstChild(node), "param"))
                {
                    throw Xslt30Module.raise(c, node, "XTSE3155", "a function without parameters has no streamability");
                }
                break;
            }
            case Xslt30Tables.CONTEXT_ITEM:
            case Xslt30Tables.GLOBAL_CONTEXT_ITEM:
                if (attr(i, "as") != null && wordIs(i, "use", 2))
                {
                    throw Xslt30Module.raise(c, node, i.op == Xslt30Tables.CONTEXT_ITEM ? "XTSE3088" : "XTSE3089", "an absent context item has no type");
                }
                if (i.op == Xslt30Tables.CONTEXT_ITEM && wordIs(i, "use", 2) && attr(i.parent, "name") == null)
                {
                    throw Xslt30Module.raise(c, node, "XTSE0020", "a template without a name always has a context item");
                }
                break;
            case Xslt30Tables.MODE:
                if (attr(i, "name") == null && attr(i, "visibility") != null && !wordIs(i, "visibility", 1))
                {
                    throw Xslt30Module.raise(c, node, "XTSE0020", "the unnamed mode must be private");
                }
                break;
            case Xslt30Tables.NUMBER:
                if (attr(i, "value") != null && (attr(i, "select") != null || attr(i, "level") != null || attr(i, "count") != null || attr(i, "from") != null))
                {
                    throw Xslt30Module.raise(c, node, "XTSE0975", "xsl:number with value cannot have select, level, count and from");
                }
                break;
            case Xslt30Tables.SORT:
                if (attr(i, "stable") != null && i.parent.first != i)
                {
                    throw Xslt30Module.raise(c, node, "XTSE1017", "only the first xsl:sort can have the attribute stable");
                }
                break;
            case Xslt30Tables.FOR_EACH_GROUP:
            {
                boolean by = attr(i, "group-by") != null, adjacent = attr(i, "group-adjacent") != null;
                int n = (by ? 1 : 0) + (adjacent ? 1 : 0) + (attr(i, "group-starting-with") != null ? 1 : 0) + (attr(i, "group-ending-with") != null ? 1 : 0);
                if (n != 1)
                {
                    throw Xslt30Module.raise(c, node, "XTSE1080", "xsl:for-each-group must have one of group-by, group-adjacent, group-starting-with and group-ending-with");
                }
                if (!by && !adjacent && (attr(i, "collation") != null || attr(i, "composite") != null))
                {
                    throw Xslt30Module.raise(c, node, "XTSE1090", "collation and composite need group-by or group-adjacent");
                }
                break;
            }
            case Xslt30Tables.ANALYZE_STRING:
                if (!Xslt30Module.isElement(XmlDomApi.nodeFirstChild(node), "matching-substring") &&
                    !Xslt30Module.isElement(XmlDomApi.nodeFirstChild(node), "non-matching-substring"))
                {
                    throw Xslt30Module.raise(c, node, "XTSE1130", "xsl:analyze-string must have xsl:matching-substring or xsl:non-matching-substring in it");
                }
                break;
            case Xslt30Tables.MERGE_SOURCE:
            {
                boolean item = attr(i, "for-each-item") != null, source = attr(i, "for-each-source") != null;
                // The specification does not allow use-accumulators with for-each-item, the suite does.
                if ((item && (source || wordIs(i, "streamable", 1))) || (!item && !source && attr(i, "use-accumulators") != null))
                {
                    throw Xslt30Module.raise(c, node, "XTSE3195", "for-each-item cannot be used with for-each-source and streamable, and use-accumulators needs one of them");
                }
                break;
            }
            case Xslt30Tables.DECIMAL_FORMAT:
            {
                Attr z = attr(i, "zero-digit");
                if (z == null) break;
                int cp = z.text.codePointAt(0);
                if (XPath31Format.digitZero(cp) != cp) throw Xslt30Module.raise(c, node, "XTSE1295", "the zero-digit \"" + z.text + "\" is not a zero");
                break;
            }
            case Xslt30Tables.KEY:
            {
                Attr a = attr(i, "collation");
                if (a == null) break;
                a.text = Xslt30Module.resolve(c, node, a.text, i.st.xpath.baseUri);
                if (!Xslt30Module.isCollation(c, a.text)) throw Xslt30Module.raise(c, node, "XTSE1210", "the collation " + a.text + " is not supported");
                break;
            }
            case Xslt30Tables.IMPORT_SCHEMA:
                throw Xslt30Module.raise(c, node, "XTSE1650", "xsl:import-schema needs a schema aware processor");
            default:
                break;
        }
    }

    private static final String ERR_NS = "http://www.w3.org/2005/xqt-errors";
    private static final String[] ERR_VARS = { "code", "description", "value", "module", "line-number", "column-number" };

    /** Make the instruction of an element with its children. */
    // x30_element
    private static Instr element(Compiler c, XmlNode node, Instr parent)
    {
        Static st = (Static)XmlDomApi.nodeUserData(node);
        boolean isXsl = Xslt30Module.isXsl(node);
        String uri = XmlDomApi.nodeNsUri(node);
        if (!isXsl && !isIn(st.extensions, uri != null ? uri : ""))
        {
            Instr i = newInstr(node, Xslt30.LITERAL_ELEMENT, parent);
            literalElement(c, node, i);
            // Checks that the children can be in a sequence constructor.
            for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = XmlDomApi.nodeNext(n))
            {
                if (isConstructor(n)) continue;
                String name = XmlDomApi.nodeName(n);
                throw Xslt30Module.raise(c, n, "XTSE0010", Xslt30Elements.findElement(name) >= 0 ? "xsl:" + name + " is not allowed here"
                                         : "there is no xsl:" + name + " in XSLT 3.0");
            }
            children(c, node, i);
            return i;
        }
        int op = isXsl ? Xslt30Elements.findElement(XmlDomApi.nodeName(node)) : -1;
        if (op < 0)
        {
            Instr i = newInstr(node, Xslt30.UNKNOWN, parent);
            i.name = new Name(uri, XmlDomApi.nodeName(node));
            for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = XmlDomApi.nodeNext(n)) if (Xslt30Module.isElement(n, "fallback")) element(c, n, i);
            if (i.first == null && isXsl) throw Xslt30Module.raise(c, node, "XTSE0010", "there is no xsl:" + XmlDomApi.nodeName(node) + " in XSLT 3.0");
            return i;
        }
        Element e = Xslt30Elements.element(op);
        Instr i = newInstr(node, op, parent);
        if (parent != null && (op == Xslt30Tables.ON_EMPTY || op == Xslt30Tables.ON_NON_EMPTY)) parent.isConditional = true;
        Local scope = c.scope;
        if (op == Xslt30Tables.CATCH)
        {
            for (int v = 0; v < ERR_VARS.length; v++)
            {
                int slot = bind(c, new Name(ERR_NS, ERR_VARS[v]));
                if (v == 0) i.slot = slot;
            }
        }
        if (op == Xslt30Tables.ACCUMULATOR_RULE) i.slot = bind(c, new Name(null, "value"));
        attributes(c, node, i);
        i.name = declaredName(c, node, i);
        if (parent == null) c.component.decl = i;
        // These say more than the check of the content.
        checkElement(c, node, i);
        checkContent(c, node, e);
        checkSelect(c, node, i);
        boolean isVariable = op == Xslt30Tables.VARIABLE || op == Xslt30Tables.PARAM;
        if (isVariable) checkVariable(c, node, i);
        if (op == Xslt30Tables.PARAM) checkSiblings(c, node, i, "XTSE0580");
        if (op == Xslt30Tables.WITH_PARAM) checkSiblings(c, node, i, "XTSE0670");
        if (op == Xslt30Tables.APPLY_IMPORTS && c.component != null && c.component.overrides != null && hasAttr(c.component.node, "match", null))
        {
            throw Xslt30Module.raise(c, node, "XTSE3460", "a template rule in xsl:override cannot have xsl:apply-imports, use xsl:next-match");
        }

        if (op == Xslt30Tables.TEXT)
        {
            XmlNode t = XmlDomApi.nodeFirstChild(node);
            text(c, node, i, t != null ? XmlDomApi.nodeContent(t) : "");
        }
        // The declarations in xsl:override are components of their own.
        else if (op != Xslt30Tables.OVERRIDE) children(c, node, i);

        c.scope = scope;
        // A variable is in scope after its own element.
        if (isVariable && parent != null) i.slot = bind(c, i.name);
        return i;
    }

    // Checks of the whole stylesheet /////////////////////////////////////////////////////////

    /** Stop with an error at the instruction. */
    // x30_fail
    private static Xslt30Error fail(Compiler c, Instr i, String code, String message)
    {
        c.at = i;
        throw Xslt30Module.raise(c, null, code, message);
    }

    // x30_is_original
    private static boolean isOriginal(Name name)
    {
        return Xslt30.XSL_NS.equals(name.uri()) && name.local().equals("original");
    }

    /** The component that a name in the package refers to. */
    // x30_find_component
    private static Component findComponent(Compiler c, Package from, int kind, Name name)
    {
        if (isOriginal(name) && (kind == Xslt30.C_TEMPLATE || kind == Xslt30.C_ATTRIBUTE_SET))
        {
            String[] error = new String[2];
            Component k = Xslt30Package.original(c, kind, error);
            if (k == null) throw Xslt30Module.raise(c, null, error[0], error[1]);
            return k;
        }
        return Xslt30Package.bind(c.s, from, kind, name, 0);
    }

    /** The child xsl:param (or xsl:with-param) with the name that is not a tunnel parameter. */
    // x30_find_param_instr
    private static Instr findParamInstr(Instr i, int op, Name name)
    {
        for (Instr p = i.first; p != null; p = p.next) if (p.op == op && !wordIs(p, "tunnel", 1) && p.name.equals(name)) return p;
        return null;
    }

    // x30_check_call
    private static void checkCall(Compiler c, Instr i)
    {
        Attr a = attr(i, "name");
        i.target = findComponent(c, i.st.pkg, Xslt30.C_TEMPLATE, a.names[0]);
        if (i.target == null) throw fail(c, i, "XTSE0650", "there is no template with the name " + a.text);
        Instr t = i.target.decl;
        for (Instr w = i.first; w != null; w = w.next)
        {
            if (w.op != Xslt30Tables.WITH_PARAM || wordIs(w, "tunnel", 1)) continue;
            if (findParamInstr(t, Xslt30Tables.PARAM, w.name) == null) throw fail(c, w, "XTSE0680", "the template has no parameter " + w.name.local());
        }
        for (Instr p = t.first; p != null; p = p.next)
        {
            if (p.op != Xslt30Tables.PARAM || !wordIs(p, "required", 1) || wordIs(p, "tunnel", 1)) continue;
            if (findParamInstr(i, Xslt30Tables.WITH_PARAM, p.name) == null)
            {
                throw fail(c, i, "XTSE0690", "the parameter " + p.name.local() + " of the template is required");
            }
        }
    }

    /** Find the xsl:iterate of an xsl:break or xsl:next-iteration, which must be in a tail position. */
    // x30_tail_iterate
    private static Instr tailIterate(Compiler c, Instr i)
    {
        String name = "xsl:" + Xslt30Elements.element(i.op).name();
        for (Instr s = i; s != null; s = s.parent)
        {
            if (s != i && s.op == Xslt30Tables.ITERATE) return s;
            boolean isBranch = s.op == Xslt30Tables.WHEN || s.op == Xslt30Tables.OTHERWISE || s.op == Xslt30Tables.CATCH;
            if (s != i && !isBranch && s.op != Xslt30Tables.IF && s.op != Xslt30Tables.CHOOSE && s.op != Xslt30Tables.TRY) break;
            for (Instr n = isBranch ? null : s.next; n != null; n = n.next)
            {
                if (n.op != Xslt30Tables.FALLBACK && n.op != Xslt30Tables.CATCH)
                {
                    throw fail(c, i, "XTSE3120", name + " must be the last instruction in xsl:iterate");
                }
            }
        }
        Instr outer = i;
        while (outer != null && outer.op != Xslt30Tables.ITERATE) outer = outer.parent;
        throw fail(c, i, outer != null ? "XTSE3120" : "XTSE0010", name + (outer != null ? " is not in a tail position of xsl:iterate" : " is not in xsl:iterate"));
    }

    // x30_check_merge
    private static void checkMerge(Compiler c, Instr i)
    {
        int keys = 0;
        for (Instr s = i.first; s != null; s = s.next)
        {
            if (s.op != Xslt30Tables.MERGE_SOURCE) continue;
            int n = 0;
            for (Instr k = s.first; k != null; k = k.next) if (k.op == Xslt30Tables.MERGE_KEY) n++;
            if (s != i.first && n != keys) throw fail(c, s, "XTSE2200", "every xsl:merge-source must have the same number of xsl:merge-key");
            keys = n;
            Attr a = attr(s, "name");
            for (Instr t = i.first; a != null && t != s; t = t.next)
            {
                Attr b = attr(t, "name");
                if (b != null && a.text.equals(b.text)) throw fail(c, s, "XTSE3190", "there are two xsl:merge-source with the name " + a.text);
            }
        }
    }

    // x30_check_mode_declared
    private static void checkModeDeclared(Compiler c, Instr i, Name mode)
    {
        Package p = i.st.pkg;
        if (!p.declaredModes || mode.local().equals("#all") || mode.local().equals("#current")) return;
        // A template in xsl:override adds rules to a mode of the used package.
        if (c.component != null && c.component.overrides != null) return;
        if (!Xslt30Package.isDeclaredMode(c.s, p, mode)) throw fail(c, i, "XTSE3085", "the mode " + mode.local() + " is not declared");
    }

    // x30_check_modes
    private static void checkModes(Compiler c, Instr i)
    {
        Attr a = attr(i, "mode");
        if (a == null) checkModeDeclared(c, i, i.st.defaultMode);
        for (int n = 0; n < numNames(a); n++) checkModeDeclared(c, i, a.names[n]);
        if (i.op != Xslt30Tables.APPLY_TEMPLATES) return;
        Name mode = a != null ? a.names[0] : i.st.defaultMode;
        if (mode.local().equals("#current") && mode.uri() == null) return;
        i.mode = Xslt30Package.bindMode(c.s, i.st.pkg, mode);
    }

    // x30_check_names
    private static void checkNames(Compiler c, Instr i, String attr, int kind, String code, String message)
    {
        Attr a = attr(i, attr);
        if (a == null) return;
        Component[] targets = new Component[numNames(a)];
        for (int n = 0; n < targets.length; n++)
        {
            if (a.names[n].local().equals("#all")) continue;
            targets[n] = findComponent(c, i.st.pkg, kind, a.names[n]);
            if (targets[n] == null) throw fail(c, i, code, message + a.names[n].local());
        }
        a.targets = targets;
    }

    /** In a sequence constructor xsl:on-empty is the last, and there is only one. */
    // x30_check_on_empty
    private static void checkOnEmpty(Compiler c, Instr i)
    {
        for (Instr n = i.next; n != null; n = n.next)
        {
            if (n.op == Xslt30Tables.FALLBACK || n.op == Xslt30Tables.CATCH) continue;
            if (n.op == Xslt30.LITERAL_TEXT && n.text != null && Xslt30Module.isBlank(n.text, 0)) continue;
            throw fail(c, i, "XTSE0010", "xsl:on-empty must be last");
        }
    }

    // x30_check_tree
    private static void checkTree(Compiler c, Instr i)
    {
        // An error of the checks is at this element.
        c.at = i;
        // The attribute default-mode refers to the mode.
        if (!i.st.defaultMode.local().equals("#unnamed") && (i.parent == null || !i.parent.st.defaultMode.equals(i.st.defaultMode)))
        {
            checkModeDeclared(c, i, i.st.defaultMode);
        }
        switch (i.op)
        {
            case Xslt30Tables.CALL_TEMPLATE: checkCall(c, i); break;
            case Xslt30Tables.APPLY_TEMPLATES: checkModes(c, i); break;
            case Xslt30Tables.TEMPLATE: if (attr(i, "match") != null) checkModes(c, i); break;
            case Xslt30Tables.MERGE: checkMerge(c, i); break;
            case Xslt30Tables.ON_EMPTY: checkOnEmpty(c, i); break;
            case Xslt30Tables.BREAK: tailIterate(c, i); break;
            case Xslt30Tables.NEXT_ITERATION:
            {
                Instr iterate = tailIterate(c, i);
                for (Instr w = i.first; w != null; w = w.next)
                {
                    if (w.op == Xslt30Tables.WITH_PARAM && findParamInstr(iterate, Xslt30Tables.PARAM, w.name) == null)
                    {
                        throw fail(c, w, "XTSE3130", "the xsl:iterate has no parameter " + w.name.local());
                    }
                }
                break;
            }
            case Xslt30Tables.FORK:
            {
                int groups = 0, others = 0;
                for (Instr n = i.first; n != null; n = n.next)
                {
                    if (n.op == Xslt30Tables.FOR_EACH_GROUP) groups++;
                    if (n.op == Xslt30Tables.SEQUENCE) others++;
                }
                if (groups > 1 || (groups > 0 && others > 0)) throw fail(c, i, "XTSE0010", "xsl:fork has one xsl:for-each-group or only xsl:sequence in it");
                break;
            }
            default:
                break;
        }
        checkNames(c, i, "use-attribute-sets", Xslt30.C_ATTRIBUTE_SET, "XTSE0710", "there is no attribute set ");
        checkNames(c, i, "use-accumulators", Xslt30.C_ACCUMULATOR, "XTSE3300", "there is no accumulator ");
        checkNames(c, i, "use-character-maps", Xslt30.C_CHARACTER_MAP, "XTSE1590", "there is no character map ");
        for (Instr n = i.first; n != null; n = n.next) checkTree(c, n);
    }

    /** Whether the attribute sets or character maps that from uses lead to the name. */
    // x30_is_circular
    private static boolean isCircular(Compiler c, Component from, Name name, String attr, int depth)
    {
        if (depth > c.s.numComponents) return false;
        for (Component k = c.s.first; k != null; k = k.next)
        {
            if (k.kind != from.kind || k.overridden || k.pkg != from.pkg || !k.name.equals(from.name)) continue;
            Attr a = attr(k.decl, attr);
            for (int n = 0; n < numNames(a); n++)
            {
                if (a.names[n].equals(name)) return true;
                if (isOriginal(a.names[n])) continue;
                // A circle through another package is found when the transform runs.
                Component next = findComponent(c, k.pkg, from.kind, a.names[n]);
                if (next != null && next.pkg == k.pkg && isCircular(c, next, name, attr, depth + 1)) return true;
            }
        }
        return false;
    }

    // Declarations ///////////////////////////////////////////////////////////////////////////

    // x30_component_kind
    private static int componentKind(int op)
    {
        switch (op)
        {
            case Xslt30Tables.TEMPLATE: return Xslt30.C_TEMPLATE;
            case Xslt30Tables.FUNCTION: return Xslt30.C_FUNCTION;
            case Xslt30Tables.VARIABLE:
            case Xslt30Tables.PARAM: return Xslt30.C_VARIABLE;
            case Xslt30Tables.ATTRIBUTE_SET: return Xslt30.C_ATTRIBUTE_SET;
            case Xslt30Tables.KEY: return Xslt30.C_KEY;
            case Xslt30Tables.ACCUMULATOR: return Xslt30.C_ACCUMULATOR;
            case Xslt30Tables.CHARACTER_MAP: return Xslt30.C_CHARACTER_MAP;
            case Xslt30Tables.MODE: return Xslt30.C_MODE;
            case Xslt30Tables.OUTPUT: return Xslt30.C_OUTPUT;
            case Xslt30Tables.DECIMAL_FORMAT: return Xslt30.C_DECIMAL_FORMAT;
            default: return Xslt30.C_OTHER;
        }
    }

    /** Make the component of a declaration with its name, the rest comes later. */
    // x30_register
    private static void register(Compiler c, Declaration d)
    {
        XmlNode node = d.node;
        Static st = (Static)XmlDomApi.nodeUserData(node);
        boolean simplified = !Xslt30Module.isXsl(node);
        int op = simplified ? Xslt30Tables.TEMPLATE : Xslt30Elements.findElement(XmlDomApi.nodeName(node));
        String element = "xsl:" + XmlDomApi.nodeName(node);
        char kind = op < 0 ? '-' : Xslt30Elements.element(op).kind();
        boolean isExpose = op == Xslt30Tables.EXPOSE && Xslt30Module.isElement(XmlDomApi.nodeParent(node), "package");
        if (!d.isRoot && !simplified && kind != 'D' && kind != 'B' && !isExpose)
        {
            // A declaration of a later version is ignored.
            if (st.version > 3.0) return;
            throw Xslt30Module.raise(c, node, "XTSE0010", op < 0 ? "there is no " + element + " in XSLT 3.0" : element + " is not a declaration");
        }
        Component k = d.component;
        if (k == null)
        {
            k = new Component();
            k.kind = componentKind(op);
            String name = simplified ? null : Xslt30Module.domAttr(node, "name", null);
            if (name != null && k.kind != Xslt30.C_OTHER) k.name = Xslt30Module.name(c, node, st, name);
            else if (name == null && (kind == 'B' || op == Xslt30Tables.PARAM || op == Xslt30Tables.FUNCTION))
            {
                throw Xslt30Module.raise(c, node, "XTSE0010", element + " must have the attribute name");
            }
            if (k.kind == Xslt30.C_VARIABLE) Xslt30Module.addGlobal(c, k);
            for (XmlNode n = XmlDomApi.nodeFirstChild(node); op == Xslt30Tables.FUNCTION && n != null; n = XmlDomApi.nodeNext(n))
            {
                if (Xslt30Module.isElement(n, "param")) k.arity++;
            }
        }
        k.node = node;
        k.pkg = st.pkg;
        k.overrides = d.overrides;
        k.precedence = d.level.precedence;
        k.firstPrecedence = d.level.firstPrecedence;
        k.position = c.s.numComponents++;
        k.function.id = Xslt30.FIRST_FUNCTION + k.position;
        if (c.s.last != null) c.s.last.next = k;
        else c.s.first = k;
        c.s.last = k;
    }

    /** Find the declarations that others with the same name override. */
    // x30_override
    private static void override(Compiler c)
    {
        for (Component a = c.s.first; a != null; a = a.next)
        {
            String code = a.kind == Xslt30.C_TEMPLATE ? "XTSE0660" : a.kind == Xslt30.C_FUNCTION ? "XTSE0770"
                : a.kind == Xslt30.C_VARIABLE ? "XTSE0630" : a.kind == Xslt30.C_CHARACTER_MAP ? "XTSE1580"
                : a.kind == Xslt30.C_ACCUMULATOR ? "XTSE3350" : null;
            if (code == null || a.name.local() == null) continue;
            boolean same = false;
            for (Component b = c.s.first; b != null; b = b.next)
            {
                if (b == a || b.kind != a.kind || b.arity != a.arity || b.pkg != a.pkg || !a.name.equals(b.name)) continue;
                if (b.precedence > a.precedence) a.overridden = true;
                if (b.precedence == a.precedence && b.position < a.position) same = true;
            }
            if (same && !a.overridden)
            {
                throw Xslt30Module.raise(c, a.node, code, "xsl:" + XmlDomApi.nodeName(a.node) + " " + a.name.local() + " is declared twice");
            }
        }
    }

    // x30_alias_uri
    private static String aliasUri(Compiler c, Component k, String attr)
    {
        Static st = (Static)XmlDomApi.nodeUserData(k.node);
        String prefix = Xslt30Module.domAttr(k.node, attr, null);
        if (prefix == null) throw Xslt30Module.raise(c, k.node, "XTSE0010", "xsl:namespace-alias must have the attribute " + attr);
        prefix = Xslt30Module.trim(prefix);
        String uri = prefix.equals("#default") ? (st.defaultNs != null ? st.defaultNs : "") : Xslt30Module.prefix(st, prefix);
        if (uri == null) throw Xslt30Module.raise(c, k.node, "XTSE0812", "the prefix " + prefix + " is not declared");
        return uri;
    }

    // x30_namespace_alias
    private static void namespaceAlias(Compiler c, Component k)
    {
        String from = aliasUri(c, k, "stylesheet-prefix"), to = aliasUri(c, k, "result-prefix");
        String prefix = Xslt30Module.trim(Xslt30Module.domAttr(k.node, "result-prefix", null));
        Alias a = c.s.aliases;
        while (a != null && (a.pkg != k.pkg || !a.from.equals(from))) a = a.next;
        if (a != null)
        {
            // Conflicts are only errors when no other declaration has a higher precedence.
            if (a.precedence > k.precedence) return;
            if (a.precedence == k.precedence && !a.to.equals(to))
            {
                for (Component b = k.next; b != null; b = b.next)
                {
                    if (Xslt30Module.isElement(b.node, "namespace-alias") && b.pkg == k.pkg && b.precedence > k.precedence &&
                        aliasUri(c, b, "stylesheet-prefix").equals(from)) return;
                }
                throw Xslt30Module.raise(c, k.node, "XTSE0810", "there are two aliases for the namespace " + from);
            }
        }
        else
        {
            a = new Alias();
            a.from = from;
            a.pkg = k.pkg;
            a.next = c.s.aliases;
            c.s.aliases = a;
        }
        a.to = to;
        a.prefix = prefix.equals("#default") ? "" : prefix;
        a.precedence = k.precedence;
    }

    /** Whether the component is a declaration of the same mode, output or decimal format. */
    private static boolean isSame(Component k, Component first)
    {
        return k.kind == first.kind && k.pkg == first.pkg && k.name.equals(first.name);
    }

    /** Merge the attributes of the declarations of the same mode, output or decimal format. */
    // x30_merge
    private static void merge(Compiler c, Component first)
    {
        String code = first.kind == Xslt30.C_MODE ? "XTSE0545" : first.kind == Xslt30.C_OUTPUT ? "XTSE1560" : "XTSE1290";
        for (Merged m = c.s.merged; m != null; m = m.next)
        {
            if (m.kind == first.kind && m.pkg == first.pkg && m.name.equals(first.name)) return;
        }
        Merged m = new Merged();
        m.kind = first.kind;
        m.name = first.name;
        m.pkg = first.pkg;
        m.next = c.s.merged;
        c.s.merged = m;
        for (Component k = first; k != null; k = k.next)
        {
            if (!isSame(k, first)) continue;
            for (Attr a = k.decl.attrs; a != null; a = a.next)
            {
                if (a.name.equals("name")) continue;
                boolean isList = a.name.equals("cdata-section-elements") || a.name.equals("suppress-indentation") || a.name.equals("use-character-maps");
                Attr best = a;
                int precedence = k.precedence;
                boolean conflict = false;
                for (Component o = first; o != null; o = o.next)
                {
                    Attr b = isSame(o, first) ? attr(o.decl, a.name) : null;
                    if (b == null) continue;
                    if (o.precedence > precedence)
                    {
                        best = b;
                        precedence = o.precedence;
                        conflict = false;
                    }
                    else if (o.precedence == precedence && b != best && b.word == best.word)
                    {
                        boolean same = numNames(b) == numNames(best) && (numNames(b) > 0 || b.word >= 0 || b.text.equals(best.text));
                        for (int n = 0; same && n < numNames(b); n++) same = hasName(best, b.names[n]);
                        if (!same) conflict = true;
                    }
                    else if (o.precedence == precedence && b.word != best.word) conflict = true;
                }
                if (conflict && !isList)
                {
                    throw Xslt30Module.raise(c, k.node, code, "the attribute " + a.name + " of xsl:" + XmlDomApi.nodeName(k.node) + " has two values");
                }
                Attr end = m.attrs;
                while (end != null && !end.name.equals(a.name) && end.next != null) end = end.next;
                if (end != null && end.name.equals(a.name)) continue;
                Attr x = copy(best);
                if (end == null) m.attrs = x;
                else end.next = x;
                if (!isList) continue;
                // The names of all declarations.
                List<Name> names = new ArrayList<>();
                for (Component o = first; o != null; o = o.next)
                {
                    Attr b = isSame(o, first) ? attr(o.decl, a.name) : null;
                    for (int n = 0; n < numNames(b); n++) names.add(b.names[n]);
                }
                x.names = names.toArray(new Name[0]);
            }
        }
    }

    /** A copy of the attribute that is not in a list. */
    private static Attr copy(Attr a)
    {
        Attr x = new Attr();
        x.name = a.name;
        x.qname = a.qname;
        x.kind = a.kind;
        x.text = a.text;
        x.word = a.word;
        x.expr = a.expr;
        x.parts = a.parts;
        x.names = a.names;
        x.targets = a.targets;
        return x;
    }

    private static Attr mergedAttr(Merged m, String name)
    {
        Attr a = m.attrs;
        while (a != null && !a.name.equals(name)) a = a.next;
        return a;
    }

    /** The characters of a decimal format that must be different, with their values when they are not given. */
    private static final String[][] FORMAT_CHARS =
    {
        { "decimal-separator", "." }, { "grouping-separator", "," }, { "percent", "%" }, { "per-mille", "\u2030" },
        { "zero-digit", "0" }, { "digit", "#" }, { "pattern-separator", ";" }, { "exponent-separator", "e" },
    };

    /** The characters of a decimal format must be different. */
    // x30_check_decimal_format
    private static void checkDecimalFormat(Compiler c, Merged m)
    {
        String[] values = new String[FORMAT_CHARS.length];
        for (int i = 0; i < values.length; i++)
        {
            Attr a = mergedAttr(m, FORMAT_CHARS[i][0]);
            values[i] = a != null ? a.text : FORMAT_CHARS[i][1];
            for (int k = 0; k < i; k++)
            {
                if (!values[i].equals(values[k])) continue;
                throw Xslt30Module.raise(c, null, "XTSE1300", FORMAT_CHARS[k][0] + " and " + FORMAT_CHARS[i][0] + " of the decimal format are the same character");
            }
        }
    }

    // x30_format_char
    private static int formatChar(Merged m, String name, int absent)
    {
        Attr a = mergedAttr(m, name);
        return a != null ? a.text.codePointAt(0) : absent;
    }

    /** The decimal formats are compiled before the expressions, which refer to them. */
    // x30_decimal_formats
    private static void decimalFormats(Compiler c)
    {
        for (Component k = c.s.first; k != null; k = k.next) if (k.kind == Xslt30.C_DECIMAL_FORMAT) compileComponent(c, k);
        for (Component k = c.s.first; k != null; k = k.next) if (k.kind == Xslt30.C_DECIMAL_FORMAT) merge(c, k);
        c.at = null;
        for (Package p = c.s.top; p != null; p = p.next) packageFormats(c, p);
    }

    // x30_package_formats
    private static void packageFormats(Compiler c, Package p)
    {
        List<NamedDecimalFormat> formats = new ArrayList<>();
        for (Merged m = c.s.merged; m != null; m = m.next)
        {
            if (m.kind != Xslt30.C_DECIMAL_FORMAT || m.pkg != p) continue;
            checkDecimalFormat(c, m);
            NamedDecimalFormat f = new NamedDecimalFormat();
            f.uri = m.name.uri();
            f.local = m.name.local();
            formats.add(f);
            XPath31Format.DecimalFormat d = f.format;
            d.decimalSeparator = formatChar(m, "decimal-separator", d.decimalSeparator);
            d.groupingSeparator = formatChar(m, "grouping-separator", d.groupingSeparator);
            d.exponentSeparator = formatChar(m, "exponent-separator", d.exponentSeparator);
            d.minusSign = formatChar(m, "minus-sign", d.minusSign);
            d.percent = formatChar(m, "percent", d.percent);
            d.perMille = formatChar(m, "per-mille", d.perMille);
            d.zeroDigit = formatChar(m, "zero-digit", d.zeroDigit);
            d.digit = formatChar(m, "digit", d.digit);
            d.patternSeparator = formatChar(m, "pattern-separator", d.patternSeparator);
            Attr a = mergedAttr(m, "infinity");
            if (a != null) d.infinity = a.text;
            a = mergedAttr(m, "NaN");
            if (a != null) d.nan = a.text;
            if (XPath31Format.digitZero(d.zeroDigit) != d.zeroDigit) throw Xslt30Module.raise(c, null, "XTSE1295", "the zero-digit of a decimal format is not a zero");
        }
        p.formats = formats;
    }

    // The rules of the modes /////////////////////////////////////////////////////////////////

    private static final int[] NO_RULES = new int[0];

    /** The numbers of the rules of the mode, in order, that match a node with the local name and need that name. */
    // xml_xslt30_named_rules
    static int[] namedRules(Mode m, String name)
    {
        int[] rules = name != null ? m.named.get(name) : null;
        return rules != null ? rules : NO_RULES;
    }

    private static int[] append(int[] list, int number)
    {
        int[] longer = Arrays.copyOf(list, list.length + 1);
        longer[list.length] = number;
        return longer;
    }

    /** Index the rules of the mode by the local name of the nodes they match. */
    // x30_index_rules
    private static void indexRules(Mode m)
    {
        List<Integer> other = new ArrayList<>();
        for (int i = 0; i < m.rules.length; i++)
        {
            Rule r = m.rules[i];
            List<String> names = new ArrayList<>();
            boolean any = false;
            for (int a = r.alternative; a < r.alternative + r.numAlternatives && !any; a++)
            {
                String name = XPath31Pattern.name(r.pattern, a);
                if (name == null) any = true;
                // Two alternatives of one rule can have the same name.
                else if (!names.contains(name)) names.add(name);
            }
            // A rule that some node of any name can match is only in the other list.
            if (any) other.add(i);
            else for (String name : names) m.named.put(name, append(namedRules(m, name), i));
        }
        m.other = other.stream().mapToInt(Integer::intValue).toArray();
    }

    // x30_compare_rules
    private static int compareRules(Rule x, Rule y)
    {
        if (x.component.precedence != y.component.precedence) return x.component.precedence > y.component.precedence ? -1 : 1;
        if (x.priority != y.priority) return x.priority > y.priority ? -1 : 1;
        if (x.component != y.component) return x.component.position > y.component.position ? -1 : 1;
        return Integer.compare(y.alternative, x.alternative);
    }

    // x30_add_mode
    private static Mode addMode(Compiler c, Package p, Name name, Package overrides)
    {
        if (name.local() == null) name = new Name(name.uri(), "#unnamed");
        Mode end = null;
        for (Mode m = c.s.modes; m != null; m = m.next)
        {
            if (m.pkg == p && m.overrides == overrides && m.name.equals(name)) return m;
            end = m;
        }
        Mode m = new Mode();
        m.name = name;
        m.pkg = p;
        m.overrides = overrides;
        for (Merged d = c.s.merged; d != null && overrides == null; d = d.next)
        {
            Name n = d.name.local() != null ? d.name : new Name(d.name.uri(), "#unnamed");
            if (d.kind == Xslt30.C_MODE && d.pkg == p && n.equals(name)) m.decl = d;
        }
        if (end == null) c.s.modes = m;
        else end.next = m;
        return m;
    }

    /** The modes of the template, its default mode when it has no attribute mode. */
    // x30_template_modes
    private static Name[] templateModes(Component k)
    {
        Attr a = attr(k.decl, "mode");
        return a != null ? a.names : new Name[] { k.decl.st.defaultMode };
    }

    /** The modes of a package and their rules. A template rule in xsl:override adds a rule to a mode
        of the used package: the package gets its own mode, whose rules come before those of the
        mode of the used package. */
    // x30_package_modes
    private static void packageModes(Compiler c, Package p)
    {
        addMode(c, p, Name.UNNAMED, null);
        addMode(c, p, new Name(null, "#all"), null);
        for (Merged m = c.s.merged; m != null; m = m.next) if (m.kind == Xslt30.C_MODE && m.pkg == p) addMode(c, p, m.name, null);
        for (Component k = c.s.first; k != null; k = k.next)
        {
            if (k.kind != Xslt30.C_TEMPLATE || k.pkg != p || attr(k.decl, "match") == null) continue;
            for (Name name : templateModes(k))
            {
                if (k.overrides == null)
                {
                    addMode(c, p, name, null);
                    continue;
                }
                c.at = k.decl;
                int[] v = new int[1];
                Mode base = Xslt30Package.overriddenMode(c, k, name, v);
                Mode m = addMode(c, p, name, k.overrides);
                m.base = base;
                m.decl = base.decl;
                m.visibility = v[0];
            }
        }
        c.at = null;
        for (Mode m = c.s.modes; m != null; m = m.next)
        {
            if (m.pkg != p) continue;
            if (m.overrides == null) m.visibility = Xslt30Package.modeVisibility(c, m);
            List<Rule> rules = new ArrayList<>();
            for (Component k = c.s.first; k != null; k = k.next)
            {
                Attr match = k.kind == Xslt30.C_TEMPLATE ? attr(k.decl, "match") : null;
                if (match == null || k.pkg != p || k.overrides != m.overrides) continue;
                boolean in = false;
                for (Name name : templateModes(k)) if (name.local().equals("#all") || name.equals(m.name)) in = true;
                if (!in) continue;
                Attr priority = attr(k.decl, "priority");
                int size = XPath31Pattern.size(match.expr);
                for (int i = 0; i < (priority != null ? 1 : size); i++)
                {
                    Rule r = new Rule();
                    r.component = k;
                    r.pattern = match.expr;
                    r.alternative = i;
                    r.numAlternatives = priority != null ? size : 1;
                    r.priority = priority != null ? Double.parseDouble(priority.text) : XPath31Pattern.priority(match.expr, i);
                    rules.add(r);
                }
            }
            rules.sort(Xslt30Compile::compareRules);
            if (m.base != null) rules.addAll(Arrays.asList(m.base.rules));
            m.rules = rules.toArray(new Rule[0]);
            indexRules(m);
        }
    }

    // x30_make_modes
    private static void makeModes(Compiler c)
    {
        // A used package comes after its user, and its modes are made first.
        List<Package> all = new ArrayList<>();
        for (Package p = c.s.top; p != null; p = p.next) all.add(p);
        for (int i = all.size() - 1; i >= 0; i--) packageModes(c, all.get(i));
    }

    /** The collation of the declaration of a key. */
    private static String keyCollation(Component k)
    {
        Attr a = attr(k.decl, "collation");
        String s = a != null ? a.text : k.decl.st.xpath.defaultCollation;
        return s != null ? s : "http://www.w3.org/2005/xpath-functions/collation/codepoint";
    }

    /** The declarations of the same key must agree on the collation and composite. */
    // x30_check_key
    private static void checkKey(Compiler c, Component k)
    {
        for (Component o = c.s.first; o != k; o = o.next)
        {
            if (o.kind != Xslt30.C_KEY || !o.name.equals(k.name)) continue;
            if (!keyCollation(o).equals(keyCollation(k))) throw Xslt30Module.raise(c, k.node, "XTSE1220", "the key " + k.name.local() + " has two collations");
            if (wordIs(o.decl, "composite", 1) != wordIs(k.decl, "composite", 1))
            {
                throw Xslt30Module.raise(c, k.node, "XTSE1222", "the key " + k.name.local() + " must always or never be composite");
            }
        }
    }

    /** A simplified stylesheet: the element in a template with match="/". */
    // x30_simplified
    private static void simplified(Compiler c, Component k)
    {
        Instr t = newInstr(k.node, Xslt30Tables.TEMPLATE, null);
        k.decl = t;
        Attr a = newAttr(t, "match", Xslt30.V_PATTERN, "/");
        a.expr = Xslt30Module.pattern(c, k.node, t.st, a.text);
        element(c, k.node, t);
    }

    /** Mark the xsl:call-template that the instructions end with, also in the last xsl:choose or
        xsl:if. */
    // x30_mark_tail
    private static void markTail(Instr first)
    {
        if (first == null || (first.parent != null && first.parent.isConditional)) return;
        Instr last = first;
        while (last.next != null) last = last.next;
        switch (last.op)
        {
            case Xslt30Tables.CALL_TEMPLATE:
                last.isTail = true;
                return;
            case Xslt30Tables.CHOOSE:
                for (Instr w = last.first; w != null; w = w.next) markTail(w.first);
                return;
            case Xslt30Tables.IF:
                markTail(last.first);
                return;
            case Xslt30Tables.SEQUENCE:
                if (attr(last, "select") == null) markTail(last.first);
                return;
            default:
                return;
        }
    }

    // x30_compile_component
    private static void compileComponent(Compiler c, Component k)
    {
        c.component = k;
        c.scope = null;
        if (!Xslt30Module.isXsl(k.node))
        {
            simplified(c, k);
            return;
        }
        int op = Xslt30Elements.findElement(XmlDomApi.nodeName(k.node));
        if (op == Xslt30Tables.STYLESHEET || op == Xslt30Tables.TRANSFORM || op == Xslt30Tables.PACKAGE)
        {
            k.decl = newInstr(k.node, op, null);
            if (!hasAttr(k.node, "version", null))
            {
                throw Xslt30Module.raise(c, k.node, "XTSE0010", "xsl:" + XmlDomApi.nodeName(k.node) + " must have the attribute version");
            }
            attributes(c, k.node, k.decl);
            return;
        }
        element(c, k.node, null);
        // The result of a template with as is converted, so its calls are not the last thing it does.
        if (op == Xslt30Tables.TEMPLATE && k.decl != null && attr(k.decl, "as") == null) markTail(k.decl.first);
        if (op != Xslt30Tables.FUNCTION) return;
        Expr[] types = new Expr[k.arity];
        int n = 0;
        for (Instr p = k.decl.first; p != null && n < k.arity; p = p.next)
        {
            Attr as = attr(p, "as");
            if (p.op == Xslt30Tables.PARAM) types[n++] = as != null ? as.expr : null;
        }
        Attr as = attr(k.decl, "as");
        k.function.paramTypes = types;
        k.function.resultType = as != null ? as.expr : null;
    }

    /** The same element in xsl:strip-space and xsl:preserve-space with the same precedence, and
        modules that both strip and preserve the type annotations. */
    // x30_check_pairs
    private static void checkPairs(Compiler c, Component k)
    {
        for (Component o = c.s.first; o != k; o = o.next)
        {
            // Both errors are within one package.
            if (o.pkg != k.pkg) continue;
            Attr a = attr(o.decl, "input-type-annotations"), b = attr(k.decl, "input-type-annotations");
            if (a != null && b != null && a.word != b.word && a.word != 2 && b.word != 2)
            {
                throw Xslt30Module.raise(c, k.node, "XTSE0265", "input-type-annotations is strip in one module and preserve in another");
            }
            if (o.precedence != k.precedence || !((o.decl.op == Xslt30Tables.STRIP_SPACE && k.decl.op == Xslt30Tables.PRESERVE_SPACE) ||
                                                  (o.decl.op == Xslt30Tables.PRESERVE_SPACE && k.decl.op == Xslt30Tables.STRIP_SPACE))) continue;
            a = attr(o.decl, "elements");
            b = attr(k.decl, "elements");
            for (Name name : a.names)
            {
                if (hasName(b, name)) throw Xslt30Module.raise(c, k.node, "XTSE0270", "the space of " + name.local() + " is both stripped and preserved");
            }
        }
    }

    /** The global context item: at most one per module, and they must agree. */
    // x30_check_context_item
    private static void checkContextItem(Compiler c, Component k)
    {
        for (Component o = c.s.first; o != k; o = o.next)
        {
            // Each package has its own global context item.
            if (o.decl == null || o.decl.op != Xslt30Tables.GLOBAL_CONTEXT_ITEM || o.pkg != k.pkg) continue;
            // The text of a type can have other spaces, so compare without them.
            boolean same = XmlDomApi.nodeDom(o.node) != XmlDomApi.nodeDom(k.node);
            for (String name : new String[] { "as", "use" })
            {
                Attr a = attr(o.decl, name), b = attr(k.decl, name);
                if (a != null && b != null ? !Xslt30Package.sameButSpaces(a.text, b.text) : a != b) same = false;
            }
            if (!same) throw Xslt30Module.raise(c, k.node, "XTSE3087", "xsl:global-context-item is declared twice");
        }
    }

    // x30_compile_all
    private static void compileAll(Compiler c)
    {
        for (Declaration d = c.first; d != null; d = d.next) register(c, d);
        override(c);
        Xslt30Package.visibilities(c);
        for (Component k = c.s.first; k != null; k = k.next) if (Xslt30Module.isElement(k.node, "namespace-alias")) namespaceAlias(c, k);
        decimalFormats(c);
        for (Component k = c.s.first; k != null; k = k.next) if (k.kind != Xslt30.C_DECIMAL_FORMAT) compileComponent(c, k);
        for (Component k = c.s.first; k != null; k = k.next)
        {
            if (k.kind == Xslt30.C_MODE || k.kind == Xslt30.C_OUTPUT) merge(c, k);
            if (k.kind == Xslt30.C_KEY) checkKey(c, k);
            if (k.decl.op == Xslt30Tables.GLOBAL_CONTEXT_ITEM) checkContextItem(c, k);
            checkPairs(c, k);
        }
        makeModes(c);
        Xslt30Package.checkPackages(c);
        for (Component k = c.s.first; k != null; k = k.next)
        {
            c.component = k;
            checkTree(c, k.decl);
        }
        c.component = null;
        c.at = null;
        for (Component k = c.s.first; k != null; k = k.next)
        {
            if (k.overridden) continue;
            if (k.kind == Xslt30.C_ATTRIBUTE_SET && isCircular(c, k, k.name, "use-attribute-sets", 0))
            {
                throw Xslt30Module.raise(c, k.node, "XTSE0720", "the attribute set " + k.name.local() + " uses itself");
            }
            Attr sets = k.kind == Xslt30.C_ATTRIBUTE_SET && wordIs(k.decl, "streamable", 1) ? attr(k.decl, "use-attribute-sets") : null;
            for (int n = 0; n < numNames(sets); n++)
            {
                Component o = sets.targets[n];
                if (!wordIs(o.decl, "streamable", 1)) throw Xslt30Module.raise(c, k.node, "XTSE0730", "the attribute set " + o.name.local() + " is not streamable");
            }
            if (k.kind == Xslt30.C_CHARACTER_MAP && isCircular(c, k, k.name, "use-character-maps", 0))
            {
                throw Xslt30Module.raise(c, k.node, "XTSE1600", "the character map " + k.name.local() + " uses itself");
            }
        }
    }

    // The api ////////////////////////////////////////////////////////////////////////////////

    /** Compile the stylesheet, which is not changed. settings can be null. Throws {@link Xslt30Error}. */
    // xml_xslt30_compile
    static Stylesheet compile(XmlDocument dom, Xslt30.Settings settings)
    {
        // fn:transform in a static expression compiles with the same settings.
        Compiler c = Xslt30Module.newCompiler(settings);
        Xslt30Transform transformer = new Xslt30Transform(settings, null);
        c.plain.transform = transformer;
        try
        {
            Xslt30Module.readModules(c, dom);
            compileAll(c);
        }
        catch (Xslt30Error e)
        {
            // What fn:error was called with is a value of the compiler, so a static error has none.
            throw e.info == null ? e : new Xslt30Error(e.code, e.text, e.notImplemented, e.uri, e.line, null);
        }
        // The callbacks are only for the compiler.
        Xslt30Module.finishNames(c);
        transformer.forgetSettings();
        return c.s;
    }
}
