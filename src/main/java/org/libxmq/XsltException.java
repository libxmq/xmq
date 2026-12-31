/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

*/

package org.libxmq;

/**
    The XsltException is thrown when a stylesheet cannot be compiled, or a transform or the
    serialization of its result fails.
*/
public class XsltException extends Exception
{
    private static final long serialVersionUID = 1L;

    /** The code of the error, or null. */
    private final String code_;

    /**
        Construct an xslt exception.
        @param message The messages of the stylesheet.
        @param code The code of the error, or null.
    */
    public XsltException(String message, String code)
    {
        super(message);
        code_ = code;
    }

    /**
        The code of the error, like xmqXsltErrorCode in the C api, eg XTSE0010 or XTDE0040. The codes are those
        of the XSLT 3.0 and XPath 3.1 specifications, or that of error() or xsl:message(error-code=...), which
        has its prefix and is cut after 15 bytes.
        @return The code, or null for an error without a code: of XSLT 1.0, a file that cannot be written, or a
                part of XSLT 3.0 that is not implemented.
    */
    public String code()
    {
        return code_;
    }
}
