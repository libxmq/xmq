# libxmq for javascript in a browser

`index.html` is a page that uses libxmq for javascript with the DOM of the browser:

- the xmq in the text area is parsed into a Document as you type (`parse`, the embedded
  xml with the DOMParser of the browser) and printed as xmq again (`print`), as xml
  (`XMLSerializer`) and as json (`toJson`), or the error message, the same as the one of
  the `xmq` command line;
- the page prints itself: `print(document)` of the DOM that the browser built from the
  html of the page.

The page imports the package as `libxmq` with an import map. A browser loads modules
only over http, so `serve.mjs` serves the page and the package (built with
`make libxmq_js`):

```sh
make libxmq_js
node examples/javascript/serve.mjs        # http://127.0.0.1:8080/
```

`tests/libxmq_js/test_010_browser.mjs` (part of `make test_libxmq_js`) loads the page in
firefox (headless) and checks it.
