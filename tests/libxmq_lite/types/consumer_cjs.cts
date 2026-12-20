// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
// A typescript user of libxmq as commonjs (require) in node.
// Compiled and run by tests/libxmq_lite/test_009_types.mjs.
import libxmq = require("libxmq-lite");

const doc = libxmq.parse("a = 1 b = 2");
const text: string = libxmq.print(doc);
const value = libxmq.toJson(doc);
const ok = text === "a = 1\nb = 2" && JSON.stringify(value) === "[1,2]";
console.log(ok ? "OK: cjs consumer" : "ERROR: cjs consumer " + JSON.stringify([text, value]));
