/* This file is ported from libxml2 (uri.c).
   libxml2 is covered by the following notice (from libxml2/Copyright):

 Copyright (C) 1998-2012 Daniel Veillard.  All Rights Reserved.
 Copyright (C) The Libxml2 Contributors.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is fur-
nished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FIT-
NESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
*/

/**
 * The RFC 3986 parser of URI references, a port of the parse part of the Java XmlUri
 * (org.libxmq.imp.xml), which is a port of libxml2 uri.c (xmlParseURISafe). The xml parser
 * uses it to check namespace uris. Only what the check needs is kept: whether the uri is
 * valid and its scheme. The parts are not unescaped or stored, and the cleanup flags
 * (allow unwise, ucschar) of libxml2 are never set by the parser, so they are left out.
 *
 * Like the C code it works on the UTF-8 bytes, with the index of the terminating NUL as
 * the end. A lone surrogate becomes '?' and the input ends at the first U+0000, like
 * XmlUri.toUtf8.
 */

import { utf8_decode, utf8_encode } from "./text.js";

const PORT_EMPTY = 0;
const PORT_EMPTY_SERVER = -1;

/** The parsed parts that the checks use (Java XmlUri). */
export class XmlUri
{
    /** The scheme, eg "http", or null. */
    scheme: string | null = null;
    /** True if there is a server (Java server != null). */
    server = false;
    port = PORT_EMPTY;
}

/** XmlUri.toUtf8: the UTF-8 bytes, cut at the first U+0000, lone surrogates as '?'. */
function to_utf8(s: string): Uint8Array
{
    const nul = s.indexOf("\0");
    if (nul >= 0) s = s.substring(0, nul);
    // utf8_encode writes U+FFFD for a lone surrogate, Java writes '?'.
    s = s.replace(/[\uD800-\uDBFF](?![\uDC00-\uDFFF])|(?<![\uD800-\uDBFF])[\uDC00-\uDFFF]/g, "?");
    return utf8_encode(s);
}

/** The byte at index i, 0 at or beyond the end (the terminating NUL). */
function at(s: Uint8Array, i: number): number
{
    return i < s.length ? s[i] : 0;
}

/** Skip to next pointer char, handle escaped sequences (NEXT). */
function next(s: Uint8Array, p: number): number
{
    return at(s, p) === 0x25 ? p + 3 : p + 1;
}

function isaDigit(c: number): boolean
{
    return c >= 0x30 && c <= 0x39;
}

function isaAlpha(c: number): boolean
{
    return (c >= 0x61 && c <= 0x7a) || (c >= 0x41 && c <= 0x5a);
}

function isaHexdig(c: number): boolean
{
    return isaDigit(c) || (c >= 0x61 && c <= 0x66) || (c >= 0x41 && c <= 0x46);
}

/** sub-delims = "!" / "$" / "&" / "'" / "(" / ")" / "*" / "+" / "," / ";" / "=" */
function isaSubDelim(c: number): boolean
{
    return c === 0x21 || c === 0x24 || c === 0x26 || c === 0x28 || c === 0x29 || c === 0x2a || c === 0x2b ||
        c === 0x2c || c === 0x3b || c === 0x3d || c === 0x27;
}

/** unreserved = ALPHA / DIGIT / "-" / "." / "_" / "~" */
function isaStrictlyUnreserved(c: number): boolean
{
    return isaAlpha(c) || isaDigit(c) || c === 0x2d || c === 0x2e || c === 0x5f || c === 0x7e;
}

/** pct-encoded = "%" HEXDIG HEXDIG */
function isaPctEncoded(s: Uint8Array, p: number): boolean
{
    return at(s, p) === 0x25 && isaHexdig(at(s, p + 1)) && isaHexdig(at(s, p + 2));
}

/** xmlIsUnreserved, without the cleanup flags. */
function xmlUriIsUnreserved(s: Uint8Array, cur: number): boolean
{
    return isaStrictlyUnreserved(at(s, cur));
}

/** pchar = unreserved / pct-encoded / sub-delims / ":" / "@" */
function isaPchar(s: Uint8Array, p: number): boolean
{
    const c = at(s, p);
    return xmlUriIsUnreserved(s, p) || isaPctEncoded(s, p) || isaSubDelim(c) || c === 0x3a || c === 0x40;
}

