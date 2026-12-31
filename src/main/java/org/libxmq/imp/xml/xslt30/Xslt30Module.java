/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.InvalidPathException;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import org.libxmq.ParseException;
import org.libxmq.XMQ;
import org.libxmq.imp.XsltSupport;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.FilePermissions;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlEntityExpander;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlParseException;
import org.libxmq.imp.xml.XmlParser;
import org.libxmq.imp.xml.XmlUri;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.HostFunction;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31Collation;
import org.libxmq.imp.xml.xpath31.XPath31Decimal;
import org.libxmq.imp.xml.xpath31.XPath31Error;
import org.libxmq.imp.xml.xpath31.XPath31Host;
import org.libxmq.imp.xml.xpath31.XPath31Pattern;
import org.libxmq.imp.xml.xslt30.Xslt30.Compiler;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Declaration;
import org.libxmq.imp.xml.xslt30.Xslt30.Expose;
import org.libxmq.imp.xml.xslt30.Xslt30.Instr;
import org.libxmq.imp.xml.xslt30.Xslt30.Level;
import org.libxmq.imp.xml.xslt30.Xslt30.Local;
import org.libxmq.imp.xml.xslt30.Xslt30.Module;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Part;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;
import org.libxmq.imp.xml.xslt30.Xslt30.StaticParam;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * Read the modules of an XSLT 3.0 stylesheet, a port of xml_xslt30_module.c: strip the whitespace,
 * evaluate the shadow attributes, use-when and the static variables, follow xsl:include and
 * xsl:import, and make the list of the declarations in the order of the stylesheet tree. Also the
 * functions that the parts of the compiler share.
 */
final class Xslt30Module
{
    private Xslt30Module()
    {
    }

    static final String XML_NS = "http://www.w3.org/XML/1998/namespace";
    static final String FN_NS = "http://www.w3.org/2005/xpath-functions";
    /** More nested elements than this is an error, the same limit in C and Java. */
    private static final int MAX_DEPTH = 1000;
    /** Included and imported modules inside each other. */
    private static final int MAX_MODULES = 100;

    // Errors /////////////////////////////////////////////////////////////////////////////////

    // x30_module_uri
    private static String moduleUri(XmlNode node)
    {
        String uri = node != null ? XmlDomApi.domUrl(XmlDomApi.nodeDom(node)) : null;
        return uri != null ? uri : "";
    }

    // x30_error_position
    private static Xslt30Error error(Compiler c, XmlNode node, String code, String message, boolean notImplemented, XPath31Error.Info info)
    {
        Instr at = c.at;
        String uri = node != null ? moduleUri(node) : at != null ? at.uri : "";
        int line = node != null ? XmlDomApi.nodeLine(node) : at != null ? at.line : 0;
        return new Xslt30Error(code, message, notImplemented, uri, line, info);
    }

    /** Stop with a static error at the node (may be null). */
    // xml_xslt30_raise
    static Xslt30Error raise(Compiler c, XmlNode node, String code, String message)
    {
        throw error(c, node, code, message, code.isEmpty(), null);
    }

    // xml_xslt30_raise_error
    static Xslt30Error raiseError(Compiler c, XmlNode node, XPath31Error e)
    {
        throw error(c, node, e.notImplemented ? "" : e.code, e.text, e.notImplemented || e.code.isEmpty(), e.info);
    }

    // Elements and texts /////////////////////////////////////////////////////////////////////

    // xml_xslt30_is_xsl
    static boolean isXsl(XmlNode node)
    {
        return XmlDomApi.nodeKind(node) == XmlDomApi.ELEMENT && Xslt30.XSL_NS.equals(XmlDomApi.nodeNsUri(node));
    }

    // xml_xslt30_is_element
    static boolean isElement(XmlNode node, String local)
    {
        return node != null && isXsl(node) && XmlDomApi.nodeName(node).equals(local);
    }

    // x30_is_text
    static boolean isText(XmlNode node)
    {
        int k = XmlDomApi.nodeKind(node);
        return k == XmlDomApi.TEXT || k == XmlDomApi.CDATA;
    }

    /** The value of the attribute, null when there is none. */
    // xml_xslt30_dom_attr
    static String domAttr(XmlNode node, String name, String uri)
    {
        XmlAttr a = XmlDomApi.nodeGetAttr(node, name, uri);
        return a != null ? XmlDomApi.nodeStringValue(a) : null;
    }

    // x30_is_space
    static boolean isSpace(char ch)
    {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
    }

    // x30_is_blank
    static boolean isBlank(String s, int from)
    {
        for (int i = from; i < s.length(); i++) if (!isSpace(s.charAt(i))) return false;
        return true;
    }

    /** The next token separated by whitespace from the position p[0], which is moved after it, null at the end. */
    // xml_xslt30_token
    static String token(String s, int[] p)
    {
        int i = p[0];
        while (i < s.length() && isSpace(s.charAt(i))) i++;
        int start = i;
        while (i < s.length() && !isSpace(s.charAt(i))) i++;
        p[0] = i;
        return i > start ? s.substring(start, i) : null;
    }

    // xml_xslt30_trim
    static String trim(String s)
    {
        int from = 0, to = s.length();
        while (from < to && isSpace(s.charAt(from))) from++;
        while (to > from && isSpace(s.charAt(to - 1))) to--;
        return s.substring(from, to);
    }

    /** yes true 1 gives 1, no false 0 gives 0, others -1. */
    // xml_xslt30_bool
    static int bool(String s)
    {
        if (s.equals("yes") || s.equals("true") || s.equals("1")) return 1;
        if (s.equals("no") || s.equals("false") || s.equals("0")) return 0;
        return -1;
    }

    private static final List<String> RESERVED = Arrays.asList(
        Xslt30.XSL_NS, "http://www.w3.org/2005/xpath-functions", "http://www.w3.org/2005/xpath-functions/math",
        "http://www.w3.org/2005/xpath-functions/map", "http://www.w3.org/2005/xpath-functions/array",
        "http://www.w3.org/XML/1998/namespace", "http://www.w3.org/2001/XMLSchema",
        "http://www.w3.org/2001/XMLSchema-instance", "http://www.w3.org/2005/xqt-errors", "http://www.w3.org/2000/xmlns/");

    /** Whether a stylesheet must not use the namespace for the names of its declarations. */
    // xml_xslt30_is_reserved
    static boolean isReserved(String uri)
    {
        return RESERVED.contains(uri);
    }

    // Names //////////////////////////////////////////////////////////////////////////////////

    /** The namespace of the prefix, null when it is not declared. */
    // xml_xslt30_prefix
    static String prefix(Static st, String prefix)
    {
        for (String[] ns : st.xpath.namespaces) if (ns[0].equals(prefix)) return ns[1];
        return prefix.equals("xml") ? XML_NS : null;
    }

    /** The characters that a name can begin with (XML 1.0, fifth edition) without the colon. */
    // x30_name_start
    private static final int[][] NAME_START =
    {
        { 'A', 'Z' }, { '_', '_' }, { 'a', 'z' }, { 0xc0, 0xd6 }, { 0xd8, 0xf6 }, { 0xf8, 0x2ff }, { 0x370, 0x37d },
        { 0x37f, 0x1fff }, { 0x200c, 0x200d }, { 0x2070, 0x218f }, { 0x2c00, 0x2fef }, { 0x3001, 0xd7ff },
        { 0xf900, 0xfdcf }, { 0xfdf0, 0xfffd }, { 0x10000, 0xeffff },
    };

    // x30_is_name_char
    private static boolean isNameChar(int cp, boolean first)
    {
        for (int[] r : NAME_START) if (cp >= r[0] && cp <= r[1]) return true;
        return !first && ((cp >= '0' && cp <= '9') || cp == '-' || cp == '.' || cp == 0xb7 ||
                          (cp >= 0x300 && cp <= 0x36f) || cp == 0x203f || cp == 0x2040);
    }

    // xml_xslt30_is_ncname
    static boolean isNcname(String s)
    {
        for (int i = 0; i < s.length(); )
        {
            int cp = s.codePointAt(i);
            if (!isNameChar(cp, i == 0)) return false;
            i += Character.charCount(cp);
        }
        return !s.isEmpty();
    }

