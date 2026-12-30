#!/usr/bin/env python3
# libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT)
#
# Generate src/main/c/parts/xml_xpath31_collation_tables.c, and the same for Java in
# src/main/java/org/libxmq/imp/xml/xpath31/XPath31CollationTables.java: the Default Unicode Collation
# Element Table (DUCET) of the Unicode Collation Algorithm (UTS #10) for the UCA collation
# of select3 (xml_xpath31_collation.c). The tables come from 3rdparty/ucd
# (3rdparty/fetch_and_build.sh ucd):
#
# - allkeys.txt: the collation elements of the single code points and of the contractions,
#   and the bases of the implicit weights of Tangut, Nushu and Khitan (@implicitweights).
#   Runs of consecutive code points with one collation element each, whose primaries
#   increase by one and whose secondaries and tertiaries are equal, are stored as a range.
# - PropList.txt: Unified_Ideograph, for the implicit weights of the ideographs.
# - UnicodeData.txt: the general categories, which give the tops of the variable groups
#   space, punct, symbol and currency (maxVariable), and the decimal digits (numeric=yes).
#
# A collation element is packed into 32 bits as primary << 16 | secondary << 5 | tertiary.
# The UCA version is written into the generated file. CollationTest_*_SHORT.txt of the same
# version is the conformance test (tests/test_collation.sh).
#
# Usage: scripts/generate_xml_xpath31_collation_tables.py [ucd_dir [c_output_file java_output_file]]

import os
import re
import sys

sys.dont_write_bytecode = True
import java_tables

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ucd = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, '3rdparty', 'ucd')
out_file = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, 'src', 'main', 'c', 'parts', 'xml_xpath31_collation_tables.c')
java_file = sys.argv[3] if len(sys.argv) > 3 else os.path.join(java_tables.JAVA_DIR, 'XPath31CollationTables.java')

for f in ('allkeys.txt', 'PropList.txt', 'UnicodeData.txt'):
    if not os.path.isfile(os.path.join(ucd, f)):
        sys.exit('No %s/%s, run 3rdparty/fetch_and_build.sh ucd' % (ucd, f))

# The general categories and the decimal digits.
category = {}
digit_zeros = []
with open(os.path.join(ucd, 'UnicodeData.txt'), encoding='utf-8') as f:
    for line in f:
        fields = line.split(';')
        cp = int(fields[0], 16)
        category[cp] = fields[2]
        if fields[2] == 'Nd' and fields[6] == '0':
            digit_zeros.append(cp)
for z in digit_zeros:
    for d in range(10):
        assert category.get(z + d) == 'Nd', 'the decimal digits at %X are not consecutive' % z

# The unified ideographs.
ideographs = []
with open(os.path.join(ucd, 'PropList.txt'), encoding='utf-8') as f:
    for line in f:
        line = line.split('#')[0].strip()
        if not line:
            continue
        rng, prop = [x.strip() for x in line.split(';')]
        if prop != 'Unified_Ideograph':
            continue
        a, b = (rng.split('..') + [rng])[:2]
        ideographs.append((int(a, 16), int(b, 16)))
ideographs.sort()

def pack(p, s, t):
    assert p < 0x10000 and s < 0x200 and t < 0x20
    return (p << 16) | (s << 5) | t

version = None
implicit = [] # (first, last, base)
single = {}
contractions = {}
with open(os.path.join(ucd, 'allkeys.txt'), encoding='utf-8') as f:
    for line in f:
        line = line.split('#')[0].strip()
        if not line:
            continue
        if line.startswith('@version'):
            version = line.split()[1]
            continue
        m = re.match(r'@implicitweights\s+([0-9A-F]+)\.\.([0-9A-F]+);\s*([0-9A-F]+)', line)
        if m:
            implicit.append((int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16)))
            continue
        assert not line.startswith('@'), line
        key, value = line.split(';')
        cps = [int(x, 16) for x in key.split()]
        ces = []
        for star, p, s, t in re.findall(r'\[([.*])([0-9A-F]+)\.([0-9A-F]+)\.([0-9A-F]+)\]', value):
            ces.append(pack(int(p, 16), int(s, 16), int(t, 16)))
        assert ces
        if len(cps) == 1:
            single[cps[0]] = ces
        else:
            contractions[tuple(cps)] = ces
assert version, 'no @version in allkeys.txt'
implicit.sort()

# The variable groups: their tops are the highest primaries of the first collation elements
# of the characters of the group. Every variable element (*) has a primary that is at most
# the top of the symbols, and every element with such a primary is variable.
def first_primary(cp):
    return single[cp][0] >> 16

