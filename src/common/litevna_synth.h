/* The LiteVNA 64's signal chips, both with the 24 MHz oscillator: an MS5351M below 100 MHz (CLK2 the signal, CLK0 the LO),
 * two MAX2871s from there up. The plan and the register values are AetherVNA's (GPL-3.0-or-later), measured on a LiteVNA;
 * written anew. The LO is exactly 12 kHz above the signal. */
#ifndef LITEVNA_SYNTH_H
#define LITEVNA_SYNTH_H

#include <stdbool.h>
#include <stdint.h>

#include "si5351.h"

#define LITEVNA_HIGH_HZ 100000000u

#define LITEVNA_MS_WRITES 5
/* The MS5351M on f. `last` is 0 at the start and after it was off; returns how many writes. */
int litevna_ms_tune(uint32_t f, uint32_t *last, struct si5351_write *w);
int litevna_ms_on(struct si5351_write *w);           /* 2 writes */
int litevna_ms_off(struct si5351_write *w);          /* 2 writes */

/* The MAX2871s: set up (5 words, the same for both), off (2 words), and f: R4 when `div` changed (-1 at the start) and R0,
 * for the signal and the LO. */
extern const uint32_t litevna_mx_init[5], litevna_mx_off[2];
struct litevna_mx {
    bool new_divider;
    uint32_t r4, r0[2];
};
struct litevna_mx litevna_mx_tune(uint32_t f, int *div);

/* The IF amplifier: bit 0 PB14 (three times), bit 1 PB15 (twice). */
uint8_t litevna_gain(uint32_t f);
#endif