    /** The name of a lexical QName or Q{uri}local, an unprefixed name has no namespace. */
    // xml_xslt30_name
    static Name name(Compiler c, XmlNode node, Static st, String s)
    {
        s = trim(s);
        String code = c.nameCode != null ? c.nameCode : "XTSE0020";
        if (s.startsWith("Q{"))
        {
            int close = s.indexOf('}');
            if (close < 0 || !isNcname(s.substring(close + 1)) || s.substring(2, close).indexOf('{') >= 0)
            {
                throw raise(c, node, code, "\"" + s + "\" is not a name");
            }
            String uri = trim(s.substring(2, close));
            return new Name(uri.isEmpty() ? null : uri, s.substring(close + 1));
        }
        int colon = s.indexOf(':');
        String local = s.substring(colon + 1);
        if (!isNcname(local) || (colon >= 0 && !isNcname(s.substring(0, colon))))
        {
            throw raise(c, node, code, "\"" + s + "\" is not a name");
        }
        if (colon < 0) return new Name(null, local);
        String prefix = s.substring(0, colon), uri = prefix(st, prefix);
        if (uri == null) throw raise(c, node, "XTSE0280", "the prefix " + prefix + " of " + s + " is not declared");
        return new Name(uri, local);
    }

    // Expressions and value templates ////////////////////////////////////////////////////////

    /** The settings of an expression in the static context. */
    private static XPath31.Settings settings(Static st)
    {
        XPath31.Settings settings = st.xpath.copy();
        // The static context of a value given to the transform has no package.
        settings.decimalFormats = st.pkg != null ? st.pkg.formats : new ArrayList<>();
        return settings;
    }

    /** Raise the error of an xsl:original in the expression. */
    // x30_check_original
    private static void checkOriginal(Compiler c, XmlNode node)
    {
        if (c.originalError != null) throw raise(c, node, c.originalError[0], c.originalError[1]);
    }

    /** Compile an expression, or a sequence type. */
    // xml_xslt30_expr
    static Expr expr(Compiler c, XmlNode node, Static st, String text, boolean type)
    {
        c.originalError = null;
        try
        {
            Expr e = type ? XPath31.compileType(text, settings(st)) : XPath31.compile(text, settings(st));
            checkOriginal(c, node);
            return e;
        }
        catch (XPath31Error e)
        {
            checkOriginal(c, node);
            throw raise(c, node, e.notImplemented ? "" : e.code,
                        e.text + " in " + (type ? "the type" : "the expression") + " \"" + XPath31.cutBytes(text, 200) + "\"");
        }
    }

    // xml_xslt30_pattern
    static Expr pattern(Compiler c, XmlNode node, Static st, String text)
    {
        Expr e = null;
        XPath31Error error = null;
        c.inPattern = true;
        c.patternError = null;
        c.originalError = null;
        try
        {
            e = XPath31Pattern.compilePattern(text, settings(st));
        }
        catch (XPath31Error x)
        {
            error = x;
        }
        c.inPattern = false;
        checkOriginal(c, node);
        String cut = XPath31.cutBytes(text, 200);
        if (c.patternError != null) throw raise(c, node, c.patternError, "the function cannot be called in the pattern \"" + cut + "\"");
        if (e == null)
        {
            String code = error.notImplemented ? "" : !error.code.equals("XPST0003") ? error.code : "XTSE0340";
            throw raise(c, node, code, error.text + " in the pattern \"" + cut + "\"");
        }
        return e;
    }

    /** The character at i, 0 at the end. */
    private static char at(String s, int i)
    {
        return i < s.length() ? s.charAt(i) : 0;
    }

    /** The end of the comment of XPath that starts at i, or the end of the text. */
    // x30_skip_comment
    private static int skipComment(String s, int i)
    {
        int depth = 0;
        do
        {
            if (at(s, i) == '(' && at(s, i + 1) == ':')
            {
                depth++;
                i += 2;
            }
            else if (at(s, i) == ':' && at(s, i + 1) == ')')
            {
                depth--;
                i += 2;
            }
            else i++;
        }
        while (depth != 0 && i < s.length());
        return i;
    }

    /** The position of the } that ends the expression at i, -1 when there is none. Strings, comments and
        brackets inside the expression are skipped. blank[0] is set when there is no expression. */
    // x30_expression_end
    private static int expressionEnd(String s, int i, boolean[] blank)
    {
        int depth = 0;
        blank[0] = true;
        while (i < s.length())
        {
            char ch = s.charAt(i);
            if (ch == '(' && at(s, i + 1) == ':')
            {
                i = skipComment(s, i);
                continue;
            }
            if (ch == '}' && depth == 0) return i;
            if (!isSpace(ch)) blank[0] = false;
            if (ch == '"' || ch == '\'')
            {
                i = s.indexOf(ch, i + 1);
                if (i < 0) return -1;
            }
            else if (ch == 'Q' && at(s, i + 1) == '{')
            {
                // The namespace name of Q{uri}local can have quotes.
                i = s.indexOf('}', i);
                if (i < 0) return -1;
            }
            else if (ch == '{') depth++;
            else if (ch == '}') depth--;
            i++;
        }
        return -1;
    }

    /** Split and compile a value template. */
    // xml_xslt30_template
    static Part[] template(Compiler c, XmlNode node, Static st, String text)
    {
        List<Part> parts = new ArrayList<>();
        StringBuilder fixed = new StringBuilder();
        for (int p = 0; ; p++)
        {
            boolean expression = at(text, p) == '{' && at(text, p + 1) != '{';
            if ((p >= text.length() || expression) && fixed.length() > 0)
            {
                parts.add(new Part(fixed.toString(), null));
                fixed.setLength(0);
            }
            if (p >= text.length()) break;
            if (expression)
            {
                boolean[] blank = new boolean[1];
                int end = expressionEnd(text, p + 1, blank);
                if (end < 0) throw raise(c, node, "XTSE0350", "there is no } after the { in \"" + XPath31.cutBytes(text, 200) + "\"");
                if (!blank[0]) parts.add(new Part(null, expr(c, node, st, text.substring(p + 1, end), false)));
                p = end;
                continue;
            }
            char ch = text.charAt(p);
            if (ch == '}' && at(text, p + 1) != '}')
            {
                throw raise(c, node, "XTSE0370", "a } outside of an expression must be written }} in \"" + XPath31.cutBytes(text, 200) + "\"");
            }
            fixed.append(ch);
            if (ch == '{' || ch == '}') p++;
        }
        return parts.toArray(new Part[0]);
    }

    // The static context /////////////////////////////////////////////////////////////////////

    /** Make the uri absolute with the base. */
    // xml_xslt30_resolve
    static String resolve(Compiler c, XmlNode node, String uri, String base)
    {
        int[] error = new int[1];
        String out = XmlUri.buildSafe(uri, base != null && !base.isEmpty() ? base : null, error);
        if (error[0] != 0 || out == null) throw raise(c, node, "XTSE0020", "\"" + uri + "\" is not a uri");
        return out;
    }

    /** Whether the uri is a collation that is supported. */
    // xml_xslt30_is_collation
    static boolean isCollation(Compiler c, String uri)
    {
        for (String[] alias : c.settings.collationAliases) if (alias[0].equals(uri)) return true;
        try
        {
            XPath31Collation.parse(uri);
            return true;
        }
        catch (XPath31Error e)
        {
            return false;
        }
    }

    /** Add the namespaces that the element declares, an inner declaration replaces an outer one. */
    // x30_add_namespaces
    private static void addNamespaces(XmlNode node, Static st)
    {
        List<String[]> all = new ArrayList<>(Arrays.asList(st.xpath.namespaces));
        for (XmlNs ns : XmlDomApi.nodeNsDecls(node))
        {
            String prefix = ns.prefix(), uri = ns.uri() != null ? ns.uri() : "";
            if (prefix == null || prefix.isEmpty())
            {
                st.defaultNs = uri.isEmpty() ? null : uri;
                continue;
            }
            int i = 0;
            while (i < all.size() && !all.get(i)[0].equals(prefix)) i++;
            String[] pair = { prefix, uri };
            if (i == all.size()) all.add(pair);
            else all.set(i, pair);
        }
        st.xpath.namespaces = all.toArray(new String[0][]);
    }

