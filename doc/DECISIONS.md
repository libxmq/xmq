# Decisions

Design decisions and important changes (eg a performance problem or a change of
behaviour, in particular in code forked from libxml2 and libxslt), so that they are not
reopened. Each has the date it was made and is at most three lines. See doc/HISTORY.md
for why.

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

## D5 2020-12-23 Names follow the xml rules (r1-r4)

A name starts with a letter or underscore, does not start with xml, contains letters,
digits, hyphens, underscores and periods, and at most one colon for the prefix.

## D6 2023-10-14 Compound values

A value made of several quotes and entities is written in parentheses,
`( 'a' &#10; 'b' )`. It replaces the 2021 syntax that joined quotes with a `\n` suffix.

## D7 2023-10-14 Multiline quotes are trimmed (r6-r10)

In a quote with a newline the leading and ending whitespace, the spaces before a newline
and the incidental indentation are removed, so a quote can follow the source indentation.

## D8 2023-10-14 Compact xmq on a single line

Any document can be printed as compact xmq on one line: newlines in values become
`&#10;` and there is no superfluous whitespace.

## D9 2023-10-14 A newline in a compact comment is */*

Inside a comment `*/*` means a newline, so a multiline comment can also be printed on a
single line in compact xmq.

## D10 2023-10-14 Comments with several slashes

Like a quote with several apostrophes, a comment can start with n slashes and a star and
end with a star and n slashes (`///* ... *///`), so it can contain `*/` and `/*`.

## D11 2023-10-14 Entities are written outside quotes

A character or entity reference is written `&name;` next to the quotes, never inside a
quote.

## D12 2023-10-14 The input is UTF-8

xmq input must be valid UTF-8; a CRLF pair and a standalone CR are read as LF.

## D13 2023-11-29 Attributes in json

An attribute is a json key starting with `_` (`"_attr":"value"`), and elements with the
same name get unique keys.

## D14 2023-12-18 A tab is not whitespace between tokens

Its variable width would confuse the incidental indentation, so a tab is always content
and must be quoted.

## D15 2023-12-18 A comment containing -- in xml

An xmq comment with `--` is written with `-␐-` in xml and html, which cannot contain
`--`; the escape is removed when xml or html is read.

## D16 2023-12-18 Key or name is only for syntax highlighting (r11)

A name is a key if `=` follows immediately (no attributes), otherwise a name. The
difference only changes the colors.

## D17 2023-12-18 Text without quotes contains no space of any kind

Every unicode space (categories WS and Zs, also the tab) must be quoted, so no
invisible character can hide in an unquoted name or value.

## D18 2024-01-02 Html is printed without self-closing tags

Printed html has `<br>`, not `<br/>`.

## D19 2024-05-03 Leading and ending newlines in quotes (r6)

Leading and ending whitespace is trimmed to its newlines, leaving one out, so empty lines
at the start or end of a quote are newlines. The `\r` of `\r\n` in a quote is removed.

## D20 2024-10-10 Tabs inside quotes are kept

xmq no longer prints a tab inside a quote as `&#9;`; `--escape-tabs` does that.

## D21 2025-01-03 The first line of a quote is not used for the incidental indentation

A tokenizer (eg ixml) passes on a quote without its column, so a later step (eg xslt)
could not know the first line's indentation; that line gets the calculated indentation.

## D22 2025-08-04 Double quotes mirror single quotes

`"There's a value."` and `"""There's a "value"."""` follow the same rules as single
quotes.

## D23 2025-08-04 The not and cost operators in ixml

xmq extends ixml with a not operator (greedy rules), and since 2026-11 a cost operator (to
choose between alternatives); neither is part of the ixml standard.

## D24 2025-12-28 A single line comment keeps its slashes

Only the first two slashes of a `//` comment are removed; further leading slashes are
content.

## D25 2026-07-31 The api makes the caller choose namespaces

Building a document requires a namespace choice (`NS_HERE`, `NS_ANCESTOR`,
`XMQ_NO_NAMESPACE`), with the uri given as `uri` or `{prefix}uri`.

## D26 2026-11-14 libxml2 and libxslt are forked

The xml stack is a fork of libxml2 and libxslt in C and Java, with the same output and
messages, instead of linking to the system libraries.

## D27 2026-11-14 A repeated attribute in an ixml parse is an error

As the ixml specification says, it is a dynamic error, not "the last one wins".

## D28 2026-11-23 No controlled ambiguity mark in ixml

