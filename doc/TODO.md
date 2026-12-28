# TODO

Known bugs, limitations and deferred work, each with a minimal repro.

## :sign and :verify do not work on Windows

`:sign` and `:verify` run `openssl` with fork and execvp, the Windows build prints "xmq: sign is
not yet implemented on Windows." (C, `cli_sign_temp` and `cli_sign_run` in
`src/main/c/xmq-cli.c`); the Java version works everywhere, it uses ProcessBuilder.

```sh
xmq doc.xmq :sign //part --key=key.pem :to-xml
```

## The offsets of an ixml xmq:error element

An `xmq:error` from `%error` recovery (D97) does not say where in the source it is, and
with a grammar that drops text, eg `tests/grammars/c_costs.ixml` (whitespace), the offset cannot
be computed from the output. Only the trace has it (`from`/`to` of the chosen `|%error`
nodes), and the trace is about 10 MB for a 6 line file.

```sh
printf 'int y = 2 +;\n' > e.c
xmq tests/grammars/c_costs.ixml e.c        # five xmq:error: int y = 2 +, without positions
```

Add the range as attributes of `xmq:error`, eg `start` and `end` (0 based, end exclusive), in
C and Java. To decide (a DECISIONS entry next to D97): characters (what the engine counts) or
bytes or UTF-16 units, line and column too, and whether errors separated only by text that
the grammar skips (eg `ws`) should merge. Every expected output with `xmq:error` changes.

## xmqLineDoc ends with a newline

The doc of `xmqLineDoc` says "a compact single line xmq string, without any newlines",
but the result ends with the final newline of the printer:

```c
XMQDoc *doc = NULL;
XMQLineConfig *lc = NULL;
if (xmqOf("a { b = 1 }", &doc) == XMQ_OK && xmqNewLineConfig(&lc) == XMQ_OK)
    s = xmqLineDoc(lc, doc);   // "a{b=1}\n"
```

Either drop the final newline (`xmqSetFinalNewline(settings, false)` in xmqLineDoc) or
change the doc. `tests/libxmq_wasm/test_002_wrapper.mjs` expects the newline for now.

## The implicit root is lost after a comment or a quote

With `--root=NAME`, the implicit root
element is created only if the first node of the xmq is an element with another name. The
parser checks `element_last == NULL` in `create_node`, and a comment or a quote before
the first element sets it. So a leading comment, eg a license header, turns the implicit
root off for the whole file. If the first element is named NAME, the elements after it
stay at the top level. Xmq with no element at all gets no root. This is the same in C and
in the Java parser:

```sh
printf "a = 1 b = 2\n" | xmq --root=list --xmq - :to-xml            # <list><a>1</a><b>2</b></list>
printf "// c\na = 1 b = 2\n" | xmq --root=list --xmq - :to-xml      # <!--c--> <a>1</a> <b>2</b>
printf "'x' a = 1 b = 2\n" | xmq --root=list --xmq - :to-xml       # x <a>1</a> <b>2</b>
printf "list { x = 1 } b = 2\n" | xmq --root=list --xmq - :to-xml  # two root elements
printf "'hello'\n" | xmq --root=list --xmq - :to-xml               # hello, no root element
```

Should comments, pis and a doctype before
the first element stay outside the implicit root, while all other content (quotes,
entities, the later elements) goes inside it? Then C and Java have to change together. Also, `xmqj --root=NAME` prints `the global option --root=list is not implemented in
xmqj yet`.

## A duplicate attribute in xmq gives xml that is not well-formed

`printf 'a(x=1 x=2)\n' | xmq --xmq - :to-xml` prints `<a x="1" x="2"/>`, an xml parser
rejects it. Java (`xmqj`) does the same. The xmq parser should reject the duplicate
attribute or decide which one is kept. libxmq-lite keeps both like C, and
`toJson` keeps the last one. `web/resources/syntactic_sugar.xmq` has one
(`element(value = 123 value = 123)`).

## Investigate an iterative xmq parser and printer in C

The C xmq parser recurses once per nested body (`parse_xmq_element_internal` in
`src/main/c/parts/xmq_parser.c`, limited by `XMQ_MAX_NESTING_DEPTH`, 10000). The xmq
printer recurses through `print_nodes` and `print_element_with_children`
(`src/main/c/parts/xmq_printer.c`), as does the json printer
(`json_print_element_with_children` in `src/main/c/parts/json.c`). On a normal 8 MB stack
this works for 10000 levels. A smaller stack does not: a thread, an embedded system, or
the wasm build. `build/xmqjs` runs in a worker thread with a 64 MB stack for this reason.
The Java CLI runs in a thread with a 1 GB stack (`Main.java`).

libxmq-lite has no recursion: the parse of a body is a loop with a counter of
open bodies (`close_body` in `src/main/libxmq_lite/src/parser.ts`), and `print_nodes` in
`printer.ts` keeps its own stack of the elements being printed. Investigate whether C
(and then Java, they must stay identical) should do the same:

- how much stack C uses per level today, for parse and print: measure with
  `ulimit -s` and 10000 nested `a{`,
- whether the same loops fit the C code without changing the output or the error
  messages (`make test`, `make testcj`),
- whether the wasm build could then use the normal stack and drop the worker thread.

`tests/test_max_depth_parsers.sh` and `tests/libxmq_lite/test_004_depth.mjs` test the depth
limit.

## A default namespace is also used by the following siblings

`xmlns=uri` on an element puts the element and its children in the namespace, but the
parser also keeps it for the elements that follow the element. C, Java and javascript
alike: `default_namespace` of the parse state is never reset when the element ends.

```sh
printf 'r { a(xmlns=urn:x) = 1 b = 2 }\n' > ns.xmq
xmq ns.xmq :select '//*[namespace-uri()="urn:x"]' :to-xml   # selects a and b
xmq ns.xmq :to-xml      # <r><a xmlns="urn:x">1</a><b>2</b></r>, b is shown without it
```

The xml that C prints loses the namespace of `b` (it is not declared where `b` is), so the
DOM and its xml disagree. `make fuzz_parse_print` counts these as KNOWN_DEFAULT_NS_LEAK.

## A redeclared namespace prefix changes the declaration of the ancestor

Declaring a prefix again on an inner element changes the declaration where the prefix was
first declared, instead of declaring it on the inner element. C, Java and javascript
alike:

```sh
printf 'r(xmlns:q = urn:q) { a(xmlns:q = urn:other) { q:x } q:y }\n' > ns.xmq
xmq ns.xmq :to-xml    # <r xmlns:q="urn:other"><a><q:x/></a><q:y/></r>
```

Expected `<r xmlns:q="urn:q"><a xmlns:q="urn:other"><q:x/></a><q:y/></r>`. Probably the
same cause as the default namespace that is used by the following siblings (above): the
parser keeps the namespaces in its state, not per element.

## A processing instruction with a compound value is parsed wrongly

`?pi = ( 'a' )` gives the parts of the compound to whatever node was created last, not
to the pi, and the pi gets the value of the next key = value:

