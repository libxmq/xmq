// libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
//
// Generate the typescript wrapper of xmq.h for the wasm package libxmq (D71):
//   node src/main/libxmq_wasm/generate.mjs api.json exports.txt outdir
// api.json is xmq.h as data (xmq_h_api.xslq), exports.txt the functions that the wasm
// build exports (scripts/build_libxmq_wasm.sh), or - for the functions of xmq.h that are
// not in not_implemented.txt (the api page is made without emscripten). It writes outdir/types.ts (the enums and
// the handle classes) and outdir/xmq.ts (the functions).
//
// Every function of xmq.h keeps its C name and its parameters, with javascript types:
//   const char *          string (null for NULL when the doc of the parameter allows it)
//   char * returned       string, freed by the wrapper
//   start, stop           one buffer parameter: a string (UTF-8) or an Uint8Array
//   text, len             one string parameter
//   XMQDoc * etc          a handle, see runtime.ts
//   XMQStatus f(..., XMQDoc **doc)  f(...) returns an object { rc, doc } (D105, D155): a trailing
//                         out-parameter of a handle or a char ** becomes a field of the result,
//                         named after its type (doc, node, attr, selection, query, xslt, xsd, settings,
//                         callbacks, state, lc, string); the getters give { rc, string },
//                         { rc, int }, { rc, long } or { rc, double }, null unless
//                         rc is XMQ_OK (D148)
//   char **, size_t *, XMQNode **  an XMQOut { value } that receives the value
//   callback, user_data   a javascript function and any javascript value
//   int64_t               bigint
// A function is either wrapped or listed in EXCLUDED with the reason; a type that this
// file does not know is an error, so a new function in xmq.h cannot be forgotten.

import fs from "node:fs";

const [apiFile, exportsFile, outDir] = process.argv.slice(2);
if (!outDir)
{
    console.error("Usage: generate.mjs api.json exports.txt outdir");
    process.exit(1);
}

const api = JSON.parse(fs.readFileSync(apiFile, "utf8"));
function lines(file)
{
    return fs.readFileSync(file, "utf8").split("\n").filter(l => l !== "" && !l.startsWith("#"));
}
const notImplemented = new Set(lines(new URL("not_implemented.txt", import.meta.url)));
const exported = exportsFile === "-"
    ? new Set(api.functions.map(f => f.name).filter(n => !notImplemented.has(n)))
    : new Set(lines(exportsFile).map(l => l.slice(1)));

// The functions of xmq.h that are not wrapped, with the reason. A function that is not
// implemented (src/main/libxmq_wasm/not_implemented.txt) is not exported by the wasm build,
// it is excluded with that reason automatically.
const EXCLUDED = {
    xmqLinePrintf: "variable arguments (...) cannot be passed from javascript, build the document and use xmqLineDoc",
    xmqLineVPrintf: "a va_list cannot be made in javascript, build the document and use xmqLineDoc",
    xmqParseReader: "an XMQReader calls back into C, read the text in javascript and use xmqParseBuffer",
    xmqSetupPrintFileDescriptor: "a file descriptor of the wasm file system is not a javascript one, use xmqSetupPrintFile or xmqSetupPrintMemory",
    xmqTokenizeFileDescriptor: "a file descriptor of the wasm file system is not a javascript one, use xmqTokenizeFile or xmqTokenizeBuffer",
};

// The handles. An owned handle is freed with its free function, a borrowed one (a node or
// an attribute) belongs to its document.
const OWNED = {
    XMQDoc: "xmqFreeDoc",
    XMQOutputSettings: "xmqFreeOutputSettings",
    XMQParseCallbacks: "xmqFreeParseCallbacks",
    XMQParseState: "xmqFreeParseState",
    XMQSelection: "xmqFreeSelection",
    XMQQuery: "xmqFreeQuery",
    XMQLineConfig: "xmqFreeLineConfig",
    XMQXslt: "xmqFreeXslt",
    XMQXsd: "xmqFreeXsd",
    XMQPermissions: "xmqFreePermissions",
    XMQXPath3: "xmqFreeXPath3",
    XMQSequence: "xmqFreeSequence",
};
const BORROWED = ["XMQNode", "XMQAttr"];
const HANDLES = [...Object.keys(OWNED), ...BORROWED];
const FREE_FUNCTIONS = new Set(Object.values(OWNED));

