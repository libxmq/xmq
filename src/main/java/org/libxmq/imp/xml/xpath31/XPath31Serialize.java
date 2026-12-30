/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlHtml;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;

/**
 * The xml, xhtml, html and text output methods of Serialization 3.1, a port of
 * xml_xpath31_serialize.c, used by fn:serialize of XPath31 (which does the json and adaptive methods
 * itself and the steps of the sequence normalization that need items). What the input is and what
 * the encoding means is described in xml_xpath31_serialize.h.
 */
public final class XPath31Serialize
{
    // Xp3SerMethod
    static final int XML = 0, XHTML = 1, HTML = 2, TEXT = 3;

    private static final String XHTML_NS = "http://www.w3.org/1999/xhtml";
    private static final String SVG_NS = "http://www.w3.org/2000/svg";
    private static final String MATHML_NS = "http://www.w3.org/1998/Math/MathML";
    private static final String XML_NS = "http://www.w3.org/XML/1998/namespace";
    // The deepest nesting of elements that is serialized.
    private static final int MAX_DEPTH = 10000;
    // The most namespaces in scope that are looked at.
    private static final int MAX_NAMESPACES = 256;

    /** An expanded QName, uri null for no namespace (Xp3SerName). */
    static final class Name
    {
        final String uri, local;

        Name(String uri, String local)
        {
            this.uri = uri;
            this.local = local;
        }
    }

    /** A character map entry: the character ch is written as str (Xp3SerCharMap). */
    static final class CharMap
    {
        final int ch;
        final String str;

        CharMap(int ch, String str)
        {
            this.ch = ch;
            this.str = str;
        }
    }

    /** The parameters, with the defaults of fn:serialize (Xp3SerParams, xp3_ser_defaults). */
    static final class Params implements Cloneable
    {
        int method = XML;
        boolean indent;
        boolean omitXmlDeclaration = true;
        boolean undeclarePrefixes;
        boolean escapeUriAttributes = true;
        boolean includeContentType = true;
        boolean byteOrderMark;
        int standalone = -1;            // -1 omit, 0 no, 1 yes.
        String doctypeSystem;           // null when absent.
        String doctypePublic;
        String version = "1.0";         // The version parameter, eg "1.0".
        double htmlVersion = 5.0;       // The requested html version.
        String encoding = "utf-8";
        String mediaType;               // null for the default of the method.
        String normalizationForm;       // null for none.
        List<Name> cdata = List.of();
        List<Name> suppress = List.of();
        List<CharMap> maps = List.of();

        Params copy()
        {
            try
            {
                return (Params)clone();
            }
            catch (CloneNotSupportedException e)
            {
                throw new IllegalStateException(e);
            }
        }

        /** The string of the character map for ch, or null. */
        // xp3_ser_char_map
        String charMap(int cp)
        {
            for (CharMap m : maps) if (m.ch == cp) return m.str;
            return null;
        }
    }

    /** A namespace binding (Xp3SerBinding), prefix null for the default namespace, uri "" for an undeclaration. */
    private static final class Binding
    {
        final String prefix, uri;

        Binding(String prefix, String uri)
        {
            this.prefix = prefix;
            this.uri = uri;
        }
    }

    // The writer (Xp3Ser).
    private final Params p;
    private final StringBuilder out = new StringBuilder();
    private final int maxCp;
    // The namespace bindings written so far, innermost last.
    private final List<Binding> bindings = new ArrayList<>();
    private int depth;

    private XPath31Serialize(Params p)
    {
        this.p = p;
        maxCp = encodingMax(p.encoding);
    }

    // The parameters ////////////////////////////////////////////////////////////////////////

    private static final String[] UNICODE = { "utf-8", "utf8", "utf-16", "utf-16be", "utf-16le", "utf-32", "utf-32be", "utf-32le" };
    private static final String[] ASCII = { "us-ascii", "ascii", "iso646-us", "ansi_x3.4-1968" };
    private static final String[] LATIN1 = { "iso-8859-1", "latin1", "iso_8859-1", "l1" };

    /** Compare without the case of the ASCII letters, as strcasecmp. */
    static boolean sameIgnoreCase(String a, String b)
    {
        if (a.length() != b.length()) return false;
        for (int i = 0; i < a.length(); i++)
        {
            char x = a.charAt(i), y = b.charAt(i);
            if (x >= 'A' && x <= 'Z') x += 32;
            if (y >= 'A' && y <= 'Z') y += 32;
            if (x != y) return false;
        }
        return true;
    }

    // xp3_ser_in_list
    private static boolean inList(String name, String[] list)
    {
        for (String s : list) if (sameIgnoreCase(name, s)) return true;
        return false;
    }

    /** The highest code point the encoding can represent, 0 when it is not supported. */
    // xp3_ser_encoding_max
    static int encodingMax(String encoding)
    {
        if (inList(encoding, UNICODE)) return 0x10FFFF;
        if (inList(encoding, ASCII)) return 0x7F;
        return inList(encoding, LATIN1) ? 0xFF : 0;
    }

