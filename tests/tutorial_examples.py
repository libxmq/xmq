# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
"""Run the examples of a tutorial in markdown and compare the output with the text.

    python3 tests/tutorial_examples.py [--update] PROG FILE.md EMPTY_DIR

A code block after a paragraph with the name of a file, `books.xmq`:, is the content of the file.
The other blocks have commands, lines that start with $, and what they print. The commands run
in EMPTY_DIR with xmq being PROG. --update writes the output into FILE.md.
"""
import os
import re
import subprocess
import sys

args = sys.argv[1:]
update = args[0] == '--update'
prog, tutorial, directory = args[1:] if update else args

os.makedirs(directory + '/bin', exist_ok=True)
link = os.path.join(directory, 'bin', 'xmq')
with open(link, 'w', encoding='utf-8') as f:
    f.write('#!/bin/sh\nexec "%s" "$@"\n' % os.path.abspath(prog))
os.chmod(link, 0o755)
env = dict(os.environ, PATH=os.path.abspath(directory + '/bin') + os.pathsep + os.environ['PATH'], TZ='UTC')


def run(command):
    """What the command prints on stdout and stderr."""
    r = subprocess.run(['bash', '-c', command], cwd=directory, env=env, stdin=subprocess.DEVNULL,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
    out = r.stdout.decode('utf-8')
    return out if out == '' or out.endswith('\n') else out + '\n'


parts = re.split(r'(?m)^```\n(.*?)^```\n', open(tutorial, encoding='utf-8').read(), flags=re.S)
count = failed = 0
for i in range(1, len(parts), 2):
    if not parts[i].startswith('$ '):
        names = re.findall(r'`([\w.-]+\.\w+)`', parts[i - 1].strip().split('\n\n')[-1])
        if not names:
            sys.exit('%s: a block without commands and without the name of a file:\n%s' % (tutorial, parts[i]))
        with open(os.path.join(directory, names[0]), 'w', encoding='utf-8') as f:
            f.write(parts[i])
        continue
    text = ''
    for example in re.findall(r'(?m)^\$ .*\n(?:(?!\$ ).*\n)*', parts[i]):
        command, expected = example.split('\n', 1)
        got = run(command[2:])
        text += command + '\n' + got
        count += 1
        if got != expected and not update:
            failed += 1
            print('%s\n%s\nexpected:\n%sgot:\n%s' % (tutorial, command, expected, got))
    parts[i] = text
if update:
    with open(tutorial, 'w', encoding='utf-8') as f:
        f.write(''.join(p if i % 2 == 0 else '```\n' + p + '```\n' for i, p in enumerate(parts)))
print('%d examples, %d failed' % (count, failed))
sys.exit(failed > 0 or count == 0)
