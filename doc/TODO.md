# TODO

Known bugs, limitations and deferred work, each with a minimal repro.

## The implicit root is lost after a comment or a quote

With `--root=NAME` (and the `root` option of libxmq for javascript), the implicit root
element is created only if the first node of the xmq is an element with another name. The
parser checks `element_last == NULL` in `create_node`, and a comment or a quote before
the first element sets it. So a leading comment, eg a license header, turns the implicit
root off for the whole file. If the first element is named NAME, the elements after it
stay at the top level. Xmq with no element at all gets no root. This is the same in C and
in the Java parser:

```sh
printf "a = 1 b = 2\n" | xmq --root=list --xmq - to-xml            # <list><a>1</a><b>2</b></list>
printf "// c\na = 1 b = 2\n" | xmq --root=list --xmq - to-xml      # <!--c--> <a>1</a> <b>2</b>
printf "'x' a = 1 b = 2\n" | xmq --root=list --xmq - to-xml       # x <a>1</a> <b>2</b>
printf "list { x = 1 } b = 2\n" | xmq --root=list --xmq - to-xml  # two root elements
printf "'hello'\n" | xmq --root=list --xmq - to-xml               # hello, no root element
```

In javascript, `parse(xmq, { root })` then throws `XMQDomError`, because a W3C Document
cannot hold text at the top level or two root elements. This affects 36 of the inputs of
`tests/libxmq_js/test_003_parse.mjs` (ROOT_NOT_ENOUGH), mostly files with only quotes or
entities, eg `fuzz_testcases/xmq/004_quote.xmq`. Should comments, pis and a doctype before
the first element stay outside the implicit root, while all other content (quotes,
entities, the later elements) goes inside it? Then C, Java and javascript have to change
together. Also, `xmqj --root=NAME` prints `the global option --root=list is not implemented in
xmqj yet`.

## A duplicate attribute in xmq gives xml that is not well-formed

`printf 'a(x=1 x=2)\n' | xmq --xmq - to-xml` prints `<a x="1" x="2"/>`, an xml parser
rejects it. Java (`xmqj`) does the same. The xmq parser should reject the duplicate
attribute or decide which one is kept. In javascript the W3C DOM keeps only the last one,
`a(x = 2)`. `web/resources/syntactic_sugar.xmq` has one
(`element(value = 123 value = 123)`); it is an expected difference of
`tests/libxmq_js/test_005_print.mjs`.

## Investigate an iterative xmq parser and printer in C

The C xmq parser recurses once per nested body (`parse_xmq_element_internal` in
`src/main/c/parts/xmq_parser.c`, limited by `XMQ_MAX_NESTING_DEPTH`, 10000). The xmq
printer recurses through `print_nodes` and `print_element_with_children`
(`src/main/c/parts/xmq_printer.c`), as does the json printer
(`json_print_element_with_children` in `src/main/c/parts/json.c`). On a normal 8 MB stack
this works for 10000 levels. A smaller stack does not: a thread, an embedded system, or
the wasm build. `build/xmqjs` runs in a worker thread with a 64 MB stack for this reason.
The Java CLI runs in a thread with a 1 GB stack (`Main.java`).

libxmq for javascript has no recursion: the parse of a body is a loop with a counter of
open bodies (`close_body` in `src/main/ecmascript/src/parser.ts`), and `print_nodes` in
`printer.ts` keeps its own stack of the elements being printed. Investigate whether C
(and then Java, they must stay identical) should do the same:

- how much stack C uses per level today, for parse and print: measure with
  `ulimit -s` and 10000 nested `a{`,
- whether the same loops fit the C code without changing the output or the error
  messages (`make test`, `make testcj`),
- whether the wasm build could then use the normal stack and drop the worker thread.

`tests/test_max_depth_parsers.sh` and `tests/libxmq_js/test_004_depth.mjs` test the depth
limit.

## C aligns the = of names with non-ascii characters wrongly

```sh
printf '<r><PSČ>1</PSČ><abcde>2</abcde></r>\n' > a.xml
xmq a.xml to-xmq     # PSČ  = 1 and abcde = 2, the = signs are not aligned
xmqj a.xml to-xmq    # PSČ   = 1, aligned
```