    /** The list with the namespaces of a list of prefixes after those of list. */
    // x30_add_prefixes
    private static String[] addPrefixes(Compiler c, XmlNode node, Static st, String prefixes, boolean exclude, String[] list)
    {
        List<String> all = new ArrayList<>(Arrays.asList(list));
        int[] p = new int[1];
        String t;
        boolean isFirst = true;
        while ((t = token(prefixes, p)) != null)
        {
            if (exclude && t.equals("#all"))
            {
                if (!isFirst || !isBlank(prefixes, p[0])) throw raise(c, node, "XTSE0020", "#all must be alone in exclude-result-prefixes");
                for (String[] ns : st.xpath.namespaces) all.add(ns[1]);
                if (st.defaultNs != null) all.add(st.defaultNs);
                break;
            }
            isFirst = false;
            String uri;
            if (t.equals("#default"))
            {
                uri = st.defaultNs;
                if (uri == null) throw raise(c, node, exclude ? "XTSE0809" : "XTSE1430", "there is no default namespace for #default");
            }
            else uri = prefix(st, t);
            if (uri == null) throw raise(c, node, exclude ? "XTSE0808" : "XTSE1430", "the prefix " + t + " is not declared");
            if (!exclude && isReserved(uri)) throw raise(c, node, "XTSE0085", "the namespace " + uri + " is not for extension elements");
            if (!all.contains(uri)) all.add(uri);
        }
        return all.toArray(new String[0]);
    }

    /** The static context of the element, made from the one of its parent. */
    // xml_xslt30_static
    static Static staticContext(Compiler c, XmlNode node, Static parent)
    {
        String ns = isXsl(node) ? null : Xslt30.XSL_NS;
        boolean same = parent != null && XmlDomApi.nodeNsDecls(node).isEmpty();
        for (XmlAttr a : XmlDomApi.nodeAttrs(node))
        {
            if (!same) break;
            String uri = XmlDomApi.nodeNsUri(a);
            if (java.util.Objects.equals(uri, ns) && Xslt30Elements.isStandardAttr(XmlDomApi.attrName(a))) same = false;
            else if (XML_NS.equals(uri) && XmlDomApi.attrName(a).equals("base")) same = false;
        }
        if (same) return parent;

        Static st;
        if (parent != null) st = parent.copy();
        else
        {
            st = new Static();
            st.pkg = c.pkg;
            st.xpath = new XPath31.Settings();
            st.xpath.noPredeclared = true;
            st.xpath.names = c.pkg.names;
            st.xpath.collationAliases = c.settings.collationAliases;
            st.xpath.baseUri = moduleUri(node);
            st.defaultMode = Name.UNNAMED;
            st.version = 3.0;
        }
        addNamespaces(node, st);

        String v = domAttr(node, "base", XML_NS);
        if (v != null) st.xpath.baseUri = resolve(c, node, v, st.xpath.baseUri);
        if ((v = domAttr(node, "version", ns)) != null && !isElement(node, "output"))
        {
            v = trim(v);
            XPath31Decimal.Dec[] d = new XPath31Decimal.Dec[1];
            if (XPath31Decimal.parse(v, false, d) != XPath31Decimal.DEC_OK)
            {
                throw raise(c, node, "XTSE0110", "the version \"" + v + "\" is not a decimal number");
            }
            st.version = XPath31Decimal.toDouble(d[0]);
        }
        if ((v = domAttr(node, "xpath-default-namespace", ns)) != null) st.xpath.defaultElementNamespace = v;
        if ((v = domAttr(node, "expand-text", ns)) != null)
        {
            int b = bool(trim(v));
            if (b < 0) throw raise(c, node, "XTSE0020", "expand-text=\"" + v + "\" must be yes or no");
            st.expandText = b == 1;
        }
        if ((v = domAttr(node, "default-mode", ns)) != null)
        {
            v = trim(v);
            st.defaultMode = v.equals("#unnamed") ? Name.UNNAMED : name(c, node, st, v);
        }
        if ((v = domAttr(node, "default-collation", ns)) != null)
        {
            int[] p = new int[1];
            String t;
            boolean found = false;
            while (!found && (t = token(v, p)) != null)
            {
                t = resolve(c, node, t, st.xpath.baseUri);
                if (!isCollation(c, t)) continue;
                st.xpath.defaultCollation = t;
                found = true;
            }
            if (!found) throw raise(c, node, "XTSE0125", "there is no collation in default-collation=\"" + v + "\" that is supported");
        }
        if ((v = domAttr(node, "default-validation", ns)) != null)
        {
            v = trim(v);
            if (v.equals("strict") || v.equals("lax"))
            {
                throw raise(c, node, "XTSE1660", "default-validation=\"" + v + "\" needs a schema aware processor");
            }
            if (!v.equals("preserve") && !v.equals("strip"))
            {
                throw raise(c, node, "XTSE0020", "default-validation=\"" + v + "\" must be preserve or strip");
            }
        }
        if ((v = domAttr(node, "extension-element-prefixes", ns)) != null)
        {
            st.extensions = addPrefixes(c, node, st, v, false, st.extensions);
        }
        if ((v = domAttr(node, "exclude-result-prefixes", ns)) != null)
        {
            st.excluded = addPrefixes(c, node, st, v, true, st.excluded);
        }
        return st;
    }

    // The functions of static expressions ////////////////////////////////////////////////////

    private static final int F_SYSTEM_PROPERTY = 0;
    private static final int F_AVAILABLE_SYSTEM_PROPERTIES = 1;
    private static final int F_ELEMENT_AVAILABLE = 2;
    private static final int F_FUNCTION_AVAILABLE = 3;
    private static final int F_TYPE_AVAILABLE = 4;
    private static final int F_NOT_STATIC = 5;

    /** The functions that XSLT adds to those of XPath (Xslt30SystemFunction). The kinds before F_NOT_STATIC can be
        called in a static expression. A function with an error code must not be called in a pattern. */
    private record SystemFunction(String name, String result, String patternError, int kind, String... params)
    {
        int arity()
        {
            return params.length;
        }
    }

    // x30_functions
    private static final SystemFunction[] FUNCTIONS =
    {
        new SystemFunction("system-property", "xs:string", null, F_SYSTEM_PROPERTY, "xs:string"),
        new SystemFunction("available-system-properties", "xs:QName*", null, F_AVAILABLE_SYSTEM_PROPERTIES),
        new SystemFunction("element-available", "xs:boolean", null, F_ELEMENT_AVAILABLE, "xs:string"),
        new SystemFunction("function-available", "xs:boolean", null, F_FUNCTION_AVAILABLE, "xs:string"),
        new SystemFunction("function-available", "xs:boolean", null, F_FUNCTION_AVAILABLE, "xs:string", "xs:integer"),
        new SystemFunction("type-available", "xs:boolean", null, F_TYPE_AVAILABLE, "xs:string"),
        new SystemFunction("accumulator-after", "item()*", null, F_NOT_STATIC, "xs:string"),
        new SystemFunction("accumulator-before", "item()*", null, F_NOT_STATIC, "xs:string"),
        new SystemFunction("copy-of", "item()*", null, F_NOT_STATIC),
        new SystemFunction("copy-of", "item()*", null, F_NOT_STATIC, "item()*"),
        new SystemFunction("current", "item()", null, F_NOT_STATIC),
        new SystemFunction("current-group", "item()*", "XTSE1060", F_NOT_STATIC),
        new SystemFunction("current-grouping-key", "xs:anyAtomicType*", "XTSE1070", F_NOT_STATIC),
        new SystemFunction("current-merge-group", "item()*", "XTSE3470", F_NOT_STATIC),
        new SystemFunction("current-merge-group", "item()*", "XTSE3470", F_NOT_STATIC, "xs:string"),
        new SystemFunction("current-merge-key", "xs:anyAtomicType*", "XTSE3500", F_NOT_STATIC),
        new SystemFunction("current-output-uri", "xs:anyURI?", null, F_NOT_STATIC),
        new SystemFunction("document", "node()*", null, F_NOT_STATIC, "item()*"),
        new SystemFunction("document", "node()*", null, F_NOT_STATIC, "item()*", "node()"),
        new SystemFunction("key", "node()*", null, F_NOT_STATIC, "xs:string", "xs:anyAtomicType*"),
        new SystemFunction("key", "node()*", null, F_NOT_STATIC, "xs:string", "xs:anyAtomicType*", "node()"),
        new SystemFunction("regex-group", "xs:string", null, F_NOT_STATIC, "xs:integer"),
        new SystemFunction("snapshot", "item()*", null, F_NOT_STATIC),
        new SystemFunction("snapshot", "item()*", null, F_NOT_STATIC, "item()*"),
        new SystemFunction("stream-available", "xs:boolean", null, F_NOT_STATIC, "xs:string?"),
        new SystemFunction("unparsed-entity-public-id", "xs:string", null, F_NOT_STATIC, "xs:string"),
        new SystemFunction("unparsed-entity-public-id", "xs:string", null, F_NOT_STATIC, "xs:string", "node()"),
        new SystemFunction("unparsed-entity-uri", "xs:anyURI", null, F_NOT_STATIC, "xs:string"),
        new SystemFunction("unparsed-entity-uri", "xs:anyURI", null, F_NOT_STATIC, "xs:string", "node()"),
    };

