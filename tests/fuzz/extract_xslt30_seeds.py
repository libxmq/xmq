#!/usr/bin/env python3
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Write the seeds of the XSLT 3.0 fuzzer (make run_fuzz_clang_xslt30) into a directory: for every
# test case of the test sets of tests/xslt30/test_sets.txt in the W3C suite
# (3rdparty/fetch_and_build.sh xslt30tests) whose stylesheet is at most 4096 bytes, the stylesheet,
# then a NUL and its source document when it has one of at most 4096 bytes. Without a source the
# fuzzer calls xsl:initial-template. Modules, packages and other documents are not included.
#
# Usage: tests/fuzz/extract_xslt30_seeds.py OUTPUT_DIR [PREFIX]
#   PREFIX is written first in every seed, eg '\010' for the harness with all types.

import os
import sys
import xml.etree.ElementTree as ET

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
out = sys.argv[1]
prefix = sys.argv[2].encode('latin-1').decode('unicode_escape').encode('latin-1') if len(sys.argv) > 2 else b''
suite = os.path.join(root, '3rdparty', 'xslt30tests')
if not os.path.isfile(os.path.join(suite, 'catalog.xml')):
    print('No W3C XSLT 3.0 suite, run 3rdparty/fetch_and_build.sh xslt30tests')
    sys.exit(0)
os.makedirs(out, exist_ok=True)
MAX = 4096
ns = '{http://www.w3.org/2012/10/xslt-test-catalog}'


def read(path):
    try:
        with open(path, 'rb') as f:
            return f.read()
    except OSError:
        return None


def source_of(env, base):
    """The source document of the environment, None when it has none or it is too big."""
    if env is None:
        return None
    for s in env.findall(ns + 'source'):
        if s.get('role') != '.':
            continue
        content = s.find(ns + 'content')
        if content is not None and content.text:
            data = content.text.strip().encode('utf-8')
        elif s.get('file'):
            data = read(os.path.join(base, s.get('file')))
        else:
            return None
        return data if data is not None and len(data) <= MAX else None
    return None


files = {}
for ts in ET.parse(os.path.join(suite, 'catalog.xml')).getroot().iter(ns + 'test-set'):
    files[ts.get('name')] = ts.get('file')

seen = set()
n = 0
for name in open(os.path.join(root, 'tests', 'xslt30', 'test_sets.txt'), encoding='utf-8').read().split('\n'):
    if not name or name.startswith('#') or name not in files:
        continue
    path = os.path.join(suite, files[name])
    base = os.path.dirname(path)
    top = ET.parse(path).getroot()
    envs = {e.get('name'): e for e in top.findall(ns + 'environment') if e.get('name')}
    for tc in top.iter(ns + 'test-case'):
        test = tc.find(ns + 'test')
        style = test.find(ns + 'stylesheet') if test is not None else None
        if style is None or not style.get('file'):
            continue
        data = read(os.path.join(base, style.get('file')))
        if data is None or len(data) > MAX:
            continue
        env = tc.find(ns + 'environment')
        if env is not None and env.get('ref'):
            env = envs.get(env.get('ref'))
        source = source_of(env, base)
        seed = prefix + data + (b'\0' + source if source is not None else b'')
        if seed in seen:
            continue
        seen.add(seed)
        with open(os.path.join(out, 'xslt30_%05d' % n), 'wb') as f:
            f.write(seed)
        n += 1
print('Extracted %d xslt30 seeds into %s' % (n, out))