`print_utf8_internal` in `src/main/c/parts/utf8.c` finds the end of a utf8 character with
`while (j < stop && (*j & 0xc0) == 0x80) j++;`. A name is printed with `stop` NULL (a NUL
terminated string), then `j < stop` is false, every byte counts as a character and
`current_indent` grows by the number of bytes. `find_element_key_max_width` counts the
characters, so the padding is too small by the number of extra utf8 bytes. Java and
libxmq for javascript count characters. `tests/libxml2/test/valid/objednavka.xml` shows it,
it is an expected difference of `tests/libxmq_js/test_007_print_dom.mjs`.

## A default namespace is also used by the following siblings

`xmlns=uri` on an element puts the element and its children in the namespace, but the
parser also keeps it for the elements that follow the element. C, Java and javascript
alike: `default_namespace` of the parse state is never reset when the element ends.

```sh
printf 'r { a(xmlns=urn:x) = 1 b = 2 }\n' > ns.xmq
xmq ns.xmq select '//*[namespace-uri()="urn:x"]' to-xml   # selects a and b
xmq ns.xmq to-xml      # <r><a xmlns="urn:x">1</a><b>2</b></r>, b is shown without it
```

The xml that C prints loses the namespace of `b` (it is not declared where `b` is), so the
DOM and its xml disagree. `make fuzz_parse_print` counts these as KNOWN_DEFAULT_NS_LEAK.

## A redeclared namespace prefix changes the declaration of the ancestor

Declaring a prefix again on an inner element changes the declaration where the prefix was
first declared, instead of declaring it on the inner element. C, Java and javascript
alike:

```sh
printf 'r(xmlns:q = urn:q) { a(xmlns:q = urn:other) { q:x } q:y }\n' > ns.xmq
xmq ns.xmq to-xml    # <r xmlns:q="urn:other"><a><q:x/></a><q:y/></r>
```

Expected `<r xmlns:q="urn:q"><a xmlns:q="urn:other"><q:x/></a><q:y/></r>`. Probably the
same cause as the default namespace that is used by the following siblings (above): the
parser keeps the namespaces in its state, not per element.

## xmq select of a string prints an unformatted message

```sh
printf 'r = 1\n' | xmq --xmq - select 'string(/r)'
# (Unknown xpath select result type %d) (log) Unknown xpath select result type 4
```

`cmd_select` in `src/main/c/xmq-cli.c` handles node sets, numbers and booleans (`count(/r)`
gives `'1'`) but not strings, and `error()` (xmqLineVPrintf) does not fill in `%d`. A
string result should print the value, or give a clear error.

## A processing instruction with a compound value is parsed wrongly

`?pi = ( 'a' )` gives the parts of the compound to whatever node was created last, not
to the pi, and the pi gets the value of the next key = value:

```sh
printf "r { &apos; ?pi = ( 'a' ) x = 1 }\n" | xmq --xmq - to-xml
# <r>&apos;<x/><?pi 1?></r>, the 'a' is a child of the entity reference &apos;
```

The same in Java and javascript (Java threw a ClassCastException when it printed such an
entity reference, fixed). The printer writes `?pi = ( ... )` for a pi whose text needs a
compound, so such a pi does not survive print and parse again.

## Printing a comment that ends with a newline is not stable

A comment whose text ends with a newline is printed as `/* text */`, which loses the
newline, and the next print gives another comment:

```sh
printf '/* a\n\n*/\na = 1\n' > c.xmq   # the comment text is "a\n"
xmq --xmq c.xmq to-xmq                  # /* a */
xmq --xmq c.xmq to-xmq | xmq --xmq - to-xmq   # // a
```

Most of the ROUNDTRIP findings of `make fuzz_parse_print` (print, parse and print again
gives another text) are comments with leading or ending whitespace and newlines; the
printer of Java and javascript does the same as C.

## The xml parser differs from libxml2 in entity values

Two differences of the entity values of the internal subset, found when porting the
entity expansion to javascript. libxml2 2.16 (`xmllint`):

