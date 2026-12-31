/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.util.ArrayList;

import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31.Ctx;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Focus;
import org.libxmq.imp.xml.xpath31.XPath31.Host;
import org.libxmq.imp.xml.xpath31.XPath31.Item;
import org.libxmq.imp.xml.xpath31.XPath31.KeyTable;
import org.libxmq.imp.xml.xpath31.XPath31.MapEntry;
import org.libxmq.imp.xml.xpath31.XPath31.QName;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31.Settings;
import org.libxmq.imp.xml.xpath31.XPath31.Static;
import org.libxmq.imp.xml.xpath31.XPath31.XMap;
import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;

/**
 * The interface of the XPath 3.1 evaluator for a host, eg XSLT 3.0: the evaluation of compiled
 * expressions in a context that lives as long as the host wants, and the values that the host makes
 * and looks into. A port of the parts "The arenas of an evaluation", "The context" and "The values of
 * the host" of xml_xpath31.c, the patterns are in {@link XPath31Pattern}.
 *
 * <p>The scopes of C (xp3_scope_enter, xp3_value_keep, xp3_value_outer, xp3_ctx_alloc...) and the
 * ownership of the nodes (xp3_ctx_on_free, xp3_ctx_release_document) are left out, the garbage
 * collector does it. So is the test of the stack (xp3_ctx_has_stack): a stack that is used up is the
 * error XPDY0130. A value (Xp3Value) is a {@link Seq}, it is never changed after it is made. The
 * errors are thrown as {@link XPath31Error}.
 */
public final class XPath31Host
{
    private XPath31Host()
    {
    }

    // An evaluation ////////////////////////////////////////////////////////////////////////

    /** The fields of the context that an evaluation changes (Xp3Entry), to put them back after it. */
    static final class Entry
    {
        private final Ctx c;
        private final Static st;
        private final Host host;
        private final XPath31Collation collation;
        private final int depth;
        private final Seq[] vars, closure;
        private final XmlNode contextDoc;

        /** Start an evaluation with the static context st, null for an empty one. */
        // xp3_enter
        Entry(Ctx c, Static st)
        {
            this.c = c;
            this.st = c.st;
            host = c.host;
            collation = c.collation;
            depth = c.depth;
            vars = c.vars;
            closure = c.closure;
            contextDoc = c.contextDoc;
            c.st = st != null ? st : new Static();
            c.collation = c.st.defaultCollation;
            c.closure = null;
        }

        /** End an evaluation, also after an error. */
        // xp3_leave
        void leave()
        {
            c.st = st;
            c.host = host;
            c.collation = collation;
            c.depth = depth;
            c.vars = vars;
            c.closure = closure;
            c.contextDoc = contextDoc;
        }
    }

    /** The error when the stack of the thread is smaller than what the limit of the nesting needs. */
    static XPath31Error noStack()
    {
        throw XPath31.raise("XPDY0130", "the evaluation nests too deeply");
    }

    // The context ///////////////////////////////////////////////////////////////////////////

    /** A context for the evaluation of expressions, the host may be null. */
    // xp3_ctx_new
    public static Ctx newContext(Settings settings, Host host)
    {
        Ctx c = new Ctx();
        setUp(c, settings != null ? settings : new Settings(), host);
        return c;
    }

    /** The permissions of the settings of the context, null for all. */
    // xp3_ctx_permissions
    public static org.libxmq.imp.xml.FilePermissions permissions(Ctx c)
    {
        return c.settings.permissions;
    }

    // xp3_ctx_new
    static void setUp(Ctx c, Settings settings, Host host)
    {
        c.host = host;
        c.settings = settings;
        c.randomSeed = settings.randomSeed;
        XPath31.initClock(c, settings);
    }

    /** Whether the host function being called was called through a function item, the context item is
        then the one where the item was made. */
    // xp3_ctx_dynamic_call
    public static boolean dynamicCall(Ctx c)
    {
        return c.dynamicCall;
    }

    /** Whether the host function being called was called in the body of an inline function. */
    // xp3_ctx_in_inline_function
    public static boolean inInlineFunction(Ctx c)
    {
        return c.closure != null;
    }

