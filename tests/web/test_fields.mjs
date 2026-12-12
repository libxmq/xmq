// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// Every text field of the site is an editor of web/resources/editor.js, run by
// tests/web/bidi.mjs in a headless Firefox, see tests/test_interactive_web.sh. Checks that
// the fields of the playgrounds and of the ixml tutorial are editors, that a field with a
// format select is colored as that format or the detected one (hilitByType), that the
// text parsed by ixml is not colored, and that the search fields are single line editors
// that still filter. The grammar editor of the ixml playground is checked in test_editor.mjs.
// Not checked: placing the caret at the end when a field gets the focus (editor.js does it
// in its focus handler), headless Firefox fires no focus events.

const spans = (id) => `[...document.getElementById("${id}").parentNode.querySelectorAll(".editor-colors span")]`;
const classes = (id) => `${spans(id)}.map((s) => s.className).join(" ")`;
const isEditor = (id) => `document.getElementById("${id}").contentEditable === "plaintext-only"`;
const placeAtEnd = (id) => `(() => {
    const e = document.getElementById("${id}"); e.focus();
    const r = document.createRange(); r.selectNodeContents(e); r.collapse(false);
    const s = getSelection(); s.removeAllRanges(); s.addRange(r); return 1;
})()`;
const setValue = (id, v) => `(document.getElementById("${id}").value = ${JSON.stringify(v)}, 1)`;
const setFrom = (v) => `(() => { const f = document.getElementById("from"); f.value = "${v}"; f.dispatchEvent(new Event("change")); return 1; })()`;