def group_top(cats, below=None):
    top = 0
    for cp, ces in single.items():
        p = ces[0] >> 16
        if p and category.get(cp) in cats and (below is None or p < below):
            top = max(top, p)
    return top

star_top = 0
with open(os.path.join(ucd, 'allkeys.txt'), encoding='utf-8') as f:
    for line in f:
        for p in re.findall(r'\[\*([0-9A-F]+)\.', line.split('#')[0]):
            star_top = max(star_top, int(p, 16))
digit_primary = first_primary(0x30)
top_space = group_top(('Zs', 'Zl', 'Zp', 'Cc'))
top_punct = group_top(('Pc', 'Pd', 'Ps', 'Pe', 'Pi', 'Pf', 'Po'), star_top + 1)
top_symbol = star_top
top_currency = max(top_symbol, group_top(('Sc',), digit_primary))
assert top_space < top_punct < top_symbol <= top_currency < digit_primary

# The pools of the collation elements of more than one element, and of the contractions.
ce_pool = []
ce_index = {}
def store(ces):
    key = tuple(ces)
    if key not in ce_index:
        ce_index[key] = len(ce_pool)
        ce_pool.extend(ces)
    return ce_index[key]

runs = [] # (first cp, count, value)
for cp in sorted(single):
    ces = single[cp]
    if len(ces) == 1:
        if runs:
            first, count, value = runs[-1]
            if (value & 0x80000000 and first + count == cp and (value & 0xFFFF) == (ces[0] & 0xFFFF) and
                ces[0] >> 16 and ((value >> 16) & 0x7FFF) + count == ces[0] >> 16 and count < 0xFFFF):
                runs[-1] = (first, count + 1, value)
                continue
        assert ces[0] >> 16 < 0x8000 or ces[0] >> 16 >= 0xFB00
        # A primary of 0x8000 or more does not fit the run form, these few go into the pool.
        if ces[0] >> 16 < 0x8000:
            runs.append((cp, 1, 0x80000000 | ces[0]))
            continue
    assert len(ces) < 32
    runs.append((cp, 1, (store(ces) << 5) | len(ces)))

cp_pool = []
contraction_list = []
for cps in sorted(contractions):
    ces = contractions[cps]
    cp_off = len(cp_pool)
    cp_pool.extend(cps)
    contraction_list.append((cp_off, len(cps), store(ces), len(ces)))
assert len(ce_pool) < (1 << 26)

out = []
out.append('/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */')
out.append('')
out.append('/* Generated by scripts/generate_xml_xpath31_collation_tables.py from the DUCET of the Unicode')
out.append('   Collation Algorithm %s (allkeys.txt), do not edit. */' % version)
out.append('')
out.append('#include"xml_xpath31_collation_tables.h"')
out.append('')
out.append('#ifdef XML_XPATH31_COLLATION_TABLES_MODULE')
out.append('')
out.append('const char *xp3_uca_version = "%s";' % version)
out.append('')
out.append('/* The tops of the variable groups space, punct, symbol and currency (maxVariable). */')
out.append('const uint16_t xp3_uca_variable_top[4] = { 0x%04X, 0x%04X, 0x%04X, 0x%04X };' % (top_space, top_punct, top_symbol, top_currency))
out.append('')
out.append('typedef struct')
out.append('{')
out.append('    uint32_t cp;     // The first code point of the run.')
out.append('    uint16_t count;  // The number of code points.')
out.append('    uint32_t value;  // Bit 31: one element, the primary grows by one per code point.')
out.append('                     // Otherwise the offset into the pool << 5 | the number of elements.')
out.append('} Xp3UcaRun;')
out.append('')
out.append('/* The collation elements of the code points with more than one, and of the contractions. */')
out.append('static const uint32_t xp3_uca_ce_pool[] =')
out.append('{')
for i in range(0, len(ce_pool), 8):
    out.append('    ' + ' '.join('0x%08X,' % x for x in ce_pool[i:i+8]))
out.append('};')
out.append('')
out.append('/* The code points of DUCET, sorted. */')
out.append('static const Xp3UcaRun xp3_uca_runs[] =')
out.append('{')
for cp, count, value in runs:
    out.append('    { 0x%04X, %d, 0x%08X },' % (cp, count, value))
