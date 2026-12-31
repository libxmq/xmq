# HISTORY

Completed tasks. Each entry says when, why it was done and what was done, in at most
three lines.

---

## 2019-09 to 2019-10: the first xmq (0.1, 0.2)

A C++ tool built on rapidxml that converts xml to xmq and back, with comments, cdata,
several root nodes, a man page, an emacs mode and the git diff/meld helpers.

## 2020-09 to 2021-09: the specification and libxmq in C++

Quoted quotes, whitespace trimming, the first specification (doc/xmq.pdf), html input,
`--output=html`, a shared and static libxmq, `--root`, `--sort-attributes` and Windows.

## 2023-10 to 2023-12: the rewrite in C (1.9)

xmq was rewritten in C on libxml2 and libxslt, split into parts that build one
`dist/xmq.c`, with json, a Windows build and msi installer, and the first releases.

## 2023-12: the first commands

`replace-entity`, `delete-entity`, `transform` with libxslt, a pager, html entities, and
the `-␐-` escape for comments containing `--`.

## 2024-01: xmq 2.0 to 2.3

Namespaces in the tokenizer, xslq transforms, processing instructions, json escapes, the
`browser` command, better colors for dark and light backgrounds, and the web site script.

## 2024-01 to 2024-04: more commands (2.4 to 2.7)

`select`, `statistics`, `add-root`, `for-each` with `--shell`, `validate` with xsd,
`no-output`, `--nomerge`, `--theme`, xmq-diff and xmq-meld, and the quotes warning.

## 2024-05 to 2024-06: themes, json and transform parameters (2.8 to 2.13)

Themes with default colors for terminal, html and tex, `--stringparam` and `--param`,
`-z` for an empty document, the `add` command, and json that keeps comments and entities.

## 2024-08 to 2024-11: the language exposé, json namespaces and arm (2.14 to 2.18)

The language exposé on the web site, namespaces in json, xslt written in json or loading
xmq with document(), aarch64 and armv7l builds, `to-lines`, `quote-c` and `unquote-c`.

## 2024-12: Invisible XML (3.0, 3.1)

ixml grammars parse any input with the yaep Earley parser: insertions, overrides,
unicode categories, the ixml standard tests, and the first grammars of the library.

## 2024-12 to 2025-03: xmq.ixml, installs and --lines (3.2, 3.3)

`library/core/xmq.ixml` describes xmq itself, the incidental indentation rule was changed
for it, installs work with Homebrew and macOS, and `--lines` works with ixml and transform.

## 2025-03: c.ixml

A grammar that parses preprocessed C code, later used for the C api page.

## 2025-08: xmq 4.0, double quotes

A major refactor of the source, and xmq quotes can also be double quotes. Library tests
run with other ixml implementations too.

## 2025-10 to 2025-12: the Java implementation

`xmqj` in Java parses xmq (whitespace, quotes, entities, comments, elements, attributes)
and is published to maven central; library grammars can be fetched with `ixml:`.

## 2026-01: libxmq in wasm, first version

The C library builds with emscripten; the build was later rewritten as the npm package.

## 2026-02 to 2026-05: xmq 4.1 and 4.2

ixml error documents, `xmqAnnotateOffsets`, `replace xpath=value`, `XMQ_BG` and
`XMQ_THEME` for colors, `XMQ_IXML_ENGINE`, fil-c builds, and the ixml2html grammar.

## 2026-07 to 2026-08: the namespace api

The api forces the caller to choose namespaces: `NS_HERE`, `NS_ANCESTOR`,
`XMQ_NO_NAMESPACE`, the `{prefix}uri` form, and the doxygen api pages.

## 2026-09: the Java printer and xml

xmqj prints xmq and xml like C, detects xml input and the doctype; `xmqMoveElement` and
the `XMQ_BG=mono|dark|light|auto` color setting.

## 2026-09: LLM tools are now being used

Both local and remote LLM:s are used to speed up development.
Trying to maintain quality with manual review and design control
followed by fuzzing and a large test base.

This file and DECISIONS.md are the result of experiments with
different ways of creating a readable history of development,
irrespective if it is done manually or LLM-assisted.

## 2026-10: yaml and embedded xml

xmq reads and writes yaml (flows, blocks, anchors, tags, comments), accepts xml fragments
inside xmq, and gets the `heu` command, the fuzzing foundation, and html output in Java.

## 2026-11-06 to 2026-11-13: ixml conformance and the parser generator

The ixml community test suite, grammars for nginx, nix and more, the not operator, and an
LL(*) analyzer that generates C parsers, now used for the command line (`xmqcli.ixml`).

## 2026-11-14: one command line for C and Java

xmqj uses the same generated command line parser, reads json and yaml, renders and
tokenizes; ixml errors D01 and D02 for repeated attributes.

## 2026-11-14 to 2026-11-16: the fork of libxml2 and libxslt

The xml and html parsers, xpath, xslt and xsd of libxml2 2.16 and libxslt are forked into
xmq and ported to Java, so xmq needs no xml library; `make testdiff` and `make testcj`.

## 2026-11-16 to 2026-11-20: fuzzing and limits

libFuzzer and AFL++ harnesses, the bugs found fixed with regression tests, nesting limited
to 10000 levels, and build options that leave out xslt and other parts.

## 2026-11-17 to 2026-11-18: ixml traces and completion

`--traceixml` renders the Earley trace as html, tex or ansi, `--complete` completes input
with a grammar, and grammars with loops and dynamic errors follow the ixml spec.

## 2026-11-19: the grammar library and java.ixml

Versioned library files with `list-library`, `describe-library`, `refresh-library` and
`check-library`, and `java.ixml` parses all of Java with its comments.

## 2026-11-20 to 2026-11-22: the web site and the api pages

Pages for the languages and the library, and api pages for C and Java generated with
c.ixml and java.ixml, with c-hilit and java-hilit, and the C and Java examples.

## 2026-11-22: security fixes

Fixed reads beyond buffers, a heap overflow, a stack overflow, stack exhaustion and an
uninitialized read in ixml and themes (CWE-125, 787, 193, 674, 457).

