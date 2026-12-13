/* The NanoVNA-H4's receiver. Nobody here has one: how it measures is from NanoVNA-D (github.com/DiSlord/NanoVNA-D,
 * GPL-3.0-or-later), which H4s run. The chip settings are in common/h4_synth.c.
 *
 * The codec samples reference (left) and measurement (right) at the same moment, at 192 kHz, with the signal at 12 kHz,
 * and clocks them out to the processor's I2S2 (PB12 frame, PB13 clock, PB15 data). Its right channel is switched between
 * port 1's reflection and port 2. */
#include "../receiver.h"

#include <libopencm3/stm32/dma.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/spi.h>
#include <math.h>

#include "../../common/detector.h"
#include "../../common/engine.h"
#include "../../common/h4_synth.h"
#include "../board.h"
#include "../i2c.h"

static const struct i2c_bus bus = {GPIO8, GPIO9};
#define CODEC 0x18
static bool si5351_ok, codec_ok;
static uint32_t last_freq;

#define BLOCK 48                                     /* frames, 0.25 ms: three whole cycles of the signal */
#define BLOCKS 8                                     /* the DMA's ring */
#define RING (BLOCK * BLOCKS)
#define TAKEN 4                                      /* blocks measured: 1 ms */
static volatile int16_t ring[RING][2];               /* reference, measurement */
static int16_t cosine[BLOCK], sine[BLOCK];
/* Until the codec's filter and the block being filled hold nothing from before. */
#define FILTER_US 150

static uint32_t written(void) { return (2 * RING - DMA_CNDTR(DMA1, DMA_CHANNEL4)) / 2 % RING; }

/* Takes TAKEN blocks after `settle_us`. False when the codec has stopped sending. */
static bool take(uint32_t settle_us, struct cplx *reference, struct cplx *v, bool *clipped)
{
    int64_t rc = 0, rs = 0, vc = 0, vs = 0;
    int high = 0;
    delay_exact_us(settle_us + FILTER_US);
    uint32_t at = written() / BLOCK * BLOCK + BLOCK, last = millis();
    if (at >= RING) at = 0;
    for (int n = 0; n < TAKEN; n++) {
        /* Until the writer has left this block. */
        for (bool entered = false;;) {
            bool inside = written() / BLOCK == at / BLOCK;
            if (entered && !inside) break;
            entered |= inside || n;                  /* the first one is still ahead of the writer */
            if (millis() - last > 20) return false;
        }
        last = millis();
        int32_t brc = 0, brs = 0, bvc = 0, bvs = 0;  /* 48 products of 30 bits, less 5 */
        for (int i = 0; i < BLOCK; i++) {
            int r = ring[at + i][0], x = ring[at + i][1], c = cosine[i], s = sine[i];
            brc += r * c / 32;
            brs += r * s / 32;
            bvc += x * c / 32;
            bvs += x * s / 32;
            int big = x < 0 ? -x : x, also = r < 0 ? -r : r;
            if (big > high) high = big;
            if (also > high) high = also;
        }
        rc += brc;
        rs += brs;
        vc += bvc;
        vs += bvs;
        at = (at + BLOCK) % RING;
    }
    *clipped = high > 32000;
    *reference = (struct cplx){(double)rc, (double)rs * detector_sign()};
    *v = (struct cplx){(double)vc, (double)vs * detector_sign()};
    return true;
}

/* ---- one point ---- */

const char *const generator_names[GENERATORS] = {"Si5351", "MS5351", "SWC5351"};
static struct h4_state state = {0, -1};
static uint32_t extra_us;                            /* on top of the times the signal chip needs */

void engine_generator(int kind)
{
    state = (struct h4_state){(uint8_t)(kind >= 0 && kind < GENERATORS ? kind : 0), -1};
    last_freq = 0;
}

static void codec(uint8_t reg, const uint8_t *v, int n) { codec_ok = i2c_send(&bus, CODEC, reg, v, n); }

static uint32_t set_frequency(uint32_t f)
{
    struct si5351_write w[H4_TUNE_WRITES];
    bool changed;
    if (f == last_freq) return 0;
    int n = h4_si_tune(f, &state, w, &changed);
    si5351_ok = i2c_si5351(&bus, w, n);
    last_freq = f;
    if (!changed) return 120;
    uint8_t g = h4_gain(&state);
    codec(H4_CODEC_GAIN, (const uint8_t[]){g, g}, 2);
    delay_ms(4);
    w[0] = h4_si_reset();
    si5351_ok &= i2c_si5351(&bus, w, 1);
    return 2000;
}

