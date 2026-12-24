#!/usr/bin/env python3
"""Map reference EU function addresses to the US reference by aligning the
two disassemblies (mnemonics, branch targets masked).  Writes
analysis/targets_us.tsv (addr, size, name) for functions whose start aligns.
Usage: tools/usmap.py [show FUNC...]"""
import re, sys, difflib
def parse(p):
    out = []
    for l in open(p):
        m = re.match(r'\s*([0-9a-f]+):\s+([0-9a-f]{4}(?: [0-9a-f]{4})?)\s+(\S+)\s*([^;]*)', l)
        if not m: continue
        a = int(m.group(1), 16)
        if a < 0x080000b8: continue
        ops = m.group(4).strip()
        if m.group(3).startswith('b'): ops = ''
        if 'pc, #' in ops: ops = re.sub(r'#\d+', '#', ops)
        out.append((a, m.group(3) + ' ' + ops, l.rstrip()))
    return out
E = parse('analysis/ref.dis'); U = parse('analysis/ref_us.dis')
sm = difflib.SequenceMatcher(None, [x[1] for x in E], [x[1] for x in U], autojunk=False)
m = {}
for i, j, n in sm.get_matching_blocks():
    for k in range(n): m[E[i + k][0]] = U[j + k][0]
fn = []
for l in open('analysis/targets.tsv'):
    p = l.rstrip('\n').split('\t')
    if p[0] != 'reference': fn.append((int(p[0], 16), int(p[1]), p[2]))
fn.sort()
rows = []
for idx, (a, z, n) in enumerate(fn):
    if a not in m: continue
    ua = m[a]
    # end: start of next mapped function, minus its US gap
    rows.append([ua, z, n, a])
rows.sort()
for r in range(len(rows)):
    ua, z, n, a = rows[r]
    if r + 1 < len(rows):
        # size = distance to next function, capped by EU size delta heuristics
        nxt = rows[r + 1][0]; enext = rows[r + 1][3]
        rows[r][1] = z + (nxt - ua) - (enext - a)
with open('analysis/targets_us.tsv', 'w') as f:
    for ua, z, n, a in rows:
        f.write(f'{ua:08x}\t{z}\t{n}\n')
if len(sys.argv) > 2 and sys.argv[1] == 'show':
    lines = open('analysis/ref_us.dis').read().splitlines()
    for want in sys.argv[2:]:
        for ua, z, n, a in rows:
            if n == want:
                print(f'== {n} US {ua:08x} size {z} (EU {a:08x})')
                for l in lines:
                    mm = re.match(r'\s*([0-9a-f]+):', l)
                    if mm and ua <= int(mm.group(1), 16) < ua + z: print(l)
