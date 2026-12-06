#!/usr/bin/env python3
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the output of xp3_print (select3) and Xp31Saxon (Saxon-HE) for the same
# expressions and documents, see tests/test_saxon.sh. Every (document, expression) is
# classified:
#
#   SAME         the same items (types, values, node paths) or the same error code.
#   INTEGRAL     the same values, but where select3 has an xs:decimal with an integer
#                value (eg 4 div 2) Saxon has an xs:integer, or where select3 has an
#                xs:dateTime with a timezone Saxon has an xs:dateTimeStamp. F&O allows a
#                function to return a value of a type derived from its declared type, Saxon
#                does that, select3 gives the declared type. Not a failure.
#   NOTIMPL      select3 does not implement the expression yet.
#   DIFF         both give a result, but they differ.
#   REJECT       one side gives an error, the other a result.
#   ERROR_CODE   both give an error, with different codes.
#   PARSE        a side cannot parse the document, not compared. select3 reads only
#                UTF-8 (UTF-16, iso-8859-5, EBCDIC test files fail), Saxon rejects
#                documents that are not namespace well formed, which libxml2 recovers.
#
# The classes DIFF, REJECT and ERROR_CODE fail the comparison unless the case is listed in
# the known differences file, lines "document | expression" where the document can be *
# for all documents, grouped by a # comment with the reason. A case listed with its
# document that is SAME also fails, then remove its line (a * line may match SAME cases).
#
# Usage: compare.py C_OUTPUT SAXON_OUTPUT KNOWN_DIFFERENCES RESULTS

import sys

def read(path):
    blocks = {}
    parse_failed = set()
    order = []
    doc = None
    expr = None
    with open(path, encoding='utf-8') as f:
        for line in f:
            line = line.rstrip('\n')
            if line.startswith('### '):
                doc = line[4:]
                failed = doc.endswith(' PARSE')
                if failed:
                    doc = doc[:-6]
                # The documents of the select3 tests are in the output directory.
                i = doc.rfind('/select3/select3_')
                if i >= 0:
                    doc = doc[i+1:]
                if failed:
                    parse_failed.add(doc)
                expr = None
                continue
            if line.startswith('== '):
                expr = line[3:]
                blocks[(doc, expr)] = []
                order.append((doc, expr))
                continue
            blocks[(doc, expr)].append(line)
    return blocks, parse_failed, order

def read_known(path):
    known = set()
    try:
        with open(path, encoding='utf-8') as f:
            for line in f:
                line = line.rstrip('\n')
                if not line or line.startswith('#'):
                    continue
                doc, _, expr = line.partition(' | ')
                known.add((doc, expr))
    except FileNotFoundError:
        pass
    return known

def is_error(lines):
    return len(lines) == 1 and lines[0].startswith('ERROR ')

def integral(a, b):
    if a.startswith('xs:dateTime ') and b.startswith('xs:dateTimeStamp '):
        return a[12:] == b[17:]
    return a.startswith('xs:decimal ') and b.startswith('xs:integer ') and a[11:] == b[11:]

def classify(c, s):
    if len(c) == 1 and c[0].startswith('NOTIMPL '):
        return 'NOTIMPL'
    if c == s:
        return 'SAME'
    if len(c) == len(s) and all(a == b or integral(a, b) for a, b in zip(c, s)):
        return 'INTEGRAL'
    if is_error(c) and is_error(s):
        return 'ERROR_CODE'
    if is_error(c) or is_error(s):
        return 'REJECT'
    return 'DIFF'

def main():
    c_blocks, c_parse, order = read(sys.argv[1])
    s_blocks, s_parse, _ = read(sys.argv[2])
    known = read_known(sys.argv[3])
    counts = {}
    unexpected = 0
    with open(sys.argv[4], 'w', encoding='utf-8') as out:
        for doc in list(c_parse | s_parse):
            side = 'both' if doc in c_parse and doc in s_parse else ('select3' if doc in c_parse else 'saxon')
            out.write('PARSE %s (%s)\n' % (doc, side))
            counts['PARSE'] = counts.get('PARSE', 0) + 1
        for key in order:
            doc, expr = key
            if doc in c_parse or doc in s_parse:
                continue
            c = c_blocks[key]
            s = s_blocks.get(key, ['MISSING'])
            cls = classify(c, s)
            counts[cls] = counts.get(cls, 0) + 1
            listed = key in known or ('*', expr) in known
            out.write('%s %s | %s\n' % (cls, doc, expr))
            if cls in ('DIFF', 'REJECT', 'ERROR_CODE'):
                out.write('    select3: %s\n    saxon:   %s\n' % (' / '.join(c)[:400], ' / '.join(s)[:400]))
                if not listed:
                    unexpected += 1
                    if unexpected <= 20:
                        print('UNEXPECTED: %s %s | %s' % (cls, doc, expr))
                        print('    select3: %s' % ' / '.join(c)[:300])
                        print('    saxon:   %s' % ' / '.join(s)[:300])
            elif key in known and cls == 'SAME':
                unexpected += 1
                print('UNEXPECTED: %s | %s is listed as a known difference but is SAME, remove it' % (doc, expr))
    summary = ', '.join('%d %s' % (counts[k], k) for k in sorted(counts))
    print('Saxon comparison: %s, %d unexpected' % (summary, unexpected))
    return 1 if unexpected else 0

sys.exit(main())