    // x30_properties
    private static final String[][] PROPERTIES =
    {
        { "version", "3.0" },
        { "vendor", "libxmq" },
        { "vendor-url", "https://libxmq.org" },
        { "product-name", "libxmq" },
        { "product-version", "3.0" },
        { "is-schema-aware", "no" },
        { "supports-serialization", "yes" },
        { "supports-backwards-compatibility", "no" },
        { "supports-namespace-axis", "no" },
        { "supports-streaming", "no" },
        { "supports-dynamic-evaluation", "yes" },
        { "supports-higher-order-functions", "yes" },
        { "xpath-version", "3.1" },
        { "xsd-version", "1.0" },
    };

    /** Compile a type of a function once. */
    // x30_function_type
    private static Expr functionType(Compiler c, int index, String text)
    {
        if (c.types[index] == null) c.types[index] = XPath31.compileType(text, c.plain);
        return c.types[index];
    }

    // x30_system_function
    private static HostFunction systemFunction(Compiler c, String local, int arity)
    {
        for (int i = 0; i < FUNCTIONS.length; i++)
        {
            SystemFunction f = FUNCTIONS[i];
            if (f.arity() != arity || !f.name.equals(local)) continue;
            if (c.isStatic && f.kind == F_NOT_STATIC) return null;
            if (c.inPattern && f.patternError != null) c.patternError = f.patternError;
            HostFunction h = c.s.systemFunctions[i];
            if (h.paramTypes == null)
            {
                Expr[] params = new Expr[3];
                for (int p = 0; p < arity; p++) params[p] = functionType(c, i * 4 + p, f.params[p]);
                h.id = i;
                h.paramTypes = params;
                h.resultType = functionType(c, i * 4 + 3, f.result);
            }
            return h;
        }
        return null;
    }

    /** A lexical QName or Q{uri}local given as a string to a function. The error has the code when it is
        not a name or the prefix is not declared. */
    // xml_xslt30_runtime_name
    static Name runtimeName(Compiler c, String s, String defaultUri, String code)
    {
        s = trim(s);
        int brace = s.startsWith("Q{") ? s.indexOf('}') : -1;
        int colon = brace >= 0 ? brace : s.indexOf(':');
        String local = s.substring(colon + 1);
        boolean ok = isNcname(local) && (colon < 0 || brace >= 0 || isNcname(s.substring(0, colon)));
        String uri = defaultUri;
        if (ok && brace >= 0) uri = s.substring(2, brace);
        else if (ok && colon >= 0)
        {
            uri = prefix(c.staticSt, s.substring(0, colon));
            ok = uri != null;
        }
        if (!ok) throw new XPath31Error(code, "\"" + XPath31.cutBytes(s, 100) + "\" is not a name with a declared prefix");
        return new Name(uri != null && uri.isEmpty() ? null : uri, local);
    }

    /** Whether Q{uri}local#arity is a function, or (type) Q{uri}local a type. */
    // x30_compiles
    private static boolean compiles(Compiler c, Name name, String before, String after, boolean type)
    {
        String text = before + "Q{" + (name.uri() != null ? name.uri() : "") + "}" + name.local() + after;
        try
        {
            if (type) XPath31.compileType(text, c.staticSt.xpath);
            else XPath31.compile(text, c.staticSt.xpath);
            return true;
        }
        catch (XPath31Error e)
        {
            return false;
        }
    }

    /** The functions of XSLT that only depend on the static context, c.staticSt. */
    // x30_static_function
    private static Seq staticFunction(Compiler c, int kind, Seq[] args)
    {
        Seq out = new Seq();
        if (kind == F_AVAILABLE_SYSTEM_PROPERTIES)
        {
            for (String[] p : PROPERTIES) XPath31Host.addQName(out, Xslt30.XSL_NS, "xsl", p[0]);
            return out;
        }
        String s = XPath31Host.string(args[0], 0);
        switch (kind)
        {
            case F_SYSTEM_PROPERTY:
            {
                Name name = runtimeName(c, s, null, "XTDE1390");
                String value = "";
                if (Xslt30.XSL_NS.equals(name.uri()))
                {
                    for (String[] p : PROPERTIES) if (p[0].equals(name.local())) value = p[1];
                }
                XPath31Host.addString(out, value);
                break;
            }
            case F_ELEMENT_AVAILABLE:
            {
                Name name = runtimeName(c, s, c.staticSt.defaultNs, "XTDE1440");
                XPath31Host.addBoolean(out, Xslt30.XSL_NS.equals(name.uri()) && Xslt30Elements.findElement(name.local()) >= 0 &&
                                       !name.local().equals("import-schema"));
                break;
            }
            case F_TYPE_AVAILABLE:
            {
                Name name = runtimeName(c, s, c.staticSt.xpath.defaultElementNamespace, "XTDE1428");
                XPath31Host.addBoolean(out, compiles(c, name, "", "", true) || compiles(c, name, "element(*, ", ")", true));
                break;
            }
            default:
            {
                Name name = runtimeName(c, s, FN_NS, "XTDE1400");
                boolean found = false;
                if (args.length > 1)
                {
                    String n = XPath31Host.string(args[1], 0);
                    found = !n.startsWith("-") && compiles(c, name, "", "#" + n, false);
                }
                else for (int n = 0; n <= 10 && !found; n++) found = compiles(c, name, "", "#" + n, false);
                XPath31Host.addBoolean(out, found);
                break;
            }
        }
        return out;
    }

    // The variables and functions of the expressions /////////////////////////////////////////

    /** Whether a is a level around b. */
    // x30_is_outer_level
    private static boolean isOuterLevel(Level a, Level b)
    {
        for (b = b.parent; b != null; b = b.parent) if (a == b) return true;
        return false;
    }

    /** The static variable with the name that has the highest precedence of those read so far. */
    // x30_static_variable
    private static Declaration staticVariable(Compiler c, Name name)
    {
        Declaration best = null;
        for (Declaration d = c.first; d != null; d = d.next)
        {
            if (d.component == null || !d.component.name.equals(name)) continue;
            if (((Static)XmlDomApi.nodeUserData(d.node)).pkg != c.pkg) continue;
            if (best == null || !isOuterLevel(best.level, d.level)) best = d;
        }
        return best;
    }

    /** What xsl:original in an expression refers to, null and c.originalError when it is not there. */
    private static Component findOriginal(Compiler c, int kind)
    {
        String[] error = new String[2];
        Component k = Xslt30Package.original(c, kind, error);
        if (k == null) c.originalError = error;
        return k;
    }

    /** The variables and functions that the expressions of a package see. */
    private static final class PackageNames implements XPath31.Names
    {
        private final Package pkg;

