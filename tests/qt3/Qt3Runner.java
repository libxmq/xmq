/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.io.IOException;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

import org.libxmq.imp.xml.XmlAttr;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlDomApi;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.xml.XmlNs;
import org.libxmq.imp.xml.XmlParseException;
import org.libxmq.imp.xml.XmlParser;
import org.libxmq.imp.xml.xpath31.XPath31.Ast;
import org.libxmq.imp.xml.xpath31.XPath31.Expr;
import org.libxmq.imp.xml.xpath31.XPath31.Item;
import org.libxmq.imp.xml.xpath31.XPath31.Seq;
import org.libxmq.imp.xml.xpath31.XPath31.SeqType;
import org.libxmq.imp.xml.xpath31.XPath31.Settings;

/**
 * The runner of the W3C QT3 test suite for the XPath 3.1 evaluator of xmqj, a port of
 * tests/qt3/qt3_runner.c with the same results and details files, described there. It is
 * not part of the jar, tests/test_qt3j.sh compiles it against build/classes. The package is
 * that of the evaluator, whose classes are not public.
 *
 * Usage: Qt3Runner QT3_DIR TEST_SETS KNOWN_FAILURES RESULTS DETAILS AST
 *
 * AST is the details file of the C runner built with QT3_AST: the syntax trees or static
 * errors of every case. The evaluator is still being ported, so a case that is not
 * implemented is counted, but it is not unexpected.
 */
public final class Qt3Runner
{
    // QT3_NOW is the current time, so that the results can be compared with those of qt3_runner.c.
    private static final Long NOW = System.getenv("QT3_NOW") != null ? Long.valueOf(System.getenv("QT3_NOW")) * 1000 : null;

    /** An environment element and the directory that its file references are relative to. */
    private static final class Env
    {
        final XmlNode node;
        final String dir;

        Env(XmlNode node, String dir)
        {
            this.node = node;
            this.dir = dir;
        }
    }

    /** What is not a PASS. */
    private static final class Verdict
    {
        final String status;
        final String detail;

        Verdict(String status, String detail)
        {
            this.status = status;
            // The detail is cut to 511 bytes in C.
            this.detail = XPath31.cutBytes(detail, 511);
        }
    }

    /** The end of a case or an assertion with a verdict. */
    private static final class Stop extends Exception
    {
        private static final long serialVersionUID = 1;
        final transient Verdict verdict;

        Stop(String status, String detail)
        {
            super(detail, null, false, false);
            verdict = new Verdict(status, detail);
        }
    }

    /** The result of a test, or its error, and the test to evaluate it again in an assertion. */
    private static final class Outcome
    {
        Seq result;
        XPath31Error error;
        String expr;
        XmlNode context;
        Settings settings;
    }

    private int numPass, numFail, numWrongError, numNotImplemented, numSkip, numUnexpected;
    private PrintStream out, details, ast;

    private static PrintStream open(String file) throws IOException
    {
        return new PrintStream(new java.io.BufferedOutputStream(Files.newOutputStream(Paths.get(file)), 1 << 16), false, "UTF-8");
    }

    private static List<String> readLines(String file, boolean required) throws IOException
    {
        List<String> r = new ArrayList<>();
        Path p = Paths.get(file);
        if (!required && !Files.exists(p)) return r;
        for (String l : Files.readAllLines(p, StandardCharsets.UTF_8))
        {
            l = l.replaceAll("[ \r]+$", "");
            if (!l.isEmpty() && l.charAt(0) != '#') r.add(l);
        }
        return r;
    }

    /** The file: URI of a local path. */
    private static String fileUri(String path)
    {
        String abs;
        try
        {
            abs = Paths.get(path).toRealPath().toString();
        }
        catch (IOException e)
        {
            abs = path;
        }
        StringBuilder uri = new StringBuilder("file://");
        for (byte b : abs.getBytes(StandardCharsets.UTF_8))
        {
            int c = b & 0xff;
            boolean plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || "-._~/".indexOf(c) >= 0;
            if (plain) uri.append((char)c);
            else uri.append(String.format("%%%02X", c));
        }
        return uri.toString();
    }

    private static XmlDocument loadXml(String file)
    {
        try
        {
            return XmlParser.parse(Files.readAllBytes(Paths.get(file)), file, XmlParser.NOCDATA);
        }
        catch (XmlParseException e)
        {
            e.print();
            return null;
        }
        catch (IOException e)
        {
            return null;
        }
    }

    private static boolean named(XmlNode n, String name)
    {
        return XmlDomApi.nodeKind(n) == XmlDomApi.ELEMENT && XmlDomApi.nodeName(n).equals(name);
    }

    private static List<XmlNode> elements(XmlNode n)
    {
        List<XmlNode> r = new ArrayList<>();
        for (XmlNode c = XmlDomApi.nodeFirstChild(n); c != null; c = XmlDomApi.nodeNext(c))
        {
            if (XmlDomApi.nodeKind(c) == XmlDomApi.ELEMENT) r.add(c);
        }
        return r;
    }