## 2026-11-22 to 2026-11-24: benchmarks and other ixml engines

`make run_benchmarks`, a faster ixml `--lines`, the ixml tests compared with markup-blitz
and kaffepot, and the xmq syntax faq.

## 2026-11-25: iterative dom and the xmq command line in wasm

Freeing and moving a dom no longer recurses (D56, D57), and `make xmqjs` builds the xmq
command line in wasm for node.

## 2026-11-25: json prints the entities of attribute values (C and Java)

C dropped the entities of attribute values in json (`a(x=(&nbsp;))` gave `"_x":""`).
Fixed in C and Java: they are printed like the entities of element content.

## 2026-11-25: skeleton of libxmq for javascript

A typescript library for browsers and node in `src/main/ecmascript`, built to esm,
commonjs and .d.ts by `make libxmq_js`; the old 0.0.1 npm stub was removed.

## 2026-11-25: trimming of xmq quotes and comments

Ported C's trimming rules (r6-r10) to typescript, tested against `xmq` (test_002_trim).

## 2026-11-25: the xmq parser into a W3C DOM

Ported the xmq parser to typescript, without recursion, with the implicit root option.
The error messages are those of C (test_003, 413 inputs; test_004, 10000 levels).

## 2026-11-25: the xmq printer for any DOM

Ported the xmq printer without recursion, with the to-xmq options of C
(test_005, test_006 with 24000 fuzzed cases).

## 2026-11-25: printing a DOM that the browser built from html

An html DOM is printed as C reads it; fixed a CR trim bug found on the way.
test_007: 1351 the same, 4 expected differences.

## 2026-11-25: a DOM to javascript objects

The DOM is converted to javascript objects with the rules of the json printer.
test_008: 1544 the same, 3 expected differences.

## 2026-11-25: the api and the types for any DOM implementation

`parse<D>` returns the document type of the DOM implementation passed; the 21 exports
have doc comments, and test_009 compiles consumers with esm, cjs and browser types.

## 2026-11-26: the Java xmq parser gives the same output and errors as C

Java got C's error positions and messages, the quotes warning and the CR trim fix.
Recorded that C is the source of truth and bugs are fixed in C first.

## 2026-11-26: make fuzz_parse_print, the differential fuzzer

Random xmq and mutations through C, Java and javascript, comparing acceptance, errors,
the DOM and the print. It found the bugs of the entries around this one.

## 2026-11-26: an error when the forced input type does not match the content

C rejected such input silently; it now prints `xmq: FILE: expected xmq source`, and Java
selects the parser by the forced type too (D59).

## 2026-11-26: a cdata section is text; the format tests on javascript

A cdata section is text, merged with the text around it (owner). The format tests run
on javascript: 33 OK, 1 expected difference, 30 not run with a reason.

## 2026-11-26: the browser example, tested in headless firefox

`examples/javascript` parses xmq as you type; test_010 runs it in firefox (405 the
same) and found that the parsererror document of DOMParser went undetected, fixed.

## 2026-11-27: the npm package libxmq 0.1.0

`make libxmq_js_package` packs the library; test_011 installs it offline into an empty
project.

## 2026-11-27: syntax colored xmq as html

`renderHtml`, `renderHtmlStyle` and full pages in all themes. test_012: 4230 the same.

## 2026-11-27: a colored tokenizer without pretty printing

`tokenizeHtml`, like `xmq tokenize --type=html`. test_013: 816 the same, 448 rejected
the same.

## 2026-11-27: compact printing

Fixed two C and Java bugs of compact output (comments with `*/`, the space after some
unquoted values), then ported the compact option to javascript.

## 2026-11-27 to 2026-11-29: expandEntities

Replaces references to internal entities of the doctype, with the libxml2 limits. C and
Java got better messages. test_014: 1588 the same, 439 rejected the same.

## 2026-11-29 to 2026-11-30: XMQSelection and xmqOf

Iterate query results instead of building a list, and make a document from xmq in one
call: `XMQSelection` and `xmqOf` in C, `Selection` and `XMQ.of` in Java, with examples.

## 2026-11-30: XMQDoc, XMQNode, XMQElement, XMQAttr and XMQNS interfaces

The Java dom interfaces live in org.libxmq, implemented by the classes in
org.libxmq.imp.xml; XMQDoc extends XMQNode.

## 2026-11-30: XMQDtd, XMQEntityDecl, XMQNodeType, and narrow interfaces

The public interfaces no longer mention org.libxmq.imp.xml types, so the dom can later
move to its own package. Added XMQDtd and XMQEntityDecl, and XMQNodeType moved there.

## 2026-11-30: selection_iterator examples lost a book

Simplifying the examples dropped Neuromancer, which the expected output lists; restored.

## 2026-11-30: Public API retyped to the interfaces

The XMQ facade uses XMQDoc, XMQElement and XMQNode in all public signatures, so the
examples and tests no longer import org.libxmq.imp.xml.

## 2026-12-02: the TypeScript api page, examples and grammar

The page `typescript-api.html`, 7 TypeScript examples in `examples/typescript`, a
TypeScript 5 grammar `library/lang/typescript.ixml` (D63) and its highlighter.

## 2026-12-02: libxmq for javascript becomes a library for editors

The DOM layer and the xml parser were removed (D66): the parser builds an opaque
document, and `tokens` gives tokens with offsets. All tests compare with C.

## 2026-12-03: embedded xml in libxmq for javascript, and a page from xml to xmq

The xml parser of C came back for embedded xml (D66), compared with C on every xml file
of the repository. The playground moved to `playground.html`.

## 2026-12-03: embedded xml keeps the comments before its root element

C, Java and javascript keep the comments and pis before the root of embedded xml (D69),
and it is one `embedded_xml` token (D70). libxmq for javascript is 0.2.0.

## 2026-12-03: libxmq for javascript becomes libxmq-lite

The typescript port is published as `libxmq-lite` (D71), and the name `libxmq` goes to
the C library compiled to wasm.

## 2026-12-03: the wasm build of libxmq

`make libxmq_wasm` compiles `dist/xmq.c` with emscripten into one wasm, with esm and
commonjs glue, for browsers and node.

