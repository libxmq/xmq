# Decisions

Design decisions that have been made, so that they are not reopened. See
doc/HISTORY.md for when and why they were made.

1. D1 the dom implementation is the caller's, the api is typed for any W3C DOM, the
   library has no runtime dependencies (the tests use @xmldom/xmldom).
2. D2 parse the xmq into a DOM, not into a tree of javascript objects.
3. D3 the library is written in typescript, compiled by tsc into esm + commonjs +
   .d.ts, package name libxmq, its own version (0.x) different from the one of xmq.
4. D5 the api is `parse(xmq, {root})`, `root` adds an implicit root element for
   several top level elements, like `--root`, there is no parse into a
   DocumentFragment.
5. D6 `print(dom, options)` is for any W3C DOM: it trims like C reads xml and html
   unless the document came from parse or the option `trim` overrides it, the DOM is
   never changed, and it prints the DOM as it is, without emulating C's html parser
   (eg the browser's `disabled=""` prints as `disabled`).
6. D7 the browser example does not set a parser: the browser already parses html and
   xml.
7. D8 `toJson` builds real javascript objects, it does not print json text.
8. D9 the parser, the dom building and the printer are iterative, not recursive per
   nesting level, so they accept the same 10000 levels as C and Java and give the
   same error at 10001.
9. D10 a cdata section is text: `print` and `toJson` merge it with the text around
   it, xmq has no cdata so nothing is lost.
10. D11 the entity expansion follows libxml2: an entity loop is rejected, 19 nested
    entities are the limit, the amplification is 1MB, and the messages are the ones
    of C.
11. D12 C is the source of truth: a bug found anywhere, eg by `make testcj` or
    `make fuzz_parse_print`, is fixed in C first and then ported to Java and
    javascript; a difference where C is wrong is not resolved by making the others
    the reference.
12. D13 Entities are text nodes: every named or numeric entity is a text node of its
    own whose data is the entity (eg `&nbsp;`), remembered in a WeakSet; the printer
    writes them back as entities, `toJson` resolves them like C, the mark is lost by
    clone or `normalize()`.
13. D14 the parser, the printer and the json conversion are ported from Java, the
    closest in structure and identical in output to C; every function that does not
    read line for line has a comment naming the Java method it replaces.
14. D15 `renderHtml` gives the syntax colored `<pre>` (like `render-html --nostyle`),
    `renderHtmlStyle` the css (like `--onlystyle`) and the option `page: true` the
    whole page; only html is rendered, with all themes, an invalid theme throws.
15. D16 `expandEntities` ports the parts of the xml parser of Java (`XmlParser`,
    `XmlEntityExpander`, the doctype parser) as they are; the DOMParser of the
    browser or of node is not used, its results and messages differ from C and
    between browsers.
16. D17 the 32 bit windows build is soon deprecated: it builds and passes
    `make test_wine_32`, but it has no msi installer and its limits are not worked
    on; the supported windows build is 64 bit.
