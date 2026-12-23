#!/usr/bin/env python3
"""Analysis: try several C variants of one function and score each against the
reference bytes at the function's known address (relocations masked).

usage: variants.py FUNC VARIANTS.c [--context Core/Src/dimmer.c] [--show N]

VARIANTS.c contains a shared prelude, then blocks separated by lines
'//== name'.  Each block must define FUNC.  With --context, the function FUNC
is removed from the context file (by brace matching from its definition line)
and the context is compiled with each block appended - so the candidate sees
the real declarations and its codegen environment.
Output: one line per variant: score/total, size, name.  --show N prints the
side-by-side disassembly of variant N (0-based)."""
import pathlib, re, subprocess, sys, tempfile

V9 = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(V9 / 'tools'))
from libmatch import sections, check_calls  # noqa: E402
BASE = 0x08000000
GCC = V9 / 'toolchain/bin/arm-none-eabi-gcc'
OBJDUMP = V9 / 'toolchain/bin/arm-none-eabi-objdump'
H = 'vendor/stm32f0xx-hal-driver-1.7.3'
D = 'vendor/cmsis-device-f0-2.3.4'
C = 'vendor/cmsis-core-5.4.0_cm0/Core/Include'
OPTS = ['-mcpu=cortex-m0', '-mthumb', '-Og', '-g', '-DSTM32F051x8', '-DUSE_HAL_DRIVER',
        '-ICore/Inc', f'-I{H}/Inc', f'-I{D}/Include', f'-I{C}', '-ffunction-sections',
        '-fdata-sections']


def ref_addr(fn):
    for line in open(V9 / 'results/functions.tsv'):
        f = line.rstrip('\n').split('\t')
        if len(f) > 2 and f[2] == fn:
            return int(f[0], 16)
    sys.exit(f'{fn} not in results/functions.tsv')


def strip_function(src, fn):
    m = re.search(r'^(?!(?:if|while|for|switch|return|else)\b)[A-Za-z_][^\n;{}]*\b' + re.escape(fn) + r'\s*\([^;{]*\)\s*\{', src, re.M)
    if not m:
        return src + '\n/*@@CANDIDATE@@*/\n'
    i = m.end() - 1
    depth = 0
    for j in range(i, len(src)):
        if src[j] == '{':
            depth += 1
        elif src[j] == '}':
            depth -= 1
            if depth == 0:
                # also drop a preceding __attribute__ line
                start = m.start()
                prev = src.rfind('\n', 0, max(start - 1, 0))
                if src[prev + 1:start].strip().startswith('__attribute__'):
                    start = prev + 1
                return src[:start] + '\n/*@@CANDIDATE@@*/\n' + src[j + 1:]
    return src + '\n/*@@CANDIDATE@@*/\n'


def main():
    a = sys.argv[1:]
    fn, vfile = a[0], a[1]
    ctx = None
    show = None
    extra = []
    if '--context' in a:
        ctx = a[a.index('--context') + 1]
    if '--show' in a:
        show = int(a[a.index('--show') + 1])
    if '--cc' in a:
        extra = a[a.index('--cc') + 1].split()
    text = open(vfile).read()
    parts = re.split(r'^//==\s*(.*)$', text, flags=re.M)
    prelude, blocks = parts[0], list(zip(parts[1::2], parts[2::2]))
    ref = (V9 / 'reference/stm_from_SHDM-2_v1.14.0.bin').read_bytes()
    at = ref_addr(fn) - BASE
    base_src = ''
    if ctx:
        base_src = strip_function(open(V9 / ctx).read(), fn)
        if ctx.endswith('dimmer.c'):
            extra = ['-ftrack-macro-expansion=0'] + extra
    with tempfile.TemporaryDirectory() as td:
        for k, (name, body) in enumerate(blocks):
            c = pathlib.Path(td) / f'v{k}.c'
            o = pathlib.Path(td) / f'v{k}.o'
            cand = prelude + '\n' + body
            c.write_text(base_src.replace('/*@@CANDIDATE@@*/', cand) if base_src else cand)
            r = subprocess.run([str(GCC), *OPTS, *extra, '-c', str(c), '-o', str(o)],
                               cwd=V9, capture_output=True, text=True)
            if r.returncode:
                print(f'ERR\t-\t{name.strip()}\t{r.stderr.strip().splitlines()[-1] if r.stderr.strip() else ""}')
                continue
            sec = [s for s in sections(o) if fn in s[1]]
            if not sec:
                print(f'NOFUNC\t-\t{name.strip()}')
                continue
            _, _, data, mask, calls = sec[0]
            total = sum(mask)
            score = sum(1 for i in range(len(data)) if mask[i] and at + i < len(ref) and ref[at + i] == data[i])
            names = {}
            for line in open(V9 / 'results/functions.tsv'):
                f = line.rstrip('\n').split('\t')
                if len(f) > 2 and f[0] != 'reference' and f[2] not in ('', 'unresolved'):
                    names[int(f[0], 16)] = f[2]
            bad = check_calls(ref, at, calls, names)
            flag = (' CALLDIFF ' + ';'.join(bad)) if bad else (' EXACT' if score == total else '')
            print(f'{score}/{total}\t{len(data)}\t[{k}] {name.strip()}{flag}')
            if show == k:
                size = len(data)
                rr = subprocess.run([str(OBJDUMP), '-d', f'--start-address={BASE+at:#x}',
                                     f'--stop-address={BASE+at+size:#x}',
                                     str(V9 / 'analysis/rea/reference_analysis.elf')],
                                    capture_output=True, text=True).stdout.splitlines()[7:]
                oo = subprocess.run([str(OBJDUMP), '-d', '-j', f'.text.{fn}', str(o)],
                                    capture_output=True, text=True).stdout.splitlines()[6:]
                clean = lambda L: [re.sub(r'<[^>]*>|;.*', '', l.split('\t', 1)[-1]).rstrip() for l in L if not re.match(r'^[0-9a-f]+ <', l)]
                R, O = clean(rr), clean(oo)
                for i in range(max(len(R), len(O))):
                    x = R[i] if i < len(R) else ''
                    y = O[i] if i < len(O) else ''
                    print(f'{"  " if x == y else "!!"} {x:<40} {y}')


if __name__ == '__main__':
    main()
