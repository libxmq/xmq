/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Test Selection, the Java version of XMQSelection: Query.select returns the nodes of an
// xpath as an Iterable, and Query.forEach which is built on it.

import java.util.ArrayList;
import java.util.Iterator;
import java.util.List;
import java.util.NoSuchElementException;

import org.libxmq.InputSettings;
import org.libxmq.NotFoundException;
import org.libxmq.Proceed;
import org.libxmq.Query;
import org.libxmq.Selection;
import org.libxmq.XMQ;
import org.libxmq.imp.xml.XmlDocument;
import org.libxmq.imp.xml.XmlNode;

public class SelectionTests
{
    static boolean ok = true;

    static final String BOOKS = "library { book(id=1) { title = Dune } book(id=2) { title = Emma } book(id=3) { title = Ulysses } }";

    public static void main(String[] args) throws Exception
    {
        Query q = new Query(new XMQ().parseBuffer(BOOKS, new InputSettings()));
        for_loop_in_document_order(q);
        iterators_and_at(q);
        relative(q);
        namespace_nodes();
        errors(q);
        for_each(q);
        exception_in_loop(q);
        if (!ok) System.exit(1);
        System.out.println("OK: SelectionTests");
        System.exit(0);
    }

    static void check(boolean b, String what)
    {
        if (!b)
        {
            System.out.println("ERROR: SelectionTests " + what);
            ok = false;
        }
    }

    static void for_loop_in_document_order(Query q) throws Exception
    {
        Selection sel = q.select("//title");
        check(sel.count() == 3, "count is not 3");
        check(!sel.isEmpty(), "isEmpty");
        List<String> titles = new ArrayList<>();
        for (XmlNode t : sel) titles.add(t.textContent());
        check(titles.equals(List.of("Dune", "Emma", "Ulysses")), "titles in document order " + titles);
        // A second loop starts from the first node again.
        int n = 0;
        for (XmlNode t : sel) n++;
        check(n == 3, "a second loop");
    }

    static void iterators_and_at(Query q) throws Exception
    {
        Selection sel = q.select("/library/book/title");
        check(sel.at(2).textContent().equals("Ulysses"), "at(2)");
        boolean thrown = false;
        try { sel.at(3); } catch (IndexOutOfBoundsException e) { thrown = true; }
        check(thrown, "at beyond the end throws");

        Iterator<XmlNode> it = sel.iterator();
        check(it.next() == sel.at(0) && it.next() == sel.at(1) && it.next() == sel.at(2), "next in order");
        check(!it.hasNext(), "hasNext after the end");
        thrown = false;
        try { it.next(); } catch (NoSuchElementException e) { thrown = true; }
        check(thrown, "next after the end throws NoSuchElementException");

        thrown = false;
        try { sel.iterator().remove(); } catch (UnsupportedOperationException e) { thrown = true; }
        check(thrown, "remove is not supported");
        thrown = false;
        try { sel.nodes().clear(); } catch (UnsupportedOperationException e) { thrown = true; }
        check(thrown, "nodes is unmodifiable");

        check(q.select("/library/book/@id").count() == 3, "three id attributes");
    }

    static void relative(Query q) throws Exception
    {
        int n = 0;
        for (XmlNode book : q.select("/library/book"))
        {
            // A selection inside the loop of another selection.
            Selection titles = new Query(book).select("title");
            check(titles.count() == 1, "one title per book");
            n += titles.count();
        }
        check(n == 3, "three titles relative to the books");
    }

    static void namespace_nodes() throws Exception
    {
        Query q = new Query(new XMQ().parseBuffer("r(xmlns:a=urn:a xmlns:b=urn:b) { x = 1 }", new InputSettings()));
        Selection sel = q.select("/r/namespace::*");
        check(sel.count() == 3, "three namespace nodes (a, b and xml), got " + sel.count());
        for (XmlNode n : sel) check(n != null, "namespace node is null");
    }

    static void errors(Query q) throws Exception
    {
        boolean thrown = false;
        try { q.select("//book["); } catch (NotFoundException e) { thrown = e.getMessage().contains("//book["); }
        check(thrown, "a bad xpath throws NotFoundException");

        thrown = false;
        try { q.select("nosuchfunction(1)"); } catch (NotFoundException e) { thrown = true; }
        check(thrown, "an unknown function throws NotFoundException");

        // A result that is not a node set selects nothing, like XMQSelection in C.
        Selection num = q.select("count(//book)");
        check(num.count() == 0 && num.isEmpty(), "count() selects nothing");
        check(!num.iterator().hasNext(), "no nodes to iterate");
    }

    static void for_each(Query q)
    {
        int[] n = { 0 };
        int size = q.forEach("//book", node -> { n[0]++; return n[0] == 2 ? Proceed.STOP : Proceed.CONTINUE; });
        check(size == 3, "forEach returns the number of matches, like C, got " + size);
        check(n[0] == 2, "forEach stops when the callback returns STOP");
        check(q.forEach("//book[", node -> Proceed.CONTINUE) == 0, "forEach with a bad xpath");
    }

    static void exception_in_loop(Query q) throws Exception
    {
        // An exception thrown while handling a node leaves nothing to clean up, and the
        // selection can be iterated again afterwards.
        Selection sel = q.select("//book");
        boolean caught = false;
        try
        {
            for (XmlNode b : sel)
            {
                if (b.textContent().contains("Emma")) throw new IllegalStateException("Emma");
            }
        }
        catch (IllegalStateException e)
        {
            caught = e.getMessage().equals("Emma");
        }
        check(caught, "the exception from the loop is caught");
        int n = 0;
        for (XmlNode b : sel) n++;
        check(n == 3, "the selection is iterated again after the exception");
    }
}
