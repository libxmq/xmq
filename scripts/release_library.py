#!/usr/bin/env python3
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Release the library: make the versioned copies of the grammars and stylesheets, write the
# library index, index.xmq, used by xmq :list-library, :describe-library, :check-library and
# :refresh-library, and put the released files in build/library for the upload.
#
# A grammar is developed in place, eg library/lang/c.ixml, and ixml:lang/c uses it at once
# (build/xmq sets XMQ_LIBRARY). Nothing is released until make release_library, which
# releases every grammar and stylesheet, or make release_library NAME=lang/c, which releases
# only lang/c.ixml and lang/c.xslq and keeps the other entries of the index as they were.
# Only the files known to git are released (when the library is in a git work tree), so
# untracked work in library/ is never released.
#
# The first comment of an ixml grammar or xslq stylesheet has its version, a major number
# and a minor letter (a=1 b=2 ... z=26), eg v2c is version 2.3.0. There is no patch number,
# a patch must be compatible and does not need a new version.
#
#   { v2c Create a table/tr/td from a csv file (comma separated values). }
#   // v1a Render a table/tr/td document as a web page.
#
# data/csv.ixml with version 2c is copied to data/csv_v2c.ixml (this version, never changed
# again) and data/csv_v2.ixml (the latest 2.x). Then ixml:data/csv is always the latest,
# ixml:data/csv_v2 the latest compatible with 2 and ixml:data/csv_v2c exactly 2c. The copies
# are kept in the library forever. A grammar that has changed without a new version is an
# error, since its copy for the version is already published. Changes in comments (and in
# whitespace outside of quotes) are not changes, they are copied to the version copies.
#
# The index lists every file (also the copies and other xml/xmq files) with its size,
# sha256 and modification time (UTC) and for the versioned ones the version and the first
# comment, without the version, as description and its first line as summary:
#
#   library(created = 2026-11-19T10:08:55Z)
#   {
#       file(path        = data/csv.ixml
#            size        = 293
#            sha256      = 9a2b...
#            mtime       = 2026-10-20T10:08:55Z
#            version     = 2c
#            summary     = 'Create a table/tr/td from a csv file (comma separated values).'
#            description = 'Create a table/tr/td from a csv file (comma separated values).')
#       ...
#   }
#
# build/library holds exactly the released files, with the modification times of the index:
# a grammar developed after its release is there in its released version (its latest
# versioned copy). Publish that directory on https://libxmq.org/library/ and keep the
# modification times of the files (eg rsync -t), xmq compares them with the time of the
# local files to decide which is newer.
#
# Usage: scripts/release_library.py [--name=NAME] [--out=DIR] [--all-files] [library_dir]
# The default library is library, the index is written to library/index.xmq and the
# released files to build/library (--out). --all-files releases every file in the directory,
# also those that git does not know (eg a copy of the library in the tests). --export releases
# nothing, it only writes the files of the current index and the index to --out, eg to upload
# the released library again or to test against it.

import datetime
import filecmp
import hashlib
import os
import re
import shutil
import subprocess
import sys
import textwrap

VERSIONED = ('.ixml', '.xslq')
INDEXED = ('.ixml', '.xslq', '.xml', '.xmq')
VERSION = re.compile(r'(?<![\w.])v([0-9]+)([a-z])(?![\w.])')
COPY = re.compile(r'^(.*)_v([0-9]+)([a-z]?)$')


def first_comment(text, ext):
    """The first comment of an ixml grammar { ... } or xslq stylesheet // ... or /* ... */,
    or None if the file does not start with a comment."""
    s = text.lstrip()
    if ext == '.ixml':
        if not s.startswith('{'):
            return None
        depth = 0
        for i, c in enumerate(s):
            if c == '{':
                depth += 1
            elif c == '}':
                depth -= 1
                if depth == 0:
                    return s[1:i]
        return None
    if s.startswith('/*'):
        end = s.find('*/')
        return s[2:end] if end > 0 else None
    if s.startswith('//'):
        lines = []
        for line in s.split('\n'):
            line = line.strip()
            if not line.startswith('//'):
                break
            line = line[2:]
            lines.append(line[1:] if line.startswith(' ') else line)
        return '\n'.join(lines)
    return None


def version_and_description(file, ext):
    """The version (major, letter) and the description from the first comment, or None."""
    with open(file, encoding='utf-8') as f:
        comment = first_comment(f.read(), ext)
    if comment is None:
        return None
    m = VERSION.search(comment)
    if not m:
        return None
    comment = comment[:m.start()] + comment[m.end():].lstrip(' ')
    lines = comment.split('\n')
    first = lines[0].strip()
    rest = textwrap.dedent('\n'.join(lines[1:])).split('\n')
    lines = [first] + [line.rstrip() for line in rest]
    description = '\n'.join(lines).strip('\n')
    # A first line that was empty, eg {\n   v1a Text...
    description = textwrap.dedent(description).strip()
    return (int(m.group(1)), m.group(2)), description


