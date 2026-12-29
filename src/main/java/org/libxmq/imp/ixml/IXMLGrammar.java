/* libxmq - Copyright (C) 2024-2026 Fredrik Öhrström (spdx: MIT)
 * Java port of the grammar reader in src/main/c/parts/ixml.c.
 */
package org.libxmq.imp.ixml;

import java.util.*;

/** Grammar reader ported from ixml.c; independent of the YAEP backend.
 *  The rules and terms are public for the Earley parser in the earley package. */
public final class IXMLGrammar {
    /** The code point after the last unicode code point, used for end of input. */
    public static final int EOF = 0x110000;
    /** The rules, in grammar order, followed by the generated rules |0, |1, ... */
    public final Map<String, Rule> rules = new LinkedHashMap<>();
    /** The name of the start rule, the first rule of the grammar. */
    public String start;
    /** The rule of the extension %error, like IXML_ERROR_RULE_NAME in ixml.h. In the normal parse it has
     *  no alternatives and matches nothing. In the recovery pass (a second
     *  parse after a failed one) it is one or more of any character, each character costs 1. */
    public static final String ERROR_RULE = "%error";
    /** The namespace of the default output of %error, the element xmq:error. */
    public static final String ERROR_NS = "https://libxmq.org/ns";
    /** True if the grammar uses %error. */
    public boolean has_error;
    // True if the rules of %error get their alternatives, for the recovery pass.
    private final boolean recovery;
    private final String source;
    /** The grammar declares a version other than 1.0 and 1.1, eg ixml version "1.3". Then the result
     *  gets ixml:state="version-mismatch". */
    public boolean version_mismatch;
    private int pos, serial;
    private String current; // The rule being read.

    /** A rule, name = alternatives. A generated rule (|0, |1, ...) is hidden. */
    public static final class Rule {
        /** The rule name. */
        public final String name;
        /** The mark (^ @ - or empty) and the alias (rule>alias or empty). */
        public String mark = "", alias = "";
        /** Number of &lt; after = or :, used to prefer cheaper alternatives. */
        public int cost;
        /** Controlled ambiguity, written =*, all parses of the rule over the same input are kept. */
        public boolean packed;
        /** The alternatives, each a sequence of terms. */
        public final List<List<Term>> alternatives = new ArrayList<>();
        final BitSet first = new BitSet(), follow = new BitSet();
        boolean nullable, productive;
        // Left recursion elimination (see eliminateLeftRecursion):
        // lr_tail is set on a rewritten rule A, the name of its loop rule.
        // lr_owner is set on the loop rule, the name of A, and lr_wrap has for
        // each alternative of the loop rule the element name that wraps the
        // content of A so far, or null for no wrapping.
        String lr_tail, lr_owner;
        /** For a generated rule (|0, |1, ...) the named rule it was made for, used in error messages. */
        public String origin;
        List<String> lr_wrap;
        Rule(String name) { this.name = name; }
    }
    /** A term: a call of a rule (ref), a character set (chars), an insertion or a not. */
    public static final class Term {
        /** Construct with default field values. */
        public Term() {}
        /** The called rule, the inserted text, the mark (^ @ - or empty) and the alias. */
        public String ref, insertion, mark = "", alias = "";
        /** The code points this term matches. */
        public BitSet chars;
        /** How the chars are written in the grammar, eg 'a' for a character of a string or
         *  ['a'-'z'; #a] for a character set, the same as the C version writes them. */
        public String chars_text;
        /** A negative lookahead !'abc' or ![set]: the following input must not
         *  start with a code point sequence matching these sets in order. */
        public List<BitSet> not;
        // A negative lookahead !name, resolved into not after the grammar is read.
        String not_ref;
        static Term call(String ref) { Term t = new Term(); t.ref = ref; return t; }
        static Term match(BitSet chars) { Term t = new Term(); t.chars = chars; return t; }
    }
    /** Whether the rule was made for a group, a repetition or an option. These are named |0, |1, ... like
     *  in C, a | cannot be in the name of a rule in the grammar.
     * @param name the rule name
     * @return true if the grammar does not have the rule itself */
    public static boolean isGenerated(String name) { return name.startsWith("|"); }

