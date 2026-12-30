/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.libxmq.imp.xml.XmlChars;
import org.libxmq.imp.xml.XmlUnicode;

/**
 * The regular expressions of XPath 3.1 (F&amp;O 3.1 section 5.6), a port of xml_xpath31_regex.c:
 * the syntax of XML Schema 1.1 with anchors, reluctant quantifiers, back references,
 * non-capturing groups and the flags s, m, i, x and q. In the XSD mode the syntax is the plain
 * XSD one and a match is always of the whole string.
 *
 * <p>The expression is parsed into a tree and compiled into a program for a backtracking matcher,
 * that has its own stack and stops after MAX_STEPS steps. The positions are indexes of the chars of
 * the strings, a step takes a whole code point.</p>
 */
final class XPath31Regex
{
    // Xp3RegexStatus
    static final int BAD_FLAGS = 1; // FORX0001
    static final int SYNTAX = 2;    // FORX0002
    static final int LIMIT = 3;     // The matcher took too many steps, or the program is too large.
    static final int MEMORY = 4;

    /** An invalid expression, or one that needs too much. */
    static final class RegexError extends RuntimeException
    {
        private static final long serialVersionUID = 1L;
        final int status;

        RegexError(int status, String message)
        {
            super(message, null, false, false);
            this.status = status;
        }
    }

    /** The plain XSD syntax and whole string matches, instead of XPath 3.1. */
    // XP3_RE_XSD
    static final int XSD = 1;

    /** The most steps of one search. */
    // XP3_RE_MAX_STEPS
    static final int MAX_STEPS = 50000000;

    // The largest program, a counted repetition is compiled into copies of its operand.
    private static final int MAX_PROGRAM = 1000000;
    // A larger count of a quantifier {n,m} is a counted loop instead of copies of the operand.
    private static final int MAX_COPIES = 16;
    // The deepest nesting of groups and of class subtractions, the parser is recursive.
    private static final int MAX_DEPTH = 1000;

    // Character sets ///////////////////////////////////////////////////////////////////////

    // Xp3ReItemKind
    private static final int ITEM_RANGE = 0;    // lo..hi
    private static final int ITEM_SPACE = 1;    // \s
    private static final int ITEM_INITNAME = 2; // \i
    private static final int ITEM_NAMECHAR = 3; // \c
    private static final int ITEM_DIGIT = 4;    // \d, the parts are Nd.
    private static final int ITEM_WORD = 5;     // \w, a character in none of the parts P, Z and C.
    private static final int ITEM_CATEGORY = 6; // \p{Lu}, a character in one of the parts.
    private static final int ITEM_BLOCK = 7;    // \p{IsBasicLatin}

    /** Xp3ReItem. */
    private static final class ReItem
    {
        int kind;
        boolean neg;        // \S \I \C \D \W \P{..}
        int lo, hi;         // Of a range or a block.
        String block;       // An old block name, see XmlUnicode, or null for lo and hi.
        final List<int[]> parts = new ArrayList<>(); // The categories of \p{..}, \d and \w.
    }

    /** [items] or [^items], with an optional subtraction -[sub]. Xp3ReSet. */
    private static final class ReSet
    {
        boolean neg;
        final List<ReItem> items = new ArrayList<>();
        ReSet sub;
        byte[] ascii; // The answers for the ASCII characters, 0 is not known, 1 yes and 2 no.
    }

    // xp3_re_add_category
    private static void addCategory(ReItem it, String name)
    {
        it.parts.addAll(Arrays.asList(XPath31Unicode.categoryParts(name)));
    }

    // xp3_re_in_parts
    private static boolean inParts(ReItem it, int c)
    {
        for (int[] part : it.parts) if (XPath31Tables.inRanges(part, c)) return true;
        return false;
    }

    // The program //////////////////////////////////////////////////////////////////////////

    // Xp3ReOp
    private static final int CHAR = 0;     // The character cp, with fold also its case variants alts.
    private static final int SET = 1;      // A character of set, with fold also when a case variant is.
    private static final int ANY = 2;      // . any character, except newline and carriage return unless x (dot all).
    private static final int BOL = 3;      // ^, x for multi line.
    private static final int EOL = 4;      // $, x for multi line.
    private static final int SPLIT = 5;    // Try x, then y.
    private static final int JMP = 6;      // Continue at x.
    private static final int SAVE = 7;     // The position into the group slot x.
    private static final int BACKREF = 8;  // The text of group x, with fold case insensitive.
    private static final int MARK = 9;     // The position into the loop register x.
    private static final int LOOPCHK = 10; // An iteration of a loop that matched nothing leaves the loop, to y.
    private static final int CNTZERO = 11; // The counter of register x to 0.
    private static final int CNTINC = 12;  // Add one to the counter of register x.
    private static final int CNTLOOP = 13; // A counted loop of register x: below min continue, at max (-1 for none) leave to end, else split.
    private static final int MATCH = 14;