The `*rule` mark for controlled ambiguity was removed.

## D29 2026-11-25 libxmq-lite is typescript

Compiled by tsc into esm, commonjs and .d.ts, with its own 0.x version.

## D30 2026-11-25 Iterative, not recursive

The parser, the dom building and the printer are iterative, so they accept the same 10000
levels as C and Java and give the same error at 10001.

## D31 2026-11-25 The javascript port follows Java

The javascript parser, printer and json conversion are ported from Java; code that does
not read line for line names the Java method it replaces.

## D32 2026-11-25 The xml parser namespace lookup is no longer quadratic in the depth

The forked xml parser walked all ancestors to find a prefix (9.5 s for 50000 levels). C and
Java now visit only the open elements that declare namespaces, with the same result (0.015 s).

## D33 2026-11-25 Freeing and moving the nodes of a dom is no longer recursive

Freeing a dom and setting the document of moved nodes recursed and overflowed the stack on
deep trees. Both walks are iterative now in C and Java (`test_deep_dom`).

## D34 2026-11-26 C is the source of truth

A bug found anywhere is fixed in C first, then ported to Java and javascript.

## D35 2026-11-26 A forced input type that does not match the content is an error with a message

`xmq --xmq FILE` on xml or json content failed silently; C now prints `xmq: FILE: expected
xmq source`. Java ported the content detection, so the forced type selects the parser.

## D36 2026-11-27 Html rendering in javascript

`renderHtml` gives the colored `<pre>`, `renderHtmlStyle` the css and `page: true` the
whole page, in all themes; an invalid theme throws.

## D37 2026-11-29 Entity expansion follows libxml2

Loops are rejected, 19 nested entities and 1 MB amplification are the limits, and the
messages are those of C.

## D38 2026-11-29 The 32 bit windows build is soon deprecated

It builds and passes its tests, but gets no installer; the supported windows build is 64
bit.

## D39 2026-12-02 typescript.ixml parses all of TypeScript

Like `java.ixml` parses Java, with a `typescript.xslq` cleanup for the api page.

## D40 2026-12-02 No automatic semicolon insertion in typescript.ixml

Not even partly: a statement must end with `;`, and `return⏎x;` parses as `return x;`.

## D41 2026-12-02 Undeclared entity references are kept

They stay references in xmq and its DOM, and are filled by `replace-entity`; template
slots rely on it. Only xml with no external subset treats them as an error.

## D42 2026-12-02 libxmq-lite is a small library for editors, without a DOM

It parses xmq and embedded xml into an opaque `XMQDoc` and prints, renders, tokenizes and
converts it to json, with output byte for byte that of C; no dependencies.

## D43 2026-12-02 The namespace href of libxml2 is called uri

The forked dom and the Java api call the namespace uri `uri`, not `href`. Functions that
look a declaration up by uri keep the libxml2 name: upstream `ns->href` is `ns->uri` here.

## D44 2026-12-02 Embedded xml and html are optional in the specification

An xmq implementation does not have to parse embedded xml or html, and the json node was
dropped from the specification.

## D45 2026-12-03 Embedded xml keeps the comments and pis before its root element

In C, Java and javascript; the xml declaration and the doctype of the fragment are still
dropped.

## D46 2026-12-03 A token and a color for embedded xml

An embedded xml fragment is the token `embedded_xml` with the new grey color `XML` (index
13, so `FG` and `BG` are now 14 and 15), in C, Java and javascript.

## D47 2026-12-03 libxmq for javascript is the C libxmq in wasm

The typescript port is `libxmq-lite`; `libxmq` wraps all of xmq.h, loaded with `await
xmqInit()`. Handles are freed with the free functions or `using`; a finalizer is a safety net.

## D48 2026-12-03 Files, examples and the converter page of the wasm libxmq

In node the wasm libxmq reads and writes real files; in a browser the code passes buffers
and loaders. Node examples are in `examples/libxmq`; the converter page uses the package.

## D49 2026-12-03 The functions that xmq.h only declared

They are implemented and `xmqLoggingXMQ` is removed. `xmqChangePrefix` returns the prefix
chosen, with a counter if taken; `xmqParseReader` has no reader_state; fd functions are C only.

## D50 2026-12-04 The conventions of the wasm wrapper

C return values are the errors; only programming errors throw. A buffer is one string or
Uint8Array, an out parameter `XMQOut { value }`, int64_t a bigint, user_data any value.
A parameter may be null when xmq.h says NULL; node handles are new objects (`.pointer`).