        PackageNames(Package pkg)
        {
            this.pkg = pkg;
        }

        // x30_find_variable
        @Override
        public int findVariable(String uri, String local)
        {
            Compiler c = pkg.compiler;
            // The variables are only for the compiler.
            if (c == null) return -1;
            Name name = new Name(uri, local);
            if (c.isStatic)
            {
                Declaration d = staticVariable(c, name);
                return d != null ? d.component.global << 1 | 1 : -1;
            }
            for (Local l = c.scope; l != null; l = l.outer()) if (l.name().equals(name)) return l.slot() << 1;
            Component g;
            if (Xslt30.XSL_NS.equals(uri) && local.equals("original")) g = findOriginal(c, Xslt30.C_VARIABLE);
            else g = Xslt30Package.bind(c.s, pkg, Xslt30.C_VARIABLE, name, 0);
            // A global variable is not in scope in its own declaration.
            return g == null || g == c.component ? -1 : g.global << 1 | 1;
        }

        // x30_find_function
        @Override
        public HostFunction findFunction(String uri, String local, int arity)
        {
            Compiler c = pkg.compiler;
            if (uri == null) return null;
            if (c == null) return findAtRunTime(uri, local, arity);
            if (uri.equals(FN_NS)) return systemFunction(c, local, arity);
            if (c.isStatic) return null;
            Component f;
            if (uri.equals(Xslt30.XSL_NS) && local.equals("original"))
            {
                f = findOriginal(c, Xslt30.C_FUNCTION);
                if (f == null || f.arity != arity) return null;
            }
            else f = Xslt30Package.bind(c.s, pkg, Xslt30.C_FUNCTION, new Name(uri, local), arity);
            return f != null ? f.function : null;
        }

        /** For fn:function-lookup when the stylesheet runs. */
        // x30_find_at_run_time
        private HostFunction findAtRunTime(String uri, String local, int arity)
        {
            if (uri.equals(FN_NS))
            {
                for (int i = 0; i < FUNCTIONS.length; i++)
                {
                    if (FUNCTIONS[i].arity() == arity && FUNCTIONS[i].name.equals(local)) return pkg.s.systemFunctions[i];
                }
            }
            // Only the components of the package itself, an abstract one is not there.
            Component f = ownFunction(pkg, new Name(uri, local), arity);
            return f != null && f.visibility != Xslt30.VIS_ABSTRACT ? f.function : null;
        }
    }

    /** The xsl:function of the package itself, or null. */
    private static Component ownFunction(Package p, Name name, int arity)
    {
        for (Component f = p.s.first; f != null; f = f.next)
        {
            if (f.kind != Xslt30.C_FUNCTION || f.pkg != p || f.overridden || f.arity != arity) continue;
            if (f.name.equals(name)) return f;
        }
        return null;
    }

    private static final HostFunction UNAVAILABLE = new HostFunction();

    static
    {
        UNAVAILABLE.id = Xslt30.UNAVAILABLE_FUNCTION;
    }

    /** The function that the target expression of xsl:evaluate finds, compiling is false for fn:function-lookup. */
    // xml_xslt30_evaluate_function
    static HostFunction evaluateFunction(Package pkg, String uri, String local, int arity, boolean compiling)
    {
        // The functions of XSLT, eg current() and document(), are not there: a call of one is a static
        // error, and fn:function-lookup gives a function that fails.
        if (uri == null) return null;
        if (uri.equals(FN_NS))
        {
            if (compiling) return null;
            for (SystemFunction f : FUNCTIONS) if (f.arity() == arity && f.name.equals(local)) return UNAVAILABLE;
            return null;
        }
        Component f = ownFunction(pkg, new Name(uri, local), arity);
        return f != null && (f.visibility == Xslt30.VIS_PUBLIC || f.visibility == Xslt30.VIS_FINAL) ? f.function : null;
    }

    /** The expressions find functions with fn:function-lookup when the stylesheet runs, and no variables. */
    // xml_xslt30_finish_names
    static void finishNames(Compiler c)
    {
        for (SystemFunction f : FUNCTIONS) systemFunction(c, f.name, f.arity());
        for (Package p = c.s.top; p != null; p = p.next) p.compiler = null;
    }

    /** Make a package, it comes after the packages that are already there. */
    // x30_new_package
    private static Package newPackage(Compiler c, Package user, XmlNode use)
    {
        Package p = new Package();
        p.user = user;
        p.use = use;
        p.version = "1";
        p.s = c.s;
        p.compiler = c;
        p.names = new PackageNames(p);
        if (c.s.top == null) c.s.top = p;
        else
        {
            Package end = c.s.top;
            while (end.next != null) end = end.next;
            end.next = p;
        }
        if (user != null)
        {
            if (user.firstUsed == null) user.firstUsed = p;
            else
            {
                Package u = user.firstUsed;
                while (u.nextUsed != null) u = u.nextUsed;
                u.nextUsed = p;
            }
        }
        return p;
    }

    /** The name of the function of XSLT with the id (below FIRST_FUNCTION). */
    // xml_xslt30_function_name
    static String functionName(int id)
    {
        return FUNCTIONS[id].name;
    }

    /** Call a function of XSLT that only depends on the static context, c.staticSt. null for another. */
    // xml_xslt30_static_call
    static Seq staticCall(Compiler c, int id, Seq[] args)
    {
        return FUNCTIONS[id].kind != F_NOT_STATIC ? staticFunction(c, FUNCTIONS[id].kind, args) : null;
    }

    /** Set the callbacks that expressions use to find variables and functions. */
    // xml_xslt30_set_names
    static void setNames(Compiler c)
    {
        c.host = new XPath31.Host()
        {
            // x30_static_value
            @Override
            public Seq variable(int id)
            {
                return c.s.globals.get(Xslt30.idIndex(id)).value;
            }

            // x30_static_call
            @Override
            public Seq call(int id, Seq[] args, Focus context)
            {
                return staticFunction(c, FUNCTIONS[id].kind, args);
            }
        };
        c.s.systemFunctions = new HostFunction[FUNCTIONS.length];
        for (int i = 0; i < FUNCTIONS.length; i++) c.s.systemFunctions[i] = new HostFunction();
        c.plain = new XPath31.Settings();
        c.plain.permissions = c.settings.permissions;
        c.types = new Expr[FUNCTIONS.length * 4];
    }

    // Static expressions /////////////////////////////////////////////////////////////////////

    // x30_run_static
    private static Seq runStatic(Compiler c, XmlNode node, Static st, Expr e)
    {
        c.staticSt = st;
        try
        {
            return XPath31Host.run(c.s.ctx, e, null);
        }
        catch (XPath31Error x)
        {
            throw raiseError(c, node, x);
        }
    }

    /** The value of a shadow attribute. */
    // x30_shadow_value
    private static String shadowValue(Compiler c, XmlNode node, Static st, String text)
    {
        Part[] parts = template(c, node, st, text);
        // All expressions are evaluated before the first value becomes text.
        Seq[] values = new Seq[parts.length];
        for (int i = 0; i < parts.length; i++) if (parts[i].expr() != null) values[i] = runStatic(c, node, st, parts[i].expr());
        StringBuilder value = new StringBuilder();
        for (int i = 0; i < parts.length; i++)
        {
            if (values[i] == null)
            {
                value.append(parts[i].text());
                continue;
            }
            for (int k = 0; k < values[i].n(); k++)
            {
                if (k > 0) value.append(' ');
                try
                {
                    value.append(XPath31Host.string(values[i], k));
                }
                catch (XPath31Error e)
                {
                    throw raiseError(c, node, e);
                }
            }
        }
        return value.toString();
    }

