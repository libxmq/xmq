/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.Arrays;

/**
 * Parse one input with the tables of a grammar.
 *
 * This is a plain LR parser: a stack of states, and for each character the table tells to
 * read it (shift) or that a production ends before it (reduce). A production that ends is
 * replaced on the stack by its left hand side, and becomes a node in the forest.
 *
 * Where the tables have several actions (a conflict) the parser stops, following all of them
 * is not implemented yet. A not with several characters is not implemented yet either.
 */
final class GlrParser
{
    /** The nodes, complete if the input was accepted. */
    final Forest forest = new Forest();
    /** The code point position where the input was rejected, or where it is not valid UTF-8. */
    int position;
    /** The byte offset of position. */
    int offset;
    /** True if the parse stopped at a byte that is not valid UTF-8. */
    boolean invalid_utf8;

    private final Tables tables;

    GlrParser(Tables tables)
    {
        this.tables = tables;
    }

    /** Parse the input.
     * @param buf the input as UTF-8
     * @param start the first byte of the input
     * @param stop the end of the input, exclusive
     * @return true if the input was accepted */
    boolean parse(byte[] buf, int start, int stop)
    {
        final int[] action = tables.action, length = tables.length, left = tables.left;
        final CharClasses classes = tables.classes;
        final int columns = classes.count;

        // The states on the stack, and for each of them the node of the symbol that led to it,
        // or -1 for a character or a not.
        int[] states = new int[256], nodes = new int[256];
        int top = 0, state = 0;
        nodes[0] = -1;
        offset = start;
        position = 0;
        while (true)
        {
            int c, bytes = 0;
            if (offset >= stop)
            {
                c = classes.end_of_input;
            }
            else if (buf[offset] >= 0)
            {
                c = classes.classOf(buf[offset]);
                bytes = 1;
            }
            else
            {
                int d = Utf8.decode(buf, offset, stop);
                if (d < 0)
                {
                    invalid_utf8 = true;
                    return false;
                }
                c = classes.classOf(Utf8.codepoint(d));
                bytes = Utf8.length(d);
            }

            // All the productions that end here, and then the character.
            while (true)
            {
                int a = action[state * columns + c];
                if (a == 0) return false;
                if (top + 1 == states.length)
                {
                    states = Arrays.copyOf(states, states.length * 2);
                    nodes = Arrays.copyOf(nodes, nodes.length * 2);
                }
                int value = a >> 2;
                if ((a & 3) == Tables.SHIFT)
                {
                    state = states[++top] = value;
                    nodes[top] = -1;
                    break;
                }
                if ((a & 3) == Tables.CONFLICT)
                {
                    throw new UnsupportedOperationException("following a conflict is not implemented yet");
                }
                if (value == tables.accept_production)
                {
                    forest.root = nodes[top];
                    return true;
                }
                int node = -1;
                int first = top - length[value] + 1;
                if (value < tables.accept_production)
                {
                    node = forest.add(value);
                    for (int i = first; i <= top; i++)
                    {
                        if (nodes[i] >= 0) forest.addChild(nodes[i]);
                    }
                }
                else if (tables.checks[value] != null)
                {
                    throw new UnsupportedOperationException("a not with several characters is not implemented yet");
                }
                top = first;
                state = states[top] = tables.goTo(states[top - 1], left[value]);
                nodes[top] = node;
            }
            offset += bytes;
            position++;
        }
    }
}
