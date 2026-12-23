"""Compare the recovered and linked Thumb code with original addresses for one symbol."""
import csv,difflib,subprocess,sys
from pathlib import Path
p=Path(__file__).resolve().parents[1]
if len(sys.argv)!=2:sys.exit('usage: python3 tools/detail.py SYMBOL')
with (p/'results/functions.tsv').open() as f:
    rows=list(csv.DictReader(f,delimiter='\t'))
r=next((x for x in rows if x['symbol']==sys.argv[1]),None)
if not r or not r['linked'] or not int(r['size']):sys.exit('No sized symbol. See results/functions.tsv')
a=int(r['reference'],16); b=int(r['linked'],16)
end=next((int(x['reference'],16) for x in rows if int(x['reference'],16)>a),a+int(r['size']))
def dump(path,start,stop):
    args=[str(p/'toolchain/bin/arm-none-eabi-objdump'),'-D','-b','binary','-marm','-Mforce-thumb',
          '--adjust-vma=0x08000000','--start-address='+hex(start),'--stop-address='+hex(stop),str(path)]
    return [s.split(':',1)[1].strip() for s in subprocess.check_output(args,text=True).splitlines() if s.startswith(' ') and ':' in s]
print(r)
print('Raw Thumb decode, including possible literal pools and alignment. The next Ghidra entry is a provisional boundary.')
for line in difflib.unified_diff(dump(p/'reference/stm_from_SHDM-2_v1.14.0.bin',a,end),
                                  dump(p/'build/firmware.bin',b,b+int(r['size'])),
                                  fromfile='reference '+hex(a),tofile='candidate '+hex(b),lineterm=''):
    print(line)
