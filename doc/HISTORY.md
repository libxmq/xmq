# HISTORY

Completed tasks. Each entry says when (the date), why it was done and what was
done. Dates and commits from the git log.

---

## 2026-11-25: json prints the entities of attribute values (C and Java)

While planning libxmq for javascript, C was found to drop the entities of
attribute values in json (`a(x=(&nbsp;))` gave `"_x":""`) while resolving the
entities of element text. Fixed in C and Java first, because C is the reference:
json now prints the entities of attribute values like the entities of element
content. Commit 968e61b5.

## 2026-11-25: skeleton of libxmq for javascript

Plan goal: a typescript library that runs in a browser and in node. Added
`src/main/ecmascript` (package libxmq, tsc to esm + commonjs + .d.ts, the dev
tools pinned in `scripts/build_libxmq_js.sh`) and `make libxmq_js` /
`make test_libxmq_js`, and removed the old 0.0.1 npm stub. Commit 87aa0d8e.

## 2026-11-25: trimming of xmq quotes and comments

The parser and the printer need C's trimming rules (r6-r10). Ported `XmqTrim`
to typescript with the differential test test_002_trim against `xmq`.
Commit 6f00a405.

## 2026-11-25: the xmq parser into a W3C DOM

Plan goal 1: parse xmq text into the DOM of the browser or of node. Ported
`XMQParser`, the token callbacks and the dom building, with the implicit root
option (D5) and the body loop without recursion, since the stack of node
overflows at about 2500 nested bodies. Tests test_003_parse (413 inputs, the
error messages the same as C) and test_004_depth (10000 nested elements).
Commits a47859cf, eb585b4e, 4e50465d.

## 2026-11-25: the xmq printer for any DOM

Plan goal 2: pretty print a DOM as xmq. Ported `XMQPrinter` and
`XMQPrintState` without recursion, with the to-xmq options of C and the doctype
dumped like libxml2. Tests test_005_print (the inputs of test_003 x 7 option
sets) and test_006_print_fuzz (24000 the same). Commit 3952147f.

## 2026-11-25: printing a DOM that the browser built from html

Plan goal 5. Printed an html DOM like C reads it (trimming as a view, the
xhtml namespace without prefix, `xmlns` as an ordinary attribute, decisions D6
and D7) and fixed the CR trim bug found there (Java has the same bug, in
doc/TODO.md). Test test_007_print_dom: 1351 same, 4 expected differences.
Commits d91b6190, 246b3aac.

## 2026-11-25: a DOM to javascript objects

Plan goal 3, owner decision D8: build real javascript objects, not print json.
`json.ts` builds the value directly with the decisions of `JsonPrinter`
(keys, arrays, `_` names, `[n]`, `|`, numbers). Test test_008_json: 1544
same, 3 expected differences. Commit 9e030bab.

## 2026-11-25: the api and the types for any DOM implementation

Plan goal 7. `parse<D>` returns the document type of the passed
`DOMImplementationLike<D>`, print/toJson take `DOMNodeLike`; the 21 exported
names have doc comments and test_009_types compiles consumers with esm, cjs
and the browser DOM types. Commit 4ddc0f63.

## 2026-11-26: the Java xmq parser gives the same output and errors as C

The found differences of the port had to be closed before the fuzzer ran.
Java got C's error positions and messages, the more quotes warning, the CR
trim fix and the error tests in `make testj`; C kept the last character of an
entity without `;`; recorded that C is the source of truth and bugs are fixed
in C first. Commits 2e594c14, 020e49fb, d99e1376.

## 2026-11-26: make fuzz_parse_print, the differential fuzzer

Owner proposal 2026-11-25. Generates random xmq and mutations, parses and
prints them with C, Java and javascript, and compares accept/reject, error
messages, the DOM and the pretty print; every finding is saved under
`build/fuzz_parse_print/`. Seed 42 found the entity bug above and the printer
bugs in the entries below. Commit 2ac85dca.

## 2026-11-26: an error when the forced input type does not match the content

44 inputs of test_003 rejected silently by C. C now prints `xmq: FILE: expected
xmq source` (also for xml, html and json), Java ported
`xmqDetectContentType` and the forced type selects the parser. Test
tests/cmd_009_forced_type_mismatch.test; recorded as IC-3 in
doc/IMPORTANT_CHANGES.md. Commits 1cabc7b2, 10eaf5e3.

## 2026-11-26: a cdata section is text; the format tests on javascript

