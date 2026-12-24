#!/usr/bin/env python3
"""Map RAM symbols of a build to their addresses in the original image.

For every function present in both (by name, via analysis/targets.tsv) and of
equal size, the 32-bit literal words at equal offsets are paired; a pair of
RAM addresses (ours -> original) is attributed to the symbol containing ours.
Prints, per symbol, our address, the original address(es) and the votes.
usage: tools/ramlayout.py [build/firmware_eu.elf] [reference/lpsu_eu.bin]
"""
import collections, struct, subprocess, sys

elf = sys.argv[1] if len(sys.argv) > 1 else 'build/firmware_eu.elf'
ref = open(sys.argv[2] if len(sys.argv) > 2 else 'reference/lpsu_eu.bin', 'rb').read()
B = 0x08000000
nm = subprocess.run(['toolchain/bin/arm-none-eabi-nm', '-nS', elf], capture_output=True, text=True).stdout
funcs, rams = {}, []
for l in nm.splitlines():
    p = l.split()
    if len(p) != 4:
        continue
    a, s, t, n = int(p[0], 16), int(p[1], 16), p[2], p[3]
    if t in 'tTW':
        funcs[n] = (a & ~1, s)
    elif 0x20000000 <= a < 0x20010000:
        rams.append((a, s, n))
img = subprocess.run(['toolchain/bin/arm-none-eabi-objcopy', '-O', 'binary', elf, '/dev/stdout'],
                     capture_output=True).stdout
refaddr = {}
for l in open(sys.argv[3] if len(sys.argv) > 3 else 'analysis/targets.tsv'):
    p = l.rstrip('\n').split('\t')
    if p[0] != 'reference':
        refaddr.setdefault(p[2], (int(p[0], 16), int(p[1])))
def sym(a):
    for s0, sz, n in rams:
        if s0 <= a < s0 + max(sz, 1):
            return n, a - s0
    return None, 0
votes = collections.defaultdict(collections.Counter)
for n, (a, s) in funcs.items():
    if n not in refaddr:
        continue
    ra, rs = refaddr[n]
    # compare whole function incl. literal pool: use our size (pool included)
    for off in range(0, s - 3, 2):
        if (a + off) % 4 or (ra + off) % 4:
            continue
        ow = struct.unpack('<I', img[a - B + off:a - B + off + 4])[0]
        rw = struct.unpack('<I', ref[ra - B + off:ra - B + off + 4])[0]
        if 0x20000000 <= ow < 0x20010000 and 0x20000000 <= rw < 0x20010000:
            sn, d = sym(ow)
            if sn:
                votes[sn][rw - d] += 1
for a, s, n in rams:
    if n in votes:
        best, c = votes[n].most_common(1)[0]
        flag = '' if best == a else '  MOVED %+d' % (best - a)
        print(f'{a:08x} {s:5d} {n:36s} orig {best:08x} ({c}){flag}')
    else:
        print(f'{a:08x} {s:5d} {n:36s} orig ?')
