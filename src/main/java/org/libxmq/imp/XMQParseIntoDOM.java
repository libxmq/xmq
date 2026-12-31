/* libxmq - Copyright (C) 2025-2026 Fredrik Öhrström (spdx: MIT)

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

package org.libxmq.imp;

import java.util.ArrayList;
import java.util.List;

import org.libxmq.ParseErrorCode;
import org.libxmq.ParseException;
import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlComment;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDtd;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlEntityRef;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.XMQNodeType;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlPI;
import org.libxmq.imp.xml.XmlParseException;
import org.libxmq.imp.xml.XmlParser;
import org.libxmq.imp.xml.XmlText;
import org.libxmq.imp.xml.XmlTrim;

/**
 * Parses xmq into the xmq DOM. This is a port of the parse callbacks in the
 * C version (xmq.c: create_node, do_quote, do_entity, do_attr_key ...), so
 * the resulting DOM is identical to the libxml2 DOM built by the C version.
 */
public class XMQParseIntoDOM extends XMQParser
{
    /**
     * Creates the parser with no source buffer.
     */
    public XMQParseIntoDOM()
    {
        super();
    }

    XmlDocument doc_ = new XmlDocument();
    List<XmlNode> element_stack_ = new ArrayList<>(); // Top is the current parent.
    XmlNode element_last_; // The last created node.
    boolean parsing_doctype_; // True when parsing a doctype.
    boolean doctype_found_; // True after a doctype has been parsed.
    boolean parsing_pi_; // True when parsing a processing instruction, pi.
    String pi_name_; // Name of the pi node just started.
    boolean no_trim_quotes_; // No trimming of quotes, used when reading json strings.
    boolean merge_text_ = true; // Merge adjacent text nodes, unless --no-merge.
    String element_namespace_; // The namespace prefix found before the element name.
    String attribute_namespace_; // The namespace prefix found before the attribute key.
    boolean declaring_xmlns_; // True when the next attribute value is a namespace uri.
    XmlNs declaring_xmlns_namespace_; // The namespace whose href is set by the next value.
    boolean root_created_; // The first element, or the implicit root, is the root of the document.
    StringBuilder compound_text_; // Collects the compound value of a pi or a doctype, eg ?a = ( 'x' &#10; ).
    XmlNode add_pre_node_before_; // Insert the next comment/doctype before this node (json).
    XmlNode add_post_node_after_; // Insert the next comment after this node (json).

    /**
     * Returns the parsed document.
     * @return The parsed document.
     */
    public XmlDocument doc()
    {
        return doc_;
    }

    /**
     * Use an existing document to parse into.
     * @param doc The document.
     * @return This parser.
     */
    public XMQParseIntoDOM setDoc(XmlDocument doc)
    {
        doc_ = doc;
        return this;
    }

    /**
     * Set the implicit root element name. If the first element in the xmq
     * source has a different name, then the implicit root is created
     * to contain all the content.
     * @param name The root element name, or null.
     * @return This parser.
     */
    public XMQParseIntoDOM setImplicitRoot(String name)
    {
        implicit_root_ = (name == null || name.isEmpty()) ? null : name;
        return this;
    }

    /**
     * Control whether adjacent text nodes should be merged (the default)
     * or kept separate, like the --no-merge option.
     * @param merge True to merge.
     * @return This parser.
     */
    public XMQParseIntoDOM setMergeText(boolean merge)
    {
        merge_text_ = merge;
        return this;
    }

    /**
     * Do not trim the incidental indentation of quotes, used when the
     * quotes were generated from json strings.
     * @param no_trim True to keep quotes as is.
     * @return This parser.
     */
    public XMQParseIntoDOM setNoTrimQuotes(boolean no_trim)
    {
        no_trim_quotes_ = no_trim;
        return this;
    }

    @Override
    void setup()
    {
        element_stack_.clear();
        element_stack_.add(doc_);
        element_last_ = null;
        root_created_ = false;
        compound_text_ = null;
    }

    /** The node that gets the new children: the top of the element stack, or the document (or its
        implicit root) when the top is not a node, eg in the body of a processing instruction ?a { b }. */
    XmlNode top()
    {
        XmlNode n = element_stack_.get(element_stack_.size() - 1);
        return n != null ? n : element_stack_.get(0);
    }

    /** Remember the line of a new node. A text that was merged into the text before it keeps its line. */
    static void set_line(XmlNode n, int line)
    {
        if (n != null && n.line() == 0) n.setLine(line);
    }

