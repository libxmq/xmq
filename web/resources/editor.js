// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// A source editor with syntax colors and a block caret, used by the ixml playground for
// grammar.ixml. The text is typed into a contenteditable element whose own text and caret
// are transparent. Under it a pre shows the same text with colors, and over it a box is
// the caret. The colors come from a highlighter, eg one that parses the text with a
// highlighting grammar (lang/ixml-hilit) of libxmq, see hilit in playground.js.
//
// The editor element takes over the id of the textarea and has a value property and input
// events like it, so a page can use it like the textarea. A browser that does not support
// contenteditable="plaintext-only" keeps the textarea.

/** True when the browser supports contenteditable="plaintext-only". */
function supportsPlaintextOnly()
{
    const div = document.createElement("div");
    div.contentEditable = "plaintext-only";
    return div.contentEditable === "plaintext-only";
}

/**
 * The text of the editable element. The browser puts text nodes and br elements in it,
 * a br after the last newline is only there to show the empty last line.
 */
function textOf(el)
{
    let text = "";
    const walk = (node) =>
    {
        for (const n of node.childNodes)
        {
            if (n.nodeType === Node.TEXT_NODE) text += n.data;
            else if (n.nodeName === "BR") text += "\n";
            else
            {
                // Eg a div of a line pasted by an older browser.
                if (n.nodeName === "DIV" && text !== "" && !text.endsWith("\n")) text += "\n";
                walk(n);
            }
        }
    };
    walk(el);
    const last = el.lastChild;
    if (last && last.nodeName === "BR" && text.endsWith("\n\n")) text = text.slice(0, -1);
    else if (last && last.nodeName === "BR" && text === "\n") text = "";
    return text;
}

/** The offset in the text of textOf(el) of the position (node, offset) inside el. */
function offsetOf(el, node, offset)
{
    const range = document.createRange();
    range.selectNodeContents(el);
    range.setEnd(node, offset);
    const tmp = document.createElement("div");
    tmp.appendChild(range.cloneContents());
    // The cloned part of the editor, without the rule for a trailing br.
    let text = "";
    const walk = (n) =>
    {
        for (const c of n.childNodes)
        {
            if (c.nodeType === Node.TEXT_NODE) text += c.data;
            else if (c.nodeName === "BR") text += "\n";
            else walk(c);
        }
    };
    walk(tmp);
    return text.length;
}

/** The text node and the offset in it at the text offset off, of the colored code element. */
function positionIn(code, off)
{
    const walker = document.createTreeWalker(code, NodeFilter.SHOW_TEXT);
    let n;
    let last = null;
    while ((n = walker.nextNode()) !== null)
    {
        // At the end of a node the position is at the start of the next one.
        if (off < n.data.length) return { node: n, offset: off };
        off -= n.data.length;
        last = n;
    }
    return last ? { node: last, offset: last.data.length } : null;
}

/**
 * The text node and offset at the text offset off of the colored code element, at the end
 * of a node (atEnd) or at the start of the next one.
 */
function positionAt(code, off, atEnd)
{
    const walker = document.createTreeWalker(code, NodeFilter.SHOW_TEXT);
    let n;
    while ((n = walker.nextNode()) !== null)
    {
        if (off < n.data.length || (atEnd && off === n.data.length)) return { node: n, offset: off };
        off -= n.data.length;
    }
    return null;
}

/**
 * Replace the textarea with an editor that colors its text with the highlighter, an
 * object { color(text), ready }: color returns a node with the colored text (spans with
 * classes) or null when the text cannot be colored now, ready is a promise after which
 * color can color. Returns the editor element (or the textarea when it is kept).
 */
