# The ixml engine (yaep.c)

The ixml engine is an Earley parser derived from yaep,
in `src/main/c/parts/yaep*.c`. In addition to ixml it
it supports the ixml `!` (not) operator and the cost operator.

## How `!` is encoded

A not operator becomes a special nonterminal named `|!S<string>`,
`|![charset]` or `|!~[charset]`.

## `!name`

Works when every alternative of the rule `name` is a fixed sequence of
characters, eg

    -namechar = ['a'-'z'; '0'-'9']

or

    -keyword = 'if', notid | 'else', notid

(encoded as `|!Nname`). A repetition, option or empty alternative is a
grammar error. `!` before a group is not supported.

## Predicate-only alternatives

An alternative made only of not operators, eg `(#a | !~[])` or
`-e = !'x'.`, is handled through the `not_empty_p` flag and `nullable_here()`.
Any new code path that advances over empty symbols must consider these too.

## Bisecting an engine bug

Use tiny grammars in the scratchpad:

    printf "s = 'a', (#a | !'x'), 'b'." > g.ixml; printf ab > in.txt
    build/default/release/xmq g.ixml in.txt

Test both acceptance and rejection (`ax` must fail). `xmq --trace` prints
the yaep trace, including every not operator check (`--debug` does not), and
`perf` is installed.

## Hidden rules and renames

`-x = [' ']` hides the element but keeps the characters; to drop them write
`-x = -[' ']`. A reference `rule>newname` keeps the mark of the definition,
so renaming a hidden `-rule` needs `^rule>newname` to produce an element.

## Related

- `tests/`: `ixml_parse_*`, `ixml_not_*` etc. exercise the `!` operator.
- `doc/how_not_operator_works.txt` and `doc/how_not_and_cost_operators_work.md`
  describe the not/cost operator machinery.
- The Java generator (via `imp/ixml`) shares the grammar vocabulary; generated
  functions are named `prefix_eat_<rule>` (C) and `eat_<rule>` (Java).

## Parsing ixml fast: characters as tokens

How the C ixml engine (the ixml grammar translated to a yaep grammar) turns the
unicode characters of the input into tokens, why the tokens are limited to the
characters actually used in the input, and what is still slow.

## The problem

An ixml grammar works on characters, and a charset can name a huge number of them:
`[L]` is every letter (about 130 000 code points), `~["a"]` is every code point
except `a`, more than a million. The Earley parser in yaep tracks the possible next
tokens of every state in a bitset with one bit per terminal (`terminal_bitset_t`,
sized by `num_terminals`, see `terminal_bitset_create` in
`src/main/c/parts/yaep_terminal_bitset.c`). With one terminal per possible code
point, 0x110000 of them, every bitset would be 136 KB and the grammar would have
a rule alternative for every character of every charset.

## The solution: only the characters of the input are tokens

A parse only ever sees the characters in its input. So before each parse the
grammar is narrowed down to those characters.

### 1. Scan the input

`xmqParseBufferWithIXML` (`src/main/c/xmq.c`) first checks that the input is valid
UTF-8, then calls `scan_content_add_terminals` (`src/main/c/parts/ixml.c`), which
decodes the input once:

- every code point seen for the first time gets a terminal named `#hex`, eg `#61`
  for `a`, with the code point as its code, unless the grammar already has it (a
  literal like `'a'`). This also gives better errors: a character that is in no rule
  is a syntax error at line:col instead of an unknown token.
- `state->used_unicodes` remembers the code points seen by earlier parses with the
  same grammar. With `--lines` every line is a parse, and only the characters that
  are new on a line are added.

### 2. Charsets are class terminals

Every charset of the grammar is one terminal of yaep, a class terminal
(`is_class`), named after the charset, eg `[L]` or `~[-#78]` (the mark is part of
the name, see `generate_charset_rule_name`). `ixml_to_yaep_read_terminal` gives yaep
the character terminals first and then the charsets, with codes from 0x110000 up, so
they never collide with a code point. A class is never an input token, so it is left
out of `symb_code_trans_vect`.

After all terminals are read, `set_terminal_classes` (`yaep.c`) asks
`ixml_class_has_code` (a range test or `category_has_code` per part, negated for
`~[...]`) which classes each character terminal is a member of, and stores:

- `classes`/`num_classes`: the class symbols of the terminal;
- `match`: a terminal bitset with the terminal itself and its classes;
- `grammar->max_terminal_classes`: the most classes of one terminal.

