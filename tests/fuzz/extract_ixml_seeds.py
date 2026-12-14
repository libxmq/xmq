#!/usr/bin/env python3
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Write the ixml seeds of the fuzzer (tests/fuzz/fuzz_xmq.c) into a directory, one per file.
#
#   grammar  an ixml grammar (content type \005 of the harness, make run_fuzz_clang_ixml)
#   parse    an ixml grammar, a NUL and a content to parse with it (\006, make
#            run_fuzz_clang_ixmlparse)
#
# The grammars and contents come from the START and INPUT sections of tests/ixml_*.test, from
# the grammars of library/*/ with the .inp files of their test directories and, when the ixml
# community suite is there (3rdparty/fetch_and_build.sh ixml), from its tests, also the
# invalid grammars of its error tests. Seeds larger than 8192 bytes are skipped. With a
# PREFIX (eg \005) every seed starts with it, for the harness that selects the content type
# with the first byte (make extract_fuzz_clang_seeds).
#
# Usage: tests/fuzz/extract_ixml_seeds.py grammar|parse OUTPUT_DIR [PREFIX]

import glob
import hashlib
import os
import re
import sys

MAX_SIZE = 8192

kind = sys.argv[1]
out = sys.argv[2]
prefix = sys.argv[3].encode('latin-1').decode('unicode_escape').encode('latin-1') if len(sys.argv) > 3 else b''
if kind not in ('grammar', 'parse'):
    print("Usage: tests/fuzz/extract_ixml_seeds.py grammar|parse OUTPUT_DIR [PREFIX]")
    sys.exit(1)

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.makedirs(out, exist_ok=True)

seen = set()
count = 0

def write(name, data):
    """Write the seed unless it is too large or already written."""
    global count
    data = prefix + data
    if len(data) > MAX_SIZE:
        return
    digest = hashlib.sha1(data).hexdigest()
    if digest in seen:
        return
    seen.add(digest)
    name = re.sub(r'[^A-Za-z0-9_.-]', '_', name)
    with open(os.path.join(out, name + '_' + digest[:8]), 'wb') as f:
        f.write(data)
    count += 1

def seed(name, grammar, content):
    if kind == 'grammar':
        write(name, grammar)
    elif content is not None and b'\0' not in grammar:
        write(name, grammar + b'\0' + content)

def read(path):
    with open(path, 'rb') as f:
        return f.read()

# The test files: the grammar is the START section, the content the INPUT section.
SECTION = re.compile(rb'^[A-Z]+$')
for t in sorted(glob.glob(os.path.join(root, 'tests', 'ixml_*.test'))):
    sections = {}
    current = None
    for line in read(t).split(b'\n'):
        if SECTION.match(line):
            current = line
            sections[current] = []
        elif current is not None:
            sections[current].append(line)
    if b'START' not in sections:
        continue
    grammar = b'\n'.join(sections[b'START'])
    content = b'\n'.join(sections[b'INPUT']) if b'INPUT' in sections else None
    seed('test_' + os.path.basename(t)[:-5], grammar, content)

# The library grammars with the inputs of their tests, library/cat/name.ixml and
# library/cat/test-name/*.inp.
for g in sorted(glob.glob(os.path.join(root, 'library', '*', '*.ixml'))):
    if re.search(r'_v\d+[a-z]?\.ixml$', g):
        continue
    name = os.path.basename(g)[:-5]
    grammar = read(g)
    inputs = sorted(glob.glob(os.path.join(os.path.dirname(g), 'test-' + name, '*.inp')))
    if kind == 'grammar' or not inputs:
        seed('library_' + name, grammar, None)
    for i in inputs:
        seed('library_' + name + '_' + os.path.basename(i)[:-4], grammar, read(i))

# The ixml community suite, a grammar dir/name.ixml with the content dir/name.inp.
suite = os.path.join(root, '3rdparty', 'ixml', 'tests')
for g in sorted(glob.glob(os.path.join(suite, '**', '*.ixml'), recursive=True)):
    name = 'suite_' + os.path.relpath(g, suite)[:-5]
    inp = g[:-5] + '.inp'
    seed(name, read(g), read(inp) if os.path.isfile(inp) else None)

print(f"Extracted {count} ixml {kind} seeds into {out}")
