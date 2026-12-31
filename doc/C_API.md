# The C api

The C api of libxmq follows sqlite (D105): every call that can fail returns an `XMQStatus`
and gives its object through an out-parameter, the message lives on a document, free
functions accept NULL, and the compiler warns when the status of an allocating or parsing
call is dropped.

```c
rc = f(..., &out);
if (rc != XMQ_OK) goto cleanup;
```

## Why sqlite and not an unwrap function

The earlier return structs (`XMQReturnDoc` etc) were meant to make it harder to miss a
status, but the value could still be used without looking at it. An idea that hid the
value behind an opaque `XMQPayload *` that only `xmqUnwrapDoc(rd, handler, user_data)`
could open borrows Rust's `Result`, but C has no support for it:

- a cast `(XMQDoc*)rd.payload` compiles, so it is a nudge, not a guarantee;
- the check moves instead of going away: after a handler that rejects, the caller still
  tests `if (!doc)`; only a handler that never returns (longjmp, exit) removes the test;
- a handler and `user_data` on every call, and a default handler in a library that calls
  `exit`, are unwelcome in servers and guis;
- returning a struct by value is awkward for some ffis (Python ctypes, wasm).

The sqlite form is the idiom C programmers already know from the most deployed C library,
has no callbacks, and an `int` plus out-parameters binds easily from other languages.

## The rules

- A function that allocates something the caller frees, or that can fail with a message,
  returns an `XMQStatus` and gives its result through an out-parameter.
- A function that returns a pointer into something that already exists (a node of a
  document, the content of a node) returns that pointer directly, eg `xmqSelectionNext`,
  `xmqGetContent`.
- The message of a failed parse is read with `xmqDocError(doc)`. `xmqOf` returns the
  document even when parsing fails, so that the message has somewhere to live; only on
  `XMQ_ERROR_OOM` is it NULL, and `xmqDocError(NULL)` returns "out of memory". An error
  that was only printed (eg by the xml parser) leaves `xmqDocError` NULL; the status is
  `xmqDocErrno(doc)`.
- The message of a failed xpath is on the selection, which `xmqSelect` returns also on
  `XMQ_ERROR_XPATH`: `xmqSelectionError(sel)`. The messages of a failed xslt compile are
  also in `xmqDocError(stylesheet)`, of a failed transform in `xmqDocError(doc)`.
- The message and the code of a failed XPath 3.1 expression are on the sequence, which `xmqSelect3` returns
  also on `XMQ_ERROR_XPATH`: `xmqSequenceError(seq)` and `xmqSequenceErrorCode(seq)`.
- Every free function accepts NULL, so one cleanup block works whatever was created.
- `XMQ_NODISCARD` (`[[nodiscard]]` for C23 and C++17, else `warn_unused_result` for gcc
  and clang) marks the functions that allocate or parse: the `xmqNew*` functions, `xmqOf`,
  the `xmqParse*` functions, `xmqSelect`, `xmqSelectRel`, `xmqSelect3`, `xmqSelect3Rel`, `xmqSequenceToDoc`, `xmqChangePrefix`, `xmqCompileXslt`,
  `xmqTransform`, `xmqCompileXsd` and `xmqValidate`. The node builders (`xmqAddElement`
  etc) are not marked, since gcc does not let a `(void)` cast silence the warning.
- The node builders come in pairs (D149): `xmqAddElement`, `xmqAddElementWithAttrs`,
  `xmqAddKeyValue`, `xmqAddKeyValueWithAttrs`, `xmqSetAttribute` and `xmqWrapContent` give no
  node, since most callers do not need it; `xmqAddElementOut` etc give it through their last
  parameter. `xmqAddRootElement` always gives the root.
- An out-parameter must not be NULL (`XMQ_ERROR_BAD_VALUE`), except the node of
  `xmqAddRootElement`, which may be NULL if not needed.
- The getters (`xmqGetString`, `xmqGetInt`, `xmqGetLong`, `xmqGetDouble`, `xmqGetNode`) read
  through an `XMQQuery` (D150), like the `Query` of Java: `xmqNewQuery(doc, base, &q)`, then
  `xmqGetString(q, xpath, &value)`, and `xmqFreeQuery(q)` frees every string the getters joined
  (the text children of an element). They need exactly one matching node, else
  `XMQ_ERROR_NOT_FOUND` or `XMQ_ERROR_TOO_MANY` (`NotFoundException`, `TooManyException`).
  Content that is not a number is `XMQ_ERROR_DECODING` (`DecodingException`), a number that does
  not fit `XMQ_ERROR_BAD_RANGE`, a bad xpath `XMQ_ERROR_XPATH` (`BadXPathException`). The value is
  written only on `XMQ_OK`, so a default survives `XMQ_ERROR_NOT_FOUND`. The message of the last
  failure is `xmqQueryError(q)` and the first error other than `XMQ_ERROR_NOT_FOUND` is
  `xmqQueryStatus(q)`, so many getters can be checked once; the document is never changed.
