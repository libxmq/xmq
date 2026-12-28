
#include"colors.h"
#include"core.h"
#include"default_themes.h"
#include"hashmap.h"
#include"quicksort_strings.h"
#include"stack.h"
#include"text.h"
#include"xml_dom.h"
#include"xml_parser.h"
#include"xml_save.h"
#include"xml_html_parser.h"
#include"xml_html_save.h"
#include"xml_xpath.h"
#include"xml_c14n.h"
#include"membuffer.h"
#include"yaep_objstack.h"

#include<assert.h>
#include<dirent.h>
#include<stdint.h>
#include<stdio.h>
#include<stdlib.h>
#include<math.h>
#include<string.h>
#include<unistd.h>

#include"../xmq-sanitizer-options.h"
#include"../test_filter.h"

#define TESTS \
    X(test_core) \
    X(test_hashmap) \
    X(test_quicksort) \
    X(test_stack) \
    X(test_binary_search) \
    X(test_deep_dom) \
    X(test_colors) \
    X(test_objstack) \
    X(test_theme) \
    X(test_xml_dom) \
    X(test_xml_save) \
    X(test_xml_parser) \
    X(test_xml_html) \
    X(test_xml_xpath) \
    X(test_xml_xpath_context) \
    X(test_xml_c14n) \


#define X(name) void name();
TESTS
#undef X

bool all_ok_ = true;

void test_core()
{
    int8_t i8;
    bool ok = coreParseI8("77", &i8);
    if (i8 != 77 || !ok)
    {
        all_ok_ = false;
        printf("ERROR: coreParseI8(77) failed\n");
    }
}

void test_hashmap()
{
    HashMap *hm = hashmap_create(100);
    hashmap_put(hm, "HOWDY", (void*)42);
    void *v = hashmap_get(hm, "HOWDY");
    if (v != (void*)42)
    {
        all_ok_ = false;
        printf("ERROR: hashmap_get expected 42 but got %zu\n", (size_t)v);
    }
    hashmap_free(hm);
}

void test_quicksort()
{
    const char *a = "car"; // 0
    const char *b = "color"; // 1
    const char *c = "colour"; // 2
    const char *d = "detail"; // 3
    const char *e = "work"; // 4
    const char *f = "zebra"; //

    const char *strings[] = { d,f,c,a,e,b };

    quicksort_strings(strings, 6);

    if (strings[0] != a ||
        strings[1] != b ||
        strings[2] != c ||
        strings[3] != d ||
        strings[4] != e ||
        strings[5] != f)
    {
        printf("ERROR in quick sort!\n");
        for (size_t i=0; i<6; ++i)
        {
            printf("%zu %s\n", i, strings[i]);
        }
        all_ok_ = false;
    }
}

void test_binary_search()
{
    // The code points 1 2 7 10 11 12 55 99 as ranges.
    UnicodeCategoryRange c[] = { {1,2}, {7,7}, {10,12}, {55,55}, {99,99} };
    size_t c_len = sizeof(c)/sizeof(c[0]);
    for (int code = -1; code <= 101; ++code)
    {
        bool expected = code == 1 || code == 2 || code == 7 || (code >= 10 && code <= 12) || code == 55 || code == 99;
        for (size_t len = 0; len <= c_len; ++len)
        {
            // Also the shorter lists of the first len ranges.
            bool in_first = false;
            for (size_t i = 0; i < len; ++i) if (code >= c[i].from && code <= c[i].to) in_first = true;
            if (len == c_len && in_first != expected) { all_ok_ = false; printf("ERROR: bad test of %d.\n", code); }
            if (category_has_code(code, c, len) != in_first)
            {
                all_ok_ = false;
                printf("ERROR: expected %d %sin the first %zu ranges.\n", code, in_first ? "" : "not ", len);
            }
        }
    }

    // A few real categories.
    struct { const char *cat; int code; bool in; } checks[] = {
        { "Ll", 'a', true }, { "Ll", 'z', true }, { "Ll", 'A', false }, { "Lu", 'A', true }, { "Lu", '@', false },
        { "Nd", '0', true }, { "Nd", '9', true }, { "Nd", ':', false }, { "Zl", 0x2028, true }, { "Zp", 0x2029, true },
        { "Zs", ' ', true }, { "Cs", 0xd800, true }, { "Cs", 0xdfff, true }, { "Cs", 0xe000, false },
        { "Co", 0xe000, true }, { "Co", 0x10ffff, true }, { "Lo", 0x4e00, true }, { "Ll", 0x00e5, true },
        { "Lu", 0x00c5, true }, { "Ps", '(', true }, { "Pe", ')', true }, { "L", 'a', false },
    };
    for (size_t i = 0; i < sizeof(checks)/sizeof(checks[0]); ++i)
    {
        UnicodeCategoryRange *cat = NULL;
        size_t cat_len = 0;
        if (!unicode_get_category_part(checks[i].cat, &cat, &cat_len) ||
            category_has_code(checks[i].code, cat, cat_len) != checks[i].in)
        {
            all_ok_ = false;
            printf("ERROR: expected U+%04X %sin %s.\n", checks[i].code, checks[i].in ? "" : "not ", checks[i].cat);
        }
    }
}

void test_deep_dom()
{
    // Move and free a tree nested deeper than a recursive walk could handle, the moved
    // nodes (also the attributes) must get the new dom.
    const int depth = 1000000;
    XmlDom *from = xml_dom_new();
    XMQNode *root = xml_node_new_element(from, "root", NULL);
    xml_dom_set_root_element(from, root);
    XMQNode *n = root;
    for (int i = 0; i < depth; ++i)
    {
        XMQNode *c = xml_node_new_element(from, "a", NULL);
        xml_node_append_child(n, c);
        xml_node_set_attr(c, "id", NULL, "x");
        xml_node_append_child(c, xml_node_new_text(from, "t"));
        n = c;
    }
    XmlDom *to = xml_dom_new();
    XMQNode *to_root = xml_node_new_element(to, "to", NULL);
    xml_dom_set_root_element(to, to_root);
    xml_node_append_child(to_root, xml_node_first_child(root));
    if (xml_node_dom(n) != to || xml_node_dom(xml_attr_node(xml_node_first_attr(n))) != to || xml_node_dom(xml_node_first_child(n)) != to)
    {
        all_ok_ = false;
        printf("ERROR: the moved deep tree did not get the new dom.\n");
    }
    xml_dom_free(from);
    xml_dom_free(to);
}

void test_stack()
{
    Stack *stack = stack_create();
    stack_push(stack, (void*)42);
    assert(stack->size == 1);
    intptr_t v = (intptr_t)stack_pop(stack);
    if (v != 42) {
        printf("BAD STACK\n");
        all_ok_ = false;
    }
    stack_free(stack);
}

void test_colors()
{
    XMQColorDef def;
    string_to_color_def("#800711", &def);

    if (def.r != 128 || def.g != 7 || def.b != 17)
    {
        printf("BAD colors!\n");
    }

    char buf[128];

    generate_ansi_color(buf, sizeof(buf), &def, true);

    // The colors are shown on a terminal, the output is otherwise the same without them.
    bool terminal = isatty(1);
    printf("ANSI %sTRUECOLOR%s\n", terminal ? buf : "", terminal ? "\x1b[0m" : "");

    generate_ansi_color(buf, sizeof(buf), &def, false);

    printf("ANSI %s256COLOR%s\n", terminal ? buf : "", terminal ? "\x1b[0m" : "");

    generate_html_color(buf, sizeof(buf), &def, "GURKA");

    printf("HTML %s\n", buf);

    generate_tex_color(buf, sizeof(buf), &def, "GURKA");

    printf("TEX %s\n", buf);
}