```sh
printf '<!DOCTYPE r [<!ENTITY %% p "PP"> <!ENTITY a "x%%p;y">]>\n<r>&a;</r>\n' > pe.xml
xmllint --noent pe.xml        # PEReferences forbidden in internal subset (fatal)
xmq pe.xml expand-entities to-xml    # <r>x%p;y</r>, the reference is kept as text
xmqj pe.xml expand-entities to-xml   # <r>xPPy</r>, the parameter entity is expanded

printf '<!DOCTYPE r [<!ENTITY a "x&#q;y">]>\n<r/>\n' > cr.xml
xmllint cr.xml    # CharRef: invalid decimal value, at the reference
xmq cr.xml to-xml # xmlParseCharRef: invalid decimal value, at the start of the value
```

A parameter entity reference inside a markup declaration of the internal subset is not
allowed (XML 1.0, WFC: PEs in Internal Subset). The C version (`xml_decode_entity_value`
in `src/main/c/parts/xml_parser.c`) keeps it as text, the Java version
(`XmlParser.decode_entity_value`) expands it, libxml2 stops with a fatal error. The
character references of an entity value are checked by libxml2 `xmlParseStringCharRef`
with its own messages and positions. Port `xmlExpandPEsInEntityValue` from libxml2 to C,
then to Java and javascript; `tests/xml_diff/xml_parse_diff.c` should then cover entity
values.

## libxmq for javascript: limitations

- **The doctype is not checked by parse.** C and Java report `doctype could not be
  parsed`, the javascript library takes the doctype text as it is. Since expandEntities
  ports the doctype parser of C (`src/main/ecmascript/src/xmlparser.ts`), parse could
  check it too: then `parse` rejects the xmq that C rejects, and the messages that C
  prints before the error go into the `XMQParseError`.
- **Embedded xml needs a DOMParser.** Embedded xml (`<b>bold</b>`) is parsed with the
  browser's DOMParser, or with the `xmlParser` option. Without one it is an error.
- **Undeclared namespace prefixes.** `p:a` without an `xmlns:p` declaration gives an
  element named `p:a` without a namespace, since a W3C DOM cannot store a namespace
  without a uri.
- **The entity marks are fragile.** Entities are kept as text nodes, and the library
  remembers them. Cloning the nodes, or `normalize()`, loses the marks, and the nodes
  become plain text.
- **The internal subset of a doctype is printed as written.** A W3C DOM has no internal
  subset, the printer takes the declarations from the doctype text that parse read, one
  per line like C, but not normalized like libxml2 does (`<!ENTITY  a   "b">` prints as
  it is, C prints `<!ENTITY a "b">`).
- **A DOM from a browser's html parser differs from the one of C.** Printing a browser page
  gives what `xmq page.html` gives for the same DOM, but the html parsers differ: a browser
  adds `head`, `body` and `tbody`, C adds a doctype (HTML 4.0 Transitional) when there is
  none, lowercases the svg names (`foreignobject`), and gives a boolean attribute its name
  as value (`<input disabled>` is `disabled = disabled` in C, `disabled` from a browser).

## transform drops the entity references of the input

xmq keeps an entity reference of xmq or xml input as a reference (`a = &nbsp;`), but
XPath and XSLT do not see such references: they vanish from the result of a transform,
in element content and inside attribute values, without an error. C and Java behave
the same.

```sh
printf "r { a = &app.x; b = &nbsp; c(t = (&lt; 'x')) }\n" > t.xmq
cat > id.xslq <<'XSL'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(match = '@*|node()') { xsl:copy { xsl:apply-templates(select = '@*|node()') } }
}
XSL
xmq t.xmq transform id.xslq to-xmq --compact
# r{a b c(t=x)}    expected r{a=&app.x; b=&nbsp; c(t=(&lt; 'x'))}
```

In a stylesheet, `count(/r/a/node())` is 0 and `string(/r/b)` is empty. libxslt was not
written for this case: xsltproc parses with `XML_PARSE_NOENT`, so its input never holds
references, only their replacement text. An undeclared reference such as `&app.x;` has
no replacement text at all.

