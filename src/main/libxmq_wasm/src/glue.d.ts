/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The emscripten glue (libxmq.mjs or libxmq.cjs, copied as glue.js), a factory of the module.
declare function createLibxmqModule(options?: object): Promise<any>;
export default createLibxmqModule;
