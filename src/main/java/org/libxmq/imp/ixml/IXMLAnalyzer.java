/* libxmq - spdx: MIT */
package org.libxmq.imp.ixml;

import java.util.*;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlElement;
import org.libxmq.imp.xml.XmlNode;
import org.libxmq.imp.ixml.IXMLGrammar.Rule;
import org.libxmq.imp.ixml.IXMLGrammar.Term;
import org.libxmq.imp.ixml.glr.IxmlFailure;
import org.libxmq.imp.ixml.glr.IxmlParser;

/** Character-level LL(*) analysis and parser-description DOM. Every decision gets a
 *  lookahead DFA, see IXMLLookahead. The parsers generated from a grammar use it, xmqj itself
 *  parses with IxmlParser, which takes any grammar. */
public final class IXMLAnalyzer {

    /** Fluent element helper on top of the xmq DOM. */
    static final class Element extends XmlElement {
        Element(String name) { super(name); }
        Element attr(String n, String v) { setAttribute(n, v); return this; }
        Element setText(String t) { setContent(t); return this; }
        Element addContent(XmlNode n) { appendRaw(n); return this; }
        Element addContent(Collection<? extends XmlNode> l) { for (XmlNode n : l) appendRaw(n); return this; }
    }
    private static XmlDocument doc(XmlElement root) {
        XmlDocument d = new XmlDocument(); d.setRootElement(root); return d;
    }
    private final IXMLGrammar grammar;
    private final List<Element> diagnostics = new ArrayList<>();
    private final Set<String> reachable = new LinkedHashSet<>();
    private final IXMLLookahead lookahead;
    private final Map<String, IXMLLookahead.Dfa> dfas = new LinkedHashMap<>();
    // Decisions without a static DFA, predicted at runtime, with the reason.
    private final Map<String, IXMLLookahead.Failure> dynamic = new LinkedHashMap<>();
    private IXMLAnalyzer(IXMLGrammar grammar) {
        this.grammar = grammar;
        grammar.refuseControlledAmbiguity();
        grammar.eliminateLeftRecursion();
        this.lookahead = new IXMLLookahead(grammar);
    }

    /** Analyze a grammar and parse a sample input with IxmlParser.
     * @param source iXML grammar
     * @param input sample input (not used to infer grammar properties), or null for no test
     * @return an analysis DOM containing diagnostics or a parser and test result
     */
    public static XmlDocument analyze(String source, String input) {
        return new IXMLAnalyzer(IXMLGrammar.parse(source)).analyze(input);
    }

    /** Analyze a grammar for code generation.
     * @param source iXML grammar
     * @return the analyzer, with the grammar, the reachable rules and the lookahead DFAs
     * @throws IllegalArgumentException if the grammar is not LL(*)
     */
    static IXMLAnalyzer compile(String source) {
        IXMLAnalyzer a = new IXMLAnalyzer(IXMLGrammar.parse(source));
        a.prepare();
        if (!a.diagnostics.isEmpty()) {
            StringBuilder b = new StringBuilder("grammar is not LL(*):");
            for (Element d : a.diagnostics) b.append("\n").append(d.attributeValue("rule")).append(": ").append(d.textContent());
            throw new IllegalArgumentException(b.toString());
        }
        return a;
    }

    IXMLGrammar grammar() { return grammar; }
    Set<String> reachable() { return reachable; }
    Map<String, IXMLLookahead.Dfa> dfas() { return dfas; }
    Map<String, IXMLLookahead.Failure> dynamic() { return dynamic; }
    IXMLLookahead lookahead() { return lookahead; }

