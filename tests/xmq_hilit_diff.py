#!/usr/bin/env python3
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the tokens of library/lang/xmq-hilit.ixml with the colors of xmq :render-html,
# character by character, see tests/test_xmq_hilit.sh.
#
# For every file, the text that :render-html --nostyle prints (the document printed as xmq)
# is parsed with the grammar. The class of every character that is not whitespace must be
# the same: xmqEN is tag, xmqEK key, xmqEKV and xmqQ value, xmqAK attr, xmqAKV attrvalue,
# xmqC comment, xmqE and xmqCP entity, xmqNS ns, xmqNSD nsdecl, xmqXSL nsxsl. A character
# without a class must have none (punct counts as none), xmqUW matches any token.
# Prints one line per file: SAME, DIFF (with the first difference), REJECT (the grammar
# rejects the text), TEXTDIFF (the text of the parse is not the text) or NORENDER.
#
# Usage: tests/xmq_hilit_diff.py XMQ GRAMMAR OUTDIR FILE...
import sys, subprocess, html.parser, os, xml.etree.ElementTree as ET

XMQ, GRAMMAR, OUT = sys.argv[1:4]
CLASS = {'xmqEN': 'tag', 'xmqEK': 'key', 'xmqEKV': 'value', 'xmqQ': 'value', 'xmqAK': 'attr',
         'xmqAKV': 'attrvalue', 'xmqC': 'comment', 'xmqE': 'entity', 'xmqCP': 'entity',
         'xmqNS': 'ns', 'xmqNSD': 'nsdecl', 'xmqXSL': 'nsxsl', 'xmqUW': '*'}

class Render(html.parser.HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.text = []; self.cls = []; self.stack = []; self.inpre = False
    def handle_starttag(self, tag, attrs):
        if tag == 'pre': self.inpre = True
        elif self.inpre: self.stack.append(tag)
    def handle_endtag(self, tag):
        if tag == 'pre': self.inpre = False
        elif self.inpre and self.stack: self.stack.pop()
    def handle_data(self, d):
        if not self.inpre: return
        c = None
        for t in reversed(self.stack):
            # html.parser lower cases the tag names.
            for k, v in CLASS.items():
                if k.lower() == t: c = v; break
            if c: break
        for ch in d:
            self.text.append(ch); self.cls.append(c)

def tokens(e, inherited, text, cls):
    name = e.tag.split('}')[-1]
    mine = inherited
    if inherited is None and name not in ('xmq',):
        mine = 'error' if name == 'error' else name
    if mine == 'punct': mine = None
    if e.text:
        for ch in e.text: text.append(ch); cls.append(mine)
    for c in e:
        tokens(c, mine, text, cls)
        if c.tail:
            for ch in c.tail: text.append(ch); cls.append(mine)

counts = {}
for f in sys.argv[4:]:
    base = os.path.join(OUT, f.replace('/', '_'))
    r = subprocess.run([XMQ, f, ':render-html', '--nostyle'], capture_output=True, timeout=60)
    if r.returncode != 0:
        kind = 'NORENDER'; counts[kind] = counts.get(kind, 0) + 1; print(kind, f); continue
    p = Render(); p.feed(r.stdout.decode('utf-8')); p.close()
    src = ''.join(p.text)
    with open(base + '.src', 'w') as o: o.write(src)
    h = subprocess.run([XMQ, GRAMMAR, base + '.src', ':to-xml'], capture_output=True, timeout=120)
    try:
        root = ET.fromstring(h.stdout)
    except Exception:
        root = None
    if h.returncode != 0 or root is None or root.tag.endswith('ixml') and 'failed' in str(root.attrib):
        kind = 'REJECT'; counts[kind] = counts.get(kind, 0) + 1; print(kind, f); continue
    text = []; cls = []
    tokens(root, None, text, cls)
    if ''.join(text) != src:
        kind = 'TEXTDIFF'; counts[kind] = counts.get(kind, 0) + 1; print(kind, f); continue
    diffs = [(i, a, b) for i, (a, b) in enumerate(zip(p.cls, cls))
             if not src[i].isspace() and a != '*' and a != b]
    if diffs:
        kind = 'DIFF'
        i, a, b = diffs[0]
        line = src.count('\n', 0, i) + 1
        print(kind, f, f'{len(diffs)} chars, first line {line}: render {a} hilit {b}:',
              repr(src.split('\n')[line - 1][:100]))
    else:
        kind = 'SAME'
    counts[kind] = counts.get(kind, 0) + 1
print('TOTAL', ' '.join(f'{k}={v}' for k, v in sorted(counts.items())))