void test_objstack()
{
    os_t test_os;
    YaepAllocator *allocator = yaep_alloc_new (NULL, NULL, NULL, NULL);

    const char *org = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    OS_CREATE(test_os, allocator, 0);
    OS_TOP_ADD_STRING(test_os, org);
    const char *msg = (char*)OS_TOP_BEGIN(test_os);
    OS_TOP_FINISH(test_os);
    if (strcmp(msg, org))
    {
        printf("BAD YAEP OBJSTACK\n");
        all_ok_ = false;
    }

    // One segment, the default length and the segment header (536 B on 64 bit, smaller on 32 bit).
    char *s = humanReadableTwoDecimals(objstack_memusage(&test_os));
    char *expected = humanReadableTwoDecimals(OS_DEFAULT_SEGMENT_LENGTH + sizeof(struct _os_segment));
    if (strcmp(s, expected))
    {
        printf("BAD YAEP OBJSTACK SIZE %s expected %s\n", s, expected);
        all_ok_ = false;
    }
    free(s);
    free(expected);
    OS_DELETE(test_os);
    yaep_alloc_del(allocator);
}

void test_theme()
{
    XMQTheme t;
    installTheme(&t, "C=112233");
}

/*
bool TEST_MEM_BUFFER()
{
    MemBuffer *mb = new_membuffer();
    membuffer_append(mb, "HEJSAN");
    membuffer_append_null(mb);
    char *mem = free_membuffer_but_return_trimmed_content(mb);
    if (!strcmp(mem, "HESJAN")) return false;
    free(mem);

    mb = new_membuffer();
    size_t n = 0;
    for (int i = 0; i < 32000; ++i)
    {
        membuffer_append(mb, "Foo");
        n += 3;
        assert(mb->used_ == n);
    }
    membuffer_append_null(mb);
    mem = free_membuffer_but_return_trimmed_content(mb);
    n = strlen(mem);
    if (n != 96000) return false;
    free(mem);

    return true;
}
*/

#define DOM_CHECK(cond) do { if (!(cond)) { all_ok_ = false; printf("ERROR: test_xml_dom %s:%d %s\n", __FILE__, __LINE__, #cond); } } while(0)

static bool dom_str_is(char *s, const char *expected)
{
    bool ok = s && !strcmp(s, expected);
    if (!ok) printf("ERROR: got \"%s\" expected \"%s\"\n", s ? s : "(null)", expected);
    free(s);
    return ok;
}

void test_xml_dom()
{
    XmlDom *dom = xml_dom_new();
    XMQNode *root = xml_node_new_element(dom, "root", NULL);
    xml_dom_set_root_element(dom, root);
    DOM_CHECK(xml_dom_root_element(dom) == root);
    DOM_CHECK(xml_node_parent(root) == xml_dom_document(dom));

    // Text merging in add_child, but not in append_child.
    XMQNode *t1 = xml_node_add_child(root, xml_node_new_text(dom, "Hello"));
    XMQNode *t2 = xml_node_add_child(root, xml_node_new_text(dom, " World"));
    DOM_CHECK(t1 == t2);
    DOM_CHECK(xml_node_num_children(root) == 1);
    DOM_CHECK(!strcmp(xml_node_content(t1), "Hello World"));
    xml_node_append_child(root, xml_node_new_text(dom, "!"));
    DOM_CHECK(xml_node_num_children(root) == 2);

    XMQNode *a = xml_node_add_child(root, xml_node_new_element(dom, "a", NULL));
    xml_node_add_child(a, xml_node_new_text(dom, "A"));
    XMQNode *dtd = xml_dom_set_dtd(dom, "root", NULL, NULL);
    DOM_CHECK(xml_node_first_child(xml_dom_document(dom)) == dtd && xml_node_next(dtd) == root);
    DOM_CHECK(!xml_dtd_has_declarations(dtd));
    DOM_CHECK(xml_dtd_add_entity(dtd, "foo", XML_ENTITY_INTERNAL_GENERAL, NULL, NULL, NULL, "&", "&#38;") != NULL);
    DOM_CHECK(xml_dtd_add_entity(dtd, "foo", XML_ENTITY_INTERNAL_GENERAL, NULL, NULL, NULL, "other", NULL) == NULL);
    DOM_CHECK(xml_dtd_add_entity(dtd, "foo", XML_ENTITY_INTERNAL_PARAMETER, NULL, NULL, NULL, "param", NULL) != NULL);
    DOM_CHECK(xml_dtd_add_notation(dtd, "gif", "<!NOTATION gif SYSTEM \"gif\" ") != NULL);
    DOM_CHECK(xml_dtd_add_notation(dtd, "gif", "dup") == NULL);
    DOM_CHECK(xml_dtd_has_declarations(dtd));
    DOM_CHECK(!strcmp(xml_node_content(xml_dom_get_parameter_entity(dom, "foo")), "param"));
    xml_node_add_child(a, xml_node_new_entity_ref(dom, "foo"));
    xml_node_add_child(root, xml_node_new_comment(dom, "comment"));
    XMQNode *b = xml_node_add_child(root, xml_node_new_element(dom, "b", NULL));
    xml_node_add_child(b, xml_node_new_cdata(dom, "B", 1));
    DOM_CHECK(dom_str_is(xml_node_string_value(root), "Hello World!AB"));

    // Sibling insertion and replace.
    XMQNode *c = xml_node_new_element(dom, "c", NULL);
    xml_node_add_prev_sibling(b, c);
    DOM_CHECK(xml_node_next(c) == b && xml_node_prev(b) == c && xml_node_parent(c) == root);
    XMQNode *d = xml_node_new_element(dom, "d", NULL);
    xml_node_add_next_sibling(b, d);
    DOM_CHECK(xml_node_last_child(root) == d);
    XMQNode *e = xml_node_new_element(dom, "e", NULL);
    DOM_CHECK(xml_node_replace(c, e) == c);
    DOM_CHECK(xml_node_parent(c) == NULL && xml_node_next(e) == b);
    xml_node_free(c);

    // Document order.
    DOM_CHECK(xml_node_compare_order(a, b) < 0);
    DOM_CHECK(xml_node_compare_order(b, a) > 0);
    DOM_CHECK(xml_node_compare_order(root, xml_node_first_child(a)) < 0);
    DOM_CHECK(xml_node_compare_order(xml_node_first_child(a), e) < 0);

    // Attributes.
    XMQAttr *x = xml_node_set_attr(a, "x", NULL, "1");
    XMQAttr *y = xml_node_set_attr(a, "y", NULL, "2");
    DOM_CHECK(xml_node_set_attr(a, "x", NULL, "3") == x);
    DOM_CHECK(!strcmp(xml_attr_simple_value(x), "3"));
    // Attribute values with entity references are stored as children.
    xml_node_append_child(xml_attr_node(y), xml_node_new_entity_ref(dom, "foo"));
    DOM_CHECK(xml_attr_simple_value(y) == NULL);
    DOM_CHECK(dom_str_is(xml_node_string_value(xml_attr_node(y)), "2"));
    DOM_CHECK(xml_node_get_attr(a, "y", NULL) == y);
    DOM_CHECK(xml_attr_owner(y) == a);
    DOM_CHECK(xml_node_compare_order(xml_attr_node(x), xml_attr_node(y)) < 0);
    DOM_CHECK(xml_node_compare_order(a, xml_attr_node(x)) < 0);
    DOM_CHECK(xml_node_compare_order(xml_attr_node(y), xml_node_first_child(a)) < 0);
    DOM_CHECK(xml_node_remove_attr(a, "x", NULL));
    DOM_CHECK(xml_node_first_attr(a) == y && xml_node_prev(xml_attr_node(y)) == NULL);

    // XMQNS handling, same semantics as xmqAddElement/xmqSetAttribute.
    XMQNode *n1 = xml_node_append_child(root, xml_node_new_element(dom, "n1", NULL));
    DOM_CHECK(xml_node_apply_xmqns(n1, NS_HERE("{p}urn:p")) == XMQ_OK);
    DOM_CHECK(!strcmp(xml_node_ns_uri(n1), "urn:p") && !strcmp(xml_node_ns_prefix(n1), "p"));
    XMQNode *n2 = xml_node_append_child(n1, xml_node_new_element(dom, "n2", NULL));
    DOM_CHECK(xml_node_apply_xmqns(n2, NS_PARENT) == XMQ_OK);
    DOM_CHECK(xml_node_ns(n2) == xml_node_ns(n1));
    XMQNode *n3 = xml_node_append_child(n2, xml_node_new_element(dom, "n3", NULL));
    DOM_CHECK(xml_node_apply_xmqns(n3, NS_ANCESTOR("urn:p")) == XMQ_OK);
    DOM_CHECK(xml_node_ns(n3) == xml_node_ns(n1));
    XMQNode *n4 = xml_node_append_child(n2, xml_node_new_element(dom, "n4", NULL));
    DOM_CHECK(xml_node_apply_xmqns(n4, NS_ANCESTOR("urn:q")) == XMQ_OK);
    DOM_CHECK(!strcmp(xml_node_ns_prefix(n4), "ns1") && xml_node_first_ns_decl(root) && xml_ns_prefix(xml_node_first_ns_decl(root)) && !strcmp(xml_ns_prefix(xml_node_first_ns_decl(root)), "ns1"));
    XMQNode *n5 = xml_node_append_child(n2, xml_node_new_element(dom, "n5", NULL));
    DOM_CHECK(xml_node_apply_xmqns(n5, NS_NONE) == XMQ_OK);
    DOM_CHECK(xml_node_ns_uri(n5) == NULL);
    DOM_CHECK(xml_node_apply_xmqns(n5, NS_HERE("{broken")) == XMQ_ERROR_BAD_VALUE);
    XMQAttr *ra = NULL;
    DOM_CHECK(xml_node_set_attr_xmqns(n2, "k", "v", NS_ANCESTOR("{p}urn:p"), &ra) == XMQ_OK && xml_node_ns(xml_attr_node(ra)) == xml_node_ns(n1));
    DOM_CHECK(xml_node_set_attr_xmqns(n2, "k", "v", NS_HERE("urn:x"), NULL) == XMQ_ERROR_BAD_VALUE);
    DOM_CHECK(!strcmp(xml_ns_uri(xml_ns_lookup_prefix(n3, "xml")), XML_DOM_XML_NAMESPACE));
    DOM_CHECK(xml_ns_lookup_href(n3, "urn:p") == xml_node_ns(n1));
    // A closer redeclaration of p shadows the outer one.
    xml_ns_declare(n2, "p", "urn:other");
    DOM_CHECK(xml_ns_lookup_href(n3, "urn:p") == NULL);
    DOM_CHECK(!strcmp(xml_ns_uri(xml_ns_lookup_prefix(n3, "p")), "urn:other"));

    // Deep copy into another dom: namespaces declared inside the subtree are remapped,
    // those declared outside are shared and then declared by reconcile.
    XmlDom *dom2 = xml_dom_new();
    XMQNode *copy = xml_node_copy(dom2, n2, true);
    xml_dom_set_root_element(dom2, copy);
    DOM_CHECK(xml_node_dom(copy) == dom2 && xml_node_dom(xml_node_first_child(copy)) == dom2);
    DOM_CHECK(xml_node_ns(copy) == xml_node_ns(n1)); // Shared before reconcile.
    xml_node_reconcile_ns(copy);
    DOM_CHECK(xml_node_ns(copy) != xml_node_ns(n1) && !strcmp(xml_ns_uri(xml_node_ns(copy)), "urn:p"));
    XMQNode *copy_n3 = xml_node_first_child(copy);
    DOM_CHECK(!strcmp(xml_node_name(copy_n3), "n3"));
    DOM_CHECK(xml_ns_lookup_prefix(copy_n3, xml_node_ns_prefix(copy_n3)) == xml_node_ns(copy_n3));
    DOM_CHECK(!strcmp(xml_node_ns_uri(copy_n3), "urn:p"));
    // The inner p=urn:other on n2 forces the copied ns to use a fresh prefix.
    DOM_CHECK(strcmp(xml_node_ns_prefix(copy), "p") != 0);
    DOM_CHECK(!strcmp(xml_ns_uri(xml_ns_lookup_prefix(copy, "p")), "urn:other"));

    // Freeing the original subtree must not affect the copy (shared ns refs).
    xml_node_free(n1);
    DOM_CHECK(!strcmp(xml_node_ns_uri(copy_n3), "urn:p"));
    DOM_CHECK(!strcmp(xml_node_ns_uri(copy), "urn:p"));

    // Copying the dtd and an attribute with an entity reference into another dom.
    XmlDom *dom3 = xml_dom_new();
    XMQNode *dtd3 = xml_node_copy(dom3, xml_dom_dtd(dom), false);
    xml_node_append_child(xml_dom_document(dom3), dtd3);
    XMQNode *a3 = xml_node_copy(dom3, a, true);
    xml_dom_set_root_element(dom3, a3);
    DOM_CHECK(xml_dom_dtd(dom3) && xml_dtd_first_notation(xml_dom_dtd(dom3)) && xml_dtd_has_declarations(xml_dom_dtd(dom3)));
    DOM_CHECK(dom_str_is(xml_node_string_value(a3), "A"));
    DOM_CHECK(dom_str_is(xml_node_string_value(xml_attr_node(xml_node_get_attr(a3, "y", NULL))), "2"));
    xml_dom_free(dom3);
    xml_dom_free(dom);

    // Dtd, set_content on element.
    XMQNode *dt = xml_dom_set_dtd(dom2, "html", NULL, NULL);
    DOM_CHECK(xml_node_first_child(xml_dom_document(dom2)) == dt && xml_dom_dtd(dom2) == dt);
    xml_node_set_content(copy, "replaced");
    DOM_CHECK(xml_node_num_children(copy) == 1);
    DOM_CHECK(dom_str_is(xml_node_string_value(copy), "replaced"));
    xml_dom_free(dom2);
}