A rule refers to a charset like any terminal, with its tmark in `rule->marks`. A
mark on a class is a terminal mark: `-` deletes the character. (The `%error` rules
refer to `~[]` with no mark for that reason.) A scanned class becomes a terminal node
with the code of the input character (`yaep_tree.c`), the not operators `|![..]` and
`|!N` test membership with `match` (`match_not_rule`), and the expected lists report a
class as `YAEP_EXPECTED_CLASS`, printed as the charset.

Until D115 (2026-12) a charset was instead a nonterminal with one rule per input
character it contained (`[L] = 'a' | 'b' | ...`). That split the state set cores per
character, see "Class terminals: fewer cores" below.

### 3. Dense terminal numbers and small bitsets

The grammar is then read into yaep (`yaep_read_grammar` with
`ixml_to_yaep_read_terminal`). yaep numbers the terminals densely, `term_id`
0..N-1, where N is the number of literal characters in the grammar, the
characters of the input and the charsets. The `match` bitsets have N bits. For a normal text
input N is a few hundred, not a million.

### 4. From input bytes to tokens

During the parse `default_read_token` (`src/main/c/parts/yaep.c`) decodes the next
UTF-8 character and returns its code point as the token code. yaep maps the code to
its terminal with `symb_find_by_code` (`src/main/c/parts/yaep_symbols.c`):

- normally through `symb_code_trans_vect`, an array indexed by `code - min_code`,
  built by `symb_finish_adding_terms`. Its size is the range of the codes, max-min,
  not the number of terminals.
- if the codes are too far apart, more than `MAX_SYMB_CODE_TRANS_VECT_SIZE` (200000),
  eg an input with `a` (0x61) and a tag character (0xe0001), the array is not built
  and the terminal is found in the hash table `map_code_to_symb`. (This used to be an
  assert that aborted the parse, see `tests/ixml_parse_066_far_apart_code_points.test`.)

## Only the new characters are scanned

The scan once cost about a million steps on every parse, also on every line with
`--lines` (a 1 MB array cleared, every `~[...]` looping over all 0x110000 code points).
Now only the code points that are new in this parse get a terminal; with `--lines`
most lines add nothing. The benchmark `ixml_lines` went from 1.365 s to 0.912 s.

The class memberships are computed on every grammar read, about (characters x
charsets) tests, a few thousand for a C grammar on a C file. That is not measurable:
crontab.ixml with `--lines` over 20 000 lines went from 7.8 s (charset rules) to
3.6 s (class terminals).

## The Java Earley parser does the same

The Java Earley parser (`src/main/java/org/libxmq/imp/ixml/earley`) reads the input
as UTF-8 bytes. The input is never turned into a String (two bytes per char) or an
int[] of code points (four bytes per code point).

- `Utf8.decode` decodes one code point from a `byte[]` and rejects invalid UTF-8 like
  `find_invalid_utf8`. The failure document is the same as the one from C.
- `Tokens` gives each used code point a dense token number, like the yaep `term_id`.
  The single character literals of the grammar get their tokens first. A code point
  of the input that has no token gets the next free number. Code points are looked up
  in a two level table (page, then offset), so code points far apart are no problem.
- `Chart` is built by one scan of the bytes. It does the UTF-8 check and the token
  lookup in the same pass, and each Earley set stores the token at its position. The
  code points that the grammar has not seen before are sorted and added to the token
  sets of the charsets that contain them (`Grammar.addUsed`), like the C engine once
  added charset rules.
- Every terminal (`Grammar.Chars`) has a `BitSet` of the tokens it matches, one bit
  per token. The scan step of the parser tests the token, not the code point.
- The grammar keeps its tokens between parses, like `used_unicodes`. `IXML` keeps one
  Earley grammar per compiled grammar, and `xmqj --lines --traceixml` uses one grammar
  for all lines.

The token sets are not used to prune the predictions: yaep has no static lookahead
either (D116).

## The state sets and their caches

A state set (`YaepStateSet`) is a core plus matched lengths:

- the **core** (`YaepStateSetCore`) holds the dotted rules: the started ones (leading,
  with a matched length each) and the predicted ones (matched length 0). Cores are shared
  between positions through `cache_stateset_cores`. A core whose expansion made not
  operator checks has variants (`next_variant`); a variant is reused only if
  `not_checks_match` gives the same results at the new position.
