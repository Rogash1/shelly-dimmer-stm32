#!/usr/bin/env python3
"""Analysis tool: match code sections of static-library objects against the
reference image.  Relocated bytes are masked (they depend on final layout);
every other byte must be identical.  Prints, per object section, the best
reference address and how many unmasked bytes agree there.

usage: libmatch.py REFERENCE.bin ARCHIVE.a [ARCHIVE.a ...] [--only name,name]
       [--expect results/functions.tsv]  (score at the known reference address)

The reference is only read for comparison; nothing is copied from it."""
import pathlib, struct, subprocess, sys, tempfile, collections

BASE = 0x08000000
sys.path.insert(0, str(pathlib.Path(__file__).parent))
from elf32 import ELF  # noqa: E402

# byte width masked per relocation type (ARM ELF)
RELW = {2: 4, 10: 4, 30: 4, 3: 4, 25: 4, 11: 2, 102: 2, 103: 2, 5: 2, 13: 4}


def sections(obj_path):
    e = ELF(pathlib.Path(obj_path))
    out = []
    for i, (name, sh) in enumerate(zip(e.names, e.sh)):
        if sh[1] != 1 or not (sh[2] & 4) or sh[5] == 0:  # PROGBITS + EXEC
            continue
        data = bytearray(e.data(i))
        mask = bytearray(b'\1' * len(data))
        calls = []
        for loc, typ, _sym in e.rels.get(i, []):
            if typ == 10:  # R_ARM_THM_CALL
                calls.append((loc, _sym[0]))
            w = RELW.get(typ, 4)
            for k in range(loc, min(loc + w, len(data))):
                mask[k] = 0
        funcs = [s[0] for s in e.syms if s[4] == i and (s[3] & 15) == 2]
        out.append((name, funcs, bytes(data), bytes(mask), calls))
    return out


def bl_target(ref, off):
    """decode a Thumb BL at reference image offset; return absolute target"""
    h, l = struct.unpack_from('<HH', ref, off)
    if (h & 0xf800) != 0xf000 or (l & 0xd000) != 0xd000:
        return None
    s_ = (h >> 10) & 1
    i1 = 1 ^ (((l >> 13) & 1) ^ s_)
    i2 = 1 ^ (((l >> 11) & 1) ^ s_)
    imm = (s_ << 24) | (i1 << 23) | (i2 << 22) | ((h & 0x3ff) << 12) | ((l & 0x7ff) << 1)
    if s_:
        imm -= 1 << 25
    return BASE + off + 4 + imm


def check_calls(ref, at, calls, names):
    """count BL relocations whose reference target is a different known symbol"""
    bad = []
    for loc, sym in calls:
        t = bl_target(ref, at + loc) if at + loc + 4 <= len(ref) else None
        if t is None:
            continue
        exp = names.get(t & ~1)
        if exp and sym and exp != sym and not (exp in ALIAS.get(sym, ()) or sym in ALIAS.get(exp, ())):
            bad.append(f'{sym}!={exp}')
    return bad


ALIAS = {'firmware_main': ('main',), '__aeabi_uidiv': ('__udivsi3',), '__aeabi_idiv': ('__divsi3',),
         '__aeabi_fcmplt': ('__aeabi_cfrcmple',), '__aeabi_dcmplt': ('__aeabi_cdrcmple',)}


def best_match(ref, data, mask):
    """exact masked match first; else best-scoring 2-aligned offset (anchored
    on the first 8 unmasked bytes to keep it cheap)."""
    n = len(data)
    fixed = [k for k in range(n) if mask[k]]
    # find a contiguous unmasked anchor
    anchor = None
    for k in range(0, n - 8):
        if all(mask[k:k + 8]):
            anchor = k
            break
    cands = []
    if anchor is not None:
        pat = data[anchor:anchor + 8]
        p = ref.find(pat)
        while p != -1:
            start = p - anchor
            if start >= 0 and start + n <= len(ref):
                cands.append(start)
            p = ref.find(pat, p + 1)
    best = (0, None)
    for s in cands:
        score = sum(1 for k in fixed if ref[s + k] == data[k])
        if score > best[0]:
            best = (score, s)
    return best, len(fixed)


def main():
    args = sys.argv[1:]
    only = None
    expect = {}
    names = {}
    if '--expect' in args:
        i = args.index('--expect')
        for line in open(args[i + 1]):
            f = line.rstrip('\n').split('\t')
            if len(f) > 2 and f[0] != 'reference' and f[2] not in ('', 'unresolved'):
                expect[f[2]] = int(f[0], 16) - BASE
                names[int(f[0], 16)] = f[2]
        del args[i:i + 2]
    if '--only' in args:
        i = args.index('--only')
        only = set(args[i + 1].split(','))
        del args[i:i + 2]
    ref = pathlib.Path(args[0]).read_bytes()
    for ar in args[1:]:
        with tempfile.TemporaryDirectory() as td:
            members = subprocess.run(['ar', 't', ar], capture_output=True,
                                     text=True, check=True).stdout.split()
            counts = collections.Counter()
            for m in members:
                if only and m not in only:
                    continue
                # members may repeat; extract by count
                counts[m] += 1
                p = pathlib.Path(td) / f'{counts[m]}_{m}'
                with open(p, 'wb') as fh:
                    fh.write(subprocess.run(['ar', 'pN', str(counts[m]), ar, m]
                                            if counts[m] > 1 else ['ar', 'p', ar, m],
                                            capture_output=True, check=True).stdout)
                try:
                    secs = sections(p)
                except Exception as ex:  # noqa: BLE001
                    print(f'{ar}\t{m}\tERROR {ex}')
                    continue
                for name, funcs, data, mask, calls in secs:
                    exp = next((expect[f] for f in funcs if f in expect), None)
                    if exp is not None:
                        total = sum(mask)
                        score = sum(1 for k in range(len(data))
                                    if mask[k] and exp + k < len(ref) and ref[exp + k] == data[k])
                        at = exp
                    else:
                        (score, at), total = best_match(ref, data, mask)
                    state = 'EXACT' if total and score == total else ('PART' if at is not None else 'NONE')
                    bad = check_calls(ref, at, calls, names) if at is not None and names else []
                    if bad:
                        state = 'CALLDIFF:' + ';'.join(bad)
                    addr = f'{BASE + at:08x}' if at is not None else '-'
                    print(f'{pathlib.Path(ar).parent.name}\t{m}\t{name}\t{",".join(funcs)}\t{len(data)}\t{addr}\t{score}/{total}\t{state}')


if __name__ == '__main__':
    main()