    /** Replace the shadow attributes _name of an XSLT element with the attributes name. */
    // x30_shadow_attributes
    private static void shadowAttributes(Compiler c, XmlNode node, Static parent)
    {
        List<String> names = new ArrayList<>(), values = new ArrayList<>();
        for (XmlAttr a : XmlDomApi.nodeAttrs(node))
        {
            String name = XmlDomApi.attrName(a);
            if (XmlDomApi.nodeNs(a) != null || !name.startsWith("_") || name.length() < 2) continue;
            names.add(name);
            values.add(XmlDomApi.nodeStringValue(a));
        }
        if (names.isEmpty()) return;
        for (String name : names)
        {
            XmlDomApi.nodeRemoveAttr(node, name, null);
            XmlDomApi.nodeRemoveAttr(node, name.substring(1), null);
        }
        Static st = staticContext(c, node, parent);
        for (int i = 0; i < names.size(); i++)
        {
            XmlDomApi.nodeSetAttr(node, names.get(i).substring(1), null, shadowValue(c, node, st, values.get(i)));
        }
    }

    /** Whether use-when excludes the element. */
    // x30_is_excluded
    private static boolean isExcluded(Compiler c, XmlNode node, Static st)
    {
        String text = domAttr(node, "use-when", isXsl(node) ? null : Xslt30.XSL_NS);
        if (text == null) return false;
        // Static expressions do not use the default collation.
        Static plain = st.copy();
        plain.xpath.defaultCollation = null;
        Expr e = expr(c, node, plain, text, false);
        c.staticSt = st;
        try
        {
            return !XPath31Host.runBoolean(c.s.ctx, e, null);
        }
        catch (XPath31Error x)
        {
            throw raiseError(c, node, x);
        }
    }

    /** Evaluate the shadow attributes and use-when of the element. Its static context becomes the
        user data of the node. Returns false when the element is excluded. */
    // x30_prepare
    private static boolean prepare(Compiler c, XmlNode node, Static parent)
    {
        if (isXsl(node)) shadowAttributes(c, node, parent);
        Static st = staticContext(c, node, parent);
        XmlDomApi.nodeSetUserData(node, st);
        return !isExcluded(c, node, st);
    }