// An owned handle returned by these functions uses the handles of the arguments, eg a
// selection uses its document. Other owned results (a compiled stylesheet, the result of a
// transform) are independent of the arguments.
const RESULT_USES_ARGS = new Set(["xmqNewParseState", "xmqSelect", "xmqSelectRel", "xmqNewQuery", "xmqSelect3", "xmqSelect3Rel"]);

// The first handle uses the second one until it is freed: the C function keeps the pointer.
const ARG_USES_ARG = { xmqSetXPath3ParamDoc: ["xp", "doc"], xmqSetXsltParamDoc: ["xslt", "doc"] };

// A const char * that C keeps (it does not copy the string): the string is kept in C memory
// until it is replaced, or the handle of the first argument is freed, or forever for a global.
const KEPT_STRINGS = {
    xmqSetRenderTheme: ["theme_spec"],
    xmqOverrideSettings: ["indentation_space", "explicit_space", "explicit_tab", "explicit_cr", "explicit_nl"],
    xmqRenderHtmlSettings: ["use_id", "use_class"],
    xmqLogFilter: ["log_filter"],
};

// After these functions the memory output of xmqSetupPrintMemory is ready.
const PRINTS = new Set(["xmqPrint", "xmqTokenizeBuffer", "xmqTokenizeFile"]);

const enums = new Map();
const enumDocs = new Map();
for (const e of api.enums)
{
    let next = 0;
    const values = [];
    for (const v of e.values)
    {
        const n = (typeof v.number === "number" || (typeof v.number === "string" && v.number !== "")) ? Number(v.number) : next;
        if (!Number.isInteger(n)) throw new Error("enum " + e.name + "." + v.name + ": cannot read the value " + JSON.stringify(v.number));
        values.push({ name: v.name, number: n, doc: typeof v.doc === "string" ? v.doc : "" });
        next = n + 1;
    }
    enums.set(e.name, values);
    enumDocs.set(e.name, typeof e.doc === "string" ? e.doc : "");
}

// The results of a function that returns an XMQStatus and gives its value through a trailing
// out-parameter (D105), by the type of the out-parameter.
const OUT_RETURNS = {
    "XMQDoc * *": { name: "XMQReturnDoc", field: "doc", type: "XMQDoc" },
    "XMQNode * *": { name: "XMQReturnNode", field: "node", type: "XMQNode" },
    "XMQAttr * *": { name: "XMQReturnAttr", field: "attr", type: "XMQAttr" },
    "XMQSelection * *": { name: "XMQReturnSelection", field: "selection", type: "XMQSelection" },
    "XMQQuery * *": { name: "XMQReturnQuery", field: "query", type: "XMQQuery" },
    "XMQXslt * *": { name: "XMQReturnXslt", field: "xslt", type: "XMQXslt" },
    "XMQXsd * *": { name: "XMQReturnXsd", field: "xsd", type: "XMQXsd" },
    "XMQPermissions * *": { name: "XMQReturnPermissions", field: "permissions", type: "XMQPermissions" },
    "XMQXPath3 * *": { name: "XMQReturnXPath3", field: "xp", type: "XMQXPath3" },
    "XMQSequence * *": { name: "XMQReturnSequence", field: "sequence", type: "XMQSequence" },
    "XMQOutputSettings * *": { name: "XMQReturnOutputSettings", field: "settings", type: "XMQOutputSettings" },
    "XMQParseCallbacks * *": { name: "XMQReturnParseCallbacks", field: "callbacks", type: "XMQParseCallbacks" },
    "XMQParseState * *": { name: "XMQReturnParseState", field: "state", type: "XMQParseState" },
    "XMQLineConfig * *": { name: "XMQReturnLineConfig", field: "lc", type: "XMQLineConfig" },
    // A string that the caller frees: it is copied into javascript and freed.
    "char * *": { name: "XMQReturnString", field: "string", type: "string" },
    // The values of the getters (D148): a string of the document is copied, numbers are read.
    "const char * *": { name: "XMQReturnString", field: "string", type: "string", read: "jstr(peekPtr(op))" },
    "int32_t *": { name: "XMQReturnInt", field: "int", type: "number", read: "peek32(op)" },
    "int64_t *": { name: "XMQReturnLong", field: "long", type: "bigint", read: "peek64(op)" },
    "double *": { name: "XMQReturnDouble", field: "double", type: "number", read: "peekDouble(op)" },
    "bool *": { name: "XMQReturnBool", field: "bool", type: "boolean", read: "(peek32(op) & 255) !== 0" },
};