export function colorEditor(textarea, highlighter)
{
    if (!supportsPlaintextOnly()) return textarea;

    const wrap = document.createElement("div");
    wrap.className = "editor";
    const pre = document.createElement("pre");
    pre.className = "editor-colors";
    pre.setAttribute("aria-hidden", "true");
    const code = document.createElement("code");
    pre.appendChild(code);
    const edit = document.createElement("div");
    edit.className = "editor-text";
    edit.contentEditable = "plaintext-only";
    edit.spellcheck = false;
    edit.setAttribute("role", "textbox");
    edit.setAttribute("aria-multiline", "true");
    if (textarea.getAttribute("aria-label")) edit.setAttribute("aria-label", textarea.getAttribute("aria-label"));
    edit.id = textarea.id;
    textarea.removeAttribute("id");
    edit.textContent = textarea.value;
    const caret = document.createElement("div");
    caret.className = "editor-caret";
    caret.setAttribute("aria-hidden", "true");
    wrap.append(pre, edit, caret);
    textarea.replaceWith(wrap);

    Object.defineProperty(edit, "value",
    {
        get: () => textOf(edit),
        set: (v) => { edit.textContent = v; recolor(); },
    });

    // The text that the colored copy shows, and the time the last coloring took.
    let shown = "";
    let colorTime = 0;
    let timer = null;

    /**
     * After an input, put the change into the colored copy at once as plain text, so that
     * the text never lags behind the caret, and color the whole text again when the
     * typing pauses. A small text, which colors quickly, is colored at the next frame.
     */
    function changed()
    {
        const text = textOf(edit);
        patch(text);
        if (timer !== null) clearTimeout(timer);
        if (colorTime < 15)
        {
            timer = null;
            requestAnimationFrame(() => { if (timer === null) recolor(); });
        }
        else
        {
            timer = setTimeout(() => { timer = null; recolor(); }, 150);
        }
        moveCaret();
    }

    /** Replace the part of the colored copy that differs from text with the new text. */
    function patch(text)
    {
        let p = 0;
        const max = Math.min(text.length, shown.length);
        while (p < max && text[p] === shown[p]) p++;
        let q = 0;
        while (q < max - p && text[text.length - 1 - q] === shown[shown.length - 1 - q]) q++;
        const start = positionAt(code, p, false);
        const end = positionAt(code, shown.length - q, true);
        if (start && end)
        {
            const range = document.createRange();
            range.setStart(start.node, start.offset);
            range.setEnd(end.node, end.offset);
            range.deleteContents();
            const inserted = text.substring(p, text.length - q);
            if (inserted !== "") range.insertNode(document.createTextNode(inserted));
        }
        else
        {
            code.replaceChildren(document.createTextNode(text), document.createTextNode("\n"));
        }
        shown = text;
        syncScroll();
    }

    function recolor()
    {
        const text = textOf(edit);
        let colored = null;
        const t0 = performance.now();
        try
        {
            colored = highlighter.color(text);
        }
        catch (e)
        {
            colored = null;
        }
        if (colored !== null) colorTime = performance.now() - t0;
        // The extra newline gives the last line a height when it is empty, like the editor.
        code.replaceChildren(colored ?? document.createTextNode(text), document.createTextNode("\n"));
        shown = text;
        syncScroll();
        moveCaret();
    }

    function syncScroll()
    {
        pre.scrollTop = edit.scrollTop;
        pre.scrollLeft = edit.scrollLeft;
    }

    /** Put the block caret over the character after the caret, in the colored copy. */
    function moveCaret()
    {
        const sel = window.getSelection();
        if (document.activeElement !== edit || sel.rangeCount === 0 || !sel.isCollapsed
            || !edit.contains(sel.focusNode))
        {
            caret.hidden = true;
            return;
        }
        const off = offsetOf(edit, sel.focusNode, sel.focusOffset);
        const pos = positionIn(code, off);
        if (!pos) { caret.hidden = true; return; }
        // Measure the character under the caret. A collapsed range after a newline is
        // measured at the end of the line before it, so at a newline or at the end of the
        // text measure a marker put there in the colored copy.
        let rect = null;
        const ch = pos.offset < pos.node.data.length ? pos.node.data[pos.offset] : null;
        if (ch !== null && ch !== "\n")
        {
            const range = document.createRange();
            range.setStart(pos.node, pos.offset);
            range.setEnd(pos.node, pos.offset + 1);
            rect = range.getClientRects()[0];
        }
        else
        {
            const range = document.createRange();
            range.setStart(pos.node, pos.offset);
            range.collapse(true);
            const marker = document.createElement("span");
            marker.textContent = "\u200b";
            range.insertNode(marker);
            rect = marker.getClientRects()[0];
            const parent = marker.parentNode;
            parent.removeChild(marker);
            parent.normalize();
        }
        if (!rect) { caret.hidden = true; return; }
        const box = wrap.getBoundingClientRect();
        caret.hidden = false;
        caret.style.left = (rect.left - box.left) + "px";
        caret.style.top = (rect.top - box.top) + "px";
        caret.style.height = rect.height + "px";
        // Restart the blinking, so that the caret is visible while it moves.
        caret.classList.remove("blink");
        void caret.offsetWidth;
        caret.classList.add("blink");
    }

    edit.addEventListener("input", changed);
    edit.addEventListener("scroll", () => { syncScroll(); moveCaret(); });
    edit.addEventListener("focus", moveCaret);
    edit.addEventListener("blur", () => { caret.hidden = true; });
    document.addEventListener("selectionchange", moveCaret);
    window.addEventListener("resize", moveCaret);
    edit.addEventListener("keydown", (e) =>
    {
        // Tab inserts spaces, shift tab still leaves the editor.
        if (e.key === "Tab" && !e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey)
        {
            e.preventDefault();
            document.execCommand("insertText", false, "    ");
        }
    });

    caret.hidden = true;
    recolor();
    Promise.resolve(highlighter.ready).then(recolor, () => {});
    return edit;
}