/** xmlParse3986Scheme: ALPHA *( ALPHA / DIGIT / "+" / "-" / "." ) */
function xmlUriParseScheme(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    let cur = str[0];
    if (!isaAlpha(at(s, cur))) return 1;
    cur++;
    while (isaAlpha(at(s, cur)) || isaDigit(at(s, cur)) ||
           at(s, cur) === 0x2b || at(s, cur) === 0x2d || at(s, cur) === 0x2e) cur++;
    uri.scheme = utf8_decode(s.subarray(str[0], cur));
    str[0] = cur;
    return 0;
}

/** xmlParse3986Fragment: fragment = *( pchar / "/" / "?" ), also '[' and ']'. */
function xmlUriParseFragment(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    let cur = str[0];
    while (isaPchar(s, cur) || at(s, cur) === 0x2f || at(s, cur) === 0x3f ||
           at(s, cur) === 0x5b || at(s, cur) === 0x5d)
        cur = next(s, cur);
    str[0] = cur;
    return 0;
}

/** xmlParse3986Query: query = *uric */
function xmlUriParseQuery(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    let cur = str[0];
    while (isaPchar(s, cur) || at(s, cur) === 0x2f || at(s, cur) === 0x3f)
        cur = next(s, cur);
    str[0] = cur;
    return 0;
}

/** xmlParse3986Port: port = *DIGIT */
function xmlUriParsePort(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    let cur = str[0];
    let port = 0;
    const INT_MAX = 2147483647;
    if (isaDigit(at(s, cur)))
    {
        while (isaDigit(at(s, cur)))
        {
            const digit = at(s, cur) - 0x30;
            if (port > Math.floor(INT_MAX / 10)) return 1;
            port *= 10;
            if (port > INT_MAX - digit) return 1;
            port += digit;
            cur++;
        }
        uri.port = port;
        str[0] = cur;
        return 0;
    }
    return 1;
}

/** xmlParse3986Userinfo: userinfo = *( unreserved / pct-encoded / sub-delims / ":" ) */
function xmlUriParseUserinfo(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    let cur = str[0];
    while (xmlUriIsUnreserved(s, cur) || isaPctEncoded(s, cur) ||
           isaSubDelim(at(s, cur)) || at(s, cur) === 0x3a)
        cur = next(s, cur);
    if (at(s, cur) === 0x40)
    {
        str[0] = cur;
        return 0;
    }
    return 1;
}

/** xmlParse3986DecOctet: skip a dec-octet, returns 0 if found and skipped, 1 otherwise. */
function xmlUriParseDecOctet(s: Uint8Array, str: number[]): number
{
    let cur = str[0];
    if (!isaDigit(at(s, cur))) return 1;
    if (!isaDigit(at(s, cur + 1)))
        cur++;
    else if (at(s, cur) !== 0x30 && isaDigit(at(s, cur + 1)) && !isaDigit(at(s, cur + 2)))
        cur += 2;
    else if (at(s, cur) === 0x31 && isaDigit(at(s, cur + 1)) && isaDigit(at(s, cur + 2)))
        cur += 3;
    else if (at(s, cur) === 0x32 && at(s, cur + 1) >= 0x30 &&
             at(s, cur + 1) <= 0x34 && isaDigit(at(s, cur + 2)))
        cur += 3;
    else if (at(s, cur) === 0x32 && at(s, cur + 1) === 0x35 &&
             at(s, cur + 2) >= 0x30 && at(s, cur + 1) <= 0x35)
        cur += 3;
    else
        return 1;
    str[0] = cur;
    return 0;
}

/** xmlParse3986Host: host = IP-literal / IPv4address / reg-name */
function xmlUriParseHost(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    let cur = str[0];
    const host = cur;
    let found = false;
    // IPv6 and future addressing scheme are enclosed between brackets.
    if (at(s, cur) === 0x5b)
    {
        cur++;
        while (at(s, cur) !== 0x5d && at(s, cur) !== 0) cur++;
        if (at(s, cur) !== 0x5d) return 1;
        cur++;
        found = true;
    }
    // Try to parse an IPv4.
    if (!found && isaDigit(at(s, cur)))
    {
        const c = [cur];
        not_ipv4:
        {
            if (xmlUriParseDecOctet(s, c) !== 0) break not_ipv4;
            if (at(s, c[0]) !== 0x2e) break not_ipv4;
            c[0]++;
            if (xmlUriParseDecOctet(s, c) !== 0) break not_ipv4;
            if (at(s, c[0]) !== 0x2e) break not_ipv4;
            if (xmlUriParseDecOctet(s, c) !== 0) break not_ipv4;
            if (at(s, c[0]) !== 0x2e) break not_ipv4;
            if (xmlUriParseDecOctet(s, c) !== 0) break not_ipv4;
            cur = c[0];
            found = true;
        }
        if (!found) cur = str[0];
    }
    // Then this should be a hostname which can be empty.
    if (!found)
    {
        while (xmlUriIsUnreserved(s, cur) || isaPctEncoded(s, cur) || isaSubDelim(at(s, cur)))
            cur = next(s, cur);
    }
    uri.server = cur !== host;
    str[0] = cur;
    return 0;
}

