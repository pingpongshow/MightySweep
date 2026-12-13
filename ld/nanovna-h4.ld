/* NanoVNA-H4: from the start of the flash, below the calibrations at 0x0802A000 (src/common/flash_window.h): 172 032
 * bytes. Of its 40 KB of RAM only 32 are used: what an H4 with the smaller chip (STM32F303CB) is sure to have. The
 * 8 KB only the processor can reach (no DMA) hold the sweep. */

MEMORY
{
    rom (rx) : ORIGIN = 0x08000000, LENGTH = 168K
    ram (rwx) : ORIGIN = 0x20000000, LENGTH = 32K
    ccm (rw) : ORIGIN = 0x10000000, LENGTH = 8K
}

SECTIONS
{
    .ccm (NOLOAD) : {
        _ccm = .;
        *(.ccm*)
        . = ALIGN(4);
        _eccm = .;
    } >ccm
}

INCLUDE cortex-m-generic.ld