    /** Xp3ReInst. */
    private static final class Inst
    {
        final int op;
        int x, y;
        long min, max;    // CNTLOOP
        int end;          // CNTLOOP
        boolean greedy;   // CNTLOOP
        boolean fold;
        int cp;
        int[] alts = {};
        ReSet set;

        Inst(int op, int x, int y)
        {
            this.op = op;
            this.x = x;
            this.y = y;
        }
    }

    private final int mode;
    private final List<Inst> building = new ArrayList<>();
    private Inst[] prog;
    private int numGroups;            // Capturing groups, without group 0.
    private int[] groupParent = new int[16]; // The enclosing capturing group of each group, 0 for none.
    private boolean anchored;         // Starts with ^ without the flag m, only a match at the start.
    // The state of the matcher, kept between the calls.
    private int[] slots;
    private int[] regs;
    private int[] stack = new int[3 * 256]; // The kind, at and value of each entry.

    // The tree /////////////////////////////////////////////////////////////////////////////

    // Xp3ReNodeKind
    private static final int N_CHAR = 1;
    private static final int N_SET = 2;
    private static final int N_ANY = 3;
    private static final int N_BOL = 4;
    private static final int N_EOL = 5;
    private static final int N_CAT = 6;
    private static final int N_ALT = 7;
    private static final int N_GROUP = 8;   // group is the number of a capturing group, 0 for (?:...).
    private static final int N_REPEAT = 9;  // min, max (-1 for no limit), greedy.
    private static final int N_BACKREF = 10;

    /** Xp3ReNode. */
    private static final class ReNode
    {
        final int kind;
        int cp;
        ReSet set;
        int group;
        long min, max;
        boolean greedy;
        final List<ReNode> kids = new ArrayList<>(2);

        ReNode(int kind)
        {
            this.kind = kind;
        }
    }

    // Xp3ReParser, the state of the parser is only used by the constructor.
    private String p;                 // The pattern, after the removal of whitespace of the flag x.
    private int pos;
    private boolean fold, dotall, multiline;
    private int groupsOpened;
    private boolean[] groupClosed = new boolean[16]; // By group number, the groups closed so far.
    private int loopRegs;
    private int currentGroup;         // The innermost capturing group being parsed.
    private int depth;                // The groups and class subtractions being parsed.

    // xp3_re_fail
    private RegexError fail(int status, String message)
    {
        // C counts the offset in bytes of UTF-8 and has a buffer of 200 bytes for the message.
        return new RegexError(status, XPath31.cutBytes(message, 199) + " at offset " + utf8Length(p, pos));
    }

    private static int utf8Length(String s, int end)
    {
        int n = 0;
        for (int i = 0; i < end; i++)
        {
            char c = s.charAt(i);
            // A surrogate pair is 4 bytes.
            n += c < 0x80 ? 1 : (c < 0x800 || Character.isSurrogate(c) ? 2 : 3);
        }
        return n;
    }

    // Matching a character /////////////////////////////////////////////////////////////////