```sh
printf "r { &apos; ?pi = ( 'a' ) x = 1 }\n" | xmq --xmq - :to-xml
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
xmq --xmq c.xmq :to-xmq                  # /* a */
xmq --xmq c.xmq :to-xmq | xmq --xmq - :to-xmq   # // a
```

Most of the ROUNDTRIP findings of `make fuzz_parse_print` (print, parse and print again
gives another text) are comments with leading or ending whitespace and newlines; the
printer of Java and javascript does the same as C.

## A whitespace value with a tab prints as invalid xmq

A value of only spaces and a tab, eg the attribute value `" \t"`, is printed as the quote
of the spaces and the character entity `&#9;` without the parentheses of a compound. In
an attribute the result cannot be parsed. As an element value it parses, but the `&#9;`
becomes a node of its own after the element:

```sh
printf "a(bb=('  ' &#9;))\n" | xmq --xmq - :to-xmq        # a(bb = '  '\n  &#9;)  attributes are not closed
printf "a = ('  ' &#9;)\n" | xmq --xmq - :to-xmq          # a = '  '\n&#9;     the tab is outside of a
printf '<a bb=" &#9;"/>' | xmq --trim=none - :to-xmq --compact   # a(bb=' '&#9;)
printf '<a>\t\t</a>' | xmq --trim=none -                       # a = &#9;\n&#9;     one tab is outside of a
```

The printer of Java and javascript does the same. `tests/libxmq_lite/test_006_print_fuzz.mjs`
counts the xmq that C prints for its random xml and cannot read back (this bug and the
names below) as C_INVALID_XMQ (54 of its 108000 cases).

## Names that xmq prints but cannot read back

xml allows names that start with a non-ascii letter, and the html parser accepts almost
any attribute name. The xmq printer writes such names as they are, but the xmq parser
only accepts a name that starts with an ascii letter or `_` (rule r1 of `doc/xmq.tex`),
so the printed xmq cannot be read again:

```sh
printf '<r><\xc3\xa4>1</\xc3\xa4></r>' | xmq - :to-xmq                    # r { ä = 1 }
printf '<r><\xc3\xa4>1</\xc3\xa4></r>' | xmq - :to-xmq | xmq --xmq - :to-xml  # error: unexpected character "ä"
printf '<p><img gentus?.?></p>' | xmq --html - :to-xmq                  # ... img(gentus?.?)
```

The same happens for an element with an empty prefix (`<:/>` in
`tests/libxml2/test/namespaces/err_2.xml` prints as `:`). Should r1 allow the non-ascii
letters of xml names, or should the printer refuse or escape such names? The printer of
Java and javascript prints the same. `tests/libxmq_lite/test_008_json.mjs` counts the xml and
html files that hit this or the tab bug above as C_INVALID_XMQ (14 files).

## The xml parser differs from libxml2 in entity values

Two differences of the entity values of the internal subset. libxml2 2.16 (`xmllint`):

```sh
printf '<!DOCTYPE r [<!ENTITY %% p "PP"> <!ENTITY a "x%%p;y">]>\n<r>&a;</r>\n' > pe.xml
xmllint --noent pe.xml        # PEReferences forbidden in internal subset (fatal)
xmq pe.xml :expand-entities :to-xml    # <r>x%p;y</r>, the reference is kept as text
xmqj pe.xml :expand-entities :to-xml   # <r>xPPy</r>, the parameter entity is expanded

printf '<!DOCTYPE r [<!ENTITY a "x&#q;y">]>\n<r/>\n' > cr.xml
xmllint cr.xml    # CharRef: invalid decimal value, at the reference
xmq cr.xml :to-xml # xmlParseCharRef: invalid decimal value, at the start of the value
```

A parameter entity reference inside a markup declaration of the internal subset is not
allowed (XML 1.0, WFC: PEs in Internal Subset). The C version (`xml_decode_entity_value`
in `src/main/c/parts/xml_parser.c`) keeps it as text, the Java version
(`XmlParser.decode_entity_value`) expands it, libxml2 stops with a fatal error. The
character references of an entity value are checked by libxml2 `xmlParseStringCharRef`
with its own messages and positions. Port `xmlExpandPEsInEntityValue` from libxml2 to C,
then to Java; `tests/xml_diff/xml_parse_diff.c` should then cover entity
values.

## libxmq-lite: the doctype is not checked

C and Java parse the doctype with the xml parser and report `doctype could not be
parsed`; libxmq-lite takes the doctype text as it is, so `parse` accepts xmq
that C rejects, and prints the declarations of the internal subset as they were written,
one per line like C, but not normalized like libxml2 does:

```sh
printf '!DOCTYPE = "r [<!garbage"\nr\n' | xmq --xmq - :to-xmq   # doctype could not be parsed
printf '!DOCTYPE = "r [<!ENTITY  a   \x27b\x27>]"\nr\n' | xmq --xmq - :to-xmq   # <!ENTITY a "b">
```

javascript prints `!DOCTYPE = r` for the first (the broken internal subset is dropped) and
`<!ENTITY  a   'b'>` for the second. `tests/fuzz_parse_print` counts the first as
JS_DOCTYPE_NOT_CHECKED, and `tests/libxmq_lite/print_expected_differences.txt` lists
`rec_att_default.xml` for the second. Since embedded xml is supported, the library has
the xml parser of C (`src/main/libxmq_lite/src/xmlparser.ts`) with its doctype parser, so
`parse` could check the doctype like Java's `XMQParseIntoDOM`: parse
`<!DOCTYPE text><foo></foo>`, print the messages of the xml parser and throw
`XMQ_ERROR_BAD_DOCTYPE`. The messages that C prints to stderr would have to go somewhere
(the `XMQParseError`, or a warning callback). The normalized form of the declarations
needs the printing of the dtd of C as well.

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
xmq t.xmq :transform id.xslq :to-xmq --compact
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
  `https://libxmq.org/ns` and back afterwards with
  `xmq_replace_transform_markers`; in an attribute value, put a marker text. The
  references survive copying, but the stylesheet sees the marker elements in
  `node()`, `count()` and `string()`.
- **Expand first.** Expand the declared entities and the predefined/html character
  entities before the transform, like xsltproc does. Undeclared references are then
  an error, or are kept as text.
- **Document it.** Keep the behaviour, and add a warning when the input of `transform`
  has references.

## Java api: filling entity references (template slots) is not possible cleanly

Templates mark their slots with entity references (`&app.calculator.w;`, see D65), and
the CLI fills them with `replace-entity`. A Java program that fills them through the
public `org.libxmq` api hits these gaps (checked against `build/xmq-0.1.4.jar`):

The common case is now covered by `XMQDoc.replaceEntity(name, String)` and
`replaceEntity(name, XMQNode)` (like `xmqReplaceEntity` and `xmqReplaceEntityWithNode` in
C, which both command lines use): content and attributes, adjacent texts merged, a copy
for every reference. The gaps below remain for a program that edits slots itself.

1. **Replacing a slot in an attribute turns its other slots into text.** The only
   public way to change an attribute is `XMQAttr.setValue(String)`, which replaces all
   its children with one text node:

   ```java
   XMQDoc d = XMQ.of("a(t = (&app.a; ' and ' &app.b;))");
   XMQAttr t = d.rootElement().attribute("t");
   t.setValue(t.rawValue().replace("&app.a;", "A"));
   // a(t = 'A and &app.b;'), one TEXT child: &app.b; is no longer an entity
   ```

   The CLI gets it right, `xmq two.xmq :replace-entity app.a A` gives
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

   `replaceEntity` copies internally, but there is no public deep copy.