## 2026-12-03: the wrapper of xmq.h for the wasm libxmq

A typescript wrapper of every function of xmq.h, generated from the header, with handles
that are freed explicitly, by `using` or by a finalizer. test_002 checks it.

## 2026-12-03: the README of the wasm libxmq, and two TypeScript api pages

A README for the wasm package, and the api pages `typescript-api.html` (libxmq) and
`typescript-lite-api.html` (libxmq-lite).

## 2026-12-03: the wasm libxmq against the C libxmq

test_003 runs about 3000 cases through a native driver and the wasm package (node esm,
cjs and firefox) and compares them byte for byte: all the same.

## 2026-12-03: files, examples and the converter page of the wasm libxmq

In node the wasm reads and writes real files (D72). 10 node examples in
`examples/libxmq`, and a web page `converter.html` that uses the package.

## 2026-12-03: the converter page loads libxmq on request

The wasm libxmq is 1.3 MB, so the converter page downloads it only when the user clicks
the button "Load libxmq".

## 2026-12-03: one file for the top menu of the web site

The menu was copied into 9 pages and had drifted; it is now one file,
`web/resources/nav.htmq`, included by every page.

## 2026-12-03: relative uris in stylesheets and schemas are relative to the file

xsl:import, xsl:include, document() and the xsd includes resolved against the current
directory; they now resolve against the file, as libxslt and libxml2 do.

## 2026-12-03: the functions that were only declared in xmq.h

Seven functions declared in xmq.h but never implemented are now implemented in C and
Java, and `xmqLoggingXMQ` is removed (D73). Fixed on the way: xml and html output ignored
the content writer.

## 2026-12-04: a value cannot start with <

C, Java, libxmq-lite and xmq.ixml reject `tag = <car>` and the printers quote such a value
(D75). The specification example and the library test expectations now quote it.

## 2026-12-04: select keeps the document order

`select` gave its nodes in reverse document order in C and Java; it now keeps the order
and still takes a selected node out of a selected ancestor. xmqj gives the children of a
selected document node, like C, instead of the document node itself.

## 2026-12-04: the xml declaration is only printed when asked for

`to-xml` leaves out `<?xml ...?>` unless `--add-decl` is given (D76), and `--omit-decl` is
removed. The xml printer got a flag for it, which replaces the cut of the first 39 bytes
that broke other declarations.

## 2026-12-05: libxmq.so exports only the public api

libxmq.so exported 1788 symbols, the internal xml, yaep and helper functions included; it
now exports the 155 functions of xmq.h (D77).

## 2026-12-10: the colon command line (v3)

Commands start with a colon and one registry, xmqcommands.xmq, drives checking, :help,
:commands and :complete in C and Java; every use of the old syntax was converted; :parse.

## 2026-12-11: a C api in the style of sqlite

The return structs did not force a check of the status; now every fallible call returns an
XMQStatus and gives its object through an out-parameter (D105, doc/C_API.md), also in wasm.

## 2026-12-11: C23 attributes in lang/c

lang/c v1d accepts [[nodiscard]], which gcc 15 gives for XMQ_NODISCARD; before, the %error
recovery of it made the wasm build hang when it parsed xmq.h.

## 2026-12-11: ixml error recovery only when asked for

%error recovers from a failed parse only with --ixml-recover, or XMQ_FLAG_IXML_TRY_TO_RECOVER (D106).

## 2026-12-11: a markdown grammar and the FAQ page

lang/markdown parses a CommonMark subset into html, with costs for its ambiguities, and
lang/markdown-to-html makes a page; make web renders FAQ_XMQ_SYNTAX.md as faq.html (menu FAQ).

## 2026-12-12: parse the text of selected elements

`:parse --select=XPATH` parses the text of each selected element with any parser and puts
the tree in its place (--replace-content, --unwrap, --on-error=fail|keep|remove), C and Java.

## 2026-12-12: one set of highlighting tokens and shared transforms

The hilit grammars use one set of token names (D107), rendered by lang/hilit-to-html,
-terminal and -tex (D108, D109); new xmq-hilit, xml-hilit and ixml-hilit grammars (D110).

## 2026-12-12: highlighted xmq on the FAQ page

The ```xmq code blocks of the FAQ are parsed with lang/xmq-hilit and colored by site.css;
the grammar agrees with :render-html on 261 of 266 files of the repository (make test_xmq_hilit).

## 2026-12-12: faster ixml parses of grammars with not operators

yaep reuses a state set core of rules with a not operator when the nots it tested give the
same results; a json grammar with a not parses 10 MB in 20 s instead of 124 s.

## 2026-12-12: highlighting of sources that are being edited

To color an ixml grammar per keystroke in the playground, the seven lang/*-hilit grammars accept any
text without %error. Fixed a yaep tree builder assertion with costs and an empty not rule at the end.

## 2026-12-12: a colored grammar editor in the ixml playground

grammar.ixml in the ixml playground is colored by ixml-hilit as you type and has a block caret
(web/resources/editor.js, from the owner's BlockCaret prototype); a browser without plaintext-only
contenteditable keeps the textarea.

## 2026-12-12: every text field of the site is a colored editor

The playgrounds, the ixml tutorial and the search fields use editor.js with its block caret;
grammars and xmq, htmq, xml and html inputs are colored as you type (hilitByType in playground.js).

## 2026-12-13: fuzzing of the ixml grammar parser

The fuzz seeds include ixml grammars and contents (tests/fuzz/extract_ixml_seeds.py, make
run_fuzz_clang_ixml and ixmlparse); the crashes, hangs and leaks they found are fixed.

## 2026-12-14: XMQ_EARLEY_SETTINGS

XMQ_EARLEY_SETTINGS turns optimizations of the C Earley parser on or off to measure them:
cores (shared state set cores, default on), goto (jump to a cached set, default off) and
lookahead (the bitset filter, default off); +stats prints the statistics of every parse.

## 2026-12-14: ixml charsets are class terminals of yaep

A charset was rewritten into one rule per input character, which split the state set cores
per character. As one terminal (D115), java.ixml parses with half the cores, sets and memory.

## 2026-12-14: yaep without static lookahead

The lookahead filter (`+lookahead`), FIRST/FOLLOW, the dynamic lookahead and the next token in
the goto key are gone (D116), and with them the lost expected lists of `+lookahead`.

## 2026-12-14: runs of repeated state sets measured

`+stats` prints `earley runs`: positions whose core repeats the previous one. They are 48-82% of
the positions on code but hold only 12-45% of the dotted rules, so skipping runs gains little.

## 2026-12-14: yaep without its yacc style error recovery

The unused recovery code, the `error` terminal and the start rule `$ → error ω` predicted in every
parse are gone (D117), so traces start with `$ → · start ω`.

## 2026-12-14: yaep looks up core_symb_to_predcomps in an array

The `USE_CORE_SYMB_HASH_TABLE` switch is gone (D118). Recognising dist/xmq.c with c.ixml went
from 12.5 s to 8.3 s, for 34 MB more on a 5.6 GB run; a better hash function had gained nothing.

## 2026-12-14: yaep always shares equal state sets

The `USE_SET_HASH_TABLE` switch is gone. Its `#else` branch never numbered the sets, so not
operators saw every set as the start set and c.ixml crashed; it also cost 14% more memory.

