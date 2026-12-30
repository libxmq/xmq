/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xslt30;

import org.libxmq.imp.xml.xpath31.XPath31;
import org.libxmq.imp.xml.xpath31.XPath31Error;

/**
 * An error of a stylesheet (C {@code Xslt30Error}), thrown where C calls xml_xslt30_raise.
 */
public final class Xslt30Error extends RuntimeException
{
    private static final long serialVersionUID = 1L;

    /** Eg XTSE0010, "" when notImplemented. */
    public final String code;
    /** The message, at most 511 bytes of UTF-8 like the C buffer. */
    public final String text;
    /** The stylesheet uses something that is not implemented. */
    public final boolean notImplemented;
    /** The module, "" when it is not known. */
    public final String uri;
    /** The line in the module, 0 when it is not known. */
    public final int line;
    /** For xsl:catch, what fn:error was called with, null for the other errors. */
    public final XPath31Error.Info info;
    /** Of the evaluation of a global variable, xsl:try does not catch it. */
    boolean isGlobal;

    Xslt30Error(String code, String text, boolean notImplemented, String uri, int line, XPath31Error.Info info)
    {
        super(code + " " + XPath31.cutBytes(text, 511));
        this.code = XPath31.cutBytes(code, 15);
        this.text = XPath31.cutBytes(text, 511);
        this.notImplemented = notImplemented;
        this.uri = XPath31.cutBytes(uri != null ? uri : "", 511);
        this.line = line;
        this.info = info;
    }

    /** The same error, to be raised again. */
    Xslt30Error copy()
    {
        Xslt30Error e = new Xslt30Error(code, text, notImplemented, uri, line, info);
        e.isGlobal = isGlobal;
        return e;
    }
}
