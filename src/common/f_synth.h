/* The original NanoVNA-F: what to write to its Si5351 (26 MHz) and its TLV320AIC3204 codec. The same tuning plan
 * and register values as its maker's published firmware (github.com/flyoob/NanoVNA-F by BH5HNU, GPL-3.0, built on
 * edy555's NanoVNA), written anew.
 *
 * The signal is on CLK1 and the signal plus 5 kHz on CLK0, the codec's two channels taking reference and
 * measurement at 48 kHz. Above 270 MHz harmonics are used: the signal's 3rd against the LO's 5th, above 810 MHz
 * the 5th against the 7th. */
#ifndef F_SYNTH_H
#define F_SYNTH_H

#include <stdbool.h>
#include <stdint.h>

#include "si5351.h"

#define F_IF_HZ 5000u
#define F_BASE_TOP_HZ 270000000u

#define F_SI_INIT_WRITES 9
int f_si_init(struct si5351_write *w);

/* The bands CLK0 and CLK1 are in, kept between frequencies; -1 at the start. */
struct f_bands {
    int8_t lo, signal;
};
#define F_TUNE_WRITES 18
/* Puts the signal on f. `changed`: a band is new, the PLLs were restarted and need 40 ms. */
int f_si_tune(uint32_t f, struct f_bands *band, struct si5351_write *w, bool *changed);

/* The codec's two amplifiers for f, in half dB: the reference's and the measurement's. */
void f_gains(uint32_t f, uint8_t *reference, uint8_t *measurement);

/* The codec's start-up: register i and its value, false after the last. F_CODEC_PAUSE is a wait of 40 ms. */
#define F_CODEC_PAUSE 0xFF
bool f_codec_init(int i, uint8_t *reg, uint8_t *value);
/* The measurement channel on port 1's reflection or port 2; the gains: 4 writes each, register and value. */
void f_codec_input(bool port2, uint8_t w[4][2]);
void f_codec_gain(uint8_t reference, uint8_t measurement, uint8_t w[4][2]);

#endif