def publishable(path):
    """True for a file of the library that is installed and published."""
    parts = path.split('/')
    if any(d.startswith('test-') or d == 'c-tests' for d in parts[:-1]):
        return False
    return path.endswith(INDEXED) and path != 'index.xmq'


def all_files(library):
    """Every publishable file in the library directory."""
    found = []
    for root, dirs, files in os.walk(library):
        for name in files:
            path = os.path.relpath(os.path.join(root, name), library).replace(os.sep, '/')
            if publishable(path):
                found.append(path)
    return sorted(found)


def git_files(library):
    """The publishable files that git knows, or None if the library is not in a git work tree."""
    r = subprocess.run(['git', '-C', library, 'ls-files', '-z', '--', '.'], capture_output=True)
    if r.returncode != 0:
        return None
    return sorted(p for p in r.stdout.decode('utf-8').split('\0') if p and publishable(p))


def library_files(library, everything):
    """The files to release: the files known to git, or every file when the library is not in a
    git work tree (or everything is set), and the versioned copies of those files (new copies are
    not in git yet)."""
    files = None if everything else git_files(library)
    if files is None:
        return all_files(library)
    known = set(files)
    for p in all_files(library):
        c = split_copy(p)
        if c and c[0] in known:
            known.add(p)
    return sorted(known)


SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))


def find_xmq():
    """The xmq used to normalize grammars and stylesheets: $XMQ, the built xmq or xmq in PATH."""
    if os.environ.get('XMQ'):
        return os.environ['XMQ']
    built = os.path.join(SCRIPT_DIR, '..', 'build', 'default', 'release', 'xmq')
    if os.access(built, os.X_OK):
        return built
    return shutil.which('xmq')


def normalized(library, file, ext):
    """The grammar or stylesheet without comments, pretty printed by xmq, or None if it could
    not be normalized. An ixml grammar is parsed with core/ixmlnotcost.ixml (the ixml grammar
    with the xmq extensions, which keeps the comments as comment elements)."""
    xmq = find_xmq()
    if not xmq:
        return None
    if ext == '.ixml':
        grammar = os.path.join(library, 'core', 'ixmlnotcost.ixml')
        if not os.path.exists(grammar):
            grammar = os.path.join(SCRIPT_DIR, '..', 'library', 'core', 'ixmlnotcost.ixml')
        cmd = [xmq, grammar, file, ':delete', '//comment', ':to-xmq']
    else:
        cmd = [xmq, file, ':delete', '//comment()', ':to-xmq']
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0 or 'ixml:state' in r.stdout:
        return None
    return r.stdout


def same_except_comments(library, a, b, ext):
    """True if the grammars or stylesheets a and b only differ in comments and whitespace."""
    na = normalized(library, a, ext)
    return na is not None and na == normalized(library, b, ext)


def split_copy(path):
    """For data/csv_v2c.ixml (data/csv.ixml, 2, 'c'), for data/csv_v2.ixml
    (data/csv.ixml, 2, ''), else None."""
    stem, ext = os.path.splitext(path)
    m = COPY.match(stem)
    if ext not in VERSIONED or not m:
        return None
    return m.group(1) + ext, int(m.group(2)), m.group(3)


def make_copies(library, paths, releases, errors):
    """Copy every grammar/stylesheet to release to its exact and major version names."""
    copies = {}
    for p in paths:
        c = split_copy(p)
        if c and c[2]:
            copies.setdefault(c[0], []).append((c[1], c[2]))
    for p in releases:
        stem, ext = os.path.splitext(p)
        if ext not in VERSIONED or split_copy(p):
            continue
        file = os.path.join(library, p)
        vd = version_and_description(file, ext)
        if vd is None:
            print(f'Warning: {p} has no version (eg v1a) in its first comment, no versioned copies',
                  file=sys.stderr)
            continue
        (major, letter), _ = vd
        name = f'{major}{letter}'
        newer = [f'{M}{L}' for M, L in copies.get(p, []) if (M, L) > (major, letter)]
        if newer:
            errors.append(f'{p} has version {name}, but {", ".join(sorted(newer))} '
                          f'is already in the library, the version must increase')
            continue
        exact = os.path.join(library, f'{stem}_v{name}{ext}')
        if os.path.exists(exact):
            if not filecmp.cmp(file, exact, shallow=False):
                if not same_except_comments(library, file, exact, ext):
                    nxt = chr(ord(letter) + 1) if letter < 'z' else 'z'
                    errors.append(f'{p} differs from {stem}_v{name}{ext} but has the same version {name}, '
                                  f'a published version only changes in its comments, give it a new version '
                                  f'(eg v{major}{nxt} or v{major + 1}a)')
                    continue
                # Only the comments changed, update the copy.
                shutil.copy2(file, exact)
                print(f'Updated {library}/{stem}_v{name}{ext} (comments)')
        else:
            shutil.copy2(file, exact)
            print(f'Added {library}/{stem}_v{name}{ext}')
        latest = os.path.join(library, f'{stem}_v{major}{ext}')
        if not os.path.exists(latest) or not filecmp.cmp(file, latest, shallow=False):
            shutil.copy2(file, latest)
            print(f'Updated {library}/{stem}_v{major}{ext}')


