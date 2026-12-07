#!/usr/bin/env python3
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Write the seeds of the select3 fuzzer (make run_fuzz_clang_select3) into a directory, one
# XPath 3.1 expression per file: the expressions of tests/select3_*.test and, when the QT3
# suite is there (3rdparty/fetch_and_build.sh qt3tests), the tests of the test sets of
# tests/qt3/test_sets.txt that are at most 2000 bytes. The fuzzer evaluates them on the fixed
# document of tests/fuzz/fuzz_xmq.c.
#
# Usage: tests/fuzz/extract_select3_seeds.py OUTPUT_DIR

import glob
import os
import sys
import xml.etree.ElementTree as ET

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
out = sys.argv[1]
os.makedirs(out, exist_ok=True)

exprs = []
for t in sorted(glob.glob(os.path.join(root, 'tests', 'select3_*.test'))):
    lines = open(t, encoding='utf-8').read().split('\n')
    start = lines.index('END') + 1 if 'END' in lines else 0
    for line in lines[start:]:
        if line and not line.startswith('#') and not line.startswith('=> '):
            exprs.append(line)

qt3 = os.path.join(root, '3rdparty', 'qt3tests')
if os.path.isfile(os.path.join(qt3, 'catalog.xml')):
    ns = '{http://www.w3.org/2010/09/qt-fots-catalog}'
    files = {}
    for ts in ET.parse(os.path.join(qt3, 'catalog.xml')).getroot().iter(ns + 'test-set'):
        files[ts.get('name')] = ts.get('file')
    for name in open(os.path.join(root, 'tests', 'qt3', 'test_sets.txt'), encoding='utf-8').read().split('\n'):
        if not name or name.startswith('#') or name not in files:
            continue
        for tc in ET.parse(os.path.join(qt3, files[name])).getroot().iter(ns + 'test-case'):
            test = tc.find(ns + 'test')
            if test is not None and test.text and len(test.text.encode('utf-8')) <= 2000:
                exprs.append(test.text.strip())

seen = set()
n = 0
for e in exprs:
    if e in seen:
        continue
    seen.add(e)
    with open(os.path.join(out, 'select3_%05d' % n), 'w', encoding='utf-8') as f:
        f.write(e)
    n += 1
print('Extracted %d select3 seeds into %s' % (n, out))
