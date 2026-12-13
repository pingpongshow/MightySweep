/* The original NanoVNA-F. Nobody here has one: how it measures is from its maker's published source
 * (github.com/flyoob/NanoVNA-F, GPL-3.0) and DipStick's port (NANOVNA_F/rf_f1.c, GPL-3.0-or-later), which measured
 * on six owners' units. The chip settings are in common/f_synth.c.
 *
 * A codec samples reference and measurement at the same moment, at 48 kHz, with the signal at 5 kHz. The
 * processor gives it its clocks: 73.728 MHz / 6 = 12.288 MHz = 256 x 48 kHz. Its second channel is switched
 * between port 1's reflection and port 2. */
#include "receiver.h"

#include <libopencm3/stm32/dma.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <libopencm3/stm32/spi.h>
#include <math.h>

#include "../common/detector.h"
#include "../common/engine.h"
#include "../common/f_synth.h"
#include "battery.h"
#include "board.h"
#include "i2c.h"

static const struct i2c_bus bus = {GPIO8, GPIO9};
#define CODEC 0x18
static bool si5351_ok, codec_ok;
static uint32_t last_freq;

/* ---- the codec ---- */

static void codec_writes(uint8_t w[4][2])
{
    bool ok = true;
    for (int i = 0; i < 4; i++) ok &= i2c_send(&bus, CODEC, w[i][0], &w[i][1], 1);
    codec_ok = ok;
}

#define MS 48                                        /* frames: five whole cycles of the signal */
#define RING (10 * MS)
static volatile int16_t ring[RING][2];               /* reference, measurement */
static int16_t cosine[MS], sine[MS];

static uint32_t written(void) { return (2 * RING - DMA_CNDTR(DMA1, DMA_CHANNEL4)) / 2 % RING; }

#define MEASURE (2 * MS)
/* Takes MEASURE frames after `settle` ms. False when the codec has stopped sending. */
static bool take(uint32_t settle, struct cplx *reference, struct cplx *v, bool *clipped)
{
    int64_t rc = 0, rs = 0, vc = 0, vs = 0;
    delay_ms(settle);
    uint32_t at = written(), last = millis();
    *clipped = false;
    for (int n = 0; n < MEASURE;) {
        if (at == written()) {
            if (millis() - last > 20) return false;
            continue;
        }
        last = millis();
        int r = ring[at][0], x = ring[at][1], c = cosine[n % MS], s = sine[n % MS];
        rc += r * c;
        rs += r * s;
        vc += x * c;
        vs += x * s;
        if (x > 32000 || x < -32000 || r > 32000 || r < -32000) *clipped = true;
        if (++at == RING) at = 0;
        n++;
    }
    *reference = (struct cplx){(double)rc, (double)rs * detector_sign()};
    *v = (struct cplx){(double)vc, (double)vs * detector_sign()};
    return true;
}

/* ---- one point ---- */

static struct f_bands band = {-1, -1};
static uint32_t settle_ms = 3;

static void set_frequency(uint32_t f)
{
    static uint8_t reference, measurement;           /* the codec's amplifiers, as it starts: 0 */
    if (f == last_freq) return;
    struct si5351_write w[F_TUNE_WRITES];
    bool changed;
    int n = f_si_tune(f, &band, w, &changed);
    si5351_ok = i2c_si5351(&bus, w, n);
    if (changed) delay_ms(40);
    uint8_t r, m;
    f_gains(f, &r, &m);
    if (r != reference || m != measurement) {
        uint8_t g[4][2];
        f_codec_gain(r, m, g);
        codec_writes(g);
        delay_ms(40);
        reference = r;
        measurement = m;
    }
    last_freq = f;
}