- the **matched lengths** are shared through `cache_stateset_matched_lengths`, and core
  plus matched lengths (a whole set) through `cache_stateset_core_matched_lengths`.
- **cspc** (`core_symb_to_predcomps`, `yaep_cspc.c`), keyed by (core, symbol), holds the
  dotted rules of the core waiting for the symbol (used by the scan and by completions)
  and the completed rules with that lhs. It is the largest part of the memory: 72-84% of
  yaep's memory on C and Java sources was cspc vectors, their table and the core dotted
  rules, all proportional to the number of cores.
- there is no **goto cache** (D119). It mapped (set, token) to the next set, but on ixml
  grammars it hit 0-20% and saved about what its lookups cost.

A scan at position i (`perform_parse`, `find_scan_cspcs`) looks up the cspc of the
current core for the input terminal and for each of its classes, scans the dotted rules
of those vectors (they have none in common, a dotted rule waits for one symbol), then
completes (`check_leading_dotted_rules`), builds or finds the new core
(`convert_leading_dotted_rules_into_new_set`) and predicts (`expand_new_set`).

## XMQ_EARLEY_SETTINGS

Turns the optimizations of the C engine on and off to measure them, eg
`XMQ_EARLEY_SETTINGS="-cores +stats"` (`read_earley_settings`, doc/xmq.1). Java parses
the variable and reports the same errors, but the settings do nothing there.

- `+cores` (default) shares the cores. `-cores` makes a new core at every position:
  languages.xmq takes 7.7 s and 795 MB instead of 0.14 s and 46 MB.
  `tests/test_cmd_018_not_core_reuse.sh` checks that cores are reused.
- `+stats` prints, for every parse, lines starting with `earley ` on stderr: the
  settings, input, grammar, time (input, parse, tree), sets, cores (lookups, reused, new,
  variants), matched lengths, dotted rules (added, duplicates), steps (scans,
  completions, not checks), classes (lookups, hits), cspc, tree nodes,
  and the memory of every part and hash table (elements, size, searches, collisions).
  Run it before and after any optimization of yaep; `scripts/yaep_speed_test.sh`
  measures the speed.

## No static lookahead

yaep had a static lookahead (FIRST of the rest of a dotted rule, plus FOLLOW of the lhs)
and a dynamic one (level 2, never used), and the goto cache was keyed also by the next
token. The lookahead was removed (D116): with `+lookahead` it saved little time on ixml, since one
character rarely rules anything out (almost every rest of a keyword, name, number or
string can start with a letter or digit, and the decisions at word boundaries are made by
the not operators), it lost the expected lists of syntax errors, and it was code the
Java parser would have to mirror. A token based grammar (IF, IDENT, NUMBER) has much
sharper FIRST sets, which is where yaep's lookahead came from. "Lookahead" in yaep now
means only the not operators.

## Class terminals: fewer cores

With a charset as a nonterminal with one rule per character, the item `[L] = 'c' ·`
after a scan differs per character, so a word like `return` went through a different
core at every letter. As class terminals the item is `X = ... [L] ·` whatever the letter,
and the predicted items `[L] = · 'c'` (half of the charset steps) are gone. Measured
against the charset rules (D115), output identical on all 68 C sources (c.ixml) and 219
Java sources (java.ixml) of xmq:

| input | cores | dotted rules | yaep memory | wall |
|---|---|---|---|---|
| always.o.source (c.ixml) | 1399 -> 883 | 8.0 M -> 2.9 M | 17.4 -> 10.0 MB | 0.33 -> 0.27 s |
| xml.o.source (c.ixml) | 1542 -> 926 | 12.7 M -> 4.3 M | 20.9 -> 12.1 MB | 0.63 -> 0.45 s |
| yaep_util.o.source (c.ixml) | 1637 -> 956 | 16.9 M -> 5.6 M | 23.7 -> 14.3 MB | 0.78 -> 0.65 s |
| IXMLGrammar.java (java.ixml) | 1563 -> 869 | 2.2 M -> 0.96 M | 17.7 -> 9.0 MB | parse 0.142 -> 0.074 s |

The cost is the class lookups of the scan: on IXMLGrammar.java 235 271 lookups, 8.5% hits
(`earley classes` in `+stats`). It also fixed two old bugs: an overlapping charset
(`['a'-'z'; L]` with `a`) made two identical rules and an ambiguous parse, and `^[L]` made
an element named `[^L]` (D03).

## Future performance improvements

