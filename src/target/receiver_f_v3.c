/* NanoVNA-F V3. Nobody here has one: pins, waits and levels are those of DipStick's driver (NANOVNA_F_V2/rf_v3.c,
 * GPL-3.0-or-later), which measured on two owners' units; its chip settings are in common/v3_synth.c.
 *
 * The IF is 150 kHz, sampled 6 times a cycle. The receiver is switched between the reference (PC3 high) and
 * port 1 (low). How port 2 is reached isn't known, so there is no S21. */
#include "receiver.h"

#include <libopencm3/stm32/adc.h>
#include <libopencm3/stm32/dma.h>
#include <libopencm3/stm32/gpio.h>
#include <libopencm3/stm32/rcc.h>
#include <math.h>

#include "../common/detector.h"
#include "../common/engine.h"
#include "../common/v3_synth.h"
#include "battery.h"
#include "board.h"
#include "i2c.h"

static const struct i2c_bus bus_a = {GPIO8, GPIO9}, bus_b = {GPIO0, GPIO1};  /* the low signal; 44.84 MHz */
static bool lmx, si5351_ok;
static uint32_t last_freq;
static double if_error;

/* ---- the synthesizers: an LMX2572's on PB13, PB15 and a select each, a MAX2870's on port E ---- */

static void lmx_write(int chips, uint32_t word)  /* bit 0: the signal's, bit 1: the LO's */
{
    const uint16_t select = (uint16_t)((chips & 1 ? GPIO3 : 0) | (chips & 2 ? GPIO2 : 0));
    gpio_clear(GPIOB, GPIO13);
    gpio_clear(GPIOE, select);
    delay_us(1);
    for (int i = 23; i >= 0; i--) {
        (word >> i) & 1 ? gpio_set(GPIOB, GPIO15) : gpio_clear(GPIOB, GPIO15);
        delay_us(1);
        gpio_set(GPIOB, GPIO13);
        delay_us(1);
        gpio_clear(GPIOB, GPIO13);
    }
    delay_us(1);
    gpio_set(GPIOE, GPIO2 | GPIO3);
    delay_us(1);
}

static void max_write(int chip, uint32_t word)
{
    const uint16_t clk = chip ? GPIO5 : GPIO4, le = chip ? GPIO6 : GPIO2;
    gpio_clear(GPIOE, le | clk);
    delay_us(1);
    for (int i = 31; i >= 0; i--) {
        (word >> i) & 1 ? gpio_set(GPIOE, GPIO3) : gpio_clear(GPIOE, GPIO3);
        delay_us(1);
        gpio_set(GPIOE, clk);
        delay_us(1);
        gpio_clear(GPIOE, clk);
    }
    delay_us(1);
    gpio_set(GPIOE, le);
    delay_us(1);
    gpio_clear(GPIOE, le);
}

static void tune(int chip, uint32_t f)
{
    uint32_t w[V3_LMX_TUNE_WRITES];
    int n = lmx ? v3_lmx_tune(f, w) : v3_max_tune(chip, f, w);
    for (int i = 0; i < n; i++) lmx ? lmx_write(chip + 1, w[i]) : max_write(chip, w[i]);
}

static void set_frequency(uint32_t f)
{
    static int8_t source = -1;                       /* 0: the Si5351, 1: the synthesizer */
    struct si5351_write w[V3_SI_INIT_WRITES];
    if (!lmx) f = v3_max_grid(f);
    if (f == last_freq) return;
    const bool high = f >= V3_LOW_TOP_HZ;
    if (!high && lmx) {
        uint32_t off[V3_LMX_OFF_WRITES];
        int n = v3_lmx_off(off);
        for (int i = 0; i < n; i++) lmx_write(3, off[i]);
    } else if (!high && source != 0) {
        max_write(0, 0);                             /* the signal's synthesizer off, as the stock firmware */
        max_write(0, 4);
    }
    si5351_ok = i2c_si5351(&bus_a, w, v3_si_off(w));
    if (high) {
        tune(0, f);
    } else {
        int n = v3_si_low(f, w);
        si5351_ok &= i2c_si5351(&bus_a, w, n);
        delay_ms(3);
    }
    tune(1, f + V3_IF1_HZ);
    gpio_clear(GPIOE, GPIO0);
    high ? gpio_set(GPIOA, GPIO7) : gpio_clear(GPIOA, GPIO7);
    if_error = v3_if_error(f);
    last_freq = f;
    delay_ms(high != source ? 30 : 6);
    source = high;
}

/* ---- the detector ---- */

