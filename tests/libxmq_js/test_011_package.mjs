// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// The npm package of libxmq for javascript as a user gets it: the package is packed with
// scripts/build_libxmq_js_package.sh (make libxmq_js_package), the .tgz is installed with
// npm install into an empty project (offline, the package has no dependencies), and a
// script with import and one with require parse, print and convert to json with it.
// The .tgz must hold only the package: esm/, cjs/ (with their .d.ts), package.json,
// README.md and LICENSE.
//   node tests/libxmq_js/test_011_package.mjs build/libxmq_js/package OUTPUT_DIR
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

const pkg = path.resolve(process.argv[2]);
const output = path.join(path.resolve(process.argv[3]), "package");
const tools = path.join(path.dirname(pkg), "tools", "node_modules");

let failed = 0;
function err(m)
{
    console.log("ERR: package " + m);
    failed++;
}

fs.rmSync(output, { recursive: true, force: true });
fs.mkdirSync(output, { recursive: true });
const pack = spawnSync("scripts/build_libxmq_js_package.sh", [pkg, output], { encoding: "utf8" });
const tgz = fs.readdirSync(output).find(f => /^libxmq-.*\.tgz$/.test(f));
if (pack.status !== 0 || tgz === undefined)
{
    err("pack failed\n" + pack.stdout + pack.stderr);
    process.exit(1);
}

// What the .tgz holds.
const files = spawnSync("tar", ["tzf", path.join(output, tgz)], { encoding: "utf8" }).stdout.split("\n").filter(f => f !== "");
const strays = files.filter(f => !/^package\/((esm|cjs)\/[a-z]+\.(js|d\.ts)|cjs\/package\.json|package\.json|README\.md|LICENSE)$/.test(f));
if (strays.length > 0) err("unexpected files in " + tgz + ": " + strays.join(" "));
for (const f of ["package/esm/index.js", "package/esm/index.d.ts", "package/cjs/index.js", "package/cjs/index.d.ts", "package/README.md", "package/LICENSE"])
{
    if (!files.includes(f)) err(f + " missing in " + tgz);
}

// Install it into an empty project. Then @xmldom/xmldom (the DOM for node) of the build
// tools is linked in, after npm install, since npm would prune it through the link.
const project = path.join(output, "project");
fs.mkdirSync(project, { recursive: true });
fs.writeFileSync(path.join(project, "package.json"), JSON.stringify({ private: true }));
const inst = spawnSync("npm", ["install", "--offline", "--no-audit", "--no-fund", "--no-save", "--silent", path.join(output, tgz)], { cwd: project, encoding: "utf8" });
if (inst.status !== 0) err("npm install " + tgz + " failed\n" + inst.stdout + inst.stderr);
else fs.symlinkSync(path.join(tools, "@xmldom"), path.join(project, "node_modules", "@xmldom"));

const expected_print = "car {\n    model = Volvo\n    year  = 1999\n}";
const expected_json = '{"_":"car","model":"Volvo","year":1999}';
fs.writeFileSync(path.join(project, "use.mjs"),
    'import { parse, print, toJson } from "libxmq";\n' +
    'import { DOMImplementation } from "@xmldom/xmldom";\n' +
    'const doc = parse("car { model = Volvo year = 1999 }", { dom: new DOMImplementation() });\n' +
    'console.log(JSON.stringify([print(doc), JSON.stringify(toJson(doc))]));\n');
fs.writeFileSync(path.join(project, "use.cjs"),
    'const { parse, print, toJson } = require("libxmq");\n' +
    'const { DOMImplementation } = require("@xmldom/xmldom");\n' +
    'const doc = parse("car { model = Volvo year = 1999 }", { dom: new DOMImplementation() });\n' +
    'console.log(JSON.stringify([print(doc), JSON.stringify(toJson(doc))]));\n');
let runs = 0;
if (failed === 0)
{
    for (const f of ["use.mjs", "use.cjs"])
    {
        const r = spawnSync("node", [f], { cwd: project, encoding: "utf8" });
        const want = JSON.stringify([expected_print, expected_json]);
        if (r.status !== 0 || r.stdout.trim() !== want) err("node " + f + " gave\n" + r.stdout + r.stderr + "expected\n" + want);
        else runs++;
    }
}

if (failed === 0) console.log("OK: package (" + tgz + ", " + files.length + " files, installed with npm, import and require work)");
process.exit(failed === 0 ? 0 : 1);
