#!/usr/bin/env python3
"""Source provenance / licensing classification of the firmware image.

Inputs (private tree): FUNCTION_COVERAGE.tsv (per-function comparison
against the reference image) and build/firmware.map (link map).
Outputs: docs/FUNCTION_LICENSING.tsv and a statistics table on stdout
(markdown), used in docs/SOURCE_PROVENANCE.md.

The TSV keeps the column layout that tools/libmatch.py --expect reads
(column 1 reference address, column 3 symbol), so it doubles as the address
table for tools/verify_cleared.sh.

Only facts about the image (addresses, sizes, our own symbol names) and our
classification are written; nothing is copied from the image.
"""
import collections
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

# Categories (docs/SOURCE_PROVENANCE.md, section 2)
ST_HAL = 'ST HAL'
CMSIS = 'CMSIS'
GCC_RT = 'GCC runtime'
NEWLIB = 'Newlib'
INDEP = 'Independently developed'
SHELLY = 'Reconstructed Shelly-specific'
UNRES = 'Unresolved'

LIC = {
    ST_HAL: 'BSD-3-Clause (STMicroelectronics, HAL 1.7.3 License.md and file headers)',
    CMSIS: 'BSD-3-Clause file headers / Apache-2.0 package License.md (CMSIS Device F0 2.3.4); Apache-2.0 (CMSIS Core 5.4.0)',
    GCC_RT: 'GPL-3.0 with GCC Runtime Library Exception 3.1 (GNU Arm Embedded 10-2020-q4)',
    NEWLIB: 'newlib licences (Red Hat / BSD-style; libm: Sun Microsystems fdlibm notice) per toolchain license.txt',
    INDEP: 'GPL-3.0 (this project); CubeMX-style structure, see LICENSE_ANALYSIS.md',
    SHELLY: 'none established (expresses Shelly / Allterco firmware)',
    UNRES: 'none established',
}
STATUS = {
    ST_HAL: 'cleared', CMSIS: 'cleared', GCC_RT: 'cleared', NEWLIB: 'cleared',
    INDEP: 'cleared (assessment, no Shelly-protectable expression identified)',
    SHELLY: 'unresolved', UNRES: 'unresolved',
}

# Application functions from Core/ that contain only STM32CubeMX-pattern
# hardware configuration (HAL calls with configuration values), standard
# template bodies or trivial wrappers, and no Shelly-specific state or logic.
CUBEMX_CLEARED = {
    'read_pb7': 'trivial HAL_GPIO_ReadPin wrapper (pin = board fact)',
    'read_pb2': 'trivial HAL_GPIO_ReadPin wrapper (pin = board fact)',
    'MX_GPIO_Init': 'CubeMX pattern: GPIO/EXTI configuration values only',
    'MX_DMA_Init': 'CubeMX pattern: DMA clock + NVIC',
    'MX_TIM1_Init': 'CubeMX pattern: timer configuration values only',
    'MX_TIM2_Init': 'CubeMX pattern: timer configuration values only',
    'MX_TIM3_Init': 'CubeMX pattern: timer configuration values only',
    'MX_TIM14_Init': 'CubeMX pattern + HAL macros starting the timer',
    'MX_TIM16_Init': 'CubeMX pattern: timer configuration values only',
    'MX_TIM15_Init': 'CubeMX pattern: timer configuration values only',
    'MX_USART1_UART_Init': 'CubeMX pattern: UART configuration values only',
    'SystemClock_Config': 'CubeMX pattern: clock tree configuration values only',
    'Error_Handler': 'CubeMX template: empty body',
    'HAL_MspInit': 'CubeMX template',
    'HAL_ADC_MspInit': 'CubeMX pattern: pins/DMA configuration values only',
    'HAL_TIM_Base_MspInit': 'CubeMX pattern: clocks/NVIC configuration values only',
    'HAL_UART_MspInit': 'CubeMX pattern: pins/NVIC configuration values only',
    'NMI_Handler': 'CubeMX template', 'HardFault_Handler': 'CubeMX template',
    'SVC_Handler': 'CubeMX template', 'PendSV_Handler': 'CubeMX template',
    'SysTick_Handler': 'CubeMX template (HAL_IncTick)',
    'EXTI2_3_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'EXTI4_15_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'DMA1_Channel1_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'TIM2_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'TIM3_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'TIM14_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'TIM15_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'TIM16_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    'USART1_IRQHandler': 'CubeMX template (HAL IRQ dispatch)',
    '_sbrk': 'standard newlib/CubeIDE _sbrk pattern (heap up to SP)',
}
UNRESOLVED = {
    'MX_ADC_Init': 'CubeMX pattern, but also stores the ADC calibration factor in '
                   'Shelly-specific state (adc_calibration)',
}