int engine_measure(uint32_t freq, bool with_s21, struct reading *r)
{
    static int8_t input = -1;                        /* 0: port 1, 1: port 2 */
    uint8_t w[4];
    bool clip;
    if (freq < ENGINE_MIN_HZ || freq > ENGINE_MAX_HZ) return -1;
    uint32_t wait = set_frequency(freq);
    if (input != 0) {
        h4_codec_input(false, w);
        codec(H4_CODEC_INPUT, w, 4);
        input = 0;
        if (wait < 100) wait = 100;
    }
    r->a3 = r->a4 = (struct cplx){0, 0};
    r->gain_band = r->gain_used = 0;                 /* both channels' gains are the band's, whatever is measured */
    r->clipped = false;
    if (!take(wait + extra_us, &r->a2, &r->a1, &clip)) return -1;
    if (!with_s21) return 0;
    h4_codec_input(true, w);
    codec(H4_CODEC_INPUT, w, 4);
    input = 1;
    struct cplx reference, v;
    if (!take(100 + extra_us, &reference, &v, &clip)) return -1;
    r->clipped = clip;
    /* Port 2 against the reference of its own moment, as if it had been the first one. */
    double d = reference.re * reference.re + reference.im * reference.im;
    if (d > 0) {
        struct cplx q = {(v.re * reference.re + v.im * reference.im) / d, (v.im * reference.re - v.re * reference.im) / d};
        r->a4 = (struct cplx){q.re * r->a2.re - q.im * r->a2.im, q.re * r->a2.im + q.im * r->a2.re};
    }
    return 0;
}

/* ---- set-up ---- */

uint32_t receiver_last_freq(void) { return last_freq; }
bool receiver_si5351_ok(void) { return si5351_ok; }
const char *engine_chips(void) { return codec_ok ? "Si5351 type, AIC3204 codec" : "Si5351 type; NO ANSWER (codec)"; }
int engine_gains(double gain[4], bool measure_again)
{
    (void)measure_again;
    for (int i = 0; i < 4; i++) gain[i] = 0;         /* fixed for each band here */
    return -1;
}
uint32_t engine_settle_us(uint32_t set)
{
    if (set) extra_us = set - 100;                   /* the command's least is 100 */
    return extra_us + 100;
}

static void i2s_setup(void)
{
    rcc_periph_clock_enable(RCC_SPI2);
    gpio_set_af(GPIOB, GPIO_AF5, GPIO12 | GPIO13 | GPIO15);
    gpio_mode_setup(GPIOB, GPIO_MODE_AF, GPIO_PUPD_PULLUP, GPIO12 | GPIO13 | GPIO15);
    DMA_CCR(DMA1, DMA_CHANNEL4) = 0;
    DMA_CPAR(DMA1, DMA_CHANNEL4) = (uint32_t)&SPI_DR(SPI2);
    DMA_CMAR(DMA1, DMA_CHANNEL4) = (uint32_t)ring;
    DMA_CNDTR(DMA1, DMA_CHANNEL4) = 2 * RING;
    DMA_CCR(DMA1, DMA_CHANNEL4) = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_PSIZE_16BIT | DMA_CCR_MSIZE_16BIT |
                                  DMA_CCR_PL_VERY_HIGH << DMA_CCR_PL_SHIFT | DMA_CCR_EN;
    SPI_CR1(SPI2) = 0;
    SPI_CR2(SPI2) = SPI_CR2_RXDMAEN;
    SPI_I2SPR(SPI2) = 0;
    SPI_I2SCFGR(SPI2) = SPI_I2SCFGR_I2SMOD | SPI_I2SCFGR_I2SCFG_SLAVE_RECEIVE << SPI_I2SCFGR_I2SCFG_LSB |
                        SPI_I2SCFGR_I2SSTD_PCM << SPI_I2SCFGR_I2SSTD_LSB | SPI_I2SCFGR_PCMSYNC | SPI_I2SCFGR_I2SE;
}

bool receiver_init(void)
{
    detector_init(1);                                /* for its sign: NanoVNA-D's */
    for (int i = 0; i < BLOCK; i++) {
        double a = 2 * M_PI * 3 * (i + .5) / BLOCK;  /* half a step in, so that each adds up to nothing */
        cosine[i] = (int16_t)lrint(32767 * cos(a));
        sine[i] = (int16_t)lrint(32767 * sin(a));
    }
    i2c_setup(&bus);
    /* NanoVNA-D's order: the signal chip, with the codec's clock on; the codec; 0.2 s; the codec's clocks taken in. */
    struct si5351_write w[H4_SI_INIT_WRITES];
    int n = h4_si_init(w);
    i2c_si5351(&bus, w, n);
    set_frequency(26000000);
    uint8_t reg, value;
    bool ok = true;
    for (int i = 0; h4_codec_init(i, &reg, &value); i++) {
        ok &= i2c_send(&bus, CODEC, reg, &value, 1);
        if (reg == 1 && value == 1) delay_ms(2);     /* its reset */
    }
    codec_ok = ok;
    state.band = -1;                                 /* its gains went with the reset */
    last_freq = 0;
    delay_ms(200);
    i2s_setup();
    delay_ms(5);
    return si5351_ok && codec_ok;
}
