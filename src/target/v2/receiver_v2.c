/* The NanoVNA V2's receiver (boards V2_1 and V2_2). Nobody here has one: pins, states, levels and waits are from the V2's
 * own firmware (github.com/nanovna-v2/NanoVNA2-firmware, GPL-2.0-or-later) and V2-DipStick. The NanoVNA-F V2 is built on
 * the same design, and its receiver (../receiver_f_v2.c), which runs, is followed for the rest.
 *
 * Up to 140 MHz an Si5351 (CLK2 the signal, CLK0 the LO), above two ADF4350s. A switch at port 1 puts the receiver on the
 * reflection, or an open or a 50 ohm load of the board's own in its place: the open is the reference. */
#include "../receiver.h"

#include <libopencm3/stm32/gpio.h>
#include <math.h>

#include "../../common/adf4350.h"
#include "../../common/detector.h"
#include "../../common/engine.h"
#include "../../common/si5351.h"
#include "../board.h"
#include "../i2c.h"
#include "samples.h"

#define IF_HZ 12000u
#define HIGH_HZ 140000000u
#define GAIN_TOP_HZ 2500000000u
#define SKIP 4
#define BLOCKS 14
/* As on the F V2 (../receiver_f_v2.c), which has the same amplifier. */
#define WEAK_PORT2 (1.3e8 * 16)
#define PORT2_OVER 1.0e10

static const struct i2c_bus bus = {GPIO1, GPIO0};
static bool si5351_ok;
static uint32_t last_freq, adf_khz;
static bool high;
static enum si5351_band band = SI5351_BAND_NONE;
static double if_error;
/* Its own firmware waits 1.7 ms after a change of frequency. */
static uint32_t settle_us = 1700;

static void pin(uint32_t port, uint16_t p, bool on) { on ? gpio_set(port, p) : gpio_clear(port, p); }

enum { PARKED, REFLECTION, REFERENCE, LOAD, PORT2 };
static void state_pins(int s)
{
    int own = s == REFERENCE ? 2 : s == LOAD ? 1 : 0;   /* port 1's switch: 0 the port, 1 the load, 2 the open */
    pin(GPIOC, GPIO13, own & 1);
    pin(GPIOC, GPIO14, own & 2);
    pin(GPIOA, GPIO8, s != PORT2 && s != PARKED);    /* the signal into the bridge, or straight on */
    pin(GPIOA, GPIO9, s == PORT2);
}
static void gain_pins(uint8_t g)
{
    pin(GPIOB, GPIO15, g & 1);
    pin(GPIOB, GPIO14, g & 2);
}

/* Clock PA2, data PA3; latches: the signal PA1, the LO PA4. */
static void adf_write(int lo, uint32_t word)
{
    uint16_t le = lo ? GPIO4 : GPIO1;
    for (int i = 31; i >= 0; i--) {
        pin(GPIOA, GPIO3, word >> i & 1);
        delay_us(1);
        gpio_set(GPIOA, GPIO2);
        delay_us(1);
        gpio_clear(GPIOA, GPIO2);
    }
    delay_us(1);
    gpio_set(GPIOA, le);
    delay_us(1);
    gpio_clear(GPIOA, le);
}

static void adf_tune(uint32_t khz)
{
    uint32_t w[6];
    for (int lo = 0; lo < 2; lo++)
        if (adf4350_v2_words(khz + (lo ? IF_HZ / 1000 : 0), lo, w) == 0)
            for (int i = 0; i < 6; i++) adf_write(lo, w[i]);
}

static void set_frequency(uint32_t f)
{
    if (f == last_freq) return;
    bool changed = !last_freq || high != (f >= HIGH_HZ);
    high = f >= HIGH_HZ;
    last_freq = f;
    if (changed) {
        pin(GPIOA, GPIO5, high);
        pin(GPIOA, GPIO10, !high);
    }
    if (high) {
        /* The ADF4350s take steps of 12 kHz before their divider; whole kHz here. */
        uint32_t khz = f / 1000;
        if (khz != adf_khz) adf_tune(khz);
        adf_khz = khz;
        if_error = 0;
    } else {
        struct si5351_write w[12];
        int n = si5351_plan(f, IF_HZ, 0, &band, w, 12);
        if (n > 0) si5351_ok = i2c_si5351(&bus, w, n);
        if_error = si5351_offset_error(f, IF_HZ);
    }
    delay_exact_us(changed ? 16000 : settle_us);
}

