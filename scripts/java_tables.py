# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Helpers for the scripts that generate the Unicode tables of XPath 3.1: write a table of
# numbers as a Java string literal, which XPath31Tables.decode in Java reads. A static
# array of numbers would be code that fills it, and a method has at most 64 kB of code.
#
# Each number is the difference to the number columns before it (the same column of the row
# before), zigzag coded (0, -1, 1, -2...) into digits of 5 bits, the lowest first, where the
# value 32 marks that more digits follow, each digit is a character of DIGITS.

import os

DIGITS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
JAVA_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                        'src', 'main', 'java', 'org', 'libxmq', 'imp', 'xml', 'xpath31')

def encode(numbers, columns):
    text = []
    for i, n in enumerate(numbers):
        d = n - (numbers[i - columns] if i >= columns else 0)
        z = d * 2 if d >= 0 else -d * 2 - 1
        while True:
            digit = z & 31
            z >>= 5
            text.append(DIGITS[digit | (32 if z else 0)])
            if not z:
                break
    return ''.join(text)

def table(name, numbers, columns=1, comment=None):
    """The lines of a static final int[] with the numbers, that are rows of columns."""
    text = encode(numbers, columns)
    # A constant of a class file has at most 65535 bytes, a longer table is several strings.
    parts = [text[i:i + 60000] for i in range(0, len(text), 60000)] or ['']
    lines = []
    if comment:
        lines.append('    /** %s */' % comment)
    lines.append('    private static final int[] %s = XPath31Tables.decode(%d, %d,' % (name, len(numbers), columns))
    for k, part in enumerate(parts):
        rows = [part[i:i + 100] for i in range(0, len(part), 100)] or ['']
        for r, row in enumerate(rows):
            end = ' +' if r + 1 < len(rows) else (',' if k + 1 < len(parts) else ');')
            lines.append('        "%s"%s' % (row, end))
    return lines

def write(path, lines):
    with open(path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')