    /** NameStartChar of XML 1.0 fifth edition, \i of XPath 3.1. */
    // xp3_re_name_start
    private static boolean nameStart(int c)
    {
        return c == ':' || (c >= 'A' && c <= 'Z') || c == '_' || (c >= 'a' && c <= 'z') ||
            (c >= 0xC0 && c <= 0xD6) || (c >= 0xD8 && c <= 0xF6) || (c >= 0xF8 && c <= 0x2FF) ||
            (c >= 0x370 && c <= 0x37D) || (c >= 0x37F && c <= 0x1FFF) || (c >= 0x200C && c <= 0x200D) ||
            (c >= 0x2070 && c <= 0x218F) || (c >= 0x2C00 && c <= 0x2FEF) || (c >= 0x3001 && c <= 0xD7FF) ||
            (c >= 0xF900 && c <= 0xFDCF) || (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
    }

    /** NameChar of XML 1.0 fifth edition, \c of XPath 3.1. */
    // xp3_re_name_char
    private static boolean nameChar(int c)
    {
        return nameStart(c) || c == '-' || c == '.' || (c >= '0' && c <= '9') || c == 0xB7 ||
            (c >= 0x300 && c <= 0x36F) || (c >= 0x203F && c <= 0x2040);
    }

    // xp3_re_item_matches
    private static boolean itemMatches(ReItem it, int c, int mode)
    {
        boolean r = false;
        switch (it.kind)
        {
            case ITEM_RANGE: r = c >= it.lo && c <= it.hi; break;
            case ITEM_SPACE: r = c == ' ' || c == '\t' || c == '\n' || c == '\r'; break;
            case ITEM_INITNAME:
                if (mode == XSD) r = XmlChars.isLetter(c) || c == '_' || c == ':';
                else r = nameStart(c);
                break;
            case ITEM_NAMECHAR:
                if (mode == XSD)
                {
                    r = XmlChars.isLetter(c) || XmlChars.isDigit(c) || c == '.' || c == '-' || c == '_' ||
                        c == ':' || XmlChars.isCombining(c) || XmlChars.isExtender(c);
                }
                else r = nameChar(c);
                break;
            case ITEM_DIGIT:
            case ITEM_CATEGORY: r = inParts(it, c); break;
            // [#x0000-#x10FFFF]-[\p{P}\p{Z}\p{C}]
            case ITEM_WORD: r = !inParts(it, c); break;
            case ITEM_BLOCK: r = it.block != null ? XmlUnicode.ucsIsBlock(c, it.block) == 1 : c >= it.lo && c <= it.hi; break;
        }
        return it.neg ? !r : r;
    }

    /** Whether c is in the set. With the flag i (fold) a character or a range of the set also
        takes the case variants of c, but a category like \p{Lu} does not, and a negated set
        [^Q] is the negation of that: q is not in [^Q]. */
    // xp3_re_set_matches
    private static boolean setMatches(ReSet s, int c, boolean fold, int mode)
    {
        // The fold and the mode are the same in every call for a set, so an answer can be kept.
        if (c >= 0x80) return setMatchesSlow(s, c, fold, mode);
        if (s.ascii == null) s.ascii = new byte[0x80];
        if (s.ascii[c] == 0) s.ascii[c] = (byte)(setMatchesSlow(s, c, fold, mode) ? 1 : 2);
        return s.ascii[c] == 1;
    }

    private static boolean setMatchesSlow(ReSet s, int c, boolean fold, int mode)
    {
        int[] v = fold ? XPath31Case.variants(c, 8) : null;
        boolean in = false;
        for (int i = 0; i < s.items.size() && !in; i++)
        {
            ReItem it = s.items.get(i);
            in = itemMatches(it, c, mode);
            if (it.kind == ITEM_RANGE && fold)
            {
                for (int k = 0; k < v.length && !in; k++) in = itemMatches(it, v[k], mode);
            }
        }
        if (s.neg) in = !in;
        if (in && s.sub != null && setMatches(s.sub, c, fold, mode)) in = false;
        return in;
    }

    // xp3_re_same_char
    private static boolean sameChar(int a, int b, boolean fold)
    {
        if (a == b) return true;
        if (!fold) return false;
        for (int v : XPath31Case.variants(a, 8)) if (v == b) return true;
        return false;
    }

    // Parsing //////////////////////////////////////////////////////////////////////////////

    // xp3_re_peek
    private int peek()
    {
        return pos < p.length() ? p.charAt(pos) : -1;
    }

    /** Whether the character n steps ahead is c. */
    private boolean ahead(int n, char c)
    {
        return pos + n < p.length() && p.charAt(pos + n) == c;
    }

    // xp3_re_next_char
    private int nextChar()
    {
        int cp = p.codePointAt(pos);
        pos += Character.charCount(cp);
        return cp;
    }

    /** Enter a group or a class subtraction. */
    // xp3_re_enter
    private void enter()
    {
        if (++depth > MAX_DEPTH) throw fail(LIMIT, "the regular expression nests too deeply");
    }

    private static final List<String> CATEGORY_NAMES = Arrays.asList(
        "L", "Lu", "Ll", "Lt", "Lm", "Lo", "M", "Mn", "Mc", "Me", "N", "Nd", "Nl", "No", "P", "Pc",
        "Pd", "Ps", "Pe", "Pi", "Pf", "Po", "Z", "Zs", "Zl", "Zp", "S", "Sm", "Sc", "Sk", "So", "C",
        "Cc", "Cf", "Co", "Cn");

    /** \p{..} or \P{..} after the p or P, into the item. */
    // xp3_re_parse_property
    private void parseProperty(ReItem it)
    {
        if (peek() != '{') throw fail(SYNTAX, "expected { after \\p");
        pos++;
        int start = pos;
        while (pos < p.length() && p.charAt(pos) != '}') pos++;
        if (pos >= p.length()) throw fail(SYNTAX, "missing } after \\p{");
        String name = p.substring(start, pos);
        pos++;
        if (name.isEmpty() || utf8Length(name, name.length()) >= 128) throw fail(SYNTAX, "invalid character property");
        if (name.length() > 2 && name.startsWith("Is"))
        {
            for (int i = 2; i < name.length(); i++)
            {
                char ch = name.charAt(i);
                if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-'))
                {
                    throw fail(SYNTAX, "invalid block name " + name);
                }
            }
            it.kind = ITEM_BLOCK;
            int[] b = XPath31Unicode.block(name.substring(2));
            if (b != null)
            {
                it.lo = b[0];
                it.hi = b[1];
                return;
            }
            // Older names that XSD keeps, eg IsGreek, which is IsGreekandCoptic now.
            if (XmlUnicode.ucsIsBlock(0, name.substring(2)) < 0) throw fail(SYNTAX, "unknown block " + name);
            it.block = name.substring(2);
            return;
        }
        // LC and Cs, that the tables also have, are not categories here.
        if (!CATEGORY_NAMES.contains(name)) throw fail(SYNTAX, "unknown character category " + name);
        it.kind = ITEM_CATEGORY;
        addCategory(it, name);
    }

    /** The escape after a backslash, as a single character (returned) or as an item of a set
        (into it, returns -1). Back references are handled by the caller. */
    // xp3_re_parse_escape
    private int parseEscape(ReItem it)
    {
        int c = peek();
        if (c < 0) throw fail(SYNTAX, "the expression ends with a \\");
        pos++;
        switch (c)
        {
            case 'n': return '\n';
            case 'r': return '\r';
            case 't': return '\t';
            case '\\': case '|': case '.': case '?': case '*': case '+': case '(': case ')':
            case '{': case '}': case '-': case '[': case ']': case '^':
                return c;
            case '$':
                if (mode == XSD) break;
                return c;
        }
        switch (c)
        {
            case 's': case 'S': it.kind = ITEM_SPACE; break;
            case 'i': case 'I': it.kind = ITEM_INITNAME; break;
            case 'c': case 'C': it.kind = ITEM_NAMECHAR; break;
            case 'd': case 'D':
                it.kind = ITEM_DIGIT;
                addCategory(it, "Nd");
                break;
            case 'w': case 'W':
                it.kind = ITEM_WORD;
                addCategory(it, "P");
                addCategory(it, "Z");
                addCategory(it, "C");
                break;
            case 'p': case 'P':
                parseProperty(it);
                break;
            default:
                pos--;
                throw fail(SYNTAX, "invalid escape \\" + Character.toString(p.codePointAt(pos)));
        }
        it.neg = c >= 'A' && c <= 'Z';
        return -1;
    }

    /** A character of a range in a set, an ordinary character or a single character escape. */
    // xp3_re_parse_range_char
    private int parseRangeChar()
    {
        int c = peek();
        if (c < 0) throw fail(SYNTAX, "missing ] of a character class");
        if (c == '[' || c == ']') throw fail(SYNTAX, "invalid character range");
        if (c != '\\') return nextChar();
        pos++;
        int cp = parseEscape(new ReItem());
        if (cp < 0) throw fail(SYNTAX, "a multi character escape cannot be the end of a range");
        return cp;
    }

    /** [...] after the [, up to and with the ]. */
    // xp3_re_parse_class
    private ReSet parseClass()
    {
        ReSet set = new ReSet();
        if (peek() == '^')
        {
            set.neg = true;
            pos++;
        }
        boolean first = true;
        for (;;)
        {
            int c = peek();
            if (c < 0) throw fail(SYNTAX, "missing ] of a character class");
            if (c == ']')
            {
                if (first) throw fail(SYNTAX, "empty character class");
                pos++;
                return set;
            }
            if (c == '-' && ahead(1, '['))
            {
                // A subtraction [a-z-[aeiou]], the last part of the class.
                if (first) throw fail(SYNTAX, "a subtraction needs a class before it");
                pos += 2;
                enter();
                set.sub = parseClass();
                depth--;
                if (peek() != ']') throw fail(SYNTAX, "a subtraction must end the character class");
                pos++;
                return set;
            }
            if (c == '[') throw fail(SYNTAX, "[ must be escaped in a character class");
            // XSD 1.1 (and XPath): a - that does not make a range is an ordinary character,
            // [a-a-x-x] is a, - and x.
            int lo;
            if (c == '\\')
            {
                pos++;
                ReItem it = new ReItem();
                lo = parseEscape(it);
                if (lo < 0)
                {
                    set.items.add(it);
                    first = false;
                    continue;
                }
            }
            else
            {
                // Two unescaped - in a row only before a subtraction, [x--[a]] is x and - without
                // a, but [a--] and [a--b] are errors (QT3 cbcl-matches-005, re00071).
                if (c == '-' && !first && ahead(1, '-') && !ahead(2, '['))
                {
                    throw fail(SYNTAX, "-- must be followed by [ in a character class");
                }
                lo = nextChar();
            }
            first = false;
            int hi = lo;
            // An unescaped - does not end a range (XSD 1.0 XmlChar), [\---[a]] is \-, - and -[a].
            if (peek() == '-' && pos + 1 < p.length() && !ahead(1, '[') && !ahead(1, ']') && !ahead(1, '-'))
            {
                pos++;
                hi = parseRangeChar();
                if (hi < lo) throw fail(SYNTAX, "the range ends before it starts");
            }
            ReItem add = new ReItem();
            add.kind = ITEM_RANGE;
            add.lo = lo;
            add.hi = hi;
            set.items.add(add);
        }
    }

    // xp3_re_parse_number
    private long parseNumber()
    {
        int c = peek();
        if (c < '0' || c > '9') throw fail(SYNTAX, "expected a number in a quantifier");
        long v = 0;
        while ((c = peek()) >= '0' && c <= '9')
        {
            // A larger count is taken as the largest long, no string is that long.
            if (v > (Long.MAX_VALUE - (c - '0')) / 10) v = Long.MAX_VALUE;
            else v = v * 10 + (c - '0');
            pos++;
        }
        return v;
    }

    /** An atom with its quantifier. */
    // xp3_re_parse_piece
    private ReNode parsePiece()
    {
        int c = peek();
        ReNode atom;
        boolean xsd = mode == XSD;
        if (c == '(')
        {
            pos++;
            int group = 0;
            if (!xsd && ahead(0, '?') && ahead(1, ':')) pos += 2;
            else
            {
                group = ++groupsOpened;
                if (group >= groupClosed.length)
                {
                    groupClosed = Arrays.copyOf(groupClosed, group * 2);
                    groupParent = Arrays.copyOf(groupParent, group * 2);
                }
                groupParent[group] = currentGroup;
            }
            int outer = currentGroup;
            if (group != 0) currentGroup = group;
            enter();
            ReNode inner = parseAlt();
            depth--;
            currentGroup = outer;
            if (peek() != ')') throw fail(SYNTAX, "missing )");
            pos++;
            if (group != 0) groupClosed[group] = true;
            atom = new ReNode(N_GROUP);
            atom.kids.add(inner);
            atom.group = group;
        }
        else if (c == '[')
        {
            pos++;
            atom = new ReNode(N_SET);
            atom.set = parseClass();
        }
        else if (c == '.')
        {
            pos++;
            atom = new ReNode(N_ANY);
        }
        else if (!xsd && (c == '^' || c == '$'))
        {
            pos++;
            atom = new ReNode(c == '^' ? N_BOL : N_EOL);
        }
        else if (c == '\\')
        {
            pos++;
            int d = peek();
            if (!xsd && d >= '1' && d <= '9')
            {
                // A back reference: more digits belong to it while the group they give has
                // been opened before it.
                long n = d - '0';
                pos++;
                while ((d = peek()) >= '0' && d <= '9' && n * 10 + (d - '0') <= groupsOpened)
                {
                    n = n * 10 + (d - '0');
                    pos++;
                }
                if (n > groupsOpened || !groupClosed[(int)n])
                {
                    throw fail(SYNTAX, "the back reference \\" + n + " is not to a group closed before it");
                }
                atom = new ReNode(N_BACKREF);
                atom.group = (int)n;
            }
            else
            {
                ReItem it = new ReItem();
                int cp = parseEscape(it);
                atom = new ReNode(cp >= 0 ? N_CHAR : N_SET);
                atom.cp = cp;
                if (cp < 0)
                {
                    atom.set = new ReSet();
                    atom.set.items.add(it);
                }
            }
        }
        else if (xsd && (c == '{' || c == '}'))
        {
            // XSD 1.0, like XmlXsd10Regexp: { and } are ordinary characters where no quantifier
            // can be.
            pos++;
            atom = new ReNode(N_CHAR);
            atom.cp = c;
        }
        else if (c == '?' || c == '*' || c == '+' || c == '{' || c == '}' || c == ']' || c == ')')
        {
            throw fail(SYNTAX, "unexpected " + (char)c);
        }
        else
        {
            atom = new ReNode(N_CHAR);
            atom.cp = nextChar();
        }

        c = peek();
        long min, max;
        if (c == '?') { min = 0; max = 1; }
        else if (c == '*') { min = 0; max = -1; }
        else if (c == '+') { min = 1; max = -1; }
        else if (c == '{')
        {
            pos++;
            min = parseNumber();
            max = min;
            if (peek() == ',')
            {
                pos++;
                max = peek() == '}' ? -1 : parseNumber();
            }
            if (peek() != '}') throw fail(SYNTAX, "missing } of a quantifier");
            if (max >= 0 && max < min) throw fail(SYNTAX, "the quantifier has its maximum below its minimum");
        }
        else return atom;
        pos++;
        boolean greedy = true;
        if (!xsd && peek() == '?')
        {
            greedy = false;
            pos++;
        }
        ReNode rep = new ReNode(N_REPEAT);
        rep.kids.add(atom);
        rep.min = min;
        rep.max = max;
        rep.greedy = greedy;
        c = peek();
        // In XSD 1.0 a piece is an atom with at most one quantifier, a { after it is the
        // character {, a{2}{3} is aa{3}.
        if (c == '?' || c == '*' || c == '+' || (c == '{' && !xsd)) throw fail(SYNTAX, "a quantifier cannot follow a quantifier");
        return rep;
    }

    // xp3_re_parse_branch
    private ReNode parseBranch()
    {
        ReNode cat = new ReNode(N_CAT);
        for (;;)
        {
            int c = peek();
            if (c < 0 || c == '|' || c == ')') return cat;
            cat.kids.add(parsePiece());
        }
    }

    // xp3_re_parse_alt
    private ReNode parseAlt()
    {
        ReNode first = parseBranch();
        if (peek() != '|') return first;
        ReNode alt = new ReNode(N_ALT);
        alt.kids.add(first);
        while (peek() == '|')
        {
            pos++;
            alt.kids.add(parseBranch());
        }
        return alt;
    }

    // Compiling ////////////////////////////////////////////////////////////////////////////

    // xp3_re_emit
    private Inst emit(int op, int x, int y)
    {
        if (building.size() >= MAX_PROGRAM) throw fail(LIMIT, "the regular expression is too large");
        Inst in = new Inst(op, x, y);
        building.add(in);
        return in;
    }

    // xp3_re_compile_repeat
    private void compileRepeat(ReNode n)
    {
        ReNode kid = n.kids.get(0);
        if (n.min > MAX_COPIES || n.max > MAX_COPIES)
        {
            // CNTZERO r; L0: CNTLOOP r; MARK m; kid; LOOPCHK m, end; CNTINC r; JMP L0; end:
            // An iteration that matches nothing leaves the loop, the remaining iterations
            // would match nothing too.
            int reg = loopRegs++;
            int mark = loopRegs++;
            emit(CNTZERO, reg, 0);
            int loop = building.size();
            Inst in = emit(CNTLOOP, reg, 0);
            emit(MARK, mark, 0);
            compileNode(kid);
            Inst chk = emit(LOOPCHK, mark, 0);
            emit(CNTINC, reg, 0);
            emit(JMP, loop, 0);
            int out = building.size();
            chk.y = out;
            in.min = n.min;
            in.max = n.max;
            in.end = out;
            in.greedy = n.greedy;
            return;
        }
        for (long i = 0; i < n.min; i++) compileNode(kid);
        if (n.max < 0)
        {
            // L0: SPLIT L1, exit; L1: MARK r; kid; LOOPCHK r, exit; JMP L0; exit:
            int reg = loopRegs++;
            int split = building.size();
            Inst in = emit(SPLIT, 0, 0);
            emit(MARK, reg, 0);
            compileNode(kid);
            Inst chk = emit(LOOPCHK, reg, 0);
            emit(JMP, split, 0);
            int out = building.size();
            chk.y = out;
            in.x = n.greedy ? split + 1 : out;
            in.y = n.greedy ? out : split + 1;
            return;
        }
        // The optional copies are nested, once one is skipped the rest are skipped too.
        int optional = (int)(n.max - n.min);
        int[] splits = new int[optional];
        for (int i = 0; i < optional; i++)
        {
            splits[i] = building.size();
            emit(SPLIT, 0, 0);
            compileNode(kid);
        }
        int end = building.size();
        for (int split : splits)
        {
            Inst in = building.get(split);
            in.x = n.greedy ? split + 1 : end;
            in.y = n.greedy ? end : split + 1;
        }
    }

    // xp3_re_compile_node
    private void compileNode(ReNode n)
    {
        switch (n.kind)
        {
            case N_CHAR:
            {
                Inst in = emit(CHAR, 0, 0);
                in.cp = n.cp;
                if (fold) in.alts = XPath31Case.variants(n.cp, 8);
                break;
            }
            case N_SET:
            {
                Inst in = emit(SET, 0, 0);
                in.set = n.set;
                in.fold = fold;
                break;
            }
            case N_ANY:
                emit(ANY, dotall ? 1 : 0, 0);
                break;
            case N_BOL:
                emit(BOL, multiline ? 1 : 0, 0);
                break;
            case N_EOL:
                emit(EOL, multiline ? 1 : 0, 0);
                break;
            case N_CAT:
                for (ReNode kid : n.kids) compileNode(kid);
                break;
            case N_ALT:
            {
                // SPLIT L1, L2; L1: a; JMP end; L2: SPLIT ... ; last
                List<Inst> jumps = new ArrayList<>();
                for (int i = 0; i + 1 < n.kids.size(); i++)
                {
                    Inst split = emit(SPLIT, building.size() + 1, 0);
                    compileNode(n.kids.get(i));
                    jumps.add(emit(JMP, 0, 0));
                    split.y = building.size();
                }
                compileNode(n.kids.get(n.kids.size() - 1));
                for (Inst jump : jumps) jump.x = building.size();
                break;
            }
            case N_GROUP:
                if (n.group != 0) emit(SAVE, 2 * n.group, 0);
                compileNode(n.kids.get(0));
                if (n.group != 0) emit(SAVE, 2 * n.group + 1, 0);
                break;
            case N_REPEAT:
                compileRepeat(n);
                break;
            case N_BACKREF:
                emit(BACKREF, n.group, 0).fold = fold;
                break;
        }
    }

    private static boolean isWs(char c)
    {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r';
    }

    /** Remove the whitespace of the flag x, except in character classes. */
    // xp3_re_remove_whitespace
    private static String removeWhitespace(String p)
    {
        StringBuilder r = new StringBuilder();
        int depth = 0;
        for (int i = 0; i < p.length(); i++)
        {
            char c = p.charAt(i);
            if (c == '\\' && i + 1 < p.length())
            {
                r.append(c);
                if (depth > 0 || !isWs(p.charAt(i + 1))) r.append(p.charAt(++i));
                continue;
            }
            if (c == '[') depth++;
            else if (c == ']' && depth > 0) depth--;
            else if (depth == 0 && isWs(c)) continue;
            r.append(c);
        }
        return r.toString();
    }

    /** Compile the expression with the flags, for XPath 3.1 (mode 0) or in the XSD mode. */
    // xp3_regex_compile
    XPath31Regex(String pattern, String flags, int mode)
    {
        this.mode = mode;
        boolean extended = false, literal = false;
        for (int i = 0; i < flags.length(); i++)
        {
            switch (flags.charAt(i))
            {
                case 's': dotall = true; break;
                case 'm': multiline = true; break;
                case 'i': fold = true; break;
                case 'x': extended = true; break;
                case 'q': literal = true; break;
                default: throw new RegexError(BAD_FLAGS, "invalid flag " + Character.toString(flags.codePointAt(i)));
            }
        }
        dotall = dotall && !literal;
        multiline = multiline && !literal;
        p = extended && !literal ? removeWhitespace(pattern) : pattern;

        ReNode root;
        if (literal)
        {
            // The flag q: every character stands for itself.
            root = new ReNode(N_CAT);
            while (pos < p.length())
            {
                ReNode ch = new ReNode(N_CHAR);
                root.kids.add(ch);
                ch.cp = nextChar();
            }
        }
        else
        {
            root = parseAlt();
            if (pos < p.length()) throw fail(SYNTAX, "unexpected )");
        }
        numGroups = groupsOpened;
        anchored = root.kind == N_CAT && !root.kids.isEmpty() && root.kids.get(0).kind == N_BOL && !multiline;
        emit(SAVE, 0, 0);
        compileNode(root);
        emit(SAVE, 1, 0);
        emit(MATCH, 0, 0);
        prog = building.toArray(new Inst[0]);
        building.clear();
        groupClosed = null;
        slots = new int[2 * (numGroups + 1)];
        regs = new int[loopRegs];
    }

    /** The number of capturing groups. */
    // xp3_regex_num_groups
    int numGroups()
    {
        return numGroups;
    }

    /** The capturing group that encloses the group (1 to numGroups), 0 when none does. */
    // xp3_regex_group_parent
    int groupParent(int group)
    {
        return group >= 1 && group <= numGroups ? groupParent[group] : 0;
    }

    // Matching /////////////////////////////////////////////////////////////////////////////

    // Xp3ReEntryKind
    private static final int E_BRANCH = 0; // Resume at pc and pos.
    private static final int E_SLOT = 1;   // Restore the slot at to the value.
    private static final int E_REG = 2;    // Restore the loop register at to the value.

    private int sp;
    private int steps;

    // xp3_re_push
    private void push(int kind, int at, int value)
    {
        if (sp == stack.length)
        {
            try
            {
                stack = Arrays.copyOf(stack, stack.length * 2);
            }
            catch (OutOfMemoryError e)
            {
                throw new RegexError(MEMORY, "out of memory");
            }
        }
        stack[sp] = kind;
        stack[sp + 1] = at;
        stack[sp + 2] = value;
        sp += 3;
    }

    /** Run the program anchored at start, the slots hold the groups when it matches. With
        whole, only a match that ends at the end of s. */
    // xp3_re_run
    private boolean run(String s, int start, boolean whole)
    {
        int len = s.length();
        Arrays.fill(slots, -1);
        Arrays.fill(regs, -1);
        sp = 0;
        int pc = 0;
        int pos = start;
        for (;;)
        {
            if (++steps > MAX_STEPS) throw new RegexError(LIMIT, "too many steps");
            Inst in = prog[pc];
            boolean ok = true;
            switch (in.op)
            {
                case CHAR:
                case SET:
                case ANY:
                {
                    if (pos >= len)
                    {
                        ok = false;
                        break;
                    }
                    int cp = s.codePointAt(pos);
                    if (in.op == CHAR)
                    {
                        ok = cp == in.cp;
                        for (int i = 0; !ok && i < in.alts.length; i++) ok = cp == in.alts[i];
                    }
                    else if (in.op == SET) ok = setMatches(in.set, cp, in.fold, mode);
                    else ok = in.x != 0 || (cp != '\n' && cp != '\r');
                    if (ok)
                    {
                        pos += Character.charCount(cp);
                        pc++;
                    }
                    break;
                }
                case BOL:
                    // With m also after a newline, but not after one that ends the string.
                    ok = pos == 0 || (in.x != 0 && s.charAt(pos - 1) == '\n' && pos < len);
                    pc++;
                    break;
                case EOL:
                    ok = pos == len || (in.x != 0 && s.charAt(pos) == '\n');
                    pc++;
                    break;
                case SPLIT:
                    push(E_BRANCH, in.y, pos);
                    pc = in.x;
                    break;
                case JMP:
                    pc = in.x;
                    break;
                case SAVE:
                    push(E_SLOT, in.x, slots[in.x]);
                    slots[in.x] = pos;
                    pc++;
                    break;
                case MARK:
                    push(E_REG, in.x, regs[in.x]);
                    regs[in.x] = pos;
                    pc++;
                    break;
                case LOOPCHK:
                    pc = regs[in.x] == pos ? in.y : pc + 1;
                    break;
                case CNTZERO:
                case CNTINC:
                    push(E_REG, in.x, regs[in.x]);
                    regs[in.x] = in.op == CNTZERO ? 0 : regs[in.x] + 1;
                    pc++;
                    break;
                case CNTLOOP:
                {
                    int count = regs[in.x];
                    if (count < in.min) pc++;
                    else if (in.max >= 0 && count >= in.max) pc = in.end;
                    else
                    {
                        push(E_BRANCH, in.greedy ? in.end : pc + 1, pos);
                        pc = in.greedy ? pc + 1 : in.end;
                    }
                    break;
                }
                case BACKREF:
                {
                    int gs = slots[2 * in.x], ge = slots[2 * in.x + 1];
                    pc++;
                    // A group that did not take part matches the empty string.
                    if (gs < 0 || ge < 0) break;
                    int q = pos;
                    for (int g = gs; g < ge && ok; )
                    {
                        if (q >= len)
                        {
                            ok = false;
                            break;
                        }
                        int a = s.codePointAt(g), b = s.codePointAt(q);
                        g += Character.charCount(a);
                        q += Character.charCount(b);
                        ok = sameChar(a, b, in.fold);
                    }
                    if (ok) pos = q;
                    break;
                }
                case MATCH:
                    if (!whole || pos == len) return true;
                    ok = false;
                    break;
            }
            if (ok) continue;
            // Back track: undo the slots and registers set since the last branch.
            for (;;)
            {
                if (sp == 0) return false;
                sp -= 3;
                int kind = stack[sp], at = stack[sp + 1], value = stack[sp + 2];
                if (kind == E_SLOT) slots[at] = value;
                else if (kind == E_REG) regs[at] = value;
                else
                {
                    pc = at;
                    pos = value;
                    break;
                }
            }
        }
    }

    /** Find the first match in s that starts at or after start, null when there is none. The
        numbers 2*k and 2*k+1 of the result are the start and end of group k (0 is the whole
        match), or -1 when the group did not take part. */
    // xp3_regex_search
    int[] search(String s, int start)
    {
        steps = 0;
        // A first instruction that is an ASCII character without case variants is looked for directly.
        Inst first = prog[1];
        boolean scan = first.op == CHAR && first.alts.length == 0 && first.cp < 0x80;
        for (int at = start; at <= s.length(); )
        {
            if (scan)
            {
                at = s.indexOf(first.cp, at);
                if (at < 0) return null;
            }
            if (run(s, at, false))
            {
                int[] groups = slots.clone();
                // A group whose start or end is missing did not take part.
                for (int k = 0; k < groups.length; k += 2)
                {
                    if (groups[k] < 0 || groups[k + 1] < 0) groups[k] = groups[k + 1] = -1;
                }
                return groups;
            }
            if (anchored || at >= s.length()) break;
            at += Character.charCount(s.codePointAt(at));
        }
        return null;
    }

    /** Whether the whole string matches, the matching of XSD patterns. */
    // xp3_regex_match_whole
    boolean matchWhole(String s)
    {
        steps = 0;
        return run(s, 0, true);
    }

    /** Whether the expression matches the empty string (at the start of the empty string). */
    // xp3_regex_matches_empty
    boolean matchesEmpty()
    {
        steps = 0;
        return run("", 0, false);
    }
}
