/* Use Selection, the java counterpart of XMQSelection in the C api.
   The xpath is evaluated once, when the selection is created, and the
   nodes are then taken one at a time with a for loop. No code of the
   caller ever runs inside the library, so the loop body may throw and
   there is nothing to clean up. */

import org.libxmq.InputSettings;
import org.libxmq.NotFoundException;
import org.libxmq.ParseException;
import org.libxmq.Query;
import org.libxmq.Selection;
import org.libxmq.XMQ;
import org.libxmq.imp.xml.XmlNode;

public class SelectionIterator
{
    public static void main(String[] args) throws ParseException, NotFoundException
    {
        XMQ xmq = new XMQ();
        Query library = xmq.queryBuffer(
            "library { " +
            "book { title = Dune } " +
            "book { } " +
            "book { title = Emma } " +
            "book { title = Ulysses } " +
            "book { title = Neuromancer } }",
            new InputSettings());

        Selection books = library.select("//book");

        System.out.println("The library has " + books.count() + " books.");

        // Take the nodes one at a time, like xmqSelectionNext.
        int index = 0;
        for (XmlNode book : books)
        {
            // A selection relative to a node, nested inside the loop.
            Selection titles = new Query(book).select("title");

            if (titles.count() == 1)
                System.out.println("  book " + index + ": " + titles.at(0).textContent());
            else
                System.out.println("  book " + index + ": (untitled)");

            index++;
        }

        // Random access, at() does not affect what the iteration returns.
        XmlNode b0 = books.at(0);
        XmlNode b3 = books.at(3);
        System.out.println("Random access: book 0 is " + new Query(b0).select("title").at(0).textContent()
                           + ", book 3 is " + new Query(b3).select("title").at(0).textContent() + ".");

        // The loop above exhausted its iterator, a new one starts over:
        // this is xmqSelectionReset, automatic here.
        int named = 0;
        for (XmlNode book : books)
        {
            if (new Query(book).select("title").count() > 0) named++;
        }
        System.out.println(named + " of the " + books.count() + " books have a title.");

        // An xpath that is not a node set selects nothing, and is not an error.
        Selection num = library.select("count(//book)");
        System.out.println("count(//book) selects no nodes: " + num.count() + ".");

        // A bad xpath throws, the selection is never used.
        try
        {
            library.select("//book[");
        }
        catch (NotFoundException e)
        {
            System.out.println("The broken xpath gave the error: " + e.getMessage());
        }
    }
}