static void check_xml_save_node(XMQNode *n, const char *expected)
{
    char *got = xml_save_node(n, 0, false, NULL);
    if (strcmp(got, expected))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_save got \"%s\" expected \"%s\"\n", got, expected);
    }
    free(got);
}

void test_xml_save()
{
    XmlDom *dom = xml_dom_new();
    XMQNode *root = xml_node_new_element(dom, "r", NULL);
    xml_dom_set_root_element(dom, root);

    // Text escaping: & < > and \r, but not quotes. Control chars are invalid in xml and become U+FFFD.
    xml_node_append_child(root, xml_node_new_text(dom, "a&b<c>d\"e'f\rg\x01h"));
    check_xml_save_node(root, "<r>a&amp;b&lt;c&gt;d\"e'f&#13;g&#xFFFD;h</r>");

    // Attribute escaping: also tab, newline and double quote.
    xml_node_set_content(root, NULL);
    xml_node_set_attr(root, "x", NULL, "1\t2\n3\"4'5&6<7");
    check_xml_save_node(root, "<r x=\"1&#9;2&#10;3&quot;4'5&amp;6&lt;7\"/>");

    // A cdata section containing ]]> is split, like libxml2.
    XMQNode *c = xml_node_new_cdata(dom, "a]]>b", 5);
    check_xml_save_node(c, "<![CDATA[a]]]]><![CDATA[>b]]>");
    xml_node_free(c);

    // Pi with and without data, comment, entity reference in an attribute.
    XMQNode *pi1 = xml_node_new_pi(dom, "t", NULL);
    check_xml_save_node(pi1, "<?t?>");
    XMQNode *pi2 = xml_node_new_pi(dom, "t", "d");
    check_xml_save_node(pi2, "<?t d?>");
    xml_node_free(pi1);
    xml_node_free(pi2);
    XMQAttr *y = xml_node_set_attr(root, "y", NULL, "v");
    xml_node_append_child(xml_attr_node(y), xml_node_new_entity_ref(dom, "e"));
    check_xml_save_node(root, "<r x=\"1&#9;2&#10;3&quot;4'5&amp;6&lt;7\" y=\"v&e;\"/>");

    // Quoting of doctype ids: " unless the string has ", then ' unless it has both.
    MemBuffer *mb = new_membuffer();
    xml_save_write_quoted(mb, "a");
    xml_save_write_quoted(mb, "b\"c");
    xml_save_write_quoted(mb, "d\"e'f");
    membuffer_append_null(mb);
    if (strcmp(mb->buffer_, "\"a\"'b\"c'\"d&quot;e'f\""))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_save quoting got %s\n", mb->buffer_);
    }
    free_membuffer_and_free_content(mb);

    // Whole document with declaration, and formatted output.
    char *doc = xml_save_doc(dom, "utf-8", false, true, NULL);
    if (strcmp(doc, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<r x=\"1&#9;2&#10;3&quot;4'5&amp;6&lt;7\" y=\"v&e;\"/>\n"))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_save doc got %s\n", doc);
    }
    free(doc);
    xml_node_remove_attr(root, "x", NULL);
    xml_node_remove_attr(root, "y", NULL);
    XMQNode *k = xml_node_append_child(root, xml_node_new_element(dom, "k", NULL));
    xml_node_append_child(k, xml_node_new_element(dom, "l", NULL));
    doc = xml_save_doc(dom, NULL, true, true, NULL);
    if (strcmp(doc, "<?xml version=\"1.0\"?>\n<r>\n  <k>\n    <l/>\n  </k>\n</r>\n"))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_save formatted doc got %s\n", doc);
    }
    free(doc);
    xml_dom_free(dom);
}

