#include "litevna_synth.h"

static void block(struct si5351_write *w, uint8_t reg, uint32_t a, uint32_t b, uint32_t c, uint8_t r_code)
{
    uint32_t p1, p2, p3;
    si5351_params(a, b, c, &p1, &p2, &p3);
    *w = (struct si5351_write){reg, 8, {(uint8_t)(p3 >> 8), (uint8_t)p3, (uint8_t)(r_code << 4 | (p1 >> 16 & 3)), (uint8_t)(p1 >> 8), (uint8_t)p1,
                                        (uint8_t)((p3 >> 12 & 0xF0) | (p2 >> 16 & 15)), (uint8_t)(p2 >> 8), (uint8_t)p2}};
}

/* Each output its own PLL, whose ratio to the 24 MHz is a whole number of millionths, over an even divider d and the
 * output's r: the PLL's steps are 24 Hz, and the LO is 500 of them, times d and r, above the signal. */
#define MILLION 1000000u
#define STEP 24u

int litevna_ms_tune(uint32_t f, uint32_t *last, struct si5351_write *w)
{
    uint32_t d = 0, r = 1;
    uint8_t code = 0;
    for (; code < 8; code++) {
        r = 1u << code;
        d = 900000000u / (f * r) & ~1u;
        if (d > 2048) continue;
        if (d >= 8 && (uint64_t)f * r * d >= 600000000u) break;
    }
    if (code == 8) return 0;
    uint64_t u = ((uint64_t)f * r * d + STEP / 2) / STEP, lo = u + 500ull * d * r;
    int n = 0;
    block(&w[n++], 26, (uint32_t)(u / MILLION), (uint32_t)(u % MILLION), MILLION, 0);
    block(&w[n++], 34, (uint32_t)(lo / MILLION), (uint32_t)(lo % MILLION), MILLION, 0);
    if (*last != (d << 8 | r)) {
        block(&w[n++], 42, d, 0, 1, code);
        block(&w[n++], 58, d, 0, 1, code);
        *last = d << 8 | r;
    }
    w[n++] = (struct si5351_write){177, 1, {0xA0}};
    return n;
}

int litevna_ms_on(struct si5351_write *w)
{
    w[0] = (struct si5351_write){16, 3, {0x6C, 0x80, 0x4C}};
    w[1] = (struct si5351_write){3, 1, {0xFA}};
    return 2;
}

int litevna_ms_off(struct si5351_write *w)
{
    w[0] = (struct si5351_write){3, 1, {0xFF}};
    w[1] = (struct si5351_write){16, 3, {0x80, 0x80, 0x80}};
    return 2;
}

/* ---- MAX2871: R = 1, M = 4000, the divider outside the loop ---- */

#define MODULUS 4000u
#define R4(div, on) (3u << 29 | 1u << 24 | 1u << 23 | (uint32_t)(div) << 20 | 0xE0u << 12 | (on) << 5 | 4u)
#define R2 (1u << 14 | 7u << 9 | 1u << 6 | 2u)

const uint32_t litevna_mx_init[5] = {0x00400005, R4(0, 1u), 0x0000000B, R2, 1u << 29 | 1u << 15 | MODULUS << 3 | 1u};
const uint32_t litevna_mx_off[2] = {R4(0, 0u), R2 | 1u << 5};

struct litevna_mx litevna_mx_tune(uint32_t f, int *div)
{
    struct litevna_mx m = {0};
    int d = 0;
    while (d < 7 && (uint64_t)f << d < 3000000000u) d++;
    m.new_divider = d != *div;
    *div = d;
    m.r4 = R4(d, 1u);
    uint64_t u = (((uint64_t)f << d) + 3000) / 6000; /* the VCO in steps of 6 kHz */
    for (int i = 0; i < 2; i++, u += 2ull << d) m.r0[i] = (uint32_t)(u / MODULUS) << 15 | (uint32_t)(u % MODULUS) << 3;
    return m;
}

uint8_t litevna_gain(uint32_t f) { return f < LITEVNA_HIGH_HZ ? 0 : f < 2800000000u ? 2 : 1; }