    /** The number as printf("%g"). */
    static String formatG(double d)
    {
        if (d == 0) return Double.doubleToRawLongBits(d) < 0 ? "-0" : "0";
        String[] e = XPath31Decimal.printfE(Math.abs(d), 6);
        int exp = Integer.parseInt(e[1]);
        int n = 6;
        while (n > 1 && e[0].charAt(n - 1) == '0') n--;
        String ds = e[0].substring(0, n);
        String s;
        if (exp < -4 || exp >= 6)
        {
            s = ds.charAt(0) + (n > 1 ? "." + ds.substring(1) : "") + "e" + (exp < 0 ? "-" : "+") + (Math.abs(exp) < 10 ? "0" : "") + Math.abs(exp);
        }
        else if (exp < 0) s = "0." + "0".repeat(-exp - 1) + ds;
        else if (n <= exp + 1) s = ds + "0".repeat(exp + 1 - n);
        else s = ds.substring(0, exp + 1) + "." + ds.substring(exp + 1);
        return d < 0 ? "-" + s : s;
    }

    /** Check the parameters of a method that are not checked by the item rules: the encoding
        (SESU0007), version (SESU0013), normalization-form (SESU0011) and the combinations
        (SEPM0009, SEPM0010). */
    // xp3_ser_check
    static void check(Params p)
    {
        if (encodingMax(p.encoding) == 0) throw XPath31.raise("SESU0007", "the encoding " + p.encoding + " is not supported");
        String nf = p.normalizationForm;
        if (nf != null && !nf.equals("none") && !XPath31.NORMALIZATION_FORMS.contains(nf))
        {
            throw XPath31.raise("SESU0011", "the normalization form " + nf + " is not supported");
        }
        for (int i = 0; p.doctypePublic != null && i < p.doctypePublic.length(); i++)
        {
            char ch = p.doctypePublic.charAt(i);
            boolean ok = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || " \r\n-'()+,./:=?;!*#@$_%".indexOf(ch) >= 0;
            if (!ok) throw XPath31.raise("SEPM0016", "doctype-public has a character that is not allowed in \"" + XPath31.cutBytes(p.doctypePublic, 200) + "\"");
        }
        if (p.method == XML || p.method == XHTML)
        {
            if (!p.version.equals("1.0") && !p.version.equals("1.1")) throw XPath31.raise("SESU0013", "the xml version " + p.version + " is not supported");
            if (p.omitXmlDeclaration && (p.standalone >= 0 || (!p.version.equals("1.0") && p.doctypeSystem != null)))
            {
                throw XPath31.raise("SEPM0009", "the xml declaration is omitted, so standalone cannot be set" +
                                    (p.standalone >= 0 ? "" : " and a doctype needs version 1.0"));
            }
            if (p.undeclarePrefixes && p.version.equals("1.0")) throw XPath31.raise("SEPM0010", "undeclare-prefixes needs the xml version 1.1");
        }
        if (p.method == HTML && (p.htmlVersion < 1.0 || p.htmlVersion > 5.0))
        {
            throw XPath31.raise("SESU0013", "the html version " + formatG(p.htmlVersion) + " is not supported");
        }
    }

    // Html elements //////////////////////////////////////////////////////////////////////////

    private static final String[] HTML4_EMPTY =
    {
        "area", "base", "basefont", "br", "col", "embed", "frame", "hr", "img", "input", "isindex", "link",
        "meta", "param",
    };

    private static final String[] HTML5_VOID =
    {
        "area", "base", "br", "col", "embed", "hr", "img", "input", "keygen", "link", "meta", "param", "source",
        "track", "wbr", "basefont", "frame", "isindex",
    };

    // The phrasing elements of HTML5 and the inline elements of HTML 4.01.
    private static final String[] HTML_INLINE =
    {
        "a", "abbr", "acronym", "applet", "area", "audio", "b", "basefont", "bdi", "bdo", "big", "br", "button",
        "canvas", "cite", "code", "data", "datalist", "dfn", "em", "embed", "font", "i", "iframe", "img",
        "input", "kbd", "label", "link", "map", "mark", "math", "meter", "noscript", "object", "output",
        "picture", "progress", "q", "ruby", "s", "samp", "script", "select", "slot", "small", "span", "strike",
        "strong", "sub", "sup", "svg", "template", "textarea", "time", "tt", "u", "var", "video", "wbr",
    };

    private static final String[] HTML_FORMATTED = { "pre", "script", "style", "title", "textarea" };

    // The elements of HTML5, to recognize an element in no namespace in xhtml with html version 5.
    private static final String[] HTML5_ELEMENTS =
    {
        "a", "abbr", "address", "area", "article", "aside", "audio", "b", "base", "bdi", "bdo", "blockquote",
        "body", "br", "button", "canvas", "caption", "cite", "code", "col", "colgroup", "data", "datalist",
        "dd", "del", "details", "dfn", "dialog", "div", "dl", "dt", "em", "embed", "fieldset", "figcaption",
        "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6", "head", "header", "hgroup", "hr", "html",
        "i", "iframe", "img", "input", "ins", "kbd", "keygen", "label", "legend", "li", "link", "main", "map",
        "mark", "menu", "meta", "meter", "nav", "noscript", "object", "ol", "optgroup", "option", "output", "p",
        "param", "picture", "pre", "progress", "q", "rp", "rt", "ruby", "s", "samp", "script", "section",
        "select", "slot", "small", "source", "span", "strong", "style", "sub", "summary", "sup", "table",
        "tbody", "td", "template", "textarea", "tfoot", "th", "thead", "time", "title", "tr", "track", "u",
        "ul", "var", "video", "wbr",
    };

