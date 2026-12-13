#include "f_synth.h"

#define XTAL 26000000u
#define PLL_HZ (32u * XTAL)   /* 832 MHz */
enum { PLL_A, PLL_B };
#define DRIVE_2MA 0
#define DRIVE_8MA 3

static uint32_t gcd(uint32_t a, uint32_t b)
{
    while (b) {
        uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static void reduce(uint32_t *b, uint32_t *c)
{
    uint32_t g = gcd(*b, *c);
    *b /= g;
    *c /= g;
    while (*c >= 1u << 20) {
        *b >>= 1;
        *c >>= 1;
    }
}

static struct si5351_write one(uint8_t reg, uint8_t v) { return (struct si5351_write){reg, 1, {v}}; }

static struct si5351_write block(uint8_t reg, uint32_t p1, uint32_t p2, uint32_t p3, uint8_t top)
{
    return (struct si5351_write){reg, 8, {(uint8_t)(p3 >> 8), (uint8_t)p3, (uint8_t)(top | ((p1 >> 16) & 3)), (uint8_t)(p1 >> 8),
                                          (uint8_t)p1, (uint8_t)(((p3 >> 12) & 0xF0) | ((p2 >> 16) & 0xF)), (uint8_t)(p2 >> 8), (uint8_t)p2}};
}

static struct si5351_write pll(int which, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t p1, p2, p3;
    si5351_params(a, b, b ? c : 1, &p1, &p2, &p3);
    return block(which == PLL_A ? 26 : 34, p1, p2, p3, 0);
}

/* An output's divider a + b/c and its control byte. */
static int output(struct si5351_write *w, int clk, int from, uint32_t a, uint32_t b, uint32_t c, uint8_t extra, uint8_t drive)
{
    uint32_t p1 = 0, p2 = 0, p3 = 1;
    if (a != 4) si5351_params(a, b, b ? c : 1, &p1, &p2, &p3);
    w[0] = block((uint8_t)(42 + 8 * clk), p1, p2, p3, (uint8_t)(extra | (a == 4 ? 0x0C : 0)));
    w[1] = one((uint8_t)(16 + clk), (uint8_t)(drive | 0x0C | (from == PLL_B ? 0x20 : 0) | (b == 0 ? 0x40 : 0)));
    return 2;
}

/* f from a PLL left where it is. */
static int divided(struct si5351_write *w, int clk, int from, uint32_t pll_hz, uint32_t f, uint8_t extra, uint8_t drive)
{
    uint32_t a = pll_hz / f, b = pll_hz - a * f, c = f;
    reduce(&b, &c);
    return output(w, clk, from, a, b, c, extra, drive);
}

/* f from a PLL of its own at d times f. */
static int tuned(struct si5351_write *w, int clk, int from, uint32_t f, uint32_t d, uint8_t drive)
{
    uint32_t a = f * d / XTAL, b = f * d - a * XTAL, c = XTAL;
    reduce(&b, &c);
    w[0] = pll(from, a, b, c);
    return 1 + output(w + 1, clk, from, d, 0, 1, 0, drive);
}

int f_si_init(struct si5351_write *w)
{
    int n = 0;
    w[n++] = one(3, 0xFF);
    w[n++] = (struct si5351_write){16, 3, {0x80, 0x80, 0x80}};
    w[n++] = one(183, 0x80);                         /* 8 pF at the crystal */
    w[n++] = pll(PLL_A, 32, 0, 1);
    w[n++] = pll(PLL_B, 32, 0, 1);
    w[n++] = one(177, 0xA0);
    /* CLK2: 8 MHz, unused; the maker's start-up has it. */
    n += output(w + n, 2, PLL_B, 104, 0, 1, 0, DRIVE_2MA);
    w[n++] = one(3, 0x00);
    return n;
}

int f_si_tune(uint32_t f, struct f_bands *band, struct si5351_write *w, bool *changed)
{
    uint32_t lo = f + F_IF_HZ, signal = f;
    const uint8_t extra = f <= 500000 ? 0x60 : f <= 4000000 ? 0x30 : 0, drive = f > F_BASE_TOP_HZ ? DRIVE_8MA : DRIVE_2MA;
    const uint32_t more = extra == 0x60 ? 64 : extra ? 8 : 1;
    if (f > F_BASE_TOP_HZ) {
        bool high = f > 3 * F_BASE_TOP_HZ;
        lo /= high ? 7 : 5;
        signal /= high ? 5 : 3;
    }
    int8_t s = signal <= 100000000 ? 0 : signal < 150000000 ? 1 : 2;
    int8_t l = s == 0 || lo <= 100000000 ? 0 : lo < 150000000 ? 1 : 2;
    int n = 0;
    *changed = l != band->lo || s != band->signal;
    if (*changed) {
        w[n++] = one(3, 0xFF);
        w[n++] = (struct si5351_write){16, 3, {0x80, 0x80, 0x80}};
    }
    if (l == 0) {
        /* Both from PLL A at 832 MHz. */
        if (band->lo > 0) w[n++] = pll(PLL_A, 32, 0, 1);
        if (band->lo == 2) w[n++] = pll(PLL_A, 32, 0, 1);
        n += divided(w + n, 0, PLL_A, PLL_HZ, lo * more, extra, drive);
        n += divided(w + n, 1, PLL_A, PLL_HZ, signal * more, extra, drive);
    } else {
        uint32_t d = l == 1 ? 6 : 4;
        if (l == 1 && band->lo == 2) n += tuned(w + n, 0, PLL_A, lo, d, drive);  /* twice after the top band */
        n += tuned(w + n, 0, PLL_A, lo, d, drive);
    }
    if (s > 0) {
        uint32_t d = s == 1 ? 6 : 4;
        if (s == 1 && band->signal == 2) n += tuned(w + n, 1, PLL_B, signal, d, drive);
        n += tuned(w + n, 1, PLL_B, signal, d, drive);
        n += divided(w + n, 2, PLL_B, signal * d, 8000000, 0, DRIVE_2MA);
    }
    if (*changed) {
        w[n++] = one(177, 0xAC);
        w[n++] = one(3, 0xFC);
    }
    band->lo = l;
    band->signal = s;
    return n;
}

void f_gains(uint32_t f, uint8_t *reference, uint8_t *measurement)
{
    /* More as the harmonics get weaker. */
    static const uint8_t r[4] = {0, 40, 48, 68}, m[4] = {10, 47, 55, 75};
    int k = f > 3 * F_BASE_TOP_HZ ? 3 : f > 2 * F_BASE_TOP_HZ ? 2 : f > F_BASE_TOP_HZ ? 1 : 0;
    *reference = r[k];
    *measurement = m[k];
}

/* A 5 kHz band-pass in the codec, the same for both channels: 40 bytes from page 8 register 36 and page 9
 * register 44. */
static const uint8_t band_pass[40] = {
    0x02, 0x9B, 0xED, 0x00, 0x02, 0x9B, 0xED, 0x00, 0x02, 0x9B, 0xED, 0x00, 0x5D, 0x91, 0x0F, 0x00, 0x8E, 0x4B, 0x9A, 0x00,
    0x18, 0x22, 0x1D, 0x00, 0xE7, 0xDD, 0xE3, 0x00, 0x18, 0x22, 0x1D, 0x00, 0x62, 0xD9, 0x9B, 0x00, 0x8D, 0x2C, 0xDA, 0x00,
};

/* Register 0 chooses the page. The codec is clocked and framed by the processor. */
static const uint8_t codec_first[][2] = {
    {0x00, 0x00}, {0x01, 0x01},                               /* reset */
    {0x0B, 0x81}, {0x0C, 0x82}, {0x0D, 0x00}, {0x0E, 0x80},   /* DAC clocks: 1, 2, 128 */
    {0x3C, 0x08}, {0x1B, 0x00}, {0x1E, 0x88}, {0x25, 0xEE},
    {0x00, 0x01}, {0x01, 0x08}, {0x02, 0x01}, {0x7B, 0x01}, {0x0A, 0x33},   /* analog supply and reference */
    {0x00, 0x00}, {0x12, 0x81}, {0x13, 0x82}, {0x14, 0x80},   /* ADC clocks: 1, 2, 128 */
    {0x3D, 0x01}, {0x3D, 0x02},                               /* with the filters below */
    {0x00, 0x08}, {0x01, 0x00},
};
static const uint8_t codec_last[][2] = {
    {0x00, 0x00}, {0x00, 0x01}, {0x3D, 0x00}, {0x47, 0x32}, {0x7B, 0x01},
    {0x34, 0x10}, {0x36, 0x10},                               /* reference: IN2 on the left channel */
    {0x37, 0x04}, {0x39, 0x04},                               /* port 1: IN3 on the right */
    {0x3B, 0x00}, {0x3C, 0x00}, {F_CODEC_PAUSE, 0},
    {0x00, 0x00}, {0x51, 0xC0}, {0x52, 0x00},                 /* ADCs on */
};
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

bool f_codec_init(int i, uint8_t *reg, uint8_t *value)
{
    const uint8_t (*t)[2] = codec_first;
    int n = COUNT(codec_first);
    if (i >= n) {
        i -= n;
        for (int side = 0; side < 2; side++, i -= 41) {
            if (i >= 41) continue;
            *reg = i ? (uint8_t)((side ? 44 : 36) + i - 1) : 0;
            *value = i ? band_pass[i - 1] : (uint8_t)(8 + side);
            return true;
        }
        t = codec_last;
        n = COUNT(codec_last);
    }
    if (i >= n) return false;
    *reg = t[i][0];
    *value = t[i][1];
    return true;
}

static void on_page_1(uint8_t a, uint8_t va, uint8_t b, uint8_t vb, uint8_t w[4][2])
{
    const uint8_t t[4][2] = {{0, 1}, {a, va}, {b, vb}, {0, 0}};
    for (int i = 0; i < 4; i++) {
        w[i][0] = t[i][0];
        w[i][1] = t[i][1];
    }
}
void f_codec_input(bool port2, uint8_t w[4][2]) { on_page_1(0x37, port2 ? 0x40 : 0x04, 0x39, port2 ? 0x10 : 0x04, w); }
void f_codec_gain(uint8_t reference, uint8_t measurement, uint8_t w[4][2]) { on_page_1(0x3B, reference, 0x3C, measurement, w); }
