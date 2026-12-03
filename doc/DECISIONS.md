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
17. D18 `library/lang/typescript.ixml` parses the whole TypeScript language, like
    `java.ixml` parses all of Java: statements, expressions, types, generics, arrow
    functions, regex and template literals. It requires semicolons; automatic
    semicolon insertion is not supported and that is a documented limitation.
    `typescript.xslq` cleans it up so the api page can be generated like the Java one.
18. D19 The TypeScript examples are `examples/typescript/<name>/<Name>.ts` with a
    Makefile and `examples.xmq`, like `examples/java`. They are compiled with tsc
    against the locally built package and run with node, using @xmldom/xmldom as
    the DOM.
19. D20 Only the Java examples that map onto the TypeScript api are ported:
    create_dom, create_html, create_json, default_namespace, namespace_prefixes,
    add_namespace (built with W3C DOM calls) and load_config_file (read with
    getElementsByTagName instead of xpath). generated_prefixes, parse_with_ixml,
    line_printf and selection_iterator are not, because the TypeScript library has
    no xmq builder namespaces, no ixml, no LineConfig and no xpath.
20. D21 No automatic semicolon insertion (ASI) in `library/lang/typescript.ixml`, not
    even partly (eg ending a statement at a newline before a statement keyword). A
    statement must end with `;`, also in plain JavaScript, which the grammar parses
    as long as it uses semicolons. The restricted productions of ASI are not followed
    either: `return⏎x;` parses as `return x;`, not as `return; x;`.
21. D22 xmq keeps undeclared entity references (eg `&app.calculator.w;`) as entity
    references: in xmq, in its DOM (C, Java and TypeScript), and in xml that has an
    external subset which is not read (libxml2 warns and keeps them). They pass
    through `to-xmq`, `to-xml`, `to-html` and `expand-entities` unchanged, and are
    filled with `replace-entity` (or the DOM api). This is what template slots rely
    on, so it is not to be "fixed" towards strict xml. Xml without a doctype, or with
    only an internal subset, still follows the xml rule: an undeclared reference is
    an error there. Only `expand-entities` and a future `--strict` option may report
    undeclared references. (A transform still drops them, see TODO.md.)
22. D23 libxmq for javascript becomes a minimal library for editor programmers who want
    to support xmq client side, not a library for xml work. It parses xmq into an
    internal JsonML-style tree (arrays, with entities, comments, processing
    instructions, the doctype and unbound prefixes kept natively) that is hidden behind
    an opaque `XMQDoc` type, pretty prints an `XMQDoc` as xmq, and tokenizes xmq source
    for syntax coloring. There is no W3C DOM, no xmldom or other dependency, no node
    traversal, no programmatic creation of documents, no xml/html/json input, no entity
    expansion and no embedded xml (`<...>` in xmq is an error, the specification marks
    it optional). The output stays byte for byte that of the C xmq. This replaces D1,
    D2, D5-D8, D10, D13, D16, D19 and D20, and the parts of D14 and D15 that are about
    the DOM. The api: `parse(xmq, {source})` gives an XMQDoc (no root option, an XMQDoc
    can hold several top level nodes), `print`, `renderHtml` and `renderHtmlStyle`,
    `toJson` (the only read-only way out of an XMQDoc), `tokenizeHtml`, and `tokens`,
    the tokens as data with UTF-16 offsets for editors. The examples are three editor
    examples: format, highlight and report an error.
    Changed by the owner (2026-12-03): embedded xml is supported after all, like C
    parses it (the fragment is an xml document, parsed without validation with the
    ported xml parser, no_cdata and no_blanks, its root element is added to the tree), so
    `parse` also reads xml text. Still no html input and no entity expansion.
23. D24 Embedded xml keeps the comments and processing instructions before the root
    element of a fragment, in C, Java and javascript: they are added before the element,
    like an xmq comment, as reading an xml file keeps them. The xml declaration and the
    doctype of a fragment are still dropped, and a comment after the root element is still
    an error (the fragment ends with the end tag of the root element). Owner, 2026-12-03.