Owner decision: a cdata section is text, merged with the text around it (the
printer got `merged_data`). `tests/libxmq_js_cli.mjs` runs the format tests
through the test cli (33 OK, 1 expected difference, 30 listed in
`OUTPUT/not_run.txt` with the reason). Commits 7227b314, 8cf64e17.

## 2026-11-26: the browser example, tested in headless firefox

Plan goal 9. `examples/javascript` parses xmq as you type, prints the page's
own DOM and shows json; test_010_browser runs it in firefox headless (405
same, 8 expected differences) and found the undetected `parsererror`
document of the firefox DOMParser, fixed for firefox and chrome/safari.
Commits b075fa04, 726bdad2.

## 2026-11-27: the npm package libxmq 0.1.0

Plan goal 10. `make libxmq_js_package` packs the build with LICENSE and README;
test_011_package installs it offline into an empty project; documented in the
README with the known limitations. Commits ba5a1ea8, cd76c9ec.

## 2026-11-27: syntax colored xmq as html

Plan step 11 (owner). `renderHtml` (the pre, --nostyle), `renderHtmlStyle`
(--onlystyle) and `page: true`, all themes; C skipped the style sheet rules
for the unset FG/BG colors and Java renders an empty document as nothing.
Test test_012_render_html: 4230 same. Commits 710a5118, cd531c81.

## 2026-11-27: a colored tokenizer without pretty printing

Plan step 12 (owner). `tokenizeHtml(xmq, {source, theme, bg, id, class})`
like `xmq FILE tokenize --type=html`; the test cli got tokenize --type=html.
Test test_013_tokenize_html: 816 same, 448 reject the same. Commit 7e719fc2.

## 2026-11-27: compact printing

Plan step 13 (owner). Fixed two C and Java bugs found first (a compact comment
with `*/` uses more slashes; after an unquoted value that ends with `;`, `/`
or `=`, the next key gets a space, test tests/format_066_compact_separation),
then ported the compact option to javascript so the COMPACT sections of the
format tests run. A round trip sweep of all inputs: 6 broken before, 0 after.
Commits 3cb1aaea, 3bad7cae.

## 2026-11-27 to 2026-11-29: expandEntities

Plan step 14 (owner 2026-11-27): replace every reference to an internal entity
declared in the doctype, with its replacement text expanded, with the libxml2
limits (loops, 19 nested entities, 1MB amplification). Ported `XmlParser`,
the entity expander and the doctype parser to typescript; C got the missing
entity name in the not terminated message and Java the source name in its
messages plus the ATTLIST normalization and byte amplification. Test
test_014_expand_entities: 1588 same, 439 reject the same. Commits 11c1a6ac,
e3307c2c.

## 2026-11-29 to 2026-11-30: XMQSelection and xmqOf

Owner: iterate the result of a query instead of materializing it as a list, and
create a document from an xmq buffer in one call. C got `XMQSelection`,
`xmqSelection`, `xmqFreeSelection` and `xmqOf` (first `xmqFrom`, renamed by the
owner), Java the counterparts `Selection` and `XMQ.of` (first `from`); the
selection_iterator examples in C and Java, tests test_007_selection.c and
tests/java/SelectionTests.java; XMQSelection for javascript is still a TODO.
Commits 3f34cdc8, 154c2c95, a8ebc19f, a50d4b0e, cc21d00e, 544fed66, and the
xmqOf rename on top of that.

## 2026-11-30: XMQDoc, XMQNode, XMQElement, XMQAttr and XMQNS interfaces

Owner: the XML interfaces, XMQNode and so on, should live in org.libxmq, with
the implementations in org.libxmq.imp.xml, like XMQDoc extends XMQNode.
New in org.libxmq: XMQNode, the base of all nodes, XMQElement, XMQAttr and
XMQNS for namespaces, and the existing XMQDoc now extends XMQNode and its
rootElement is a XMQElement; in imp.xml XmlDocument, XmlNode, XmlElement, XmlAttr
and XmlNs implement the interfaces. Interface methods take the imp.xml types as
arguments and the list elements, and return the org.libxmq types, until the
node like classes are moved to org.libxmq. Commit 36463f8a.

## 2026-11-30: XMQDtd, XMQEntityDecl, XMQNodeType, and narrow interfaces

