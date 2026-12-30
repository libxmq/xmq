/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */
package org.libxmq.imp.ixml.glr;

import java.util.Arrays;

/**
 * The result of a parse, all its trees together. A node is a rule that matched a part of the
 * input. There is one node for each rule, start and end, shared by all trees that have it. A
 * node with several alternatives is an ambiguity: other productions of the rule, or the same one
 * with its symbols matching other parts.
 *
 * Nodes and alternatives are only numbers, 0..size()-1. They are kept in arrays and not as
 * objects, since a large input gives millions of them. A node has the number of its first
 * alternative, the others are found with nextAlternative.
 *
 * The children of an alternative are the nodes of the rules that the production calls, in order.
 * The characters are not stored: they are found by reading the input from the start, in the
 * order of the tree. The nots and insertions are not stored either, the production tells
 * where they are.
 *
 * A repetition of characters, name = name, [L]. gives a single node for many characters and not one
 * for each: its last symbol is repeated, see repeats. Its first child is what comes before them.
 *
 * The children of a first alternative always have lower numbers than the node, since they
 * were found before it. So the tree of all first alternatives has an end, also when the
 * grammar has a loop, a = a | 'x'. The other alternatives can lead back to the node itself.
 */
final class Forest
{
    /** The production of each alternative, a number in the grammar. */
    private int[] production;
    /** The byte offset where the alternative starts. */
    private int[] from;
    /** The next alternative of the same node, or -1. */
    private int[] next;
    /** The children of alternative n start at children[first_child[n]]. */
    private int[] first_child;
    private int[] children;
    private int size, num_children;
    /** The node of the start rule. */
    int root = -1;
    /** Some node has several alternatives. */
    boolean has_alternatives;

    /** Create an empty forest.
     * @param input_length the length of the input, to start with arrays of about the right size */
    Forest(int input_length)
    {
        int n = Math.max(256, Math.min(input_length / 2, 1 << 24));
        production = new int[n];
        from = new int[n];
        next = new int[n];
        first_child = new int[n];
        children = new int[n];
    }

    /** Add a node with one alternative. Its children are added after it with addChild.
     * @param p the production
     * @param start the byte offset where it starts
     * @return the node */
    int add(int p, int start)
    {
        if (size == production.length)
        {
            production = Arrays.copyOf(production, size * 2);
            from = Arrays.copyOf(from, size * 2);
            next = Arrays.copyOf(next, size * 2);
            first_child = Arrays.copyOf(first_child, size * 2);
        }
        production[size] = p;
        from[size] = start;
        next[size] = -1;
        first_child[size] = num_children;
        return size++;
    }

    /** Add the next child of the last added alternative.
     * @param node the child */
    void addChild(int node)
    {
        if (num_children == children.length) children = Arrays.copyOf(children, num_children * 2);
        children[num_children++] = node;
    }

    /** The size, to go back to it.
     * @return the mark for goBack */
    long mark()
    {
        return (long)size << 32 | num_children;
    }

    /** Remove what has been added after the mark.
     * @param mark from mark */
    void goBack(long mark)
    {
        size = (int)(mark >>> 32);
        num_children = (int)mark;
    }

    /** Make the last added node an alternative of another node.
     * @param node the node with the same rule, start and end */
    void moveTo(int node)
    {
        int last = size - 1;
        next[last] = next[node];
        next[node] = last;
        has_alternatives = true;
    }

    /** Remove the last added node. */
    void removeLast()
    {
        size--;
        num_children = first_child[size];
    }

    /** A hash of the last added alternative, its production, start and children.
     * @return the hash */
    int hashOfLast()
    {
        int last = size - 1, h = production[last] * 31 + from[last];
        for (int i = first_child[last]; i < num_children; i++) h = h * 0x01000193 + children[i];
        return h;
    }

    /** Is an alternative the same as the last added one? Both end at the same position.
     * @param a the alternative
     * @return true if production, start and children are the same */
    boolean isLast(int a)
    {
        int last = size - 1, begin = first_child[last], count = num_children - begin, f = first_child[a];
        return production[a] == production[last] && from[a] == from[last]
            && Arrays.equals(children, f, f + count, children, begin, begin + count);
    }

    /** The production of an alternative.
     * @param alternative the alternative, a node is its first one
     * @return the number of the production in the grammar */
    int production(int alternative)
    {
        return production[alternative];
    }

    /** Where an alternative starts.
     * @param alternative the alternative
     * @return the byte offset */
    int from(int alternative)
    {
        return from[alternative];
    }

    /** The next alternative of the same node.
     * @param alternative the alternative
     * @return the alternative, or -1 if there are no more */
    int nextAlternative(int alternative)
    {
        return next[alternative];
    }

    /** A child of an alternative.
     * @param alternative the alternative
     * @param i the number of the call in the production, the first is 0
     * @return the node */
    int child(int alternative, int i)
    {
        return children[first_child[alternative] + i];
    }

    /** How many times the last symbol of an alternative is repeated. The number is stored after its
     * children, when it is not 1.
     * @param alternative the alternative
     * @param calls the number of calls in its production
     * @return the number, 1 if it is not repeated */
    int repeats(int alternative, int calls)
    {
        int begin = first_child[alternative], end = alternative + 1 < size ? first_child[alternative + 1] : num_children;
        return end - begin > calls ? children[begin + calls] : 1;
    }

    int size()
    {
        return size;
    }
}
