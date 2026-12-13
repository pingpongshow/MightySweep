/* The NanoVNA-H4's receiver (src/target/h4/receiver.c, the file itself) fed by a made-up board: a codec that puts
 * reference and measurement into the ring while time passes, is slow to follow a new frequency or input, and answers
 * nothing for a while after either. The readings must be what the board was given. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/target/h4/receiver.c"

uint32_t reg_any;
static uint32_t left = 2 * RING;
static double now;                                   /* microseconds */
static double frames;                                /* written since the start */
static double quiet_until;                           /* rubbish comes in until then */
static bool port2, dead;
static int writes;
static struct cplx gamma, through, reference_is = {9000, 4000};

/* Until `to` the codec writes a frame every 1/192 ms. */
static void run(double us)
{
    const double end = now + us;
    while (now < end) {
        double next = (frames + 1) / 0.192;
        if (next > end) break;
        now = next;
        if (!dead) {
            int i = (int)((2 * RING - left) / 2);
            double a = 2 * M_PI * frames / 16;       /* 12 kHz */
            struct cplx t = port2 ? through : gamma, r = reference_is;
            struct cplx x = {t.re * r.re - t.im * r.im, t.re * r.im + t.im * r.re};
            /* The LO is above the signal: the phase runs the other way in the codec. */
            ring[i][0] = (int16_t)lrint(now < quiet_until ? rand() % 60000 - 30000 : r.re * cos(a) + r.im * sin(a) + 700);
            ring[i][1] = (int16_t)lrint(now < quiet_until ? rand() % 60000 - 30000 : x.re * cos(a) + x.im * sin(a) - 300);
            left = left == 2 ? 2 * RING : left - 2;
        }
        frames++;
    }
    now = end;
}
uint32_t *dma_left(void) { run(1.3); return &left; }
uint32_t micros(void) { run(.2); return (uint32_t)now; }
uint32_t millis(void) { run(.2); return (uint32_t)(now / 1000); }
void delay_ms(uint32_t ms) { run(ms * 1000.0); }
void delay_exact_us(uint32_t us) { run(us); }
static void quiet(double us) { if (now + us > quiet_until) quiet_until = now + us; }
void i2c_setup(const struct i2c_bus *b) {}
bool i2c_send(const struct i2c_bus *b, uint8_t address, uint8_t reg, const uint8_t *data, int n)
{
    run(60);
    writes++;
    uint8_t w[4];
    h4_codec_input(true, w);
    if (reg == H4_CODEC_INPUT) {
        port2 = n == 4 && !memcmp(w, data, 4);
        quiet(200);
    }
    return true;
}
bool i2c_si5351(const struct i2c_bus *b, const struct si5351_write *w, int n)
{
    for (int i = 0; i < n; i++) {
        run(40 + 25 * w[i].len);
        quiet(w[i].reg == 177 ? 2000 : 220);         /* a reset of its PLLs, or another setting */
    }
    return true;
}

static struct cplx ratio(struct cplx a, struct cplx b)
{
    double d = b.re * b.re + b.im * b.im;
    return (struct cplx){(a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d};
}

int main(void)
{
    double worst = 0, longest = 0;
    int failed = 0;
    receiver_init();
    for (int k = 0; k < 4000; k++) {
        uint32_t f = k % 3 ? 14000000 + (uint32_t)k * 350000 : 50000 + (uint32_t)(rand() % 1499950) * 1000;
        double a = rand() % 628 / 100.0, b = rand() % 628 / 100.0, m = rand() % 100 / 100.0, t = rand() % 100 / 100.0, p = rand() % 628 / 100.0;
        gamma = (struct cplx){m * cos(a), m * sin(a)};
        through = (struct cplx){t * cos(b), t * sin(b)};
        reference_is = (struct cplx){12000 * cos(p), 12000 * sin(p)};
        struct reading r;
        double from = now;
        if (engine_measure(f, true, &r) || r.clipped) { printf("FAIL receiver: no reading at %u\n", f); return 1; }
        if (k % 3 && now - from > longest) longest = now - from;
        struct cplx g = ratio(r.a1, r.a2), s = ratio(r.a4, r.a2);
        double e = fmax(hypot(g.re - gamma.re, g.im - gamma.im), hypot(s.re - through.re, s.im - through.im));
        if (e > worst) worst = e;
    }
    if (worst > 5e-4) failed = printf("FAIL receiver: off by %g\n", worst);
    struct reading r;
    reference_is = (struct cplx){32700, 0};
    through = (struct cplx){1, 0};
    engine_measure(20000000, true, &r);
    if (!r.clipped) failed = printf("FAIL receiver: an overload isn't noticed\n");
    dead = true;
    double from = now;
    if (engine_measure(21000000, true, &r) != -1 || now - from > 100000) failed = printf("FAIL receiver: a silent codec isn't noticed\n");
    if (failed) return 1;
    printf("ok   NanoVNA-H4's receiver on a made-up board: 4000 points within %.1e, at most %.1f ms each in a row\n", worst, longest / 1000);
    return 0;
}