def classify(obj, source, symbol):
    if source.startswith('vendor STM32F0 HAL'):
        return ST_HAL, 'library comparison: EXACT against HAL 1.7.3 compiled -Og'
    if 'CMSIS' in source:
        return CMSIS, 'unmodified CMSIS Device F0 2.3.4 template'
    if 'newlib' in source:
        return NEWLIB, 'library comparison: EXACT against toolchain libc_nano/libm'
    if source.startswith('toolchain'):
        return GCC_RT, 'library comparison: EXACT against toolchain libgcc.a'
    if source.startswith('Core/'):
        if symbol in CUBEMX_CLEARED:
            return INDEP, CUBEMX_CLEARED[symbol]
        if symbol in UNRESOLVED:
            return UNRES, UNRESOLVED[symbol]
        return SHELLY, 'decompilation-guided reconstruction of Shelly application logic'
    raise SystemExit(f'unclassified: {obj} {source} {symbol}')


def map_objects(path):
    """Loaded bytes per (output section, object path) from the link map."""
    loaded = {'.isr_vector', '.text', '.rodata', '.init_array', '.fini_array', '.data'}
    out = collections.Counter()
    cur = None
    pending = None
    for line in open(path):
        m = re.match(r'^(\.[A-Za-z_]+)\s+0x[0-9a-f]+\s+0x[0-9a-f]+', line)
        if m:
            cur = m.group(1) if m.group(1) in loaded else None
            continue
        if re.match(r'^\.[A-Za-z_]+\s*$', line):
            cur = None
            continue
        if cur is None:
            continue
        if line.startswith(' *fill*'):
            f = line.split()
            out[(cur, '*fill*')] += int(f[2], 16)
            continue
        m = re.match(r'^ (\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$', line)
        if m:
            out[(cur, m.group(4).strip())] += int(m.group(3), 16)
            pending = None
            continue
        m = re.match(r'^ (\.\S+)\s*$', line)
        if m:
            pending = m.group(1)
            continue
        m = re.match(r'^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$', line)
        if m and pending:
            out[(cur, m.group(3).strip())] += int(m.group(2), 16)
            pending = None
    return out


def object_category(path, section):
    p = path.replace('\\', '/')
    if path == '*fill*':
        return 'alignment fill'
    name = pathlib.Path(p).name
    if name in ('stm32f0xx_it.o', 'stm32f0xx_hal_msp.o', 'sysmem.o'):
        return INDEP
    if name in ('main.o', 'dimmer.o', 'uart_protocol.o', 'adc_measurement.o', 'soft_timer.o'):
        return SHELLY  # data of these objects; per-function split is in the TSV
    if p == 'linker stubs':
        return 'alignment fill'
    if 'stm32f0xx-hal-driver' in p or '/stm32f0xx_hal' in p and 'Core' not in p:
        return ST_HAL
    if 'cmsis-device' in p or 'startup_stm32' in p or 'system_stm32' in p:
        return CMSIS
    if 'libgcc.a' in p or re.search(r'crt(i|n|begin|end)\.o', p):
        return GCC_RT
    if 'libc_nano.a' in p or 'libm.a' in p or 'libc.a' in p or 'crt0.o' in p:
        return NEWLIB
    name = pathlib.Path(p).name
    if name in ('stm32f0xx_it.o', 'stm32f0xx_hal_msp.o', 'sysmem.o'):
        return INDEP
    if name in ('main.o', 'dimmer.o', 'uart_protocol.o', 'adc_measurement.o', 'soft_timer.o'):
        return SHELLY  # data of these objects; per-function split is in the TSV
    if p.startswith('build/') and 'hal' in name:
        return ST_HAL
    return 'unknown:' + p