static int parser_messages_ = 0;
static void count_parser_message(void *user, const char *msg)
{
    (void)user; (void)msg;
    parser_messages_++;
}

/** Parse and serialize, compare with expected (NULL expects a parse error containing error_part). */
static void check_xml_parse(const char *in, size_t len, XmlParseSettings *settings, const char *expected, const char *error_part)
{
    XmlParseError err;
    XmlDom *dom = xml_parse_buffer(in, in + len, settings, &err);
    if (!expected)
    {
        if (dom)
        {
            all_ok_ = false;
            printf("ERROR: test_xml_parser expected an error for \"%s\"\n", in);
            xml_dom_free(dom);
        }
        else if (error_part && (!err.short_message || !strstr(err.short_message, error_part)))
        {
            all_ok_ = false;
            printf("ERROR: test_xml_parser expected error \"%s\" got \"%s\"\n", error_part, err.short_message ? err.short_message : "(null)");
        }
        xml_parse_error_free(&err);
        return;
    }
    if (!dom)
    {
        all_ok_ = false;
        printf("ERROR: test_xml_parser failed to parse \"%s\": %s\n", in, err.short_message);
        xml_parse_error_free(&err);
        return;
    }
    char *got = xml_save_doc(dom, "utf-8", false, true, NULL);
    if (strcmp(got, expected))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_parser\n  input:    %s\n  got:      %s  expected: %s", in, got, expected);
    }
    free(got);
    xml_dom_free(dom);
}

#define XML_DECL "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
#define PARSE_OK(in, out) check_xml_parse(in, strlen(in), &st, XML_DECL out, NULL)
#define PARSE_ERR(in, part) check_xml_parse(in, strlen(in), &st, NULL, part)

void test_xml_parser()
{
    XmlParseSettings st;
    xml_parse_settings_default(&st);
    st.no_cdata = true;

    // Character references and predefined entities are decoded, declared entities are kept.
    PARSE_OK("<r a='&#65;&lt;&amp;x'>&#x42;&gt;&apos;</r>", "<r a=\"A&lt;&amp;x\">B&gt;'</r>\n");
    PARSE_OK("<!DOCTYPE r [<!ENTITY e 'E'>]><r a='x&e;y'>&e;</r>",
             "<!DOCTYPE r [\n<!ENTITY e \"E\">\n]>\n<r a=\"x&e;y\">&e;</r>\n");
    // Parameter entity references between declarations are kept, never expanded.
    PARSE_OK("<!DOCTYPE r [<!ENTITY % p '<!ENTITY x \"y\">'>%p;]><r/>",
             "<!DOCTYPE r [\n<!ENTITY % p '<!ENTITY x \"y\">'>\n%p;\n]>\n<r/>\n");
    // A billion laughs document is harmless since nothing is expanded.
    PARSE_OK("<!DOCTYPE r [<!ENTITY a 'aaaaaaaaaa'><!ENTITY b '&a;&a;&a;&a;&a;&a;&a;&a;&a;&a;'>"
             "<!ENTITY c '&b;&b;&b;&b;&b;&b;&b;&b;&b;&b;'><!ENTITY d '&c;&c;&c;&c;&c;&c;&c;&c;&c;&c;'>]><r>&d;&d;</r>",
             "<!DOCTYPE r [\n<!ENTITY a \"aaaaaaaaaa\">\n<!ENTITY b \"&a;&a;&a;&a;&a;&a;&a;&a;&a;&a;\">\n"
             "<!ENTITY c \"&b;&b;&b;&b;&b;&b;&b;&b;&b;&b;\">\n<!ENTITY d \"&c;&c;&c;&c;&c;&c;&c;&c;&c;&c;\">\n]>\n<r>&d;&d;</r>\n");
    // Content models are printed like libxml2, including its normalizations.
    PARSE_OK("<!DOCTYPE r [<!ELEMENT r (a*)><!ELEMENT s (a | b? | c)*><!ELEMENT t (#PCDATA|a)*>]><r/>",
             "<!DOCTYPE r [\n<!ELEMENT r (a)*>\n<!ELEMENT s (a | b | c)*>\n<!ELEMENT t (#PCDATA | a)*>\n]>\n<r/>\n");
    // Values of non CDATA attributes are normalized.
    PARSE_OK("<!DOCTYPE r [<!ATTLIST r i ID #IMPLIED c CDATA #IMPLIED>]><r i='  a  b ' c='  a  b '/>",
             "<!DOCTYPE r [\n<!ATTLIST r i ID #IMPLIED>\n<!ATTLIST r c CDATA #IMPLIED>\n]>\n<r i=\"a b\" c=\"  a  b \"/>\n");
    // Namespaces.
    PARSE_OK("<a:r xmlns:a='urn:a' xmlns='urn:d'><b a:x='1'/></a:r>",
             "<a:r xmlns:a=\"urn:a\" xmlns=\"urn:d\"><b a:x=\"1\"/></a:r>\n");
    parser_messages_ = 0;
    st.message_callback = count_parser_message;
    PARSE_OK("<p:r/>", "<p:r/>\n");
    if (parser_messages_ != 1) { all_ok_ = false; printf("ERROR: test_xml_parser expected a namespace message\n"); }
    st.message_callback = NULL;
    // Line endings are normalized, cdata is merged into text when no_cdata.
    PARSE_OK("<r>a\r\nb\rc<![CDATA[<d>]]></r>", "<r>a\nb\nc&lt;d&gt;</r>\n");
    st.no_cdata = false;
    PARSE_OK("<r><![CDATA[<d>]]></r>", "<r><![CDATA[<d>]]></r>\n");
    st.no_cdata = true;

    // Ignorable blanks.
    st.no_blanks = true;
    PARSE_OK("<r>\n  <a/>\n  <b> x </b>\n</r>", "<r><a/><b> x </b></r>\n");
    PARSE_OK("<r xml:space='preserve'>\n  <a/>\n</r>", "<r xml:space=\"preserve\">\n  <a/>\n</r>\n");
    st.no_blanks = false;

    // Encodings: UTF-16 with bom, latin1 by declaration.
    const char utf16[] = "\xFF\xFE<\0r\0>\0\xE5\0<\0/\0r\0>\0";
    check_xml_parse(utf16, sizeof(utf16) - 1, &st, XML_DECL "<r>\xC3\xA5</r>\n", NULL);
    const char latin1[] = "<?xml version='1.0' encoding='ISO-8859-1'?><r>\xE5</r>";
    check_xml_parse(latin1, sizeof(latin1) - 1, &st,
                    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<r>\xC3\xA5</r>\n", NULL);

    // Errors.
    PARSE_ERR("", "Document is empty");
    PARSE_ERR("<r>", "Premature end of data");
    PARSE_ERR("<r></s>", "Opening and ending tag mismatch");
    PARSE_ERR("<r a='1' a='2'/>", "redefined");
    PARSE_ERR("<r>&undeclared;</r>", "Entity 'undeclared' not defined");
    PARSE_ERR("<r>\xC3</r>", "Invalid bytes in character encoding");
    PARSE_ERR("<r>\xC3", "Incomplete UTF-8 sequence starting with C3");
    PARSE_ERR("<r>&#1100000000000;</r>", "character reference out of bounds");
    PARSE_ERR("<r>\x01</r>", "PCDATA invalid Char value 1");
    PARSE_ERR("<r>&#0;</r>", "invalid xmlChar value");
    PARSE_ERR("<r><!-- a -- b --></r>", "Double hyphen");
    PARSE_ERR("<r>]]></r>", "']]>' not allowed");
    PARSE_ERR("<!DOCTYPE r [<!ENTITY e 'x'>]><r xmlns='urn:&e;'/>", "Entity references in namespace uris are not supported");

    // Error location.
    XmlParseError err;
    const char *bad = "<r>\n<a>\n</b></r>";
    XmlDom *dom = xml_parse_buffer(bad, bad + strlen(bad), &st, &err);
    if (dom || err.line != 3)
    {
        all_ok_ = false;
        printf("ERROR: test_xml_parser expected error on line 3, got line %zu\n", err.line);
    }
    xml_dom_free(dom);
    xml_parse_error_free(&err);

    // Limits.
    st.max_depth = 3;
    PARSE_OK("<a><b><c/></b></a>", "<a><b><c/></b></a>\n");
    PARSE_ERR("<a><b><c><d/></c></b></a>", "Excessive depth");
    xml_parse_settings_default(&st);
    st.max_name_length = 4;
    PARSE_ERR("<abcde/>", "Name too long");
    xml_parse_settings_default(&st);
    st.max_text_length = 4;
    PARSE_ERR("<r>abcde</r>", "too long");

    // A deep document is parsed without recursion.
    xml_parse_settings_default(&st);
    st.max_depth = 100000;
    MemBuffer *deep = new_membuffer();
    for (int i = 0; i < 50000; ++i) membuffer_append(deep, "<a>");
    for (int i = 0; i < 50000; ++i) membuffer_append(deep, "</a>");
    dom = xml_parse_buffer(deep->buffer_, deep->buffer_ + deep->used_, &st, &err);
    if (!dom) { all_ok_ = false; printf("ERROR: test_xml_parser deep document: %s\n", err.short_message); }
    char *out = dom ? xml_save_doc(dom, "utf-8", false, true, NULL) : NULL;
    MemBuffer *expect = new_membuffer();
    membuffer_append(expect, XML_DECL);
    for (int i = 0; i < 49999; ++i) membuffer_append(expect, "<a>");
    membuffer_append(expect, "<a/>");
    for (int i = 0; i < 49999; ++i) membuffer_append(expect, "</a>");
    membuffer_append(expect, "\n");
    membuffer_append_null(expect);
    if (out && strcmp(out, expect->buffer_)) { all_ok_ = false; printf("ERROR: test_xml_parser deep document output\n"); }
    free_membuffer_and_free_content(expect);
    free(out);
    xml_dom_free(dom);
    xml_parse_error_free(&err);
    free_membuffer_and_free_content(deep);
}

/** Parse html, compare the html output (and the xml output if expected_xml is not NULL). */
static void check_html(const char *in, bool no_blanks, const char *expected_html, const char *expected_xml)
{
    XmlHtmlParseSettings st;
    xml_html_parse_settings_default(&st);
    st.no_blanks = no_blanks;
    XmlDom *dom = xml_html_parse_buffer(in, in + strlen(in), &st);
    char *html = xml_html_save_doc(dom, true, NULL);
    if (strcmp(html, expected_html))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_html\n  input:    %s\n  got:      %s  expected: %s", in, html, expected_html);
    }
    free(html);
    if (expected_xml)
    {
        char *xml = xml_save_doc(dom, "utf-8", false, true, NULL);
        if (strcmp(xml, expected_xml))
        {
            all_ok_ = false;
            printf("ERROR: test_xml_html xml\n  input:    %s\n  got:      %s  expected: %s", in, xml, expected_xml);
        }
        free(xml);
    }
    xml_dom_free(dom);
}

