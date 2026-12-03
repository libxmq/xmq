# Important changes

Changes that are important to know about, eg a performance problem or a change of
behaviour. Each has a number IC-n, the newest last.

## IC-1 2026-11-25 The xml parser namespace lookup is no longer quadratic in the depth

**Problem:** For every element and every prefixed attribute the xml parser looked up the
namespace of the prefix by walking all the ancestors of the element. Parsing a deeply
nested document was therefore quadratic in the depth: the 50000 deep document in
`test_xml_parser` (`parts/testinternals`) took 9.5 s. It has been like this since the
parser was forked from libxml2 (952f5a08, 2026-11-14), in both C and Java.

**Solution:** The parser only visits the open elements that declare namespaces. The C
parser stores in each open element (`XmlOpen.ns_open`) the nearest enclosing open element
that declares namespaces, the Java parser keeps a stack of them (`ns_open_`). A lookup
(`xml_lookup_ns` in `xml_parser.c`, `lookup_ns` in `XmlParser.java`) checks the element
itself, then that chain from the innermost, then the ancestors below the open elements of
the chunk being parsed (the node that an entity replacement text is parsed into). The
result is exactly the same as before, only faster: `test_xml_parser` takes 0.015 s.

## IC-2 2026-11-25 Freeing and moving the nodes of a dom is no longer recursive

**Problem:** Freeing a dom and moving nodes to another document (which sets the document
of every moved node) walked the tree recursively, in C `xml_node_free_contents` and
`xml_node_set_dom_recursive` in `xml_dom.c`, in Java `XmlNode.setDocRecursive`. A deeply
nested tree overflowed the stack: Fil-C stopped `parts/testinternals` with a stack overflow
when the 50000 deep document of `test_xml_parser` was freed, moving a 1000000 deep tree
crashed the C version and moving a 200000 deep tree threw a `StackOverflowError` in Java.

**Solution:** The walks are iterative and use no call stack per level. Freeing keeps the
nodes still to free in a list linked with `next`, each node first moves its own children,
attributes and notations onto the list, then it is freed. Setting the document keeps the
first nodes of the sibling lists still to visit on a stack on the heap in C, and in an
`ArrayDeque` in Java (a leaf, eg an appended text, takes a fast path). Java now also sets
the document of the notations of a dtd, like C. `test_deep_dom` in `parts/testinternals.c`
and `TestInternals.java` moves and frees such deep trees.

## IC-3 2026-11-26 A forced input type that does not match the content is an error with a message

**Problem:** `xmq --xmq FILE` on a file that looks like xml or json (it starts with `<`,
`{`, `[`...) exited with 1 and printed nothing, also `--xml`, `--html` and `--json` on
content of another type. `xmqParseBufferWithType` set the error code
`XMQ_ERROR_EXPECTED_XMQ` (and the others) but no message. The Java command line
ignored the forced type: it always detected the type, so `xmqj --html` on html that
looks like xml (`<p>a<br>b</p>`) failed in the xml parser where C parses it as html, and
`xmqj --xml` or `--json` on xmq parsed it as xmq.

**Solution:** C sets the message, `xmq: FILE: expected xmq source` (xml, html, json
likewise), and the command line prints it. The rule is unchanged: a forced type must be
the detected one, except html content that is detected as xml. Java has a port of
`xmqDetectContentType` (`Main.detect_content_type`, also the comment skipping before
`<html`) and the forced type selects the parser, so Java gives the same output and
messages as C. `tests/cmd_009_forced_type_mismatch.test`.

## IC-4 2026-12-02 The namespace href of libxml2 is called uri

**Decision:** The uri of a namespace is called `uri`, not `href` as in libxml2, in both
the public api and in the dom forked from libxml2. The public C api already used uri
(`XMQNS.uri`, `NS_HERE(uri)`, `xmqGetNamespaceUri`), the Java api and the dom did not, so
a user saw both words for the same thing.

**What changed:** In Java, `XMQNS.href()` and `setHref()` are `uri()` and `setUri()`, and
`XMQElement.declareNs(prefix, uri)` names its parameter uri; the implementations `XmlNs`
and `XPathNamespaceNode` follow. In C, the field `href` of `struct XmlNs` (libxml2
`xmlNs.href`) is `uri`, `xml_ns_href` and `xml_ns_set_href` are `xml_ns_uri` and
`xml_ns_set_uri`, and the parameters of `xml_ns_declare` and
`xml_node_new_namespace_node` are called uri. In the TypeScript port the namespace
`TNs.href` (tree.ts) and the internal `NsDecl.href` (marks.ts) are `uri`. The Java api
change is incompatible for users of `XMQNS`. The behaviour is unchanged.

**What is kept:** Functions that look up a declaration by its uri keep the libxml2 word,
so they can be found next to their upstream counterpart: `xml_ns_lookup_href`
(`nsLookupHref`) and `xml_xsd10_tree_search_ns_by_href` (`xmlSchemaTreeSearchNsByHref`),
as do comments that quote libxml2 (`node->ns->href`), local variables named href in the
ported xml parsers, `update_namespace_href` of the xmq dom builders (Java, TypeScript),
and the differential harnesses in `tests/xml_diff`, which read the structs of the real
libxml2. Keep this in mind when
diffing a ported function against upstream: `ns->href` there is `ns->uri` here.

