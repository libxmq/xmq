/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The hand written marshalling of the structs and callbacks of xmq.h, used by the
// generated xmq.ts. In wasm a struct argument is passed as a pointer to a copy, and a
// struct result is written to memory that the caller passes as a hidden first argument.

import {
    XMQHandle, XMQOut, wasm, own, ptr, keep, onFree, disown, u32, cstr, calloc, jstr, jbytes,
    peekPtr, poke32, addFunction, removeFunction, catchCallback, streamDecoder,
} from "./runtime.js";
import {
    XMQDoc, XMQNode, XMQOutputSettings, NamespaceAction, XMQProceed,
    XMQ_NS_NONE, XMQ_NS_PARENT, XMQ_NS_HERE, XMQ_NS_ANCESTOR, XMQ_CONTINUE, XMQ_STOP,
} from "./types.js";

////////////////////////////////////////////////////////////////////////////////////////
// Handles

/** A handle of a pointer that the caller owns, null for NULL. @internal */
export function owned<T extends XMQHandle>(cls: any, p: number, deps: XMQHandle[]): T | null
{
    p = u32(p);
    if (p === 0) return null;
    return own(new cls(p, deps) as T, cls.freeName);
}

/** A handle of a pointer that belongs to the owner (eg a node of a document), null for NULL. @internal */
export function borrowed<T extends XMQHandle>(cls: any, p: number, owner: XMQHandle | null): T | null
{
    p = u32(p);
    if (p === 0) return null;
    return new cls(p, owner === null ? [] : [owner]) as T;
}

/** The handles that are not null. @internal */
export function deps(...hs: Array<XMQHandle | null | undefined>): XMQHandle[]
{
    return hs.filter((h): h is XMQHandle => h !== null && h !== undefined);
}

const keptGlobals = new Map<string, number>();

/** Keep a string that C stores in a global, free the earlier one. @internal */
export function keepGlobal(key: string, p: number)
{
    const old = keptGlobals.get(key);
    keptGlobals.set(key, p);
    if (old !== undefined && old !== 0) wasm()._free(old);
}

////////////////////////////////////////////////////////////////////////////////////////
// Namespaces

/** The namespace of a new element or attribute, see NS_NONE, NS_PARENT, NS_HERE and NS_ANCESTOR. */
export interface XMQNS
{
    action: NamespaceAction;
    /** A prefix (xyz) can be encoded into the uri: "{xyz}urn:myapp" */
    uri?: string | null;
}

/** Assign no namespace to this node. */
export const NS_NONE: XMQNS = Object.freeze({ action: XMQ_NS_NONE, uri: null });
/** Use the namespace of the parent. */
export const NS_PARENT: XMQNS = Object.freeze({ action: XMQ_NS_PARENT, uri: null });
/** Declare and use the namespace uri here. */
export function NS_HERE(uri: string): XMQNS
{
    return { action: XMQ_NS_HERE, uri };
}
/** Use the namespace uri declared by an ancestor. */
export function NS_ANCESTOR(uri: string): XMQNS
{
    return { action: XMQ_NS_ANCESTOR, uri };
}

/** struct XMQNS { NamespaceAction action; const char *uri; } @internal */
export function cns(ns: XMQNS, a: number[]): number
{
    if (ns === null || ns === undefined) throw new TypeError("libxmq: the namespace is not an XMQNS, eg NS_NONE");
    const p = calloc(8, a);
    poke32(p, ns.action);
    poke32(p + 4, cstr(ns.uri, a));
    return p;
}

////////////////////////////////////////////////////////////////////////////////////////
// Attributes

/** An attribute to add. */
export interface XMQAddAttr
{
    name: string;
    value: string;
}

/** The attributes to add, count is the length of the array if it is left out. */
export interface XMQAttrList
{
    array: readonly XMQAddAttr[];
    count?: number;
}

/** struct XMQAttrList { const XMQAddAttr *array; size_t count; } @internal */
export function cattrs(list: XMQAttrList, a: number[]): number
{
    const count = list.count === undefined ? list.array.length : list.count;
    if (count > list.array.length) throw new RangeError("libxmq: the count of the attributes is larger than the array");
    const arr = calloc(Math.max(count, 1) * 8, a);
    for (let i = 0; i < count; i++)
    {
        poke32(arr + 8 * i, cstr(list.array[i].name, a));
        poke32(arr + 8 * i + 4, cstr(list.array[i].value, a));
    }
    const p = calloc(8, a);
    poke32(p, arr);
    poke32(p + 4, count);
    return p;
}