24. D25 An embedded xml fragment is one token, `embedded_xml`, colored with a new color
    `XML` (grey, #888888, for dark and light): `XMQ_COLOR_XML` in xmq.h, `XML=` in themes,
    `<xmqXML>` in html, `\xmqXML` in tex. Embedded xml is a temporary state, used to get xml
    into xmq without converting it first, so it is shown dimmed. C, Java and javascript.
    Owner, 2026-12-03.
25. D26 The npm package of D23 (the typescript port, a minimal library without a DOM) is
    renamed `libxmq-lite`. The name `libxmq` is kept for a full wrapper of the C libxmq
    compiled to wasm (all of xmq.h: xml/html/json/yaml/clines, ixml, xslt, xsd), since
    that is what the name stands for in C and Java. They stay two packages: lite is small
    and synchronous for editors, the wasm one is large and loads asynchronously. Inside the
    repository every js name of the lite package is renamed too (make target, build and
    test directories, scripts, `src/main/ecmascript`) to `libxmq_lite`, and the wasm
    package uses `libxmq_wasm`, so no name is ambiguous. npm cannot rename a package: lite
    is published under the new name, and `libxmq` continues with the wasm build at a new
    major version, so that ranges like `^0.2.0` never pick it up. The wasm package keeps
    the names of xmq.h (`xmqOf`, `xmqParseBuffer`, `xmqPrint`...), which are already
    camelCase: the C documentation then applies directly, the wrapper and its `.d.ts` can
    be generated from xmq.h (as the C api page is), and C code and tests map line by line.
    Only the signatures change (strings instead of start/stop buffers, handle objects
    instead of pointers, objects instead of return structs). The README and the examples
    use named imports (`import { xmqOf } from "libxmq"`), not `import * as xmq`, which
    would read `xmq.xmqOf`. libxmq-lite keeps its own short names (`parse`, `print`...).
    Memory: the C objects live in wasm memory, which the javascript garbage collector does
    not see. Everything that xmq.h frees (documents, settings, compiled xslt, xsd and ixml)
    is freed with the free functions of xmq.h (`xmqFreeDoc`...); a handle remembers that it
    was freed, so a second free does nothing. Handles also implement `Symbol.dispose`
    (`using doc = xmqOf(text);` frees it at the end of the block), and a
    `FinalizationRegistry` frees what is forgotten, as a safety net only: the documentation
    still says to free. A node handle keeps its document handle alive, so a document is
    never finalized while one of its nodes is reachable. Loading: the functions exist at
    import time and work after `await xmqInit()` (a call before it throws a clear error);
    an emscripten factory object would force `m.xmqOf` and not fit named imports, and top
    level await would rule out `require`. The wasm is a separate `libxmq.wasm` next to the
    js, found through `import.meta.url` (or `__dirname` in commonjs); `xmqInit` takes an
    optional url or the bytes, for bundlers and servers that move it. Reading files
    (xmqParseFile, xslt document(), xsd includes, the ixml library) in the browser is
    decided later (D27). Owner, 2026-12-03.
26. D27 Files, examples and the web page of the wasm `libxmq` (D26). In node, `xmqInit`
    mounts the host file system into the wasm module (emscripten NODEFS), so the functions
    of xmq.h that read or write files work on real files as in C: `xmqParseFile`,
    `xmqTokenizeFile`, the default loaders of xslt (`xsl:import`, `xsl:include`,
    `document()`) and xsd (`xs:include`, `xs:import`, `xs:redefine`), and `xsl:document`.
    Relative paths are relative to the current directory of node. In a browser there is no
    file system: the code reads files itself and uses the buffer functions and the loaders
    of the settings. No file api of its own is added. The `ixml:` library names are
    resolved by the command line only, not by libxmq, so in both cases a library grammar is
    a file (or a buffer) like any other. The examples of the wasm package are node programs
    in `examples/libxmq` (ports of examples of `examples/c`), run by the example tests;
    `examples/javascript` and `examples/typescript` stay the libxmq-lite examples. The web
    site gets a new converter page that uses the wasm package (xml, html, json, yaml or
    xmq in; xmq, xml, json or yaml out; optionally an ixml grammar or an xslt), while the
    playground stays on libxmq-lite, which is small and loads fast. Owner, 2026-12-03.
27. D28 The functions that xmq.h declared but nothing implemented. They are implemented,
    except `xmqLoggingXMQ`, which is removed. `xmqReplaceEntity` and
    `xmqReplaceEntityWithNode` are the replace-entity code of the command line moved into
    the library: content and attribute values, adjacent texts merged, a copy of the node
    for every reference, NULL removes the references, and they return the count. Both
    command lines call them, and Java gets the same pair as `XMQDoc.replaceEntity`.
    `xmqChangePrefix` returns the prefix actually chosen: the requested prefix if it is
    free, otherwise the first free of prefix1, prefix2... (taken means in scope there,
    declared below, or the reserved xml and xmlns). The default namespace cannot get a
    counter, so changing to it fails with XMQ_ERROR_NAMESPACE_PREFIX_ALREADY_TAKEN when
    a default is declared there or below, an attribute uses the namespace, or an element
    in no namespace would come into it; XMQ_ERROR_NAMESPACE_NOT_FOUND when the node has
    no such declaration. Java has it as `XMQElement.changePrefix`, which returns null for
    not found and throws IllegalStateException for the default. `xmqSetupPrintFile` opens
    (truncates), writes and closes the file on each xmqPrint;
    `xmqSetupPrintFileDescriptor` writes to the descriptor and never closes it.
    `xmqParseReader` loses its reader_state parameter, the reader gets
    `reader->reader_state`; Java has `XMQ.parseReader(java.io.Reader, InputSettings)`.
    The file descriptor and print file functions are C only. Owner, 2026-12-03.
