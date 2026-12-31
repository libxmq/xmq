# TODO

Known bugs, limitations and deferred work, each with a minimal repro.

## :sign and :verify do not work on Windows

`:sign` and `:verify` run `openssl` with fork and execvp, the Windows build prints "xmq: sign is
not yet implemented on Windows." (C, `cli_sign_temp` and `cli_sign_run` in
`src/main/c/xmq-cli.c`); the Java version works everywhere, it uses ProcessBuilder.

```sh
xmq doc.xmq :sign //part --key=key.pem :to-xml
```

## Safe by default: --permit-reading-files=DIR:DIR and --permit-writing-files=DIR:DIR, --permit-env-var=FOO,BAR

A stylesheet or an XPath 3.1 expression can read any file that the user can read, and put it in the output, and a stylesheet can
write files. `xmq` and `xmqj` should not permit that unless the command line says so, since a stylesheet can come from someone else:

```sh
echo '<s>hello</s>' > secret.xml; echo '<a/>' > in.xml
cat > t.xslq <<'E'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(match = /) { r { xsl:value-of(select = "document('secret.xml')") } }
}
E
xmq in.xml :transform t.xslq :to-xml                            # <r>hello</r>, also with version = 3.0
xmq in.xml :select3 "unparsed-text('secret.xml')" :to-text      # <s>hello</s>
cat > w.xslq <<'E'
xsl:stylesheet(version = 3.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(match = /) { r xsl:result-document(href = ../outside.xml) { w } }
}
E
xmq in.xml :transform w.xslq :to-xml                            # writes ../outside.xml
```

Add two options for files, each with a list of directories separated by `:`. A file in one of them, or below it, is permitted:

```sh
xmq --permit-reading-files=.:/usr/share/xml --permit-writing-files=out in.xml :transform t.xslq :to-xml
```

- `--permit-reading-files=`: all reading by a stylesheet, an XPath 3.1 expression (`:select3`, `:delete3`, `:replace3`, `:for-each3`) or
  a schema: `document()`, `doc()`, `collection()`, `unparsed-text()`, `json-doc()`, `xsl:source-document`, `xsl:merge-source`,
  `fn:transform`..., and also `xsl:include`, `xsl:import`, `xs:include` and `xs:import`.
- `--permit-writing-files=`: `xsl:result-document` (3.0) and `xsl:document` (1.1). `--output-dir=DIR` permits writing in DIR and below
  it too.

The separator is `;` on Windows, as in `PATH`, since `C:\dir` has a `:`.

Without the options nothing of this works, with one exception: `xsl:include` and `xsl:import` can read the files in the same directory
as the stylesheet named on the command line, and `xs:include` and `xs:import` those in the same directory as the schema, but not
those in the directories below it. `document()` and the other functions cannot read there. A stylesheet or schema from stdin has no
such directory. The error names the file and the option.

Files named on the command line (the input, the stylesheet, the schema, `--package=`, `NAME@=FILE`, `:save-to`) and the named
documents (`xmq:NAME`) are always permitted.

Environment variables can hold secrets, and `xmq in.xml :select3 "environment-variable('HOME')" :to-text` prints one today. A third
option, `--permit-env-var=FOO,BAR`, names those that `environment-variable()` can read, in stylesheets and XPath 3.1 expressions.
Without it there are none: `environment-variable()` gives the empty sequence, as for a variable that is not set, with a warning that
names the option, and `available-environment-variables()` gives only the permitted ones. What `xmq` itself reads, eg `TZ`, is not
affected.

The path must be compared after `..` and symbolic links are resolved, else `out/../../x` or a link leads out of the directory. For a
new file that is the path of its directory, before missing directories are made. `/a/b` does not permit `/a/bc`.

The check must be in the engines, C and Java, since `unparsed-text()` and `json-doc()` open the file themselves and not through
the loader. The public apis need the same settings, also with nothing permitted by default. This changes how existing commands work, so
the help, the man page, the tutorials and the tests that read or write files must be updated.

## - for stdin in every place that takes a file

`-` means stdin for the input, and by convention (POSIX, guideline 13) for any file argument, as in `diff a.txt -` and `grep -f -`.
`xmq` accepts it for a stylesheet and a schema, `xmqj` does not:

