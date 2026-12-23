# Application sources in link order (sourced by build.sh and the analysis tools).
app_a=(Core/Src/watchdog.c Core/Src/main.c Core/Src/adc.c Core/Src/dimmer.c Core/Src/config.c Core/Src/output.c Core/Src/stes_api.c Core/Src/stes.c)
app_b=(Core/Src/phase.c)
app_c=(Core/Src/uart.c)
# Groups B and C were built without inlining (static helpers called once stay
# separate functions in the reference); see docs/LAYOUT.md.
app_bc_flags=(-fno-inline)
# Extra compiler options for one source file.
src_flags() {
  local f
  for f in "${app_b[@]}" "${app_c[@]}"; do [ "$f" = "$1" ] && { echo "${app_bc_flags[*]}"; return; }; done
  return 0
}
