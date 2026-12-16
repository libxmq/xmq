# The Earley parser of xmq in pseudo code

This describes an Earley parser for ixml with the three extensions of xmq:

- `!x` the not operator: continue only if the input ahead does not match `x`.
- `name =< alts.` the cost: of several parses, the one with the lowest sum of costs is chosen.
- `name =* alts.` the controlled ambiguity: all alternatives that match are kept in the output.

It is written to be implemented from scratch. The C engine (`src/main/c/parts/yaep*.c`) gives
the same results with other data structures, see the last section. How the operators are used is in
`IXML_NOT_AND_COST_OPERATORS.md`.

The work is done in four steps:

1. Rewrite the grammar to plain rules.
2. Recognize: build one set of items per input position, from left to right.
3. Choose the tree: walk the sets from the end, using the costs.
4. Print the tree as xml.

## 1. The grammar

The input is an array of code points, `input[0..n-1]`. Positions are between the characters, `0..n`.

```
Rule        lhs: Nonterminal, rhs: [Ref], cost: int, position: int   # one alternative
Nonterminal name, mark, rules: [Rule], keep: bool, generated: bool
Ref         symbol, mark, alias                                      # one place in a rhs

symbol is one of
  Char(test)        matches one character: a literal character, a charset or an excluded charset
  Nonterminal
  Not(sequences)    the not operator, matches the empty input
  Insert(text)      ixml +"text", matches the empty input
```

Rewrite the ixml grammar like this:

| ixml | becomes |
|---|---|
| `a = x \| y.` | one Rule per alternative, `position` is 1, 2, ... |
| `a =<< x \| y.` | every alternative gets `cost` 2, the number of `<`. Without `<` the cost is 0. |
| `a =* x \| y.` | `keep = true` on the nonterminal, the cost is 0 |
| `"abc"` | three Char in a row, each with the mark of the string |
| `(x \| y)` | a generated nonterminal `G = x \| y.` |
| `x?` | `G = x \| .` |
| `x+` | `G = x \| G, x.` |
| `x*` | `G = . \| G, x.` |
| `x++s` | `G = x \| G, s, x.` |
| `x**s` | `(x++s)?` |
| `!x` | `Not(sequences)`, see below |

Generated nonterminals have `generated = true`, the mark `-` and cost 0. Use exactly these rewrites:
they decide which parses exist, and therefore what is reported as ambiguous.

A mark or an alias (`-x`, `^x`, `@x`, `x>y`) belongs to the `Ref`, not to the nonterminal, since
the same parsed nonterminal can be shared by places with different marks.

Grammar errors: `=*` together with a cost (`=<*`), and `=*` on an attribute (`@`).

### The sequences of a not operator

`Not.sequences` is a list of sequences of character tests. It is computed from the grammar:

```
!"abc"      one sequence of three tests
![L; "_"]   one sequence of one test
!name       one sequence per alternative of the rule name
```

For `!name`, every alternative must be a fixed sequence of characters: strings, charsets and calls of
other such rules. A rule called from inside a sequence must have a single alternative, or only
alternatives of one character, which are merged into one test. A repetition, an option, an empty
alternative or a recursion is a grammar error. Marks have no meaning here.

```
blocked(not, pos):              # does the input from pos match?
    for seq in not.sequences:
        if pos + len(seq) <= n and every seq[j] matches input[pos+j]: return true
    return false
```

Nothing matches beyond the end of the input, so at the end a not operator never blocks.

## 2. Recognize

An item `(rule, dot, from)` in the set `S[k]` means: the rule started at `from`, and the symbols before
the dot match `input[from..k-1]`.

