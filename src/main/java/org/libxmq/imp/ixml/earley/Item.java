/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.earley;

import org.libxmq.imp.ixml.glr.Grammar.Production;
import org.libxmq.imp.ixml.glr.Grammar.Symbol;
import org.libxmq.imp.ixml.glr.Grammar;

/**
 * An Earley item: a production with a dot showing how much of it has been
 * matched, and the origin, the input position where the match started.
 *
 * The item (S → S · '+' M, 0) in set 1 means: starting at position 0, the
 * input up to position 1 matches S, and now a '+' is expected.
 *
 * @param production the production being matched
 * @param dot how many symbols of the production have been matched
 * @param origin the input position where the production started
 */
public record Item(Production production, int dot, int origin)
{
    /** Returns true if all symbols have been matched.
     * @return true if the dot is at the end */
    public boolean isComplete()
    {
        return dot == production.symbols.size();
    }

    /** The symbol after the dot, the one expected next.
     * @return the symbol, or null if the item is complete */
    public Symbol next()
    {
        return isComplete() ? null : production.symbols.get(dot);
    }

    /** The same item with the dot moved over the next symbol.
     * @return the advanced item */
    public Item advance()
    {
        return new Item(production, dot + 1, origin);
    }

    @Override
    public String toString()
    {
        return "(" + Grammar.show(production, dot) + ", " + origin + ")";
    }
}