- **A merged scan vector per (core, input terminal)**, if the class lookups show up in a
  profile: today each scan looks up the cspc of the terminal and of each of its classes
  (up to 16 for java.ixml), and most of them miss.
- **Run-length fast-forward**: a word, number or string terminated by a not operator
  (`name = [L]+, ![L]`) still builds a set per character. With class terminals the core
  stays the same along the run, so a mode that recognizes "same core, same class, matched
  lengths +1" could skip ahead and synthesize the sets the tree builder needs. It must be
  exact (decided per core, verified, falling back to the normal parse), and tested
  differentially against the normal parse.

Measured earlier with `perf` on the benchmark `ixml_lines`, where C (0.91 s) was slower
than xmqj (0.50 s), before the class terminals:

- **The per parse caches in yaep are created too big.** At the start of every parse
  (`src/main/c/parts/yaep.c`, where `cache_stateset_cores` etc are created) the hash
  tables `cache_stateset_matched_lengths` and `cache_stateset_core_matched_lengths`
  get at least 20000 entries each, whatever the length of the input. For a line of 55
  characters that is about 40 000 slots
  calloced and freed per parse: `create_hash_table` is 10% of the run time. Sizing them
  from the input length (the tables grow when needed), or clearing and reusing them
  between parses, should remove most of it.
- **The hash table lookups.** `find_hash_table_entry` is 20% of the run time, used for
  the state sets and the cores of the Earley parser. Cheaper hash
  functions, or fewer lookups (eg caching the last lookup), would help every ixml parse,
  not only `--lines`. Since then the cspc lookup is an array (D118). Mixing the bits of
  every hash value (the murmur3 finalizer) gained nothing: the tables are already spread
  close to ideal, the cost is the indirect calls and the cache misses of the lookups.
- **The grammar is read into yaep again on every parse** (`yaep_read_grammar` in
  `xmqParseBufferWithIXML`), with the yaep symbol tables, the terminal bitsets and the
  core_symb_to_predcomps tables (`yaep_cspc.c`) rebuilt from scratch. When no code
  point is new the grammar is unchanged and all of it could be kept. When a code point is
  new only its terminal and its class memberships are added.
- **The translation from code point to terminal** (`symb_code_trans_vect`) is an array
  over the range of the code points, or a hash lookup when they are too far apart. A
  two level table (plane, then offset) mapping directly to the dense `term_id` would be
  fast and small for any input.
- **`used_unicodes` is 1 MB per grammar**, a byte per code point. A bitset (136 KB), or a
  hash set of the used code points, is enough.
- **The UTF-8 check and the scan read the input twice.** `ixml_reject_invalid_utf8` and
  `scan_content_add_terminals` could be one pass, but both are below 0.1% of the run
  time even for a single 166 KB parse, so this only matters as a cleanup.

## Tree building, costs and ambiguity

Measured on c.ixml v1d (now c_v1.ixml) parsing the preprocessed dist/xmq.c (`gcc -E`, 7.5 MB, 242 000
lines), with `+stats` and `perf`. Recognition takes 8.2 s, tree building 34 s, the whole
run 51 s and 5.7 GB.

**Where the tree time goes.** c.ixml has costs (`=<`), so yaep keeps all parses
(`one_parse_p` off, `cost_p` on). `build_parse_tree` builds a shared forest of 26.1 M
abstract nodes and 6552 `ALT` nodes, then `find_minimal_translation` prunes it. In the
profile:

- `build_parse_tree` 44%, of which about 36% is the sharing table
  `map_rule_orig_statesetind_to_internalstate` (one lookup and one kept state of about
  72 bytes for every completed rule over a span). Only 19 390 of its 26.1 M lookups find
  an existing node.
- `traverse_pruned_translation` 14.5%: every node and node name of the pruned tree goes
  into `set_of_reserved_memory`, a hash table of pointers, so that the other nodes can be
  freed through `tnodes_vlo` and a second table `freed`.
- `prune_to_minimal` 2%, `yaepFreeTree` 3%, the conversion to the dom
  (`generate_dom_from_yaep_node`) 2.5%. Building the dom directly from yaep would save
  little.

The forest does not copy subtrees. `copy_anode` copies a parent node when its children
split the input differently, and a shared node is copied when a parent wants another mark
or alias; both point at the same children. The memory goes to the kept states and the
tables: 5.7 GB against 3.1 GB with one parse.

