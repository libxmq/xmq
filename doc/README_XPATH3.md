# XPath 3.1 in xmq: a tutorial

`xmq file :select3 'expression'` evaluates an [XPath 3.1](https://www.w3.org/TR/xpath-31/)
expression with the document as the context item, using the functions of
[XPath and XQuery Functions and Operators 3.1](https://www.w3.org/TR/xpath-functions-31/)
(F&O). The older `select` command uses XPath 1.0. Every example gives the same output with
`xmqj`, the Java version of xmq.

The examples below use this document, `books.xmq`:

```
library {
    book(id = b1 year = 1954) {
        title  = 'The Fellowship of the Ring'
        author = Tolkien
        price  = 12.50
    }
    book(id = b2 year = 1965) {
        title  = Dune
        author = Herbert
        price  = 9.99
    }
    book(id = b3 year = 1949) {
        title  = 'Nineteen Eighty-Four'
        author = Orwell
        price  = 7.25
    }
}
```

It works with any input that xmq reads (xml, html, json, yaml...). With `-i` the input is
given on the command line: `xmq -i 'r' :select3 '1 + 1'`.

## 1. Paths and the result

A [path expression](https://www.w3.org/TR/xpath-31/#id-path-expressions) selects nodes,
which are copied into the result document:

```
$ xmq books.xmq :select3 '//book/title'
title = 'The Fellowship of the Ring'
title = Dune
title = 'Nineteen Eighty-Four'
```

The result is a document, so every output command works, eg `to-xml`, `to-json` or
`to-text`. An atomic value (a number, a string, a date...) becomes a text. Two adjacent
atomic values are separated by a space:

```
$ xmq books.xmq :select3 'count(//book), sum(//price ! xs:decimal(.))' :to-text
3 29.74
```

[Predicates](https://www.w3.org/TR/xpath-31/#id-predicate) filter, and
[comparisons](https://www.w3.org/TR/xpath-31/#id-comparisons) of untyped values follow
the other operand:

```
$ xmq books.xmq :select3 '//book[@year < 1960]/title/string()' :to-text
The Fellowship of the Ring Nineteen Eighty-Four
```

The prefixes declared on the root element can be used in the expression, and its default
namespace (`xmlns="..."`) is the
[default element namespace](https://www.w3.org/TR/xpath-31/#dt-def-elemtype-ns), so
`//version` finds the elements of a Maven `pom.xml`. The global option
`--default-element-namespace=URI` sets another one, and an empty URI means no namespace:

```
$ xmq -i '<p xmlns="urn:p"><v>1</v></p>' :select3 'count(//v)' :to-text
1
$ xmq --default-element-namespace= -i '<p xmlns="urn:p"><v>1</v></p>' :select3 'count(//v), count(//*:v)' :to-text
0 1
```

## 2. Sequences and operators

Everything is a [sequence](https://www.w3.org/TR/xpath-31/#id-sequence-expressions).
`to` makes a range, `!` (the [simple map](https://www.w3.org/TR/xpath-31/#id-map-operator))
evaluates its right side for every item, and `||`
[concatenates strings](https://www.w3.org/TR/xpath-31/#id-string-concat-expr):

```
$ xmq books.xmq :select3 '(1 to 10)[. mod 3 = 0]' :to-text
3 6 9
$ xmq books.xmq :select3 '//book[price > 9]/author ! upper-case(.)' :to-text
TOLKIEN HERBERT
$ xmq books.xmq :select3 '//book[1]/title || " (" || //book[1]/@year || ")"' :to-text
The Fellowship of the Ring (1954)
```

## 3. for, let, if, some and every

[for](https://www.w3.org/TR/xpath-31/#id-for-expressions),
[let](https://www.w3.org/TR/xpath-31/#id-let-expressions),
[if](https://www.w3.org/TR/xpath-31/#id-conditionals) and the
[quantifiers](https://www.w3.org/TR/xpath-31/#id-quantified-expressions):

```
$ xmq -i r :select3 'string-join(for $i in 1 to 3 return $i * $i, "+")' :to-text
1+4+9
$ xmq books.xmq :select3 'let $p := //price return max($p) - min($p)' :to-text
5.25
$ xmq books.xmq :select3 'if (some $b in //book satisfies $b/@year > 1960) then "modern" else "classic"' :to-text
modern
```

`order by` belongs to XQuery, not XPath: use `sort` (section 5).

## 4. Types

The atomic types are those of [XML Schema 1.1](https://www.w3.org/TR/xmlschema11-2/).
A [constructor function](https://www.w3.org/TR/xpath-functions-31/#constructor-functions)
or [cast](https://www.w3.org/TR/xpath-31/#id-cast) converts a value, and
[instance of](https://www.w3.org/TR/xpath-31/#id-instance-of) tests it:

```
$ xmq -i r :select3 'xs:integer("42") instance of xs:integer, xs:NMTOKENS(" a b  c ")' :to-text
true a b c
$ xmq -i r :select3 'xs:date("2024-02-28") + xs:dayTimeDuration("P2D")' :to-text
2024-03-01
```

Values in the document are untyped: `sum(//price)` adds them as `xs:double`, while
`sum(//price ! xs:decimal(.))` gives the exact 29.74. The
[dates, times and durations](https://www.w3.org/TR/xpath-functions-31/#dates-times) use
the local timezone, which you can set with the environment variable `TZ`.

## 5. Functions as values

[Inline functions](https://www.w3.org/TR/xpath-31/#id-inline-func),
[function references](https://www.w3.org/TR/xpath-31/#id-named-function-ref) like
`abs#1`, [partial application](https://www.w3.org/TR/xpath-31/#dt-partial-function-application)
with `?`, the [arrow operator](https://www.w3.org/TR/xpath-31/#id-arrow-operator) `=>`,
and the [higher order functions](https://www.w3.org/TR/xpath-functions-31/#higher-order-functions):

```
$ xmq -i r :select3 'let $f := function($x) { $x * 2 } return (1 to 3) ! $f(.)' :to-text
2 4 6
$ xmq -i r :select3 'for-each(1 to 3, math:pow(2, ?))' :to-text
2 4 8
$ xmq -i r :select3 'fold-left(1 to 5, 1, function($acc, $x) { $acc * $x })' :to-text
120
$ xmq books.xmq :select3 '//author => string-join(", ") => upper-case()' :to-text
TOLKIEN, HERBERT, ORWELL
$ xmq books.xmq :select3 'sort(//book, (), function($b) { xs:decimal($b/price) }) ! string(@id)' :to-text
b3 b2 b1
```

The last example uses `!`, not `/`, because `/` returns the nodes in document order.

## 6. Maps, arrays and json

[Maps](https://www.w3.org/TR/xpath-31/#id-maps), [arrays](https://www.w3.org/TR/xpath-31/#id-arrays)
and the [lookup operator](https://www.w3.org/TR/xpath-31/#id-lookup) `?`:

```
$ xmq -i r :select3 'map { "a": 1, "b": [2, 3] }?b?2' :to-text
3
```

A map or an array in the result becomes the same elements that xmq makes when it reads
json, so `to-json` prints json:

```
$ xmq books.xmq :select3 'map:merge(//book ! map { string(@id): string(title) })'
_ {
    b1 = 'The Fellowship of the Ring'
    b2 = Dune
    b3 = 'Nineteen Eighty-Four'
}
$ xmq books.xmq :select3 'array { //book/author/string() }' :to-json
["Tolkien","Herbert","Orwell"]
```

The [json functions](https://www.w3.org/TR/xpath-functions-31/#json) `parse-json`,
`json-doc`, `json-to-xml` and `xml-to-json` work, and so does
[serialize](https://www.w3.org/TR/xpath-functions-31/#func-serialize), with the methods
of [Serialization 3.1](https://www.w3.org/TR/xslt-xquery-serialization-31/):

```
$ xmq -i r :select3 'parse-json("{""x"": [1, 2, {""y"": true}]}")?x?3?y' :to-text
true
$ xmq -i r :select3 'serialize(map { "n": 1 }, map { "method": "json" })' :to-text
{"n":1}
```

## 7. Strings, regular expressions and formatting

The [string functions](https://www.w3.org/TR/xpath-functions-31/#string-functions), the
[regular expressions](https://www.w3.org/TR/xpath-functions-31/#regex-syntax) of
`matches`, `replace`, `tokenize` and `analyze-string`, and
[normalize-unicode](https://www.w3.org/TR/xpath-functions-31/#func-normalize-unicode):

```
$ xmq -i r :select3 'replace("Dune", "(\w)", "$1."), tokenize("a, b,c", ",\s*")' :to-text
D.u.n.e. a b c
```

The [number](https://www.w3.org/TR/xpath-functions-31/#formatting-numbers) and
[date](https://www.w3.org/TR/xpath-functions-31/#rules-for-datetime-formatting)
formatting functions support English only; other languages fall back to English:

```
$ xmq -i r :select3 'format-number(1234.5, "#,##0.00"), format-integer(1984, "I"), format-integer(42, "w")' :to-text
1,234.50 MCMLXXXIV forty-two
$ xmq -i r :select3 'format-date(xs:date("2024-12-07"), "[D1o] [MNn] [Y]")' :to-text
7th December 2024
```

## 8. Collations

Strings compare by code point by default. The functions that take a
[collation](https://www.w3.org/TR/xpath-functions-31/#collations) also accept
html-ascii-case-insensitive and the
[UCA collation](https://www.w3.org/TR/xpath-functions-31/#uca-collations), which is the
[Unicode Collation Algorithm](https://www.unicode.org/reports/tr10/) with its parameters:

```
$ xmq -i r :select3 'sort(("b", "A", "a", "B"))' :to-text
A B a b
$ xmq -i r :select3 'sort(("b", "A", "a", "B"), "http://www.w3.org/2013/collation/UCA")' :to-text
a A b B
$ xmq -i r :select3 'sort(("x10", "x9", "x100"), "http://www.w3.org/2013/collation/UCA?numeric=yes")' :to-text
x9 x10 x100
$ xmq -i r :select3 'contains("Café au lait", "CAFE", "http://www.w3.org/2013/collation/UCA?strength=primary")' :to-text
true
```

The global option `--default-collation` changes the default collation, which the functions
without a collation argument and the comparisons of strings use:

```
$ xmq --default-collation='http://www.w3.org/2013/collation/UCA?strength=primary' -i r :select3 '"Café" eq "cafe"' :to-text
true
```

There are no language tailorings yet: every `lang` sorts like the root collation.

## 9. Documents and external variables

[doc](https://www.w3.org/TR/xpath-functions-31/#func-doc), `collection`,
`unparsed-text`, `unparsed-text-lines` and `parse-xml` read local files. A relative path
is resolved against the current directory. Only the files in the directories of `--permit-reading-files=DIR:DIR`, and
below them, can be read. In the same way `environment-variable` needs `--permit-env-var=NAME,NAME`.

```
$ xmq --permit-reading-files=. -i r :select3 'unparsed-text-lines("books.xmq")[2]' :to-text
    book(id = b1 year = 1954) {
```

The parameters follow the expression, as for `transform`: `NAME:=EXPR` binds `$NAME` to
the value of an XPath expression, `NAME=VALUE` to a string and `NAME@=FILE` to the document
in the file (xml, xmq, json..., read like the input):

```
$ xmq books.xmq :select3 '//book[@year < $limit][author = $who]/title/string()' limit:=1960 who=Orwell :to-text
Nineteen Eighty-Four
```

## 10. Changing the document

`delete3`, `replace3` and `for-each3` are the XPath 3.1 versions of `delete`, `replace`
and `for-each`, with the same parameters as select3. `replace3` takes the expression and the
text as two arguments and sets every selected node:

```
$ xmq books.xmq :delete3 '//book[xs:decimal(price) < 10]' :select3 '//title/string()' :to-text
The Fellowship of the Ring
$ xmq books.xmq :replace3 '//book[@id = "b2"]/price' 11.00 :select3 'sum(//price ! xs:decimal(.))' :to-text
30.75
$ xmq books.xmq :for-each3 'sort(//book, (), function($b) { $b/@year })' --shell='echo ${title}'
Nineteen Eighty-Four
The Fellowship of the Ring
Dune
```

## 11. Errors and limitations

Errors carry the codes of the specifications:

```
$ xmq -i r :select3 '1 + "a"'
XPath error : XPTY0004 the operator + is not defined for xs:string
$ xmq -i r :select3 'xs:date("2024-02-30")'
XPath error : FORG0001 cannot cast xs:string "2024-02-30" to xs:date
```

select3 is checked against the W3C test suite [QT3](https://github.com/w3c/qt3tests)
(`make test_qt3`, with xmqj `make test_qt3_xmqj`) and against Saxon (`make test_saxon`).
`fn:transform` runs a stylesheet with the XSLT 3.0 engine, see [README_XSLT3.md](README_XSLT3.md).
select3 does not implement the namespace axis, `fn:load-xquery-module`,
a schema-aware type system, or the static typing feature. An `xs:decimal` has at most 38 digits. The known limitations are listed
in [TODO.md](TODO.md), and `xmq :help select3` gives a summary.

A C program evaluates the same expressions with `xmqSelect3`, see [C_API.md](C_API.md). A Java program uses `select3` of `Query`:

```java
for (Item price : query.select3("sort(//price ! xs:decimal(.))")) System.out.println(price.asDouble());
```