This matters for templates that mark their slots with entities (`&app.calculator.w;`,
filled with `replace-entity`): today the slots must be filled before any transform.

The fix needs a decision on the design. Some options:

- **Markers.** Before the transform, turn every reference into a marker element in
  `https://libxmq.org/xmq/markers` and back afterwards with
  `xmq_replace_transform_markers`; in an attribute value, put a marker text. The
  references survive copying, but the stylesheet sees the marker elements in
  `node()`, `count()` and `string()`.
- **Expand first.** Expand the declared entities and the predefined/html character
  entities before the transform, like xsltproc does. Undeclared references are then
  an error, or are kept as text.
- **Document it.** Keep the behaviour, and add a warning when the input of `transform`
  has references.

## Java api: filling entity references (template slots) is not possible cleanly

Templates mark their slots with entity references (`&app.calculator.w;`, see D22), and
the CLI fills them with `replace-entity`. A Java program that fills them through the
public `org.libxmq` api hits these gaps (checked against `build/xmq-0.1.4.jar`):

1. **Replacing a slot in an attribute turns its other slots into text.** The only
   public way to change an attribute is `XMQAttr.setValue(String)`, which replaces all
   its children with one text node:

   ```java
   XMQDoc d = XMQ.of("a(t = (&app.a; ' and ' &app.b;))");
   XMQAttr t = d.rootElement().attribute("t");
   t.setValue(t.rawValue().replace("&app.a;", "A"));
   // a(t = 'A and &app.b;'), one TEXT child: &app.b; is no longer an entity
   ```

   The CLI gets it right, `xmq two.xmq replace-entity app.a A` gives
   `a(t=('A' ' and '&app.b;))`, because it replaces the reference node with a text node.
2. **No way to create a text node.** `XMQ` creates documents, elements, key values and
   attributes, but no bare text node, so `ref.replaceWith(text)` is not possible (in
   content, or in an attribute, the fix for 1). The workaround is to parse an xmq
   snippet and take its text node.
3. **`XMQAttr.rawValue()` is ambiguous and documented wrongly.** It joins the text
   children and writes references as `&name;` without escaping the text, so the quoted
   text `'&app.b;'` and the reference `&app.b;` give the same string:
   `a(t = ('x&y ' &app.n; ' &amp;'))` gives `x&y &app.n; &amp;`. The interface javadoc
   says "the raw value as found in the file, or null for a parsed attribute"; the
   implementation (`imp/xml/XmlAttr.java`) never returns null and returns the joined
   value. Escape the `&` of text or document the ambiguity, and fix the javadoc.
4. **`XMQAttr.value()` drops entity references silently.** It is `textContent()`, so
   `('Open ' &app.calculator.name;)` gives `"Open "`. The javadoc only says that
   character references contribute their character. Reading `value()`, changing it and
   calling `setValue()` deletes the slot. Document it.
5. **No list of the attributes of an element.** `XMQElement` has `attribute(name)`,
   `attributeByFullName(name)` and `attributeValue(name)`, but no `attributes()`, so a
   generic filler cannot find the slots in attributes it does not know by name.
   `XmlElement.attributes()` exists in the implementation but not on the interface.
6. **No deep copy: inserting a part moves it.** `replaceWith(node)` moves the node, so
   filling two slots with the same part silently empties the first one:

   ```java
   XMQDoc w = XMQ.of("p = part");
   XMQDoc a = XMQ.of("r { s1 = &w; s2 = &w; }");
   for (XMQElement s : a.rootElement().elements()) s.firstChild().replaceWith(w.rootElement());
   // r { s1 s2 { p = part } }, and w is now empty
   ```

   The CLI has a private `copy()` in `src/main/java/org/libxmq/imp/Cli.java` for this.

Suggested additions, with the CLI then using them:

| Addition | Closes |
|---|---|
| `XMQElement.attributes()` returning `List<XMQAttr>` | 5 |
| a text node constructor, eg `XMQ.newText(String)` | 2, and 1 with `replaceWith` |
| `XMQNode.copy()`, a deep copy | 6 |
| `XMQDoc.replaceEntity(String name, XMQNode content)` and `replaceEntity(String name, String text)`, like `replaceEntity` and `copy` in `Cli.java`: content and attributes, adjacent texts merged, the content copied for every reference | 1-6 for the common case |
| javadoc of `value()` and `rawValue()` | 3, 4 |

