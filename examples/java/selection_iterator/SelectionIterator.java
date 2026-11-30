/* Print the book titles with Selection, the java counterpart of
   XMQSelection in the C api. The xpath is evaluated once, when the
   selection is created, and the nodes are then taken one at a time in
   a for loop. No code of the caller ever runs inside the library, so
   a thrown exception cannot leak the selection: there is nothing to
   clean up. */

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

        // The xpath //title is evaluated once, the nodes come one at a time.
        Selection titles = library.select("//title");

        for (XmlNode title : titles)
            System.out.println(title.textContent());
    }
}