int engine_measure(uint32_t freq, bool with_s21, struct reading *r)
{
    static int8_t input = -1;                        /* 0: port 1, 1: port 2 */
    uint8_t w[4][2];
    bool clip;
    if (freq < ENGINE_MIN_HZ || freq > ENGINE_MAX_HZ) return -1;
    if (input != 0) {
        f_codec_input(false, w);
        codec_writes(w);
        input = 0;
    }
    set_frequency(freq);
    r->a3 = r->a4 = (struct cplx){0, 0};
    r->gain_band = r->gain_used = 0;                 /* both channels' gains are the band's, whatever is measured */
    r->clipped = false;
    if (!take(settle_ms + 1, &r->a2, &r->a1, &clip)) return -1;
    if (!with_s21) return 0;
    f_codec_input(true, w);
    codec_writes(w);
    input = 1;
    struct cplx reference, v;
    if (!take(settle_ms + 2, &reference, &v, &clip)) return -1;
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
const char *engine_chips(void) { return codec_ok ? "Si5351, AIC3204 codec" : "Si5351; NO ANSWER (codec)"; }
int engine_gains(double gain[4], bool measure_again)
{
    (void)measure_again;
    for (int i = 0; i < 4; i++) gain[i] = 0;         /* fixed for each band here */
    return -1;
}
uint32_t engine_settle_us(uint32_t set)
{
    if (set) settle_ms = (set + 999) / 1000;
    return settle_ms * 1000;
}

static void i2s_setup(void)
{
    rcc_periph_clock_enable(RCC_DMA1);
    rcc_periph_clock_enable(RCC_SPI2);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_ALTFN_PUSHPULL, GPIO12 | GPIO13);  /* frame, bit clock */
    gpio_set_mode(GPIOB, GPIO_MODE_INPUT, GPIO_CNF_INPUT_FLOAT, GPIO15);                           /* the codec's data */
    gpio_set_mode(GPIOC, GPIO_MODE_OUTPUT_50_MHZ, GPIO_CNF_OUTPUT_ALTFN_PUSHPULL, GPIO6);          /* master clock */
    SPI_I2SCFGR(SPI2) = 0;
    SPI_I2SPR(SPI2) = SPI_I2SPR_MCKOE | 3;           /* 73.728 MHz / (2 x 3) */
    SPI_I2SCFGR(SPI2) = SPI_I2SCFGR_I2SMOD | (SPI_I2SCFGR_I2SCFG_MASTER_RECEIVE << SPI_I2SCFGR_I2SCFG_LSB);
    DMA_CCR(DMA1, DMA_CHANNEL4) = 0;
    DMA_CPAR(DMA1, DMA_CHANNEL4) = (uint32_t)&SPI_DR(SPI2);
    DMA_CMAR(DMA1, DMA_CHANNEL4) = (uint32_t)ring;
    DMA_CNDTR(DMA1, DMA_CHANNEL4) = 2 * RING;
    DMA_CCR(DMA1, DMA_CHANNEL4) = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_PSIZE_16BIT | DMA_CCR_MSIZE_16BIT | DMA_CCR_PL_HIGH | DMA_CCR_EN;
    SPI_CR2(SPI2) |= SPI_CR2_RXDMAEN;
    SPI_I2SCFGR(SPI2) |= SPI_I2SCFGR_I2SE;
}

bool receiver_init(void)
{
    detector_init(1);                                /* for its sign: the maker's; owners read true cable lengths with it */
    for (int i = 0; i < MS; i++) {
        double a = 2 * M_PI * 5 * (i + .5) / MS;     /* half a step in, so that each adds up to nothing */
        cosine[i] = (int16_t)lrint(32767 * cos(a));
        sine[i] = (int16_t)lrint(32767 * sin(a));
    }
    i2c_setup(&bus);
    delay_ms(2);
    /* The maker's order: the signal chip, the codec's reset (PB11), the codec, its clocks. */
    struct si5351_write w[F_SI_INIT_WRITES];
    int n = f_si_init(w);
    si5351_ok = i2c_si5351(&bus, w, n);
    gpio_clear(GPIOB, GPIO11);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO11);
    delay_ms(5);
    gpio_set(GPIOB, GPIO11);
    delay_ms(5);
    uint8_t reg, value;
    codec_ok = true;
    for (int i = 0; f_codec_init(i, &reg, &value); i++) {
        if (reg == F_CODEC_PAUSE) delay_ms(40);
        else codec_ok &= i2c_send(&bus, CODEC, reg, &value, 1);
    }
    i2s_setup();
    battery_setup();
    delay_ms(20);
    return si5351_ok && codec_ok;
}
