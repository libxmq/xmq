# XSLT 3.0 in xmq: a tutorial

`xmq file :transform stylesheet` transforms a document with an xslt stylesheet. The version of the
stylesheet decides how: 1.0 and 1.1 run as in libxslt, 2.0 and later run with
[XSLT 3.0](https://www.w3.org/TR/xslt-30/) and [XPath 3.1](README_XPATH3.md). Every example gives the
same output with `xmqj`, the Java version of xmq.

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
    book(id = b4 year = 1945) {
        title  = 'Animal Farm'
        author = Orwell
        price  = 5.75
    }
}
```

The input can be anything that xmq reads (xml, html, json, yaml...).

## 1. A first stylesheet

A stylesheet can be written as xslt, which is xml, or as xslq, which is the same in xmq. This is
`titles.xslq`:

```
xsl:stylesheet(version     = 3.0
               xmlns:xsl   = http://www.w3.org/1999/XSL/Transform
               expand-text = yes)
{
    xsl:param(name   = heading
              select = "'Books'")
    xsl:template(match = /)
    {
        ul(title = '{$heading}') {
            xsl:for-each(select = '//book')
            {
                xsl:sort(select = 'xs:integer(@year)'
                         xmlns:xs = http://www.w3.org/2001/XMLSchema)
                li = '{title} ({@year})'
            }
        }
    }
}
```

With `expand-text = yes` the expressions in `{ }` are evaluated in texts too, not only in attributes
([text value templates](https://www.w3.org/TR/xslt-30/#text-value-templates)). In xmq a value that begins with `//`, or has a space or parentheses, must be quoted:

```
$ xmq books.xmq :transform titles.xslq
ul(title = Books)
{
    li = 'Animal Farm (1945)'
    li = 'Nineteen Eighty-Four (1949)'
    li = 'The Fellowship of the Ring (1954)'
    li = 'Dune (1965)'
}
```

The result is a document, so every output command works after it. The parameters follow the stylesheet:
`NAME=VALUE` is a string and `NAME:=VALUE` is an XPath expression:

```
$ xmq books.xmq :transform titles.xslq heading='My books' :to-xml
<ul title="My books"><li>Animal Farm (1945)</li><li>Nineteen Eighty-Four (1949)</li><li>The Fellowship of the Ring (1954)</li><li>Dune (1965)</li></ul>
$ xmq books.xmq :transform titles.xslq heading:='count(1 to 3)' :select3 '/ul/@title/string()' :to-text
3
```

xmq converts between the two forms, `xmq titles.xslq :to-xml` prints the xslt and `xmq titles.xslt` the xslq.

## 2. Changing a document

A [mode](https://www.w3.org/TR/xslt-30/#modes) says what happens with the nodes that no template matches.
With `shallow-copy` everything is copied, and the templates are the changes. This is `cheaper.xslq`:

```
xsl:stylesheet(version     = 3.0
               xmlns:xsl   = http://www.w3.org/1999/XSL/Transform
               expand-text = yes)
{
    xsl:mode(on-no-match = shallow-copy)
    // The price is lowered,
    xsl:template(match = 'price[. > 8]')
    {
        price = "{format-number(. * 0.9, '0.00')}"
    }
    // and these are removed.
    xsl:template(match = "@id | book[author = 'Orwell']")
}
```

```
$ xmq books.xmq :transform cheaper.xslq
library {
    book(year = 1954)
    {
        title  = 'The Fellowship of the Ring'
        author = Tolkien
        price  = 11.25
    }
    book(year = 1965)
    {
        title  = Dune
        author = Herbert
        price  = 8.99
    }
}
```

The other values are `text-only-copy` (the default), `deep-copy`, `shallow-skip`, `deep-skip` and `fail`.

## 3. Groups

[xsl:for-each-group](https://www.w3.org/TR/xslt-30/#grouping) groups by a value (`group-by`), a run of
equal values (`group-adjacent`), or where a group starts or ends (`group-starting-with`,
`group-ending-with`). This is `authors.xslq`:

```
xsl:stylesheet(version     = 3.0
               xmlns:xsl   = http://www.w3.org/1999/XSL/Transform
               expand-text = yes)
{
    xsl:template(match = /library)
    {
        authors {
            xsl:for-each-group(select   = book
                               group-by = author)
            {
                xsl:sort(select = 'current-grouping-key()')
                author(name = '{current-grouping-key()}'
                       books = '{count(current-group())}') {
                    xsl:value-of(select    = 'current-group()/title'
                                 separator = '; ')
                }
            }
        }
    }
}
```

```
$ xmq books.xmq :transform authors.xslq
authors {
    author(name  = Herbert
           books = 1) = Dune
    author(name  = Orwell
           books = 2) = 'Nineteen Eighty-Four; Animal Farm'
    author(name  = Tolkien
           books = 1) = 'The Fellowship of the Ring'
}
```

## 4. Functions and types

[xsl:function](https://www.w3.org/TR/xslt-30/#stylesheet-functions) makes a function that XPath expressions
can call. The attribute `as` gives a type to a parameter, a variable or a result, and a value of another
type is an error. This is `century.xslq`:

```
xsl:stylesheet(version                 = 3.0
               xmlns:xsl               = http://www.w3.org/1999/XSL/Transform
               xmlns:xs                = http://www.w3.org/2001/XMLSchema
               xmlns:f                 = urn:my-functions
               exclude-result-prefixes = '#all'
               expand-text             = yes)
{
    xsl:function(name = f:decade
                 as   = xs:string)
    {
        xsl:param(name = year
                  as   = xs:integer)
        xsl:sequence(select = "($year idiv 10) || '0s'")
    }
    xsl:template(match = /)
    {
        decades = "{sort(distinct-values(//book/f:decade(xs:integer(@year))))}"
    }
}
```

```
$ xmq books.xmq :transform century.xslq
decades = '1940s 1950s 1960s'
```

## 5. Maps, arrays and json

The result can be a [map](https://www.w3.org/TR/xslt-30/#map) or an array instead of a tree, which
`xsl:output(method = json)` writes as json. The result of `:transform` is then a text, for `:to-text`. This
is `prices.xslq`:

```
xsl:stylesheet(version   = 3.0
               xmlns:xsl = http://www.w3.org/1999/XSL/Transform
               xmlns:xs  = http://www.w3.org/2001/XMLSchema)
{
    xsl:output(method = json)
    xsl:template(match = /)
    {
        xsl:map {
            xsl:for-each(select = '//book')
            {
                xsl:map-entry(key    = 'string(@id)'
                              select = "map { 'title': string(title), 'price': xs:decimal(price) }")
            }
        }
    }
}
```

```
$ xmq books.xmq :transform prices.xslq :to-text
{"b1":{"title":"The Fellowship of the Ring","price":12.5},"b2":{"title":"Dune","price":9.99},"b3":{"title":"Nineteen Eighty-Four","price":7.25},"b4":{"title":"Animal Farm","price":5.75}}
```

To transform json, let xmq read it as elements, or read it as maps with
[json-doc](https://www.w3.org/TR/xpath-functions-31/#func-json-doc) or `parse-json`.

## 6. Loops with a state

[xsl:iterate](https://www.w3.org/TR/xslt-30/#iterate) gives the parameters new values for the next item, and can stop
with `xsl:break`. This is `budget.xslq`, which buys books until the money is gone:

```
xsl:stylesheet(version                 = 3.0
               xmlns:xsl               = http://www.w3.org/1999/XSL/Transform
               xmlns:xs                = http://www.w3.org/2001/XMLSchema
               exclude-result-prefixes = xs
               expand-text             = yes)
{
    xsl:param(name   = money
              select = 25
              as     = xs:decimal)
    xsl:template(match = /)
    {
        buy {
            xsl:iterate(select = '//book')
            {
                xsl:param(name   = left
                          select = $money
                          as     = xs:decimal)
                xsl:on-completion {
                    left = '{$left}'
                }
                xsl:choose {
                    xsl:when(test = 'price > $left')
                    {
                        xsl:break {
                            left = '{$left}'
                        }
                    }
                    xsl:otherwise {
                        book = '{title}'
                        xsl:next-iteration {
                            xsl:with-param(name   = left
                                           select = '$left - xs:decimal(price)')
                        }
                    }
                }
            }
        }
    }
}
```

```
$ xmq books.xmq :transform budget.xslq
buy {
    book = 'The Fellowship of the Ring'
    book = Dune
    left = 2.51
}
$ xmq books.xmq :transform budget.xslq money:=100 :select3 '//left/string()' :to-text
64.51
```

An [accumulator](https://www.w3.org/TR/xslt-30/#accumulators) is a value that is computed along the whole
document, and every node can ask for it. This is `numbers.xslq`:

```
xsl:stylesheet(version     = 3.0
               xmlns:xsl   = http://www.w3.org/1999/XSL/Transform
               expand-text = yes)
{
    xsl:accumulator(name          = total
                    initial-value = 0)
    {
        xsl:accumulator-rule(match  = price
                             select = '$value + number(.)')
    }
    xsl:mode(use-accumulators = total)
    xsl:template(match = /)
    {
        sums {
            xsl:for-each(select = '//book')
            {
                sum(id = '{@id}') = "{format-number(accumulator-after('total'), '0.00')}"
            }
        }
    }
}
```

```
$ xmq books.xmq :transform numbers.xslq
sums {
    sum(id = b1) = 12.50
    sum(id = b2) = 22.49
    sum(id = b3) = 29.74
    sum(id = b4) = 35.49
}
```

## 7. Text that is not marked up

[xsl:analyze-string](https://www.w3.org/TR/xslt-30/#analyze-string) splits a text with a regular expression, and
`unparsed-text-lines` reads a text file. A stylesheet can only read files in the directories of
`--permit-reading-files=DIR:DIR`, and include and import those in its own directory. This is `log.txt`:

```
2024-12-07 ERROR disk full
2024-12-07 INFO all is well
2024-12-08 ERROR no paper
```

and `log.xslq`. A stylesheet can start without a document, with the template `xsl:initial-template`, but `:transform` always has
one, so the input here is only an empty element:

```
xsl:stylesheet(version     = 3.0
               xmlns:xsl   = http://www.w3.org/1999/XSL/Transform
               expand-text = yes)
{
    xsl:param(name = file)
    xsl:template(match = /)
    {
        errors {
            xsl:for-each(select = 'unparsed-text-lines($file)')
            {
                xsl:analyze-string(select = .
                                   regex  = '^(\S+) ERROR (.*)$')
                {
                    xsl:matching-substring {
                        error(date = '{regex-group(1)}') = '{regex-group(2)}'
                    }
                }
            }
        }
    }
}
```

```
$ xmq --permit-reading-files=. -i r :transform log.xslq file=log.txt
errors {
    error(date = 2024-12-07) = 'disk full'
    error(date = 2024-12-08) = 'no paper'
}
```

A relative uri is resolved against the stylesheet, here they are in the same directory. In `regex` a `{` must be written
`{{`, since the attribute is a value template.

## 8. Several results

[xsl:result-document](https://www.w3.org/TR/xslt-30/#result-documents) writes a file. They are written below
`--output-dir`, or below the current directory when it is permitted with `--permit-writing-files=.`, and only when the whole transform succeeds. This is `split.xslq`:

```
xsl:stylesheet(version     = 3.0
               xmlns:xsl   = http://www.w3.org/1999/XSL/Transform
               expand-text = yes)
{
    xsl:template(match = /)
    {
        index {
            xsl:for-each(select = '//book')
            {
                file = '{@id}.txt'
                xsl:result-document(href   = '{@id}.txt'
                                    method = text)
                {
                    '{title} by {author}'
                }
            }
        }
    }
}
```

```
$ xmq books.xmq :transform split.xslq --output-dir=out
index {
    file = b1.txt
    file = b2.txt
    file = b3.txt
    file = b4.txt
}
$ cat out/b2.txt
Dune by Herbert
```

## 9. Errors and messages

[xsl:try](https://www.w3.org/TR/xslt-30/#try-catch) catches a dynamic error, and
[xsl:message](https://www.w3.org/TR/xslt-30/#messages) prints on stderr, with `terminate = yes` it also stops. This is
`check.xslq`:

```
xsl:stylesheet(version                 = 3.0
               xmlns:xsl               = http://www.w3.org/1999/XSL/Transform
               xmlns:xs                = http://www.w3.org/2001/XMLSchema
               xmlns:err               = http://www.w3.org/2005/xqt-errors
               exclude-result-prefixes = '#all'
               expand-text             = yes)
{
    xsl:template(match = /)
    {
        dates {
            xsl:for-each(select = "'2024-02-29', '2023-02-29'")
            {
                xsl:try {
                    date = "{format-date(xs:date(.), '[D] [MNn] [Y]')}"
                    xsl:catch(errors = err:FORG0001)
                    {
                        xsl:message = '{$err:description}'
                        bad = '{.}'
                    }
                }
            }
        }
    }
}
```

```
$ xmq -i r :transform check.xslq
cannot cast xs:string "2023-02-29" to xs:date
dates {
    date = '29 February 2024'
    bad  = 2023-02-29
}
```

An error that is not caught is printed with its code, and the exit code is 1. This is `wrong.xslq`:

```
xsl:stylesheet(version   = 3.0
               xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:template(match = /)
    {
        xsl:value-of(select = "1 + 'a'")
    }
}
```

```
$ xmq -i r :transform wrong.xslq 2>&1 | sed 's|file:.*/||'
wrong.xslq:6: error XPTY0004: the operator + is not defined for xs:string
```

## 10. Packages

A stylesheet can be split with `xsl:include` and `xsl:import`, or into
[packages](https://www.w3.org/TR/xslt-30/#packages), which have a name and a version, and say what others can use. This is
`money.xslq`:

```
xsl:package(version         = 3.0
            name            = urn:money
            package-version = 1.2
            xmlns:xsl       = http://www.w3.org/1999/XSL/Transform
            xmlns:m         = urn:money)
{
    xsl:variable(name       = m:currency
                 select     = "'EUR'"
                 visibility = public)
    xsl:function(name       = m:show
                 visibility = public)
    {
        xsl:param(name = amount)
        xsl:sequence(select = "format-number($amount, '0.00') || ' ' || $m:currency")
    }
}
```

and `shop.xslq` uses it, and changes the currency:

```
xsl:stylesheet(version                 = 3.0
               xmlns:xsl               = http://www.w3.org/1999/XSL/Transform
               xmlns:m                 = urn:money
               exclude-result-prefixes = m
               expand-text             = yes)
{
    xsl:use-package(name            = urn:money
                    package-version = 1.*)
    {
        xsl:override {
            xsl:variable(name       = m:currency
                         select     = "'SEK'"
                         visibility = public)
        }
    }
    xsl:template(match = /)
    {
        total = '{m:show(sum(//price))}'
    }
}
```

xmq finds a package by its name among those given with `--package`, a file or a directory:

```
$ xmq books.xmq :transform --package=money.xslq shop.xslq
total = '35.49 SEK'
```

The stylesheet, the packages and the documents of `doc()` can also be documents that were parsed before, see `--as=NAME`
in `xmq :help parse`.

## 11. Expressions and stylesheets as data

[xsl:evaluate](https://www.w3.org/TR/xslt-30/#dynamic-xpath) evaluates an XPath expression that is computed. This is `query.xslq`:

```
xsl:stylesheet(version   = 3.0
               xmlns:xsl = http://www.w3.org/1999/XSL/Transform)
{
    xsl:param(name = query)
    xsl:template(match = /)
    {
        answer {
            xsl:evaluate(xpath        = $query
                         context-item = .)
        }
    }
}
```

```
$ xmq books.xmq :transform query.xslq query='//book[price < 6]/title'
answer {
    title = 'Animal Farm'
}
```

[fn:transform](https://www.w3.org/TR/xpath-functions-31/#func-transform) runs a stylesheet from an expression, also in
`:select3`. The result is a map, where `output` is the principal result:

```
$ xmq --permit-reading-files=. books.xmq :select3 'transform(map { "stylesheet-location": "titles.xslq", "source-node": / })?output//li[1]'
li = 'Animal Farm (1945)'
```

## 12. Limitations

The engine is checked against the [W3C test suite](https://github.com/w3c/xslt30-test) (`make test_xslt30`, with xmqj
`make test_xslt30_xmqj`).

- It is not schema-aware. `streamable = yes` is accepted, but the document is always read into memory.
- There is no 1.0 compatibility mode in a 3.0 stylesheet.
- Templates and functions can be nested 2500 levels deep. A last `xsl:call-template` is a loop without a limit.
- Numbers and dates are written in English, and there are no language tailorings of the collations.
- `NAME@=FILE` does not work with a 3.0 stylesheet yet, use `NAME:="doc('FILE')"` for an xml file.

The known limitations are listed in [TODO.md](TODO.md), and `xmq :help transform` gives a summary.