The C api declares the same thing but does not implement it: `xmqReplaceEntity(doq,
entity, content)` and `xmqReplaceEntityWithNode(doq, entity, idoq, inode)` in
`src/main/c/xmq.h` are documented as "Not implemented yet". The working code is
`replace_entity` in `src/main/c/xmq-cli.c`. Move it into the library behind those two
functions, give Java the same pair (`XMQDoc.replaceEntity`), and let both CLIs call
them, so C and Java stay alike. The TypeScript port keeps entities as marked text nodes
and needs its own version.

## replace-entity NAME --with-file=FILE works in C but not in Java

C accepts both forms of `replace-entity` with a file: the current one,
`replace-entity --with-file NAME FILE`, and the older one,
`replace-entity NAME --with-file=FILE` (the same for `--with-text-file`). Java
(`build/xmqj`) only accepts the current form:

```sh
printf 'html{body{div = &calc;}}\n' > p.xmq
printf 'b = x\n' > w.xmq
xmq  p.xmq replace-entity calc --with-file=w.xmq to-xmq --compact  # html{body{div{b=x}}}
xmqj p.xmq replace-entity calc --with-file=w.xmq to-xmq --compact  # xmq: option "--with-file=w.xmq"
                         # not available for command "replace-entity", rc 1
```