    // The URI attributes (Serialization 3.1 appendix D): attribute, then its elements.
    private static final String[][] URI_ATTRS =
    {
        { "action", "form" }, { "archive", "object" }, { "background", "body" },
        { "cite", "blockquote", "del", "ins", "q" }, { "classid", "object" },
        { "codebase", "applet", "object" }, { "data", "object" },
        { "datasrc", "button", "div", "input", "object", "select", "span", "table", "textarea" },
        { "for", "script" }, { "formaction", "button", "input" }, { "href", "a", "area", "base", "link" },
        { "icon", "command" }, { "longdesc", "frame", "iframe", "img" }, { "manifest", "html" },
        { "name", "a" }, { "poster", "video" }, { "profile", "head" },
        { "src", "audio", "embed", "frame", "iframe", "img", "input", "script", "source", "track", "video" },
        { "usemap", "img", "input", "object" },
    };

    // xp3_ser_is_uri_attr
    private static boolean isUriAttr(String element, String attr)
    {
        for (String[] u : URI_ATTRS)
        {
            if (!sameIgnoreCase(u[0], attr)) continue;
            for (int j = 1; j < u.length; j++) if (sameIgnoreCase(u[j], element)) return true;
        }
        return false;
    }

    // xp3_ser_ns_uri
    private static String nsUri(XmlNode n)
    {
        String u = XmlDomApi.nodeNsUri(n);
        return u != null && !u.isEmpty() ? u : null;
    }

    private static boolean isElement(XmlNode n)
    {
        return XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT;
    }

    private static boolean named(XmlNode e, String name)
    {
        return sameIgnoreCase(XmlDomApi.nodeName(e), name);
    }

    /** Is the element serialized as an html element (html method) or recognized as one (xhtml)? */
    // xp3_ser_html_element
    private boolean htmlElement(XmlNode e)
    {
        String uri = nsUri(e);
        if (p.method == HTML) return uri == null || (p.htmlVersion >= 5.0 && uri.equals(XHTML_NS));
        if (p.method != XHTML) return false;
        if (uri != null) return uri.equals(XHTML_NS);
        return p.htmlVersion >= 5.0 && inList(XmlDomApi.nodeName(e), HTML5_ELEMENTS);
    }

    // xp3_ser_expected_empty
    private boolean expectedEmpty(XmlNode e)
    {
        return htmlElement(e) && inList(XmlDomApi.nodeName(e), p.htmlVersion >= 5.0 ? HTML5_VOID : HTML4_EMPTY);
    }

    // xp3_ser_name_listed
    private boolean nameListed(XmlNode e, List<Name> list)
    {
        String uri = nsUri(e);
        String local = XmlDomApi.nodeName(e);
        for (Name n : list)
        {
            String lu = n.uri != null && !n.uri.isEmpty() ? n.uri : null;
            if (n.local.equals(local) && java.util.Objects.equals(lu, uri)) return true;
            if ((p.method != HTML && p.method != XHTML) || !sameIgnoreCase(n.local, local)) continue;
            if (lu == null && uri == null) return true;
            if (p.htmlVersion >= 5.0 && ((lu == null && uri.equals(XHTML_NS)) || (uri == null && lu != null && lu.equals(XHTML_NS)))) return true;
        }
        return false;
    }

    // Characters ////////////////////////////////////////////////////////////////////////////

    // Xp3EscMode
    private static final int ESC_TEXT = 0, ESC_ATTR = 1, ESC_HTML_TEXT = 2, ESC_HTML_ATTR = 3;
    private static final int ESC_NONE = 4;     // The text method, and script and style in html: character maps only.

    // xp3_ser_ref
    private void ref(int cp)
    {
        out.append("&#x").append(Integer.toHexString(cp).toUpperCase(java.util.Locale.ROOT)).append(';');
    }

    /** The text in the normalization form, null and none leave it as it is. */
    // xp3_ser_normalized
    private static String normalized(String s, String form)
    {
        int f = form != null ? XPath31.NORMALIZATION_FORMS.indexOf(form) : -1;
        if (f < 0) return s;
        for (int i = 0; i < s.length(); i++) if (s.charAt(i) >= 0x80) return XPath31Normalize.normalize(s, f);
        return s;
    }

