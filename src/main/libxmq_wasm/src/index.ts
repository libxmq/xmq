/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// libxmq, the C libxmq as wasm, with the api of xmq.h (D71).
//
//   import { xmqInit, xmqOf, xmqGetRootNode, xmqGetName, xmqFreeDoc } from "libxmq";
//   await xmqInit();
//   const { status, doc } = xmqOf("car { model = Volvo }");
//   console.log(xmqGetName(xmqGetRootNode(doc)));
//   xmqFreeDoc(doc);

/**
 * libxmq: the C library libxmq compiled to wasm, with the api of xmq.h. Every function
 * has the name and the parameters of C, with javascript types: strings, handles of the C
 * pointers, objects for the C structs and javascript functions for the callbacks. It
 * reads and writes xmq, xml, html, json, yaml and clines, runs ixml, xslt 1.0, xsd 1.0
 * and xpath, with the output and messages of the xmq command line. Call await xmqInit()
 * first, and free documents and settings with their xmq.h free functions (or using).
 */
export { xmqInit, xmqIsInitialized, XMQHandle } from "./runtime.js";
export type { XMQOut } from "./runtime.js";
export { NS_NONE, NS_PARENT, NS_HERE, NS_ANCESTOR } from "./marshal.js";
export type {
    XMQNS, XMQAddAttr, XMQAttrList, XMQContentMark, XMQWrite, XMQWriter, XMQNodeCallback,
    XMQXsltLoader, XMQXsltMessageCallback, XMQXsltResultCallback, XMQXsdLoader, XMQXsdMessageCallback,
    XMQXsltSettings, XMQXsdSettings,
} from "./marshal.js";
export * from "./types.js";
export * from "./xmq.js";