    private static String attr(XmlNode e, String name)
    {
        XmlAttr a = XmlDomApi.nodeGetAttr(e, name, null);
        return a != null ? text(XmlDomApi.attrNode(a)) : null;
    }

    private static String text(XmlNode e)
    {
        String s = XmlDomApi.nodeStringValue(e);
        return s != null ? s : "";
    }

    private static Env findEnv(List<Env> a, List<Env> b, String name)
    {
        for (Env e : a) if (name.equals(attr(e.node, "name"))) return e;
        for (Env e : b) if (name.equals(attr(e.node, "name"))) return e;
        return null;
    }

    private static final Set<String> SPECS = new HashSet<>(Arrays.asList("XP31", "XP31+", "XP30+", "XP20+", "XP10+"));
    private static final Set<String> FEATURES = new HashSet<>(Arrays.asList(
        "higherOrderFunctions", "serialization", "simple-uca-fallback", "advanced-uca-fallback"));

    private static boolean integerSequenceSupported(String value)
    {
        int c = value.codePointAt(0);
        return XPath31Format.digitZero(c) != 0 || "AaiIwW\u0391\u03B1\u2460\u2474\u2488".indexOf(c) >= 0;
    }

    /** The dependencies of a test set or a case. */
    private static final class Applies
    {
        boolean applies = true;
        boolean hasSpec;
        boolean specOk = true;
        String reason = "";

        Applies(XmlNode parent)
        {
            for (XmlNode d : elements(parent))
            {
                if (!named(d, "dependency")) continue;
                String type = attr(d, "type"), value = attr(d, "value"), satisfied = attr(d, "satisfied");
                boolean want = satisfied == null || satisfied.equals("true");
                if (type == null || value == null) continue;
                if (type.equals("spec"))
                {
                    hasSpec = true;
                    specOk = false;
                    for (String s : value.split(" ")) specOk |= SPECS.contains(s);
                    if (!specOk) reason = "spec " + value;
                    continue;
                }
                boolean have;
                switch (type)
                {
                    case "feature": have = FEATURES.contains(value); break;
                    case "language":
                    case "default-language": have = value.equals("en"); break;
                    case "format-integer-sequence": have = integerSequenceSupported(value); break;
                    case "calendar": have = value.equals("AD") || value.equals("CE") || value.equals("ISO"); break;
                    case "limits": have = value.equals("year_lt_0"); break;
                    case "xml-version": have = value.contains("1.0"); break;
                    case "xsd-version": have = value.contains("1.1"); break;
                    case "unicode-normalization-form": have = true; break;
                    default: have = false; break;
                }
                if (have != want)
                {
                    reason = (want ? "" : "not ") + type + " " + value;
                    applies = false;
                    return;
                }
            }
        }
    }

    // Comparing items ////////////////////////////////////////////////////////////////////

    /** The name of the type of the item, as xp3_result_type. */
    private static String type(Item it)
    {
        return XPath31.typeName(it.t);
    }

    private static boolean isDecimalType(Item it)
    {
        return it.dec != null;
    }

    private static boolean isNumericType(Item it)
    {
        return it.dec != null || it.t == XPath31.DOUBLE || it.t == XPath31.FLOAT;
    }

    private static boolean isStringType(Item it)
    {
        return it.t == XPath31.STRING || it.t == XPath31.UNTYPED || it.t == XPath31.ANYURI;
    }

    private static double toDouble(Item it)
    {
        if (it.dec != null) return XPath31Decimal.toDouble(it.dec);
        // The text of an xs:float as a double, as qt3_runner.c does: 1.01 is not the value of the float.
        boolean isFloat = XPath31.primitive(it.t) == XPath31.FLOAT && !Double.isNaN(it.d) && !Double.isInfinite(it.d);
        return isFloat ? Double.parseDouble(XPath31.toString(it)) : it.d;
    }

    private static boolean itemsEqual(Item a, Item b, boolean nanEqual)
    {
        if (a.n != null || b.n != null) return a.n == b.n;
        String sa = XPath31.resultString(a), sb = XPath31.resultString(b);
        if (isNumericType(a) && isNumericType(b))
        {
            if (isDecimalType(a) && isDecimalType(b)) return sa.equals(sb);
            double x = toDouble(a), y = toDouble(b);
            if (Double.isNaN(x) && Double.isNaN(y)) return nanEqual;
            return x == y;
        }
        return ((isStringType(a) && isStringType(b)) || a.t == b.t) && sa.equals(sb);
    }

    // Assertions ////////////////////////////////////////////////////////////////////////////