Suggested additions:

| Addition | Closes |
|---|---|
| `XMQElement.attributes()` returning `List<XMQAttr>` | 5 |
| a text node constructor, eg `XMQ.newText(String)` | 2, and 1 with `replaceWith` |
| `XMQNode.copy()`, a deep copy | 6 |
| javadoc of `value()` and `rawValue()` | 3, 4 |

## :replace-entity NAME --with-file=FILE works in C but not in Java

C accepts both forms of `replace-entity` with a file: the current one,
`:replace-entity --with-file NAME FILE`, and the older one,
`:replace-entity NAME --with-file=FILE` (the same for `--with-text-file`). Java
(`build/xmqj`) only accepts the current form:

```sh
printf 'html{body{div = &calc;}}\n' > p.xmq
printf 'b = x\n' > w.xmq
xmq  p.xmq :replace-entity calc --with-file=w.xmq :to-xmq --compact  # html{body{div{b=x}}}
xmqj p.xmq :replace-entity calc --with-file=w.xmq :to-xmq --compact  # xmq: option "--with-file=w.xmq"
                         # not available for command "replace-entity", rc 1
```

C handles the older form in `xmq-cli.c` ("The old forms --with-file=FILE and
--with-text-file=FILE"), the grammar `src/main/internal_library/xmqcli.ixml` has it as
`withopt`, but `commandOption` in `src/main/java/org/libxmq/imp/Cli.java` only accepts
`with-file` and `with-text-file` without a value. Either add the older form to Java
(load the file like `with_file` 1 and 2 do), or drop it from C and the grammar.
`scripts/generate_java_api_doc.sh` and `scripts/generate_typescript_api_doc.sh` use the
older form, with the C xmq. `make testcj` has no case for it; add one.

## :replace-entity --with-file inserts only the first node of the file

The entity is replaced with the first top level node of the file and the rest is lost.
A transform with `xsl:output(method=html doctype-system=...)` writes a doctype first, so
only the doctype is inserted:

```sh
printf 'r { &E; }\n' > page.xmq
printf '!DOCTYPE = html\ndiv = x\n' > frag.xmq
xmq page.xmq :replace-entity E --with-file=frag.xmq    # r { !DOCTYPE = html }, no div
```

Insert all the nodes (or all but a doctype). `scripts/build_web.sh` works around it for
the FAQ page with `:select /div`.

## Two doctypes: C keeps the last one, Java and javascript keep both

```sh
printf '!DOCTYPE = a\nx = 1\n!DOCTYPE = b\nr\n' > dd.xmq
xmq --xmq dd.xmq :to-xmq     # x = 1 !DOCTYPE = b r
xmqj --xmq dd.xmq :to-xmq    # !DOCTYPE = a x = 1 !DOCTYPE = b r
```

libxmq-lite prints the same as Java. An xml document has at most one doctype,
before the root element. Should a second doctype (or a doctype after an element) be a
syntax error, as the xml rules suggest, or should C, Java and javascript keep the last
one? `make testcj` has no case for it.

## The TypeScript grammar: limitations

`library/lang/typescript.ixml` parses the TypeScript of this repository, but not all of
TypeScript:

- **No automatic semicolon insertion (decided, D64).** A statement must end with `;`,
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
  arguments, so `xmqj :generate-parser` cannot make a parser of it. Only the ixml engine
  runs it, at about 1 s per 500 lines.

## The C++ grammar: limitations

`library/lang/c++.ixml` (with the cleanup `c++.xslq`) parses the programs in
`library/lang/test-c++` and the `g++ -std=c++20 -E` output (GCC 14, libstdc++) of
`<cstddef>`, `<initializer_list>`, `<new>`, `<cstdint>`, `<cstring>`, `<cstdlib>`,
`<limits>`, `<type_traits>`, `<compare>`, `<utility>`, `<array>`, `<vector>` and `<string>`,
without ambiguity. Not done yet:

- **Slow on large inputs:** `<vector>` (26k lines) takes 100 s and `<string>` (32k lines)
  120 s, the time grows faster than the size (`<utility>`, 6.7k lines, 21 s). Try
  `echo '#include <string>' | g++ -std=c++20 -E -x c++ - > s.ii; time xmq :ixml:lang/c++ s.ii`.
- **Other headers are not tested,** eg `<map>`, `<memory>`, `<iostream>`, `<algorithm>`.
- **Literals:** raw strings work only without a delimiter, `R"(...)"` but not
  `R"x(...)x"`, since the end must repeat the delimiter. User defined literals work for
  strings and chars (`"abc"sv`) but not for numbers (`10ms`, `1.5_km`), where the suffix
  clashes with `10ul`. Hex floats (`0x1p3`) and digraphs are not supported.
- **Guesses where the type of a name decides** (C++ knows it, the grammar does not):
  `T(x);` in a block is a call (C++: the declaration of x if T is a type),
  `Point q(r);` declares a function (right if r is a type), `int x(int(y));` gives the
  parameter the abstract type `int(y)` (C++: a parameter y of type int),
  `Foo<N>` takes N as a type, `(T)(x)` is a cast, `a<b>>c` is `a < (b >> c)`,
  a template argument that can be a type is a type, so `F<bool(T::value)>` is a function
  type (C++: a cast, since the dependent name T::value is not a type without typename),
  and `f(T...)` is a pack expansion rather than C varargs without a comma.
- **c++-hilit:** a raw string with a delimiter, `R"x(...)x"`, becomes the macro `R` and a
  string, which goes wrong when the raw string contains a quote. Lower case type names
  (`std::string`) are names, since the grammar cannot know they are types.
- **c-hilit does not accept line markers** of the preprocessor output, eg `# 0 "foo.c"`
  (`xmq :ixml:lang/c-hilit` on any `gcc -E` output fails at 1:3); c++-hilit accepts them.
- **Modules and coroutine details:** `import`/`module` declarations, `export` and
  `co_await` in all places are not parsed, nor `template` lambdas with a requires clause.

## The highlighting grammars: limitations

The lang/*-hilit grammars find tokens, they are not exact parsers of their language.

- **xmq-hilit** takes the prefix `xsl` to be the xslt namespace (:render-html looks at the
  namespace the prefix is bound to) and knows quotes of at most 9 quote chars.
- **xml-hilit** does not match the start and end tags, so it accepts xml that is not well
  formed. In an html document xmlns is still marked nsdecl.
- **Large inputs are slow** with the C ixml engine: xml-hilit takes 2.6 s and 280 MB for the
  first 160 KB of `tests/libxslt/tests/general/bug-166.xml`, which has 2183 distinct
  characters. See the entry on the distinct characters.
- **Broken text:** the grammars accept any text, an unterminated string, char, comment or
  quote is an error token to the end of its line or of the input, and ixml-hilit makes a
  part that is not a rule an error up to the next dot, so `a = 'b` swallows the next rule:

```sh
printf "foo = 'ab\nc = d.\n" > g.ixml; xmq :ixml:lang/ixml-hilit g.ixml
```

- **A reserved word at the very end of the input** is ambiguous in c-, c++-, java- and
  typescript-hilit, eg `int` without a newline after it: `!reserved` needs a character after
  the word, so at the end it is both a primitive and a name.
- **ixml-hilit** has two dynamic decisions (`xmqj :analyze`), from the nested comments.

## The colored editor of the site: open points

Every text field of the site is an editor of `web/resources/editor.js`. `make
test_interactive_web` checks them in headless Firefox (tests/web/test_editor.mjs and
test_fields.mjs). Not checked:
- Chrome and Safari.
- The arrow keys, the focus outline, and the caret placed at the end on focus, since headless
  Firefox fires no focus events.

Other open points:
- Detection: xmqDetectContentType takes yaml for xmq, so yaml with the select on detect is colored
  as xmq.
- Speed: a grammar of 9 KB takes about 140 ms to color in Firefox, so it is colored after a pause
  in the typing.

## An ixml grammar string accepts overlong utf8

`decode_utf8` (text.c), which the ixml grammar parser uses for strings, accepts overlong sequences,
so `s: "\301\201".` is read as `s: "A".`, while the xmq parser rejects `C1 81` as invalid UTF-8.
The grammar parser rejects only the overlong NUL `C0 80` and code points beyond U+10FFFF. Repro:
`printf 's: "\301\201".' > g.ixml; xmq g.ixml -i A` prints `s = A`.

## A grammar in xml form loses =< and =*

The xml form made with `library/core/ixmlnotcost.ixml` has the attributes `cost` and `ambiguity` on
the rule, but the reader of the xml form (`ixml.c`) ignores them, so the parse is ambiguous:

```
echo 's = r. r =* a | b. a = "x". b = "x".' > g.ixml; printf x > x.txt
xmq :ixml:core/ixmlnotcost g.ixml :to-xml > g.xml
xmq g.ixml x.txt; xmq --ixml=g.xml x.txt
```

## Fuzz the ixml grammar parser longer

`make run_fuzz_clang_ixml` (grammars) ran clean for 15 minutes (1.4 million runs) and
`make run_fuzz_clang_ixmlparse` (grammar and content) for 9 minutes (100 000 runs, the content parse
is slow). Longer runs, and the combined `make run_fuzz_clang`, are still to do.

## Speed up %error recovery

The recovery pass (`--ixml-recover`, `XMQ_FLAG_IXML_TRY_TO_RECOVER`) parses again with
`%error` matching any run of characters, each skipped character at a cost. Its time and
memory grow about with the cube of the input, so one error in a small input is already too
slow, eg to highlight a grammar on every keystroke in the playground. Each doubling below
takes about 8 times longer (0.01 s, 0.09 s, 0.63 s, 5.6 s and 610 MB):

```sh
cat > r.ixml <<'X'
s = rule*.
rule = name, -' '*, '=', -' '*, (string | name)++(',', -' '*), '.', -#a* | %error, '.', -#a*.
-name = ['a'-'z']+.
string = "'", ~["'"]*, "'", -' '*.
X
for n in 10 20 40 80; do
  python3 -c "n=$n; print(\"a = 'b'.\n\"*n + \"c = 'd.\n\" + \"a = 'b'.\n\"*n, end='')" > r.txt
  /usr/bin/time -f "%es %MKB" xmq --ixml-recover r.ixml r.txt > /dev/null
done
```

Ideas: let %error start only where the normal parse failed (the furthest position it
reached) and bound how far it may skip, or recover in the Earley sets as error-correcting
parsers do, instead of a second full parse with an any-length %error everywhere. Until then
the lang/*-hilit grammars do not use %error.

## The markdown grammar: limitations

`library/lang/markdown.ixml` parses a subset of CommonMark into html elements, any input
is accepted (the FAQ page of the web site is made with it). What CommonMark decides by the
order of its algorithm, the grammar decides with structure and costs, see its header. Not
supported, mostly because a grammar cannot match delimiters of any length or measure
indentation from a list marker:

- **Code spans of two or more backticks** (CommonMark closes a run of n backticks only at
  a run of exactly n): ``` `` a ` b `` ``` gives the literal backticks. Spans over two
  lines give literal backticks too.
- **Fences closed by a longer fence only:** in a ```` fenced block an inner ``` line
  closes the block.
- **Emphasis by delimiter runs:** `***x***` gives `*<strong>x</strong>*` (CommonMark
  `<em><strong>x</strong></em>`), `a*b*c` has no emphasis, `_x_` is text.
- **Nested lists and blocks in items and quotes:** `- a` followed by `  - b` gives two
  lists, `> > x` gives a quote with the text `> x`.
- **Also not:** loose lists (a blank line ends a list), the start number of an ordered
  list, `~~~` fences, link titles, reference links, tables, html, entity references and
  hard line breaks.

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
  wine xmq.exe -i 'r{t{name=a}}' :for-each /r/t --shell='echo ${name}'
  ```
- **An external ixml engine** (`XMQ_IXML_ENGINE`, eg markup-blitz) prints
  `Invoke cmd not implemented on windows.` and exits. `tests/test_ixml_engine.sh` is
  skipped.
  ```sh
  printf 's: "a".' > g.ixml
  XMQ_IXML_ENGINE=markup-blitz wine xmq.exe g.ixml -i a
  ```
- **--traceixml=terminal and --traceixml=br** run xmq again to render the trace, and :print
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
  wine build/i686-w64-mingw32/release/xmq.exe deep.xmq :to-xmq > /dev/null
  ```

## Windows: download the library without curl.exe

The grammar library (`xmq :ixml:data/csv ...`, `check-library`, the library refresh) is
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

## :render-html: an unclosed tag and inconsistent classes

A multi-line quote whose last line is only indentation gets an unclosed tag, so every class
after it is wrong in a browser (C and Java):

    printf "r {\n    '\n\n\n    '\n}\n" > q.xmq
    xmq q.xmq :render-html --nostyle   # ...<xmqEKV>    <xmqEKV>'</xmqEKV></pre>

Also the entity `&_;` is printed as a quote (xmqQ), and the quotes of a compound attribute
value are xmqQ or xmqAKV, see `fuzz_testcases/xmq/015_attr_value_quotes.xmq`.
`tests/xmq_hilit_expected.txt` lists the files where this shows.

## :parse --select --unwrap refuses a recovered parse

With `--ixml-recover` a parse that recovered with `%error` gets `ixml:state=recovered` on its
root, and `--unwrap` refuses a root with attributes, so the block is kept as plain text:

    printf '```xmq\na { b = 1\n```\n' > u.md
    xmq :ixml:lang/markdown u.md :parse --ixml=ixml:lang/xmq-hilit --ixml-recover \
        --select="//code[@class='language-xmq']" --replace-content --unwrap --on-error=keep
    # xmq: :parse --select kept code: --unwrap would lose the attributes of the generated root

Decide whether --unwrap drops the ixml: attributes of the root (C and Java). Until then the
FAQ build (scripts/build_web.sh) does not use --ixml-recover.

## Controlled ambiguity (=*) in the LL(*) parsers

The analyzer and the generated C and Java parsers refuse a grammar with a `=*` rule (D120), so `lang/c.ixml` can only
be parsed with the Earley engine:

```sh
xmqj :generate-parser --java library/lang/c.ixml --class=C   # the rule unary_expression is a controlled ambiguity (=*) ...
xmqj :analyze library/lang/c.ixml                            # the same
```

With `=*` replaced by `=` the grammar is LL(*) (57 run-time decisions), and the generated parser takes the first
reading of `T *p;` (a declaration), where `xmq library/lang/c.ixml` keeps both in `block_item(xmq:ambiguous)`.

Only the decision of a `=*` rule needs new work, the other decisions and grammars without `=*` stay as they are:
- `IXMLGrammar.refuseControlledAmbiguity` goes; the decision of a `=*` rule is always predicted at run time.
- A prediction that returns the set of alternatives instead of one: the exact LL simulation advances all
  configurations one position at a time, so alternatives whose configurations become equal (except the predicted
  alternative) have returned from the rule at the same position and are all kept. If groups with different ends
  survive, it is an ordinary ambiguity and the first group wins (D122). The same code in `IXMLRuntime` (Java),
  `IXMLRuntimeC` (C) and `IXMLLookahead` (the interpreter).
- The generated C and Java code of a `=*` rule: the element with `xmq:ambiguous`, then for each predicted alternative
  reset the position and the return stack and parse it into its alternative element (`xmq:alternative`, `xmq:hidden`
  on the top node of a hidden one, `xmq:_` with `xmq:position` for an unnamed one), all ending at the same position.
- Check the trees against the Earley engine and markup-blitz on the `lang/c` tests and C sources.

An ordinary ambiguity outside `=*` stays resolved by cost and then the first alternative, without
`ixml:state="ambiguous"`, since LL(*) never follows the reading it drops.

## xmqj: the verdict for an ambiguous grammar can change from run to run

`:analyze` and `:generate-parser` sometimes accept an ambiguous grammar that they normally refuse, here in about one run
of twelve:

```sh
echo "s = 'a', s, s |  | ." > g.ixml
for i in $(seq 1 30); do xmqj :analyze g.ixml | grep -o 'supported="[a-z]*"'; done | sort | uniq -c
```

`IXMLLookahead.resolve` throws for the first conflict it finds in a `HashMap` whose keys hash by object identity. When that
is an `ambiguous` one the grammar is refused, when it is a `context-limit` one the rule is predicted at run time.

## The ixml engine is quadratic in the number of distinct characters

Parsing with the ixml engine (yaep) takes time and memory that grow with the square of the
number of distinct characters in the input, even for a one-line grammar. 4000 different
CJK characters take 23 s and 1.3 GB, while 8000 characters of the same two characters take
0.04 s. A grammar generated with `xmqj :generate-parser --c` is fast on the same input. Two
QT3 tests (re00284, re00984, 21000 and 36000 characters) do not finish with
library/lang/xpath31.ixml in 300 s.

```sh
printf "s = \"'\", ~[\"'\"]*, \"'\"." > s.ixml
python3 -c "print(\"'\" + ''.join(chr(0x4e00+i) for i in range(4000)) + \"'\", end='')" > in.txt
time xmq s.ixml in.txt > /dev/null                         # 23 s, 1.3 GB
```

## The first parse of a generated parser is slow when the grammar needs runtime prediction

A parser generated from java.ixml needs 40 to 60 ms to parse `int y = (x);` the first time in a process, and 0.02 ms the
second time. The decisions that the generator cannot settle are predicted at runtime (`p_adaptive` in the C parser,
`IXMLRuntime.java` for Java) and the states are cached, but the cache is empty in every new process. So a small Java file
takes 100 to 250 ms as a command, more than with the Earley engine of `xmq`.

The time is not spent on long lookahead or deep nesting: `((((((((5))))))))` and 32 levels take about as long as `(x)`, and
the most expensive decisions look at one or two characters. It is spent on the first closures (`p_closure`), that visit
everything that can start or follow an expression. json and csv have no such decisions and are fast at once. markup-blitz
does this work when it makes its tables, about 350 ms for java.ixml.

Either make the first closures cheaper, or let the generator compute the common states and write them into the parser.

```sh
build/xmqj :generate-parser --c library/lang/java.ixml --prefix=p > java.c
cat > first.c <<'END'
#define XMQ_PARSER_NO_MAIN
#include "java.c"
#include <time.h>
int main(void)
{
    const char *s = "class A { int y = (x); }\n";
    for (int i = 0; i < 3; i++)
    {
        XMQDoc *doc = NULL;
        p_Error e;
        (void)!xmqNewDoc(&doc);
        clock_t t = clock();
        bool ok = p_parse(doc, s, s + strlen(s), &e);
        printf("parse %d ok=%d %.3f ms\n", i + 1, ok, (clock() - t) * 1000.0 / CLOCKS_PER_SEC);
        xmqFreeDoc(doc);
    }
}
END
cc -O2 -Isrc/main/c -o first first.c build/default/release/libxmq.a -lm && ./first
```

## xmqj: parse ixml only with the Earley parser

`xmqj` analyzes the grammar as LL(*) and interprets it (`IXMLAnalyzer`), while `xmq` always uses its Earley engine. The
analysis runs for every command and takes about 10 s for java.ixml, and `xmqj` refuses a grammar that is not LL(*), eg an
ambiguous one. Use the Earley parser (`imp/ixml/earley`) for all ixml parsing in `xmqj` and in the api (`IXML.java`, which
now uses it only when the grammar is not LL(*)), and drop the analyze step there. `:analyze` and `:generate-parser` still
need the analysis.

```sh
time xmqj src/main/java/org/libxmq/XMQAttr.java --ixml=library/lang/java.ixml :to-xml > /dev/null   # 11 s
time xmq  src/main/java/org/libxmq/XMQAttr.java --ixml=library/lang/java.ixml :to-xml > /dev/null   # 0.02 s
```

The Java Earley parser first needs:

- **The not operator.** `EarleyParser.removeForbiddenByNots` is not implemented, so a `!` is ignored:
  `s = 'a', !'b', ['a'-'z'].` accepts `ab`, which `xmq` rejects.
- **Speed.** A repetition takes more than quadratic time: `s = c*. -c = ['a'-'z'].` takes 2 s for 1000 characters and
  12 s for 2000, and XMQAttr.java (2.4 KB) takes 29 s after the grammar is read. The time is in `EarleyParser.complete`.

Then compare the trees and the error messages with `xmq` on the ixml tests (`make testcj` has only xml, html, xslt and xsd).
When it is done the entry below about the LL(*) interpreter can be removed.

## xmqj: the LL(*) interpreter is quadratic in the length of a repetition

A repetition becomes a right-recursive rule (`tail = x, tail | ()`), so every repeated item
leaves a frame on the interpreter's stack. For every item `IXMLAnalyzer.enter` walks the
whole stack (is it inside an attribute?) and `text` walks it down to the nearest element.
`XmlNode.addChild` also merges each character into the previous text with a string copy.
A quoted string of 20000 chars takes 2.1 s, 40000 chars 8.1 s, and with a json grammar
100000 chars take 49 s (C: 0.2 s).

```sh
printf 's = -\x27"\x27, c*, -\x27"\x27.\n-c = ~[\x27"\x27].\n' > g.ixml
python3 -c "print('\"'+'a'*40000+'\"', end='')" > s.txt
time build/xmqj g.ixml s.txt :to-xml > /dev/null
```

## Keep the types of an XPath 3.1 result in the DOM

`select3` (XPath 3.1) puts its result into the DOM, where every value becomes
untyped text: `xs:integer` 3 and `xs:string` "3" give the same text node, and the date
in `xs:date('2020-01-01')` loses its type. Maps and arrays become the json mapping of
xmq (D90), which keeps only json's string, number, boolean and null, and keys become
strings; function items have no DOM form at all, so they are an error in the result:

```
xmq foo.xml :select3 "(3, '3', xs:date('2020-01-01'))"      # 3 3 2020-01-01
xmq foo.xml :select3 "map{1:'a','1':'b'}" :to-json           # {"1":"a","1":"b"}
xmq foo.xml :select3 "abs#1"                                # xmq: select3 cannot put a function in the result
```

Consider an option, eg `--add-types`, that wraps each item of the result sequence in
an element of a libxmq namespace that tells the kind of item (atomic value, element,
attribute, text, comment, pi, document, map with its entries, array with its members,
function) and gives an atomic value its type in an `xsi:type` attribute, eg
`atomic-value(xsi:type = xs:date) = 2020-01-01`. Map keys keep their type, so the keys 1
and '1' stay apart.

## select3: an array member or map value that is a sequence

In XPath 3.1 every array member and map value is a sequence. `select3` turns an array into
`_(A)` with one `_` per member, and a member that is a sequence of several items into a
nested array, so a sequence and an array give the same DOM and the same json:

```
xmq -z :select3 '[("a"), ("b", "c")]' :to-xmq    # _(A){_=a _(A){_=b _=c}}
xmq -z :select3 '["a", ["b", "c"]]' :to-xmq      # _(A){_=a _(A){_=b _=c}}
xmq -z :select3 '["a", ()]' :to-xmq              # _(A){_=a _=null}
```

The idea is to wrap a member in an anonymous element `_`, eg `_(A){ _{_=a} _{_=b _=c} }`,
and the same for map values. To decide: wrap every member, which changes `:to-json` of
every array (`_{_=a}` is how the json object `{"":"a"}` reads, so `["a","b","c"]` becomes
`[{"":"a"},{"":"b"},{"":"c"}]`), or only a member that is not exactly one item
(`_(A){_=a _{_=b _=c}}`, plain arrays stay as json). For reference, Saxon-HE serializes
`[("a"), ("b", "c")]` as `a b c` with the xml method, `["a",("b","c")]` with the adaptive
method and fails with SERE0023 with the json method.

## A surrogate pair in a json string gives invalid UTF-8 in C

`eat_json_quote` in `parts/json.c` encodes each `\uXXXX` on its own, so a pair becomes two encoded surrogates. The Java
version gives the right character.

```sh
printf '%s' '{"a":"\ud83d\ude00"}' > x.json
xmq x.json --json :to-xml | iconv -f utf-8 -t utf-8     # invalid, expected <_><a>😀</a></_>
```

## A json document that is a negative number is rejected

`printf '%s' '-1' | xmq --json - :to-xml` gives `expected json source`, in C and Java, while `1` and `[-1]` work. The
detection of json content does not accept a leading `-`.

## The json key _ is printed as ""

The json reader turns the key `_` into an element `_`, which the json printer takes for
an anonymous object or value, so the key comes back empty (in C and Java):

```
echo '{"_":1}' | xmq - :to-json
{"":1}
```

A fix would read the key `_` as `_(_=_)`, which the printer already writes as `"_"`.

## The syntax errors of select3 name grammar rules

A syntax error of `select3` (XPST0003) comes straight from the parser generated by
`xmqj :generate-parser --c` from library/lang/xpath31.ixml (`IXMLGenerateC`, the same
text in `IXMLGenerateJava`). The position and the `^` are right, but the message names
the grammar rule where the prediction failed instead of what was expected:

```
xmq -i 'r' :select3 'let $x := 1 return $x +'
XPath error : XPST0003 no alternative of UnaryExpr matches, found end of input
xmq -i 'r' :select3 '//x ]'
XPath error : XPST0003 expected EOF in input, found ']'
```

A better message, eg `expected an expression after +, found end of input`, mostly depends
on the generated parsers: collect the set of tokens that were possible at the furthest
position (not the last rule tried), and let a grammar give a rule a readable name. Improve the generators first, then the
`select3` message; Saxon's messages for the same inputs are a reference.

## The UCA collation of select3 has no tailorings

The UCA collation uses the DUCET of UCA 15.1, so every language collates like the root:
`lang` is accepted (fallback=yes) but changes nothing, and with fallback=no any language
other than en, und or root is FOCH0002. In Swedish å, ä and ö sort after z:

```
xmq -i r :select3 "sort(('ö', 'z', 'a'), 'http://www.w3.org/2013/collation/UCA?lang=sv')" :to-text
a ö z
```

A fix would apply the CLDR tailorings (common/collation/*.xml) of the wanted languages on
top of the table, and could use the CLDR root (allkeys_CLDR.txt), which ICU and Saxon use,
instead of the DUCET.

## The formatting functions of select3 know only English

`xml_xpath31_format` implements format-number, format-integer, format-date, format-time
and format-dateTime for English only. Another language falls back to English, with the
prefix `[Language: en]` on a date; the calendars are AD, CE and ISO, another known one
falls back to AD with `[Calendar: AD]`; the place argument is ignored, so a timezone has
no name (`[ZN]` writes `+01:00`); and format-integer has the numbering sequences of the
digit families, A a I i W w Ww, Α α and the symbols in `xp3_fmt_sequences`, eg ① ⑴ ⒈ ❶ ㈠, others fall back to 1:

```
xmq -i 'r' :select3 'format-date(xs:date("2002-12-31"), "[MNn]", "de", (), ())'
'[Language: en]December'
```

The QT3 runner skips the 26 cases that need German, French or Italian, the
olson-timezone feature or the Chinese numbering that starts with 一.

## fn:normalize-unicode of select3 has no FULLY-NORMALIZED

`fn:normalize-unicode` supports NFC, NFD, NFKC and NFKD (Unicode 15.1); FULLY-NORMALIZED
is the error FOCH0003, which F&O 3.1 allows. The same holds for the serialization parameter
`normalization-form` (SESU0011). Two QT3 cases of fn-normalize-unicode are skipped for it.

```
xmq -i 'r' :select3 'normalize-unicode("x", "FULLY-NORMALIZED")'
XPath error : FOCH0003 the normalization form FULLY-NORMALIZED is not supported, only NFC, NFD, NFKC and NFKD
```

## fn:parse-json of select3 ignores the option liberal

`parse-json`, `json-doc` and `json-to-xml` are strict also with `liberal` true(), which
F&O allows:

```
xmq -i 'r' :select3 'parse-json("[1,]", map{"liberal":true()})'
XPath error : FOJS0001 fn:parse-json: expected a JSON value at offset 3
```

## The documents of select3 are only local files, without collections or external entities

`doc`, `json-doc`, `unparsed-text` and `collection` read the resources, documents and
collections of `Xp3Settings` (D84, D85) or a local file given as a relative path (from the
static base URI, the current directory on the command line) or a `file:` URI. Any other
URI, eg http, is FODC0002 (FOUT1170 for the texts), and the command line has no
collections, so `collection()` is FODC0002:

```
xmq -i 'r' :select3 'doc("http://example.org/x.xml")'
XPath error : FODC0002 the document "http://example.org/x.xml" cannot be read, only local files can be read
xmq -i 'r' :select3 'collection()'
XPath error : FODC0002 there is no default collection
```

The xml parser does not read external entities, so `parse-xml` of a text that refers to
one leaves it out (QT3 parse-xml-010). An xml:id attribute keeps its whitespace instead of
being normalized as XDM 3.1 asks (QT3 fn-doc-37):

```
xmq -i 'r' :select3 "parse-xml('<a xml:id=\"  x \"/>')/a/@xml:id = 'x'"
'false'
```

## Rename xml_regexp to show that it belongs to the XSD validation

`src/main/c/parts/xml_regexp.c` (and `imp/xml/XmlRegexp.java`) is the port of the libxml2
regular expression automaton. Only the XSD validation (`xml_xsd10_*`) uses it, through
the automata and exec api for content models and for the pattern facet. New code that
needs regular expressions should use `xml_xpath31_regex` instead, the backtracking matcher
of select3, which follows XSD 1.1 and F&O 3.1 more closely: see
`tests/regex/expected_differences.txt` for the libxml2 behaviour the old engine keeps.

The shared name invites new users, so rename the part to an XSD one, for example
`xml_xsd10_regexp` with the functions `xml_xsd10_regexp_*` and `xml_xsd10_automata_*`,
and the Java class `Xsd10Regexp` in the `xsd10` package. The rename touches the xsd10
parts, `scripts/build_xmq_from_parts.sh`, the include list of `src/main/c/xmq.c`,
`tests/xml_diff/xml_regexp_diff.c` and `tests/xml_diff/run.sh`, and `dist/xmq.c`.

## select3 has no namespace axis and is not schema aware

The namespace axis is not implemented (1 QT3 case). Documents are untyped, so
`element-with-id` finds nothing and `data()` of an element with element-only content is
not FOTY0012 (6 cases):

```
xmq -i '<r xmlns:p="urn:p"/>' :select3 'count(/r/namespace::*)'
xmq: select3 does not implement the namespace axis yet
```

## The blocks of the select3 regular expressions are those of Unicode 4.0.1

`xml_xpath31_regex` takes the categories (`\p{Lu}`, `\d`, `\w`) from the Unicode tables
of text.c, which the ixml engine uses too, but the blocks (`\p{IsGreek}`) from
`xml_unicode`, the tables that libxml2 generated from Unicode 4.0.1. Blocks added after
4.0.1 are unknown names, which is FORX0002:

```
xmq -i 'r' :select3 'matches(codepoints-to-string(128512), "\p{IsEmoticons}")'
XPath error : FORX0002 invalid regular expression "\p{IsEmoticons}": unknown block IsEmoticons at offset 15
```

One QT3 case (fn-replace-58 in tests/qt3/known_failures.txt). The XSD validation must
keep the libxml2 blocks (its differential test compares with libxml2), so a fix generates
the blocks of Blocks.txt for xml_xpath31_regex only, next to the categories of text.c
(`make generate_categories`).

## select3 keeps every intermediate value until the evaluation ends

The evaluator of `select3` allocates from an arena that is freed when the expression is done,
so the memory grows with the work, not with the live values: a fold over 4 million integers
needs about 2 GB (some 490 bytes a step). When the memory runs out the error is XPDY0130,
found by the select3 fuzzer (`make run_fuzz_clang_select3`) with its 2 GB limit:

```
xmq -i 'r' :select3 'fold-left(1 to 9717544, 0, function($a, $b) { $a + 1 })'
XPath error : XPDY0130 out of memory
```

A fix would free the values of a finished iteration (eg a region per call of a function
item), or limit the memory of an evaluation with a clear error instead of waiting for malloc.

## The regular expressions of select3 give up after 50 million steps

`xml_xpath31_regex` is a backtracking matcher. An expression with nested loops over the
same characters can take exponential time, so a search stops after `XP3_RE_MAX_STEPS`
(50000000) steps with the error XPDY0130:

```
xmq -i 'r' :select3 'matches(string-join((1 to 30) ! "a"), "^(a*)*b$")'
XPath error : XPDY0130 the regular expression needs more than 50000000 steps of backtracking
```

The answer is false. A fix could memoize (instruction, position) pairs for
expressions without back references, which bounds the work by the program size times
the string length.

## The command line: the later parts of doc/NEW_CLI_GRAMMAR.md

The colon commands, the registry `src/main/internal_library/xmqcommands.xmq`, `:parse`,
`:commands`, `:complete` and the help made from the registry are done (D99-D101). These
parts of the design are not started, each needs its own plan:

- **Named documents, the rest:** `:parse --as=NAME`, `:use NAME` and `xmq:NAME` as the
  stylesheet, package, include/import href, doc() and document() are done (D139). Not done:
  `--doc=NAME` on a command, `xmq:NAME` as the grammar of a later parse (`--ixml=xmq:g`), and
  `:load --alias=NAME`, which stores the alias but does not use it.
- **Named documents, limits:** a relative href inside a named stylesheet cannot be resolved,
  its base uri is `xmq:NAME`. When a name is used, the other documents of doc() in XSLT 3.0
  are read by the command line loader (xmqParseFileWithType, any format) instead of the strict
  xml parser of XPath. Repro: `xmq :parse a.xml --as=a :parse in.xml :transform t.xslt` where
  t.xslt (3.0) reads `doc('b.xmq')`: it succeeds, without `--as` it is FODC0002.
- **:inject:** insert a named document into the current one at an XPath.
- **Embedded parse:** `:parse --ixml=house.ixml --select=//house [--replace|--replace-content]`
  parses the text of every selected element and splices the result into the document.
- **:xquery:** needs an XQuery engine; only XPath 3.1 (`:select3`) exists.
- **Several outputs:** only one to/render/tokenize and one output command are allowed,
  `xmq a.xml :to-json :save-to a.json :to-xml :save-to a.xml` is an error.
- **Completion of values:** `xmq :complete` completes commands and options, not library
  names after `:xsl:` or `ixml:`, nor the values of `--trim=` and `--type=`.

## Reading clines fails with "no warning, no error"

clines can be printed but not read: `xmq_parse_buffer_clines` only appends the input as
a text node to the document, and the parse then fails with a message that says nothing:

```sh
printf '/alfa/beta="hoppsan"\n' > c.txt
xmq :parse --clines c.txt :to-xml   # xmq: c.txt: no warning, no error
```

Either implement the reading (the inverse of the clines printer) or refuse `--clines` and
`XMQ_CONTENT_CLINES` as input with a clear message.

## Pretty json lacks the space after the colon of a text with attributes

The text of an element that also has attributes is printed as `"|":"d"`, the other members
get `": "`:

```sh
printf 'a { b(c=1) = d }' > j.xmq
xmq j.xmq :to-json --pretty   # ... "_c": "1", "|":"d" ...
```

## The expected symbols after a not operator are missing in C

When a not operator stops the parse, the symbols after it are not listed as expected. Java lists them:

```sh
printf 's = "a", !"y", "b".' > g.ixml; printf ay > i.txt
xmq g.ixml i.txt    # no expected line
xmqj g.ixml i.txt   # expected s: 'b'
```

The item after the not operator is never added to the state set (`blocked_by_not` in `yaep.c`).

## A limit on the number of nodes generated by an ixml parse

A grammar with loops, `=*` or equal costs can have so many valid trees that the output explodes. The parse tree
is small since it shares its nodes (618 nodes for `xxxx` below, built in 0.3 s), but every shared node is copied
into the dom each time it is used (`generate_dom_from_yaep_node` in `xmq.c`):

```sh
printf 's =< "x" | b.\na =* b* | a, s, a.\nb = b | | "x", a+.' > g.ixml
printf xxx > i.txt;  xmq g.ixml i.txt :to-xml | wc -c    # 45 MB in 0.7 s
printf xxxx > i.txt; xmq g.ixml i.txt :to-xml | wc -c    # more than 4 GB of memory, stopped after 20 s
```

Add a default limit on the number of generated nodes, that stops with a dynamic error which names the limit and how
to raise it, like the limit of 10000 nested elements. It must be possible to override, also to no limit, with an
option on the command line and a setting in the C api. Count the nodes of the parse tree too (`yaep_tree.c`), since
a loop with many rules can also make that large. The default must be well above real use: a 7.5 MB C source
(`dist/xmq.c` preprocessed) with `c.ixml` gives tens of millions of tree nodes. A limit relative to the
length of the input, with a minimum, may fit better than a fixed number. Do the same in the Java Earley parser.

The fuzzer found such a case in the tree itself: xml-hilit with `-text = ~['<'; '&']+, !~['<'; '&']*.` (a not operator
repeated with `*`, a loop over the empty input) and 1.8 KB of xml used 66 GB in `build_tree` before it was stopped.

## The xmq parser does not record line numbers

Nodes from xml and html have the line they came from, nodes from xmq have 0. Errors of xslt, xslq and xsd files
written in xmq therefore name the file but not the line, and `xmqGetLine` gives 0:

```sh
printf 'xsl:stylesheet(version=1.0 xmlns:xsl=http://www.w3.org/1999/XSL/Transform)\n{\n  xsl:foo\n}' > a.xslq
printf '<a/>' > a.xml
xmq a.xml :transform a.xslq    # compilation error: file a.xslq element foo, an .xslt file has line 3
```

The line is stored in the node: `int line` in `xml_dom.c`, 0 is unknown. The xml parser sets it with
`xml_node_set_line` when it makes a node (`xml_parser.c`), and the html parser for its elements. The xslt 1.0 engine,
the XSLT 3.0 compiler and the xsd validator read it with `xml_node_line` for their messages.

The xmq parser knows the line (`state->line`) where it makes the nodes (`create_node`, `create_quote`... in `xmq.c`)
but never stores it. Call `xml_node_set_line` there, and do the same in Java (`line_` in `XmlNode`). The expected
messages of some tests may change.

An element from xml has the line where its start tag ends, like in libxml2, not where it begins. Attributes have no
line of their own and no node has a column, so an error in an attribute is reported at the line of its element.

## XSLT 3.0 stylesheets with external entities

The xml parser never loads external entities, so an included part is missing in the stylesheet. The cases
`use-when-0136` and `include-0101` of the W3C suite need it:

```xml
<!DOCTYPE xsl:stylesheet [ <!ENTITY child SYSTEM "child.ent"> ]>
```

## XSLT 3.0: what is missing in the core

The stylesheets of version 2.0 and later (`src/main/c/parts/xml_xslt30_*.c`) have these limitations. The cases of the
W3C suite are in `tests/xslt30/known_failures.txt`.

- Instructions and functions that are not written give "not implemented": `unparsed-entity-uri()` and the namespace
  axis.
- `xsl:use-package` takes the highest version that matches among the packages given (`--package`, or
  `XMQXsltSettings.packages`); nothing else is searched. The W3C cases that ask for the lowest version are skipped.
- `document('b.xml#id')` with a fragment identifier is the error FODC0005, it should give the element with the id. The
  cases `docbook-003` and `docbook-004` of the W3C suite need it.
- `xsl:number` has only English words, and the sequences of `fn:format-integer`. With a predicate, a function or a
  variable in `count` or `from` it counts all nodes before the node every time, which is quadratic for a long list.
- A module of version 1.0 that is imported by a 3.0 stylesheet is the error XTDE0160 when it is used.
- A local variable is evaluated at once, also when nothing uses it, so an error in it is always reported.
- A function that is converted to a type such as `function(xs:integer) as xs:integer` is not wrapped, so a wrong argument
  is not an error: `for $f as function(xs:integer) as item() in ...` then `$f('a')`.
- `generate-id()` and the order of nodes count the nodes before a node, which is linear in its position.
- The type of a map with values such as `element(a)` or `map(xs:string, xs:integer)` is tested by a look at every
  entry, every time. A variable or an accumulator that is declared `as="map(xs:string, element())"` and grows by one
  entry at a time takes time with the square of its size, 200000 entries more than a minute. `node()`, `map(*)`,
  `array(*)` and the atomic types are fast.
- Streaming (`streamable="yes"`) works on a document in memory. `xsl:fork` runs its parts one after the other.
- `xsl:merge-key` and `xsl:sort` do not know the order of a language (`lang="sv"`), only that of the collation.
- The nodes of temporary trees are freed when the transform ends, not before.
- `xmqj` refuses stylesheets of version 2.0 and later. `tests/test_cj.sh` skips them.
- `fn:transform` in `:transform` or the C API cannot find a package by `package-name`: the packages of
  `--package` and `XMQXsltSettings.packages` are only kept during the compile. In `:select3` there are no packages
  at all. Repro, with `p.xslq` a package named `urn:p`:
  `xmq in.xml :transform --package=p.xslq t.xslq` where `t.xslq` calls `transform(map{'package-name':'urn:p'})`,
  which is FOXT0002 "there is no package urn:p".
- `fn:transform` ignores the options `cache`, `vendor-options` and `requested-properties`. Without `base-output-uri`
  the keys of the secondary results are the `href` of `xsl:result-document` as written, eg `side.xml`.

## The generated Java parsers have no nesting limit

The generated C parsers stop with "the input nests too deeply" when more than PREFIX_MAX_DEPTH (20000) rules are
being parsed, since each rule is a function. The parsers of `xmqj :generate-parser --java` have no such limit, so a
deeply nested input, eg 5000 `(` with a grammar of expressions, throws a StackOverflowError. Add the same counter.
