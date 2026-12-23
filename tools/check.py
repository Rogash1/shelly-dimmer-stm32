"""Static post-link verification. Only --strict signals complete image equality."""
from pathlib import Path
import csv,hashlib,sys
from elf32 import ELF
P=Path(__file__).resolve().parents[1]
A=P/'analysis'; R=P/'results'; R.mkdir(exist_ok=True)
def digest(b):return hashlib.sha256(b).hexdigest()
def read(path):
    with path.open() as f:return list(csv.DictReader(f,delimiter='\t'))
def save(name,head,rows):
    with (R/name).open('w',newline='') as f:
        w=csv.writer(f,delimiter='\t',lineterminator='\n')
        w.writerow(head.split());w.writerows(rows)
o=(P/'reference/stm_from_SHDM-2_v1.14.0.bin').read_bytes()
b=(P/'build/firmware.bin').read_bytes()
if digest(o)!='2857249f84ac13ff46057a69ed1945a5750514203aa101e9b0e666f986a128d5':sys.exit('Wrong reference')
if not (A/'base.bin').exists():
    # Public checkout: the analysis artifacts are kept local, so only the
    # whole-image byte comparison is done.  --strict semantics are unchanged.
    same=sum(x==y for x,y in zip(o,b))
    print('reference',len(o),digest(o))
    print('build    ',len(b),digest(b))
    print('same-offset bytes',same,'of',len(o))
    print('equal full image',o==b)
    if '--strict' in sys.argv:sys.exit(0 if o==b else 1)
    sys.exit(0)
v=(A/'base.bin').read_bytes()
if digest(v)!='d7310805dea6e201f0deb2242ec8182e83ddd00664dcb3960b0b9a39b3bba1c0':sys.exit('Wrong V7 baseline')
base=0x8000000
e=ELF(P/'build/firmware.elf')
sym={n:((a&~1)-base,z) for n,a,z,i,j in e.syms}
def matches(x,y):return sum(u==w for u,w in zip(x,y))
def addr(i):return f'{base+i:08x}'
def first(x,y):
    if x==y:return ''
    return next((i for i,(c,d) in enumerate(zip(x,y)) if c!=d),min(len(x),len(y)))
names={int(r['offset'],16):r['symbol'] for r in read(A/'targets.tsv')}
rt='__aeabi_fadd __aeabi_fdiv __eqsf2 __gesf2 __lesf2 __aeabi_fmul __aeabi_fsub __aeabi_f2iz __aeabi_i2f __aeabi_dadd __aeabi_ddiv __eqdf2 __gedf2 __ledf2 __aeabi_dmul __aeabi_dsub __aeabi_d2iz __aeabi_i2d __aeabi_ui2d __aeabi_f2d __aeabi_d2f __clzsi2'.split()
offsets='520 85c a8c ad8 b64 bec e38 1194 11d4 1270 18e8 1ed4 1f58 2024 20ec 25c8 2cec 2d58 2db8 2e04 2e94 2fa4'.split()
names.update({int(i,16):n for i,n in zip(offsets,rt)})
names.update({0xc0:'__do_global_dtors_aux',0xe8:'frame_dummy',0x108:'__udivsi3',0x214:'__aeabi_uidivmod',0x21c:'__divsi3',0x3f0:'__aeabi_idiv0',0x3f4:'__aeabi_cdrcmple',0x404:'__aeabi_cdcmpeq',0x470:'__aeabi_cfrcmple',0x478:'__aeabi_cfcmpeq',0x4e4:'__aeabi_d2uiz',0x9130:'_init',0x913c:'_fini'})
for r in read(A/'exact_ranges_v7.tsv'):
    if r['symbol'].startswith('__aeabi_'):names[int(r['address'],16)-base]=r['symbol']
funcs=read(A/'functions.tsv')
rows=[]
for r in funcs:
    i=int(r['address'],16)-base
    n=names.get(i,'')
    if not n or n not in sym:
        rows.append([addr(i),r['name'],n or 'unresolved','','','','','','UNKNOWN']);continue
    a,z=sym[n]
    u=b[a:a+z];w=o[i:i+z]
    status='UNSIZED' if not z else ('MOVED' if a!=i else ('SAME_SYMBOL' if u==w else 'DIFF'))
    rows.append([addr(i),r['name'],n,addr(a),a-i,z,matches(u,w),first(u,w),status])
