#!/usr/bin/env python3
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the details files of the QT3 runners in C and Java (tests/qt3/qt3_runner.c) case by case.
# Every case is one of
#
#   SAME         the same line: the types and values of the items, the error code with its message
#                and position, or the syntax tree.
#   NOT_YET      not implemented in Java, at least not as in C.
#   DIFF         anything else that differs.
#   ONLY_C       the case is only in the file of C.
#   ONLY_JAVA    the case is only in the file of Java.
#
# Usage: compare_details.py TITLE C_DETAILS JAVA_DETAILS RESULTS
#
# RESULTS gets the class of every case and both lines of those that are not SAME. The exit code is 1
# when there is a case that is not SAME or NOT_YET.
import collections
import sys

title, c_file, java_file, results = sys.argv[1:5]


def read(name):
    cases = collections.OrderedDict()
    with open(name, encoding='utf-8', errors='surrogateescape', newline='\n') as f:
        for line in f:
            test_set, case, rest = line.rstrip('\n').split(' ', 2)
            cases[test_set + ' ' + case] = rest
    return cases


c, java = read(c_file), read(java_file)
count = collections.Counter()
bad = []
with open(results, 'w', encoding='utf-8', errors='surrogateescape') as out:
    for case in list(c) + [k for k in java if k not in c]:
        a, b = c.get(case), java.get(case)
        if a is None:
            kind = 'ONLY_JAVA'
        elif b is None:
            kind = 'ONLY_C'
        elif a == b:
            kind = 'SAME'
        elif b.startswith('N '):
            kind = 'NOT_YET'
        else:
            kind = 'DIFF'
        count[kind] += 1
        out.write('%s %s\n' % (kind, case))
        if kind != 'SAME':
            out.write('    C    %s\n    Java %s\n' % (a, b))
        if kind not in ('SAME', 'NOT_YET'):
            bad.append((kind, case, a, b))
for kind, case, a, b in bad[:10]:
    text = '%s: %s %s\n    C    %s\n    Java %s' % (title, kind, case, (a or '')[:300], (b or '')[:300])
    print(text.encode('utf-8', 'replace').decode('utf-8'))
print('%s: %s' % (title, ', '.join('%d %s' % (count[k], k) for k in ('SAME', 'NOT_YET', 'DIFF', 'ONLY_C', 'ONLY_JAVA'))))
sys.exit(1 if bad else 0)