## 2026-12-14: yaep without the goto cache

The goto cache and the `+goto` setting are gone (D119), in C and in the Java settings check.

## 2026-12-15: yaep tree builder in small functions

The 500 line `loop_stack` is now `YaepTreeBuilder` with `run_builder`, `finish_state`, `step_terminal`
and `step_nonterminal` split into small helpers; trees, traces and speed are unchanged.

## 2026-12-15: controlled ambiguity with =* in ixml

A `=*` rule keeps all its parses as `xmq:alternative` elements (D120, D121), in C and in the Java Earley
parser, without the cost of all parses. `--ixml-all-parses` has the same shape, and no longer crashes on loops.

## 2026-12-15: lang/c v2a uses controlled ambiguity

c.ixml keeps both readings of `T *p;`, `for (T *p;`, `(T)(x)` and `sizeof(a[0])` with `=*`, without costs and
`%error`. dist/xmq.c (7.5 MB) takes 20 s and 3.2 GB instead of 50 s and 5.7 GB. `lang/c_v1` is the old grammar.
The tree that c_v1 chose is always one of the alternatives, checked on 65 C sources.

## 2026-12-15: costs and controlled ambiguity in the same grammar

`=<` and `=*` can be used in the same grammar, not on the same rule (D121), in C and in the Java Earley parser.
An alternative that splits its input around an empty symbol is now an ordinary ambiguity, not listed twice.
markup-blitz has `=*` too (its branch fix-crash) and gives the same trees as xmq on 70 C sources.

## 2026-12-16: yaep without its generic api

`ixml_add_grammar_to_yaep` adds the terminals and rules directly and yaep reads the utf8 input itself (D123),
like the Java Earley parser. Trees, traces and messages are unchanged.

## 2026-12-16: one lookup from code point to terminal in yaep

A two level table, like in Java, replaces the array and the hash table (D124). Output and speed are unchanged.

## 2026-12-16: less tracing and dead code in yaep

The unused functions, the commented out code and most texts of `--trace` are removed (D125), about 700 lines.
A text was formatted for every predicted rule also without tracing: c.ixml is about 3% faster without it.

## 2026-12-16: one position counter in yaep

`tok_i` replaces `state_set_k` and is -1 for the start set, so the not operators always test the next token.
A failed parse now also lists `expected end of input` after a not operator (D126), the same in C and Java.

## 2026-12-16: the C ixml engine no longer rejects some valid inputs

A rule after an empty symbol could be lost when it was started at two positions. Also fixed: a rename that leaked
to another empty element, and crashes, hangs and false ambiguities in grammars with loops (D127).

## 2026-12-16: a test harness for XSLT 3.0

The W3C XSLT 3.0 suite (`3rdparty/fetch_and_build.sh xslt30tests`) runs with `make test_xslt30`, with required test
sets and known failures, and `make test_saxon_xslt` compares the same stylesheets with Saxon-HE.

## 2026-12-16: compiled XPath 3.1 expressions

An expression can be compiled once and evaluated many times, with variables and functions of the program that uses it
(D131). It is the base of the XSLT 3.0 engine, `select3` works as before.

## 2026-12-16: persistent XPath 3.1 maps

Maps are hash tries that share their entries (D129). 100000 `map:put` in a row take 0.2 s, before the time grew with
the square of the number (16000 took 49 s). The entries keep the order that they were added in.

## 2026-12-16: the XSLT 3.0 compiler

Stylesheets of version 2.0 and 3.0 can be compiled (`xml_xslt30_*`, D133), with static errors, `use-when`, shadow
attributes, static variables, includes and imports. They do not run yet, `:transform` still uses the 1.0 engine.

## 2026-12-16: stylesheets of XSLT 3.0

`:transform` and `xmqCompileXslt` run stylesheets of version 2.0 and later with the new engine (`xslt30` in
`--features`), only in C (D134). The core works: patterns, modes, variables, functions, sorting and output. Grouping,
keys, numbering, regular expressions, maps, packages and more outputs say that they are not implemented.

## 2026-12-16: grouping, keys and numbers in XSLT 3.0

Stylesheets of XSLT 3.0 can use `xsl:for-each-group`, `xsl:analyze-string`, `xsl:number` and `key()` (C only). Groups and
keys use a hash table, also with a collation. `format-integer` has more sequences of symbols, eg ❶ ㈠ ㊀.

## 2026-12-16: the new instructions of XSLT 3.0

`xsl:iterate`, `xsl:try`, `xsl:map`, `xsl:merge`, accumulators, `xsl:where-populated`, `xsl:on-empty` and more (C only).
A test of a map against a type such as `map(xs:string, xs:integer)` no longer looks at every entry.

## 2026-12-16: lang/c keeps the right reading

`library/lang/c.xslq` follows the typedef names and their scopes, so `xmq ixml:lang/c` has a tree without
`xmq:ambiguous`. It is the first XSLT 3.0 stylesheet of the library, so it needs the C version with `xslt30`.

## 2026-12-16: more than one output in XSLT 3.0

