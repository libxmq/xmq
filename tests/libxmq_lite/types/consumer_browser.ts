// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// A typescript user of libxmq in a browser: an editor that colors the text, formats it
// and marks an error. Only compiled (not run) by tests/libxmq_lite/test_009_types.mjs.
import { parse, print, tokens, tokenizeHtml, renderHtmlStyle, XMQParseError } from "libxmq-lite";

export function show(editor: HTMLTextAreaElement, view: HTMLElement): void
{
    const style = document.createElement("style");
    style.textContent = renderHtmlStyle();
    document.head.appendChild(style);
    try
    {
        view.innerHTML = tokenizeHtml(editor.value);
        // The token at the cursor.
        const at = tokens(editor.value).find(t => t.start <= editor.selectionStart && editor.selectionStart < t.end);
        view.title = at !== undefined ? at.kind : "";
        editor.value = print(parse(editor.value));
    }
    catch (e)
    {
        if (!(e instanceof XMQParseError)) throw e;
        editor.setSelectionRange(e.offset, e.offset + 1);
        view.textContent = e.message;
    }
}