    /** The document that new nodes without a parent are made in. */
    // xp3_ctx_dom
    public static XmlDocument dom(Ctx c)
    {
        if (c.constructed == null) c.constructed = XmlDomApi.domNew();
        return c.constructed;
    }

    /** Number the tree of the new node without a parent, it comes after those made before it. */
    // xp3_ctx_own
    public static void own(Ctx c, XmlNode root)
    {
        XPath31.numberTree(c, root);
    }

    // xp3_ctx_own_document
    public static void ownDocument(Ctx c, XmlDocument dom)
    {
        XPath31.numberTree(c, XmlDomApi.domDocument(dom));
    }

    /** The nodes made in c come after those of the other context in document order, and they get other
        ids of fn:generate-id. */
    // xp3_ctx_number_after
    public static void numberAfter(Ctx c, Ctx other)
    {
        if (other != null) c.numTrees = other.numTrees;
    }

    /** The document node that fn:doc gives for the URI. */
    // xp3_ctx_document
    public static XmlNode document(Ctx c, String href, String baseUri)
    {
        Static st = new Static();
        st.baseUri = baseUri;
        Entry en = new Entry(c, st);
        try
        {
            return XPath31.doc(c, href);
        }
        finally
        {
            en.leave();
        }
    }

    /** Whether fn:doc or document has read the document of the absolute URI. */
    // xp3_ctx_has_read
    public static boolean hasRead(Ctx c, String uri)
    {
        for (XPath31.Document d : c.loaded) if (XPath31.sameFile(d.uri, uri)) return true;
        return false;
    }

    /** The compiled regular expression. Throws FORX0001 for the flags or FORX0002 for the pattern. */
    // xp3_ctx_regex
    public static XPath31Regex regex(Ctx c, String pattern, String flags)
    {
        return XPath31.regex(c, pattern, flags);
    }

    /** The first match in s at or after start, null when there is none: the start and the end of group k are
        the numbers 2 * k and 2 * k + 1, group 0 is the match, -1 for a group that did not take part. */
    // xp3_regex_search
    public static int[] regexSearch(XPath31Regex re, String s, int start)
    {
        return XPath31.regexNext(re, s, start);
    }

    /** The base URI of a node, null for none. */
    // xp3_ctx_base_uri
    public static String baseUri(Ctx c, XmlNode n)
    {
        Entry en = new Entry(c, null);
        try
        {
            return XPath31.nodeBaseUri(c, n);
        }
        finally
        {
            en.leave();
        }
    }

    /** Check an output:serialization-parameters element, throws when it is not valid. */
    // xp3_ctx_check_parameters
    public static void checkParameters(Ctx c, XmlNode element)
    {
        Entry en = new Entry(c, null);
        try
        {
            if (!XmlDomApi.nodeName(element).equals("serialization-parameters") || !XPath31.OUTPUT_NS.equals(XmlDomApi.nodeNsUri(element)))
            {
                throw XPath31.raise("SEPM0017", "the element " + XmlDomApi.nodeName(element) + " is not output:serialization-parameters");
            }
            XPath31.serParamsFromElement(c, new XPath31.SerOptions(), element);
        }
        finally
        {
            en.leave();
        }
    }

    // Compiled expressions ///////////////////////////////////////////////////////////////////

    /** The focus of the item with a position of 1, or without a context item when it is null. */
    public static Focus focus(Item it)
    {
        return it != null ? new Focus(it, 1, 1) : null;
    }

    // xp3_eval_expr
    private static Seq evalExpr(Ctx c, Expr e, Focus context)
    {
        c.vars = new Seq[e.numSlots];
        Focus f = context != null ? context : new Focus(null, 0, 0);
        c.contextDoc = f.item != null && f.item.t == XPath31.NODE ? documentOf(f.item.n) : null;
        return XPath31.eval(c, e.ast, f);
    }

    /** The document node at the root of the tree of n, null when the root is another node. */
    static XmlNode documentOf(XmlNode n)
    {
        XmlNode root = XPath31.root(n);
        return XmlDomApi.nodeKind(root) == XmlDomApi.DOCUMENT ? root : null;
    }

