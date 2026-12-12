// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// The colored grammar editor of the ixml playground (web/resources/editor.js), run by
// tests/web/bidi.mjs in a headless Firefox, see tests/test_interactive_web.sh. Checks the
// colors from lang/ixml-hilit, typing, the playground output, the block caret after clicks
// and selection moves, and how fast a typed key shows in a large grammar. The arrow keys
// and the focus outline are not checked: headless Firefox does not move the caret of a
// contenteditable with the arrow keys and never gives the window the focus. The selection
// is moved with Selection.modify instead, which is what the arrow keys do.

// Javascript run in the page.
const VALUE = `document.getElementById("grammar").value`;
const COLORS = `document.querySelector(".editor-colors code")`;
const SPANS = `${COLORS}.querySelectorAll("span").length`;
// The colored copy has the text of the editor (and a newline that gives the last line a height).
const SAME_TEXT = `(${COLORS}.textContent === ${VALUE} + "\\n")`;

// The caret box and the box of the character under the caret, in the colored copy.
const CARET = `(() => {
    const e = document.getElementById("grammar"), s = getSelection();
    const pre = document.createRange(); pre.selectNodeContents(e); pre.setEnd(s.focusNode, s.focusOffset);
    const off = pre.toString().length;
    const caret = document.querySelector(".editor-caret");
    const c = caret.getBoundingClientRect();
    const w = document.createTreeWalker(${COLORS}, NodeFilter.SHOW_TEXT);
    let n, o = off;
    while ((n = w.nextNode())) { if (o < n.data.length) break; o -= n.data.length; }
    let ch = null, box = null;
    if (n && n.data[o] !== "\\n")
    {
        const r = document.createRange(); r.setStart(n, o); r.setEnd(n, o + 1);
        const b = r.getBoundingClientRect(); ch = n.data[o]; box = { left: Math.round(b.left), top: Math.round(b.top) };
    }
    return JSON.stringify({ off, ch, hidden: caret.hidden, left: Math.round(c.left), top: Math.round(c.top), box });
})()`;

// The box of the character at the text offset off in the colored copy.
const charBox = (off) => `(() => {
    const w = document.createTreeWalker(${COLORS}, NodeFilter.SHOW_TEXT);
    let n, o = ${off};
    while ((n = w.nextNode())) { if (o < n.data.length) break; o -= n.data.length; }
    const r = document.createRange(); r.setStart(n, o); r.setEnd(n, o + 1);
    return JSON.stringify(r.getBoundingClientRect());
})()`;

// Put the caret at the text offset off of the editor.
const placeAt = (off) => `(() => {
    const e = document.getElementById("grammar"); e.focus();
    const w = document.createTreeWalker(e, NodeFilter.SHOW_TEXT);
    let t, o = ${off};
    while ((t = w.nextNode())) { if (o <= t.data.length) break; o -= t.data.length; }
    const r = document.createRange(); r.setStart(t, o); r.collapse(true);
    const s = getSelection(); s.removeAllRanges(); s.addRange(r); return 1;
})()`;
const placeAtEnd = `(() => {
    const e = document.getElementById("grammar"); e.focus();
    const r = document.createRange(); r.selectNodeContents(e); r.collapse(false);
    const s = getSelection(); s.removeAllRanges(); s.addRange(r); return 1;
})()`;

const START = "expr = term++-'+'.\nterm = factor++-'*'.\nfactor = [N]+.";

