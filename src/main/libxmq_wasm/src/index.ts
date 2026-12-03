/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// libxmq, the C libxmq as wasm, with the api of xmq.h (D26).
//
//   import { xmqInit, xmqOf, xmqGetRootNode, xmqGetName, xmqFreeDoc } from "libxmq";
//   await xmqInit();
//   const { status, doc } = xmqOf("car { model = Volvo }");
//   console.log(xmqGetName(xmqGetRootNode(doc)));
//   xmqFreeDoc(doc);

export { xmqInit, xmqIsInitialized, XMQHandle } from "./runtime.js";
export type { XMQOut } from "./runtime.js";
export { NS_NONE, NS_PARENT, NS_HERE, NS_ANCESTOR } from "./marshal.js";
export type {
    XMQNS, XMQAddAttr, XMQAttrList, XMQContentMark, XMQWrite, XMQWriter, XMQNodeCallback,
    XMQXsltLoader, XMQXsltMessageCallback, XMQXsdLoader, XMQXsdMessageCallback,
    XMQXsltSettings, XMQXsdSettings,
} from "./marshal.js";
export * from "./types.js";
export * from "./xmq.js";