    /**
     * Mirrors C create_root. Create the root of the document, if there is none, before its first
     * content is added. This is first itself, or with an implicit root a new element, unless first
     * has this name. The content is an element, or a quote or an entity for which first is null.
     * A comment, a pi or a doctype before it stays outside of the implicit root.
     */
    void create_root(XmlElement first, int line)
    {
        if (root_created_) return;
        XmlElement root = first;
        if (implicit_root_ != null && (first == null || !first.name().equals(implicit_root_)))
        {
            root = new XmlElement(implicit_root_);
            set_line(root, line);
            // From now on it gets the nodes that would be added to the document.
            element_stack_.set(0, root);
        }
        if (root == null) return;
        doc_.setRootElement(root);
        root_created_ = true;
    }

    /** The default namespace of an element without prefix that is added to parent, or null. */
    static XmlNs default_namespace(XmlNode parent)
    {
        // An ancestor without prefix is itself in the default namespace, so normally the parent decides.
        for (XmlNode n = parent; n instanceof XmlElement e; n = n.parent())
        {
            if (e.ns() == null || e.ns().prefix() == null) return e.ns();
            for (XmlNs ns : e.nsDefs())
            {
                // xmlns='' ends the default namespace.
                if (ns.prefix() == null) return ns.uri() != null && !ns.uri().isEmpty() ? ns : null;
            }
        }
        return null;
    }

    /** Declare the prefix of ns, which belongs to an ancestor, again on the element. The element
        and its attributes so far, that use the prefix, get the new declaration. */
    static XmlNs redeclare_namespace(XmlElement element, XmlNs ns)
    {
        XmlNs own = element.declareNs(ns.prefix(), null);
        if (element.ns() == ns) element.setNs(own);
        for (XmlAttr a : element.attributes())
        {
            if (a.ns() == ns) a.setNs(own);
        }
        return own;
    }

    /** The node that gets a comment or a doctype from json before it: the root found in json,
        or the implicit root when this is the parent of it. */
    XmlNode pre_node()
    {
        XmlNode parent = add_pre_node_before_.parent();
        return parent != null && parent == doc_.rootElement() ? parent : add_pre_node_before_;
    }

    /** Create the processing instruction whose name was found before the content. */
    void finish_pi(int line, String content)
    {
        XmlPI pi = new XmlPI(pi_name_, potentially_add_leading_ending_space(content));
        set_line(pi, line);
        top().addChild(pi);
        parsing_pi_ = false;
        pi_name_ = null;
    }

    /** Parse the content of the doctype with the xml parser and add it to the document. */
    void finish_doctype(String content)
    {
        String buf = "<!DOCTYPE " + content + "><foo></foo>";
        XmlDtd dtd = null;
        try
        {
            // Like C parse_doctype_raw, the messages name the source of the xmq.
            XmlDocument d = XmlParser.parse(buf, source_, 0);
            dtd = d.intSubset();
        }
        catch (XmlParseException e)
        {
            System.err.print(e.getMessage());
        }
        if (dtd == null)
        {
            throw error_here(ParseErrorCode.XMQ_ERROR_BAD_DOCTYPE);
        }
        dtd.unlink();
        // Insert the doctype before the root found in json, or else last in the document.
        if (add_pre_node_before_ != null) pre_node().addPrevSibling(dtd);
        else doc_.appendRaw(dtd);
        doc_.setIntSubsetRef(dtd);
        parsing_doctype_ = false;
        doctype_found_ = true;
    }

    void push(XmlNode n)
    {
        element_stack_.add(n);
    }

    XmlNode pop()
    {
        return element_stack_.remove(element_stack_.size() - 1);
    }

    /** The equivalent of xmq_un_quote(start, stop, true, true) on a quote token. */
    String un_quote(int start, int stop)
    {
        if (no_trim_quotes_)
        {
            return buffer_.substring(start, stop);
        }
        return XmqTrim.unQuote(buffer_, start, stop, true, true);
    }

    /** Add a text node, merging with a previous text node unless --no-merge. */
    XmlNode add_text(XmlNode parent, String content)
    {
        XmlText t = new XmlText(content);
        if (merge_text_)
        {
            return parent.addChild(t);
        }
        return parent.appendRaw(t);
    }

