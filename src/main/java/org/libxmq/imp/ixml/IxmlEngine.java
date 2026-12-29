/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml;

import org.libxmq.imp.xml.XmlDocument;

/** A compiled ixml grammar that parses inputs. */
public interface IxmlEngine
{
    /** Parse an input. A rejected input gives a failure document, see IxmlFailure.isFailure.
     * @param input the input to parse
     * @param silent if true a rejected input gives an empty document
     * @return the parse tree or the failure document */
    XmlDocument parseInputOrFailure(String input, boolean silent);
}