```
recognize(start):
    for rule in start.rules: add(0, rule, 0, 0)
    for k in 0..n:
        if S[k] is empty: fail(k-1)
        for item (rule, dot, from) in S[k], including those added during the loop:
            if dot == len(rule.rhs):
                complete(k, rule.lhs, from)
                continue
            X = rule.rhs[dot].symbol
            if X is Char:
                if k < n and X matches input[k]: add(k+1, rule, dot+1, from)
            else if X is Insert:
                add(k, rule, dot+1, from)
            else if X is Not:
                if not blocked(X, k): add(k, rule, dot+1, from)
            else:                                       # predict a nonterminal
                waiting[k][X].append(item)
                for r in X.rules: add(k, r, 0, k)
                if k in origins[k][X]:                  # X has already matched the empty input here
                    add(k, rule, dot+1, from)
    if no from == 0 in origins[n][start]: fail(n)

complete(k, N, from):
    if from in origins[k][N]: return
    origins[k][N].add(from)
    for item (r, d, f) in waiting[from][N]: add(k, r, d+1, f)

add(k, rule, dot, from):
    append (rule, dot, from) to S[k] unless it is already there
```

Why this is right:

- **The empty input.** When `from == k`, `waiting[k][N]` can still grow after `complete`. The last
  `if` of the prediction takes care of the items that come later. No table of nullable
  nonterminals is needed, which matters since `c = !"x".` is empty only at some positions.
- **The not operator** depends only on the input and `k`, never on other items. It can be tested as
  soon as the dot reaches it, and an item after it exists only if it did not block.
- **Costs and `=*`** are not used here. They never change which inputs are accepted.

Keep `S`, `origins` and the items for the next step. `waiting` is not needed any more.

### Syntax errors

`fail(p)` is an error at position `p`: the sets up to `S[p]` exist, but no item could read `input[p]`
(or the input ended too early, `p == n`). Expected are the Char symbols after a dot in `S[p]`.

The end of the input is expected too if `input[0..p-1]` is accepted on its own. Do not look for a completed
start rule in `S[p]`, a not operator may have looked beyond `p` and blocked it. Run `recognize` on the
shorter input instead (or only its last positions, as many as the longest not sequence).

## 3. Choose the tree

A tree is a rule with a subtree for each nonterminal of its rhs. The cost of a tree is the sum of the
costs of all its rules, including hidden and generated ones. The tree is built from the end of each
rule to its start, and the best way to build each part is remembered.

```
Node   nonterminal, alts: [Alt], cost, ambiguous       # more than one alt only when keep is true
Alt    rule, parts: [Part], cost, ambiguous
Part   ref, value: a character, a Node, or nothing     # nothing for Not and Insert

best_node(N, i, k):                        # remember the result for (N, i, k), see loops
    alts = []
    for rule in N.rules, if (rule, len(rule.rhs), i) in S[k]:
        if (rule, i, k) is in building:    # the rule would contain itself over the same input
            loop_found = true; continue    # a global flag, false at the start
        building.push(rule, i, k)
        a = best_parts(rule, len(rule.rhs), i, k)
        building.pop()
        if a exists: alts.append(Alt(rule, a.parts, a.cost + rule.cost, a.ambiguous))
    if alts is empty: return none
    low = the lowest cost in alts
    if N.keep:
        chosen = alts                      # all of them, whatever they cost
        tie = false
    else:
        cheapest = the alts with cost low
        chosen = [cheapest[0]]
        tie = len(cheapest) > 1
    return Node(N, chosen, low, tie or any ambiguous in chosen)

best_parts(rule, dot, i, k):               # the symbols before the dot, over input[i..k-1]
    if dot == 0: return (i == k) ? (parts [], cost 0, not ambiguous) : none
    ref = rule.rhs[dot-1]; X = ref.symbol
    found = []
    if X is Char:
        if k > i and X matches input[k-1] and (rule, dot-1, i) in S[k-1]:
            p = best_parts(rule, dot-1, i, k-1)
            if p exists: found.append(p + Part(ref, input[k-1]))
    else if X is Not or Insert:
        if (rule, dot-1, i) in S[k]:
            p = best_parts(rule, dot-1, i, k)
            if p exists: found.append(p + Part(ref, nothing))
    else:
        for m in origins[k][X], if m >= i and (rule, dot-1, i) in S[m]:
            c = best_node(X, m, k)
            if c is none: continue
            p = best_parts(rule, dot-1, i, m)
            if p exists: found.append(p + Part(ref, c))    # adds the costs, ors ambiguous
    if found is empty: return none
    keep the first one with the lowest cost
    it is also ambiguous if several had that cost
    return it

root = best_node(start, 0, n)
ambiguous = root.ambiguous or loop_found
```

