<!-- libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) -->
<!-- Patterns and expressions for tests/test_xslt30_host.sh that the W3C stylesheets hardly have. It is not run. -->
<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform" xmlns:xs="http://www.w3.org/2001/XMLSchema"
                xmlns:fn="http://www.w3.org/2005/xpath-functions" xmlns:map="http://www.w3.org/2005/xpath-functions/map"
                xmlns:array="http://www.w3.org/2005/xpath-functions/array" xmlns:p="http://example.com/p" xml:base="sub/">
  <a b="c" xml:id="x"><b/><d xml:base="deep/">1</d><b/><d>2</d></a>
  <!-- The trees with and without a document node have the elements a and d and the attribute b. -->
  <xsl:template match="a except b"/>
  <xsl:template match="* except a"/>
  <xsl:template match="* except d"/>
  <xsl:template match="@* except @b"/>
  <xsl:template match="@* intersect @b"/>
  <xsl:template match="a intersect *"/>
  <xsl:template match="a intersect d"/>
  <xsl:template match="node() except /*"/>
  <xsl:template match="a except /a"/>
  <xsl:template match="d except /*/a/d"/>
  <xsl:template match="d intersect /*/a/d"/>
  <xsl:template match="d intersect //d"/>
  <xsl:template match="(a | d) except (b | a)"/>
  <xsl:template match="(a | b)/d"/>
  <xsl:template match="a/(b | d)"/>
  <xsl:template match="a/(b, d)"/>
  <xsl:template match="(a/d)[1]"/>
  <xsl:template match="(a/d)[. = '2']"/>
  <xsl:template match="(a//node())[last()]"/>
  <xsl:template match="a/d[1]"/>
  <xsl:template match="a/d[last()]"/>
  <xsl:template match="a/d[position() mod 2 = 0]"/>
  <xsl:template match="a/d[number(.)]"/>
  <xsl:template match="a[d][1]"/>
  <xsl:template match="a[count(d)]"/>
  <xsl:template match="d[../b]/text()"/>
  <xsl:template match="descendant::d"/>
  <xsl:template match="descendant::d[2]"/>
  <xsl:template match="descendant-or-self::d"/>
  <xsl:template match="self::a"/>
  <xsl:template match="a/self::*"/>
  <xsl:template match="a/descendant-or-self::*[1]"/>
  <xsl:template match="a/descendant::node()[2]"/>
  <xsl:template match="attribute::b"/>
  <xsl:template match="attribute(b) | element(a) | element(*, xs:untyped) | attribute(*, xs:untypedAtomic)"/>
  <xsl:template match="document-node() | document-node(element(a)) | document-node(element(*))"/>
  <xsl:template match="/ | /a | //a | /*/a"/>
  <xsl:template match="/ /a"/>
  <xsl:template match="text() | comment() | processing-instruction() | processing-instruction(x) | node() | namespace-node()"/>
  <xsl:template match="*:a | p:* | Q{}a | Q{}* | @*:b"/>
  <xsl:template match="."/>
  <xsl:template match=".[. instance of xs:integer]"/>
  <xsl:template match=".[. = 7][. gt 6]"/>
  <xsl:template match=".[1]"/>
  <xsl:template match=".[2]"/>
  <xsl:template match="(.)"/>
  <xsl:template match=".[. treat as xs:string = 'a']"/>
  <xsl:template match="$v0 | $v1 | $v2 | $v3 | $v4 | $v5 | $v6 | $v7 | $v8 | $v9"/>
  <xsl:template match="$v5/a"/>
  <xsl:template match="$v5//d[1]"/>
  <xsl:template match="$v5[1]"/>
  <xsl:template match="a/$v5"/>
  <xsl:template match="($v5)"/>
  <xsl:template match="$undeclared"/>
  <xsl:template match="key('k', 'v') | key('k', $v1)/d"/>
  <xsl:template match="key('k', $v5)[1] | key('k', 1)//d"/>
  <xsl:template match="key('k', 1, .)"/>
  <xsl:template match="key('k', 1, $v5)"/>
  <xsl:template match="key('k', concat('a', 'b'))"/>
  <xsl:template match="id('x') | id('x')/d | id('x')//d[1] | element-with-id('x')"/>
  <xsl:template match="root() | root()/a | root()//d"/>
  <xsl:template match="root(.)"/>
  <xsl:template match="doc('http://example.com/doc/a.xml')"/>
  <xsl:template match="current()"/>
  <xsl:template match="p:f()"/>
  <xsl:template match="a/key('k', 'v')"/>
  <xsl:template match="a/.."/>
  <xsl:template match="ancestor::a"/>
  <xsl:template match="a/."/>
  <xsl:template match="a | 1"/>
  <xsl:template match="a, b"/>
  <xsl:template match="a union (b intersect c)"/>
  <xsl:template match="a/b/ (c except d)[1]"/>
  <xsl:template match="a["/>
  <xsl:template match="a[some $x in d satisfies $x = '2']"/>
  <xsl:template match="a[every $x in d satisfies position() = 1]"/>
  <xsl:template match="d[function-lookup(xs:QName('fn:position'), 0)() = 1]"/>
  <xsl:template match="d[let $f := position#0 return $f() = 1]"/>
  <xsl:template match="d[p:f(1)]"/>
  <xsl:template match="d[p:f(.)]"/>
  <xsl:template match="d[error()]"/>
  <!-- Functions of the host as function items. -->
  <xsl:value-of select="p:a#1(1), p:b#1(1), p:c#1(1), p:d#1(1), p:e#1(1), p:f#1(1), p:g#1(1), p:h#1(1), p:i#1(1)"/>
  <xsl:value-of select="p:a#1"/>
  <xsl:value-of select="p:b(?, 2)(1)"/>
  <xsl:value-of select="p:b(?, 2)"/>
  <xsl:value-of select="p:c(1, ?, 3)('x')"/>
  <xsl:value-of select="for $n in ('a', 'b', 'c', 'd', 'e', 'f', 'g', 'h') return function-lookup(QName('http://example.com/p', $n), 1)('5')"/>
  <xsl:value-of select="for-each((1, 2), p:b#1)"/>
  <xsl:value-of select="fold-left((1, 2), 0, p:a#2)"/>
  <xsl:value-of select="function($x) { p:b($x), p:d($x) }(3)"/>
  <xsl:value-of select="let $y := 4 return function($x) { p:b($x, $y) }(3)"/>
  <xsl:value-of select="p:b#0 instance of function() as item()*, p:a#1 instance of function(xs:integer) as item()*, p:c#1 instance of function(item()) as xs:string?"/>
  <xsl:value-of select="map { 'f': p:b#1 }?f(2), [p:c#1](1)(2)"/>
  <xsl:value-of select="current#0(), current-group#0, key#2('a', 'b')"/>
  <xsl:value-of select="function-name(p:a#1), function-arity(p:a#1)"/>
  <xsl:value-of select="p:z(1, 2, 3, 4, 5, 6, 7), p:z(1, 2, 3, 4, 5, 6, 7, 8)"/>
  <xsl:value-of select="*/p:b(.)"/>
  <xsl:value-of select="$v0, $v1, $v2, $v3, $v4, $v5, $v6, $v7, $v8, $v9"/>
  <xsl:value-of select="function() { $v3 }()"/>
  <xsl:value-of select="error()"/>
  <xsl:value-of select="error(xs:QName('p:code'), 'a description', (1, 2, 3))"/>
  <xsl:value-of select="error(QName('http://example.com/p', 'code'), 'a description')"/>
  <xsl:value-of select="error((), 'only a description')"/>
  <xsl:value-of select="transform(map { })"/>
  <xsl:value-of select="transform(1)"/>
  <xsl:value-of select="base-uri(), */base-uri(), @*/base-uri()"/>
  <xsl:value-of select="//d/base-uri(), base-uri(), base-uri(@b)"/>
  <!-- Sort keys, key tables and types. -->
  <xsl:value-of select="3, 1.0, 1, xs:float(1), 1e0, 'x', xs:untypedAtomic('1'), xs:double('NaN'), xs:float('NaN')"/>
  <xsl:value-of select="xs:float(0.1), 0.1, 0.1e0, 0.10, xs:float(0.1)"/>
  <xsl:value-of select="'b', 'a', 'B', 'A', 'b', '', '10', '9'"/>
  <xsl:value-of select="xs:date('2020-01-02'), xs:date('2020-01-01'), xs:date('2020-01-01Z'), xs:date('2020-01-01+05:00')"/>
  <xsl:value-of select="xs:date('2020-01-02'), 1"/>
  <xsl:value-of select="true(), false(), true()"/>
  <xsl:value-of select="xs:QName('p:a'), xs:QName('p:b')"/>
  <xsl:value-of select="map { 'a': 1, 2: (3, 4), 1.5: [1, 2], xs:date('2020-01-01'): map { } }"/>
  <xsl:value-of select="[1, (2, 3), [4, [5]], ()]"/>
  <xsl:value-of select="[], map { }"/>
  <xsl:value-of select="0.5, 1.5, -0.5, -1.5, 2.5e0, 1e40, xs:double('INF'), 123456789012345678901234567890.5"/>
  <xsl:value-of select="1 to 20"/>
  <xsl:value-of select="//d, //b, @b, 1"/>
</xsl:stylesheet>
