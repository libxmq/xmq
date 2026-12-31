# Decisions

Decisions made by Fredrik.
Each has the date it was made and is at most three lines.
See doc/HISTORY.md for more details.

## D1 2019-09-02 The basic syntax of xmq

An element is a name with attributes in `( )` and a value after `=` or a body in `{ }`;
whitespace only separates. xmq is a restructuring of xml that can be converted back.

## D2 2019-09-03 Several nodes at the top

An xmq file can have several nodes at the top level, which is needed for comments outside
the root element.

## D3 2020-09-03 Values without quotes

A value without whitespace, quotes, parentheses or braces needs no quotes, also a url with
slashes; it must not start with `=`, `&`, `//` or `/*`.

## D4 2020-12-14 Quotes with several apostrophes

A quote of n apostrophes contains at most n-1 consecutive apostrophes; this replaces the
`\'` escapes, so a quote has no escapes at all.

## D5 2020-12-16 Attributes without values

An attribute can have no value, eg `input(disabled)`, as in html.

## D6 2020-12-22 No cdata in xmq

A cdata section becomes an ordinary quote; xmq has no cdata syntax.

## D7 2020-12-23 Names follow the xml rules (r1-r4)

A name starts with a letter or underscore, does not start with xml, contains letters,
digits, hyphens, underscores and periods, and at most one colon for the prefix.

## D8 2023-10-14 Compound values

A value made of several quotes and entities is written in parentheses,
`( 'a' &#10; 'b' )`. It replaces the 2021 syntax that joined quotes with a `\n` suffix.

## D9 2023-10-14 Multiline quotes are trimmed (r6-r10)

In a quote with a newline the leading and ending whitespace, the spaces before a newline
and the incidental indentation are removed, so a quote can follow the source indentation.

## D10 2023-10-14 Compact xmq on a single line

Any document can be printed as compact xmq on one line: newlines in values become
`&#10;` and there is no superfluous whitespace.

## D11 2023-10-14 A newline in a compact comment is */*

Inside a comment `*/*` means a newline, so a multiline comment can also be printed on a
single line in compact xmq.

## D12 2023-10-14 Comments with several slashes

Like a quote with several apostrophes, a comment can start with n slashes and a star and
end with a star and n slashes (`///* ... *///`), so it can contain `*/` and `/*`.

## D13 2023-10-14 Entities are written outside quotes

A character or entity reference is written `&name;` next to the quotes, never inside a
quote.

## D14 2023-10-14 The input is UTF-8

xmq input must be valid UTF-8; a CRLF pair and a standalone CR are read as LF.

## D15 2023-10-14 Pis, the doctype and character entities in names (r5)

`?pi` and `!DOCTYPE` are written as element names, the doctype once before the first
element (2023-12-18), and `&#10;` as an entity name (2025-01-03), as exceptions to r1 and r3.

## D16 2023-11-18 One source file

libxmq is written in parts that are joined into one `dist/xmq.c` and `dist/xmq.h`, which
can be copied into any project.

## D17 2023-11-24 The json mapping

A json object or array without a name is the element `_`, an array gets the attribute `A`,
and a key that is not a valid name becomes `_(_='a b')`.

## D18 2023-11-29 Attributes in json

An attribute is a json key starting with `_` (`"_attr":"value"`), and elements with the
same name get unique keys.

## D19 2023-11-29 A json number is a whole value

Printed as json, a value is a number, true, false or null only if the whole value is one
(`123abc` and `007` stay strings); a json string that looks like one gets the attribute `S`.

## D20 2023-12-18 A tab is not whitespace between tokens

Its variable width would confuse the incidental indentation, so a tab is always content
and must be quoted.

## D21 2023-12-18 A comment containing -- in xml

An xmq comment with `--` is written with `-␐-` in xml and html, which cannot contain
`--`; the escape is removed when xml or html is read.

## D22 2023-12-18 Key or name is only for syntax highlighting (r11)

A name is a key if `=` follows immediately (no attributes), otherwise a name. The
difference only changes the colors.

## D23 2023-12-18 Text without quotes contains no space of any kind

Every unicode space (categories WS and Zs, also the tab) must be quoted, so no
invisible character can hide in an unquoted name or value.

## D24 2024-01-02 Html is printed without self-closing tags

Printed html has `<br>`, not `<br/>`.

## D25 2024-01-05 Xslt written as xmq (xslq)

Transforms are written as xslq, ie xslt in xmq, where the content whitespace is visible
and the transform can be pretty printed.

## D26 2024-01-09 dist/xmq.c is also C++

`dist/xmq.h` and `dist/xmq.c` compile as C++ too.

## D27 2024-02-08 An implicit root for config files

A config file can leave out its root element; `add-root name` adds it when the first
element is not that root.

## D28 2024-05-03 Leading and ending newlines in quotes (r6)

Leading and ending whitespace is trimmed to its newlines, leaving one out, so empty lines
at the start or end of a quote are newlines. The `\r` of `\r\n` in a quote is removed.

## D29 2024-05-11 Colors only on a terminal

Output to a pipe or a file has no ansi colors unless `render-terminal --color` asks for
them; the background is found from the xterm query, then COLORFGBG.

## D30 2024-06-15 Whitespace is separating or content