def quote(value, column):
    """value as an xmq attribute value that starts at column."""
    if re.match(r'^[A-Za-z0-9_.:+-][A-Za-z0-9_.:/+-]*$', value) and '//' not in value and '/*' not in value:
        return value
    if "'" not in value:
        q = "'"
    elif '"' not in value:
        q = '"'
    else:
        q = "'''"
        while q in value:
            q += "'"
        if value.startswith("'") or value.endswith("'"):
            raise ValueError(f'Cannot quote {value!r}')
    indent = ' ' * (column + len(q))
    lines = value.split('\n')
    return q + '\n'.join([lines[0]] + [indent + line if line else '' for line in lines[1:]]) + q


def utc(t):
    return datetime.datetime.fromtimestamp(t, datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')


def sha256(file):
    h = hashlib.sha256()
    with open(file, 'rb') as f:
        for block in iter(lambda: f.read(65536), b''):
            h.update(block)
    return h.hexdigest()


def old_entries(index):
    """The entries of an index.xmq, by path: (the text of the entry, sha256, mtime)."""
    if not os.path.exists(index):
        return {}
    with open(index, encoding='utf-8') as f:
        text = f.read()
    entries = {}
    starts = [m.start() for m in re.finditer(r'^    file\(', text, re.M)]
    for i, start in enumerate(starts):
        stop = starts[i + 1] if i + 1 < len(starts) else text.rindex('\n}')
        entry = text[start:stop].rstrip('\n')
        path = re.search(r'path *= ([^\s)]+)', entry).group(1)
        sha = re.search(r'sha256 *= ([0-9a-f]+)', entry).group(1)
        mtime = re.search(r'mtime *= ([0-9T:Z-]+)', entry).group(1)
        entries[path] = (entry, sha, mtime)
    return entries


def new_entry(library, p):
    """The index entry of the file p as it is in the library: (text, sha256, mtime)."""
    prefix = '    file('
    keys = ['path', 'size', 'sha256', 'mtime', 'version', 'summary', 'description']
    width = max(len(k) for k in keys)
    file = os.path.join(library, p)
    sha = sha256(file)
    mtime = utc(os.path.getmtime(file))
    attrs = [('path', p), ('size', str(os.path.getsize(file))), ('sha256', sha), ('mtime', mtime)]
    ext = os.path.splitext(p)[1]
    vd = version_and_description(file, ext) if ext in VERSIONED else None
    if vd:
        (major, letter), description = vd
        attrs.append(('version', f'{major}{letter}'))
        if description:
            attrs.append(('summary', description.split('\n')[0].strip()))
            attrs.append(('description', description))
    lines = []
    for i, (k, v) in enumerate(attrs):
        start = prefix if i == 0 else ' ' * len(prefix)
        lines.append(f'{start}{k.ljust(width)} = {quote(v, len(prefix) + width + 3)}')
    return '\n'.join(lines) + ')', sha, mtime


def released_source(library, files, p, sha):
    """The file in the library with the released content of p (its sha256 is in the index): p
    itself, or for a grammar developed after its release the versioned copy of that release."""
    if sha256(os.path.join(library, p)) == sha:
        return p
    for c in files:
        s = split_copy(c)
        if s and s[0] == p and sha256(os.path.join(library, c)) == sha:
            return c
    return None


def write_released(library, files, entries, index_text, out, errors):
    """Write the released files, with the modification times of the index, and the index to out."""
    tmp = out + '.tmp'
    shutil.rmtree(tmp, ignore_errors=True)
    for p, (_, sha, mtime) in entries:
        src = released_source(library, files, p, sha)
        if src is None:
            errors.append(f'{p} has changed since it was released and its released version is not in '
                          f'the library, release it (make release_library NAME={os.path.splitext(p)[0]})')
            continue
        dst = os.path.join(tmp, p)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(os.path.join(library, src), dst)
        t = datetime.datetime.strptime(mtime, '%Y-%m-%dT%H:%M:%SZ').replace(tzinfo=datetime.timezone.utc).timestamp()
        os.utime(dst, (t, t))
    if errors:
        shutil.rmtree(tmp, ignore_errors=True)
        return
    os.makedirs(tmp, exist_ok=True)
    with open(os.path.join(tmp, 'index.xmq'), 'w', encoding='utf-8') as f:
        f.write(index_text)
    shutil.rmtree(out, ignore_errors=True)
    os.replace(tmp, out)


def fail(errors):
    for e in errors:
        print(f'Error: {e}', file=sys.stderr)
    sys.exit(1)


def main():
    name = None
    out = None
    everything = False
    export = False
    library = 'library'
    for arg in sys.argv[1:]:
        if arg.startswith('--name='):
            name = arg[7:]
        elif arg.startswith('--out='):
            out = arg[6:]
        elif arg == '--all-files':
            everything = True
        elif arg == '--export':
            export = True
        elif arg.startswith('-'):
            print(f'Usage: {sys.argv[0]} [--name=NAME] [--out=DIR] [--all-files] [--export] [library_dir]', file=sys.stderr)
            sys.exit(1)
        else:
            library = arg
    if out is None:
        out = os.path.join(SCRIPT_DIR, '..', 'build', 'library')
    if not os.path.isdir(library):
        print(f'No library directory {library}', file=sys.stderr)
        sys.exit(1)

    if export:
        # The released library as it is, nothing is released.
        files = library_files(library, everything)
        index = os.path.join(library, 'index.xmq')
        old = old_entries(index)
        missing = [p for p in old if p not in files]
        if missing:
            fail([f'{p} is in the index but not in the library' for p in missing])
        with open(index, encoding='utf-8') as f:
            index_text = f.read()
        errors = []
        write_released(library, files, [(p, old[p]) for p in files if p in old], index_text, out, errors)
        if errors:
            fail(errors)
        print(f'Wrote the released files to {os.path.normpath(out)}')
        return

    files = library_files(library, everything)
    bases = [p for p in files if os.path.splitext(p)[1] in VERSIONED and not split_copy(p)]
    # The other files (eg xmq-utils/xmqcommands.xmq) have no versioned copies, a release only
    # writes their index entries.
    others = []
    if name:
        releases = [p for p in bases if p == name or os.path.splitext(p)[0] == name]
        others = [p for p in files if os.path.splitext(p)[1] not in VERSIONED and
                  (p == name or os.path.splitext(p)[0] == name)]
        if not releases and not others:
            if any(os.path.exists(os.path.join(library, name + e)) for e in ('',) + VERSIONED):
                fail([f'{name} is not known to git, git add it before it is released'])
            fail([f'There is no {name} in {library}'])
    else:
        releases = bases

    errors = []
    make_copies(library, files, releases, errors)
    if errors:
        fail(errors)

    # The files that this release writes the index entries of, the others keep their entries.
    files = library_files(library, everything)
    released = set(releases) | set(others)
    released.update(c for c in files if split_copy(c) and split_copy(c)[0] in released)
    index = os.path.join(library, 'index.xmq')
    old = old_entries(index)
    entries = []
    for p in files:
        if name and p not in released:
            if p in old:
                entries.append((p, old[p]))
            continue
        entry = new_entry(library, p)
        # A file with the same content keeps its entry, also its mtime (a checkout changes it).
        if p in old and old[p][1] == entry[1]:
            entry = old[p]
        entries.append((p, entry))

    def index_with(created):
        lines = ['// The library index, made by scripts/release_library.py, see xmq :help list-library.',
                 f'library(created = {created})',
                 '{']
        lines += [text for _, (text, _, _) in entries]
        lines.append('}')
        return '\n'.join(lines) + '\n'

    # When nothing changed, the index keeps its creation time and is not written again.
    old_text = None
    if os.path.exists(index):
        with open(index, encoding='utf-8') as f:
            old_text = f.read()
    m = re.search(r'^library\(created = ([0-9T:Z-]+)\)', old_text or '', re.M)
    unchanged = m is not None and index_with(m.group(1)) == old_text
    if unchanged:
        index_text = old_text
    else:
        index_text = index_with(utc(datetime.datetime.now(datetime.timezone.utc).timestamp()))

    write_released(library, files, entries, index_text, out, errors)
    if errors:
        fail(errors)
    if unchanged:
        print(f'Nothing changed in {index}, wrote the released files to {os.path.normpath(out)}')
        return
    with open(index + '.tmp', 'w', encoding='utf-8') as f:
        f.write(index_text)
    os.replace(index + '.tmp', index)
    print(f'Wrote {index} and the released files to {os.path.normpath(out)}')


if __name__ == '__main__':
    main()
