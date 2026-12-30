#!/usr/bin/env python3
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the output files (*.out, see tests/xslt30/xslt30_suite.c) of the W3C XSLT 3.0 suite from the
# engines of xmq and xmqj, case by case. Every case is one of
#
#   SAME         the same lines: the result, the messages, the error with its code, position and text.
#   NOT_YET      the engine in Java does not have what the case needs, but the one in C has.
#   DIFF         anything else that differs.
#   ONLY_C       the case is only in the output of C.
#   ONLY_JAVA    the case is only in the output of Java.
#
# The cases that do not apply (skip) are not counted.
#
# Usage: compare_out.py C_DIR JAVA_DIR RESULTS
#
# RESULTS gets the class of every case and both outputs of those that are not SAME. The exit code is 1
# when there is a case that is not SAME or NOT_YET.
import collections
import glob
import os
import sys

c_dir, java_dir, results = sys.argv[1:4]


def read(directory):
    cases = collections.OrderedDict()
    for path in sorted(glob.glob(os.path.join(directory, '*.out'))):
        test_set = os.path.basename(path)[:-4]
        name, lines = None, []
        with open(path, encoding='utf-8', errors='surrogateescape', newline='\n') as f:
            for line in f:
                line = line.rstrip('\n')
                if line.startswith('case\t'):
                    name, lines = line[5:], []
                elif line == 'end':
                    if not any(l.startswith('skip\t') for l in lines):
                        cases[test_set + ' ' + name] = lines
                else:
                    lines.append(line)
    return cases


c, java = read(c_dir), read(java_dir)
if not c:
    print('ERR: there is no output in ' + c_dir)
    sys.exit(1)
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
        elif any(l.startswith('notimpl\t') and l not in a for l in b):
            kind = 'NOT_YET'
        else:
            kind = 'DIFF'
        count[kind] += 1
        out.write('%s %s\n' % (kind, case))
        if kind != 'SAME':
            out.write(''.join('    C    %s\n' % l for l in a or []) + ''.join('    Java %s\n' % l for l in b or []))
        if kind not in ('SAME', 'NOT_YET'):
            bad.append((kind, case, a, b))
for kind, case, a, b in bad[:10]:
    text = '%s: %s\n    C    %s\n    Java %s' % (kind, case, ' | '.join(a or [])[:300], ' | '.join(b or [])[:300])
    print(text.encode('utf-8', 'replace').decode('utf-8'))
print('XSLT 3.0 results: ' + ', '.join('%d %s' % (count[k], k) for k in ('SAME', 'NOT_YET', 'DIFF', 'ONLY_C', 'ONLY_JAVA')))
sys.exit(1 if bad else 0)