- The documentation of each function lists the statuses it returns. A check written
  `rc != XMQ_OK` treats a warning (`XMQ_WARNING_QUOTES_NEEDED`) as an error.

## The functions

| Before | Now |
|---|---|
| `XMQReturnDoc xmqNewDoc()` | `XMQStatus xmqNewDoc(XMQDoc **doc)` |
| `XMQReturnDoc xmqOf(s)` | `XMQStatus xmqOf(const char *s, XMQDoc **doc)` |
| `XMQOutputSettings *xmqNewOutputSettings()` | `XMQStatus xmqNewOutputSettings(XMQOutputSettings **settings)` |
| `XMQParseCallbacks *xmqNewParseCallbacks()` | `XMQStatus xmqNewParseCallbacks(XMQParseCallbacks **callbacks)` |
| `XMQParseState *xmqNewParseState(callbacks, settings)` | `XMQStatus xmqNewParseState(callbacks, settings, XMQParseState **state)`, `XMQ_ERROR_BAD_VALUE` instead of `exit(1)` for callbacks that are not set up |
| `XMQLineConfig *xmqNewLineConfig()` | `XMQStatus xmqNewLineConfig(XMQLineConfig **lc)` |
| `XMQReturnNode xmqAddRootElement(...)` | `XMQStatus xmqAddRootElement(..., XMQNode **node)` |
| `XMQReturnNode xmqAddElement(...)`, `xmqAddElementWithAttrs`, `xmqAddKeyValue`, `xmqAddKeyValueWithAttrs`, `xmqWrapContent` | `XMQStatus xmqAddElement(...)` without the node, and `xmqAddElementOut(..., XMQNode **node)` etc with it (D149) |
| `XMQReturnAttr xmqSetAttribute(...)` | `XMQStatus xmqSetAttribute(...)`, and `xmqSetAttributeOut(..., XMQAttr **attr)` |
| `XMQReturnString xmqChangePrefix(...)` | `XMQStatus xmqChangePrefix(..., char **prefix)` |
| `XMQSelection *xmqSelect(doc, xpath)` | `XMQStatus xmqSelect(XMQDoc *doc, const char *xpath, XMQSelection **selection)` |
| `XMQSelection *xmqSelectRel(doc, xpath, rel)` | `XMQStatus xmqSelectRel(..., XMQSelection **selection)` |
| `XMQReturnXslt xmqCompileXslt(...)` | `XMQStatus xmqCompileXslt(..., XMQXslt **xslt)` |
| `XMQReturnDoc xmqTransform(xslt, doc)` | `XMQStatus xmqTransform(XMQXslt *xslt, XMQDoc *doc, XMQDoc **result)` |
| `XMQReturnXsd xmqCompileXsd(...)` | `XMQStatus xmqCompileXsd(..., XMQXsd **xsd)` |
| `bool xmqParseFile(...)` and the other `bool xmqParse*` | `XMQStatus`; `xmqParseFile(doc, NULL, ...)` is `XMQ_ERROR_BAD_VALUE`, read stdin with `xmqParseFileWithType` |
| `const char *xmqGetString(doc, xpath)`, `xmqGetStringRel` | `XMQStatus xmqGetString(XMQQuery *q, const char *xpath, const char **value)`, `xmqGetStringRel(..., relative, &value)` (D148, D150) |
| `int32_t xmqGetInt(doc, xpath)`, `xmqGetLong`, `xmqGetDouble`, `xmqGetNode` and the Rel forms | the same with `int32_t *`, `int64_t *`, `double *` or `XMQNode **` last |
| `XMQReturnDoc` ... `XMQReturnXsd` | removed |

The old functions were removed at once, with a major version.

## Permissions

A stylesheet or a schema reads and writes no files, and gets no environment variables, unless the program permits it with
`XMQPermissions` (`xmqNewPermissions`, `xmqPermitReading`, `xmqPermitWriting`, `xmqPermitEnvVar`, `xmqFreePermissions`) in the field
`permissions` of `XMQXsltSettings` and `XMQXsdSettings`, or with `xmqSetXPath3Permissions`. The compiled stylesheet, the schema and the `XMQXPath3` keep a copy. Without it only the source document,
the stylesheet, its packages, the schema and the files that they include from the same directory can be read. What a loader or a result
callback of the program does is not checked.

## XPath 3.1

`xmqSelect` and the getters use XPath 1.0. `xmqSelect3` evaluates an XPath 3.1 expression, as the command `:select3` does. The result is an
`XMQSequence`: any number of items, which are nodes, atomic values (strings, numbers, dates...), maps, arrays or functions.

```c
XMQXPath3 *xp = NULL;
XMQSequence *seq = NULL;
double total = 0;
XMQStatus rc = xmqNewXPath3(&xp);
if (rc == XMQ_OK) rc = xmqSetXPath3Param(xp, "limit", "100", true);
if (rc == XMQ_OK) rc = xmqSelect3(doc, "sum(//order[number(price) > $limit]/price)", xp, &seq);
if (rc == XMQ_OK) rc = xmqSequenceDouble(seq, 0, &total);
if (rc != XMQ_OK) fprintf(stderr, "%s\n", xmqSequenceError(seq) ? xmqSequenceError(seq) : "not a number");
xmqFreeSequence(seq);
xmqFreeXPath3(xp);
```