    private IXMLGrammar(String source, boolean recovery) { this.source = source; this.recovery = recovery; }

    /** The grammar source.
     * @return the ixml source the grammar was read from */
    public String source() { return source; }

    /** A code point as written in an ixml grammar: 'a', "'" for the single quote, or
     * #a for a control character or space, like the C version.
     * @param cp the code point
     * @return the text */
    public static String quote(int cp) {
        if (cp < 0x21 || cp == 0x7f) return "#" + Integer.toHexString(cp);
        if (cp == '\'') return "\"'\"";
        return "'" + new String(Character.toChars(cp)) + "'";
    }
    // The text of the last charset read, see Term.chars_text.
    private String charset_text;

    /** Read a grammar using the parse_ixml_* productions from the C reader.
     * @param source iXML source
     * @return normalized grammar
     */
    public static IXMLGrammar parse(String source) {
        return parse(source, false);
    }
    /** Read the grammar, for the recovery pass the rules of %error match the skipped text.
     * @param source the ixml grammar
     * @param recovery true for the recovery pass, see ERROR_RULE
     * @return the grammar */
    public static IXMLGrammar parse(String source, boolean recovery) {
        IXMLGrammar g = new IXMLGrammar(source, recovery);
        g.parseIxml();
        return g;
    }
    /**
     * Rewrite direct left recursion, A = y1 | y2 | A, x1 | A, x2, into a loop:
     * A = y1, T | y2, T and T = x1, T | x2, T | (), like ANTLR 4. The parse
     * tree is still the left nested ixml tree: at the start of each turn of
     * the loop, the parser wraps the content that A has produced so far into
     * a new element (the inner A), unless the inner A is hidden. A left
     * recursive call through an optional, A = A?, x, is expanded first.
     * Rules where the inner A is an attribute, or with A = A, are left
     * alone (and reported as left recursive by the analysis).
     */
    void eliminateLeftRecursion() {
        for (Rule a : new ArrayList<>(rules.values())) {
            if (a.lr_owner != null || a.lr_tail != null) continue;
            // Expand A = G, rest where G = A | () into A = A, rest | rest.
            List<List<Term>> expanded = new ArrayList<>();
            boolean via_optional = false;
            for (List<Term> alt : a.alternatives) {
                Term g = alt.isEmpty() ? null : optionalOf(alt.get(0), a.name);
                if (g == null) { expanded.add(alt); continue; }
                via_optional = true;
                List<Term> with = new ArrayList<>(alt); with.set(0, g);
                expanded.add(with);
                expanded.add(new ArrayList<>(alt.subList(1, alt.size())));
            }
            List<List<Term>> base = new ArrayList<>(), rec = new ArrayList<>();
            for (List<Term> alt : expanded) {
                if (!alt.isEmpty() && a.name.equals(alt.get(0).ref)) rec.add(alt); else base.add(alt);
            }
            if (rec.isEmpty() || base.isEmpty()) continue;
            List<String> wraps = new ArrayList<>();
            boolean ok = true;
            for (List<Term> alt : rec) {
                Term t = alt.get(0);
                String m = !t.mark.isEmpty() ? t.mark : !a.mark.isEmpty() ? a.mark : "^";
                if (alt.size() == 1 || m.equals("@")) { ok = false; break; }
                wraps.add(m.equals("-") ? null : !t.alias.isEmpty() ? t.alias : !a.alias.isEmpty() ? a.alias : a.name);
            }
            if (!ok) continue;
            Rule tail = generated();
            tail.origin = a.origin != null ? a.origin : a.name;
            tail.lr_owner = a.name;
            tail.lr_wrap = wraps;
            for (List<Term> alt : rec) {
                List<Term> l = new ArrayList<>(alt.subList(1, alt.size()));
                l.add(call(tail));
                tail.alternatives.add(l);
            }
            tail.alternatives.add(new ArrayList<>());
            tail.lr_wrap.add(null);
            a.alternatives.clear();
            for (List<Term> alt : base) {
                List<Term> l = new ArrayList<>(alt);
                l.add(call(tail));
                a.alternatives.add(l);
            }
            a.lr_tail = tail.name;
            if (via_optional) { /* The optional rule may now be unused, which is harmless. */ }
        }
    }
    // If t calls a generated rule G = A | () (in any order), return the call of A in G.
    private Term optionalOf(Term t, String a) {
        if (t.ref == null || !isGenerated(t.ref)) return null;
        Rule g = rules.get(t.ref);
        if (g.alternatives.size() != 2) return null;
        Term found = null;
        boolean empty = false;
        for (List<Term> alt : g.alternatives) {
            if (alt.isEmpty()) empty = true;
            else if (alt.size() == 1 && a.equals(alt.get(0).ref)) found = alt.get(0);
        }
        return empty ? found : null;
    }
    private int peek() { return pos == source.length() ? -1 : source.codePointAt(pos); }
    private int take() { int c = peek(); if (c >= 0) pos += Character.charCount(c); return c; }
    private boolean eat(int c) { if (peek() != c) return false; take(); return true; }
    private void expect(int c) { if (!eat(c)) throw error("expected '" + (char)c + "'"); whitespace(); }
    private IllegalArgumentException error(String message) {
        int line = 1, column = 1;
        for (int i = 0; i < pos; i++) { if (source.charAt(i) == '\n') { line++; column = 1; } else column++; }
        return new IllegalArgumentException("ixml:" + line + ":" + column + ": " + message);
    }
    // parse_ixml_whitespace / parse_ixml_comment. Iterative nesting avoids stack overflow.
    private void whitespace() {
        while (true) {
            int c = peek();
            if (c == '{') {
                // The priorities of xmq change which tree is chosen, so do not skip them silently as comments.
                if (source.startsWith("{[xmq", pos) && pos + 5 < source.length() && "] \t\n\r".indexOf(source.charAt(pos + 5)) >= 0) {
                    throw error("the priorities {[xmq prefer]}, {[xmq avoid]} and {[xmq prio N]} are not implemented in xmqj");
                }
                take(); int depth = 1;
                while (depth != 0) {
                    c = take();
                    if (c < 0) throw error("comment is not closed");
                    if (c == '{') depth++;
                    if (c == '}') depth--;
                }
            } else if (c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
                       (c >= 0 && Character.getType(c) == Character.SPACE_SEPARATOR)) take();
            else return;
        }
    }
    private void parseIxml() {
        whitespace();
        int saved = pos;
        if (source.startsWith("ixml", pos)) {
            pos += 4; int after = pos; whitespace();
            if (pos > after && source.startsWith("version", pos)) {
                pos += 7; after = pos; whitespace();
                if (pos == after) throw error("expected whitespace after version");
                String version = string();
                version_mismatch = !version.equals("1.0") && !version.equals("1.1");
                whitespace(); expect('.');
            } else pos = saved;
        }
        while (peek() >= 0) parseRule();
        if (start == null) throw error("expected rule");
        for (Rule r : rules.values()) for (List<Term> a : r.alternatives) for (Term t : a)
            if (t.ref != null && !rules.containsKey(t.ref)) throw error("undefined rule: " + t.ref);
        checkControlledAmbiguity();
        if (has_error && !recovery) removeErrorAlternatives();
        for (Rule r : rules.values()) for (List<Term> a : r.alternatives) {
            for (int i = 0; i < a.size(); i++) {
                Term t = a.get(i);
                if (t.not_ref == null) continue;
                if (!rules.containsKey(t.not_ref)) throw error("the rule " + t.not_ref + " after not ! is not defined");
                List<List<BitSet>> seqs = notSequences(t.not_ref, 0);
                if (seqs == null) throw error("the rule " + t.not_ref + " after not ! must match fixed sequences of" +
                                              " characters (no repetitions, options or empty alternatives)");
                // !(x | y) is !x, !y: one negative lookahead per alternative.
                t.not.addAll(seqs.get(0));
                for (int k = 1; k < seqs.size(); k++) {
                    Term n = new Term(); n.not = new ArrayList<>(seqs.get(k));
                    a.add(++i, n);
                }
            }
        }
    }
    /** What a rule after not ! matches, like not_rule_kind in ixml.c: each
     * alternative is a fixed sequence of characters (single characters,
     * strings, charsets or calls of such rules). Returns the character sets
     * of each alternative, alternatives of one character merged into one, or
     * null. */
    private List<List<BitSet>> notSequences(String name, int depth) {
        Rule r = rules.get(name);
        if (r == null || depth > 64 || r.alternatives.isEmpty()) return null;
        List<List<BitSet>> result = new ArrayList<>();
        BitSet single = null;
        for (List<Term> alt : r.alternatives) {
            List<List<BitSet>> seqs = new ArrayList<>();
            seqs.add(new ArrayList<>());
            for (Term t : alt) {
                List<List<BitSet>> parts;
                if (t.chars != null) parts = List.of(List.of(t.chars));
                else if (t.ref != null) parts = notSequences(t.ref, depth + 1);
                else return null;
                if (parts == null) return null;
                // A call of a rule with several alternatives is only allowed
                // when they are single characters (merged into one set).
                if (parts.size() != 1) return null;
                for (List<BitSet> s : seqs) s.addAll(parts.get(0));
            }
            List<BitSet> seq = seqs.get(0);
            if (seq.isEmpty()) return null;
            if (seq.size() == 1) {
                if (single == null) { single = new BitSet(); result.add(List.of(single)); }
                single.or(seq.get(0));
            } else {
                result.add(seq);
            }
        }
        return result;
    }
    private String mark() {
        int c = peek();
        if (c == '@' || c == '^' || c == '-') {
            take(); whitespace();
            return Character.toString(c);
        }
        return "";
    }
    private static boolean nameStart(int c) { return c == '_' || Character.isLetter(c); }
    private static boolean nameFollower(int c) {
        return nameStart(c) || c == '-' || c == '.' || c == 0xb7 || c == 0x203f || c == 0x2040 ||
            Character.getType(c) == Character.DECIMAL_DIGIT_NUMBER || Character.getType(c) == Character.NON_SPACING_MARK;
    }
    private String name() {
        if (!nameStart(peek())) throw error("expected name");
        int begin = pos; take();
        while (peek() >= 0 && nameFollower(peek())) {
            // Same trailing-dot disambiguation as is_ixml_name_follower in C.
            if (peek() == '.' && (pos + 1 == source.length() || !nameFollower(source.codePointAt(pos + 1)))) break;
            take();
        }
        String value = source.substring(begin, pos); whitespace(); return value;
    }
    private String alias() { if (!eat('>')) return ""; whitespace(); return name(); }
    private void parseRule() {
        String m = mark(), n = name(), a = alias();
        if (rules.containsKey(n)) throw error("duplicate rule: " + n);
        Rule r = new Rule(n); r.mark = m; r.alias = a; rules.put(n, r);
        current = n;
        if (start == null) start = n;
        if (!eat(':') && !eat('=')) throw error("expected equal or colon");
        while (eat('<')) r.cost++;
        if (eat('*')) r.packed = true;
        whitespace(); r.alternatives.addAll(alts()); expect('.');
    }
    /** A controlled ambiguity (=*) gives elements, so it can not be an attribute. It can not be
     *  combined with %error. Other rules can have costs =<, but not the rule itself. Like
     *  check_controlled_ambiguity in ixml.c. */
    private void checkControlledAmbiguity() {
        Rule packed = null;
        for (Rule r : rules.values()) {
            if (r.packed && packed == null) packed = r;
        }
        if (packed == null) return;
        for (Rule r : rules.values()) {
            if (r.packed && r.cost > 0) throw error("the rule " + r.name + " is =*, it can not have a cost =< too");
            if (r.packed && r.mark.equals("@")) throw error("the rule " + r.name + " is =* and can not be an attribute");
            for (List<Term> alt : r.alternatives) {
                for (Term t : alt) {
                    if (t.ref != null && t.mark.equals("@") && rules.get(t.ref).packed) {
                        throw error("the rule " + t.ref + " is =* and can not be an attribute");
                    }
                }
            }
        }
        if (has_error) throw error("the rule " + packed.name + " is =*, that can not be combined with %error");
    }
    /** The parser generators and the LL(*) interpreter give one parse, they can not keep several.
     * @throws IllegalArgumentException if a rule is written with =* */
    public void refuseControlledAmbiguity() {
        for (Rule r : rules.values()) {
            if (r.packed) throw new IllegalArgumentException("the rule " + r.name + " is a controlled ambiguity (=*), that is only supported when parsing with the grammar, not by the analyzer and the parser generators");
        }
    }
    // parse_ixml_alts / parse_ixml_alt; retain empty alternatives explicitly.
    private List<List<Term>> alts() {
        List<List<Term>> result = new ArrayList<>();
        do {
            whitespace(); List<Term> sequence = new ArrayList<>();
            if (peek() != '.' && peek() != ')' && peek() != ';' && peek() != '|') {
                sequence.add(term());
                while (eat(',')) { whitespace(); sequence.add(term()); }
            }
            result.add(sequence);
        } while (eat(';') || eat('|'));
        return result;
    }
    private Rule generated() {
        Rule r = new Rule("|" + serial++); r.mark = "-"; r.origin = current; rules.put(r.name, r); return r;
    }
    private Term call(Rule r) { Term t = Term.call(r.name); t.mark = "-"; return t; }
    // make_last_term_*: same anonymous-rule lowering, but repetitions are
    // right-recursive and factored instead of YAEP's left-recursive form.
    private Term term() {
        Term factor = factor();
        if (eat('?')) {
            Rule r = generated(); r.alternatives.add(List.of(factor)); r.alternatives.add(List.of());
            whitespace(); return call(r);
        }
        int c = peek();
        if (c != '*' && c != '+') return factor;
        take(); boolean separated = eat(c); whitespace();
        Term sep = separated ? factor() : null;
        Rule tail = generated();
        tail.alternatives.add(separated ? List.of(sep, factor, call(tail)) : List.of(factor, call(tail)));
        tail.alternatives.add(List.of());
        if (c == '*' && !separated) return call(tail);
        Rule head = generated(); head.alternatives.add(List.of(factor, call(tail)));
        if (c == '*') head.alternatives.add(List.of());
        return call(head);
    }
    // The maximum depth of nested groups, the same as IXML_MAX_GROUP_DEPTH in ixml.c.
    private static final int MAX_GROUP_DEPTH = 1000;
    private int group_depth = 0;
    private Term factor() {
        if (eat('(')) {
            // Like the C parser, limit nested groups ( ( ( ... ) ) ), each recurses through alts, term and factor.
            if (++group_depth > MAX_GROUP_DEPTH) throw error("groups are nested too deep, more than " + MAX_GROUP_DEPTH);
            whitespace(); Rule r = generated(); r.alternatives.addAll(alts()); expect(')');
            group_depth--;
            return call(r);
        }
        if (eat('+')) {
            whitespace(); Term t = new Term(); t.insertion = literal(); whitespace(); return t;
        }
        if (eat('!')) {
            // parse_ixml_not: a zero width negative lookahead on a string or a charset.
            whitespace();
            Term t = new Term();
            t.not = new ArrayList<>();
            if (peek() == '[' || peek() == '~') t.not.add(charset());
            else if (nameStart(peek())) t.not_ref = name();
            else literal().codePoints().forEach(cp -> { BitSet b = new BitSet(); b.set(cp); t.not.add(b); });
            whitespace(); return t;
        }
        String m = mark(); Term t;
        if (peek() == '%') {
            // parse_ixml_error: (mark, s)?, -"%error", s, (-">", s, alias, s)?.
            if (!source.startsWith("%error", pos)) throw error("expected %error");
            pos += 6;
            // A . ends the rule unless a name continues after it, as in is_ixml_name_follower in C.
            boolean follows = peek() >= 0 && nameFollower(peek())
                && !(peek() == '.' && (pos + 1 == source.length() || !nameFollower(source.codePointAt(pos + 1))));
            if (follows) throw error("expected %error");
            whitespace();
            addErrorRules();
            t = Term.call(ERROR_RULE); t.alias = alias(); t.mark = m; return t;
        }
        if (peek() == '[' || peek() == '~') { t = Term.match(charset()); t.chars_text = charset_text; }
        else if (peek() == '\'' || peek() == '"' || peek() == '#') {
            String value = literal();
            List<Term> chars = new ArrayList<>();
            value.codePoints().forEach(cp -> { BitSet b = new BitSet(); b.set(cp); Term ch = Term.match(b); ch.mark = m; ch.chars_text = quote(cp); chars.add(ch); });
            if (chars.size() == 1) t = chars.get(0);
            else { Rule r = generated(); r.alternatives.add(chars); t = call(r); }
        } else {
            t = Term.call(name()); t.alias = alias(); t.mark = m; return t;
        }
        if (m.equals("@")) throw error("terminal mark must be ^ or -");
        if (t.ref == null) t.mark = m;
        whitespace(); return t;
    }
    /** Without recovery %error matches nothing. Remove the alternatives that call it, and then
     *  the alternatives that call a rule that has no alternatives left, eg the rules of %error+,
     *  so that the analyzer sees a grammar where every rule derives something. */
    private void removeErrorAlternatives() {
        Set<String> dead = new HashSet<>();
        boolean changed = true;
        while (changed) {
            changed = false;
            for (Rule r : rules.values()) {
                if (r.alternatives.isEmpty() && !r.name.equals(start) && dead.add(r.name)) changed = true;
            }
            for (Rule r : rules.values()) {
                if (r.alternatives.removeIf(alt -> alt.stream().anyMatch(t -> t.ref != null && dead.contains(t.ref)))) changed = true;
            }
        }
        for (String name : dead) rules.remove(name);
    }
    /** Add the rules of %error once, like add_error_rules in ixml.c, but right recursive:
     *    %error =< -%errors.  -%errors = -%errorchar, -%errors | -%errorchar.  -%errorchar =< ~[].
     *  A skipped character costs 2 and an error 1 more, so the fewest skipped characters win
     *  and then the fewest errors. Without recovery %error has no alternatives. */
    private void addErrorRules() {
        if (has_error) return;
        has_error = true;
        Rule error = new Rule(ERROR_RULE); error.cost = 1; rules.put(error.name, error);
        Rule errors = new Rule("%errors"); errors.mark = "-"; rules.put(errors.name, errors);
        Rule errorchar = new Rule("%errorchar"); errorchar.mark = "-"; errorchar.cost = 2; rules.put(errorchar.name, errorchar);
        if (!recovery) return;
        error.alternatives.add(new ArrayList<>(List.of(call(errors))));
        errors.alternatives.add(new ArrayList<>(List.of(call(errorchar), call(errors))));
        errors.alternatives.add(new ArrayList<>(List.of(call(errorchar))));
        BitSet any = new BitSet(); any.set(0, EOF);
        Term c = Term.match(any); c.chars_text = "~[]";
        errorchar.alternatives.add(new ArrayList<>(List.of(c)));
    }
    private String literal() {
        if (peek() == '#') return new String(Character.toChars(encoded()));
        return string();
    }
    // parse_ixml_string: doubled quote escapes, codepoint decoding, bounded EOF.
    private String string() {
        int quote = take();
        if (quote != '\'' && quote != '"') throw error("expected string or encoded character");
        StringBuilder b = new StringBuilder();
        while (true) {
            int c = take(); if (c < 0) throw error("string not terminated");
            if (c == quote && !eat(quote)) return b.toString();
            if (c >= 0xd800 && c <= 0xdfff) throw error("invalid Unicode scalar");
            b.appendCodePoint(c);
        }
    }
    private int encoded() {
        if (!eat('#')) throw error("expected #");
        int begin = pos; long value = 0;
        while (peek() >= 0 && ((peek() >= '0' && peek() <= '9') || (peek() >= 'a' && peek() <= 'f') || (peek() >= 'A' && peek() <= 'F'))) {
            value = value * 16 + Character.digit(take(), 16);
            if (value > 0x10ffff) throw error("encoded character out of range");
        }
        if (pos == begin || (value >= 0xd800 && value <= 0xdfff)) throw error("invalid encoded character");
        return (int)value;
    }
    private BitSet charset() {
        boolean exclude = eat('~'); whitespace(); expect('['); BitSet bits = new BitSet();
        // The text, like the C version names the charset rule: every range, character and category.
        List<String> parts = new ArrayList<>();
        if (peek() != ']') do {
            whitespace();
            if (peek() >= 'A' && peek() <= 'Z') {
                String category = Character.toString(take());
                if ((peek() >= 'a' && peek() <= 'z') || peek() == 'C') category += Character.toString(take());
                bits.or(category(category)); whitespace();
                parts.add(category);
            } else {
                String from = literal(); whitespace();
                if (eat('-')) {
                    whitespace(); String to = literal(); whitespace();
                    if (from.codePointCount(0, from.length()) != 1 || to.codePointCount(0, to.length()) != 1)
                        throw error("range endpoints must be single characters");
                    int lo = from.codePointAt(0), hi = to.codePointAt(0);
                    if (lo > hi) throw error("reversed character range");
                    bits.set(lo, hi + 1);
                    parts.add(lo == hi ? quote(lo) : quote(lo) + "-" + quote(hi));
                } else from.codePoints().forEach(cp -> { bits.set(cp); parts.add(quote(cp)); });
            }
        } while (eat(';') || eat('|'));
        expect(']');
        charset_text = (exclude ? "~[" : "[") + String.join("; ", parts) + "]";
        if (exclude) bits.flip(0, EOF);
        bits.clear(0xd800, 0xe000); return bits;
    }
    private BitSet category(String code) {
        String valid = "L Lu Ll Lt Lm Lo LC M Mn Mc Me N Nd Nl No P Pc Pd Ps Pe Pi Pf Po S Sm Sc Sk So Z Zs Zl Zp C Cc Cf Cs Co Cn";
        if (!Arrays.asList(valid.split(" ")).contains(code)) throw error("unknown Unicode category: " + code);
        String[] categories = {"Cn", "Lu", "Ll", "Lt", "Lm", "Lo", "Mn", "Me", "Mc", "Nd",
            "Nl", "No", "Zs", "Zl", "Zp", "Cc", "Cf", "", "Co", "Cs", "Pd", "Ps", "Pe", "Pc",
            "Po", "Sm", "Sc", "Sk", "So", "Pi", "Pf"};
        BitSet b = new BitSet();
        for (int cp = 0; cp < EOF; cp++) {
            String actual = categories[Character.getType(cp)];
            if (!(cp >= 0xd800 && cp <= 0xdfff) &&
                (actual.equals(code) || (code.equals("LC") && (actual.equals("Lu") || actual.equals("Ll") || actual.equals("Lt"))) || (code.length() == 1 && actual.startsWith(code)))) b.set(cp);
        }
        return b;
    }
}
