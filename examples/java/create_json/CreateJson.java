/* Build a document and print it as json. The attribute S marks a value as a json
   string and the attribute A marks an element as a json array. The key _ is an
   anonymous value, used for the members of an array.
   Prints: {"_":"request","id":"123","names":["samuel","isildur"]} */

import org.libxmq.NS;
import org.libxmq.OutputSettings;
import org.libxmq.XMQ;
import org.libxmq.XMQDoc;
import org.libxmq.XMQElement;



public class CreateJson
{
    public static void main(String[] args)
    {
        XMQ xmq = new XMQ();
        XMQDoc doc = xmq.newDoc();

        XMQElement request = xmq.addRootElement(doc, "request", NS.NONE);

        // Without S the value 123 would be printed as a json number.
        xmq.addKeyValueWithAttrs(request, "id", "123", NS.NONE, "S", "");

        XMQElement names = xmq.addElementWithAttrs(request, "names", NS.NONE, "A", "");
        xmq.addKeyValue(names, "_", "samuel", NS.NONE);
        xmq.addKeyValue(names, "_", "isildur", NS.NONE);

        OutputSettings os = new OutputSettings().setCompact(true).setEscapeNewlines(true);
        System.out.print(xmq.toJSON(doc, os));
    }
}
