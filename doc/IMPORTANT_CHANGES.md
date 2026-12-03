# Important changes

Changes that are important to know about, eg a performance problem or a change of
behaviour, in particular in code forked from libxml2 and libxslt. Each has a number IC-n,
the newest last, and is at most three lines.

## IC-1 2026-11-25 The xml parser namespace lookup is no longer quadratic in the depth

The forked xml parser walked all ancestors to find a prefix (9.5 s for 50000 levels). C and
Java now visit only the open elements that declare namespaces, with the same result (0.015 s).

## IC-2 2026-11-25 Freeing and moving the nodes of a dom is no longer recursive

Freeing a dom and setting the document of moved nodes recursed and overflowed the stack on
deep trees. Both walks are iterative now in C and Java (`test_deep_dom`).

## IC-3 2026-11-26 A forced input type that does not match the content is an error with a message

`xmq --xmq FILE` on xml or json content failed silently; C now prints `xmq: FILE: expected
xmq source`. Java ported the content detection, so the forced type selects the parser.

## IC-4 2026-12-02 The namespace href of libxml2 is called uri

The forked dom and the Java api call the namespace uri `uri`, not `href`. Functions that
look a declaration up by uri keep the libxml2 name: upstream `ns->href` is `ns->uri` here.

## IC-5 2026-12-02 libxmq for javascript is a small library for editors, without a DOM

D23: the package parses xmq into an opaque `XMQDoc` and prints, renders, tokenizes and
converts it to json, with output byte for byte that of C. The DOM api was removed.

## IC-6 2026-12-03 libxmq for javascript parses embedded xml again

Embedded xml is parsed like C, with the ported xml parser (no entity expansion), its xml
declaration and encoding, and the NOBLANKS heuristic. Namespace declarations are marked.

## IC-7 2026-12-03 Embedded xml keeps the comments and pis before its root element

D24: C, Java and javascript keep the comments and processing instructions before the root
element of embedded xml; the xml declaration and the doctype are still dropped.

## IC-8 2026-12-03 A token and a color for embedded xml

D25: an embedded xml fragment is the token `embedded_xml` with the new color `XML`
(index 13, so `FG` and `BG` are now 14 and 15), in C, Java and javascript.