- `XMQXPath3` holds the namespaces, the parameters, the default element namespace, the default collation, the base uri and the permissions. It may be
  NULL. It also keeps the compiled expressions, so use the same one for many selections, by one thread at a time.
- An item has a kind (`xmqSequenceKind`), a type (`xmqSequenceType`, eg `xs:integer`), and a node (`xmqSequenceNode`) or a string
  (`xmqSequenceString`). `xmqSequenceLong`, `xmqSequenceDouble` and `xmqSequenceBool` decode the string.
- The node of a map or an array is the element that `:select3` gives, in the form that xmq gives json.
- The nodes that an expression makes belong to the sequence, the others to the document. `xmqSequenceToDoc` copies the items into a new document.
- Files and environment variables need `xmqSetXPath3Permissions`, see Permissions.

## XSLT

`xmqCompileXslt` and `xmqTransform` run stylesheets of XSLT 1.0 and 3.0, the version attribute of the stylesheet decides.

```c
XMQXslt *xslt = NULL;
XMQDoc *result = NULL;
XMQStatus rc = xmqCompileXslt(stylesheet, NULL, &xslt);
if (rc != XMQ_OK) fprintf(stderr, "cannot compile, code %s\n", xmqXsltErrorCode(stylesheet) ? xmqXsltErrorCode(stylesheet) : "none");
if (rc == XMQ_OK) rc = xmqSetXsltParamDoc(xslt, "menu", menu);
if (rc == XMQ_OK) rc = xmqSetXsltStart(xslt, "page", NULL);
if (rc == XMQ_OK) rc = xmqTransform(xslt, doc, &result);
xmqFreeDoc(result);
xmqFreeXslt(xslt);
```

- A parameter is a string or an XPath expression (`xmqSetXsltParam`) or a document (`xmqSetXsltParamDoc`), which must live as long as the transforms.
- `xmqSetXsltStart` starts with a named template or a mode, only for 3.0.
- The messages are printed on stderr, or given to the callback in `XMQXsltSettings`, and are also in `xmqDocError` of the stylesheet or of the document that is
  transformed. `xmqXsltErrorCode` of the same document is the code of the error, only for 3.0.

## Example

```c
#include "xmq.h"
#include <stdio.h>

int main(void)
{
    XMQDoc *doc = NULL;
    XMQSelection *titles = NULL;
    XMQStatus rc;

    rc = xmqOf("library{book{title=Dune}}", &doc);
    if (rc != XMQ_OK)
    {
        // doc is set even on a parse error, only on XMQ_ERROR_OOM it is NULL,
        // and xmqDocError(NULL) returns "out of memory".
        fprintf(stderr, "parse: %s\n", xmqDocError(doc));
        goto cleanup;
    }

    rc = xmqSelect(doc, "//title", &titles);
    if (rc != XMQ_OK)
    {
        // The xpath error is stored on the selection.
        fprintf(stderr, "select: %s\n", titles ? xmqSelectionError(titles) : "out of memory");
        goto cleanup;
    }

    XMQNode *title = NULL;
    while (xmqSelectionNext(titles, &title))
    {
        // A node of doc and its content, valid as long as doc is.
        printf("%s\n", xmqGetContent(title));
    }

cleanup:
    // Both accept NULL, so one cleanup block works whatever was created.
    xmqFreeSelection(titles);
    xmqFreeDoc(doc);
    return rc == XMQ_OK ? 0 : 1;
}
```

The selection returns nodes (`xmqSelectionNext(titles, &node)`) instead of hiding them
behind a sqlite style step and column api: the rest of libxmq works on nodes (`xmqGetName`,
`xmqSelectRel`, `xmqGetStringRel`), and sql rows are the end of the line where xmq nodes are
not.

## Other languages

- Java keeps exceptions: a status becomes a thrown exception with the message. `Query.select3` is `xmqSelect3`, and `Xslt` with `XsltSettings`
  is `XMQXslt`: `Xslt.compile(stylesheet).setParam("title", "Hi").transform(doc)`.
- The wasm/TypeScript api returns `{ status, value }` for a function with a trailing
  out-parameter, the field named after its type, eg `const { status, doc } = xmqOf(s)` and
  `xmqSelect(doc, xpath).selection`. The `xmqParse*` functions return the status.

## Out of memory

The shape of the api only makes out of memory reportable, not correct. That every
allocation path frees what it has and returns `XMQ_ERROR_OOM` is only shown by fault
injection, failing the n-th malloc for every n, as sqlite does. sqlite also lets the
program choose an own allocator (`SQLITE_CONFIG_MALLOC`), a fixed heap or heap limits;
libxmq has none of these yet.