const NUMBERS = { "int": "number", "int32_t": "number", "double": "number", "size_t": "number" };

function norm(t)
{
    // XMQ_NODISCARD is only a compiler warning, it does not change the type: gcc gives
    // __attribute__((warn_unused_result)), C23 (the default of gcc 15) [[nodiscard]].
    return t.replace(/\b_Bool\b/g, "bool")
        .replace(/__attribute__\s*(\(\(\s*)?warn_unused_result(\s*\)\))?/g, "")
        .replace(/(\[\[\s*)?\bnodiscard\b(\s*\]\])?/g, "")
        .trim();
}

// The doc of a parameter, from the @param lines of the doc comment.
function paramDoc(doc, name)
{
    const m = doc.match(new RegExp("@param\\s+" + name + "\\b([^@]*)"));
    return m ? m[1].replace(/\s+/g, " ").trim() : "";
}

function nullable(doc, name)
{
    return /\bNULL\b/.test(paramDoc(doc, name));
}

const out = [];
const covered = [];
const excluded = [];
const notes = new Map(); // function -> notes about the changed signature

// The @param lines of the C doc to rename (to a new name) or to drop (null), when C
// parameters become one javascript parameter.
const renames = new Map();

function rename(f, from, to)
{
    if (!renames.has(f.name)) renames.set(f.name, {});
    renames.get(f.name)[from] = to;
}

function note(f, text)
{
    if (!notes.has(f.name)) notes.set(f.name, []);
    notes.get(f.name).push(text);
}

function handleOf(t)
{
    const m = t.match(/^(const )?(XMQ[A-Za-z0-9]+) \*$/);
    if (m && HANDLES.includes(m[2])) return m[2];
    return null;
}