What follows from this:

- **The parse is ambiguous** (`ixml:state="ambiguous"` on the root element) if `ambiguous`. An ambiguity inside an
  alternative that lost on its cost does not count. Equal lowest costs do. Which of the equal trees is
  printed is not specified, so do not test for it. (When the grammar has a cost the C engine prints all the
  cheapest alternatives, in the form of the controlled ambiguity, otherwise one of the trees.)
- **A grammar without costs** needs no special case: every cost is 0, so every choice is a tie.
- **A `keep` node** is not ambiguous by having several alternatives. Outside it costs as much as its
  cheapest alternative. Costs inside an alternative are decided as usual. If one alternative can split its
  input in several ways (`item =* x, x.`), that is an ordinary choice: the cheapest split, ambiguous on a tie.
- **Why the best part is enough:** the costs are only added, so the cheapest tree consists of the
  cheapest subtrees. All parses never have to be built.

### Loops

In `a = a | "x".` the rule `a = a` can contain itself over the same input, so there are infinitely many
trees. `building` stops this: no rule contains itself over the same span. The parse is then always ambiguous, also
when the loop was in an alternative that cost more or gave no tree, therefore `loop_found` is global.

The result of `best_node` then depends on what is being built, so it can not always be remembered.
Call a nonterminal *looping* if it can derive itself with only possibly empty symbols around it (a Not or an
Insert is possibly empty). Then:

- `best_node(N, i, k)`: always remember it if `N` is not looping. If it is looping, remember it and
  use the remembered result only when no rule in `building` has the span `i, k`.
- `best_parts(rule, dot, i, k)`: always remember it if `rule.lhs` is not looping, otherwise only if `k` is
  before the end of the rule being built.

This can be exponential in the number of rules of a loop. To share more, remember the result of a looping
nonterminal also by the set of looping rules in `building` with the span `i, k`: it depends on nothing else.

### Recursion

The depth is proportional to the length of the input (`x*` is left recursive). Use an explicit stack, or a
large one.

## 4. Print the tree

`mark(ref)` is the mark of the Ref if it has one, otherwise the mark of the nonterminal (default `^`).
`name(ref)` is the alias of the Ref, otherwise the name of the nonterminal. The root has no Ref, use
the mark and name of the start rule.

```
print_parts(parts, element):
    for part in parts:
        if part is a character:  if its mark is not "-": append the character as text to element
        if part is an Insert:    append its text
        if part is a Not:        nothing
        if part is a Node:       print_node(ref, node, element)

print_node(ref, node, element):
    if mark(ref) == "@":     set the attribute name(ref) of element to text_of(node)
    else if node has several alts: print_ambiguous(ref, node, element, false)
    else if mark(ref) == "-": print_parts(node.alts[0].parts, element)
    else:                    print_parts(node.alts[0].parts, a new child name(ref) of element)

text_of(node):               # all text below, whatever the marks of the nonterminals are
    dynamic error if a node below has several alts
    join the characters not marked "-" and the inserted texts, in order
```

The same attribute twice on an element is a dynamic error (D02), see the ixml specification for the others.

### The controlled ambiguity

The attributes are in the namespace `https://libxmq.org/ns` with the prefix `xmq` and are empty, except
`position`. A hidden element is printed here, marked, so that a later transform can choose:

