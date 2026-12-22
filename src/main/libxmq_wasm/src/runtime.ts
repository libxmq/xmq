/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// The hand written part of the wasm wrapper of xmq.h (D71): loading the wasm module, the
// handles of the C pointers, and the marshalling of strings, buffers, structs and
// callbacks. The wrappers of the functions are generated from xmq.h into xmq.ts by
// generate.mjs, with the help of this file.
//
// Memory: a handle that owns C memory (a document, output settings, a selection...) is
// freed with its xmq.h free function, eg xmqFreeDoc, or with [Symbol.dispose] (using).
// Freeing twice does nothing. A FinalizationRegistry frees a handle that was never freed
// when it is garbage collected, as a safety net. A node or attribute handle refers to its
// document, so the document stays alive as long as the node handle is reachable, and
// using a node of a freed document throws.
//
// Errors: the functions return what the C functions return, eg a status or false. A
// programming error throws: a call before xmqInit, a handle of the wrong type or a freed
// handle. An exception thrown by a javascript callback is caught before it reaches C
// (so that C can clean up), the callback returns stop or failure to C, and the exception
// is thrown again when the C function returns.

import createLibxmqModule from "./glue.js";

/** The emscripten module, set by xmqInit. @internal */
let M: any = null;
let initPromise: Promise<void> | null = null;

/** @internal */
export function wasm(): any
{
    if (M === null)
    {
        throw new Error("libxmq: call await xmqInit() before using the library");
    }
    if (hostMounted) syncCwd(M);
    return M;
}

/**
   Load and instantiate the wasm module, this must be awaited before any other function is called.
   Calling it again returns the same promise.

   @param wasmSource Where to find libxmq.wasm: a url (a string or an URL), or the bytes of the file.
                     The default is the libxmq.wasm file of the package, next to the esm and cjs
                     directories.
*/
export function xmqInit(wasmSource?: string | { readonly href: string } | ArrayBuffer | Uint8Array): Promise<void>
{
    if (initPromise !== null) return initPromise;
    const options: any = {};
    if (wasmSource instanceof ArrayBuffer || wasmSource instanceof Uint8Array)
    {
        options.wasmBinary = wasmSource;
    }
    else if (wasmSource !== undefined)
    {
        const url = typeof wasmSource === "string" ? wasmSource : wasmSource.href;
        options.locateFile = () => url;
    }
    else
    {
        // The glue is esm/glue.js or cjs/glue.js, the wasm file is in the package root.
        options.locateFile = (path: string, prefix: string) => prefix + "../" + path;
    }
    initPromise = createLibxmqModule(options).then((m: any) => { mountHost(m); M = m; });
    return initPromise;
}

const nodeProcess: any = (() =>
{
    const p = (globalThis as any).process;
    return typeof p === "object" && p !== null && typeof p.versions === "object" && typeof p.versions.node === "string" ? p : null;
})();
let hostMounted = false;
let wasmCwd = "";

// In node the host file system is mounted into the module (D72): every directory of the
// root at the same path, so absolute paths work, and the current directory of the module
// follows process.cwd(), so relative paths work. On Windows the directories of the root
// of the drive of the current directory are mounted, and a path is written with / and
// without the drive. The root is listed through a NODEFS mount of it, removed afterwards.
function mountHost(m: any)
{
    if (nodeProcess === null || m.FS === undefined || m.FS.filesystems === undefined || m.FS.filesystems.NODEFS === undefined) return;
    const FS = m.FS;
    const NODEFS = FS.filesystems.NODEFS;
    const win = nodeProcess.platform === "win32";
    const root = win ? String(nodeProcess.cwd()).substring(0, 3) : "/";
    const probe = "/.libxmq_host_root";
    let names: string[];
    try
    {
        FS.mkdir(probe);
        FS.mount(NODEFS, { root }, probe);
        names = FS.readdir(probe).filter((n: string) => n !== "." && n !== ".." &&
                                         (() => { try { return FS.isDir(FS.stat(probe + "/" + n).mode); } catch (e) { return false; } })());
        FS.unmount(probe);
        FS.rmdir(probe);
    }
    catch (e)
    {
        return;
    }
    for (const name of names)
    {
        const point = "/" + name;
        try
        {
            if (!FS.analyzePath(point).exists) FS.mkdir(point);
            FS.mount(NODEFS, { root: root + name }, point);
        }
        catch (e)
        {
            // A directory that emscripten cannot mount over, eg /dev or /proc.
        }
    }
    hostMounted = true;
    syncCwd(m);
}

function syncCwd(m: any)
{
    let cwd = String(nodeProcess.cwd());
    if (cwd === wasmCwd) return;
    wasmCwd = cwd;
    if (nodeProcess.platform === "win32") cwd = cwd.substring(2).replace(/\\/g, "/");
    try { m.FS.chdir(cwd); } catch (e) { /* not mounted */ }
}

/** True when xmqInit has finished. */
export function xmqIsInitialized(): boolean
{
    return M !== null;
}

////////////////////////////////////////////////////////////////////////////////////////
// Handles

