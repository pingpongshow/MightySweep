#include "hmc830.h"

#define XTAL 24000000u

int hmc830_setup(struct hmc830_write *w)
{
    static const struct hmc830_write setup[HMC830_SETUP_WRITES] = {
        {0x01, 0x000001}, {0x02, 0x000001},                    /* enabled; reference divider 1 */
        {0x05, 0x00E090}, {0x05, 0x000898}, {0x05, 0x000000},  /* the output stage, behind register 5 */
        {0x06, 0x000F4A}, {0x07, 0x000CCD}, {0x08, 0xC1BEFF}, {0x09, 0x00376E},
        {0x0A, 0x002046}, {0x0B, 0x07C061}, {0x0F, 0x000081},
    };
    for (int i = 0; i < HMC830_SETUP_WRITES; i++) w[i] = setup[i];
    return HMC830_SETUP_WRITES;
}

/* The oscillator runs at 1.5 to 3 GHz; the output divider is 1 or an even number up to 62. */
static void plan(uint32_t f, uint32_t *divider, uint32_t *whole, uint32_t *fraction)
{
    uint32_t k = 3000000000u / f;
    *divider = k < 2 ? 1 : k > 62 ? 62 : k & ~1u;
    uint32_t vco = f * *divider;
    *whole = vco / XTAL;
    *fraction = (uint32_t)(((uint64_t)(vco % XTAL) << 24) / XTAL);
}

int hmc830_tune(uint32_t f, struct hmc830_write *w)
{
    if (f > 3001000000u) f = 3001000000u;
    if (f < 25000000u) f = 25000000u;
    uint32_t d, whole, fraction;
    plan(f, &d, &whole, &fraction);
    int n = hmc830_setup(w);
    w[n++] = (struct hmc830_write){0x05, 0x10 | (d < 3 ? 0x8000u : 0) | (d << 7) | (3u << 13)};  /* divider, full level */
    w[n++] = (struct hmc830_write){0x05, 0};
    w[n++] = (struct hmc830_write){0x03, whole};
    w[n++] = (struct hmc830_write){0x04, fraction};
    return n;
}

double hmc830_error(uint32_t f)
{
    uint32_t d, whole, fraction;
    plan(f, &d, &whole, &fraction);
    /* The fraction is rounded down: what is left of vco, in units of XTAL / 2^24, over the divider. */
    uint64_t exact = (uint64_t)(f * d % XTAL) << 24;
    return -(double)(exact - (uint64_t)fraction * XTAL) / 16777216.0 / d;
}