```
print_ambiguous(ref, node, element, is_alternative):
    e = new child name(ref) of element, with xmq:ambiguous
    if is_alternative: add xmq:alternative
    if mark(ref) == "-": add xmq:hidden
    for alt in node.alts, in the order of rule.position: print_alternative(alt, e)

print_alternative(alt, element):
    parts = alt.parts without those of Not
    if there is exactly one part, and it is a Node of a nonterminal that is not generated,
       and its mark is not "@":
        (ref, node) = that part
        if node has several alts: print_ambiguous(ref, node, element, true); return
        e = new child name(ref) of element, with xmq:alternative
        if mark(ref) == "-": add xmq:hidden
        print_parts(node.alts[0].parts, e)
    else:
        e = new child xmq:_ of element, with xmq:alternative, xmq:hidden, xmq:position=rule.position
        print_parts(alt.parts, e)
```

To choose an alternative afterwards: keep one `xmq:alternative`, replace each `xmq:hidden` element with its
children, and drop the `xmq:` attributes.

## 5. Test cases

| grammar | input | result |
|---|---|---|
| `s = 'a', !'b', ['a'-'z'].` | `ac` | `<s>ac</s>` |
| same | `ab` | error at position 1 |
| `s = w++' '. w = ['a'-'z']+, !k. -k = ['a'-'z'].` | `ab c` | `<s><w>ab</w> <w>c</w></s>` |
| same, without `, !k` and with `w+` for `w++' '` | `ab` | ambiguous |
| `s = e, 'b'. e = \| !'b'.` | `b` | `<s><e/>b</s>`, not ambiguous |
| `s = e. e = \| !'b'.` | (empty) | ambiguous |
| `s = 'xy' \| !'y'.` | `yx` | error at position 0, the end of the input is expected |
| `s = d \| e. d = i. e =< i. i = 'x'.` | `x` | `<s><d><i>x</i></d></s>` |
| `s = d \| e. d =< i. e =< i. i = 'x'.` | `x` | ambiguous |
| `s = a \| b. a = c, c. c =< 'x'. b =<<< 'xx'.` | `xx` | `<s><a><c>x</c><c>x</c></a></s>`, 2 is less than 3 |
| same with `b =<<` | `xx` | ambiguous, 2 and 2 |
| `s = a. a = a \| 'x'.` | `x` | ambiguous |
| `s = a. a = a?.` | (empty) | ambiguous |
| `s = 'z', b, 'q' \| 'zz', b, 'r'. b = e, !'z', 'x'. e = \| 'z'.` | `zzxr` | `<s>zz<b><e/>x</b>r</s>` |

```
s = item. -item =* a | b, 'y' | 'xy'. a = 'x', -'y'. b = 'x'.          input: xy

<s xmlns:xmq="https://libxmq.org/ns">
  <item xmq:ambiguous="" xmq:hidden="">
    <a xmq:alternative="">x</a>
    <xmq:_ xmq:alternative="" xmq:hidden="" xmq:position="2"><b>x</b>y</xmq:_>
    <xmq:_ xmq:alternative="" xmq:hidden="" xmq:position="3">xy</xmq:_>
  </item>
</s>
```

## 6. Making it fast

The steps above are complete. The C engine gets its speed from these changes, none of them changes the result:

- **Shared sets.** Most positions have the same items, only with other `from`. Store an item as a pair
  (rule, dot) plus the matched length `k - from`, and share the list of pairs (the *core*) between positions.
  The predicted items follow from the items that were moved, so they are found once per core.
- **Not operators in a shared core.** The prediction also depends on the not operators that it tested. Record
  each test and its result in the core, and reuse the core at another position only if all the tests
  give the same results there. Otherwise make a variant of the core.
- **Charsets are one symbol.** Do not expand a charset to one rule per character. Compute once per used
  character which charsets it belongs to, and let the scan look up the items waiting for each of them.
- **One index per core,** from a symbol to the items that wait for it and to its completed items. It
  replaces `waiting` and `origins`.
- **Trees.** When the grammar has no cost, take the first match, and look for a second one only to report
  the ambiguity.