out.append('};')
out.append('')
out.append('/* The code points of the contractions. */')
out.append('static const uint32_t xp3_uca_cp_pool[] =')
out.append('{')
for i in range(0, len(cp_pool), 8):
    out.append('    ' + ' '.join('0x%04X,' % x for x in cp_pool[i:i+8]))
out.append('};')
out.append('')
out.append('/* The contractions, sorted by their code points. */')
out.append('static const Xp3UcaContraction xp3_uca_contraction_list[] =')
out.append('{')
for cp_off, cp_len, ce_off, ce_len in contraction_list:
    out.append('    { xp3_uca_cp_pool + %d, %d, xp3_uca_ce_pool + %d, %d },' % (cp_off, cp_len, ce_off, ce_len))
out.append('};')
out.append('')
out.append('/* The unified ideographs (Unified_Ideograph of PropList.txt). */')
out.append('static const uint32_t xp3_uca_ideographs[][2] =')
out.append('{')
for a, b in ideographs:
    out.append('    { 0x%04X, 0x%04X },' % (a, b))
out.append('};')
out.append('')
out.append('/* The scripts with implicit weights of their own: the range, the base and the first code')
out.append('   point of the script (Tangut and its supplement share the base FB00). */')
out.append('static const uint32_t xp3_uca_implicit[][4] =')
out.append('{')
for a, b, base in implicit:
    origin = min(x for x, y, z in implicit if z == base)
    out.append('    { 0x%04X, 0x%04X, 0x%04X, 0x%04X },' % (a, b, base, origin))
out.append('};')
out.append('')
out.append('/* The zeros of the decimal digits (Nd), each followed by the nine other digits. */')
out.append('static const uint32_t xp3_uca_digit_zeros[] =')
out.append('{')
for i in range(0, len(digit_zeros), 8):
    out.append('    ' + ' '.join('0x%04X,' % x for x in digit_zeros[i:i+8]))
out.append('};')
out.append(r'''
#define XP3_UCA_COUNT(a) (sizeof(a) / sizeof((a)[0]))

static bool xp3_uca_in_ranges(const uint32_t ranges[][2], size_t n, uint32_t cp)
{
    size_t lo = 0, hi = n;
    while (lo < hi)
    {
        size_t mid = (lo + hi) / 2;
        if (ranges[mid][1] < cp) lo = mid + 1;
        else hi = mid;
    }
    return lo < n && ranges[lo][0] <= cp && cp <= ranges[lo][1];
}

size_t xp3_uca_lookup(uint32_t cp, uint32_t *out)
{
    size_t lo = 0, hi = XP3_UCA_COUNT(xp3_uca_runs);
    while (lo < hi)
    {
        size_t mid = (lo + hi) / 2;
        if (xp3_uca_runs[mid].cp + xp3_uca_runs[mid].count <= cp) lo = mid + 1;
        else hi = mid;
    }
    if (lo < XP3_UCA_COUNT(xp3_uca_runs) && xp3_uca_runs[lo].cp <= cp)
    {
        const Xp3UcaRun *r = &xp3_uca_runs[lo];
        if (r->value & 0x80000000)
        {
            out[0] = (r->value & 0x7FFFFFFF) + ((cp - r->cp) << 16);
            return 1;
        }
        size_t n = r->value & 31;
        for (size_t i = 0; i < n; i++) out[i] = xp3_uca_ce_pool[(r->value >> 5) + i];
        return n;
    }
    // The implicit weights (UTS #10 10.1).
    uint32_t aaaa, bbbb;
    for (size_t i = 0; i < XP3_UCA_COUNT(xp3_uca_implicit); i++)
    {
        if (xp3_uca_implicit[i][0] <= cp && cp <= xp3_uca_implicit[i][1])
        {
            out[0] = (xp3_uca_implicit[i][2] << 16) | (0x20 << 5) | 0x02;
            out[1] = (((cp - xp3_uca_implicit[i][3]) | 0x8000) << 16);
            return 2;
        }
    }
    if (xp3_uca_in_ranges(xp3_uca_ideographs, XP3_UCA_COUNT(xp3_uca_ideographs), cp))
    {
        // The core ideographs are those of the blocks CJK Unified Ideographs and CJK
        // Compatibility Ideographs.
        bool core = (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF);
        aaaa = (core ? 0xFB40 : 0xFB80) + (cp >> 15);
    }
    else
    {
        aaaa = 0xFBC0 + (cp >> 15);
    }
    bbbb = (cp & 0x7FFF) | 0x8000;
    out[0] = (aaaa << 16) | (0x20 << 5) | 0x02;
    out[1] = bbbb << 16;
    return 2;
}

const Xp3UcaContraction *xp3_uca_contractions(uint32_t first, size_t *count)
{
    size_t lo = 0, hi = XP3_UCA_COUNT(xp3_uca_contraction_list);
    while (lo < hi)
    {
        size_t mid = (lo + hi) / 2;
        if (xp3_uca_contraction_list[mid].cps[0] < first) lo = mid + 1;
        else hi = mid;
    }
    size_t end = lo;
    while (end < XP3_UCA_COUNT(xp3_uca_contraction_list) && xp3_uca_contraction_list[end].cps[0] == first) end++;
    *count = end - lo;
    return *count ? &xp3_uca_contraction_list[lo] : NULL;
}

int xp3_uca_digit(uint32_t cp)
{
    size_t lo = 0, hi = XP3_UCA_COUNT(xp3_uca_digit_zeros);
    while (lo < hi)
    {
        size_t mid = (lo + hi) / 2;
        if (xp3_uca_digit_zeros[mid] + 9 < cp) lo = mid + 1;
        else hi = mid;
    }
    if (lo < XP3_UCA_COUNT(xp3_uca_digit_zeros) && xp3_uca_digit_zeros[lo] <= cp) return (int)(cp - xp3_uca_digit_zeros[lo]);
    return -1;
}

#undef XP3_UCA_COUNT

#endif // XML_XPATH31_COLLATION_TABLES_MODULE''')