#define HTML_DTD "<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.0 Transitional//EN\" \"http://www.w3.org/TR/REC-html40/loose.dtd\">\n"

void test_xml_html()
{
    // Implied html/body, a default doctype, boolean attributes, legacy and html5 entities, raw script.
    check_html("<!-- c --><p class=x checked>a&nbsp;b &copy &notin; &amp;<br><script>if (a<b) x();</script></p>", false,
               HTML_DTD "<!-- c --><html><body><p class=\"x\" checked>a\xC2\xA0" "b \xC2\xA9 \xE2\x88\x89 &amp;<br><script>if (a<b) x();</script></p></body></html>\n",
               "<?xml version=\"1.0\" encoding=\"utf-8\" standalone=\"yes\"?>\n" HTML_DTD
               "<!-- c -->\n<html><body><p class=\"x\" checked=\"checked\">a\xC2\xA0" "b \xC2\xA9 \xE2\x88\x89 &amp;<br/><script><![CDATA[if (a<b) x();]]></script></p></body></html>\n");
    // Implicit closing: a p closes a p, li closes li.
    check_html("<ul><li>a<li>b</ul><p>1<p>2", false,
               HTML_DTD "<html><body>\n<ul>\n<li>a</li>\n<li>b</li>\n</ul>\n<p>1</p>\n<p>2</p>\n</body></html>\n", NULL);
    // Head elements go to an implied head, a misplaced body is dropped.
    check_html("<title>T</title><body><body x=1><p>p", false,
               HTML_DTD "<html>\n<head><title>T</title></head>\n<body><p>p</p></body>\n</html>\n", NULL);
    // Uri attributes are %-escaped, others are not.
    check_html("<a href='a b\xC3\xA5' title='a b\xC3\xA5'>x</a>", false,
               HTML_DTD "<html><body><a href=\"a%20b%C3%A5\" title=\"a b\xC3\xA5\">x</a></body></html>\n", NULL);
    // An explicit doctype is kept.
    check_html("<!DOCTYPE html><html><body>Howdy</body></html>", false,
               "<!DOCTYPE html>\n<html><body>Howdy</body></html>\n", NULL);
    // Ignorable blanks: dropped in html/head/table structure, kept in elements allowing pcdata (like body, div).
    check_html("<html>\n<head>\n<title>t</title>\n</head>\n<body>\n<table>\n<tr>\n<td>x</td>\n</tr>\n</table>\n</body>\n</html>", true,
               HTML_DTD "<html>\n<head><title>t</title></head>\n<body>\n<table><tr>\n<td>x</td>\n</tr></table>\n</body>\n</html>\n", NULL);
    check_html("<html>\n <body>\n  <div>\n   <p>x</p>\n  </div>\n </body>\n</html>", true,
               HTML_DTD "<html><body>\n  <div>\n   <p>x</p>\n  </div>\n </body></html>\n", NULL);
    // A lone bom is a character, a bom before content is skipped.
    check_html("\xEF\xBB\xBF", false, HTML_DTD "<html><body>\xEF\xBB\xBF</body></html>\n", NULL);
    check_html("\xEF\xBB\xBFx", false, HTML_DTD "<html><body>x</body></html>\n", NULL);
    // Invalid utf8 and NUL.
    check_html("<p>a\xFF" "b\x01</p>", false, HTML_DTD "<html><body><p>a\xEF\xBF\xBD" "b\x01</p></body></html>\n", NULL);
}

/** Evaluate expr on the document and describe the result: node names joined by space, or the value. */
static void check_xpath(XmlDom *dom, const char *expr, const char *expected)
{
    XmlXPathNamespace nss[] = { { "p", "urn:p" } };
    XmlXPathSettings st;
    xml_xpath_settings_default(&st);
    st.namespaces = nss;
    st.num_namespaces = 1;
    XmlXPathError err;
    XmlXPathResult *r = xml_xpath_eval(expr, xml_dom_document(dom), &st, &err);
    char got[1024];
    got[0] = 0;
    if (!r)
    {
        snprintf(got, sizeof(got), "error %d %s", (int)err.code, err.message);
    }
    else
    {
        switch (xml_xpath_result_type(r))
        {
        case XML_XPATH_NODESET:
            for (size_t i = 0; i < xml_xpath_result_size(r); ++i)
            {
                XMQNode *n = xml_xpath_result_node(r, i);
                const char *name = xml_node_name(n);
                if (xml_node_kind(n) == XML_DOM_TEXT) name = "#text";
                if (xml_node_kind(n) == XML_DOM_DOCUMENT) name = "#doc";
                size_t l = strlen(got);
                snprintf(got + l, sizeof(got) - l, "%s%s", i ? " " : "", name ? name : "?");
            }
            break;
        case XML_XPATH_BOOLEAN:
            snprintf(got, sizeof(got), "%s", xml_xpath_result_boolean(r) ? "true" : "false");
            break;
        case XML_XPATH_NUMBER:
        {
            char *s = xml_xpath_format_number(xml_xpath_result_number(r));
            snprintf(got, sizeof(got), "%s", s);
            free(s);
            break;
        }
        case XML_XPATH_STRING:
            snprintf(got, sizeof(got), "'%s'", xml_xpath_result_string(r));
            break;
        }
        xml_xpath_result_free(r);
    }
    if (strcmp(got, expected))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_xpath %s\n  got:      %s\n  expected: %s\n", expr, got, expected);
    }
}

