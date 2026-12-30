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
    /** What fn:error was called with, null for the other errors: then the code is in the namespace of
        err and the message says all. */
    public final Info info;

    /** The parts of an error of fn:error (Xp3ErrorInfo). */
    public static final class Info
    {
        /** The name of the code, uri is null for no namespace. */
        public String uri, prefix, local;
        /** All of the description, null for none. */
        public String description;
        /** The error object, null for none. */
        public XPath31.Seq value;
    }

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

    /**
     * An error with the parts of fn:error.
     * @param code the error code
     * @param text the message
     * @param info the parts
     */
    public XPath31Error(String code, String text, Info info)
    {
        this(code, text, false, 0, 0, info);
    }

    XPath31Error(String code, String text, boolean notImplemented, int line, int col)
    {
        this(code, text, notImplemented, line, col, null);
    }

    /**
     * An error of a callback of the host, which gets it back as the cause of the error of the evaluation.
     * @param code the error code
     * @param text the message
     * @param notImplemented the host does not have what is needed
     * @param info the parts of fn:error, or null
     * @param cause the error of the host
     */
    public XPath31Error(String code, String text, boolean notImplemented, Info info, RuntimeException cause)
    {
        this(code, text, notImplemented, 0, 0, info);
        initCause(cause);
    }

    private XPath31Error(String code, String text, boolean notImplemented, int line, int col, Info info)
    {
        super(code + " " + XPath31.cutBytes(text, 255));
        this.code = code;
        this.text = XPath31.cutBytes(text, 255);
        this.notImplemented = notImplemented;
        this.line = line;
        this.col = col;
        this.info = info;
    }
}