    // x30_prepare_children
    private static void prepareChildren(Compiler c, XmlNode node, int depth)
    {
        if (depth > MAX_DEPTH) throw raise(c, node, "XTDE0000", "the elements of the stylesheet are nested too deep");
        Static st = (Static)XmlDomApi.nodeUserData(node);
        XmlNode next;
        for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = next)
        {
            next = XmlDomApi.nodeNext(n);
            if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) continue;
            if (prepare(c, n, st)) prepareChildren(c, n, depth + 1);
            else XmlDomApi.nodeUnlink(n);
        }
    }

    // Whitespace /////////////////////////////////////////////////////////////////////////////

    // x30_is_one_of
    private static boolean isOneOf(XmlNode node, List<String> names)
    {
        return node != null && isXsl(node) && names.contains(XmlDomApi.nodeName(node));
    }

    private static final List<String> NEVER = Arrays.asList(
        "accumulator", "analyze-string", "apply-imports", "apply-templates", "attribute-set", "call-template", "character-map",
        "choose", "evaluate", "fork", "merge", "merge-source", "mode", "next-iteration", "next-match", "override", "package",
        "stylesheet", "transform", "use-package");
    private static final List<String> BEFORE = Arrays.asList("param", "sort", "context-item", "on-completion");

    /** Remove the comments and processing instructions and the whitespace text nodes that are not
        part of the stylesheet, and merge the text nodes. */
    // x30_strip
    private static void strip(Compiler c, XmlNode node, boolean preserve, int depth)
    {
        if (depth > MAX_DEPTH) throw raise(c, node, "XTDE0000", "the elements of the stylesheet are nested too deep");
        if (XmlDomApi.nodeKind(node) == XmlDomApi.ELEMENT)
        {
            String space = domAttr(node, "space", XML_NS);
            if ("preserve".equals(space)) preserve = true;
            if ("default".equals(space)) preserve = false;
        }
        XmlNode next;
        for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = next)
        {
            next = XmlDomApi.nodeNext(n);
            if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT) continue;
            XmlNode prev = XmlDomApi.nodePrev(n);
            boolean merge = isText(n) && prev != null && isText(prev);
            if (isText(n) && !merge) continue;
            if (merge) XmlDomApi.nodeAppendContent(prev, XmlDomApi.nodeContent(n));
            XmlDomApi.nodeUnlink(n);
        }
        boolean isText = isElement(node, "text");
        boolean isNever = isOneOf(node, NEVER);
        for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = next)
        {
            next = XmlDomApi.nodeNext(n);
            if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT)
            {
                strip(c, n, preserve, depth + 1);
                continue;
            }
            String text = XmlDomApi.nodeContent(n);
            if (text == null || text.isEmpty()) XmlDomApi.nodeUnlink(n);
            else if (!isText && isBlank(text, 0) &&
                     (!preserve || isNever || isOneOf(next, BEFORE) || isElement(XmlDomApi.nodePrev(n), "catch"))) XmlDomApi.nodeUnlink(n);
        }
    }

    // Static variables ///////////////////////////////////////////////////////////////////////

    /** Whether two values have the same items. */
    // x30_identical
    private static boolean identical(Seq a, Seq b)
    {
        if (a.n() != b.n()) return false;
        for (int i = 0; i < a.n(); i++)
        {
            if (!XPath31Host.type(a, i).equals(XPath31Host.type(b, i)) || XPath31Host.node(a, i) != XPath31Host.node(b, i)) return false;
            if (XPath31Host.node(a, i) != null) continue;
            try
            {
                if (!XPath31Host.string(a, i).equals(XPath31Host.string(b, i))) return false;
            }
            catch (XPath31Error e)
            {
                // A map, an array or a function has no string value.
                return false;
            }
        }
        return true;
    }

    // x30_find_param
    private static StaticParam findParam(Compiler c, Name name)
    {
        for (StaticParam p : c.settings.staticParams)
        {
            if (new Name(p.uri != null && !p.uri.isEmpty() ? p.uri : null, p.local).equals(name)) return p;
        }
        return null;
    }

    /** Add a global variable, its id is made from its number. */
    // xml_xslt30_add_global
    static void addGlobal(Compiler c, Component g)
    {
        g.global = c.s.globals.size();
        c.s.globals.add(g);
    }

    /** Evaluate a static variable or parameter. */
    // x30_static_declaration
    private static void staticDeclaration(Compiler c, Declaration d)
    {
        XmlNode node = d.node;
        Static st = (Static)XmlDomApi.nodeUserData(node);
        boolean isParam = isElement(node, "param");
        String name = domAttr(node, "name", null);
        String select = domAttr(node, "select", null);
        String as = domAttr(node, "as", null);
        String required = domAttr(node, "required", null);
        String visibility = domAttr(node, "visibility", null);
        if (name == null) throw raise(c, node, "XTSE0010", "xsl:" + XmlDomApi.nodeName(node) + " must have the attribute name");
        Component v = new Component();
        v.kind = Xslt30.C_VARIABLE;
        v.name = name(c, node, st, name);
        v.node = node;
        if (XmlDomApi.nodeFirstChild(node) != null)
        {
            throw raise(c, node, select != null ? "XTSE0620" : "XTSE0010", "the static variable $" + name + " must be empty");
        }
        if (!isParam && select == null) throw raise(c, node, "XTSE0010", "the static variable $" + name + " must have the attribute select");
        if (!isParam && visibility != null && !trim(visibility).equals("private"))
        {
            throw raise(c, node, "XTSE0020", "the visibility of the static variable $" + name + " must be private");
        }
        boolean isRequired = isParam && required != null && bool(trim(required)) == 1;
        if (isRequired && select != null)
        {
            throw raise(c, node, "XTSE0010", "the required parameter $" + name + " must not have the attribute select");
        }

        StaticParam param = isParam ? findParam(c, v.name) : null;
        Seq value;
        if (param != null && param.value != null) value = param.value;
        else if (param != null) value = runStatic(c, node, st, expr(c, node, st, param.select, false));
        else if (isRequired) throw raise(c, node, "XTDE0050", "the static parameter $" + name + " must have a value");
        else if (select != null) value = runStatic(c, node, st, expr(c, node, st, select, false));
        else
        {
            // An empty sequence with a type, else an empty string.
            value = new Seq();
            if (as == null) XPath31Host.addString(value, "");
        }
        if (as != null)
        {
            c.isStatic = true;
            Expr type = expr(c, node, st, as, true);
            try
            {
                value = XPath31Host.convert(c.s.ctx, value, type, "value of the variable");
            }
            catch (XPath31Error e)
            {
                // A parameter without a value whose type does not allow that is implicitly required.
                // For the value of xsl:param itself the W3C suite has XTDE0050.
                String code = param != null ? "XTTE0590" : select != null ? (isParam ? "XTDE0050" : "XTTE0570") : "XTDE0700";
                throw raiseError(c, node, e.code.equals("XPTY0004") ? new XPath31Error(code, e.text) : e);
            }
        }
        v.value = value;

        Declaration before = staticVariable(c, v.name);
        if (before != null && before.level != d.level && !isOuterLevel(before.level, d.level))
        {
            // The earlier one has a lower precedence.
            if (isElement(before.node, "param") != isParam || !identical(before.component.value, value))
            {
                throw raise(c, node, "XTSE3450", "the static variable $" + name + " had another value in an imported module");
            }
        }
        d.component = v;
        addGlobal(c, v);
    }

    // Modules ////////////////////////////////////////////////////////////////////////////////

    /** The uri of the module made absolute, a path becomes a file: uri. */
    // x30_absolute_uri
    private static String absoluteUri(Compiler c, String url)
    {
        int scheme = 0;
        while (scheme < url.length() && ":/?#".indexOf(url.charAt(scheme)) < 0) scheme++;
        if (scheme > 0 && at(url, scheme) == ':') return url;
        String path = url.startsWith("/") ? url : System.getProperty("user.dir") + "/" + url;
        return resolve(c, null, "file://" + XmlUri.escapeStr(path, "/:@!$&'()*+,;=-._~"), null);
    }

    /** Read the module of a file: URI as xml or xmq. A file that begins with < is xml, also when its
        outermost element is html. null and message[0] when it cannot be read. */
    // xml_xslt30_load_file
    static XmlDocument loadFile(String uri, FilePermissions permissions, FilePermissions.Kind kind, String[] message)
    {
        message[0] = "it is not a file";
        if (!uri.startsWith("file:")) return null;
        String path = uri.substring(5);
        if (path.startsWith("//localhost/")) path = path.substring(11);
        else if (path.startsWith("///")) path = path.substring(2);
        message[0] = "there is no such file";
        byte[] buf;
        try
        {
            String name = XmlUri.unescapeString(path, -1);
            if (!FilePermissions.permitsReading(permissions, kind, name))
            {
                message[0] = "it needs --permit-reading-files";
                return null;
            }
            Path file = Path.of(name);
            // As in C a directory is an empty file.
            buf = Files.isDirectory(file) ? new byte[0] : Files.readAllBytes(file);
        }
        catch (IOException | InvalidPathException e)
        {
            return null;
        }
        int p = 0;
        if (buf.length >= 3 && (buf[0] & 255) == 0xef && (buf[1] & 255) == 0xbb && (buf[2] & 255) == 0xbf) p = 3;
        while (p < buf.length && isSpace((char)(buf[p] & 255))) p++;
        // The bytes fe and ff begin a file in UTF-16, which is xml too.
        if (p < buf.length && (buf[p] == '<' || (buf[p] & 255) >= 0xfe))
        {
            try
            {
                // The parser gives a document without a name another url.
                XmlDocument dom = XmlParser.parse(buf, null, 0);
                XmlDomApi.domSetUrl(dom, null);
                return dom;
            }
            catch (XmlParseException e)
            {
                message[0] = e.error != null ? e.error : "it is not xml";
                return null;
            }
        }
        try
        {
            XmlDocument dom = XsltSupport.parseModule(buf);
            if (dom == null) message[0] = "it is not xmq";
            else XmlDomApi.domSetUrl(dom, null);
            return dom;
        }
        catch (ParseException e)
        {
            // Without the empty line that it ends with.
            String m = XMQ.printException(e);
            message[0] = m.endsWith("\n\n") ? m.substring(0, m.length() - 1) : m;
            return null;
        }
    }

    /** Prepare the document of a module. */
    // x30_own_dom
    private static void ownDom(Compiler c, XmlDocument dom, String uri)
    {
        XmlDomApi.domSetUrl(dom, uri);
        try
        {
            XmlEntityExpander.expand(dom, null, 1 << 20, 0);
        }
        catch (XmlParseException e)
        {
            throw raise(c, XmlDomApi.domRootElement(dom), "XTSE0165", "the entities of " + uri + " cannot be expanded");
        }
        strip(c, XmlDomApi.domDocument(dom), false, 0);
    }

    // x30_find_id
    private static XmlNode findId(XmlNode node, String id)
    {
        String v = domAttr(node, "id", XML_NS);
        if (v == null) v = domAttr(node, "id", null);
        if (v != null && trim(v).equals(id)) return node;
        for (XmlNode n = XmlDomApi.nodeFirstChild(node); n != null; n = XmlDomApi.nodeNext(n))
        {
            XmlNode found = XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT ? findId(n, id) : null;
            if (found != null) return found;
        }
        return null;
    }

    /** The root element of the module, or the element with the id after the # of the uri. */
    private static XmlNode moduleRoot(XmlDocument dom, String uri)
    {
        XmlNode root = XmlDomApi.domRootElement(dom);
        int hash = uri.indexOf('#');
        return root != null && hash >= 0 && hash + 1 < uri.length() ? findId(root, uri.substring(hash + 1)) : root;
    }

    private static String withoutFragment(String uri)
    {
        int hash = uri.indexOf('#');
        return hash >= 0 ? uri.substring(0, hash) : uri;
    }

    /** Follow the xsl:include or xsl:import. */
    // x30_follow
    private static void follow(Compiler c, XmlNode node, Module module, Level level, int depth)
    {
        boolean isImport = isElement(node, "import");
        Static st = (Static)XmlDomApi.nodeUserData(node);
        String name = XmlDomApi.nodeName(node);
        String href = domAttr(node, "href", null);
        if (href == null) throw raise(c, node, "XTSE0010", "xsl:" + name + " must have the attribute href");
        if (XmlDomApi.nodeFirstChild(node) != null) throw raise(c, node, "XTSE0260", "xsl:" + name + " must be empty");
        String uri = resolve(c, node, trim(href), st.xpath.baseUri);
        for (Module m = module; m != null; m = m.parent())
        {
            if (m.uri().equals(uri)) throw raise(c, node, isImport ? "XTSE0210" : "XTSE0180", "the module " + uri + " " + name + "s itself");
        }
        if (depth > MAX_MODULES) throw raise(c, node, "XTSE0165", "the modules are nested too deep");
        String file = withoutFragment(uri);
        String[] message = { "it cannot be read" };
        FilePermissions permissions = c.settings.permissions;
        boolean loads = c.settings.loader != null && FilePermissions.usesLoader(permissions, file);
        XmlDocument dom = loads ? c.settings.loader.load(file) : loadFile(file, permissions, FilePermissions.Kind.INCLUDE, message);
        if (dom == null) throw raise(c, node, "XTSE0165", "the module " + file + " cannot be read: " + message[0]);
        ownDom(c, dom, file);
        XmlNode root = moduleRoot(dom, uri);
        if (root == null) throw raise(c, node, "XTSE0165", "there is no stylesheet " + uri);
        Module m = new Module(uri, module);
        if (!isImport)
        {
            readModule(c, root, m, level, depth + 1);
            return;
        }
        Level l = new Level();
        l.parent = level;
        l.firstPrecedence = c.lastPrecedence + 1;
        readModule(c, root, m, l, depth + 1);
        l.precedence = ++c.lastPrecedence;
    }

    // x30_declare
    private static Declaration declare(XmlNode node, Level level, boolean isRoot)
    {
        Declaration d = new Declaration();
        d.node = node;
        d.level = level;
        d.isRoot = isRoot;
        return d;
    }

    // x30_add_declaration
    private static void addDeclaration(Compiler c, Declaration d)
    {
        if (c.last != null) c.last.next = d;
        else c.first = d;
        c.last = d;
    }

    /** A copy of the document, which the stylesheet keeps. */
    // x30_copy_dom
    private static XmlDocument copyDom(Compiler c, XmlDocument dom, String uri)
    {
        XmlDocument copy = XmlDomApi.domNew();
        // The entities are declared in the dtd, which is a child of the document.
        for (XmlNode n = XmlDomApi.nodeFirstChild(XmlDomApi.domDocument(dom)); n != null; n = XmlDomApi.nodeNext(n))
        {
            XmlDomApi.nodeAppendChild(XmlDomApi.domDocument(copy), XmlDomApi.nodeCopy(copy, n, true));
        }
        for (XmlNode n = XmlDomApi.nodeFirstChild(XmlDomApi.domDocument(copy)); n != null; n = XmlDomApi.nodeNext(n))
        {
            if (XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT) XmlDomApi.nodeReconcileNs(n);
        }
        ownDom(c, copy, uri);
        return copy;
    }

    private static final List<String> OVERRIDE = Arrays.asList("template", "function", "variable", "param", "attribute-set");

    /** Read the package that xsl:use-package uses, then the declarations in its xsl:override. */
    // x30_use_package
    private static void usePackage(Compiler c, XmlNode use, Level level, int depth)
    {
        if (level != c.pkg.level)
        {
            throw raise(c, use, "XTSE3008", "xsl:use-package must be in the principal module of the package or in a module it includes");
        }
        if (depth > MAX_MODULES) throw raise(c, use, "XTSE0165", "the packages are nested too deep");
        Expose accepts = Xslt30Package.readAccepts(c, use);
        String[] nameAndVersion = new String[2];
        XmlDocument dom = Xslt30Package.findPackage(c, use, nameAndVersion);
        String name = nameAndVersion[0], version = nameAndVersion[1];
        for (Package p = c.pkg; p != null; p = p.user)
        {
            if (name.equals(p.name) && p.version.equals(version)) throw raise(c, use, "XTSE3005", "the package " + name + " uses itself");
        }
        String url = XmlDomApi.domUrl(dom);
        String uri = absoluteUri(c, url != null && !url.isEmpty() ? url : name);
        XmlDocument copy = copyDom(c, dom, uri);
        Package user = c.pkg;
        Package p = newPackage(c, user, use);
        p.name = name;
        p.version = version;
        p.accepts = accepts;
        Level l = new Level();
        l.firstPrecedence = c.lastPrecedence + 1;
        p.level = l;
        c.pkg = p;
        readModule(c, XmlDomApi.domRootElement(copy), new Module(uri, null), l, depth + 1);
        l.precedence = ++c.lastPrecedence;
        c.pkg = user;
        // The children of xsl:override are declarations of the using package.
        for (XmlNode o = XmlDomApi.nodeFirstChild(use); o != null; o = XmlDomApi.nodeNext(o))
        {
            if (!isElement(o, "override")) continue;
            for (XmlNode n = XmlDomApi.nodeFirstChild(o); n != null; n = XmlDomApi.nodeNext(n))
            {
                if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT) continue;
                if (!isOneOf(n, OVERRIDE)) throw raise(c, n, "XTSE0010", XmlDomApi.nodeName(n) + " is not allowed in xsl:override");
                Declaration d = declare(n, level, false);
                d.overrides = p;
                addDeclaration(c, d);
            }
        }
    }

    // x30_read_module
    private static void readModule(Compiler c, XmlNode root, Module module, Level level, int depth)
    {
        boolean isPackage = isElement(root, "package");
        boolean isIncluded = module.parent() != null;
        if (!isElement(root, "stylesheet") && !isElement(root, "transform") && !isPackage)
        {
            if (isXsl(root) || XmlDomApi.nodeGetAttr(root, "version", Xslt30.XSL_NS) == null)
            {
                throw raise(c, root, isIncluded && !isXsl(root) ? "XTSE0165" : "XTSE0150",
                            XmlDomApi.nodeName(root) + " is not a stylesheet and has no attribute xsl:version");
            }
            // A simplified stylesheet, the element is the content of a template with match="/".
            if (!prepare(c, root, null)) return;
            prepareChildren(c, root, 1);
            addDeclaration(c, declare(root, level, true));
            return;
        }
        if (isPackage && isIncluded) throw raise(c, root, "XTSE0165", "a package cannot be included or imported");
        boolean isEmpty = !prepare(c, root, null);
        Static st = (Static)XmlDomApi.nodeUserData(root);
        if (!isIncluded)
        {
            String declared = isPackage ? domAttr(root, "declared-modes", null) : null;
            Package p = c.pkg;
            p.isExplicit = isPackage;
            p.declaredModes = isPackage && (declared == null || bool(trim(declared)) != 0);
            p.defaultMode = st.defaultMode;
            if (p.user == null)
            {
                c.s.isPackage = isPackage;
                c.s.defaultMode = st.defaultMode;
            }
        }
        // The declaration of the root element is for the check of its attributes.
        addDeclaration(c, declare(root, level, true));
        if (isEmpty) return;
        XmlNode next;
        for (XmlNode n = XmlDomApi.nodeFirstChild(root); n != null; n = next)
        {
            next = XmlDomApi.nodeNext(n);
            if (XmlDomApi.nodeKind(n) != XmlDomApi.ELEMENT)
            {
                throw raise(c, root, "XTSE0120", "xsl:" + XmlDomApi.nodeName(root) + " must not have text in it");
            }
            if (XmlDomApi.nodeNsUri(n) == null)
            {
                if (!prepare(c, n, st)) continue;
                throw raise(c, n, "XTSE0130", "the top level element " + XmlDomApi.nodeName(n) + " must have a namespace");
            }
            // A declaration of a later version is ignored.
            if (isXsl(n) && Xslt30Elements.findElement(XmlDomApi.nodeName(n)) < 0 && staticContext(c, n, st).version > 3.0) continue;
            if (!prepare(c, n, st))
            {
                XmlDomApi.nodeUnlink(n);
                continue;
            }
            // Other namespaces are user defined data.
            if (!isXsl(n)) continue;
            prepareChildren(c, n, 2);
            Declaration d = declare(n, level, false);
            if (isElement(n, "variable") || isElement(n, "param"))
            {
                String isStatic = domAttr(n, "static", null);
                if (isStatic != null && bool(trim(isStatic)) == 1) staticDeclaration(c, d);
            }
            addDeclaration(c, d);
            if (isElement(n, "include") || isElement(n, "import")) follow(c, n, module, level, depth);
            if (isElement(n, "use-package")) usePackage(c, n, level, depth);
        }
    }

    /** Read the stylesheet and the modules it includes and imports into the list of declarations. */
    // xml_xslt30_read_modules
    static void readModules(Compiler c, XmlDocument dom)
    {
        // The document is changed, so make a copy.
        String url = XmlDomApi.domUrl(dom);
        String uri = absoluteUri(c, url != null && !url.isEmpty() ? url : "stylesheet");
        c.pkg = newPackage(c, null, null);
        XmlDocument copy = copyDom(c, dom, withoutFragment(uri));
        XmlNode root = moduleRoot(copy, uri);
        if (root == null) throw raise(c, null, "XTSE0165", "there is no stylesheet " + uri);

        Level level = new Level();
        level.firstPrecedence = 1;
        c.pkg.level = level;
        if (isElement(root, "package"))
        {
            String name = domAttr(root, "name", null), version = domAttr(root, "package-version", null);
            c.pkg.name = name != null ? trim(name) : null;
            if (version != null) c.pkg.version = trim(version);
        }
        c.isStatic = true;
        readModule(c, root, new Module(uri, null), level, 0);
        c.isStatic = false;
        level.precedence = ++c.lastPrecedence;
    }

    /** A compiler with an empty stylesheet, the first part of xml_xslt30_compile. */
    static Compiler newCompiler(Xslt30.Settings settings)
    {
        Compiler c = new Compiler();
        c.s = new Stylesheet();
        c.settings = settings != null ? settings : new Xslt30.Settings();
        setNames(c);
        c.s.ctx = XPath31Host.newContext(c.plain, c.host);
        return c;
    }
}