with open(out_file, 'w', encoding='utf-8') as f:
    f.write('\n'.join(out) + '\n')

# The collation elements are stored as two halves, 32 bits without sign do not fit a table.
java = []
java.append('/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */')
java.append('')
java.append('package org.libxmq.imp.xml.xpath31;')
java.append('')
java.append('/**')
java.append(' * The DUCET of the Unicode Collation Algorithm (UTS #10), a port of xml_xpath31_collation_tables.c.')
java.append(' * A collation element is packed as primary &lt;&lt; 16 | secondary &lt;&lt; 5 | tertiary. Generated by')
java.append(' * scripts/generate_xml_xpath31_collation_tables.py from allkeys.txt of UCA %s, do not edit.' % version)
java.append(' */')
java.append('final class XPath31CollationTables')
java.append('{')
java.append('    // xp3_uca_version')
java.append('    static final String VERSION = "%s";' % version)
java.append('')
java.append('    /** The most collation elements of one code point or contraction. */')
java.append('    // XP3_UCA_MAX_ELEMENTS')
java.append('    static final int MAX_ELEMENTS = 32;')
java.append('')
java.append('    /** The tops of the primaries of the variable groups space, punct, symbol and currency. */')
java.append('    // xp3_uca_variable_top')
java.append('    static final int[] VARIABLE_TOP = { 0x%04X, 0x%04X, 0x%04X, 0x%04X };' % (top_space, top_punct, top_symbol, top_currency))
java.append('')
java.extend(java_tables.table('CE_POOL', [h for ce in ce_pool for h in (ce >> 16, ce & 0xFFFF)], 2,
                              'The elements of the code points with more than one, and of the contractions: the primary, and the secondary and tertiary. xp3_uca_ce_pool'))
java.append('')
java.extend(java_tables.table('RUNS', [n for cp, count, value in runs for n in (cp, count, value >> 31, value & 0x7FFFFFFF)], 4,
                              'The code points of DUCET, sorted: the first one of the run, how many, and 1 with the element of the first (the primary grows by one per code point) or 0 with the offset into CE_POOL &lt;&lt; 5 | the number of elements. xp3_uca_runs'))
java.append('')
java.extend(java_tables.table('CP_POOL', cp_pool, 1, 'The code points of the contractions. xp3_uca_cp_pool'))
java.append('')
java.extend(java_tables.table('CONTRACTIONS', [n for c in contraction_list for n in c], 4,
                              'The contractions, sorted by their code points: the offset into CP_POOL and the length, the offset into CE_POOL and the length. xp3_uca_contraction_list'))
java.append('')
java.extend(java_tables.table('IDEOGRAPHS', [n for r in ideographs for n in r], 2, 'The ranges of the unified ideographs. xp3_uca_ideographs'))
java.append('')
java.extend(java_tables.table('IMPLICIT', [n for a, b, base in implicit for n in (a, b, base, min(x for x, y, z in implicit if z == base))], 4,
                              'The scripts with implicit weights of their own: the range, the base and the first code point of the script. xp3_uca_implicit'))
