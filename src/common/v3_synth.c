#include "v3_synth.h"

#define XTAL 24000000u
#define PLL_HZ (32u * XTAL)

/* ---- LMX2572 type ---- */

/* Registers 125 down to 1. */
static const uint16_t lmx_start[125] = {
    0x2288, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x7802, 0x0000, 0x0000,
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0007, 0x4440, 0x0960, 0x0000, 0x0000, 0x0000, 0x0960, 0x38E4, 0xFFF8,
    0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x59E7, 0x4951, 0x0001,
    0xB399, 0x96A6, 0x0000, 0x0000, 0x0140, 0x0037, 0x0000, 0x000C, 0x0A40, 0x0000, 0x003F, 0x0001, 0x0081, 0xC350,
    0x0000, 0x03E8, 0x0000, 0x01F4, 0x0000, 0x1388, 0x0000, 0x00AF, 0x00A8, 0x03E8, 0x0001, 0x9001, 0x0020, 0x0000,
    0x0000, 0x0000, 0x0000, 0x0421, 0x0080, 0x0080, 0x4180, 0x03E0, 0x0300, 0x07F0, 0xC61F, 0x1FA3, 0x2400, 0x00F4,
    0x0000, 0x0000, 0x3600, 0x016E, 0x0305, 0x010A, 0x0004, 0x0010, 0x1E01, 0x05BF, 0xC3E6, 0x18A6, 0x0000, 0x0488,
    0x0002, 0x0808, 0x0624, 0x071A, 0x007C, 0x0001, 0x0409, 0x7048, 0x27B7, 0x0064, 0x00CC, 0x0080, 0x060E, 0x1820,
    0x4000, 0x5001, 0xB018, 0x10F8, 0x0004, 0x2000, 0x00B2, 0x0802, 0x30C8, 0x0A43, 0x0782, 0x0500, 0x0808,
};

uint32_t v3_lmx_init(int i)
{
    if (i == 0) return 0x002012;                     /* reset */
    if (i == 1 || i == V3_LMX_INIT_WRITES - 1) return 0x00201C;
    return (uint32_t)(127 - i) << 16 | lmx_start[i - 2];
}

int v3_lmx_off(uint32_t *w)
{
    w[0] = 0x2C00E3;
    w[1] = 0x00201C;
    return V3_LMX_OFF_WRITES;
}

/* The chip's six oscillator ranges, MHz, and where its own calibration starts at either end of each. */
static const struct {
    uint16_t from, to;
    uint8_t cap_from, cap_to;
    uint16_t amp_from, amp_to;
} lmx_core[6] = {
    {3200, 3650, 131, 19, 138, 137}, {3650, 4200, 143, 25, 162, 142}, {4200, 4650, 135, 34, 126, 114},
    {4650, 5200, 136, 25, 195, 172}, {5200, 5750, 133, 20, 190, 163}, {5750, 6400, 151, 27, 256, 204},
};

int v3_lmx_tune(uint32_t f, uint32_t *w)
{
    static const uint8_t code[8] = {0, 1, 3, 5, 7, 9, 12, 14};  /* output divider 2, 4, 8 ... 256 */
    const uint64_t top = 6400000000u;
    int k = 7;
    while (k > 0 && ((uint64_t)f << (k + 1)) > top) k--;
    uint64_t vco = (uint64_t)f << (k + 1);
    if (vco > top) vco = top;
    int c = 0;
    while (c < 5 && vco > (uint64_t)lmx_core[c].to * 1000000u) c++;
    uint64_t from = (uint64_t)lmx_core[c].from * 1000000u, span = (uint64_t)(lmx_core[c].to - lmx_core[c].from) * 1000000u;
    uint64_t in = vco > from ? vco - from : 0;
    uint32_t cap = lmx_core[c].cap_from - (uint32_t)((lmx_core[c].cap_from - lmx_core[c].cap_to) * in / span);
    uint32_t amp = lmx_core[c].amp_from - (uint32_t)((lmx_core[c].amp_from - lmx_core[c].amp_to) * in / span);
    uint32_t whole = (uint32_t)(vco / XTAL), rest = (uint32_t)(vco % XTAL);  /* the denominator is 24 million: 1 Hz steps */
    int n = 0;
    w[n++] = 0x4E0000 | (cap << 1) | 1;
    w[n++] = 0x4B0800 | (uint32_t)code[k] << 6;
    w[n++] = 0x2DC61F;
    w[n++] = 0x2B0000 | (rest & 0xFFFF);
    w[n++] = 0x2A0000 | (rest >> 16);
    w[n++] = 0x273600;
    w[n++] = c < 3 ? 0x250205 : 0x250305;
    w[n++] = 0x240000 | whole;
    w[n++] = 0x144048 | (uint32_t)(c + 1) << 11;
    w[n++] = 0x110000 | amp;
    w[n++] = 0x2C0FA3;
    w[n++] = 0x2C0AA3;                               /* output on */
    w[n++] = 0x00201C;                               /* starts the chip's calibration */
    return n;
}

/* ---- MAX2870 type ---- */

uint32_t v3_max_init(int i)
{
    static const uint32_t start[6] = {0x00400005, 0x618E0024, 0x0100800B, 0x10005EC2, 0x20004B01, 0x00008000};
    return start[i % 6];                             /* registers 5 to 0, twice */
}

