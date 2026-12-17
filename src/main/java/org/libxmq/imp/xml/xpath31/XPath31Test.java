/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

import org.libxmq.imp.xml.xpath31.XPath31Decimal.Dec;

/**
 * Compares the XPath 3.1 values of the Java port with the cases that the C implementation
 * wrote to tests/xpath31_values.txt (written by tests/gen_xpath31_values.c): casts between
 * all the atomic types, the printing of doubles and floats, decimal arithmetic and the
 * effective boolean value.
 */
public final class XPath31Test
{
    private XPath31Test()
    {
    }

    private static String unescape(String s)
    {
        if (s.indexOf('\\') < 0) return s;
        StringBuilder r = new StringBuilder();
        for (int i = 0; i < s.length(); i++)
        {
            char ch = s.charAt(i);
            if (ch == '\\' && i + 1 < s.length())
            {
                char n = s.charAt(++i);
                r.append(n == 't' ? '\t' : n == 'n' ? '\n' : n == 'r' ? '\r' : n);
            }
            else r.append(ch);
        }
        return r.toString();
    }

    private static int type(String localName)
    {
        String name = "xs:" + localName;
        for (int t = 0; t < XPath31.NUM_TYPES; t++)
        {
            if (XPath31.typeName(t).equals(name)) return t;
        }
        throw new IllegalArgumentException("unknown type " + name);
    }

    /** xs:to("value"), the constructor function on a string literal. */
    private static XPath31.Item construct(XPath31.Static st, String value, int to)
    {
        return XPath31.castOrRaise(st, XPath31.stringItem(XPath31.STRING, value), to);
    }

    private static String result(XPath31.Item it)
    {
        return XPath31.typeName(it.t) + "\t" + XPath31.toString(it);
    }

    private static XPath31.Item arith(XPath31.Static st, String op, String a, String b)
    {
        XPath31.Item x = construct(st, a, XPath31.DECIMAL);
        XPath31.Item y = construct(st, b, XPath31.DECIMAL);
        Dec[] r = new Dec[1];
        int status;
        boolean integers = XPath31.isInteger(x.t) && XPath31.isInteger(y.t);
        switch (op)
        {
        case "+": status = XPath31Decimal.add(x.dec, y.dec, r); break;
        case "-": status = XPath31Decimal.sub(x.dec, y.dec, r); break;
        case "*": status = XPath31Decimal.mul(x.dec, y.dec, r); break;
        case "div": status = XPath31Decimal.div(x.dec, y.dec, r); integers = false; break;
        case "idiv": status = XPath31Decimal.idiv(x.dec, y.dec, r); integers = true; break;
        case "mod": status = XPath31Decimal.mod(x.dec, y.dec, r); break;
        default: throw new IllegalArgumentException(op);
        }
        // As xp3_arith_decimal.
        if (status == XPath31Decimal.DEC_DIV_ZERO) throw XPath31.raise("FOAR0001", (op.equals("mod") ? "modulus" : "division") + " by zero");
        if (status == XPath31Decimal.DEC_OVERFLOW)
        {
            throw XPath31.raise("FOAR0002", "the result of " + XPath31.toString(x) + " " + op + " " + XPath31.toString(y) + " does not fit in 38 digits");
        }
        return XPath31.decItem(integers ? XPath31.INTEGER : XPath31.DECIMAL, r[0]);
    }

    private static String evaluate(XPath31.Static st, String[] f)
    {
        try
        {
            switch (f[0])
            {
            case "C": return result(construct(st, unescape(f[1]), type(f[2])));
            case "CC": return result(XPath31.castOrRaise(st, construct(st, unescape(f[1]), type(f[2])), type(f[3])));
            case "B": return "xs:boolean\t" + (XPath31.ebv(XPath31.seq1(construct(st, unescape(f[1]), type(f[2])))) ? "true" : "false");
            case "D": return result(construct(st, f[1], XPath31.DOUBLE));
            case "F": return result(construct(st, f[1], XPath31.FLOAT));
            case "A": return result(arith(st, f[1], f[2], f[3]));
            default: throw new IllegalArgumentException("unknown case " + f[0]);
            }
        }
        catch (XPath31Error e)
        {
            return "!" + e.code + "\t" + e.text;
        }
    }

    private static int fields(String kind)
    {
        switch (kind)
        {
        case "C": case "B": return 3;
        case "CC": case "A": return 4;
        default: return 2;
        }
    }

    /**
     * Run every case of the file and print the differences.
     * @param file the case file, tests/xpath31_values.txt
     * @return the number of failed cases, 0 when all agree with C
     * @throws IOException if the file cannot be read
     */
    public static int run(Path file) throws IOException
    {
        List<String> lines = Files.readAllLines(file, StandardCharsets.UTF_8);
        XPath31.Static st = new XPath31.Static();
        int failed = 0, n = 0;
        for (String line : lines)
        {
            if (line.isEmpty()) continue;
            String[] f = line.split("\t", -1);
            int k = fields(f[0]);
            StringBuilder expected = new StringBuilder();
            for (int i = k; i < f.length; i++)
            {
                if (i > k) expected.append('\t');
                expected.append(f[i]);
            }
            String exp = unescape(expected.toString());
            String got;
            try
            {
                got = evaluate(st, f);
            }
            catch (RuntimeException e)
            {
                got = "exception " + e;
            }
            n++;
            if (!got.equals(exp))
            {
                if (failed < 50) System.out.println("XPath31Test FAIL " + line + "\n    got      " + got);
                failed++;
            }
        }
        System.out.println("XPath31Test " + (n - failed) + " of " + n + " values agree with C");
        return failed;
    }

    /**
     * Run the cases of the file given as the argument, default tests/xpath31_values.txt.
     * @param args the case file
     * @throws IOException if the file cannot be read
     */
    public static void main(String[] args) throws IOException
    {
        int failed = run(Path.of(args.length > 0 ? args[0] : "tests/xpath31_values.txt"));
        System.exit(failed == 0 ? 0 : 1);
    }
}