Reason: the public interfaces must not mention org.libxmq.imp.xml types,
neither in signatures nor in import statements, so that the DOM can later be
split into its own package without breaking the api. Added the XMQDtd and
XMQEntityDecl interfaces and moved the XmlNodeType enum to org.libxmq as
XMQNodeType; XmlNode, XmlElement, XmlAttr, XmlDocument, XmlDtd and
XmlEntityDecl now implement them with only XMQ* types in their signatures
(methods take the interface types, lists return List of XMQNode and the
like), and the xml implementation, the printers, the xpath and the parser
generator use the interfaces inside too, so generated parsers still
compile. Commit f44a34e7 plus the parser generator template fix on top of
it.

## 2026-11-30: selection_iterator examples lost a book

When the examples were simplified to use XMQ.of, the fourth book
(Neuromancer) was dropped although the expected output of both examples
lists Dune, Emma, Ulysses and Neuromancer, and make test failed because of
it. The book was restored in the C and Java examples, and make test passes
again.

## 2026-11-30: Public API retyped to the interfaces

The XMQ facade now has XMQDoc, XMQElement and XMQNode in all public signatures
(parse*, newDoc, add*, to*, render*); the method bodies cast to the imp.xml
implementation, which is free to use it internally. The examples and the test
files that called the facade switch their locals to the public types, so they
no longer import org.libxmq.imp.xml.

## 2026-12-02: the TypeScript api page, examples and grammar

`javaapi.html` is now `java-api.html`, next to the new `typescript-api.html`.

- **Examples.** `examples/typescript` holds the 7 Java examples that map onto the
  javascript api (D19, D20). They are built with the tsc of
  `build/libxmq_js/tools` and run with node and @xmldom/xmldom, and
  `make test_examples` checks their output. Five print exactly what the Java
  examples print. `create_html` and `namespace_prefixes` have their own
  `.typescript.expected`, because a W3C DOM builds the documents differently.
- **The grammar.** `library/lang/typescript.ixml` is a TypeScript 5 grammar
  (D18) with the `typescript.xslq` cleanup, in the style of `java.ixml`. It
  uses no cost operator. All 20 TypeScript files of the repository parse
  unambiguously, and `make test_typescript_parse_myself` checks them in
  seconds; the slowest, xmlparser.ts, takes 5 s. The test inputs in
  `library/lang/test-typescript` were checked by hand: precedence, `**`,
  `else` binding, regex versus division, templates, optional chains, `as` and
  `satisfies`, class members, types and comment placement. `xmqj analyze`
  reports left recursion (relational), so there is no generated-parser
  variant of the test.
- **Highlighting.** `library/lang/typescript-hilit.ixml` and
  `typescript-hilit-to-html.xslq` mark up TypeScript like java-hilit. The
  example pages are rendered with them.
- **The api page.** `scripts/generate_typescript_api_doc.sh` and
  `web/resources/gentypescriptapi.xslq` make `typescript-api.html` from what
  `index.ts` exports: 13 functions and 17 types, with signatures, jsdoc and
  links between the types. `build_web.sh` builds the page and the example
  pages, and the site navigation links to it.

## 2026-12-02: libxmq for javascript becomes a library for editors

Owner decision D23 (commit d3d9da92): a minimal library for editors, see IC-5. The DOM
layer, the xml parser and the entity expansion were removed, the parser builds an
opaque `XMQDoc` (JsonML-style arrays), and the printer, the html rendering and the json
conversion read it. New: `tokens` (structured tokens with UTF-16 offsets) and
`XMQParseError.offset`. The tests, all against the C xmq:

- test_003 parse: SAME 232, REJECT_SAME 142, C_NOT_XMQ 44.
- test_005 print: SAME 2088, SKIP_C_REJECTS 1674.
- test_006 print fuzz: C turns random xml into xmq (untrimmed, trimmed, compact), C and
  javascript print it: 107946 of 108000 the same, 54 C_INVALID_XMQ (xmq that C prints
  and cannot read back, see TODO.md).
- test_008 json: SAME 1672, SKIP_C_REJECTS 273, C_INVALID_XMQ 14, 1 expected DIFF.
- test_012 render html: SAME 6407, SKIP_C_REJECTS 1940, C_INVALID_XMQ 42, 3 expected
  DIFF (one file in 3 option sets, the normalized internal subset of libxml2).
- test_013 tokenize html and the new test_014 tokens: SAME 835, REJECT_SAME 449,
  NOT_XMQ 92; the tokens of every accepted text cover it without gaps.
- test_010 browser (firefox): SAME 418 and the example page works.