## IC-5 2026-12-02 libxmq for javascript is a small library for editors, without a DOM

**Decision:** D23. The library no longer parses xmq into a W3C DOM, prints a DOM, reads
xml or expands entities. It parses xmq into an opaque `XMQDoc` and prints, renders,
tokenizes and converts it to json, for editors that support xmq.

**What changed:** The api is `parse(xmq, {source})`, `print`, `renderHtml`,
`renderHtmlStyle`, `tokenizeHtml`, `tokens` (new: the tokens as data with UTF-16
offsets), `toJson`, `ParseErrorCode`, `parseErrorToString` and `XMQParseError` (new:
`offset`, the UTF-16 index of the error). Removed: the `dom`, `xmlParser` and `root`
options, `XMQDomError`, `xmqToJson`, `tokenize`, `expandEntities`, `entityName`,
`attrParts`, `doctypeText`, the DOM interfaces (`DOMNodeLike`...) and the `trim` option
(xmq is never trimmed). Embedded xml (`<...>` in xmq) is the error
`XMQ_ERROR_EXCLUDED_FROM_BUILD`, "this feature was excluded when xmq was built"; the
tokenizers still color it. The internal tree is JsonML-style arrays (`xmqdoc.ts`), built
from the tree of the parser (`tree.ts`, still the port of Java with its namespace
binding). Removed sources: `dom.ts` (now `parse.ts`), `marks.ts`, `xmlparser.ts`,
`xmlentities.ts` and `xmluri.ts` (the port of the libxml2 entity expansion). The package
has no dependencies, also not in its tests (@xmldom/xmldom is gone from the dev tools).
The api change is incompatible, the package is 0.x.

**What is kept:** The output is byte for byte that of the C xmq, as before: the tests
compare parse errors, print, renderHtml, tokenizeHtml, tokens and toJson with C. The
xml and html files of the suite are now converted to xmq by C first. A prefix is the
part of a name before its last colon, like the C parser (`f:o:o` is the prefix `f:o`).

## IC-6 2026-12-03 libxmq for javascript parses embedded xml again

**Decision:** The owner changed D23: embedded xml (`<...>` in xmq) is supported like C
supports it, so that a page can also take xml.

**What changed:** `parse` parses an embedded fragment like C `parse_xmq_embedded_xml`: as
an xml document with no_cdata and no_blanks, adding its root element. The parser is the
ported xml parser of C (`xmlparser.ts` and `xmluri.ts`, restored from before IC-5, without
the entity expansion), with three additions ported from C: the xml declaration, the
encoding of the declaration (ISO-8859-1 converts, an unknown encoding is an error, C
`xml_parser_prepare_input`) and the NOBLANKS heuristic (C `xml_are_blanks`). A fragment
that is not well formed is `error parsing xml`, as in C. `XMQ_ERROR_EXCLUDED_FROM_BUILD`
is no longer thrown. In the tree a namespace declaration is now marked
(`[name, uri, true]`), since embedded xml can have a plain attribute named `xmlns:` (a
malformed name that C keeps as an attribute). The message of an error on a line longer
than 1023 bytes ends with U+FFFD where C cuts a character, as a UTF-8 reader shows the
bytes of C. The package uses no `TextEncoder`/`TextDecoder` (lib es2020 has no types for
them), `text.ts` has `utf8_encode` and `utf8_decode`.

## IC-7 2026-12-03 Embedded xml keeps the comments and pis before its root element

**Decision:** D24. **Problem:** `parse_xmq_embedded_xml` added only the root element of
a fragment, so `w = 1 <!-- A car. --> <car/>` lost the comment, while `xmq car.xml` keeps
it. Pasted xml in the playground lost its leading comment. **Solution:** C, Java
(`XMQParseIntoDOM.do_embedded_xml`) and javascript (`parse.ts`) add the comments and
processing instructions before the root element to the parent, before the element, and
they become the last node like an xmq comment. The xml declaration and the doctype are
still dropped. `tests/format_067_embedded_xml_comments.test`.

## IC-8 2026-12-03 A token and a color for embedded xml

**Decision:** D25. **Problem:** the tokenizer had no token for an embedded xml fragment,
so `tokenize` lost its text (the html coloring dropped it). **Solution:**
`parse_xmq_embedded_xml` calls the new callback `embedded_xml` (in `LIST_OF_XMQ_TOKENS`,
`do_embedded_xml` does nothing since the fragment is already added). The new color `XML`
is index 13, before `FG` and `BG` (now 14 and 15), `XMQ_COLOR_XML` comes last in the
public `XMQColorName`. Java (`XMQParseIntoTokens`, `XMQParseIntoColoredTokens`,
`XMQTheme`) and javascript (`tokens.ts`, `colortokens.ts`, `theme.ts`) the same.
