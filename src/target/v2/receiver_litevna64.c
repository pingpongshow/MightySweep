/* The LiteVNA 64's receiver. Nobody here has one: pins, states, levels and waits are what AetherVNA's authors measured on
 * theirs (GPL-3.0-or-later). The chips' settings are in common/litevna_synth.c.
 *
 * The reference is the signal sent past port 1 straight to the receiver. */
#include "../receiver.h"

#include <libopencm3/stm32/gpio.h>
#include <math.h>

#include "../../common/detector.h"
#include "../../common/engine.h"
#include "../../common/litevna_synth.h"
#include "../board.h"
#include "../i2c.h"
#include "samples.h"

#define SKIP 4
/* 2.3 ms, the middle weighted most: the board has a tone of its own at 16.35 kHz, 4.35 from the IF. */
#define BLOCKS 28

static const struct i2c_bus bus = {GPIO10, GPIO11};
static bool ms_ok;
static uint32_t last_freq, ms_last;
static int mx_div = -1;
static bool high;
/* AetherVNA's: 1 ms for the MAX2871s; 5 more for the MS5351M. */
static uint32_t settle_us = 1000;
#define MS_MORE_US 5000

static void pin(uint32_t port, uint16_t p, bool on) { on ? gpio_set(port, p) : gpio_clear(port, p); }

enum { REFLECTION, REFERENCE, PORT2 };
static void state_pins(int s)
{
    pin(GPIOA, GPIO6, s == REFERENCE);
    pin(GPIOA, GPIO7, s == PORT2);
}
static void gain_pins(uint8_t g)
{
    pin(GPIOB, GPIO14, g & 1);
    pin(GPIOB, GPIO15, g & 2);
}

/* Clock PA2, data PA3; latches: the signal PA1, the LO PA4. */
static void mx_write(int lo, uint32_t word)
{
    uint16_t le = lo ? GPIO4 : GPIO1;
    gpio_clear(GPIOA, le | GPIO2);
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
static void mx_both(const uint32_t *words, int n)
{
    for (int lo = 0; lo < 2; lo++)
        for (int i = 0; i < n; i++) mx_write(lo, words[i]);
    mx_div = -1;
}

static void set_frequency(uint32_t f)
{
    if (f == last_freq) return;
    struct si5351_write w[LITEVNA_MS_WRITES];
    bool changed = !last_freq || high != (f >= LITEVNA_HIGH_HZ);
    high = f >= LITEVNA_HIGH_HZ;
    last_freq = f;
    if (changed && high) {
        i2c_si5351(&bus, w, litevna_ms_off(w));
        mx_both(litevna_mx_init, 5);
    } else if (changed) {
        mx_both(litevna_mx_off, 2);
    }
    if (changed) pin(GPIOA, GPIO8, high);
    gain_pins(litevna_gain(f));
    if (high) {
        struct litevna_mx m = litevna_mx_tune(f, &mx_div);
        for (int lo = 0; lo < 2 && m.new_divider; lo++) mx_write(lo, m.r4);
        for (int lo = 0; lo < 2; lo++) mx_write(lo, m.r0[lo]);
    } else {
        if (changed) ms_last = 0;
        ms_ok = i2c_si5351(&bus, w, litevna_ms_tune(f, &ms_last, w));
        if (changed) i2c_si5351(&bus, w, litevna_ms_on(w));
    }
    if (changed) delay_ms(20);
    delay_exact_us(settle_us + (high ? 0 : MS_MORE_US));
}

static struct cplx take(int state, bool *clip)
{
    state_pins(state);
    return samples_take(SKIP, BLOCKS, true, clip);
}

int engine_measure(uint32_t freq, bool with_s21, struct reading *r)
{
    if (freq < ENGINE_MIN_HZ || freq > ENGINE_MAX_HZ) return -1;
    set_frequency(freq);
    r->gain_band = r->gain_used = 0;                 /* each frequency always has the same */
    r->clipped = false;
    r->a3 = r->a4 = (struct cplx){0, 0};
    r->a2 = take(REFERENCE, 0);
    r->a1 = take(REFLECTION, 0);
    if (with_s21) r->a4 = take(PORT2, &r->clipped);
    state_pins(REFLECTION);
    return 0;
}

int engine_gains(double gain[4], bool measure_again)
{
    (void)measure_again;
    for (int i = 0; i < 4; i++) gain[i] = 1;
    return 0;
}

uint32_t engine_settle_us(uint32_t set)
{
    if (set) settle_us = set;
    return settle_us;
}

uint32_t receiver_last_freq(void) { return last_freq; }
bool receiver_si5351_ok(void) { return ms_ok; }
bool receiver_rev_d(void) { return false; }
const char *engine_chips(void) { return "MS5351M, MAX2871"; }

bool receiver_init(void)
{
    gpio_clear(GPIOA, GPIO1 | GPIO2 | GPIO3 | GPIO4 | GPIO8);
    gpio_set_mode(GPIOA, GPIO_MODE_OUTPUT_10_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO1 | GPIO2 | GPIO3 | GPIO4);
    gpio_set_mode(GPIOA, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO6 | GPIO7 | GPIO8);
    gpio_set_mode(GPIOB, GPIO_MODE_OUTPUT_2_MHZ, GPIO_CNF_OUTPUT_PUSHPULL, GPIO14 | GPIO15);
    state_pins(REFLECTION);
    gain_pins(0);
    i2c_setup(&bus);
    struct si5351_write w[2];
    ms_ok = i2c_si5351(&bus, w, litevna_ms_off(w));
    detector_init(1);
    samples_init();
    return ms_ok;
}