C handles the older form in `xmq-cli.c` ("The old forms --with-file=FILE and
--with-text-file=FILE"), the grammar `library/xmq-utils/xmqcli.ixml` has it as
`withopt`, but `commandOption` in `src/main/java/org/libxmq/imp/Cli.java` only accepts
`with-file` and `with-text-file` without a value. Either add the older form to Java
(load the file like `with_file` 1 and 2 do), or drop it from C and the grammar.
`scripts/generate_java_api_doc.sh` and `scripts/generate_typescript_api_doc.sh` use the
older form, with the C xmq. `make testcj` has no case for it; add one.

## libxmq for javascript: doc.doctype is null with @xmldom/xmldom

`parse` with the DOM of @xmldom/xmldom (0.9.12) gives a document whose `doctype`
property is `null`, although the doctype node is there as a child of the document:

```js
import { DOMImplementation } from "@xmldom/xmldom";
import { parse } from "libxmq";
const doc = parse("!DOCTYPE = a r", { dom: new DOMImplementation() });
doc.doctype;                                                   // null
Array.from(doc.childNodes).find(n => n.nodeType === 10).name;  // "a"
```

The cause is in xmldom: `Document.insertBefore` (and so `appendChild`) sets
`documentElement` but never `doctype`, which is only set by
`createDocument(ns, name, doctype)`. The DOM standard defines `doctype` as the doctype
child, and browsers return it. `print` is not affected, and `expandEntities` already
looks for the doctype among the children (`xmlentities.ts`, "xmldom does not set
doc.doctype"). A program that reads `doc.doctype` misses it.

Two consequences in libxmq:

- **A user program cannot rely on `doc.doctype`.** `tree_to_document` in
  `src/main/ecmascript/src/dom.ts` could create the document with the doctype, eg
  `impl.createDocument(null, rootName, dt)` when the doctype comes first. That needs
  care, since `createDocument` with a name also creates the root element. Another
  option is to report the problem to xmldom.
- **The second-doctype check does not fire with xmldom.** The check
  `doc.doctype !== null` in `tree_to_document` misses the first doctype, so for
  `!DOCTYPE = a !DOCTYPE = b r` xmldom's own error appears ("Only one doctype is
  allowed"), not libxmq's "a W3C Document can only have one doctype". Look for a
  doctype child instead. (The C xmq accepts two doctypes and keeps the last one,
  `!DOCTYPE = b`.)

## The TypeScript grammar: limitations

`library/lang/typescript.ixml` parses the TypeScript of this repository, but not all of
TypeScript:

- **No automatic semicolon insertion (decided, D21).** A statement must end with `;`,
  so `const a = 1` without a semicolon fails. Code formatted without semicolons (eg in
  standard style) is rejected. The restricted productions are not followed: `return⏎x;`
  parses as `return x;`, JavaScript runs `return; x;`.
- **Plain JavaScript** parses when it uses semicolons (the 23 `.js`, `.mjs` and `.cjs`
  files of the repository do), with the limits listed here.
- **Not supported:** the old type assertion `<T>x`, decorators (`@Component class A {}`
  fails), JSX, legacy octal literals (`010`) and unicode escapes in identifiers.
- **The type after `as` and `satisfies` is a single operand:** `x as A | B` parses
  wrongly, as the bitwise or `(x as A) | B`. Write `x as (A | B)`.
- **`a < b > (c)` is always a generic call** `a<b>(c)`, like TypeScript. In an argument
  list, `f(a < b, c > (d))` is ambiguous: it could be two comparisons or one generic call.
- **It accepts more than TypeScript:** `a ?? b || c` without parentheses, any expression
  on the left of an assignment (`f() = 1`), and a nameless class declaration
  (`class { }`) as a statement.
- **Not LL(*):** `relational` uses indirect left recursion to tell `<` from type
  arguments, so `xmqj generate-parser` cannot make a parser of it. Only the ixml engine
  runs it, at about 1 s per 500 lines.

## Windows: what make test_wine_32 and test_wine_64 skip

`make test_wine_32` and `make test_wine_64` run the tests on the windows builds with wine
(configure them with `./configure --host=i686-w64-mingw32` or `--host=x86_64-w64-mingw32`).
Both pass, 708 OK, but these parts are skipped (a `SKIP:` line in the output), since xmq
cannot start other programs on windows: `invoke_shell`, `invoke_cmd` and `run_xmq` in
`src/main/c/xmq-cli.c` only have a posix implementation (fork and exec). They could use
`CreateProcess`, with the output read through a pipe.

- **for-each --shell** prints `Not implemented invoke_shell on windows.` and exits.
  Skipped by `tests/test.sh` for `cmd_003_for_each`, `cmd_004_for_each_dot` and
  `cmd_005_for_each_dotdot`.
  ```sh
  wine xmq.exe -i 'r{t{name=a}}' for-each /r/t --shell='echo ${name}'
  ```
- **An external ixml engine** (`XMQ_IXML_ENGINE`, eg markup-blitz) prints
  `Invoke cmd not implemented on windows.` and exits. `tests/test_ixml_engine.sh` is
  skipped.
  ```sh
  printf 's: "a".' > g.ixml
  XMQ_IXML_ENGINE=markup-blitz wine xmq.exe g.ixml -i a
  ```
- **--traceixml=terminal and --traceixml=br** run xmq again to render the trace, and print
  `xmq: running xmq again is not yet implemented on Windows.` The trace file is still
  written. Skipped in `tests/test_traceixml.sh`.
  ```sh
  printf 's: "a".' > g.ixml
  wine xmq.exe --traceixml=terminal g.ixml -i a
  ```
- **Downloading the library** runs `curl.exe`, which wine does not have, so
  `tests/test_library_refresh.sh` is skipped, see "Windows: download the library without
  curl.exe" below.

Other limitations of the windows builds:

- **Printing deeply nested xmq on 32 bit runs out of memory.** The xmq output is indented 4
  spaces per level, so a document nested 10000 deep (the maximum) is 400-800MB as xmq.
  The 32 bit build prints `libxmq: Out of memory!`. `tests/test_max_depth_parsers.sh`
  checks `to-xmq` with 1000 levels on 32 bit (`XMQ_TEST_32BIT`). The 64 bit build and
  linux manage it, and `to-xml` and `to-json` are fine everywhere.
  ```sh
  python3 -c "print('a{'*10000+'}'*10000)" > deep.xmq
  wine build/i686-w64-mingw32/release/xmq.exe deep.xmq to-xmq > /dev/null
  ```

## Windows: download the library without curl.exe

The grammar library (`xmq ixml:data/csv ...`, `check-library`, the library refresh) is
downloaded by `curl_fetch` in `src/main/c/xmq-cli.c`, which runs
`curl -s --fail [-R] --create-dirs -o "file" "url"` with `system`. On windows this needs
`curl.exe` on the path, which windows 10 (1803) and later has, but older windows and wine
do not. Under wine the download fails, cmd.exe cannot find curl:

```sh
./configure --host=x86_64-w64-mingw32 && make -C build/x86_64-w64-mingw32 release
wine build/x86_64-w64-mingw32/release/xmq.exe check-library
# 'curl -s --fail --create-dirs -o "C:\users\ci\AppData\Local/xmq/library/index.xmq.download"
#  "https://libxmq.org/library/index.xmq"' is not recognized as an internal or external command
# xmq: could not fetch the library index https://libxmq.org/library/index.xmq
```

(A grammar like `ixml:data/csv` can still work under wine, when it is found in a local
library, eg the library of the source tree, without a download.)

So `tests/test_library_refresh.sh` (which serves the library from a local directory with
`XMQ_LIBRARY_URL=file://...`) is skipped in `make test_wine_32` and `make test_wine_64`, and
the library download is never tested on windows.

Fix: on windows, download with the windows api instead of running curl, eg WinHTTP
(`WinHttpOpen`, `WinHttpSendRequest`, `WinHttpReadData`) or `URLDownloadToFileA` (urlmon),
both are implemented by wine. `curl_fetch` must keep what the curl options do:

- `--fail`: an http error (eg 404) is a failure, and no file is written.
- `--create-dirs`: the directories of `local_file` are created.
- `-R` (keep_time): the file gets the modification time of the server, from the
  `Last-Modified` header (`SetFileTime`), the cache refresh compares it.
- `file://` urls must work too, the test uses them, eg by copying the file when the url
  starts with `file://`.

Then remove the skip in `tests/test_library_refresh.sh` and check that it passes with
`make test_wine_64`. The local paths are built with mixed separators
(`C:\users\ci\AppData\Local/xmq/library/index.xmq.download`), which the windows api accepts,
but check it in the test.

## libxmq for javascript: add XMQSelection

C has `XMQSelection` (`xmqSelect`, `xmqSelectionNext`, ... in `src/main/c/xmq.h`) and Java
has `Selection` (`Query.select(xpath)`, an `Iterable<XMQNode>`), to iterate over the nodes
selected by an xpath without a callback. libxmq for javascript (`src/main/ecmascript`)
should get the same, eg `select(node, xpath)` returning an iterable of DOM nodes with
`count` and `at(i)`, so that `for (const book of select(doc, "//book"))` works.

The library has no xpath engine, and the DOM comes from the caller. Browsers and jsdom
have `document.evaluate`, but @xmldom/xmldom (used by the tests in `tests/libxmq_js`) has
no xpath at all. A decision is needed first, how the xpath is evaluated:

1. **Use the xpath of the DOM** (recommended): `document.evaluate` with
   `XPathResult.ORDERED_NODE_SNAPSHOT_TYPE`, or an `evaluate` option for a DOM without it,
   eg the `xpath` npm package with xmldom. Small, and keeps the decision that the library
   has no runtime dependencies (doc/DECISIONS.md). But the result follows the xpath of the
   DOM, not exactly C: namespace nodes, and the text nodes of the entities (a W3C DOM has
   no entity references, see "Entities are text nodes" in doc/DECISIONS.md).
2. **Port the xpath engine** of Java (`src/main/java/org/libxmq/imp/xml/XPath*.java`, about
   5400 lines, ported from libxml2) to typescript, like the parser and printer. Works with
   every DOM and gives the same nodes as C and Java, but it is a large port that needs its
   own differential tests against C.
3. **Depend on the `xpath` npm package** and always use it. Simple and works with every
   DOM, but breaks the decision that the library has no runtime dependencies.

Then follow C and Java: the nodes in document order, an xpath that is not a node set
(eg `count(//book)`) selects no nodes, and a wrong xpath throws (like Java's
`NotFoundException`, eg an `XMQXPathError`). Add a test in `tests/libxmq_js` like
`tests/test_007_selection.c` and `tests/java/SelectionTests.java`.