// Generate the wrapper of one function, or throw an error that names the unknown type.
function wrap(f)
{
    const params = (f.params || []).map(p => ({ name: typeof p.name === "string" ? p.name : "", type: norm(p.type) }));
    const ret = norm(f.ret);
    const jsParams = []; // "name: type"
    const pre = [];      // statements before the call
    const args = [];     // the C arguments
    const post = [];     // statements after the call, before the result is made
    let usesAlloc = false;
    const handleArgs = []; // [name, type] of the handle parameters
    let sret = null;

    // A trailing out-parameter of a function that returns a status is the value of the result.
    const last = params[params.length - 1];
    const outRet = ret === "XMQStatus" && last && OUT_RETURNS[last.type] ? OUT_RETURNS[last.type] : null;
    const outParam = outRet ? params.pop() : null;
    if (outParam) rename(f, outParam.name, null);

    if (FREE_FUNCTIONS.has(f.name))
    {
        const type = handleOf(params[0].type);
        jsParams.push(params[0].name + ": " + type + " | null | undefined");
        return {
            params: jsParams,
            ret: "void",
            body: ["freeHandle(" + params[0].name + ", " + type + ", \"" + f.name + "\");"],
        };
    }

    for (let i = 0; i < params.length; i++)
    {
        const p = params[i];
        const t = p.type;
        const next = params[i + 1];
        const n = p.name;
        const orNull = nullable(f.doc, n) ? " | null" : "";
        const h = handleOf(t);

        if (t === "..." || t === "va_list")
        {
            throw new Error("variable arguments");
        }
        else if (t === "const char *" && next && next.type === "const char *" && /^stopp?$/.test(next.name) && n === "start")
        {
            jsParams.push("buffer: string | Uint8Array");
            pre.push("const [start, stop] = cbuf(buffer, a);");
            args.push("start", "stop");
            usesAlloc = true;
            note(f, "The start and stop of C are one buffer, a string (as UTF-8) or an Uint8Array.");
            rename(f, "start", "buffer");
            rename(f, next.name, null);
            i++;
        }
        else if (t === "const char *" && next && next.type === "size_t" && next.name === "len")
        {
            jsParams.push(n + ": string");
            pre.push("const " + n + "_p = cstr(" + n + ", a);");
            args.push(n + "_p", "utf8Length(" + n + ")");
            usesAlloc = true;
            note(f, "The len of C is the UTF-8 length of " + n + ".");
            rename(f, "len", null);
            i++;
        }
        else if (t === "const char *" && (KEPT_STRINGS[f.name] || []).includes(n))
        {
            jsParams.push(n + ": string" + orNull);
            pre.push("const " + n + "_p = cstrKept(" + n + ");");
            args.push(n + "_p");
            const first = handleOf(params[0].type);
            if (first)
            {
                if (n === "use_id" || n === "use_class" || f.name === "xmqOverrideSettings")
                {
                    // NULL keeps the earlier value, so only a new string replaces the kept one.
                    post.push("if (" + n + "_p !== 0) keep(" + params[0].name + ", \"" + n + "\", () => wasm()._free(" + n + "_p));");
                }
                else
                {
                    post.push("keep(" + params[0].name + ", \"" + n + "\", () => wasm()._free(" + n + "_p));");
                }
            }
            else
            {
                post.push("keepGlobal(\"" + f.name + "." + n + "\", " + n + "_p);");
            }
        }
        else if (t === "const char *")
        {
            jsParams.push(n + ": string" + orNull);
            pre.push("const " + n + "_p = cstr(" + n + ", a);");
            args.push(n + "_p");
            usesAlloc = true;
        }
        else if (t === "char * *" && f.name === "xmqSetupPrintMemory")
        {
            // char **start, char **stop are set by the next print: one out value.
            jsParams.push("output: XMQOut<string | null>");
            args.push("printMemory(" + params[0].name + ", output)");
            args.push("printMemoryStop(" + params[0].name + ")");
            note(f, "The start and stop of C are one output: its value is set to the printed text by the next xmqPrint, xmqTokenizeBuffer or xmqTokenizeFile.");
            rename(f, "start", "output");
            rename(f, "stop", null);
            i++;
        }
        else if (t === "char * *")
        {
            jsParams.push(n + ": XMQOut<string | null> | null");
            pre.push("const " + n + "_p = calloc(4, a);");
            args.push(n + "_p");
            post.push("if (" + n + ") " + n + ".value = jstrFree(peekPtr(" + n + "_p));");
            post.push("else wasm()._free(peekPtr(" + n + "_p));");
            usesAlloc = true;
        }
        else if (t === "size_t *")
        {
            jsParams.push(n + ": XMQOut<number> | null");
            pre.push("const " + n + "_p = calloc(4, a);");
            args.push(n + "_p");
            post.push("if (" + n + ") " + n + ".value = peekPtr(" + n + "_p);");
            usesAlloc = true;
        }
        else if (t === "XMQNode * *")
        {
            jsParams.push(n + ": XMQOut<XMQNode | null>");
            pre.push("const " + n + "_p = calloc(4, a);");
            args.push(n + "_p");
            post.push(n + ".value = borrowed(XMQNode, peekPtr(" + n + "_p), " + params[0].name + ");");
            usesAlloc = true;
        }
        else if (h !== null)
        {
            jsParams.push(n + ": " + h + orNull);
            args.push("ptr(" + n + ", " + h + ", \"" + n + "\")");
            handleArgs.push([n, h]);
        }
        else if (t === "XMQXsltSettings *" || t === "XMQXsdSettings *")
        {
            const kind = t.startsWith("XMQXslt") ? "Xslt" : "Xsd";
            jsParams.push(n + ": XMQ" + kind + "Settings | null");
            pre.push("const " + n + "_s = settings" + kind + "(" + n + ", a);");
            args.push(n + "_s.p");
            usesAlloc = true;
        }
        else if (t === "XMQNS")
        {
            jsParams.push(n + ": XMQNS");
            pre.push("const " + n + "_p = cns(" + n + ", a);");
            args.push(n + "_p");
            usesAlloc = true;
        }
        else if (t === "XMQAttrList")
        {
            jsParams.push(n + ": XMQAttrList");
            pre.push("const " + n + "_p = cattrs(" + n + ", a);");
            args.push(n + "_p");
            usesAlloc = true;
        }
        else if (t === "XMQContentMark")
        {
            jsParams.push(n + ": XMQContentMark");
            pre.push("const " + n + "_p = cmark(" + n + ", a);");
            args.push(n + "_p");
            usesAlloc = true;
        }
        else if (t === "XMQWriter")
        {
            jsParams.push(n + ": XMQWriter");
            pre.push("const " + n + "_p = cwriter(" + params[0].name + ", \"" + n + "\", " + n + ", a);");
            args.push(n + "_p");
            usesAlloc = true;
        }
        else if (t === "XMQXsdMessageCallback" && next && next.type === "void *")
        {
            jsParams.push(n + ": XMQXsdMessageCallback | null", next.name + ": unknown");
            pre.push("const " + n + "_f = xsdMessageCallback(" + n + ", " + next.name + ");");
            args.push(n + "_f", "0");
            post.push("keep(" + params[0].name + ", \"" + n + "\", () => removeFunction(" + n + "_f));");
            note(f, "The user_data is any javascript value, it is given to the callback.");
            i++;
        }
        else if (t === "bool")
        {
            jsParams.push(n + ": boolean");
            args.push(n + " ? 1 : 0");
        }
        else if (NUMBERS[t])
        {
            jsParams.push(n + ": number");
            args.push(t === "size_t" ? "u32(" + n + ")" : n);
        }
        else if (enums.has(t))
        {
            jsParams.push(n + ": " + t);
            args.push(n);
        }
        else
        {
            throw new Error("the parameter type " + t);
        }
    }

    // The handles of the arguments that a borrowed result belongs to.
    const owner = handleArgs.find(([, h]) => h === "XMQDoc" || h === "XMQNode" || h === "XMQAttr" || h === "XMQSelection" || h === "XMQQuery" || h === "XMQSequence");
    const ownerExpr = owner ? owner[0] : "null";
    // A sequence does not use the XMQXPath3 it was selected with, but the documents of its parameters.
    const xp = handleArgs.find(([, h]) => h === "XMQXPath3");
    const used = handleArgs.filter(a => a !== xp).map(([n]) => n);
    if (xp) used.push("...(" + xp[0] + " ? " + xp[0] + "._deps : [])");
    const resultDeps = RESULT_USES_ARGS.has(f.name) ? "deps(" + used.join(", ") + ")" : "[]";
    const uses = ARG_USES_ARG[f.name];
    if (uses) post.push("if (r === 0 && !" + uses[0] + "._deps.includes(" + uses[1] + ")) " + uses[0] + "._deps.push(" + uses[1] + ");");

    let jsRet;
    let result; // expression of the result from r, the C return value
    const rh = handleOf(ret);
    if (ret === "void")
    {
        jsRet = "void";
        result = null;
    }
    else if (ret === "bool")
    {
        jsRet = "boolean";
        result = "r !== 0";
    }
    else if (ret === "int" || ret === "int32_t" || ret === "double")
    {
        jsRet = "number";
        result = "r";
    }
    else if (ret === "size_t")
    {
        jsRet = "number";
        result = "u32(r)";
    }
    else if (ret === "int64_t")
    {
        jsRet = "bigint";
        result = "BigInt(r)";
    }
    else if (enums.has(ret) && !outRet)
    {
        jsRet = ret;
        result = "r as " + ret;
    }
    else if (ret === "const char *")
    {
        jsRet = "string | null";
        result = "jstr(r)";
    }
    else if (ret === "char *" && f.name === "xmqSaveXsltResult")
    {
        // The result may be UTF-16 (with zeros), so it is the bytes, of the length len.
        jsRet = "Uint8Array | null";
        const len = params.find(p => p.type === "size_t *").name;
        result = "savedBytes(r, " + len + "_p)";
        note(f, "The result is the bytes of the serialization, since the encoding may be UTF-16, decode it with a TextDecoder.");
    }
    else if (ret === "char *")
    {
        jsRet = "string | null";
        result = "jstrFree(r)";
    }
    else if (rh !== null)
    {
        jsRet = rh + " | null";
        if (OWNED[rh]) result = "owned(" + rh + ", r, " + resultDeps + ")";
        else result = "borrowed(" + rh + ", r, " + ownerExpr + ")";
    }
    else if (outRet)
    {
        jsRet = outRet.name;
        // The value is written only on XMQ_OK, so it is null for any other status.
        const value = outRet.read
            ? "r === 0 ? " + outRet.read + " : null"
            : outRet.type === "string"
            ? "jstrFree(peekPtr(op))"
            : OWNED[outRet.type]
            ? "owned(" + outRet.type + ", peekPtr(op), " + resultDeps + ")"
            : "borrowed(" + outRet.type + ", peekPtr(op), " + ownerExpr + ")";
        result = "{ rc: r as XMQStatus, " + outRet.field + ": " + value + " }";
        note(f, "The " + outParam.name + " of C is the " + outRet.field + " of the result.");
    }
    else if (ret === "XMQContentMark")
    {
        jsRet = "XMQContentMark";
        sret = 12;
        result = "jmark(rp, " + ownerExpr + ")";
    }
    else
    {
        throw new Error("the return type " + ret);
    }

    // The settings of a compiled stylesheet or schema keep their callbacks while the result lives.
    for (const p of params)
    {
        if (p.type === "XMQXsltSettings *" || p.type === "XMQXsdSettings *")
        {
            post.push(p.name + "_s.keepWith(res." + (p.type === "XMQXsltSettings *" ? "xslt" : "xsd") + ");");
        }
    }

    if (outRet) usesAlloc = true;
    const body = [];
    body.push("const m = wasm();");
    if (usesAlloc || sret) body.push("const a: number[] = [];");
    const inner = [];
    inner.push(...pre);
    if (sret) inner.push("const rp = calloc(" + sret + ", a);");
    if (outRet) inner.push("const op = calloc(8, a);");
    const call = "m._" + f.name + "(" + [...(sret ? ["rp"] : []), ...args, ...(outRet ? ["op"] : [])].join(", ") + ")";
    inner.push((result !== null && !sret ? "const r = " : "") + call + ";");
    if (PRINTS.has(f.name)) inner.push("printed(" + handleArgs.map(([n]) => n).join(", ") + ");");
    if (result !== null && sret === null && !outRet)
    {
        if (post.some(s => s.includes("res."))) throw new Error("internal: res without a struct result");
        inner.push(...post);
        inner.push("rethrow();");
        inner.push("return " + result + ";");
    }
    else if (result !== null)
    {
        inner.push("const res: " + jsRet + " = " + result + ";");
        inner.push(...post);
        inner.push("rethrow();");
        inner.push("return res;");
    }
    else
    {
        inner.push(...post);
        inner.push("rethrow();");
    }
    if (usesAlloc || sret)
    {
        body.push("try");
        body.push("{");
        body.push(...inner.map(l => "    " + l));
        body.push("}");
        body.push("finally");
        body.push("{");
        body.push("    freeAll(a);");
        body.push("}");
    }
    else
    {
        body.push(...inner);
    }
    return { params: jsParams, ret: jsRet, body };
}