/* The output divider 2^d keeps the oscillator at 3 GHz or more. */
static uint32_t max_divider(uint32_t f)
{
    uint32_t d = 0;
    while (d < 7 && ((uint64_t)f << d) < 3000000000u) d++;
    return d;
}

#define MAX_STEP 10000u                              /* the oscillator's: 24 MHz / 2400 */

int v3_max_tune(int chip, uint32_t f, uint32_t *w)
{
    uint32_t khz = f / 1000, d = max_divider(f);
    uint32_t steps = (uint32_t)((((uint64_t)f << d) + MAX_STEP / 2) / MAX_STEP);
    /* Less charge pump current from 2569 to 2784 MHz. */
    w[0] = khz >= 2569001u && khz < 2784000u ? 0x10004EC2 : 0x10005EC2;
    w[1] = 0x618E0004u | (d << 20) | (chip ? (khz < 4300000u ? 0x28 : 0x30) : (khz < 5300000u ? 0x20 : 0x30));
    w[2] = (steps / 2400) << 15 | (steps % 2400) << 3;
    return V3_MAX_TUNE_WRITES;
}

uint32_t v3_max_grid(uint32_t f)
{
    /* Where both dividers are the same their grids are too, 44.99 MHz being a whole number of steps of either;
     * where the LO's is smaller, its coarser grid is part of the signal's. */
    uint32_t d = max_divider(f + V3_IF1_HZ);
    uint64_t steps = (((uint64_t)f << d) + MAX_STEP / 2) / MAX_STEP;
    return (uint32_t)((steps * MAX_STEP + (1u << d) / 2) >> d);
}

/* ---- Si5351 ---- */

static uint32_t gcd(uint32_t a, uint32_t b)
{
    while (b) {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

/* PLL / f as a + b/c, c under 2^20. */
static void ratio(uint32_t f, uint32_t *a, uint32_t *b, uint32_t *c)
{
    *a = PLL_HZ / f;
    *b = PLL_HZ - *a * f;
    *c = f;
    if (*b) {
        uint32_t g = gcd(*b, *c);
        *b /= g;
        *c /= g;
    }
    while (*c >= 1u << 20) {
        *b >>= 1;
        *c >>= 1;
    }
}

static struct si5351_write block(uint8_t reg, uint32_t a, uint32_t b, uint32_t c, uint8_t r)
{
    uint32_t p1, p2, p3;
    if (b) si5351_params(a, b, c, &p1, &p2, &p3);
    else si5351_params(a, 0, 1, &p1, &p2, &p3);
    return (struct si5351_write){reg, 8, {(uint8_t)(p3 >> 8), (uint8_t)p3, (uint8_t)(r | ((p1 >> 16) & 3)), (uint8_t)(p1 >> 8),
                                          (uint8_t)p1, (uint8_t)(((p3 >> 12) & 0xF0) | ((p2 >> 16) & 0xF)), (uint8_t)(p2 >> 8), (uint8_t)p2}};
}
static struct si5351_write one(uint8_t reg, uint8_t v) { return (struct si5351_write){reg, 1, {v}}; }

int v3_si_init(struct si5351_write *w)
{
    int n = 0;
    w[n++] = one(3, 0xFF);
    w[n++] = (struct si5351_write){16, 3, {0x80, 0x80, 0x80}};
    w[n++] = one(183, 0xC0);
    w[n++] = block(26, 32, 0, 1, 0);                 /* both PLLs at 768 MHz */
    w[n++] = block(34, 32, 0, 1, 0);
    w[n++] = one(177, 0xA0);
    w[n++] = block(58, 104, 0, 1, 0);                /* CLK2 as the stock firmware has it */
    w[n++] = one(18, 0x6C);
    w[n++] = one(3, 0x00);
    return n;
}

int v3_si_lo2(struct si5351_write *w)
{
    uint32_t a, b, c;
    ratio(V3_LO2_HZ, &a, &b, &c);
    w[0] = block(34, 32, 0, 1, 0);
    w[1] = block(42, a, b, c, 0);
    w[2] = one(16, 0x0C);
    return 3;
}

/* The output's extra divider: f is made that many times higher first. */
static uint32_t extra(uint32_t f) { return f <= 500000 ? 64 : f <= 4000000 ? 8 : 1; }

int v3_si_low(uint32_t f, struct si5351_write *w)
{
    uint32_t a, b, c, r = extra(f);
    ratio(f * r, &a, &b, &c);
    w[0] = block(50, a, b, c, r == 64 ? 0x60 : r == 8 ? 0x30 : 0);
    w[1] = one(17, b ? 0x2C : 0x6C);
    w[2] = one(177, 0xAC);                           /* restarts the PLLs */
    w[3] = one(3, 0xFC);
    return 4;
}

int v3_si_off(struct si5351_write *w)
{
    w[0] = one(3, 0xFE);
    w[1] = (struct si5351_write){17, 3, {0x80, 0x80, 0x80}};
    return 2;
}

static double lands(uint32_t f)
{
    uint32_t a, b, c;
    ratio(f, &a, &b, &c);
    return PLL_HZ / (a + (double)b / c);
}

double v3_if_error(uint32_t f)
{
    /* IF = (f + 44.99 MHz) - signal - 44.84 MHz, the first exact. */
    double e = V3_LO2_HZ - lands(V3_LO2_HZ);
    if (f < V3_LOW_TOP_HZ) e += f - lands(f * extra(f)) / extra(f);
    return e;
}