Content whitespace is always quoted and passed to the application, which decides what is
significant, so xmq can always be pretty printed or made compact.

## D31 2024-10-10 Tabs inside quotes are kept

xmq no longer prints a tab inside a quote as `&#9;`; `--escape-tabs` does that.

## D32 2024-11-26 A release is a single binary

The release of a posix platform is a tar.gz with one executable, so that it can be
installed with ubi.

## D33 2024-12-07 Invisible XML with an Earley parser

xmq parses any input with an ixml grammar, using the yaep Earley parser.

## D34 2025-01-03 The first line of a quote is not used for the incidental indentation

A tokenizer (eg ixml) passes on a quote without its column, so a later step (eg xslt)
could not know the first line's indentation; that line gets the calculated indentation.

## D35 2025-08-04 Double quotes mirror single quotes

`"There's a value."` and `"""There's a "value"."""` follow the same rules as single
quotes.

## D36 2025-08-04 The not and cost operators in ixml

xmq extends ixml with a not operator (greedy rules), and since 2026-11 a cost operator (to
choose between alternatives); neither is part of the ixml standard.

## D37 2025-08-04 A library of grammars and transforms

`ixml:category/name` and `xsl:category/name` are downloaded from libxmq.org and cached
locally.

## D38 2025-10-17 A grammar with a paired transform

A library grammar `name.ixml` is followed automatically by its cleanup transform
`name.xslq`.

## D39 2025-10-27 A Java implementation

`xmqj` implements xmq in Java, next to the C `xmq`.

## D40 2025-12-28 A single line comment keeps its slashes

Only the first two slashes of a `//` comment are removed; further leading slashes are
content.

## D41 2026-04-10 The colors are set with XMQ_BG and XMQ_THEME

`XMQ_BG=mono|dark|light|auto` chooses the background (auto since 2026-09-22) and
`XMQ_THEME`, eg `dark+C=#ff0000_U_B,light+C=#880000`, changes single colors, also FG and BG.

## D42 2026-07-31 The api makes the caller choose namespaces

Building a document requires a namespace choice (`NS_HERE`, `NS_ANCESTOR`,
`XMQ_NO_NAMESPACE`), with the uri given as `uri` or `{prefix}uri`.

## D43 2026-10-18 Yaml anchors and aliases

A yaml anchor becomes an id and an alias a ref in xmq, so they survive a round trip.

## D44 2026-10-19 Quoted yaml scalars

A quoted true, false, null or number in yaml gets the attribute `S`, so the quote
survives a round trip.

## D45 2026-10-20 Embedded xml in xmq

An xml fragment `<...>` is accepted inside xmq and parsed as xml.

## D46 2026-11-13 The command line is an ixml grammar

`library/xmq-utils/xmqcli.ixml` describes the command line, and the parser generated
from it parses the arguments of xmq (and of xmqj since 2026-11-14).
Since D99 and D100 the grammar knows no command names, the registry xmqcommands.xmq does.

## D47 2026-11-14 libxml2 and libxslt are forked

The xml stack is a fork of libxml2 and libxslt in C and Java, with the same output and
messages, instead of linking to the system libraries.

## D48 2026-11-14 A repeated attribute in an ixml parse is an error

As the ixml specification says, it is a dynamic error, not "the last one wins".

## D49 2026-11-16 Parts can be left out of the build

Defines like `XMQ_NO_XSLT` leave a part out, and `xmq --features` lists what is
compiled in.

## D50 2026-11-19 A versioned library (changed by D152)

The library files carry versions, with the commands `list-library`, `describe-library`,
`refresh-library` and `check-library`.

## D51 2026-11-20 Nesting is limited to 10000

xmq, json, xml, yaml and ixml input nests at most 10000 levels.

## D52 2026-11-23 No controlled ambiguity mark in ixml

The `*rule` mark for controlled ambiguity was removed.

## D53 2026-11-25 libxmq-lite is typescript

Compiled by tsc into esm, commonjs and .d.ts, with its own 0.x version.

## D54 2026-11-25 Iterative, not recursive

The parser, the dom building and the printer are iterative, so they accept the same 10000
levels as C and Java and give the same error at 10001.

## D55 2026-11-25 The javascript port follows Java

The javascript parser, printer and json conversion are ported from Java; code that does
not read line for line names the Java method it replaces.

## D56 2026-11-25 The xml parser namespace lookup is no longer quadratic in the depth

The forked xml parser walked all ancestors to find a prefix (9.5 s for 50000 levels). C and
Java now visit only the open elements that declare namespaces, with the same result (0.015 s).

## D57 2026-11-25 Freeing and moving the nodes of a dom is no longer recursive

Freeing a dom and setting the document of moved nodes recursed and overflowed the stack on
deep trees. Both walks are iterative now in C and Java (`test_deep_dom`).

## D58 2026-11-26 C is the source of truth

A bug found anywhere is fixed in C first, then ported to Java and javascript.

## D59 2026-11-26 A forced input type that does not match the content is an error with a message

`xmq --xmq FILE` on xml or json content failed silently; C now prints `xmq: FILE: expected
xmq source`. Java ported the content detection, so the forced type selects the parser.

## D60 2026-11-27 Html rendering in javascript

