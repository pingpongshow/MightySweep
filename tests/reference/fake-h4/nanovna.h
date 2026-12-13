#pragma once
/* Stands in for NanoVNA-D's own nanovna.h: what its si5351.c and tlv320aic3204.c take from it, with the H4's values. */
#define NANOVNA_F303
#define XTALFREQ 26000000U
#define AUDIO_CLOCK_REF 8000000U
#define AUDIO_ADC_FREQ 192000
#define IF_OFFSET 12000
#define US2ST(us) (us)
#define DELAY_BAND_1_2 100
#define DELAY_BAND_3_4 120
#define DELAY_BANDCHANGE 2000
#define DELAY_CHANNEL_CHANGE 100
#define DELAY_RESET_PLL_BEFORE 0
#define DELAY_RESET_PLL_AFTER 4000
typedef int16_t audio_sample_t;
struct { uint32_t _xtal_freq, _harmonic_freq_threshold; uint8_t _band_mode; } config = {XTALFREQ, 300000100U, 0};
bool i2c_transfer(uint8_t addr, const uint8_t *w, size_t wn);
void chThdSleepMicroseconds(int us);
void chThdSleepMilliseconds(int ms);
void tlv320aic3204_set_gain(uint8_t l, uint8_t r);