////////////////////////////////////////////////////////////////////////////////////////
// Content marks

/** The mark of xmqContentMark, to be given to xmqWrapContent. */
export interface XMQContentMark
{
    readonly child: number;
    readonly text_len: number;
    readonly attr: number;
}

/** struct XMQContentMark { void *child; size_t text_len; void *attr; } @internal */
export function cmark(mark: XMQContentMark, a: number[]): number
{
    const p = calloc(12, a);
    poke32(p, mark.child);
    poke32(p + 4, mark.text_len);
    poke32(p + 8, mark.attr);
    return p;
}

/** The content mark written by C at p. @internal */
export function jmark(p: number, _owner: XMQHandle | null): XMQContentMark
{
    return Object.freeze({ child: peekPtr(p), text_len: peekPtr(p + 4), attr: peekPtr(p + 8) });
}

////////////////////////////////////////////////////////////////////////////////////////
// Writers

/**
   The function invoked by the printer to write output, it returns true if the writing
   was successful. The text of a call can end in the middle of a character, it is decoded
   as a stream, the rest comes with the next call.
*/
export type XMQWrite = (writer_state: unknown, text: string) => boolean;

/** A writer, the writer_state is given to the write function. */
export interface XMQWriter
{
    writer_state?: unknown;
    write: XMQWrite;
}

/** struct XMQWriter { void *writer_state; XMQWrite write; }, the function is kept by os. @internal */
export function cwriter(os: XMQOutputSettings, key: string, w: XMQWriter, a: number[]): number
{
    ptr(os, XMQOutputSettings, "the output settings");
    if (w === null || w === undefined || typeof w.write !== "function")
    {
        throw new TypeError("libxmq: the writer has no write function");
    }
    const decode = streamDecoder();
    const state = w.writer_state;
    const write = w.write;
    const f = addFunction((_state: number, start: number, stop: number) =>
    {
        try
        {
            if (u32(start) === 0) return 1;
            return write(state, decode(start, stop)) ? 1 : 0;
        }
        catch (e)
        {
            catchCallback(e);
            return 0;
        }
    }, "iiii");
    keep(os, "writer." + key, () => removeFunction(f));
    const p = calloc(8, a);
    poke32(p, 0);
    poke32(p + 4, f);
    return p;
}

////////////////////////////////////////////////////////////////////////////////////////
// Printing to memory

// The cleanup of a handle (see keep) must not refer to the handle, the finalization
// registry would then keep it alive.
interface PrintMemory
{
    cells: number; // char *start, char *stop
    output: XMQOut<string | null>;
}

// The memory outputs of the output settings. The settings are found again after a print
// through the arguments, eg the parse state of xmqTokenizeBuffer uses its settings.
const printMemories = new WeakMap<XMQOutputSettings, PrintMemory>();

function printMemoryOf(os: XMQOutputSettings): PrintMemory
{
    let pm = printMemories.get(os);
    if (pm === undefined)
    {
        const m = wasm();
        const cells = u32(m._malloc(8));
        poke32(cells, 0);
        poke32(cells + 4, 0);
        pm = { cells, output: { value: null } };
        printMemories.set(os, pm);
        const self = pm;
        keep(os, "printMemory", () =>
        {
            const start = peekPtr(self.cells);
            if (start !== 0) wasm()._free(start);
            wasm()._free(self.cells);
        });
    }
    return pm;
}

/** The char **start of xmqSetupPrintMemory, the output gets the text. @internal */
export function printMemory(os: XMQOutputSettings, output: XMQOut<string | null>): number
{
    ptr(os, XMQOutputSettings, "ps");
    if (output === null || typeof output !== "object") throw new TypeError("libxmq: the output is not an XMQOut, eg { value: null }");
    const pm = printMemoryOf(os);
    pm.output = output;
    return pm.cells;
}

/** The char **stop of xmqSetupPrintMemory. @internal */
export function printMemoryStop(os: XMQOutputSettings): number
{
    return printMemoryOf(os).cells + 4;
}