```sh
xmq  in.xml :transform - :to-xml < t.xslt    # the result
xmqj in.xml :transform - :to-xml < t.xslt    # xmq: -: No such file or directory
xmq  in.xml :validate - :to-xml < s.xsd      # the same difference
```

Neither accepts it for these, which look for a file named `-` (`--ixml=-` in `xmq` says "For ixml you can specify: g.ixml ..."):

```sh
xmq in.xml :transform --package=- t.xslt :to-xml < p.xslt
xmq in.xml :select3 'string($d)' d@=- :to-text < d.xml
xmq --ixml=- i.txt :to-xml < g.ixml
```

Stdin can only be read once. `xmq - :transform - < t.xslt` says "Could not read stdin errno=9", it should be an error that says that `-`
is used twice. A file that is named `-` is written `./-`.

What is read from `-` or `/dev/stdin` has no directory of its own, which matters for `--permit-reading-files` (see above).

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

## An ambiguous repetition of rules with costs takes exponential time and memory

When two alternatives of a left recursive rule match the same character and both rules have a cost, the time and memory
double for every character. Without the costs the same parse takes no measurable time. 14 characters take 0.9 s and 78 MB,
18 take 16 s and 1.3 GB, 20 do not finish in 25 s:

```sh
printf "s = b.\nb = b, p | b, q | .\np =< 'x'.\nq =< 'x'." > g.ixml
printf 'xxxxxxxxxxxxxxxxxx' > x.txt
time xmq g.ixml x.txt
```

One rule with a cost is enough when the grammar is ambiguous in another way: `s = x*. x = c+. c =< ~[].` needs more
than 12 GB for 41 characters.

