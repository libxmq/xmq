/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xslt30.Xslt30.Attr;
import org.libxmq.imp.xml.xslt30.Xslt30.Compiler;
import org.libxmq.imp.xml.xslt30.Xslt30.Component;
import org.libxmq.imp.xml.xslt30.Xslt30.Expose;
import org.libxmq.imp.xml.xslt30.Xslt30.Mode;
import org.libxmq.imp.xml.xslt30.Xslt30.Name;
import org.libxmq.imp.xml.xslt30.Xslt30.Package;
import org.libxmq.imp.xml.xslt30.Xslt30.Static;
import org.libxmq.imp.xml.xslt30.Xslt30.Stylesheet;

/**
 * Packages, section 3.5 of XSLT 3.0, a port of xml_xslt30_package.c. Every package that is used is
 * read again for every xsl:use-package, so a component of a used package is one Component for every
 * use. A reference to a component is bound to the one that its package sees, own or accepted from a
 * used package, and then to the component that overrides it in the packages that use it.
 */
final class Xslt30Package
{
    private Xslt30Package()
    {
    }

    private static final int MAX_PORTIONS = 64;

    // Versions ///////////////////////////////////////////////////////////////////////////////

    /** X30pPortion */
    private record Portion(String s, boolean isInt)
    {
    }

    // x30p_is_space
    private static boolean isSpace(char ch)
    {
        return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
    }

    private static boolean isDigit(char ch)
    {
        return ch >= '0' && ch <= '9';
    }

    private static String trim(String s)
    {
        int from = 0, to = s.length();
        while (from < to && isSpace(s.charAt(from))) from++;
        while (to > from && isSpace(s.charAt(to - 1))) to--;
        return s.substring(from, to);
    }

    /** The portions of the version, without the zero integers at the end of the numbers when trim.
        null when it is not a version. */
    // x30p_portions
    private static Portion[] portions(String s, boolean trim)
    {
        s = trim(s);
        Portion[] p = new Portion[MAX_PORTIONS + 1];
        int i = 0, n = 0;
        for (;;)
        {
            int start = i;
            while (i < s.length() && isDigit(s.charAt(i))) i++;
            if (i == start || n >= MAX_PORTIONS) return null;
            p[n++] = new Portion(s.substring(start, i), true);
            if (i < s.length() && s.charAt(i) == '.')
            {
                i++;
                continue;
            }
            break;
        }
        if (trim) while (n > 0 && p[n - 1].s.chars().allMatch(ch -> ch == '0')) n--;
        if (i == s.length()) return Arrays.copyOf(p, n);
        if (s.charAt(i) != '-' || !Xslt30Module.isNcname(s.substring(i + 1))) return null;
        p[n++] = new Portion(s.substring(i + 1), false);
        return Arrays.copyOf(p, n);
    }

    // x30p_compare_portion
    private static int comparePortion(Portion a, Portion b)
    {
        if (a.isInt != b.isInt) return a.isInt ? 1 : -1;
        String x = a.s, y = b.s;
        if (a.isInt)
        {
            while (x.length() > 1 && x.charAt(0) == '0') x = x.substring(1);
            while (y.length() > 1 && y.charAt(0) == '0') y = y.substring(1);
            if (x.length() != y.length()) return x.length() < y.length() ? -1 : 1;
        }
        return Integer.signum(Arrays.compareUnsigned(x.getBytes(StandardCharsets.UTF_8), y.getBytes(StandardCharsets.UTF_8)));
    }

    // x30p_compare
    private static int compare(Portion[] a, Portion[] b)
    {
        for (int i = 0; i < a.length && i < b.length; i++)
        {
            int d = comparePortion(a[i], b[i]);
            if (d != 0) return d;
        }
        if (a.length == b.length) return 0;
        if (a.length < b.length) return b[a.length].isInt ? -1 : 1;
        return a[b.length].isInt ? 1 : -1;
    }

    /** Whether the version begins with the portions of the prefix. */
    // x30p_has_prefix
    private static boolean hasPrefix(Portion[] v, Portion[] p)
    {
        if (v.length < p.length) return false;
        for (int i = 0; i < p.length; i++) if (comparePortion(v[i], p[i]) != 0) return false;
        return true;
    }

    /** The text is not a range of versions. */
    private static final class BadRange extends Exception
    {
        private static final long serialVersionUID = 1L;

        BadRange()
        {
            super(null, null, false, false);
        }
    }

    private static Portion[] rangePortions(String s, boolean trim) throws BadRange
    {
        Portion[] p = portions(s, trim);
        if (p == null) throw new BadRange();
        return p;
    }

    /** Whether the version matches one range of a PackageVersionRange. */
    // x30p_in_range
    private static boolean inRange(String version, String s) throws BadRange
    {
        s = trim(s);
        Portion[] v = rangePortions(version, true), raw = rangePortions(version, false);
        int n = s.length();
        if (n == 0) throw new BadRange();
        // to X, or V to X.
        int to = -1;
        for (int i = 0; i + 2 <= n; i++)
        {
            boolean before = i == 0 || isSpace(s.charAt(i - 1)), after = i + 2 < n && isSpace(s.charAt(i + 2));
            if (s.startsWith("to", i) && before && after) to = i;
        }
        if (to >= 0)
        {
            String end = trim(s.substring(to + 2));
            boolean prefix = end.endsWith(".*");
            if (prefix) end = end.substring(0, end.length() - 2);
            Portion[] e = rangePortions(end, true), er = rangePortions(end, false);
            Portion[] from = to > 0 ? rangePortions(s.substring(0, to), true) : null;
            if (from != null && compare(v, from) < 0) return false;
            // The version is at most a version that matches the end.
            return compare(v, e) <= 0 || (prefix && hasPrefix(raw, er));
        }
        if (s.endsWith("+")) return compare(v, rangePortions(s.substring(0, n - 1), true)) >= 0;
        if (s.endsWith(".*"))
        {
            Portion[] p = rangePortions(s.substring(0, n - 2), false);
            // Nothing follows a name, so the prefix only matches the version itself.
            return p[p.length - 1].isInt && hasPrefix(raw, p);
        }
        return compare(v, rangePortions(s, true)) == 0;
    }

