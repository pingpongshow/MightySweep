/* The two HMC830-type synthesizers of the NanoVNA-F V2 Rev.D, on the pins where Rev.C has its ADF4350s.
 * The register values are those DipStick sends (NANOVNA_F_V2/rf.c, GPL-3.0-or-later), found working on Rev.D
 * units by its authors. This module only works out what to write; the board does the writing. */
#ifndef HMC830_H
#define HMC830_H

#include <stdint.h>

struct hmc830_write {
    uint8_t reg;
    uint32_t value;
};

#define HMC830_SETUP_WRITES 12
#define HMC830_TUNE_WRITES (HMC830_SETUP_WRITES + 4)
#define HMC830_OUTPUT_REG 0x05
#define HMC830_OUTPUT_ON 0xF88u
#define HMC830_OUTPUT_OFF 0x008u

/* The start-up registers; `w` takes HMC830_SETUP_WRITES. */
int hmc830_setup(struct hmc830_write *w);
/* What puts a chip on f (25 MHz to 3.001 GHz), start-up registers first: HMC830_TUNE_WRITES. */
int hmc830_tune(uint32_t f, struct hmc830_write *w);
/* How far that lands from f, in Hz: the fraction has 24 bits. */
double hmc830_error(uint32_t f);

#endif
