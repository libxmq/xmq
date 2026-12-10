/* Validate two documents against an xsd schema written in xmq, like
   xmq car.xmq :validate car.xsq on the command line. The first car is valid, the second
   has a year that is not a number. */

#include "xmq.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The messages of the validation are collected here instead of printed on stderr. */
typedef struct
{
    char *text;
    size_t len;
} Messages;

static void collect(void *user_data, const char *message, bool is_warning)
{
    (void)is_warning;
    Messages *m = (Messages*)user_data;
    size_t n = strlen(message);
    m->text = (char*)realloc(m->text, m->len + n + 1);
    memcpy(m->text + m->len, message, n + 1);
    m->len += n;
}

/* Parse an xmq text, exit with the error message if it is not valid xmq. */
static XMQDoc *parse(const char *text, const char *name)
{
    XMQReturnDoc rd = xmqOf(text);
    if (rd.status != XMQ_OK)
    {
        printf("%s", xmqDocError(rd.doc));
        exit(1);
    }
    xmqSetDocSourceName(rd.doc, name);
    return rd.doc;
}

int main()
{
    XMQDoc *schema = parse(
        "xs:schema(xmlns:xs = http://www.w3.org/2001/XMLSchema)\n"
        "{\n"
        "    xs:element(name = car)\n"
        "    {\n"
        "        xs:complexType {\n"
        "            xs:sequence {\n"
        "                xs:element(name = model\n"
        "                           type = xs:string)\n"
        "                xs:element(name = year\n"
        "                           type = xs:integer)\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}", "car.xsq");

    Messages messages = { NULL, 0 };
    XMQXsdSettings settings = { NULL, NULL, collect, &messages };
    XMQReturnXsd rx = xmqCompileXsd(schema, &settings);
    if (rx.status != XMQ_OK)
    {
        printf("%s", xmqDocError(schema));
        return 1;
    }
    XMQXsd *xsd = rx.xsd;

    const char *cars[][2] = {
        { "car1.xmq", "car { model = Volvo year = 1999 }" },
        { "car2.xmq", "car { model = Saab year = old }" },
    };
    for (size_t i = 0; i < sizeof(cars) / sizeof(cars[0]); i++)
    {
        XMQDoc *doc = parse(cars[i][1], cars[i][0]);
        messages.len = 0;
        if (messages.text) messages.text[0] = 0;
        if (xmqValidate(xsd, doc) == XMQ_OK)
        {
            printf("%s is valid\n", cars[i][0]);
        }
        else
        {
            printf("%s is not valid:\n%s", cars[i][0], messages.text ? messages.text : "");
        }
        xmqFreeDoc(doc);
    }

    free(messages.text);
    xmqFreeXsd(xsd);
    xmqFreeDoc(schema);
    return 0;
}