/** After a print: move the printed text of the memory outputs of the arguments into their XMQOut. @internal */
export function printed(...args: Array<XMQHandle | null | undefined>)
{
    const seen = new Set<XMQHandle>();
    const visit = (h: XMQHandle | null | undefined) =>
    {
        if (h === null || h === undefined || seen.has(h)) return;
        seen.add(h);
        if (h instanceof XMQOutputSettings) harvest(h);
        for (const d of h._deps) visit(d);
    };
    for (const h of args) visit(h);
}

function harvest(os: XMQOutputSettings)
{
    const pm = printMemories.get(os);
    if (pm !== undefined)
    {
        const start = peekPtr(pm.cells);
        if (start === 0) return;
        const stop = peekPtr(pm.cells + 4);
        pm.output.value = new TextDecoder("utf-8").decode(jbytes(start, stop));
        wasm()._free(start);
        poke32(pm.cells, 0);
        poke32(pm.cells + 4, 0);
    }
}

/** The bytes of xmqSaveXsltResult, freed. @internal */
export function savedBytes(r: number, lenCell: number): Uint8Array | null
{
    r = u32(r);
    if (r === 0) return null;
    const bytes = jbytes(r, r + peekPtr(lenCell));
    wasm()._free(r);
    return bytes;
}

////////////////////////////////////////////////////////////////////////////////////////
// Node callbacks

/** The function type which is called by foreach functions, returns XMQ_CONTINUE or XMQ_STOP. */
export type XMQNodeCallback = (doc: XMQDoc, node: XMQNode, user_data: unknown) => XMQProceed | void;

/** A table entry for the callback of xmqForeach, removed after the call. @internal */
export function nodeCallback(cb: XMQNodeCallback | null, user_data: unknown, doc: XMQDoc | null): number
{
    if (cb === null || cb === undefined) return 0;
    if (typeof cb !== "function") throw new TypeError("libxmq: the callback is not a function");
    return addFunction((_doc: number, node: number, _ud: number) =>
    {
        try
        {
            const n = borrowed<XMQNode>(XMQNode, node, doc) as XMQNode;
            const r = cb(doc as XMQDoc, n, user_data);
            return r === undefined ? XMQ_CONTINUE : r;
        }
        catch (e)
        {
            catchCallback(e);
            return XMQ_STOP;
        }
    }, "iiii");
}

////////////////////////////////////////////////////////////////////////////////////////
// xslt and xsd settings

/** Load the document at uri, return null if it cannot be loaded. The document is given to libxmq, which frees it. */
export type XMQXsltLoader = (user_data: unknown, uri: string) => XMQDoc | null;
/** Receives the messages of the stylesheet, eg xsl:message. */
export type XMQXsltMessageCallback = (user_data: unknown, message: string) => void;
/** Receives a result of xsl:result-document when the transform has succeeded. The uri is absolute, the
    text is the serialized result in the encoding that the stylesheet asks for (decode it with a
    TextDecoder). The result is only valid during the call. Return false, or throw, when the result
    cannot be stored, then the transform fails. */
export type XMQXsltResultCallback = (user_data: unknown, uri: string, result: XMQDoc, text: Uint8Array) => boolean | void;
/** Load the schema document at uri, return null if it cannot be loaded. The document is given to libxmq, which frees it. */
export type XMQXsdLoader = (user_data: unknown, uri: string) => XMQDoc | null;
/** Receives the messages of the schema compilation and the validation. */
export type XMQXsdMessageCallback = (user_data: unknown, message: string, is_warning: boolean) => void;

/** The settings for compiling a stylesheet, null functions give the defaults. */
export interface XMQXsltSettings
{
    loader?: XMQXsltLoader | null;
    loader_user_data?: unknown;
    message_callback?: XMQXsltMessageCallback | null;
    message_user_data?: unknown;
    /** Without it the results are written to files. */
    result_callback?: XMQXsltResultCallback | null;
    result_user_data?: unknown;
    /** The packages that xsl:use-package (XSLT 3.0) can use, they are only read by the compilation. */
    packages?: XMQDoc[] | null;
}

/** The settings for compiling a schema, null functions give the defaults. */
export interface XMQXsdSettings
{
    loader?: XMQXsdLoader | null;
    loader_user_data?: unknown;
    message_callback?: XMQXsdMessageCallback | null;
    message_user_data?: unknown;
}