`xsl:result-document` writes files below the current directory or `:transform --output-dir=DIR`, when the transform has
succeeded. The C API can get the results with a `result_callback`. `parameter-document` works too (C only).

## 2026-12-17: packages in XSLT 3.0

`xsl:package`, `xsl:use-package`, `xsl:override`, `xsl:accept` and `xsl:expose`, with versions and abstract components.
The packages are given with `:transform --package=FILE|DIR` (xml, xmq or json), or in `XMQXsltSettings.packages`.

## 2026-12-17: named documents on the command line

`:parse FILE --as=NAME` keeps a document, `:use NAME` makes it current, and `xmq:NAME` refers to it as stylesheet,
package, include/import href and in doc()/document(), in C and Java (1.0). The XSLT 3.0 loader also serves doc().

## 2026-12-17: library grammars are a command

`xmq :ixml:data/csv data.csv` is `xmq :parse --ixml=ixml:data/csv data.csv`, with the parse options. The old first
argument `ixml:NAME` is an error that names the new form (D140).

## 2026-12-17: xsl:evaluate and fn:transform

`xsl:evaluate` compiles its target expression at run time, with `with-params`, `context-item` and `namespace-context`.
`fn:transform` runs a stylesheet or a package from a stylesheet, from a static expression or from `:select3` (C only).

## 2026-12-17: XSLT 3.0 speed and a fuzz target

Template rules are indexed by name, a last xsl:call-template is a tail call and the result tree is taken over, not
copied. The libFuzzer harness runs XSLT 3.0 stylesheets (`make run_fuzz_clang_xslt30`), seeded from the W3C suite.

## 2026-12-17: five small bugs of TODO

A failed transform gives the exit code 1 (C and Java), `:select` prints a string result, `xmqIXMLFromDoc` takes a NULL
error, a buffer without a source name is called `buffer` in messages (D142), and XMQ_NO_HTML/XMQ_NO_JSON builds link.

## 2026-12-17: generated Java parsers predict at run time

The generated Java parsers predict at run time like the C ones (`IXMLRuntime`), so `lang/xpath31` is generated for
Java as `XPath31Parser` (D143); it gives the same trees as the C parser on the 30736 QT3 expressions.

## 2026-12-17: a loop with a cost is not ambiguous

A parse that meets a loop of the grammar is no longer ambiguous when the rules of the loop cost more than 0, since
going round it is never the cheapest tree (D127), as in markup-blitz.

## 2026-12-17: the values of XPath 3.1 in Java

The atomic types, casts, `xs:decimal`, the printing of doubles and dates and durations are ported to Java
(`XPath31`, `XPath31Decimal`, `XPath31DateTime`), checked against 12881 cases written by C (`tests/xpath31_values.txt`).

## 2026-12-18: make i, a menu UI for the builds and tests

`make i` builds `build/xmq-i`, DOS style menus (ANSI escapes and termios) that run builds and tests in a window with
logs in `build/i/logs/`. The menus come from `#i:` markers in the Makefile; the Configure menu finds cross compilers
and filc (built in `build/<cpu>-filc-<os>/`) and switches hosts off and on.

## 2026-12-18: signed xml, :sign, :verify and :to-xml --c14n