    /** Write a text or attribute value with character maps, normalization and the escaping of the
        mode. The strings of the character maps are not normalized. */
    // xp3_ser_escaped
    private void escaped(String s, int mode)
    {
        String form = p.normalizationForm;
        if (p.maps.isEmpty() || form == null || form.equals("none"))
        {
            escape(normalized(s, form), mode, true);
            return;
        }
        int start = 0;
        for (int i = 0; i < s.length(); )
        {
            int cp = s.codePointAt(i);
            int n = Character.charCount(cp);
            String mapped = p.charMap(cp);
            if (mapped != null)
            {
                escape(normalized(s.substring(start, i), form), mode, false);
                out.append(mapped);
                start = i + n;
            }
            i += n;
        }
        escape(normalized(s.substring(start), form), mode, false);
    }

    private static String hex4(int cp)
    {
        return String.format("U+%04X", cp);
    }

    // xp3_ser_escape
    private void escape(String s, int mode, boolean useMaps)
    {
        for (int i = 0; i < s.length(); )
        {
            int cp = s.codePointAt(i);
            i += Character.charCount(cp);
            String rep = useMaps ? p.charMap(cp) : null;
            boolean ref = false;
            if (rep == null)
            {
                if (mode == ESC_NONE)
                {
                    if (cp > maxCp) throw XPath31.raise("SERE0008", "the character " + hex4(cp) + " cannot be written in the encoding " + p.encoding);
                }
                else if (cp == '&')
                {
                    if (!(mode == ESC_HTML_ATTR && s.startsWith("{", i))) rep = "&amp;";
                }
                else if (cp == '<')
                {
                    if (mode != ESC_HTML_ATTR) rep = "&lt;";
                }
                else if (cp == '>') rep = "&gt;";
                else if (cp == '"' && (mode == ESC_ATTR || mode == ESC_HTML_ATTR)) rep = "&quot;";
                else if ((cp == '\n' || cp == '\t') && mode == ESC_ATTR) ref = true;
                else if (cp == '\r' || cp == 0x85 || cp == 0x2028) ref = mode != ESC_HTML_TEXT || cp == '\r';
                else if ((cp < 0x20 && cp != '\n' && cp != '\t') || (cp >= 0x7F && cp <= 0x9F))
                {
                    if ((mode == ESC_HTML_TEXT || mode == ESC_HTML_ATTR) && p.htmlVersion < 5.0)
                    {
                        throw XPath31.raise("SERE0014", "the character " + hex4(cp) + " is not allowed in html before version 5");
                    }
                    ref = true;
                }
                else if (cp > maxCp) ref = true;
            }
            if (rep != null) out.append(rep);
            else if (ref) ref(cp);
            else out.appendCodePoint(cp);
        }
    }

    /** Text that cannot hold character references: names, comments, processing instructions. */
    // xp3_ser_raw
    private void raw(String s, String what)
    {
        s = normalized(s, p.normalizationForm);
        for (int i = 0; i < s.length(); )
        {
            int cp = s.codePointAt(i);
            if (cp > maxCp)
            {
                throw XPath31.raise("SERE0008", "the character " + hex4(cp) + " of " + what + " cannot be written in the encoding " + p.encoding);
            }
            i += Character.charCount(cp);
        }
        out.append(s);
    }

    /** The text of a cdata section element: CDATA sections, split at ]]&gt; and around the
        characters that the encoding cannot represent. */
    // xp3_ser_cdata
    private void cdata(String s)
    {
        s = normalized(s, p.normalizationForm);
        boolean open = false;
        for (int i = 0; i < s.length(); )
        {
            int cp = s.codePointAt(i);
            int n = Character.charCount(cp);
            if (cp > maxCp)
            {
                if (open) out.append("]]>");
                open = false;
                ref(cp);
                i += n;
                continue;
            }
            if (!open)
            {
                out.append("<![CDATA[");
                open = true;
            }
            if (s.startsWith("]]>", i))
            {
                out.append("]]]]><![CDATA[>");
                i += 3;
                continue;
            }
            out.appendCodePoint(cp);
            i += n;
        }
        if (open) out.append("]]>");
    }

    /** URI escaping of an attribute value: the value in NFC, with the characters outside the
        printable ascii range percent encoded in utf-8 (fn:escape-html-uri), then it is escaped.
        Character maps are not used. */
    // xp3_ser_uri_escaped
    private void uriEscaped(String s, int mode)
    {
        StringBuilder t = new StringBuilder();
        for (byte b : normalized(s, "NFC").getBytes(StandardCharsets.UTF_8))
        {
            if (b < 32 || b > 126) t.append(String.format("%%%02X", b & 255));
            else t.append((char)b);
        }
        escape(t.toString(), mode, false);
    }

    // Namespaces ///////////////////////////////////////////////////////////////////////////

    // xp3_ser_bound
    private String bound(String prefix)
    {
        for (int i = bindings.size() - 1; i >= 0; i--)
        {
            if (java.util.Objects.equals(prefix, bindings.get(i).prefix)) return bindings.get(i).uri;
        }
        return null;
    }

    // xp3_ser_is_html5_ns
    private static boolean isHtml5Ns(String uri)
    {
        return uri != null && (uri.equals(XHTML_NS) || uri.equals(SVG_NS) || uri.equals(MATHML_NS));
    }

