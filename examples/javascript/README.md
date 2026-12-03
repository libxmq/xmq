# libxmq for javascript in a browser

`index.html` is a page that uses libxmq for javascript the way an editor would. As you
type, the xmq in the text area is:

- syntax colored as it is written (`tokenizeHtml`), and the token at the cursor is shown
  with its kind and position (`tokens`);
- parsed (`parse`) and printed formatted and colored (`renderHtml`) and as json
  (`toJson`);
- or, for a syntax error, the error message is shown, the same as the one of the `xmq`
  command line, and the character of the error is selected (`XMQParseError.offset`).

`to_xmq.html` converts xml or xmq to xmq as you type: the input is parsed with `parse`,
which reads xml as embedded xml like the `xmq` command line, and printed with `print`
(pretty or compact) and `renderHtml`.

The pages import the package as `libxmq` with an import map. A browser loads modules
only over http, so `serve.mjs` serves the page and the package (built with
`make libxmq_js`):

```sh
make libxmq_js
node examples/javascript/serve.mjs        # http://127.0.0.1:8080/ and /to_xmq.html
```

`tests/libxmq_js/test_010_browser.mjs` (part of `make test_libxmq_js`) loads the pages in
firefox (headless) and checks them.