    /** Evaluate the expression, the context may be null. */
    // xp3_run
    public static Seq run(Ctx c, Expr e, Focus context)
    {
        if (e.ast.kind == XPath31.XA_HOST_VAR && c.host != null) return c.host.variable(e.ast.slot);
        Entry en = new Entry(c, e.st);
        try
        {
            return evalExpr(c, e, context);
        }
        catch (StackOverflowError s)
        {
            throw noStack();
        }
        finally
        {
            en.leave();
        }
    }

    /** Evaluate the effective boolean value of the expression. */
    // xp3_run_boolean
    public static boolean runBoolean(Ctx c, Expr e, Focus context)
    {
        Entry en = new Entry(c, e.st);
        try
        {
            return XPath31.ebv(evalExpr(c, e, context));
        }
        catch (StackOverflowError s)
        {
            throw noStack();
        }
        finally
        {
            en.leave();
        }
    }

    // The values of the host ////////////////////////////////////////////////////////////////

    /** Convert the value to the type with the function conversion rules. Throws XPTY0004 for a value
        that does not match, the message begins with "the " and what. */
    // xp3_value_convert
    public static Seq convert(Ctx c, Seq v, Expr type, String what)
    {
        Entry en = new Entry(c, type.st);
        try
        {
            return XPath31.coerce(c, v, type.type, what);
        }
        finally
        {
            en.leave();
        }
    }

    /** Whether the value matches the type as it is, without a conversion. */
    // xp3_value_instance
    public static boolean isInstance(Ctx c, Seq v, Expr type)
    {
        Entry en = new Entry(c, type.st);
        try
        {
            return XPath31.seqMatches(c, type.type, v);
        }
        catch (XPath31Error e)
        {
            return false;
        }
        finally
        {
            en.leave();
        }
    }

    /** The nodes in document order without duplicates. */
    // xp3_value_in_order
    public static Seq inOrder(Seq v)
    {
        Seq s = new Seq(new ArrayList<>(v.it));
        XPath31.sortNodes(s);
        return s;
    }

    /** The atomized value. */
    // xp3_value_atomize
    public static Seq atomize(Seq v)
    {
        return XPath31.atomize(v);
    }

    /** The value with the members of the arrays instead of the arrays. */
    // xp3_value_flatten
    public static Seq flatten(Seq v)
    {
        Seq flat = new Seq();
        XPath31.flatten(v, flat);
        return flat;
    }

    // Xp3SortKind
    /** The atomic values as they are, untyped as a string. */
    public static final int SORT_ANY = 0;
    public static final int SORT_TEXT = 1;
    public static final int SORT_NUMBER = 2;

    /** A sort key (Xp3SortKey). */
    public static final class SortKey
    {
        public int kind;
        public boolean descending;
        /** An absolute URI, null for the codepoint collation. */
        public String collation;
    }

    /** The key as it is compared: text, a number, or an atomic value of any type. */
    // xp3_sort_key
    private static Seq sortKey(Ctx c, Seq v, SortKey key)
    {
        Seq s = XPath31.atomize(v);
        if (s.n() > 1) throw XPath31.raise("XTTE1020", "a sort key has " + s.n() + " items");
        if (s.n() == 0 || key.kind == SORT_ANY) return s;
        if (key.kind == SORT_TEXT) return XPath31.seq1(XPath31.stringItem(XPath31.STRING, XPath31.toString(s.get(0))));
        // A text that is not a number is NaN.
        Item[] r = new Item[1];
        if (XPath31.castAtomic(c.st, s.get(0), XPath31.DOUBLE, r) != null) r[0] = XPath31.doubleItem(XPath31.DOUBLE, Double.NaN);
        return XPath31.seq1(r[0]);
    }

    /** Compare the keys of number a and b, one by one until they differ. */
    // xp3_compare_keys
    private static int compareKeys(Ctx c, SortKey[] keys, XPath31Collation[] collations, Seq[] s, int a, int b)
    {
        int r = 0;
        for (int k = 0; k < keys.length && r == 0; k++)
        {
            c.collation = collations[k];
            r = XPath31.sortCompare(c, s[a * keys.length + k], s[b * keys.length + k]);
            if (keys[k].descending) r = -r;
        }
        return r;
    }