test_007 (print a DOM) and the old test_014 (expandEntities) were removed. The format
tests now skip xml and html input (21 and 5 tests, listed with the reason), and the cmd
tests are no longer run (expand-entities). The fuzzer found that a prefix ends at the
last colon (`f:o:o`), fixed. `examples/javascript` is an editor page (colored source,
formatted view, json, the token at the cursor, the error selected), and
`examples/typescript` has three editor examples (format, highlight, report an error)
instead of the seven DOM examples. Two C printer bugs found by the new paths are in
TODO.md (a whitespace value with a tab, names that cannot be read back), and an old
difference (two doctypes: C keeps the last, Java and javascript both).

## 2026-12-03: embedded xml in libxmq for javascript, and a page from xml to xmq

The owner changed D23 (IC-6): the library parses embedded xml like C, so a page can also
take xml. The xml parser of C (`xmlparser.ts`, `xmluri.ts`) is back, without the entity
expansion, with the xml declaration, its encoding and the NOBLANKS heuristic ported from
C. The new `tests/libxmq_js/test_015_embedded_xml.mjs` embeds every xml file of the
repository in xmq (in an element and at the top) and two mutations of each, and compares
the parse and the print with C: SAME 3329, REJECT_SAME 2173, SKIP_NOT_UTF8 43, DIFF 2
(objednavka.xml, the known C alignment bug of non-ascii names). It found and fixed: the
unsupported encodings, a plain attribute named `xmlns:` taken for a namespace
declaration (the tree marks declarations now), and the U+FFFD of a message whose context
line C cuts inside a character. `examples/javascript/to_xmq.html` converts xml or xmq to
xmq as you type; test_010 checks it in firefox. The package is 67 KB gzipped (44.6 KB
without the xml parser). The playground of the web site moved from `web/index.htmq` to
`web/playground.htmq` (`playground.html`), with the same tool at the top, running on the
package that `build_web.sh` copies to `build/web/libxmq/` (`make web` builds
`libxmq_js` first).

## 2026-12-03: embedded xml keeps the comments before its root element

The owner found that the playground dropped `<!-- A car. -->` of its example: embedded
xml added only the root element, in C too. Decision D24, IC-7: C, then Java and
javascript, keep the comments and pis before the root element, also the `xmq:xml` marker of
`transform`, and `library/core/xmq.ixml` (v2b) accepts comments, pis and a doctype before
the element of a fragment. Test format_067_embedded_xml_comments (C, Java and javascript).
D25, IC-8: embedded xml is one token `embedded_xml` in a new grey color `XML`, so
`tokenize` no longer loses it, in C, Java and javascript.

libxmq for javascript is now version 0.2.0: 0.1.0 on npm (2026-11-27) is the old DOM
library, and the api of the minimal library is not compatible with it.

## 2026-12-03: libxmq for javascript becomes libxmq-lite

Decision D26: the typescript port is published as `libxmq-lite`, and the name `libxmq`
is kept for a wrapper of the C library compiled to wasm, with the names of xmq.h. All js
names were renamed: `src/main/libxmq_lite`, `make libxmq_lite`, `test_libxmq_lite` and
`libxmq_lite_package`, `build/libxmq_lite`, `tests/libxmq_lite`,
`scripts/build_libxmq_lite*.sh`; the examples import `libxmq-lite`, and the playground
loads it from `libxmq-lite/`. The packed file is `libxmq-lite-0.2.0.tgz`.

## 2026-12-03: the wasm build of libxmq

`make libxmq_wasm` (`scripts/build_libxmq_wasm.sh`) compiles `dist/xmq.c` with
emscripten 3.1.69 into `build/libxmq_wasm`: `libxmq.wasm` with the glue as an es module
(`libxmq.mjs`) and as commonjs (`libxmq.cjs`), the same wasm (checked), for browsers,
web workers and node, an 8 MB stack. It exports the 149 functions of xmq.h that exist:
eight functions are declared in xmq.h but implemented nowhere, also not natively (TODO),
they are listed in `src/main/libxmq_wasm/not_implemented.txt`, which the build checks.
`libxmq.wasm` is 1104716 bytes, 412452 gzipped; each glue is 88 KB. `make
test_libxmq_wasm` loads both glues in node and calls xmqVersion, xmqOf and xmqDocError;
the module also ran in firefox. Also found: the messages of xmqOf start with `(null)`,
natively too (TODO).

## 2026-12-03: the wrapper of xmq.h for the wasm libxmq