java.append('')
java.extend(java_tables.table('DIGIT_ZEROS', digit_zeros, 1, 'The zeros of the decimal digits (Nd), each followed by the nine other digits. xp3_uca_digit_zeros'))
java.append('''
    private XPath31CollationTables()
    {
    }

    private static int element(int i)
    {
        return CE_POOL[2 * i] << 16 | CE_POOL[2 * i + 1];
    }

    /** Write the collation elements of the code point (from the DUCET or the implicit weights)
        into out, which has room for MAX_ELEMENTS, and return their number. */
    // xp3_uca_lookup
    static int lookup(int cp, int[] out)
    {
        int lo = 0, hi = RUNS.length / 4;
        while (lo < hi)
        {
            int mid = (lo + hi) >>> 1;
            if (RUNS[4 * mid] + RUNS[4 * mid + 1] <= cp) lo = mid + 1;
            else hi = mid;
        }
        if (4 * lo < RUNS.length && RUNS[4 * lo] <= cp)
        {
            int value = RUNS[4 * lo + 3];
            if (RUNS[4 * lo + 2] == 1)
            {
                out[0] = value + ((cp - RUNS[4 * lo]) << 16);
                return 1;
            }
            int n = value & 31;
            for (int i = 0; i < n; i++) out[i] = element((value >> 5) + i);
            return n;
        }
        // The implicit weights (UTS #10 10.1).
        for (int i = 0; i < IMPLICIT.length; i += 4)
        {
            if (IMPLICIT[i] <= cp && cp <= IMPLICIT[i + 1])
            {
                out[0] = (IMPLICIT[i + 2] << 16) | (0x20 << 5) | 0x02;
                out[1] = ((cp - IMPLICIT[i + 3]) | 0x8000) << 16;
                return 2;
            }
        }
        int aaaa;
        if (XPath31Tables.inRanges(IDEOGRAPHS, cp))
        {
            // The core ideographs are those of the blocks CJK Unified Ideographs and CJK
            // Compatibility Ideographs.
            boolean core = (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF);
            aaaa = (core ? 0xFB40 : 0xFB80) + (cp >> 15);
        }
        else
        {
            aaaa = 0xFBC0 + (cp >> 15);
        }
        out[0] = (aaaa << 16) | (0x20 << 5) | 0x02;
        out[1] = ((cp & 0x7FFF) | 0x8000) << 16;
        return 2;
    }

    /** The first contraction that starts with the code point, -1 for none. The others follow it. */
    // xp3_uca_contractions
    static int firstContraction(int first)
    {
        int lo = 0, hi = CONTRACTIONS.length / 4;
        while (lo < hi)
        {
            int mid = (lo + hi) >>> 1;
            if (CP_POOL[CONTRACTIONS[4 * mid]] < first) lo = mid + 1;
            else hi = mid;
        }
        return contractionStarts(lo, first) ? lo : -1;
    }

    /** Whether k is a contraction and starts with the code point. */
    static boolean contractionStarts(int k, int first)
    {
        return 4 * k < CONTRACTIONS.length && CP_POOL[CONTRACTIONS[4 * k]] == first;
    }

    /** The number of code points of the contraction k. */
    static int contractionLength(int k)
    {
        return CONTRACTIONS[4 * k + 1];
    }

    /** Code point i of the contraction k. */
    static int contractionChar(int k, int i)
    {
        return CP_POOL[CONTRACTIONS[4 * k] + i];
    }

    /** Write the collation elements of the contraction k into out and return their number. */
    static int contractionElements(int k, int[] out)
    {
        int n = CONTRACTIONS[4 * k + 3];
        for (int i = 0; i < n; i++) out[i] = element(CONTRACTIONS[4 * k + 2] + i);
        return n;
    }

    /** The value 0-9 of a decimal digit (Nd), or -1. */
    // xp3_uca_digit
    static int digit(int cp)
    {
        int lo = 0, hi = DIGIT_ZEROS.length;
        while (lo < hi)
        {
            int mid = (lo + hi) >>> 1;
            if (DIGIT_ZEROS[mid] + 9 < cp) lo = mid + 1;
            else hi = mid;
        }
        return lo < DIGIT_ZEROS.length && DIGIT_ZEROS[lo] <= cp ? cp - DIGIT_ZEROS[lo] : -1;
    }
}''')
java_tables.write(java_file, java)

print('Wrote %s: %d runs for %d code points, %d contractions, %d pooled elements, UCA %s' %
      (out_file, len(runs), len(single), len(contraction_list), len(ce_pool), version))