    /** The stable order of n things by their keys, values[i * keys.length + k] is key k of number i. A
        key of more than one item is the error XTTE1020. When same is not null, same[i] is set to
        whether number order[i] has the same keys as number order[i - 1]. */
    // xp3_sort_values
    public static int[] sortValues(Ctx c, SortKey[] keys, Seq[] values, int n, boolean[] same)
    {
        Entry en = new Entry(c, null);
        try
        {
            XPath31Collation[] collations = new XPath31Collation[keys.length];
            for (int k = 0; k < keys.length; k++) collations[k] = keys[k].collation != null ? XPath31.findCollation(c.st, keys[k].collation) : null;
            Seq[] s = new Seq[n * keys.length];
            for (int i = 0; i < s.length; i++) s[i] = sortKey(c, values[i], keys[i % keys.length]);
            int[] from = new int[n], to = new int[n];
            for (int i = 0; i < n; i++) from[i] = i;
            // A stable merge sort from the bottom.
            for (long width = 1; width < n; width *= 2)
            {
                for (long lo = 0; lo < n; lo += 2 * width)
                {
                    int mid = (int)Math.min(lo + width, n), hi = (int)Math.min(lo + 2 * width, n);
                    int i = (int)lo, j = mid, o = i;
                    while (i < mid && j < hi) to[o++] = compareKeys(c, keys, collations, s, from[i], from[j]) <= 0 ? from[i++] : from[j++];
                    while (i < mid) to[o++] = from[i++];
                    while (j < hi) to[o++] = from[j++];
                }
                int[] swap = from;
                from = to;
                to = swap;
            }
            for (int i = 0; same != null && i < n; i++) same[i] = i > 0 && compareKeys(c, keys, collations, s, from[i - 1], from[i]) == 0;
            return from;
        }
        finally
        {
            en.leave();
        }
    }

    // Maps, arrays and functions ///////////////////////////////////////////////////////////////

    /** The map with one entry, the key is one atomic value. */
    // xp3_map_entry
    public static Seq mapEntry(Ctx c, Seq key, Seq value)
    {
        Entry en = new Entry(c, null);
        try
        {
            XMap m = new XMap();
            XPath31.mapSet(c, m, XPath31.singleKey(key, "key"), value);
            return XPath31.seq1(XPath31.mapItem(m));
        }
        finally
        {
            en.leave();
        }
    }

    /** One map with the entries of all the maps in v, FOJS0003 when a key occurs twice and XPTY0004 for
        an item that is not a map. */
    // xp3_map_join
    public static Seq mapJoin(Ctx c, Seq v)
    {
        Entry en = new Entry(c, null);
        try
        {
            for (int i = 0; i < v.n(); i++)
            {
                if (v.get(i).t != XPath31.MAP) throw XPath31.raise("XPTY0004", "item " + (i + 1) + " is not a map but " + XPath31.typeName(v.get(i).t));
            }
            return XPath31.seq1(XPath31.mapItem(XPath31.mergeMaps(c, v, 4)));
        }
        finally
        {
            en.leave();
        }
    }

    /** The number of entries of the map that is item i, or -1 when it is not a map. */
    // xp3_value_map_size
    public static int mapSize(Seq v, int i)
    {
        return v.get(i).t == XPath31.MAP ? v.get(i).map().n : -1;
    }

    /** The key and the value of entry k, in the order of the map, of the map that is item i. */
    // xp3_value_map_entry
    public static Seq[] mapEntry(Seq v, int i, int k)
    {
        MapEntry e = XPath31.mapEntries(v.get(i).map())[k];
        return new Seq[] { XPath31.seq1(e.key), e.value };
    }

    /** The number of members of the array that is item i, or -1 when it is not an array. */
    // xp3_value_array_size
    public static int arraySize(Seq v, int i)
    {
        return v.get(i).t == XPath31.ARRAY ? v.get(i).members().length : -1;
    }

    /** Member k (from 0) of the array that is item i. */
    // xp3_value_array_member
    public static Seq arrayMember(Seq v, int i, int k)
    {
        return v.get(i).members()[k];
    }