    private boolean html5()
    {
        return (p.method == XHTML || p.method == HTML) && p.htmlVersion >= 5.0;
    }

    /** html version 5 (xhtml and html): an element in the xhtml, svg or mathml namespace is
        written without its prefix (prefix normalization). */
    // xp3_ser_unprefixed
    private boolean unprefixed(XmlNode e)
    {
        return html5() && isHtml5Ns(nsUri(e));
    }

    // xp3_ser_decl
    private void decl(String prefix, String uri)
    {
        String cur = bound(prefix);
        if (uri.equals(cur != null ? cur : "")) return;
        // A prefix is only undeclared with undeclare-prefixes in xml 1.1.
        if (prefix != null && uri.isEmpty() && !p.undeclarePrefixes) return;
        out.append(prefix != null ? " xmlns:" + prefix : " xmlns").append("=\"");
        escaped(uri, ESC_ATTR);
        out.append('"');
        bindings.add(new Binding(prefix, uri));
    }

    /** Is the prefix used by an attribute of the element? */
    // xp3_ser_attr_prefix
    private static boolean attrPrefix(XmlNode e, String prefix)
    {
        for (XmlAttr a : XmlDomApi.nodeAttrs(e)) if (prefix.equals(XmlDomApi.nodeNsPrefix(XmlDomApi.attrNode(a)))) return true;
        return false;
    }

    /** Write the namespace declarations that the element needs: its in-scope namespaces (the
        declarations on it and its ancestors, the closest first) that differ from what the
        output has declared so far, then the namespaces of its name and attributes. */
    // xp3_ser_namespaces
    private void namespaces(XmlNode e, boolean htmlElement)
    {
        boolean unprefixed = unprefixed(e);
        // The in-scope declarations, closest first, a prefix only once.
        List<XmlNs> seen = new ArrayList<>();
        for (XmlNode a = e; a != null && isElement(a); a = XmlDomApi.nodeParent(a))
        {
            for (XmlNs ns : XmlDomApi.nodeNsDecls(a))
            {
                String prefix = XmlDomApi.nsPrefix(ns);
                if (XmlDomApi.nsHref(ns) == null || "xml".equals(prefix)) continue;
                boolean dup = false;
                for (int i = 0; i < seen.size() && !dup; i++) dup = java.util.Objects.equals(XmlDomApi.nsPrefix(seen.get(i)), prefix);
                if (!dup && seen.size() < MAX_NAMESPACES) seen.add(ns);
            }
        }
        String ownUri = nsUri(e);
        String ownPrefix = unprefixed ? null : XmlDomApi.nodeNsPrefix(e);
        for (int i = seen.size() - 1; i >= 0; i--)
        {
            String prefix = XmlDomApi.nsPrefix(seen.get(i));
            String uri = XmlDomApi.nsHref(seen.get(i));
            if (prefix == null)
            {
                // The default namespace is the namespace of an element without prefix.
                if (unprefixed || (ownUri != null && ownPrefix == null) || htmlElement) continue;
                if (uri.isEmpty() && bound(null) == null) continue;
            }
            else if (html5() && isHtml5Ns(uri) && !attrPrefix(e, prefix)) continue;
            else if (p.method == HTML && prefix.equals(ownPrefix) && !attrPrefix(e, prefix)) continue;
            decl(prefix, uri);
        }
        String boundDefault = bound(null);
        if (htmlElement && p.method == HTML && ownUri != null)
        {
            if (!ownUri.equals(boundDefault)) decl(null, ownUri);
        }
        else if (ownUri != null) decl(ownPrefix, ownUri);
        // An element in no namespace undeclares a default namespace that an ancestor declared,
        // as the xml method does, also an HTML element (eg inside an XML island).
        else if (ownPrefix == null && boundDefault != null && !boundDefault.isEmpty()) decl(null, "");
        for (XmlAttr a : XmlDomApi.nodeAttrs(e))
        {
            XmlNode an = XmlDomApi.attrNode(a);
            String ap = XmlDomApi.nodeNsPrefix(an);
            String au = nsUri(an);
            if (ap != null && au != null && !ap.equals("xml")) decl(ap, au);
        }
    }

    // Nodes /////////////////////////////////////////////////////////////////////////////////

    // xp3_ser_newline
    private void newline(int level)
    {
        out.append('\n');
        for (int i = 0; i < level; i++) out.append("  ");
    }

    // xp3_ser_ws_only
    private static boolean wsOnly(String s)
    {
        for (int i = 0; i < s.length(); i++) if (!XPath31.isWs(s.charAt(i))) return false;
        return true;
    }

    // xp3_ser_is_textlike
    private static boolean isTextlike(XmlNode n)
    {
        int k = XmlDomApi.nodeKind(n);
        return k == XmlDomApi.TEXT || k == XmlDomApi.CDATA || k == XmlDomApi.ENTITY_REF;
    }

    private static String orEmpty(String s)
    {
        return s != null ? s : "";
    }

    /** The text of a text, cdata or entity reference node. */
    // xp3_ser_text_of
    private static String textOf(XmlNode n)
    {
        return orEmpty(XmlDomApi.nodeKind(n) == XmlDomApi.ENTITY_REF ? XmlDomApi.nodeStringValue(n) : XmlDomApi.nodeContent(n));
    }

