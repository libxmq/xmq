# libxmq

The C library [libxmq](https://libxmq.org) compiled to WebAssembly, with the api of
`xmq.h`, for the browser and node, with typescript types. It reads and writes xmq, xml,
html, json, yaml and clines, runs ixml grammars, xslt 1.0 and xsd 1.0 (the libxml2 and
libxslt ports of libxmq), and evaluates xpath, with the same output and the same error
messages as the `xmq` command line, because it is the same C code.

For an editor that only needs to parse, format and syntax color xmq, the much smaller
pure typescript package [libxmq-lite](https://www.npmjs.com/package/libxmq-lite) may be
enough.

```js
import { xmqInit, xmqOf, xmqGetRootNode, xmqGetName, xmqNewQuery, xmqGetString, xmqFreeQuery, xmqFreeDoc,
         XMQ_OK } from "libxmq";

await xmqInit();

const { rc, doc } = xmqOf("car { model = Volvo year = 1999 }");
if (rc === XMQ_OK)
{
    console.log(xmqGetName(xmqGetRootNode(doc)));   // car
    const { query } = xmqNewQuery(doc, null);
    console.log(xmqGetString(query, "/car/model").string);   // Volvo
    xmqFreeQuery(query);
}
xmqFreeDoc(doc);
```

## Install

```sh
npm install libxmq
```

Or build the package from the libxmq sources (needs emscripten, node and npm):

```sh
make && make libxmq_wasm   # build/libxmq_wasm/package
```

It is an es module package with a commonjs build next to it (`import` and `require` both
work). It needs node 18 or a browser with WebAssembly and BigInt. The wasm file is about
1.1 MB, 400 KB compressed.

## Loading

Every function needs the wasm module, so `await xmqInit()` once before anything else; a
call before it throws `call await xmqInit() before using the library`. Calling it again
returns the same promise.

- In node, `xmqInit()` loads `libxmq.wasm` from the package.
- In a browser, `xmqInit()` fetches `libxmq.wasm` next to the `esm` directory of the
  package, so serve the whole package. Or give the url, eg
  `xmqInit("/assets/libxmq.wasm")`, or the bytes of the file
  (`xmqInit(new Uint8Array(...))`). A bundler can ship the file as an asset, eg with vite
  `import wasmUrl from "libxmq/libxmq.wasm?url"` and `xmqInit(wasmUrl)`.
- Without a bundler, map the name with an import map:

```html
<script type="importmap">
{ "imports": { "libxmq": "./libxmq/esm/index.js" } }
</script>
<script type="module">
import { xmqInit, xmqOf, xmqNewOutputSettings, xmqSetOutputFormat, xmqSetupPrintMemory,
         xmqPrint, xmqFreeOutputSettings, xmqFreeDoc, XMQ_CONTENT_XML } from "libxmq";

await xmqInit();
const { doc } = xmqOf("car { model = Volvo }");
const os = xmqNewOutputSettings().settings;
xmqSetOutputFormat(os, XMQ_CONTENT_XML);
const out = { value: null };
xmqSetupPrintMemory(os, out);
xmqPrint(doc, os);
document.getElementById("xml").textContent = out.value;
xmqFreeOutputSettings(os);
xmqFreeDoc(doc);
</script>
```

## The api is xmq.h

Every function of `xmq.h` has the same name and the same parameters, in the same order,
so the [C api](https://libxmq.org/c-api.html) and its examples apply; the
[TypeScript api](https://libxmq.org/typescript-api.html) lists the javascript
signatures. Import the functions by name, eg `import { xmqOf } from "libxmq"`. The
types of C become:

| C | javascript |
|---|---|
| `const char *` | a string, `null` for NULL where the C doc allows it |
| `char *` result (the caller frees) | a string, the wrapper frees the C string |
| `const char *start, const char *stop` | one parameter `buffer`: a string (as UTF-8) or an `Uint8Array` |
| `const char *text, size_t len` | one string |
| `bool`, `int`, `double`, `size_t` | boolean, number |
| `int64_t` | bigint |
| an enum | its constants with the C names, eg `XMQ_CONTENT_XML` |
| `XMQDoc *`, `XMQNode *`... | a handle object, `null` for NULL |
| `XMQStatus f(..., XMQDoc **doc)` | the result `{ rc, doc }` (rc is the returned status): a last out parameter of a handle or a `char **` becomes a field named after its type (`doc`, `node`, `attr`, `selection`, `xslt`, `xsd`, `settings`, `callbacks`, `state`, `lc`, `string`); the getters give `{ rc, string }`, `{ rc, int }`, `{ rc, long }` (a bigint) or `{ rc, double }`, the value is null unless rc is `XMQ_OK` |
| `XMQNS` | `NS_NONE`, `NS_PARENT`, `NS_HERE(uri)`, `NS_ANCESTOR(uri)` |
| `XMQAttrList` | `{ array: [{ name, value }, ...] }` |
| other `char **`, `size_t *`, `XMQNode **` out parameters | an object `{ value }` that receives the value |
| a callback and its `void *user_data` | a javascript function and any javascript value |
| `XMQWriter` | `{ writer_state, write(writer_state, text) }` |

Three functions differ a little more:

- `xmqSetupPrintMemory(os, out)`: the next `xmqPrint` (or `xmqTokenizeBuffer`) sets
  `out.value` to the printed text.
- `xmqSaveXsltResult(xslt, result, len)` returns an `Uint8Array`, because the encoding
  of the `xsl:output` may be UTF-16. Decode it with a `TextDecoder`.
- `xmqLinePrintf` and `xmqLineVPrintf` are not included: C variable arguments cannot be
  made in javascript. Build a document and use `xmqLineDoc`.

## Memory

A document, output settings, a selection, a parse state, parse callbacks, a line
config, a compiled stylesheet and a compiled schema hold C memory. Free them with the
free function of `xmq.h` (`xmqFreeDoc`, `xmqFreeOutputSettings`, `xmqFreeSelection`...),
or with `using` (they have `[Symbol.dispose]`; `using` needs typescript 5.2 or a runtime
that has it, eg node 24). Freeing twice, or freeing `null`, does
nothing. If a handle is never freed, a `FinalizationRegistry` frees it when it is
garbage collected; that is a safety net, since the garbage collector does not know how
much C memory a handle holds.

```js
{
    using sel = xmqSelect(doc, "/car/*").selection;
    const node = { value: null };
    while (xmqSelectionNext(sel, node)) console.log(xmqGetName(node.value));
}   // the selection is freed here
```

A node or an attribute belongs to its document: the node handle keeps the document handle
alive, and using a node after its document is freed throws. Each call returns a new
handle object, so compare two nodes with `a.pointer === b.pointer`, not `a === b`.

## Errors

The functions return what the C functions return: a status (`XMQ_OK` or an error), `false`
or `null`, and the message is read as in C, eg with `xmqDocError(doc)`. A programming error
throws: a call before `xmqInit`, a handle of the wrong type (`TypeError`), or a freed
handle. An exception thrown by your callback is caught before it reaches C, the callback
returns stop (or failure) to C, and the exception is thrown again when the C function
returns, so C cleans up first.

## Examples

More examples, in TypeScript, are in
[examples/libxmq](https://github.com/libxmq/xmq/tree/master/examples/libxmq): ports of the C
examples, json/xml/yaml conversion, xslt, xsd and a browser page. The
[playground](https://libxmq.org/playground.html) of the web site uses this package in the
browser.

Parse xml and print it as json:

```js
import { xmqInit, xmqNewDoc, xmqParseBufferWithType, xmqDocError, xmqNewOutputSettings,
         xmqSetOutputFormat, xmqSetupPrintMemory, xmqPrint, xmqFreeOutputSettings,
         xmqFreeDoc, XMQ_OK, XMQ_CONTENT_XML, XMQ_CONTENT_JSON } from "libxmq";

await xmqInit();
const { doc } = xmqNewDoc();
if (xmqParseBufferWithType(doc, "<car><model>Volvo</model></car>", null, XMQ_CONTENT_XML, 0) !== XMQ_OK)
{
    throw new Error(xmqDocError(doc));
}
const os = xmqNewOutputSettings().settings;
xmqSetOutputFormat(os, XMQ_CONTENT_JSON);
const json = { value: null };
xmqSetupPrintMemory(os, json);
xmqPrint(doc, os);
console.log(json.value);   // { "_": "car", "model": "Volvo" } on four lines
xmqFreeOutputSettings(os);
xmqFreeDoc(doc);
```

Build a document and visit nodes with xpath:

```js
import { xmqNewDoc, xmqAddRootElement, xmqAddElementWithAttrsOut, xmqAddKeyValue, xmqSelect,
         xmqSelectionNext, xmqFreeSelection, xmqGetAttr, xmqGetAttrValue, NS_NONE } from "libxmq";

const { doc } = xmqNewDoc();
const { node: cars } = xmqAddRootElement(doc, "cars", NS_NONE);
const { node: car } = xmqAddElementWithAttrsOut(doc, cars, "car", NS_NONE, { array: [{ name: "id", value: "1" }] });
xmqAddKeyValue(doc, car, "model", "Volvo", NS_NONE);
const { selection } = xmqSelect(doc, "//car");
const node = { value: null };
while (xmqSelectionNext(selection, node) && node.value !== null)
{
    console.log("car " + xmqGetAttrValue(xmqGetAttr(node.value, "id")));   // car 1
}
xmqFreeSelection(selection);
```

Run an ixml grammar:

```js
import { xmqNewDoc, xmqParseBufferWithType, xmqParseBufferWithIXML, xmqNewQuery, xmqGetString,
         XMQ_CONTENT_IXML } from "libxmq";

const grammar = xmqNewDoc().doc;
xmqParseBufferWithType(grammar, "date = year, -'-', month. year = ['0'-'9']+. month = ['0'-'9']+.", null, XMQ_CONTENT_IXML, 0);
const date = xmqNewDoc().doc;
xmqParseBufferWithIXML(date, "2026-12", grammar, 0);
console.log(xmqGetString(xmqNewQuery(date, null).query, "/date/month").string);   // 12
```

Transform with xslt and validate with xsd:

```js
import { xmqCompileXslt, xmqSetXsltParam, xmqTransform, xmqSaveXsltResult, xmqCompileXsd,
         xmqValidate, XMQ_OK } from "libxmq";

const { rc, xslt } = xmqCompileXslt(stylesheetDoc, {
    // xsl:import, xsl:include, document(), and doc() in XSLT 3.0: a parsed document, or null.
    loader: (user_data, uri) => loadDoc(uri),   // your function
    message_callback: (user_data, message) => console.log(message),
    // xsl:result-document of XSLT 3.0: text is an Uint8Array. Without it files are written.
    result_callback: (user_data, uri, result, text) => console.log(uri, new TextDecoder().decode(text)),
    // xsl:use-package of XSLT 3.0: parsed packages, in any format. They stay yours.
    packages: [packageDoc],
});
xmqSetXsltParam(xslt, "title", "Cars", false);
const result = xmqTransform(xslt, doc);
const text = new TextDecoder().decode(xmqSaveXsltResult(xslt, result.doc, null));

const { xsd } = xmqCompileXsd(schemaDoc, { message_callback: (ud, message, is_warning) => console.log(message) });
console.log(xmqValidate(xsd, doc) === XMQ_OK);
```

## Files

In node the functions of xmq.h that read and write files work on the real files, as in
C: `xmqParseFile`, `xmqParseFileWithType`, `xmqTokenizeFile`, the default loaders of
xslt (`xsl:import`, `xsl:include`, `document()`) and xsd (`xs:include`, `xs:import`),
`xsl:document` and `xsl:result-document`. `xmqInit` mounts the file system of the host into the wasm module,
and a relative path is relative to `process.cwd()` at the time of the call.

```js
const doc = xmqNewDoc().doc;
if (xmqParseFileWithType(doc, "cars.xml", null, XMQ_CONTENT_DETECT, 0) !== XMQ_OK) console.log(xmqDocError(doc));
const { xslt } = xmqCompileXslt(stylesheet, null); // xsl:import reads the files next to it
```

Nothing else is read or written by a stylesheet or a schema unless it is permitted:

```js
const { permissions } = xmqNewPermissions();
xmqPermitReading(permissions, "data");             // this directory and below it
xmqPermitWriting(permissions, "out");
const { xslt } = xmqCompileXslt(stylesheet, { permissions });
```

A browser has no file system: those functions find no files there. Read or fetch the
contents yourself, use the buffer functions, eg `xmqParseBufferWithType`, and give
xslt and xsd a `loader` that returns a parsed document for a uri (a loader must be
synchronous).

## Versions

The package has a version of its own; 1.0.0 is the first version of `libxmq` as the C
library in wasm. The older versions of `libxmq` on npm (0.0.1 and 0.1.0) were a different
javascript library, with a DOM. `xmqVersion()` gives the version of the C libxmq inside.
