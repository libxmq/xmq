#!/usr/bin/env python3
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Run the cases of tests/test_ixml_glr.sh with xmq and xmqj, and classify every case:
#
#   SAME                the same output and exit code.
#   SAME_FAILED         both reject the input, at the same position or with the same error code,
#                       or both refuse the grammar. The texts of the messages may differ.
#   SAME_BUT_AMBIGUOUS  both mark the result as ambiguous, with another tree. Only when the grammar
#                       has no cost and no priority, so that nothing tells which tree to choose. What
#                       a =* in such a grammar gives is only compared when nothing else is ambiguous.
#   SAME_OTHER_ORDER    the same alternatives, written in another order. Only the order of the
#                       alternatives of the same rule position (xmq:position), different ways to split
#                       the input, may differ.
#   POSITION            both reject the input, but at another position. Reported, not a failure.
#   REFUSED             xmqj refuses a grammar that xmq uses.
#   REJECT              only one of them accepts the input.
#   KNOWN_DIFF          a difference listed in KNOWN with its reason, not a failure.
#   DIFF                anything else.
#   TIMEOUT             one of them did not finish in time.
#
# Usage: tests/compare_ixml_glr.py XMQ XMQJ OUTPUT_DIR JOBS TIMEOUT

import os
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ElementTree
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed

BAD = ('REFUSED', 'REJECT', 'DIFF', 'TIMEOUT')
ORDER = ('SAME', 'SAME_FAILED', 'SAME_BUT_AMBIGUOUS', 'SAME_OTHER_ORDER', 'POSITION', 'KNOWN_DIFF') + BAD

# The cases that are known to differ, and why. See doc/TODO.md.
KNOWN = {
    'correct_unicode-version-diagnostic': 'java has the character categories of an older Unicode version',
}

xmq, xmqj, out_dir, jobs, timeout = sys.argv[1:]
jobs = int(jobs) or os.cpu_count()
timeout = float(timeout)


def run(prog, kind, case):
    """Run a case, save its output, and return (exit code, stdout, stderr, seconds)."""
    name, grammar, inp, args = case
    start = time.time()
    try:
        p = subprocess.run([prog, '--ixml=' + grammar] + args.split() + [inp, ':to-xml'],
                           stdin=subprocess.DEVNULL, capture_output=True, timeout=timeout)
        rc, out, err = p.returncode, p.stdout, p.stderr
    except subprocess.TimeoutExpired:
        rc, out, err = None, b'', b'timeout'
    seconds = time.time() - start
    with open(f'{out_dir}/{name}.{kind}.xml', 'wb') as f:
        f.write(out)
    with open(f'{out_dir}/{name}.{kind}.err', 'wb') as f:
        f.write(err)
    return rc, out, err, seconds


def state(out):
    """The words of ixml:state on the root element."""
    m = re.search(rb'<[^?!][^>]*?ixml:state="([^"]*)"', out[:10000])
    return m.group(1).decode().split() if m else []


def failure(out):
    """What must agree for a rejected input: the error code of a dynamic error, else the position."""
    code = re.search(rb'<info>(dynamic error[^:<]*)', out)
    if code:
        return code.group(1)
    line = re.search(rb'<line>([^<]*)</line>', out)
    column = re.search(rb'<column>([^<]*)</column>', out)
    return (line and line.group(1), column and column.group(1))


def has_choice(grammar):
    """True if the grammar has a cost or a priority, they decide which tree to give."""
    p = subprocess.run([xmq, 'library/core/ixmlnotcost.ixml', grammar, ':select',
                        'count(//@cost|//@prio)', ':to-text'], capture_output=True)
    # A grammar that cannot be read here counts as having one, then a difference is reported.
    return p.returncode != 0 or p.stdout.strip() != b'0'


XMQ = '{https://libxmq.org/ns}'


