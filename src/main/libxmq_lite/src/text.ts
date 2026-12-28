/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/**
 * Small text helpers, ported from the Java Util and Text classes.
 */

/** Java Util.xmq_quote_as_c (C xmq_quote_as_c): the text as a C string literal. */
export function xmq_quote_as_c(s: string, start: number, stop: number, add_quotes: boolean): string
{
    if (start === -1 && stop === -1)
    {
        start = 0;
        stop = s.length;
    }
    if (stop > s.length) stop = s.length;
    let out = add_quotes ? "\"" : "";
    for (let i = start; i < stop; ++i)
    {
        const c = s.charAt(i);
        const code = s.charCodeAt(i);
        const letter = "\u0007\b\t\n\u000b\f\r".indexOf(c);
        if (c === "\\" || c === "\"") out += "\\" + c;
        else if (letter >= 0) out += "\\" + "abtnvfr".charAt(letter);
        // Three octal digits, since \x in C takes all the hex digits it finds.
        else if (code < 32 || code === 127) out += "\\" + (code + 512).toString(8).substring(1);
        else out += c;
    }
    if (add_quotes) out += "\"";
    return out;
}

/** Java Text.is_lowercase_hex: a character that can occur in a lowercase hex number. */
export function is_lowercase_hex(c: string): boolean
{
    return (c >= "0" && c <= "9") || (c >= "a" && c <= "f");
}

/** Java XmqTrim.is_xml_whitespace. */
export function is_xml_whitespace(c: string): boolean
{
    return c === " " || c === "\n" || c === "\t" || c === "\r";
}

/**
 * The UTF-8 bytes of a string, like TextEncoder.encode (a lone surrogate is U+FFFD). The
 * library is built with lib es2020 only, which has no TextEncoder.
 */
export function utf8_encode(s: string): Uint8Array
{
    const out: number[] = [];
    for (let k = 0; k < s.length; k++)
    {
        let cp = s.charCodeAt(k);
        if (cp >= 0xd800 && cp <= 0xdbff && k + 1 < s.length)
        {
            const lo = s.charCodeAt(k + 1);
            if (lo >= 0xdc00 && lo <= 0xdfff)
            {
                cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                k++;
            }
        }
        if (cp >= 0xd800 && cp <= 0xdfff) cp = 0xfffd;
        if (cp < 0x80) out.push(cp);
        else if (cp < 0x800) out.push(0xc0 | (cp >> 6), 0x80 | (cp & 0x3f));
        else if (cp < 0x10000) out.push(0xe0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
        else out.push(0xf0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3f), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
    }
    return new Uint8Array(out);
}

/**
 * The string of UTF-8 bytes, like TextDecoder.decode: an invalid or cut sequence is
 * U+FFFD (the bytes come from utf8_encode, cut only between characters).
 */
export function utf8_decode(b: Uint8Array): string
{
    let s = "";
    for (let k = 0; k < b.length; )
    {
        const c = b[k];
        const n = c < 0x80 ? 1 : c >= 0xf0 && c < 0xf8 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 0;
        let cp = n === 1 ? c : n === 2 ? c & 0x1f : n === 3 ? c & 0x0f : c & 0x07;
        let ok = n > 0 && k + n <= b.length;
        for (let j = 1; ok && j < n; j++)
        {
            if ((b[k + j] & 0xc0) !== 0x80) ok = false;
            else cp = (cp << 6) | (b[k + j] & 0x3f);
        }
        if (!ok)
        {
            s += "�";
            k++;
            continue;
        }
        s += String.fromCodePoint(cp);
        k += n;
    }
    return s;
}