    /** Call the function item f (item 0) with the arguments. */
    // xp3_value_call
    public static Seq call(Ctx c, Seq f, Seq... args)
    {
        // The call has the static context of the function, around it an empty one.
        Entry en = new Entry(c, null);
        try
        {
            if (f.n() != 1) throw XPath31.raise("XPTY0004", "a call needs one function item, not " + f.n() + " items");
            return XPath31.callFunction(c, f.get(0), args);
        }
        catch (StackOverflowError s)
        {
            throw noStack();
        }
        finally
        {
            en.leave();
        }
    }

    // Key tables ///////////////////////////////////////////////////////////////////////////////

    /** Numbers for the key values of xsl:for-each-group and xsl:key, 0 for the first one added. Two
        keys are the same when fn:deep-equal says so with the collation, an absolute URI or null for the
        codepoint collation. An untyped value is a string. */
    // xp3_keys_new
    public static KeyTable newKeys(String collation)
    {
        return new KeyTable(collation != null ? XPath31.findCollation(new Static(), collation) : null);
    }

    /** Find the key, the n items of the atomized value from number first. Returns -1 when there is none,
        or adds it. */
    // xp3_keys_find
    public static int findKey(Ctx c, KeyTable t, Seq v, int first, int n, boolean add)
    {
        Entry en = new Entry(c, null);
        try
        {
            c.collation = t.collation;
            return t.find(c, n == v.n() ? v : new Seq(new ArrayList<>(v.it.subList(first, first + n))), add);
        }
        finally
        {
            en.leave();
        }
    }

    // Making values /////////////////////////////////////////////////////////////////////////////

    /** An empty value (xp3_value_new) is new Seq(), items are added to it before it is used. */
    // xp3_value_add_node
    public static void addNode(Seq v, XmlNode n)
    {
        v.it.add(XPath31.nodeItem(n));
    }

    // xp3_value_add_string
    public static void addString(Seq v, String s)
    {
        v.it.add(XPath31.stringItem(XPath31.STRING, s));
    }

    // xp3_value_add_untyped
    public static void addUntyped(Seq v, String s)
    {
        v.it.add(XPath31.stringItem(XPath31.UNTYPED, s));
    }

    // xp3_value_add_uri
    public static void addUri(Seq v, String uri)
    {
        v.it.add(XPath31.stringItem(XPath31.ANYURI, uri));
    }

    // xp3_value_add_qname
    public static void addQName(Seq v, String uri, String prefix, String local)
    {
        v.it.add(XPath31.qnameItem(XPath31.QNAME, new QName(uri != null && !uri.isEmpty() ? uri : null,
                                                            prefix != null && !prefix.isEmpty() ? prefix : null, local)));
    }

    // xp3_value_add_integer
    public static void addInteger(Seq v, long i)
    {
        v.it.add(XPath31.integerItem(i));
    }

    // xp3_value_add_double
    public static void addDouble(Seq v, double d)
    {
        v.it.add(XPath31.doubleItem(XPath31.DOUBLE, d));
    }

    // xp3_value_add_boolean
    public static void addBoolean(Seq v, boolean b)
    {
        v.it.add(XPath31.booleanItem(b));
    }

    /** Add item i of another value. */
    // xp3_value_add_item
    public static void addItem(Seq v, Seq from, int i)
    {
        v.it.add(from.get(i));
    }

    public static void addItem(Seq v, Item it)
    {
        v.it.add(it);
    }

    // Looking into values ///////////////////////////////////////////////////////////////////////

    /** The node of item i, null when it is not a node. */
    // xp3_value_node
    public static XmlNode node(Seq v, int i)
    {
        return i < v.n() && v.get(i).t == XPath31.NODE ? v.get(i).n : null;
    }

    /** The node of the item, null when it is null or not a node. */
    public static XmlNode node(Item it)
    {
        return it != null && it.t == XPath31.NODE ? it.n : null;
    }

    /** Item i, for a focus. */
    public static Item item(Seq v, int i)
    {
        return v.get(i);
    }