Step 3 of D26: the npm package `libxmq` gets a typescript wrapper of every function of
`xmq.h`, generated from the header itself. `dist/xmq.h` is parsed with
`library/lang/c.ixml` and turned into json by `src/main/libxmq_wasm/xmq_h_api.xslq`
(157 functions, 11 enums, 15 structs, 6 callback types); `generate.mjs` writes the
wrappers and the types, next to the hand written `runtime.ts` (loading, handles, strings)
and `marshal.ts` (structs, callbacks, memory output). 147 functions are wrapped, 10 are
excluded with a reason: the two printf functions (varargs) and the 8 that C does not
implement. A type that the generator does not know is an error, so a new function of
xmq.h cannot be forgotten. The C names and parameters are kept, with javascript types:
start and stop become one buffer (a string or an Uint8Array), out parameters an
`XMQOut { value }`, user_data any javascript value, int64_t a bigint (the wasm is now
linked with WASM_BIGINT and ALLOW_TABLE_GROWTH). Errors are the C return values, a
programming error (before xmqInit, a wrong or freed handle) throws, an exception of a
callback is thrown again when C returns. Handles are freed with the xmq.h free functions
or `using`; a FinalizationRegistry frees the forgotten ones (the rss stays flat over
1600 unfreed documents of 2000 elements, without it it grows 64 MB per 200). Strings that
C keeps without copying (the theme, the html settings, the log filter) are kept until
replaced or freed. `make libxmq_wasm` builds `build/libxmq_wasm/package`;
`make test_libxmq_wasm` runs test_002_wrapper.mjs: coverage plus 483 checks in esm and
cjs. Found in C on the way (TODO): the xml and html printers ignore the content writer,
xmqLineDoc ends with a newline, xmqIXMLFromDoc crashes with a NULL error.

## 2026-12-03: the README of the wasm libxmq, and two TypeScript api pages

