/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.nio.charset.StandardCharsets;
import java.util.List;

import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.ixml.IxmlEngine;
import org.libxmq.imp.xml.XmlDocument;

/**
 * The LALR+GLR ixml parser, for any ixml grammar. A parse has two steps:
 *
 * 1. GlrParser reads the input with the tables of the grammar (Tables) and gives a Forest.
 * 2. TreeWriter writes it as a document, following the ixml marks.
 *
 * Nothing here changes after compile, so several threads can parse with it at the same time.
 */
public final class IxmlParser implements IxmlEngine
{
    private final Tables tables;
    private final boolean version_mismatch;
    /** The grammar has costs or =*, that tell what to do with an ambiguity. */
    private final boolean has_choices;

    private IxmlParser(IXMLGrammar ixml)
    {
        Repetitions.prepare(ixml);
        tables = new Tables(new Grammar(ixml));
        has_choices = ixml.rules.values().stream().anyMatch(r -> r.cost > 0 || r.packed);
        version_mismatch = ixml.version_mismatch;
    }

    /** Compile a grammar.
     * @param source the ixml grammar
     * @return the parser
     * @throws IllegalArgumentException if the grammar has an error */
    public static IxmlParser compile(String source)
    {
        return new IxmlParser(IXMLGrammar.parse(source));
    }

    @Override
    public XmlDocument parseInputOrFailure(String input, boolean silent)
    {
        byte[] buf = input.getBytes(StandardCharsets.UTF_8);
        return parseInputOrFailure(buf, 0, buf.length, silent);
    }

    /** Parse an input. A rejected input gives a failure document, see IxmlFailure.isFailure.
     * @param buf the input as UTF-8
     * @param start the first byte of the input
     * @param stop the end of the input, exclusive
     * @param silent if true a rejected input gives an empty document
     * @return the parse tree or the failure document */
    public XmlDocument parseInputOrFailure(byte[] buf, int start, int stop, boolean silent)
    {
        GlrParser parser = new GlrParser(tables, buf, start, stop);
        String error;
        if (parser.parse())
        {
            try
            {
                return TreeWriter.write(tables.grammar, parser.forest, buf, start, stop, version_mismatch, has_choices);
            }
            catch (TreeWriter.DynamicError e)
            {
                error = e.getMessage();
            }
        }
        else
        {
            if (!parser.invalid_utf8) parser.findInvalidUtf8();
            error = !parser.invalid_utf8 ? "syntax error"
                  : IxmlFailure.INVALID_UTF8 + ": " + Utf8.describeInvalid(buf, parser.offset, stop);
        }
        if (silent) return new XmlDocument();
        // What the parser expected is not known yet.
        return IxmlFailure.document(buf, start, stop, parser.position, error, List.of());
    }
}
