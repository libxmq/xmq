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
characters of the input and the charsets. The lookahead bitsets have N bits. For a normal text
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

The token sets are not used yet to prune the predictions. Since they are small, the
next step is a first set of tokens per rule, so that a rule is only predicted if the
next token can start it.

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
- the **goto cache** (`cache_stateset_term_lookahead`) maps (set, token, next token) to
  up to 3 resulting sets (`MAX_CACHED_GOTO_RESULTS`), checked by
  `can_transition_to_set`. A set whose computation made a not check is not stored.

A scan at position i (`perform_parse`, `find_scan_cspcs`) looks up the cspc of the
current core for the input terminal and for each of its classes, scans the dotted rules
of those vectors (they have none in common, a dotted rule waits for one symbol), then
completes (`check_leading_dotted_rules`), builds or finds the new core
(`convert_leading_dotted_rules_into_new_set`) and predicts (`expand_new_set`).

## XMQ_EARLEY_SETTINGS

Turns the optimizations of the C engine on and off to measure them, eg
`XMQ_EARLEY_SETTINGS="+goto +stats"` (`read_earley_settings`, doc/xmq.1). Java parses
the variable and reports the same errors, but the settings do nothing there.

- `+cores` (default) shares the cores. `-cores` makes a new core at every position:
  languages.xmq takes 7.7 s and 795 MB instead of 0.14 s and 46 MB.
  `tests/test_cmd_018_not_core_reuse.sh` checks that cores are reused.
- `+goto` (default off, D114) uses the goto cache. It hits 19-23% on c.ixml and
  ixml.ixml but 0-2% on long tokens like strings and words: the next token is part of
  the key, and the set it would reuse has other matched lengths. The time it saves is
  about what its lookups cost, and its table took a third of yaep's memory (strings.ixml
  with 100 000 letters: 19.8 MB with, 11.9 MB without). With `-goto` the table is not
  created.
- `+lookahead` (default off) drops a scanned or completed dotted rule whose lookahead
  bitset has nothing in common with the `match` bitset of the next token
  (`try_eat_token`). See "Lookahead" below.
- `+stats` prints, for every parse, lines starting with `earley ` on stderr: the
  settings, input, grammar, time (input, parse, tree), sets, cores (lookups, reused, new,
  variants), matched lengths, goto, dotted rules (added, duplicates), steps (scans,
  completions, lookahead drops, not checks), classes (lookups, hits), cspc, tree nodes,
  and the memory of every part and hash table (elements, size, searches, collisions).
  Run it before and after any optimization of yaep; `scripts/yaep_speed_test.sh`
  measures the speed.

## Lookahead

`lookahead_level` is 1; `yaep_set_lookahead_level` is never called, so the level 2 code
(dynamic lookahead contexts in `expand_new_set`) is dead. The lookahead of a dotted rule
is FIRST of the rest of the rule, plus FOLLOW of the lhs when the rest can be empty.

- Symbols that can be empty only through not operators (`not_empty_p`) and the not
  operators themselves must count as possibly empty in FIRST/FOLLOW and in the lookahead
  (`may_be_empty_for_lookahead`), otherwise `+lookahead` rejects valid input, eg
  `s = 'a', -c. -c = !'x'.` with `a`.
- With `+lookahead` 8 tests still fail, all in the expected lists of syntax errors and
  `--complete` (the dropped items are what the lists are made of), see TODO.md.
- It saves little time on ixml: the next token is a character, and almost every rest of a
  keyword, name, number or string can start with a letter or digit, so one character
  rarely rules anything out. The decisions are at word boundaries, where the not
  operators decide. A token based grammar (IF, IDENT, NUMBER) has much sharper FIRST sets.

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
  tables `cache_stateset_matched_lengths`, `cache_stateset_core_matched_lengths` and
  `cache_stateset_term_lookahead` (only created with `+goto` now) get at least 20000,
  20000 and 30000 entries, whatever the length of the input. For a line of 55 characters that is about 70 000 slots
  calloced and freed per parse: `create_hash_table` is 10% of the run time. Sizing them
  from the input length (the tables grow when needed), or clearing and reusing them
  between parses, should remove most of it.
- **The hash table lookups.** `find_hash_table_entry` is 20% of the run time, used for
  the state sets, the cores and the lookahead caches of the Earley parser. Cheaper hash
  functions, or fewer lookups (eg caching the last lookup), would help every ixml parse,
  not only `--lines`.
- **The grammar is read into yaep again on every parse** (`yaep_read_grammar` in
  `xmqParseBufferWithIXML`), with the yaep symbol tables, the terminal bitsets and the
  `map_core_symb_to_predcomps` caches (`yaep_cspc.c`) rebuilt from scratch. When no code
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