#define CYCLE 6                                      /* 900 kS/s: 72 MHz / 2 / 2 / 20 */
#define RING 1200                                    /* 1.33 ms */
#define SAMPLES 1050                                 /* 1.17 ms */
static volatile uint16_t ring[RING];

/* Over a cycle each adds up to nothing, so the converter's own level drops out. */
static const int16_t cosine[CYCLE] = {32766, 16383, -16383, -32766, -16383, 16383};
static const int16_t sine[CYCLE] = {0, 28377, 28377, 0, -28377, -28377};

static uint32_t written(void) { return (RING - DMA_CNDTR(DMA1, DMA_CHANNEL1)) % RING; }

static uint32_t measured_at;

/* Waits `settle` microseconds, then SAMPLES of them. False when the converter has stopped. */
static bool take(uint32_t settle, struct cplx *v, int *lowest, int *highest)
{
    delay_exact_us(settle);
    uint32_t at = written(), last = millis();
    int64_t re = 0, im = 0;
    int lo = 4095, hi = 0;
    for (int n = 0; n < SAMPLES;) {
        if (at == written()) {
            if (millis() - last > 5) return false;
            continue;
        }
        last = millis();
        int x = ring[at];
        uint32_t phase = at % CYCLE;
        re += (int32_t)x * cosine[phase];
        im += (int32_t)x * sine[phase];
        if (x < lo) lo = x;
        if (x > hi) hi = x;
        if (++at == RING) at = 0;
        n++;
    }
    measured_at = micros();
    *v = (struct cplx){(double)re, (double)im * detector_sign()};
    *lowest = lo;
    *highest = hi;
    return true;
}

static void gain_pins(uint8_t g)
{
    g & 2 ? gpio_set(GPIOC, GPIO1) : gpio_clear(GPIOC, GPIO1);
    g & 1 ? gpio_set(GPIOC, GPIO2) : gpio_clear(GPIOC, GPIO2);
}

static void on_reference(bool yes) { yes ? gpio_set(GPIOC, GPIO3) : gpio_clear(GPIOC, GPIO3); }

#define SWITCHED 200                                 /* microseconds after moving a switch */

int engine_measure(uint32_t freq, bool with_s21, struct reading *r)
{
    static uint8_t gain;                             /* kept from point to point; both readings use the same */
    (void)with_s21;
    if (freq < ENGINE_MIN_HZ || freq > ENGINE_MAX_HZ) return -1;
    set_frequency(freq);
    r->a3 = r->a4 = (struct cplx){0, 0};
    r->gain_band = r->gain_used = 0;
    r->clipped = false;
    bool lowered = false;
    for (int attempt = 0;; attempt++) {
        int lo, hi, lo1, hi1;
        on_reference(true);
        if (!take(SWITCHED, &r->a2, &lo, &hi)) return -1;
        uint32_t reference_at = measured_at;
        on_reference(false);
        if (!take(SWITCHED, &r->a1, &lo1, &hi1)) return -1;
        /* The IF is a little off 150 kHz: port 1's reading turned back to the reference's moment. */
        double turn = 2 * M_PI * if_error * 1e-6 * (int32_t)(measured_at - reference_at) * detector_sign();
        struct cplx v = r->a1;
        r->a1 = (struct cplx){v.re * cos(turn) - v.im * sin(turn), v.re * sin(turn) + v.im * cos(turn)};
        if (lo1 < lo) lo = lo1;
        if (hi1 > hi) hi = hi1;
        if (attempt == 4) break;
        if ((lo <= 50 || hi >= 4050) && gain > 0) {
            gain--;
            lowered = true;
        } else if (!lowered && gain < 3 && hi - lo < 500) {
            gain++;
        } else {
            break;
        }
        gain_pins(gain);
        delay_ms(1);
    }
    return 0;
}

/* ---- set-up ---- */

uint32_t receiver_last_freq(void) { return last_freq; }
bool receiver_si5351_ok(void) { return si5351_ok; }
const char *engine_chips(void) { return lmx ? "Si5351, LMX2572 type" : "Si5351, MAX2870 type"; }
int engine_gains(double gain[4], bool measure_again)
{
    (void)measure_again;
    for (int i = 0; i < 4; i++) gain[i] = 0;         /* not needed: the gain is the same for both readings */
    return -1;
}
uint32_t engine_settle_us(uint32_t set)
{
    (void)set;
    return 6000;
}