`renderHtml` gives the colored `<pre>`, `renderHtmlStyle` the css and `page: true` the
whole page, in all themes; an invalid theme throws.

## D61 2026-11-29 Entity expansion follows libxml2

Loops are rejected, 19 nested entities and 1 MB amplification are the limits, and the
messages are those of C.

## D62 2026-11-29 The 32 bit windows build is soon deprecated

It builds and passes its tests, but gets no installer; the supported windows build is 64
bit.

## D63 2026-12-02 typescript.ixml parses all of TypeScript

Like `java.ixml` parses Java, with a `typescript.xslq` cleanup for the api page.

## D64 2026-12-02 No automatic semicolon insertion in typescript.ixml

Not even partly: a statement must end with `;`, and `return⏎x;` parses as `return x;`.

## D65 2026-12-02 Undeclared entity references are kept

They stay references in xmq and its DOM, and are filled by `replace-entity`; template
slots rely on it. Only xml with no external subset treats them as an error.

## D66 2026-12-02 libxmq-lite is a small library for editors, without a DOM

It parses xmq and embedded xml into an opaque `XMQDoc` and prints, renders, tokenizes and
converts it to json, with output byte for byte that of C; no dependencies.

## D67 2026-12-02 The namespace href of libxml2 is called uri

The forked dom and the Java api call the namespace uri `uri`, not `href`. Functions that
look a declaration up by uri keep the libxml2 name: upstream `ns->href` is `ns->uri` here.

## D68 2026-12-02 Embedded xml and html are optional in the specification

An xmq implementation does not have to parse embedded xml or html, and the json node was
dropped from the specification.

## D69 2026-12-03 Embedded xml keeps the comments and pis before its root element

In C, Java and javascript; the xml declaration and the doctype of the fragment are still
dropped.

## D70 2026-12-03 A token and a color for embedded xml

An embedded xml fragment is the token `embedded_xml` with the new grey color `XML` (index
13, so `FG` and `BG` are now 14 and 15), in C, Java and javascript.

## D71 2026-12-03 libxmq for javascript is the C libxmq in wasm

The typescript port is `libxmq-lite`; `libxmq` wraps all of xmq.h, loaded with `await
xmqInit()`. Handles are freed with the free functions or `using`; a finalizer is a safety net.

## D72 2026-12-03 Files, examples and the converter page of the wasm libxmq

In node the wasm libxmq reads and writes real files; in a browser the code passes buffers
and loaders. Node examples are in `examples/libxmq`; the converter page uses the package.

## D73 2026-12-03 The functions that xmq.h only declared

They are implemented and `xmqLoggingXMQ` is removed. `xmqChangePrefix` returns the prefix
chosen, with a counter if taken; `xmqParseReader` has no reader_state; fd functions are C only.

## D74 2026-12-04 The conventions of the wasm wrapper

C return values are the errors; only programming errors throw. A buffer is one string or
Uint8Array, an out parameter `XMQOut { value }`, int64_t a bigint, user_data any value.
A parameter may be null when xmq.h says NULL; node handles are new objects (`.pointer`).

## D75 2026-12-04 A value cannot start with <

A value without quotes cannot start with `<`, since it would be confused with embedded xml
(D45), which stands alone as a node and never follows `=`. Write `tag = '<car>'`.

## D76 2026-12-04 The xml declaration is only printed when asked for

`to-xml` and xmqPrint leave out `<?xml ...?>`; `to-xml --add-decl` and xmqSetAddDecl print
it. `--omit-decl` (`-o`), xmqSetOmitDecl and xmqSetupPrintSkip are removed.

## D77 2026-12-05 libxmq.so exports only the public api

libxmq is compiled with `-fvisibility=hidden` and xmq.h declares its functions with default
visibility, so libxmq.so exports only the xmq* functions of xmq.h, not the internal parts.

## D78 2026-12-05 The XPath 3.1 parser uses run-time prediction

library/lang/xpath31.ixml follows the specification, nested comments included, and keeps
the decisions the analyzer cannot make statically; the generated C parser predicts them at
run time. The analyzer's STACK_LIMIT stays 16.

## D79 2026-12-05 The QT3 runner is a C program on the evaluator

tests/qt3/qt3_runner.c calls xp3_evaluate directly and compares typed items, also for the
expected values of assert-eq and assert-deep-eq. Run by `make test_qt3`, not by `make test`.

## D80 2026-12-05 select3 holds xs:decimal and xs:integer in a 128 bit struct

A coefficient in two uint64 (38 digits), a sign and a scale (0 for xs:integer), in portable
C without __int128, which gcc lacks on 32 bit targets: it builds for i386, wasm32 and C++.

## D81 2026-12-06 select3 dates have nine digit years and nanoseconds

Years in an int64 limited to nine digits, XSD 1.1 numbering (year 0 is 1 BCE), seconds kept
to nanoseconds, more digits are truncated. Saxon's xs:dateTimeStamp for an xs:dateTime is
counted as INTEGRAL by tests/saxon/compare.py.

## D82 2026-12-06 select3 has its own regular expression engine

xml_xpath31_regex is a backtracking matcher with a step limit (XPDY0130) for XSD 1.1 plus F&O
3.1 syntax and flags, with the Unicode categories of text.c (as ixml) and the blocks of xml_unicode.
xml_xsd10_regexp, the libxml2 automaton, stays for the XSD validation only.