An xmq document can be signed and stay valid when it is formatted again. `:to-xml --c14n` prints the canonical bytes (a port of
libxml2's c14n.c, C and Java), `:sign` and `:verify` use them and run `openssl`. Tested against xmlsec1 and samlsign.

## 2026-12-22: the getters return an XMQStatus

`xmqGetString(doc, xpath, &value)` etc could not tell a missing node from an empty one, a bad xpath or `12abc`;
now they need exactly one match and return NOT_FOUND, TOO_MANY, DECODING, BAD_RANGE or XPATH (D148), also in wasm.
Java throws the new BadXPathException for a bad xpath.

## 2026-12-22: node builders with and without the new node

Most callers passed NULL for the new node; now xmqAddElement etc give no node and xmqAddElementOut etc give it
through a required last parameter (D149), also in wasm.

## 2026-12-22: the getters read through an XMQQuery

A string should join the text children of an element like Java, which allocates; the query keeps the joined
strings, the last message and the first error, so the caller frees only the query and the document is never changed (D150).

## 2026-12-22: xmqForeach is removed

A callback runs caller code inside libxmq, so a C++ exception leaks; xmqForeach, xmqForeachRel, XMQNodeCallback and
XMQProceed are gone, use xmqSelect and xmqSelectionNext (D150), also in wasm.

## 2026-12-22: -to-html transforms are renamed -to-web

lang/hilit, lang/markdown, meas/metar, meas/taf and xmq-utils/render-trace -to-html are now -to-web (D151), like
data/table-to-web, so a command line does not say to-html twice.

## 2026-12-22: the library history is cleaned out

Every grammar and transform of the library is now version 1a, with only its _v1a and _v1 copies (D152).

## 2026-12-22: make release_library

Developing a grammar no longer touches the index: make release_library (NAME=lang/c for one) makes the copies, writes
index.xmq and puts the released files in build/library to upload (D153).

## 2026-12-22: cyan comments and stronger light colors in the hilit transforms

Comments are cyan and heavier, types blue, and the light colors brighter (hilit-to-web/-tex/-terminal, site.css). A
parsed source becomes a whole page by default (page=auto), so :xsl:lang/hilit-to-web follows the browser's dark mode.

## 2026-12-22: the release text and an nginx command line example

make deploy keeps a RELEASE written for the release as the text of the github release. examples/cli/nginx_add_domain adds a
domain to nginx.conf with :ixml:conf/nginx and :xsl:conf/to-nginx, which no longer adds a space to each comment.

## 2026-12-22: parameters as NAME=VALUE, NAME:=VALUE and NAME@=FILE

:transform s.xslq title=Hi rows:=10 menu@=m.xmq replaces --stringparam/--param, also for :xsl:NAME (which took no options
before) and the XPath 3.1 commands, in C and Java (D154). A file is read by xmq, so it can be xmq or json too.

## 2026-12-22: the wasm result field status is rc

The wasm libxmq gives { rc, doc } and xmqGetString(q, xpath).rc instead of status, like rc = xmqFoo(...) in the C
examples (D155); the examples, the playground and the wrapper tests are updated.

## 2026-12-23: the xmqj commands take a colon

xmqj :generate-parser, :analyze and :generate-cli-commands are in the command registry (D156), so the help and the
man page list them, and xmq says to use xmqj. The man page also got the colon on every command it names.

## 2026-12-25: the help of every command has examples

:help COMMAND and :COMMAND -h end with one or two examples (D157), run by make test on the files in tests/cli_examples.
:substitute-entity also takes an entity named like a command, eg sign.

## 2026-12-25: the man page is generated from the command registry

The options and commands of doc/xmq.1 are made from xmqcommands.xmq by make man (D159), with the examples. The registry,
the command line grammar and the transform moved to src/main/internal_library (D158).

## 2026-12-26: a faster runtime prediction in the generated Java parsers

IXMLRuntime remembers the latest pushes, the truncation and the start states in the return stack itself, instead of a
hash lookup for each. The parser made from java.ixml is 1.5 to 1.7 times faster on five java sources, with the same trees.

## 2026-12-27: no runtime prediction inside tokens in the generated parsers

The lookahead analysis tries again with only the innermost return positions when it needs a too deep recursion, and hidden
rules like idchar can be table loops. java.ixml has 61 runtime decisions instead of 94, its C parser uses 23 to 49% less cpu.

## 2026-12-27: the generated parsers contain their grammar

The first comment of a generated C or Java parser has the ixml grammar with its comments, and the normalized grammar with
the rule names of the generated functions. The compile line for C names only the libraries that are still needed.

## 2026-12-27: arrays in the runtime prediction of the generated Java parsers

`IXMLRuntime` keeps its configurations in reused array based hash sets like the C runtime, instead of
nested HashMap and TreeMap. A warm parse of a Java file is 12-28% faster, the predictions are the same.

## 2026-12-27: a fast path for characters in the repetitions of the generated parsers

A repetition like `char*` where a char can also be an escape reads its plain characters in a loop, in C and Java, with the
same trees and messages. 1 MB of json is 9 to 31% faster in C and 29 to 51% in Java, java sources 7 to 52% and 8 to 40%.

## 2026-12-28: the generated helper rules are named |0, |1, ... in Java too

The rules made for groups, repetitions and options were named /1, /2, ... in the Java analyzer and the generated parsers.
Now they start with | and at 0 like in C, but the numbers can differ since the repetitions are built differently.

## 2026-12-28: data/json in the library and a speed comparison of the ixml parsers

`xmq :ixml:data/json file.json` gives the same document as the json parser of xmq. scripts/ixml_speed_comparison.sh compares
xmq, markup-blitz and the generated C and Java parsers. A generated Java parser can now insert a newline.

## 2026-12-28: small fixes of json, the lines and the html colors

A json document can be a negative number, surrogate pairs are joined, the key `_` is kept and pretty json has a space after
each colon. xmqLineDoc has no final newline, overlong utf8 in a grammar is refused and :render-html closes its tags.

## 2026-12-28: a duplicate attribute and a second doctype are syntax errors

The xmq parsers in C, Java and javascript refuse an attribute given twice, and a doctype that is not the only one or comes
after an element. Before they gave xml that is not well-formed (D161).

## 2026-12-28: replace-entity with all the nodes of a file

`--with-file` inserts every top level node but the doctype, and only their text inside an attribute. xmqj also takes the
older form `NAME --with-file=FILE`. `:parse --unwrap` ignores the ixml: attributes of a recovered parse.

## 2026-12-28: clines can be read

`:parse --clines` reads the lines of `:to-clines`, in C and Java. A line belongs to the elements of the line before it as
long as that is possible. Entity references and namespace declarations are not in clines, so they are lost.

## 2026-12-28: a nesting limit in the generated Java parsers, and a stable verdict

They stop with "the input nests too deeply" after 20000 rules, like the C parsers. `:analyze` always reports the same
conflict of an ambiguous grammar, and a grammar in xml form keeps its costs and =*.

## 2026-12-28: liberal json and new unicode blocks in select3

`liberal` of parse-json, json-doc and json-to-xml accepts comments, a comma after the last member and raw control characters.
The block names of Unicode 18 work in the regular expressions, next to older names like IsGreek.

## 2026-12-28: xml_regexp is renamed to xml_xsd10_regexp

The libxml2 regular expression automaton is used only by the XSD validation. The C functions have the prefixes
xml_xsd10_regexp_ and xml_xsd10_automata_, the Java classes are Xsd10Regexp and Xsd10Automata in the package xsd10.

## 2026-12-28: quoting for C and for json

`:quote-c` and clines write valid C literals (`\033`), the new `:quote-json` and the json and yaml printers write `\u001b`. The
functions are xmq_quote_as_c and xmq_quote_as_json, with CQuote and JsonQuote in Java. `:unquote-c` no longer drops backslashes.

## 2026-12-28: namespaces, processing instructions and lines of the xmq parser

A default namespace ends with its element and a prefix can be declared again. `?pi = ( 'a' &#10; )` is the text of the pi, and
the nodes have lines, so the errors of xslq files have them too. C, Java and javascript (without lines).

## 2026-12-28: the implicit root holds all the content

With `--root=NAME`, now also in xmqj, only the comments, pis and the doctype before the first element are outside of the
root. `InputSettings.setImplicitRoot` works in Java.

## 2026-12-28: comments and whitespace that survive print and parse

The printer keeps the last newlines of a comment, and puts whitespace with tabs inside parentheses.

## 2026-12-28: entity values like libxml2, and small additions

A parameter entity in an entity value is an error, with the messages of libxml2 2.16. Surrogate pairs work in yaml,
FULLY-NORMALIZED and xml:id in select3, and Java has `attributes()`, `XMQ.newText()` and `copy()` for template slots.

## 2026-12-28: the commands :page and :browse are gone

Only the short names :pa and :br are left, in xmq, xmqj, the completion, the help and the man page.

## 2026-12-28: make test CATEGORY="yaml json" FILTER=foo BINARY=asan

Every kind of test has a category in `tests/categories.txt` (`make list-test-categories`). `FILTER` also selects cases inside a
category, the output is in `build/test_HOST_BINARY/CATEGORY` and a run ends with `#tests=123 #skipped=20 #ok=102 #failed=1`.

## 2026-12-28: make test_all, and OK and ERROR with numbers

`make test_all` runs every category with every binary that is built. All test scripts print with `printOK` and `printERROR`
of `tests/common.sh`, ` OK  format 4/27 name` in color on a terminal, and a run ends with `OK=123 ERROR=3`.

## 2026-12-28: kaffepot is only tested with TEST_KAFFEPOT=true

It is slow. `test_kaffepot`, `test_library` and the ixml engine test skip it otherwise.

## 2026-12-28: make test runs in parallel, and make test_fast

The categories run at the same time (`JOBS=N`, default all cores), with a log each and the errors listed at the end.
`make test_fast` is a sanity test for small changes, it takes about 10 seconds.

## 2026-12-28: a java daemon for xmqj

`export XMQ_JAVA_DAEMON=$(xmqj --start-daemon)` lets a running java execute the xmqj commands, 5 ms each instead of 250.
The client is `xmqjd`, in C. `make testj` uses a daemon, `DAEMON=no` does not.

## 2026-12-29 The LL(*) interpreter of xmqj is linear

Each rule entered searched the whole call stack, now a frame remembers its element and
attribute, and text is buffered. 200000 nested hidden rules take 0.3 s instead of 52 s.

## 2026-12-29 Priorities in ixml grammars

`{[xmq prefer]}`, `{[xmq avoid]}` and `{[xmq prio 3]}` first in an alternative choose the tree of an ambiguous parse, by the
highest priority, before the costs. For other ixml processors they are comments. xmqj refuses such a grammar for now.

## 2026-12-29 The ixml error recovery with %error is removed

No library grammar used it, it was slow, and the new ixml engine of xmqj will not have it (D163). Now a grammar is given to
yaep once and parsed once. `:parse --on-error=keep` and the failure document are as before.

## 2026-12-30 xmq finds all parses of an ambiguous ixml input

A rule reused while it still waited to be built only got the splits found so far, so `--ixml-all-parses` lacked parses and a
cost could choose a dearer tree. The late splits are now added when the tree is built (`add_late_splits`).

## 2026-12-30 xmqj parses ixml with one engine for all grammars

`xmqj` and `IXML.java` use the new LALR+GLR engine instead of the LL(*) interpreter and the Earley parser. So any
grammar works, also ambiguous ones, `--ixml-all-parses` too, and java.ixml takes 0.7 s for 117 KB instead of over 10 s.

## 2026-12-30 The old ixml parsers of xmqj are removed

The LL(*) interpreter, the Earley parser and `xmqj --traceixml`, which showed the Earley parse, are gone. `xmq` keeps
`--traceixml`. `:analyze` still tells whether a grammar is LL(*), and tests an input with the new engine.

## 2026-12-30 The ixml engines of xmq and xmqj are compared and tested with the ixml suite

`make testcj` also compares the ixml results of `xmq` and `xmqj` on 280 grammars and inputs. `make test_ixml_standard_xmq` (3 of
890 fail) and `make test_ixml_standard_xmqj` (45 fail) run the ixml community suite, the failures are in TODO.

## 2026-12-30 The XPath 3.1 compiler of xmqj

The compiler of select3 is ported to Java: the syntax tree, the names and types and the static errors. `make test_qt3j`
runs the QT3 suite with `xmqj` and compares each case with `xmq`, the 21434 trees and errors are the same. No evaluation yet.

## 2026-12-30 The paths, operators and control of XPath 3.1 in xmqj

The evaluator of select3 in Java has axes, predicates, arithmetic, comparisons, sets, ranges, `if`, `for`, `let`, `some`,
`every`, casts and `instance of`. 8058 of the 18648 QT3 cases give the same as `xmq`, the others need functions not ported yet.

## 2026-12-30 Functions as values, maps and arrays of XPath 3.1 in xmqj

The evaluator of select3 in Java has function items, dynamic and partial calls, lookup, maps, arrays and the higher order
functions. 8909 of the 18648 QT3 cases give the same as `xmq`. `map:entry` in C now always evaluates the key before the value.

## 2026-12-30 The simple functions of XPath 3.1 in xmqj

The evaluator of select3 in Java has the functions of sequences, strings, numbers, `math`, QNames, nodes, dates and durations.
15334 of the 18648 QT3 cases give the same as `xmq`. `make test_qt3j` runs both with the same current time and order of trees.

## 2026-12-30 Regular expressions, collations and Unicode of XPath 3.1 in xmqj

`matches`, `replace`, `tokenize`, `analyze-string`, the UCA collation, `upper-case` and `normalize-unicode` in Java, with
the tables of C. A regular expression with too deep nesting is an error in xmq, it was a crash.

## 2026-12-30 Json, documents and the environment of XPath 3.1 in xmqj

`parse-json`, `json-to-xml`, `xml-to-json`, `doc`, `parse-xml`, `unparsed-text`, uris, collections and random numbers in Java. 17901
of the 18648 QT3 cases give the same as `xmq`. In xmq `parse-json` no longer accepts a string that ends with a backslash.

## 2026-12-30 Formatting and serialization of XPath 3.1 in xmqj

`format-integer`, `format-number`, `format-date` and `serialize` with all its methods in Java. All 18648 QT3 cases give the same
as `xmq`. In xmq `day[Dwo]` no longer gives `dayoneth`, and a component that is not an ASCII letter is an error.

## 2026-12-30 The XPath 3.1 commands in xmqj

`:select3`, `:delete3`, `:replace3` and `:for-each3` work in `xmqj` as in `xmq`, `make testcj` compares them. In xmq `:for-each` no
longer crashes on a `${name}` when the element has a text, nor `:delete3` on nodes that the expression made.

## 2026-12-30 Fuzzing and speed of XPath 3.1 in xmqj

About 300000 fuzz inputs give the same result in xmq and xmqj. A range like `1 to 10000000` needs no memory in xmqj, and running out of
memory is the error XPDY0130. The messages of xmq are cut at a whole character, no longer inside one.

## 2026-12-30 XPath 3.1 in xmqj is documented

The help of `:select3` and `doc/README_XPATH3.md` say what does not work, and what differs in `xmqj`. This ends the port of XPath 3.1 to
java. `fn:transform` in `xmqj` waits for XSLT 3.0.

## 2026-12-30 The W3C XSLT 3.0 suite for xmqj

`make test_xslt30j` runs the suite with xmqj and compares every case with xmq, the engine itself is not ported yet. The suite has a fixed
clock, since `date-018` expects that 2026-12-23 is in the future, and runs the cases at the same time: 17 s instead of 4 minutes.

## 2026-12-30 The XPath 3.1 interface for XSLT 3.0 in Java

`XPath31Host.java` and `XPath31Pattern.java`: the variables, functions and documents of a host, patterns, sort keys, key tables and the
values that a host makes and looks into. `make test_xslt30_host` compares them with C for all expressions, patterns and types of the
W3C stylesheets, there is no difference.

## 2026-12-30 Reading XSLT 3.0 stylesheets in Java

`Xslt30Module.java`, the first part of `Xslt30Package.java` and `Xslt30Elements.java`, whose table a script writes from `xml_xslt30.h`. `make
test_xslt30_module` compares them with C for all W3C stylesheets and 296 own cases, there is no difference. C no longer cuts an error
message in the middle of a character.

## 2026-12-30 The XSLT 3.0 compiler in Java

`Xslt30Compile.java` and the checks of `Xslt30Package.java`. `make test_xslt30_module` now also compares the compiled form with C, for all W3C
stylesheets and 718 own cases, there is no difference. Only `fn:transform` in a static expression is left. A wrong `xsl:original` in an
expression no longer leaks memory in C and has a line, and `XmlParser.java` gives a long text the same line as C.

## 2026-12-30 The core of XSLT 3.0 in Java

`Xslt30Run.java`, `Xslt30Tree.java` and the first part of `Xslt30Output.java`: templates, modes, variables, functions, sort and the new nodes.
`make test_xslt30j`: 6891 cases of the W3C suite are the same as in C, 3751 need parts that are not ported yet, none differs. `make testj`
runs the own cases of `tests/xslt30/run.txt` too, which got 85 new ones.

## 2026-12-30 The output of XSLT 3.0 in Java

`xsl:result-document`, parameter documents and encodings run in Java. `make test_xslt30j`: 7053 cases give the same as
`xmq`, 3589 wait for the parts that are left, none differ. `tests/xslt30/run.txt` got 101 new cases, also of encodings.

## 2026-12-30 The other instructions of XSLT 3.0 in Java

Groups, keys, `xsl:number`, `xsl:iterate`, `xsl:try`, maps, `xsl:source-document`, `xsl:merge` and accumulators run in Java. `make
test_xslt30j`: 10579 cases give the same as `xmq`, 63 wait for the parts that are left, none differ. `tests/xslt30/run.txt` got 161 new cases.

## 2026-12-30 xsl:evaluate and fn:transform in Java

The XSLT 3.0 engine in Java is complete, all 10642 cases of the W3C suite give the same as `xmq`, and `:select3` in `xmqj` has `fn:transform`.
A stylesheet that called itself without end with `fn:transform` crashed `xmq`: now 100 levels is the limit in both, and nested transforms
share the stack limit in C. `tests/xslt30/run.txt` got 136 new cases.

## 2026-12-30 The command line of XSLT 3.0 in Java

`xmqj :transform` runs stylesheets of version 2.0 and later (`Xslt30Command.java`), with `--package`, `--output-dir`, the
messages and `xslt30` in `--features`. `make testcj` runs them too, with the command lines of `tests/xslt30_commands`.

## 2026-12-30 Fuzz inputs and speed of XSLT 3.0 in Java

42462 fuzz inputs through `xmq` and `xmqj`: they found one bug, an error while a key was built spoiled the key in `xmqj` (fixed). On documents of 16 and
48 MB `xmqj` takes 1.3 to 2.6 times the time of `xmq`, and the time of both grows with the size.

## 2026-12-30 A tutorial for XSLT 3.0

`doc/README_XSLT3.md`. `tests/test_tutorials.sh` runs the examples of both tutorials with `xmq` and `xmqj`. It found that `xmqj` printed
the error of a stylesheet, schema or package with bad xmq syntax differently (fixed).

## 2026-12-31 Safe by default

Stylesheets, XPath 3.1 expressions and schemas read and write no files without `--permit-reading-files`, `--permit-writing-files` and
`--permit-env-var`, in the C api `XMQPermissions` (`permissions.c`, `FilePermissions.java`). `tests/test_cmd_028_permissions.sh` tests both.

## 2026-12-31 XPath 3.1 in the C api

`xmqSelect3` with `XMQXPath3` and `XMQSequence` (`parts/select3.c`), also in the wasm wrapper. The commands `:select3`, `:delete3`,
`:replace3` and `:for-each3` use it. `tests/test_017_select3.c` tests it.

## 2026-12-31 XPath 3.1 in the Java api

`Query.select3` with `XPath3`, `Sequence`, `Item` and `Permissions`, and `BadXPathException.code()`. `:select3` of `xmqj` shares the code
(`XPath31Query`). `tests/java/Select3Tests.java` has the cases of the C test. A document parsed from a file now knows its file.

## 2026-12-31 More of XSLT in the C api

`xmqSetXsltParamDoc`, `xmqSetXsltStart` and `xmqXsltErrorCode` (`tests/test_018_xslt_api.c`). `NAME@=FILE` of `:transform` uses the first one, in `xmqj`
too: it works with a 3.0 stylesheet, and the file needs no permission.

## 2026-12-31 XSLT in the Java api

`Xslt`, `XsltSettings` and `XsltException` for XSLT 1.0 and 3.0, `tests/java/XsltTests.java` has the cases of the C tests. `:transform` of `xmqj` uses the
same class, `XsltEngine`. `InputSettings.setTrimNone(true)` now keeps the whitespace of xml, it did nothing.