interface Held
{
    p: number;
    free: string;
    cleanup: Array<() => void>;
}

const finalizer: FinalizationRegistry<Held> | null =
    typeof FinalizationRegistry !== "undefined"
        ? new FinalizationRegistry<Held>((held) => release(held))
        : null;

function release(held: Held)
{
    const p = held.p;
    held.p = 0;
    if (p !== 0 && M !== null) M["_" + held.free](p);
    const cleanup = held.cleanup;
    held.cleanup = [];
    for (const c of cleanup) c();
}

const disposeSymbol: symbol | undefined = (Symbol as any).dispose;

/** The base of the handles of C pointers. They are made by the library, not with new. */
export abstract class XMQHandle
{
    /** The C pointer, 0 when freed. @internal */
    _p: number;
    /** The handles this handle depends on, eg the document of a node. @internal */
    _deps: XMQHandle[];
    /** The C memory and function table entries owned by the handle. @internal */
    _held: Held | null = null;
    /** Retained values by key (strings, callbacks), released when replaced or freed. @internal */
    _kept: Map<string, () => void> | null = null;

    /** @internal */
    constructor(p: number, deps: XMQHandle[])
    {
        this._p = p;
        this._deps = deps;
    }

    /** The name of the C type. @internal */
    abstract get _type(): string;

    /** True if the handle and the handles it depends on are not freed. */
    get alive(): boolean
    {
        if (this._p === 0) return false;
        for (const d of this._deps) if (!d.alive) return false;
        return true;
    }

    /** The C pointer, as a number, eg to compare two node handles. */
    get pointer(): number
    {
        return this._p;
    }
}

// Every handle class gets [Symbol.dispose] when the runtime has it, it frees an owned handle.
/** @internal */
export function installDispose(cls: any, freeName: string)
{
    if (disposeSymbol === undefined) return;
    Object.defineProperty(cls.prototype, disposeSymbol, {
        value: function (this: XMQHandle) { freeHandle(this, cls, freeName); },
        writable: true,
        configurable: true,
    });
}

/** Make a handle own its pointer, freed by the C function freeName. @internal */
export function own<T extends XMQHandle>(h: T, freeName: string): T
{
    const held: Held = { p: h._p, free: freeName, cleanup: [] };
    h._held = held;
    if (finalizer !== null) finalizer.register(h, held, h);
    return h;
}

/** Free an owned handle with the C function freeName. Null and freed handles do nothing. @internal */
export function freeHandle(h: XMQHandle | null | undefined, cls: any, freeName: string)
{
    if (h === null || h === undefined) return;
    checkType(h, cls, "the argument");
    if (h._p === 0) return;
    wasm();
    const held = h._held;
    h._p = 0;
    if (held !== null)
    {
        if (finalizer !== null) finalizer.unregister(h);
        release(held);
    }
    else
    {
        // Not owned by javascript, should not happen for the free functions.
        throw new Error("libxmq: " + freeName + " of a handle that is not owned");
    }
}

/** The handle is given to C, which frees it (eg the document returned by a loader). @internal */
export function disown(h: XMQHandle)
{
    const held = h._held;
    h._p = 0;
    if (held !== null)
    {
        if (finalizer !== null) finalizer.unregister(h);
        held.p = 0;
        release(held);
        h._held = null;
    }
}

/** Run cleanup when the owned handle h is freed. @internal */
export function onFree(h: XMQHandle, cleanup: () => void)
{
    if (h._held !== null) h._held.cleanup.push(cleanup);
    else cleanup();
}

/** Retain a value under key in h, release the previous one of the key. @internal */
export function keep(h: XMQHandle, key: string, releaseFn: () => void)
{
    if (h._kept === null)
    {
        const kept = new Map<string, () => void>();
        h._kept = kept;
        onFree(h, () => { for (const r of kept.values()) r(); kept.clear(); });
    }
    const old = h._kept.get(key);
    h._kept.set(key, releaseFn);
    if (old !== undefined) old();
}

function checkType(h: any, cls: any, what: string)
{
    if (!(h instanceof cls))
    {
        throw new TypeError("libxmq: " + what + " is not a " + cls.typeName);
    }
}

function checkAlive(h: XMQHandle, what: string)
{
    if (h._p === 0) throw new Error("libxmq: " + what + " is a freed " + h._type);
    for (const d of h._deps) checkAlive(d, what + " (its " + d._type + ")");
}

/** The pointer of a handle argument, 0 for null. @internal */
export function ptr(h: XMQHandle | null | undefined, cls: any, what: string): number
{
    if (h === null || h === undefined) return 0;
    checkType(h, cls, what);
    checkAlive(h, what);
    return h._p;
}

////////////////////////////////////////////////////////////////////////////////////////
// Values

/** A value that a function sets, for the C out parameters, eg char **error. */
export interface XMQOut<T>
{
    value: T;
}

/** Pointers and size_t are unsigned 32 bit, the memory can be up to 4 GB. @internal */
export function u32(x: number): number
{
    return x >>> 0;
}