## D83 2026-12-06 External variables and decimal formats of select3 come in Xp3Settings

Xp3Settings lists external variables (a QName and an XPath expression evaluated without a
context item) and decimal formats (named or unnamed). The QT3 runner fills them from
param and decimal-format; a command line option for variables is later work.

## D84 2026-12-06 json-doc of select3 reads Xp3Settings resources and local files

Xp3Settings lists resources (a URI and the file that holds it), filled by the QT3 runner from
resource. Other URIs are a relative path or a file: URI; http and others are FOUT1170.

## D85 2026-12-06 The documents of select3 come from Xp3Settings and local files

fn:doc, unparsed-text and collection read like json-doc (D84): resources, documents and
collections of Xp3Settings, else local files; other schemes are FODC0002/FOUT1170.

## D86 2026-12-06 The static base URI of select3 is the current directory on the command line

Xp3Settings.base_uri is the static base URI; the command line sets the file: URI of the
current directory, as Saxon does. environment-variable reads the process environment.

## D87 2026-12-07 The normalization tables of select3 come from the UCD files

scripts/generate_xml_xpath31_normalize_tables.py reads UnicodeData.txt and
CompositionExclusions.txt 15.1.0 from 3rdparty/ucd; NormalizationTest.txt checks the C code.

## D88 2026-12-07 The signatures of the select3 built-in functions come from the F&O catalog

scripts/generate_xml_xpath31_signatures.py turns function-catalog.xml of w3c/qtspecs into a
table of sequence type texts, which select3 parses with its own grammar when needed.

## D89 2026-12-07 The external variables of select3 come from --param and --stringparam (replaced by D154)

As for transform, `--param=NAME=VALUE` binds `$NAME` to an XPath 3.1 expression and
`--stringparam=NAME=VALUE` to a string; NAME may use a prefix declared on the root element.

## D90 2026-12-07 A map or an array in the select3 result is the json mapping

They become the elements that reading json gives (D17, D19), so to-json prints json: a key
that is no NCName goes in `_(_=key)`, several items make an array, a function is an error.

## D91 2026-12-07 The UCA collation of select3 is the DUCET without tailorings

Tables generated from allkeys.txt of UCA 15.1, conformance with CollationTest; every language
is the root, the text is always NFD, and a match covers whole characters and contractions.

## D92 2026-12-07 The default collation of select3 is a setting with aliases

Xp3Settings.default_collation names it (NULL is codepoint), set by the global option
--default-collation; collation_aliases map a host's own URIs to supported ones (QT3 caseblind).

## D93 2026-12-07 delete3, replace3 and for-each3 are the XPath 3.1 twins of the editing commands

They evaluate like select3 and need a result of only nodes. replace3 takes two arguments,
replace3 XPATH TEXT (an XPath 3.1 expression contains =), and sets every selected node.

## D94 2026-12-07 The QT3 runner reads schema environments untyped

select3 is not schema aware, so the runner ignores a schema element and loads its sources
without validation; the cases that need the schema types are listed as known failures.

## D95 2026-12-08 The default element namespace of the XPath 3.1 commands is the root's

Like the root's prefixes, the root's default namespace is the default element namespace;
the global --default-element-namespace=URI overrides it ("" for none). QT3 uses its own.

## D96 2026-12-08 The XPath 1.0 commands also use the root's default namespace

select, delete, replace and for-each match unprefixed element names in it, like D95
(XmlXPathSettings.default_element_namespace, not in libxml2); xslt is not affected.

## D97 2026-12-09 ixml error recovery is the extension %error with a cost based second parse

`%error` (with mark and rename) matches nothing in the normal parse; if the grammar uses it a
failed parse is redone where it is any text, cost 2 per character plus 1 per error (cheapest wins,
adjacent errors merge). Output xmq:error in https://libxmq.org/ns, root ixml:state="recovered".

## D98 2026-12-09 The alternatives of an ambiguous ixml parse are in xmq:ambiguous

With --ixml-all-parses or a cost tie the alternatives are the children of the element
xmq:ambiguous in https://libxmq.org/ns (like xmq:error), not of an element AMBIGUOUS.

## D99 2026-12-10 The colon command line replaces the old one without compatibility

Commands start with a colon (doc/NEW_CLI_GRAMMAR.md). There is one grammar and one cli
version, no --cli=v2/v3 and no legacy mode; every use of the old syntax is converted.

## D100 2026-12-10 One command registry, library/xmq-utils/xmqcommands.xmq

It lists commands, arguments, options with their short names (resolved per command), aliases,
global and parse options; xmqj generates the C and Java tables, committed and checked.

## D101 2026-12-10 Help, completion and :commands come from the registry

The full help of every command is in xmqcommands.xmq; :help prints it with a generated usage.
:complete --line --point does bash completion, :commands parses the embedded registry, and a
test checks that doc/xmq.1 names every command and option of the registry.

## D102 2026-12-10 The playground is three pages that load libxmq when they open

playground.html links to playground_convert, _ixml and _xsl, which share resources/playground.js
and the wasm libxmq; the old libxmq-lite and server side playground and converter.html are gone.
libxmq is downloaded when a page opens (no button), the browser cache keeps it between pages.

