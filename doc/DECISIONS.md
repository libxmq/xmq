# Decisions

Design decisions and important changes (eg a performance problem or a change of
behaviour, in particular in code forked from libxml2 and libxslt), so that they are not
reopened. Each is at most three lines. See doc/HISTORY.md for when and why they were made.

## D1 The dom is the caller's

The javascript api is typed for any W3C DOM, and the library has no runtime dependencies.
(Replaced by D23.)

## D2 Parse into a DOM

Parse xmq into a DOM, not into a tree of javascript objects. (Replaced by D23.)

## D3 The javascript library is typescript

Compiled by tsc into esm, commonjs and .d.ts, with its own 0.x version.

## D5 An implicit root

`parse(xmq, {root})`, where `root` adds an implicit root element like `--root`; no parse
into a DocumentFragment. (Replaced by D23.)

## D6 Print any W3C DOM

`print(dom)` prints any W3C DOM as it is, trimmed like C reads xml and html, and never
changes it. (Replaced by D23.)

## D7 The browser example sets no parser

The browser parses html and xml. (Replaced by D23.)

## D8 toJson builds objects

`toJson` builds javascript objects, not json text. (Replaced by D23.)

## D9 Iterative, not recursive

The parser, the dom building and the printer are iterative, so they accept the same 10000
levels as C and Java and give the same error at 10001.

## D10 A cdata section is text

Merged with the text around it. (Replaced by D23.)

## D11 Entity expansion follows libxml2

Loops are rejected, 19 nested entities and 1 MB amplification are the limits, and the
messages are those of C.

## D12 C is the source of truth

A bug found anywhere is fixed in C first, then ported to Java and javascript.

## D13 Entities are text nodes

Marked in a WeakSet and printed back as entities. (Replaced by D23.)

## D14 The javascript port follows Java

The javascript parser, printer and json conversion are ported from Java; code that does
not read line for line names the Java method it replaces.

## D15 Html rendering in javascript

`renderHtml` gives the colored `<pre>`, `renderHtmlStyle` the css and `page: true` the
whole page, in all themes; an invalid theme throws.

## D16 expandEntities ports Java

The Java xml parser and entity expander are ported; the DOMParser of the browser is not
used. (Replaced by D23.)

## D17 The 32 bit windows build is soon deprecated

It builds and passes its tests, but gets no installer; the supported windows build is 64
bit.

## D18 typescript.ixml parses all of TypeScript

Like `java.ixml` parses Java, with a `typescript.xslq` cleanup for the api page.

## D19 The TypeScript examples

`examples/typescript/<name>/<Name>.ts`, built with tsc and run with node, like
`examples/java`. (Replaced by D23.)

## D20 Only some Java examples are ported to TypeScript

Those that map onto the TypeScript api. (Replaced by D23.)

## D21 No automatic semicolon insertion in typescript.ixml

Not even partly: a statement must end with `;`, and `return⏎x;` parses as `return x;`.

## D22 Undeclared entity references are kept

They stay references in xmq and its DOM, and are filled by `replace-entity`; template
slots rely on it. Only xml with no external subset treats them as an error.

## D23 libxmq-lite is a small library for editors, without a DOM

It parses xmq and embedded xml into an opaque `XMQDoc` and prints, renders, tokenizes and
converts it to json, with output byte for byte that of C; no dependencies.

## D24 Embedded xml keeps the comments and pis before its root element

In C, Java and javascript; the xml declaration and the doctype of the fragment are still
dropped.

## D25 A token and a color for embedded xml

An embedded xml fragment is the token `embedded_xml` with the new grey color `XML` (index
13, so `FG` and `BG` are now 14 and 15), in C, Java and javascript.

## D26 libxmq for javascript is the C libxmq in wasm

The typescript port is `libxmq-lite`; `libxmq` wraps all of xmq.h, loaded with `await
xmqInit()`. Handles are freed with the free functions or `using`; a finalizer is a safety net.

## D27 Files, examples and the converter page of the wasm libxmq

In node the wasm libxmq reads and writes real files; in a browser the code passes buffers
and loaders. Node examples are in `examples/libxmq`; the converter page uses the package.

## D28 The functions that xmq.h only declared

They are implemented and `xmqLoggingXMQ` is removed. `xmqChangePrefix` returns the prefix
chosen, with a counter if taken; `xmqParseReader` has no reader_state; fd functions are C only.

## D29 The xml parser namespace lookup is no longer quadratic in the depth

The forked xml parser walked all ancestors to find a prefix (9.5 s for 50000 levels). C and
Java now visit only the open elements that declare namespaces, with the same result (0.015 s).

## D30 Freeing and moving the nodes of a dom is no longer recursive

Freeing a dom and setting the document of moved nodes recursed and overflowed the stack on
deep trees. Both walks are iterative now in C and Java (`test_deep_dom`).

## D31 A forced input type that does not match the content is an error with a message

`xmq --xmq FILE` on xml or json content failed silently; C now prints `xmq: FILE: expected
xmq source`. Java ported the content detection, so the forced type selects the parser.

## D32 The namespace href of libxml2 is called uri

The forked dom and the Java api call the namespace uri `uri`, not `href`. Functions that
look a declaration up by uri keep the libxml2 name: upstream `ns->href` is `ns->uri` here.