static void adc_setup(void)
{
    rcc_periph_clock_enable(RCC_ADC1);
    rcc_periph_clock_enable(RCC_DMA1);
    rcc_set_adcpre(RCC_CFGR_ADCPRE_DIV2);            /* 18 MHz: the Artery chip's converters go to 28 */
    gpio_set_mode(GPIOA, GPIO_MODE_INPUT, GPIO_CNF_INPUT_ANALOG, GPIO6);
    DMA_CCR(DMA1, DMA_CHANNEL1) = 0;
    DMA_CPAR(DMA1, DMA_CHANNEL1) = (uint32_t)&ADC_DR(ADC1);
    DMA_CMAR(DMA1, DMA_CHANNEL1) = (uint32_t)ring;
    DMA_CNDTR(DMA1, DMA_CHANNEL1) = RING;
    DMA_CCR(DMA1, DMA_CHANNEL1) = DMA_CCR_MINC | DMA_CCR_CIRC | DMA_CCR_PSIZE_16BIT | DMA_CCR_MSIZE_16BIT | DMA_CCR_PL_HIGH | DMA_CCR_EN;
    ADC_CR1(ADC1) = 0;
    ADC_SMPR2(ADC1) = ADC_SMPR_SMP_7DOT5CYC << (3 * 6);
    ADC_SQR1(ADC1) = 0;
    ADC_SQR3(ADC1) = 6;
    ADC_CR2(ADC1) = ADC_CR2_ADON;
    delay_ms(1);
    ADC_CR2(ADC1) |= ADC_CR2_RSTCAL;
    for (uint32_t t = millis(); (ADC_CR2(ADC1) & ADC_CR2_RSTCAL) && millis() - t < 10;) {
    }
    ADC_CR2(ADC1) |= ADC_CR2_CAL;
    for (uint32_t t = millis(); (ADC_CR2(ADC1) & ADC_CR2_CAL) && millis() - t < 10;) {
    }
    ADC_CR2(ADC1) = ADC_CR2_ADON | ADC_CR2_CONT | ADC_CR2_DMA | ADC_CR2_EXTTRIG | ADC_CR2_EXTSEL_SWSTART;
    ADC_CR2(ADC1) |= ADC_CR2_SWSTART;
}

bool receiver_init(void)
{
    static const struct { uint32_t port; uint16_t pins; } out[] = {
        {GPIOA, GPIO1 | GPIO5 | GPIO7 | GPIO8 | GPIO9},
        {GPIOB, GPIO13 | GPIO15},
        {GPIOC, GPIO1 | GPIO2 | GPIO3 | GPIO4 | GPIO5},
        {GPIOE, GPIO0 | GPIO2 | GPIO3 | GPIO4 | GPIO5 | GPIO6},
    };
    for (unsigned i = 0; i < sizeof out / sizeof *out; i++) {
        gpio_clear(out[i].port, out[i].pins);
        gpio_set_mode(out[i].port, GPIO_MODE_OUTPUT_10_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, out[i].pins);
    }
    /* PB12 stays high (board.c). PC12, pulled down here, says which synthesizers there are. */
    gpio_set_mode(GPIOC, GPIO_MODE_INPUT, GPIO_CNF_INPUT_PULL_UPDOWN, GPIO12);
    gpio_clear(GPIOC, GPIO12);
    i2c_setup(&bus_a);
    i2c_setup(&bus_b);
    gpio_set(GPIOA, GPIO9);                          /* the synthesizers' reset pulse */
    delay_ms(10);
    gpio_clear(GPIOA, GPIO9);
    delay_ms(10);
    gpio_set(GPIOA, GPIO9);
    delay_ms(10);
    lmx = gpio_get(GPIOC, GPIO12) != 0;
    if (lmx) gpio_set(GPIOE, GPIO2 | GPIO3);         /* their selects idle high */

    struct si5351_write w[V3_SI_INIT_WRITES];
    int n = v3_si_init(w);
    si5351_ok = i2c_si5351(&bus_a, w, n);
    bool second = i2c_si5351(&bus_b, w, n);
    if (lmx) for (int i = 0; i < V3_LMX_INIT_WRITES; i++) lmx_write(3, v3_lmx_init(i));
    else for (int chip = 0; chip < 2; chip++) for (int i = 0; i < V3_MAX_INIT_WRITES; i++) max_write(chip, v3_max_init(i));
    n = v3_si_lo2(w);
    second &= i2c_si5351(&bus_b, w, n);
    delay_ms(100);

    /* For its sign: DipStick's, with which an owner's open cable read its length (mirrored, it reads 0). */
    detector_init(-1);
    adc_setup();
    battery_setup();
    gpio_set(GPIOA, GPIO8);                          /* high while measuring */
    gain_pins(0);
    return si5351_ok && second;
}
