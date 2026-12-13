/* LiteVNA 64: after its 16 KB bootloader, below the calibrations at 0x08048800 (src/common/flash_window.h). The last two
 * words of the RAM are the bootloader's: one there tells it to stay (src/target/v2/board.c). */

MEMORY
{
    rom (rx) : ORIGIN = 0x08004000, LENGTH = 274K
    ram (rwx) : ORIGIN = 0x20000000, LENGTH = 96K - 8
}

INCLUDE cortex-m-generic.ld
