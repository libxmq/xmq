// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// A minimal WebDriver BiDi client, to drive a headless Firefox from node (22 or later, it
// has a WebSocket) without any packages. Started by tests/test_interactive_web.sh:
//
//   node tests/web/bidi.mjs PORT BASE_URL OUTPUT_DIR tests/web/test_editor.mjs
//
// connects to Firefox at ws://127.0.0.1:PORT/session and runs the default export of the
// test script with an object b that can navigate, evaluate javascript in the page, press
// keys, click, wait for a condition and take screenshots, and check: every check prints
// OK: or ERROR: and is written to OUTPUT_DIR/results.txt. Exits with 1 when a check failed.

import { writeFileSync, appendFileSync } from "node:fs";
import { pathToFileURL } from "node:url";
import { resolve } from "node:path";

const [port, base, output, script] = process.argv.slice(2);
const results = output + "/results.txt";
writeFileSync(results, "");

const ws = new WebSocket(`ws://127.0.0.1:${port}/session`);
let id = 0;
const pending = new Map();
ws.onmessage = (m) =>
{
    const r = JSON.parse(m.data);
    if (r.id && pending.has(r.id))
    {
        const { ok, ko } = pending.get(r.id);
        pending.delete(r.id);
        if (r.type === "error") ko(new Error(r.error + ": " + r.message)); else ok(r.result);
    }
};
await new Promise((ok, ko) => { ws.onopen = ok; ws.onerror = () => ko(new Error("cannot connect to firefox on port " + port)); });

function send(method, params)
{
    return new Promise((ok, ko) =>
    {
        const i = ++id;
        pending.set(i, { ok, ko });
        ws.send(JSON.stringify({ id: i, method, params }));
    });
}

await send("session.new", { capabilities: {} });
const tree = await send("browsingContext.getTree", {});
const context = tree.contexts[0].context;
await send("browsingContext.setViewport", { context, viewport: { width: 1100, height: 900 } });

let failed = 0;
let passed = 0;

const b =
{
    base,
    output,
    navigate: (path) => send("browsingContext.navigate", { context, url: base + path, wait: "complete" }),

    /** The value of the javascript expression in the page, a promise is awaited. */
    async evaluate(expression)
    {
        const r = await send("script.evaluate", { expression, target: { context }, awaitPromise: true, resultOwnership: "none" });
        if (r.type === "exception") throw new Error(r.exceptionDetails.text + " in: " + expression.slice(0, 200));
        return r.result.value;
    },

    /** Wait until the expression is true in the page, at most ms milliseconds. */
    async waitFor(expression, ms = 10000)
    {
        const end = Date.now() + ms;
        while (Date.now() < end)
        {
            if (await this.evaluate(expression)) return true;
            await this.sleep(50);
        }
        return false;
    },

    /** Press and release the keys, eg "a" or "" (enter), see the WebDriver key codes. */
    async keys(list)
    {
        const actions = [];
        for (const k of list) actions.push({ type: "keyDown", value: k }, { type: "keyUp", value: k });
        await send("input.performActions", { context, actions: [{ type: "key", id: "kb", actions }] });
    },

    /** Type the text, a newline is the enter key. */
    type(text) { return this.keys([...text].map((c) => c === "\n" ? "" : c)); },

    async click(x, y)
    {
        await send("input.performActions", { context, actions: [{ type: "pointer", id: "mouse", actions: [
            { type: "pointerMove", x: Math.round(x), y: Math.round(y) },
            { type: "pointerDown", button: 0 },
            { type: "pointerUp", button: 0 }] }] });
    },

    async shot(name)
    {
        const r = await send("browsingContext.captureScreenshot", { context });
        writeFileSync(output + "/" + name + ".png", Buffer.from(r.data, "base64"));
    },

    sleep: (ms) => new Promise((ok) => setTimeout(ok, ms)),

    /** Record a check, with the detail printed when it fails. */
    check(name, ok, detail = "")
    {
        const line = (ok ? "OK: " : "ERROR: ") + name + (ok || detail === "" ? "" : " (" + detail + ")");
        console.log(line);
        appendFileSync(results, line + "\n");
        if (ok) passed++; else failed++;
    },
};

try
{
    await (await import(pathToFileURL(resolve(script)).href)).default(b);
}
catch (e)
{
    b.check("the test script ran to the end", false, e.message);
}
await send("session.end", {}).catch(() => {});
ws.close();
console.log(`Passed: ${passed} Failed: ${failed}`);
process.exit(failed === 0 ? 0 : 1);
