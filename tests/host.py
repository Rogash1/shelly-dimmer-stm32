"""Run extracted production C bodies against deterministic host fixtures."""
import re, subprocess, tempfile
from pathlib import Path
P=Path(__file__).resolve().parent
src='\n'.join((P.parent/'Core'/'Src'/name).read_text() for name in ['main.c','dimmer.c','uart_protocol.c','adc_measurement.c','soft_timer.c'])
def body(name):
    m=re.search(r'^\w+ '+name+r'\([^)]*\)\s*\{',src,re.M)
    level=1
    for i in range(m.end(),len(src)):
        level+=(src[i]=='{')-(src[i]=='}')
        if not level: return src[m.start():i+1]
    raise ValueError(name)
# simple object-like constants (#define NAME value) used by the extracted bodies
consts='\n'.join(l for f in ['Core/Src/uart_protocol.c','Core/Inc/soft_timer.h']
                 for l in (P.parent/f).read_text().splitlines() if re.match(r'#define [A-Z_]+ +\S',l))
names='uart_rx_reset uart_rx_byte software_timer_ready calibration_max adc_max adc_mean adc_accumulate dimmer_set fade_clear fade_update'.split()
with tempfile.TemporaryDirectory() as d:
    code=(P/'host.c.in').read_text().replace('/* FUNCTIONS */',consts+'\n'+'\n'.join(map(body,names)))
    path=Path(d)/'host.c'
    path.write_text(code)
    for opt in ['-O0','-O2']:
        subprocess.run(['gcc','-std=c11',opt,'-Wall','-Wextra','-Werror',str(path),'-o',str(path.with_suffix(''))],check=True)
        subprocess.run([str(path.with_suffix(''))],check=True)
        print(opt,'PASS',', '.join(names))
