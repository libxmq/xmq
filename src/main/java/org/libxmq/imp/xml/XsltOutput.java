/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

package org.libxmq.imp.xml;

/**
 * How the result of a transform is to be written, kept by the result (original_content_type_,
 * xslt_encoding_ and xslt_options_ of XMQDoc in the C version).
 * @param type The output type of XSLT 1.0: OUTPUT_XML, OUTPUT_HTML or OUTPUT_TEXT of its Transform.
 * @param encoding The encoding, null for XSLT 1.0.
 * @param options The serialization parameters of XSLT 3.0, null when the document is the serialized text.
 */
public record XsltOutput(int type, String encoding, String options)
{
}