/* A state read `late` microseconds after the reference, back to its moment: the Si5351's rounding leaves the IF a little off. */
static struct cplx in_step(struct cplx v, uint32_t late)
{
    if (if_error == 0) return v;
    double turn = 2 * M_PI * if_error * 1e-6 * (int32_t)late * detector_sign(), c = cos(turn), s = sin(turn);
    return (struct cplx){v.re * c - v.im * s, v.re * s + v.im * c};
}

static struct cplx take(int state, uint8_t gain, bool *clip)
{
    state_pins(state);
    gain_pins(gain);
    return samples_take(SKIP, BLOCKS, false, clip);
}

int engine_measure(uint32_t freq, bool with_s21, struct reading *r)
{
    if (freq < ENGINE_MIN_HZ || freq > ENGINE_MAX_HZ) return -1;
    set_frequency(freq);
    uint8_t g = freq < HIGH_HZ ? 0 : freq <= GAIN_TOP_HZ ? 1 : 2;
    r->gain_band = r->gain_used = g;
    r->clipped = false;
    r->a3 = take(LOAD, g, 0);
    uint32_t at3 = samples_at();
    r->a2 = take(REFERENCE, g, 0);
    uint32_t at2 = samples_at();
    r->a3 = in_step(r->a3, at3 - at2);
    r->a1 = take(REFLECTION, g, 0);
    r->a1 = in_step(r->a1, samples_at() - at2);
    r->a4 = (struct cplx){0, 0};
    if (with_s21) {
        for (int i = 0; i < 4; i++) {
            bool clip;
            r->a4 = take(PORT2, g, &clip);
            double size = hypot(r->a4.re, r->a4.im);
            if (clip && g > 0) {
                g--;
            } else if (!clip && size < WEAK_PORT2 && g < 3) {
                g++;
            } else {
                r->clipped = clip && size > PORT2_OVER;
                break;
            }
        }
        r->gain_used = g;
        r->a4 = in_step(r->a4, samples_at() - at2);
    }
    state_pins(PARKED);
    return 0;
}

int engine_gains(double gain[4], bool measure_again)
{
    static double gains[4];
    static bool known;
    if (measure_again || !known) {
        set_frequency(2600000000u);
        known = true;
        for (uint8_t g = 0; g < 4; g++) {
            struct cplx v = take(REFERENCE, g, 0);
            gains[g] = hypot(v.re, v.im);
            known = known && gains[g] > 0;
        }
        state_pins(PARKED);
    }
    for (int i = 0; i < 4; i++) gain[i] = gains[i];
    return known ? 0 : -1;
}

uint32_t engine_settle_us(uint32_t set)
{
    if (set) settle_us = set;
    return settle_us;
}

uint32_t receiver_last_freq(void) { return last_freq; }
bool receiver_si5351_ok(void) { return si5351_ok; }
bool receiver_rev_d(void) { return false; }
const char *engine_chips(void) { return "Si5351, ADF4350 type"; }

bool receiver_init(void)
{
    gpio_clear(GPIOA, GPIO1 | GPIO2 | GPIO3 | GPIO4);
    gpio_set_mode(GPIOA, GPIO_MODE_OUTPUT_10_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO1 | GPIO2 | GPIO3 | GPIO4);
    gpio_set_mode(GPIOA, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO5 | GPIO8 | GPIO9 | GPIO10);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO14 | GPIO15);
    gpio_set_mode(GPIOC, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO13 | GPIO14);
    state_pins(PARKED);
    gain_pins(0);
    i2c_setup(&bus);
    si5351_wiring(true, 3);                          /* the LO with 8 mA, the signal with 2 */
    struct si5351_write w[8];
    si5351_ok = i2c_si5351(&bus, w, si5351_init_plan(w, 8));
    detector_init(1);
    samples_init();
    adf_tune(2600000);
    return si5351_ok;
}