/** Copy a string into C memory, freed with the allocations a. Null gives NULL. @internal */
export function cstr(s: string | null | undefined, a: number[]): number
{
    if (s === null || s === undefined) return 0;
    const m = wasm();
    const n = m.lengthBytesUTF8(s) + 1;
    const p = u32(m._malloc(n));
    if (p === 0) throw new Error("libxmq: out of memory");
    m.stringToUTF8(s, p, n);
    a.push(p);
    return p;
}

/** Copy a string into C memory that is not freed after the call. @internal */
export function cstrKept(s: string | null | undefined): number
{
    const a: number[] = [];
    return cstr(s, a);
}

/** The byte length of the UTF-8 of a string. @internal */
export function utf8Length(s: string): number
{
    return wasm().lengthBytesUTF8(s);
}

/** Copy a buffer, a string as UTF-8 or bytes, into C memory with a NUL after it. Returns start and stop. @internal */
export function cbuf(b: string | Uint8Array, a: number[]): [number, number]
{
    const m = wasm();
    if (typeof b === "string")
    {
        const n = m.lengthBytesUTF8(b);
        const p = u32(m._malloc(n + 1));
        if (p === 0) throw new Error("libxmq: out of memory");
        m.stringToUTF8(b, p, n + 1);
        a.push(p);
        return [p, p + n];
    }
    if (!(b instanceof Uint8Array)) throw new TypeError("libxmq: a buffer is a string or an Uint8Array");
    const n = b.length;
    const p = u32(m._malloc(n + 1));
    if (p === 0) throw new Error("libxmq: out of memory");
    m.HEAPU8.set(b, p);
    m.HEAPU8[p + n] = 0;
    a.push(p);
    return [p, p + n];
}

/** Allocate n zeroed bytes, freed with the allocations a. @internal */
export function calloc(n: number, a: number[]): number
{
    const m = wasm();
    const p = u32(m._malloc(n));
    if (p === 0) throw new Error("libxmq: out of memory");
    m.HEAPU8.fill(0, p, p + n);
    a.push(p);
    return p;
}

/** Free the allocations a. @internal */
export function freeAll(a: number[])
{
    const m = M;
    if (m === null) return;
    for (const p of a) m._free(p);
    a.length = 0;
}

/** A NUL terminated string from C, null for NULL. @internal */
export function jstr(p: number): string | null
{
    p = u32(p);
    if (p === 0) return null;
    return wasm().UTF8ToString(p);
}

/** A string from C that the caller frees, null for NULL. @internal */
export function jstrFree(p: number): string | null
{
    p = u32(p);
    if (p === 0) return null;
    const m = wasm();
    const s = m.UTF8ToString(p);
    m._free(p);
    return s;
}

/** A copy of the bytes start <= i < stop. @internal */
export function jbytes(start: number, stop: number): Uint8Array
{
    return wasm().HEAPU8.slice(u32(start), u32(stop));
}

/** Read a 32 bit value at p. @internal */
export function peek32(p: number): number
{
    return wasm().getValue(p, "i32");
}

/** Read a 64 bit signed integer at p. @internal */
export function peek64(p: number): bigint
{
    const m = wasm();
    return new DataView(m.HEAPU8.buffer).getBigInt64(p, true);
}

/** Read a double at p. @internal */
export function peekDouble(p: number): number
{
    const m = wasm();
    return new DataView(m.HEAPU8.buffer).getFloat64(p, true);
}

/** Read a pointer or size_t at p. @internal */
export function peekPtr(p: number): number
{
    return u32(wasm().getValue(p, "i32"));
}

/** Write a 32 bit value at p. @internal */
export function poke32(p: number, v: number)
{
    wasm().setValue(p, v, "i32");
}

////////////////////////////////////////////////////////////////////////////////////////
// Callbacks

let pendingError: { error: unknown } | null = null;

/** Remember an exception of a callback, the first one is thrown again by rethrow. @internal */
export function catchCallback(error: unknown)
{
    if (pendingError === null) pendingError = { error };
}

/** Throw the exception of a callback, called when a C function has returned. @internal */
export function rethrow()
{
    if (pendingError !== null)
    {
        const e = pendingError.error;
        pendingError = null;
        throw e;
    }
}

/** Add a javascript function to the function table, returns its index. @internal */
export function addFunction(f: (...args: any[]) => any, sig: string): number
{
    return wasm().addFunction(f, sig);
}

/** Remove a function added with addFunction. @internal */
export function removeFunction(index: number)
{
    if (M !== null && index !== 0) M.removeFunction(index);
}

/** A decoder of UTF-8 chunks that may split a character. @internal */
export function streamDecoder(): (start: number, stop: number) => string
{
    const decoder = new TextDecoder("utf-8");
    return (start: number, stop: number) =>
    {
        const m = wasm();
        start = u32(start);
        stop = u32(stop);
        if (stop === 0)
        {
            let e = start;
            while (m.HEAPU8[e] !== 0) e++;
            stop = e;
        }
        return decoder.decode(m.HEAPU8.subarray(start, stop), { stream: true });
    };
}
