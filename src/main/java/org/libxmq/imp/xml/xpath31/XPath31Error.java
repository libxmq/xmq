/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml.xpath31;

/**
 * An error of an XPath 3.1 expression (C {@code Xp3Error}), thrown where C calls xp3_raise.
 */
public final class XPath31Error extends RuntimeException
{
    private static final long serialVersionUID = 1L;

    /** The error code of the specification, eg XPST0003 or XPTY0004, "" when notImplemented. */
    public final String code;
    /** The message, at most 255 bytes of UTF-8 like the C buffer. */
    public final String text;
    /** The expression uses a part of XPath 3.1 that is not implemented yet. */
    public final boolean notImplemented;
    /** A syntax error (XPST0003) has a position, line and col start at 1, otherwise they are 0. */
    public final int line, col;

    /**
     * An error with a code of the specification.
     * @param code the error code, eg FORG0001
     * @param text the message
     */
    public XPath31Error(String code, String text)
    {
        this(code, text, false);
    }

    XPath31Error(String code, String text, boolean notImplemented)
    {
        this(code, text, notImplemented, 0, 0);
    }

    XPath31Error(String code, String text, boolean notImplemented, int line, int col)
    {
        super(code + " " + XPath31.cutBytes(text, 255));
        this.code = code;
        this.text = XPath31.cutBytes(text, 255);
        this.notImplemented = notImplemented;
        this.line = line;
        this.col = col;
    }
}
