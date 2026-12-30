/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

/**
 * The collations of select3 (F&amp;O 3.1 5.3), a port of xml_xpath31_collation.c: the codepoint
 * collation, the HTML ASCII case insensitive collation and the UCA collation with its
 * parameters. So far only the collation URIs, that the compiler checks.
 */
final class XPath31Collation
{
    static final String CODEPOINT = "http://www.w3.org/2005/xpath-functions/collation/codepoint";
    static final String HTML_ASCII = "http://www.w3.org/2005/xpath-functions/collation/html-ascii-case-insensitive";
    static final String UCA = "http://www.w3.org/2013/collation/UCA";

    // Xp3CollationKind
    static final int KIND_CODEPOINT = 0;
    static final int KIND_HTML_ASCII = 1;
    static final int KIND_UCA = 2;

    // xp3_uca_version
    static final String UCA_VERSION = "15.1.0";

    int kind;
    int strength = 3;     // 1 primary, 2 secondary, 3 tertiary, 4 quaternary, 5 identical.
    int maxVariable = 1;  // 0 space, 1 punct, 2 symbol, 3 currency.
    int alternate;        // 0 non-ignorable, 1 shifted, 2 blanked.
    boolean backwards;    // The secondary weights are compared from the end.
    boolean caseLevel;    // A level of the case (upper or lower) after the secondary level.
    int caseFirst;        // 0 the DUCET order, 1 lower first, 2 upper first.
    boolean numeric;      // A run of decimal digits collates as its number.

    private XPath31Collation()
    {
    }

    // xp3_coll_root_language
    private static boolean rootLanguage(String lang)
    {
        return lang.isEmpty() || lang.equals("en") || lang.startsWith("en-") || lang.equals("und") || lang.equals("root");
    }

    private static int indexOf(String[] names, String v)
    {
        for (int i = 0; i < names.length; i++) if (names[i].equals(v)) return i;
        return -1;
    }

    private static final String[] STRENGTHS = { "primary", "secondary", "tertiary", "quaternary", "identical" };
    private static final String[] DIGITS = { "1", "2", "3", "4", "5" };
    private static final String[] VARIABLES = { "space", "punct", "symbol", "currency" };
    private static final String[] ALTERNATES = { "non-ignorable", "shifted", "blanked" };

    /** Parse the absolute collation URI. Raises FOCH0002 when the collation is not supported. A
        UCA parameter that is unknown or has a value that is not supported is ignored with
        fallback=yes (the default) and is an error with fallback=no. */
    // xp3_collation_parse
    static XPath31Collation parse(String uri)
    {
        XPath31Collation out = new XPath31Collation();
        if (uri.equals(CODEPOINT))
        {
            out.kind = KIND_CODEPOINT;
            return out;
        }
        if (uri.equals(HTML_ASCII))
        {
            out.kind = KIND_HTML_ASCII;
            return out;
        }
        int base = UCA.length();
        if (!uri.startsWith(UCA) || (uri.length() > base && uri.charAt(base) != '?'))
        {
            throw XPath31.raise("FOCH0002", "the collation " + uri + " is not supported");
        }
        out.kind = KIND_UCA;
        String q = uri.length() > base ? uri.substring(base + 1) : "";
        // The first pass finds fallback, which decides what an unsupported parameter is.
        boolean fallback = true;
        for (int pass = 0; pass < 2; pass++)
        {
            int p = 0;
            while (p < q.length())
            {
                int semi = q.indexOf(';', p);
                String param = q.substring(p, semi < 0 ? q.length() : semi);
                int eq = param.indexOf('=');
                String key = eq < 0 ? param : param.substring(0, eq);
                String v = eq < 0 ? "" : param.substring(eq + 1);
                boolean yes = v.equals("yes");
                boolean ok = true;
                if (key.equals("fallback"))
                {
                    ok = yes || v.equals("no");
                    if (pass == 0 && v.equals("no")) fallback = false;
                }
                else if (pass == 1)
                {
                    ok = out.parameter(key, v);
                }
                if (!ok && (pass == 0 || !fallback))
                {
                    throw XPath31.raise("FOCH0002", param + " is not supported in the collation " + uri);
                }
                p += param.length() + 1;
            }
        }
        return out;
    }

    /** Set the parameter, false when it is unknown or has a value that is not supported. */
    private boolean parameter(String key, String v)
    {
        boolean yes = v.equals("yes");
        int i;
        switch (key)
        {
            case "lang":
                return rootLanguage(v);
            case "version":
                return v.equals(UCA_VERSION);
            case "strength":
                i = Math.max(indexOf(STRENGTHS, v), indexOf(DIGITS, v));
                if (i < 0) return false;
                strength = i + 1;
                return true;
            case "maxVariable":
                i = indexOf(VARIABLES, v);
                if (i < 0) return false;
                maxVariable = i;
                return true;
            case "alternate":
                i = indexOf(ALTERNATES, v);
                if (i < 0) return false;
                alternate = i;
                return true;
            case "caseFirst":
                if (v.equals("lower")) caseFirst = 1;
                else if (v.equals("upper")) caseFirst = 2;
                else return false;
                return true;
            case "backwards":
            case "caseLevel":
            case "numeric":
            case "normalization":
                if (!yes && !v.equals("no")) return false;
                if (key.equals("backwards")) backwards = yes;
                else if (key.equals("caseLevel")) caseLevel = yes;
                else if (key.equals("numeric")) numeric = yes;
                // The text is always normalized (NFD), normalization=no gives the same result.
                return true;
            case "reorder":
                // Only the default order of the script groups.
                return v.isEmpty() || v.equals("default");
            default:
                return false;
        }
    }
}