    /** Whether the version matches the PackageVersionRange. */
    // x30p_matches
    private static boolean matches(String version, String range) throws BadRange
    {
        String s = trim(range);
        if (s.equals("*")) return true;
        boolean found = false;
        for (String one : s.split(",", -1)) if (inRange(version, one)) found = true;
        return found;
    }

    private static boolean isRange(String range)
    {
        try
        {
            matches("1", range);
            return true;
        }
        catch (BadRange e)
        {
            return false;
        }
    }

    /** Whether the text is a version of a package. */
    // xml_xslt30_is_version
    static boolean isVersion(String s)
    {
        return portions(s, false) != null;
    }

    /** The root of the package or null. */
    // x30p_root
    private static XmlNode root(XmlDocument dom)
    {
        XmlNode root = dom != null ? XmlDomApi.domRootElement(dom) : null;
        return root != null && Xslt30Module.isElement(root, "package") ? root : null;
    }

    /** The attribute of the root without the whitespace around it, null when it is not there. */
    // x30p_trimmed
    private static String trimmed(XmlNode root, String name, int max)
    {
        XmlAttr a = XmlDomApi.nodeGetAttr(root, name, null);
        return a != null ? XPath31.cutBytes(trim(XmlDomApi.nodeStringValue(a)), max - 1) : null;
    }

    /** The package with the name and the highest version in the range among the packages, null when
        there is none. badRange[0] is set when the range is not a range of versions. */
    // xml_xslt30_package_by_name
    static XmlDocument packageByName(List<XmlDocument> packages, String name, String range, boolean[] badRange)
    {
        XmlDocument best = null;
        String bestVersion = "";
        badRange[0] = !isRange(range);
        if (badRange[0]) return null;
        for (XmlDocument d : packages)
        {
            XmlNode root = root(d);
            String n = root != null ? trimmed(root, "name", 1024) : null;
            if (n == null || !n.equals(name)) continue;
            String v = trimmed(root, "package-version", 256);
            if (v == null) v = "1";
            try
            {
                if (!isVersion(v) || !matches(v, range)) continue;
            }
            catch (BadRange e)
            {
                break;
            }
            if (best != null && compare(portions(v, true), portions(bestVersion, true)) <= 0) continue;
            best = d;
            bestVersion = v;
        }
        return best;
    }

    /** The package in the settings that xsl:use-package uses: the highest version that matches.
        Raises XTSE3000 when there is none. nameAndVersion gets the name and the version. */
    // xml_xslt30_find_package
    static XmlDocument findPackage(Compiler c, XmlNode use, String[] nameAndVersion)
    {
        String want = Xslt30Module.domAttr(use, "name", null);
        String range = Xslt30Module.domAttr(use, "package-version", null);
        if (want == null) throw Xslt30Module.raise(c, use, "XTSE0010", "xsl:use-package must have the attribute name");
        want = Xslt30Module.trim(want);
        if (range == null) range = "*";
        XmlDocument best = null;
        String bestVersion = null;
        try
        {
            for (XmlDocument d : c.settings.packages)
            {
                XmlNode root = root(d);
                String n = root != null ? Xslt30Module.domAttr(root, "name", null) : null;
                if (n == null || !Xslt30Module.trim(n).equals(want)) continue;
                String v = Xslt30Module.domAttr(root, "package-version", null);
                v = v != null ? Xslt30Module.trim(v) : "1";
                if (!isVersion(v) || !matches(v, range)) continue;
                if (best != null && compare(portions(v, true), portions(bestVersion, true)) <= 0) continue;
                best = d;
                bestVersion = v;
            }
            if (best == null) matches("1", range);
        }
        catch (BadRange e)
        {
            throw Xslt30Module.raise(c, use, "XTSE0020", "the package-version \"" + range + "\" is not a range of versions");
        }
        if (best == null) throw Xslt30Module.raise(c, use, "XTSE3000", "there is no package " + want + " with the version " + range);
        nameAndVersion[0] = want;
        nameAndVersion[1] = bestVersion;
        return best;
    }

    // Visibility /////////////////////////////////////////////////////////////////////////////

    private static final String[] KINDS = { "template", "function", "variable", "attribute-set", "mode" };
    private static final int[] KIND_VALUES =
    {
        Xslt30.C_TEMPLATE, Xslt30.C_FUNCTION, Xslt30.C_VARIABLE, Xslt30.C_ATTRIBUTE_SET, Xslt30.C_MODE
    };
    private static final String[] VISIBILITIES = { "public", "private", "final", "abstract", "hidden" };

    // x30p_is_param
    private static boolean isParam(Component k)
    {
        return Xslt30Module.isElement(k.node, "param");
    }