def main():
    rows = []
    for line in open(ROOT / 'FUNCTION_COVERAGE.tsv'):
        f = line.rstrip('\n').split('\t')
        if f[0] == 'address':
            continue
        addr, size, obj, sec, syms, matched, state, source = f[:8]
        sym = syms.split(',')[0]
        if state != 'EXACT':
            continue  # PART rows: overridden weak defaults / unlinked duplicates
        cat, why = classify(obj, source, sym)
        published = {
            ST_HAL: 'yes (vendor/)', CMSIS: 'yes (vendor/)',
            GCC_RT: 'no (toolchain download)', NEWLIB: 'no (toolchain download)',
            INDEP: 'yes', SHELLY: 'yes (owner decision 2026-12-23, rights unresolved)', UNRES: 'yes (owner decision 2026-12-23, rights unresolved)'}[cat]
        src = source if source.startswith('Core/') else source
        rows.append((addr, int(size), syms, obj, src, cat, LIC[cat], STATUS[cat], published, why))
    rows.sort()
    with open(ROOT / 'docs/FUNCTION_LICENSING.tsv', 'w') as out:
        out.write('reference\tsize\tsymbol\tobject\tsource\tcategory\tlicence\tstatus\tpublished\tevidence\n')
        for r in rows:
            out.write('\t'.join(str(x) for x in r) + '\n')

    fn = collections.Counter()
    fb = collections.Counter()
    for r in rows:
        fn[r[5]] += 1
        fb[r[5]] += r[1]

    # Whole image.  Code bytes of library objects come from the link map
    # (this includes CRT objects and the startup Default_Handler, which have
    # no row in the function table); code bytes of Core/ objects are split
    # per function with the table.  Other loaded sections (vector table,
    # rodata, init/fini arrays, data) come from the map.
    cb = collections.Counter()   # code bytes per category
    mb = collections.Counter()   # non-code bytes per category
    for (sec, path), n in map_objects(ROOT / 'build/firmware.map').items():
        cat = object_category(path, sec)
        if sec == '.text':
            if cat in (INDEP, SHELLY):
                continue  # from the per-function table below
            cb[cat] += n
        else:
            mb[cat] += n
    for k in (INDEP, SHELLY, UNRES):
        cb[k] += fb.get(k, 0)
    text_fn = sum(cb.values())
    img = {k: cb.get(k, 0) + mb.get(k, 0) for k in set(cb) | set(mb)}
    total = sum(img.values())
    fb = cb

    order = [ST_HAL, CMSIS, GCC_RT, NEWLIB, INDEP, SHELLY, UNRES, 'alignment fill']
    order += sorted(k for k in img if k not in order)
    print(f'| Category | Functions | % | Code bytes | % of code | Image bytes (code + data) | % of image |')
    print('|---|---:|---:|---:|---:|---:|---:|')
    for k in order:
        if k not in img and k not in fn:
            continue
        print(f'| {k} | {fn.get(k, 0)} | {100 * fn.get(k, 0) / sum(fn.values()):.1f} | '
              f'{fb.get(k, 0)} | {100 * fb.get(k, 0) / text_fn:.1f} | {img.get(k, 0)} | {100 * img.get(k, 0) / total:.1f} |')
    print(f'| **Total** | {sum(fn.values())} | 100 | {text_fn} | 100 | {total} | 100 |')
    print(f'\nImage size check: {total} bytes')
    print(f'\nnon-code bytes by category: {dict(mb)}', file=sys.stderr)


if __name__ == '__main__':
    main()
