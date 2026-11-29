# libxmq for javascript

A small part of [libxmq](https://libxmq.org) in javascript, with typescript types, for
the browser and node:

- parse xmq into a W3C DOM document,
- print a DOM as xmq, pretty or compact, also the DOM of the page that a browser loaded
  from html,
- syntax color xmq as html, pretty printed from a DOM or the text as it was written,
- convert a DOM to a javascript value with the json conventions of xmq,
- expand the entities declared in the doctype of the xmq.

It is a port of the Java implementation of libxmq and gives the same result as the
`xmq` command line, also the same error messages. It has no runtime dependencies.

```js
import { parse, print, toJson, XMQParseError } from "libxmq";

// In a browser the DOM of the browser is used.
const doc = parse("car { model = Volvo }");

// Node has no DOM of its own, pass a DOMImplementation, eg from @xmldom/xmldom.
import { DOMImplementation } from "@xmldom/xmldom";
const doc2 = parse("car { model = Volvo }", { dom: new DOMImplementation() });

// A Document has one root element: several elements need an implicit root element,
// like xmq --root=list: <list><a>1</a><b>2</b></list>
const doc3 = parse("a = 1 b = 2", { root: "list" });

// car {
//     model = Volvo
// }
console.log(print(doc));
// The to-xmq options of xmq: indent, escapeNewlines, escapeNon7bit, escapeTabs,
// preferDoubleQuotes.
console.log(print(doc, { indent: 2 }));

// In a browser: the page as xmq, trimmed like xmq page.html.
console.log(print(document));

// { _: "car", model: "Volvo" }, the value of the json of xmq to-json.
const car = toJson(doc);

try
{
    parse("a = (x)", { source: "my.xmq" });
}
catch (e)
{
    // my.xmq:1:6: error: compound may only contain quotes and entities
    // a = (x)
    //      ^
    if (e instanceof XMQParseError) console.log(e.message);
}
```

## Install

```sh
npm install libxmq
```

Or build the package from the libxmq sources (needs node and npm):

```sh
make libxmq_js_package                              # build/libxmq_js/libxmq-<version>.tgz
npm install /path/to/xmq/build/libxmq_js/libxmq-<version>.tgz
```

The package has a version of its own, 0.x while it covers only a part of the api of the
C and Java libxmq.

It is an es module package with a commonjs build next to it (`import` and `require`
both work), and the typescript types. It needs node 18 or a browser with es modules.

## In a browser

The library uses the DOM of the browser: `parse` creates the document with
`document.implementation` and parses embedded xml with the `DOMParser` of the browser.
With a bundler, import `libxmq` as usual. Without one, serve the package files and map
the name with an import map:

```html
<script type="importmap">
{ "imports": { "libxmq": "./libxmq/esm/index.js" } }
</script>
<script type="module">
import { parse, print } from "libxmq";
console.log(print(document));
</script>
```

Syntax colored xmq in a page, with the colors of xmq for a light or dark background:

```js
import { parse, renderHtml, renderHtmlStyle, tokenizeHtml } from "libxmq";

const style = document.createElement("style");
style.textContent = renderHtmlStyle();
document.head.appendChild(style);
document.getElementById("code").innerHTML = renderHtml(parse("car { model = Volvo }"));
// Or the text as it was written, colored, eg for an editor:
document.getElementById("source").innerHTML = tokenizeHtml("car { model = Volvo } // A car.");
```

`examples/javascript` in the libxmq sources is a page that parses xmq as you type,
shows it syntax colored, as xmq, xml and json, and prints itself (`node examples/javascript/serve.mjs`).
The tests run it in firefox.

## Api

- `parse(xmq, options?)`: a new Document. Options: `dom` (the DOM implementation, the
  browser's by default), `source` (the name in error messages), `xmlParser` (for
  embedded xml), `root` (the implicit root element). Throws `XMQParseError` (with `code`,
  `line`, `column`, `source` and the message of the C xmq) or `XMQDomError`.
- `print(node, options?)`: the node as xmq, without a final newline. Options: `indent`,
  `escapeNewlines`, `escapeNon7bit`, `escapeTabs`, `preferDoubleQuotes`, `trim`, and
  `compact` for the compact form on one line, eg `car{model=Volvo year=1999}` (`xmq
  to-xmq --compact`).
- `renderHtml(node, options?)`: the node as syntax colored xmq in html, the same as `xmq
  FILE render-html --nostyle`: a `<pre class="xmq xmq_auto">` with every part in an
  element of its kind (`<xmqEN>` element name, `<xmqEK>` key, `<xmqEKV>` value, `<xmqAK>`
  attribute, `<xmqQ>` quote, `<xmqE>` entity, `<xmqC>` comment...). Options: those of
  `print`, `theme` (the colors, like `--theme=`, eg `"EN=#ff0000:EK=#00ff00_B"`), `bg`
  (`"auto"` follows the browser, `"dark"`, `"light"`), `id` and `class` of the pre, and
  `page: true` for a whole html page with the style sheet, like `xmq FILE render-html`.
- `renderHtmlStyle(options?)`: the css of the colors for `renderHtml` and
  `tokenizeHtml` (`render-html --onlystyle`), for the dark and the light background. Add
  it once to the page.
- `tokenizeHtml(xmq, options?)`: the xmq text syntax colored without pretty printing, the
  same as `xmq FILE tokenize --type=html`: the text exactly as it was written, its tokens in
  the elements of `renderHtml`. It needs no DOM, embedded xml is colored as a value.
  Options: `source` (the name in error messages), `theme`, `bg`, `id` and `class`. Throws
  `XMQParseError` for a syntax error, and `Error` for xml, html or json text.
- `toJson(node, options?)`: the node as a javascript value. Options: `trim`, `onWarning`.
- `xmqToJson(xmq, options?)`: `toJson(parse(xmq, options), options)`.
- `tokenize(xmq, "debugtokens" | "debugcontent", source?)`: the same text as `xmq
  tokenize --type=debugtokens` and `--type=debugcontent`.
- `expandEntities(doc, options?)`: expand the entities declared in the doctype, like `xmq
  FILE expand-entities`. The document is changed: a reference to an entity of the internal
  subset (`!DOCTYPE = 'r [<!ENTITY logo "<b>xmq</b>">]'` and `&logo;`), also in an
  attribute value, becomes its replacement text parsed as xml content, in the namespaces
  in scope at the reference. References inside it are expanded too. Character references,
  undeclared entities and external entities are kept. The limits of C (libxml2): a loop,
  more than 19 nested entities or too much amplification is an error. Options: `source`
  (the name in the messages, default the source of parse), `onWarning` (the warnings of
  the xml parser, eg an undefined namespace prefix, as xmq prints them). Throws
  `XmlParseError`, whose message is the one xmq prints after `xmq: `, eg `Detected an
  entity reference loop`, and whose `context` is the full report with the line and a `^`.
  The xml parser is a port of the one of C and Java (a fork of libxml2), so the result and
  the messages are the same. A document without a doctype that `parse` read is not changed.
- `entityName(node)`, `attrParts(attr)`, `doctypeText(doctype)`: what parse remembered
  that a W3C DOM cannot hold, see below.
- `ParseErrorCode`, `parseErrorToString(code)`: the error codes and texts of C.

The typescript types come with the package (es module and commonjs). They use the DOM
types of typescript (`"lib": ["dom"]` in tsconfig.json). Another DOM implementation,
eg @xmldom/xmldom, has types of its own: `dom` takes any object with `createDocument` and
`createDocumentType`, `parse` returns the document type of that implementation, and
`print` and `toJson` take any node (`DOMNodeLike`).

Printing trims the whitespace like the xmq command line does when it reads xml or html
(the default `--trim`): the text nodes with only whitespace are skipped and the incidental
indentation is removed from the text and the comments. The DOM is not changed. A document
that `parse` made is printed untrimmed, as C never trims xmq; the option `trim: true` or
`trim: false` decides it yourself.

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

- A W3C DOM cannot store entity references. A named entity such as `&nbsp;` is kept as
  a text node of its own whose text is the entity, and the library remembers these nodes
  (`entityName(node)`), so printing writes them back as entities. Likewise the attribute
  values that contain entities or have no value (`attrParts(attr)`) and the full doctype
  (`doctypeText(doctype)`). Cloning the nodes or calling `normalize()` loses this, the
  nodes are then plain text.
- A W3C Document can only have one root element and no text outside of it, `parse`
  throws an `XMQDomError` for such xmq. Give the `root` option, an implicit root element
  like `--root` of the command line. As in C, the implicit root is only created when the
  first node is an element: after a leading comment or quote, or for xmq that is only a
  quote, it still throws `XMQDomError`.
- A namespace prefix that is never declared, eg `p:a` without `xmlns:p`, gives an element
  named `p:a` without a namespace.
- `parse` does not check the doctype (C and Java report "doctype could not be parsed").
  `expandEntities` parses it, a bad doctype is then an `XmlParseError` with the message
  that C prints before "doctype could not be parsed".
- Embedded xml (`<b>bold</b>` in xmq) is parsed with a DOMParser: the one of the browser,
  or the `xmlParser` option. Without one it is an error.
- An element can only have an attribute once in a W3C DOM, the last one wins:
  `a(x=1 x=2)` prints as `a(x = 2)`, C keeps and prints both.
- A W3C DOM has no internal subset of the doctype. The printer prints the declarations
  of the doctype text that parse read, each on its own line like C, but as they were
  written, not in the normalized form of libxml2.
- A browser builds another DOM from html than the html parser of C: it adds `head`,
  `body` and `tbody`, it gives `<input disabled>` an empty value (printed `disabled`, C
  prints `disabled = disabled`), and C adds a doctype when there is none. The printer
  prints the DOM it gets, the same as C prints the same DOM.
- A cdata section is text: print and toJson merge it with the text next to it, like C
  reads xml (xmq has no cdata).
- Embedded xml is parsed by the DOMParser that parse uses, so the result depends on it:
  the one of a browser is a strict xml parser that knows the entities of the doctype (eg
  `&copy;` with an xhtml doctype), the one of @xmldom/xmldom keeps an undeclared entity
  such as `&nbsp;` as text. A browser reports a bad fragment with a `parsererror`
  document, parse then throws the error of C (`error parsing xml`).
- `parse` reads any text as xmq. The command line `xmq --xmq` first checks that the text
  looks like xmq and rejects xml or json (`expected xmq source`); parse reads `<b>x</b>`
  as an embedded xml element.

## Not included

- Coloring for a terminal (ansi) or tex (`render-terminal`, `render-tex`,
  `tokenize --type=terminal|tex`). The html coloring is included.
- Reading xml, html, json, yaml or clines text: give parse xmq, or let the browser (or a
  DOM library) read the xml or html and print or convert that DOM.
- `--no-merge` (character entities are always merged into the text), `replace-entity`,
  `substitute-entity`, ixml, xslt, xsd and the command line itself.