    private static String resultText(Seq r, String sep)
    {
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < r.n(); i++)
        {
            if (i > 0) s.append(sep);
            Item it = r.get(i);
            s.append(it.n != null ? text(it.n) : XPath31.resultString(it));
        }
        return s.toString();
    }

    private static String normalizeSpace(String s)
    {
        return s.replaceAll("[ \t\r\n]+", " ").replaceAll("^ | $", "");
    }

    /** Evaluate an expected value of an assertion, without context. */
    private static Seq expectedValue(XmlNode a) throws Stop
    {
        String expr = text(a);
        try
        {
            return XPath31.evaluate(expr, null, null);
        }
        catch (XPath31Error e)
        {
            if (e.notImplemented) throw new Stop("NOTIMPL", "the expected value needs " + e.text);
            throw new Stop("FAIL", "the expected value " + expr + " fails: " + e.text);
        }
    }

    private static void escaped(StringBuilder b, String s)
    {
        b.append(s.replace("&", "&amp;").replace("<", "&lt;").replace("\"", "&quot;"));
    }

    private static String orEmpty(String s)
    {
        return s != null ? s : "";
    }

    /** Compare by code points, as strcmp compares UTF-8. */
    private static int compareStrings(String a, String b)
    {
        return Arrays.compareUnsigned(a.getBytes(StandardCharsets.UTF_8), b.getBytes(StandardCharsets.UTF_8));
    }

    /** A canonical text of the node that ignores prefixes and namespace declarations. */
    private static void canonicalNode(StringBuilder b, XmlNode n)
    {
        switch (XmlDomApi.nodeKind(n))
        {
            case XmlDomApi.DOCUMENT:
                for (XmlNode k = XmlDomApi.nodeFirstChild(n); k != null; k = XmlDomApi.nodeNext(k)) canonicalNode(b, k);
                break;
            case XmlDomApi.ELEMENT:
            {
                b.append("<Q{").append(orEmpty(XmlDomApi.nodeNsUri(n))).append('}').append(XmlDomApi.nodeName(n));
                List<String> attrs = new ArrayList<>();
                for (XmlAttr at : XmlDomApi.nodeAttrs(n))
                {
                    XmlNode an = XmlDomApi.attrNode(at);
                    StringBuilder ab = new StringBuilder(" Q{");
                    ab.append(orEmpty(XmlDomApi.nodeNsUri(an))).append('}').append(XmlDomApi.attrName(at)).append("=\"");
                    escaped(ab, text(an));
                    attrs.add(ab.append('"').toString());
                }
                Collections.sort(attrs, Qt3Runner::compareStrings);
                for (String s : attrs) b.append(s);
                b.append('>');
                for (XmlNode k = XmlDomApi.nodeFirstChild(n); k != null; k = XmlDomApi.nodeNext(k)) canonicalNode(b, k);
                b.append("</>");
                break;
            }
            case XmlDomApi.TEXT:
            case XmlDomApi.CDATA:
                escaped(b, orEmpty(XmlDomApi.nodeContent(n)));
                break;
            case XmlDomApi.COMMENT:
                b.append("<!--").append(orEmpty(XmlDomApi.nodeContent(n))).append("-->");
                break;
            case XmlDomApi.PI:
                b.append("<?").append(XmlDomApi.nodeName(n)).append(' ').append(orEmpty(XmlDomApi.nodeContent(n))).append("?>");
                break;
            default:
                break;
        }
    }

    /** assert-xml: the result serialized is the expected xml, compared as canonical texts. */
    private static void checkXml(XmlNode a, Seq r) throws Stop
    {
        if (attr(a, "file") != null) throw new Stop("NOTIMPL", "assert-xml with a file");
        String want = text(a);
        StringBuilder got = new StringBuilder();
        for (int i = 0; i < r.n(); i++)
        {
            Item it = r.get(i);
            if (it.n != null) canonicalNode(got, it.n);
            else
            {
                if (i > 0 && r.get(i - 1).n == null) got.append(' ');
                escaped(got, XPath31.resultString(it));
            }
        }
        // The expected value is a sequence of nodes, parsed inside a wrapper element.
        XmlDocument doc;
        try
        {
            doc = XmlParser.parse(("<qt3-wrap>" + want + "</qt3-wrap>").getBytes(StandardCharsets.UTF_8), "", XmlParser.NOCDATA);
        }
        catch (XmlParseException e)
        {
            throw new Stop("FAIL", "the expected xml does not parse: " + want);
        }
        StringBuilder exp = new StringBuilder();
        XmlNode w = XmlDomApi.domRootElement(doc);
        // Whitespace between the expected nodes only lays out the catalog, when there are
        // elements it is not part of the value.
        boolean hasElement = !elements(w).isEmpty();
        for (XmlNode k = XmlDomApi.nodeFirstChild(w); k != null; k = XmlDomApi.nodeNext(k))
        {
            if (hasElement && XmlDomApi.nodeKind(k) == XmlDomApi.TEXT &&
                normalizeSpace(orEmpty(XmlDomApi.nodeContent(k))).isEmpty()) continue;
            canonicalNode(exp, k);
        }
        if (!exp.toString().equals(got.toString())) throw new Stop("FAIL", "expected xml " + exp + " got " + got);
    }

    private static boolean isBoolean(Seq r, String value)
    {
        return r.n() == 1 && r.get(0).t == XPath31.BOOLEAN && XPath31.toString(r.get(0)).equals(value);
    }

    /** Evaluate before (the test) after, whether it gives true. */
    private static boolean evaluateAround(Outcome o, String before, String after) throws Stop
    {
        try
        {
            // A newline ends a comment that the test might end with.
            return isBoolean(XPath31.evaluate(before + o.expr + "\n" + after, o.context, o.settings), "true");
        }
        catch (XPath31Error e)
        {
            if (e.notImplemented) throw new Stop("NOTIMPL", e.text);
            throw new Stop("FAIL", "the assertion fails with " + e.code + " " + e.text);
        }
    }

    private static void checkValue(XmlNode a, Outcome o) throws Stop
    {
        if (o.result == null)
        {
            if (o.error.notImplemented) throw new Stop("NOTIMPL", o.error.text);
            throw new Stop("FAIL", "error " + o.error.code + " " + o.error.text);
        }
        String name = XmlDomApi.nodeName(a);
        Seq r = o.result;
        int size = r.n();
        String want = text(a);
        switch (name)
        {
            case "assert-true":
            case "assert-false":
                want = name.equals("assert-true") ? "true" : "false";
                if (!isBoolean(r, want)) throw new Stop("FAIL", "expected " + want + " got " + resultText(r, " "));
                return;
            case "assert-empty":
                if (size != 0) throw new Stop("FAIL", "expected an empty sequence");
                return;
            case "assert-count":
                if (!want.equals("" + size)) throw new Stop("FAIL", "expected count " + want + " got " + size);
                return;
            case "assert-string-value":
            {
                String got = resultText(r, " ");
                if ("true".equals(attr(a, "normalize-space")))
                {
                    want = normalizeSpace(want);
                    got = normalizeSpace(got);
                }
                if (!want.equals(got)) throw new Stop("FAIL", "expected string \"" + want + "\" got \"" + got + "\"");
                return;
            }
            case "assert-eq":
            {
                // The result eq the expected value, or both are NaN.
                if (evaluateAround(o, "(", ") eq (" + want + ")")) return;
                Seq e = expectedValue(a);
                if (size == 1 && e.n() == 1 && itemsEqual(r.get(0), e.get(0), true)) return;
                throw new Stop("FAIL", "expected " + want + " got " + resultText(r, ", "));
            }
            case "assert-deep-eq":
            {
                boolean ok = true;
                boolean functions = false;
                for (int i = 0; i < size; i++) functions |= type(r.get(i)).contains("(*)");
                // Maps and arrays are compared by fn:deep-equal of the evaluator.
                if (functions) ok = evaluateAround(o, "deep-equal((", "), (" + want + "))");
                else
                {
                    Seq e = expectedValue(a);
                    ok = e.n() == size;
                    for (int i = 0; ok && i < size; i++) ok = itemsEqual(r.get(i), e.get(i), true);
                }
                if (!ok) throw new Stop("FAIL", "expected " + want + " got " + resultText(r, ", "));
                return;
            }
            case "assert-permutation":
            {
                // The same items as the expected sequence in any order.
                Seq e = expectedValue(a);
                boolean ok = e.n() == size;
                boolean[] used = new boolean[size];
                for (int i = 0; ok && i < size; i++)
                {
                    boolean found = false;
                    for (int j = 0; j < size && !found; j++)
                    {
                        if (!used[j] && itemsEqual(r.get(i), e.get(j), true)) used[j] = found = true;
                    }
                    ok = found;
                }
                if (!ok) throw new Stop("FAIL", "expected a permutation of " + want + " got " + resultText(r, ", "));
                return;
            }
            case "assert":
                // The effective boolean value of an expression over $result.
                if (evaluateAround(o, "let $result := (", ") return boolean(" + want + ")")) return;
                throw new Stop("FAIL", "the assertion " + want + " does not hold");
            case "assert-xml":
                checkXml(a, r);
                return;
            case "assert-type":
                if (evaluateAround(o, "(", ") instance of " + want)) return;
                throw new Stop("FAIL", "expected type " + want + " got " + (size == 1 ? type(r.get(0)) : "a sequence"));
            default:
                throw new Stop("NOTIMPL", "the assertion " + name);
        }
    }

    private static void check(XmlNode a, Outcome o) throws Stop
    {
        switch (XmlDomApi.nodeName(a))
        {
            case "error":
            {
                String code = attr(a, "code");
                if (o.result != null) throw new Stop("FAIL", "expected error " + code);
                if (o.error.notImplemented) throw new Stop("NOTIMPL", o.error.text);
                // The error has only the local part of its code: Q{}USER9999 is USER9999.
                if (code != null && code.startsWith("Q{") && code.indexOf('}') >= 0) code = code.substring(code.indexOf('}') + 1);
                if (code == null || code.equals("*") || code.equals(o.error.code)) return;
                throw new Stop("WRONG_ERROR", "expected " + code + " got " + o.error.code);
            }
            case "all-of":
                for (XmlNode c : elements(a)) check(c, o);
                return;
            case "any-of":
            {
                Stop first = null;
                for (XmlNode c : elements(a))
                {
                    try
                    {
                        check(c, o);
                        return;
                    }
                    catch (Stop s)
                    {
                        if (first == null) first = s;
                    }
                }
                throw first;
            }
            case "not":
                try
                {
                    check(elements(a).get(0), o);
                }
                catch (Stop s)
                {
                    if (s.verdict.status.equals("NOTIMPL")) throw s;
                    return;
                }
                throw new Stop("FAIL", "the assertion in not holds");
            default:
                checkValue(a, o);
        }
    }

    // Details ////////////////////////////////////////////////////////////////////////////////

    /** The text on one line, a long one as its length in bytes and its FNV-1a hash. */
    static String oneLine(String s)
    {
        byte[] b = s.getBytes(StandardCharsets.UTF_8);
        if (b.length > 400)
        {
            long h = 0xcbf29ce484222325L;
            for (byte x : b) h = (h ^ (x & 0xff)) * 1099511628211L;
            return String.format("#%d:%016x", b.length, h);
        }
        return s.replace("\\", "\\\\").replace("\n", "\\n").replace("\r", "\\r");
    }

    static String errorText(XPath31Error e)
    {
        if (e.notImplemented) return "N " + oneLine(e.text);
        return "E " + e.code + " " + e.line + ":" + e.col + " " + oneLine(e.text);
    }

    private static String resultDetails(Seq r)
    {
        StringBuilder b = new StringBuilder("R ").append(r.n());
        for (Item it : r.it)
        {
            b.append(" (").append(type(it)).append(' ');
            if (it.n != null)
            {
                StringBuilder c = new StringBuilder();
                canonicalNode(c, it.n);
                b.append(oneLine(c.toString()));
            }
            else b.append(oneLine(XPath31.resultString(it)));
            b.append(')');
        }
        return b.toString();
    }

    // The syntax tree as text, the same as tests/qt3/ast_text.c.

    private static void astName(StringBuilder b, String uri, String local)
    {
        b.append("Q{").append(orEmpty(uri)).append('}').append(local != null ? local : "*");
    }

    static void astSeqtype(StringBuilder b, SeqType t)
    {
        if (t == null)
        {
            b.append("[-]");
            return;
        }
        b.append('[').append(t.kind);
        if (t.atomic != 0) b.append(" t").append(t.atomic);
        if (t.occurrence != 0) b.append(' ').append(t.occurrence);
        if (t.any) b.append(" any");
        if (t.test != null) astNode(b, t.test);
        for (SeqType p : t.params) astSeqtype(b, p);
        if (t.ret != null)
        {
            b.append(" ret");
            astSeqtype(b, t.ret);
        }
        b.append(']');
    }

    static void astNode(StringBuilder b, Ast a)
    {
        astNode(b, a, true);
    }

    private static void astNode(StringBuilder b, Ast a, boolean kids)
    {
        if (a == null)
        {
            b.append("(-)");
            return;
        }
        b.append('(').append(a.kind);
        if (a.op != 0) b.append(" o").append(a.op);
        if (a.kind == XPath31.XA_STEP) b.append(" t").append(a.test);
        if (a.str != null) b.append(" \"").append(a.str).append('"');
        if (a.kind == XPath31.XA_INTEGER || a.kind == XPath31.XA_DECIMAL) b.append(' ').append(XPath31.decimalToString(a.dec));
        if (a.kind == XPath31.XA_DOUBLE) b.append(' ').append(XPath31.doubleToString(a.d, false));
        if (a.uri != null || a.local != null) astName(b, a.uri, a.local);
        if (a.wildcardUri) b.append(" *uri");
        if (a.wildcardLocal) b.append(" *local");
        if (a.never) b.append(" never");
        if (a.type != 0) b.append(" type").append(a.type);
        if (a.optional) b.append(" optional");
        if (a.list) b.append(" list");
        if (a.slot != 0) b.append(" slot").append(a.slot);
        if (a.captured) b.append(" captured");
        if (a.kind == XPath31.XA_FUNCTION_REF) b.append(" #").append(a.arity);
        if (a.prefix != null) b.append(' ').append(a.prefix).append(':');
        if (a.inParentheses) b.append(" parentheses");
        if (a.abbreviated) b.append(" abbreviated");
        if (a.hasTypeName) b.append(" typename");
        if (a.anyPosition) b.append(" anyposition");
        if (a.elementTest != null) astNode(b, a.elementTest);
        if (a.seqtype != null) astSeqtype(b, a.seqtype);
        if (a.kind == XPath31.XA_INLINE)
        {
            b.append(" slots").append(a.numSlots);
            for (SeqType p : a.paramTypes) astSeqtype(b, p);
            for (int i = 0; i < a.captures.size(); i++)
            {
                astName(b, a.captureNames.get(i).uri, a.captureNames.get(i).local);
                astNode(b, a.captures.get(i));
            }
        }
        if (a.call != null)
        {
            // The arguments of a function reference are only placeholders.
            b.append(" call");
            astNode(b, a.call, false);
        }
        if (kids) for (Ast k : a.kids) astNode(b, k);
        b.append(')');
    }

    /** The compiled expression or type, for tests/xslt30/ModuleText.java. */
    public static String exprText(Expr e)
    {
        StringBuilder b = new StringBuilder("slots").append(e.numSlots);
        if (e.ast != null) astNode(b, e.ast);
        if (e.type != null) astSeqtype(b, e.type);
        return b.toString();
    }

    private static String astDetails(String expr, Settings settings)
    {
        try
        {
            Expr e = XPath31.compileWithVariables(expr, settings);
            StringBuilder b = new StringBuilder("slots").append(e.numSlots);
            astNode(b, e.ast);
            return "A " + oneLine(b.toString());
        }
        catch (XPath31Error e)
        {
            return errorText(e);
        }
    }

    // Running ////////////////////////////////////////////////////////////////////////////////

    /** The uri and local of the QName with the namespaces in scope on e, null when the
        prefix is not declared. */
    private static String[] resolveQName(XmlNode e, String name)
    {
        int colon = name.indexOf(':');
        if (colon < 0) return new String[] { null, name };
        XmlNs ns = XmlDomApi.nsLookupPrefix(e, name.substring(0, colon));
        return ns != null ? new String[] { XmlDomApi.nsHref(ns), name.substring(colon + 1) } : null;
    }

    private static int firstCodePoint(XmlNode e, String name, int otherwise)
    {
        String v = attr(e, name);
        return v != null && !v.isEmpty() ? v.codePointAt(0) : otherwise;
    }

    private static XPath31.NamedDecimalFormat readDecimalFormat(XmlNode e)
    {
        XPath31.NamedDecimalFormat d = new XPath31.NamedDecimalFormat();
        String name = attr(e, "name");
        if (name != null)
        {
            String[] q = resolveQName(e, name);
            // C keeps the local name also when the prefix is not declared.
            d.uri = q != null ? q[0] : null;
            d.local = q != null ? q[1] : name.substring(name.indexOf(':') + 1);
        }
        XPath31Format.DecimalFormat f = d.format;
        f.decimalSeparator = firstCodePoint(e, "decimal-separator", f.decimalSeparator);
        f.groupingSeparator = firstCodePoint(e, "grouping-separator", f.groupingSeparator);
        f.exponentSeparator = firstCodePoint(e, "exponent-separator", f.exponentSeparator);
        f.minusSign = firstCodePoint(e, "minus-sign", f.minusSign);
        f.percent = firstCodePoint(e, "percent", f.percent);
        f.perMille = firstCodePoint(e, "per-mille", f.perMille);
        f.zeroDigit = firstCodePoint(e, "zero-digit", f.zeroDigit);
        f.digit = firstCodePoint(e, "digit", f.digit);
        f.patternSeparator = firstCodePoint(e, "pattern-separator", f.patternSeparator);
        if (attr(e, "infinity") != null) f.infinity = attr(e, "infinity");
        if (attr(e, "NaN") != null) f.nan = attr(e, "NaN");
        return d;
    }

    private static final Set<String> NOTES = new HashSet<>(Arrays.asList("description", "created", "modified"));

    /** Set up the settings from the environment, returns the new context document or the old one. */
    private static XmlDocument setupEnv(Env env, XmlDocument context, Settings settings) throws Stop
    {
        List<String[]> nss = new ArrayList<>();
        settings.namespaces = new String[0][];
        for (XmlNode e : elements(env.node))
        {
            String n = XmlDomApi.nodeName(e);
            String uri = attr(e, "uri"), file = attr(e, "file"), prefix = attr(e, "prefix"), name = attr(e, "name");
            if (NOTES.contains(n)) continue;
            if (n.equals("source"))
            {
                String role = attr(e, "role");
                // A source without a role or a URI is not used.
                if (role == null && uri == null) continue;
                if (file == null || (role != null && !role.equals(".") && !role.startsWith("$")))
                {
                    throw new Stop("NOTIMPL", "the source " + (role != null ? role : "without a role"));
                }
                String path = env.dir + "/" + file;
                if (role == null)
                {
                    // A document that only fn:doc reads.
                    settings.resources.add(resource(uri, path));
                    continue;
                }
                XmlDocument doc = loadXml(path);
                if (doc == null) throw new Stop("FAIL", "cannot load " + path);
                // The document URI is the uri of the source, or the file.
                XmlDomApi.domSetUrl(doc, uri != null ? uri : fileUri(path));
                if (role.equals("."))
                {
                    context = doc;
                    continue;
                }
                XPath31.Variable var = new XPath31.Variable();
                var.local = role.substring(1);
                var.node = XmlDomApi.domDocument(doc);
                // The order of the trees, the same as in qt3_runner.c.
                XmlDomApi.nodeSetLine(var.node, -1000000 - settings.variables.size());
                settings.variables.add(var);
            }
            else if (n.equals("static-base-uri") && uri != null)
            {
                settings.baseUri = uri.equals("#UNDEFINED") ? null : uri;
            }
            else if (n.equals("collection"))
            {
                XPath31.Collection col = new XPath31.Collection();
                col.uri = uri != null ? uri : "";
                for (XmlNode k : elements(e))
                {
                    String kn = XmlDomApi.nodeName(k);
                    if (NOTES.contains(kn)) continue;
                    if (!kn.equals("source") || attr(k, "file") == null) throw new Stop("NOTIMPL", "the collection with a " + kn);
                    String path = env.dir + "/" + attr(k, "file");
                    col.items.add(resource(attr(k, "uri") != null ? attr(k, "uri") : fileUri(path), path));
                }
                settings.collections.add(col);
            }
            else if (n.equals("namespace") && prefix != null && prefix.isEmpty())
            {
                settings.defaultElementNamespace = uri;
            }
            else if (n.equals("namespace"))
            {
                nss.add(new String[] { prefix, uri });
                settings.namespaces = nss.toArray(new String[0][]);
            }
            else if (n.equals("param") && name != null && attr(e, "select") != null)
            {
                String[] q = resolveQName(e, name);
                if (q == null) throw new Stop("FAIL", "the prefix of the param " + name + " is not declared");
                XPath31.Variable var = new XPath31.Variable();
                var.uri = q[0];
                var.local = q[1];
                var.select = attr(e, "select");
                settings.variables.add(var);
            }
            else if (n.equals("schema"))
            {
                // Not schema aware, see the C runner.
                continue;
            }
            else if (n.equals("resource") && uri != null && file != null)
            {
                settings.resources.add(resource(uri, env.dir + "/" + file));
            }
            else if (n.equals("collation") && uri != null)
            {
                settings.collationAliases = new String[][]
                {
                    {
                        "http://www.w3.org/2010/09/qt-fots-catalog/collation/caseblind",
                        "http://www.w3.org/2013/collation/UCA?strength=secondary",
                    },
                };
                if ("true".equals(attr(e, "default"))) settings.defaultCollation = uri;
            }
            else if (n.equals("decimal-format"))
            {
                settings.decimalFormats.add(readDecimalFormat(e));
            }
            else throw new Stop("NOTIMPL", "the environment element " + n);
        }
        return context;
    }

    private static XPath31.Resource resource(String uri, String file)
    {
        XPath31.Resource r = new XPath31.Resource();
        r.uri = uri;
        r.file = file;
        return r;
    }

    private void evaluateCase(String key, XmlNode tc, List<Env> setEnvs, List<Env> catEnvs, String setDir, boolean applies) throws Stop
    {
        Settings settings = new Settings();
        settings.now = NOW;
        settings.randomSeed = System.getenv("QT3_NOW") != null ? Long.valueOf(System.getenv("QT3_NOW")) : null;
        // Without a static-base-uri in the environment the static base URI is the directory
        // of the test set.
        settings.baseUri = fileUri(setDir) + "/";
        XmlDocument context = null;
        XmlNode test = null, result = null;
        for (XmlNode e : elements(tc))
        {
            if (named(e, "test")) test = e;
            if (named(e, "result")) result = e;
            if (!named(e, "environment")) continue;
            String ref = attr(e, "ref");
            Env env = ref != null ? findEnv(setEnvs, catEnvs, ref) : new Env(e, setDir);
            if (env == null) throw new Stop("NOTIMPL", "the environment " + ref + " is not found");
            context = setupEnv(env, context, settings);
        }
        if (test != null && attr(test, "file") != null) throw new Stop("NOTIMPL", "a test in a file");
        if (test == null || result == null) return;
        String expr = text(test);
        ast.println(key + " " + astDetails(expr, settings));
        if (!applies) return;
        Outcome o = new Outcome();
        o.expr = expr;
        o.context = context != null ? XmlDomApi.domDocument(context) : null;
        o.settings = settings;
        try
        {
            o.result = XPath31.evaluate(expr, o.context, settings);
            details.println(key + " " + resultDetails(o.result));
        }
        catch (XPath31Error e)
        {
            o.error = e;
            details.println(key + " " + errorText(e));
        }
        check(elements(result).get(0), o);
    }

    private void runCase(String key, XmlNode tc, List<Env> setEnvs, List<Env> catEnvs, String setDir, Applies set, Set<String> known)
    {
        Applies c = new Applies(tc);
        boolean caseApplies = c.applies;
        boolean setApplies = set.applies && set.specOk;
        if (c.hasSpec)
        {
            // A spec dependency of the case replaces the one of the test set.
            if (!c.specOk) caseApplies = false;
            else if (!setApplies && set.reason.startsWith("spec ")) setApplies = true;
        }
        boolean applies = setApplies && caseApplies;
        Verdict v = new Verdict("PASS", "");
        try
        {
            evaluateCase(key, tc, setEnvs, catEnvs, setDir, applies);
        }
        catch (Stop s)
        {
            v = s.verdict;
        }
        if (!applies) v = new Verdict("SKIP", !caseApplies ? c.reason : set.reason);
        boolean pass = v.status.equals("PASS"), skip = v.status.equals("SKIP"), notImplemented = v.status.equals("NOTIMPL");
        if (pass) numPass++;
        else if (skip) numSkip++;
        else if (notImplemented) numNotImplemented++;
        else if (v.status.equals("WRONG_ERROR")) numWrongError++;
        else numFail++;
        out.println(key + " " + v.status + (v.detail.isEmpty() ? "" : " " + v.detail));
        boolean listed = known.contains(key);
        if (listed && (pass || skip))
        {
            System.out.println("UNEXPECTED: " + key + " is listed as a known failure but is " + v.status + ", remove it from the list");
            numUnexpected++;
        }
        if (!listed && !pass && !skip && !notImplemented)
        {
            System.out.println("UNEXPECTED: " + key + " " + v.status + " " + v.detail);
            numUnexpected++;
        }
    }

    private static List<Env> environments(XmlNode root, String dir)
    {
        List<Env> r = new ArrayList<>();
        for (XmlNode e : elements(root)) if (named(e, "environment")) r.add(new Env(e, dir));
        return r;
    }

    private int run(String[] args) throws IOException
    {
        String qt3 = args[0];
        List<String> sets = readLines(args[1], true);
        Set<String> known = new HashSet<>(readLines(args[2], false));
        out = open(args[3]);
        details = open(args[4]);
        ast = open(args[5]);
        XmlDocument catalog = loadXml(qt3 + "/catalog.xml");
        if (catalog == null)
        {
            System.err.println("Qt3Runner: cannot load " + qt3 + "/catalog.xml");
            return 2;
        }
        XmlNode root = XmlDomApi.domRootElement(catalog);
        List<Env> catEnvs = environments(root, qt3);
        for (String set : sets)
        {
            String file = null;
            for (XmlNode e : elements(root)) if (named(e, "test-set") && set.equals(attr(e, "name"))) file = attr(e, "file");
            XmlDocument ts = file != null ? loadXml(qt3 + "/" + file) : null;
            if (ts == null)
            {
                System.err.println("Qt3Runner: cannot load the test set " + set);
                return 2;
            }
            String path = qt3 + "/" + file;
            String setDir = path.substring(0, path.lastIndexOf('/'));
            XmlNode setRoot = XmlDomApi.domRootElement(ts);
            Applies applies = new Applies(setRoot);
            List<Env> setEnvs = environments(setRoot, setDir);
            for (XmlNode e : elements(setRoot))
            {
                if (named(e, "test-case")) runCase(set + " " + attr(e, "name"), e, setEnvs, catEnvs, setDir, applies, known);
            }
        }
        out.close();
        details.close();
        ast.close();
        System.out.println("QT3: " + numPass + " passed, " + numFail + " failed, " + numWrongError + " wrong error, " +
                           numNotImplemented + " not implemented, " + numSkip + " skipped, " + numUnexpected + " unexpected");
        return numUnexpected > 0 ? 1 : 0;
    }

    public static void main(String[] args) throws Exception
    {
        if (args.length != 6)
        {
            System.err.println("Usage: Qt3Runner QT3_DIR TEST_SETS KNOWN_FAILURES RESULTS DETAILS AST");
            System.exit(2);
        }
        int[] rc = { 2 };
        // The nesting limit of the evaluator needs a large stack.
        Thread t = new Thread(null, () ->
        {
            try
            {
                rc[0] = new Qt3Runner().run(args);
            }
            catch (IOException e)
            {
                System.err.println("Qt3Runner: " + e);
            }
        }, "qt3", 512L << 20);
        t.start();
        t.join();
        System.exit(rc[0]);
    }
}
