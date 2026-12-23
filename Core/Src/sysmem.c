/**
 * @file    sysmem.c
 * @brief   _sbrk() for newlib malloc (classic STM32CubeIDE variant: the heap
 *          may grow up to the current stack pointer).
 *
 * Written for this project (shelly-dimmer-stm32) following STM32CubeMX
 * conventions.  It contains no Shelly-specific application logic; see the
 * assessment in docs/LICENSE_ANALYSIS.md.  License: GNU GPL version 3, see
 * LICENSE.
 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>

extern char end; /* first free byte after .bss, from the linker script */
static char *heap_end;

void *_sbrk(ptrdiff_t incr)
{
    register char *stack_ptr __asm("sp");
    char *prev_heap_end;
    if (heap_end == 0) heap_end = &end;
    prev_heap_end = heap_end;
    if (heap_end + incr > stack_ptr) {
        errno = ENOMEM;
        return (void *)-1;
    }
    heap_end += incr;
    return prev_heap_end;
}
