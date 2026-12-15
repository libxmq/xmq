#!/usr/bin/env python3
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Compare the result of an external ixml engine (XMQ_IXML_ENGINE, eg markup-blitz) with the
# expected result of xmq's own engine, by meaning instead of exact text:
#
#   - A successful parse must give the same tree.
#   - An ambiguous parse must be ambiguous (ixml:state contains ambiguous) for both. If xmq
#     lists the alternatives (xmq:ambiguous), the tree of the engine must be one of them.
#   - A failed parse (ixml:state="failed") must fail for both. The engines report the failure
#     in their own words, but where xmq gives the line and column of the failure, the engine
#     must report the same position ("at line N, column M"), and where xmq gives a dynamic
#     error (eg D02), the engine must report the same error code (ixml:error-code, or in
#     the text of an engine that reports the error as text, eg coffeepot).
#     XMQ_IXML_ENGINE_COMPARE_POSITION=no skips the position, for an engine that counts
#     it differently.
#
# Usage: tests/compare_ixml_engine.py <xmq binary> <expected file> <actual file>
# The files are xmq, xml or json, anything xmq reads. Exits 0 if they are equivalent,
# otherwise 1 with the reason on stdout.

import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

IXML_NS = '{http://invisiblexml.org/NS}'
XMQ_NS = '{https://libxmq.org/ns}'


def load(xmq, path):
    # The exit code is not checked, xmq exits with 1 for a document of a failed ixml parse.
    out = subprocess.run([xmq, '--trim=none', path, ':to-xml'], capture_output=True)
    if not out.stdout.strip():
        return None
    try:
        return ET.fromstring(out.stdout)
    except ET.ParseError:
        return None


def state(e):
    return e.get(IXML_NS + 'state', '')


def canonical(e):
    """The element with its attributes (without the ixml ones) and its content, as a tuple."""
    attrs = tuple(sorted((k, v) for k, v in e.attrib.items() if not k.startswith(IXML_NS)))
    children = tuple(canonical(c) for c in e)
    tails = tuple((c.tail or '') for c in e)
    return (e.tag, attrs, e.text or '', children, tails)


def joined(parts):
    """Parts (text or tuples of elements) with the adjacent texts merged."""
    out = []
    for p in parts:
        if isinstance(p, str) and out and isinstance(out[-1], str):
            out[-1] += p
        elif p != '':
            out.append(p)
    return out


def trees(e):
    """All the trees of e, each a list of parts that replaces e: choose one xmq:alternative for
    every xmq:ambiguous and let the content of an xmq:hidden element take its place."""
    if e.get(XMQ_NS + 'ambiguous') is not None:
        contents = [t for c in e for t in trees(c)]
    else:
        contents = [[e.text or '']]
        for c in e:
            contents = [a + b + [c.tail or ''] for a in contents for b in trees(c)]
    if e.get(XMQ_NS + 'hidden') is not None:
        return contents
    attrs = tuple(sorted((k, v) for k, v in e.attrib.items() if not k.startswith((IXML_NS, XMQ_NS))))
    return [[(e.tag, attrs, tuple(joined(c)))] for c in contents]


def failure_position(e):
    """The line and column of a failure, from xmq's line/column elements or from the
    message of another engine: ... at line N, column M."""
    line = e.find('line')
    column = e.find('column')
    if line is not None and column is not None:
        return (line.text.strip(), column.text.strip())
    text = ''.join(e.itertext())
    m = re.search(r'at line (\d+), column (\d+)', text)
    if m:
        return (m.group(1), m.group(2))
    return None


def error_code(e):
    code = e.get(IXML_NS + 'error-code')
    if code:
        return code
    m = re.search(r'\b(D\d\d)\b', ''.join(e.itertext()))
    return m.group(1) if m else None


def compare(expected, actual, actual_text):
    if expected is None:
        return 'cannot read the expected result'
    if actual is None or ('failed' in state(expected) and 'failed' not in state(actual)):
        # An engine can report a dynamic error as text, eg coffeepot: Unknown error: D02: w
        exp_code = error_code(expected) if 'failed' in state(expected) else None
        if exp_code and re.search(r'\b' + exp_code + r'\b', actual_text):
            return None
    if actual is None:
        return 'the engine gave no result (did it crash?)'

    if 'failed' in state(expected):
        if 'failed' not in state(actual):
            return 'xmq fails but the engine does not'
        exp_code = error_code(expected)
        if exp_code and exp_code != error_code(actual):
            return f'xmq fails with {exp_code} but the engine with {error_code(actual)}'
        exp_pos = failure_position(expected)
        act_pos = failure_position(actual)
        compare_position = os.environ.get('XMQ_IXML_ENGINE_COMPARE_POSITION', 'yes') != 'no'
        if compare_position and exp_code is None and exp_pos and act_pos and exp_pos != act_pos:
            return f'xmq fails at line {exp_pos[0]} column {exp_pos[1]} but the engine at line {act_pos[0]} column {act_pos[1]}'
        return None
    if 'failed' in state(actual):
        return 'the engine fails but xmq does not'

    if 'ambiguous' in state(expected):
        if 'ambiguous' not in state(actual):
            return 'xmq is ambiguous but the engine is not'
        if any(x.get(XMQ_NS + 'ambiguous') is not None for x in expected.iter()):
            if trees(actual)[0] not in trees(expected):
                return 'the tree of the engine is not one of the ambiguous trees of xmq'
        return None
    if 'ambiguous' in state(actual):
        return 'the engine is ambiguous but xmq is not'

    if canonical(expected) != canonical(actual):
        return 'the trees differ'
    return None


def main():
    if len(sys.argv) != 4:
        print('Usage: tests/compare_ixml_engine.py <xmq binary> <expected file> <actual file>')
        sys.exit(2)
    xmq, exp_path, act_path = sys.argv[1:]
    try:
        actual_text = open(act_path, encoding='utf-8', errors='replace').read()
    except OSError:
        actual_text = ''
    reason = compare(load(xmq, exp_path), load(xmq, act_path), actual_text)
    if reason:
        print(reason)
        sys.exit(1)
    sys.exit(0)


if __name__ == '__main__':
    main()