    /** The type of the item, as type(v, i). */
    public static String type(Item it)
    {
        return XPath31.typeName(it.t);
    }

    /** The type of item i, eg xs:integer, node() for a node, map(*), array(*) or function(*). */
    // xp3_value_type
    public static String type(Seq v, int i)
    {
        return i < v.n() ? XPath31.typeName(v.get(i).t) : null;
    }

    /** The uri (null for no namespace) and the local name of item i when it is an xs:QName, else null. */
    // xp3_value_qname
    public static String[] qname(Seq v, int i)
    {
        if (i >= v.n() || v.get(i).t != XPath31.QNAME) return null;
        return new String[] { v.get(i).q.uri, v.get(i).q.local };
    }

    /** The string value of item i. A map, an array or a function has none (FOTY0014). */
    // xp3_value_string
    public static String string(Seq v, int i)
    {
        return XPath31.toString(v.get(i));
    }

    /** The atomic item i as a number rounded to an integer as fn:round does, null when it is not a
        number, or not a finite one. */
    // xp3_value_rounded
    public static Dec rounded(Seq v, int i)
    {
        Item it = v.get(i);
        if (it.t == XPath31.NODE || XPath31.isFunctionItem(it.t)) return null;
        if (!XPath31.isNumeric(it.t))
        {
            Item[] d = new Item[1];
            if (XPath31.castAtomic(new Static(), it, XPath31.DOUBLE, d) != null) return null;
            it = d[0];
        }
        Dec[] out = new Dec[1];
        if (XPath31.isDecimal(it.t))
        {
            return XPath31Decimal.quantize(it.dec, 0, XPath31Decimal.ROUND_HALF_CEILING, out) == XPath31Decimal.DEC_OK ? out[0] : null;
        }
        double x = XPath31.numericValue(it);
        if (Double.isNaN(x) || Double.isInfinite(x)) return null;
        return XPath31Decimal.fromDouble(XPath31.roundDouble(x), out) == XPath31Decimal.DEC_OK ? out[0] : null;
    }

    /** Whether the values have the same items: the same nodes, and atomic values of the same type that
        are equal. Functions, maps and arrays are never the same. */
    // xp3_value_identical
    public static boolean identical(Ctx c, Seq a, Seq b)
    {
        if (a.n() != b.n()) return false;
        for (int i = 0; i < a.n(); i++)
        {
            Item x = a.get(i), y = b.get(i);
            if (x.t != y.t) return false;
            if (x.t == XPath31.NODE ? x.n != y.n : XPath31.isFunctionItem(x.t) || !XPath31.sameKey(c, x, y)) return false;
        }
        return true;
    }

    /** A hash that is the same for values that are identical. */
    // xp3_value_hash
    public static long hash(Seq v)
    {
        long h = v.n();
        for (int i = 0; i < v.n() && i < 100; i++)
        {
            Item x = v.get(i);
            if (x.t != XPath31.NODE && !XPath31.isFunctionItem(x.t)) h = h * 31 + XPath31.keyHash(x);
        }
        return h;
    }

    /** The largest character that the encoding has, 0 for an encoding that is not supported. */
    // xp3_ser_encoding_max
    public static int encodingMax(String encoding)
    {
        return XPath31Serialize.encodingMax(encoding);
    }

    /** The value as text as fn:serialize writes it. The parameters are an expression that gives a map,
        and it sees the predeclared prefixes. */
    // xp3_value_serialize
    public static String serialize(Ctx c, Seq v, String params)
    {
        Expr e = XPath31.compile(params, null);
        Entry en = new Entry(c, e.st);
        try
        {
            Seq map = evalExpr(c, e, null);
            if (map.n() != 1 || map.get(0).t != XPath31.MAP) throw XPath31.raise("XPTY0004", "the serialization parameters are not a map");
            XPath31.SerOptions o = new XPath31.SerOptions();
            for (String name : XPath31.SER_PARAM_NAMES) XPath31.serParamFromMap(c, o, map.get(0).map(), name);
            return XPath31.serializeSeq(c, v, o);
        }
        catch (StackOverflowError s)
        {
            throw noStack();
        }
        finally
        {
            en.leave();
        }
    }
}