#define XPC_CHECK(cond) do { if (!(cond)) { all_ok_ = false; printf("ERROR: test_xml_xpath_context %s:%d %s\n", __FILE__, __LINE__, #cond); } } while(0)

typedef struct
{
    XmlXPathResult *x;     // $x
    XmlXPathResult *list;  // $p:list
} TestXPathVars;

static const XmlXPathResult *test_xpath_var(void *ud, const char *name, const char *uri)
{
    TestXPathVars *v = (TestXPathVars*)ud;
    if (!uri && !strcmp(name, "x")) return v->x;
    if (uri && !strcmp(uri, "urn:p") && !strcmp(name, "list")) return v->list;
    return NULL;
}

/** p:here() the context node, p:pos() position*1000+size, p:twice(s) s twice, p:fail() an error. */
static XmlXPathResult *test_xpath_fn(XmlXPathContext *ctx, void *fd, XmlXPathResult **args, size_t nargs)
{
    const char *which = (const char*)fd;
    if (!strcmp(which, "here"))
    {
        XmlXPathResult *r = xml_xpath_result_new_nodeset();
        xml_xpath_result_add_node(r, xml_xpath_context_node(ctx));
        return r;
    }
    if (!strcmp(which, "pos"))
    {
        return xml_xpath_result_new_number((double)(xml_xpath_context_position(ctx) * 1000 + xml_xpath_context_size(ctx)));
    }
    if (!strcmp(which, "twice"))
    {
        if (nargs != 1)
        {
            xml_xpath_context_set_error(ctx, XML_XPATH_ERR_INVALID_ARITY);
            return NULL;
        }
        char *a = xml_xpath_result_to_string(args[0]);
        size_t n = strlen(a);
        char *b = (char*)malloc(2 * n + 1);
        memcpy(b, a, n);
        memcpy(b + n, a, n + 1);
        XmlXPathResult *r = xml_xpath_result_new_string(b);
        free(a);
        free(b);
        return r;
    }
    if (!strcmp(which, "ns"))
    {
        const char *u = xml_xpath_context_lookup_namespace(ctx, "p");
        return xml_xpath_result_new_string(u ? u : "");
    }
    xml_xpath_context_set_error(ctx, XML_XPATH_ERR_INVALID_TYPE);
    return NULL;
}

static XmlXPathFunction test_xpath_lookup(void *ud, const char *name, const char *uri, void **fd)
{
    (void)ud;
    if (!uri || strcmp(uri, "urn:p")) return NULL;
    if (!strcmp(name, "here")) *fd = (void*)"here";
    else if (!strcmp(name, "pos")) *fd = (void*)"pos";
    else if (!strcmp(name, "twice")) *fd = (void*)"twice";
    else if (!strcmp(name, "ns")) *fd = (void*)"ns";
    else if (!strcmp(name, "fail")) *fd = (void*)"fail";
    else return NULL;
    return test_xpath_fn;
}

static char *test_xpath_eval(XmlXPathContext *ctx, const char *expr, XMQNode *node, long pos, long size)
{
    XmlXPathNamespace nss[] = { { "p", "urn:p" } };
    XmlXPathSettings st;
    xml_xpath_settings_default(&st);
    st.namespaces = nss;
    st.num_namespaces = 1;
    XmlXPathError err;
    XmlXPathComp *comp = xml_xpath_compile(expr, &st, &err);
    if (!comp)
    {
        char b[64];
        snprintf(b, sizeof(b), "compile error %d", (int)err.code);
        return strdup(b);
    }
    XmlXPathResult *r = xml_xpath_eval_comp(ctx, comp, node, pos, size, &err);
    xml_xpath_comp_free(comp);
    if (!r)
    {
        char b[64];
        snprintf(b, sizeof(b), "error %d", (int)err.code);
        return strdup(b);
    }
    char *s = xml_xpath_result_to_string(r);
    xml_xpath_result_free(r);
    return s;
}

#define XPC_EVAL(ctx, expr, node, pos, size, expected) do { \
    char *got_ = test_xpath_eval(ctx, expr, node, pos, size); \
    if (strcmp(got_, expected)) { all_ok_ = false; printf("ERROR: test_xml_xpath_context %s\n  got:      %s\n  expected: %s\n", expr, got_, expected); } \
    free(got_); } while(0)

void test_xml_xpath_context()
{
    XmlParseSettings ps;
    xml_parse_settings_default(&ps);
    XmlParseError pe;
    // id() finds attributes declared as ID.
    const char *src = "<!DOCTYPE r [<!ATTLIST a id ID #IMPLIED><!ATTLIST c id ID #IMPLIED>]>"
                      "<r><a id='1'>A</a><b>B</b><a id='2'>C</a></r>";
    XmlDom *dom = xml_parse_buffer(src, src + strlen(src), &ps, &pe);
    const char *src2 = "<s><t>T1</t><t>T2</t></s>";
    XmlDom *dom2 = xml_parse_buffer(src2, src2 + strlen(src2), &ps, &pe);
    XMQNode *doc = xml_dom_document(dom);
    XMQNode *r = xml_dom_root_element(dom);
    XMQNode *b = xml_node_next(xml_node_first_child(r));

    XmlXPathContext *ctx = xml_xpath_context_new();
    TestXPathVars vars;
    vars.x = xml_xpath_result_new_string("xyz");
    vars.list = xml_xpath_result_new_nodeset();
    // In reverse order, the variable value is used as given.
    xml_xpath_result_add_node(vars.list, xml_node_first_child(xml_dom_root_element(dom2)));
    xml_xpath_result_add_node(vars.list, b);
    xml_xpath_context_set_variable_lookup(ctx, test_xpath_var, &vars);
    xml_xpath_context_set_function_lookup(ctx, test_xpath_lookup, NULL);

    // A compiled expression evaluated with different context nodes, positions and sizes.
    XPC_EVAL(ctx, "string(.)", b, 1, 1, "B");
    XPC_EVAL(ctx, "string(.)", r, 1, 1, "ABC");
    XPC_EVAL(ctx, "position() * 10 + last()", b, 2, 3, "23");
    XPC_EVAL(ctx, "last()", b, -1, -1, "error 13");
    // Variables, prefixed variables, undefined variables.
    XPC_EVAL(ctx, "concat($x, '!')", doc, -1, -1, "xyz!");
    XPC_EVAL(ctx, "count($p:list)", doc, -1, -1, "2");
    XPC_EVAL(ctx, "string($p:list[1])", doc, -1, -1, "T1");
    XPC_EVAL(ctx, "$nope", doc, -1, -1, "error 5");
    XPC_EVAL(ctx, "$q:nope", doc, -1, -1, "error 19");
    // A union of nodes from two documents is sorted and deduplicated.
    XPC_EVAL(ctx, "count($p:list | $p:list | //b)", doc, -1, -1, "2");
    // Extension functions see the context node, position and size and the namespaces.
    XPC_EVAL(ctx, "name(p:here())", b, 1, 1, "b");
    XPC_EVAL(ctx, "/r/a[p:pos() = 2002]", doc, -1, -1, "C");
    XPC_EVAL(ctx, "p:twice(//b)", doc, -1, -1, "BB");
    XPC_EVAL(ctx, "p:twice()", doc, -1, -1, "error 12");
    XPC_EVAL(ctx, "p:fail()", doc, -1, -1, "error 11");
    XPC_EVAL(ctx, "p:ns()", doc, -1, -1, "urn:p");
    XPC_EVAL(ctx, "p:unknown()", doc, -1, -1, "error 9");
    XPC_EVAL(ctx, "unknown()", doc, -1, -1, "error 9");
    XPC_EVAL(ctx, "1 +", doc, -1, -1, "compile error 7");
    // The id table and the order index are kept, and forgotten for a changed tree.
    XPC_EVAL(ctx, "string(id('2'))", doc, -1, -1, "C");
    XMQNode *c = xml_node_new_element(dom, "c", NULL);
    xml_node_set_attr(c, "id", NULL, "3");
    xml_node_append_child(c, xml_node_new_text(dom, "D"));
    xml_node_add_prev_sibling(b, c);
    xml_xpath_context_forget(ctx, doc);
    XPC_EVAL(ctx, "string(id('3'))", doc, -1, -1, "D");
    XPC_EVAL(ctx, "name((//b | //c)[1])", doc, -1, -1, "c");

    // Values.
    XmlXPathResult *n = xml_xpath_result_new_number(2.5);
    char *ns = xml_xpath_result_to_string(n);
    XPC_CHECK(!strcmp(ns, "2.5"));
    free(ns);
    XPC_CHECK(xml_xpath_result_to_boolean(n));
    XmlXPathResult *n2 = xml_xpath_result_copy(vars.list);
    XPC_CHECK(xml_xpath_result_size(n2) == 2);
    xml_xpath_context_sort(ctx, n2);
    XPC_CHECK(xml_xpath_result_size(n2) == 2);
    XmlXPathResult *bs = xml_xpath_result_new_string("0012");
    XPC_CHECK(xml_xpath_result_to_number(bs) == 12.0);
    XmlXPathResult *f = xml_xpath_result_new_boolean(false);
    XPC_CHECK(!xml_xpath_result_to_boolean(f));
    xml_xpath_result_free(f);
    xml_xpath_result_free(bs);
    xml_xpath_result_free(n);
    xml_xpath_result_free(n2);

    xml_xpath_result_free(vars.x);
    xml_xpath_result_free(vars.list);
    xml_xpath_context_free(ctx);
    xml_dom_free(dom);
    xml_dom_free(dom2);
}

