#include "h4_synth.h"

#define XTAL 26000000u
#define CODEC_HZ 8000000u
#define TOP 0xFFFFFFFFu

/* Up to `top`: the two outputs divided from PLL A at `n` times the crystal, or each from a PLL of its own at `n`
 * times its frequency; the harmonics used; the drive (0 to 3: 2, 4, 6, 8 mA); the codec's gain. */
struct plan {
    uint32_t top;
    bool fixed;
    uint8_t n, signal, lo, signal_drive, lo_drive, gain;
};
static const struct plan si5351[] = {
    {100000000, true, 32, 1, 1, 0, 0, 0},  {130000000, false, 8, 1, 1, 1, 1, 0},  {180000000, false, 6, 1, 1, 1, 1, 0},
    {300000100, false, 4, 1, 1, 1, 1, 0},  {460000000, false, 6, 3, 5, 1, 1, 40}, {600000000, false, 4, 3, 5, 1, 1, 40},
    {900000300, false, 4, 3, 5, 3, 1, 50}, {TOP, false, 4, 5, 7, 3, 2, 70},
};
static const struct plan ms5351[] = {
    {120000000, true, 32, 1, 1, 0, 0, 0},  {300000100, false, 4, 1, 1, 1, 1, 0},  {400000000, false, 8, 3, 5, 3, 2, 20},
    {588000000, false, 6, 3, 5, 3, 2, 20}, {900000300, false, 4, 3, 5, 3, 2, 30}, {TOP, false, 4, 5, 7, 3, 2, 60},
};
static const struct plan swc5351[] = {
    {130000000, true, 40, 1, 1, 3, 1, 0},  {300000100, false, 4, 1, 1, 3, 1, 0},  {588000000, false, 6, 3, 5, 3, 1, 0},
    {900000300, false, 4, 3, 5, 3, 1, 0},  {TOP, false, 4, 5, 7, 3, 3, 0},
};
static const struct plan *const plans[] = {si5351, ms5351, swc5351};

static struct si5351_write one(uint8_t reg, uint8_t v) { return (struct si5351_write){reg, 1, {v}}; }

/* The eight registers of a ratio (r128 + num/den) / 128, for a PLL or a divider. */
static struct si5351_write ratio(uint8_t reg, uint32_t r128, uint32_t num, uint32_t den, uint8_t top)
{
    uint32_t p1 = r128 - 512;
    return (struct si5351_write){reg, 8, {(uint8_t)(den >> 8), (uint8_t)den, (uint8_t)(top | ((p1 >> 16) & 3)), (uint8_t)(p1 >> 8),
                                          (uint8_t)p1, (uint8_t)(((den >> 12) & 0xF0) | ((num >> 16) & 0xF)), (uint8_t)(num >> 8), (uint8_t)num}};
}

/* *n / *d (below 1) as the nearest of its continued fraction's steps that fits the registers' 20 bits. */
static void nearest(uint32_t *n, uint32_t *d)
{
    const uint32_t most = (1u << 20) - 1;
    uint32_t num = *n, den = *d, p0 = 0, q0 = 1, p1 = 1, q1 = 0;
    for (;;) {
        uint32_t a;
        if (!num || (a = den / num, q1 += a * q0) > most) break;
        den -= a * num;
        p1 += a * p0;
        if (!den || (a = num / den, q0 += a * q1) > most) {
            p0 = p1;
            q0 = q1;
            break;
        }
        num -= a * den;
        p0 += a * p1;
    }
    *n = p0;
    *d = q0;
}

static void split(uint64_t over, uint32_t under, uint32_t *r128, uint32_t *num, uint32_t *den)
{
    *r128 = (uint32_t)(over / under);
    *num = (uint32_t)(over % under);
    *den = under;
    nearest(num, den);
    if (*num == *den) {
        *num = 0;
        ++*r128;
    }
}

/* Output clk from a PLL, divided by (r128 + num/den) / 128 and by 2 to the r. */
static int output(struct si5351_write *w, int clk, bool pll_b, uint32_t r128, uint32_t num, uint32_t den, uint8_t r, uint8_t drive)
{
    w[0] = ratio((uint8_t)(42 + 8 * clk), r128, num, den, (uint8_t)(r << 4 | (r128 == 512 ? 0x0C : 0)));
    w[1] = one((uint8_t)(16 + clk), (uint8_t)(drive | 0x0C | (pll_b ? 0x20 : 0) | (num ? 0 : 0x40)));
    return 2;
}
static int divided(struct si5351_write *w, int clk, bool pll_b, uint64_t pll_hz, uint32_t f, uint8_t r, uint8_t drive)
{
    uint32_t a, b, c;
    split(pll_hz << (7 - r), f, &a, &b, &c);
    return output(w, clk, pll_b, a, b, c, r, drive);
}
static struct si5351_write pll(bool b, uint64_t hz, uint32_t harmonic)
{
    uint32_t a, n, d;
    split(hz << 7, XTAL * harmonic, &a, &n, &d);
    return ratio(b ? 34 : 26, a, n, d, 0);
}