| c.ixml on dist/xmq.c | tree | wall | rss |
|---|---|---|---|
| with costs (all parses, pruned) | 34.1 s | 50.7 s | 5.7 GB |
| no costs, `--ixml-all-parses` (no pruning) | 21.9 s | 38.5 s | 5.4 GB |
| no costs, one parse | 4.3 s | 19.2 s | 3.1 GB |

Without costs the one parse is arbitrary at the ambiguities: 14 026 output lines differ,
eg `(T)(x)` becomes a call instead of a cast, and only the root gets
`ixml:state=ambiguous`.

**Where the ambiguities are.** With all parses and no costs there are 3276 ambiguous
places, always at the rule where the parses split, while the cost sits lower down:

| places | split rule | alternatives | where the cost is |
|---|---|---|---|
| 2594 | `-block_item` | `statement` / `declaration` | `expression_statement`, inside `statement` |
| 308 | `cast_expression` | the cast / the call | `-call_arguments`, inside the call |
| 242 | the `for` init group | `declaration` / `expression_statement` | `expression_statement` itself |
| 132 | `unary_expression` | `sizeof` of an expression / of a type | `complex_type_name` |

In a single tree spans nest, so the same (rule, from, to) can only be reached twice
through two alternatives of an ambiguity (or a loop, which `rule_on_build_stack` handles).
The sharing table, the kept states and the pruning are only needed below the `ALT`
places, but yaep cannot know them in advance: it finds an ambiguity when the candidate
loop of `build_parse_tree` sees a second candidate. Switching to all parses per region,
from a detected ambiguity downwards, would make the forests local (3276 small ones instead
of one of 26 M nodes).

**The cost model.** A cost is a sum: the tree with the lowest total cost of all its rules
wins (doc/IXML_NOT_AND_COST_OPERATORS.md). That is why a cost can sit below the split, and
why yaep must build the whole forest before it can choose. The alternatives discussed:

- **Viterbi costs during recognition.** Keep the cheapest derivation per Earley item and
  compare where two derivations of the same item meet, the duplicate check of started items
  in `set_add_dotted_rule_with_matched_length`. The tree builder then follows the winners in
  one pass. It keeps the sum, but the costs depend on the position, so they need an array
  per position beside the shared sets, a lower cost found later in the same set must be
  propagated again, and the items derived inside a core keep only one parent. The minimal
  cost of an empty derivation per nonterminal can be computed from the grammar, which solves
  the last point. markup-blitz decides the sum in the same spirit: its GLR threads add the
  costs of their reductions, and when two threads merge the cheaper one continues.
- **Costs on alternatives** (`%cost=N` in an alternative instead of `=<` on a rule).
  yaep already has a cost per alternative internally (each alternative is a yaep rule), so
  only the syntax changes. It is still a sum, and still needs the forest or Viterbi.
- **Local preference** (`%prefer`/`%avoid`, or `<` and `>` levels on an alternative).
  Compared only between the alternatives of one rule over the same span, nothing is summed.
  The tree builder picks the lowest level in the candidate loop, in one pass, so it is as
  fast as one parse. It says the intent where the decision is made (c.ixml's three costs
  move to `cast_expression`, `-block_item` and `unary_expression`), but it cannot count:
  markdown.ixml uses sums for "as few paragraphs as possible", and %error recovery counts
  skipped characters. A split within one alternative (the same rule with its children
  splitting the input differently) is not decided by levels.
- **Packed ambiguity** (`=*` on a rule, implemented, see the controlled ambiguity in
  doc/IXML_NOT_AND_COST_OPERATORS.md; used by c.ixml from v2a). An ambiguity at a `=*`
  rule is not an error: all its derivations over the span are kept, and a later transform
  chooses, eg with a symbol table of typedef names (XSLT 3.0 accumulators or `xsl:iterate`
  with maps make the scopes easy). In c.ixml it is on `-block_item`,
  `-for_init`, `cast_expression` and `unary_expression`. In yaep it is a flag on the
  nonterminal (`packed_p`), tested in `step_nonterminal`. In markup-blitz the merging
  threads would need a new packed event that replays both alternatives; a hidden empty
  marker at the start of each alternative of a `=*` rule makes the boundaries explicit.

What can be computed from the grammar alone: nullability, the minimal cost of an empty
derivation, whether it is unique, and the cheapest chains of single child rules. Whether a
grammar is ambiguous, or two alternatives can derive the same string, is undecidable; the
analyzer reports 57 dynamic decisions in c.ixml, which do not single out the ambiguous
rules.