void test_xml_xpath()
{
    const char *in =
        "<!DOCTYPE r [<!ATTLIST b key ID #IMPLIED>]>"
        "<r xmlns:p='urn:p' xml:lang='en-GB'><a x='1' y='2'>alfa</a><b key='k1'>12</b><p:c>3.5</p:c>"
        "<!--com--><?pi data?><a x='3'>beta<d/></a></r>";
    XmlParseSettings ps;
    xml_parse_settings_default(&ps);
    XmlParseError pe;
    XmlDom *dom = xml_parse_buffer(in, in + strlen(in), &ps, &pe);
    if (!dom)
    {
        all_ok_ = false;
        printf("ERROR: test_xml_xpath parse failed %s\n", pe.message);
        xml_parse_error_free(&pe);
        return;
    }
    xml_parse_error_free(&pe);
    // Paths, the streaming engine and the full engine.
    check_xpath(dom, "/r/a", "a a");
    check_xpath(dom, "//d | /r", "r d");
    check_xpath(dom, "//a[2]/d/..", "a");
    check_xpath(dom, "(//a)[last()]/@x", "x");
    check_xpath(dom, "//p:c", "c");
    check_xpath(dom, "//*[local-name() = 'c']/preceding-sibling::*[1]", "b");
    check_xpath(dom, "//a/following::node()[1]", "b");
    check_xpath(dom, "/r/node()[last()]/ancestor-or-self::*", "r a");
    check_xpath(dom, "//comment()/following-sibling::processing-instruction('pi')", "pi");
    check_xpath(dom, "count(/r/namespace::*)", "2");
    check_xpath(dom, "id('k1')", "b");
    check_xpath(dom, "(//*[lang('en')])[last()]", "d");
    check_xpath(dom, "/", "#doc");
    // Values.
    check_xpath(dom, "sum(/r/b | //p:c)", "15.5");
    check_xpath(dom, "string(//a)", "'alfa'");
    check_xpath(dom, "name(//p:c)", "'p:c'");
    check_xpath(dom, "namespace-uri(//p:c)", "'urn:p'");
    check_xpath(dom, "//a/@x = 3", "true");
    check_xpath(dom, "//a/@x != 1", "true");
    check_xpath(dom, "//b > //a/@x", "true");
    check_xpath(dom, "1 div 3", "0.333333333333333");
    check_xpath(dom, "1 div 0", "Infinity");
    check_xpath(dom, "0 div 0", "NaN");
    check_xpath(dom, "123456789012345", "1.23456789012345e+14");
    check_xpath(dom, "round(-0.4)", "0");
    check_xpath(dom, "substring('12345', 1.5, 2.6)", "'234'");
    check_xpath(dom, "substring('\xC3\xA5\xC3\xA4\xC3\xB6', 2)", "'\xC3\xA4\xC3\xB6'");
    check_xpath(dom, "translate('--aaa--', 'abc-', 'ABC')", "'AAA'");
    check_xpath(dom, "normalize-space('  a   b ')", "'a b'");
    check_xpath(dom, "string-length('\xC3\xA5\xC3\xA4')", "2");
    // Errors.
    check_xpath(dom, "//q:x", "error 19 Undefined namespace prefix");
    check_xpath(dom, "foo()", "error 9 Unregistered function");
    check_xpath(dom, "//a[", "error 7 Invalid expression");
    check_xpath(dom, "'abc", "error 2 Unfinished literal");
    check_xpath(dom, "$v", "error 5 Undefined variable");
    check_xpath(dom, "count(1)", "error 11 Invalid type");
    // Deep nesting is limited.
    char deep[3000];
    for (int i = 0; i < 1400; ++i) deep[i] = '(';
    deep[1400] = '1';
    for (int i = 0; i < 1400; ++i) deep[1401 + i] = ')';
    deep[2801] = 0;
    check_xpath(dom, deep, "error 26 Recursion limit exceeded");
    // Number conversions.
    if (!(xml_xpath_string_to_number(" -12.5e1 ") == -125.0) || !isnan(xml_xpath_string_to_number("1x")))
    {
        all_ok_ = false;
        printf("ERROR: test_xml_xpath xml_xpath_string_to_number\n");
    }
    xml_dom_free(dom);
}

// The canonical xml suite of libxml2 (tests/libxml2/test/c14n), run as runtest.c c14nRunTest does.

static char *c14n_load_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    MemBuffer *mb = new_membuffer();
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) membuffer_append_region(mb, buf, buf + n);
    fclose(f);
    *len = membuffer_used(mb);
    membuffer_append_null(mb);
    return free_membuffer_but_return_trimmed_content(mb);
}

/** Parses as xmlReadFile(XML_PARSE_DTDATTR | XML_PARSE_NOENT): default attributes and expanded entities. */
static XmlDom *c14n_parse(const char *path, char **err_msg)
{
    size_t len = 0;
    char *content = c14n_load_file(path, &len);
    if (!content)
    {
        *err_msg = strdup("cannot read file");
        return NULL;
    }
    XmlParseSettings settings;
    xml_parse_settings_default(&settings);
    settings.source_name = path;
    settings.dtd_attr = true;
    XmlParseError err;
    memset(&err, 0, sizeof(err));
    XmlDom *dom = xml_parse_buffer(content, content + len, &settings, &err);
    if (dom && !xml_expand_entities(dom, xml_dom_document(dom), NULL, len, &settings, &err))
    {
        xml_dom_free(dom);
        dom = NULL;
    }
    if (!dom)
    {
        *err_msg = strdup(err.short_message ? err.short_message : "parse error");
        xml_parse_error_free(&err);
    }
    free(content);
    return dom;
}

