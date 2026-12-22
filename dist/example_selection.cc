/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

// Iterate over an xpath selection from C++ where the code that handles a node throws.
// The selection is owned by a RAII wrapper, its destructor frees the selection while the
// exception unwinds the stack. libxmq (compiled as C) never sees the exception, since no
// C++ code runs inside libxmq, unlike a callback given to xmqForeach.
//
// Built with -fsanitize=address, so a selection that is not freed is reported as a leak.

#include"xmq.h"

#include<cstdio>
#include<cstdlib>
#include<cstring>
#include<stdexcept>
#include<string>
#include<vector>

static int freed_selections = 0;

// Owns an XMQSelection and frees it when it goes out of scope, also during an exception.
class Selection
{
public:
    Selection(XMQDoc *doc, const char *xpath) : sel_(NULL)
    {
        XMQStatus status = xmqSelect(doc, xpath, &sel_);
        if (!sel_) throw std::bad_alloc();
        if (status != XMQ_OK)
        {
            std::string e = xmqSelectionError(sel_);
            xmqFreeSelection(sel_);
            freed_selections++;
            throw std::runtime_error(e);
        }
    }
    ~Selection()
    {
        xmqFreeSelection(sel_);
        freed_selections++;
    }
    Selection(const Selection&) = delete;
    Selection &operator=(const Selection&) = delete;

    bool next(XMQNode **node) { return xmqSelectionNext(sel_, node); }
    size_t count() const { return xmqSelectionCount(sel_); }

private:
    XMQSelection *sel_;
};

static void fail(const char *what)
{
    printf("ERR: example_selection %s\n", what);
    exit(1);
}

// Handles a book, throws for a book without a title.
static std::string title_of(XMQQuery *q, XMQNode *book)
{
    const char *t = NULL;
    if (xmqGetStringRel(q, "title", book, &t) != XMQ_OK) throw std::runtime_error("a book without a title");
    return t;
}

int main()
{
    XMQDoc *doc = NULL;
    const char *xmq = "library { book { title = Dune } book { } book { title = Emma } }";
    if (xmqOf(xmq, &doc) != XMQ_OK) fail("parse");

    XMQQuery *q = NULL;
    if (xmqNewQuery(doc, NULL, &q) != XMQ_OK) fail("query");

    // The second book has no title, title_of throws inside the loop.
    std::vector<std::string> titles;
    bool caught = false;
    try
    {
        Selection books(doc, "/library/book");
        if (books.count() != 3) fail("expected 3 books");
        XMQNode *book;
        while (books.next(&book))
        {
            titles.push_back(title_of(q, book));
        }
        fail("no exception was thrown");
    }
    catch (const std::runtime_error &e)
    {
        caught = !strcmp(e.what(), "a book without a title");
    }
    if (!caught) fail("the exception was not caught");
    if (freed_selections != 1) fail("the selection was not freed when the exception was thrown");
    if (titles.size() != 1 || titles[0] != "Dune") fail("expected the title of the first book");

    // A wrong xpath throws from the constructor, the selection is freed there.
    try
    {
        Selection bad(doc, "/library/book[");
        fail("no exception for a wrong xpath");
    }
    catch (const std::runtime_error &e)
    {
        if (!strstr(e.what(), "XPath error : Invalid expression")) fail("wrong xpath error message");
    }
    if (freed_selections != 2) fail("the selection of the wrong xpath was not freed");

    xmqFreeQuery(q);
    xmqFreeDoc(doc);
    printf("OK: example_selection\n");
    return 0;
}
