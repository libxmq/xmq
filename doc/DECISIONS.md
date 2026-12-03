# Decisions

Design decisions that have been made, so that they are not reopened. Each is at most
three lines. See doc/HISTORY.md for when and why they were made.

1. D1 The dom is the caller's: the api is typed for any W3C DOM, and the library has no
   runtime dependencies. (Replaced by D23.)
2. D2 Parse xmq into a DOM, not into a tree of javascript objects. (Replaced by D23.)
3. D3 The javascript library is typescript, compiled by tsc into esm, commonjs and .d.ts,
   with its own 0.x version.
4. D5 `parse(xmq, {root})`, where `root` adds an implicit root element like `--root`; no
   parse into a DocumentFragment. (Replaced by D23.)
5. D6 `print(dom)` prints any W3C DOM as it is, trimmed like C reads xml and html, and
   never changes it. (Replaced by D23.)
6. D7 The browser example sets no parser: the browser parses html and xml. (Replaced by D23.)
7. D8 `toJson` builds javascript objects, not json text. (Replaced by D23.)
8. D9 The parser, the dom building and the printer are iterative, so they accept the same
   10000 levels as C and Java and give the same error at 10001.
9. D10 A cdata section is text, merged with the text around it. (Replaced by D23.)
10. D11 Entity expansion follows libxml2: loops are rejected, 19 nested entities and 1 MB
    amplification are the limits, and the messages are those of C.
11. D12 C is the source of truth: a bug found anywhere is fixed in C first, then ported to
    Java and javascript.
12. D13 Entities are text nodes marked in a WeakSet, printed back as entities.
    (Replaced by D23.)
13. D14 The javascript parser, printer and json conversion are ported from Java; code that
    does not read line for line names the Java method it replaces.
14. D15 `renderHtml` gives the colored `<pre>`, `renderHtmlStyle` the css and `page: true`
    the whole page, in all themes; an invalid theme throws.
15. D16 `expandEntities` ports the Java xml parser and entity expander; the DOMParser of
    the browser is not used. (Replaced by D23.)
16. D17 The 32 bit windows build is soon deprecated: it builds and passes its tests, but
    gets no installer; the supported windows build is 64 bit.
17. D18 `library/lang/typescript.ixml` parses all of TypeScript, like `java.ixml` parses
    Java, with a `typescript.xslq` cleanup for the api page.
18. D19 The TypeScript examples are `examples/typescript/<name>/<Name>.ts`, built with tsc
    and run with node, like `examples/java`. (Replaced by D23.)
19. D20 Only the Java examples that map onto the TypeScript api are ported.
    (Replaced by D23.)
20. D21 No automatic semicolon insertion in `typescript.ixml`, not even partly: a
    statement must end with `;`, and `return⏎x;` parses as `return x;`.
21. D22 Undeclared entity references are kept as references in xmq and its DOM, and filled
    by `replace-entity`; template slots rely on it. Only xml with no external subset
    treats them as an error.
22. D23 libxmq-lite is a minimal library for editors: an opaque `XMQDoc`, no DOM and no
    dependencies; `parse`, `print`, `renderHtml`, `toJson`, `tokenizeHtml` and `tokens`.
    It reads xmq and embedded xml, with output byte for byte that of C.
23. D24 Embedded xml keeps the comments and processing instructions before its root
    element, in C, Java and javascript; its xml declaration and doctype are dropped.
24. D25 An embedded xml fragment is one token, `embedded_xml`, in a new grey color `XML`,
    shown dimmed since embedded xml is a temporary state.
25. D26 The typescript port is `libxmq-lite`; `libxmq` is the C library in wasm with the
    names of xmq.h, loaded with `await xmqInit()`. Handles are freed with the xmq.h free
    functions or `using`, and a finalizer is only a safety net.
26. D27 In node the wasm libxmq reads and writes real files; in a browser the code passes
    buffers and loaders. The node examples are in `examples/libxmq`, and the converter
    page uses the wasm package while the playground stays on libxmq-lite.
27. D28 The functions that xmq.h only declared are implemented and `xmqLoggingXMQ` is
    removed. `xmqChangePrefix` returns the prefix chosen, with a counter if it is taken;
    `xmqParseReader` has no reader_state. The fd and print file functions are C only.