export default async function(b)
{
    const caret = async () => JSON.parse(await b.evaluate(CARET));
    // The caret covers the character under it.
    const onChar = (c) => c.box !== null && !c.hidden && c.left === c.box.left && c.top === c.box.top;

    await b.navigate("playground_ixml.html");
    b.check("the grammar editor replaced the textarea",
            await b.evaluate(`document.getElementById("grammar").contentEditable === "plaintext-only"`));
    b.check("libxmq loads and the grammar is colored", await b.waitFor(`${SPANS} > 0`, 30000));
    b.check("the editor has the grammar of the page", (await b.evaluate(VALUE)) === START, await b.evaluate(VALUE));
    b.check("the colored text is the grammar", await b.evaluate(SAME_TEXT));
    b.check("the rule name is a function token",
            await b.evaluate(`${COLORS}.querySelector("span.function").textContent === "expr"`));
    b.check("the playground parses the input", await b.waitFor(`document.getElementById("output").textContent.includes("factor")`));
    await b.shot("1_loaded");

    // Typing a rule at the end: it is an error until it is finished.
    await b.evaluate(placeAtEnd);
    await b.type("\nfoo = 'ab");
    b.check("typed text is in the editor", await b.waitFor(`${VALUE} === ${JSON.stringify(START + "\nfoo = 'ab")}`, 2000),
            await b.evaluate(VALUE));
    b.check("a half typed rule is an error token",
            await b.waitFor(`[...${COLORS}.querySelectorAll("span.error")].some((s) => s.textContent === "foo = 'ab")`, 2000));
    b.check("the playground shows the grammar error",
            await b.waitFor(`document.getElementById("output").textContent.includes("string not terminated")`, 2000));
    let c = await caret();
    b.check("the caret is shown at the end", !c.hidden && c.off === (START + "\nfoo = 'ab").length, JSON.stringify(c));
    await b.shot("2_half_typed");
    await b.type("'.");
    b.check("the finished rule is colored",
            await b.waitFor(`[...${COLORS}.querySelectorAll("span.function")].some((s) => s.textContent === "foo")`, 2000));
    b.check("the playground output is back", await b.waitFor(`document.getElementById("output").textContent.includes("expr")`, 2000));
    await b.keys(["", ""]);
    b.check("backspace deletes", await b.waitFor(`${VALUE}.endsWith("foo = 'ab")`, 2000), await b.evaluate(VALUE));
    b.check("the colored text follows", await b.waitFor(SAME_TEXT, 2000));

    // The caret after a click and after moving the selection.
    const t = JSON.parse(await b.evaluate(charBox(7)));
    await b.click(t.left + 2, t.top + t.height / 2);
    c = await caret();
    b.check("a click puts the caret on the character", c.off === 7 && c.ch === "t" && onChar(c), JSON.stringify(c));
    const moves = [["forward", "character", 8], ["forward", "line", 27], ["forward", "lineboundary", 39],
                   ["forward", "character", 40], ["backward", "line", 19], ["backward", "character", 18]];
    for (const [dir, unit, off] of moves)
    {
        await b.evaluate(`(getSelection().modify("move", "${dir}", "${unit}"), 1)`);
        c = await caret();
        // At the end of a line (a newline under the caret) there is no character box.
        const ok = c.off === off && !c.hidden && (c.box === null || onChar(c));
        b.check(`the caret follows a move ${dir} ${unit}`, ok, JSON.stringify(c));
    }
    // At the end of the first line the caret is after its last character.
    const dot = JSON.parse(await b.evaluate(charBox(17)));
    b.check("at the end of a line the caret is after its last character",
            c.top === Math.round(dot.top) && c.left === Math.round(dot.right), JSON.stringify(c) + " " + JSON.stringify(dot));

    // An empty line: the caret is at its start, under the line before it.
    await b.evaluate(placeAt(18));
    await b.type("\n");
    await b.waitFor(SAME_TEXT, 2000);
    c = await caret();
    const first = JSON.parse(await b.evaluate(charBox(0)));
    b.check("on an empty line the caret is at the start of the line",
            c.off === 19 && c.left === Math.round(first.left) && c.top > Math.round(first.top), JSON.stringify(c));
    await b.shot("3_empty_line");

    // A selection hides the block caret and shows the selection.
    await b.evaluate(`(() => { const e = document.getElementById("grammar"); const r = document.createRange();
        r.setStart(e.firstChild, 0); r.setEnd(e.firstChild, 4); getSelection().removeAllRanges(); getSelection().addRange(r); return 1; })()`);
    b.check("a selection hides the block caret", await b.waitFor(`document.querySelector(".editor-caret").hidden`, 1000));
    await b.shot("4_selection");

    // Dark: the tokens get the colors of the dark theme.
    const light = await b.evaluate(`getComputedStyle(${COLORS}.querySelector("span.function")).color`);
    await b.evaluate(`(document.documentElement.classList.remove("light"), document.documentElement.classList.add("dark"), 1)`);
    const dark = await b.evaluate(`getComputedStyle(${COLORS}.querySelector("span.function")).color`);
    b.check("the dark theme changes the token colors", light !== dark, light + " " + dark);
    await b.evaluate(placeAt(30));
    await b.shot("5_dark");
    await b.evaluate(`(document.documentElement.classList.remove("dark"), 1)`);

    // A large grammar: a typed key shows at once, the colors come after a pause.
    const big = await (await fetch(b.base + "resources/ixml-hilit.ixml")).text();
    await b.evaluate(`(document.getElementById("grammar").value = ${JSON.stringify(big + big)}, 1)`);
    await b.evaluate(placeAtEnd);
    // One key, so that the editor measures how long coloring takes.
    await b.type("a");
    await b.waitFor(SAME_TEXT, 3000);
    await b.sleep(500);
    const times = JSON.parse(await b.evaluate(`new Promise((ok) => {
        const times = []; let k = 0;
        const one = () => { const t0 = performance.now(); document.execCommand("insertText", false, "x");
            requestAnimationFrame(() => { times.push(performance.now() - t0); if (++k < 10) setTimeout(one, 30); else ok(JSON.stringify(times)); }); };
        one(); })`));
    const worst = Math.round(Math.max(...times));
    b.check(`a typed key shows within 100 ms in a ${big.length * 2} character grammar (worst ${worst} ms)`, worst < 100,
            JSON.stringify(times.map(Math.round)));
    b.check("the typed text is in the colored copy at once", await b.evaluate(SAME_TEXT));
    b.check("the large grammar is colored after the pause",
            await b.waitFor(`${SAME_TEXT} && [...${COLORS}.querySelectorAll("span")].at(-1).textContent.includes("axxxxxxxxxx")`, 5000));
    await b.shot("6_large");
}