    static String potentially_add_leading_ending_space(String s)
    {
        if (s.isEmpty()) return s;
        boolean prefix = s.charAt(0) == '\'';
        boolean postfix = s.charAt(s.length() - 1) == '\'';
        if (!prefix && !postfix) return s;
        return (prefix ? " " : "") + s + (postfix ? " " : "");
    }

    void create_node(int line, int start, int stop)
    {
        String name = buffer_.substring(start, stop);

        if (name.equals("!DOCTYPE"))
        {
            parsing_doctype_ = true;
            return;
        }
        if (!name.isEmpty() && name.charAt(0) == '?')
        {
            parsing_pi_ = true;
            pi_name_ = name.substring(1);
            return;
        }

        XmlElement new_node = new XmlElement(name);
        set_line(new_node, line);
        create_root(new_node, line);
        XmlNode parent = top();
        if (new_node.parent() == null) parent.addChild(new_node);

        if (element_namespace_ != null)
        {
            // Have a namespace before the element name, eg abc:work
            XmlNs ns = new_node.searchNs(element_namespace_);
            if (ns == null)
            {
                // The namespace does not yet exist. Lets hope it will be declared
                // inside the attributes of this node. Use a temporary href for now.
                ns = new_node.declareNs(element_namespace_, null);
            }
            new_node.setNs(ns);
            element_namespace_ = null;
        }
        else
        {
            new_node.setNs(default_namespace(parent));
        }
        element_last_ = new_node;
    }

    // Find a namespace declared on node or its ancestors, also finding the
    // not yet completed declarations without uri.
    static XmlNs find_ns(XmlNode node, String prefix)
    {
        for (XmlNode cur = node; cur != null; cur = cur.parent())
        {
            if (cur instanceof XmlElement e)
            {
                for (XmlNs ns : e.nsDefs())
                {
                    if (java.util.Objects.equals(prefix, ns.prefix())) return ns;
                }
            }
        }
        return null;
    }

    protected void do_whitespace(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
    }

    // Add to the line of the node and of all the nodes inside it: the xml parser counted
    // from the start of the embedded xml fragment.
    static void add_to_lines(XmlNode node, int add)
    {
        XmlNode i = node;
        while (i != null)
        {
            if (i.line() > 0) i.setLine(i.line() + add);
            XmlNode next = i.firstChild();
            while (next == null && i != node)
            {
                next = i.next();
                if (next == null) i = i.parent();
            }
            i = next;
        }
    }

    /**
     * Parse a whole xml document and keep all its whitespace, like --trim=none.
     * @param content The content.
     * @return The document, or null when it is not xml, or not well formed.
     */
    public static XmlDocument parseXmlWithBlanks(String content)
    {
        if (!Main.detect_content_type(content).equals("xml")) return null;
        try
        {
            XmlDocument doc = XmlParser.parse(content, null, XmlParser.NOCDATA);
            XmlTrim.fixupCommentsAfterReadin(doc);
            doc.setUrl(null);
            return doc;
        }
        catch (XmlParseException e)
        {
            return null;
        }
    }

    // Parse the embedded xml fragment and add its element to the current element.
    @Override
    void do_embedded_xml(int start, int stop)
    {
        XmlDocument fdoc;
        try
        {
            fdoc = XmlParser.parse(buffer_.substring(start, stop), source_, XmlParser.NOCDATA | XmlParser.NOBLANKS);
        }
        catch (XmlParseException e)
        {
            fdoc = null;
        }
        XmlElement node = fdoc == null ? null : fdoc.rootElement();
        if (node == null)
        {
            throw error_here(ParseErrorCode.XMQ_ERROR_PARSING_XML);
        }
        // The comments and processing instructions before the root element are added
        // before it, like an xmq comment (they also become element_last_), as reading an
        // xml file keeps them. The xml declaration and the doctype are dropped.
        XmlNode k = fdoc.firstChild();
        while (k != null && k != node)
        {
            XmlNode next = k.next();
            if (k.type() == XMQNodeType.COMMENT || k.type() == XMQNodeType.PI)
            {
                k.unlink();
                add_to_lines(k, line_ - 1);
                top().addChild(k);
                element_last_ = k;
            }
            k = next;
        }
        node.unlink();
        add_to_lines(node, line_ - 1);
        create_root(node, line_);
        if (node.parent() == null) top().addChild(node);
        element_last_ = node;
    }

    protected void do_quote(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        create_root(null, start_line);
        element_last_ = add_text(top(), un_quote(start, stop));
        set_line(element_last_, start_line);
    }