    // x30p_same_id
    private static boolean sameId(Component k, int kind, Name name, int arity)
    {
        return k.kind == kind && k.name.local() != null && (kind != Xslt30.C_FUNCTION || k.arity == arity) && k.name.equals(name);
    }

    /** The rank of the match of the name, 0 when it does not match. */
    // x30p_rank
    private static int rank(Expose e, int kind, Name name, int arity)
    {
        if (name.local() == null || name.local().equals("#unnamed")) return 0;
        if (e.kind >= 0 && e.kind != kind) return 0;
        if (e.arity >= 0 && (kind != Xslt30.C_FUNCTION || e.arity != arity)) return 0;
        // The name of a function must have the arity (erratum E36).
        if (e.rank == 3 && kind == Xslt30.C_FUNCTION && e.arity < 0) return 0;
        if (!e.uri.equals("*") && !e.uri.equals(name.uri() != null ? name.uri() : "")) return 0;
        if (!e.local.equals("*") && !e.local.equals(name.local())) return 0;
        return e.rank;
    }

    /** The visibility of xsl:accept for a component with the visibility in the used package, -1 when
        it is not permitted. */
    // x30p_accept_table
    private static int acceptTable(int accept, int used)
    {
        boolean exposed = used == Xslt30.VIS_PUBLIC || used == Xslt30.VIS_FINAL;
        switch (accept)
        {
            case Xslt30.VIS_PUBLIC: return used == Xslt30.VIS_PUBLIC ? Xslt30.VIS_PUBLIC : -1;
            case Xslt30.VIS_PRIVATE: return exposed ? Xslt30.VIS_PRIVATE : -1;
            case Xslt30.VIS_FINAL: return exposed ? Xslt30.VIS_FINAL : -1;
            case Xslt30.VIS_ABSTRACT: return used == Xslt30.VIS_ABSTRACT ? Xslt30.VIS_ABSTRACT : -1;
            default: return exposed || used == Xslt30.VIS_ABSTRACT ? Xslt30.VIS_HIDDEN : -1;
        }
    }

    /** The visibility of xsl:expose for a component with a declared visibility, -1 when it is not
        permitted. */
    // x30p_expose_table
    private static int exposeTable(int exposed, int declared)
    {
        switch (exposed)
        {
            case Xslt30.VIS_PUBLIC: return declared == Xslt30.VIS_PUBLIC ? Xslt30.VIS_PUBLIC : -1;
            case Xslt30.VIS_PRIVATE: return declared != Xslt30.VIS_ABSTRACT ? Xslt30.VIS_PRIVATE : -1;
            case Xslt30.VIS_FINAL: return declared == Xslt30.VIS_PUBLIC || declared == Xslt30.VIS_FINAL ? Xslt30.VIS_FINAL : -1;
            default: return declared == Xslt30.VIS_ABSTRACT ? Xslt30.VIS_ABSTRACT : -1;
        }
    }

    /** The xsl:expose or xsl:accept that applies, the last of those with the best match. For
        xsl:accept (used is the visibility in the used package, else -1) a wildcard whose
        visibility is not permitted does not match. */
    // x30p_best
    private static Expose best(Expose e, int kind, Name name, int arity, int used)
    {
        Expose best = null;
        for (; e != null; e = e.next)
        {
            int rank = rank(e, kind, name, arity);
            if (rank == 0 || (used >= 0 && rank < 3 && acceptTable(e.visibility, used) < 0)) continue;
            if (best == null || rank >= best.rank) best = e;
        }
        return best;
    }

    /** The visibility in the using package of a component that the used package u has with the
        visibility v. */
    // x30p_accept
    private static int accept(Package u, int kind, Name name, int arity, boolean isParam, int v)
    {
        if (isParam) return Xslt30.VIS_PUBLIC;
        if (v == Xslt30.VIS_HIDDEN) return v;
        Expose best = best(u.accepts, kind, name, arity, v);
        if (best != null)
        {
            int w = acceptTable(best.visibility, v);
            return w < 0 ? Xslt30.VIS_HIDDEN : w;
        }
        return v == Xslt30.VIS_PUBLIC || v == Xslt30.VIS_FINAL ? Xslt30.VIS_PRIVATE : Xslt30.VIS_HIDDEN;
    }

    /** The visibility of a component in the package that declares it. declared is the attribute
        visibility, -1 when there is none. */
    // x30p_visibility
    private static int visibility(Compiler c, Package p, XmlNode node, int kind, Name name, int arity, int declared)
    {
        Expose best = best(p.exposes, kind, name, arity, -1);
        int v;
        if (best != null && best.rank == 3)
        {
            v = declared < 0 ? best.visibility : exposeTable(best.visibility, declared);
            if (v < 0)
            {
                throw Xslt30Module.raise(c, best.node, "XTSE3010", "xsl:expose makes " + name.local() + " " + VISIBILITIES[best.visibility]
                                         + ", but it is declared " + VISIBILITIES[declared]);
            }
        }
        else if (declared >= 0) v = declared;
        else if (best != null) v = best.visibility;
        else if (!p.isExplicit && (kind == Xslt30.C_TEMPLATE || kind == Xslt30.C_MODE)) v = Xslt30.VIS_PUBLIC;
        else v = Xslt30.VIS_PRIVATE;
        if (v == Xslt30.VIS_ABSTRACT && declared != Xslt30.VIS_ABSTRACT)
        {
            throw Xslt30Module.raise(c, best != null ? best.node : node, "XTSE3025", "xsl:expose cannot make " + name.local() + " abstract");
        }
        return v;
    }

