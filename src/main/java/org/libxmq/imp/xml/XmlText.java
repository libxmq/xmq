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

package org.libxmq.imp.xml;

import org.libxmq.XMQNodeType;

/**
 * A text node.
 */
public class XmlText extends XmlNode
{
    /** The text, null while grown_ has it. */
    private String content_;
    /** All of a text that was grown, until somebody reads it. */
    private StringBuilder grown_;

    /**
     * Create a text node.
     * @param content The text.
     */
    public XmlText(String content)
    {
        super(null);
        content_ = content;
    }

    @Override
    public XMQNodeType type()
    {
        return XMQNodeType.TEXT;
    }

    @Override
    public String content()
    {
        if (grown_ != null)
        {
            content_ = grown_.toString();
            grown_ = null;
        }
        return content_;
    }

    @Override
    public void setContent(String content)
    {
        content_ = content;
        grown_ = null;
    }

    /**
     * Append to the text (xml_node_grow_content), many times in a row without copying what is there.
     * @param content The text to append.
     */
    public void grow(String content)
    {
        if (grown_ == null) grown_ = new StringBuilder(content_ == null ? "" : content_);
        grown_.append(content);
        content_ = null;
    }

    @Override
    public String textContent()
    {
        String s = content();
        return s == null ? "" : s;
    }

    @Override
    public String fullName()
    {
        return "text";
    }
}
