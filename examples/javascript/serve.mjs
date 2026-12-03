// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// Serve the example page of libxmq-lite on http://127.0.0.1:PORT/ (a module
// script needs http, a browser does not load modules from file:). The page is
// examples/javascript, the package (make libxmq_lite) is served at /libxmq-lite/.
//   node examples/javascript/serve.mjs [PORT] [PACKAGE_DIR]
// The default port is 8080, the default package build/libxmq_lite/package.
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const port = Number(process.argv[2] ?? 8080);
const pkg = path.resolve(process.argv[3] ?? path.join(here, "..", "..", "build", "libxmq_lite", "package"));

const TYPES = { ".html": "text/html", ".js": "text/javascript", ".mjs": "text/javascript", ".css": "text/css", ".json": "application/json" };

/** The file of the url path, inside the example or the package, or null. */
function file_of(url)
{
    const p = decodeURIComponent(new URL(url, "http://localhost").pathname);
    const [root, rest] = p.startsWith("/libxmq-lite/") ? [pkg, p.substring("/libxmq-lite/".length)] : [here, p.substring(1) || "index.html"];
    const f = path.resolve(root, rest);
    return f.startsWith(root + path.sep) ? f : null;
}

if (!fs.existsSync(path.join(pkg, "esm", "index.js")))
{
    console.error("serve.mjs: " + pkg + "/esm/index.js not found, run make libxmq_lite");
    process.exit(1);
}

http.createServer((req, res) =>
{
    const f = file_of(req.url);
    if (f === null || !fs.existsSync(f) || !fs.statSync(f).isFile())
    {
        res.statusCode = 404;
        res.end("not found");
        return;
    }
    res.setHeader("content-type", (TYPES[path.extname(f)] ?? "application/octet-stream") + "; charset=utf-8");
    fs.createReadStream(f).pipe(res);
}).listen(port, "127.0.0.1", () => console.log("libxmq example: http://127.0.0.1:" + port + "/"));