    // x30p_word
    private static int word(Compiler c, XmlNode node, String attr, String[] words, int num, boolean required)
    {
        String v = Xslt30Module.domAttr(node, attr, null);
        if (v == null)
        {
            if (required) throw Xslt30Module.raise(c, node, "XTSE0010", "xsl:" + XmlDomApi.nodeName(node) + " must have the attribute " + attr);
            return -1;
        }
        v = Xslt30Module.trim(v);
        for (int i = 0; i < num; i++) if (v.equals(words[i])) return i;
        if (attr.equals("component") && v.equals("*")) return num;
        throw Xslt30Module.raise(c, node, "XTSE0020", "the attribute " + attr + " of xsl:" + XmlDomApi.nodeName(node) + " cannot be \"" + v + "\"");
    }

    /** The arity after the # of a name, -1 when it is not a number. A number that is too large is the largest. */
    private static long arity(String s)
    {
        if (s.isEmpty()) return -1;
        long n = 0;
        for (int i = 0; i < s.length(); i++)
        {
            if (!isDigit(s.charAt(i))) return -1;
            int d = s.charAt(i) - '0';
            n = n > (Long.MAX_VALUE - d) / 10 ? Long.MAX_VALUE : n * 10 + d;
        }
        return n;
    }

    /** Add the names of an xsl:expose or xsl:accept to the list, returns the list. */
    // x30p_read_names
    private static Expose readNames(Compiler c, XmlNode node, Expose list)
    {
        Static st = (Static)XmlDomApi.nodeUserData(node);
        String element = XmlDomApi.nodeName(node);
        boolean isAccept = Xslt30Module.isElement(node, "accept");
        int kind = word(c, node, "component", KINDS, 5, true);
        int visibility = word(c, node, "visibility", VISIBILITIES, isAccept ? 5 : 4, true);
        String names = Xslt30Module.domAttr(node, "names", null);
        if (names == null) throw Xslt30Module.raise(c, node, "XTSE0010", "xsl:" + element + " must have the attribute names");
        Expose end = list;
        while (end != null && end.next != null) end = end.next;
        int[] p = new int[1];
        String tok;
        while ((tok = Xslt30Module.token(names, p)) != null)
        {
            Expose e = new Expose();
            e.kind = kind < 5 ? KIND_VALUES[kind] : -1;
            e.visibility = visibility;
            e.node = node;
            e.arity = -1;
            int close = tok.lastIndexOf('}'), hash = tok.lastIndexOf('#');
            if (hash < close) hash = -1;
            if (hash >= 0)
            {
                e.arity = arity(tok.substring(hash + 1));
                if (e.arity < 0)
                {
                    throw Xslt30Module.raise(c, node, "XTSE0020", "\"" + tok + "\" in the attribute names of xsl:" + element + " is not a name");
                }
                tok = tok.substring(0, hash);
                close = -1;
            }
            int n = tok.length();
            if (tok.equals("*"))
            {
                e.uri = e.local = "*";
                e.rank = 1;
            }
            else if (tok.startsWith("*:") && Xslt30Module.isNcname(tok.substring(2)))
            {
                e.uri = "*";
                e.local = tok.substring(2);
                e.rank = 2;
            }
            else if (tok.startsWith("Q{") && n >= 4 && close == n - 2 && tok.charAt(n - 1) == '*')
            {
                e.uri = tok.substring(2, n - 2);
                e.local = "*";
                e.rank = 2;
            }
            else if (n > 2 && tok.endsWith(":*") && Xslt30Module.isNcname(tok.substring(0, n - 2)))
            {
                String prefix = tok.substring(0, n - 2);
                e.uri = Xslt30Module.prefix(st, prefix);
                if (e.uri == null) throw Xslt30Module.raise(c, node, "XTSE0020", "the prefix " + prefix + " is not declared");
                e.local = "*";
                e.rank = 2;
            }
            else
            {
                Name name = Xslt30Module.name(c, node, st, tok);
                e.uri = name.uri() != null ? name.uri() : "";
                e.local = name.local();
                e.rank = 3;
            }
            if (e.rank < 3 && hash >= 0) throw Xslt30Module.raise(c, node, "XTSE0020", "a wildcard in xsl:" + element + " has no arity");
            if (kind == 5 && e.rank == 3)
            {
                throw Xslt30Module.raise(c, node, isAccept ? "XTSE3032" : "XTSE3022",
                                         "xsl:" + element + " with component=\"*\" must have wildcards in names");
            }
            if (end == null) list = e;
            else end.next = e;
            end = e;
        }
        return list;
    }

    /** Whether an xsl:expose of the package matches the component. */
    // xml_xslt30_is_exposed
    static boolean isExposed(Package p, int kind, Name name, int arity)
    {
        return best(p.exposes, kind, name, arity, -1) != null;
    }

    /** The names of the xsl:accept in the xsl:use-package. */
    // xml_xslt30_read_accepts
    static Expose readAccepts(Compiler c, XmlNode use)
    {
        Expose list = null;
        for (XmlNode n = XmlDomApi.nodeFirstChild(use); n != null; n = XmlDomApi.nodeNext(n))
        {
            if (Xslt30Module.isElement(n, "accept")) list = readNames(c, n, list);
        }
        return list;
    }