    protected void do_element_value_quote(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        String trimmed = un_quote(start, stop);
        if (parsing_pi_)
        {
            finish_pi(start_line, trimmed);
        }
        else if (parsing_doctype_)
        {
            finish_doctype(trimmed);
        }
        else
        {
            set_line(add_text(element_last_, trimmed), start_line);
        }
    }

    protected void do_element_value_compound_quote(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        if (compound_text_ != null)
        {
            compound_text_.append(un_quote(start, stop));
            return;
        }
        element_last_ = add_text(top(), un_quote(start, stop));
        set_line(element_last_, start_line);
    }

    protected void do_attr_value_quote(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        String trimmed = un_quote(start, stop);
        if (declaring_xmlns_)
        {
            if (declaring_xmlns_namespace_ != null)
            {
                update_namespace_href(declaring_xmlns_namespace_, trimmed);
            }
            declaring_xmlns_ = false;
            declaring_xmlns_namespace_ = null;
            return;
        }
        set_line(add_text(element_last_, trimmed), start_line);
    }

    protected void do_attr_value_compound_quote(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        element_last_ = add_text(top(), un_quote(start, stop));
        set_line(element_last_, start_line);
    }

    /**
     * C strtol(s + start, NULL, base) for base 10 or 16: an optional sign, for base 16 an
     * optional 0x, the digits as far as they go, 0 if there are none. A value that does not
     * fit a long is Long.MAX_VALUE (or MIN_VALUE).
     */
    static long c_strtol(String s, int start, int base)
    {
        int i = start;
        boolean neg = false;
        if (i < s.length() && (s.charAt(i) == '-' || s.charAt(i) == '+'))
        {
            neg = s.charAt(i) == '-';
            i++;
        }
        if (base == 16 && i + 2 < s.length() && s.charAt(i) == '0' && (s.charAt(i + 1) == 'x' || s.charAt(i + 1) == 'X')
            && Character.digit(s.charAt(i + 2), 16) >= 0 && s.charAt(i + 2) < 128) i += 2;
        java.math.BigInteger v = java.math.BigInteger.ZERO;
        java.math.BigInteger max = java.math.BigInteger.valueOf(Long.MAX_VALUE);
        boolean any = false;
        while (i < s.length() && s.charAt(i) < 128 && Character.digit(s.charAt(i), base) >= 0)
        {
            v = v.multiply(java.math.BigInteger.valueOf(base)).add(java.math.BigInteger.valueOf(Character.digit(s.charAt(i), base)));
            if (v.compareTo(max) > 0) v = max.add(java.math.BigInteger.ONE);
            any = true;
            i++;
        }
        if (!any) return 0;
        if (neg) v = v.negate();
        if (v.compareTo(max) > 0) return Long.MAX_VALUE;
        if (v.compareTo(java.math.BigInteger.valueOf(Long.MIN_VALUE)) < 0) return Long.MIN_VALUE;
        return v.longValue();
    }

    /** The character of a character entity, eg &#10; or &#xa;, or null for another entity. */
    String char_entity(int start, int stop)
    {
        String tmp = buffer_.substring(start, stop);
        if (tmp.length() < 2 || tmp.charAt(1) != '#') return null;
        // The number is read like C strtol: the leading digits, 0 if there are none, eg &#; or &#10a;.
        boolean hex = tmp.length() > 2 && tmp.charAt(2) == 'x';
        long uc = c_strtol(tmp, hex ? 3 : 2, hex ? 16 : 10);
        // Reject character entities outside the valid Unicode range, ie #2000000.
        if (uc < 0 || uc > 0x10ffff)
        {
            throw error_here(ParseErrorCode.XMQ_ERROR_INVALID_CHAR);
        }
        // The character 0 ends the C string: an empty text.
        return uc == 0 ? "" : new String(Character.toChars((int)uc));
    }

    /** The text of an entity in a pi, which cannot have entities: a character or the entity as written. */
    String entity_text(int start, int stop)
    {
        String ch = char_entity(start, stop);
        return ch != null ? ch : buffer_.substring(start, stop);
    }