/** The settings struct in C memory, and how to keep its callbacks with the compiled result. @internal */
export interface CSettings
{
    p: number;
    keepWith(h: XMQHandle | null): void;
}

function loaderFunction(loader: ((ud: unknown, uri: string) => XMQDoc | null), ud: unknown): number
{
    return addFunction((_ud: number, uri: number) =>
    {
        try
        {
            const d = loader(ud, jstr(uri) as string);
            if (d === null || d === undefined) return 0;
            const p = ptr(d, XMQDoc, "the loaded document");
            // libxmq frees the loaded document.
            disown(d);
            return p;
        }
        catch (e)
        {
            catchCallback(e);
            return 0;
        }
    }, "iii");
}

/** A table entry for an xsd message callback. @internal */
export function xsdMessageCallback(cb: XMQXsdMessageCallback | null, ud: unknown): number
{
    if (cb === null || cb === undefined) return 0;
    if (typeof cb !== "function") throw new TypeError("libxmq: the message callback is not a function");
    return addFunction((_ud: number, message: number, is_warning: number) =>
    {
        try
        {
            cb(ud, jstr(message) as string, is_warning !== 0);
        }
        catch (e)
        {
            catchCallback(e);
        }
    }, "viii");
}

function xsltMessageCallback(cb: XMQXsltMessageCallback | null | undefined, ud: unknown): number
{
    if (cb === null || cb === undefined) return 0;
    if (typeof cb !== "function") throw new TypeError("libxmq: the message callback is not a function");
    return addFunction((_ud: number, message: number) =>
    {
        try
        {
            cb(ud, jstr(message) as string);
        }
        catch (e)
        {
            catchCallback(e);
        }
    }, "vii");
}

function xsltResultCallback(cb: XMQXsltResultCallback | null | undefined, ud: unknown): number
{
    if (cb === null || cb === undefined) return 0;
    if (typeof cb !== "function") throw new TypeError("libxmq: the result callback is not a function");
    return addFunction((_ud: number, uri: number, result: number, text: number, len: number) =>
    {
        const doc = borrowed<XMQDoc>(XMQDoc, result, null) as XMQDoc;
        try
        {
            return cb(ud, jstr(uri) as string, doc, jbytes(u32(text), u32(text) + u32(len))) === false ? 0 : 1;
        }
        catch (e)
        {
            catchCallback(e);
            return 0;
        }
        finally
        {
            // libxmq frees the result after the call.
            disown(doc);
        }
    }, "iiiiii");
}

function csettings(loader: number, message: number, result: number, a: number[], packages: XMQDoc[] = []): CSettings
{
    const p = calloc(32, a);
    poke32(p, loader);
    poke32(p + 8, message);
    poke32(p + 16, result);
    if (packages.length)
    {
        // An array of XMQDoc*, the documents stay owned by the caller.
        const array = calloc(4 * packages.length, a);
        packages.forEach((d, i) => poke32(array + 4 * i, ptr(d, XMQDoc, "a package")));
        poke32(p + 24, array);
        poke32(p + 28, packages.length);
    }
    return {
        p,
        keepWith(h: XMQHandle | null)
        {
            const remove = () => { removeFunction(loader); removeFunction(message); removeFunction(result); };
            if (h === null) remove();
            else onFree(h, remove);
        },
    };
}

const NO_SETTINGS: CSettings = { p: 0, keepWith() { } };

/** struct XMQXsltSettings, its callbacks live as long as the compiled stylesheet. @internal */
export function settingsXslt(s: XMQXsltSettings | null, a: number[]): CSettings
{
    if (s === null || s === undefined) return NO_SETTINGS;
    const loader = s.loader ? loaderFunction(s.loader, s.loader_user_data) : 0;
    const message = xsltMessageCallback(s.message_callback, s.message_user_data);
    const result = xsltResultCallback(s.result_callback, s.result_user_data);
    return csettings(loader, message, result, a, s.packages ?? []);
}

/** struct XMQXsdSettings, its callbacks live as long as the compiled schema. @internal */
export function settingsXsd(s: XMQXsdSettings | null, a: number[]): CSettings
{
    if (s === null || s === undefined) return NO_SETTINGS;
    const loader = s.loader ? loaderFunction(s.loader, s.loader_user_data) : 0;
    const message = xsdMessageCallback(s.message_callback ?? null, s.message_user_data);
    return csettings(loader, message, 0, a);
}
