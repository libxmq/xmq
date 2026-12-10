// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// Run the browser example of the wasm libxmq (examples/libxmq/browser, built) in headless
// firefox and print what its page shows: the output for the text of the page, as json,
// and for a text that cannot be parsed. The example directory is served as it is, with a
// small page that loads the example in an iframe, changes its fields and posts the
// output back. Used by tests/test_examples.sh, which compares the output with
// tests/examples/browser.wasm.expected. Exits with 2 if firefox cannot be found.
//   node tests/test_examples_browser.mjs EXAMPLE_DIR
import { spawn, spawnSync } from "node:child_process";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";

const dir = path.resolve(process.argv[2]);
const firefox = process.env.FIREFOX || (() =>
{
    const r = spawnSync("sh", ["-c", "command -v firefox"], { encoding: "utf8" });
    return r.status === 0 ? r.stdout.trim() : null;
})();
if (!firefox || firefox === "none") process.exit(2);

const TYPES = { ".html": "text/html; charset=utf-8", ".js": "text/javascript", ".wasm": "application/wasm" };

const HARNESS = `<!DOCTYPE html><html><body><iframe id="f" src="index.html"></iframe><script type="module">
const f = document.getElementById("f");
await new Promise(r => f.onload = r);
const d = f.contentDocument;
const sleep = (ms) => new Promise(r => setTimeout(r, ms));
const out = () => d.getElementById("output").textContent;
for (let i = 0; i < 400 && out().startsWith("Loading"); i++) await sleep(50);
const r = ["== the text of the page", out()];
const format = d.getElementById("format");
format.value = "json";
format.dispatchEvent(new Event("change"));
r.push("== as json", out());
const input = d.getElementById("input");
input.value = "car { model = 'Volvo }";
input.dispatchEvent(new Event("input"));
r.push("== a text that cannot be parsed", out());
await fetch("/result", { method: "POST", body: r.join("\\n") });
</script></body></html>`;

let ff = null;
const server = http.createServer((req, res) =>
{
    const p = decodeURIComponent(new URL(req.url, "http://localhost").pathname);
    if (req.method === "POST" && p === "/result")
    {
        const chunks = [];
        req.on("data", d => chunks.push(d));
        req.on("end", () =>
        {
            res.end("ok");
            process.stdout.write(Buffer.concat(chunks).toString("utf8").replace(/\n*$/, "\n"));
            finish(0);
        });
        return;
    }
    if (p === "/harness.html")
    {
        res.setHeader("content-type", TYPES[".html"]);
        res.end(HARNESS);
        return;
    }
    const f = path.join(dir, p === "/" ? "index.html" : p);
    if (f.startsWith(dir + path.sep) && fs.existsSync(f) && fs.statSync(f).isFile())
    {
        res.setHeader("content-type", TYPES[path.extname(f)] ?? "application/octet-stream");
        res.end(fs.readFileSync(f));
        return;
    }
    res.statusCode = 404;
    res.end();
});

const profile = fs.mkdtempSync(path.join(os.tmpdir(), "xmq_examples_ff"));

function finish(code)
{
    if (ff) ff.kill();
    server.close();
    fs.rmSync(profile, { recursive: true, force: true });
    process.exit(code);
}

await new Promise(r => server.listen(0, "127.0.0.1", r));
ff = spawn(firefox, ["--headless", "--no-remote", "--profile", profile,
                     "http://127.0.0.1:" + server.address().port + "/harness.html"], { stdio: "ignore" });
setTimeout(() => { console.log("TIMEOUT: the page did not answer within 60 s"); finish(1); }, 60000);
