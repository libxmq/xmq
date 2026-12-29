/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.Arrays;

/**
 * The result of a parse. A node is a production that matched a part of the input, and is only
 * a number, 0..size()-1. The nodes are kept in arrays and not as objects, since a large
 * input gives millions of them.
 *
 * The children of a node are the nodes of the rules that the production calls, in order. The
 * characters are not stored: they are found by reading the input from the start, in the
 * order of the tree. The nots and insertions are not stored either, the production tells
 * where they are.
 */
final class Forest
{
    /** The production of each node, a number in the grammar. */
    private int[] production = new int[256];
    /** The children of node n start at children[first_child[n]]. */
    private int[] first_child = new int[256];
    private int[] children = new int[256];
    private int size, num_children;
    /** The node of the start rule. */
    int root = -1;

    /** Add a node. Its children are added after it with addChild.
     * @param p the production
     * @return the node */
    int add(int p)
    {
        if (size == production.length)
        {
            production = Arrays.copyOf(production, size * 2);
            first_child = Arrays.copyOf(first_child, size * 2);
        }
        production[size] = p;
        first_child[size] = num_children;
        return size++;
    }

    /** Add the next child of the last added node.
     * @param node the child */
    void addChild(int node)
    {
        if (num_children == children.length) children = Arrays.copyOf(children, num_children * 2);
        children[num_children++] = node;
    }

    /** The production of a node.
     * @param node the node
     * @return the number of the production in the grammar */
    int production(int node)
    {
        return production[node];
    }

    /** A child of a node.
     * @param node the node
     * @param i the number of the call in the production, the first is 0
     * @return the child */
    int child(int node, int i)
    {
        return children[first_child[node] + i];
    }

    int size()
    {
        return size;
    }
}