int h4_si_init(struct si5351_write *w)
{
    w[0] = one(3, 0xFF);
    w[1] = (struct si5351_write){16, 3, {0x80, 0x80, 0x80}};
    w[2] = one(183, 0x40);                           /* 6 pF at the crystal */
    w[3] = one(3, 0xF8);
    return 4;
}

struct si5351_write h4_si_reset(void) { return one(177, 0xAC); }

int h4_si_tune(uint32_t f, struct h4_state *s, struct si5351_write *w, bool *changed)
{
    const struct plan *all = plans[s->kind], *p = all;
    while (f > p->top) p++;
    *changed = p - all != s->band;
    s->band = (int8_t)(p - all);
    const uint32_t lo = f + H4_IF_HZ;
    int n = 0;
    if (p->fixed) {
        const uint8_t r = f <= 1000000 ? 4 : 0;
        const uint64_t hz = (uint64_t)XTAL * p->n;
        if (*changed) {
            w[n++] = ratio(26, p->n * 128u, 0, 1, 0);
            w[n++] = ratio(34, 32 * 128, 0, 1, 0);
            n += divided(w + n, 2, true, (uint64_t)XTAL * 32, CODEC_HZ, 0, 0);
        }
        n += divided(w + n, 0, false, hz, lo, r, p->lo_drive);
        n += divided(w + n, 1, false, hz, f, r, p->signal_drive);
    } else {
        w[n++] = pll(false, (uint64_t)lo * p->n, p->lo);
        w[n++] = pll(true, (uint64_t)f * p->n, p->signal);
        if (*changed) {
            n += output(w + n, 0, false, p->n * 128u, 0, 1, 0, p->lo_drive);
            n += output(w + n, 1, true, p->n * 128u, 0, 1, 0, p->signal_drive);
        }
        /* The codec's clock from the signal's PLL. */
        n += divided(w + n, 2, true, (uint64_t)f * p->n, CODEC_HZ * p->signal, 0, 0);
    }
    return n;
}

uint8_t h4_gain(const struct h4_state *s) { return plans[s->kind][s->band].gain; }

static const uint8_t codec[][2] = {
    {0x00, 0x00}, {0x01, 0x01},                               /* page 0, reset */
    {0x04, 0x43}, {0x05, 0x91}, {0x06, 12}, {0x07, 2880 >> 8}, {0x08, 2880 & 255},   /* PLL: 8 MHz x 12.288 */
    {0x0B, 0x82}, {0x0C, 0x84}, {0x0D, 0x00}, {0x0E, 0x40}, {0x3C, 17},              /* DAC clocks: 2, 4, 64 */
    {0x12, 0x82}, {0x13, 0x84}, {0x14, 0x40}, {0x3D, 7},      /* ADC clocks: 2, 4, 64: 192 kHz */
    {0x1B, 0x4C}, {0x1E, 0x88},                               /* 16 bits in DSP mode, clocks from here */
    {0x00, 0x01}, {0x01, 0x08}, {0x02, 0x01}, {0x0A, 0x33}, {0x3D, 0x00}, {0x47, 0x32}, {0x7B, 0x01},
    {0x34, 0x10}, {0x36, 0x10},                               /* reference: IN2 on the left channel */
    {0x00, 0x00}, {0x51, 0xC2}, {0x52, 0x00}, {0x00, 0x01},   /* ADCs on */
};

bool h4_codec_init(int i, uint8_t *reg, uint8_t *value)
{
    if (i >= (int)(sizeof codec / sizeof *codec)) return false;
    *reg = codec[i][0];
    *value = codec[i][1];
    return true;
}

void h4_codec_input(bool port2, uint8_t w[4])
{
    w[0] = port2 ? 0x40 : 0x04;                      /* IN1 or IN3 on the right channel, the other held */
    w[1] = 0;
    w[2] = port2 ? 0x10 : 0x04;
    w[3] = port2 ? 0x0C : 0xC0;
}