## D103 2026-12-10 The examples of the wasm libxmq are TypeScript

examples/libxmq/<name>/Class.ts, compiled with tsc --strict against the package types, print
the same as the C examples of the same name, are listed on the TS api page, and
examples/libxmq/browser shows the package in a browser page.

## D104 2026-12-11 Attributes in yaml are keys like in json

The yaml output writes every attribute (id and ref of D43 too) as the key `_name: "value"`, the
reader reads such keys back, and a top level mapping with one key becomes the root element.

## D105 2026-12-11 The C api returns an XMQStatus and gives objects through out-parameters (wasm field changed by D155)

Like sqlite (doc/C_API.md): no XMQReturn* structs, xmqOf(s, &doc), xmqSelect(doc, xpath, &sel),
the xmqParse* functions return the status too; the allocating ones are XMQ_NODISCARD, the old api
is removed at once. Java keeps exceptions, wasm returns { status, value } for an out-parameter.

## D106 2026-12-11 %error recovers only with --ixml-recover

Changes D97: a grammar with %error recovers from a failed parse only with --ixml-recover (also on
:parse), XMQ_FLAG_IXML_TRY_TO_RECOVER in C and wasm; without it %error matches nothing.

## D107 2026-12-12 One set of token names for all highlighting grammars

comment doc doctag string char number constant escape keyword primitive type function name macro
annotation preproc directive tag key value attr attrvalue entity ns nsdecl nsxsl punct error: flat
elements around the tokens, all characters kept, rendered as span(class=name).

## D108 2026-12-12 Shared html, terminal and tex transforms for the highlighting grammars

lang/hilit-to-html, hilit-to-terminal and hilit-to-tex render the D107 tokens of every language
with one set of colors (site.css: code .keyword); the per-language transforms stay as published.

## D109 2026-12-12 The per-language hilit transforms are removed

Changes D108: c-hilit-to-html/-terminal/-tex, java-hilit-to-html/-terminal and typescript-hilit-to-html
are removed with their versioned copies; c-hilit v2, c++-hilit v1, java-hilit v2 and typescript-hilit
v1 output the D107 names.

## D110 2026-12-12 The token names of xml-hilit and ixml-hilit

xml: tag attr attrvalue entity ns nsdecl comment punct, CDATA string, pi and doctype preproc with
directive, text plain. ixml: rule function, reference name, marks costs ! %error keyword, string,
charset and #hex char (classes constant), insertion escape, comment, the rest punct.

## D111 2026-12-12 The highlighting grammars accept any text without %error