    // xp3_ser_is_inline
    private boolean isInline(XmlNode e)
    {
        if (!isElement(e) || !htmlElement(e)) return false;
        String name = XmlDomApi.nodeName(e);
        if (sameIgnoreCase(name, "ins") || sameIgnoreCase(name, "del"))
        {
            for (XmlNode c = XmlDomApi.nodeFirstChild(e); c != null; c = XmlDomApi.nodeNext(c)) if (isElement(c)) return false;
            return true;
        }
        if (p.method == HTML && XmlHtml.element(name) == null) return true; // An unknown html element is like span.
        return inList(name, HTML_INLINE);
    }

    /** May whitespace be added in the content of the element (and its descendants)? Not in
        the elements of suppress-indentation, the formatted html elements, or with
        xml:space="preserve". */
    // xp3_ser_indent_allowed
    private boolean indentAllowed(XmlNode e)
    {
        if (nameListed(e, p.suppress)) return false;
        if (p.method != XML && htmlElement(e) && inList(XmlDomApi.nodeName(e), HTML_FORMATTED)) return false;
        XmlAttr space = XmlDomApi.nodeGetAttr(e, "space", XML_NS);
        return space == null || !"preserve".equals(XmlDomApi.nodeStringValue(XmlDomApi.attrNode(space)));
    }

    /** Are the children of the element only elements, comments, processing instructions and
        whitespace, with no inline html element, so that each can start on a new line? */
    // xp3_ser_element_only
    private boolean elementOnly(XmlNode e)
    {
        boolean any = false;
        for (XmlNode c = XmlDomApi.nodeFirstChild(e); c != null; c = XmlDomApi.nodeNext(c))
        {
            if (isTextlike(c))
            {
                if (!wsOnly(textOf(c))) return false;
            }
            else if (isElement(c))
            {
                if (isInline(c)) return false;
                any = true;
            }
        }
        return any;
    }

    // xp3_ser_qname
    private void qname(XmlNode n, boolean unprefixed)
    {
        String prefix = unprefixed ? null : XmlDomApi.nodeNsPrefix(n);
        if (prefix != null)
        {
            raw(prefix, "a name");
            out.append(':');
        }
        raw(XmlDomApi.nodeName(n), "a name");
    }

    /** Is this meta element an http-equiv content-type, which the added meta replaces? */
    // xp3_ser_is_content_type_meta
    private boolean isContentTypeMeta(XmlNode m)
    {
        if (!isElement(m) || !named(m, "meta") || !htmlElement(m)) return false;
        for (XmlAttr a : XmlDomApi.nodeAttrs(m))
        {
            XmlNode an = XmlDomApi.attrNode(a);
            if (nsUri(an) != null || !named(an, "http-equiv")) continue;
            return sameIgnoreCase(XPath31.trim(orEmpty(XmlDomApi.nodeStringValue(an))), "content-type");
        }
        return false;
    }