    private Rule rule(Term t) { return grammar.rules.get(t.ref); }
    private boolean nullable(Term t) { return t.ref != null ? rule(t).nullable : t.chars == null; }
    private BitSet first(Term t) { return t.ref != null ? rule(t).first : t.chars == null ? new BitSet() : t.chars; }
    private boolean nullable(List<Term> terms) { return terms.stream().allMatch(this::nullable); }
    private BitSet first(List<Term> terms) {
        BitSet b = new BitSet();
        for (Term t : terms) { b.or(first(t)); if (!nullable(t)) break; }
        return b;
    }
    private static boolean union(BitSet into, BitSet from) {
        int before = into.cardinality(); into.or(from); return before != into.cardinality();
    }
    private BitSet select(Rule r, List<Term> a) {
        BitSet b = first(a); if (nullable(a)) b.or(r.follow); return b;
    }
    private void diagnose(String code, String rule, String text) {
        diagnostics.add(new Element("diagnostic").attr("code", code).attr("rule", rule).setText(text));
    }
    private void computeSets() {
        boolean changed;
        do {
            changed = false;
            for (Rule r : grammar.rules.values()) for (List<Term> a : r.alternatives) {
                if (!r.nullable && nullable(a)) { r.nullable = true; changed = true; }
                if (!r.productive && a.stream().allMatch(t -> t.ref != null ? rule(t).productive : t.chars == null || !t.chars.isEmpty())) {
                    r.productive = true; changed = true;
                }
                changed |= union(r.first, first(a));
            }
        } while (changed);
        grammar.rules.get(grammar.start).follow.set(IXMLGrammar.EOF);
        do {
            changed = false;
            for (Rule r : grammar.rules.values()) for (List<Term> a : r.alternatives) {
                BitSet suffix = (BitSet)r.follow.clone();
                for (int i = a.size() - 1; i >= 0; i--) {
                    Term t = a.get(i);
                    if (t.ref != null) changed |= union(rule(t).follow, suffix);
                    if (!nullable(t)) suffix.clear();
                    suffix.or(first(t));
                }
            }
        } while (changed);
    }
    private void findReachable() {
        Deque<String> todo = new ArrayDeque<>(); todo.push(grammar.start);
        while (!todo.isEmpty()) {
            String name = todo.pop(); if (!reachable.add(name)) continue;
            for (List<Term> a : grammar.rules.get(name).alternatives)
                for (Term t : a) if (t.ref != null) todo.push(t.ref);
        }
    }
    private void checkRules() {
        Map<String, Set<String>> left = new LinkedHashMap<>();
        for (Rule r : grammar.rules.values()) {
            Set<String> edges = new LinkedHashSet<>(); left.put(r.name, edges);
            for (List<Term> a : r.alternatives) for (Term t : a) {
                if (t.ref != null) edges.add(t.ref);
                if (!nullable(t)) break;
            }
        }
        for (String name : reachable) {
            Rule r = grammar.rules.get(name);
            Set<String> seen = new HashSet<>(); Deque<String> todo = new ArrayDeque<>(left.get(name));
            while (!todo.isEmpty()) {
                String n = todo.pop();
                if (n.equals(name)) { diagnose("left-recursion", name, "Rule can call itself without consuming input."); break; }
                if (seen.add(n)) todo.addAll(left.get(n));
            }
            if (!r.productive) diagnose("nonproductive", name, "Rule cannot derive a finite input string.");
        }
        if (!diagnostics.isEmpty()) return;
        for (String name : lookahead.decisions(reachable)) {
            if (System.getenv("XMQ_LL_TIME") != null) System.err.println("start " + name);
            long t0 = System.nanoTime();
            String result = "ok";
            try {
                dfas.put(name, lookahead.build(name));
            } catch (IXMLLookahead.Failure f) {
                if (f.code.equals("ambiguous")) {
                    diagnose(f.code, name, f.getMessage());
                } else {
                    // No static lookahead DFA (the lookahead is not regular, too large,
                    // or the context was lost): predicted at runtime by the generated parsers.
                    dynamic.put(name, f);
                }
                result = f.code;
            }
            if (System.getenv("XMQ_LL_TIME") != null) {
                IXMLLookahead.Dfa d = dfas.get(name);
                System.err.printf("%8.1f ms %-12s %-14s states=%d%n", (System.nanoTime() - t0) / 1e6, name, result,
                                  d == null ? -1 : d.states.size());
            }
        }
    }
    private void prepare() {
        findReachable();
        computeSets(); checkRules();
    }
    private XmlDocument analyze(String input) {
        Element root = new Element("analysis").attr("model", "LL(*)").attr("lookahead", "unicode-codepoint");
        prepare();
        root.attr("supported", Boolean.toString(diagnostics.isEmpty()));
        root.addContent(diagnostics);
        // Without diagnostics this describes the parser, else just the normalized grammar.
        Element parser = new Element(diagnostics.isEmpty() ? "parser" : "grammar").attr("start", grammar.start).attr("require-eof", "true");
        root.addContent(parser);
        for (String name : reachable) {
            Rule r = grammar.rules.get(name);
            Element e = new Element("rule").attr("name", name).attr("mark", r.mark)
                .attr("nullable", Boolean.toString(r.nullable)).attr("first", ranges(r.first)).attr("follow", ranges(r.follow));
            if (!r.alias.isEmpty()) e.attr("alias", r.alias);
            parser.addContent(e);
            IXMLLookahead.Dfa dfa = dfas.get(name);
            if (dfa != null) e.addContent(decision(dfa));
            IXMLLookahead.Failure dyn = dynamic.get(name);
            if (dyn != null) e.addContent(new Element("decision").attr("dynamic", "true").attr("reason", dyn.code).setText(dyn.getMessage()));
            for (List<Term> a : r.alternatives) {
                Element branch = new Element("alternative").attr("lookahead", ranges(select(r, a))); e.addContent(branch);
                for (Term t : a) {
                    Element operation;
                    if (t.ref != null) operation = new Element("call").attr("rule", t.ref);
                    else if (t.chars != null) operation = new Element("match").attr("set", ranges(t.chars));
                    else if (t.not != null) {
                        operation = new Element("not");
                        for (BitSet b : t.not) operation.addContent(new Element("match").attr("set", ranges(b)));
                    }
                    else operation = new Element("insert").attr("codepoints", codepoints(t.insertion));
                    operation.attr("mark", t.mark);
                    if (!t.alias.isEmpty()) operation.attr("alias", t.alias);
                    branch.addContent(operation);
                }
                if (a.isEmpty()) branch.addContent(new Element("empty"));
            }
        }
        if (input != null) {
            if (diagnostics.isEmpty()) root.addContent(test(input));
            else root.addContent(new Element("test").attr("status", "not-run"));
        }
        return doc(root);
    }
    private static Element decision(IXMLLookahead.Dfa dfa) {
        int k = dfa.maxLookahead();
        Element d = new Element("decision").attr("states", Integer.toString(dfa.states.size()))
            .attr("lookahead", k < 0 ? "unbounded" : Integer.toString(k));
        for (IXMLLookahead.State s : dfa.states) {
            Element st = new Element("state").attr("id", Integer.toString(s.id));
            if (s.predict >= 0) st.attr("predict", Integer.toString(s.predict + 1));
            for (IXMLLookahead.Edge e : s.edges) {
                String range = e.lo() == e.hi() ? hex(e.lo()) : hex(e.lo()) + "-" + hex(e.hi());
                st.addContent(new Element("edge").attr("on", range).attr("to", Integer.toString(e.target().id)));
            }
            d.addContent(st);
        }
        return d;
    }
    private Element test(String input) {
        XmlDocument d = IxmlParser.compile(grammar.source()).parseInputOrFailure(input, false);
        XmlElement root = d.rootElement();
        if (IxmlFailure.isFailure(d)) {
            XmlElement pos = root.element("pos"); // A dynamic error, eg D02, has no position.
            return rejected(pos == null ? 0 : Integer.parseInt(pos.textContent()) - 1, root.element("info").textContent());
        }
        Element accepted = new Element("test").attr("status", "accepted")
            .attr("consumed-codepoints", Integer.toString(input.codePointCount(0, input.length())));
        root.unlink();
        return accepted.addContent(new Element("tree").addContent(root));
    }
    private Element rejected(int offset, String message) {
        return new Element("test").attr("status", "rejected").attr("offset-codepoints", Integer.toString(offset)).setText(message);
    }
    private static String hex(int cp) { return cp == IXMLGrammar.EOF ? "EOF" : "#" + Integer.toHexString(cp); }
    private static String codepoints(String s) {
        StringJoiner j = new StringJoiner(" "); s.codePoints().forEach(cp -> j.add(hex(cp))); return j.toString();
    }
    private static String ranges(BitSet b) {
        StringJoiner j = new StringJoiner(" ");
        for (int lo = b.nextSetBit(0); lo >= 0;) {
            int end = b.nextClearBit(lo);
            // EOF is a separate lookahead symbol, never part of a scalar range.
            if (lo < IXMLGrammar.EOF && end > IXMLGrammar.EOF) end = IXMLGrammar.EOF;
            j.add(end == lo + 1 ? hex(lo) : hex(lo) + "-" + hex(end - 1));
            lo = b.nextSetBit(end);
        }
        return j.toString();
    }
}