`src/main/libxmq_wasm/README.md`, in the package: loading in node, browsers and
bundlers, how the types of xmq.h map to javascript, memory, errors, examples (xml to
json, building a document and xpath, ixml, xslt and xsd; each was run against the
package) and the file system limitation. The web documentation splits the TypeScript api
in two pages, linked as "TS api" and "TS api lite": `typescript-api.html` is now libxmq,
the wasm wrapper of xmq.h, made from its sources and the wrappers that `generate.mjs`
makes from xmq.h (without emscripten), and `typescript-lite-api.html` is libxmq-lite.
`gentypescriptapi.xslq` takes the package, the sources and the teaser as parameters,
follows `export * from`, and lists the exported constants under their type; the
generator passes the doc comments of the enums and their values from xmq.h (without
doxygen's @brief).

## 2026-12-03: the wasm libxmq against the C libxmq

Step 4 of D26. `tests/libxmq_wasm/test_003_compare.mjs` runs the same cases through
xmq.h twice: in a native driver (`driver.c`, compiled with `dist/xmq.c`, the C code the
wasm is built from) and through the npm package (`driver.js`), and compares the outputs
byte for byte, with what libxmq writes to stderr. The 3044 cases: every xmq, htmq, xml
(with the libxml2 suite), html, json and yaml file of the repository and the inputs of the
format, backforth, json, yaml and error tests, parsed and printed in 8 forms (1754 + 205
cases), the xmq files tokenized as html, the ixml tests and the grammar library inputs
with their cleanup transforms (154), the libxslt suite with xsl:import and document()
through a loader (335), and the libxml2 schema suite and the xsd tests (239). All run in
node through the es module build, every 10th through the commonjs build and every 25th in
headless firefox, with the files fetched synchronously from a local server. Result: all
SAME (esm 3044, cjs 305, firefox 122), so no expected differences. A deliberately broken
driver.js turns 1638 cases into DIFF, so the comparison does compare. The native and the
wasm run take 2 s and 4 s. Not compared: the commands that only the command line has,
the ixml flags (trace, completions, all parses), and the files written by xsl:document.
`make test_libxmq_wasm` runs it.

## 2026-12-03: files, examples and the converter page of the wasm libxmq

Step 5 of D26, decided in D27. In node `xmqInit` mounts the host file system into the
wasm module (emscripten NODEFS, linked with `-lnodefs.js`): every directory of the root
at its own path, and the current directory follows `process.cwd()`. So `xmqParseFile`,
`xmqParseFileWithType`, `xmqTokenizeFile`, the default xslt and xsd loaders and
`xsl:document` work on real files as in C; a browser still has no files. The comparison
with C got file variants of the cases through those functions and the default loaders
(readfile 197, tokenizefile 37, xsltfile 335, xsdfile 239, with a missing file), and
compares the files written by xsl:document after the C and the wasm run: 3853 cases, all
SAME (esm 3853, cjs 386, firefox 122), 4 written files the same. `examples/libxmq` has 10
node examples, ports of the C examples that print the same `tests/examples/*.expected`
(line_printf is missing: xmqLinePrintf is varargs and not wrapped); `test_examples.sh`
runs them. The web site has a new page `converter.html`: xml, html, json, yaml, clines or
xmq in, xmq (colored as by render-html), xml, html, json, yaml, clines or text out,
optionally parsed with an ixml grammar and transformed with an xslt, with the package
served at `libxmq/`. Checked in headless firefox. `make web` warns if the package has not
been built (it needs emscripten), the page then cannot load.

## 2026-12-03: one file for the top menu of the web site

The menu was copied into 9 places and had drifted: the C api page had no Examples and
Grammar, the Java and TypeScript api pages no Examples, Learn and Grammar, the library page
no Grammar, and the index page linked within itself. It is now `web/resources/nav.htmq`:
the static pages (index, playground, converter) have `&NAV;`, which build_web.sh replaces
with `replace-entity NAV --with-file=...`, and the generators copy it with
`document($nav)`, where `nav` is the absolute path passed as a parameter. Every page now
has the same full menu; apart from the menu and the timestamps the built html is
unchanged. Found on the way: xsl:import, xsl:include and document() resolve relative uris
against the current directory instead of the stylesheet (in TODO).

## 2026-12-03: relative uris in stylesheets and schemas are relative to the file

xsl:import, xsl:include and document() in a stylesheet, and xs:include, xs:import and
xs:redefine in a schema, resolved a relative uri against the current directory, since a
document parsed by xmq had no url. libxslt and libxml2 resolve it against the file (XSLT
1.0 2.6.1 and 12.1; xmlReadFile sets the url to the file name). Now xmqCompileXslt and
xmqCompileXsd use the source name of the document as the base when its dom has no url
(`xmq_doc_base_url`), and xmqParseFile and xmqParseFileWithType set the source name to the
file name; stdin (-) has no base. The Java command line keeps the file name as the url
of a stylesheet or schema instead of clearing it. With the file known, the compilation
errors of libxslt now name it, `compilation error: file html.xsl line 3 element html`, as
xsltproc does; Java printed no line there, since its html parser did not set the line of
an element (the C one did), now it does. The tests xslt_008 and xslt_009 read
`tests/resources/...` relative to the current directory; they now read `resources/...`
next to the stylesheet. New test tests/test_cmd_008_relative_uris.sh (import of an
import with include, document() at two levels, xs:include, run from another directory).

## 2026-12-03: the functions that were only declared in xmq.h

Eight functions were declared in xmq.h but implemented nowhere, so a program calling one
did not link, and the wasm build had to exclude them (D28). Seven are implemented and
`xmqLoggingXMQ` is removed. `xmqReplaceEntity` and `xmqReplaceEntityWithNode` are the
replace-entity code moved from xmq-cli.c into xmq.c, counting the references; both
command lines use them, and Java has `XMQDoc.replaceEntity` (the Java CLI copied
elements without their namespaces, it now uses the dom copy). `xmqChangePrefix` renames a
namespace declaration and returns the prefix chosen, with a counter when it is taken
(new `xml_ns_set_prefix` in the dom, `XmlNs.setPrefix` and `XMQElement.changePrefix` in
Java). `xmqSetupPrintFile`, `xmqSetupPrintFileDescriptor`, `xmqTokenizeFileDescriptor`
(with `load_fd`, also used for stdin) and `xmqParseReader` (now without the reader_state
parameter; Java `XMQ.parseReader`). New statuses XMQ_ERROR_NAMESPACE_NOT_FOUND and
XMQ_ERROR_CANNOT_WRITE_FILE. Found on the way: the xml and html printers ignored the
content writer (printing xml to stdout or a writer of your own printed nothing), now
they write through it; the memory output of xmqTokenizeBuffer was not NUL terminated as
the one of xmqPrint is. The wasm package wraps xmqReplaceEntity*, xmqChangePrefix (a new
XMQReturnString result) and xmqSetupPrintFile, and excludes the file descriptor and
reader functions with a reason; `not_implemented.txt` is empty. New test
tests/test_009_entities_prefixes_files.c (also clean with ASan and UBSan), the same cases
in Java TestInternals, and wasm checks in test_002.