    // Finding and binding ////////////////////////////////////////////////////////////////////

    /** The component in xsl:override of package p for the used package u, null when there is none. */
    // x30p_overrider
    private static Component overrider(Stylesheet s, Package p, Package u, int kind, Name name, int arity)
    {
        for (Component k = s.first; k != null; k = k.next)
        {
            if (k.overrides == u && k.pkg == p && sameId(k, kind, name, arity)) return k;
        }
        return null;
    }

    /** The component that the package sees with the symbolic identifier, own or accepted from a
        used package and not hidden, and its visibility there. count, when not null, gets the number
        of such components: more than one is an error. */
    // x30p_seen
    static Component seen(Stylesheet s, Package p, int kind, Name name, int arity, int[] vis, int[] count)
    {
        Component found = null;
        int n = 0;
        for (Component k = s.first; k != null; k = k.next)
        {
            if (k.pkg != p || k.overridden || !sameId(k, kind, name, arity)) continue;
            found = k;
            vis[0] = k.visibility;
            n = 1;
            break;
        }
        for (Package u = p.firstUsed; u != null && (count != null || found == null); u = u.nextUsed)
        {
            int[] v = { Xslt30.VIS_PRIVATE };
            Component t = seen(s, u, kind, name, arity, v, null);
            if (t == null || overrider(s, p, u, kind, name, arity) != null) continue;
            v[0] = accept(u, kind, name, arity, isParam(t), v[0]);
            if (v[0] == Xslt30.VIS_HIDDEN) continue;
            if (found == null)
            {
                found = t;
                vis[0] = v[0];
            }
            n++;
        }
        if (count != null) count[0] = n;
        return found;
    }

    /** The component that a reference in the package from is bound to, null when there is none. */
    // xml_xslt30_bind
    static Component bind(Stylesheet s, Package from, int kind, Name name, int arity)
    {
        int[] vis = { Xslt30.VIS_PRIVATE };
        Component t = seen(s, from, kind, name, arity, vis, null);
        int v = vis[0];
        for (Package p = from; t != null && p.user != null; p = p.user)
        {
            Component o = v == Xslt30.VIS_PUBLIC || v == Xslt30.VIS_ABSTRACT ? overrider(s, p.user, p, kind, name, arity) : null;
            if (o != null)
            {
                t = o;
                v = o.visibility;
            }
            else v = accept(p, kind, name, arity, isParam(t), v);
        }
        return t;
    }

    // x30p_is_unnamed
    private static boolean isUnnamed(Name name)
    {
        return name.local() == null || name.local().equals("#unnamed");
    }

    /** A mode of the package itself, or one that it adds template rules to. */
    // x30p_own_mode
    private static Mode ownMode(Stylesheet s, Package p, Name name, Package overrides)
    {
        if (isUnnamed(name)) name = new Name(name.uri(), "#unnamed");
        for (Mode m = s.modes; m != null; m = m.next)
        {
            if (m.pkg == p && m.overrides == overrides && m.name.equals(name)) return m;
        }
        return null;
    }

    /** Like seen for modes. The unnamed mode is always private. */
    // x30p_seen_mode
    static Mode seenMode(Stylesheet s, Package p, Name name, int[] vis, int[] count)
    {
        Mode found = null;
        int n = 0;
        for (Mode m = s.modes; m != null && found == null; m = m.next)
        {
            if (m.pkg != p || !m.name.equals(name) || m.name.local().equals("#all")) continue;
            found = m;
            vis[0] = m.visibility;
            n = 1;
        }
        for (Package u = p.firstUsed; u != null && (count != null || found == null) && !isUnnamed(name); u = u.nextUsed)
        {
            int[] v = { Xslt30.VIS_PRIVATE };
            Mode t = seenMode(s, u, name, v, null);
            if (t == null || ownMode(s, p, name, u) != null) continue;
            v[0] = accept(u, Xslt30.C_MODE, name, 0, false, v[0]);
            if (v[0] == Xslt30.VIS_HIDDEN) continue;
            if (found == null)
            {
                found = t;
                vis[0] = v[0];
            }
            n++;
        }
        if (count != null) count[0] = n;
        return found;
    }

    /** The mode that a reference in the package from is bound to. A mode that is not declared is
        the mode #all of the package. */
    // xml_xslt30_bind_mode
    static Mode bindMode(Stylesheet s, Package from, Name name)
    {
        if (isUnnamed(name)) return ownMode(s, from, name, null);
        int[] vis = { Xslt30.VIS_PRIVATE };
        Mode t = seenMode(s, from, name, vis, null);
        if (t == null) return ownMode(s, from, new Name(null, "#all"), null);
        int v = vis[0];
        for (Package p = from; p.user != null; p = p.user)
        {
            Mode o = v == Xslt30.VIS_PUBLIC ? ownMode(s, p.user, name, p) : null;
            if (o != null)
            {
                t = o;
                v = o.visibility;
            }
            else v = accept(p, Xslt30.C_MODE, name, 0, false, v);
        }
        return t;
    }

    /** Whether the package declares the mode or accepts it from a used package. */
    // xml_xslt30_is_declared_mode
    static boolean isDeclaredMode(Stylesheet s, Package p, Name name)
    {
        Mode m = seenMode(s, p, name, new int[1], null);
        return m != null && (m.pkg != p || m.decl != null || m.overrides != null);
    }