/** xmlParse3986Authority: authority = [ userinfo "@" ] host [ ":" port ] */
function xmlUriParseAuthority(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    const cur = [str[0]];
    // Try to parse an userinfo and check for the trailing @.
    let ret = xmlUriParseUserinfo(uri, s, cur);
    if (ret < 0) return ret;
    if (ret !== 0 || at(s, cur[0]) !== 0x40)
        cur[0] = str[0];
    else
        cur[0]++;
    ret = xmlUriParseHost(uri, s, cur);
    if (ret !== 0) return ret;
    if (at(s, cur[0]) === 0x3a)
    {
        cur[0]++;
        ret = xmlUriParsePort(uri, s, cur);
        if (ret !== 0) return ret;
    }
    str[0] = cur[0];
    return 0;
}

/** xmlParse3986Segment: segment = *pchar, segment-nz = 1*pchar, segment-nz-nc without ':'. */
function xmlUriParseSegment(uri: XmlUri, s: Uint8Array, str: number[], forbid: number, empty: boolean): number
{
    let cur = str[0];
    if (!isaPchar(s, cur) || at(s, cur) === forbid)
    {
        if (empty) return 0;
        return 1;
    }
    cur = next(s, cur);
    while (isaPchar(s, cur) && at(s, cur) !== forbid)
        cur = next(s, cur);
    str[0] = cur;
    return 0;
}

/** xmlParse3986PathAbEmpty: path-abempty = *( "/" segment ) */
function xmlUriParsePathAbEmpty(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    const cur = [str[0]];
    while (at(s, cur[0]) === 0x2f)
    {
        cur[0]++;
        const ret = xmlUriParseSegment(uri, s, cur, 0, true);
        if (ret !== 0) return ret;
    }
    str[0] = cur[0];
    return 0;
}

/** xmlParse3986PathAbsolute: path-absolute = "/" [ segment-nz *( "/" segment ) ] */
function xmlUriParsePathAbsolute(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    const cur = [str[0]];
    if (at(s, cur[0]) !== 0x2f) return 1;
    cur[0]++;
    let ret = xmlUriParseSegment(uri, s, cur, 0, false);
    if (ret === 0)
    {
        while (at(s, cur[0]) === 0x2f)
        {
            cur[0]++;
            ret = xmlUriParseSegment(uri, s, cur, 0, true);
            if (ret !== 0) return ret;
        }
    }
    str[0] = cur[0];
    return 0;
}

/** xmlParse3986PathRootless: path-rootless = segment-nz *( "/" segment ) */
function xmlUriParsePathRootless(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    const cur = [str[0]];
    let ret = xmlUriParseSegment(uri, s, cur, 0, false);
    if (ret !== 0) return ret;
    while (at(s, cur[0]) === 0x2f)
    {
        cur[0]++;
        ret = xmlUriParseSegment(uri, s, cur, 0, true);
        if (ret !== 0) return ret;
    }
    str[0] = cur[0];
    return 0;
}

/** xmlParse3986PathNoScheme: path-noscheme = segment-nz-nc *( "/" segment ) */
function xmlUriParsePathNoScheme(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    const cur = [str[0]];
    let ret = xmlUriParseSegment(uri, s, cur, 0x3a, false);
    if (ret !== 0) return ret;
    while (at(s, cur[0]) === 0x2f)
    {
        cur[0]++;
        ret = xmlUriParseSegment(uri, s, cur, 0, true);
        if (ret !== 0) return ret;
    }
    str[0] = cur[0];
    return 0;
}