save('functions.tsv','reference ghidra symbol linked delta size matches_at_symbol first_local_diff state',rows)
probes={}  # isolated-probe results (V8/V9 analysis); optional since V10
for file in ['app','rt','lib','tables']:
    if not (R/f'probe_{file}.tsv').exists():continue
    for r in read(R/f'probe_{file}.tsv'):
        if r['exact']=='YES':
            key=(int(r['address'],16)-base,int(r['bytes']))
            probes[key]=r['sha256']
ranges=[]
old=read(A/'exact_ranges_v7.tsv')
for r in old:
    i=int(r['address'],16)-base;z=int(r['section_bytes'])
    if digest(o[i:i+z])!=r['sha256']:sys.exit('V7 range inconsistent')
    ranges.append((i,z,r['symbol'],'V7'))
# New whole function boundaries and table extents, not a scan of coincident bytes.
for n in 'delay_service calibration_max dimmer_set adc_max adc_accumulate adc_initial_cal2 software_timer_ready main uart_rx_byte'.split():
    a_,z_=sym[n]
    ranges.append((a_,z_,n,'V8_C'))
ranges+=[(0x92b0,32,'uart_rx_byte.table','V8_TABLE'),(0x93d4,2,'version_bytes','V8_DATA'),(0x9408,16,'AHBPrescTable','V8_DATA'),(0x9418,8,'APBPrescTable','V8_DATA'),(0x9420,128,'npio2_hw','V8_DATA'),(0x94a0,264,'two_over_pi','V8_DATA'),(0x95a8,64,'PIo2','V8_DATA'),(0x95e8,16,'init_jk','V8_DATA'),(0x9600,128,'.data','V8_DATA')]
tab=[];end=0
for i,z,n,source in sorted(ranges):
    if i<end or z<=0 or i+z>len(o):sys.exit('Overlapping or invalid range. Recheck boundaries.')
    end=i+z
    h=digest(o[i:end])
    how='IMAGE' if o[i:end]==b[i:end] else ('ISOLATED' if probes.get((i,z))==h else 'OPEN')
    tab.append([addr(i),z,n,source,how,h])
save('ranges.tsv','address size symbol group verified_by reference_sha256',tab)
regions=[]
edges=[0,0x520,0x2fe0,0x5494,0x7bfc,0x7de0,0x9130,0x93f0,0x9600,0x9680]
for i,j in zip(edges,edges[1:]):
    regions.append([addr(i),addr(j),j-i,matches(o[i:j],v[i:j]),matches(o[i:j],b[i:j]),j-i-matches(o[i:j],b[i:j])])
save('regions.tsv','start end_exclusive bytes V7_equal V8_equal V8_different',regions)
save('diff.tsv','offset address expected actual',([hex(i),addr(i),f'{o[i]:02x}' if i<len(o) else '-',f'{b[i]:02x}' if i<len(b) else '-'] for i in range(max(len(b),len(o))) if b[i:i+1]!=o[i:i+1]))
for n,u in [('reference',o),('V7',v),('V8',b)]:
    print(n,len(u),digest(u),matches(o,u),'same-offset bytes')
print('same-offset percentage %.5f'%(100*matches(b,o)/len(o)))
print('equal full image',o==b,'first diff (0-based)',hex(first(o,b)) if o!=b else 'none')
for s in ('IMAGE','ISOLATED','OPEN'):
    print(s,sum(t[1] for t in tab if t[4]==s),'disjoint bytes')
for s in ('V7','V8_C','V8_TABLE','V8_DATA'):
    print(s,sum(t[1] for t in tab if t[4]!='OPEN' and t[3]==s),'verified disjoint bytes')
print('BSS',e.sh[e.names.index('.bss')][5])
if '--strict' in sys.argv:sys.exit(0 if o==b else 1)
