#!/usr/bin/env python3
"""Turn results/funcstate.tsv into FUNCTION_COVERAGE.tsv with provenance/notes."""
import sys
src = {'main.o':'Core/Src/main.c','dimmer.o':'Core/Src/dimmer.c','uart_protocol.o':'Core/Src/uart_protocol.c',
       'adc_measurement.o':'Core/Src/adc_measurement.c','soft_timer.o':'Core/Src/soft_timer.c',
       'stm32f0xx_hal_msp.o':'Core/Src/stm32f0xx_hal_msp.c','stm32f0xx_it.o':'Core/Src/stm32f0xx_it.c','sysmem.o':'Core/Src/sysmem.c',
       'system_stm32f0xx.o':'vendor CMSIS Device 2.3.4 template','startup_stm32f051x8.o':'vendor CMSIS startup (gcc)'}
rows = [l.rstrip('\n').split('\t') for l in open('results/funcstate.tsv')]
out = open('FUNCTION_COVERAGE.tsv','w')
out.write('address\tsize\tobject\tsection\tsymbols\tmatched_bytes\tstate\tsource\tnote\n')
for o,sec,syms,size,addr,m,st in sorted(rows,key=lambda r:r[4]):
    s = src.get(o) or ('vendor STM32F0 HAL 1.7.3' if o.startswith('stm32f0xx_hal') else
         'toolchain libgcc.a (GCC 10.2.1)' if o.startswith('_') or o in('crtbegin.o','crtend.o') else
         'toolchain newlib-nano 3.3 (libc_nano/libm)' if o.startswith('lib_a-') else 'toolchain')
    note=''
    if st=='PART' and size=='2': note='weak default overridden by strong definition; matcher compares the strong symbol address, image bytes are identical'
    if o=='lib_a-s_scalbn.o' and st=='PART': note='duplicate libc_nano copy, not linked (libm copy is EXACT)'
    out.write('\t'.join([addr,size,o,sec,syms,m,st,s,note])+'\n')