/** xmlParse3986HierPart: "//" authority path-abempty / path-absolute / path-rootless / path-empty */
function xmlUriParseHierPart(uri: XmlUri, s: Uint8Array, str: number[]): number
{
    const cur = [str[0]];
    let ret: number;
    if (at(s, cur[0]) === 0x2f && at(s, cur[0] + 1) === 0x2f)
    {
        cur[0] += 2;
        ret = xmlUriParseAuthority(uri, s, cur);
        if (ret !== 0) return ret;
        // An empty server is marked with a special URI value.
        if (!uri.server && uri.port === PORT_EMPTY) uri.port = PORT_EMPTY_SERVER;
        ret = xmlUriParsePathAbEmpty(uri, s, cur);
        if (ret !== 0) return ret;
        str[0] = cur[0];
        return 0;
    }
    else if (at(s, cur[0]) === 0x2f)
    {
        ret = xmlUriParsePathAbsolute(uri, s, cur);
        if (ret !== 0) return ret;
    }
    else if (isaPchar(s, cur[0]))
    {
        ret = xmlUriParsePathRootless(uri, s, cur);
        if (ret !== 0) return ret;
    }
    // Else path-empty, which is effectively empty.
    str[0] = cur[0];
    return 0;
}

/** xmlParse3986RelativeRef: relative-part [ "?" query ] [ "#" fragment ] */
function xmlUriParseRelativeRef(uri: XmlUri, s: Uint8Array): number
{
    const str = [0];
    let ret: number;
    if (at(s, str[0]) === 0x2f && at(s, str[0] + 1) === 0x2f)
    {
        str[0] += 2;
        ret = xmlUriParseAuthority(uri, s, str);
        if (ret !== 0) return ret;
        ret = xmlUriParsePathAbEmpty(uri, s, str);
        if (ret !== 0) return ret;
    }
    else if (at(s, str[0]) === 0x2f)
    {
        ret = xmlUriParsePathAbsolute(uri, s, str);
        if (ret !== 0) return ret;
    }
    else if (isaPchar(s, str[0]))
    {
        ret = xmlUriParsePathNoScheme(uri, s, str);
        if (ret !== 0) return ret;
    }
    if (at(s, str[0]) === 0x3f)
    {
        str[0]++;
        ret = xmlUriParseQuery(uri, s, str);
        if (ret !== 0) return ret;
    }
    if (at(s, str[0]) === 0x23)
    {
        str[0]++;
        ret = xmlUriParseFragment(uri, s, str);
        if (ret !== 0) return ret;
    }
    if (at(s, str[0]) !== 0)
    {
        xmlUriClean(uri);
        return 1;
    }
    return 0;
}

/** xmlParse3986URI: scheme ":" hier-part [ "?" query ] [ "#" fragment ] */
function xmlUriParseUri(uri: XmlUri, s: Uint8Array): number
{
    const str = [0];
    let ret = xmlUriParseScheme(uri, s, str);
    if (ret !== 0) return ret;
    if (at(s, str[0]) !== 0x3a) return 1;
    str[0]++;
    ret = xmlUriParseHierPart(uri, s, str);
    if (ret !== 0) return ret;
    if (at(s, str[0]) === 0x3f)
    {
        str[0]++;
        ret = xmlUriParseQuery(uri, s, str);
        if (ret !== 0) return ret;
    }
    if (at(s, str[0]) === 0x23)
    {
        str[0]++;
        ret = xmlUriParseFragment(uri, s, str);
        if (ret !== 0) return ret;
    }
    if (at(s, str[0]) !== 0)
    {
        xmlUriClean(uri);
        return 1;
    }
    return 0;
}

/** xmlCleanURI: like libxml2 the port is not reset. */
function xmlUriClean(uri: XmlUri): void
{
    uri.scheme = null;
    uri.server = false;
}

/** xmlParse3986URIReference: URI-reference = URI / relative-ref */
function xmlUriParseUriReference(uri: XmlUri, s: Uint8Array): number
{
    xmlUriClean(uri);
    // Try first to parse absolute refs, then fallback to relative if it fails.
    let ret = xmlUriParseUri(uri, s);
    if (ret < 0) return ret;
    if (ret !== 0)
    {
        xmlUriClean(uri);
        ret = xmlUriParseRelativeRef(uri, s);
        if (ret !== 0)
        {
            xmlUriClean(uri);
            return ret;
        }
    }
    return 0;
}

/**
 * XmlUri.parse (libxml2 xmlParseURISafe): the parsed uri reference, null if it is not a
 * valid uri reference (RFC 3986).
 */
export function parse_uri(str: string): XmlUri | null
{
    const uri = new XmlUri();
    if (xmlUriParseUriReference(uri, to_utf8(str)) !== 0) return null;
    return uri;
}