// The doc comment of C as JSDoc.
function jsdoc(f, indent = "")
{
    let doc = f.doc || "";
    for (const [from, to] of Object.entries(renames.get(f.name) || {}))
    {
        // An @param runs to the next @ or to an empty line.
        const re = new RegExp("@param\\s+" + from + "\\b[^@]*?(?=\\n\\s*\\n|\\n\\s*@|$)", "s");
        if (!re.test(doc)) continue;
        doc = to === null ? doc.replace(new RegExp("[ \\t]*" + re.source + "\\n?", "s"), "") : doc.replace(re, m => m.replace(from, to));
    }
    const lines = doc.replace(/\r/g, "").split("\n");
    // Remove the common indentation of the lines after the first.
    let min = Infinity;
    for (const l of lines.slice(1)) if (l.trim() !== "") min = Math.min(min, l.match(/^ */)[0].length);
    if (!isFinite(min)) min = 0;
    const text = lines.map((l, i) => (i === 0 ? l.trim() : l.slice(min)).replace(/\s+$/, "").replace(/\*\//g, "* /"))
        .join("\n").replace(/@brief\s+/g, "").replace(/@return\b/g, "@returns").replace(/@code\n/g, "```c\n").replace(/@endcode/g, "```").trim();
    const all = [text, ...(notes.get(f.name) || [])].filter(s => s !== "");
    if (all.length === 0) return "";
    return indent + "/**\n" + all.join("\n\n").split("\n").map(l => indent + (l === "" ? " *" : " * " + l)).join("\n") + "\n" + indent + " */\n";
}

const types = [];
types.push("/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */");
types.push("");
types.push("// Generated from xmq.h by src/main/libxmq_wasm/generate.mjs, do not edit.");
types.push("");
types.push("import { XMQHandle, installDispose } from \"./runtime.js\";");
types.push("");

out.push("/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */");
out.push("");
out.push("// Generated from xmq.h by src/main/libxmq_wasm/generate.mjs, do not edit.");
out.push("");
out.push("import {");
out.push("    XMQOut, wasm, freeHandle, ptr, keep, u32, cstr, cstrKept, utf8Length, cbuf, calloc,");
out.push("    freeAll, jstr, jstrFree, peek32, peek64, peekDouble, peekPtr, removeFunction, rethrow,");
out.push("} from \"./runtime.js\";");
out.push("import {");
out.push("    owned, borrowed, deps, keepGlobal, cns, cattrs, cmark, jmark, cwriter, xsdMessageCallback,");
out.push("    settingsXslt, settingsXsd, printMemory, printMemoryStop, printed, savedBytes,");
out.push("    XMQNS, XMQAttrList, XMQContentMark, XMQWriter, XMQXsltSettings, XMQXsdSettings,");
out.push("    XMQXsdMessageCallback,");
out.push("} from \"./marshal.js\";");
out.push("import {");
out.push("    " + [...enums.keys()].join(", ") + ",");
out.push("    " + HANDLES.join(", ") + ",");
out.push("} from \"./types.js\";");
out.push("");

// The enums, with the C names of the values.
types.push("////////////////////////////////////////////////////////////////////////////////////////");
types.push("// Enums");
types.push("");
for (const [name, values] of enums)
{
    const distinct = [...new Set(values.map(v => v.number))];
    types.push(jsdoc({ name: name, doc: enumDocs.get(name) }).replace(/\n$/, ""));
    types.push("export type " + name + " = " + distinct.join(" | ") + ";");
    for (const v of values)
    {
        const d = jsdoc({ name: v.name, doc: v.doc });
        if (d !== "") types.push(d.replace(/\n$/, ""));
        types.push("export const " + v.name + ": " + name + " = " + v.number + ";");
    }
    types.push("");
}

// The handle classes.
types.push("////////////////////////////////////////////////////////////////////////////////////////");
types.push("// Handles");
types.push("");
for (const h of HANDLES)
{
    const free = OWNED[h];
    types.push("/** A handle of the C " + h + " *" + (free ? ", free it with " + free + " (or using)." : ", it belongs to its document.") + " */");
    types.push("export class " + h + " extends XMQHandle");
    types.push("{");
    types.push("    /** @internal */");
    types.push("    static readonly typeName = \"" + h + "\";");
    types.push("    /** @internal */");
    types.push("    get _type(): string { return \"" + h + "\"; }");
    if (free)
    {
        types.push("    /** @internal */");
        types.push("    static readonly freeName = \"" + free + "\";");
    }
    types.push("    declare private readonly _brand" + h + ": void;");
    if (free) types.push("    declare [Symbol.dispose]: () => void;");
    types.push("}");
    if (free) types.push("installDispose(" + h + ", \"" + free + "\");");
    types.push("");
}

// The results of the functions with a trailing out-parameter.
out.push("////////////////////////////////////////////////////////////////////////////////////////");
out.push("// Results");
out.push("");
for (const s of Object.values(OUT_RETURNS).filter((s, i, all) => all.findIndex(o => o.name === s.name) === i))
{
    out.push("export interface " + s.name + " { rc: XMQStatus; " + s.field + ": " + s.type + " | null; }");
}
out.push("");

out.push("////////////////////////////////////////////////////////////////////////////////////////");
out.push("// Functions");
out.push("");
const errors = [];
for (const f of api.functions)
{
    if (EXCLUDED[f.name])
    {
        excluded.push(f.name + "\t" + EXCLUDED[f.name]);
        continue;
    }
    if (!exported.has(f.name))
    {
        excluded.push(f.name + "\tnot implemented in C (src/main/libxmq_wasm/not_implemented.txt)");
        continue;
    }
    let w;
    try
    {
        w = wrap(f);
    }
    catch (e)
    {
        errors.push(f.name + ": " + e.message);
        continue;
    }
    out.push(jsdoc(f) + "export function " + f.name + "(" + w.params.join(", ") + "): " + w.ret);
    out.push("{");
    out.push(...w.body.map(l => "    " + l));
    out.push("}");
    out.push("");
    covered.push(f.name);
}

if (errors.length > 0)
{
    console.error("generate.mjs: cannot wrap, add the type or exclude the function with a reason:\n  " + errors.join("\n  "));
    process.exit(1);
}

// The list of the functions, for the test that every function of xmq.h is wrapped or excluded.
out.push("/** The functions of xmq.h that are wrapped. @internal */");
out.push("export const XMQ_H_WRAPPED: readonly string[] = " + JSON.stringify(covered) + ";");
out.push("");
out.push("/** The functions of xmq.h that are not wrapped, with the reason. @internal */");
out.push("export const XMQ_H_EXCLUDED: Readonly<Record<string, string>> = " +
         JSON.stringify(Object.fromEntries(excluded.map(l => l.split("\t"))), null, 4) + ";");
out.push("");

fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(outDir + "/types.ts", types.join("\n"));
fs.writeFileSync(outDir + "/xmq.ts", out.join("\n"));
console.log("Generated " + outDir + "/types.ts and xmq.ts (" + covered.length + " functions wrapped, " + excluded.length + " excluded)");
