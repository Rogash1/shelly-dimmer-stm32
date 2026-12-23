#!/usr/bin/env python3
"""Analysis: BL call cross references in the reference image.
usage: xref.py ADDR...   -> callers of each address (with caller function name)"""
import struct, sys, csv, bisect, pathlib
here = pathlib.Path(__file__).resolve().parents[1]
b = (here / 'reference/lpsu_eu.bin').read_bytes()
T = [(int(r['reference'], 16), r['symbol']) for r in csv.DictReader(open(here / 'analysis/targets.tsv'), delimiter='\t')]
S = [t[0] for t in T]
def owner(a):
    i = bisect.bisect_right(S, a) - 1
    return T[i][1] if i >= 0 else '?'
def bl(off):
    h, l = struct.unpack_from('<HH', b, off)
    if (h & 0xf800) != 0xf000 or (l & 0xd000) != 0xd000: return None
    s = (h >> 10) & 1; i1 = 1 ^ (((l >> 13) & 1) ^ s); i2 = 1 ^ (((l >> 11) & 1) ^ s)
    imm = (s << 24) | (i1 << 23) | (i2 << 22) | ((h & 0x3ff) << 12) | ((l & 0x7ff) << 1)
    if s: imm -= 1 << 25
    return 0x08000000 + off + 4 + imm
calls = {}
for o in range(0xb8, 0xf0c0, 2):
    t = bl(o)
    if t: calls.setdefault(t, []).append(0x08000000 + o)
for a in sys.argv[1:]:
    a = int(a, 16) | 0x08000000
    print(f'{a:08x} {owner(a)}:', ' '.join(f'{c:08x}({owner(c)})' for c in calls.get(a, [])))
