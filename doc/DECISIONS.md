# Decisions

Design decisions that have been made, so that they are not reopened.

## C is the source of truth

The C implementation is the reference for the behaviour of xmq; Java and javascript
follow it. When a bug is found, in any implementation or by a differential test (eg
`make testcj`, `make fuzz_parse_print`), it is fixed in C first, and then the fix is
ported to Java and javascript so that they stay identical to C. A difference where C is
wrong is not resolved by making the others the reference, nor by leaving C behind.

## The javascript/typescript api (libxmq for javascript)

A small subset of libxmq in javascript: parse xmq into a W3C DOM, pretty print a DOM as
xmq (not the compact form yet) and convert a DOM to json.

- **A version of its own.** The npm package libxmq has its own version, in
  `src/main/ecmascript/package.json`, not the version of xmq: 0.x (0.1.0 first) while it
  is a small part of the api of the C and Java libxmq.
- **Typescript source.** The library is written in typescript and compiled with tsc into
  javascript (esm and commonjs) and .d.ts files, so the types always match the code.
- **The caller passes the DOM.** Node has no DOM: parse takes an optional
  DOMImplementation (eg from @xmldom/xmldom or jsdom). In a browser
  document.implementation is the default. The library has no runtime dependencies; the
  tests use @xmldom/xmldom.
- **Entities are text nodes.** xmq preserves entities when a file is loaded, but a W3C
  DOM cannot store entity references. Like C, numeric character references become
  characters, and every named entity (also the predefined ones such as `&amp;`) is kept:
  as a text node of its own whose data is the entity, eg `&nbsp;`. The library remembers
  these nodes in a WeakSet, so the printer writes them back as entities and the json
  conversion resolves them like C, while a quote `'&nbsp;'` stays a quote. The mark is
  lost when the caller clones the nodes or calls normalize(); they are then plain text.
- **Ported from Java.** The parser, printer and json conversion are ported from the Java
  implementation (closest in structure, and identical in output to C), with a comment
  naming the Java method on every function. C stays the reference for the differential
  tests.
- **An implicit root for several root elements.** A W3C Document has one root element
  and no text outside of it. For xmq with several elements at the top level, the caller
  gives the implicit root element (the `root` option of parse, like `--root` of the
  command line), and it is used as the root. Without it such xmq throws `XMQDomError`.
  There is no parse into a DocumentFragment.
- **No recursion over the nesting levels.** The parser (`parse_xmq` in `parser.ts`), the
  DOM building (`to_w3c` in `dom.ts`) and the printer (`print_nodes` in `printer.ts`)
  loop instead of recursing once per nested element as Java and C do. The reason: the
  mechanical port overflowed the stack of node at about 2500 levels, with a
  `RangeError` instead of an xmq error. A browser's stack cannot be changed and differs
  between engines, so a recursive library would fail at an engine dependent depth. The
  iterative code is kept small: the parser needs only a counter of open bodies (after a
  body Java does nothing but parse the `}`, now `close_body`), the printer a stack of
  frames, the DOM building a worklist. So the javascript port accepts the same 10000
  levels as C and Java, with the same error at 10001. The cost: these three places do
  not read line for line like Java. Each has a comment naming the Java code it replaces;
  when porting a later change of that Java or C code, code that runs after the recursive
  call belongs in `close_body` or where the printer pops a frame. `test_004_depth.mjs`
  and the parse and print comparisons with C guard it.
- **A DOM that was not parsed from xmq is printed trimmed.** C trims the xml and html it
  reads (whitespace only text removed, the incidental indentation of text and comments
  removed), never xmq. print does the same: it trims unless the document was made by
  parse, and the option trim overrides it. A browser page then prints like `xmq
  page.html`. The DOM is never changed, the printer skips and trims while printing.
- **The DOM is printed as it is.** The printer does not emulate the html parser of C, eg
  a browser's `disabled=""` prints as `disabled`, not as C's `disabled = disabled`. Such
  differences come from the parsers and are listed as known differences.
- **A cdata section is text.** print and toJson treat a cdata section as text, merged with
  the adjacent text and cdata nodes into one text (the DOM is not changed), like C, which
  reads xml with NOCDATA and merges adjacent text. xmq has no cdata, so nothing is lost,
  and an xml file read by a browser prints like `xmq file.xml`.
- **Html rendering: a fragment and a style.** `renderHtml(node, options)` gives the
  syntax colored `<pre>` (like `render-html --nostyle`) to put into a page,
  `renderHtmlStyle(options)` the css (like `--onlystyle`) to add once, and the option
  `page: true` the whole page (like `render-html`). Options: theme, bg, id, class and
  the print options. Only html is rendered, with all themes (theme specs) and
  backgrounds; terminal and tex coloring are left out. A theme that is not valid throws
  an Error (xmq ignores it).
- **toJson builds javascript values, no json text.** The json conversion gives the
  objects and arrays directly (the owner: "build real javascript objects, do not print
  json"); there is no function that prints json text. The value is the one of the json
  that `xmq to-json` prints. Where that text is not one json value, a comment, text or
  entity at the top or in an array ("//":"c" without braces) is an object of its own,
  and several values at the top (eg a pi before the root element) are an array.
- **expandEntities ports the xml parser, no DOMParser.** Expanding an entity parses its
  replacement text as xml content (elements in the namespaces in scope at the reference,
  comments, pis, cdata, character and nested entity references), and the declarations
  come from the internal subset of the doctype. libxmq for javascript ports these parts
  of the xml parser of Java (`XmlParser`, `XmlEntityExpander`, a port of libxml2) as they
  are, so the result and the messages are the ones of C, and other parts of
  libxml2/libxslt can be ported on top of it later. The DOMParser of the browser or
  @xmldom/xmldom is not used: its results and messages differ from C, and between
  browsers. parse does not check the doctype yet, the internal subset is parsed when
  expandEntities is called.

## 32 bit windows is soon deprecated

The 32 bit windows build (`./configure --host=i686-w64-mingw32`) still builds and passes
`make test_wine_32`, but it is soon deprecated. Its xmq.exe and libxmq.a are built, but
no msi installer (`scripts/windows-installer-wixl.wxs` is for 64 bit windows), and its
limitations, eg too little memory to print deeply nested xmq, are not worked on. 64 bit
windows (`--host=x86_64-w64-mingw32`) is the supported windows build.
