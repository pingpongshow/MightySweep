/* The NanoVNA-H4: what to write to its Si5351 (26 MHz) and its TLV320AIC3204 codec. The tuning plan, gains and
 * register values are those of NanoVNA-D (github.com/DiSlord/NanoVNA-D, GPL-3.0-or-later, built on edy555's
 * NanoVNA), which H4s run; written anew.
 *
 * The signal is on CLK1, the signal plus 12 kHz on CLK0, and 8 MHz for the codec on CLK2. The codec samples
 * reference and measurement at 192 kHz and gives the processor the clocks. Above 300 MHz harmonics are used: the
 * signal's 3rd against the LO's 5th, above 900 MHz the 5th against the 7th. */
#ifndef H4_SYNTH_H
#define H4_SYNTH_H

#include <stdbool.h>
#include <stdint.h>

#include "si5351.h"

#define H4_IF_HZ 12000u

#define H4_SI_INIT_WRITES 4
int h4_si_init(struct si5351_write *w);

/* What the chip was last set to; {0, -1} at the start. kind: 0 Si5351, 1 MS5351, 2 SWC5351. */
struct h4_state {
    uint8_t kind;
    int8_t band;
};
#define H4_TUNE_WRITES 10
/* Puts the signal on f (50 kHz to 1.5 GHz). `changed`: another band; 4 ms after the writes the PLLs are to be reset
 * (h4_si_reset), and 2 ms later the signal is there. Otherwise it is after 0.12 ms. */
int h4_si_tune(uint32_t f, struct h4_state *s, struct si5351_write *w, bool *changed);
struct si5351_write h4_si_reset(void);
/* The codec's gain for both channels in the band s is in, in half dB. */
uint8_t h4_gain(const struct h4_state *s);

/* The codec's start-up: register i and its value, false after the last. It stays on page 1. */
bool h4_codec_init(int i, uint8_t *reg, uint8_t *value);
/* From register 0x37: the measurement channel on port 1's reflection or port 2. */
void h4_codec_input(bool port2, uint8_t w[4]);
/* From register 0x3B: both gains. */
#define H4_CODEC_INPUT 0x37
#define H4_CODEC_GAIN 0x3B

#endif
