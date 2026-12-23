#!/usr/bin/env python3
"""Analysis-only: wrap the reference BIN in an ELF32 ARM executable at
0x08000000 with Thumb STT_FUNC symbols (+ $t/$d mapping symbols) so that
Ghidra (directly or via REA) decodes Cortex-M0 Thumb code correctly.
The output is never a build input.
usage: make_analysis_elf.py BIN FUNCTIONS_TSV OUT_ELF [DATA_TSV]"""
import struct, sys
BASE = 0x08000000
binf, ftsv, out = sys.argv[1:4]
data = open(binf, 'rb').read()
syms = []  # (name, value, size, info)
for line in open(ftsv):
    p = line.rstrip('\n').split('\t')
    if p[0] == 'address':
        continue
    a = int(p[0], 16)
    size = int(p[2]) if len(p) > 2 and p[2].isdigit() else 0
    syms.append(('$t', a, 0, 0x00))                 # local notype mapping
    syms.append((p[1], a | 1, size, 0x12))          # global func
if len(sys.argv) > 4:
    for line in open(sys.argv[4]):
        p = line.rstrip('\n').split('\t')
        if p[0] == 'address':
            continue
        a = int(p[0], 16)
        syms.append(('$d', a, 0, 0x00))
        syms.append((p[2], a, int(p[1]), 0x11))     # global object
locals_ = [s for s in syms if s[3] >> 4 == 0]
globals_ = [s for s in syms if s[3] >> 4 != 0]
ordered = [('', 0, 0, 0)] + locals_ + globals_
strtab = b'\0'; symtab = b''
for name, val, size, info in ordered:
    off = 0
    if name:
        off = len(strtab); strtab += name.encode() + b'\0'
    shndx = 1 if name else 0
    symtab += struct.pack('<IIIBBH', off, val, size, info, 0, shndx)
shstr = b'\0.text\0.symtab\0.strtab\0.shstrtab\0'
ehsz, phsz, shsz = 52, 32, 40
text_off = 0x1000
sym_off = text_off + len(data)
str_off = sym_off + len(symtab)
shs_off = str_off + len(strtab)
sh_off = (shs_off + len(shstr) + 3) & ~3
entry = struct.unpack_from('<I', data, 4)[0]
eh = b'\x7fELF\x01\x01\x01' + b'\0' * 9 + struct.pack('<HHIIIIIHHHHHH',
    2, 40, 1, entry, ehsz, sh_off, 0x05000200, ehsz, phsz, 1, shsz, 5, 4)
ph = struct.pack('<IIIIIIII', 1, text_off, BASE, BASE, len(data), len(data), 5, 0x1000)
def sh(name, typ, flags, addr, off, size, link=0, info=0, align=1, ent=0):
    return struct.pack('<IIIIIIIIII', name, typ, flags, addr, off, size, link, info, align, ent)
shdrs = (sh(0, 0, 0, 0, 0, 0) +
         sh(1, 1, 6, BASE, text_off, len(data), align=4) +
         sh(7, 2, 0, 0, sym_off, len(symtab), 3, len(locals_) + 1, 4, 16) +
         sh(15, 3, 0, 0, str_off, len(strtab)) +
         sh(23, 3, 0, 0, shs_off, len(shstr)))
img = bytearray(eh + ph)
img += b'\0' * (text_off - len(img)) + data + symtab + strtab + shstr
img += b'\0' * (sh_off - len(img)) + shdrs
open(out, 'wb').write(img)
print(out, len(img), 'bytes,', len(globals_), 'symbols')