The %error recovery is too slow to run per keystroke, so lang/*-hilit mark broken text with error
tokens of their own (unterminated tokens to the end of the line or input, stray characters, an
ixml part that is not a rule to its dot). Valid sources parse as before (minor versions).

## D112 2026-12-12 The colored grammar editor of the ixml playground

web/resources/editor.js: a transparent contenteditable="plaintext-only" over a pre colored by
ixml-hilit (wasm, main thread), with a block caret; a typed change shows at once as plain text and
the whole text is colored again at the next frame, or after a pause when coloring is slow.

## D113 2026-12-12 Every text field of the site is the editor of editor.js

ixml grammars are colored with ixml-hilit; a field with a format select is colored as its
format, or as xmqDetectContentType finds when it says detect (xmq/htmq: xmq-hilit, xml/html:
xml-hilit, json/yaml: none); texts parsed by ixml and the search fields get only the block caret.

## D114 2026-12-14 The goto cache of yaep is off by default (replaced by D119)

The goto hits 19-23% on c.ixml and ixml.ixml (0-2% with long tokens), but saves no clear time
(within 4%, scripts/yaep_speed_test.sh), while its cache takes a third of the parser memory
(40% on a long token). XMQ_EARLEY_SETTINGS=+goto turns it on.

## D115 2026-12-14 An ixml charset is a class terminal of yaep

It replaces the rewrite into one rule per input character, so cores no longer split per
character. A scan moves the items waiting for the character and for each class it belongs to.

## D116 2026-12-14 yaep has no static lookahead

The FIRST/FOLLOW lookahead filter, the unused dynamic lookahead and the next token in the goto
key are removed: they saved little on ixml and the Java Earley parser would have to mirror them.

## D117 2026-12-14 yaep has no error recovery of its own

Its yacc style recovery (an `error` terminal and the start rule `$ : error ω`) is removed; ixml
recovers only with %error (D97). The syntax_error callback gets the failing token only.

## D118 2026-12-14 yaep finds the core_symb_to_predcomps in an array

A row per set core indexed by symbol id replaces the hash table on (core, symbol): one
implementation, 12-34% faster recognition, about a pointer per core and symbol more memory.

## D119 2026-12-14 yaep has no goto cache

The cache of (set, token) to the next set (off since D114) is removed with `+goto`: on ixml it
hit 0-20%, saved about what its lookups cost, and took 16 MB with no hits on a CSV file.

## D120 2026-12-15 Controlled ambiguity with =* in ixml

A `=*` rule keeps all its parses: `item(xmq:ambiguous)` with a child per `xmq:alternative`, hidden nodes
get `xmq:hidden`, an unnamed alternative is `xmq:_` with `xmq:position` (from 1). ixml:state is not set.

## D121 2026-12-15 Limits of =* in ixml

`=*` on an attribute, on a rule with a cost, or in a grammar with `%error`, is a grammar error. Other rules
can have costs: they decide inside an alternative, and the `=*` rule costs as much as its cheapest one.
`--ixml-all-parses` gives the same shape as `=*` for every ambiguity.

## D122 2026-12-15 Splits inside one alternative of =* are an ordinary ambiguity

When one alternative can split its input in several ways (`item =* x, x.`) the first split is kept and
ixml:state="ambiguous" is set. With costs the cheapest split is kept, and the state is set only on a tie.
Keeping every split without costs is postponed.

## D123 2026-12-16 yaep is not a general parser library

yaep is only the engine of ixml: the callbacks for the grammar, the tokens and the tree memory, and the
token attributes, are removed. ixml.c adds the terminals and rules with calls, a token is an utf8 character.

## D124 2026-12-16 One table from code point to terminal in yaep

`code_pages[code >> 8][code & 0xff]`, like the Java `Tokens`, replaces the array over the code range and its
hash table fallback. The class terminals and the end marker are not in it.

## D125 2026-12-16 --trace logs the Earley parse, not the tables of yaep

`--trace` keeps the rules, tokens, items, state sets and not operator checks. The texts about new and reused
cores, sets and vectors, the old statistics and the tree builder steps are gone, use `--traceixml` for the tree.

## D126 2026-12-16 The end of the input is expected if the input so far is accepted

A failed ixml parse lists `expected end of input` exactly when the input before the error is accepted, also
when a not operator stopped the parse. Both C and the LL(*) parser of Java check it by parsing to that end.

## D127 2026-12-16 Loops in an ixml grammar

A rule never contains itself over the same input, an alternative that can only do that is dropped. The parse is
ambiguous only if it meets such a loop, not since the grammar has one (`s = a | "x". a = a | "y".`), and not if the
rules of the loop cost more than 0, since going round it is never the cheapest tree (`b =< c. c = "z" | b.`).

## D128 2026-12-16 XSLT 3.0 is a new engine on the XPath 3.1 evaluator

C first (`xml_xslt30_*`), written with the later port to Java (`xslt30`) in mind. No streaming, no schema awareness.
`:transform` and `xmqCompileXslt` choose by the version of the stylesheet: 1.x the libxslt port, 2.0 and 3.0 this one.

## D129 2026-12-16 The memory and the maps of the XSLT 3.0 engine

An arena per transform and a temporary one per expression, whose result is copied out. Maps become persistent hash
tries that keep the order of their entries. `XMQ_NO_XSLT30` leaves the engine out of the library.

## D130 2026-12-16 The W3C XSLT 3.0 suite is the test of the XSLT 3.0 engine

`tests/xslt30/xslt30_suite.c` writes the jobs and checks the output, an engine is a small program between them: libxmq
in C, later Java, and Saxon-HE to test the harness. Skipped: schema awareness, exactly XSLT 2.0, 1.0 compatibility, the
namespace axis, XML 1.1, the tables of Unicode 9.0, and errors of streaming. Other streaming cases run in memory.

## D131 2026-12-16 Compiled XPath 3.1 expressions and the scopes of their values

`xp3_compile` gives a tree that never changes, `xp3_run` evaluates it in an `Xp3Ctx`. The host gives variables and
functions through `Xp3Names` and `Xp3Host`. A result is copied to the scope around the evaluation, not to the arena of
the transform (D129), so that recursive functions do not fill it. A function keeps the static context it was made in.

## D132 2026-12-16 Java will parse XPath 3.1 with the same grammar

`IXMLGenerateJava` gets the run-time prediction that the C parser has (D78), `xpath31.ixml` and its tree do not change.
The interpreter `IXMLAnalyzer` already gives the same trees as C for all 30823 expressions of the QT3 suite.

## D133 2026-12-16 The compiled form of an XSLT 3.0 stylesheet

A table (`XSLT30_ELEMENTS`) has the attributes and the content of every element, so the checks and later the Java port
share it. The compiler stops at the first static error. Where the W3C suite differs from the specification the suite
wins, eg `use-accumulators` with `for-each-item`. `tests/xslt30/static.txt` has the cases for both languages.

## D134 2026-12-16 The limits and choices of the XSLT 3.0 engine

Templates and functions nest to 2500 levels, or to 7/8 of the stack, then comes XPDY0130. An instruction of version 1.0
in a later stylesheet is the error XTDE0160, since there is no 1.0 compatibility. Nodes of different trees are ordered
by when the trees were made, so `generate-id()` is the same in every run. A json or adaptive result is a document with text.

## D135 2026-12-16 Accumulators, errors and documents in the XSLT 3.0 engine

An accumulator is computed for a whole tree when it is first used, an error in a rule is raised when a value that depends
on it is used. `xsl:source-document` gives the document of `doc()`, or a copy of it when the stylesheet has accumulators.
`xsl:try` collects its result, so it can always be undone. Errors of global variables are not caught.

## D136 2026-12-16 Maps know the types of their entries

A map has the common type of its keys and values and the limits of the length of its values, updated by every new entry.
A test of its type is then constant, when these answer it. It looks at all entries when they do not.

## D137 2026-12-16 Where xsl:result-document writes

Relative to the current directory like `xsl:document`, or to `--output-dir=DIR`, also outside of it. Directories are made.
The files are written when the transform has succeeded, an error in `xsl:try` undoes its results. In the C API a
`result_callback` in `XMQXsltSettings` gets the uri, the document and the text instead.

## D138 2026-12-17 Where the packages of xsl:use-package come from

Only from what is given: `:transform --package=FILE` or a directory, repeated, and in the C API a list of `XMQDoc` in
`XMQXsltSettings`. The name and version come from the package itself, which can be xml, xmq or json.

## D139 2026-12-17 Named documents on the command line

`:parse FILE --as=NAME` keeps a document by name, `:use NAME` makes it current, and `xmq:NAME` refers to it as a stylesheet,
a package, an xsl:include/xsl:import href and in doc()/document(). The same in Java except XSLT 3.0. In 3.0 the loader of
`XMQXsltSettings` also serves doc(), document() and collection().

## D140: Library grammars are a command, `:ixml:NAME`

`xmq :ixml:lang/c file.c` is the same as `xmq :parse --ixml=ixml:lang/c file.c`, with the parse options.
The old first argument `ixml:lang/c` is removed; it is an error that names the new form.

## D141 2026-12-17 xsl:evaluate and fn:transform

In xsl:evaluate a static error of the target expression is XTDE3160, except XPST0008, and a `with-params` entry wins
over an xsl:with-param of the same name, as the W3C suite expects. fn:transform compiles with the modules and packages
of the transform that calls it, and its stylesheet and results live as long as the context of the call.

## D142 2026-12-17 A buffer without a source name is called buffer

The messages of a buffer parsed without a source name, eg by `xmqOf` or `xmqParseBuffer`, start with `buffer:`, in C
as in Java. libxmq-lite keeps `-`.

## D143 2026-12-17 The Java port of XPath 3.1

The package is `org.libxmq.imp.xml.xpath31`, one class per C part (`XPath31`, `XPath31Regex`...). The scripts that
write the Unicode tables also write them for Java as string literals. A Java QT3 runner compares with C by `diff`.

## D144 2026-12-18 Signed xmq documents, no :c14n command

`:sign` signs an element with external tools; `:to-xml --c14n` prints the canonical bytes (a port of libxml2's c14n.c),
which `:sign` uses and which show what is signed, eg `:select /app/id :to-xml --c14n`. A signed xmq document may be
re-indented: its `:to-xml` parses to the signed tree, so the signature verifies (`--trim=none` for signed xml).

## D145 2026-12-18 :to-xml --c14n prints canonical bytes

`:to-xml` prints as before, since a verifier canonicalizes what it parses. `:to-xml --c14n` prints the exact canonical
bytes (`<a></a>`, sorted attributes, c14n escaping, no final newline), by default Canonical XML 1.0 without comments.

## D146 2026-12-18 :sign builds XML-DSig itself and runs openssl

`:sign XPATH --key=key.pem [--cert=cert.pem] [--after=XPATH]` signs the one selected element (Reference `#` its ID, Id
or id attribute): enveloped, exclusive c14n, SHA-256, RSA via `openssl`, the cert in KeyInfo. ds:Signature is the
last child, or follows the child selected by `--after`. The options are generic XML-DSig, not specific to SAML (the
first use case); `--id-attr=NAME` names another ID attribute.

## D147 2026-12-18 :verify checks one element against a given certificate

`:verify XPATH --cert=FILE` trusts only `--cert`, never KeyInfo. The element needs one ds:Signature child whose
Reference is `#` its ID, with the algorithms of `:sign` (PrefixList allowed), else it fails (no signature wrapping).
Trimmed xml input is not changed: the docs and a hint on failure point to `--trim=none`.

## D148 2026-12-22 The xmqGet* getters return an XMQStatus and need exactly one match (changed by D150)

`xmqGetString(doc, xpath, &value)` etc (also Int, Long, Double, Node, *Rel); value is written only on XMQ_OK, the
string is the first child node. New XMQ_ERROR_NOT_FOUND, _TOO_MANY, _DECODING match the Java exceptions; a bad
xpath is XMQ_ERROR_XPATH in C and a new BadXPathException in Java. The old getters are removed at once.

## D149 2026-12-22 The node builders come in pairs, the Out form gives the new node

xmqAddElement, xmqAddElementWithAttrs, xmqAddKeyValue, xmqAddKeyValueWithAttrs, xmqSetAttribute and xmqWrapContent
have no out-parameter; xmqAddElementOut etc have it last and it must not be NULL (XMQ_ERROR_BAD_VALUE).
xmqAddRootElement keeps its node parameter. Java is unchanged, its builders return the node.

## D150 2026-12-22 The getters read through an XMQQuery, xmqForeach is removed

Changes D148: xmqNewQuery(doc, base, &q), xmqFreeQuery(q); xmqGetString(q, xpath, &value) etc and Rel take the query
first. A string joins the direct text children, like Java, and lives in the query; the message (xmqQueryError) and the
first error other than NOT_FOUND (xmqQueryStatus) are on the query, not the document. xmqForeach(Rel) is removed, use xmqSelect.

## D151 2026-12-22 Library transforms that make html are named -to-web

`:xsl:lang/hilit-to-web :to-html` reads better than a doubled to-html: hilit, markdown, metar, taf and render-trace
-to-html are renamed with their versioned copies, and the current ones got a new minor version.

## D152 2026-12-22 The library starts again at version 1a

Changes D50: all versioned copies are removed and every grammar and transform is v1a, the first major version. The old
C grammar (c_v1) is kept as tests/grammars/c_costs.ixml for the yaep speed test.

## D153 2026-12-22 The library is released with make release_library

Replaces make library_index: a grammar is developed in place and released (all, or NAME=lang/c alone) into its
copies, index.xmq and build/library, which holds only released files for the upload. Only files known to git.

## D154 2026-12-22 Parameters follow the arguments as NAME=VALUE, NAME:=VALUE and NAME@=FILE

:transform s.xslq title=Hi n:=10 menu@=m.xmq, also :xsl:NAME and the XPath 3.1 commands: a string, an XPath expression,
a document read by xmq (relative to the current directory). Replaces --stringparam= and --param= (D89), which are gone.

## D155 2026-12-22 The wasm result of an out-parameter is { rc, value }

The returned XMQStatus is the field rc (was status), as rc = xmqFoo(...) in the C examples: const { rc, doc } =
xmqOf(...), xmqGetString(q, xpath).rc. Only the field name of D105 changes.

## D156 2026-12-23 The commands only xmqj has are in the registry with category xmqj

:generate-parser, :analyze and :generate-cli-commands are colon commands of the registry (category xmqj), so the help,
:help and the man page list them; xmq refuses them with "use xmqj instead". The forms without a colon are gone.

## D157 2026-12-25 The examples of a command are example elements of the registry, and a test runs them

example(help='...') = 'xmq ...' in xmqcommands.xmq; :help and -h print them last. tests/test_cli_examples.sh runs each in a
copy of tests/cli_examples and fails on a non-zero exit, test=no skips one that needs the network, a browser or a pager.

## D158 2026-12-25 Internal grammars and transforms are in src/main/internal_library

The library is for others. xmqcli.ixml, xmqcommands.xmq and commands-to-man.xslq, which only build xmq itself, are in
src/main/internal_library and not in the library index. The trace grammar and transforms stay, xmq loads them at runtime.

## D159 2026-12-25 The commands and options of the man page are generated from the registry

make man puts the output of commands-to-man.xslq between the GENERATED markers of doc/xmq.1, the rest is written by hand.
An option can have a text child, its longer man page description. test_cli_man fails when doc/xmq.1 is stale.

## D160 2026-12-27 The generators detect the characters of a repetition that can be read in a greedy loop

The source grammar is not changed and not rewritten internally, so rule names, trees and error messages stay the same. A
character is read in the loop only when the lookahead tables decide it alone, everything else goes to the ordinary code.

## D161 2026-12-28 A duplicate attribute and a misplaced doctype are syntax errors in xmq

Xmq that has no well-formed xml is refused when it is read, in C, Java and javascript, instead of keeping the first or the
last one: an attribute name (with its prefix) given twice, a second doctype and a doctype after the first element (r5).

## D162 2026-12-29 Priorities in ixml are pragmas, first in an alternative

`{[xmq prefer]}` (1), `{[xmq avoid]}` (-1) and `{[xmq prio N]}` build on CoffeePot's `{[nineml priority N]}`, not new syntax
like `%prefer`. The highest wins among the alternatives over the same text, then the cost decides. Misplaced is an error.

## D163 2026-12-29 No %error recovery in ixml grammars

Replaces D97 and D106: `%error`, `--ixml-recover` and `XMQ_FLAG_IXML_TRY_TO_RECOVER` are removed from xmq and xmqj. A failed
parse gives the failure document. A grammar that shall accept broken text has a fallback of its own, with a priority or a cost.

## D164 2026-12-30 xmqj has one ixml engine, LALR+GLR, and xmq keeps yaep

Our own code in `imp/ixml/glr` replaces the LL(*) interpreter and the Earley parser. The document must be the same as from
`xmq`, except which tree is given when nothing decides an ambiguity. `:generate-parser` stays LL(*). No `--traceixml` in xmqj.

## D165 2026-12-30 The Java port of XSLT 3.0

The package is `org.libxmq.imp.xml.xslt30`, one class per C part, compared with C by the W3C suite. The element table is written by a script
from `xml_xslt30.h`. The same limit of 2500 calls as in C, XPDY0130 when the stack ends before. No public Java api yet.

## D166 2026-12-31 Nothing reads or writes files unless it is permitted

Stylesheets, XPath 3.1 expressions and schemas get no files and no environment variables without `--permit-reading-files`, `--permit-writing-files`
and `--permit-env-var`, or an `XMQPermissions` in the api. Include and import work beside the file itself. A loader or callback of the program is not checked.

## D167 2026-12-31 The public api for XPath 3.1 and XSLT 3.0

New functions, `xmqSelect3` and `Query.select3`, the others stay XPath 1.0. The result is a sequence of typed items, maps and arrays are the json elements
of `:select3`. No getters for 3.1. Java gets one class `Xslt` for both versions, like `XMQXslt` in C.
