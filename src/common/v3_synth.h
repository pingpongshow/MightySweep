/* The NanoVNA-F V3's signal chips: what to write to them. Two kinds of board exist, with LMX2572-type or
 * MAX2870-type synthesizers. The register values and the tuning follow DipStick's driver (NANOVNA_F_V2/rf_v3.c,
 * GPL-3.0-or-later), which ran on two owners' units.
 *
 * The receiver mixes twice: synthesizer 2 runs 44.99 MHz above the signal, a second Si5351 gives 44.84 MHz, and
 * 150 kHz is left. */
#ifndef V3_SYNTH_H
#define V3_SYNTH_H

#include <stdbool.h>
#include <stdint.h>

#include "si5351.h"

#define V3_IF1_HZ 44990000u
#define V3_LO2_HZ 44840000u
#define V3_IF_HZ 150000u
#define V3_LOW_TOP_HZ 23500000u   /* below: the signal comes from the first Si5351 */

/* 24-bit words, register number first. */
#define V3_LMX_INIT_WRITES 128
#define V3_LMX_TUNE_WRITES 13
#define V3_LMX_OFF_WRITES 2
uint32_t v3_lmx_init(int i);                        /* word i of the start-up, for both chips */
int v3_lmx_off(uint32_t *w);
int v3_lmx_tune(uint32_t f, uint32_t *w);

/* 32-bit words. */
#define V3_MAX_INIT_WRITES 12
#define V3_MAX_TUNE_WRITES 3
uint32_t v3_max_init(int i);
int v3_max_tune(int chip, uint32_t f, uint32_t *w);   /* chip 0: the signal, 1: the LO */
/* The nearest frequency at which both MAX2870s land exactly, f and f + 44.99 MHz: their step is 10 kHz at
 * 3 to 6 GHz, divided down like the rest. */
uint32_t v3_max_grid(uint32_t f);

/* The Si5351s (24 MHz): both start alike; the first gives the low signal on CLK1, the second 44.84 MHz on CLK0. */
#define V3_SI_INIT_WRITES 9
int v3_si_init(struct si5351_write *w);
int v3_si_lo2(struct si5351_write *w);              /* 3 writes */
int v3_si_low(uint32_t f, struct si5351_write *w);  /* 4 writes */
int v3_si_off(struct si5351_write *w);              /* 2 writes: CLK1 and CLK2 off */
/* How far the two Si5351s leave the IF from 150 kHz at f, in Hz (their dividers are rounded). */
double v3_if_error(uint32_t f);

#endif