def in_order(out):
    """The result with the alternatives next to each other that have the same name and position sorted."""
    def show(e):
        children = [(c.tag + ' ' + c.get(XMQ + 'position', ''), show(c) + repr(c.tail or '')) for c in e]
        if e.get(XMQ + 'ambiguous') is not None:
            start = 0
            for i in range(1, len(children) + 1):
                if i == len(children) or children[i][0] != children[start][0]:
                    children[start:i] = sorted(children[start:i])
                    start = i
        return f'<{e.tag} {sorted(e.attrib.items())}>{(e.text or "")!r}' + ''.join(c[1] for c in children) + '</>'
    try:
        return show(ElementTree.fromstring(out))
    except (ElementTree.ParseError, RecursionError):
        return out


def classify(case, c, j):
    """The class of a case and a note, from the results of xmq and xmqj."""
    if c[0] is None or j[0] is None:
        return 'TIMEOUT', 'xmq' if c[0] is None else 'xmqj'
    if c[0] == j[0] and c[1] == j[1]:
        return ('SAME' if c[0] == 0 else 'SAME_FAILED'), ''
    # Without any output the grammar was refused.
    if not c[1] and not j[1] and c[0] != 0 and j[0] != 0:
        return 'SAME_FAILED', ''
    if not j[1]:
        return 'REFUSED', first_line(j[2])
    if not c[1]:
        return 'DIFF', 'xmq refuses the grammar: ' + first_line(c[2])
    c_failed, j_failed = 'failed' in state(c[1]), 'failed' in state(j[1])
    if c_failed != j_failed:
        return 'REJECT', 'by ' + ('xmq' if c_failed else 'xmqj')
    if c[0] != j[0]:
        return 'DIFF', f'exit code {c[0]} and {j[0]}'
    if c_failed:
        if failure(c[1]) == failure(j[1]):
            return 'SAME_FAILED', ''
        if isinstance(failure(c[1]), bytes) or isinstance(failure(j[1]), bytes):
            return 'DIFF', f'error {failure(c[1])} and {failure(j[1])}'
        return 'POSITION', f'{failure(c[1])} and {failure(j[1])}'
    c_ambiguous, j_ambiguous = 'ambiguous' in state(c[1]), 'ambiguous' in state(j[1])
    if c_ambiguous != j_ambiguous:
        return 'DIFF', 'only ' + ('xmq' if c_ambiguous else 'xmqj') + ' says ambiguous'
    if c_ambiguous and '--ixml-all-parses' not in case[3] and not has_choice(case[1]):
        return 'SAME_BUT_AMBIGUOUS', ''
    if c_ambiguous and in_order(c[1]) == in_order(j[1]):
        return 'SAME_OTHER_ORDER', ''
    return 'DIFF', 'other tree'


def first_line(err):
    return err.decode(errors='replace').strip().split('\n')[0][:150]


def one(case):
    c = run(xmq, 'c', case)
    j = run(xmqj, 'j', case)
    cls, note = classify(case, c, j)
    if cls == 'DIFF' and case[0] in KNOWN:
        cls, note = 'KNOWN_DIFF', KNOWN[case[0]]
    return case[0], cls, note, c[3], j[3]


def main():
    with open(out_dir + '/cases.txt') as f:
        cases = [line.rstrip('\n').split('\t') for line in f]
    terminal = sys.stdout.isatty()
    results = []
    bad = 0
    with ThreadPoolExecutor(jobs) as pool:
        for done in as_completed([pool.submit(one, case) for case in cases]):
            results.append(done.result())
            bad += results[-1][1] in BAD
            if terminal:
                print(f'\r{len(results)}/{len(cases)} [{bad} bad]', end='', flush=True)
    if terminal:
        print()
    results.sort()
    with open(out_dir + '/results.txt', 'w') as f:
        for name, cls, note, c_time, j_time in results:
            f.write(f'{cls}\t{name}\t{c_time:.2f}\t{j_time:.2f}\t{note}\n')
    for name, cls, note, _, _ in results:
        if cls in BAD or cls == 'POSITION':
            print(f'{cls} {name}' + (f' ({note})' if note else ''))
    counts = Counter(r[1] for r in results)
    print('#tests=%d ' % len(results) + ' '.join(f'{c}={counts[c]}' for c in ORDER if counts[c]))
    print(f'The results are in {out_dir}/results.txt')
    sys.exit(1 if bad else 0)


main()
