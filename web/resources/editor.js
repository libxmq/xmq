// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// A source editor with syntax colors and a block caret, used for every text field of the
// site: the textareas of the playgrounds and of the ixml tutorial, and the search fields
// (an input element, edited as a single line). The text is typed into a contenteditable
// element whose own text and caret are transparent. Under it a pre shows the same text
// with colors, and over it a box is the caret. The colors come from a highlighter, eg one
// that parses the text with a highlighting grammar of libxmq (lang/ixml-hilit), see hilit
// and hilitByType in playground.js. Without a highlighter the text is not colored.
//
// The editor element takes over the id, the classes, the oninput handler and the
// placeholder of the field and has a value property and input events like it, so a page
// can use it like the field. A browser that does not support
// contenteditable="plaintext-only" keeps the field.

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
 * Replace the field, a textarea or an input (a single line), with an editor that colors
 * its text with the highlighter, an object { color(text), ready, listen(fn) }: color
 * returns a node with the colored text (spans with classes) or null when the text cannot
 * be colored now, ready is a promise after which color can color, and the optional listen
 * registers a function to call when the colors may have changed, eg when the format of
 * the text was changed in a select. A highlighter of null leaves the text without colors.
 * Returns the editor element (or the field when it is kept).
 */
export function colorEditor(field, highlighter)
{
    if (!supportsPlaintextOnly()) return field;
    const single = field.tagName === "INPUT";

    const wrap = document.createElement("div");
    wrap.className = single ? "editor editor-single" : "editor";
    const pre = document.createElement("pre");
    pre.className = "editor-colors";
    pre.setAttribute("aria-hidden", "true");
    const code = document.createElement("code");
    pre.appendChild(code);
    const edit = document.createElement("div");
    edit.className = ("editor-text " + field.className).trim();
    edit.contentEditable = "plaintext-only";
    edit.spellcheck = false;
    edit.setAttribute("role", "textbox");
    edit.setAttribute("aria-multiline", single ? "false" : "true");
    if (field.getAttribute("aria-label")) edit.setAttribute("aria-label", field.getAttribute("aria-label"));
    // The placeholder is shown by css while the editor is empty.
    if (field.placeholder) edit.dataset.placeholder = field.placeholder;
    if (field.title) edit.title = field.title;
    // An inline oninput handler, eg oninput="siteFilterLangs(this.value);", gets the editor as this.
    if (field.oninput) edit.oninput = field.oninput;
    edit.id = field.id;
    field.removeAttribute("id");
    edit.textContent = field.value;
    const caret = document.createElement("div");
    caret.className = "editor-caret";
    caret.setAttribute("aria-hidden", "true");
    wrap.append(pre, edit, caret);
    field.replaceWith(wrap);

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
            colored = highlighter ? highlighter.color(text) : null;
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
            // As wide as the character, a proportional font has narrow and wide ones.
            if (rect) caret.style.width = rect.width + "px";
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
            caret.style.width = "";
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
        // Restart the blinking, so that the caret is visible while it moves. The blinking
        // is turned off in site.css (.editor-caret.blink), where a comment says how to turn it on.
        caret.classList.remove("blink");
        void caret.offsetWidth;
        caret.classList.add("blink");
    }

    edit.addEventListener("input", changed);
    edit.addEventListener("scroll", () => { syncScroll(); moveCaret(); });
    edit.addEventListener("focus", () =>
    {
        // Focused from script or by the keyboard, the caret goes to the end, like in a textarea.
        const sel = window.getSelection();
        if (sel.rangeCount === 0 || !edit.contains(sel.focusNode))
        {
            const range = document.createRange();
            range.selectNodeContents(edit);
            range.collapse(false);
            sel.removeAllRanges();
            sel.addRange(range);
        }
        moveCaret();
    });
    edit.addEventListener("blur", () => { caret.hidden = true; });
    document.addEventListener("selectionchange", moveCaret);
    window.addEventListener("resize", moveCaret);
    edit.addEventListener("keydown", (e) =>
    {
        const plain = !e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey;
        if (single)
        {
            // Escape empties a search field, like the input it replaces.
            if (e.key === "Escape" && field.type === "search" && edit.value !== "")
            {
                e.preventDefault();
                edit.value = "";
                edit.dispatchEvent(new Event("input", { bubbles: true }));
            }
            // Tab moves to the next field.
            return;
        }
        // Tab inserts spaces, shift tab still leaves the editor.
        if (e.key === "Tab" && plain)
        {
            e.preventDefault();
            document.execCommand("insertText", false, "    ");
        }
    });
    if (single)
    {
        // A single line: enter inserts nothing, and a pasted or dropped newline becomes a space.
        edit.addEventListener("beforeinput", (e) =>
        {
            if (e.inputType === "insertParagraph" || e.inputType === "insertLineBreak")
            {
                e.preventDefault();
            }
            else if (e.dataTransfer && /[\r\n]/.test(e.dataTransfer.getData("text/plain")))
            {
                e.preventDefault();
                document.execCommand("insertText", false, e.dataTransfer.getData("text/plain").replace(/\r?\n|\r/g, " "));
            }
        });
    }

    caret.hidden = true;
    recolor();
    if (highlighter)
    {
        Promise.resolve(highlighter.ready).then(recolor, () => {});
        if (highlighter.listen) highlighter.listen(recolor);
    }
    return edit;
}