/** load_xpath_expr: the content of the XPath element, its namespace declarations are the prefixes. */
static XmlXPathResult *c14n_load_xpath(XmlDom *doc, const char *path, char **err_msg)
{
    XmlDom *xdom = c14n_parse(path, err_msg);
    if (!xdom) return NULL;
    XMQNode *node = xml_node_first_child(xml_dom_document(xdom));
    while (node && !(xml_node_kind(node) == XML_DOM_ELEMENT && !strcmp(xml_node_name(node), "XPath"))) node = xml_node_next(node);
    if (!node)
    {
        *err_msg = strdup("XPath element expected");
        xml_dom_free(xdom);
        return NULL;
    }
    char *expr = xml_node_string_value(node);
    XmlXPathNamespace nss[32];
    size_t num = 0;
    for (const XmlNs *ns = xml_node_first_ns_decl(node); ns && num < 32; ns = xml_ns_next_decl(ns))
    {
        nss[num].prefix = xml_ns_prefix(ns);
        nss[num].uri = xml_ns_uri(ns);
        num++;
    }
    XmlXPathSettings settings;
    xml_xpath_settings_default(&settings);
    settings.namespaces = nss;
    settings.num_namespaces = num;
    XmlXPathError err;
    memset(&err, 0, sizeof(err));
    XmlXPathResult *r = xml_xpath_eval(expr, xml_dom_document(doc), &settings, &err);
    if (!r) *err_msg = strdup(err.message ? err.message : "xpath error");
    free(expr);
    xml_dom_free(xdom);
    return r;
}

/** parse_list: strip surrounding single quotes, split on commas. */
static char **c14n_parse_list(char *str)
{
    size_t len = strlen(str);
    while (len > 0 && (str[len-1] == '\n' || str[len-1] == '\r')) str[--len] = 0;
    if (len >= 2 && str[0] == '\'' && str[len-1] == '\'')
    {
        str[len-1] = 0;
        str++;
    }
    char **out = (char**)calloc(len + 2, sizeof(char*));
    size_t n = 0;
    while (*str)
    {
        out[n++] = str;
        while (*str != ',' && *str) str++;
        if (*str == ',') *(str++) = 0;
    }
    out[n] = NULL;
    return out;
}

static int c14n_file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/** Returns 0 for ok, 1 for a failure (printed), -1 for a skipped case. */
static int c14n_run_test(const char *dir, const char *subdir, const char *base, int with_comments, int mode)
{
    char xml[600], xpath[600], ns[600], result[600];
    snprintf(xml, sizeof(xml), "%s/test/c14n/%s/%s.xml", dir, subdir, base);
    snprintf(xpath, sizeof(xpath), "%s/test/c14n/%s/%s.xpath", dir, subdir, base);
    snprintf(ns, sizeof(ns), "%s/test/c14n/%s/%s.ns", dir, subdir, base);
    snprintf(result, sizeof(result), "%s/result/c14n/%s/%s", dir, subdir, base);

    /* The parser of libxmq never loads external entities (example-5 includes world.txt) and rejects
       entity references in namespace uris (the xmlns:dsig="&dsig;" of test-1.xpath). */
    static const char *skipped[] = { "with-comments/example-5", "without-comments/example-5",
        "1-1-without-comments/example-5", "without-comments/test-1", NULL };
    char name[600];
    snprintf(name, sizeof(name), "%s/%s", subdir, base);
    for (int i = 0; skipped[i]; ++i) if (!strcmp(name, skipped[i])) return -1;

    char *err_msg = NULL;
    XmlDom *doc = c14n_parse(xml, &err_msg);
    if (!doc)
    {
        printf("ERROR: test_xml_c14n %s/%s unable to parse: %s\n", subdir, base, err_msg);
        free(err_msg);
        return 1;
    }
    XmlXPathResult *r = NULL;
    if (c14n_file_exists(xpath))
    {
        r = c14n_load_xpath(doc, xpath, &err_msg);
        if (!r)
        {
            printf("ERROR: test_xml_c14n %s/%s unable to evaluate xpath: %s\n", subdir, base, err_msg);
            free(err_msg);
            xml_dom_free(doc);
            return 1;
        }
    }
    char *nslist = NULL;
    char **inclusive = NULL;
    size_t nslen = 0;
    if (c14n_file_exists(ns))
    {
        nslist = c14n_load_file(ns, &nslen);
        inclusive = c14n_parse_list(nslist);
    }

    int failed = 0;
    char *out = NULL;
    char *error = NULL;
    int ret = xml_c14n_doc_dump_memory(doc, r, mode, (const char**)inclusive, with_comments, &out, &error);
    if (ret < 0)
    {
        printf("ERROR: test_xml_c14n %s/%s failed to canonicalize: %s\n", subdir, base, error ? error : "");
        failed = 1;
    }
    else
    {
        size_t elen = 0;
        char *expected = c14n_load_file(result, &elen);
        // A missing result file means an empty result (runtest.c compareFileMem).
        if ((!expected && ret != 0) || (expected && (elen != (size_t)ret || memcmp(expected, out, elen))))
        {
            printf("ERROR: test_xml_c14n %s/%s result mismatch\nGOT:\n%s\nEXPECTED:\n%s\n", subdir, base, out, expected ? expected : "(missing)");
            failed = 1;
        }
        free(expected);
    }
    free(out);
    free(error);
    free(inclusive);
    free(nslist);
    if (r) xml_xpath_result_free(r);
    xml_dom_free(doc);
    return failed;
}

static int c14n_name_compare(const void *a, const void *b)
{
    return strcmp(*(char * const *)a, *(char * const *)b);
}

void test_xml_c14n()
{
    const char *dir = "tests/libxml2";
    struct { const char *subdir; int with_comments; int mode; } suites[] =
    {
        { "with-comments", 1, XML_C14N_MODE_1_0 },
        { "without-comments", 0, XML_C14N_MODE_1_0 },
        { "exc-without-comments", 0, XML_C14N_MODE_EXCLUSIVE_1_0 },
        { "1-1-without-comments", 0, XML_C14N_MODE_1_1 },
    };
    int total = 0, failed = 0, skipped = 0;
    for (size_t s = 0; s < sizeof(suites) / sizeof(suites[0]); ++s)
    {
        char path[600];
        snprintf(path, sizeof(path), "%s/test/c14n/%s", dir, suites[s].subdir);
        DIR *d = opendir(path);
        if (!d)
        {
            printf("ERROR: test_xml_c14n cannot open %s\n", path);
            all_ok_ = false;
            return;
        }
        // Sort the names so the output is stable.
        char *names[256];
        int n = 0;
        struct dirent *e;
        while ((e = readdir(d)) != NULL && n < 256)
        {
            size_t l = strlen(e->d_name);
            if (l > 4 && !strcmp(e->d_name + l - 4, ".xml")) names[n++] = strndup(e->d_name, l - 4);
        }
        closedir(d);
        qsort(names, n, sizeof(char*), c14n_name_compare);
        for (int i = 0; i < n; ++i)
        {
            total++;
            int r = c14n_run_test(dir, suites[s].subdir, names[i], suites[s].with_comments, suites[s].mode);
            if (r < 0) skipped++;
            else failed += r;
            free(names[i]);
        }
    }
    if (failed) all_ok_ = false;
    if (failed || total != 76 || skipped != 4)
    {
        all_ok_ = false;
        printf("ERROR: test_xml_c14n %d of %d failed, %d skipped (expected 76 cases, 4 skipped)\n", failed, total, skipped);
    }
}

static long ok_, failed_, skipped_;

// Run a test function if FILTER selects it, and count it.
static void run_test(void (*test)(), const char *name)
{
    if (!test_selected(name))
    {
        skipped_++;
        return;
    }
    bool before = all_ok_;
    all_ok_ = true;
    test();
    if (all_ok_) ok_++;
    else failed_++;
    all_ok_ = all_ok_ && before;
}

int main(int argc, char **argv)
{
#define X(name) run_test(name, #name);
    TESTS
#undef X

    // The test scripts print the result with a number.
    if (!getenv("XMQ_TEST_COUNTS"))
    {
        if (all_ok_) printf("OK: parts testinternals\n");
        else printf("ERROR: parts testinternals\n");
    }
    test_write_counts(ok_, failed_, skipped_);
    return all_ok_ ? 0 : 1;
}
