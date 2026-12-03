// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The wasm build of libxmq (scripts/build_libxmq_wasm.sh) loads and runs, through the es
// module glue and the commonjs glue: every function of exports.txt is exported, the
// version is that of dist/VERSION, and xmqOf parses xmq. The calls are made directly on
// the emscripten module, the wrapper with the api of the package comes on top of it.
//   node tests/libxmq_wasm/test_001_build.mjs build/libxmq_wasm
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";

const require = createRequire(import.meta.url);
const dir = path.resolve(process.argv[2]);
const failures = [];

function check(what, ok, detail)
{
    if (!ok) failures.push(what + (detail !== undefined ? ": " + detail : ""));
}

const exported = fs.readFileSync(path.join(dir, "exports.txt"), "utf8").split("\n").filter(l => l !== "");
const version = fs.readFileSync("dist/VERSION", "utf8").trim();

async function test(kind, create)
{
    const m = await create();
    const missing = exported.filter(f => typeof m[f] !== "function");
    check(kind + " exports", missing.length === 0, missing.join(" "));
    check(kind + " version", m.UTF8ToString(m._xmqVersion()) === version, m.UTF8ToString(m._xmqVersion()));

    // XMQReturnDoc xmqOf(const char *s) returns a struct: wasm passes a pointer to the
    // result (status at offset 0, doc at offset 4) as a hidden first argument.
    const of = (text) =>
    {
        const n = m.lengthBytesUTF8(text) + 1;
        const s = m._malloc(n);
        m.stringToUTF8(text, s, n);
        const rd = m._malloc(8);
        m._xmqOf(rd, s);
        m._free(s);
        const status = m.getValue(rd, "i32");
        const doc = m.getValue(rd + 4, "*");
        m._free(rd);
        return { status, doc };
    };
    let rd = of("car { model = Volvo }");
    check(kind + " xmqOf status", rd.status === 0, rd.status);
    const name = m.UTF8ToString(m._xmqGetName(m._xmqGetRootNode(rd.doc)));
    check(kind + " root name", name === "car", name);
    m._xmqFreeDoc(rd.doc);

    rd = of("car {");
    check(kind + " xmqOf error status", rd.status !== 0, rd.status);
    // The message of the native xmq. xmqOf has no source name, it is printed as (null) in
    // C too (see doc/TODO.md).
    const error = m.UTF8ToString(m._xmqDocError(rd.doc));
    check(kind + " xmqOf error message", error.endsWith(":1:5: error: body is not closed\ncar {\n    ^\n"), JSON.stringify(error));
    m._xmqFreeDoc(rd.doc);
}

await test("esm", (await import(path.join(dir, "libxmq.mjs"))).default);
await test("cjs", require(path.join(dir, "libxmq.cjs")));

const size = fs.statSync(path.join(dir, "libxmq.wasm")).size;
if (failures.length === 0)
{
    console.log("OK: wasm build (" + exported.length + " exports, esm and cjs, libxmq.wasm " + size + " bytes)");
    process.exit(0);
}
console.log("ERR: wasm build: " + failures.join(" | "));
process.exit(1);
