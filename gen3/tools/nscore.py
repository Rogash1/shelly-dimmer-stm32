#!/usr/bin/env python3
"""Analysis: similarity of one compiled function to the reference, on normalised
instructions (branch targets, call targets and literal offsets masked).
usage: tools/nscore.py FUNC SRC [extra cc opts]   -> prints 'same/total' and diff count"""
import difflib, os, re, subprocess, sys, tempfile
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
fn, src, extra = sys.argv[1], sys.argv[2], sys.argv[3:]
tc = 'toolchain/bin/arm-none-eabi-'
inc = ['-ICore/Inc', '-Ivendor/stm32g0xx-hal-driver-1.4.5/Inc', '-Ivendor/cmsis-device-g0-1.4.3/Include',
       '-Ivendor/cmsis-core-5.6.0_cm0/Include']
defs = os.environ.get('VARIANT_DEFS', '').split()
defs += subprocess.run(['bash', '-c', '. ./sources.sh; src_flags "$0"', src], capture_output=True, text=True).stdout.split()
t = tempfile.mkdtemp()
o = os.path.join(t, 'o.o')
subprocess.run([tc + 'gcc', '-mcpu=cortex-m0plus', '-mthumb', '-Os', '-DSTM32G051xx', '-DUSE_HAL_DRIVER',
                *defs, *inc, '-ffunction-sections', '-fdata-sections', *extra, '-c', src, '-o', o], check=True)
hdr = subprocess.run([tc + 'objdump', '-h', o], capture_output=True, text=True).stdout
sec = None
for cand in ('.text.' + fn, '.text.startup.' + fn):
    if re.search(r'\s' + re.escape(cand) + r'\s', hdr):
        sec = cand
        break
if not sec:
    sys.exit('no section for ' + fn)
ref = None
for line in open('analysis/targets.tsv'):
    p = line.rstrip('\n').split('\t')
    if len(p) > 2 and p[2] == fn:
        ref = int(p[0], 16)
size = int(re.search(re.escape(sec) + r'\s+([0-9a-f]+)', hdr).group(1), 16)

def norm(text):
    out = []
    for l in text.splitlines():
        m = re.match(r'\s*[0-9a-f]+:\s+(?:[0-9a-f]{4}\s?){1,2}\s+(.*)', l)
        if not m:
            continue
        ins = re.sub(r';.*|<[^>]*>', '', m.group(1)).strip()
        ins = re.sub(r'^(b[a-z]*(?:\.n|\.w)?)\s+\S+$', r'\1', ins)
        ins = re.sub(r'\[pc, #\d+\]', '[pc]', ins)
        if ins.startswith('.word') or not ins:
            continue
        out.append(ins)
    return out

o_s = subprocess.run([tc + 'objdump', '-d', '-j', sec, o], capture_output=True, text=True).stdout
r_s = subprocess.run([tc + 'objdump', '-D', '-b', 'binary', '-marm', '-Mforce-thumb', '--adjust-vma=0x08000000',
                      '--start-address=%#x' % ref, '--stop-address=%#x' % (ref + size), 'reference/lpsu_eu.bin'],
                     capture_output=True, text=True).stdout
a, b = norm(r_s), norm(o_s)
# literal pools in the reference disassemble as code: cut at the length of ours
sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
same = sum(bl.size for bl in sm.get_matching_blocks())
print('%s %d/%d (ref %d, ours %d)' % (fn, same, len(b), len(a), len(b)))
if os.environ.get('SHOW'):
    for l in difflib.unified_diff(a, b, 'ref', 'ours', lineterm='', n=1):
        print(l)
