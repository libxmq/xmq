# libxmq-lite

A small library for editors and pages that support [xmq](https://libxmq.org), in
javascript with typescript types, for the browser and node. It can:

- parse xmq, with the same error messages as the `xmq` command line and the offset of the
  error in the text, also xmq with embedded xml (`<b>x</b>`) and so xml itself,
- format xmq (pretty or compact), like `xmq FILE :to-xmq`,
- syntax color xmq as html, formatted or the text as it was written,
- split xmq into tokens for the syntax coloring of an editor,
- convert xmq to a javascript value with the json conventions of `xmq :to-json`.

It is a port of the Java implementation of libxmq and gives the same output as the C
`xmq`. It has no dependencies and needs no DOM. It is not a library for xml work: the
parsed document is opaque, there is no api to walk, change or create a document, and it
reads only xmq (xml as embedded xml). For all of libxmq (xml, html, json and yaml, ixml,
xslt and xsd) use the package `libxmq`, the C library compiled to wasm.

```js
import { parse, print, toJson, tokens, XMQParseError } from "libxmq-lite";

const doc = parse("car { model = Volvo year = 1999 }");

// car {
//     model = Volvo
//     year  = 1999
// }
console.log(print(doc));
// The to-xmq options of xmq: indent, escapeNewlines, escapeNon7bit, escapeTabs,
// preferDoubleQuotes, and compact: car{model=Volvo year=1999}
console.log(print(doc, { indent: 2 }));

// { _: "car", model: "Volvo", year: 1999 }, the value of the json of xmq :to-json.
const car = toJson(doc);

// The tokens: [{ kind: "element_name", start: 0, end: 3, line: 1, column: 1 }, ...]
for (const t of tokens("car { model = Volvo }")) console.log(t.kind, t.start, t.end);

try
{
    parse("a = (x)", { source: "my.xmq" });
}
catch (e)
{
    // my.xmq:1:6: error: compound may only contain quotes and entities
    // a = (x)
    //      ^
    // e.offset is 5, the index of x in the text.
    if (e instanceof XMQParseError) console.log(e.message, e.offset);
}
```

## Install

```sh
npm install libxmq-lite
```

Or build the package from the libxmq sources (needs node and npm):

```sh
make libxmq_lite_package    # build/libxmq_lite/libxmq-lite-<version>.tgz
npm install /path/to/xmq/build/libxmq_lite/libxmq-lite-<version>.tgz
```

The package has a version of its own, 0.x for now. 0.2.0 is the first version
published as `libxmq-lite`; the older versions of `libxmq` on npm (0.1.0) were a
different library, with a DOM.

It is an es module package with a commonjs build next to it (`import` and `require`
both work), and the typescript types. It needs node 18 or a browser with es modules.

## In a browser

With a bundler, import `libxmq` as usual. Without one, serve the package files and map
the name with an import map:

```html
<script type="importmap">
{ "imports": { "libxmq-lite": "./libxmq-lite/esm/index.js" } }
</script>
<script type="module">
import { parse, renderHtml, renderHtmlStyle, tokenizeHtml } from "libxmq-lite";

// The colors, once for the page, for a light or dark background.
const style = document.createElement("style");
style.textContent = renderHtmlStyle();
document.head.appendChild(style);
// Formatted and colored.
document.getElementById("code").innerHTML = renderHtml(parse("car { model = Volvo }"));
// The text as it was written, colored.
document.getElementById("source").innerHTML = tokenizeHtml("car { model = Volvo } // A car.");
</script>
```

`examples/javascript` in the libxmq sources has an editor page: it colors the xmq as you
type, formats it, shows the json and the token at the cursor, and selects the character of
a syntax error; and a page that converts xml or xmq to xmq as you type, `to_xmq.html`
(`node examples/javascript/serve.mjs`). The tests run them in firefox.

## Embedded xml

Like the `xmq` command line, `parse` reads an xml fragment in xmq, eg
`page { <b>bold</b> }`, with the xml parser of C (a port of libxml2), ported. The fragment
ends with the end tag of its first element. It is parsed as an xml document: an xml
declaration, a doctype (the internal subset declares entities), comments and processing
instructions may come before the element. The comments and processing instructions are
added to the document before the element, the xml declaration and the doctype are
dropped. The whitespace-only
text between elements is dropped (libxml2 NOBLANKS), and a cdata section is text. Nothing
is validated, but the fragment must be well formed, otherwise the error is `error parsing
xml` at its `<` (the details of the xml parser are not shown, as in C). Since a text that
starts with `<` is a fragment, xml text parses too: `print(parse(xml))` converts xml to
xmq. It is the xmq of the embedded xml, which keeps the text as it is; `xmq file.xml`
reads the file as xml and trims the indentation of text. A comment or pi after the root
element is an error, as in C. Like C, the end of the fragment is found by counting tags
while skipping quoted strings, also in text: `<p>don't</p>` is not closed.

## Api

- `parse(xmq, options?)`: an `XMQDoc`. Options: `source` (the name in error messages).
  Throws `XMQParseError` with `code`, `line`, `column`, `offset` (the UTF-16 index of the
  error in the text), `source` and the message of the C xmq.
- `print(doc, options?)`: the document as xmq, without a final newline. Options: `indent`,
  `escapeNewlines`, `escapeNon7bit`, `escapeTabs`, `preferDoubleQuotes`, and `compact`
  for the compact form on one line (`xmq :to-xmq --compact`).
- `renderHtml(doc, options?)`: the document as syntax colored xmq in html, the same as
  `xmq FILE :render-html --nostyle`: a `<pre class="xmq xmq_auto">` with every part in an
  element of its kind (`<xmqEN>` element name, `<xmqEK>` key, `<xmqEKV>` value, `<xmqAK>`
  attribute, `<xmqQ>` quote, `<xmqE>` entity, `<xmqC>` comment...). Options: those of
  `print`, `theme` (the colors, like `--theme=`, eg `"EN=#ff0000:EK=#00ff00_B"`), `bg`
  (`"auto"` follows the browser, `"dark"`, `"light"`), `id` and `class` of the pre, and
  `page: true` for a whole html page with the style sheet, like `xmq FILE :render-html`.
- `renderHtmlStyle(options?)`: the css of the colors for `renderHtml` and
  `tokenizeHtml` (`render-html --onlystyle`), for the dark and the light background. Add
  it once to the page.
- `tokenizeHtml(xmq, options?)`: the xmq text syntax colored without formatting, the
  same as `xmq FILE :tokenize --type=html`: the text exactly as it was written, its tokens in
  the elements of `renderHtml`. Options: `source`, `theme`, `bg`, `id` and `class`. Throws
  `XMQParseError` for a syntax error, and `Error` for xml, html or json text.
- `tokens(xmq, options?)`: the tokens of the text, the same as `xmq FILE :tokenize
  --type=debugtokens`: every part of the text in order, whitespace and comments included,
  as `{ kind, start, end, line, column }`. `start` and `end` are UTF-16 indexes (the
  positions of an editor), `line` and `column` those of the error messages. The kinds are
  the names of debugtokens, eg `element_name`, `element_key`, `element_value_text`,
  `quote`, `comment`, `whitespace` (the type `XMQTokenKind`). Throws `XMQParseError`.
- `toJson(doc, options?)`: the document as a javascript value. Options: `onWarning`.
- `ParseErrorCode`, `parseErrorToString(code)`: the error codes and texts of C.

`print`, `renderHtml` and `toJson` throw a `TypeError` for anything that is not a
document made by `parse`.

A document keeps what the xmq holds: several nodes at the top (`a = 1 b = 2`), entity
references (`&nbsp;`), comments, processing instructions, the doctype, attributes
without a value, and the namespace prefixes as they were written.

`toJson` builds the javascript objects and arrays directly, with the conventions of `xmq
to-json`: the root element name is `_`, an attribute `x` is `_x`, repeated names get `[0]`,
`[1]`..., text between elements is `|`, a comment `//`, an array is an element with the
attribute `A`. Numbers, `true`, `false` and `null` become javascript values unless the
element has the attribute `S`. Where xmq prints something that is not one json value, the
value is: a comment, text or entity at the top or in an array is an object of its own,
eg `{ "//": "comment" }`, and several values at the top (eg a processing instruction
before the root element) are an array. As javascript objects: a key that looks like an
array index (eg `"12"`, possible through the `_` attribute) comes first in the object,
two equal keys (an element `_x` and an attribute `x`) keep the last value, and a large
integer loses precision like any javascript number.

## Differences from the C and Java libxmq

- `parse` does not check the doctype (C and Java report "doctype could not be parsed"),
  and the printer prints the declarations of the internal subset each on its own line like
  C, but as they were written, not in the normalized form of libxml2.
- `parse` reads any text as xmq. The command line `xmq --xmq` first checks that the text
  looks like xmq and rejects xml or json (`expected xmq source`).

## Not included

- Reading html, json, yaml or clines (xml only as embedded xml), and printing anything but
  xmq, html and json.
- Walking, changing or creating a document, entity expansion, ixml, xslt, xsd and the
  command line itself.
- Coloring for a terminal (ansi) or tex (`render-terminal`, `render-tex`,
  `tokenize --type=terminal|tex`). The html coloring is included.