    XmlNode create_entity(int line, int start, int stop, XmlNode parent)
    {
        // There is no node for the value, eg the value of a processing instruction
        // attribute ?a(b=&x;), the value is dropped.
        if (parent == null) return null;
        XmlNode n;
        String ch = char_entity(start, stop);
        if (ch != null && merge_text_)
        {
            n = parent.addChild(new XmlText(ch));
        }
        else
        {
            // Named references are kept as is, and character entities that should not be merged
            // with the surrounding text. Like xmlNewReference, drop the & and a trailing ; if
            // present (&ff needs no ; and a lone & gives an empty name).
            String name = buffer_.substring(start + 1, stop);
            if (name.endsWith(";")) name = name.substring(0, name.length() - 1);
            n = parent.appendRaw(new XmlEntityRef(name));
        }
        set_line(n, line);
        return n;
    }

    protected void do_entity(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        create_root(null, start_line);
        element_last_ = create_entity(start_line, start, stop, top());
    }

    protected void do_element_value_entity(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        // A pi has only text, the content of ?a=&amp; is the text of the entity.
        if (parsing_pi_)
        {
            finish_pi(start_line, entity_text(start, stop));
            return;
        }
        create_entity(start_line, start, stop, element_last_);
    }

    protected void do_element_value_compound_entity(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        if (compound_text_ != null)
        {
            compound_text_.append(entity_text(start, stop));
            return;
        }
        element_last_ = create_entity(start_line, start, stop, top());
    }

    protected void do_attr_value_entity(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        create_entity(start_line, start, stop, element_last_);
    }

    protected void do_attr_value_compound_entity(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        element_last_ = create_entity(start_line, start, stop, top());
    }

    protected void do_comment(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        String trimmed = no_trim_quotes_ ? buffer_.substring(start, stop) : xmq_un_comment(start, stop);
        XmlComment c = new XmlComment(trimmed);
        set_line(c, start_line);
        if (add_pre_node_before_ != null) pre_node().addPrevSibling(c);
        else if (add_post_node_after_ != null) add_post_node_after_.addNextSibling(c);
        else top().appendRaw(c);
        element_last_ = c;
    }

    protected void do_comment_continuation(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        // We have ///* alfa *///* beta *///* gamma *///
        // and this function is invoked with "* beta *///"
        int k = stop - 1;
        int n = 0;
        while (k > start && buffer_.charAt(k) == '/')
        {
            n++;
            k--;
        }
        String trimmed = xmq_un_comment(start - n, stop);
        XmlNode last = element_last_;
        if (last != null)
        {
            String old = last.content() == null ? "" : last.content();
            last.setContent(old + "\n" + trimmed);
        }
    }

    protected void do_element_key(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        create_node(start_line, start, stop);
    }

    protected void do_element_name(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        create_node(start_line, start, stop);
    }

    protected void do_element_ns(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        element_namespace_ = buffer_.substring(start, stop);
    }

    protected void do_colon(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
    }

    protected void do_apar_left(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        push(element_last_);
    }

    /**
     * Mirrors C end_valueless_ns_declaration: a namespace declaration without a value, eg
     * xmlns:abc without = uri, declares nothing. It ends at the next attribute (or the closing
     * parenthesis), so that the value of the next attribute is not taken as its uri.
     */
    void end_valueless_ns_declaration()
    {
        if (declaring_xmlns_)
        {
            declaring_xmlns_ = false;
            declaring_xmlns_namespace_ = null;
        }
    }

    protected void do_apar_right(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        end_valueless_ns_declaration();
        element_last_ = pop();
    }

    protected void do_cpar_left(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        // A pi and a doctype have no node yet, their parts are collected as text.
        if (parsing_pi_ || parsing_doctype_) compound_text_ = new StringBuilder();
        push(element_last_);
    }

    protected void do_cpar_right(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        element_last_ = pop();
        if (compound_text_ != null)
        {
            String text = compound_text_.toString();
            compound_text_ = null;
            if (parsing_pi_) finish_pi(start_line, text);
            else finish_doctype(text);
        }
    }

    protected void do_brace_left(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        push(element_last_);
        // The document is at the bottom of the stack, then one entry per nesting level.
        if (element_stack_.size() > MAX_NESTING_DEPTH + 1)
        {
            error_nr_ = ParseErrorCode.XMQ_ERROR_TOO_DEEP;
            // The yaml parser simulates the brace, then the position is not in buffer_.
            String text = buffer_.length() == buffer_len_ ? buffer_.substring(line_start_, findNL(i_, 20)) : "";
            throw new XMQRuntimeException(new ParseException(error_nr_, text, line_, col_, source_));
        }
    }

    protected void do_brace_right(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        element_last_ = pop();
    }

    protected void do_equals(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
    }

    protected void do_equals_done(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
    }