Found by `make run_fuzz_clang_ixmlparse`, which also finds slow parses with changed copies of the grammars of
library/lang/*-hilit.ixml, whose cause is not known. No crash or invalid memory access was found.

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
  checks the indented `to-xmq` with 1000 levels only. The 64 bit build and linux manage
  10000, and `to-xmq --compact`, `to-xml` and `to-json` are fine everywhere.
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

## Controlled ambiguity (=*) in the LL(*) parsers

The analyzer and the generated C and Java parsers refuse a grammar with a `=*` rule (D120), so `lang/c.ixml` can only
be parsed with the ixml engines of `xmq` and `xmqj`:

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
  survive, it is an ordinary ambiguity and the first group wins (D122). The same code in `IXMLRuntime` (Java)
  and `IXMLRuntimeC` (C).
- The generated C and Java code of a `=*` rule: the element with `xmq:ambiguous`, then for each predicted alternative
  reset the position and the return stack and parse it into its alternative element (`xmq:alternative`, `xmq:hidden`
  on the top node of a hidden one, `xmq:_` with `xmq:position` for an unnamed one), all ending at the same position.
- Check the trees against `xmq` and markup-blitz on the `lang/c` tests and C sources.

An ordinary ambiguity outside `=*` stays resolved by cost and then the first alternative, without
`ixml:state="ambiguous"`, since LL(*) never follows the reading it drops.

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

## xmq: the column of an ixml error is one too small after the first line

`find_line_col` in `src/main/c/parts/text.c` starts a new line at column 0, but the first line at column 1.

```sh
printf "s = 'a', #a, 'b'." > g.ixml; printf 'a\nx' > i.txt
xmq g.ixml i.txt     # ixml:2:0: syntax error
xmqj g.ixml i.txt    # ixml:2:1: syntax error, the x is the first character of line 2
```

## xmq and xmqj exit differently with --ixml-fail-silent

```sh
printf "s = 'a'." > g.ixml
xmq --ixml-fail-silent --ixml=g.ixml -i x; echo $?     # 0
xmqj --ixml-fail-silent --ixml=g.ixml -i x; echo $?    # 1, as without the option
```

## A public api for XPath 3.1 in C and Java

XPath 3.1 can only be used through the commands `:select3`, `:delete3`, `:replace3` and `:for-each3`. The public apis have only
XPath 1.0: `xmqSelect` and the getters (`xmqGetString`...) in `xmq.h`, `Query.select` and the getters in Java. In C (Java throws `BadXPathException` for the same):

```
xmqSelect(doc, "for $x in //a return $x", &sel)   # XMQ_ERROR_XPATH, XPath error : Invalid expression
xmqSelect(doc, "sort(//a)", &sel)                 # XMQ_ERROR_XPATH, XPath error : Unregistered function: sort
```

The evaluators exist but are internal: `xp3_evaluate` in `parts/xml_xpath31.h` (the command line includes that header) and
`XPath31Query` in `org.libxmq.imp.xml.xpath31`. Add the same public api to both, C first (D166, D167):

- `xmqSelect3(doc, xpath, xp, &seq)` and `xmqSelect3Rel`, with an optional `XMQXPath3` that holds the parameters, the namespaces, the
  default element namespace, the default collation, the base uri and the permissions, and keeps the compiled expressions.
- An `XMQSequence` of items with a kind, a type, a node or a value, the document that `:select3` gives, and the code of an error, eg XPTY0004.
- In Java `Query.select3(xpath, XPath3)`, `Sequence`, and `code()` in `BadXPathException`.
- With `XMQ_NO_XPATH31` the functions give `XMQ_ERROR_EXCLUDED_FROM_BUILD`.

## A public api for transforms in Java, and additions to that in C

Java can only transform with the command `:transform`, C has `xmqCompileXslt` and `xmqTransform` for XSLT 1.0 and 3.0. Add a public class `Xslt`
with the same functions, for both versions (D167): settings with a loader, messages, results and packages, parameters, the output directory, `transform` and
`save`. In C add `xmqSetXsltParamDoc` (a document as a parameter, which also `NAME@=FILE` needs with a 3.0 stylesheet), `xmqSetXsltStart` (the
initial template or mode, only 3.0) and `xmqXsltErrorCode`.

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

## select3 cannot serialize with the normalization form fully-normalized

`fn:normalize-unicode` has FULLY-NORMALIZED, but the serialization parameter `normalization-form` does not (SESU0011).
A text that starts with a composing character should be the error SERE0012 there.

```
xmq -i 'r' :select3 'serialize("x", map{"method":"text","normalization-form":"fully-normalized"})'
```

## The math functions of XPath 3.1 can differ in the last digit

`xmq` uses the C library and the XPath 3.1 evaluator of `xmqj` the JDK. Neither rounds every result correctly, so the last
digit of a function in `math:*` can differ between them, and between the platforms of `xmq`. Against glibc on 200000 values:
`exp`, `log`, `pow`, `sin`, `cos`, `tan` differ for less than 0.5%, `asin` 1%, `acos` and `log10` 2%, `atan` 3%, `atan2` 13%.
No QT3 case depends on it. Example: `math:atan2(6.0, 9.8)` is 0.5493744847715509 in C and
0.5493744847715508 in Java. To be the same everywhere, both need the same
correctly rounded functions of our own.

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
one leaves it out (QT3 parse-xml-010).

## select3 has no namespace axis and is not schema aware

The namespace axis is not implemented (1 QT3 case). Documents are untyped, so
`element-with-id` finds nothing and `data()` of an element with element-only content is
not FOTY0012 (6 cases):

```
xmq -i '<r xmlns:p="urn:p"/>' :select3 'count(/r/namespace::*)'
xmq: select3 does not implement the namespace axis yet
```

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

`xmqj` frees them, but an `Item` of `XPath31.java` has a field for each kind of value, so a sequence of many values that is kept
takes much memory (`count((1 to 10000000)[. mod 7 = 0])` used 6 GB with a large heap). A subclass for each kind would be smaller.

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
length of the input, with a minimum, may fit better than a fixed number. Do the same in `xmqj`
(`TreeWriter.java`), which gives the same 45 MB and does not finish `xxxx` in 25 s.

The fuzzer found such a case in the tree itself: xml-hilit with `-text = ~['<'; '&']+, !~['<'; '&']*.` (a not operator
repeated with `*`, a loop over the empty input) and 1.8 KB of xml used 66 GB in `build_tree` before it was stopped.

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
- A parameter `NAME@=FILE` is the expression `document('FILE')`, which only XSLT 1.0 has in a parameter. In `xmq` and
  `xmqj`, with a 3.0 stylesheet `t.xslq` that uses `$d`: `xmq in.xml :transform t.xslq d@=in.xml` is the error XPST0017
  "there is no function fn:document". `doc('FILE')` would not read a file in xmq or json, which `document()` does.
- Deep recursion stops at 2500 calls, but `xmq` can stop before that at its stack of 8 MB, where `xmqj` goes on. The code is XPDY0130 in
  both, the message is not the same. `f:s(2400)` with `if ($i le 0) then 0 else 1 + f:s($i - 1)` is 2400 in `xmqj` and
  "the evaluation nests too deeply" in `xmq`, with `ulimit -s 32768` it is 2400 there too.
- `fn:transform` in `:transform` or the C API cannot find a package by `package-name`: the packages of
  `--package` and `XMQXsltSettings.packages` are only kept during the compile. In `:select3` there are no packages
  at all. Repro, with `p.xslq` a package named `urn:p`:
  `xmq in.xml :transform --package=p.xslq t.xslq` where `t.xslq` calls `transform(map{'package-name':'urn:p'})`,
  which is FOXT0002 "there is no package urn:p".
- `fn:transform` ignores the options `cache`, `vendor-options` and `requested-properties`. Without `base-output-uri`
  the keys of the secondary results are the `href` of `xsl:result-document` as written, eg `side.xml`.

## A comment that starts with a newline is not stable

The xmq printer writes the text after `/*` on the next line, which the parser takes as the start of the text, so one leading
newline is lost each time. The spaces at the end of a line are lost too. C, Java and javascript alike:

```sh
printf '<r><!--\n\na--></r>' | xmq --trim=none - :to-xmq | xmq --xmq - :to-xml   # <!--\na--> with one newline
```

## A doctype inside an element is only printed by xmqj :to-html

A stylesheet can make one there with the marker `xmq:doctype`. `:to-xmq` prints `!DOCTYPE = html` inside `r` in both:

```sh
cat > d.xslq <<'E'
xsl:stylesheet(version = 1.0 xmlns:xsl = http://www.w3.org/1999/XSL/Transform xmlns:xmq = https://libxmq.org/xmq/markers)
{
    xsl:template(match = /) { r { xmq:doctype = html } }
}
E
xmq  -i x :transform d.xslq :to-html    # <r></r>
xmqj -i x :transform d.xslq :to-html    # <!DOCTYPE html> before <r></r>
```

## The warnings of embedded xml are only printed by xmqj

```sh
printf "r { <a xmlns='u'/> }" > e.xmq
xmq e.xmq :to-xml     # no warning
xmqj e.xmq :to-xml    # namespace warning : xmlns: URI u is not absolute
```

C gives no `message_callback` to the xml parser in `parse_xmq_embedded_xml` (`parts/xmq_parser.c`).

## With --root=NAME a second element after the root is outside of it

When the first element has the name of the implicit root it is the root itself, so what follows it is not put inside:

```sh
printf 'list { x = 1 } b = 2' | xmq --xmq --root=list - :to-xml   # <list><x>1</x></list> and <b>2</b>
```

## xmqj reads some ixml grammars differently from xmq

These are the 45 tests that fail in `make test_ixml_standard_xmqj` (845 pass), `xmq` passes them all. The new engine is not
the cause, it is how the grammar is read (`IXMLGrammar.java`) and the character tables of java:

- 37 tests, all of `syntax-xml-instance` in `syntax/catalog-as-instance-tests-xml.xml`: `xmqj` can not read a grammar in
  xml form (`--ixml=grammar.xml`).
- 4 tests, `hex-not-a-character` and `hex-also-not-a-character` in `error/test-catalog.xml`, the grammar test and the test
  case of each: the noncharacters `#fffe` and `#1fffe` are accepted.
- 3 tests, `empty-string.ixml`, `multiline-strings-LF` and `multiline-strings-CRLF` in `syntax/catalog-as-grammar-tests.xml`:
  an empty string and a string with a line break are accepted.
- 1 test, `unicode-version-17.0-diagnostic` in `correct/test-catalog.xml`: the character categories come from the JVM,
  java 21 has Unicode 15 and `xmq` has Unicode 17.

```sh
xmqj --ixml=tests/ixml/correct/unicode-version-diagnostic.ixml tests/ixml/correct/unicode-version-diagnostic.inp :to-xml
printf "s = +'', 'x'." > e.ixml
xmq --ixml=e.ixml -i x :to-xml     # a string can not be empty
xmqj --ixml=e.ixml -i x :to-xml    # <s>x</s>
printf "s = #fffe." > n.ixml
xmqj --ixml=n.ixml -i x :to-xml    # should refuse the grammar, not the input
make test_ixml_standard_xmqj FILTER=syntax-xml-instance   # the grammars in xml form
```

## xmq exits with 0 for an ixml grammar that matches nothing

When the start rule can not match any text there is an "internal error" message and no output, but the exit code is 0:

```sh
printf "s = s, 'a'." > g.ixml
xmq --ixml=g.ixml -i a :to-xml ; echo $?   # nonterm `$' does not derive any term string, 0
```

These are the 3 tests that fail in `make test_ixml_standard_xmq` (887 pass): `np-7`, `np-8` and `np-9` of `non-productive-3` in
`grammar-misc/test-catalog.xml`. They expect a document with `ixml:state="failed"`, as `xmqj` gives.

## The parser generators have no priorities in ixml grammars

`xmq` and `xmqj` choose `dec` here when they parse, but `:generate-parser` and `:analyze` refuse the grammar:

```sh
printf "n = hex | {[xmq prefer]} dec. hex = ['0'-'9']+. dec = ['0'-'9']+." > g.ixml
xmqj --ixml=g.ixml -i 42 :to-xml                # <n><dec>42</dec></n>
xmqj :generate-parser --c g.ixml --prefix=g     # the priorities ... are only supported when parsing with the grammar
```

## An avoided loop in an ixml grammar is still reported as ambiguous

The tree is right, but `ixml:state="ambiguous"` is set, since any loop that costs 0 sets it (`next_candidate` in
`yaep_tree.c`), also when its alternative has a lower priority than the one that is chosen:

```sh
printf "a = 'x' | {[xmq avoid]} a." > g.ixml
xmq --ixml=g.ixml -i x :to-xml     # ambiguous, but only 'x' can be chosen
```

## Choose by priority while the ixml tree is built, not afterwards as with costs

`{[xmq prefer]}`, `{[xmq avoid]}` and `{[xmq prio N]}` give the right tree in `xmq`, but are as slow as a cost: a grammar with
a priority sets `run->cost_p` (`ixml_read_grammar_and_parse` in `xmq.c`), so all the trees are built and then pruned
(`prune_alternatives` in `yaep_tree.c`). A cost is a sum and needs that, a priority is local and does not.

```sh
printf "s = ({[xmq prefer]} f | l)*. f = 'f', ~[#a]*, -#a. l = ~[#a]*, -#a." > prio.ixml
sed 's/{.*]} //; s/ l = / l =< /' prio.ixml > cost.ixml
sed 's/{.*]} //' prio.ixml > none.ixml
for i in $(seq 10000); do echo "f some text"; echo "other text"; done > in.txt
for g in prio cost none; do time xmq --ixml=$g.ixml in.txt :to-xml > $g.xml; done  # prio is as slow as cost
```

- The candidates of a nonterminal are found in `next_candidate` in `yaep_tree.c`. Of those with the same origin
  (`from_i`) only the ones with the highest priority should be built. Those with another origin split the text
  in another way, they are not compared, and still make the parse ambiguous.
- Build one tree (`one_parse_p`) when the grammar has priorities but no costs. With both, drop the lower priorities in
  the same way and let the costs choose among the rest.
- If the highest priority can only be built by going round a loop, the next one is needed. A loop in an
  alternative that is dropped should not make the parse ambiguous, see the entry about an avoided loop.
- The trees must be the same as now: `tests/ixml_prio_*.test`, and random grammars with priorities before and after the change.
- Add a case with priorities to `scripts/yaep_speed_test.sh`, there is none.
