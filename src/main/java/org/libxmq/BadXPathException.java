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
   The bad xpath exception is thrown when the xpath of a query cannot be
   compiled or evaluated, like XMQ_ERROR_XPATH in the C api.
*/
public class BadXPathException extends Exception
{
    private static final long serialVersionUID = 1L;

    /** The code of an XPath 3.1 error, or null. */
    private final String code_;

    /**
        Construct a bad xpath exception.
        @param message The message, with the xpath and the reason.
    */
    public BadXPathException(String message)
    {
        this(message, null);
    }

    /**
        Construct a bad xpath exception with a code.
        @param message The message, with the reason.
        @param code The code of the error, or null.
    */
    public BadXPathException(String message, String code)
    {
        super(message);
        code_ = code;
    }

    /**
        The code of an error of {@link Query#select3(String)}, from the specifications of XPath 3.1 or the argument of
        error(), eg XPST0003 for a syntax error and XPTY0004 for a value of the wrong type.
        @return The code, or null for an error of XPath 1.0, or if the expression uses a part of XPath 3.1 that
                is not implemented. A code of the argument of error() has its prefix, and is cut after 15 bytes.
    */
    public String code()
    {
        return code_;
    }
}