    void update_namespace_href(XmlNs ns, String href)
    {
        XmlNode n = top();
        if (n instanceof XmlElement e && ns.prefix() != null && find_ns(e.parent(), ns.prefix()) == ns)
        {
            ns = redeclare_namespace(e, ns);
        }
        ns.setUri(href);
        if (href.isEmpty() && ns.prefix() == null && n instanceof XmlElement e && e.ns() == ns)
        {
            // xmlns='' removes the default namespace of the element (not a prefixed one).
            e.setNs(null);
        }
    }

    protected void do_attr_value_text(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        if (declaring_xmlns_)
        {
            if (declaring_xmlns_namespace_ != null)
            {
                update_namespace_href(declaring_xmlns_namespace_, buffer_.substring(start, stop));
            }
            declaring_xmlns_ = false;
            declaring_xmlns_namespace_ = null;
            return;
        }
        set_line(add_text(element_last_, buffer_.substring(start, stop)), start_line);
    }

    protected void do_element_value_text(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        String text = buffer_.substring(start, stop);
        if (parsing_pi_)
        {
            finish_pi(start_line, text);
        }
        else if (parsing_doctype_)
        {
            XmlDtd dtd = new XmlDtd(text, null, null);
            doc_.appendRaw(dtd);
            doc_.setIntSubsetRef(dtd);
            parsing_doctype_ = false;
            doctype_found_ = true;
        }
        else
        {
            set_line(add_text(element_last_, text), start_line);
        }
    }

    protected void do_ns_declaration(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        end_valueless_ns_declaration();
        // We found a namespace declaration attribute. It is either a default
        // declaration xmlns=... or xmlns:prefix=... We can see the difference
        // since stop_suffix is either stop (xmlns=) or after stop (xmlns:foo=).
        XmlNode n = top();
        if (!(n instanceof XmlElement element))
        {
            // There is no element node, eg a processing instruction element.
            declaring_xmlns_ = true;
            declaring_xmlns_namespace_ = null;
            return;
        }
        XmlNs ns;
        if (stop == stop_suffix)
        {
            // A default namespace, eg: xmlns=uri
            ns = null;
            for (XmlNs d : element.nsDefs())
            {
                if (d.prefix() == null)
                {
                    ns = d;
                    break;
                }
            }
            if (ns == null) ns = element.declareNs(null, null);
            // An element without prefix has the inherited default namespace (or none),
            // the default namespace declared on the element itself replaces it.
            if (element.ns() == null || element.ns().prefix() == null)
            {
                element.setNs(ns);
            }
        }
        else
        {
            // A namespace with a prefix: xmlns:prefix=uri
            // If an ancestor declares the prefix, then it is declared again on this element
            // when the uri is found, see update_namespace_href.
            String name = buffer_.substring(stop + 1, stop_suffix);
            ns = find_ns(element, name);
            if (ns == null && name.equals("xml")) ns = XmlElement.XML_NS;
            if (ns == null)
            {
                ns = element.declareNs(name, null);
            }
        }
        declaring_xmlns_ = true;
        declaring_xmlns_namespace_ = ns;
    }

    protected void do_attr_key(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        end_valueless_ns_declaration();
        String key = buffer_.substring(start, stop);
        XmlNode parent = top();
        if (!(parent instanceof XmlElement element))
        {
            // There is no element node, eg a processing instruction with
            // attributes. The attribute is created but not attached.
            element_last_ = new XmlAttr(key, null);
            attribute_namespace_ = null;
            return;
        }
        XmlAttr attr = new XmlAttr(key, null);
        if (attribute_namespace_ != null)
        {
            XmlNs ns = find_ns(element, attribute_namespace_);
            if (ns == null && attribute_namespace_.equals("xml")) ns = XmlElement.XML_NS;
            if (ns == null)
            {
                // The namespace does not yet exist. Lets hope it will be declared
                // inside the attributes of this node. Use a temporary href for now.
                ns = element.declareNs(attribute_namespace_, null);
            }
            attr.setNs(ns);
            attribute_namespace_ = null;
        }
        element.addAttribute(attr);
        element_last_ = attr;
    }

    protected void do_ns_colon(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
    }

    protected void do_attr_ns(int start_line, int start_col, int start, int stop, int stop_suffix)
    {
        if (!declaring_xmlns_)
        {
            // Normal attribute namespace found before the attribute key, eg x:alfa=123
            attribute_namespace_ = buffer_.substring(start, stop);
        }
    }
}
