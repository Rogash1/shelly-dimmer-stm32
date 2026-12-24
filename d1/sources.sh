# Shared by build.sh and the analysis tools: compiler options and the object
# order of the original link (HAL, application, startup).
h=../vendor/stm32f0xx-hal-driver-1.7.3
d=../vendor/cmsis-device-f0-2.3.3
c=../vendor/cmsis-core-5.4.0_cm0/Core/Include
arch=(-mcpu=cortex-m0 -mthumb)
opts=("${arch[@]}" -Og -g -DSTM32F031x6 -DUSE_HAL_DRIVER -ICore/Inc -I"$h/Inc" -I"$d/Include" -I"$c" -ffunction-sections -fdata-sections)
app=(Core/Src/{main,uart_protocol,dimmer,stm32f0xx_hal_msp,stm32f0xx_it}.c)
sources=(
  "$h"/Src/stm32f0xx_hal_{cortex,dma,gpio,rcc_ex,rcc,tim_ex,tim,uart_ex,uart}.c
  "$h"/Src/stm32f0xx_hal.c
  "${app[@]}"
  "$d"/Source/Templates/system_stm32f0xx.c
  Core/Src/soft_timer.c
  "$d"/Source/Templates/gcc/startup_stm32f031x6.s
)
# Per-file flags.  dimmer.c: -ftrack-macro-expansion=0, the same documented
# assumption as for the Dimmer 2 (calibration_map(), LOADPTS; see README.md).
src_flags() { case "$1" in */dimmer.c) echo -ftrack-macro-expansion=0;; esac; }