    /** The mode of the used package that a template rule in xsl:override adds rules to, and the
        visibility that the package of the template gives it. */
    // xml_xslt30_overridden_mode
    static Mode overriddenMode(Compiler c, Component k, Name name, int[] vis)
    {
        if (isUnnamed(name) || name.local().equals("#all"))
        {
            throw Xslt30Module.raise(c, k.node, "XTSE3440", "a template rule in xsl:override cannot be in the mode " + (isUnnamed(name) ? "#unnamed" : "#all"));
        }
        int[] v = { Xslt30.VIS_PRIVATE };
        Mode m = seenMode(c.s, k.overrides, name, v, null);
        if (m == null) throw Xslt30Module.raise(c, k.node, "XTSE3058", "the used package has no mode " + name.local());
        if (v[0] != Xslt30.VIS_PUBLIC)
        {
            throw Xslt30Module.raise(c, k.node, "XTSE3060", "the mode " + name.local() + " of the used package is " + VISIBILITIES[v[0]]);
        }
        vis[0] = accept(k.overrides, Xslt30.C_MODE, name, 0, false, v[0]);
        return m;
    }

    /** The visibility of a mode of its package. */
    // xml_xslt30_mode_visibility
    static int modeVisibility(Compiler c, Mode m)
    {
        if (isUnnamed(m.name) || m.name.local().equals("#all")) return Xslt30.VIS_PRIVATE;
        Attr a = m.decl != null ? m.decl.attrs : null;
        while (a != null && !a.name.equals("visibility")) a = a.next;
        int v = visibility(c, m.pkg, null, Xslt30.C_MODE, m.name, 0, a != null ? a.word : -1);
        if (v == Xslt30.VIS_ABSTRACT) throw Xslt30Module.raise(c, null, "XTSE0020", "the mode " + m.name.local() + " cannot be abstract");
        return v;
    }

    // The checks /////////////////////////////////////////////////////////////////////////////

    // x30p_is_named_component
    private static boolean isNamedComponent(Component k)
    {
        if (k.name.local() == null) return false;
        for (int i = 0; i < 4; i++) if (k.kind == KIND_VALUES[i]) return true;
        return false;
    }

    // x30p_declared
    private static int declared(Compiler c, Component k)
    {
        if (!isNamedComponent(k)) return -1;
        return word(c, k.node, "visibility", VISIBILITIES, 4, false);
    }

    /** Set the visibility of the components, find those that xsl:override overrides, and raise the
        errors of xsl:expose, xsl:accept and xsl:override. */
    // xml_xslt30_visibilities
    static void visibilities(Compiler c)
    {
        Stylesheet s = c.s;
        // The names of xsl:expose and xsl:accept.
        for (Component k = s.first; k != null; k = k.next)
        {
            if (Xslt30Module.isElement(k.node, "expose")) k.pkg.exposes = readNames(c, k.node, k.pkg.exposes);
        }
        for (Component k = s.first; k != null; k = k.next)
        {
            // xsl:param has no visibility, the check of the attributes reports it.
            int declared = isParam(k) ? -1 : declared(c, k);
            boolean isStatic = k.value != null;
            if (!isNamedComponent(k) || isStatic) k.visibility = Xslt30.VIS_PRIVATE;
            else if (isParam(k)) k.visibility = Xslt30.VIS_PUBLIC;
            else if (k.overrides != null) k.visibility = declared >= 0 ? declared : Xslt30.VIS_PRIVATE;
            else k.visibility = visibility(c, k.pkg, k.node, k.kind, k.name, k.arity, declared);
            if (k.visibility == Xslt30.VIS_ABSTRACT && k.pkg == s.top)
            {
                throw Xslt30Module.raise(c, k.node, "XTSE3080", "the principal package has the abstract component " + k.name.local());
            }
        }
        for (Package u = s.top.next; u != null; u = u.next) checkAccepts(c, u);
        // The components that xsl:override overrides.
        for (Component k = s.first; k != null; k = k.next)
        {
            if (k.overrides == null || k.name.local() == null) continue;
            int[] v = { Xslt30.VIS_PRIVATE };
            k.original = seen(s, k.overrides, k.kind, k.name, k.arity, v, null);
            if (k.original == null)
            {
                throw Xslt30Module.raise(c, k.node, "XTSE3058", "the used package has no " + XmlDomApi.nodeName(k.node) + " " + k.name.local() + " to override");
            }
            if (v[0] != Xslt30.VIS_PUBLIC && v[0] != Xslt30.VIS_ABSTRACT)
            {
                throw Xslt30Module.raise(c, k.node, "XTSE3060", k.name.local() + " is " + VISIBILITIES[v[0]] + " in the used package and cannot be overridden");
            }
            for (Component o = s.first; o != null; o = o.next)
            {
                if (o != k && o.pkg == k.pkg && sameId(o, k.kind, k.name, k.arity))
                {
                    throw Xslt30Module.raise(c, k.node, "XTSE3055", k.name.local() + " is declared twice in the package");
                }
            }
        }
        for (Component k = s.first; k != null; k = k.next) if (k.overrides != null && k.original != null) checkSignature(c, k);
        // Two components with the same name.
        for (Package p = s.top; p != null; p = p.next)
        {
            if (p.firstUsed == null) continue;
            for (Component k = s.first; k != null; k = k.next)
            {
                if (!isNamedComponent(k)) continue;
                int[] v = new int[1], count = new int[1];
                if (seen(s, p, k.kind, k.name, k.arity, v, count) != null && count[0] > 1)
                {
                    throw Xslt30Module.raise(c, p.firstUsed.use, "XTSE3050", "the package has two components " + k.name.local());
                }
                if (p == s.top && seen(s, p, k.kind, k.name, k.arity, v, null) != null && v[0] == Xslt30.VIS_ABSTRACT)
                {
                    throw Xslt30Module.raise(c, null, "XTSE3080", "the principal package has the abstract component " + k.name.local());
                }
            }
        }
    }

