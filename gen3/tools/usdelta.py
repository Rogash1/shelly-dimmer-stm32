#!/usr/bin/env python3
"""Print where function addresses of build/firmware_<v>.elf drift from the
reference map (analysis/targets[_us].tsv).  usage: tools/usdelta.py [eu|us]"""
import subprocess, sys
v = sys.argv[1] if len(sys.argv) > 1 else 'us'
tsv = 'analysis/targets_us.tsv' if v == 'us' else 'analysis/targets.tsv'
nm = subprocess.run(['toolchain/bin/arm-none-eabi-nm', '-n', f'build/firmware_{v}.elf'],
                    capture_output=True, text=True).stdout
b = {}
for l in nm.splitlines():
    p = l.split()
    if len(p) == 3 and p[1] in 'tT': b[p[2]] = int(p[0], 16)
rows = []
for l in open(tsv):
    p = l.rstrip('\n').split('\t')
    if p[0] == 'reference': continue
    if p[2] in b: rows.append((int(p[0], 16), p[2], b[p[2]] - int(p[0], 16)))
prev = None
for i, (a, n, d) in enumerate(rows):
    if d != prev:
        print(f'{rows[i-1][1] if i else "":28s} -> {n:28s} ref {a:08x} delta {d:+d}')
        prev = d