export default async function(b)
{
    // The convert playground: the input is colored by the format of from.
    await b.navigate("playground_convert.html");
    b.check("convert: the input is an editor", await b.evaluate(isEditor("input")));
    b.check("convert: the detected xml input is colored with xml-hilit",
            await b.waitFor(`${classes("input")}.includes("preproc")`, 30000), await b.evaluate(classes("input")));
    await b.evaluate(setValue("input", "a = 1\nb(c = 2) { d = 'e' }"));
    b.check("convert: detected xmq is colored with xmq-hilit",
            await b.waitFor(`/\\bkey\\b/.test(${classes("input")}) && ${classes("input")}.includes("attrvalue")`, 5000),
            await b.evaluate(classes("input")));
    await b.evaluate(setValue("input", '{"a":[1,2]}'));
    b.check("convert: detected json is not colored", await b.waitFor(`${spans("input")}.length === 0`, 5000),
            await b.evaluate(classes("input")));
    b.check("convert: the output follows the input", await b.waitFor(`document.getElementById("output").textContent.includes("1")`, 5000));
    await b.evaluate(setValue("input", "a = 1"));
    await b.evaluate(setFrom("JSON"));
    b.check("convert: from json leaves xmq text uncolored", await b.waitFor(`${spans("input")}.length === 0`, 5000),
            await b.evaluate(classes("input")));
    await b.evaluate(setFrom("XMQ"));
    b.check("convert: from xmq colors it again", await b.waitFor(`${classes("input")}.includes("key")`, 5000),
            await b.evaluate(classes("input")));
    await b.evaluate(placeAtEnd("input"));
    await b.type("\nb = 2");
    b.check("convert: typing reaches the output", await b.waitFor(`document.getElementById("output").textContent.includes("b")`, 5000));
    await b.shot("1_convert");

    // The xsl playground: the stylesheet is detected (xslq), the input follows from.
    await b.navigate("playground_xsl.html");
    b.check("xsl: the stylesheet and the input are editors", await b.evaluate(`${isEditor("stylesheet")} && ${isEditor("input")}`));
    b.check("xsl: the xslq stylesheet is colored with xmq-hilit",
            await b.waitFor(`${classes("stylesheet")}.includes("nsxsl")`, 30000), await b.evaluate(classes("stylesheet")));
    b.check("xsl: the transform runs", await b.waitFor(`document.getElementById("output").textContent.includes("summary")`, 5000));
    await b.evaluate(setValue("stylesheet", '<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"><xsl:template match="/"><r/></xsl:template></xsl:stylesheet>'));
    b.check("xsl: an xslt stylesheet is colored with xml-hilit",
            await b.waitFor(`${classes("stylesheet")}.includes("nsdecl")`, 5000), await b.evaluate(classes("stylesheet")));
    await b.shot("2_xsl");

    // The ixml playground: the input of the grammar has no format and is not colored.
    await b.navigate("playground_ixml.html");
    b.check("ixml: the input is an editor", await b.evaluate(isEditor("input")));
    await b.waitFor(`${spans("grammar")}.length > 0`, 30000);
    b.check("ixml: the input is not colored", await b.evaluate(`${spans("input")}.length === 0`));

    // The ixml tutorial: every grammar is colored, the inputs are not, and the examples run.
    await b.navigate("ixml.html");
    const count = await b.evaluate(`document.querySelectorAll(".ixmlex").length`);
    b.check(`tutorial: the ${count} examples have editors`,
            count > 0 && await b.evaluate(`[...document.querySelectorAll(".ixmlex .grammar, .ixmlex .input")].every((e) => e.contentEditable === "plaintext-only")`));
    b.check("tutorial: every grammar is colored",
            await b.waitFor(`[...document.querySelectorAll(".ixmlex .grammar")].every((e) => e.parentNode.querySelector(".editor-colors span"))`, 30000));
    b.check("tutorial: no input is colored",
            await b.evaluate(`[...document.querySelectorAll(".ixmlex .input")].every((e) => !e.parentNode.querySelector(".editor-colors span"))`));
    b.check("tutorial: the first example runs", await b.waitFor(`document.querySelector(".ixmlex .output").textContent.includes("hour")`, 5000));
    await b.evaluate(`(() => { const e = document.querySelector(".ixmlex .input"); e.focus(); const r = document.createRange(); r.selectNodeContents(e); r.collapse(false); getSelection().removeAllRanges(); getSelection().addRange(r); return 1; })()`);
    await b.type("x");
    b.check("tutorial: typing in an input reaches its output",
            await b.waitFor(`document.querySelector(".ixmlex .output").textContent.includes("14:05x")`, 5000),
            await b.evaluate(`document.querySelector(".ixmlex .output").textContent.slice(0, 200)`));
    await b.shot("3_tutorial");

    // A search field: a single line editor that filters as before.
    await b.navigate("languages.html");
    b.check("search: the filter is an editor", await b.waitFor(isEditor("langfilter"), 5000));
    b.check("search: the placeholder is kept",
            await b.evaluate(`document.getElementById("langfilter").dataset.placeholder.startsWith("name")`));
    // The caret is placed from script: headless Firefox fires no focus event (the window
    // never has the focus) and a click into an empty contenteditable places no caret.
    await b.evaluate(placeAtEnd("langfilter"));
    await b.type("json");
    b.check("search: typing filters", await b.waitFor(`/^\\d+ of \\d+ languages$/.test(document.getElementById("langcount").textContent)`, 2000),
            await b.evaluate(`document.getElementById("langcount").textContent`));
    await b.type("\n");
    b.check("search: enter inserts no newline", await b.evaluate(`document.getElementById("langfilter").value === "json"`),
            JSON.stringify(await b.evaluate(`document.getElementById("langfilter").value`)));
    b.check("search: the block caret is shown", await b.evaluate(`!document.querySelector(".filter .editor-caret").hidden`));
    await b.shot("4_search");
    await b.keys([""]);
    b.check("search: escape empties the field and the filter",
            await b.waitFor(`document.getElementById("langfilter").value === "" && document.getElementById("langcount").textContent === ""`, 2000));
    await b.navigate("library.html");
    b.check("search: the library filter is an editor", await b.waitFor(isEditor("libfilter"), 5000));
}