    // xp3_ser_upper
    private void upper(String s)
    {
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            out.append(c >= 'a' && c <= 'z' ? (char)(c - 32) : c);
        }
    }

    // xp3_ser_content_type_meta
    private void contentTypeMeta(XmlNode head, boolean indent, int level)
    {
        if (indent) newline(level);
        out.append('<');
        String prefix = unprefixed(head) ? null : XmlDomApi.nodeNsPrefix(head);
        if (prefix != null && p.method == XHTML) out.append(prefix).append(':');
        out.append("meta http-equiv=\"Content-Type\" content=\"");
        escaped(p.mediaType != null ? p.mediaType : "text/html", ESC_ATTR);
        out.append("; charset=");
        upper(p.encoding);
        out.append(p.method == XHTML ? "\" />" : "\">");
    }

    private static boolean isScriptOrStyle(XmlNode e)
    {
        return named(e, "script") || named(e, "style");
    }

    // xp3_ser_attributes
    private void attributes(XmlNode e, boolean htmlElement)
    {
        boolean html = p.method == HTML && htmlElement;
        for (XmlAttr a : XmlDomApi.nodeAttrs(e))
        {
            XmlNode an = XmlDomApi.attrNode(a);
            String name = XmlDomApi.nodeName(an);
            boolean plain = nsUri(an) == null;
            String value = orEmpty(XmlDomApi.nodeStringValue(an));
            out.append(' ');
            qname(an, false);
            if (html && plain && XmlHtml.isBooleanAttr(name) && sameIgnoreCase(value, name)) continue;
            out.append("=\"");
            int mode = html ? ESC_HTML_ATTR : ESC_ATTR;
            if (p.escapeUriAttributes && p.method != XML && htmlElement && plain && isUriAttr(XmlDomApi.nodeName(e), name)) uriEscaped(value, mode);
            else escaped(value, mode);
            out.append('"');
        }
    }

    // xp3_ser_element
    private void element(XmlNode e, boolean indent, int level, boolean htmlRaw)
    {
        if (++depth > MAX_DEPTH) throw XPath31.raise("XPDY0130", "the elements are nested deeper than " + MAX_DEPTH + " levels");
        int mark = bindings.size();
        elementContent(e, indent, level, htmlRaw);
        bindings.subList(mark, bindings.size()).clear();
        depth--;
    }

    private void elementContent(XmlNode e, boolean indent, int level, boolean htmlRaw)
    {
        boolean htmlElement = htmlElement(e);
        boolean unprefixed = unprefixed(e);
        boolean html = p.method == HTML && htmlElement;
        out.append('<');
        qname(e, unprefixed || (html && nsUri(e) == null));
        namespaces(e, htmlElement);
        attributes(e, htmlElement);
        String name = XmlDomApi.nodeName(e);
        boolean head = htmlElement && p.includeContentType && named(e, "head") && p.method != XML;
        boolean hasChildren = false;
        for (XmlNode c = XmlDomApi.nodeFirstChild(e); c != null && !hasChildren; c = XmlDomApi.nodeNext(c))
        {
            int k = XmlDomApi.nodeKind(c);
            hasChildren = k == XmlDomApi.ELEMENT || k == XmlDomApi.COMMENT || k == XmlDomApi.PI || isTextlike(c);
        }
        if (html)
        {
            out.append('>');
            if (!hasChildren && inList(name, p.htmlVersion >= 5.0 ? HTML5_VOID : HTML4_EMPTY)) return;
        }
        else if (!hasChildren && !head)
        {
            // With the html method an element that is not an HTML element is an XML island,
            // written as by the xml method (Serialization 3.1 section 7.1).
            if (p.method != XHTML || !htmlElement) out.append("/>");
            else if (expectedEmpty(e)) out.append(" />");
            else
            {
                out.append("></");
                qname(e, unprefixed);
                out.append('>');
            }
            return;
        }
        else out.append('>');
        boolean subIndent = indent && indentAllowed(e);
        boolean kidsIndent = subIndent && elementOnly(e);
        boolean raw = htmlRaw || (html && isScriptOrStyle(e));
        boolean cdata = !html && nameListed(e, p.cdata);
        if (head) contentTypeMeta(e, kidsIndent || (indent && !hasChildren), level + 1);
        for (XmlNode c = XmlDomApi.nodeFirstChild(e); c != null; c = XmlDomApi.nodeNext(c))
        {
            if (head && isContentTypeMeta(c)) continue;
            if (kidsIndent)
            {
                if (isTextlike(c)) continue;
                newline(level + 1);
            }
            node(c, subIndent, level + 1, raw, cdata);
        }
        if (kidsIndent || (head && indent && !hasChildren)) newline(level);
        out.append("</");
        qname(e, unprefixed || (html && nsUri(e) == null));
        out.append('>');
    }

    private static final Object RAW_MARK = new Object();

    /** Mark a text node as output without escaping (disable-output-escaping of XSLT). */
    // xp3_ser_set_raw
    public static void setRaw(XmlNode text)
    {
        XmlDomApi.nodeSetUserData(text, RAW_MARK);
    }

    // xp3_ser_is_raw
    public static boolean isRaw(XmlNode text)
    {
        return XmlDomApi.nodeUserData(text) == RAW_MARK;
    }

    // xp3_ser_node
    private void node(XmlNode n, boolean indent, int level, boolean htmlRaw, boolean inCdata)
    {
        boolean html = p.method == HTML;
        switch (XmlDomApi.nodeKind(n))
        {
            case XmlDomApi.ELEMENT:
                element(n, indent, level, htmlRaw);
                break;
            case XmlDomApi.TEXT: case XmlDomApi.CDATA: case XmlDomApi.ENTITY_REF:
            {
                String t = textOf(n);
                // The text of an XML island (an element that is not an HTML element) is escaped as by
                // the xml method.
                XmlNode parent = XmlDomApi.nodeParent(n);
                boolean island = html && parent != null && isElement(parent) && !htmlElement(parent);
                if (isRaw(n)) raw(t, "a text");
                else if (inCdata) cdata(t);
                else escaped(t, htmlRaw ? ESC_NONE : html && !island ? ESC_HTML_TEXT : ESC_TEXT);
                break;
            }
            case XmlDomApi.COMMENT:
                out.append("<!--");
                raw(orEmpty(XmlDomApi.nodeContent(n)), "a comment");
                out.append("-->");
                break;
            case XmlDomApi.PI:
            {
                String t = orEmpty(XmlDomApi.nodeContent(n));
                if (html && t.indexOf('>') >= 0)
                {
                    throw XPath31.raise("SERE0015", "the processing instruction " + XmlDomApi.nodeName(n) + " contains > which the html method cannot write");
                }
                out.append("<?");
                raw(XmlDomApi.nodeName(n), "a name");
                if (!t.isEmpty())
                {
                    out.append(' ');
                    raw(t, "a processing instruction");
                }
                out.append(html ? ">" : "?>");
                break;
            }
            default:
                break;
        }
    }

    // The normalized sequence: nodes and the joined texts, as XmlNode and String (Xp3SerSeq).
    private static final class Sequence
    {
        final List<Object> items = new ArrayList<>();
        final StringBuilder text = new StringBuilder(); // The text being joined.

        // xp3_ser_seq_flush
        void flush()
        {
            if (text.length() == 0) return;
            items.add(text.toString());
            text.setLength(0);
        }

        // xp3_ser_seq_node
        void node(XmlNode n)
        {
            int k = XmlDomApi.nodeKind(n);
            if (k == XmlDomApi.DOCUMENT)
            {
                for (XmlNode c = XmlDomApi.nodeFirstChild(n); c != null; c = XmlDomApi.nodeNext(c)) node(c);
            }
            else if (isTextlike(n) && !isRaw(n)) text.append(textOf(n));
            else if (k == XmlDomApi.ELEMENT || k == XmlDomApi.COMMENT || k == XmlDomApi.PI || isTextlike(n))
            {
                flush();
                items.add(n);
            }
        }
    }

    // xp3_ser_doctype
    private void doctype(XmlNode first)
    {
        if (p.method == HTML) out.append("<!DOCTYPE html");
        else
        {
            if (p.doctypeSystem == null) return;
            out.append("<!DOCTYPE ");
            qname(first, unprefixed(first));
        }
        if (p.doctypePublic != null)
        {
            out.append(" PUBLIC \"");
            raw(p.doctypePublic, "the doctype");
            out.append('"');
        }
        else out.append(" SYSTEM");
        if (p.doctypeSystem != null)
        {
            char quote = p.doctypeSystem.indexOf('"') >= 0 ? '\'' : '"';
            out.append(' ').append(quote);
            raw(p.doctypeSystem, "the doctype");
            out.append(quote);
        }
        out.append('>');
    }

    /** html version 5: the html element first, with only whitespace before it, gets
        &lt;!DOCTYPE html&gt; when no doctype parameter is given. */
    // xp3_ser_html5_doctype
    private boolean html5Doctype(XmlNode first, boolean wsBefore)
    {
        if (!html5() || p.doctypeSystem != null || (p.method == HTML && p.doctypePublic != null)) return false;
        return wsBefore && htmlElement(first) && named(first, "html");
    }

    /** Serialize the items, each an XmlNode or a String. */
    // xp3_ser_serialize
    static String serialize(Params p, List<Object> items)
    {
        check(p);
        Sequence s = new Sequence();
        for (Object it : items)
        {
            if (it instanceof XmlNode n) s.node(n);
            else s.text.append((String)it);
        }
        s.flush();
        XPath31Serialize w = new XPath31Serialize(p);
        if (p.byteOrderMark && w.maxCp == 0x10FFFF) w.out.append('\uFEFF');
        if (p.method == TEXT) w.text(s.items);
        else w.markup(s.items);
        return w.out.toString();
    }

    private void text(List<Object> items)
    {
        for (Object it : items)
        {
            if (it instanceof String t) escaped(t, ESC_NONE);
            else if (isElement((XmlNode)it)) escaped(orEmpty(XmlDomApi.nodeStringValue((XmlNode)it)), ESC_NONE);
        }
    }

    private void markup(List<Object> items)
    {
        int elements = 0, texts = 0;
        for (Object it : items)
        {
            if (it instanceof String) texts++;
            else if (isElement((XmlNode)it)) elements++;
        }
        boolean xml = p.method == XML || p.method == XHTML;
        if (xml && (p.doctypeSystem != null || p.standalone >= 0) && (texts > 0 || elements != 1))
        {
            throw XPath31.raise("SEPM0004", "a doctype or standalone needs a single element and no text at the top");
        }
        if (xml && !p.omitXmlDeclaration)
        {
            out.append("<?xml version=\"").append(p.version).append("\" encoding=\"");
            upper(p.encoding);
            out.append('"');
            if (p.standalone >= 0) out.append(p.standalone > 0 ? " standalone=\"yes\"" : " standalone=\"no\"");
            out.append("?>");
            if (p.indent) out.append('\n');
        }
        boolean firstElement = true, wsBefore = true;
        for (int i = 0; i < items.size(); i++)
        {
            if (items.get(i) instanceof String t)
            {
                if (!wsOnly(t)) wsBefore = false;
                escaped(t, p.method == HTML ? ESC_HTML_TEXT : ESC_TEXT);
                continue;
            }
            XmlNode n = (XmlNode)items.get(i);
            if (i > 0 && p.indent && items.get(i - 1) instanceof XmlNode) out.append('\n');
            if (isElement(n) && firstElement)
            {
                firstElement = false;
                if (html5Doctype(n, wsBefore))
                {
                    out.append("<!DOCTYPE ").append(p.method == HTML ? "html" : XmlDomApi.nodeName(n)).append('>');
                    if (p.indent) out.append('\n');
                }
                else if (p.doctypeSystem != null || (p.method == HTML && p.doctypePublic != null))
                {
                    doctype(n);
                    if (p.indent) out.append('\n');
                }
            }
            node(n, p.indent, 0, false, false);
        }
    }
}