    /** Whether the types written in the attribute as of the two elements are the same, except for the whitespace. */
    // x30p_same_type
    private static boolean sameType(XmlNode a, XmlNode b, String absent)
    {
        String x = Xslt30Module.domAttr(a, "as", null), y = Xslt30Module.domAttr(b, "as", null);
        return sameButSpaces(x != null ? x : absent, y != null ? y : absent);
    }

    // x30_same_but_spaces
    static boolean sameButSpaces(String a, String b)
    {
        int i = 0, k = 0;
        for (;;)
        {
            while (i < a.length() && isSpace(a.charAt(i))) i++;
            while (k < b.length() && isSpace(b.charAt(k))) k++;
            if (i == a.length() || k == b.length()) return i == a.length() && k == b.length();
            if (a.charAt(i++) != b.charAt(k++)) return false;
        }
    }

    // x30p_param
    private static XmlNode param(Compiler c, XmlNode t, Static st, Name name)
    {
        for (XmlNode p = XmlDomApi.nodeFirstChild(t); p != null; p = XmlDomApi.nodeNext(p))
        {
            if (!Xslt30Module.isElement(p, "param")) continue;
            String n = Xslt30Module.domAttr(p, "name", null);
            if (n != null && Xslt30Module.name(c, p, st, n).equals(name)) return p;
        }
        return null;
    }

    // x30p_is_yes
    private static boolean isYes(XmlNode node, String attr)
    {
        String v = Xslt30Module.domAttr(node, attr, null);
        return v != null && Xslt30Module.bool(Xslt30Module.trim(v)) == 1;
    }

    /** The trimmed value of the attribute, absent when the element is null or has no such attribute. */
    private static String attr(XmlNode node, String attr, String absent)
    {
        String v = node != null ? Xslt30Module.domAttr(node, attr, null) : null;
        return v != null ? Xslt30Module.trim(v) : absent;
    }

    /** The first xsl:param from the node on. */
    private static XmlNode nextParam(XmlNode n)
    {
        while (n != null && !Xslt30Module.isElement(n, "param")) n = XmlDomApi.nodeNext(n);
        return n;
    }

    /** The signature of the overriding component must be compatible with the one it overrides. */
    // x30p_check_signature
    private static void checkSignature(Compiler c, Component k)
    {
        XmlNode a = k.node, b = k.original.node;
        Static sa = (Static)XmlDomApi.nodeUserData(a), sb = (Static)XmlDomApi.nodeUserData(b);
        boolean ok = true;
        if (k.kind == Xslt30.C_VARIABLE || k.kind == Xslt30.C_FUNCTION || k.kind == Xslt30.C_TEMPLATE) ok = sameType(a, b, "item()*");
        if (k.kind == Xslt30.C_FUNCTION)
        {
            XmlNode p = nextParam(XmlDomApi.nodeFirstChild(a)), q = nextParam(XmlDomApi.nodeFirstChild(b));
            while (ok && p != null && q != null)
            {
                ok = sameType(p, q, "item()*");
                p = nextParam(XmlDomApi.nodeNext(p));
                q = nextParam(XmlDomApi.nodeNext(q));
            }
            if (ok && !attr(a, "new-each-time", "maybe").equals(attr(b, "new-each-time", "maybe"))) ok = false;
        }
        if (k.kind == Xslt30.C_TEMPLATE)
        {
            // The parameters of the overridden template.
            for (XmlNode q = XmlDomApi.nodeFirstChild(b); q != null && ok; q = XmlDomApi.nodeNext(q))
            {
                if (!Xslt30Module.isElement(q, "param")) continue;
                String n = Xslt30Module.domAttr(q, "name", null);
                if (n == null) continue;
                boolean tq = isYes(q, "tunnel");
                XmlNode p = param(c, a, sa, Xslt30Module.name(c, q, sb, n));
                boolean tp = p != null && isYes(p, "tunnel");
                if (!tq) ok = p != null && !tp && sameType(p, q, "item()*") && isYes(p, "required") == isYes(q, "required");
                else if (p != null) ok = tp && sameType(p, q, "item()*");
            }
            // The new parameters must be optional.
            for (XmlNode p = XmlDomApi.nodeFirstChild(a); p != null && ok; p = XmlDomApi.nodeNext(p))
            {
                if (!Xslt30Module.isElement(p, "param")) continue;
                String n = Xslt30Module.domAttr(p, "name", null);
                if (n != null && param(c, b, sb, Xslt30Module.name(c, p, sa, n)) == null && isYes(p, "required")) ok = false;
            }
            XmlNode x = XmlDomApi.nodeFirstChild(a), y = XmlDomApi.nodeFirstChild(b);
            if (!Xslt30Module.isElement(x, "context-item")) x = null;
            if (!Xslt30Module.isElement(y, "context-item")) y = null;
            if (ok && (x != null || y != null))
            {
                ok = attr(x, "use", "optional").equals(attr(y, "use", "optional")) && (x == null || y == null || sameType(x, y, "item()"));
                if (ok && (x == null || y == null)) ok = attr(x != null ? x : y, "as", "item()").equals("item()");
            }
        }
        if (k.kind == Xslt30.C_ATTRIBUTE_SET && isYes(b, "streamable") && !isYes(a, "streamable")) ok = false;
        if (!ok)
        {
            throw Xslt30Module.raise(c, a, "XTSE3070", "the signature of " + k.name.local() + " is not the same as of the component that it overrides");
        }
    }

