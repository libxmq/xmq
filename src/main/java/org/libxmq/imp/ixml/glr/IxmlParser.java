/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.nio.charset.StandardCharsets;
import java.util.List;

import org.libxmq.imp.ixml.IXMLGrammar;
import org.libxmq.imp.xml.XmlDocument;

/**
 * The LALR+GLR ixml parser, for any ixml grammar. A parse has these steps:
 *
 * 1. GlrParser reads the input with the tables of the grammar (Tables) and gives a Forest.
 * 2. Chooser decides which trees of an ambiguous input to write, with the priorities, costs and =*
 *    of the grammar. Not needed when there is nothing to choose.
 * 3. TreeWriter writes the result as a document, following the ixml marks.
 *
 * Nothing here changes after compile, so several threads can parse with it at the same time.
 */
public final class IxmlParser
{
    private final Tables tables;
    private final boolean version_mismatch;
    /** Something tells what to do with an ambiguity, otherwise any of the trees will do. */
    private final boolean has_choices;
    private final boolean all_parses;

    private IxmlParser(IXMLGrammar ixml, boolean all_parses)
    {
        this.all_parses = all_parses;
        Repetitions.prepare(ixml);
        tables = new Tables(new Grammar(ixml));
        has_choices = all_parses || ixml.rules.values().stream().anyMatch(r -> r.cost > 0 || r.packed || r.priorities != null);
        version_mismatch = ixml.version_mismatch;
    }

    /** Compile a grammar.
     * @param source the ixml grammar
     * @return the parser
     * @throws IllegalArgumentException if the grammar has an error */
    public static IxmlParser compile(String source)
    {
        return compile(source, false);
    }

    /** Compile a grammar.
     * @param source the ixml grammar
     * @param all_parses write all parses of an ambiguous input, as xmq:alternative elements
     * @return the parser
     * @throws IllegalArgumentException if the grammar has an error */
    public static IxmlParser compile(String source, boolean all_parses)
    {
        return new IxmlParser(IXMLGrammar.parseWithPriorities(source), all_parses);
    }

    /** Parse an input. A rejected input gives a failure document, see IxmlFailure.isFailure.
     * @param input the input to parse
     * @param silent if true a rejected input gives an empty document
     * @return the parse tree or the failure document */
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
                Chooser chooser = has_choices && parser.forest.has_alternatives
                                ? new Chooser(tables.grammar, parser.forest, all_parses) : null;
                return TreeWriter.write(tables.grammar, parser.forest, chooser, buf, start, stop, version_mismatch);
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
        // Only a syntax error has something else that was expected.
        List<IxmlFailure.Expected> expected = error.equals("syntax error") ? parser.findExpected() : List.of();
        return IxmlFailure.document(buf, start, stop, parser.position, error, expected);
    }
}