    /** The names of xsl:accept must be permitted for the components of the used package. */
    // x30p_check_accepts
    private static void checkAccepts(Compiler c, Package u)
    {
        for (Component t = c.s.first; t != null; t = t.next)
        {
            if (!isNamedComponent(t)) continue;
            int[] v = { Xslt30.VIS_PRIVATE };
            if (seen(c.s, u, t.kind, t.name, t.arity, v, null) != t || isParam(t)) continue;
            for (Expose e = u.accepts; e != null; e = e.next)
            {
                if (rank(e, t.kind, t.name, t.arity) == 0) continue;
                e.used = true;
                if (e.rank < 3) continue;
                if (acceptTable(e.visibility, v[0]) < 0)
                {
                    throw Xslt30Module.raise(c, e.node, "XTSE3040", t.name.local() + " is " + VISIBILITIES[v[0]]
                                             + " in the used package and cannot be accepted as " + VISIBILITIES[e.visibility]);
                }
                if (overrider(c.s, u.user, u, t.kind, t.name, t.arity) != null)
                {
                    throw Xslt30Module.raise(c, e.node, "XTSE3051", t.name.local() + " is both accepted and overridden");
                }
            }
        }
    }

    /** The same for the modes, and the names of xsl:accept must match a component. */
    // x30p_check_accepted_modes
    private static void checkAcceptedModes(Compiler c, Package u)
    {
        for (Mode m = c.s.modes; m != null; m = m.next)
        {
            int[] v = { Xslt30.VIS_PRIVATE };
            if (isUnnamed(m.name) || seenMode(c.s, u, m.name, v, null) != m) continue;
            for (Expose e = u.accepts; e != null; e = e.next)
            {
                if (rank(e, Xslt30.C_MODE, m.name, 0) == 0) continue;
                e.used = true;
                if (e.rank == 3 && acceptTable(e.visibility, v[0]) < 0)
                {
                    throw Xslt30Module.raise(c, e.node, "XTSE3040", "the mode " + m.name.local() + " is " + VISIBILITIES[v[0]]
                                             + " in the used package and cannot be accepted as " + VISIBILITIES[e.visibility]);
                }
            }
        }
        for (Expose e = u.accepts; e != null; e = e.next)
        {
            if (e.rank == 3 && !e.used) throw Xslt30Module.raise(c, e.node, "XTSE3030", "the used package has no component " + e.local);
        }
    }

    /** The errors that need the modes: names of xsl:expose and xsl:accept without a component, and two modes with the same name. */
    // xml_xslt30_check_packages
    static void checkPackages(Compiler c)
    {
        Stylesheet s = c.s;
        for (Component k = s.first; k != null; k = k.next)
        {
            if (!isNamedComponent(k) || isParam(k)) continue;
            for (Expose e = k.pkg.exposes; e != null; e = e.next) if (rank(e, k.kind, k.name, k.arity) != 0) e.used = true;
        }
        for (Mode m = s.modes; m != null; m = m.next)
        {
            if (m.overrides != null) continue;
            for (Expose e = m.pkg.exposes; e != null; e = e.next) if (rank(e, Xslt30.C_MODE, m.name, 0) != 0) e.used = true;
        }
        for (Package p = s.top; p != null; p = p.next)
        {
            for (Expose e = p.exposes; e != null; e = e.next)
            {
                if (e.rank == 3 && !e.used) throw Xslt30Module.raise(c, e.node, "XTSE3020", "the package has no component " + e.local);
            }
        }
        for (Package u = s.top.next; u != null; u = u.next) checkAcceptedModes(c, u);
        for (Package p = s.top; p != null; p = p.next)
        {
            if (p.firstUsed == null) continue;
            for (Mode m = s.modes; m != null; m = m.next)
            {
                int[] count = new int[1];
                if (!isUnnamed(m.name) && seenMode(s, p, m.name, new int[1], count) != null && count[0] > 1)
                {
                    throw Xslt30Module.raise(c, null, "XTSE3050", "the package has two modes " + m.name.local());
                }
            }
        }
    }

    /** The component that xsl:original refers to in the component that is being compiled, or null and
        the code and message in error. */
    // xml_xslt30_original
    static Component original(Compiler c, int kind, String[] error)
    {
        Component k = c.component;
        if (k == null || k.overrides == null || k.kind != kind || k.original == null)
        {
            error[0] = kind == Xslt30.C_VARIABLE ? "XPST0008" : kind == Xslt30.C_FUNCTION ? "XPST0017" : "XTSE0650";
            error[1] = "xsl:original is only in a component in xsl:override";
            return null;
        }
        if (k.original.visibility == Xslt30.VIS_ABSTRACT)
        {
            error[0] = "XTSE3075";
            error[1] = "xsl:original refers to an abstract component";
            return null;
        }
        return k.original;
    }
}
